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
#include "TouchInput.h"

enum MenuItemType {
  MENU_ACTION,     // 点击触发回调
  MENU_TOGGLE,     // 点击切换 bool
  MENU_SLIDER,     // 滑动 / 点击调整 uint8_t
  MENU_SUBMENU,    // 进入子菜单
  MENU_LABEL,      // 纯文字，不可点击
};

struct MenuItem {
  const char *label;                    // 中文标签
  const char *asciiLabel;               // ASCII 回退（无 SD 卡时）
  MenuItemType type;
  void *value;                          // bool* / uint8_t* / nullptr
  uint8_t sliderMin;
  uint8_t sliderMax;
  void (*onClick)();                    // MENU_ACTION 回调
  uint8_t submenuIndex;                 // MENU_SUBMENU 目标索引
};

struct MenuPage {
  const char *title;                    // 中文标题
  const char *asciiTitle;               // ASCII 回退
  const MenuItem *items;
  uint8_t itemCount;
  uint8_t parentIndex;                  // 父页索引，0xFF = 根
};

enum MenuState {
  MENU_CLOSED,
  MENU_OPEN,
  MENU_CALIBRATING,
  MENU_CAL_FAILED,
  MENU_TESTING,      // 校准后精度测试
};

void initMenu();
void openMenu();
void closeMenu();
void returnToMenu();
void updateMenu();
void handleMenuBootShortPress();
void handleMenuBootLongPress();
void loadMenuSettings();
MenuState getMenuState();
uint8_t getBrightness();
void setBrightness(uint8_t val);
std::string collectMenuText();  // 收集所有菜单文字用于缓存

// 由 main.cpp 注入依赖
extern void (*menuApplyBrightness)(uint8_t);
