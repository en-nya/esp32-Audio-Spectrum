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

#include "MenuSystem.h"
#include "AppState.h"
#include "TouchInput.h"
#include "DisplayUI.h"
#include "BitmapFont.h"
#include "PerfOverlay.h"
#include "ColorThemes.h"
#include <esp_system.h>

void (*menuApplyBrightness)(uint8_t) = nullptr;

// ---- 字体选择 ----

static BitmapFont *menuFont() {
  if (artistFont.ready) return &artistFont;
  if (titleFont.ready) return &titleFont;
  return nullptr;
}

static const char *labelOf(const MenuItem &item) {
  BitmapFont *f = menuFont();
  return (f && f->ready) ? item.label : item.asciiLabel;
}

static void menuDrawText(int x, int y, const char *text, uint16_t color) {
  BitmapFont *f = menuFont();
  if (f && f->ready) {
    drawUtf8Text(*f, x, y, std::string(text), color);
  } else {
    tft.setTextColor(color, TFT_BLACK);
    tft.setCursor(x, y);
    tft.print(text);
  }
}

static int menuTextWidth(const char *text) {
  BitmapFont *f = menuFont();
  if (f && f->ready) {
    return measureUtf8Text(*f, std::string(text));
  }
  return strlen(text) * 6;
}

static int menuLineHeight() {
  BitmapFont *f = menuFont();
  if (f && f->ready) {
    return bitmapFontLineHeight(*f);
  }
  return 8;
}

static int menuTextY(int itemY) {
  int lh = menuLineHeight();
  return itemY + (MENU_ITEM_H - lh) / 2;
}

// ---- 配色 ----

#define C_BG getMenuTheme().bg
#define C_BG_ALT getMenuTheme().bgAlt
#define C_PANEL getMenuTheme().panel
#define C_PANEL_2 getMenuTheme().panel2
#define C_TITLE getMenuTheme().title
#define C_TEXT getMenuTheme().text
#define C_DIM getMenuTheme().dim
#define C_ACCENT getMenuTheme().accent
#define C_ACCENT_2 getMenuTheme().accent2
#define C_WARN getMenuTheme().warn
#define C_HL_BG getMenuTheme().hlBg
#define C_HL_EDGE getMenuTheme().hlEdge
#define C_HL_TEXT getMenuTheme().hlText
#define C_DIVIDER getMenuTheme().divider
#define C_SLIDER_TRACK getMenuTheme().sliderTrack
#define C_SLIDER_FILL getMenuTheme().sliderFill
#define C_SLIDER_KNOB getMenuTheme().sliderKnob
static constexpr uint16_t C_CAL_POINT = 0xF800;
static constexpr uint16_t C_CAL_DONE  = 0x07E0;
static constexpr uint16_t C_CAL_WAIT  = 0x7BEF;
static constexpr uint16_t C_TOGGLE_ON  = 0x07E0;
static constexpr uint16_t C_TOGGLE_OFF = 0x630C;

// ---- 状态 ----

static MenuState menuState = MENU_CLOSED;
static uint8_t currentPage = 0;
static int8_t selectedItem = 0;
static uint8_t brightness = 255;
static bool menuSettingsDirty = false;
static bool menuSettingsLoaded = false;
static bool lastPressed = false;
static bool longPressFired = false;
static TouchPoint touchDownPos = { -1, -1 };
static uint32_t touchDownMs = 0;
static bool dragging = false;
static int8_t dragItem = -1;
static int8_t pendingItem = -1;       // 除亮度拖拽外，抬手才触发

static TouchPoint calTargets[TP_CAL_POINTS];

static int calStep = 0;
static uint32_t calStepStartMs = 0;
static bool calSettled = false;
static bool calNeedLift = false;      // 必须抬手后才能接受下一次触摸
static uint32_t calLiftStableMs = 0;  // 抬手稳定计时
static TouchCalibration calBackup = {};
static bool calBackupValid = false;

// ---- 菜单项 ----

static void actionCalibrate();
static void actionExit();
static void actionBack();
static void drawTestingUI();
static void updateTesting();
static void drawCalibrationFailedUI();
static void enterCalibration();
static void enterTouchPad();
static void buildCalibrationTargets();
static void resetMenuTouchState(bool consumeTouch);
static void saveMenuSettingsIfNeeded();
static void markMenuSettingsDirty();
static void actionTheme0() { setColorTheme(0); buildGradientCache(); markMenuSettingsDirty(); }
static void actionTheme1() { setColorTheme(1); buildGradientCache(); markMenuSettingsDirty(); }
static void actionTheme2() { setColorTheme(2); buildGradientCache(); markMenuSettingsDirty(); }
static void actionTheme3() { setColorTheme(3); buildGradientCache(); markMenuSettingsDirty(); }
static void actionTheme4() { setColorTheme(4); buildGradientCache(); markMenuSettingsDirty(); }
static void actionTheme5() { setColorTheme(5); buildGradientCache(); markMenuSettingsDirty(); }

