// 快捷动作：手电筒 / 亮度 / 截屏 / 音量
// 纯本地 sysfs + 系统命令，不联网、不需要额外权限（进程以 root 运行）。

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
#include <sys/types.h>

#include <android/log.h>
#include <atomic>

namespace {

int read_int(const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    char buf[32] = {};
    const ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return -1;
    return atoi(buf);
}

bool write_int(const char *path, int value) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char buf[24];
    const int n = snprintf(buf, sizeof(buf), "%d", value);
    const ssize_t w = write(fd, buf, n);
    close(fd);
    return w == n;
}

bool exists(const char *path) {
    struct stat sb {};
    return lstat(path, &sb) == 0;
}

// 跑一条系统命令，返回退出码；-1 表示 fork 失败
int run(const char *const argv[]) {
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        const int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); }
        execv(argv[0], const_cast<char *const *>(argv));
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// 带超时的命令执行，避免子进程卡死把 UI 线程拖住
int run_timeout(const char *const argv[], int seconds) {
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        const int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); }
        execv(argv[0], const_cast<char *const *>(argv));
        _exit(127);
    }
    for (int i = 0; i < seconds * 100; ++i) {
        int status = 0;
        const pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        if (r < 0) return -1;
        usleep(10000);
    }
    kill(pid, SIGKILL);
    waitpid(pid, nullptr, 0);
    return -1;
}

// Camera2 手电筒。
// 关键：torch 状态绑在调用进程的生命周期上，进程一退灯就灭。
// 所以开灯时启动一个常驻的 TorchMain hold 进程，关灯时把它杀掉。
pid_t g_torch_pid = 0;
const char *kTorchOut = "/data/local/shenyu/.torch_out";

int camera_torch_hold() {
    if (g_torch_pid > 0 && kill(g_torch_pid, 0) == 0) return 0;   // 已经开着
    // 清掉可能残留的旧 hold 进程，避免多个进程抢同一个闪光灯
    {
        const char *argv[] = {"/system/bin/pkill", "-f", "TorchMain hold", nullptr};
        run_timeout(argv, 2);
    }
    unlink(kTorchOut);
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        setsid();
        const int fd = open(kTorchOut, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); }
        execl("/system/bin/app_process", "app_process",
              "-Djava.class.path=/data/local/shenyu/torch.dex",
              "/system/bin", "TorchMain", "hold", (char *)nullptr);
        _exit(127);
    }
    // 等它把灯点亮（最多 2.5 秒）
    for (int i = 0; i < 250; ++i) {
        int fd = open(kTorchOut, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            char buf[64] = {};
            const ssize_t n = read(fd, buf, sizeof(buf) - 1);
            close(fd);
            if (n > 0 && strstr(buf, "torch=1")) { g_torch_pid = pid; return 0; }
        }
        usleep(10000);
    }
    kill(pid, SIGKILL);
    return -1;
}

int camera_torch_release() {
    if (g_torch_pid > 0) {
        kill(g_torch_pid, SIGKILL);
        g_torch_pid = 0;
    }
    unlink(kTorchOut);
    return 0;
}

// 唤起媒体扫描，否则文件系统里有、相册里看不到
void media_scan(const char *path) {
    char uri[300];
    snprintf(uri, sizeof(uri), "file://%s", path);
    const char *argv[] = {
        "/system/bin/am", "broadcast",
        "-a", "android.intent.action.MEDIA_SCANNER_SCAN_FILE",
        "-d", uri, nullptr,
    };
    run(argv);
}

// 真正发光的是 torch_*（v4l2 flash）；switch_* 只是门控。
// 实测 NX769J：只写 switch_0 不会亮，必须先开 switch 再写 torch。
const char *kTorchNodes[] = {
    "/sys/class/leds/led:torch_0/brightness",
    "/sys/class/leds/led:torch_1/brightness",
    "/sys/class/leds/led:torch_2/brightness",
    "/sys/class/leds/led:torch_3/brightness",
    "/sys/class/leds/led:flash_0/brightness",
    "/sys/class/leds/led:flash_1/brightness",
};
const char *kTorchSwitches[] = {
    "/sys/class/leds/led:switch_0/brightness",
    "/sys/class/leds/led:switch_1/brightness",
};
constexpr int kTorchNodeCount = sizeof(kTorchNodes) / sizeof(kTorchNodes[0]);
constexpr int kTorchSwitchCount = sizeof(kTorchSwitches) / sizeof(kTorchSwitches[0]);

const char *torch_node() {
    for (int i = 0; i < kTorchNodeCount; ++i)
        if (exists(kTorchNodes[i])) return kTorchNodes[i];
    return nullptr;
}

