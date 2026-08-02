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

#include "MetaDisplay.h"

#include <string.h>
#include "BitmapFont.h"
#include "PerfOverlay.h"

// 歌曲信息预热，分多次加载字形
void resetTextPreheatLine(TextPreheatLine &line, const std::string &text) {
  line.text = text;
  line.pos = 0;
  line.width = 0;
  line.done = false;
}

void beginMetaPreheat(const char *title, const char *artist) {
  metaPreheat.active = true;
  strncpy(metaPreheat.titleRaw, title, META_TEXT_MAX_LEN - 1);
  metaPreheat.titleRaw[META_TEXT_MAX_LEN - 1] = '\0';
  strncpy(metaPreheat.artistRaw, artist, META_TEXT_MAX_LEN - 1);
  metaPreheat.artistRaw[META_TEXT_MAX_LEN - 1] = '\0';
  metaPreheat.title = metaPreheat.titleRaw;
  metaPreheat.artist = metaPreheat.artistRaw;
  resetTextPreheatLine(metaPreheat.titleLine, metaPreheat.title);
  resetTextPreheatLine(metaPreheat.artistLine, metaPreheat.artist);
}

bool processTextPreheatLine(BitmapFont &font, TextPreheatLine &line, uint32_t deadlineMs, int &glyphBudget) {
  if (line.done) {
    return true;
  }

  if (!font.ready) {
    line.width = max(1, tft.textWidth(line.text.c_str()));
    line.done = true;
    return true;
  }

  while (line.pos < line.text.size() && glyphBudget > 0) {
    uint32_t cp = decodeUtf8Next(line.text, line.pos);
    if (cp == 0) {
      break;
    }

    line.width += measureCodepointAdvance(font, cp);
    --glyphBudget;

    if ((int32_t)(millis() - deadlineMs) >= 0) {
      return false;
    }
  }

  if (line.pos >= line.text.size()) {
    line.width = max(1, line.width);
    line.done = true;
  }

  return line.done;
}

void invalidateTextSprites() {
  titleSprite.ready = false;
  artistSprite.ready = false;
  titleLineCanvas.ready = false;
  artistLineCanvas.ready = false;
  titleLineDirty = true;
  artistLineDirty = true;
}

void commitMetaPreheat(uint32_t nowMs) {
  drawTitle = metaPreheat.title;
  drawArtist = metaPreheat.artist;
  titleWidthPx = metaPreheat.titleLine.width;
  artistWidthPx = metaPreheat.artistLine.width;

  titleScrollX = 0;
  artistScrollX = 0;
  artistScrollWaitingForTitle = false;
  lastScrollMs = nowMs;

  invalidateTextSprites();
  metaDirty = true;
  metaPreheat.active = false;
}

void processMetaPreheat(uint32_t nowMs) {
  if (!metaPreheat.active) {
    return;
  }

  uint32_t deadlineMs = nowMs + META_PREHEAT_BUDGET_MS;
  int glyphBudget = META_PREHEAT_MAX_GLYPHS_PER_LOOP;

  processTextPreheatLine(titleFont, metaPreheat.titleLine, deadlineMs, glyphBudget);
  processTextPreheatLine(artistFont, metaPreheat.artistLine, deadlineMs, glyphBudget);

  if (metaPreheat.titleLine.done && metaPreheat.artistLine.done) {
    commitMetaPreheat(nowMs);
  }
}

void ensureTextSprite(BitmapFont &font, TextSpriteCache &cache, const std::string &text, uint16_t color) {
  if (cache.ready && cache.text == text && cache.color == color) {
    return;
  }

  cache.ready = false;
  cache.text = text;
  cache.color = color;
  warmTextGlyphCache(font, text);
  cache.width = max(1, measureUtf8Text(font, text));
  cache.baseline = textTopOffset();
  int spriteWidth = min<int>(TEXT_RENDER_W, max(METER_W + TEXT_PAD_X * 2, cache.width + TEXT_PAD_X * 2));
  cache.renderWidth = spriteWidth;
  int spriteHeight = max<int>(TEXT_RENDER_H, bitmapFontLineHeight(font) + 4);
  cache.sprite.deleteSprite();
  cache.sprite.setColorDepth(16);
  if (!cache.sprite.createSprite(spriteWidth, spriteHeight)) {
    return;
  }
  cache.sprite.fillSprite(COLOR_BG);
  drawUtf8TextTo(font, &cache.sprite, TEXT_PAD_X, cache.baseline + 1, text, color);
  cache.ready = true;
}



