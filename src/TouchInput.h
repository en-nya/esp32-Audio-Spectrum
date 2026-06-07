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

struct TouchPoint {
  int16_t x;
  int16_t y;
};

struct TouchCalibration {
  float a, b, c;
  float d, e, f;
  bool valid;
};

void initTouch();
bool touchIsPressed();
TouchPoint readTouch();
TouchPoint readTouchRaw();

void calibrateTouchSetRef(int index, int16_t screenX, int16_t screenY);
void calibrateTouchSample(int index);
int calibrateTouchSampleCount(int index);
bool calibrateTouchFinish();
void calibrateTouchReset();

const TouchCalibration &getTouchCalibration();
void setTouchCalibration(const TouchCalibration &cal);
void saveTouchCalibration();
void applyTouchCalibration(TouchPoint raw, TouchPoint &out);
