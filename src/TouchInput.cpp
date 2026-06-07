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

#include "TouchInput.h"
#include <SPI.h>
#include <Preferences.h>
#include "AppConfig.h"

// 软件 SPI — 不与 LCD / SD 共用硬件 SPI，避免争用
static void tpCsLow()  { digitalWrite(TP_CS, LOW); }
static void tpCsHigh() { digitalWrite(TP_CS, HIGH); }
static void tpSclkLow()  { digitalWrite(TP_SCLK, LOW); }
static void tpSclkHigh() { digitalWrite(TP_SCLK, HIGH); }
static void tpMosiLow()  { digitalWrite(TP_MOSI, LOW); }
static void tpMosiHigh() { digitalWrite(TP_MOSI, HIGH); }
static int  tpMisoRead() { return digitalRead(TP_MISO); }

static void tpSpiDelay() {
  delayMicroseconds(2);
}

static uint8_t tpTransfer(uint8_t tx) {
  uint8_t rx = 0;
  for (int i = 7; i >= 0; --i) {
    if (tx & (1 << i)) tpMosiHigh(); else tpMosiLow();
    tpSclkHigh();
    tpSpiDelay();
    if (tpMisoRead()) rx |= (1 << i);
    tpSclkLow();
    tpSpiDelay();
  }
  return rx;
}

static uint16_t tpReadChannel(uint8_t cmd) {
  tpCsLow();
  tpTransfer(cmd);
  tpSpiDelay();
  uint8_t hi = tpTransfer(0x00);
  uint8_t lo = tpTransfer(0x00);
  tpCsHigh();
  return (static_cast<uint16_t>(hi) << 4) | (lo >> 4);
}

static void sortSamples(int16_t *v, int n) {
  for (int i = 0; i < n - 1; ++i) {
    for (int j = i + 1; j < n; ++j) {
      if (v[i] > v[j]) {
        int16_t t = v[i]; v[i] = v[j]; v[j] = t;
      }
    }
  }
}

static bool readRaw(int16_t &x, int16_t &y, int16_t &z) {
  int16_t xs[5];
  int16_t ys[5];
  int16_t zs[5];
  int n = 0;

  for (int i = 0; i < 5; ++i) {
    int16_t z1 = static_cast<int16_t>(tpReadChannel(0xB0));
    int16_t z2 = static_cast<int16_t>(tpReadChannel(0xC0));
    int16_t pressure = z1 + 4095 - z2;
    if (pressure < 200) {
      continue;
    }

    xs[n] = static_cast<int16_t>(tpReadChannel(0x90));
    ys[n] = static_cast<int16_t>(tpReadChannel(0xD0));
    zs[n] = pressure;
    ++n;
    delayMicroseconds(80);
  }

  if (n < 3) return false;

  sortSamples(xs, n);
  sortSamples(ys, n);
  sortSamples(zs, n);
  x = xs[n / 2];
  y = ys[n / 2];
  z = zs[n / 2];
  return true;
}

// ---- 校准 ----

struct CalState {
  TouchCalibration cal;
  TouchPoint ref[TP_CAL_POINTS];
  int16_t rawX[TP_CAL_POINTS][TP_CAL_SAMPLES];
  int16_t rawY[TP_CAL_POINTS][TP_CAL_SAMPLES];
  int sampleCount[TP_CAL_POINTS];
  bool refSet[TP_CAL_POINTS];
  bool ready;
};

static CalState s;

static void calReset() {
  s.cal.valid = false;
  for (int i = 0; i < TP_CAL_POINTS; ++i) {
    s.refSet[i] = false;
    s.sampleCount[i] = 0;
  }
}

void initTouch() {
  pinMode(TP_CS, OUTPUT);   tpCsHigh();
  pinMode(TP_SCLK, OUTPUT); tpSclkLow();
  pinMode(TP_MOSI, OUTPUT); tpMosiLow();
  pinMode(TP_MISO, INPUT);
  pinMode(TP_IRQ, INPUT);   // PENIRQ，低有效

  calReset();   // 先清空采样数组（valid=false），再尝试从 NVS 恢复

  Preferences p;
  p.begin("spectrum", true);
  size_t len = p.getBytesLength(TP_CAL_NVS_KEY);
  if (len == sizeof(TouchCalibration)) {
    p.getBytes(TP_CAL_NVS_KEY, &s.cal, len);
  }
  p.end();
}

