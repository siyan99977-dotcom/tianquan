#include "hx_player.h"

#include <aaudio/AAudio.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>

#include <android/log.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

#include <algorithm>
#include "hx_online.h"
#include "hx_lyric.h"
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#define LOG_TAG "ShenyuPlayer"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

namespace {

// ---------------- 环形缓冲 ----------------
class RingBuffer {
public:
    void configure(int channels, int sample_rate) {
        std::lock_guard<std::mutex> lk(mu_);
        channels_ = channels > 0 ? channels : 2;
        sample_rate_ = sample_rate > 0 ? sample_rate : 44100;
        // 约 2 秒
        cap_frames_ = sample_rate_ * 2;
        buf_.assign((size_t)cap_frames_ * channels_, 0);
        head_ = 0;
        count_ = 0;
        finished_ = false;
        played_frames_ = 0;
    }

    // src_ch 可以和输出声道数不同（源是单声道时复制到左右）
    int write(const int16_t *data, int frames, int src_ch) {
        std::lock_guard<std::mutex> lk(mu_);
        if (cap_frames_ <= 0) return 0;
        int written = 0;
        while (written < frames && count_ < cap_frames_) {
            const int idx = (head_ + count_) % cap_frames_;
            int16_t *dst = &buf_[(size_t)idx * channels_];
            const int16_t *src = &data[(size_t)written * src_ch];
            for (int c = 0; c < channels_; ++c) {
                dst[c] = (src_ch == 1) ? src[0] : src[c % src_ch];
            }
            ++count_;
            ++written;
        }
        if (written > 0) cv_.notify_all();
        return written;
    }

    // AAudio 回调：直接拿数据
    int read(int16_t *out, int frames) {
        std::unique_lock<std::mutex> lk(mu_);
        if (count_ == 0) {
            if (finished_) return 0;
            return -1;   // 欠载
        }
        const int n = std::min(frames, count_);
        const int ch = channels_;
        for (int i = 0; i < n; ++i) {
            const int idx = (head_ + i) % cap_frames_;
            int16_t *src = &buf_[(size_t)idx * ch];
            for (int c = 0; c < ch; ++c) out[(size_t)i * ch + c] = src[c];
        }
        head_ = (head_ + n) % cap_frames_;
        count_ -= n;
        played_frames_ += n;
        return n;
    }

    void clear() {
        std::lock_guard<std::mutex> lk(mu_);
        head_ = 0;
        count_ = 0;
        finished_ = false;
        played_frames_ = 0;
        cv_.notify_all();
    }

    void set_finished() {
        std::lock_guard<std::mutex> lk(mu_);
        finished_ = true;
        cv_.notify_all();
    }

    bool drained() {
        std::lock_guard<std::mutex> lk(mu_);
        return finished_ && count_ == 0;
    }

    int played_frames() {
        std::lock_guard<std::mutex> lk(mu_);
        return played_frames_;
    }
    int sample_rate() { std::lock_guard<std::mutex> lk(mu_); return sample_rate_; }
    int channels() { std::lock_guard<std::mutex> lk(mu_); return channels_; }

private:
    std::mutex mu_;
    std::condition_variable cv_;
    std::vector<int16_t> buf_;
    int channels_ = 2;
    int sample_rate_ = 44100;
    int cap_frames_ = 0;
    int head_ = 0;
    int count_ = 0;
    int played_frames_ = 0;
    bool finished_ = false;
};

// ---------------- 全局状态 ----------------
struct Track {
    std::string path;
    std::string title;
    std::string artist;
    bool        online = false;   // true = 网易云曲目，需要先下载
    std::string song_id;
    std::string cache;            // 下载后的本地路径
};

struct Player {
    std::string dir = "/data/local/shenyu/music";
    std::vector<Track> tracks;
    int index = -1;

    std::mutex mu;                 // 保护 tracks/index/标题
    std::atomic<int> playing{0};
    std::atomic<int> busy{0};
    std::atomic<int> duration_ms{0};
    std::atomic<int> mode{0};    // 0 列表循环 / 1 单曲循环 / 2 随机
    int dl_pct = -1;   // 下载进度（仅解码线程写，UI 只读）

    // 解码/输出
    std::thread worker;
    std::atomic<bool> stop_flag{false};
    std::atomic<bool> seek_req{false};
    std::atomic<int>  seek_to_ms{0};
    RingBuffer ring;
    AAudioStream *stream = nullptr;
    int sample_rate = 44100;
    int channels = 2;

