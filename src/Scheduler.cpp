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

#include "Scheduler.h"

#include "AppState.h"
#include "BluetoothControl.h"
#include "MetaDisplay.h"
#include "PerfOverlay.h"
#include "MenuSystem.h"

// 低优先级任务封装
void taskRestoreA2dpVolume(uint32_t) {
  restoreA2dpVolumeIfNeeded();
}

void taskSaveA2dpVolume(uint32_t) {
  saveA2dpVolumeIfNeeded();
}

void taskUpdateMetaDisplay(uint32_t nowMs) {
  if (getMenuState() != MENU_CLOSED) return;
  updateMetaDisplay(nowMs);
}

void taskUpdatePerformanceOverlay(uint32_t nowMs) {
  if (getMenuState() != MENU_CLOSED) {
    schedulerPendingFrames = 0;
    perfFrameCount = 0;
    perfSpiBytes = 0;
    perfLastSampleMs = nowMs;
    return;
  }
  uint32_t frameCount = schedulerPendingFrames;
  schedulerPendingFrames = 0;
  updatePerformanceOverlay(frameCount, nowMs);
}

// 分时执行低优先级任务，避免主循环被一次拖慢
SchedulerTask lowPriorityTasks[] = {
    {taskRestoreA2dpVolume, 50, 0},
    {taskSaveA2dpVolume, 100, 0},
    {taskUpdateMetaDisplay, 10, 0},
    {taskUpdatePerformanceOverlay, PERF_OVERLAY_INTERVAL_MS, 0},
};

constexpr uint8_t LOW_PRIORITY_TASK_COUNT = sizeof(lowPriorityTasks) / sizeof(lowPriorityTasks[0]);

void runLowPriorityTasks(uint32_t budgetMs) {
  uint32_t startMs = millis();

  for (uint8_t checked = 0; checked < LOW_PRIORITY_TASK_COUNT; ++checked) {
    SchedulerTask &task = lowPriorityTasks[lowPriorityTaskCursor];
    lowPriorityTaskCursor = (lowPriorityTaskCursor + 1) % LOW_PRIORITY_TASK_COUNT;

    uint32_t nowMs = millis();
    if (task.intervalMs == 0 || task.lastRunMs == 0 || (nowMs - task.lastRunMs) >= task.intervalMs) {
      task.lastRunMs = nowMs;
      task.run(nowMs);
    }

    if ((millis() - startMs) >= budgetMs) {
      break;
    }
  }
}
