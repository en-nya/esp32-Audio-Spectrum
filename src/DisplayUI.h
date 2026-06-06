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
uint16_t gradColor(float t);
bool isTenDbSeg(int seg);
uint16_t spectrumCellBgColor(int seg);
uint16_t spectrumCellColor(int seg, int barSeg, int peakSeg);
void drawSpectrumBackground();
void buildGradientCache();
void drawStaticUI();
void updateMeterRow(int y, int nowValue, int &prevValue);
void drawSpectrum();
