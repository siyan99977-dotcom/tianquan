#include <chrono>
#include <atomic>
#include <cfloat>
#include <vector>
#include <string>
#include "hx_spring.h"
#include "hx_motion.h"
#include "hx_fluid.h"
#include "hx_fluid_light.h"
#include "hx_island_perf.h"
#include "hx_remote.h"
#include "hx_player.h"
#include "hx_online.h"
#include "hx_notify.h"
#include "hx_net.h"
#include "hx_sys.h"
#include "hx_touchguard.h"
#include "hx_settings.h"
#include "hx_blur.h"
#include "hx_weather.h"
#include "hx_privacy.h"
#include "hx_lyric.h"
#include "hx_clipboard.h"
extern bool g_hx_autoplay;
extern int g_hx_autoplay_index;
#include "hx_clipboard.h"
extern "C" int hx_filter_state();
extern "C" int hx_filter_set(const char*,int);
extern "C" int hx_filter_set_many(const char *const *,int,int);
extern "C" int hx_filter_set_rules(const int *,const char *const *,int,int);
extern int g_hx_top;
#include <cstdlib>
#include <algorithm>
#include <thread>
#include <fstream>

#include <android/log.h>

#include "draw.h"
#include "embedded_assets.h"
#include "fontawesome-brands.h"
#include "fontawesome-regular.h"
#include "fontawesome-solid.h"
#include "gui_icon.h"

bool permeate_record = false;
bool permeate_record_ini = false;
struct Last_ImRect LastCoordinate = {0, 0, 0, 0};


std::unique_ptr<AndroidImgui> graphics;
ANativeWindow *window = NULL; 
android::ANativeWindowCreator::DisplayInfo displayInfo;// 屏幕信息
ImGuiWindow *g_window = NULL;// 窗口信息
int abs_ScreenX = 0, abs_ScreenY = 0;// 绝对屏幕X _ Y
int native_window_screen_x = 0, native_window_screen_y = 0;

TextureInfo picture_image{};
TextureInfo_gif congyv_gif{};
int gui_frame_rate = 60;

ImFont* heiti_font = NULL;
ImFont* icon_font_0 = NULL;
ImFont* icon_font_1 = NULL;
ImFont* icon_font_2 = NULL;



bool M_Android_LoadFont(float SizePixels) {
    ImGuiIO &io = ImGui::GetIO();
    static ImVector<ImWchar> hx_glyph_ranges;
    if (hx_glyph_ranges.empty()) {
        ImFontGlyphRangesBuilder builder;
        builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
        builder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
        builder.AddText("公告与版本更新当前版本已停用请下载新版现有拦截规则正在尝试关闭请以实际状态为准发现新版本在浏览器下载新版重新检查正在检查关闭确认退出正在关闭规则请稍候退出后将关闭灵动岛界面同时关闭本程序的拦截规则仅退出界面会保留已开启的规则重新登录取消关闭规则失败可重试或取消勾选后仅退出界面长按灵动岛5秒可退出公告与更新");
        builder.AddText("神羽开启成功关闭获取规则中检查keyconf云验证失败拦截失败输入卡密验证并进入缓存失败验证通过再点拉规则音乐播放暂停上一首下一首音量电量温度网速");
        builder.AddText("先复制卡密再点击验证并进入剪贴板为空或无法读取请复制卡密后重试手电筒亮度截屏音量关闭面板已降低提高失败不可用开键盘输入卡密搜索歌曲删除清空空格确定取消关键词");
        builder.AddText("卡密登录先复制卡密，再点击下方按钮剪贴板仅在点击验证时读取长按灵动岛可重新登录正在连接服务器，请稍候…无法读取剪贴板，请重新复制卡密缓存保存失败，请检查目录权限验证未通过，请检查下方详情查看错误详情验证成功后自动缓存，下次无需重复输入正在读取并验证…重新读取并验证读取剪贴板并登录稍后再说检查运行状态请重新复制卡密规则已开启规则已关闭登录成功，点击灵动岛继续验证通过，再次点击获取规则重新验证");
        {
            // 公告内容用户可改，把它的字符一起打进图集，避免出现缺字方块
            const std::string notice = hx_local_notice();
            if (!notice.empty()) builder.AddText(notice.c_str());
        }
        builder.BuildRanges(&hx_glyph_ranges);
    }
    ImFontConfig cfg;
    cfg.OversampleH = 1;
    cfg.OversampleV = 1;
    cfg.FontDataOwnedByAtlas = false;
    ::heiti_font = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char *>(g_heiti_ttf_start),
        static_cast<int>(EmbeddedAssets::HeitiSize()),
        SizePixels, &cfg, hx_glyph_ranges.Data);
    if (!::heiti_font) return false;
    io.FontDefault = ::heiti_font;
    return true;
}
void init_My_drawdata() {
    ImGui::StyleColorsDark();
    M_Android_LoadFont(38.0f); //加载项目内置黑体与图标
    // Island geometry is defined in device pixels.
    ImGui::GetStyle().WindowBorderSize = 0.0f;
    ImGui::GetStyle().AntiAliasedLines=true;
    ImGui::GetStyle().AntiAliasedFill=true;
    ::picture_image = {};
    ::congyv_gif = {};
}

void release_My_drawdata() {
    std::free(::congyv_gif.DS);
    std::free(::congyv_gif.delays);
    ::congyv_gif = {};
    ::picture_image = {};
}


void screen_config() {
     static std::chrono::steady_clock::time_point lastTime{};
     if (std::chrono::steady_clock::now() - lastTime < std::chrono::milliseconds(250)) //0.25秒
         return;
         
    const auto next_display_info = android::ANativeWindowCreator::GetDisplayInfo();
    if (next_display_info.width > 0 && next_display_info.height > 0) {
        ::displayInfo = next_display_info;
    }

    if (::window != nullptr) {
        android::ANativeWindowCreator::ProcessMirrorDisplay();
    }

    lastTime = std::chrono::steady_clock::now();
}

int hx_current_target_fps();
static void limit_gui_frame_rate() {
    static std::chrono::steady_clock::time_point next_frame{};
    const auto now = std::chrono::steady_clock::now();
    const int target_fps = hx_current_target_fps();
    const auto frame_period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(1.0 / target_fps));

    if (next_frame == std::chrono::steady_clock::time_point{}) {
        next_frame = now;
    }
    if (now < next_frame) {
        std::this_thread::sleep_until(next_frame);
    }

    const auto frame_start = std::chrono::steady_clock::now();
    next_frame += frame_period;
    if (next_frame <= frame_start) {
        next_frame = frame_start + frame_period;
    }
}

bool drawBegin() {
    limit_gui_frame_rate();
    screen_config();

    const bool valid_display_size = displayInfo.width > 0 && displayInfo.height > 0;
    const bool display_size_changed = valid_display_size
            && (native_window_screen_x != displayInfo.width
                || native_window_screen_y != displayInfo.height);

    static HxRotationDebouncer hx_rotation_guard;
    const bool size_stable = hx_rotation_guard.stable(
        display_size_changed, displayInfo.width, displayInfo.height,
        displayInfo.orientation, std::chrono::steady_clock::now());
    if (::permeate_record_ini || (display_size_changed && size_stable)) {
        hx_rotation_guard.reset();
        if (::g_window != nullptr) {
            LastCoordinate.Pos_x = ::g_window->Pos.x;
            LastCoordinate.Pos_y = ::g_window->Pos.y;
            LastCoordinate.Size_x = ::g_window->Size.x;
            LastCoordinate.Size_y = ::g_window->Size.y;
        }

        if (display_size_changed) {
            native_window_screen_x = displayInfo.width;
            native_window_screen_y = displayInfo.height;
            abs_ScreenX = displayInfo.width;
            abs_ScreenY = displayInfo.height;
        }

        release_My_drawdata();
        graphics->Shutdown();
        android::ANativeWindowCreator::Destroy(::window);
        ::window = android::ANativeWindowCreator::Create("test_sysGui", native_window_screen_x, native_window_screen_y, permeate_record);
        if (::window == nullptr) {
            __android_log_print(ANDROID_LOG_ERROR, "ImGui", "[-] 重建 Surface 失败，结束渲染循环");
            return false;
        }
        graphics->Init_Render(::window, native_window_screen_x, native_window_screen_y);
        ::init_My_drawdata(); //初始化绘制数据
        ::g_window = nullptr;
        ::permeate_record_ini = false;

        Touch::UpdateDisplaySize({(float) native_window_screen_x,
                                  (float) native_window_screen_y});
    }

    static int32_t orientation = -1;
    if (orientation != displayInfo.orientation) {
        orientation = displayInfo.orientation;
        Touch::setOrientation(displayInfo.orientation);
    }

    android::ANativeWindowCreator::SetMirrorEnabled(!::permeate_record);

    return true;
}


// HxIsland UI replacement for Android_imgui_Vulkan/jni/src/Android_draw/draw_Gui.cpp
// Card-key gate, two-step cloud flow, and the compact island run in the Vulkan frame loop.
#include <utility>
#include <mutex>
#include <sys/wait.h>
// 全局前置声明（键盘实现在文件末尾，登录框在前面的匿名命名空间里）
void hx_open_keyboard(int mode);