    std::mutex idx_mu;
    std::string cur_title = "神羽";
    std::string cur_artist = "";
};

Player g_p;

// ---------------- 工具 ----------------
bool has_ext(const char *name, const char *ext) {
    const size_t n = strlen(name), e = strlen(ext);
    if (n <= e) return false;
    return strcasecmp(name + n - e, ext) == 0;
}

bool is_audio(const char *name) {
    return has_ext(name, ".mp3") || has_ext(name, ".m4a") || has_ext(name, ".flac") ||
           has_ext(name, ".wav") || has_ext(name, ".ogg") || has_ext(name, ".aac") ||
           has_ext(name, ".opus") || has_ext(name, ".wma");
}

// 去掉扩展名当标题
std::string stem_of(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    std::string base = (slash == std::string::npos) ? path : path.substr(slash + 1);
    const size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    return base;
}

void set_now_playing(int idx) {
    std::lock_guard<std::mutex> lk(g_p.idx_mu);
    if (idx >= 0 && idx < (int)g_p.tracks.size()) {
        g_p.cur_title = g_p.tracks[idx].title;
        g_p.cur_artist = g_p.tracks[idx].artist;
    } else {
        g_p.cur_title = "神羽";
        g_p.cur_artist = "";
    }
}

// ---------------- AAudio ----------------
aaudio_data_callback_result_t audio_callback(AAudioStream *stream, void *user, void *audioData,
                                             int32_t numFrames) {
    (void)stream;
    (void)user;
    int16_t *out = static_cast<int16_t *>(audioData);
    const int got = g_p.ring.read(out, numFrames);
    if (got < 0) {
        memset(out, 0, sizeof(int16_t) * numFrames * g_p.channels);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    if (got < numFrames) {
        memset(out + (size_t)got * g_p.channels, 0,
               sizeof(int16_t) * (numFrames - got) * g_p.channels);
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

bool audio_open(int rate, int ch) {
    if (g_p.stream) {
        AAudioStream_requestStop(g_p.stream);
        AAudioStream_close(g_p.stream);
        g_p.stream = nullptr;
    }
    AAudioStreamBuilder *b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, ch);
    AAudioStreamBuilder_setSampleRate(b, rate);
    AAudioStreamBuilder_setDataCallback(b, audio_callback, nullptr);
    const aaudio_result_t r = AAudioStreamBuilder_openStream(b, &g_p.stream);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) {
        LOGW("AAudio open failed: %s", AAudio_convertResultToText(r));
        g_p.stream = nullptr;
        return false;
    }
    g_p.channels = ch;
    g_p.sample_rate = rate;
    AAudioStream_requestStart(g_p.stream);
    return true;
}

// ---------------- 解码线程 ----------------
void decoder_thread(int start_index, int start_ms) {
    int idx = start_index;
    for (;;) {
        if (g_p.stop_flag.load()) break;

        std::string path;
        bool online = false;
        std::string song_id, cache_path;
        {
            std::lock_guard<std::mutex> lk(g_p.mu);
            if (idx < 0 || idx >= (int)g_p.tracks.size()) break;
            path = g_p.tracks[idx].path;
            online = g_p.tracks[idx].online;
            song_id = g_p.tracks[idx].song_id;
            cache_path = g_p.tracks[idx].cache;
        }

        set_now_playing(idx);
        // 加载歌词：本地找同名 .lrc，在线走网易云接口
        hx_lyric_load_for(online ? nullptr : path.c_str(), online ? song_id.c_str() : nullptr);
        g_p.busy.store(online ? 2 : 1);
        g_p.dl_pct = -1;

        // 在线曲目：先下载到缓存再播
        if (online) {
            struct stat csb {};
            bool cached = (lstat(cache_path.c_str(), &csb) == 0 && csb.st_size > 8192);
            if (!cached) {
                mkdir("/data/local/shenyu/cache", 0755);
                int pct = -1;
                char err[160] = {};
                volatile int cancel = 0;
                const int rc = hx_online_download(song_id.c_str(), cache_path.c_str(),
                                                  &pct, &cancel, err, sizeof(err));
                (void)pct;
                g_p.dl_pct = -1;
                if (rc != 0) {
                    printf("[player] online failed: %s\n", err);
                    fflush(stdout);
                    g_p.busy.store(0);
                    // 跳过这首
                    std::lock_guard<std::mutex> lk(g_p.mu);
                    const int count = (int)g_p.tracks.size();
                    if (count <= 0) break;
                    idx = (idx + 1) % count;
                    start_ms = 0;
                    if (idx == start_index) break;
                    continue;
                }
            }
            path = cache_path;
            g_p.busy.store(1);
        }


        AMediaExtractor *ex = AMediaExtractor_new();
        // 用 fd 而不是路径：避免 extractor 自己的路径解析在这台机器上失败
        media_status_t st = AMEDIA_ERROR_UNKNOWN;
        int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            struct stat sb {};
            if (fstat(fd, &sb) == 0) {
                st = AMediaExtractor_setDataSourceFd(ex, fd, 0, sb.st_size);
            }
            close(fd);   // extractor 内部已 dup
        }
        if (st != AMEDIA_OK) {
            printf("[player] setDataSourceFd rc=%d, retry by path\n", (int)st);
            fflush(stdout);
            st = AMediaExtractor_setDataSource(ex, path.c_str());
        }
        if (st != AMEDIA_OK) {
            printf("[player] setDataSource failed rc=%d path=%s\n", (int)st, path.c_str());
            fflush(stdout);
            LOGW("open failed: %s", path.c_str());
            AMediaExtractor_delete(ex);
            g_p.busy.store(0);
            {
                std::lock_guard<std::mutex> lk(g_p.mu);
                idx = (idx + 1) % std::max(1, (int)g_p.tracks.size());
                if (idx == start_index) break;   // 全部失败，别死循环
            }
            continue;
        }

        // 找音轨
        int audio_track = -1;
        AMediaFormat *fmt = nullptr;
        for (size_t i = 0; i < AMediaExtractor_getTrackCount(ex); ++i) {
            AMediaFormat *f = AMediaExtractor_getTrackFormat(ex, i);
            const char *mime = nullptr;
            if (AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &mime) && mime &&
                strncmp(mime, "audio/", 6) == 0) {
                audio_track = (int)i;
                fmt = f;
                break;
            }
            AMediaFormat_delete(f);
        }
        if (audio_track < 0 || !fmt) {
            AMediaExtractor_delete(ex);
            g_p.busy.store(0);
            break;
        }

        AMediaExtractor_selectTrack(ex, audio_track);

        int32_t sample_rate = 44100, channel_count = 2;
        int64_t duration_us = 0;
        AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_SAMPLE_RATE, &sample_rate);
        AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channel_count);
        AMediaFormat_getInt64(fmt, AMEDIAFORMAT_KEY_DURATION, &duration_us);
        if (sample_rate <= 0) sample_rate = 44100;
        if (channel_count <= 0) channel_count = 2;

        g_p.duration_ms.store((int)(duration_us / 1000));
        g_p.ring.configure(2, sample_rate);
        (void)0;
        // 输出固定立体声：单声道流在很多设备上会跑飞
        if (!g_p.stream) audio_open(sample_rate, 2);
        else if (sample_rate != g_p.sample_rate || g_p.channels != 2)
            audio_open(sample_rate, 2);


        const char *mime = nullptr;
        AMediaFormat_getString(fmt, AMEDIAFORMAT_KEY_MIME, &mime);
        AMediaCodec *codec = AMediaCodec_createDecoderByType(mime);
        if (!codec) {
            AMediaFormat_delete(fmt);
            AMediaExtractor_delete(ex);
            g_p.busy.store(0);
            break;
        }
        AMediaCodec_configure(codec, fmt, nullptr, nullptr, 0);

        AMediaCodec_start(codec);

        if (start_ms > 0) AMediaExtractor_seekTo(ex, (int64_t)start_ms * 1000, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);

        bool input_done = false;
        bool output_done = false;
        int64_t presentation_us = 0;

        while (!g_p.stop_flag.load() && !output_done) {
            // 暂停时不喂数据，但要继续排空输出，否则 AAudio 会欠载
            if (g_p.playing.load() == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }

            // seek
            if (g_p.seek_req.exchange(false)) {
                const int to = g_p.seek_to_ms.load();
                AMediaExtractor_seekTo(ex, (int64_t)to * 1000, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
                AMediaCodec_flush(codec);
                g_p.ring.clear();
                input_done = false;
                output_done = false;
                continue;
            }

            // 输入
            if (!input_done) {
                ssize_t ibuf = AMediaCodec_dequeueInputBuffer(codec, 0);
                if (ibuf >= 0) {
                    size_t cap = 0;
                    uint8_t *ib = AMediaCodec_getInputBuffer(codec, (size_t)ibuf, &cap);
                    const ssize_t n = AMediaExtractor_readSampleData(ex, ib, cap);
                    const int64_t pts = AMediaExtractor_getSampleTime(ex);
                    if (n < 0) {
                        AMediaCodec_queueInputBuffer(codec, (size_t)ibuf, 0, 0,
                                                     pts, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
                        input_done = true;
                    } else {
                        AMediaCodec_queueInputBuffer(codec, (size_t)ibuf, 0, (size_t)n, pts, 0);
                        AMediaExtractor_advance(ex);
                    }
                }
            }

            // 输出
            AMediaCodecBufferInfo info;
            const ssize_t obuf = AMediaCodec_dequeueOutputBuffer(codec, &info, 10000);
            if (obuf >= 0) {
                if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
                    output_done = true;
                } else if (info.size > 0) {
                    size_t cap = 0;
                    uint8_t *ob = AMediaCodec_getOutputBuffer(codec, (size_t)obuf, &cap);
                    const int16_t *pcm = (const int16_t *)(ob + info.offset);
                    const int ch = channel_count > 0 ? channel_count : 2;
                    const int frames = info.size / (2 * ch);
                    // 环形缓冲满了就等
                    int sent = 0;
                    while (sent < frames && !g_p.stop_flag.load()) {
                        const int w = g_p.ring.write(pcm + (size_t)sent * ch, frames - sent, ch);
                        sent += w;
                        if (w == 0) {
                            if (g_p.playing.load() == 0) break;
                            std::this_thread::sleep_for(std::chrono::milliseconds(5));
                        }
                    }
                    presentation_us = info.presentationTimeUs;
                }
                AMediaCodec_releaseOutputBuffer(codec, (size_t)obuf, false);
            }
        }

        AMediaCodec_stop(codec);
        AMediaCodec_delete(codec);
        AMediaFormat_delete(fmt);
        AMediaExtractor_delete(ex);
        (void)presentation_us;

        if (g_p.stop_flag.load()) break;


        // 这一首放完了
        g_p.ring.set_finished();
        while (!g_p.ring.drained() && !g_p.stop_flag.load() &&
               g_p.playing.load() == 1) {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        if (g_p.stop_flag.load()) break;

        // 自动下一首（遵守播放模式）
        {
            std::lock_guard<std::mutex> lk(g_p.mu);
            const int count = (int)g_p.tracks.size();
            if (count <= 0) break;
            const int mode = g_p.mode.load();
            if (mode == 1) {                      // 单曲循环
                start_ms = 0;
            } else if (mode == 2 && count > 1) {  // 随机
                int next = idx;
                while (next == idx) next = rand() % count;
                idx = next;
                start_ms = 0;
            } else {
                idx = (idx + 1) % count;
                start_ms = 0;
            }
        }
    }
    g_p.busy.store(0);
    g_p.playing.store(0);
}

