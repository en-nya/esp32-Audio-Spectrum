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

#include "BitmapFont.h"

#include <math.h>
#include <string.h>

bool readExact(File &file, void *dst, size_t size) {
  return file.read(reinterpret_cast<uint8_t *>(dst), size) == static_cast<int>(size);
}

int textTopOffset() {
  return 0;
}

int bitmapFontLineHeight(BitmapFont &font) {
  return font.ready ? (font.header.ascent + font.header.descent) : META_H;
}

bool isMissingGlyphCached(BitmapFont &font, uint32_t cp) {
  if (cp == 0) {
    return true;
  }

  for (size_t i = 0; i < FONT_MISSING_CACHE_SLOTS; ++i) {
    if (font.missingGlyphCache[i] == cp) {
      return true;
    }
  }
  return false;
}

void rememberMissingGlyph(BitmapFont &font, uint32_t cp) {
  if (cp == 0 || isMissingGlyphCached(font, cp)) {
    return;
  }

  font.missingGlyphCache[font.nextMissingGlyphSlot] = cp;
  font.nextMissingGlyphSlot = (font.nextMissingGlyphSlot + 1) % FONT_MISSING_CACHE_SLOTS;
}

void clearMissingGlyphCache(BitmapFont &font) {
  font.nextMissingGlyphSlot = 0;
  for (size_t i = 0; i < FONT_MISSING_CACHE_SLOTS; ++i) {
    font.missingGlyphCache[i] = 0;
  }
}

bool isUnicodeSpace(uint32_t cp) {
  return cp == 0x20 ||
         cp == 0x00A0 ||
         cp == 0x1680 ||
         cp == 0x202F ||
         cp == 0x205F ||
         cp == 0x3000 ||
         (cp >= 0x2000 && cp <= 0x200A);
}

// 字体加载与查找
bool loadBitmapFont(BitmapFont &font, const char *path) {
  font.ready = false;
  if (!sdOk) {
    return false;
  }

  font.indexFile.close();
  font.indexFile = SD.open(path, FILE_READ);
  if (!font.indexFile) {
    return false;
  }

  if (!readExact(font.indexFile, &font.header, sizeof(font.header))) {
    font.indexFile.close();
    return false;
  }

  if (memcmp(font.header.magic, "BFN1", 4) != 0 || font.header.version != 1) {
    font.indexFile.close();
    return false;
  }

  font.nextCacheSlot = 0;

  for (size_t i = 0; i < FONT_CACHE_SLOTS; ++i) {
    font.glyphCache[i].valid = false;
  }

  for (size_t i = 0; i < FONT_BMP_PAGE_CACHE_SLOTS; ++i) {
    font.bmpPageCache[i].valid = false;
    font.bmpPageCache[i].page = 0;
    font.bmpPageCache[i].start = 0;
    font.bmpPageCache[i].end = 0;
  }

  clearMissingGlyphCache(font);
  font.ready = true;
  return true;
}

bool readGlyphRecord(BitmapFont &font, uint32_t glyphIndex, BitmapFontGlyph &glyph);

bool lowerBoundGlyphIndex(BitmapFont &font, uint32_t cp, uint32_t &index) {
  uint32_t lo = 0;
  uint32_t hi = font.header.glyphCount;

  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    BitmapFontGlyph probe;
    if (!readGlyphRecord(font, mid, probe)) {
      return false;
    }

    if (probe.codepoint < cp) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }

  index = lo;
  return true;
}

bool getBmpPageRange(BitmapFont &font, uint32_t cp, uint32_t &lo, uint32_t &hi) {
  if (cp > 0xFFFF) {
    lo = 0;
    hi = font.header.glyphCount;
    return true;
  }

  uint32_t page = cp >> 8;
  size_t slotIndex = page % FONT_BMP_PAGE_CACHE_SLOTS;
  FontPageRange &range = font.bmpPageCache[slotIndex];

  if (!range.valid || range.page != page) {
    uint32_t startCp = page << 8;
    uint32_t endCp = startCp + 0x100;

    if (!lowerBoundGlyphIndex(font, startCp, range.start)) {
      return false;
    }
    if (!lowerBoundGlyphIndex(font, endCp, range.end)) {
      return false;
    }

    range.page = page;
    range.valid = true;
  }

  lo = range.start;
  hi = range.end;
  return true;
}