namespace {
std::mutex g_policy_mutex;
HxAppPolicy g_policy;
std::string g_policy_error,g_seen_announcement;
// 已读公告 id 持久化：公告只在内容变化时弹一次，避免每次启动都挡屏
static const char *HX_NOTICE_SEEN="/data/local/shenyu/.notice_seen";
static void hx_notice_seen_load() {
    if(!g_seen_announcement.empty()) return;
    std::ifstream in(HX_NOTICE_SEEN);
    if(in) std::getline(in,g_seen_announcement);
}
static void hx_notice_seen_save() {
    std::ofstream out(HX_NOTICE_SEEN,std::ios::trunc);
    if(out) out<<g_seen_announcement<<"\n";
}
bool g_policy_ready=false,g_show_notice=false,g_show_exit=false,g_exit_requested=false,g_exit_cleanup=true;
std::atomic<bool> g_policy_pending{false};
std::thread g_policy_worker;
std::chrono::steady_clock::time_point g_policy_poll{};
std::atomic<int> g_hx_active{-1};
std::atomic<int> g_hx_result{-2};
std::atomic<bool> g_hx_busy{false};
std::atomic<bool> g_hx_key_ready{false};
std::atomic<bool> g_hx_show_key_gate{false};
std::atomic<int> g_hx_job{0}; // 1 key entry; 2 first island tap verifies; 3 second tap downloads; 4 disable
std::atomic<int> g_hx_stage{0}; // 0 needs verification; 1 verified, waiting for rule download
std::thread g_hx_worker;
IslandSpring g_hx_spring;
HxMotion g_hx_motion;
HxFluid g_hx_fluid;
bool g_hx_previous_press = false;
bool g_hx_key_checked = false;
char g_hx_key_input[101]{};
std::string g_hx_license;
std::string g_hx_access_token;
std::string g_hx_clipboard_error;
std::string g_hx_request_error;
std::chrono::steady_clock::time_point g_hx_last_frame{};

void hx_join_worker() { if(g_hx_worker.joinable()) g_hx_worker.join(); }
void hx_start_job(int job) {
    if(g_hx_busy.exchange(true,std::memory_order_acq_rel)) return;
    hx_join_worker();
    g_hx_job.store(job,std::memory_order_release);
    g_hx_worker=std::thread([job]{
        std::string error;
        if(job==1) {
            std::string key;
            if(!hx_read_clipboard(key,error)) {
                g_hx_clipboard_error=error;
                __android_log_print(ANDROID_LOG_ERROR,"HxIsland","Clipboard: %s",error.c_str());
                g_hx_result.store(-5,std::memory_order_release);
                g_hx_busy.store(false,std::memory_order_release);
                return;
            }
            HxConfig cfg; cfg.license=key;
            std::string token;
            if(!hx_verify_license(cfg,token,error)) {
                g_hx_request_error=error;
                __android_log_print(ANDROID_LOG_ERROR,"HxIsland","License: %s",error.c_str());
                g_hx_result.store(-4,std::memory_order_release);
            } else if(!hx_save_license_key(key,error)) {
                __android_log_print(ANDROID_LOG_ERROR,"HxIsland","Key cache: %s",error.c_str());
                g_hx_result.store(-3,std::memory_order_release);
            } else {
                g_hx_license=key;
                g_hx_key_ready.store(true,std::memory_order_release);
                g_hx_show_key_gate.store(false,std::memory_order_release);
                g_hx_stage.store(0,std::memory_order_release);
                g_hx_result.store(2,std::memory_order_release);
            }
        } else if(job==2) {
            HxConfig cfg;
            if(!hx_load_config(cfg,error)) {
                __android_log_print(ANDROID_LOG_ERROR,"HxIsland","Key config: %s",error.c_str());
                g_hx_key_ready.store(false,std::memory_order_release);
                g_hx_show_key_gate.store(true,std::memory_order_release);
                g_hx_result.store(-3,std::memory_order_release);
            } else {
                std::string token;
                if(!hx_verify_license(cfg,token,error)) {
                    g_hx_request_error=error;
                    __android_log_print(ANDROID_LOG_ERROR,"HxIsland","License: %s",error.c_str());
                    g_hx_stage.store(0,std::memory_order_release);
                    g_hx_show_key_gate.store(true,std::memory_order_release);
                    g_hx_result.store(-4,std::memory_order_release);
                } else {
                    g_hx_license=cfg.license;
                    g_hx_access_token=std::move(token);
                    g_hx_stage.store(1,std::memory_order_release);
                    g_hx_result.store(3,std::memory_order_release);
                }
            }
        } else if(job==3) {
            HxConfig cfg; HxRuleSet rules;
            if(!hx_load_config(cfg,error)) {
                __android_log_print(ANDROID_LOG_ERROR,"HxIsland","Key config: %s",error.c_str());
                g_hx_key_ready.store(false,std::memory_order_release);
                g_hx_show_key_gate.store(true,std::memory_order_release);
                g_hx_result.store(-3,std::memory_order_release);
            } else if(!hx_fetch_rules(cfg,g_hx_access_token,rules,error)) {
                g_hx_request_error=error;
                __android_log_print(ANDROID_LOG_ERROR,"HxIsland","Rules: %s",error.c_str());
                g_hx_stage.store(0,std::memory_order_release);
                g_hx_access_token.clear();
                g_hx_result.store(-6,std::memory_order_release);
            } else {
                g_hx_job.store(5,std::memory_order_release);
                std::vector<int> types;
                std::vector<const char*> values;
                types.reserve(rules.rules.size()); values.reserve(rules.rules.size());
                for(const auto& rule:rules.rules) {
                    types.push_back(static_cast<int>(rule.type));
                    values.push_back(rule.value.c_str());
                }
                const int rc=hx_filter_set_rules(types.data(),values.data(),static_cast<int>(values.size()),1);
                const int confirmed=hx_filter_state();
                g_hx_stage.store(0,std::memory_order_release);
                g_hx_access_token.clear();
                if(rc==0&&confirmed==1) {
                    g_hx_active.store(1,std::memory_order_release);
                    g_hx_result.store(1,std::memory_order_release);
                } else {
                    if(confirmed>=0) g_hx_active.store(confirmed,std::memory_order_release);
                    g_hx_request_error="规则已下载 但防火墙应用失败 请检查 Root 权限及防火墙锁 rc="+std::to_string(rc);
                    g_hx_result.store(-7,std::memory_order_release);
                    __android_log_print(ANDROID_LOG_ERROR,"HxIsland","enable rules rc=%d state=%d",rc,confirmed);
                }
            }
        } else if(job==4) {
            const int rc=hx_filter_set(nullptr,0);
            const int confirmed=hx_filter_state();
            g_hx_stage.store(0,std::memory_order_release);
            g_hx_access_token.clear();
            if(rc==0&&confirmed==0) {
                g_hx_active.store(0,std::memory_order_release);
                g_hx_result.store(0,std::memory_order_release);
            } else {
                if(confirmed>=0) g_hx_active.store(confirmed,std::memory_order_release);
                g_hx_result.store(-1,std::memory_order_release);
            }
        }
        g_hx_job.store(0,std::memory_order_release);
        g_hx_busy.store(false,std::memory_order_release);
    });
}

// ---- 快捷动作面板 ----
extern "C" int hx_act_torch();
extern "C" int hx_act_torch_state();
extern "C" int hx_act_brightness(int delta);
extern "C" int hx_act_volume(int delta);
extern "C" int hx_act_screenshot(char *out, int out_size);

static bool  g_show_panel = false;
bool g_island_locked = true;   // 亮屏后需长按 3 秒解锁
bool g_hx_debug_panel = false;
static char  g_panel_msg[160] = "";
static float g_panel_msg_at = -100.0f;

static void hx_panel_toast(const char *msg) {
    std::snprintf(g_panel_msg, sizeof(g_panel_msg), "%s", msg);
    g_panel_msg_at = g_hx_motion.clock;
}

void hx_handle_island_click() {
    if(g_island_locked) return;
    if(!g_hx_key_ready.load(std::memory_order_acquire)) {
        g_hx_show_key_gate.store(true,std::memory_order_release);
        return;
    }
    g_show_panel = !g_show_panel;
}

void hx_spinner(ImDrawList* dl,ImVec2 c,float r,ImU32 color,float time) {
    dl->PathArcTo(c,r,time*4.0f,time*4.0f+4.5f,28);
    dl->PathStroke(color,ImDrawFlags_None,2.5f);
}

void hx_draw_license_gate(float screen_w,float screen_h) {
    const float a=g_hx_motion.gate;
    if(a<=0.001f) return;
    const bool busy=g_hx_busy.load(std::memory_order_acquire);
    const int result=g_hx_result.load(std::memory_order_acquire);
    const float short_edge=std::min(screen_w,screen_h);
    const float font=std::clamp(short_edge*0.033f,18.0f,28.0f);
    const float panel_w=std::min(screen_w-24.0f,std::clamp(short_edge*0.85f,280.0f,560.0f));
    const bool failed=!busy && (result==-3 || result==-4 || result==-5);
    const float shake=failed?std::sin(g_hx_motion.event_age*48.0f)*std::exp(-g_hx_motion.event_age*9.0f)*5.0f:0;
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0,0),ImVec2(screen_w,screen_h),IM_COL32(0,0,0,int(100*a)));
    ImGui::SetNextWindowPos(ImVec2(screen_w*0.5f+shake,screen_h*0.5f+24.0f*(1-a)),ImGuiCond_Always,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(ImVec2(panel_w,0),ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(panel_w,0),ImVec2(panel_w,screen_h-24.0f));
    ImGui::PushFont(heiti_font,font);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha,a);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,26.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.0f);
    ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(1,1,1,0.16f));   // 玻璃边缘亮线
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(24,24));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(10,14));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(14,12));
    ImGui::PushStyleColor(ImGuiCol_WindowBg,ImVec4(0.10f,0.12f,0.16f,0.52f));   // 半透明玻璃底，透出系统模糊
    ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0.94f,0.96f,1,1));
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.20f,0.42f,0.94f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.28f,0.53f,1,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0.16f,0.33f,0.77f,1));
    const ImGuiWindowFlags flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize;
    ImGui::Begin("##hx_license_gate",nullptr,flags);
    if(picture_image.DS) {
        const float avatar=56.0f;
        ImGui::SetCursorPosX((panel_w-avatar)*0.5f);
        ImVec2 p=ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddImageRounded((ImTextureID)picture_image.DS,p,
            ImVec2(p.x+avatar,p.y+avatar),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,int(255*a)),16.0f);
        ImGui::Dummy(ImVec2(avatar,avatar));
    }
    ImGui::PushFont(heiti_font,font*1.22f);
    ImGui::TextUnformatted("卡密登录");
    ImGui::PopFont();
    ImGui::TextWrapped("先复制卡密，再点击下方按钮");
    ImGui::TextColored(ImVec4(0.58f,0.65f,0.78f,1),"剪贴板仅在点击验证时读取");
    ImGui::TextColored(ImVec4(0.58f,0.65f,0.78f,1),"长按灵动岛5秒可退出");
    if(busy) {
        ImGui::TextUnformatted("正在连接服务器，请稍候…");
    } else if(failed) {
        const char* message=result==-5?"无法读取剪贴板，请重新复制卡密":
            result==-3?"缓存保存失败，请检查目录权限":"验证未通过，请检查下方详情";
        ImGui::TextColored(ImVec4(1,0.40f,0.43f,1),"%s",message);
        if(ImGui::TreeNode("查看错误详情")) {
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted(result==-5?g_hx_clipboard_error.c_str():g_hx_request_error.c_str());
            ImGui::PopTextWrapPos();
            ImGui::TreePop();
        }
    } else {
        ImGui::TextColored(ImVec4(0.55f,0.78f,0.68f,1),"验证成功后自动缓存，下次无需重复输入");
    }
    ImGui::BeginDisabled(busy || !g_hx_show_key_gate.load(std::memory_order_acquire));
    const bool clicked=ImGui::Button(busy?"正在读取并验证…":failed?"重新读取并验证":"读取剪贴板并登录",ImVec2(-1,52));
    const float target=ImGui::IsItemHovered()?1.0f:0.0f;
    g_hx_motion.button_hover=HxMotion::approach(g_hx_motion.button_hover,target,14,ImGui::GetIO().DeltaTime);
    if(std::fabs(g_hx_motion.button_hover-target)>0.005f) g_hx_motion.animating=true;
    if(!busy && g_hx_motion.button_hover>0.005f) {
        const ImVec2 lo=ImGui::GetItemRectMin(),hi=ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(ImVec2(lo.x-2,lo.y-2),ImVec2(hi.x+2,hi.y+2),
            IM_COL32(140,193,255,int(130*a*g_hx_motion.button_hover)),14,1.5f,ImDrawFlags_None);
    }
    if(clicked) hx_start_job(1);
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.12f,0.14f,0.19f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.19f,0.22f,0.29f,1));
    if(ImGui::Button("键盘输入卡密",ImVec2(-1,44))) hx_open_keyboard(0);
    ImGui::PopStyleColor(2);
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.12f,0.14f,0.19f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.19f,0.22f,0.29f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0.09f,0.11f,0.16f,1));
    if(ImGui::Button("稍后再说",ImVec2(-1,44))) g_hx_show_key_gate.store(false,std::memory_order_release);
    ImGui::PopStyleColor(3);
    ImGui::EndDisabled();
    // Busy feedback stays fully legible while the actual controls are disabled.
    if(busy) {
        ImVec2 p=ImGui::GetCursorScreenPos();
        const float w=ImGui::GetContentRegionAvail().x;
        ImDrawList* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(p,ImVec2(p.x+w,p.y+4),IM_COL32(40,50,70,int(255*a)),2);
        const float u=std::fmod(g_hx_motion.clock*0.65f,1.0f);
        const float left=std::max(0.0f,u*1.3f-0.3f)*w;
        const float right=std::min(1.0f,u*1.3f)*w;
        dl->AddRectFilled(ImVec2(p.x+left,p.y),ImVec2(p.x+right,p.y+4),IM_COL32(96,161,255,int(255*a)),2);
        ImGui::Dummy(ImVec2(w,5));
    }
    ImGui::End();
    ImGui::PopStyleColor(6);
    ImGui::PopStyleVar(7);
    ImGui::PopFont();
}

