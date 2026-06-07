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

#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <esp_a2dp_api.h>
#include <esp_avrc_api.h>
#include <arduinoFFT.h>
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <string>
#include "lgfx_config.h"
#include "AppConfig.h"

extern LGFX tft;
extern SPIClass sdSpi;
extern ArduinoFFT<float> FFT;
extern Preferences prefs;

extern float vReal[FFT_SIZE];
extern float vImag[FFT_SIZE];
extern float hammingWindow[FFT_SIZE / 2];
extern int16_t sampleRing[2][RING_FRAMES];
extern volatile uint32_t ringWritePos;
extern volatile uint32_t ringFrameCount;
extern uint32_t audioWritePos;
extern uint32_t audioFrameCount;
extern uint32_t lastSnapshotWritePos;
extern uint32_t perfRamLastSampleMs;
extern uint32_t perfRamUsedKb;
extern uint8_t perfRamUsedPercent;
extern bool snapshotPrimed;
extern uint32_t perfSpiBytes;
extern float perfSpiKbps;
extern int16_t perfLastDrawnSpiKbps;
extern float barNow[BANDS];
extern float peakNow[BANDS];
extern int16_t prevSeg[BANDS];
extern int16_t prevPeakSeg[BANDS];
extern int bandBinStart[BANDS];
extern int bandBinEnd[BANDS];
extern float bandTiltDb[BANDS];
extern int leftMeterPrev;
extern int rightMeterPrev;
extern float leftMeterSmoothed;
extern float rightMeterSmoothed;
extern float leftRms;
extern float rightRms;
extern volatile esp_avrc_playback_stat_t playState;
extern volatile esp_a2d_audio_state_t audioState;
extern char titleText[META_TEXT_MAX_LEN];
extern char artistText[META_TEXT_MAX_LEN];
extern std::string drawTitle;
extern std::string drawArtist;
extern int16_t titleScrollX;
extern int16_t artistScrollX;
extern int16_t titleWidthPx;
extern int16_t artistWidthPx;
extern uint32_t lastScrollMs;
extern bool lastPaused;
extern bool metaDirty;
extern bool titleLineDirty;
extern bool artistLineDirty;
extern bool dualScrollDrawTitleNext;
extern bool artistScrollWaitingForTitle;
extern bool sdOk;
extern bool titleFontPresent;
extern bool artistFontPresent;
extern bool a2dpConnected;
extern bool volumeRestorePending;
extern bool volumeSavePending;
extern uint8_t savedA2dpVolume;
extern uint8_t pendingSavedA2dpVolume;
extern uint32_t a2dpConnectedAtMs;
extern uint32_t volumeChangedAtMs;
extern bool perfOverlayEnabled;
extern uint32_t schedulerPendingFrames;
extern uint8_t lowPriorityTaskCursor;
extern uint16_t meterGradient[METER_W];
extern portMUX_TYPE audioMux;
extern portMUX_TYPE metaMux;

using SchedulerTaskFn = void (*)(uint32_t nowMs);

struct SchedulerTask {
  SchedulerTaskFn run;
  uint32_t intervalMs;
  uint32_t lastRunMs;
};

struct __attribute__((packed)) BitmapFontHeader {
  char magic[4];
  uint16_t version;
  uint16_t pixelSize;
  uint16_t ascent;
  uint16_t descent;
  uint32_t glyphCount;
  uint32_t dataOffset;
};

struct __attribute__((packed)) BitmapFontGlyph {
  uint32_t codepoint;
  uint32_t bitmapOffset;
  uint32_t bitmapSize;
  uint16_t width;
  uint16_t height;
  uint16_t stride;
  int16_t advance;
  int16_t offsetX;
  int16_t offsetY;
};

struct CachedGlyph {
  bool valid;
  uint32_t codepoint;
  BitmapFontGlyph glyph;
  uint8_t bitmap[FONT_CACHE_MAX_BITMAP];
};

constexpr size_t FONT_BMP_PAGE_CACHE_SLOTS = 32;

struct FontPageRange {
  bool valid;
  uint32_t page;
  uint32_t start;
  uint32_t end;
};

struct BitmapFont {
  BitmapFontHeader header = {};
  File indexFile;
  CachedGlyph glyphCache[FONT_CACHE_SLOTS] = {};
  uint32_t missingGlyphCache[FONT_MISSING_CACHE_SLOTS] = {};
  FontPageRange bmpPageCache[FONT_BMP_PAGE_CACHE_SLOTS] = {};
  size_t nextCacheSlot = 0;
  size_t nextMissingGlyphSlot = 0;
  bool ready = false;
};

struct TextSpriteCache {
  std::string text;
  uint16_t color = COLOR_TEXT;
  int width = 0;
  int renderWidth = 0;
  int baseline = 10;
  bool ready = false;
  LGFX_Sprite sprite{&tft};
};

struct LineCanvasCache {
  int height = 0;
  bool ready = false;
  LGFX_Sprite sprite{&tft};
};

struct TextPreheatLine {
  std::string text;
  size_t pos = 0;
  int width = 0;
  bool done = false;
};

struct MetaPreheatState {
  bool active = false;
  char titleRaw[META_TEXT_MAX_LEN] = "-";
  char artistRaw[META_TEXT_MAX_LEN] = "-";
  std::string title;
  std::string artist;
  TextPreheatLine titleLine;
  TextPreheatLine artistLine;
};

extern BitmapFont titleFont;
extern BitmapFont artistFont;
extern TextSpriteCache titleSprite;
extern TextSpriteCache artistSprite;
extern LineCanvasCache titleLineCanvas;
extern LineCanvasCache artistLineCanvas;
extern Print *a2dpNullOutput;
extern MetaPreheatState metaPreheat;
extern uint32_t perfFrameCount;
extern uint32_t perfLastSampleMs;
extern float perfFps;
extern int16_t perfLastDrawnFps;
extern bool perfRamDirty;
