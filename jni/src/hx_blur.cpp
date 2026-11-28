#include "hx_blur.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

namespace {

const char *kCtrl = "/data/local/shenyu/.blur_ctl";
const char *kTmp  = "/data/local/shenyu/.blur_ctl.tmp";
const char *kDex  = "/data/local/shenyu/blur.dex";

pid_t g_pid = -1;

// 上一次写入的值，避免每帧都写文件
int  g_lx = -1, g_ly = -1, g_lw = -1, g_lh = -1, g_lr = -1;
bool g_lvis = false;

void write_ctrl(const char *text) {
    const int fd = open(kTmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return;
    const size_t len = strlen(text);
    if (write(fd, text, len) != (ssize_t)len) {
        close(fd);
        unlink(kTmp);
        return;
    }
    close(fd);
    rename(kTmp, kCtrl);      // 原子替换，读端不会看到半截内容
}

} // namespace

void hx_blur_start(void) {
    if (g_pid > 0 && kill(g_pid, 0) == 0) return;   // 已在运行

    // 先清掉可能残留的实例
    if (g_pid > 0) { kill(g_pid, SIGKILL); waitpid(g_pid, nullptr, WNOHANG); g_pid = -1; }

    const pid_t pid = fork();
    if (pid < 0) return;

    if (pid == 0) {
        // 子进程：拉起 Java 辅助
        const int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            // 保留 stdout/stderr，重定向到日志由外层负责
        }
        execl("/system/bin/app_process",
              "app_process",
              "-Djava.class.path=/data/local/shenyu/blur.dex",
              "/system/bin",
              "BlurWindow",
              (char *)nullptr);
        _exit(127);
    }

    g_pid = pid;
    printf("[blur] started pid=%d\n", (int)g_pid);
    fflush(stdout);
}

void hx_blur_set(int x, int y, int w, int h, int radius, bool visible) {
    if (x == g_lx && y == g_ly && w == g_lw && h == g_lh
        && radius == g_lr && visible == g_lvis) {
        return;
    }
    g_lx = x; g_ly = y; g_lw = w; g_lh = h; g_lr = radius; g_lvis = visible;

    if (!visible || w <= 0 || h <= 0) {
        write_ctrl("0 0 0 0 0 0\n");
        return;
    }
    if (radius < 1) radius = 1;
    if (radius > 150) radius = 150;          // 系统上限

    char buf[96];
    const int n = snprintf(buf, sizeof(buf), "%d %d %d %d %d 1\n", x, y, w, h, radius);
    if (n > 0) write_ctrl(buf);
}

void hx_blur_stop(void) {
    hx_blur_set(0, 0, 0, 0, 0, false);
    if (g_pid > 0) {
        kill(g_pid, SIGKILL);
        waitpid(g_pid, nullptr, WNOHANG);
        g_pid = -1;
    }
}