void hx_policy_tick() {
    if(!g_policy_pending.load(std::memory_order_acquire)&&g_policy_worker.joinable())g_policy_worker.join();
    const auto now=std::chrono::steady_clock::now();
    if(!g_policy_pending.load(std::memory_order_acquire)&&(g_policy_poll==std::chrono::steady_clock::time_point{}||now-g_policy_poll>std::chrono::seconds(60))) {
        g_policy_pending.store(true,std::memory_order_release);g_policy_poll=now;
        g_policy_worker=std::thread([]{
            HxAppPolicy policy;std::string error;const bool ok=hx_fetch_app_policy(policy,error);
            {std::lock_guard<std::mutex> lock(g_policy_mutex);
             if(ok){g_policy=std::move(policy);g_policy_ready=true;g_policy_error.clear();}
             else g_policy_error=error;}
            g_policy_pending.store(false,std::memory_order_release);
        });
    }
}
void hx_open_update(const std::string& url) {
    const pid_t pid=fork();
    if(pid==0) {
        if(fork()!=0)_exit(0);
        const int fd=open("/dev/null",O_RDWR);
        if(fd>=0){dup2(fd,0);dup2(fd,1);dup2(fd,2);if(fd>2)close(fd);}
        execl("/system/bin/am","am","start","-a","android.intent.action.VIEW","-d",url.c_str(),static_cast<char*>(nullptr));
        _exit(1);
    }
    if(pid>0)waitpid(pid,nullptr,0);
}
void hx_management_ui(float sw,float sh,bool* running) {
    HxAppPolicy policy;bool ready;std::string error;
    {std::lock_guard<std::mutex> lock(g_policy_mutex);policy=g_policy;ready=g_policy_ready;error=g_policy_error;}
    static int notified_version=0;static bool revoke_attempted=false;
    const bool blocked=ready&&!policy.allowed();
    // 启动顺序：需要登录就先出卡密框，登录完成后再弹公告。
    // 每次启动都弹一次公告（不再依赖 .notice_seen 的历史记录）。
    if(ready&&!policy.announcement.empty()&&g_seen_announcement!=policy.announcement_id) {
        const bool gate_open=g_hx_show_key_gate.load(std::memory_order_acquire)||g_hx_motion.gate>0.02f;
        if(!gate_open) {
            g_seen_announcement=policy.announcement_id;
            g_show_notice=true;
        }
    }
    if(ready&&policy.latest>HX_VERSION_CODE&&notified_version!=policy.latest){notified_version=policy.latest;g_show_notice=true;}
    if(!blocked)revoke_attempted=false;
    if(blocked&&!revoke_attempted&&!g_hx_busy.load(std::memory_order_acquire)) {
        revoke_attempted=true;g_show_notice=true;
        if(g_hx_active.load(std::memory_order_acquire)!=0)hx_start_job(4);
    }
    ImGui::PushFont(heiti_font,std::clamp(std::min(sw,sh)*0.03f,18.0f,26.0f));
    if(g_show_notice && !g_show_panel) {   // 面板打开时隐藏公告，避免两层半透明叠在一起
        ImGui::SetNextWindowPos(ImVec2(sw*0.5f,sh*0.5f),ImGuiCond_Always,ImVec2(0.5f,0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(sw-24,560.0f),0),ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),ImVec2(sw-24,sh-24));
        ImGui::Begin("公告与版本更新",&g_show_notice,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoCollapse);
        ImGui::Text("当前版本 %s (%d)",HX_VERSION_NAME,HX_VERSION_CODE);
        if(blocked)ImGui::TextWrapped("当前版本已停用，请下载新版。现有拦截规则正在尝试关闭，请以实际状态为准。");
        if(ready&&policy.latest>HX_VERSION_CODE) {
            ImGui::TextWrapped("发现新版本 %s (%d)",policy.version_name.c_str(),policy.latest);
            if(!policy.download_url.empty()&&ImGui::Button("在浏览器下载新版"))hx_open_update(policy.download_url);
        }
        if(!policy.announcement.empty()){ImGui::Separator();ImGui::TextWrapped("%s",policy.announcement.c_str());}
        if(!error.empty())ImGui::TextWrapped("%s",error.c_str());
        if(ImGui::Button(g_policy_pending.load()?"正在检查…":"重新检查"))g_policy_poll={};
        ImGui::SameLine();if(ImGui::Button("关闭"))g_show_notice=false;
        ImGui::End();
    }
    if(g_show_exit) {
        const bool busy=g_hx_busy.load(std::memory_order_acquire);
        if(g_exit_requested&&!busy) {
            if(g_hx_active.load(std::memory_order_acquire)==0){*running=false;}
            else g_exit_requested=false;
        }
        ImGui::SetNextWindowPos(ImVec2(sw*0.5f,sh*0.5f),ImGuiCond_Always,ImVec2(0.5f,0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(sw-24,520.0f),0),ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),ImVec2(sw-24,sh-24));
        ImGui::Begin("确认退出",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoCollapse);
        ImGui::TextWrapped(g_exit_requested?"正在关闭规则，请稍候…":"退出后将关闭灵动岛界面。");
        ImGui::BeginDisabled(busy||g_exit_requested);
        ImGui::Checkbox("同时关闭本程序的拦截规则",&g_exit_cleanup);
        if(!g_exit_cleanup)ImGui::TextWrapped("仅退出界面会保留已开启的规则。");
        if(ImGui::Button("确认退出")) {
            if(g_exit_cleanup){g_exit_requested=true;hx_start_job(4);}
            else *running=false;
        }
        ImGui::SameLine();if(ImGui::Button("重新登录")){g_show_exit=false;g_hx_show_key_gate.store(true);}
        ImGui::EndDisabled();
        if(ImGui::Button("公告与更新")){g_show_exit=false;g_show_notice=true;}
        if(!g_exit_requested&&ImGui::Button("取消"))g_show_exit=false;
        if(!busy&&g_hx_result.load()==-1)ImGui::TextWrapped("关闭规则失败。可重试，或取消勾选后仅退出界面。");
        ImGui::End();
    }
    ImGui::PopFont();
}