void torch_switch_set(int value) {
    for (int i = 0; i < kTorchSwitchCount; ++i)
        if (exists(kTorchSwitches[i])) write_int(kTorchSwitches[i], value);
}

std::atomic<int> g_torch_state{-1};   // -1 未知, 0 关, 1 开

const char *kBacklight = "/sys/class/backlight/panel0-backlight/brightness";
const char *kBacklightMax = "/sys/class/backlight/panel0-backlight/max_brightness";

} // namespace

// ---------------- 手电筒 ----------------
// 返回 1 = 已开，0 = 已关，-1 = 失败
// 主通路：Camera2 的 setTorchMode（app_process + torch.dex）。
// 这条路真的会点亮；直接写 sysfs 在这台机器上会被相机 HAL 挡住。
extern "C" int hx_act_torch_state();

extern "C" int hx_act_torch() {
    const bool want_on = (hx_act_torch_state() != 1);

    if (want_on) {
        if (camera_torch_hold() == 0) {
            g_torch_state.store(1);
            return 1;
        }
    } else {
        camera_torch_release();
        g_torch_state.store(0);
        return 0;
    }

    // 兜底：sysfs（部分机型可用）
    const char *node = torch_node();
    if (!node) return -1;
    if (want_on) {
        torch_switch_set(1);
        int maxv = read_int("/sys/class/leds/led:torch_0/max_brightness");
        if (maxv <= 0) maxv = 500;
        write_int(node, maxv / 2 > 0 ? maxv / 2 : 1);
    } else {
        write_int(node, 0);
        torch_switch_set(0);
    }
    const int now = read_int(node);
    if (now < 0) return -1;
    g_torch_state.store(now > 0 ? 1 : 0);
    return now > 0 ? 1 : 0;
}

extern "C" int hx_act_torch_state() {
    // 以「常驻点灯进程是否还活着」为准，其次看 sysfs
    if (g_torch_pid > 0 && kill(g_torch_pid, 0) == 0) return 1;
    const char *node = torch_node();
    if (node) {
        const int v = read_int(node);
        if (v > 0) return 1;
    }
    return 0;
}
// ---------------- 亮度 ----------------
// delta > 0 变亮，< 0 变暗。返回新的百分比(0-100)，-1 失败
extern "C" int hx_act_brightness(int delta) {
    const int maxv = read_int(kBacklightMax);
    const int curv = read_int(kBacklight);
    if (curv < 0) return -1;
    const int maxv_ok = (maxv > 0) ? maxv : 2047;
    int step = maxv_ok / 10;
    if (step < 1) step = 1;
    int next = curv + (delta > 0 ? step : -step);
    if (next < 1) next = 1;
    if (next > maxv_ok) next = maxv_ok;
    if (!write_int(kBacklight, next)) return -1;
    return (next * 100) / maxv_ok;
}

// ---------------- 音量 ----------------
// 用系统按键事件，最稳、且会弹出系统音量条
extern "C" int hx_act_volume(int delta) {
    const char *argv[4];
    argv[0] = "/system/bin/input";
    argv[1] = "keyevent";
    argv[2] = (delta > 0) ? "24" : "25";
    argv[3] = nullptr;
    return run(argv) == 0 ? 0 : -1;
}

// ---------------- 截屏 ----------------
// 返回 0 成功；out 里是文件路径。写完后触发媒体扫描，相册才看得到。
extern "C" int hx_act_screenshot(char *out, int out_size) {
    if (!out || out_size <= 0) return -1;
    out[0] = 0;

    char dir[160];
    char path[320];

    // 优先存到相册目录
    snprintf(dir, sizeof(dir), "/sdcard/Pictures");
    if (!exists(dir) || access(dir, W_OK) != 0) {
        snprintf(dir, sizeof(dir), "/sdcard/DCIM/Screenshots");
        mkdir("/sdcard/DCIM", 0775);
        mkdir(dir, 0775);
    }

    bool ok = false;
    for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
        if (attempt == 1) {   // 回退到内部目录
            snprintf(dir, sizeof(dir), "/data/local/shenyu/shots");
            mkdir(dir, 0755);
        }
        snprintf(path, sizeof(path), "%s/shenyu_%ld.png", dir, (long)time(nullptr));
        const char *argv[] = {"/system/bin/screencap", "-p", path, nullptr};
        ok = (run(argv) == 0) && exists(path);
    }
    if (!ok) return -1;

    media_scan(path);            // 让相册立即可见
    snprintf(out, out_size, "%s", path);
    return 0;
}
