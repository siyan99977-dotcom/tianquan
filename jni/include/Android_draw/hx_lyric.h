#pragma once

// 歌词：解析 LRC，按播放进度取当前行
void hx_lyric_set_lrc(const char *lrc_text);   // 传入 LRC 原文（空串 = 清除）
void hx_lyric_clear(void);

// 取当前行及前后各一行；返回 1 表示有歌词
// cur / prev / next 可以为 nullptr
int  hx_lyric_at(int pos_ms, char *cur, int cur_size,
                 char *prev, int prev_size,
                 char *next, int next_size);

// 是否已加载歌词
int  hx_lyric_loaded(void);

// 自动加载：本地读同名 .lrc，在线曲目走网易云歌词接口
void hx_lyric_load_for(const char *audio_path, const char *netease_id);
