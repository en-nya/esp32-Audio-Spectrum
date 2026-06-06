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
void resetTextPreheatLine(TextPreheatLine &line, const std::string &text);
void beginMetaPreheat(const char *title, const char *artist);
bool processTextPreheatLine(BitmapFont &font, TextPreheatLine &line, uint32_t deadlineMs, int &glyphBudget);
void invalidateTextSprites();
void commitMetaPreheat(uint32_t nowMs);
void processMetaPreheat(uint32_t nowMs);
void ensureTextSprite(BitmapFont &font, TextSpriteCache &cache, const std::string &text, uint16_t color);
void drawTextSpriteTo(TextSpriteCache &cache, LGFX_Sprite &target, int x, int y);
bool ensureLineCanvas(LineCanvasCache &canvas, int height);
void copyMetaText(char *dst, const char *src);
void avrcMetadataCallback(uint8_t attr_id, const uint8_t *text);
void drawMetaMarqueeLine(int y, const std::string &text, int16_t scrollX, uint16_t color, int16_t widthPx);
void drawMetaMarquee(uint16_t titleColor, uint16_t artistColor, bool drawTitleLine, bool drawArtistLine);
void updateMetaDisplay(uint32_t nowMs);
void applyTextFont();
