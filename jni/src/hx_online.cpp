#include "hx_online.h"

#include <curl/curl.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Sink {
    FILE *fp = nullptr;
    long  written = 0;
    int  *progress = nullptr;
    long  expected = 0;
    volatile int *cancel = nullptr;
    bool  failed = false;
};

size_t write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    Sink *s = static_cast<Sink *>(userdata);
    if (s->cancel && *s->cancel) { s->failed = true; return 0; }
    const size_t n = size * nmemb;
    if (s->fp && fwrite(ptr, 1, n, s->fp) != n) { s->failed = true; return 0; }
    s->written += (long)n;
    if (s->progress) {
        int pct = -1;
        if (s->expected > 0) pct = (int)(s->written * 100 / s->expected);
        else if (s->written > 0) pct = 0;      // 总长度未知时只表示"在下载"
        *s->progress = pct;
    }
    return n;
}

} // namespace

int hx_online_available(void) { return 1; }

int hx_online_download(const char *song_id, const char *out_path,
                       int *progress_percent, volatile int *cancel_flag,
                       char *err, int err_size) {
    if (!song_id || !*song_id || !out_path) {
        if (err && err_size) snprintf(err, err_size, "参数无效");
        return -1;
    }
    if (progress_percent) *progress_percent = 0;

    char url[512];
    snprintf(url, sizeof(url),
             "https://music.163.com/song/media/outer/url?id=%s.mp3", song_id);

    CURL *h = curl_easy_init();
    if (!h) {
        if (err && err_size) snprintf(err, err_size, "curl 初始化失败");
        return -1;
    }

    Sink sink;
    sink.fp = fopen(out_path, "wb");
    if (!sink.fp) {
        curl_easy_cleanup(h);
        if (err && err_size) snprintf(err, err_size, "无法写入缓存文件");
        return -1;
    }
    sink.progress = progress_percent;
    sink.cancel = cancel_flag;

    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &sink);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, 15L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);   // 兼容部分机型 CA 缺失
    curl_easy_setopt(h, CURLOPT_USERAGENT,
                     "Mozilla/5.0 (Linux; Android 14) AppleWebKit/537.36 "
                     "(KHTML, like Gecko) Chrome/120 Mobile Safari/537.36");
    curl_easy_setopt(h, CURLOPT_REFERER, "https://music.163.com/");
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);

    const CURLcode rc = curl_easy_perform(h);

    long http = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &http);
    curl_easy_cleanup(h);

    if (sink.fp) fclose(sink.fp);

    const bool cancelled = cancel_flag && *cancel_flag;
    if (cancelled || sink.failed || rc != CURLE_OK) {
        remove(out_path);
        if (err && err_size) {
            snprintf(err, err_size, "%s", cancelled ? "已取消" : "网络请求失败");
        }
        return -1;
    }
    if (http != 200) {
        remove(out_path);
        if (err && err_size) {
            snprintf(err, err_size, "HTTP %ld（可能是 VIP / 版权受限 / 下架）", http);
        }
        return -1;
    }
    if (sink.written < 4096) {
        remove(out_path);
        if (err && err_size) snprintf(err, err_size, "下载内容过小，疑似无效链接");
        return -1;
    }
    if (progress_percent) *progress_percent = 100;
    if (err && err_size) err[0] = 0;
    return 0;
}

// ---------------- 搜索 ----------------
namespace {

std::string url_encode(const char *s) {
    static const char *hex = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
            (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            out.push_back((char)*p);
        } else {
            out.push_back('%');
            out.push_back(hex[*p >> 4]);
            out.push_back(hex[*p & 15]);
        }
    }
    return out;
}

size_t append_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    std::string *s = static_cast<std::string *>(userdata);
    s->append(ptr, size * nmemb);
    return size * nmemb;
}

// 把 JSON 里的 \" \\ \/ \n 等还原成普通字符串，并按 UTF-8 截断
void json_unescape(const char *src, size_t len, char *out, int out_size, int max_chars) {
    int oc = 0, chars = 0;
    for (size_t i = 0; i < len && oc < out_size - 1; ++i) {
        char c = src[i];
        if (c == '\\' && i + 1 < len) {
            const char n = src[++i];
            if (n == 'n' || n == 'r' || n == 't') continue;
            c = n;
        }
        const unsigned char u = (unsigned char)c;
        if (u >= 0xC0) {                       // UTF-8 多字节首字节
            if (chars >= max_chars) break;
            const int extra = (u >= 0xF0) ? 3 : (u >= 0xE0) ? 2 : 1;
            for (int k = 0; k <= extra && i < len && oc < out_size - 1; ++k, ++i) {
                out[oc++] = src[i + (k == 0 ? 0 : 0)];
            }
            // 上面的循环写法容易错，简单点：直接复制 extra 字节
            ++chars;
        } else {
            if (chars >= max_chars) break;
            out[oc++] = c;
            ++chars;
        }
    }
    out[oc] = 0;
}

