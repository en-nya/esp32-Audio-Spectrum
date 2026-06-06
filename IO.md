# 硬件引脚配置

ESP32 蓝牙音频频谱分析仪项目的完整引脚映射与硬件连接说明。

## 硬件概览

- **主控**: DFRobot FireBeetle 2 ESP32-E (ESP32-WROOM-32E)
- **显示屏**: ST7789 LCD (240×320 像素)
- **触摸控制器**: XPT2046 — 未使用（硬件就绪，代码未实现）
- **逻辑电平**: 3.3V

---

## ESP32 引脚映射

### 显示屏 (ST7789 LCD) — 已实现

| 功能 | ESP32 GPIO | 说明 |
|------|-----------|------|
| LCD_MOSI | GPIO13 | SPI MOSI |
| LCD_SCLK | GPIO14 | SPI 时钟 |
| LCD_CS | GPIO15 | 片选 (低有效) |
| LCD_DC | GPIO2 | 数据/命令选择 (RS) |
| LCD_RST | GPIO12 | 复位 (低有效) |
| LCD_BL | GPIO21 | 背光 PWM (1kHz, 通道 7) |

**SPI 配置**:
- 主机: HSPI (SPI2)
- 频率: 80 MHz
- 模式: 0 (CPOL=0, CPHA=0)
- DMA: 自动通道
- 面板尺寸: 240×320，旋转 90° 使用 (320×240)

### SD 卡 — 已实现（可选）

| 功能 | ESP32 GPIO | 说明 |
|------|-----------|------|
| SD_CS | GPIO5 | 片选 |
| SD_SCLK | GPIO18 | SPI 时钟 |
| SD_MISO | GPIO19 | SPI MISO（数据输入） |
| SD_MOSI | GPIO23 | SPI MOSI（数据输出） |

**SPI 配置**:
- 主机: VSPI (SPI3)
- 频率: 36 MHz
- 用途: 加载位图字体文件

### 触摸控制器 (XPT2046) — 未使用

| 功能 | ESP32 GPIO | 说明 |
|------|-----------|------|
| RTP_MOSI | GPIO32 | SPI MOSI (DIN) |
| RTP_MISO | GPIO39 | SPI MISO (DOUT) |
| RTP_SCLK | GPIO25 | SPI 时钟 (DCLK) |
| RTP_CS | GPIO33 | 片选 (低有效) |
| RTP_IRQ | GPIO36 | 触摸中断 (PENIRQ) |

SPI 频率: 2.5 MHz，IRQ 线需 10kΩ 上拉电阻。硬件已连接，固件中未启用。

### 其他外设 — 未实现

| 功能 | ESP32 GPIO | 状态 | 说明 |
|------|-----------|------|------|
| BOOT_BTN | GPIO0 | 输入上拉，无处理逻辑 | 预留给亮度控制 |
| BAT_ADC | GPIO34 | 未使用 | 电池电压 ADC（仅输入引脚） |
| AUDIO_IN | GPIO26 | 未使用 | 模拟音频输入 |
| AUDIO_EN | GPIO4 | 未使用 | 音频功放使能 |

---

## GPIO 汇总

| GPIO | 功能 | 方向 | 状态 | 备注 |
|------|------|------|------|------|
| GPIO0 | BOOT_BTN | 输入 | 未实现 | 内部上拉，启动模式选择 |
| GPIO2 | LCD_DC | 输出 | 已实现 | LCD 数据/命令选择 |
| GPIO4 | AUDIO_EN | 输出 | 未使用 | 音频功放使能 |
| GPIO5 | SD_CS | 输出 | 已实现 | SD 卡片选 |
| GPIO12 | LCD_RST | 输出 | 已实现 | LCD 复位 |
| GPIO13 | LCD_MOSI | 输出 | 已实现 | LCD HSPI MOSI |
| GPIO14 | LCD_SCLK | 输出 | 已实现 | LCD HSPI 时钟 |
| GPIO15 | LCD_CS | 输出 | 已实现 | LCD 片选 |
| GPIO16 | — | — | 可用 | 保留给扩展 |
| GPIO17 | — | — | 可用 | 保留给扩展 |
| GPIO18 | SD_SCLK | 输出 | 已实现 | SD VSPI 时钟 |
| GPIO19 | SD_MISO | 输入 | 已实现 | SD VSPI 数据输入 |
| GPIO21 | LCD_BL | 输出 | 已实现 | LCD 背光 PWM |
| GPIO22 | — | — | 可用 | 保留给扩展 |
| GPIO23 | SD_MOSI | 输出 | 已实现 | SD VSPI 数据输出 |
| GPIO25 | RTP_SCLK | 输出 | 未使用 | 触摸 SPI 时钟 |
| GPIO26 | AUDIO_IN | 输入 | 未使用 | 音频输入 |
| GPIO27 | — | — | 可用 | 保留给扩展 |
| GPIO32 | RTP_MOSI | 输出 | 未使用 | 触摸 SPI MOSI |
| GPIO33 | RTP_CS | 输出 | 未使用 | 触摸片选 |
| GPIO34 | BAT_ADC | 输入 | 未使用 | 电池电压 ADC（仅输入） |
| GPIO35 | — | 输入 | 可用 | 仅输入引脚 |
| GPIO36 | RTP_IRQ | 输入 | 未使用 | 触摸中断（仅输入） |
| GPIO39 | RTP_MISO | 输入 | 未使用 | 触摸 SPI MISO（仅输入） |