void hx_draw_text(ImDrawList* dl,const char* str,ImVec2 pos,float size,ImU32 color) {
    if(heiti_font) dl->AddText(heiti_font,size,pos,color,str);
    else dl->AddText(pos,color,str);
}
void hx_status_transition(ImDrawList* draw,const char* text,float left,float right,float top,float size,ImU32 color,float dt) {
    static std::string current,previous;
    static ImU32 current_color=IM_COL32_WHITE,previous_color=IM_COL32_WHITE;
    if(current!=text) {
        previous=current;previous_color=current_color;current=text;
        g_hx_motion.status_age=0;
    }
    current_color=color;
    const float t=std::clamp(g_hx_motion.status_age/0.24f,0.0f,1.0f);
    const float eased=t*t*(3-2*t);
    if(t<1) g_hx_motion.animating=true;
    draw->PushClipRect(ImVec2(left,top-size*0.45f),ImVec2(right,top+size*1.5f),true);
    auto layer=[&](const std::string& s,ImU32 c,float alpha,float offset) {
        if(s.empty()||alpha<0.001f)return;
        float font_size=size;
        ImVec2 sz=heiti_font?heiti_font->CalcTextSizeA(font_size,FLT_MAX,0,s.c_str()):ImGui::CalcTextSize(s.c_str());
        if(sz.x>right-left) {font_size*=std::max(0.5f,(right-left)/sz.x);sz=heiti_font?heiti_font->CalcTextSizeA(font_size,FLT_MAX,0,s.c_str()):sz;}
        ImVec4 rgba=ImGui::ColorConvertU32ToFloat4(c);rgba.w*=alpha;
        hx_draw_text(draw,s.c_str(),ImVec2((left+right-sz.x)*0.5f,top+offset),font_size,ImGui::ColorConvertFloat4ToU32(rgba));
    };
    layer(previous,previous_color,1-eased,-size*0.35f*eased);
    layer(current,current_color,eased,size*0.35f*(1-eased));
    draw->PopClipRect();
    (void)dt;
}
} // namespace

// ---------------- 在线搜索 ----------------
struct SearchState {
    std::thread     worker;
    std::atomic<int> pending{0};
    std::atomic<int> count{0};
    OnlineSong      items[8];
    char            keyword[96] = {};
    char            err[96] = {};
    bool            open = false;
};
static SearchState g_search;

static std::string g_search_kw_pending;   // 非空则用这个关键词，否则读剪贴板

static void search_thread() {
    std::string kw, err;
    if (!g_search_kw_pending.empty()) {
        kw = g_search_kw_pending;
    } else if (!hx_read_clipboard(kw, err)) {
        snprintf(g_search.err, sizeof(g_search.err), "读取剪贴板失败");
        g_search.count.store(-1);
        g_search.pending.store(0);
        return;
    }
    g_search_kw_pending.clear();
    // 剪贴板可能带换行
    while (!kw.empty() && (kw.back() == '\n' || kw.back() == '\r' || kw.back() == ' ')) kw.pop_back();
    while (!kw.empty() && (kw.front() == ' ' || kw.front() == '\n')) kw.erase(kw.begin());
    snprintf(g_search.keyword, sizeof(g_search.keyword), "%s", kw.c_str());
    if (kw.empty()) {
        snprintf(g_search.err, sizeof(g_search.err), "剪贴板为空，先复制歌名");
        g_search.count.store(-1);
        g_search.pending.store(0);
        return;
    }
    OnlineSong tmp[8] = {};
    const int n = hx_online_search(kw.c_str(), tmp, 8);
    if (n <= 0) {
        snprintf(g_search.err, sizeof(g_search.err), "%s",
                 n == 0 ? "没有搜到结果" : "搜索失败（网络或接口变动）");
        g_search.count.store(-1);
        g_search.pending.store(0);
        return;
    }
    for (int i = 0; i < n && i < 8; ++i) g_search.items[i] = tmp[i];
    g_search.count.store(n);
    g_search.pending.store(0);
}

void hx_draw_search_dialog(float sw, float sh) {
    if (!g_search.open) return;
    const float short_edge = std::min(sw, sh);
    const float font = std::clamp(short_edge * 0.030f, 17.0f, 26.0f);
    const float panel_w = std::min(sw - 24.0f, std::clamp(short_edge * 0.94f, 340.0f, 840.0f));

    ImGui::SetNextWindowPos(ImVec2(sw * 0.5f, sh * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(panel_w, 0), ImGuiCond_Always);
    ImGui::PushFont(heiti_font, font);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 18));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 12));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.10f, 0.12f, 0.16f, 0.52f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.95f, 1.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.22f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.26f, 0.34f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.19f, 0.42f, 0.90f, 1.0f));

    ImGui::Begin("##shenyu_search", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_AlwaysAutoResize);

    if (g_search.pending.load()) {
        ImGui::TextUnformatted("正在搜索…");
        ImGui::TextColored(ImVec4(0.55f, 0.60f, 0.70f, 1.0f), "先复制歌名，再点搜索");
    } else if (g_search.count.load() < 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", g_search.err);
        if (ImGui::Button("重新搜索", ImVec2(-1, 0))) {
            g_search.count.store(0);
            g_search.pending.store(1);
            if (g_search.worker.joinable()) g_search.worker.join();
            g_search.worker = std::thread(search_thread);
        }
    } else {
        ImGui::TextColored(ImVec4(0.60f, 0.75f, 1.0f, 1.0f), "搜索：%s", g_search.keyword);
        ImGui::Separator();
        const int n = g_search.count.load();
        for (int i = 0; i < n; ++i) {
            char label[220];
            snprintf(label, sizeof(label), "%s  ·  %s##sr%d",
                     g_search.items[i].name, g_search.items[i].artist, i);
            if (ImGui::Button(label, ImVec2(-1, 0))) {
                // 加入歌单并立即播放
                char line[256];
                snprintf(line, sizeof(line), "netease|%lld|%s|%s",
                         g_search.items[i].id, g_search.items[i].name, g_search.items[i].artist);
                FILE *fp = fopen("/data/local/shenyu/playlist.txt", "a");
                if (fp) { fprintf(fp, "%s\n", line); fclose(fp); }
                hx_player_rescan();
                HxPlayerSnapshot ps{};
                hx_player_snapshot(&ps);
                hx_player_play_index(ps.count - 1);
                g_search.open = false;
            }
        }
    }
    ImGui::Separator();
    if (ImGui::Button("关闭", ImVec2(-1, 0))) g_search.open = false;

    ImGui::End();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(5);
    ImGui::PopFont();
}

void hx_start_search_with(const char *kw) {
    if (!kw || !*kw) return;
    g_search_kw_pending = kw;
    g_search.open = true;
    g_search.err[0] = 0;
    g_search.count.store(0);
    g_search.pending.store(1);
    if (g_search.worker.joinable()) g_search.worker.join();
    g_search.worker = std::thread(search_thread);
}

void hx_start_search() {
    g_search.open = true;
    g_search.err[0] = 0;
    g_search.count.store(0);
    g_search.pending.store(1);
    if (g_search.worker.joinable()) g_search.worker.join();
    g_search.worker = std::thread(search_thread);
}
ImTextureID hx_gif_frame(float dt);

// 快捷动作面板：点胶囊打开，3 列网格
// 面板外遮罩：把系统模糊限制在面板内部（ROM 的 blur-behind 会糊满全屏）
static void hx_draw_panel_scrim(float sw, float sh) {
    if (!g_show_panel) return;
    if (!hx_settings_get("blur", 0)) return;
    const float se = (sw < sh) ? sw : sh;
    float pw = se * 0.85f;
    if (pw < 280.0f) pw = 280.0f;
    if (pw > 560.0f) pw = 560.0f;
    if (pw > sw - 24.0f) pw = sw - 24.0f;
    float ph = sh * 0.80f;
    if (ph > 660.0f) ph = 660.0f;
    const float l = sw * 0.5f - pw * 0.5f - 12.0f;
    const float t = sh * 0.5f - ph * 0.5f - 12.0f;
    const float r = l + pw + 24.0f;
    const float b = t + ph + 24.0f;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    const ImU32 scrim = IM_COL32(6, 8, 12, 150);
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(sw, t), scrim);          // 上
    dl->AddRectFilled(ImVec2(0, b), ImVec2(sw, sh), scrim);         // 下
    dl->AddRectFilled(ImVec2(0, t), ImVec2(l, b), scrim);           // 左
    dl->AddRectFilled(ImVec2(r, t), ImVec2(sw, b), scrim);          // 右
}

