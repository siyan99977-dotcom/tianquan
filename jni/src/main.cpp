#include <android/log.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <string>
#include "hx_remote.h"
#include "hx_player.h"
#include "hx_online.h"
#include "hx_notify.h"
#include "hx_net.h"
#include "hx_weather.h"
#include "hx_privacy.h"
#include "hx_keys.h"
#include "hx_touchguard.h"
#include "hx_settings.h"
#include "hx_blur.h"
#include "hx_http.h"
// HX_ISLAND_GITHUB_PATCH_V6
extern "C" int cli_main(long, char**);
void hx_wait_for_worker();
void hx_start_probe();
int g_hx_top = -1;
static int hx_check_server() {
    HxConfig cfg; HxRuleSet rules; std::string error; std::string token;
    if(!hx_load_config(cfg,error) || !hx_verify_license(cfg,token,error) || !hx_fetch_rules(cfg,token,rules,error)) {
        fprintf(stderr,"Cloud rules: %s\n",error.c_str()); return 4;
    }
    printf("Cloud rules: version=%s count=%zu\n",
           rules.version.c_str(),rules.rules.size());
    return 0;
}


#include "draw.h"    //绘制套
#include "AndroidImgui.h"     //创建绘制套
#include "GraphicsManager.h" //获取 当前渲染模式



extern "C" int hx_act_torch();
extern "C" int hx_act_torch_state();
extern "C" int hx_act_brightness(int delta);
extern "C" int hx_act_volume(int delta);
extern "C" int hx_act_screenshot(char *out, int out_size);
void hx_open_panel();
void hx_open_keyboard(int mode);
bool hx_ui_needs_frames();

bool g_hx_autoplay = false;
int  g_hx_autoplay_index = 0;

// 音乐自检：解码 + 输出，不依赖触摸
static int hx_music_test(int want_index = 0) {
    hx_player_init("/data/local/shenyu/music");
    hx_notify_start();
    hx_net_start();
    hx_weather_start();
    hx_privacy_start();
    hx_keys_start();
    const int n = hx_player_rescan();
    printf("tracks=%d\n", n);
    fflush(stdout);
    if (n <= 0) return 0;
    hx_player_play_index(want_index);
    for (int i = 0; i < 8; ++i) {
        usleep(500000);
        HxPlayerSnapshot s{};
        hx_player_snapshot(&s);
        printf("t=%4dms playing=%d busy=%d pos=%6d/%6d  %s\n",
               i * 500, s.playing, s.busy, s.pos_ms, s.dur_ms, s.title);
        fflush(stdout);
    }
    hx_player_stop();
    return 0;
}

// 快捷动作自检：不依赖触摸，便于 adb 验证
static int hx_selftest() {
    char path[256] = {};
    printf("torch_state_before=%d\n", hx_act_torch_state());
    printf("torch_toggle=%d\n", hx_act_torch());
    printf("torch_state_after=%d\n", hx_act_torch_state());
    printf("torch_toggle_back=%d\n", hx_act_torch());
    printf("brightness_down=%d\n", hx_act_brightness(-1));
    printf("brightness_up=%d\n", hx_act_brightness(+1));
    printf("volume_up=%d\n", hx_act_volume(+1));
    printf("volume_down=%d\n", hx_act_volume(-1));
    printf("screenshot_rc=%d path=%s\n",
           hx_act_screenshot(path, sizeof(path)), path);
    fflush(stdout);
    return 0;
}