// 简化版：按字符数截断复制（正确处理 UTF-8）
void copy_utf8(const char *src, size_t len, char *out, int out_size, int max_chars) {
    int oc = 0, chars = 0;
    size_t i = 0;
    while (i < len && oc < out_size - 1) {
        const unsigned char u = (unsigned char)src[i];
        if (u == '\\' && i + 1 < len) {
            const char n = src[i + 1];
            if (n == '"' || n == '\\' || n == '/') { i += 2; }
            else if (n == 'n' || n == 'r' || n == 't') { i += 2; continue; }
            else { i += 1; }
            if (chars >= max_chars) break;
            out[oc++] = n;
            ++chars;
            continue;
        }
        int step = (u >= 0xF0) ? 4 : (u >= 0xE0) ? 3 : (u >= 0xC0) ? 2 : 1;
        if (i + step > len) break;
        if (chars >= max_chars) break;
        for (int k = 0; k < step && oc < out_size - 1; ++k) out[oc++] = src[i + k];
        ++chars;
        i += step;
    }
    out[oc] = 0;
}

} // namespace

int hx_online_search(const char *keyword, OnlineSong *out, int max) {
    if (!keyword || !*keyword || !out || max <= 0) return -1;

    char url[1024];
    const std::string kw = url_encode(keyword);
    snprintf(url, sizeof(url),
             "https://music.163.com/api/search/get/web?csrf_token="
             "&s=%s&type=1&offset=0&total=true&limit=%d", kw.c_str(), max * 2);

    CURL *h = curl_easy_init();
    if (!h) return -1;
    std::string body;
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, append_cb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(h, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(h, CURLOPT_USERAGENT,
                     "Mozilla/5.0 (Linux; Android 14) AppleWebKit/537.36 "
                     "(KHTML, like Gecko) Chrome/120 Mobile Safari/537.36");
    curl_easy_setopt(h, CURLOPT_REFERER, "https://music.163.com/");
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    const CURLcode rc = curl_easy_perform(h);
    long http = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &http);
    curl_easy_cleanup(h);
    if (rc != CURLE_OK || http != 200 || body.empty()) return -2;

    if (getenv("HX_SEARCH_RAW")) {
        printf("%s\n", body.substr(0, 900).c_str());
        fflush(stdout);
    }
    const size_t songs_at = body.find("\"songs\"");
    if (songs_at == std::string::npos) return 0;

    // 结构：{"album":{...,"name":"晴天","id":260499608,...},"artists":[{"name":"RyaVocal",...}],
    //        ...,"name":"晴天 (原唱)","alias":[],"id":2668397359,"mark":...,"status":0}
    // 歌名和 id 都在对象末尾，专辑/歌手里也有同名字段，所以用 "mark" 作锚点反向定位。
    int count = 0;
    size_t scan = songs_at;
    while (count < max) {
        const size_t mark_at = body.find("\"mark\":", scan);
        if (mark_at == std::string::npos) break;

        // mark 前面紧挨着 "id":<数字>,
        size_t id_end = mark_at;
        while (id_end > 0 && (body[id_end - 1] == ',' || body[id_end - 1] == ' ')) --id_end;
        size_t id_start = id_end;
        while (id_start > 0 && isdigit((unsigned char)body[id_start - 1])) --id_start;
        if (id_start == id_end) { scan = mark_at + 7; continue; }
        const long long id = atoll(body.c_str() + id_start);
        // 确认是 "id": 而不是别的字段
        if (id_start < 7 || body.compare(id_start - 5, 5, "\"id\":") != 0) {
            scan = mark_at + 7;
            continue;
        }

        // 歌名：从 id 往前找最近的 "name":"
        out[count].id = id;
        out[count].name[0] = 0;
        out[count].artist[0] = 0;
        const size_t name_key = body.rfind("\"name\":\"", id_start);
        if (name_key != std::string::npos && name_key + 2000 > id_start) {
            const size_t s = name_key + 8;
            const size_t e = body.find('"', s);
            if (e != std::string::npos && e < id_start) {
                copy_utf8(body.c_str() + s, e - s, out[count].name, sizeof(out[count].name), 14);
            }
        }

        // 歌手：往前找 "artists":[，再往后取第一个 name
        const size_t art_key = body.rfind("\"artists\":[", id_start);
        if (art_key != std::string::npos && art_key + 3000 > id_start) {
            const size_t an = body.find("\"name\":\"", art_key);
            if (an != std::string::npos && an < id_start) {
                const size_t s2 = an + 8;
                const size_t e2 = body.find('"', s2);
                if (e2 != std::string::npos) {
                    copy_utf8(body.c_str() + s2, e2 - s2,
                              out[count].artist, sizeof(out[count].artist), 10);
                }
            }
        }

        ++count;
        scan = mark_at + 7;
    }
    return count;
}