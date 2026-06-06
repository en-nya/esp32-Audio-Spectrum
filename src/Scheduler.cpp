// 按时间片轮询执行音量、元数据和性能统计等低优先级任务。
#include "Scheduler.h"

#include "AppState.h"
#include "BluetoothControl.h"
#include "MetaDisplay.h"
#include "PerfOverlay.h"

// 低优先级任务封装
void taskRestoreA2dpVolume(uint32_t) {
  restoreA2dpVolumeIfNeeded();
}

void taskSaveA2dpVolume(uint32_t) {
  saveA2dpVolumeIfNeeded();
}

void taskUpdateMetaDisplay(uint32_t nowMs) {
  updateMetaDisplay(nowMs);
}

void taskUpdatePerformanceOverlay(uint32_t nowMs) {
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
