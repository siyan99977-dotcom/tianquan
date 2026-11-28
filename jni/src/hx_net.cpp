#include "hx_net.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <cstdio>

namespace {

// 阿里公共 DNS，稳定且国内可达
constexpr const char *kHost = "223.5.5.5";
constexpr int         kPort = 443;
constexpr int         kTimeoutMs = 1200;

std::atomic<int>  g_latency{-1};
std::atomic<bool> g_started{false};

long long now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int measure_once() {
    const int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;

    const int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(kPort);
    if (inet_pton(AF_INET, kHost, &addr.sin_addr) != 1) {
        close(fd);
        return -1;
    }

    const long long t0 = now_ms();
    const int rc = connect(fd, (sockaddr *)&addr, sizeof(addr));
    if (rc == 0) {
        close(fd);
        return (int)(now_ms() - t0);
    }
    if (errno != EINPROGRESS) {
        close(fd);
        return -1;
    }

    fd_set wfds, efds;
    FD_ZERO(&wfds);
    FD_ZERO(&efds);
    FD_SET(fd, &wfds);
    FD_SET(fd, &efds);
    timeval tv{};
    tv.tv_sec = kTimeoutMs / 1000;
    tv.tv_usec = (kTimeoutMs % 1000) * 1000;   // 必须 < 1000000，否则 select 返回 EINVAL

    const int sel = select(fd + 1, nullptr, &wfds, &efds, &tv);
    int result = -1;
    if (sel > 0) {
        // 只看 SO_ERROR：select 返回后 efds 的语义各家实现不一致，
        // 之前用 !FD_ISSET(efds) 判断会把成功的情况也当成失败。
        int err = 0;
        socklen_t len = sizeof(err);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) {
            result = (int)(now_ms() - t0);
        }
    }
    close(fd);
    return result;
}

void worker() {
    int n = 0;
    while (true) {
        const int ms = measure_once();
        (void)n;
        g_latency.store(ms);
        std::this_thread::sleep_for(std::chrono::milliseconds(ms < 0 ? 3000 : 5000));
    }
}

} // namespace

int hx_net_probe(char *err, int err_size) {
    if (err && err_size) err[0] = 0;
    const int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) { if (err) snprintf(err, err_size, "socket fail errno=%d", errno); return -1; }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(kPort);
    if (inet_pton(AF_INET, kHost, &addr.sin_addr) != 1) {
        if (err) snprintf(err, err_size, "inet_pton fail");
        close(fd); return -1;
    }
    const int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    long long t0 = now_ms();
    int rc = connect(fd, (sockaddr *)&addr, sizeof(addr));
    if (rc == 0) { close(fd); return (int)(now_ms() - t0); }
    const int ce = errno;
    if (ce != EINPROGRESS) {
        if (err) snprintf(err, err_size, "connect fail errno=%d", ce);
        close(fd); return -1;
    }
    fd_set wfds, efds;
    FD_ZERO(&wfds); FD_ZERO(&efds);
    FD_SET(fd, &wfds); FD_SET(fd, &efds);
    timeval tv{}; tv.tv_sec = 1; tv.tv_usec = 200000;
    const int sel = select(fd + 1, nullptr, &wfds, &efds, &tv);
    int soerr = 0; socklen_t sl = sizeof(soerr);
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl);
    if (err) snprintf(err, err_size, "sel=%d so_error=%d errno=%d", sel, soerr, errno);
    int result = -1;
    if (sel > 0 && FD_ISSET(fd, &wfds) && soerr == 0) result = (int)(now_ms() - t0);
    close(fd);
    return result;
}

void hx_net_start(void) {
    if (g_started.exchange(true)) return;
    std::thread(worker).detach();
}

int hx_net_latency(void) {
    return g_latency.load();
}

// ---------------- 网络吞吐 ----------------
// 读 /proc/net/dev 的字节总计，和上一次采样做差算速率
long long hx_net_speed_bps(void) {
    static long long last_bytes = -1;
    static long long last_ms = 0;
    static long long last_rate = 0;
    static long long last_calc = 0;
    static long long cached = 0;

    // 至少间隔 1 秒才重新计算，避免每帧刷新导致数字乱跳
    const long long now0 = now_ms();
    if (last_calc != 0 && now0 - last_calc < 1000) return cached;
    last_calc = now0;

    FILE *fp = fopen("/proc/net/dev", "r");
    if (!fp) return last_rate;

    long long total = 0;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        const char *colon = strchr(line, ':');
        if (!colon) continue;
        // 跳过 lo
        if (strstr(line, "lo:") && strstr(line, "lo:") < colon) continue;
        const char *p = colon + 1;
        long long v[16] = {};
        int n = 0;
        char *end = nullptr;
        while (n < 16) {
            v[n] = strtoll(p, &end, 10);
            if (end == p) break;
            p = end;
            ++n;
        }
        if (n >= 9) total += v[0] + v[8];   // rx bytes + tx bytes
    }
    fclose(fp);

    const long long now = now_ms();
    if (last_bytes >= 0 && now > last_ms) {
        const long long dbytes = total - last_bytes;
        const long long dms = now - last_ms;
        if (dbytes >= 0 && dms > 0) last_rate = dbytes * 1000 / dms;
    }
    last_bytes = total;
    last_ms = now;
    cached = last_rate;
    return cached;
}