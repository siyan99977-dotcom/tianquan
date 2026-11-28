// 网络过滤功能已剥离（本项目只做灵动岛 UI + 音乐 + 系统工具）。
// 这里提供空实现，保证 draw_Gui.cpp 的状态机与按钮逻辑可以链接并通过。
extern "C" int hx_filter_state() { return 0; }
extern "C" int hx_filter_set(const char*, int) { return 0; }
extern "C" int hx_filter_set_many(const char *const *, int, int) { return 0; }
extern "C" int hx_filter_set_rules(const int *, const char *const *, int, int) { return 0; }

// main.cpp 里的命令行入口（原实现在 HxNetfilter.cpp 中随过滤功能一起剥离）
extern "C" int cli_main(long, char**) { return 0; }