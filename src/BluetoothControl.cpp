// 配置 A2DP/AVRCP 回调并处理蓝牙连接状态与音量持久化。
#include "BluetoothControl.h"

#include <BluetoothA2DPSink.h>
#include "AppState.h"
#include "AudioInput.h"
#include "MetaDisplay.h"

BluetoothA2DPSink a2dp_sink;

// 蓝牙状态与音量回调
void initBluetoothAudio() {
  a2dp_sink.set_avrc_metadata_attribute_mask(ESP_AVRC_MD_ATTR_TITLE | ESP_AVRC_MD_ATTR_ARTIST);
  a2dp_sink.set_avrc_metadata_callback(avrcMetadataCallback);
  a2dp_sink.set_avrc_rn_playstatus_callback(avrcPlaystatusCallback);
  a2dp_sink.set_avrc_rn_volumechange(avrcVolumeCallback);
  a2dp_sink.set_on_audio_state_changed(a2dpAudioStateCallback, nullptr);
  a2dp_sink.set_on_connection_state_changed(a2dpConnectionStateCallback, nullptr);

  // a2dp_sink.set_output(Serial);
  a2dp_sink.set_stream_reader(audioDataCallback, false);
  a2dp_sink.start("ESP32-Spectrum");
}

void avrcConnectionCallback(bool) {}


void avrcPlaystatusCallback(esp_avrc_playback_stat_t playback) {
  playState = playback;
}

void a2dpConnectionStateCallback(esp_a2d_connection_state_t state, void *) {
  if (state == ESP_A2D_CONNECTION_STATE_CONNECTED) {
    a2dpConnected = true;
    volumeRestorePending = true;
    a2dpConnectedAtMs = millis();
  } else if (state == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
    a2dpConnected = false;
    volumeRestorePending = false;
  }
}

void avrcVolumeCallback(int volume) {
  if (volume < MIN_VALID_A2DP_VOLUME || volume > MAX_VALID_A2DP_VOLUME) {
    return;
  }

  uint8_t v = static_cast<uint8_t>(volume);
  savedA2dpVolume = v;
  pendingSavedA2dpVolume = v;
  volumeChangedAtMs = millis();
  volumeSavePending = true;
}

// 音量恢复与保存
void restoreA2dpVolumeIfNeeded() {
  if (!a2dpConnected || !volumeRestorePending) {
    return;
  }

  if (millis() - a2dpConnectedAtMs < VOLUME_RESTORE_DELAY_MS) {
    return;
  }

  if (savedA2dpVolume >= MIN_VALID_A2DP_VOLUME && savedA2dpVolume <= MAX_VALID_A2DP_VOLUME) {
    a2dp_sink.set_volume(savedA2dpVolume);
  }

  volumeRestorePending = false;
}

void saveA2dpVolumeIfNeeded() {
  if (!volumeSavePending) {
    return;
  }

  if (millis() - volumeChangedAtMs < VOLUME_SAVE_DEBOUNCE_MS) {
    return;
  }

  prefs.putUChar("bt_vol", pendingSavedA2dpVolume);
  volumeSavePending = false;
}