void drawTextSpriteTo(TextSpriteCache &cache, LGFX_Sprite &target, int x, int y) {
  if (cache.ready) {
    cache.sprite.pushSprite(&target, x, y);
  }
}

bool ensureLineCanvas(LineCanvasCache &canvas, int height) {
  if (canvas.ready && canvas.height == height) {
    return true;
  }

  canvas.ready = false;
  canvas.height = height;
  canvas.sprite.deleteSprite();
  canvas.sprite.setColorDepth(16);
  if (!canvas.sprite.createSprite(METER_W, height)) {
    return false;
  }
  canvas.ready = true;
  return true;
}

void copyMetaText(char *dst, const char *src) {
  strncpy(dst, src, META_TEXT_MAX_LEN - 1);
  dst[META_TEXT_MAX_LEN - 1] = '\0';
}

// 歌曲信息回调
void avrcMetadataCallback(uint8_t attr_id, const uint8_t *text) {
  if (!text) {
    return;
  }

  char buf[META_TEXT_MAX_LEN];
  copyMetaText(buf, reinterpret_cast<const char *>(text));

  portENTER_CRITICAL(&metaMux);
  if (attr_id == ESP_AVRC_MD_ATTR_TITLE) {
    memcpy(titleText, buf, META_TEXT_MAX_LEN);
  } else if (attr_id == ESP_AVRC_MD_ATTR_ARTIST) {
    memcpy(artistText, buf, META_TEXT_MAX_LEN);
  }
  portEXIT_CRITICAL(&metaMux);
}

void applyTextFont() {
  tft.setTextSize(1.0f);
}

// 歌曲信息滚动绘制
void drawMetaMarqueeLine(int y, const std::string &text, int16_t scrollX, uint16_t color, int16_t widthPx) {
  BitmapFont &font = (y == META_Y_TITLE) ? titleFont : artistFont;
  int lineHeight = bitmapFontLineHeight(font);
  int topY = y - 10;
  int clearH = max(META_H, lineHeight + 2);
  int textY = 1;

  TextSpriteCache &cache = (y == META_Y_TITLE) ? titleSprite : artistSprite;
  LineCanvasCache &lineCanvas = (y == META_Y_TITLE) ? titleLineCanvas : artistLineCanvas;

  if (!ensureLineCanvas(lineCanvas, clearH)) {
    // 极端情况下 Sprite 创建失败，必须加 clipRect，防止文字跑出去
    tft.setClipRect(MARGIN_L, topY - 1, METER_W, clearH);
    tft.fillRect(MARGIN_L, topY - 1, METER_W, clearH, COLOR_BG);
    perfCountRect(METER_W, clearH);

    int x = MARGIN_L;
    if (widthPx > METER_W) {
      x = MARGIN_L + scrollX;
    }

    drawUtf8Text(font, x, topY, text, color);
    tft.clearClipRect();
    return;
  }

  lineCanvas.sprite.fillSprite(COLOR_BG);

  if (widthPx <= METER_W) {
    drawUtf8TextTo(font, &lineCanvas.sprite, 0, textY, text, color);
  } else {
    ensureTextSprite(font, cache, text, color);

    int baseX = scrollX;
    if (cache.ready) {
      drawTextSpriteTo(cache, lineCanvas.sprite, baseX - TEXT_PAD_X, textY);
    } else {
      drawUtf8TextTo(font, &lineCanvas.sprite, baseX, textY, text, color);
    }
  }

  lineCanvas.sprite.pushSprite(MARGIN_L, topY - 1);
  perfCountRect(METER_W, clearH);
}

void drawMetaMarquee(uint16_t titleColor, uint16_t artistColor, bool drawTitleLine, bool drawArtistLine) {
  if (!drawTitleLine && !drawArtistLine) {
    return;
  }

  tft.startWrite();

  if (drawTitleLine) {
    drawMetaMarqueeLine(META_Y_TITLE, drawTitle, titleScrollX, titleColor, titleWidthPx);
  }

  if (drawArtistLine) {
    drawMetaMarqueeLine(META_Y_ARTIST, drawArtist, artistScrollX, artistColor, artistWidthPx);
  }

  tft.endWrite();

  if (drawTitleLine) {
    titleLineDirty = false;
  }

  if (drawArtistLine) {
    artistLineDirty = false;
  }

  metaDirty = titleLineDirty || artistLineDirty;
}

