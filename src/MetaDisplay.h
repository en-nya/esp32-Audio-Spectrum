// 声明歌曲标题/歌手元数据、滚动字幕和文字 Sprite 管理接口。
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
