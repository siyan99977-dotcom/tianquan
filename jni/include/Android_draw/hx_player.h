#pragma once

// 音乐播放器：MediaExtractor/MediaCodec 解码 + AAudio 输出
// 全 native，不依赖 Java 层。

struct HxPlayerSnapshot {
    int  valid;          // 1 = 有一首歌
    int  playing;        // 1 = 正在播放
    int  busy;           // 1 = 加载中, 2 = 下载中
    int  dl_pct;         // 下载百分比，-1 = 未知
    int  pos_ms;
    int  dur_ms;
    int  index;          // 当前曲目序号（从 0 开始）
    int  count;          // 曲库总数
    char title[160];
    char artist[96];
};

// 扫描目录并初始化播放器（目录不存在则创建）
void hx_player_init(const char *music_dir);

// 重新扫描目录
int  hx_player_rescan(void);

void hx_player_play_index(int index);
void hx_player_toggle(void);
void hx_player_next(void);
void hx_player_prev(void);
void hx_player_seek(int ms);
void hx_player_stop(void);

int  hx_player_snapshot(HxPlayerSnapshot *out);

// 取第 i 首的标题（用于曲库列表），返回 0 表示越界
int  hx_player_title(int i, char *out, int out_size);

// 播放模式：0=列表循环, 1=单曲循环, 2=随机
void hx_player_cycle_mode(void);
int  hx_player_mode(void);
