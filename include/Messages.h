#pragma once

#include "Win.h"

// 播放线程把会话事件封成堆上的 Note，由界面线程接收并释放。
constexpr UINT WM_PLAYER_NOTE = WM_APP + 8;
// 一首结束。单独排队，避免在关闭会话的消息泵里重入打开下一首。
constexpr UINT WM_PLAY_ENDED = WM_APP + 9;
