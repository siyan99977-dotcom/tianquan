#include "hx_sys.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>

namespace {

const char *kCapacity = "/sys/class/power_supply/battery/capacity";
const char *kStatus   = "/sys/class/power_supply/battery/status";

// 缓存 2 秒，避免每帧都读
int   g_cap = -1;
int   g_chg = 0;
long  g_last_check = 0;

long now_sec_cached() {
    static long last = 0;
    static int64_t mono = 0;
    (void)last;
    ++mono;
    return mono;
}

void refresh() {
    FILE *fp = fopen(kCapacity, "r");
    if (fp) {
        char buf[32] = {};
        if (fgets(buf, sizeof(buf), fp)) g_cap = atoi(buf);
        fclose(fp);
    }
    fp = fopen(kStatus, "r");
    if (fp) {
        char buf[64] = {};
        if (fgets(buf, sizeof(buf), fp)) {
            g_chg = (strstr(buf, "Charging") || strstr(buf, "Full")) ? 1 : 0;
        }
        fclose(fp);
    }
}

// 用帧计数做节流（每帧调用 refresh 太浪费）
int g_frame = 0;

void maybe_refresh() {
    if (++g_frame >= 120) {     // 约 2 秒（20~60fps）
        g_frame = 0;
        refresh();
    }
}

} // namespace

int hx_battery_capacity(void) {
    maybe_refresh();
    return g_cap;
}

int hx_battery_charging(void) {
    maybe_refresh();
    return g_chg;
}
