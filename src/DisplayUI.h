#pragma once
#include <Arduino.h>
uint16_t gradColor(float t);
bool isTenDbSeg(int seg);
uint16_t spectrumCellBgColor(int seg);
uint16_t spectrumCellColor(int seg, int barSeg, int peakSeg);
void drawSpectrumBackground();
void buildGradientCache();
void drawStaticUI();
void updateMeterRow(int y, int nowValue, int &prevValue);
void drawSpectrum();
