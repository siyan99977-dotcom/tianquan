#pragma once

// 运行期开关：/data/local/shenyu/settings.conf（key=value）
// 岛进程每帧调用 tick()，文件变化时自动重新加载。

void hx_settings_init(void);
void hx_settings_tick(void);          // 每帧调用，内部限频
int  hx_settings_get(const char *key, int def);

// 给 HTTP 端用：写入某个键（会落盘）
int  hx_settings_set(const char *key, int value);

// 导出为 "k=v\nk=v" 形式，返回写入字节数
int  hx_settings_dump(char *out, int out_size);