static const MenuItem mainItems[] = {
  { "配色方案",   "Color Theme",    MENU_SUBMENU, nullptr, 0, 0, nullptr, 1 },
  { "亮度",       "Brightness",     MENU_SLIDER,  &brightness, 1, 255, nullptr, 0 },
  { "性能叠加层", "Perf Overlay",   MENU_TOGGLE,  &perfOverlayEnabled, 0, 0, nullptr, 0 },
  { "屏幕校准",   "Calibrate",      MENU_ACTION,  nullptr, 0, 0, actionCalibrate, 0 },
  { "退出菜单",   "Exit",           MENU_ACTION,  nullptr, 0, 0, actionExit, 0 },
};

static const MenuItem themeItems[] = {
  { "德古拉夜曲", "Dracula",        MENU_ACTION, nullptr, 0, 0, actionTheme0, 0 },
  { "北境之光",   "Nord",           MENU_ACTION, nullptr, 0, 0, actionTheme1, 0 },
  { "东京夜语",   "Tokyo Night",    MENU_ACTION, nullptr, 0, 0, actionTheme2, 0 },
  { "暖棕复古",   "Gruvbox",        MENU_ACTION, nullptr, 0, 0, actionTheme3, 0 },
  { "日落余晖",   "Solarized",      MENU_ACTION, nullptr, 0, 0, actionTheme4, 0 },
  { "拿铁柔和",   "Catppuccin",     MENU_ACTION, nullptr, 0, 0, actionTheme5, 0 },
  { "返回",       "Back",           MENU_ACTION, nullptr, 0, 0, actionBack, 0 },
};

static const MenuPage pages[] = {
  { "系统菜单", "MENU",        mainItems,  5, 0xFF },
  { "配色方案", "Color Theme", themeItems, 7, 0 },
};

static const uint8_t PAGE_COUNT = sizeof(pages) / sizeof(pages[0]);

// ---- 绘制工具 ----

static constexpr int MENU_HEADER_H = 36;
static constexpr int MENU_FOOTER_H = 18;
static constexpr int MENU_CARD_X = 8;
static constexpr int MENU_CARD_W = SCREEN_WIDTH - 16;
static constexpr int MENU_INNER_X = 16;

static const char *itemIcon(const MenuItem &item) {
  switch (item.type) {
  case MENU_SUBMENU: return ">";
  case MENU_SLIDER:  return "=";
  case MENU_TOGGLE:  return "*";
  case MENU_ACTION:  return ">";
  default: return "-";
  }
}

static void drawPanelFrame(int x, int y, int w, int h, uint16_t fill, uint16_t edge) {
  tft.fillRoundRect(x, y, w, h, 8, fill);
  tft.drawRoundRect(x, y, w, h, 8, edge);
  tft.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 8, C_DIVIDER);
}

static void drawHeader(const MenuPage &page) {
  const char *title = menuFont() ? page.title : page.asciiTitle;
  tft.fillRect(0, 0, SCREEN_WIDTH, MENU_HEADER_H, C_BG);
  tft.drawFastHLine(0, MENU_HEADER_H - 1, SCREEN_WIDTH, C_DIVIDER);
  tft.drawFastHLine(0, MENU_HEADER_H - 2, SCREEN_WIDTH, C_BG_ALT);

  tft.fillRect(12, 9, 28, 18, C_ACCENT);
  tft.drawRect(12, 9, 28, 18, C_ACCENT_2);
  menuDrawText(18, 14, "SYS", C_HL_TEXT);

  menuDrawText(48, 8, title, C_TITLE);

  const char *sub = currentPage == 0 ? "BOOT MENU" : "SUBPAGE";
  tft.setTextColor(C_DIM, C_BG);
  tft.setTextSize(1);
  tft.setCursor(48, 23);
  tft.print(sub);

  tft.drawFastHLine(MENU_CARD_X, MENU_HEADER_H + 2, MENU_CARD_W, C_BG_ALT);
}

static void drawFooter() {
  int y = SCREEN_HEIGHT - MENU_FOOTER_H;
  tft.fillRect(0, y, SCREEN_WIDTH, MENU_FOOTER_H, C_BG);
  tft.drawFastHLine(0, y, SCREEN_WIDTH, C_DIVIDER);

  const char *hint = menuFont()
    ? "BOOT 短按：返回/退出    长按 3 秒：校准"
    : "BOOT short: back/exit   hold 3s: calibrate";
  menuDrawText(8, y + 5, hint, C_DIM);
}

static void drawItemBg(int idx, int y, bool selected) {
  int x = MENU_CARD_X;
  int w = MENU_CARD_W;
  int h = MENU_ITEM_H;
  drawPanelFrame(x, y, w, h, selected ? C_HL_BG : C_PANEL, selected ? C_HL_EDGE : C_PANEL_2);

  if (selected) {
    tft.fillRect(x + 6, y + 5, 3, h - 10, C_WARN);
  }
}

static void drawToggle(int x, int y, bool on) {
  int w = 30;
  int h = 16;
  int r = h / 2;
  int cy = y + h / 2;
  uint16_t track = on ? C_TOGGLE_ON : C_TOGGLE_OFF;
  tft.fillRoundRect(x, y, w, h, r, track);
  tft.drawRoundRect(x, y, w, h, r, on ? C_ACCENT_2 : C_DIVIDER);
  tft.fillCircle(on ? (x + w - r) : (x + r), cy, r - 3, C_BG);
}

