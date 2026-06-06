/*
 * ESP32 Audio Spectrum Analyzer - Bluetooth A2DP real-time FFT spectrum display
 * Copyright (C) 2025  The Project Contributors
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
void audioDataCallback(const uint8_t *data, uint32_t len);
void a2dpAudioStateCallback(esp_a2d_audio_state_t state, void *);
