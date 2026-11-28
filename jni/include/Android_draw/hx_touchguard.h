#pragma once

// 触摸隔离：面板打开时独占触摸设备，避免点击穿透到底层桌面/应用
void hx_touchguard_init(void);

// block = true 时独占（只有我们自己收到触摸），false 时恢复正常
void hx_touchguard_set(bool block);

// 主循环每帧调用，处理延迟抓取
void hx_touchguard_tick(void);