void stop_worker() {
    g_p.stop_flag.store(true);
    if (g_p.worker.joinable()) g_p.worker.join();
    g_p.stop_flag.store(false);
}

void start_worker(int index, int start_ms) {
    stop_worker();
    g_p.stop_flag.store(false);
    g_p.playing.store(1);
    g_p.worker = std::thread(decoder_thread, index, start_ms);
}

} // namespace

// ---------------- 对外接口 ----------------
void hx_player_init(const char *music_dir) {
    if (music_dir && music_dir[0]) g_p.dir = music_dir;
    mkdir(g_p.dir.c_str(), 0755);
    hx_player_rescan();
}

int hx_player_rescan(void) {
    std::vector<Track> found;
    DIR *d = opendir(g_p.dir.c_str());
    if (d) {
        struct dirent *e = nullptr;
        while ((e = readdir(d)) != nullptr) {
            if (e->d_name[0] == '.') continue;
            if (!is_audio(e->d_name)) continue;
            Track t;
            t.path = g_p.dir + "/" + e->d_name;
            t.title = stem_of(e->d_name);
            found.push_back(t);
        }
        closedir(d);
    }
    // 在线曲目：playlist.txt 每行 netease|<id>|<标题>|<歌手>
    {
        std::string pl = g_p.dir + "/../playlist.txt";
        FILE *fp = fopen(pl.c_str(), "r");
        if (!fp) fp = fopen("/data/local/shenyu/playlist.txt", "r");
        if (fp) {
            char line[512];
            while (fgets(line, sizeof(line), fp)) {
                std::string s(line);
                while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
                if (s.empty() || s[0] == '#') continue;
                // netease|id|title|artist
                const size_t p1 = s.find('|');
                if (p1 == std::string::npos) continue;
                const std::string kind = s.substr(0, p1);
                if (kind != "netease") continue;
                const size_t p2 = s.find('|', p1 + 1);
                const size_t p3 = (p2 == std::string::npos) ? std::string::npos : s.find('|', p2 + 1);
                Track t;
                t.online = true;
                t.song_id = s.substr(p1 + 1, (p2 == std::string::npos ? s.size() : p2) - p1 - 1);
                t.title = (p2 != std::string::npos)
                        ? s.substr(p2 + 1, (p3 == std::string::npos ? s.size() : p3) - p2 - 1)
                        : ("网易云 " + t.song_id);
                t.artist = (p3 != std::string::npos) ? s.substr(p3 + 1) : "";
                if (t.song_id.empty()) continue;
                t.cache = "/data/local/shenyu/cache/ne_" + t.song_id + ".mp3";
                t.path = t.cache;
                found.push_back(t);
            }
            fclose(fp);
        }
    }

    std::sort(found.begin(), found.end(),
              [](const Track &a, const Track &b) { return a.title < b.title; });
    {
        std::lock_guard<std::mutex> lk(g_p.mu);
        g_p.tracks = found;
        if (g_p.index >= (int)g_p.tracks.size()) g_p.index = -1;
    }
    LOGI("rescan: %d tracks in %s", (int)found.size(), g_p.dir.c_str());
    return (int)found.size();
}

