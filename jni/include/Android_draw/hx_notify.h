#pragma once

// 通知上岛：轮询 dumpsys notification，取最新一条显示在胶囊上
// 需要 root（进程本身就是 root）

struct HxNotif {
    char pkg[96];
    char title[128];
    char text[192];
    long long when;      // 通知时间戳（毫秒）
};

// 启动轮询线程
void hx_notify_start(void);

// UI 侧调用：如果当前有一条"新通知"要展示，返回 1 并填充 out / 剩余秒数
int hx_notify_active(HxNotif *out, float *remaining);

// 关闭当前展示（用户点了）
void hx_notify_dismiss(void);

// 屏幕是否亮着（熄屏时主循环停止渲染省电）
int  hx_screen_on(void);
