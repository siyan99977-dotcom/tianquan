#pragma once

// 电池状态（sysfs，读取开销极低）
int hx_battery_capacity(void);   // 0-100，-1 表示读不到
int hx_battery_charging(void);   // 1 = 正在充电
