// 接收 A2DP PCM 数据并写入频谱分析用环形缓冲区。
#include "AudioInput.h"

#include "AppState.h"

// 蓝牙音频数据写入环形缓冲区
void audioDataCallback(const uint8_t *data, uint32_t len) {
  const int16_t *samples = reinterpret_cast<const int16_t *>(data);
  const int frames = len / 4;
  uint32_t pos = audioWritePos;
  uint32_t frameCount = audioFrameCount;

  for (int i = 0; i < frames; ++i) {
    sampleRing[0][pos] = samples[i * 2];
    sampleRing[1][pos] = samples[i * 2 + 1];
    ++pos;
    if (pos >= RING_FRAMES) {
      pos = 0;
    }
    if (frameCount < RING_FRAMES) {
      ++frameCount;
    }
  }

  audioWritePos = pos;
  audioFrameCount = frameCount;
  portENTER_CRITICAL_ISR(&audioMux);
  ringWritePos = pos;
  ringFrameCount = frameCount;
  portEXIT_CRITICAL_ISR(&audioMux);
}

void a2dpAudioStateCallback(esp_a2d_audio_state_t state, void *) {
  audioState = state;
}
