#include "hx_lyric.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>
#include <curl/curl.h>

namespace {

struct Line {
    int  ms = 0;
    std::string text;
};

std::mutex        g_mu;
std::vector<Line> g_lines;
bool              g_loaded = false;

// [mm:ss.xx] 或 [mm:ss] 或 [hh:mm:ss.xx]
int parse_stamp(const char *p) {
    int h = 0, m = 0, s = 0, cs = 0;
    const char *c1 = strchr(p, ':');
    if (!c1) return -1;
    const char *c2 = strchr(c1 + 1, ':');
    if (c2) {
        h = atoi(std::string(p, c1 - p).c_str());
        m = atoi(std::string(c1 + 1, c2 - c1 - 1).c_str());
        p = c2 + 1;
    } else {
        m = atoi(std::string(p, c1 - p).c_str());
        p = c1 + 1;
    }
    s = atoi(p);
    const char *dot = strpbrk(p, ".:");
    if (dot) {
        const char *d = dot + 1;
        int scale = 100;
        cs = 0;
        while (*d >= '0' && *d <= '9') {
            cs += (*d - '0') * scale;
            scale /= 10;
            ++d;
        }
        if (scale == 100) cs = 0;
    }
    return ((h * 3600 + m * 60 + s) * 1000) + cs;
}

void copy_utf8(const char *src, char *out, int out_size, int max_chars) {
    if (!out || out_size <= 0) return;
    int oc = 0, chars = 0;
    for (size_t i = 0; src[i] && oc < out_size - 1; ) {
        const unsigned char u = (unsigned char)src[i];
        const int step = (u >= 0xF0) ? 4 : (u >= 0xE0) ? 3 : (u >= 0xC0) ? 2 : 1;
        if (chars >= max_chars) break;
        for (int k = 0; k < step && oc < out_size - 1 && src[i + k]; ++k) out[oc++] = src[i + k];
        ++chars;
        i += step;
    }
    out[oc] = 0;
}

} // namespace

void hx_lyric_clear(void) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_lines.clear();
    g_loaded = false;
}

void hx_lyric_set_lrc(const char *lrc_text) {
    std::vector<Line> out;
    if (lrc_text) {
        std::string text(lrc_text);
        size_t pos = 0;
        while (pos < text.size()) {
            size_t nl = text.find('\n', pos);
            if (nl == std::string::npos) nl = text.size();
            std::string line = text.substr(pos, nl - pos);
            pos = nl + 1;

            // 一行可能有多个时间戳：[00:01.00][00:05.00]歌词
            std::vector<int> stamps;
            size_t i = 0;
            while (i < line.size() && line[i] == '[') {
                const size_t close = line.find(']', i);
                if (close == std::string::npos) break;
                const std::string tag = line.substr(i + 1, close - i - 1);
                if (tag.empty()) break;
                // 跳过非时间标签（如 [ti:] [ar:]）
                if (!(tag[0] >= '0' && tag[0] <= '9')) { i = close + 1; continue; }
                const int ms = parse_stamp(tag.c_str());
                if (ms >= 0) stamps.push_back(ms);
                i = close + 1;
            }
            std::string content = i < line.size() ? line.substr(i) : std::string();
            while (!content.empty() && (content.back() == '\r' || content.back() == ' ')) content.pop_back();
            if (stamps.empty() || content.empty()) continue;
            for (int ms : stamps) {
                Line l;
                l.ms = ms;
                l.text = content;
                out.push_back(l);
            }
        }
        std::sort(out.begin(), out.end(), [](const Line &a, const Line &b) { return a.ms < b.ms; });
    }

    std::lock_guard<std::mutex> lk(g_mu);
    g_lines = std::move(out);
    g_loaded = !g_lines.empty();
}

int hx_lyric_loaded(void) {
    std::lock_guard<std::mutex> lk(g_mu);
    return g_loaded ? 1 : 0;
}

int hx_lyric_at(int pos_ms, char *cur, int cur_size,
                char *prev, int prev_size,
                char *next, int next_size) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_lines.empty()) return 0;

    int idx = -1;
    for (size_t i = 0; i < g_lines.size(); ++i) {
        if (g_lines[i].ms <= pos_ms) idx = (int)i;
        else break;
    }
    if (idx < 0) idx = 0;
    if (cur) copy_utf8(g_lines[idx].text.c_str(), cur, cur_size, 30);
    if (prev) {
        if (idx > 0) copy_utf8(g_lines[idx - 1].text.c_str(), prev, prev_size, 30);
        else if (prev_size > 0) prev[0] = 0;
    }
    if (next) {
        if ((size_t)idx + 1 < g_lines.size()) copy_utf8(g_lines[idx + 1].text.c_str(), next, next_size, 30);
        else if (next_size > 0) next[0] = 0;
    }
    return 1;
}

// ---------------- 自动加载 ----------------
namespace {

size_t curl_append(char *ptr, size_t size, size_t nmemb, void *ud) {
    static_cast<std::string *>(ud)->append(ptr, size * nmemb);
    return size * nmemb;
}

std::string http_get(const char *url) {
    CURL *h = curl_easy_init();
    std::string body;
    if (!h) return body;
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, curl_append);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 6L);
    curl_easy_setopt(h, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(h, CURLOPT_USERAGENT, "Mozilla/5.0 (Linux; Android 14)");
    curl_easy_setopt(h, CURLOPT_REFERER, "https://music.163.com/");
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_perform(h);
    curl_easy_cleanup(h);
    return body;
}

// 把 JSON 里的 \n 等还原
std::string json_unescape(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char n = s[++i];
            if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else if (n == 't') out.push_back('\t');
            else if (n == '"' || n == '\\' || n == '/') out.push_back(n);
            else if (n == 'u') { i += 4; }        // 简单丢弃 \uXXXX
            else out.push_back(n);
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

} // namespace

void hx_lyric_load_for(const char *audio_path, const char *netease_id) {
    hx_lyric_clear();
    if (!audio_path || !*audio_path) return;

    if (netease_id && *netease_id) {
        char url[256];
        snprintf(url, sizeof(url), "https://music.163.com/api/song/lyric?id=%s&lv=1", netease_id);
        const std::string body = http_get(url);
        const size_t p = body.find("\"lyric\":\"");
        if (p != std::string::npos) {
            const size_t s = p + 9;
            size_t e = s;
            while (e < body.size()) {                 // 找到未转义的结束引号
                if (body[e] == '"' && body[e - 1] != '\\') break;
                ++e;
            }
            if (e > s) {
                const std::string raw = json_unescape(body.substr(s, e - s));
                hx_lyric_set_lrc(raw.c_str());
                return;
            }
        }
        return;
    }

    // 本地：同名 .lrc
    std::string base(audio_path);
    const size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    const std::string lrc = base + ".lrc";
    FILE *fp = fopen(lrc.c_str(), "r");
    if (!fp) return;
    std::string text;
    char buf[1024];
    while (fgets(buf, sizeof(buf), fp)) text += buf;
    fclose(fp);
    if (!text.empty()) hx_lyric_set_lrc(text.c_str());
}