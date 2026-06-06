// 声明 FFT 初始化、取样和频谱计算接口。
#pragma once
#include <Arduino.h>
void buildBandMap();
void buildHammingWindow();
bool copyLatestWindow();
void runFftFromSnapshot(float *outPowBands);
bool computeSpectrum();
