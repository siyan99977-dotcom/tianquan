#include "hx_notify.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>

namespace {

std::mutex        g_mu;
HxNotif           g_notif{};
bool              g_has_new = false;
double            g_show_until = 0;      // steady clock 秒
long long         g_last_when = 0;       // 已经展示过的最大时间戳
std::atomic<bool> g_stop{false};
std::atomic<int>  g_screen_on{1};
std::thread       g_worker;

double now_sec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// 截断到 N 个 UTF-8 字符
void copy_utf8(const char *src, char *out, int out_size, int max_chars) {
    int oc = 0, chars = 0;
    for (size_t i = 0; src[i] && oc < out_size - 1; ) {
        const unsigned char u = (unsigned char)src[i];
        int step = (u >= 0xF0) ? 4 : (u >= 0xE0) ? 3 : (u >= 0xC0) ? 2 : 1;
        if (chars >= max_chars) break;
        for (int k = 0; k < step && oc < out_size - 1 && src[i + k]; ++k) out[oc++] = src[i + k];
        ++chars;
        i += step;
    }
    out[oc] = 0;
}

// 从 "android.title=String (xxx)" 里取括号内的内容
std::string paren_value(const std::string &line, const char *key) {
    const size_t k = line.find(key);
    if (k == std::string::npos) return std::string();
    const size_t open = line.find('(', k);
    if (open == std::string::npos) return std::string();
    const size_t close = line.rfind(')');
    if (close == std::string::npos || close <= open) return std::string();
    return line.substr(open + 1, close - open - 1);
}

bool excluded_pkg(const std::string &pkg) {
    if (pkg.empty()) return true;
    if (pkg == "android") return true;
    if (pkg.find("systemui") != std::string::npos) return true;
    if (pkg.find("com.android.launcher") != std::string::npos) return true;
    return false;
}

struct Parsed {
    std::string pkg, title, text, first_line;
    long long when = 0;
};

// 解析一次 dump，返回时间戳最大的一条
Parsed parse_once() {
    static const char *kCmd =
        "dumpsys notification --noredact 2>/dev/null | grep -E "
        "'NotificationRecord\\(|android\\.title=|android\\.text=String|^ *\\[[0-9]+\\] |when='";

    FILE *fp = popen(kCmd, "r");
    Parsed best;
    if (!fp) return best;

    char buf[1024];
    Parsed cur;
    bool have = false;

    auto flush = [&]() {
        if (!have) return;
        if (!excluded_pkg(cur.pkg) && cur.when > best.when && !cur.title.empty()) {
            best = cur;
        }
        cur = Parsed{};
        have = false;
    };

    while (fgets(buf, sizeof(buf), fp)) {
        std::string line(buf);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();

        if (line.find("NotificationRecord(") != std::string::npos) {
            flush();
            have = true;
            const size_t p = line.find("pkg=");
            if (p != std::string::npos) {
                size_t e = line.find_first_of(" \n", p + 4);
                cur.pkg = line.substr(p + 4, (e == std::string::npos ? line.size() : e) - p - 4);
            }
            continue;
        }
        if (!have) continue;

        if (line.find("when=") != std::string::npos) {
            const size_t p = line.find("when=");
            cur.when = atoll(line.c_str() + p + 5);
        } else if (line.find("android.title=") != std::string::npos) {
            cur.title = paren_value(line, "android.title=");
        } else if (line.find("android.text=String") != std::string::npos) {
            cur.text = paren_value(line, "android.text=");
        } else {
            // "[0] xxx" 兜底文本
            const size_t b = line.find('[');
            if (b != std::string::npos && line.find("] ", b) != std::string::npos && cur.first_line.empty()) {
                const size_t e = line.find("] ", b);
                cur.first_line = line.substr(e + 2);
            }
        }
    }
    flush();
    pclose(fp);
    return best;
}

// 熄屏检测：DPMS / actual_brightness 在这台机器上都不翻转，只能读 power 服务
void poll_screen() {
    FILE *p = popen("dumpsys power 2>/dev/null | grep -m1 mWakefulness=", "r");
    if (!p) return;
    char line[160] = {};
    if (fgets(line, sizeof(line), p)) {
        g_screen_on.store(strstr(line, "Awake") ? 1 : 0);
    }
    pclose(p);
}

void worker() {
    while (!g_stop.load()) {
        poll_screen();
        // 熄屏时没必要再拉通知（省一次 dumpsys）
        if (!g_screen_on.load()) {
            for (int i = 0; i < 25 && !g_stop.load(); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        const Parsed p = parse_once();
        if (p.when > 0) {
            std::lock_guard<std::mutex> lk(g_mu);
            if (p.when > g_last_when) {
                g_last_when = p.when;
                snprintf(g_notif.pkg, sizeof(g_notif.pkg), "%s", p.pkg.c_str());
                copy_utf8(p.title.c_str(), g_notif.title, sizeof(g_notif.title), 12);
                const std::string body = p.text.empty() ? p.first_line : p.text;
                copy_utf8(body.c_str(), g_notif.text, sizeof(g_notif.text), 20);
                g_notif.when = p.when;
                g_show_until = now_sec() + 4.5;
                g_has_new = true;
            }
        }
        for (int i = 0; i < 35 && !g_stop.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

} // namespace

void hx_notify_start(void) {
    if (g_worker.joinable()) return;
    g_stop.store(false);
    g_worker = std::thread(worker);
}

int hx_screen_on(void) { return g_screen_on.load(); }

int hx_notify_active(HxNotif *out, float *remaining) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_has_new) return 0;
    const double left = g_show_until - now_sec();
    if (left <= 0) { g_has_new = false; return 0; }
    if (out) *out = g_notif;
    if (remaining) *remaining = (float)left;
    return 1;
}

void hx_notify_dismiss(void) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_has_new = false;
    g_show_until = 0;
}
