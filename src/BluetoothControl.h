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

#pragma once
#include <Arduino.h>
#include <esp_a2dp_api.h>
#include <esp_avrc_api.h>
void initBluetoothAudio();
void avrcConnectionCallback(bool connected);
void avrcPlaystatusCallback(esp_avrc_playback_stat_t playback);
void a2dpConnectionStateCallback(esp_a2d_connection_state_t state, void *);
void avrcVolumeCallback(int volume);
void restoreA2dpVolumeIfNeeded();
void saveA2dpVolumeIfNeeded();