bool readGlyphRecord(BitmapFont &font, uint32_t glyphIndex, BitmapFontGlyph &glyph) {
  if (!font.indexFile || glyphIndex >= font.header.glyphCount) {
    return false;
  }
  uint32_t recordOffset = sizeof(BitmapFontHeader) + glyphIndex * sizeof(BitmapFontGlyph);
  if (!font.indexFile.seek(recordOffset)) {
    return false;
  }
  return readExact(font.indexFile, &glyph, sizeof(glyph));
}

bool findGlyphRecord(BitmapFont &font, uint32_t cp, BitmapFontGlyph &glyph) {
  if (!font.ready) {
    return false;
  }

  uint32_t lo = 0;
  uint32_t hi = font.header.glyphCount;

  if (!getBmpPageRange(font, cp, lo, hi)) {
    return false;
  }

  if (lo >= hi) {
    return false;
  }

  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    BitmapFontGlyph probe;
    if (!readGlyphRecord(font, mid, probe)) {
      return false;
    }

    if (probe.codepoint == cp) {
      glyph = probe;
      return true;
    }

    if (probe.codepoint < cp) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }

  return false;
}

CachedGlyph *loadCachedGlyph(BitmapFont &font, uint32_t cp) {
  if (!font.ready || isMissingGlyphCached(font, cp)) {
    return nullptr;
  }

  // 1. 检查RAM缓存
  for (size_t i = 0; i < FONT_CACHE_SLOTS; ++i) {
    if (font.glyphCache[i].valid && font.glyphCache[i].codepoint == cp) {
      return &font.glyphCache[i];
    }
  }

  // 2. 从SD卡加载
  BitmapFontGlyph glyph;
  if (!findGlyphRecord(font, cp, glyph)) {
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  if (glyph.bitmapSize > FONT_CACHE_MAX_BITMAP) {
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  if (!font.indexFile.seek(font.header.dataOffset + glyph.bitmapOffset)) {
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  CachedGlyph &slot = font.glyphCache[font.nextCacheSlot];
  font.nextCacheSlot = (font.nextCacheSlot + 1) % FONT_CACHE_SLOTS;

  if (!readExact(font.indexFile, slot.bitmap, glyph.bitmapSize)) {
    slot.valid = false;
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  slot.valid = true;
  slot.codepoint = cp;
  slot.glyph = glyph;
  return &slot;
}

// UTF-8 解码与文字测量
uint32_t decodeUtf8Next(const std::string &text, size_t &pos) {
  if (pos >= text.size()) {
    return 0;
  }

  uint8_t b0 = static_cast<uint8_t>(text[pos++]);
  if (b0 < 0x80) {
    return b0;
  }

  if ((b0 & 0xE0) == 0xC0 && pos < text.size()) {
    uint8_t b1 = static_cast<uint8_t>(text[pos]);
    if ((b1 & 0xC0) == 0x80) {
      ++pos;
      return ((b0 & 0x1F) << 6) | (b1 & 0x3F);
    }
  }

  if ((b0 & 0xF0) == 0xE0 && pos + 1 < text.size()) {
    uint8_t b1 = static_cast<uint8_t>(text[pos]);
    uint8_t b2 = static_cast<uint8_t>(text[pos + 1]);
    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
      pos += 2;
      return ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
    }
  }

  if ((b0 & 0xF8) == 0xF0 && pos + 2 < text.size()) {
    uint8_t b1 = static_cast<uint8_t>(text[pos]);
    uint8_t b2 = static_cast<uint8_t>(text[pos + 1]);
    uint8_t b3 = static_cast<uint8_t>(text[pos + 2]);
    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
      pos += 3;
      return ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
    }
  }

  return '?';
}


void warmTextGlyphCache(BitmapFont &font, const std::string &text) {
  if (!font.ready) {
    return;
  }

  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (isUnicodeSpace(cp)) {
      continue;
    }
    loadCachedGlyph(font, cp);
  }
}

int measureUtf8Text(BitmapFont &font, const std::string &text) {
  if (!font.ready) {
    return tft.textWidth(text.c_str());
  }

  int width = 0;
  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (isUnicodeSpace(cp)) {
      width += SPACE_ADVANCE;
      continue;
    }
    CachedGlyph *glyph = loadCachedGlyph(font, cp);
    width += glyph ? glyph->glyph.advance : UNKNOWN_GLYPH_ADVANCE;
  }
  return width;
}

