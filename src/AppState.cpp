/*
 * ESP32 Audio Spectrum Analyzer - Bluetooth A2DP real-time FFT spectrum display
 * Copyright (C) 2026  The Project Contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "AppState.h"

static_assert(sizeof(BitmapFontHeader) == 20, "BitmapFontHeader size mismatch");
static_assert(sizeof(BitmapFontGlyph) == 24, "BitmapFontGlyph size mismatch");

// 硬件与库对象
LGFX tft;
SPIClass sdSpi(VSPI);
ArduinoFFT<float> FFT;
Preferences prefs;

// FFT 缓冲区
float vReal[FFT_SIZE];
float vImag[FFT_SIZE];
float hammingWindow[FFT_SIZE / 2];

// 音频环形缓冲区
int16_t sampleRing[2][RING_FRAMES];
volatile uint32_t ringWritePos = 0;
volatile uint32_t ringFrameCount = 0;
uint32_t audioWritePos = 0;
uint32_t audioFrameCount = 0;
uint32_t lastSnapshotWritePos = 0;
uint32_t perfRamLastSampleMs = 0;
uint32_t perfRamUsedKb = 0;
uint8_t perfRamUsedPercent = 0;
bool snapshotPrimed = false;
uint32_t perfSpiBytes = 0;
float perfSpiKbps = 0.0f;
int16_t perfLastDrawnSpiKbps = -1;

// 频谱和电平当前状态
float barNow[BANDS];
float peakNow[BANDS];
int16_t prevSeg[BANDS];
int16_t prevPeakSeg[BANDS];

// 每个频段对应的 FFT bin
int bandBinStart[BANDS];
int bandBinEnd[BANDS];
float bandTiltDb[BANDS];

int leftMeterPrev = 0;
int rightMeterPrev = 0;
float leftMeterSmoothed = 0.0f;
float rightMeterSmoothed = 0.0f;
float leftRms = 0.0f;
float rightRms = 0.0f;

// 播放状态与歌曲信息
volatile esp_avrc_playback_stat_t playState = ESP_AVRC_PLAYBACK_PLAYING;
volatile esp_a2d_audio_state_t audioState = ESP_A2D_AUDIO_STATE_STOPPED;
char titleText[META_TEXT_MAX_LEN] = "-";
char artistText[META_TEXT_MAX_LEN] = "-";
std::string drawTitle = "";
std::string drawArtist = "";

// 字幕滚动状态
int16_t titleScrollX = 0;
int16_t artistScrollX = 0;
int16_t titleWidthPx = 6;
int16_t artistWidthPx = 6;
uint32_t lastScrollMs = 0;
bool lastPaused = false;
bool metaDirty = true;
bool titleLineDirty = true;
bool artistLineDirty = true;
bool dualScrollDrawTitleNext = true;
bool artistScrollWaitingForTitle = false;

// SD 字体加载状态
bool sdOk = false;
bool titleFontPresent = false;
bool artistFontPresent = false;

// 蓝牙连接与音量保存状态
bool a2dpConnected = false;
bool volumeRestorePending = false;
bool volumeSavePending = false;
uint8_t savedA2dpVolume = DEFAULT_A2DP_VOLUME;
uint8_t pendingSavedA2dpVolume = DEFAULT_A2DP_VOLUME;
uint32_t a2dpConnectedAtMs = 0;
uint32_t volumeChangedAtMs = 0;
bool perfOverlayEnabled = true;
uint32_t schedulerPendingFrames = 0;
uint8_t lowPriorityTaskCursor = 0;

// 左右声道电平颜色缓存
uint16_t meterGradient[METER_W];

// 中断共享数据保护锁
portMUX_TYPE audioMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE metaMux = portMUX_INITIALIZER_UNLOCKED;
// 字体与文字运行状态
BitmapFont titleFont;
BitmapFont artistFont;
TextSpriteCache titleSprite;
TextSpriteCache artistSprite;
LineCanvasCache titleLineCanvas;
LineCanvasCache artistLineCanvas;
Print *a2dpNullOutput = nullptr;
MetaPreheatState metaPreheat;
// 性能统计状态
uint32_t perfFrameCount = 0;
uint32_t perfLastSampleMs = 0;
float perfFps = 0.0f;
int16_t perfLastDrawnFps = -1;
bool perfRamDirty = true;
