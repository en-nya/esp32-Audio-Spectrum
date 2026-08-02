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

#include "ColorThemes.h"
#include <Preferences.h>

uint8_t currentThemeIndex = 0;
static SpectrumTheme cachedSpectrum;
static MenuTheme cachedMenu;

const ColorTheme COLOR_THEMES[] PROGMEM = {
  // 德古拉夜曲 - Dracula (inspired by Dracula theme - elegant purple/pink/cyan harmony)
  // Pure black bg, cyan bars, pink peaks - sophisticated and modern
  {
    "德古拉夜曲", "Dracula",
    { 0x0000, 0x07FF, 0xF81F, 0x31A6, 0x4A49, 0x5AEB, 0xFFDF, 0x8C51, 0x39C7, 0x5AEB, 0x2104, 0xBDF7, 0x73AE },
    { 0x0000, 0x31A6, 0x39C7, 0x4A49, 0xF81F, 0xFFDF, 0x9CF3, 0x07FF, 0x5D5F, 0xFD20, 0x5AEB, 0xF81F, 0x0000, 0x4A49, 0x39C7, 0x07FF, 0xFFDF }
  },

  // 北境之光 - Nord (inspired by Nord - muted blues and cool grays)
  // Pure black bg, powder blue bars, ice blue peaks - calm and elegant
  {
    "北境之光", "Nord",
    { 0x0000, 0x8E3B, 0xB5F6, 0x39C7, 0x528A, 0x6B4D, 0xDEDB, 0x9CF3, 0x4A69, 0x6B4D, 0x2965, 0xAD75, 0x7BEF },
    { 0x0000, 0x39C7, 0x4A69, 0x528A, 0xDEDB, 0xBDD7, 0x9CF3, 0x8E3B, 0x9E9F, 0xFEA0, 0x6B4D, 0xB5F6, 0xFFFF, 0x528A, 0x4A69, 0x9E9F, 0xDEDB }
  },

  // 东京夜语 - Tokyo Night (inspired by Tokyo Night - soft Japanese aesthetic)
  // Pure black bg, soft purple bars, pink peaks - modern and serene
  {
    "东京夜语", "Tokyo Night",
    { 0x0000, 0x9C9F, 0xFB5A, 0x2965, 0x39C7, 0x4A49, 0xCE59, 0x8C51, 0x31A6, 0x5ACB, 0x2104, 0xB5B6, 0x8C71 },
    { 0x0000, 0x2965, 0x39C7, 0x4A49, 0xCE59, 0xBDD7, 0x9CF3, 0x9C9F, 0xAD3F, 0xFC10, 0x5ACB, 0xFB5A, 0xFFFF, 0x4A49, 0x39C7, 0xAD3F, 0xDEDB }
  },

  // 暖棕复古 - Gruvbox (inspired by Gruvbox - retro warm earth tones)
  // Pure black bg, orange bars, yellow peaks - cozy and nostalgic
  {
    "暖棕复古", "Gruvbox",
    { 0x0000, 0xFD00, 0xFFE0, 0x39C7, 0x4A49, 0x630C, 0xFFDF, 0xAD55, 0x4A49, 0x7B8E, 0x2945, 0xD6BA, 0x9CF3 },
    { 0x0000, 0x39C7, 0x4A49, 0x630C, 0xFFDF, 0xEF5D, 0xC638, 0xFD00, 0xFE60, 0xF800, 0x7B8E, 0xFFE0, 0x0000, 0x630C, 0x5ACB, 0xFD00, 0xFFE0 }
  },

  // 日落余晖 - Solarized (inspired by Solarized - balanced warm-cool)
  // Pure black bg, orange bars, yellow peaks - timeless and refined
  {
    "日落余晖", "Solarized",
    { 0x0000, 0xFC60, 0xB5C0, 0x2104, 0x39C7, 0x5ACB, 0xD69A, 0x9492, 0x31A6, 0x6B4D, 0x18E3, 0xB596, 0x8410 },
    { 0x0000, 0x2104, 0x39C7, 0x528A, 0xD69A, 0xBDD7, 0x9CF3, 0xFC60, 0xFE80, 0xAD55, 0x6B4D, 0xB5C0, 0xFFDF, 0x5ACB, 0x4A69, 0xFD00, 0xFFE0 }
  },

  // 拿铁柔和 - Catppuccin (inspired by Catppuccin - pastel coffee tones)
  // Pure black bg, lavender bars, pink peaks - gentle and soothing
  {
    "拿铁柔和", "Catppuccin",
    { 0x0000, 0xB5BF, 0xFC9E, 0x5ACB, 0x6B4D, 0x8410, 0xEF5D, 0xAD75, 0x630C, 0x9492, 0x4A49, 0xCE59, 0xA534 },
    { 0x0000, 0x5ACB, 0x6B4D, 0x8410, 0xEF5D, 0xDEDB, 0xC638, 0xB5BF, 0xC5DF, 0xFD60, 0x9492, 0xFC9E, 0x0000, 0x8410, 0x7BCF, 0xC5DF, 0xF7BE }
  }
};

const uint8_t COLOR_THEME_COUNT = 6;

void setColorTheme(uint8_t index) {
  if (index >= COLOR_THEME_COUNT) index = 0;
  currentThemeIndex = index;
  memcpy_P(&cachedSpectrum, &COLOR_THEMES[index].spectrum, sizeof(SpectrumTheme));
  memcpy_P(&cachedMenu, &COLOR_THEMES[index].menu, sizeof(MenuTheme));
}

uint8_t getCurrentThemeIndex() {
  return currentThemeIndex;
}

const SpectrumTheme& getSpectrumTheme() {
  return cachedSpectrum;
}

const MenuTheme& getMenuTheme() {
  return cachedMenu;
}