int main(int argc, char *argv[]) {
    // No args => open the Vulkan island directly.
    // Optional: hx_island run [top_px] (legacy compatibility)
    if(argc>=2) {
        if(std::strcmp(argv[1], "selftest") == 0) {
            return hx_selftest();
        }
        if(std::strcmp(argv[1], "music") == 0) {
            return hx_music_test(argc >= 3 ? atoi(argv[2]) : 0);
        }
        if(std::strcmp(argv[1], "nettest") == 0) {
            char err[160] = {};
            const int ms = hx_net_probe(err, sizeof(err));
            printf("latency=%d detail=%s\n", ms, err);
            fflush(stdout);
            return 0;
        }
        if(std::strcmp(argv[1], "list") == 0) {
            hx_player_init("/data/local/shenyu/music");
    hx_notify_start();
    hx_net_start();
    hx_weather_start();
    hx_privacy_start();
    hx_keys_start();
            HxPlayerSnapshot ps{};
            hx_player_snapshot(&ps);
            for (int i = 0; i < ps.count; ++i) {
                char t[160] = {};
                hx_player_title(i, t, sizeof(t));
                printf("  [%d] %s\n", i, t);
            }
            fflush(stdout);
            return 0;
        }
        if(std::strcmp(argv[1], "search") == 0 && argc >= 3) {
            OnlineSong items[8] = {};
            const int n = hx_online_search(argv[2], items, 8);
            printf("search rc=%d\n", n);
            for (int i = 0; i < n && i < 8; ++i)
                printf("  [%d] id=%lld  %s - %s\n", i, items[i].id, items[i].name, items[i].artist);
            fflush(stdout);
            return n > 0 ? 0 : 1;
        }
        if(std::strcmp(argv[1], "online") == 0 && argc >= 3) {
            mkdir("/data/local/shenyu/cache", 0755);
            char out[256], err[160] = {};
            snprintf(out, sizeof(out), "/data/local/shenyu/cache/ne_%s.mp3", argv[2]);
            int pct = -1;
            volatile int cancel = 0;
            const int rc = hx_online_download(argv[2], out, &pct, &cancel, err, sizeof(err));
            printf("download rc=%d err=%s out=%s\n", rc, err, out);
            fflush(stdout);
            return rc == 0 ? 0 : 1;
        }
        // 命令行控制手电筒：torch on / off / toggle
        if(std::strcmp(argv[1], "torch") == 0) {
            const bool on = argc > 2 && std::strcmp(argv[2], "on") == 0;
            const bool off = argc > 2 && std::strcmp(argv[2], "off") == 0;
            int st = hx_act_torch_state();
            if (on && st != 1) st = hx_act_torch();
            else if (off && st != 0) st = hx_act_torch();
            else if (!on && !off) st = hx_act_torch();
            printf("torch=%d\n", st);
            fflush(stdout);
            return 0;
        }
        if(std::strcmp(argv[1], "autoplay") == 0) {
            g_hx_autoplay = true;      // 调试：启动即播指定曲目并打开面板
            g_hx_autoplay_index = (argc >= 3) ? atoi(argv[2]) : 0;
            hx_open_panel();
        } else if(std::strcmp(argv[1], "web") == 0) {
            hx_settings_init();
            const int port = (argc >= 3) ? atoi(argv[2]) : 8088;
            return hx_http_run(port);
        } else if(std::strcmp(argv[1], "kb") == 0) {
            hx_open_panel();
            hx_open_keyboard(1);   // 调试：直接打开软键盘
        } else if(std::strcmp(argv[1], "panel") == 0) {
            hx_open_panel();   // 调试：带面板启动，之后照常进主循环
        } else if(std::strcmp(argv[1], "run") == 0) {
            if(argc>3) {fprintf(stderr,"Usage: hx_island [run [top_px]]\n");return 2;}
            if(argc==3) {
                char *end=nullptr;
                long n=std::strtol(argv[2], &end, 10);
                if(!end || *end!='\0' || n<0 || n>250) {
                    fprintf(stderr,"top_px must be 0..250\n");return 2;
                }
                g_hx_top=static_cast<int>(n);
            }
        } else if(std::strcmp(argv[1], "check-server")==0) {
            return hx_check_server();
        } else {
            if(std::strcmp(argv[1],"on")==0||std::strcmp(argv[1],"toggle")==0) {
                HxAppPolicy policy;std::string error;
                if(!hx_fetch_app_policy(policy,error)||!policy.allowed()) {
                    fprintf(stderr,"Version policy: %s\n",error.empty()?"current version disabled":error.c_str());return 5;
                }
            }
            return cli_main(argc,argv);
        }
    }
    if(geteuid()!=0) {fprintf(stderr,"Root is required for the ELF overlay\n");return 3;}

    ::graphics = GraphicsManager::getGraphicsInterface();

    //获取屏幕信息    
    ::screen_config(); 
    
    ::native_window_screen_x = ::displayInfo.width;
    ::native_window_screen_y = ::displayInfo.height;
    ::abs_ScreenX = ::displayInfo.width;
    ::abs_ScreenY = ::displayInfo.height;

    if (::native_window_screen_x <= 0 || ::native_window_screen_y <= 0) {
        __android_log_print(ANDROID_LOG_ERROR, "ImGui", "[-] 获取屏幕尺寸失败，退出");
        return 1;
    }

    ::window = android::ANativeWindowCreator::Create("test", native_window_screen_x, native_window_screen_y, permeate_record);
    if (::window == nullptr) {
        __android_log_print(ANDROID_LOG_ERROR, "ImGui", "[-] 创建 Surface 失败，退出");
        return 1;
    }
    ::graphics->Init_Render(::window, native_window_screen_x, native_window_screen_y);
    
    // 被动监听物理触摸，不使用 EVIOCGRAB 独占设备，底层应用可直接收到原始触摸事件。
    Touch::Init({(float)::abs_ScreenX, (float)::abs_ScreenY}, true);
    Touch::setOrientation(displayInfo.orientation);

    
    ::init_My_drawdata(); //初始化绘制数据
    hx_player_init("/data/local/shenyu/music");
    hx_notify_start();
    hx_net_start();
    hx_weather_start();
    hx_privacy_start();
    hx_keys_start();
    hx_settings_init();                                 // 先加载开关
    hx_touchguard_init();                            // 触摸隔离
    if (hx_settings_get("blur", 1)) hx_blur_start();  // 面板毛玻璃（Java 辅助进程）
    hx_start_probe(); // async kernel state query; never blocks first frame
    static bool flag = true;
    while (flag) {
        // 熄屏：连 surface 都不碰，完全停摆
        if (!hx_screen_on()) {
            usleep(300 * 1000);
            continue;
        }
        if (!drawBegin()) break;
        Touch::UpdateImGuiInput();
        graphics->NewFrame(true);
        
        Layout_tick_UI(&flag);

        graphics->EndFrame();

        // 空闲降帧：没有动画时降到约 20fps
        if (!hx_ui_needs_frames()) usleep(45 * 1000);
    }
    
    Touch::Close();
    hx_wait_for_worker();
    release_My_drawdata();
    graphics->Shutdown();
    android::ANativeWindowCreator::Destroy(::window);
    android::ANativeWindowCreator::Cleanup();
    return 0;
}
