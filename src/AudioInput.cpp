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

#include "AudioInput.h"

#include "AppState.h"

// 蓝牙音频数据写入环形缓冲区
void audioDataCallback(const uint8_t *data, uint32_t len) {
  const int16_t *samples = reinterpret_cast<const int16_t *>(data);
  const int frames = len / 4;
  uint32_t pos = audioWritePos;
  uint32_t frameCount = audioFrameCount;

  for (int i = 0; i < frames; ++i) {
    sampleRing[0][pos] = samples[i * 2];
    sampleRing[1][pos] = samples[i * 2 + 1];
    ++pos;
    if (pos >= RING_FRAMES) {
      pos = 0;
    }
    if (frameCount < RING_FRAMES) {
      ++frameCount;
    }
  }

  audioWritePos = pos;
  audioFrameCount = frameCount;
  portENTER_CRITICAL_ISR(&audioMux);
  ringWritePos = pos;
  ringFrameCount = frameCount;
  portEXIT_CRITICAL_ISR(&audioMux);
}

void a2dpAudioStateCallback(esp_a2d_audio_state_t state, void *) {
  audioState = state;
}
