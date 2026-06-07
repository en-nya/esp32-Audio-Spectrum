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

#include "FontFlashCache.h"

FontFlashCache flashCache;

bool FontFlashCache::init() {
  return false;
}

bool FontFlashCache::loadFromFlash(BitmapFont &, uint32_t, CachedGlyph &) {
  return false;
}

bool FontFlashCache::warmupFromFont(BitmapFont &, const std::string &) {
  return false;
}

bool FontFlashCache::isWarmedUp() {
  return false;
}

void FontFlashCache::clear() {}
