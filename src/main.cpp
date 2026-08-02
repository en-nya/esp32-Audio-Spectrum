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

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "AppConfig.h"
#include "AppState.h"
#include "AudioInput.h"
#include "Spectrum.h"
#include "DisplayUI.h"
#include "BitmapFont.h"
#include "MetaDisplay.h"
#include "BluetoothControl.h"
#include "Scheduler.h"
#include "ColorThemes.h"
#include "TouchInput.h"
#include "MenuSystem.h"

// ---- 亮度回调 ----

static void applyBrightness(uint8_t val) {
  tft.setBrightness(val);
}

// ---- BOOT 按钮 ----

static bool   bootLastStable = true;
static bool   bootDebounced = true;
static uint32_t bootChangeMs = 0;
static uint32_t bootPressStartMs = 0;
static bool   bootLongPressHandled = false;

static constexpr uint32_t BOOT_DEBOUNCE_MS = 30;

static bool readBootButton() {
  bool raw = digitalRead(BOOT_BTN);   // INPUT_PULLUP: LOW = pressed
  uint32_t nowMs = millis();

  if (raw != bootLastStable) {
    bootLastStable = raw;
    bootChangeMs = nowMs;
  }

  if (nowMs - bootChangeMs >= BOOT_DEBOUNCE_MS) {
    bootDebounced = raw;
  }

  return bootDebounced;
}

static void handleBootButton() {
  bool released = readBootButton();
  bool pressed = !released;
  uint32_t nowMs = millis();

  if (pressed) {
    if (bootPressStartMs == 0) {
      bootPressStartMs = nowMs;
      bootLongPressHandled = false;
      return;
    }

    if (!bootLongPressHandled && (nowMs - bootPressStartMs) >= MENU_LONG_PRESS_MS) {
      handleMenuBootLongPress();
      bootLongPressHandled = true;
    }
    return;
  }

  if (bootPressStartMs == 0) {
    return;
  }

  uint32_t duration = nowMs - bootPressStartMs;
  bool longPressHandled = bootLongPressHandled;
  bootPressStartMs = 0;
  bootLongPressHandled = false;

  if (duration < BOOT_DEBOUNCE_MS || longPressHandled) {
    return;
  }

  handleMenuBootShortPress();
}

// ---- setup / loop ----

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BTN, INPUT_PULLUP);

  prefs.begin("spectrum", false);
  savedA2dpVolume = prefs.getUChar("bt_vol", DEFAULT_A2DP_VOLUME);
  if (savedA2dpVolume < MIN_VALID_A2DP_VOLUME || savedA2dpVolume > MAX_VALID_A2DP_VOLUME) {
    savedA2dpVolume = DEFAULT_A2DP_VOLUME;
  }
  pendingSavedA2dpVolume = savedA2dpVolume;

  tft.init();
  tft.setRotation(1);
  tft.setBrightness(255);
  tft.fillScreen(COLOR_BG);
  setColorTheme(0);  // 默认主题，loadMenuSettings()会覆盖
  tft.setTextDatum(lgfx::v1::textdatum_t::top_left);

  sdSpi.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);
  sdOk = SD.begin(SD_CS, sdSpi, 36000000);
  if (sdOk) {
    titleFontPresent = SD.exists(TITLE_FONT_BIN_PATH);
    if (titleFontPresent) {
      loadBitmapFont(titleFont, TITLE_FONT_BIN_PATH);
    }

    artistFontPresent = SD.exists(ARTIST_FONT_BIN_PATH);
    if (artistFontPresent) {
      loadBitmapFont(artistFont, ARTIST_FONT_BIN_PATH);
    }
  }
  Serial.printf("SD init: %s, title font: %s/%s, artist font: %s/%s, saved BT volume: %u\n",
                sdOk ? "OK" : "FAIL",
                titleFontPresent ? "present" : "missing",
                titleFont.ready ? "ready" : "fallback",
                artistFontPresent ? "present" : "missing",
                artistFont.ready ? "ready" : "fallback",
                savedA2dpVolume);

  applyTextFont();
  buildBandMap();
  buildHammingWindow();
  buildGradientCache();
  drawStaticUI();

  for (int i = 0; i < BANDS; ++i) {
    barNow[i] = 0.0f;
    peakNow[i] = 0.0f;
    prevSeg[i] = -1;
    prevPeakSeg[i] = -1;
  }

  initBluetoothAudio();
  initTouch();
  initMenu();

  // 注入亮度回调
  menuApplyBrightness = applyBrightness;
  loadMenuSettings();
}

void loop() {
  handleBootButton();

  MenuState menuState = getMenuState();

  if (menuState == MENU_CLOSED) {
    bool spectrumUpdated = computeSpectrum();

    if (spectrumUpdated) {
      drawSpectrum();
      ++schedulerPendingFrames;
    }
  } else {
    updateMenu();
  }

  runLowPriorityTasks(LOW_PRIORITY_TIME_SLICE_MS);

  delay(0);
}