> **注意**: GPIO34–39 为仅输入引脚，无内部上拉/下拉电阻。

---

## SPI 总线分配

| 总线 | 用途 | 频率 | 引脚 |
|------|------|------|------|
| HSPI (SPI2) | ST7789 LCD | 80 MHz | MOSI=13, SCLK=14, CS=15, DC=2 |
| VSPI (SPI3) | SD 卡 | 36 MHz | MOSI=23, MISO=19, SCLK=18, CS=5 |
| 软件 SPI | XPT2046 触摸 | 2.5 MHz | MOSI=32, MISO=39, SCLK=25, CS=33 |

---

## 引脚定义位置

所有引脚定义集中在 [`src/AppConfig.h`](src/AppConfig.h) 和 [`src/lgfx_config.h`](src/lgfx_config.h)（C++ 头文件）。

关键代码片段（`src/AppConfig.h`）：

```cpp
constexpr int BOOT_BTN = 0;
constexpr int SD_CS = 5;
constexpr int SD_SCLK = 18;
constexpr int SD_MISO = 19;
constexpr int SD_MOSI = 23;
```

`src/lgfx_config.h` 中配置 LCD SPI 引脚（`LGFX` 类）：
- `pin_sclk = 14`
- `pin_mosi = 13`
- `pin_dc = 2`
- `pin_cs = 15`
- `pin_rst = 12`
- `pin_bl = 21`

---

## 扩展引脚

以下 GPIO 空闲可用：

| GPIO | 类型 | 建议用途 |
|------|------|----------|
| GPIO16 | 输入/输出 | 旋转编码器、按键 |
| GPIO17 | 输入/输出 | 旋转编码器、按键 |
| GPIO22 | 输入/输出 | WS2812B LED、I2C SCL |
| GPIO27 | 输入/输出 | I2S 数据、通用 IO |
| GPIO35 | 仅输入 | 传感器输入 |

---

## GPIO 注意事项

- **GPIO0**: 启动模式选择引脚，默认上拉。外接按键到 GND 时需注意启动时不要按下
- **GPIO12**: 启动时影响 flash 电压选择，避免外部下拉
- **GPIO34–39**: 仅输入，无内部上拉/下拉，ADC 输入需外部偏置

## 常见问题排查

### 显示问题
- **白屏**: 检查 LCD_BL (GPIO21) 是否输出 PWM，确认背光供电
- **花屏**: 检查 SPI 连接（MOSI=13, SCLK=14），确认 80MHz 频率是否稳定
- **无响应**: 检查 LCD_CS (GPIO15) 和 DC (GPIO2) 连接

### SD 卡问题
- **无法识别**: 检查 SD_CS (GPIO5)，确认卡已格式化为 FAT32
- **字体加载失败**: 确认 `/font/` 目录存在且文件名正确，查看串口日志
- **读取不稳定**: 尝试降低频率（当前 36MHz），检查 SPI 线长

### 蓝牙问题
- **无法发现设备**: 确认 ESP32 已上电且未处于 deep sleep
- **连接断开**: 检查距离和遮挡，查看串口日志中的连接状态回调

---

## 参考资料

- [ESP32 技术参考手册](https://www.espressif.com/sites/default/files/documentation/esp32_technical_reference_manual_cn.pdf)
- [ST7789V 数据手册](https://newhavendisplay.com/content/datasheets/ST7789V.pdf)
- [DFRobot FireBeetle 2 ESP32-E 文档](https://wiki.dfrobot.com/FireBeetle_Board_ESP32_E_SKU_DFR0654)
