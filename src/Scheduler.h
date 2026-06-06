#pragma once
#include <Arduino.h>
void taskRestoreA2dpVolume(uint32_t nowMs);
void taskSaveA2dpVolume(uint32_t nowMs);
void taskUpdateMetaDisplay(uint32_t nowMs);
void taskUpdatePerformanceOverlay(uint32_t nowMs);
void runLowPriorityTasks(uint32_t budgetMs);
