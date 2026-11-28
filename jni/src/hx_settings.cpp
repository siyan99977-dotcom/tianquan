#include "hx_settings.h"

#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

namespace {

const char *kPath = "/data/local/shenyu/settings.conf";

std::mutex               g_mu;
std::map<std::string, int> g_values;
long long                g_mtime = 0;
long long                g_last_check = 0;

// 默认值：全部开启
const struct { const char *key; int def; } kDefaults[] = {
    {"notify",   1},   // 通知上岛
    {"weather",  1},   // 天气
    {"privacy",  1},   // 隐私指示灯（红/绿点）
    {"lock",     1},   // 亮屏后需长按解锁
    {"screenshot", 1}, // 音量下+电源 截图手势
    {"music",    1},   // 音乐模块
    {"blur",     0},   // 面板背景模糊（系统级，默认关）
    {"guard",    0},   // 触摸隔离（默认关：曾导致输入锁死）
};
constexpr int kDefaultCount = sizeof(kDefaults) / sizeof(kDefaults[0]);

long long now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

long long file_mtime() {
    struct stat sb {};
    if (stat(kPath, &sb) != 0) return 0;
    return (long long)sb.st_mtime * 1000 + (long long)sb.st_size;
}

void apply_defaults_locked() {
    g_values.clear();
    for (int i = 0; i < kDefaultCount; ++i) g_values[kDefaults[i].key] = kDefaults[i].def;
}

void load_locked() {
    apply_defaults_locked();
    FILE *fp = fopen(kPath, "r");
    if (!fp) return;
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        std::string k = line;
        while (!k.empty() && (k.back() == ' ' || k.back() == '\r' || k.back() == '\n')) k.pop_back();
        const int v = atoi(eq + 1);
        if (!k.empty()) g_values[k] = v;
    }
    fclose(fp);
    g_mtime = file_mtime();
}

void save_locked() {
    FILE *fp = fopen(kPath, "w");
    if (!fp) return;
    for (auto &kv : g_values) fprintf(fp, "%s=%d\n", kv.first.c_str(), kv.second);
    fclose(fp);
    chmod(kPath, 0644);
    g_mtime = file_mtime();
}

} // namespace

void hx_settings_init(void) {
    std::lock_guard<std::mutex> lk(g_mu);
    load_locked();
    if (file_mtime() == 0) save_locked();   // 首次生成默认配置
}

void hx_settings_tick(void) {
    const long long t = now_ms();
    if (t - g_last_check < 800) return;
    g_last_check = t;

    const long long m = file_mtime();
    if (m == g_mtime) return;
    std::lock_guard<std::mutex> lk(g_mu);
    load_locked();
}

int hx_settings_get(const char *key, int def) {
    if (!key) return def;
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_values.find(key);
    return (it == g_values.end()) ? def : it->second;
}

int hx_settings_set(const char *key, int value) {
    if (!key) return -1;
    std::lock_guard<std::mutex> lk(g_mu);
    g_values[key] = value ? 1 : 0;
    save_locked();
    return 0;
}

int hx_settings_dump(char *out, int out_size) {
    if (!out || out_size <= 0) return 0;
    std::lock_guard<std::mutex> lk(g_mu);
    int n = 0;
    for (auto &kv : g_values) {
        n += snprintf(out + n, out_size - n, "%s=%d\n", kv.first.c_str(), kv.second);
        if (n >= out_size - 1) break;
    }
    return n;
}