static void drawSlider(int itemY, uint8_t val, uint8_t vmin, uint8_t vmax, bool selected) {
  int barX = MENU_INNER_X + 42;
  int barY = itemY + MENU_ITEM_H - MENU_SLIDER_H + 1;
  int barW = SCREEN_WIDTH - barX - 44;
  int barH = MENU_SLIDER_H - 8;
  int r = barH / 2;

  tft.fillRoundRect(barX, barY, barW, barH, r, C_SLIDER_TRACK);
  tft.drawRoundRect(barX, barY, barW, barH, r, selected ? C_HL_EDGE : C_DIVIDER);

  float frac = static_cast<float>(val - vmin) / static_cast<float>(vmax - vmin);
  int fillW = static_cast<int>(frac * barW);
  if (fillW < 1 && frac > 0.0f) fillW = 1;
  if (fillW > 0) {
    tft.fillRoundRect(barX + 1, barY + 1, fillW > 2 ? fillW - 2 : fillW, barH - 2, r, C_SLIDER_FILL);
  }

  int knobX = barX + fillW;
  if (knobX < barX + r) knobX = barX + r;
  if (knobX > barX + barW - r) knobX = barX + barW - r;
  tft.fillCircle(knobX, barY + r, r + 1, C_SLIDER_KNOB);
  tft.drawCircle(knobX, barY + r, r + 1, C_BG_ALT);

  char buf[6];
  snprintf(buf, sizeof(buf), "%u", val);
  tft.setTextColor(selected ? C_HL_TEXT : C_DIM, selected ? C_HL_BG : C_PANEL);
  tft.setTextSize(1);
  tft.setCursor(barX + barW + 6, barY + 2);
  tft.print(buf);
}

// 拖拽时只更新滑块动态部分（填充、旋钮、数值）
static void updateSliderDynamic(int itemY, uint8_t val, uint8_t vmin, uint8_t vmax, bool selected) {
  int barX = MENU_INNER_X + 42;
  int barY = itemY + MENU_ITEM_H - MENU_SLIDER_H + 1;
  int barW = SCREEN_WIDTH - barX - 44;
  int barH = MENU_SLIDER_H - 8;
  int r = barH / 2;
  uint16_t bgColor = selected ? C_HL_BG : C_PANEL;

  // 完全重绘滑块轨道（含边框），确保无残影
  tft.fillRoundRect(barX, barY, barW, barH, r, C_SLIDER_TRACK);
  tft.drawRoundRect(barX, barY, barW, barH, r, selected ? C_HL_EDGE : C_DIVIDER);

  float frac = static_cast<float>(val - vmin) / static_cast<float>(vmax - vmin);
  int fillW = static_cast<int>(frac * barW);
  if (fillW < 1 && frac > 0.0f) fillW = 1;
  if (fillW > 0) {
    tft.fillRoundRect(barX + 1, barY + 1, fillW > 2 ? fillW - 2 : fillW, barH - 2, r, C_SLIDER_FILL);
  }

  int knobX = barX + fillW;
  if (knobX < barX + r) knobX = barX + r;
  if (knobX > barX + barW - r) knobX = barX + barW - r;
  tft.fillCircle(knobX, barY + r, r + 1, C_SLIDER_KNOB);
  tft.drawCircle(knobX, barY + r, r + 1, C_BG_ALT);

  // 清除数值区域（扩大范围避免字体叠层）
  int numX = barX + barW + 6;
  int numY = barY + 2;
  tft.fillRect(numX, numY - 1, 30, 10, bgColor);

  char buf[6];
  snprintf(buf, sizeof(buf), "%u", val);
  tft.setTextColor(selected ? C_HL_TEXT : C_DIM, bgColor);
  tft.setTextSize(1);
  tft.setCursor(numX, numY);
  tft.print(buf);
}

// 绘制单个菜单项的内容（不含背景）
static void drawItemContent(uint8_t idx, const MenuItem &item, bool selected) {
  int y = MENU_TOP + idx * (MENU_ITEM_H + MENU_ITEM_PAD);
  uint16_t textColor = selected ? C_HL_TEXT : C_TITLE;
  uint16_t dimColor  = selected ? C_HL_TEXT : C_DIM;
  uint16_t itemBg    = selected ? C_HL_BG : C_PANEL;

  tft.setTextColor(dimColor, itemBg);
  tft.setTextSize(1);
  tft.setCursor(MENU_INNER_X, y + 6);
  tft.print(itemIcon(item));

  menuDrawText(MENU_INNER_X + 18, y + 6, labelOf(item), textColor);

  int rightX = SCREEN_WIDTH - 20;
  switch (item.type) {
  case MENU_TOGGLE:
    if (item.value) {
      drawToggle(rightX - 30, y + 8, *(bool *)item.value);
      const char *state = *(bool *)item.value ? "ON" : "OFF";
      tft.setTextColor(dimColor, itemBg);
      tft.setCursor(rightX - 56, y + 12);
      tft.print(state);
    }
    break;
  case MENU_SUBMENU:
    tft.setTextColor(dimColor, itemBg);
    tft.setCursor(rightX - 6, y + 12);
    tft.print(">");
    break;
  case MENU_SLIDER:
    if (item.value) {
      drawSlider(y, *(uint8_t *)item.value, item.sliderMin, item.sliderMax, selected);
    }
    break;
  case MENU_ACTION:
    tft.setTextColor(dimColor, itemBg);
    tft.setCursor(rightX - 22, y + 12);
    tft.print("RUN");
    break;
  default:
    break;
  }
}

