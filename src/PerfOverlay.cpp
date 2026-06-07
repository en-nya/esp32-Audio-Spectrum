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

#include "PerfOverlay.h"

#include "AppState.h"

// 性能统计工具
void perfCountPixels(uint32_t pixels) {
  if (perfOverlayEnabled) {
    perfSpiBytes += pixels * 2;
  }
}

void perfCountRect(int w, int h) {
  if (w > 0 && h > 0) {
    perfCountPixels(static_cast<uint32_t>(w) * static_cast<uint32_t>(h));
  }
}

void drawSpiOverlay() {
  int16_t shownKbps = static_cast<int16_t>(perfSpiKbps + 0.5f);
  if (shownKbps == perfLastDrawnSpiKbps) {
    return;
  }

  perfLastDrawnSpiKbps = shownKbps;

  char buf[18];
  snprintf(buf, sizeof(buf), " LCD:%4uKbps",
           static_cast<unsigned>(shownKbps));

  tft.startWrite();
  tft.fillRect(PERF_SPI_X, PERF_OVERLAY_Y, PERF_SPI_W, PERF_OVERLAY_H, COLOR_BG);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_PERF_TEXT, COLOR_BG);
  tft.setCursor(PERF_SPI_X, PERF_OVERLAY_Y + 2);
  tft.print(buf);
  tft.endWrite();

  perfCountRect(PERF_SPI_W, PERF_OVERLAY_H);
}

// 性能叠加层
void drawFpsOverlay() {
  int16_t shownFps = static_cast<int16_t>(perfFps + 0.5f);
  if (shownFps == perfLastDrawnFps) {
    return;
  }

  perfLastDrawnFps = shownFps;

  char buf[12];
  snprintf(buf, sizeof(buf), "FPS:%4d", shownFps);

  tft.startWrite();
  tft.fillRect(PERF_FPS_X, PERF_OVERLAY_Y, PERF_FPS_W, PERF_OVERLAY_H, COLOR_BG);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_PERF_TEXT, COLOR_BG);
  tft.setCursor(PERF_FPS_X + 2, PERF_OVERLAY_Y + 2);
  tft.print(buf);
  tft.endWrite();

  perfCountRect(PERF_FPS_W, PERF_OVERLAY_H);
}

void drawRamOverlay() {
  char buf[20];
  snprintf(buf, sizeof(buf), " RAM:%3uk/%2u%%",
           static_cast<unsigned>(perfRamUsedKb),
           static_cast<unsigned>(perfRamUsedPercent));

  tft.startWrite();
  tft.fillRect(PERF_RAM_X, PERF_OVERLAY_Y, PERF_RAM_W, PERF_OVERLAY_H, COLOR_BG);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_PERF_TEXT, COLOR_BG);
  tft.setCursor(PERF_RAM_X, PERF_OVERLAY_Y + 2);
  tft.print(buf);
  tft.endWrite();

  perfCountRect(PERF_RAM_W, PERF_OVERLAY_H);
}

bool updateRamStatsIfNeeded(uint32_t nowMs) {
  if (perfRamLastSampleMs != 0 && (nowMs - perfRamLastSampleMs) < PERF_RAM_INTERVAL_MS) {
    return false;
  }

  uint32_t totalHeap = ESP.getHeapSize();
  uint32_t freeHeap = ESP.getFreeHeap();
  uint32_t usedHeap = totalHeap > freeHeap ? totalHeap - freeHeap : 0;

  perfRamUsedKb = usedHeap / 1024;
  perfRamUsedPercent = totalHeap > 0
                           ? static_cast<uint8_t>((usedHeap * 100UL) / totalHeap)
                           : 0;

  perfRamLastSampleMs = nowMs;
  perfRamDirty = true;
  return true;
}

void updatePerformanceOverlay(uint32_t frameCount, uint32_t nowMs) {
  perfFrameCount += frameCount;

  bool ramUpdated = updateRamStatsIfNeeded(nowMs);

  if (perfOverlayEnabled && (ramUpdated || perfRamDirty)) {
    drawRamOverlay();
    perfRamDirty = false;
  }

  if (perfLastSampleMs == 0) {
    perfLastSampleMs = nowMs;
    perfSpiBytes = 0;
    return;
  }

  uint32_t elapsed = nowMs - perfLastSampleMs;
  uint32_t sampleIntervalMs = perfOverlayEnabled ? PERF_OVERLAY_INTERVAL_MS : PERF_SERIAL_INTERVAL_MS;
  if (elapsed < sampleIntervalMs) {
    return;
  }

  float rawFps = static_cast<float>(perfFrameCount) * 1000.0f / static_cast<float>(elapsed);
  float rawSpiKbps = static_cast<float>(perfSpiBytes) / 1024.0f * 1000.0f / static_cast<float>(elapsed);

  if (perfFps <= 0.0f) {
    perfFps = rawFps;
  } else {
    perfFps += (rawFps - perfFps) * PERF_FPS_SMOOTHING;
  }

  if (perfSpiKbps <= 0.0f) {
    perfSpiKbps = rawSpiKbps;
  } else {
    perfSpiKbps += (rawSpiKbps - perfSpiKbps) * PERF_SPI_SMOOTHING;
  }

  perfFrameCount = 0;
  perfSpiBytes = 0;
  perfLastSampleMs = nowMs;

  if (perfOverlayEnabled) {
    drawFpsOverlay();
    drawSpiOverlay();
  } else {
    // 关闭时不累积 SPI 计数，避免下次打开时出现不准确读数
    perfSpiBytes = 0;
    Serial.printf("PERF FPS:%.1f RAM:%uk/%u%% LCD:%.1fKB/s\n",
                  perfFps,
                  static_cast<unsigned>(perfRamUsedKb),
                  static_cast<unsigned>(perfRamUsedPercent),
                  perfSpiKbps);
    perfRamDirty = false;
  }
}
