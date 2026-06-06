# ESP32 蓝牙音频频谱分析仪

基于 ESP32 的蓝牙 A2DP 实时音频频谱分析仪。接收手机/电脑蓝牙音频流，进行实时 FFT 频谱分析，在 ST7789 LCD 上渲染 32 段频谱可视化界面。

## 功能特性

### 核心功能
- **蓝牙 A2DP Sink** — 接收 44.1kHz 16bit 立体声音频流，设备名 "ESP32-Spectrum"
- **实时 FFT 频谱** — 2048 点 FFT，75% 重叠汉明窗，32 段对数频段 (50Hz–16kHz)
- **立体声 VU 表** — 左右声道 RMS 电平独立显示，带起音/释音包络平滑
- **峰值指示器** — 每段浮动峰值点（红色），可配置下落速度
- **高频补偿** — 1kHz 起 1.5dB/倍频程倾斜补偿

### 显示界面
- **分段式频谱柱状图** — 8px 宽柱体，每格 2px 高，仅重绘变化段落
- **绿→红渐变着色** — 底部绿色过渡到顶部红色，10dB 参考线
- **曲目信息滚动显示** — 标题（16px 字体）和艺术家（12px 字体）跑马灯滚动
- **播放状态指示** — 暂停时文字变色
- **性能叠加层** — 可选 FPS / 内存 / SPI 吞吐量实时显示

### 字体系统
- **SD 卡位图字体** — 自定义 BFN1 二进制格式，支持全 Unicode BMP
- **LRU 字形缓存** — 48 槽位，首次使用自动缓存
- **预热机制** — 新曲目分帧预热字形，避免单帧卡顿
- **内置回退字体** — SD 卡不可用时自动降级到 LovyanGFX 默认字体

### 蓝牙功能
- **AVRCP 元数据** — 自动获取并显示曲目标题、艺术家
- **AVRCP 音量同步** — 手机端调节音量实时同步
- **音量持久化** — NVS 存储，重连后自动恢复（1.2s 延迟防抖）

## 硬件需求

| 组件 | 型号 | 说明 |
|------|------|------|
| 主控 | DFRobot FireBeetle 2 ESP32-E | ESP32-WROOM-32E 模组 |
| 显示屏 | ST7789 LCD | 240×320 像素，SPI 接口 |
| SD 卡 (可选) | Micro SD | SPI 模式，存放字体文件 |

## 引脚连接

### LCD 显示 (HSPI, 80MHz)

| 功能 | ESP32 GPIO | 说明 |
|------|-----------|------|
| MOSI | GPIO13 | SPI 数据 |
| SCLK | GPIO14 | SPI 时钟 |
| CS | GPIO15 | 片选 |
| DC | GPIO2 | 数据/命令选择 |
| RST | GPIO12 | 复位 |
| BL | GPIO21 | 背光 PWM (1kHz) |

### SD 卡 (VSPI, 36MHz)

| 功能 | ESP32 GPIO | 说明 |
|------|-----------|------|
| CS | GPIO5 | 片选 |
| SCLK | GPIO18 | SPI 时钟 |
| MISO | GPIO19 | SPI 数据输入 |
| MOSI | GPIO23 | SPI 数据输出 |

### 其他引脚

| 功能 | ESP32 GPIO | 状态 | 说明 |
|------|-----------|------|------|
| BOOT 按钮 | GPIO0 | 已声明，未实现 | 输入上拉，预留给亮度控制 |
| AUDIO_EN | GPIO4 | 已声明，未使用 | 音频功放使能 |
| AUDIO_IN | GPIO26 | 已声明，未使用 | 线路输入 ADC |
| BAT_ADC | GPIO34 | 已声明，未使用 | 电池电压检测 |
| XPT2046 触摸 | GPIO32/39/25/33/36 | 未使用 | 触摸控制器 |

## 软件依赖