// ---- 菜单页渲染 ----

static void drawMenuPage(const MenuPage &page) {
  tft.startWrite();
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, C_BG);
  tft.drawFastHLine(0, MENU_HEADER_H + 3, SCREEN_WIDTH, C_BG_ALT);
  drawHeader(page);
  drawFooter();

  int startY = MENU_TOP;

  for (uint8_t i = 0; i < page.itemCount; ++i) {
    int y = startY + i * (MENU_ITEM_H + MENU_ITEM_PAD);
    drawItemBg(i, y, i == selectedItem);
    drawItemContent(i, page.items[i], i == selectedItem);
  }

  tft.endWrite();
}

// ---- 增量渲染 ----

static void redrawMenuItem(uint8_t idx) {
  const MenuPage &page = pages[currentPage];
  if (idx >= page.itemCount) return;
  int y = MENU_TOP + idx * (MENU_ITEM_H + MENU_ITEM_PAD);
  const MenuItem &item = page.items[idx];
  tft.startWrite();
  drawItemBg(idx, y, idx == selectedItem);
  drawItemContent(idx, item, idx == selectedItem);
  tft.endWrite();
}

static void resetMenuTouchState(bool consumeTouch) {
  lastPressed = consumeTouch;
  longPressFired = consumeTouch;
  dragging = false;
  dragItem = -1;
  pendingItem = -1;
  touchDownPos = { -1, -1 };
  touchDownMs = 0;
}

static void restoreCalibrationBackup() {
  if (calBackupValid) {
    setTouchCalibration(calBackup);
    calBackupValid = false;
  }
}

static uint32_t pointDist2(const TouchPoint &a, const TouchPoint &b) {
  int32_t dx = static_cast<int32_t>(a.x) - static_cast<int32_t>(b.x);
  int32_t dy = static_cast<int32_t>(a.y) - static_cast<int32_t>(b.y);
  return static_cast<uint32_t>(dx * dx + dy * dy);
}

static int16_t randomInRange(int16_t minVal, int16_t maxVal) {
  if (maxVal <= minVal) return minVal;
  uint32_t span = static_cast<uint32_t>(maxVal - minVal + 1);
  return static_cast<int16_t>(minVal + (esp_random() % span));
}

static void buildCalibrationTargets() {
  calTargets[0] = { TP_CAL_CORNER_MARGIN_X, TP_CAL_CORNER_MARGIN_Y };
  calTargets[1] = { static_cast<int16_t>(SCREEN_WIDTH - TP_CAL_CORNER_MARGIN_X), TP_CAL_CORNER_MARGIN_Y };
  calTargets[2] = { TP_CAL_CORNER_MARGIN_X, static_cast<int16_t>(SCREEN_HEIGHT - TP_CAL_CORNER_MARGIN_Y) };
  calTargets[3] = { static_cast<int16_t>(SCREEN_WIDTH - TP_CAL_CORNER_MARGIN_X), static_cast<int16_t>(SCREEN_HEIGHT - TP_CAL_CORNER_MARGIN_Y) };

  for (int i = 4; i < TP_CAL_POINTS; ++i) {
    TouchPoint candidate = { SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 };
    bool found = false;

    for (int attempt = 0; attempt < 32; ++attempt) {
      candidate.x = randomInRange(TP_CAL_RANDOM_MARGIN_X, SCREEN_WIDTH - TP_CAL_RANDOM_MARGIN_X);
      candidate.y = randomInRange(TP_CAL_RANDOM_TOP, TP_CAL_RANDOM_BOTTOM);

      bool tooClose = false;
      for (int j = 0; j < i; ++j) {
        if (pointDist2(candidate, calTargets[j]) < static_cast<uint32_t>(TP_CAL_RANDOM_MIN_DIST2)) {
          tooClose = true;
          break;
        }
      }

      if (!tooClose) {
        found = true;
        break;
      }
    }

    if (!found) {
      candidate.x = static_cast<int16_t>(SCREEN_WIDTH / 2 + (i == 4 ? -40 : 40));
      candidate.y = static_cast<int16_t>(SCREEN_HEIGHT / 2 + (i == 4 ? 20 : -20));
    }

    calTargets[i] = candidate;
  }
}

static void markMenuSettingsDirty() {
  menuSettingsDirty = true;
}

static void saveMenuSettingsIfNeeded() {
  if (!menuSettingsDirty) {
    return;
  }

  prefs.putUChar("ui_brightness", brightness);
  prefs.putBool("perf_ovl", perfOverlayEnabled);
  prefs.putUChar("color_theme", getCurrentThemeIndex());
  menuSettingsDirty = false;
}

// ---- 触摸处理 ----

static bool inSliderBounds(int idx, int x, int y) {
  int startY = 40;
  int itemY = startY + idx * (MENU_ITEM_H + MENU_ITEM_PAD);
  int barY = itemY + MENU_ITEM_H - MENU_SLIDER_H - 4;
  return x >= 8 && x <= SCREEN_WIDTH - 8
      && y >= barY && y <= barY + MENU_SLIDER_H;
}

