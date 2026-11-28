#include "hx_keys.h"
#include "hx_settings.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

extern "C" int hx_act_screenshot(char *out, int out_size);

namespace {

std::atomic<bool> g_started{false};

// 测试某个 event 设备是否支持指定按键
bool has_key(int fd, int code) {
    unsigned long bits[((KEY_MAX + 1) + 8 * sizeof(long) - 1) / (8 * sizeof(long))] = {};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0) return false;
    return (bits[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long)))) & 1UL;
}

int open_device(const char *path, bool need_power) {
    const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;
    const bool has_vol_down = has_key(fd, KEY_VOLUMEDOWN);
    const bool has_power = has_key(fd, KEY_POWER);
    const bool ok = need_power ? (has_power && has_vol_down) : (has_vol_down || has_power);
    if (!ok) {
        close(fd);
        return -1;
    }
    return fd;
}

long long now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void worker() {
    // 找出支持音量下 / 电源的输入设备
    std::vector<int> fds;
    DIR *d = opendir("/dev/input");
    if (d) {
        struct dirent *e = nullptr;
        while ((e = readdir(d)) != nullptr) {
            if (strncmp(e->d_name, "event", 5) != 0) continue;
            char path[128];
            snprintf(path, sizeof(path), "/dev/input/%s", e->d_name);
            const int fd = open_device(path, false);
            if (fd >= 0) fds.push_back(fd);
        }
        closedir(d);
    }
    if (fds.empty()) return;

    long long vol_down_at = 0;
    long long last_shot = 0;

    for (;;) {
        bool did = false;
        for (int fd : fds) {
            struct input_event ev;
            while (read(fd, &ev, sizeof(ev)) == sizeof(ev)) {
                did = true;
                if (ev.type != EV_KEY) continue;
                if (ev.code == KEY_VOLUMEDOWN && ev.value == 1) {
                    vol_down_at = now_ms();
                } else if (ev.code == KEY_POWER && ev.value == 1) {
                    const long long t = now_ms();
                    // 300ms 内先后按下 -> 认为是一次截图手势
                    if (hx_settings_get("screenshot", 1) && vol_down_at > 0 && t - vol_down_at < 300 && t - last_shot > 1500) {
                        last_shot = t;
                        char path[256] = {};
                        hx_act_screenshot(path, sizeof(path));
                    }
                }
            }
        }
        if (!did) {
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
    }
}

} // namespace

void hx_keys_start(void) {
    if (g_started.exchange(true)) return;
    std::thread(worker).detach();
}
