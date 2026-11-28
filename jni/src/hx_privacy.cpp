#include "hx_privacy.h"

#include <dirent.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {

std::atomic<int>  g_state{0};
std::atomic<bool> g_started{false};

// cameraserver / camera provider 会常驻持有 /dev/video*，必须排除，
// 否则指示灯永远红着。
bool is_camera_service(const char *comm) {
    if (strstr(comm, "camera")) return true;
    if (strstr(comm, "provider") && strstr(comm, "camera")) return true;
    return false;
}

// 用 exe 链接判断身份：comm 会被 binder 线程改名，不可靠
void read_comm(const char *pid, char *out, int out_size) {
    out[0] = 0;
    char path[128];
    snprintf(path, sizeof(path), "/proc/%s/exe", pid);
    const ssize_t n = readlink(path, out, out_size - 1);
    if (n <= 0) {
        out[0] = 0;
        return;
    }
    out[n] = 0;
    // 退路：可执行文件也拿不到时再看 comm
    if (out[0] == 0) {
        snprintf(path, sizeof(path), "/proc/%s/comm", pid);
        FILE *fp = fopen(path, "r");
        if (!fp) return;
        if (fgets(out, out_size, fp)) {
            size_t k = strlen(out);
            while (k > 0 && (out[k - 1] == '\n' || out[k - 1] == '\r')) out[--k] = 0;
        }
        fclose(fp);
    }
}

// 摄像头：cameraserver 常驻持有 /dev/video，只能问相机服务当前有没有客户端
bool camera_active() {
    FILE *fp = popen("dumpsys media.camera 2>/dev/null | grep -A1 'Active Camera Clients:' | tail -1", "r");
    if (!fp) return false;
    char line[512] = {};
    bool active = false;
    if (fgets(line, sizeof(line), fp)) {
        // 空闲时输出就是 "[]"
        const char *p = line;
        while (*p == ' ' || *p == '\t') ++p;
        if (!(p[0] == '[' && (p[1] == ']' || p[1] == 0))) active = true;
    }
    pclose(fp);
    return active;
}

// 扫描 /proc/<pid>/fd：
//   /dev/video*          -> 摄像头
//   /dev/snd/pcm...c     -> 麦克风（采集）
int scan_once() {
    DIR *proc = opendir("/proc");
    if (!proc) return 0;

    struct dirent *pe = nullptr;
    int budget = 8000;
    int result = 0;

    while ((pe = readdir(proc)) != nullptr && budget > 0) {
        if (pe->d_name[0] < '0' || pe->d_name[0] > '9') continue;

        char comm[64];
        read_comm(pe->d_name, comm, sizeof(comm));
        const bool cam_service = is_camera_service(comm);

        char fddir[256];
        snprintf(fddir, sizeof(fddir), "/proc/%s/fd", pe->d_name);
        DIR *fds = opendir(fddir);
        if (!fds) continue;

        struct dirent *fe = nullptr;
        while ((fe = readdir(fds)) != nullptr && budget-- > 0) {
            if (fe->d_name[0] == '.') continue;
            char link[300];
            snprintf(link, sizeof(link), "%s/%s", fddir, fe->d_name);
            char target[256] = {};
            const ssize_t n = readlink(link, target, sizeof(target) - 1);
            if (n <= 0) continue;

            if (!cam_service && strstr(target, "/dev/video")) {

                result |= 1;
            } else if (strstr(target, "/dev/snd/pcm")) {
                const size_t len = strlen(target);
                if (len > 0 && target[len - 1] == 'c') result |= 2;
            }
            if (result == 3) break;
        }
        closedir(fds);
        if (result == 3) break;
    }
    closedir(proc);
    return result;
}

void worker() {
    while (true) {
        g_state.store(scan_once() | (camera_active() ? 1 : 0));
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
}

} // namespace

int hx_privacy_start(void) {
    if (g_started.exchange(true)) return 0;
    std::thread(worker).detach();
    return 0;
}

int hx_privacy_state(void) {
    return g_state.load();
}
