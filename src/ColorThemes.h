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

struct SpectrumTheme {
  uint16_t bg;
  uint16_t bar;
  uint16_t peak;
  uint16_t gridDark;
  uint16_t gridLight;
  uint16_t meterFrame;
  uint16_t text;
  uint16_t dim;
  uint16_t cell;
  uint16_t cell10db;
  uint16_t cellDim;
  uint16_t textPaused;
  uint16_t dimPaused;
};

struct MenuTheme {
  uint16_t bg;
  uint16_t bgAlt;
  uint16_t panel;
  uint16_t panel2;
  uint16_t title;
  uint16_t text;
  uint16_t dim;
  uint16_t accent;
  uint16_t accent2;
  uint16_t warn;
  uint16_t hlBg;
  uint16_t hlEdge;
  uint16_t hlText;
  uint16_t divider;
  uint16_t sliderTrack;
  uint16_t sliderFill;
  uint16_t sliderKnob;
};

struct ColorTheme {
  const char *name;
  const char *nameAscii;
  SpectrumTheme spectrum;
  MenuTheme menu;
};

extern const ColorTheme COLOR_THEMES[] PROGMEM;
extern const uint8_t COLOR_THEME_COUNT;
extern uint8_t currentThemeIndex;

const SpectrumTheme& getSpectrumTheme();
const MenuTheme& getMenuTheme();
void setColorTheme(uint8_t index);
uint8_t getCurrentThemeIndex();
