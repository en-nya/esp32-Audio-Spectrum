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
#include <LovyanGFX.hpp>
#include <stddef.h>

constexpr int BOOT_BTN = 0;
constexpr int SD_CS = 5;
constexpr int SD_SCLK = 18;
constexpr int SD_MISO = 19;
constexpr int SD_MOSI = 23;

constexpr int SCREEN_WIDTH = 320;
constexpr int SCREEN_HEIGHT = 240;
constexpr int MARGIN_L = 16;
constexpr int MARGIN_R = 16;
constexpr int MARGIN_T = 16;

constexpr int FFT_SIZE = 2048;
constexpr int BANDS = 32;
constexpr int SAMPLE_RATE = 44100;
constexpr float FFT_NORM = 1.0f / 32768.0f;
constexpr float WINDOW_GAIN = 0.54f;
constexpr float FFT_SCALE = 2.0f / (FFT_SIZE * WINDOW_GAIN);
constexpr int SNAPSHOT_HOP = FFT_SIZE / 4;
constexpr int RING_FRAMES = FFT_SIZE + SNAPSHOT_HOP;
constexpr float HF_TILT_START_HZ = 1000.0f;
constexpr float HF_TILT_DB_PER_OCT = 1.5f;

constexpr float centers[BANDS] = {
    50.0f, 63.0f, 80.0f, 100.0f,
    125.0f, 160.0f, 200.0f, 250.0f,
    315.0f, 400.0f, 500.0f, 630.0f,
    800.0f, 1000.0f, 1250.0f, 1600.0f,
    2000.0f, 2500.0f, 3150.0f, 4000.0f,
    5000.0f, 6300.0f, 8000.0f, 9000.0f,
    10000.0f, 10800.0f, 11600.0f, 12500.0f,
    13400.0f, 14200.0f, 15000.0f, 16000.0f
};

constexpr int DRAW_W = SCREEN_WIDTH - MARGIN_L - MARGIN_R;
constexpr int BAR_W = 8;
constexpr int BAR_GAP = 1;
constexpr int BAR_X0 = MARGIN_L;
constexpr int BAR_TOP = MARGIN_T;
constexpr int BAR_BASE_Y = 152;
constexpr int BAR_AREA_H = BAR_BASE_Y - BAR_TOP;
constexpr int SEG_H = 2;
constexpr int SEG_GAP = 1;
constexpr int SEG_PITCH = SEG_H + SEG_GAP;
constexpr int MAX_SEG = BAR_AREA_H / SEG_PITCH;

constexpr int METER_W = DRAW_W;
constexpr int L_METER_Y = 156;
constexpr int R_METER_Y = 168;
constexpr int META_Y_TITLE = 198;
constexpr int META_Y_ARTIST = 218;
constexpr int META_H = 16;
constexpr char TITLE_FONT_BIN_PATH[] = "/font/unifont-15.0.01_16px.bin";
constexpr char ARTIST_FONT_BIN_PATH[] = "/font/fusion-pixel_12px.bin";

constexpr size_t FONT_CACHE_SLOTS = 48;
constexpr size_t FONT_CACHE_MAX_BITMAP = 128;
constexpr size_t FONT_MISSING_CACHE_SLOTS = 64;
constexpr int SPACE_ADVANCE = 6;
constexpr int TEXT_PAD_X = 2;
constexpr int UNKNOWN_GLYPH_ADVANCE = 8;
constexpr int TEXT_SCROLL_GAP = 10;
constexpr int ARTIST_SCROLL_ENTRY_DELAY_PX = 16;
constexpr uint16_t TEXT_RENDER_W = 1280;
constexpr uint16_t TEXT_RENDER_H = 18;
constexpr size_t META_TEXT_MAX_LEN = 128;
constexpr uint32_t META_SCROLL_INTERVAL_MS = 40;
constexpr uint32_t META_SCROLL_INTERVAL_DUAL_MS = 60;

constexpr float PEAK_DROP_PER_FRAME = 0.5f;
constexpr float ATTACK_PER_FRAME = 3.5f;
constexpr float RELEASE_PER_FRAME = 1.1f;

constexpr uint8_t DEFAULT_A2DP_VOLUME = 100;
constexpr uint8_t MIN_VALID_A2DP_VOLUME = 1;
constexpr uint8_t MAX_VALID_A2DP_VOLUME = 127;
constexpr uint32_t VOLUME_RESTORE_DELAY_MS = 1200;
constexpr uint32_t VOLUME_SAVE_DEBOUNCE_MS = 800;

