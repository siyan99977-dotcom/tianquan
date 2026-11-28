#pragma once

// 隐私指示：摄像头 / 麦克风是否正在被使用
// 返回值位掩码：1 = 摄像头，2 = 麦克风
int hx_privacy_start(void);
int hx_privacy_state(void);