static bool inItemBounds(int idx, int x, int y) {
  int startY = 40;
  int itemY = startY + idx * (MENU_ITEM_H + MENU_ITEM_PAD);
  return x >= 8 && x <= SCREEN_WIDTH - 8
      && y >= itemY && y <= itemY + MENU_ITEM_H;
}

static float sliderFraction(int idx, int x) {
  int barX = MENU_INNER_X + 42;
  int barW = SCREEN_WIDTH - barX - 44;
  return constrain(static_cast<float>(x - barX) / barW, 0.0f, 1.0f);
}

static void handleMenuTouch(TouchPoint pt) {
  const MenuPage &page = pages[currentPage];

  // 拖动滑条中
  if (dragging && dragItem >= 0 && dragItem < page.itemCount) {
    const MenuItem &item = page.items[dragItem];
    if (item.type == MENU_SLIDER && item.value) {
      float frac = sliderFraction(dragItem, pt.x);
      uint8_t newVal = item.sliderMin + static_cast<uint8_t>(frac * (item.sliderMax - item.sliderMin));
      if (newVal != *(uint8_t *)item.value) {
        *(uint8_t *)item.value = newVal;
        if (menuApplyBrightness && item.value == &brightness)
          menuApplyBrightness(newVal);
        markMenuSettingsDirty();
        int itemY = MENU_TOP + dragItem * (MENU_ITEM_H + MENU_ITEM_PAD);
        tft.startWrite();
        updateSliderDynamic(itemY, newVal, item.sliderMin, item.sliderMax, dragItem == selectedItem);
        tft.endWrite();
      }
    }
    return;
  }

  for (uint8_t i = 0; i < page.itemCount; ++i) {
    if (!inItemBounds(i, pt.x, pt.y)) continue;

    const MenuItem &item = page.items[i];

    // 高亮跟随手指
    if (selectedItem != i) {
      uint8_t old = selectedItem;
      selectedItem = i;
      redrawMenuItem(old);
      redrawMenuItem(i);
    }

    // 滑条：只有亮度拖拽即时生效
    if (item.type == MENU_SLIDER && inSliderBounds(i, pt.x, pt.y)) {
      dragging = true;
      dragItem = i;
      longPressFired = true;
      pendingItem = -1;
      float frac = sliderFraction(i, pt.x);
      uint8_t newVal = item.sliderMin + static_cast<uint8_t>(frac * (item.sliderMax - item.sliderMin));
      if (newVal != *(uint8_t *)item.value) {
        *(uint8_t *)item.value = newVal;
        if (menuApplyBrightness && item.value == &brightness)
          menuApplyBrightness(newVal);
        markMenuSettingsDirty();
        int itemY = MENU_TOP + i * (MENU_ITEM_H + MENU_ITEM_PAD);
        tft.startWrite();
        updateSliderDynamic(itemY, newVal, item.sliderMin, item.sliderMax, i == selectedItem);
        tft.endWrite();
      }
      return;
    }

    // 其他项目只高亮，等抬手时触发；锁定首次按下的项目，防止触摸抖动改目标
    if (pendingItem < 0) {
      pendingItem = i;
    }
    longPressFired = true;
    return;
  }

  // 没命中项目时保持 pendingItem，不因单帧触摸抖动丢掉抬手触发
}

// ---- 校准 UI ----

// 绘制校准静态 UI（头、准星、底栏），不含脉冲动画
static void drawCalStatic() {
  tft.startWrite();
  tft.fillScreen(C_BG);

  tft.fillRect(0, 0, SCREEN_WIDTH, MENU_HEADER_H, C_BG);
  tft.drawFastHLine(0, MENU_HEADER_H - 1, SCREEN_WIDTH, C_DIVIDER);
  tft.fillRect(12, 9, 28, 18, C_ACCENT);
  tft.drawRect(12, 9, 28, 18, C_ACCENT_2);
  menuDrawText(18, 14, "CAL", C_HL_TEXT);

  const char *title = menuFont() ? "触摸屏校准" : "Touch Calibration";
  menuDrawText(48, 8, title, C_TITLE);
  tft.setTextColor(C_DIM, C_BG);
  tft.setTextSize(1);
  tft.setCursor(48, 23);
  tft.print("HOLD TARGET");

  int footerY = SCREEN_HEIGHT - MENU_FOOTER_H;
  tft.fillRect(0, footerY, SCREEN_WIDTH, MENU_FOOTER_H, C_BG);
  tft.drawFastHLine(0, footerY, SCREEN_WIDTH, C_DIVIDER);
  const char *footerHint = menuFont()
    ? "按住准星不动完成采样  |  BOOT 键取消"
    : "Hold crosshair to sample | BOOT: cancel";
  menuDrawText(8, footerY + 5, footerHint, C_DIM);

  tft.endWrite();
}

