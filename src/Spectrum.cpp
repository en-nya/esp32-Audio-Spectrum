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

#include "Spectrum.h"

#include <math.h>
#include "AppState.h"

void buildBandMap() {
  for (int i = 0; i < BANDS; ++i) {
    float c = centers[i];
    float low = c / 1.1224620483f;
    float high = c * 1.1224620483f;

    int b0 = max(1, static_cast<int>(low * FFT_SIZE / SAMPLE_RATE));
    int b1 = min((FFT_SIZE / 2) - 1, static_cast<int>(high * FFT_SIZE / SAMPLE_RATE));
    if (b1 < b0) {
      b1 = b0;
    }
    bandBinStart[i] = b0;
    bandBinEnd[i] = b1;

    float tiltDb = 0.0f;
    if (c >= HF_TILT_START_HZ) {
      tiltDb = log2f(c / HF_TILT_START_HZ) * HF_TILT_DB_PER_OCT;
    }

    int n = b1 - b0 + 1;
    bandTiltDb[i] = tiltDb + 20.0f * log10f(FFT_SCALE) - 10.0f * log10f(static_cast<float>(n));
  }
}

void buildHammingWindow() {
  for (int i = 0; i < (FFT_SIZE / 2); ++i) {
    float ratio = static_cast<float>(i) / static_cast<float>(FFT_SIZE - 1);
    hammingWindow[i] = 0.54f - 0.46f * cosf(2.0f * PI * ratio);
  }
}

// FFT 取样与计算
bool copyLatestWindow() {
  uint32_t writePos = 0;
  uint32_t frameCount = 0;

  portENTER_CRITICAL(&audioMux);
  writePos = ringWritePos;
  frameCount = ringFrameCount;
  portEXIT_CRITICAL(&audioMux);

  if (frameCount < FFT_SIZE) {
    return false;
  }

  uint32_t advanced = snapshotPrimed ? (writePos + RING_FRAMES - lastSnapshotWritePos) % RING_FRAMES : FFT_SIZE;
  if (snapshotPrimed && advanced < SNAPSHOT_HOP) {
    return false;
  }

  uint32_t start = (writePos + RING_FRAMES - FFT_SIZE) % RING_FRAMES;
  uint32_t firstLen = min<uint32_t>(FFT_SIZE, RING_FRAMES - start);
  uint32_t dst = 0;

  for (uint32_t i = 0; i < firstLen; ++i) {
    uint32_t src = start + i;
    vReal[dst] = static_cast<float>(sampleRing[0][src]);
    vImag[dst] = static_cast<float>(sampleRing[1][src]);
    ++dst;
  }

  for (uint32_t i = firstLen; i < FFT_SIZE; ++i) {
    uint32_t src = i - firstLen;
    vReal[dst] = static_cast<float>(sampleRing[0][src]);
    vImag[dst] = static_cast<float>(sampleRing[1][src]);
    ++dst;
  }

  lastSnapshotWritePos = writePos;
  snapshotPrimed = true;
  return true;
}

void runFftFromSnapshot(float *outPowBands) {
  float leftAcc = 0.0f;
  float rightAcc = 0.0f;
  float mean = 0.0f;

  for (int i = 0; i < FFT_SIZE; ++i) {
    float leftNorm = vReal[i] * FFT_NORM;
    float rightNorm = vImag[i] * FFT_NORM;
    float mono = 0.5f * (leftNorm + rightNorm);

    leftAcc += leftNorm * leftNorm;
    rightAcc += rightNorm * rightNorm;
    mean += mono;
    vReal[i] = mono;
    vImag[i] = 0.0f;
  }

  leftRms = sqrtf(static_cast<float>(leftAcc / FFT_SIZE));
  rightRms = sqrtf(static_cast<float>(rightAcc / FFT_SIZE));
  mean /= FFT_SIZE;

  for (int i = 0; i < (FFT_SIZE / 2); ++i) {
    int j = FFT_SIZE - 1 - i;
    float w = hammingWindow[i];
    vReal[i] = (vReal[i] - mean) * w;
    vReal[j] = (vReal[j] - mean) * w;
  }

  FFT.compute(vReal, vImag, FFT_SIZE, FFT_FORWARD);

  for (int i = 0; i < BANDS; ++i) {
    int b0 = bandBinStart[i];
    int b1 = bandBinEnd[i];
    float p = 0.0f;
    for (int k = b0; k <= b1; ++k) {
      p += vReal[k] * vReal[k] + vImag[k] * vImag[k];
    }
    outPowBands[i] = p;
  }
}

// 频谱数据更新
bool computeSpectrum() {
  if (!copyLatestWindow()) {
    return false;
  }

  float monoPow[BANDS];
  runFftFromSnapshot(monoPow);

  for (int i = 0; i < BANDS; ++i) {
    float pwr = monoPow[i];
    float db = 10.0f * log10f(pwr + 1e-24f) + bandTiltDb[i];

    float norm = constrain((db + 70.0f) / 65.0f, 0.0f, 1.0f);
    float target = norm * MAX_SEG;

    if (target > barNow[i]) {
      barNow[i] += (target - barNow[i]) * 0.80f;
    } else {
      float diff = barNow[i] - target;
      float fullness = barNow[i] / MAX_SEG;
      float release = 0.25f + diff * 0.35f + fullness * fullness * 2.35f;

      if (release > diff) {
        release = diff;
      }

      barNow[i] -= release;

      if (barNow[i] < 0.0f) {
        barNow[i] = 0.0f;
      }
}

    if (barNow[i] > peakNow[i]) {
      peakNow[i] = barNow[i];
    } else {
      peakNow[i] = max(0.0f, peakNow[i] - PEAK_DROP_PER_FRAME);
    }

    if (peakNow[i] < barNow[i] + 1.0f) {
      peakNow[i] = min(static_cast<float>(MAX_SEG), barNow[i] + 1.0f);
    }
  }

  return true;
}