void hx_player_play_index(int index) {
    int count = 0;
    {
        std::lock_guard<std::mutex> lk(g_p.mu);
        count = (int)g_p.tracks.size();
        if (index < 0 || index >= count) return;
        g_p.index = index;
    }
    (void)count;
    start_worker(index, 0);
}

void hx_player_toggle(void) {
    if (g_p.index < 0) {
        hx_player_play_index(0);
        return;
    }
    if (g_p.playing.load()) {
        g_p.playing.store(0);
    } else {
        // 已经解码到一半就继续，否则重开
        if (!g_p.worker.joinable()) start_worker(g_p.index, 0);
        else g_p.playing.store(1);
    }
}

void hx_player_next(void) {
    int count = 0, idx = -1;
    {
        std::lock_guard<std::mutex> lk(g_p.mu);
        count = (int)g_p.tracks.size();
        idx = g_p.index;
    }
    if (count <= 0) return;
    const int next = (idx < 0) ? 0 : (idx + 1) % count;
    hx_player_play_index(next);
}

void hx_player_prev(void) {
    int count = 0, idx = -1;
    {
        std::lock_guard<std::mutex> lk(g_p.mu);
        count = (int)g_p.tracks.size();
        idx = g_p.index;
    }
    if (count <= 0) return;
    const int prev = (idx < 0) ? 0 : (idx - 1 + count) % count;
    hx_player_play_index(prev);
}