// 增量更新：提示文字 + 准星状态 + 脉冲
static void drawCalDynamic() {
  tft.startWrite();

  // 提示文字区域
  tft.fillRect(0, MENU_HEADER_H + 2, SCREEN_WIDTH, 26, C_BG);
  const char *stepHint = menuFont() ? "依次按住每个十字准星" : "Tap & hold each crosshair";
  menuDrawText(16, MENU_HEADER_H + 8, stepHint, C_DIM);
  char buf[32];
  snprintf(buf, sizeof(buf), menuFont() ? "进度：%d / %d" : "Step: %d / %d", calStep + 1, TP_CAL_POINTS);
  tft.setTextColor(C_DIM, C_BG);
  tft.setTextSize(1);
  tft.setCursor(16, MENU_HEADER_H + 22);
  tft.print(buf);

  for (int i = 0; i < TP_CAL_POINTS; ++i) {
    bool done = (i < calStep);
    bool current = (i == calStep);
    uint16_t color = current ? C_CAL_POINT : (done ? C_CAL_DONE : C_CAL_WAIT);

    int cx = calTargets[i].x;
    int cy = calTargets[i].y;
    int r = 12;
    int inner = 5;

    // 清除旧准星区域（画黑色方块再重绘）
    tft.fillRect(cx - r - 7, cy - r - 7, (r + 7) * 2, (r + 7) * 2, C_BG);

    tft.drawCircle(cx, cy, r, color);
    tft.drawCircle(cx, cy, r - 1, color);
    tft.drawFastHLine(cx - r - 6, cy, 6, color);
    tft.drawFastHLine(cx + r + 1, cy, 6, color);
    tft.drawFastVLine(cx, cy - r - 6, 6, color);
    tft.drawFastVLine(cx, cy + r + 1, 6, color);
    tft.drawFastHLine(cx - inner, cy, inner * 2 + 1, color);
    tft.drawFastVLine(cx, cy - inner, inner * 2 + 1, color);

    if (done) {
      tft.setTextColor(C_CAL_DONE, C_BG);
      tft.setCursor(cx - 3, cy - 5);
      tft.print("v");
    }

    if (current) {
      int pulse = ((millis() / 200) % 2 == 0) ? 2 : 1;
      for (int p = 0; p < pulse; ++p) {
        tft.drawCircle(cx, cy, r + 3 + p * 2, C_CAL_POINT);
      }
    }
  }

  tft.endWrite();
}

static void advanceCalStep();

static void enterCalibration() {
  calBackup = getTouchCalibration();
  calBackupValid = calBackup.valid;

  buildCalibrationTargets();
  menuState = MENU_CALIBRATING;
  calStep = 0;
  calStepStartMs = 0;
  calSettled = false;
  calNeedLift = true;    // 进入校准先等手指完全抬起（继承自菜单触摸）
  calLiftStableMs = 0;
  calibrateTouchReset();
  calibrateTouchSetRef(0, calTargets[0].x, calTargets[0].y);
  drawCalStatic();
  drawCalDynamic();
}

static void updateCalibration() {
  static uint32_t lastAnimMs = 0;
  uint32_t nowMs = millis();

  if (nowMs - lastAnimMs >= 200) {
    lastAnimMs = nowMs;
    drawCalDynamic();
  }

  bool pressed = touchIsPressed();

  // ── 阶段 0：等手指完全抬起 ──
  if (calNeedLift) {
    if (pressed) {
      calLiftStableMs = 0;   // 还按着，重置计时
      return;
    }
    if (calLiftStableMs == 0) {
      calLiftStableMs = nowMs;
      return;
    }
    if (nowMs - calLiftStableMs < 80) return;  // 抬稳 ≥ 80ms 防抖
    calNeedLift = false;
    calSettled = false;
    calStepStartMs = 0;
    calLiftStableMs = 0;
    drawCalDynamic();
    return;
  }

  // ── 阶段 1：等按下 ──
  if (!pressed) {
    if (calSettled) {
      calSettled = false;
      calStepStartMs = 0;
      drawCalDynamic();
    }
    return;
  }

  if (calStepStartMs == 0) {
    calStepStartMs = nowMs;   // 记录首次按下时间
    return;
  }

  // ── 阶段 2：消抖等待 ──
  if (!calSettled) {
    if (nowMs - calStepStartMs >= TP_CAL_SETTLE_MS) {
      calSettled = true;
      drawCalDynamic();
    }
    return;
  }

  // ── 阶段 3：持续采样，采够样本才进入下一点 ──
  calibrateTouchSample(calStep);

  if (calibrateTouchSampleCount(calStep) >= TP_CAL_SAMPLES) {
    advanceCalStep();
  }
}

static void advanceCalStep() {
  ++calStep;
  if (calStep >= TP_CAL_POINTS) {
    if (calibrateTouchFinish()) {
      calBackupValid = false;
      menuState = MENU_TESTING;
      lastPressed = true;
      longPressFired = true;
      drawTestingUI();
    } else {
      restoreCalibrationBackup();
      menuState = MENU_CAL_FAILED;
      lastPressed = true;
      longPressFired = true;
      drawCalibrationFailedUI();
    }
  } else {
    // 进入下一点：必须先抬手
    calNeedLift = true;
    calLiftStableMs = 0;
    calSettled = false;
    calStepStartMs = 0;
    calibrateTouchSetRef(calStep, calTargets[calStep].x, calTargets[calStep].y);
    drawCalDynamic();
  }
}

