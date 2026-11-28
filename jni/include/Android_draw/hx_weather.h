#pragma once

// 天气：Open-Meteo 免费接口（无需 API Key）
// 位置优先从系统定位读，读不到再退回 IP 定位
void hx_weather_start(void);

// 当前天气文本，如 "26° 多云"；没有数据返回 0
int  hx_weather_text(char *out, int out_size);

// 手动指定坐标（覆盖自动定位）
void hx_weather_set_location(double lat, double lon, const char *name);
