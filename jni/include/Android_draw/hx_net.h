#pragma once

// 网络延迟：周期性 TCP 连接测试，缓存最近一次结果
void hx_net_start(void);

// 最近一次延迟（毫秒），-1 = 未知/失败
int  hx_net_latency(void);

// 调试：做一次测量并把失败原因写进 err
int  hx_net_probe(char *err, int err_size);

// 当前网络吞吐（字节/秒，上下行合计）
long long hx_net_speed_bps(void);
