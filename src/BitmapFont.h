// 声明位图字体加载、字形缓存、UTF-8 解码和文本绘制接口。
#pragma once
#include "AppState.h"
bool readExact(File &file, void *dst, size_t size);
int textTopOffset();
int bitmapFontLineHeight(BitmapFont &font);
bool loadBitmapFont(BitmapFont &font, const char *path);
uint32_t decodeUtf8Next(const std::string &text, size_t &pos);
void warmTextGlyphCache(BitmapFont &font, const std::string &text);
int measureUtf8Text(BitmapFont &font, const std::string &text);
int measureCodepointAdvance(BitmapFont &font, uint32_t cp);
void drawFallbackQuestionTo(LovyanGFX *target, int x, int topY, uint16_t color);
void drawUtf8TextTo(BitmapFont &font, LovyanGFX *target, int x, int topY, const std::string &text, uint16_t color);
void drawUtf8Text(BitmapFont &font, int x, int topY, const std::string &text, uint16_t color);