void hx_draw_action_panel(float sw, float sh) {
    if (!g_show_panel) return;
    const float short_edge = std::min(sw, sh);
    const float font = std::clamp(short_edge * 0.030f, 17.0f, 26.0f);
    const float panel_w = std::min(sw - 24.0f, std::clamp(short_edge * 0.94f, 340.0f, 840.0f));

    ImGui::SetNextWindowPos(ImVec2(sw * 0.5f, sh * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(panel_w, 0), ImGuiCond_Always);
    ImGui::PushFont(heiti_font, font);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 26.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 18));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10, 10));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 14));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1, 1, 1, 0.16f));   // 玻璃边缘亮线
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.10f, 0.12f, 0.16f, 0.52f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.95f, 1.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.24f, 0.30f, 0.70f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.32f, 0.36f, 0.46f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.19f, 0.42f, 0.90f, 0.95f));
    ImGui::Begin("##shenyu_actions", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_AlwaysAutoResize);

    // 人物形象固定在面板左上角
    {
        const float av = 48.0f;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImTextureID tex = hx_gif_frame(ImGui::GetIO().DeltaTime);
        if (tex) {
            ImGui::GetWindowDrawList()->AddImageRounded(tex, p, ImVec2(p.x + av, p.y + av),
                                                        ImVec2(0, 0), ImVec2(1, 1),
                                                        IM_COL32_WHITE, av * 0.25f);
        }
        ImGui::Dummy(ImVec2(av, av));
    }

    const float w = ImGui::GetContentRegionAvail().x;
    const float bw = (w - 20.0f) / 3.0f;

    // ---------- 天气 ----------
    {
        char wx[64] = {};
        if (hx_settings_get("weather", 1) && hx_weather_text(wx, sizeof(wx))) {
            ImGui::TextColored(ImVec4(0.62f, 0.82f, 1.0f, 1.0f), "%s", wx);
        }
    }

    // ---------- 音乐 ----------
    {
        HxPlayerSnapshot ps{};
        hx_player_snapshot(&ps);
        if (ps.valid) {
            ImGui::TextColored(ImVec4(0.92f, 0.94f, 1.0f, 1.0f), "%s", ps.title);
            // 歌词三行
            if (hx_lyric_loaded()) {
                char cur[128] = {}, pv[128] = {}, nx[128] = {};
                if (hx_lyric_at(ps.pos_ms, cur, sizeof(cur), pv, sizeof(pv), nx, sizeof(nx))) {
                    if (pv[0]) ImGui::TextColored(ImVec4(0.45f, 0.50f, 0.58f, 1.0f), "%s", pv);
                    if (cur[0]) ImGui::TextColored(ImVec4(0.70f, 0.90f, 1.0f, 1.0f), "%s", cur);
                    if (nx[0]) ImGui::TextColored(ImVec4(0.45f, 0.50f, 0.58f, 1.0f), "%s", nx);
                }
            }
            if (ps.dur_ms > 0) {
                int pos = ps.pos_ms;
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.14f, 0.15f, 0.20f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.35f, 0.62f, 1.0f, 1.0f));
                if (ImGui::SliderInt("##seek", &pos, 0, ps.dur_ms, "",
                                     ImGuiSliderFlags_AlwaysClamp)) {
                    hx_player_seek(pos);
                }
                ImGui::PopStyleColor(2);
                ImGui::TextColored(ImVec4(0.55f, 0.60f, 0.70f, 1.0f), "%d:%02d / %d:%02d",
                                   ps.pos_ms / 60000, (ps.pos_ms / 1000) % 60,
                                   ps.dur_ms / 60000, (ps.dur_ms / 1000) % 60);
            }
        } else {
            ImGui::TextColored(ImVec4(0.55f, 0.60f, 0.70f, 1.0f), ps.count > 0 ? "未播放（曲库 %d 首）" : "曲库为空", ps.count);
        }
        // 注意：按钮 label 会随状态变化，必须带稳定的 ##id，
        // 否则 ImGui 每帧生成不同的控件 ID，按下和松开会落在两个控件上导致点了没反应。
        ImGui::PushID("music");
        if (ImGui::Button("上一首##prev", ImVec2(bw, 0))) hx_player_prev();
        ImGui::SameLine();
        if (ImGui::Button(ps.playing ? "暂停##toggle" : "播放##toggle", ImVec2(bw, 0)))
            hx_player_toggle();
        ImGui::SameLine();
        if (ImGui::Button("下一首##next", ImVec2(bw, 0))) hx_player_next();
        ImGui::PopID();
        if (ImGui::Button("搜索歌曲（键盘输入）", ImVec2(-1, 0))) hx_open_keyboard(1);
        if (ImGui::Button("搜索歌曲（读剪贴板）", ImVec2(-1, 0))) hx_start_search();
        {
            const int mode = hx_player_mode();
            const char *label = (mode == 1) ? "单曲循环" : (mode == 2) ? "随机播放" : "列表循环";
            if (ImGui::Button(label, ImVec2(-1, 0))) hx_player_cycle_mode();
        }
        ImGui::Separator();
    }

    if (ImGui::Button("手电筒", ImVec2(bw, 0))) {
        const int st = hx_act_torch();
        hx_panel_toast(st == 1 ? "手电筒 开" : st == 0 ? "手电筒 关" : "手电筒不可用");
    }
    ImGui::SameLine();
    if (ImGui::Button("亮度 -", ImVec2(bw, 0))) {
        const int p = hx_act_brightness(-1);
        hx_panel_toast(p >= 0 ? "亮度已降低" : "调节亮度失败");
    }
    ImGui::SameLine();
    if (ImGui::Button("亮度 +", ImVec2(bw, 0))) {
        const int p = hx_act_brightness(+1);
        hx_panel_toast(p >= 0 ? "亮度已提高" : "调节亮度失败");
    }

    if (ImGui::Button("截屏", ImVec2(bw, 0))) {
        char path[256] = {};
        hx_panel_toast(hx_act_screenshot(path, sizeof(path)) == 0 ? "已截屏" : "截屏失败");
    }
    ImGui::SameLine();
    if (ImGui::Button("音量 -", ImVec2(bw, 0))) {
        hx_act_volume(-1);
        hx_panel_toast("音量 -");
    }
    ImGui::SameLine();
    if (ImGui::Button("音量 +", ImVec2(bw, 0))) {
        hx_act_volume(+1);
        hx_panel_toast("音量 +");
    }

    // 手电筒当前状态提示
    const int torch = hx_act_torch_state();
    if (torch >= 0) {
        ImGui::TextColored(torch ? ImVec4(0.98f, 0.74f, 0.31f, 1.0f) : ImVec4(0.55f, 0.60f, 0.70f, 1.0f),
                           torch ? "手电筒：开" : "手电筒：关");
    }
    if (g_panel_msg[0] && g_hx_motion.clock - g_panel_msg_at < 2.0f) {
        ImGui::TextColored(ImVec4(0.45f, 0.86f, 0.60f, 1.0f), "%s", g_panel_msg);
    }
    ImGui::Separator();
    if (ImGui::Button("关闭面板", ImVec2(-1, 0))) g_show_panel = false;

    ImGui::End();
    ImGui::PopStyleColor(6);
    ImGui::PopStyleVar(6);
    ImGui::PopFont();
}
void hx_open_panel() { g_show_panel = true; }

namespace {
double sx_fps_t0 = 0;
int    sx_fps_frames = 0;
float  sx_fps = 0.0f;
void sx_fps_tick() {
    using namespace std::chrono;
    const double now = duration<double>(steady_clock::now().time_since_epoch()).count();
    if (sx_fps_t0 <= 0) { sx_fps_t0 = now; return; }
    ++sx_fps_frames;
    const double dt = now - sx_fps_t0;
    if (dt >= 0.5) {
        sx_fps = (float)(sx_fps_frames / dt);
        sx_fps_frames = 0;
        sx_fps_t0 = now;
    }
}
} // namespace

// 人物形象：返回当前动画帧（面板展开时用）
ImTextureID hx_gif_frame(float dt) {
    static int   frame = 0;
    static float elapsed = 0.0f;
    if (!(congyv_gif.DS && congyv_gif.frames > 0)) return 0;
    elapsed += std::clamp(dt, 0.0f, 0.25f) * 1000.0f;
    for (int steps = 0; steps < congyv_gif.frames; ++steps) {
        const int delay = congyv_gif.delays ? std::max(20, congyv_gif.delays[frame]) : 100;
        if (elapsed < delay) break;
        elapsed -= delay;
        frame = (frame + 1) % congyv_gif.frames;
    }
    return (ImTextureID)congyv_gif.DS[frame];
}

// 是否需要满帧渲染（用于空闲降帧）
bool hx_ui_needs_frames() {
    if (g_hx_motion.animating) return true;
    if (g_show_panel || g_show_notice || g_show_exit) return true;
    if (g_hx_show_key_gate.load(std::memory_order_acquire)) return true;
    if (g_hx_motion.gate > 0.01f) return true;
    HxNotif nf{};
    float left = 0;
    if (hx_notify_active(&nf, &left)) return true;
    return false;
}

// ---------------- 屏幕软键盘 ----------------
// 这个浮层没有 IME，只能自己画一个。
// mode 0 = 输入卡密，mode 1 = 输入搜索关键词（仅 ASCII）
struct SoftKeyboard {
    bool open = false;
    int  mode = 0;
    char text[128] = {};
    int  max_len = 100;
};
static SoftKeyboard g_kb;

void hx_open_keyboard(int mode) {
    g_kb.open = true;
    g_kb.mode = mode;
    g_kb.text[0] = 0;
    g_kb.max_len = (mode == 0) ? 100 : 40;
}

static void hx_kb_push(const char *s) {
    size_t n = strlen(g_kb.text);
    size_t add = strlen(s);
    if (n + add >= (size_t)g_kb.max_len) add = (size_t)g_kb.max_len - n - 1;
    if (add > 0) {
        memcpy(g_kb.text + n, s, add);
        g_kb.text[n + add] = 0;
    }
}

static void hx_kb_backspace() {
    size_t n = strlen(g_kb.text);
    if (n > 0) g_kb.text[n - 1] = 0;
}