static void drawCalibrationFailedUI() {
  tft.startWrite();
  tft.fillScreen(C_BG);

  tft.fillRect(0, 0, SCREEN_WIDTH, MENU_HEADER_H, C_BG);
  tft.drawFastHLine(0, MENU_HEADER_H - 1, SCREEN_WIDTH, C_DIVIDER);
  tft.fillRect(12, 9, 28, 18, C_WARN);
  tft.drawRect(12, 9, 28, 18, C_ACCENT_2);
  menuDrawText(18, 14, "ERR", C_BG);

  const char *title = menuFont() ? "校准失败" : "Calibration Failed";
  menuDrawText(48, 8, title, C_TITLE);
  tft.setTextColor(C_DIM, C_BG);
  tft.setTextSize(1);
  tft.setCursor(48, 23);
  tft.print("RETRY REQUIRED");

  drawPanelFrame(12, 64, SCREEN_WIDTH - 24, 64, C_PANEL, C_PANEL_2);
  const char *line1 = menuFont() ? "采样或拟合失败，未保存校准数据" : "Sampling/fit failed; calibration not saved";
  const char *line2 = menuFont() ? "请重新进入校准并按稳每个准星" : "Retry and hold each crosshair steady";
  menuDrawText(22, 82, line1, C_TEXT);
  menuDrawText(22, 104, line2, C_DIM);

  int footerY = SCREEN_HEIGHT - MENU_FOOTER_H;
  tft.fillRect(0, footerY, SCREEN_WIDTH, MENU_FOOTER_H, C_BG);
  tft.drawFastHLine(0, footerY, SCREEN_WIDTH, C_DIVIDER);
  const char *footerHint = menuFont()
    ? "BOOT 键返回菜单"
    : "BOOT: back to menu";
  menuDrawText(8, footerY + 5, footerHint, C_DIM);

  tft.endWrite();
}

// ---- 精度测试 ----

static void drawTestingUI() {
  tft.startWrite();
  tft.fillScreen(C_BG);
  tft.endWrite();
}

static void restoreTestingPoint(int x, int y) {
  int gridTop = MENU_HEADER_H + 6;
  int gridBottom = SCREEN_HEIGHT - 24;
  int rx = x - 6;
  int ry = y - 6;
  int rw = 13;
  int rh = 13;

  tft.fillRect(rx, ry, rw, rh, C_PANEL);

  for (int gx = 80; gx < SCREEN_WIDTH; gx += 80) {
    if (gx >= rx && gx < rx + rw) {
      int y0 = max(ry, gridTop + 6);
      int y1 = min(ry + rh, gridBottom - 6);
      if (y1 > y0) tft.drawFastVLine(gx, y0, y1 - y0, C_DIVIDER);
    }
  }
  for (int gy = gridTop + 26; gy < gridBottom - 8; gy += 40) {
    if (gy >= ry && gy < ry + rh) {
      int x0 = max(rx, 14);
      int x1 = min(rx + rw, SCREEN_WIDTH - 14);
      if (x1 > x0) tft.drawFastHLine(x0, gy, x1 - x0, C_DIVIDER);
    }
  }
}

static void updateTesting() {
  static int lastX = -1, lastY = -1;

  if (!touchIsPressed()) {
    lastX = -1;
    lastY = -1;
    return;
  }

  TouchPoint pt = readTouch();
  if (pt.x < 0 || pt.y < 0) return;
  if (pt.x < 0 || pt.x >= SCREEN_WIDTH || pt.y < 0 || pt.y >= SCREEN_HEIGHT) return;

  if (lastX >= 0) {
    int dx = pt.x - lastX;
    int dy = pt.y - lastY;
    if ((dx * dx + dy * dy) < 16) {
      return;
    }
  }

  tft.startWrite();
  tft.fillCircle(pt.x, pt.y, 2, C_ACCENT);
  tft.endWrite();

  lastX = pt.x;
  lastY = pt.y;
}

// ---- 动作回调 ----

static void enterTouchPad() {
  menuState = MENU_TESTING;
  lastPressed = true;
  longPressFired = true;
  drawTestingUI();
}

static void actionCalibrate() {
  enterTouchPad();
}
static void actionExit()       { closeMenu(); }

static void actionBack() {
  if (currentPage > 0 && pages[currentPage].parentIndex < PAGE_COUNT) {
    currentPage = pages[currentPage].parentIndex;
    selectedItem = 0;
    drawMenuPage(pages[currentPage]);
  } else {
    closeMenu();
  }
}

// ---- 公开接口 ----

void initMenu() {
  brightness = 255;
  menuSettingsDirty = false;
  menuSettingsLoaded = false;
}

void loadMenuSettings() {
  if (menuSettingsLoaded) {
    return;
  }

  brightness = prefs.getUChar("ui_brightness", 255);
  if (brightness == 0) {
    brightness = 1;
  }
  perfOverlayEnabled = prefs.getBool("perf_ovl", true);
  uint8_t savedTheme = prefs.getUChar("color_theme", 0);
  if (savedTheme >= COLOR_THEME_COUNT) savedTheme = 0;
  setColorTheme(savedTheme);
  menuSettingsDirty = false;
  menuSettingsLoaded = true;

  if (menuApplyBrightness) {
    menuApplyBrightness(brightness);
  }
}

void openMenu() {
  if (menuState != MENU_CLOSED) return;
  menuState = MENU_OPEN;
  currentPage = 0;
  selectedItem = 0;
  resetMenuTouchState(false);
  drawMenuPage(pages[currentPage]);
}

void returnToMenu() {
  restoreCalibrationBackup();
  menuState = MENU_OPEN;
  currentPage = 0;
  selectedItem = 0;
  resetMenuTouchState(true);
  drawMenuPage(pages[currentPage]);
}

