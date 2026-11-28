#pragma once

// 在线音乐：网易云歌曲外链接口
// 工程里已经静态链了 libcurl + OpenSSL，这里直接复用。
//
// 流程：
//   https://music.163.com/song/media/outer/url?id=<id>.mp3
//     -> 302 到 CDN 真实地址（可能是 http，需要允许降级）
//     -> 下载到本地缓存，再用 MediaExtractor 播放
int hx_online_download(const char *song_id, const char *out_path,
                       int *progress_percent, volatile int *cancel_flag,
                       char *err, int err_size);

// 是否有 libcurl 可用（编译期固定为 1）
int hx_online_available(void);

// 搜索结果
struct OnlineSong {
    long long id = 0;
    char name[128] = {};
    char artist[96] = {};
};

// 关键词搜索网易云歌曲，返回条数（<=max），失败返回负数
int hx_online_search(const char *keyword, OnlineSong *out, int max);