constexpr uint16_t COLOR_BG = TFT_BLACK;
constexpr uint16_t COLOR_BAR = 0x07E0;
constexpr uint16_t COLOR_PEAK = TFT_RED;
constexpr uint16_t COLOR_GRID_DARK = 0x18C3;
constexpr uint16_t COLOR_GRID_LIGHT = 0x2945;
constexpr uint16_t COLOR_METER_FRAME = 0x2945;
constexpr uint16_t COLOR_TEXT = 0xBDF7;
constexpr uint16_t COLOR_DIM = 0x7BEF;
constexpr uint16_t COLOR_SPECTRUM_CELL = 0x0861;
constexpr uint16_t COLOR_SPECTRUM_CELL_10DB = 0x18E4;
constexpr uint16_t COLOR_SPECTRUM_CELL_DIM = 0x0420;
constexpr uint16_t COLOR_TEXT_PAUSED = 0x94B2;
constexpr uint16_t COLOR_DIM_PAUSED = 0x6B4D;
constexpr uint16_t COLOR_PERF_TEXT = 0x9CF3;

constexpr uint32_t META_PREHEAT_BUDGET_MS = 2;
constexpr int META_PREHEAT_MAX_GLYPHS_PER_LOOP = 1;
constexpr uint32_t LOW_PRIORITY_TIME_SLICE_MS = 2;
// SHOW_PERF_OVERLAY 已改为运行时变量 perfOverlayEnabled（见 AppState.h）
constexpr uint32_t PERF_OVERLAY_INTERVAL_MS = 200;
constexpr uint32_t PERF_SERIAL_INTERVAL_MS = 1000;
constexpr uint32_t PERF_RAM_INTERVAL_MS = 5000;
constexpr float PERF_FPS_SMOOTHING = 0.35f;
constexpr int PERF_OVERLAY_X = 5;
constexpr int PERF_OVERLAY_Y = 2;
constexpr int PERF_OVERLAY_H = 12;
constexpr int PERF_FPS_X = PERF_OVERLAY_X;
constexpr int PERF_FPS_W = 54;
constexpr int PERF_RAM_X = PERF_FPS_X + PERF_FPS_W;
constexpr int PERF_RAM_W = 84;
constexpr int PERF_SPI_X = PERF_RAM_X + PERF_RAM_W;
constexpr int PERF_SPI_W = SCREEN_WIDTH - PERF_SPI_X;
constexpr float PERF_SPI_SMOOTHING = 0.35f;

// 触摸 (XPT2046)
constexpr int TP_CS = 33;
constexpr int TP_SCLK = 25;
constexpr int TP_MOSI = 32;
constexpr int TP_MISO = 39;
constexpr int TP_IRQ = 36;
constexpr uint32_t TP_SPI_FREQ = 2500000;
constexpr uint32_t TP_SAMPLE_INTERVAL_MS = 20;

// 触摸校准
constexpr int TP_CAL_POINTS = 6;        // 四角 + 双随机
constexpr int TP_CAL_TARGET_R = 6;
constexpr int TP_CAL_SETTLE_MS = 100;
constexpr int TP_CAL_SAMPLES = 8;
constexpr char TP_CAL_NVS_KEY[] = "tp_cal";
constexpr int TP_CAL_CORNER_MARGIN_X = 30;
constexpr int TP_CAL_CORNER_MARGIN_Y = 45;
constexpr int TP_CAL_RANDOM_MARGIN_X = 48;
constexpr int TP_CAL_RANDOM_TOP = 64;
constexpr int TP_CAL_RANDOM_BOTTOM = SCREEN_HEIGHT - 56;
constexpr int TP_CAL_RANDOM_MIN_DIST2 = 50 * 50;

// 菜单
constexpr uint32_t MENU_LONG_PRESS_MS = 3000;
constexpr int MENU_ITEM_H = 32;
constexpr int MENU_ITEM_PAD = 4;
constexpr int MENU_TOP = 40;
constexpr int MENU_LEFT = 16;
constexpr int MENU_WIDTH = SCREEN_WIDTH - MENU_LEFT * 2;
constexpr int MENU_SLIDER_H = 20;
constexpr int MENU_SLIDER_KNOB_W = 10;