int measureCodepointAdvance(BitmapFont &font, uint32_t cp) {
  if (isUnicodeSpace(cp)) {
    return SPACE_ADVANCE;
  }

  if (!font.ready) {
    char ascii[2] = { static_cast<char>(cp < 0x80 ? cp : '?'), 0 };
    return tft.textWidth(ascii);
  }

  CachedGlyph *glyph = loadCachedGlyph(font, cp);
  return glyph ? glyph->glyph.advance : UNKNOWN_GLYPH_ADVANCE;
}

// UTF-8 文字绘制
void drawFallbackQuestionTo(LovyanGFX *target, int x, int topY, uint16_t color) {
  static const uint8_t rows[8] = {
      0b00111100,
      0b01100110,
      0b00000110,
      0b00001100,
      0b00011000,
      0b00000000,
      0b00011000,
      0b00000000,
  };

  int y = topY + 4;
  for (int row = 0; row < 8; ++row) {
    int runStart = -1;
    for (int col = 0; col < 8; ++col) {
      bool on = (rows[row] & (0x80 >> col)) != 0;
      if (on) {
        if (runStart < 0) {
          runStart = col;
        }
      } else if (runStart >= 0) {
        target->drawFastHLine(x + runStart, y + row, col - runStart, color);
        runStart = -1;
      }
    }
    if (runStart >= 0) {
      target->drawFastHLine(x + runStart, y + row, 8 - runStart, color);
    }
  }
}

void drawUtf8TextTo(BitmapFont &font, LovyanGFX *target, int x, int topY, const std::string &text, uint16_t color) {
  if (!font.ready) {
    target->setTextColor(color, COLOR_BG);
    target->setCursor(x, topY);
    target->print(text.c_str());
    return;
  }

  int penX = x;
  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (isUnicodeSpace(cp)) {
      penX += SPACE_ADVANCE;
      continue;
    }
    CachedGlyph *glyph = loadCachedGlyph(font, cp);
    if (glyph) {
      const BitmapFontGlyph &g = glyph->glyph;
      int drawX = penX + g.offsetX;
      int drawY = topY + g.offsetY;
      for (uint16_t row = 0; row < g.height; ++row) {
        const uint8_t *rowData = glyph->bitmap + row * g.stride;
        int runStart = -1;
        for (uint16_t col = 0; col < g.width; ++col) {
          bool on = (rowData[col >> 3] & (0x80 >> (col & 7))) != 0;
          if (on) {
            if (runStart < 0) {
              runStart = col;
            }
          } else if (runStart >= 0) {
            target->drawFastHLine(drawX + runStart, drawY + row, col - runStart, color);
            runStart = -1;
          }
        }
        if (runStart >= 0) {
          target->drawFastHLine(drawX + runStart, drawY + row, g.width - runStart, color);
        }
      }
      penX += g.advance;
    } else {
      drawFallbackQuestionTo(target, penX, topY, color);
      penX += UNKNOWN_GLYPH_ADVANCE;
    }
  }
}

void drawUtf8Text(BitmapFont &font, int x, int topY, const std::string &text, uint16_t color) {
  drawUtf8TextTo(font, &tft, x, topY, text, color);
}
