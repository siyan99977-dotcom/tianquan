#include "hx_weather.h"

#include <curl/curl.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <sys/stat.h>

namespace {

constexpr int kRefreshSec = 30 * 60;      // 30 分钟
const char *kCachePath = "/data/local/shenyu/.weather_cache";

std::mutex      g_mu;
std::string     g_text;                    // "26° 多云"
long long       g_fetched_at = 0;          // unix 秒
double          g_lat = 0, g_lon = 0;
bool            g_has_fixed = false;       // 用户手动指定了坐标
std::atomic<bool> g_started{false};

size_t append_cb(char *ptr, size_t size, size_t nmemb, void *ud) {
    static_cast<std::string *>(ud)->append(ptr, size * nmemb);
    return size * nmemb;
}

std::string http_get(const std::string &url, long timeout) {
    CURL *h = curl_easy_init();
    std::string body;
    if (!h) return body;
    curl_easy_setopt(h, CURLOPT_URL, url.c_str());
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, append_cb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 6L);
    curl_easy_setopt(h, CURLOPT_TIMEOUT, timeout);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(h, CURLOPT_USERAGENT, "shenyu-island/1.0");
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_perform(h);
    curl_easy_cleanup(h);
    return body;
}

// 从系统定位读最后已知坐标
bool locate_from_system(double *lat, double *lon) {
    FILE *fp = popen("dumpsys location 2>/dev/null | grep -m1 'last location=Location\\['", "r");
    if (!fp) return false;
    char line[1024] = {};
    bool ok = false;
    if (fgets(line, sizeof(line), fp)) {
        const char *br = strchr(line, '[');
        if (br) {
            double a = 0, b = 0;
            if (sscanf(br + 1, "%*s %lf,%lf", &a, &b) == 2 || sscanf(br + 1, "%lf,%lf", &a, &b) == 2) {
                if (a > -90 && a < 90 && b > -180 && b < 180 && (a != 0 || b != 0)) {
                    *lat = a;
                    *lon = b;
                    ok = true;
                }
            }
        }
    }
    pclose(fp);
    return ok;
}

// 退路：IP 定位（免费、无需 key）
bool locate_from_ip(double *lat, double *lon) {
    const std::string body = http_get("http://ip-api.com/json/?fields=lat,lon,status", 6000);
    const size_t p = body.find("\"lat\":");
    const size_t q = body.find("\"lon\":");
    if (p == std::string::npos || q == std::string::npos) return false;
    const double a = atof(body.c_str() + p + 6);
    const double b = atof(body.c_str() + q + 6);
    if (a == 0 && b == 0) return false;
    *lat = a;
    *lon = b;
    return true;
}

const char *wmo_desc(int code) {
    if (code == 0) return "晴";
    if (code == 1) return "晴间多云";
    if (code == 2) return "多云";
    if (code == 3) return "阴";
    if (code == 45 || code == 48) return "雾";
    if (code >= 51 && code <= 57) return "毛毛雨";
    if (code >= 61 && code <= 67) return "雨";
    if (code >= 71 && code <= 77) return "雪";
    if (code >= 80 && code <= 82) return "阵雨";
    if (code >= 85 && code <= 86) return "阵雪";
    if (code >= 95) return "雷雨";
    return "多云";
}

bool fetch_weather(double lat, double lon, std::string *out) {
    char url[512];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,weather_code", lat, lon);
    const std::string body = http_get(url, 8000);
    if (body.empty()) return false;

    // 必须从 "current":{ 之后找：前面还有一个 "current_units" 对象，
    // 里面的 temperature_2m 是字符串 "°C"，会解析成 0。
    size_t from = body.find("\"current\":{");
    if (from == std::string::npos) from = 0;
    const size_t tp = body.find("\"temperature_2m\":", from);
    const size_t cp = body.find("\"weather_code\":", from);
    if (tp == std::string::npos || cp == std::string::npos) return false;

    const double temp = atof(body.c_str() + tp + 17);
    const int code = atoi(body.c_str() + cp + 15);

    char buf[64];
    snprintf(buf, sizeof(buf), "%d° %s", (int)(temp + (temp >= 0 ? 0.5 : -0.5)), wmo_desc(code));
    *out = buf;
    return true;
}

void save_cache(const std::string &text) {
    FILE *fp = fopen(kCachePath, "w");
    if (!fp) return;
    fprintf(fp, "%lld\n%s\n", (long long)time(nullptr), text.c_str());
    fclose(fp);
    chmod(kCachePath, 0644);
}

bool load_cache(std::string *text, long long *when) {
    FILE *fp = fopen(kCachePath, "r");
    if (!fp) return false;
    char line1[64] = {}, line2[256] = {};
    bool ok = fgets(line1, sizeof(line1), fp) && fgets(line2, sizeof(line2), fp);
    fclose(fp);
    if (!ok) return false;
    *when = atoll(line1);
    *text = line2;
    while (!text->empty() && (text->back() == '\n' || text->back() == '\r')) text->pop_back();
    return !text->empty();
}

void worker() {
    // 先读缓存，立刻有内容可显示
    {
        std::string t;
        long long when = 0;
        if (load_cache(&t, &when)) {
            std::lock_guard<std::mutex> lk(g_mu);
            g_text = t;
            g_fetched_at = when;
        }
    }

    for (;;) {
        double lat = 0, lon = 0;
        bool have = false;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            if (g_has_fixed) { lat = g_lat; lon = g_lon; have = true; }
        }
        if (!have) have = locate_from_system(&lat, &lon);
        if (!have) have = locate_from_ip(&lat, &lon);


        if (have) {
            std::string text;
            if (fetch_weather(lat, lon, &text)) {
                {
                    std::lock_guard<std::mutex> lk(g_mu);
                    g_text = text;
                    g_fetched_at = (long long)time(nullptr);
                    g_lat = lat;
                    g_lon = lon;
                }
                save_cache(text);
            }
        }
        std::this_thread::sleep_for(std::chrono::seconds(kRefreshSec));
    }
}

} // namespace

void hx_weather_start(void) {
    if (g_started.exchange(true)) return;
    std::thread(worker).detach();
}

void hx_weather_set_location(double lat, double lon, const char *name) {
    (void)name;
    std::lock_guard<std::mutex> lk(g_mu);
    g_lat = lat;
    g_lon = lon;
    g_has_fixed = true;
}

int hx_weather_text(char *out, int out_size) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_text.empty() || !out || out_size <= 0) return 0;
    snprintf(out, out_size, "%s", g_text.c_str());
    return 1;
}