// 歌曲信息刷新
void updateMetaDisplay(uint32_t nowMs) {
  char titleBuf[META_TEXT_MAX_LEN];
  char artistBuf[META_TEXT_MAX_LEN];

  portENTER_CRITICAL(&metaMux);
  memcpy(titleBuf, titleText, META_TEXT_MAX_LEN);
  memcpy(artistBuf, artistText, META_TEXT_MAX_LEN);
  portEXIT_CRITICAL(&metaMux);

  const char *titleShown = titleBuf[0] ? titleBuf : "-";
  const char *artistShown = artistBuf[0] ? artistBuf : "-";

  bool paused = (playState == ESP_AVRC_PLAYBACK_PAUSED) || (audioState != ESP_A2D_AUDIO_STATE_STARTED);
  bool stateChanged = (paused != lastPaused);
  bool textChanged = strcmp(titleShown, drawTitle.c_str()) != 0 || strcmp(artistShown, drawArtist.c_str()) != 0;

  if (textChanged) {
    if (!metaPreheat.active ||
        strcmp(titleShown, metaPreheat.titleRaw) != 0 ||
        strcmp(artistShown, metaPreheat.artistRaw) != 0) {
      beginMetaPreheat(titleShown, artistShown);
    }
  } else if (metaPreheat.active) {
    metaPreheat.active = false;
  }

  processMetaPreheat(nowMs);

  if (stateChanged) {
    lastPaused = paused;
    titleSprite.ready = false;
    artistSprite.ready = false;
    titleLineDirty = true;
    artistLineDirty = true;
    metaDirty = true;
  }

  bool titleNeedsScroll = titleWidthPx > METER_W;
  bool artistNeedsScroll = artistWidthPx > METER_W;
  bool dualScroll = titleNeedsScroll && artistNeedsScroll;
  uint32_t scrollIntervalMs = dualScroll ? META_SCROLL_INTERVAL_DUAL_MS : META_SCROLL_INTERVAL_MS;

  bool titleScrollTick = false;
  bool artistScrollTick = false;

  if ((titleNeedsScroll || artistNeedsScroll) && (nowMs - lastScrollMs) >= scrollIntervalMs) {
    lastScrollMs = nowMs;
    bool titleWrappedToRight = false;

    if (titleNeedsScroll) {
      --titleScrollX;
      if (titleScrollX <= -titleWidthPx) {
        titleScrollX = METER_W + TEXT_SCROLL_GAP;
        titleWrappedToRight = true;
      }
      titleScrollTick = true;
      titleLineDirty = true;
    } else {
      titleScrollX = 0;
      artistScrollWaitingForTitle = false;
    }

    if (artistNeedsScroll) {
      if (artistScrollWaitingForTitle) {
        if (titleWrappedToRight) {
          artistScrollX = titleScrollX + ARTIST_SCROLL_ENTRY_DELAY_PX;
          artistScrollWaitingForTitle = false;
        } else {
          artistScrollX = METER_W + TEXT_SCROLL_GAP + ARTIST_SCROLL_ENTRY_DELAY_PX;
        }
      } else {
        --artistScrollX;
        if (artistScrollX <= -artistWidthPx) {
          if (dualScroll) {
            if (titleWrappedToRight) {
              artistScrollX = titleScrollX + ARTIST_SCROLL_ENTRY_DELAY_PX;
            } else {
              artistScrollWaitingForTitle = true;
              artistScrollX = METER_W + TEXT_SCROLL_GAP + ARTIST_SCROLL_ENTRY_DELAY_PX;
            }
          } else {
            artistScrollX = METER_W + TEXT_SCROLL_GAP;
          }
        }
      }
      artistScrollTick = true;
      artistLineDirty = true;
    } else {
      artistScrollX = 0;
      artistScrollWaitingForTitle = false;
    }
  }

  if (titleNeedsScroll && !titleSprite.ready) {
    titleLineDirty = true;
  }

  if (artistNeedsScroll && !artistSprite.ready) {
    artistLineDirty = true;
  }

  bool drawTitleLine = titleLineDirty;
  bool drawArtistLine = artistLineDirty;

  bool bothScrollingThisTick = titleScrollTick && artistScrollTick;
  bool onlyScrollDirty = bothScrollingThisTick && !stateChanged && !metaDirty;

  if (drawTitleLine && drawArtistLine && onlyScrollDirty) {
    if (dualScrollDrawTitleNext) {
      drawArtistLine = false;
    } else {
      drawTitleLine = false;
    }
    dualScrollDrawTitleNext = !dualScrollDrawTitleNext;
  }

  if (drawTitleLine || drawArtistLine) {
    uint16_t textColor = paused ? COLOR_TEXT_PAUSED : COLOR_TEXT;
    uint16_t artistColor = paused ? COLOR_DIM_PAUSED : COLOR_DIM;
    drawMetaMarquee(textColor, artistColor, drawTitleLine, drawArtistLine);
  }
}
