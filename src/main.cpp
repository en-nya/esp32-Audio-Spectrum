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
}

void loop() {
  bool spectrumUpdated = computeSpectrum();

  if (spectrumUpdated) {
    drawSpectrum();
    ++schedulerPendingFrames;
  }

  runLowPriorityTasks(LOW_PRIORITY_TIME_SLICE_MS);

  delay(0);
}
