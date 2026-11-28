#pragma once

// 系统级背景模糊：起一个 Java 辅助进程，用 FLAG_BLUR_BEHIND 让
// SurfaceFlinger 帮忙模糊窗口背后的内容。只负责"毛玻璃"，不画任何东西。
void hx_blur_start(void);

// 面板展开时调用；visible=false 时收起
void hx_blur_set(int x, int y, int w, int h, int radius, bool visible);

void hx_blur_stop(void);