| 库 | 版本 | 用途 |
|---|---|---|
| [ESP32-A2DP](https://github.com/pschatzmann/ESP32-A2DP) | latest | 蓝牙 A2DP 音频接收 |
| [LovyanGFX](https://github.com/lovyan03/LovyanGFX) | ^1.2.7 | ST7789 显示驱动 |
| [arduinoFFT](https://github.com/kosme/arduinoFFT) | ^2.0.4 | 快速傅里叶变换 |

## 编译与烧录

### 环境要求
- [PlatformIO](https://platformio.org/) (推荐 VS Code 扩展)
- ESP32 Arduino 框架

### 构建

```bash
# 克隆项目
git clone <repo-url>
cd esp32-Audio-Spectrum

# 编译
pio run

# 烧录并打开串口监视器
pio run -t upload -t monitor
```

### 分区表
项目使用 `huge_app.csv` 分区表，提供更大的应用程序空间。

## SD 卡设置

SD 卡为可选组件。插入 SD 卡后可加载自定义位图字体。

### 目录结构

```
SD 卡根目录/
└── font/
    ├── unifont-15.0.01_16px.bin    # 标题字体 (16px)
    └── fusion-pixel_12px.bin        # 艺术家字体 (12px)
```

### 字体格式 (BFN1)

项目使用自定义二进制字体格式，文件头结构：

```
偏移  大小  字段
0     4     magic: "BFN1"
4     2     version: 1
6     2     pixelSize: 字体像素尺寸
8     2     ascent: 升部高度
10    2     descent: 降部高度
12    4     glyphCount: 字形总数
16    4     dataOffset: 位图数据起始偏移
```

每个字形记录 32 字节，包含 codepoint、位图偏移/尺寸、advance 等信息。位图数据为 1bpp 行优先格式。

### 获取字体文件

推荐字体来源：
- **Unifont** (16px) — 覆盖完整 Unicode BMP，适合多语言曲目标题。从 [unifoundry.com](http://unifoundry.com/unifont/) 下载后使用 `tool/ttf2bitmap.py` 转换为 BFN1 格式。
- **Fusion Pixel** (12px) — 适合艺术家信息显示。

使用 `tool/ttf2bitmap.py` 将 TTF/OTF 字体转换为 BFN1 格式：

```bash
python tool/ttf2bitmap.py
# 弹出文件对话框 → 选择字体文件
# 输入字号 → 输出到 bitmap_font/ 目录
```

> 如 SD 卡未插入或字体文件缺失，系统自动降级为 LovyanGFX 内置字体。

## 使用方法

1. **上电** — 设备启动，屏幕显示静态 UI（频谱背景 + VU 表框 + 文字区域）
2. **配对蓝牙** — 手机搜索 "ESP32-Spectrum"，点击连接
3. **播放音乐** — 手机播放任意音频，频谱实时显示
4. **查看信息** — 曲目标题和艺术家在底部滚动显示
5. **音量控制** — 通过手机端音量按键调节

## 项目架构

```
├── src/
│   ├── main.cpp              # 入口，setup()/loop()
│   ├── AppConfig.h            # 所有编译时常量（引脚、布局、FFT参数、颜色）
│   ├── AppState.h/cpp         # 全局共享状态声明与定义
│   ├── lgfx_config.h          # LovyanGFX 面板/总线/背光配置
│   ├── AudioInput.h/cpp       # A2DP 音频数据回调 → 环形缓冲区
│   ├── Spectrum.h/cpp         # FFT 计算、频段映射、加窗、峰值检测
│   ├── DisplayUI.h/cpp        # 频谱柱状图、VU 表、静态 UI、渐变着色
│   ├── MetaDisplay.h/cpp      # 曲目信息跑马灯滚动、字体预热、AVRCP 回调
│   ├── BitmapFont.h/cpp       # BFN1 位图字体加载/解码/渲染/缓存
│   ├── BluetoothControl.h/cpp # A2DP Sink 初始化、AVRCP 回调、音量持久化
│   ├── PerfOverlay.h/cpp      # FPS/RAM/SPI 吞吐量性能叠加层
│   └── Scheduler.h/cpp        # 协作式轮询任务调度器
├── tool/
│   └── ttf2bitmap.py          # TTF/OTF 字体 → BFN1 格式转换器
├── data/fonts/                # SD 卡字体文件存放说明
├── LICENSE                    # AGPL 3.0 许可文本
├── README.md                  # 项目说明（本文件）
├── IO.md                      # 硬件引脚配置文档
└── platformio.ini             # PlatformIO 构建配置
```

### 数据流

```
蓝牙音频 → A2DP 回调 → 环形缓冲区 (双声道 16bit PCM)
                              ↓
                    copyLatestWindow() 取 2048 采样窗口
                              ↓
                    汉明窗 + FFT → 功率谱
                              ↓
                    32 段对数映射 + 倾斜补偿
                              ↓
                    起音/释音平滑 + 峰值跟踪
                              ↓
                    分段脏区域重绘 → ST7789
```

### 关键设计决策
- **ISR 安全** — 环形缓冲区写入使用 `portENTER_CRITICAL_ISR` 保护
- **双重互斥** — `audioMux` 保护音频缓冲区，`metaMux` 保护元数据文本
- **分帧预热** — 新元数据到达后，每次 loop 预算 2ms、最多 1 个字形，避免单帧卡顿
- **增量渲染** — 频谱仅重绘变化的段落，性能叠加层仅在数值变化时重绘
- **双缓冲文字** — 文字渲染到离屏 Sprite → 行画布 Sprite → 最终推送到显示屏

## 关键配置参数

| 参数 | 值 | 说明 |
|------|-----|------|
| FFT_SIZE | 2048 | FFT 点数 |
| BANDS | 32 | 频谱频段数 |
| SAMPLE_RATE | 44100 | 音频采样率 (Hz) |
| SNAPSHOT_HOP | 512 | 窗口滑动步长 (75% 重叠) |
| PEAK_DROP_PER_FRAME | 0.5 | 峰值下落速度 (dB/帧) |
| ATTACK_PER_FRAME | 3.5 | 电平起音速度 (dB/帧) |
| RELEASE_PER_FRAME | 1.1 | 电平释音速度 (dB/帧) |
| HF_TILT_START_HZ | 1000 | 高频补偿起始频率 |
| HF_TILT_DB_PER_OCT | 1.5 | 高频补偿斜率 (dB/oct) |
| SHOW_PERF_OVERLAY | true | 是否显示性能叠加层 |
| LOW_PRIORITY_TIME_SLICE_MS | 2 | 低优先级任务每帧时间预算 |

所有配置项定义在 [`src/AppConfig.h`](src/AppConfig.h)。

## 扩展计划

以下功能已规划但尚未实现：

- [ ] Boot 按钮亮度循环控制
- [ ] 多种可视化模式切换（柱状图/瀑布图/波形）
- [ ] 多套配色方案选择
- [ ] SD 卡配置文件（运行时参数调整）
- [ ] OTA 无线固件更新
- [ ] 节拍检测与同步视觉效果
- [ ] 电池电压监测与显示
- [ ] 线路输入（GPIO26 ADC）音频源
- [ ] 串口 CLI 调试控制台
- [ ] Wi-Fi 远程控制 Web 面板

## 许可

本项目代码采用 **[GNU Affero General Public License v3.0 (AGPL-3.0)](LICENSE)** 许可。

> 版权所有 (C) 2026 本项目的贡献者。
> 本程序为自由软件：您可以根据自由软件基金会发布的 GNU Affero 通用公共许可证（版本 3 或其后续版本）的条款重新分发和/或修改它。

### 字体许可

本项目 SD 卡字体目录（`/font/`）中的字体文件为独立作品，不受 AGPL-3.0 约束。它们采用各自的开放许可：

| 字体 | 许可 | 来源 |
|------|------|------|
| Unifont 15.0.01 | [GPLv2+（含字体嵌入例外）](https://www.gnu.org/licenses/gpl-2.0.html) / [SIL OFL 1.1](https://scripts.sil.org/OFL) 双许可 | [unifoundry.com](http://unifoundry.com/unifont/) |
| Fusion Pixel | [SIL OFL 1.1](https://scripts.sil.org/OFL) | [github.com/TakWolf/fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font) |

以上字体以二进制形式独立存放于 SD 卡，与固件构成"单纯聚合"（mere aggregation），互不传染许可。
