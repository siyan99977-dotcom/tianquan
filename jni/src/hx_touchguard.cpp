#include "hx_touchguard.h"

#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <vector>

#include "TouchHelperA.h"

namespace {

std::vector<int> g_fds;
bool             g_grabbed = false;
bool             g_block_pending = false;
long long        g_block_since = 0;
long long        g_last_evt = 0;

// 抓取前留一点缓冲：打开面板那一下的 DOWN/UP 需要完整走完，
// 否则底层应用会收到 DOWN 收不到 UP，卡在按下状态。
constexpr int  kGrabDelayMs  = 260;
// 安全网：抓着超过这么久没有任何触摸事件，强制放开。
constexpr long long kWatchdogMs = 10000;

long long now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void release_all(const char *why) {
    for (int fd : g_fds) ioctl(fd, EVIOCGRAB, 0);
    g_grabbed = false;
    g_block_pending = false;
    if (why) {
        printf("[guard] release (%s)\n", why);
        fflush(stdout);
    }
}

} // namespace

void hx_touchguard_init(void) {
    // 触摸模块每次收到事件都会回调，借机拿到它正在读的设备 fd。
    // 关键：必须用同一个 fd 去 grab，否则自己的触摸也会断掉。
    Touch::SetCallBack([](std::vector<Touch::Device> *devs) {
        if (!devs) return;
        g_last_evt = now_ms();
        g_fds.clear();
        for (auto &d : *devs) {
            if (d.fd > 0) g_fds.push_back(d.fd);
        }
    });
}

void hx_touchguard_set(bool block) {
    if (g_fds.empty()) return;          // 还没拿到设备，下一帧再试

    if (block) {
        if (g_grabbed || g_block_pending) return;
        g_block_pending = true;
        g_block_since = now_ms();
        if (g_last_evt == 0) g_last_evt = g_block_since;
        return;
    }

    if (g_grabbed || g_block_pending) release_all(nullptr);
}

void hx_touchguard_tick(void) {
    const long long t = now_ms();

    if (g_grabbed) {
        // 超时保护：面板状态异常时不能把系统输入锁死
        if (t - g_last_evt > kWatchdogMs) {
            release_all("watchdog");
        }
        return;
    }

    if (!g_block_pending || g_fds.empty()) return;
    if (t - g_block_since >= kGrabDelayMs) {
        for (int fd : g_fds) ioctl(fd, EVIOCGRAB, 1);
        g_grabbed = true;
        g_last_evt = t;
        printf("[guard] grab (%zu dev)\n", g_fds.size());
        fflush(stdout);
    }
}