void hx_draw_keyboard(float sw, float sh) {
    if (!g_kb.open) return;
    const float short_edge = std::min(sw, sh);
    const float font = std::clamp(short_edge * 0.030f, 17.0f, 26.0f);
    const float panel_w = std::min(sw - 24.0f, std::clamp(short_edge * 0.92f, 340.0f, 700.0f));

    ImGui::SetNextWindowPos(ImVec2(sw * 0.5f, sh * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(panel_w, 0), ImGuiCond_Always);
    ImGui::PushFont(heiti_font, font);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 16));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 6));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6, 12));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.10f, 0.12f, 0.16f, 0.55f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.95f, 1.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.22f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.28f, 0.36f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.19f, 0.42f, 0.90f, 1.0f));

    ImGui::Begin("##shenyu_kb", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_AlwaysAutoResize);

    ImGui::TextColored(ImVec4(0.60f, 0.75f, 1.0f, 1.0f),
                       g_kb.mode == 0 ? "输入卡密" : "输入搜索关键词");
    // 回显
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const float h = ImGui::GetTextLineHeight() * 1.9f;
        ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + w, p.y + h),
                                                  IM_COL32(20, 22, 30, 255), 9.0f);
        const char *shown = g_kb.text[0] ? g_kb.text : " ";
        ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + 10, p.y + (h - ImGui::GetTextLineHeight()) * 0.5f),
                                            IM_COL32(230, 236, 255, 255), shown);
        ImGui::Dummy(ImVec2(w, h));
    }

    const float avail = ImGui::GetContentRegionAvail().x;
    const float gap = 6.0f;
    const float bw = (avail - gap * 9.0f) / 10.0f;

    const char *rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    for (int r = 0; r < 4; ++r) {
        const char *row = rows[r];
        const int n = (int)strlen(row);
        for (int i = 0; i < n; ++i) {
            char label[8];
            snprintf(label, sizeof(label), "%c##k%d_%d", row[i], r, i);
            if (ImGui::Button(label, ImVec2(bw, 46))) {
                char one[2] = {row[i], 0};
                hx_kb_push(one);
            }
            if (i + 1 < n) ImGui::SameLine(0, gap);
        }
    }

    ImGui::Separator();
    if (ImGui::Button("删除", ImVec2(bw * 2 + gap, 46))) hx_kb_backspace();
    ImGui::SameLine(0, gap);
    if (ImGui::Button("清空", ImVec2(bw * 2 + gap, 46))) g_kb.text[0] = 0;
    ImGui::SameLine(0, gap);
    if (ImGui::Button("空格", ImVec2(bw * 2 + gap, 46))) hx_kb_push(" ");
    ImGui::SameLine(0, gap);
    if (ImGui::Button("取消", ImVec2(bw * 2 + gap, 46))) g_kb.open = false;
    ImGui::SameLine(0, gap);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.19f, 0.42f, 0.90f, 1.0f));
    if (ImGui::Button("确定", ImVec2(0, 46))) {
        if (g_kb.text[0]) {
            if (g_kb.mode == 0) {
                snprintf(g_hx_key_input, sizeof(g_hx_key_input), "%s", g_kb.text);
                g_kb.open = false;
                hx_start_job(1);
            } else {
                char kw[128];
                snprintf(kw, sizeof(kw), "%s", g_kb.text);
                g_kb.open = false;
                hx_start_search_with(kw);
            }
        }
    }
    ImGui::PopStyleColor();

    ImGui::End();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(5);
    ImGui::PopFont();
}
void Layout_tick_UI(bool *main_thread_flag) {
    hx_settings_tick();
    // 面板/弹窗打开时独占触摸，避免点击穿透到底层
    {
        // 只在面板/软键盘/搜索框打开时独占；公告和退出菜单不独占（降低锁死风险）
        const bool want_block = hx_settings_get("guard", 1) &&
                                (g_show_panel || g_search.open || g_kb.open);
        hx_touchguard_set(want_block);
        hx_touchguard_tick();
    }
    // 面板展开时让系统帮忙模糊背后内容（Java 辅助进程 + FLAG_BLUR_BEHIND）
    if (hx_settings_get("blur", 1)) {
        if (g_show_panel) {
            const float sw = (float)displayInfo.width;
            const float sh = (float)displayInfo.height;
            const float se = (sw < sh) ? sw : sh;
            float pw = se * 0.85f;
            if (pw < 280.0f) pw = 280.0f;
            if (pw > 560.0f) pw = 560.0f;
            if (pw > sw - 24.0f) pw = sw - 24.0f;
            float ph = sh * 0.80f;
            if (ph > 660.0f) ph = 660.0f;
            hx_blur_set((int)(sw * 0.5f - pw * 0.5f) - 12,
                        (int)(sh * 0.5f - ph * 0.5f) - 12,
                        (int)pw + 24, (int)ph + 24, 45, true);
        } else {
            hx_blur_set(0, 0, 0, 0, 0, false);
        }
    }
    sx_fps_tick();
    // 启动公告：不管联网策略线程何时就绪，启动约 0.6 秒后必定弹一次
    {
        static bool notice_done = false;
        static int  frames = 0;
        if (!notice_done) {
            ++frames;
            const bool gate_open = g_hx_show_key_gate.load(std::memory_order_acquire) ||
                                   g_hx_motion.gate > 0.02f;
            if (frames > 36 && !gate_open) {
                g_show_notice = true;
                notice_done = true;
            }
        }
    }
    if (g_hx_autoplay) {
        g_hx_autoplay = false;
        hx_player_rescan();
        hx_player_play_index(g_hx_autoplay_index);
    }
    hx_policy_tick();
    const float screen_w=static_cast<float>(native_window_screen_x);
    const float screen_h=static_cast<float>(native_window_screen_y);
    if(screen_w<=0||screen_h<=0) return;
    if(!g_hx_key_checked) {
        g_hx_key_checked=true;
        HxConfig cfg; std::string error;
        if(hx_load_config(cfg,error)) {
            g_hx_license=cfg.license;
            std::snprintf(g_hx_key_input,sizeof(g_hx_key_input),"%s",cfg.license.c_str());
            g_hx_key_ready.store(true,std::memory_order_release);
        } else {
            __android_log_print(ANDROID_LOG_INFO,"HxIsland","Key cache: %s",error.c_str());
            g_hx_show_key_gate.store(true,std::memory_order_release);
        }
    }
    static bool assets_loaded=false;
    if(!assets_loaded && graphics) {
        assets_loaded=true;
        picture_image=graphics->LoadTextureFromMemory(
            const_cast<unsigned char*>(g_picture_jpg_start),static_cast<int>(EmbeddedAssets::PictureSize()));
        congyv_gif=graphics->LoadTextureFromMemory_gif(
            const_cast<unsigned char*>(g_congyv_gif_start),static_cast<int>(EmbeddedAssets::CongyvGifSize()));
    }
    auto now=std::chrono::steady_clock::now();
    float dt=g_hx_last_frame==std::chrono::steady_clock::time_point{}?1.0f/60.0f:
        std::chrono::duration<float>(now-g_hx_last_frame).count();
    g_hx_last_frame=now;
    g_hx_motion.step(dt,g_hx_show_key_gate.load(std::memory_order_acquire),
        g_hx_busy.load(std::memory_order_acquire),g_hx_result.load(std::memory_order_acquire),g_hx_active.load(std::memory_order_acquire));
    const ImGuiWindowFlags flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|
        ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::SetNextWindowPos(ImVec2(0,0),ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(screen_w,screen_h),ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::Begin("##hx_island_canvas",nullptr,flags);
    ImDrawList* draw=ImGui::GetWindowDrawList();
    const auto dims=hx_island_dimensions(screen_w, screen_h);
    const auto place=hx_island_placement(screen_w, screen_h,static_cast<float>(g_hx_top),dims);
    g_hx_spring.step(dt);
    const int motion_result=g_hx_result.load(std::memory_order_acquire);
    g_hx_fluid.step(dt,g_hx_busy.load(std::memory_order_acquire),g_hx_spring.pressed,motion_result,g_hx_motion.event_age);
    const float celebration=motion_result>=0?0.018f*std::sin(g_hx_motion.event_age*18.0f)*std::exp(-g_hx_motion.event_age*5.0f):0;
    const float scale=std::clamp(1.0f+g_hx_spring.offset+celebration,0.90f,1.05f);
    const float width=std::min(dims.width*scale*g_hx_fluid.width,std::min(screen_w,screen_h)-32),height=dims.height*scale*g_hx_fluid.height;
    const bool failed=motion_result<-2 || motion_result==-1;
    const float shake=failed?std::sin(g_hx_motion.event_age*52)*std::exp(-g_hx_motion.event_age*10)*3:0;
    const float physical_x=place.landscape?std::max(place.center_x,height*0.5f+8):place.center_x+shake;
    const float physical_y=place.landscape?place.center_y+shake:std::max(place.center_y,height*0.5f+8);
    const float draw_center_x=place.landscape?screen_w*0.5f:physical_x;
    const float draw_center_y=place.landscape?screen_h*0.5f:physical_y;
    const float x=draw_center_x-width*0.5f,y=draw_center_y-height*0.5f,radius=height*0.5f;
    const float hit_w=place.landscape?height:width,hit_h=place.landscape?width:height;
    constexpr float hit_scale=1.12f;
    ImGui::SetCursorScreenPos(ImVec2(physical_x-hit_w*hit_scale*0.5f,physical_y-hit_h*hit_scale*0.5f));
    ImGui::InvisibleButton("##hx_island_hit",ImVec2(hit_w*hit_scale,hit_h*hit_scale));
    const bool held=ImGui::IsItemActive();
    // 亮屏 -> 重新上锁
    {
        static int last_screen = 1;
        const int screen_now = hx_screen_on();
        if (last_screen == 0 && screen_now == 1) g_island_locked = true;
        last_screen = screen_now;
    }
    const bool long_press=!g_island_locked &&
        g_hx_motion.hold(held,ImGui::IsItemActivated(),dt,5.0f);
    // 锁定态：长按 3 秒解锁
    if(g_island_locked &&
       g_hx_motion.hold(held,ImGui::IsItemActivated(),dt,3.0f)) {
        g_island_locked=false;
        g_hx_motion.event_age=0;
        g_hx_motion.ripple_age=0;
    }
    g_hx_spring.pressed=held;
    const bool can_interact=!g_island_locked&&!g_hx_busy.load(std::memory_order_acquire)&&g_hx_motion.gate<0.01f&&!g_show_exit&&!g_show_notice;
    if(long_press) {
        g_show_exit=true;
        g_hx_motion.ripple_age=0;
    }

    // ---- 手势：轻点展开，左右滑切歌，上滑播放暂停，下滑收起 ----
    {
        static ImVec2 press_pos{};
        static bool   pressed=false;
        const ImGuiIO& io=ImGui::GetIO();
        if(ImGui::IsItemActivated()) { press_pos=io.MousePos; pressed=true; }
        if(pressed&&ImGui::IsItemDeactivated()) {
            pressed=false;
            const float dx=io.MousePos.x-press_pos.x;
            const float dy=io.MousePos.y-press_pos.y;
            const float adx=std::fabs(dx),ady=std::fabs(dy);
            if(can_interact&&!g_hx_motion.long_fired) {
                if(adx>48.0f&&adx>ady*1.4f) {                 // 左右滑 -> 切歌
                    g_hx_motion.ripple_age=0;
                    if(dx>0) hx_player_next(); else hx_player_prev();
                } else if(ady>48.0f) {                        // 上下滑
                    g_hx_motion.ripple_age=0;
                    if(dy<0) hx_player_toggle();              // 上滑 -> 播放/暂停
                    else g_show_panel=false;                  // 下滑 -> 收起面板
                } else {                                      // 轻点
                    g_hx_motion.ripple_age=0;
                    hx_handle_island_click();
                }
            }
        }
    }
    // 充电中：胶囊底部一条绿色电量进度
    {
        const int cap=hx_battery_capacity();
        if(hx_battery_charging()&&cap>=0) {
            const float inset=height*0.22f;
            const float bar_w=(width-inset*2.0f)*std::clamp(cap/100.0f,0.0f,1.0f);
            const float bar_y=y+height-6.0f;
            draw->AddLine(ImVec2(x+inset,bar_y),ImVec2(x+width-inset,bar_y),
                          IM_COL32(255,255,255,20),2.5f);
            if(bar_w>0.5f)
                draw->AddLine(ImVec2(x+inset,bar_y),ImVec2(x+inset+bar_w,bar_y),
                              IM_COL32(70,235,159,220),2.5f);
        }
    }
    const int first_island_vertex = draw->VtxBuffer.Size;
    const int first_island_command=std::max(0,draw->CmdBuffer.Size-1);
    for(int i=3;i>0;--i) {
        const float spread=float(i)*2.0f;
        draw->AddRectFilled(ImVec2(x-spread,y+2-spread),ImVec2(x+width+spread,y+height+2+spread),
            IM_COL32(0,0,0,12),radius+spread);
    }
    draw->AddRectFilled(ImVec2(x-2,y+4),ImVec2(x+width+2,y+height+5),IM_COL32(0,0,0,70),radius+2);
    if(motion_result>=0 && g_hx_motion.event_age<0.9f) {
        const float t=g_hx_motion.event_age/0.9f;
        for(int ring=0;ring<3;++ring) {
            const float spread=height*(0.08f+0.15f*t)+ring*2.0f;
            draw->AddRect(ImVec2(x-spread,y-spread),ImVec2(x+width+spread,y+height+spread),
                IM_COL32(68,225,158,int(38*(1-t)*(1-t))),radius+spread,2.0f,ImDrawFlags_None);
        }
    }
    draw->AddRectFilled(ImVec2(x,y),ImVec2(x+width,y+height),IM_COL32(14,15,19,252),radius);
    draw->AddRect(ImVec2(x+0.5f,y+0.5f),ImVec2(x+width-0.5f,y+height-0.5f),IM_COL32(255,255,255,18),radius,1.0f,(ImDrawFlags)0);
    const bool busy=g_hx_busy.load(std::memory_order_acquire);
    const int active=g_hx_active.load(std::memory_order_acquire);
    const float event_light=std::clamp(1-g_hx_motion.event_age/1.8f,0.0f,1.0f);
    const float charge=held?std::clamp(g_hx_motion.held_time/0.65f,0.0f,1.0f):0;
    hx_fluid_light(draw,x,y,width,height,g_hx_motion.clock,
        std::max({busy?0.85f:0.0f,event_light,charge,g_island_locked?0.95f:0.0f}),
        !busy&&motion_result>=0,failed);
    if(!busy && motion_result>0 && g_hx_motion.event_age<0.8f) {
        const float t=g_hx_motion.event_age/0.8f;
        for(int spark=0;spark<6;++spark) {
            ImVec2 point=hx_capsule_edge(x,y,width,height,spark/6.0f+0.05f);
            const float dx=point.x-draw_center_x,dy=point.y-draw_center_y;
            const float distance=std::max(1.0f,std::sqrt(dx*dx+dy*dy));
            point.x+=dx/distance*t*height*0.24f;point.y+=dy/distance*t*height*0.24f;
            draw->AddCircleFilled(point,1.5f*(1-t),IM_COL32(160,255,214,int(180*(1-t)*(1-t))),10);
        }
    }
    if(g_hx_motion.ripple_age<0.60f) {
        const float t=g_hx_motion.ripple_age/0.60f;
        const float spread=height*0.15f*t;
        draw->AddRect(ImVec2(x-spread,y-spread),ImVec2(x+width+spread,y+height+spread),
            IM_COL32(130,180,255,int(120*(1-t)*(1-t))),radius+spread,1.5f,ImDrawFlags_None);
    }
    const ImVec2 indicator(x+width-height*0.40f,y+height*0.37f);
    if(g_hx_motion.busy_mix>0.01f) hx_spinner(draw,indicator,height*0.13f,IM_COL32(119,177,255,int(255*g_hx_motion.busy_mix)),g_hx_motion.clock);
    if(!busy && g_hx_motion.event_age<1.5f && motion_result>=0) {
        const float reveal=std::clamp(g_hx_motion.event_age/0.22f,0.0f,1.0f);
        const float r=height*0.12f;
        draw->AddCircleFilled(indicator,r*1.45f,IM_COL32(50,210,130,int(30*reveal)),24);
        const ImVec2 p0(indicator.x-r*0.7f,indicator.y),p1(indicator.x-r*0.12f,indicator.y+r*0.5f),p2(indicator.x+r*0.8f,indicator.y-r*0.6f);
        if(reveal<0.45f) draw->AddLine(p0,ImVec2(p0.x+(p1.x-p0.x)*reveal/0.45f,p0.y+(p1.y-p0.y)*reveal/0.45f),IM_COL32(85,235,157,255),2.2f);
        else {
            draw->AddLine(p0,p1,IM_COL32(85,235,157,255),2.2f);
            const float u=(reveal-0.45f)/0.55f;
            draw->AddLine(p1,ImVec2(p1.x+(p2.x-p1.x)*u,p1.y+(p2.y-p1.y)*u),IM_COL32(85,235,157,255),2.2f);
        }
    }
    if(held && g_hx_motion.held_time>0.12f) {
        const float progress=std::clamp(g_hx_motion.held_time/5.0f,0.0f,1.0f);
        draw->AddCircle(indicator,height*0.17f,IM_COL32(95,116,150,100),32,2);
        draw->PathArcTo(indicator,height*0.17f,-1.5708f,-1.5708f+6.28318f*progress,36);
        draw->PathStroke(IM_COL32(160,199,255,255),ImDrawFlags_None,2.5f);
    }
    const float on=g_hx_motion.active_mix,working=g_hx_motion.busy_mix;
    const ImU32 dot_color=ImGui::ColorConvertFloat4ToU32(ImVec4(
        ((115+(58-115)*on)*(1-working)+242*working)/255.0f,
        ((121+(231-121)*on)*(1-working)+181*working)/255.0f,
        ((131+(125-131)*on)*(1-working)+65*working)/255.0f,1));
    const auto type=hx_island_typography(dims);
    static int asset_frame=0;
    static float asset_elapsed=0.0f;
    // 收起态只显示状态点；摄像头占用亮红、录音亮绿（类似系统隐私指示）
    {
        const int pv = hx_settings_get("privacy", 1) ? hx_privacy_state() : 0;
        ImU32 dc = (pv & 1) ? IM_COL32(255,72,72,255)
                 : (pv & 2) ? IM_COL32(64,224,128,255)
                 : dot_color;
        const float dr = (pv != 0) ? type.dot * 1.35f : type.dot;
        const ImVec2 dp(x + std::max(16.0f, width * 0.11f), y + height * 0.50f);
        if (pv & 1) draw->AddCircleFilled(dp, dr * 1.9f, IM_COL32(255,72,72,40), 20);
        if (pv & 2) draw->AddCircleFilled(dp, dr * 1.9f, IM_COL32(64,224,128,40), 20);
        draw->AddCircleFilled(dp, dr, dc, 20);
    }
    const int job=g_hx_job.load(std::memory_order_acquire);
    const int result=g_hx_result.load(std::memory_order_acquire);
    // ---- 胶囊内容改为音乐信息 ----
    HxPlayerSnapshot ps{};
    hx_player_snapshot(&ps);
    static char sx_name[64];
    static char sx_status[96];

    // 优先级：新通知 > 正在播放 > 空闲（时间 + 网络延迟）
    HxNotif nf{};
    float left = 0;
    const bool showing_notif = (!g_island_locked) && hx_settings_get("notify",1) && (hx_notify_active(&nf,&left) != 0);
    if(g_island_locked) {
        // 长按进度
        const float hold = std::clamp(g_hx_motion.held_time / 3.0f, 0.0f, 1.0f);
        snprintf(sx_name, sizeof(sx_name), "已锁定");
        if (hold > 0.02f)
            snprintf(sx_status, sizeof(sx_status), "松手取消  %d%%", (int)(hold * 100));
        else
            snprintf(sx_status, sizeof(sx_status), "长按 3 秒解锁");
    } else if(showing_notif) {
        snprintf(sx_name,sizeof(sx_name),"%s",nf.title);
        snprintf(sx_status,sizeof(sx_status),"%s",nf.text);
    } else if(ps.valid) {
        // 名字用歌名，太长就截断（按 UTF-8 字符算）
        const char* src=ps.title;
        int chars=0; size_t cut=0;
        for(size_t i=0; src[i]; ) {
            unsigned char ch=(unsigned char)src[i];
            size_t step=ch>=0xF0?4:ch>=0xE0?3:ch>=0xC0?2:1;
            if(chars>=24) break;
            i+=step; cut=i; ++chars;
        }
        snprintf(sx_name,sizeof(sx_name),"%.*s",(int)cut,src);
        const int pm=ps.pos_ms/1000,dm=ps.dur_ms/1000;
        if(ps.busy==2&&ps.dl_pct>=0) snprintf(sx_status,sizeof(sx_status),"下载中 %d%%",ps.dl_pct);
        else if(ps.busy==2)          snprintf(sx_status,sizeof(sx_status),"正在下载…");
        else if(ps.busy&&ps.playing) snprintf(sx_status,sizeof(sx_status),"加载中…");
        else if(ps.playing)     snprintf(sx_status,sizeof(sx_status),"播放中  %d:%02d / %d:%02d",pm/60,pm%60,dm/60,dm%60);
        else                    snprintf(sx_status,sizeof(sx_status),"已暂停  %d:%02d / %d:%02d",pm/60,pm%60,dm/60,dm%60);
    } else {
        // 空闲常驻：时间 + 网络延迟
        const time_t now=time(nullptr);
        struct tm tmv{};
        localtime_r(&now,&tmv);
        snprintf(sx_name,sizeof(sx_name),"%02d:%02d",tmv.tm_hour,tmv.tm_min);
        // 状态行每 0.5 秒才重算一次；网速做平滑，避免数字一直闪
        static char  s_cached[96] = {};
        static int   s_tick = -1;
        static double s_smooth_bps = 0;
        const int tick = (int)(g_hx_motion.clock * 2.0f);
        if (tick != s_tick) {
            s_tick = tick;
            const double target = (double)hx_net_speed_bps();
            s_smooth_bps = (s_smooth_bps <= 0.0) ? target : s_smooth_bps * 0.6 + target * 0.4;

            const int ms = hx_net_latency();
            char spd[24];
            const double v = s_smooth_bps;
            if (v >= 1024.0 * 1024.0)  snprintf(spd, sizeof(spd), "%.1fM", v / (1024.0 * 1024.0));
            else if (v >= 10240.0)     snprintf(spd, sizeof(spd), "%.0fK", v / 1024.0);
            else if (v >= 1024.0)      snprintf(spd, sizeof(spd), "%.1fK", v / 1024.0);
            else                       snprintf(spd, sizeof(spd), "0");

            if (ms >= 0)
                snprintf(s_cached, sizeof(s_cached), "%dms · %s · %.0ffps", ms, spd, (double)sx_fps);
            else
                snprintf(s_cached, sizeof(s_cached), "%s · %.0ffps", spd, (double)sx_fps);
        }
        snprintf(sx_status, sizeof(sx_status), "%s", s_cached);
    }
    const float name_size=std::clamp(height*(0.40f-0.08f*g_hx_fluid.details),12.0f,46.0f);
    ImVec2 name_sz=heiti_font?heiti_font->CalcTextSizeA(name_size,FLT_MAX,0.0f,sx_name):ImGui::CalcTextSize(sx_name);
    // 现在状态行常驻显示（时间/延迟/通知内容），不再跟随交互状态淡入淡出
    const float status_presence=std::max(g_hx_fluid.details,0.85f);
    const float name_y=y+(height-name_size)*0.45f*(1-status_presence)+height*0.16f*status_presence;

    // 歌名超出胶囊宽度时跑马灯滚动（两端停顿），否则居中
    {
        const float inset=height*0.62f;
        const float avail=std::max(16.0f,width-inset*2.0f);
        float name_x;
        if(name_sz.x<=avail) {
            name_x=x+(width-name_sz.x)*0.5f;
        } else {
            const float travel=name_sz.x-avail;
            const float speed=26.0f;                 // 像素/秒
            const float pause=1.1f;                  // 两端各停一秒
            const float move=travel/speed;
            const float cycle=(pause+move)*2.0f;
            const float t=std::fmod(g_hx_motion.clock,cycle);
            float off;
            if(t<pause)                                 off=0.0f;
            else if(t<pause+move)                       off=(t-pause)*speed;
            else if(t<pause*2+move)                     off=travel;
            else                                        off=travel-(t-pause*2-move)*speed;
            if(off<0.0f) off=0.0f;
            if(off>travel) off=travel;
            name_x=x+inset-off;
        }
        draw->PushClipRect(ImVec2(x+inset,y),ImVec2(x+width-inset,y+height),true);
        hx_draw_text(draw,sx_name,ImVec2(name_x,name_y),name_size,IM_COL32(250,250,252,255));
        draw->PopClipRect();
    }
    if(status_presence>0.01f) {
        const char* status=sx_status;
        const ImU32 color=showing_notif?IM_COL32(120,180,255,255)
            :ps.valid&&ps.playing?IM_COL32(62,236,134,255)
            :ps.valid?IM_COL32(248,188,79,255):IM_COL32(197,202,210,255);
        const float small=std::clamp(height*0.21f,10.0f,26.0f);
        ImVec2 status_sz=heiti_font?heiti_font->CalcTextSizeA(small,FLT_MAX,0,status):ImGui::CalcTextSize(status);
        const int fade_start=draw->VtxBuffer.Size;
        hx_status_transition(draw,status,x+height*0.90f,x+width-height*0.90f,
            y+height*0.62f,small,color,dt);
        for(int v=fade_start;v<draw->VtxBuffer.Size;++v) {
            ImU32& c=draw->VtxBuffer[v].col;
            c=(c&0x00ffffffu)|(ImU32(((c>>24)&255)*status_presence)<<24);
        }
    }
    if(place.landscape) for(int i=first_island_vertex;i<draw->VtxBuffer.Size;++i) {
        ImVec2& p=draw->VtxBuffer[i].pos; const float dx=p.x-draw_center_x,dy=p.y-draw_center_y;
        p.x = physical_x + dy; p.y = physical_y - dx;
    }
    if(place.landscape) for(int i=first_island_command;i<draw->CmdBuffer.Size;++i) {
        ImVec4& clip=draw->CmdBuffer[i].ClipRect;
        if(clip.x<=0 && clip.y<=0 && clip.z>=screen_w && clip.w>=screen_h)continue;
        const ImVec4 old=clip;
        clip=ImVec4(std::clamp(physical_x+old.y-draw_center_y,0.0f,screen_w),
            std::clamp(physical_y-old.z+draw_center_x,0.0f,screen_h),
            std::clamp(physical_x+old.w-draw_center_y,0.0f,screen_w),
            std::clamp(physical_y-old.x+draw_center_x,0.0f,screen_h));
    }
    ImGui::End(); ImGui::PopStyleVar();
    hx_draw_license_gate(screen_w,screen_h);
    hx_management_ui(screen_w,screen_h,main_thread_flag);
    hx_draw_panel_scrim(screen_w,screen_h);
    hx_draw_action_panel(screen_w,screen_h);
    hx_draw_search_dialog(screen_w,screen_h);
    hx_draw_keyboard(screen_w,screen_h);
    if(!busy && result>=0 && g_hx_motion.event_age<2.4f && g_hx_motion.gate<0.1f) {
        const float age=g_hx_motion.event_age;
        const float alpha=std::min(std::clamp(age/0.15f,0.0f,1.0f),std::clamp((2.4f-age)/0.3f,0.0f,1.0f));
        ImGui::SetNextWindowPos(ImVec2(screen_w*0.5f,screen_h-std::max(40.0f,screen_h*0.08f)+12*(1-alpha)),ImGuiCond_Always,ImVec2(0.5f,1));
        ImGui::SetNextWindowBgAlpha(0.95f*alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha,alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,16);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(20,14));
        ImGui::PushFont(heiti_font,std::clamp(std::min(screen_w,screen_h)*0.03f,17.0f,26.0f));
        ImGui::Begin("##hx_state_toast",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.60f,0.94f,0.77f,1),"%s",result==1?"规则已开启":result==0?"规则已关闭":result==2?"登录成功，点击灵动岛继续":"验证通过，再次点击获取规则");
        ImGui::End();ImGui::PopFont();ImGui::PopStyleVar(3);
    }
    if(!busy && (result==-6||result==-7)) {
        ImGui::SetNextWindowPos(ImVec2(screen_w*0.5f,screen_h*0.5f),ImGuiCond_Always,ImVec2(0.5f,0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(480.0f,screen_w-32.0f),0),ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),ImVec2(screen_w-24,screen_h-24));
        ImGui::PushFont(heiti_font,std::clamp(std::min(screen_w,screen_h)*0.03f,18.0f,26.0f));
        ImGui::Begin(result==-7?"规则应用未完成":"规则下载未完成",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoCollapse);
        ImGui::TextWrapped("%s",g_hx_request_error.c_str());
        ImGui::TextWrapped("重新点击灵动岛会先验证授权 再次点击下载规则");
        if(ImGui::Button("重新验证"))hx_start_job(2);
        ImGui::SameLine();
        if(ImGui::Button("知道了"))g_hx_result.store(-2,std::memory_order_release);
        ImGui::End();
        ImGui::PopFont();
    }
}

void hx_start_probe() {
    if(g_hx_busy.exchange(true,std::memory_order_acq_rel)) return;
    if(g_hx_worker.joinable()) g_hx_worker.join();
    g_hx_worker=std::thread([]{
        const int state=hx_filter_state();
        if(state>=0) g_hx_active.store(state,std::memory_order_release);
        g_hx_busy.store(false,std::memory_order_release);
    });
}
int hx_current_target_fps() {
    if(g_hx_fluid.moving)return 60;
    if(g_hx_motion.animating || g_hx_busy.load(std::memory_order_acquire) || g_hx_spring.pressed) return 60;
    if(g_hx_motion.gate>0 || g_show_exit || g_show_notice) return 30;
    return hx_select_fps(g_hx_spring.pressed,g_hx_spring.offset,g_hx_spring.velocity,
                         g_hx_busy.load(std::memory_order_acquire));
}

void hx_wait_for_worker() {
    if(g_hx_worker.joinable()) g_hx_worker.join();
    if(g_policy_worker.joinable())g_policy_worker.join();
}
