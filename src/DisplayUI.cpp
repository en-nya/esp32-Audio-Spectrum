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

#include "DisplayUI.h"

#include <math.h>
#include "AppState.h"
#include "PerfOverlay.h"
#include "BitmapFont.h"
#include "ColorThemes.h"

// 基础工具函数
uint16_t lerpColor565(uint16_t c1, uint16_t c2, float t) {
  t = constrain(t, 0.0f, 1.0f);
  uint8_t r1 = (c1 >> 11) << 3, g1 = ((c1 >> 5) & 0x3F) << 2, b1 = (c1 & 0x1F) << 3;
  uint8_t r2 = (c2 >> 11) << 3, g2 = ((c2 >> 5) & 0x3F) << 2, b2 = (c2 & 0x1F) << 3;
  uint8_t r = r1 + (r2 - r1) * t, g = g1 + (g2 - g1) * t, b = b1 + (b2 - b1) * t;
  return tft.color565(r, g, b);
}

bool isTenDbSeg(int seg) {
  if (seg <= 0) {
    return false;
  }

  for (int i = 1; i <= 6; ++i) {
    int lineSeg = static_cast<int>((MAX_SEG * i) / 6.0f + 0.5f);
    if (seg == lineSeg) {
      return true;
    }
  }

  return false;
}

uint16_t spectrumCellBgColor(int seg) {
  const SpectrumTheme& theme = getSpectrumTheme();
  return isTenDbSeg(seg) ? theme.cell10db : theme.cell;
}

uint16_t spectrumCellColor(int seg, int barSeg, int peakSeg) {
  if (peakSeg > 0 && seg == peakSeg) {
    return getSpectrumTheme().peak;
  }

  if (seg <= barSeg) {
    return getSpectrumTheme().bar;
  }

  return spectrumCellBgColor(seg);
}

void drawSpectrumBackground() {
  tft.startWrite();

  for (int i = 0; i < BANDS; ++i) {
    int x = BAR_X0 + i * (BAR_W + BAR_GAP);
    for (int s = 1; s <= MAX_SEG; ++s) {
      int y = BAR_BASE_Y - s * SEG_PITCH;
      tft.fillRect(x, y, BAR_W, SEG_H, spectrumCellBgColor(s));
      perfCountRect(BAR_W, SEG_H);
    }
  }

  tft.endWrite();
}

// 频谱初始化
void buildGradientCache() {
  const SpectrumTheme& theme = getSpectrumTheme();
  for (int i = 0; i < METER_W; ++i) {
    meterGradient[i] = lerpColor565(theme.bar, theme.peak, static_cast<float>(i) / METER_W);
  }
}

// 静态界面与绘制辅助
void drawStaticUI() {
  tft.fillScreen(getSpectrumTheme().bg);
  perfCountRect(SCREEN_WIDTH, SCREEN_HEIGHT);

  drawSpectrumBackground();

  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 1, DRAW_W, getSpectrumTheme().gridLight);
  perfCountRect(DRAW_W, 1);

  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 2, DRAW_W, getSpectrumTheme().gridDark);
  perfCountRect(DRAW_W, 1);

  tft.drawRect(MARGIN_L, L_METER_Y, METER_W, 6, getSpectrumTheme().meterFrame);
  perfCountPixels(METER_W * 2 + 6 * 2 - 4);

  tft.drawRect(MARGIN_L, R_METER_Y, METER_W, 6, getSpectrumTheme().meterFrame);
  perfCountPixels(METER_W * 2 + 6 * 2 - 4);

  tft.setTextColor(getSpectrumTheme().text, getSpectrumTheme().bg);
  tft.setTextSize(1);

  tft.setCursor(MARGIN_L - 10, L_METER_Y + 1);
  tft.print("L");
  perfCountRect(6, 8);

  tft.setCursor(MARGIN_L - 10, R_METER_Y + 1);
  tft.print("R");
  perfCountRect(6, 8);
}

// 频谱与电平绘制
void updateMeterRow(int y, int nowValue, int &prevValue) {
  if (nowValue == prevValue) {
    return;
  }

  if (nowValue > prevValue) {
    for (int x = prevValue; x < nowValue; ++x) {
      tft.writeFastVLine(MARGIN_L + 1 + x, y + 1, 4, meterGradient[x]);
      perfCountRect(1, 4);
    }
  } else {
    tft.fillRect(MARGIN_L + 1 + nowValue, y + 1, prevValue - nowValue, 4, getSpectrumTheme().bg);
    perfCountRect(prevValue - nowValue, 4);
  }

  prevValue = nowValue;
}

void drawSpectrum() {
  tft.startWrite();

  for (int i = 0; i < BANDS; ++i) {
    int x = BAR_X0 + i * (BAR_W + BAR_GAP);
    int newSeg = constrain(static_cast<int>(barNow[i]), 0, MAX_SEG);
    int newPeakSeg = constrain(static_cast<int>(peakNow[i]), 0, MAX_SEG);
    int oldSeg = max(0, static_cast<int>(prevSeg[i]));
    int oldPeakSeg = max(0, static_cast<int>(prevPeakSeg[i]));

    if (prevSeg[i] < 0 || prevPeakSeg[i] < 0) {
      for (int s = 1; s <= MAX_SEG; ++s) {
        int y = BAR_BASE_Y - s * SEG_PITCH;
        tft.fillRect(x, y, BAR_W, SEG_H, spectrumCellColor(s, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }
    } else {
      int minSeg = min(newSeg, oldSeg);
      int maxSeg = max(newSeg, oldSeg);

      for (int s = minSeg + 1; s <= maxSeg; ++s) {
        int y = BAR_BASE_Y - s * SEG_PITCH;
        tft.fillRect(x, y, BAR_W, SEG_H, spectrumCellColor(s, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }

      if (oldPeakSeg > 0 && oldPeakSeg != newPeakSeg) {
        int yOldPeak = BAR_BASE_Y - oldPeakSeg * SEG_PITCH;
        tft.fillRect(x, yOldPeak, BAR_W, SEG_H, spectrumCellColor(oldPeakSeg, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }

      if (newPeakSeg > 0) {
        int yNewPeak = BAR_BASE_Y - newPeakSeg * SEG_PITCH;
        tft.fillRect(x, yNewPeak, BAR_W, SEG_H, spectrumCellColor(newPeakSeg, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }
    }

    prevSeg[i] = newSeg;
    prevPeakSeg[i] = newPeakSeg;
  }

  int meterFillMax = METER_W - 2;
  float lNormRaw = constrain((20.0f * log10f(leftRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  float rNormRaw = constrain((20.0f * log10f(rightRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  leftMeterSmoothed = leftMeterSmoothed * 0.85f + lNormRaw * 0.15f;
  rightMeterSmoothed = rightMeterSmoothed * 0.85f + rNormRaw * 0.15f;
  int lNow = static_cast<int>(leftMeterSmoothed * meterFillMax);
  int rNow = static_cast<int>(rightMeterSmoothed * meterFillMax);

  updateMeterRow(L_METER_Y, lNow, leftMeterPrev);
  updateMeterRow(R_METER_Y, rNow, rightMeterPrev);

  tft.endWrite();
}
