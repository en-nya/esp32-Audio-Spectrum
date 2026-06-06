// 声明蓝牙音频输入回调和音频状态更新接口。
#pragma once
#include <Arduino.h>
#include <esp_a2dp_api.h>
void audioDataCallback(const uint8_t *data, uint32_t len);
void a2dpAudioStateCallback(esp_a2d_audio_state_t state, void *);