void closeMenu() {
  saveMenuSettingsIfNeeded();
  menuState = MENU_CLOSED;
  drawStaticUI();

  // 强制下帧全部重绘
  for (int i = 0; i < BANDS; ++i) {
    prevSeg[i] = -1;
    prevPeakSeg[i] = -1;
  }
  leftMeterPrev = 0;
  rightMeterPrev = 0;

  // 强制性能叠加层重绘
  perfLastDrawnFps = -1;
  perfLastDrawnSpiKbps = -1;
  perfRamDirty = true;

  // 强制元数据显示重绘
  metaDirty = true;
  titleLineDirty = true;
  artistLineDirty = true;
}

void updateMenu() {
  if (menuState == MENU_CLOSED) return;

  if (menuState == MENU_CALIBRATING) {
    updateCalibration();
    return;
  }

  if (menuState == MENU_CAL_FAILED) {
    return;
  }

  if (menuState == MENU_TESTING) {
    updateTesting();
    return;
  }

  if (!touchIsPressed()) {
    bool wasDragging = dragging;
    int8_t releasedDragItem = dragItem;

    if (dragging) {
      dragging = false;
      dragItem = -1;
    }

    if (wasDragging && releasedDragItem >= 0) {
      redrawMenuItem(releasedDragItem);
    }

    if (pendingItem >= 0) {
      const MenuPage &page = pages[currentPage];
      int8_t itemIndex = pendingItem;
      pendingItem = -1;

      if (itemIndex < page.itemCount) {
        const MenuItem &item = page.items[itemIndex];
        if (item.type == MENU_TOGGLE && item.value) {
          *(bool *)item.value = !(*(bool *)item.value);
          markMenuSettingsDirty();
          redrawMenuItem(itemIndex);
        } else if (item.type == MENU_ACTION && item.onClick) {
          item.onClick();
        } else if (item.type == MENU_SUBMENU && item.submenuIndex < PAGE_COUNT) {
          currentPage = item.submenuIndex;
          selectedItem = 0;
          resetMenuTouchState(true);
          drawMenuPage(pages[currentPage]);
        }
      }
    }

    if (menuState != MENU_OPEN) {
      lastPressed = false;
      longPressFired = false;
      touchDownMs = 0;
      return;
    }

    saveMenuSettingsIfNeeded();
    lastPressed = false;
    longPressFired = false;
    touchDownMs = 0;
    return;
  }

  TouchPoint pt = readTouch();
  if (pt.x < 0) return;

  if (!lastPressed) {
    lastPressed = true;
    touchDownPos = pt;
    touchDownMs = millis();
    longPressFired = false;
  }

  handleMenuTouch(pt);
}

void handleMenuBootShortPress() {
  switch (menuState) {
    case MENU_CLOSED:
      openMenu();
      break;
    case MENU_OPEN:
      if (currentPage > 0 && pages[currentPage].parentIndex < PAGE_COUNT) {
        currentPage = pages[currentPage].parentIndex;
        selectedItem = 0;
        resetMenuTouchState(true);
        drawMenuPage(pages[currentPage]);
      } else {
        closeMenu();
      }
      break;
    case MENU_CALIBRATING:
    case MENU_CAL_FAILED:
    case MENU_TESTING:
      returnToMenu();
      break;
  }
}

void handleMenuBootLongPress() {
  // 长按功能已移除，所有操作通过菜单项完成
  // Long press removed for better UX - all actions via menu items
}

MenuState getMenuState() { return menuState; }
uint8_t getBrightness()  { return brightness; }

void setBrightness(uint8_t val) {
  brightness = val;
  markMenuSettingsDirty();
  if (menuApplyBrightness) menuApplyBrightness(val);
}

std::string collectMenuText() {
  std::string text;

  // 所有页面标题和菜单项
  for (uint8_t p = 0; p < PAGE_COUNT; ++p) {
    text += pages[p].title;
    text += pages[p].asciiTitle;
    for (uint8_t i = 0; i < pages[p].itemCount; ++i) {
      text += pages[p].items[i].label;
      text += pages[p].items[i].asciiLabel;
    }
  }

  // 顶部徽标和底部说明
  text += "SYSBOOT MENUSUBPAGE";
  text += "BOOT 短按：返回/退出    长按 3 秒：校准";
  text += "BOOT short: back/exit   hold 3s: calibrate";

  // 校准界面文字
  text += "触摸屏校准Touch CalibrationHOLD TARGET";
  text += "按住准星不动完成采样  |  BOOT 键取消";
  text += "依次按住每个十字准星进度：";
  text += "Hold crosshair to sample | BOOT: cancel";
  text += "Step: ";
  text += "校准失败Calibration FailedRETRY REQUIRED";
  text += "采样或拟合失败，未保存校准数据";
  text += "请重新进入校准并按稳每个准星";
  text += "Sampling/fit failed; calibration not saved";
  text += "Retry and hold each crosshair steady";
  text += "BOOT 键返回菜单BOOT: back to menu";
  text += "校准精度测试Accuracy TestTOUCH TRACKING";
  text += "拖动手指测试精度  |  BOOT 键返回";
  text += "Drag to test accuracy | BOOT: back";
  text += "CALERRTSTvONOFFRUN>";

  return text;
}
