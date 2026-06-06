// 声明蓝牙连接、AVRCP 回调以及音量恢复/保存接口。
#pragma once
#include <Arduino.h>
#include <esp_a2dp_api.h>
#include <esp_avrc_api.h>
void initBluetoothAudio();
void avrcConnectionCallback(bool connected);
void avrcPlaystatusCallback(esp_avrc_playback_stat_t playback);
void a2dpConnectionStateCallback(esp_a2d_connection_state_t state, void *);
void avrcVolumeCallback(int volume);
void restoreA2dpVolumeIfNeeded();
void saveA2dpVolumeIfNeeded();