void hx_player_seek(int ms) {
    if (ms < 0) ms = 0;
    g_p.seek_to_ms.store(ms);
    g_p.seek_req.store(true);
}

void hx_player_stop(void) {
    g_p.playing.store(0);
    stop_worker();
    if (g_p.stream) {
        AAudioStream_requestStop(g_p.stream);
        AAudioStream_close(g_p.stream);
        g_p.stream = nullptr;
    }
}

int hx_player_snapshot(HxPlayerSnapshot *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    {
        std::lock_guard<std::mutex> lk(g_p.mu);
        out->count = (int)g_p.tracks.size();
        out->index = g_p.index;
    }
    std::lock_guard<std::mutex> lk2(g_p.idx_mu);
    snprintf(out->title, sizeof(out->title), "%s", g_p.cur_title.c_str());
    snprintf(out->artist, sizeof(out->artist), "%s", g_p.cur_artist.c_str());
    out->valid = (g_p.index >= 0) ? 1 : 0;
    out->playing = g_p.playing.load();
    out->busy = g_p.busy.load();
    out->dl_pct = g_p.dl_pct;
    out->dur_ms = g_p.duration_ms.load();
    const int rate = g_p.ring.sample_rate();
    const int frames = g_p.ring.played_frames();
    out->pos_ms = (rate > 0) ? (int)((int64_t)frames * 1000 / rate) : 0;
    if (out->dur_ms > 0 && out->pos_ms > out->dur_ms) out->pos_ms = out->dur_ms;
    return 0;
}

void hx_player_cycle_mode(void) {
    g_p.mode.store((g_p.mode.load() + 1) % 3);
}

int hx_player_mode(void) {
    return g_p.mode.load();
}

int hx_player_title(int i, char *out, int out_size) {
    if (!out || out_size <= 0) return 0;
    std::lock_guard<std::mutex> lk(g_p.mu);
    if (i < 0 || i >= (int)g_p.tracks.size()) return 0;
    snprintf(out, out_size, "%s", g_p.tracks[i].title.c_str());
    return 1;
}