bool touchIsPressed() {
  return digitalRead(TP_IRQ) == LOW;
}

TouchPoint readTouchRaw() {
  TouchPoint pt = { -1, -1 };
  int16_t x, y, z;
  if (readRaw(x, y, z)) {
    pt.x = x;
    pt.y = y;
  }
  return pt;
}

TouchPoint readTouch() {
  TouchPoint raw = readTouchRaw();
  TouchPoint out = { -1, -1 };
  if (raw.x >= 0 && s.cal.valid) {
    applyTouchCalibration(raw, out);
  } else if (raw.x >= 0) {
    // 未校准时返回原始值
    out = raw;
  }
  return out;
}

void applyTouchCalibration(TouchPoint raw, TouchPoint &out) {
  float rx = static_cast<float>(raw.x);
  float ry = static_cast<float>(raw.y);
  out.x = static_cast<int16_t>(s.cal.a * rx + s.cal.b * ry + s.cal.c);
  out.y = static_cast<int16_t>(s.cal.d * rx + s.cal.e * ry + s.cal.f);
}

void calibrateTouchSetRef(int index, int16_t screenX, int16_t screenY) {
  if (index < 0 || index >= TP_CAL_POINTS) return;
  s.ref[index].x = screenX;
  s.ref[index].y = screenY;
  s.refSet[index] = true;
  s.sampleCount[index] = 0;
}

void calibrateTouchSample(int index) {
  if (index < 0 || index >= TP_CAL_POINTS) return;
  if (s.sampleCount[index] >= TP_CAL_SAMPLES) return;

  TouchPoint raw = readTouchRaw();
  if (raw.x < 0) return;

  s.rawX[index][s.sampleCount[index]] = raw.x;
  s.rawY[index][s.sampleCount[index]] = raw.y;
  ++s.sampleCount[index];
}

int calibrateTouchSampleCount(int index) {
  if (index < 0 || index >= TP_CAL_POINTS) return 0;
  return s.sampleCount[index];
}

