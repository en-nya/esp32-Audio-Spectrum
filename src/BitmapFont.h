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
#include "AppState.h"
bool readExact(File &file, void *dst, size_t size);
int textTopOffset();
int bitmapFontLineHeight(BitmapFont &font);
bool loadBitmapFont(BitmapFont &font, const char *path);
uint32_t decodeUtf8Next(const std::string &text, size_t &pos);
bool isUnicodeSpace(uint32_t cp);
CachedGlyph *loadCachedGlyph(BitmapFont &font, uint32_t cp);
void warmTextGlyphCache(BitmapFont &font, const std::string &text);
int measureUtf8Text(BitmapFont &font, const std::string &text);
int measureCodepointAdvance(BitmapFont &font, uint32_t cp);
void drawFallbackQuestionTo(LovyanGFX *target, int x, int topY, uint16_t color);
void drawUtf8TextTo(BitmapFont &font, LovyanGFX *target, int x, int topY, const std::string &text, uint16_t color);
void drawUtf8Text(BitmapFont &font, int x, int topY, const std::string &text, uint16_t color);
