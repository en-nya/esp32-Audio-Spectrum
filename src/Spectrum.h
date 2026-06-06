#pragma once
#include <Arduino.h>
void buildBandMap();
void buildHammingWindow();
bool copyLatestWindow();
void runFftFromSnapshot(float *outPowBands);
bool computeSpectrum();