bool calibrateTouchFinish() {
  for (int i = 0; i < TP_CAL_POINTS; ++i) {
    if (!s.refSet[i] || s.sampleCount[i] < TP_CAL_SAMPLES) {
      Serial.printf("TP CAL FAIL: point %d not ready, ref=%d samples=%d/%d\n",
                    i,
                    s.refSet[i] ? 1 : 0,
                    s.sampleCount[i],
                    TP_CAL_SAMPLES);
      return false;
    }
  }

  // 对每个校准点取中位数
  float rx[TP_CAL_POINTS], ry[TP_CAL_POINTS];
  float sx[TP_CAL_POINTS], sy[TP_CAL_POINTS];
  for (int i = 0; i < TP_CAL_POINTS; ++i) {
    // 排序取中位数
    for (int a = 0; a < TP_CAL_SAMPLES - 1; ++a) {
      for (int b = a + 1; b < TP_CAL_SAMPLES; ++b) {
        if (s.rawX[i][a] > s.rawX[i][b]) {
          int16_t t = s.rawX[i][a]; s.rawX[i][a] = s.rawX[i][b]; s.rawX[i][b] = t;
        }
        if (s.rawY[i][a] > s.rawY[i][b]) {
          int16_t t = s.rawY[i][a]; s.rawY[i][a] = s.rawY[i][b]; s.rawY[i][b] = t;
        }
      }
    }
    int mid = TP_CAL_SAMPLES / 2;
    rx[i] = s.rawX[i][mid];
    ry[i] = s.rawY[i][mid];
    sx[i] = s.ref[i].x;
    sy[i] = s.ref[i].y;
    Serial.printf("TP CAL P%d: raw=(%.0f,%.0f) screen=(%.0f,%.0f) samples=%d\n",
                  i, rx[i], ry[i], sx[i], sy[i], s.sampleCount[i]);
  }

  // 最小二乘拟合：sx = a*rx + b*ry + c,  sy = d*rx + e*ry + f
  // 用正规方程求解（适用于任意 N ≥ 3 点）
  float Sx = 0, Sy = 0, Sxx = 0, Syy = 0, Sxy = 0;
  float Su = 0, Sv = 0, Sux = 0, Suy = 0, Svx = 0, Svy = 0;
  int N = TP_CAL_POINTS;

  for (int i = 0; i < N; ++i) {
    float rxi = rx[i], ryi = ry[i];
    float sxi = sx[i], syi = sy[i];
    Sx  += rxi;   Sy  += ryi;
    Sxx += rxi * rxi;  Syy += ryi * ryi;  Sxy += rxi * ryi;
    Su  += sxi;   Sv  += syi;
    Sux += sxi * rxi;  Suy += sxi * ryi;
    Svx += syi * rxi;  Svy += syi * ryi;
  }

  // det = N * (Sxx*Syy - Sxy²) - Sx*(Sx*Syy - Sy*Sxy) + Sy*(Sx*Sxy - Sy*Sxx)
  float A = N, B = Sx, C = Sy;
  float D = Sx, E = Sxx, F = Sxy;
  float G = Sy, H = Sxy, I = Syy;

  float det = A * (E * I - F * H) - B * (D * I - F * G) + C * (D * H - E * G);
  Serial.printf("TP CAL det=%.6f\n", det);
  if (fabsf(det) < 0.001f) {
    Serial.println("TP CAL FAIL: singular fit matrix");
    return false;
  }

  float invDet = 1.0f / det;

  // 求解 X 系数
  float detA = Su * (E * I - F * H) - B * (Sux * I - F * Suy) + C * (Sux * H - E * Suy);
  float detB = A * (Sux * I - F * Suy) - Su * (D * I - F * G) + C * (D * Suy - Sux * G);
  float detC = A * (E * Suy - F * Sux) - B * (D * Suy - Sux * G) + Su * (D * H - E * G);

  s.cal.c = detA * invDet;
  s.cal.a = detB * invDet;
  s.cal.b = detC * invDet;

  // 求解 Y 系数
  detA = Sv * (E * I - F * H) - B * (Svx * I - F * Svy) + C * (Svx * H - E * Svy);
  detB = A * (Svx * I - F * Svy) - Sv * (D * I - F * G) + C * (D * Svy - Svx * G);
  detC = A * (E * Svy - F * Svx) - B * (D * Svy - Svx * G) + Sv * (D * H - E * G);

  s.cal.f = detA * invDet;
  s.cal.d = detB * invDet;
  s.cal.e = detC * invDet;

  Serial.printf("TP CAL coeff X: a=%.8f b=%.8f c=%.3f\n", s.cal.a, s.cal.b, s.cal.c);
  Serial.printf("TP CAL coeff Y: d=%.8f e=%.8f f=%.3f\n", s.cal.d, s.cal.e, s.cal.f);

  // 验证：每个校准点映射回屏幕坐标，误差超 30px 认为失败
  for (int i = 0; i < N; ++i) {
    float px = s.cal.a * rx[i] + s.cal.b * ry[i] + s.cal.c;
    float py = s.cal.d * rx[i] + s.cal.e * ry[i] + s.cal.f;
    float ex = px - sx[i];
    float ey = py - sy[i];
    float err2 = ex * ex + ey * ey;
    Serial.printf("TP CAL ERR P%d: mapped=(%.1f,%.1f) target=(%.0f,%.0f) err=%.1fpx\n",
                  i, px, py, sx[i], sy[i], sqrtf(err2));
    if (err2 > 900.0f) {  // 30px 误差
      Serial.printf("TP CAL FAIL: point %d error too large\n", i);
      return false;
    }
  }

  s.cal.valid = true;
  saveTouchCalibration();
  Serial.println("TP CAL OK: calibration saved");
  return true;
}

void calibrateTouchReset() {
  calReset();
}

const TouchCalibration &getTouchCalibration() {
  return s.cal;
}

void setTouchCalibration(const TouchCalibration &cal) {
  s.cal = cal;
}

void saveTouchCalibration() {
  Preferences p;
  p.begin("spectrum", false);
  p.putBytes(TP_CAL_NVS_KEY, &s.cal, sizeof(TouchCalibration));
  p.end();
}
