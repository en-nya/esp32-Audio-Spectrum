// 声明 FPS、RAM 和 LCD SPI 吞吐统计叠加层接口。
#pragma once
#include <Arduino.h>
void perfCountPixels(uint32_t pixels);
void perfCountRect(int w, int h);
void drawSpiOverlay();
void drawFpsOverlay();
void drawRamOverlay();
bool updateRamStatsIfNeeded(uint32_t nowMs);
void updatePerformanceOverlay(uint32_t frameCount, uint32_t nowMs);
