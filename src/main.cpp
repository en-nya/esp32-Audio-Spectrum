#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <BluetoothA2DPSink.h>
#include <arduinoFFT.h>
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <math.h>
#include <string.h>
#include <string>
#include "lgfx_config.h"

// 引脚与屏幕参数
constexpr int BOOT_BTN = 0;
constexpr int SD_CS = 5;
constexpr int SD_SCLK = 18;
constexpr int SD_MISO = 19;
constexpr int SD_MOSI = 23;

constexpr int SCREEN_WIDTH = 320;
constexpr int SCREEN_HEIGHT = 240;

constexpr int MARGIN_L = 16;
constexpr int MARGIN_R = 16;
constexpr int MARGIN_T = 16;

// 频谱分析参数
constexpr int FFT_SIZE = 2048;
constexpr int BANDS = 32;
constexpr int SAMPLE_RATE = 44100;
constexpr float FFT_NORM = 1.0f / 32768.0f;
constexpr float WINDOW_GAIN = 0.54f;
constexpr float FFT_SCALE = 2.0f / (FFT_SIZE * WINDOW_GAIN);
constexpr int SNAPSHOT_HOP = FFT_SIZE / 4;
constexpr int RING_FRAMES = FFT_SIZE + SNAPSHOT_HOP;
constexpr float HF_TILT_START_HZ = 1000.0f;
constexpr float HF_TILT_DB_PER_OCT = 1.5f;

// 频段中心频率
static const float centers[BANDS] = {
    50.0f, 63.0f, 80.0f, 100.0f,
    125.0f, 160.0f, 200.0f, 250.0f,
    315.0f, 400.0f, 500.0f, 630.0f,
    800.0f, 1000.0f, 1250.0f, 1600.0f,
    2000.0f, 2500.0f, 3150.0f, 4000.0f,
    5000.0f, 6300.0f, 8000.0f, 9000.0f,
    10000.0f, 10800.0f, 11600.0f, 12500.0f,
    13400.0f, 14200.0f, 15000.0f, 16000.0f
};

// 频谱柱布局
constexpr int DRAW_W = SCREEN_WIDTH - MARGIN_L - MARGIN_R;
constexpr int BAR_W = 8;
constexpr int BAR_GAP = 1;
constexpr int BAR_X0 = MARGIN_L;
constexpr int BAR_TOP = MARGIN_T;
constexpr int BAR_BASE_Y = 152;
constexpr int BAR_AREA_H = BAR_BASE_Y - BAR_TOP;

constexpr int SEG_H = 2;
constexpr int SEG_GAP = 1;
constexpr int SEG_PITCH = SEG_H + SEG_GAP;
constexpr int MAX_SEG = BAR_AREA_H / SEG_PITCH;

// 电平表与歌曲信息布局
constexpr int METER_W = DRAW_W;
constexpr int L_METER_Y = 156;
constexpr int R_METER_Y = 168;

constexpr int META_Y_TITLE = 198;
constexpr int META_Y_ARTIST = 218;
constexpr int META_H = 16;
constexpr char TITLE_FONT_BIN_PATH[] = "/font/unifont-15.0.01_16px.bin";
constexpr char ARTIST_FONT_BIN_PATH[] = "/font/fusion-pixel_12px.bin";

// 字体与滚动文字参数
constexpr size_t FONT_CACHE_SLOTS = 48;
constexpr size_t FONT_CACHE_MAX_BITMAP = 96;
constexpr size_t FONT_MISSING_CACHE_SLOTS = 128;
constexpr int SPACE_ADVANCE = 6;
constexpr int TEXT_PAD_X = 2;
constexpr int UNKNOWN_GLYPH_ADVANCE = 8;
constexpr int TEXT_SCROLL_GAP = 10;
constexpr uint16_t TEXT_RENDER_W = 1280;
constexpr uint16_t TEXT_RENDER_H = 18;
constexpr size_t META_TEXT_MAX_LEN = 128;
constexpr uint32_t META_SCROLL_INTERVAL_MS = 40;
constexpr uint32_t META_SCROLL_INTERVAL_DUAL_MS = 50;

// 动画响应速度
constexpr float PEAK_DROP_PER_FRAME = 0.5f;
constexpr float ATTACK_PER_FRAME = 3.5f;
constexpr float RELEASE_PER_FRAME = 1.1f;

// 蓝牙音量保存参数
constexpr uint8_t DEFAULT_A2DP_VOLUME = 100;
constexpr uint8_t MIN_VALID_A2DP_VOLUME = 1;
constexpr uint8_t MAX_VALID_A2DP_VOLUME = 127;
constexpr uint32_t VOLUME_RESTORE_DELAY_MS = 1200;
constexpr uint32_t VOLUME_SAVE_DEBOUNCE_MS = 800;

// 颜色与性能显示参数
constexpr uint16_t COLOR_BG = TFT_BLACK;
constexpr uint16_t COLOR_BAR = 0x07E0;
constexpr uint16_t COLOR_PEAK = TFT_RED;
constexpr uint16_t COLOR_GRID_DARK = 0x18C3;
constexpr uint16_t COLOR_GRID_LIGHT = 0x2945;
constexpr uint16_t COLOR_METER_FRAME = 0x2945;
constexpr uint16_t COLOR_TEXT = 0xBDF7;
constexpr uint16_t COLOR_DIM = 0x7BEF;
constexpr uint16_t COLOR_SPECTRUM_CELL = 0x0861;
constexpr uint16_t COLOR_SPECTRUM_CELL_10DB = 0x18E4;
constexpr uint16_t COLOR_SPECTRUM_CELL_DIM = 0x0420;
constexpr uint16_t COLOR_TEXT_PAUSED = 0x94B2;
constexpr uint16_t COLOR_DIM_PAUSED = 0x6B4D;
constexpr uint16_t COLOR_PERF_TEXT = 0x9CF3;

constexpr uint32_t META_PREHEAT_BUDGET_MS = 2;
constexpr int META_PREHEAT_MAX_GLYPHS_PER_LOOP = 1;
constexpr uint32_t LOW_PRIORITY_TIME_SLICE_MS = 2;
constexpr bool SHOW_PERF_OVERLAY = true;
constexpr uint32_t PERF_OVERLAY_INTERVAL_MS = 200;
constexpr uint32_t PERF_SERIAL_INTERVAL_MS = 1000;
constexpr uint32_t PERF_RAM_INTERVAL_MS = 5000;
constexpr float PERF_FPS_SMOOTHING = 0.35f;
constexpr int PERF_OVERLAY_X = 5;
constexpr int PERF_OVERLAY_Y = 2;
constexpr int PERF_OVERLAY_H = 12;
constexpr int PERF_FPS_X = PERF_OVERLAY_X;
constexpr int PERF_FPS_W = 54;
constexpr int PERF_RAM_X = PERF_FPS_X + PERF_FPS_W;
constexpr int PERF_RAM_W = 84;
constexpr int PERF_SPI_X = PERF_RAM_X + PERF_RAM_W;
constexpr int PERF_SPI_W = SCREEN_WIDTH - PERF_SPI_X;
constexpr float PERF_SPI_SMOOTHING = 0.35f;



// 硬件与库对象
LGFX tft;
SPIClass sdSpi(VSPI);
BluetoothA2DPSink a2dp_sink;
ArduinoFFT<float> FFT;
Preferences prefs;

// FFT 缓冲区
float vReal[FFT_SIZE];
float vImag[FFT_SIZE];
float hammingWindow[FFT_SIZE / 2];

// 音频环形缓冲区
int16_t sampleRing[2][RING_FRAMES];
volatile uint32_t ringWritePos = 0;
volatile uint32_t ringFrameCount = 0;
uint32_t audioWritePos = 0;
uint32_t audioFrameCount = 0;
uint32_t lastSnapshotWritePos = 0;
uint32_t perfRamLastSampleMs = 0;
uint32_t perfRamUsedKb = 0;
uint8_t perfRamUsedPercent = 0;
bool snapshotPrimed = false;
bool spectrumActiveLastLoop = false;
uint32_t perfSpiBytes = 0;
float perfSpiKbps = 0.0f;
int16_t perfLastDrawnSpiKbps = -1;

// 频谱和电平当前状态
float barNow[BANDS];
float peakNow[BANDS];
int16_t prevSeg[BANDS];
int16_t prevPeakSeg[BANDS];

// 每个频段对应的 FFT bin
int bandBinStart[BANDS];
int bandBinEnd[BANDS];
float bandTiltDb[BANDS];

int leftMeterPrev = 0;
int rightMeterPrev = 0;
float leftMeterSmoothed = 0.0f;
float rightMeterSmoothed = 0.0f;
float leftRms = 0.0f;
float rightRms = 0.0f;

// 播放状态与歌曲信息
volatile esp_avrc_playback_stat_t playState = ESP_AVRC_PLAYBACK_PLAYING;
volatile esp_a2d_audio_state_t audioState = ESP_A2D_AUDIO_STATE_STOPPED;
char titleText[META_TEXT_MAX_LEN] = "-";
char artistText[META_TEXT_MAX_LEN] = "-";
std::string drawTitle = "";
std::string drawArtist = "";

// 字幕滚动状态
int16_t titleScrollX = 0;
int16_t artistScrollX = 0;
int16_t titleWidthPx = 6;
int16_t artistWidthPx = 6;
uint32_t lastScrollMs = 0;
bool lastPaused = false;
bool metaDirty = true;
bool titleLineDirty = true;
bool artistLineDirty = true;
bool dualScrollDrawTitleNext = true;

// SD 字体加载状态
bool sdOk = false;
bool titleFontPresent = false;
bool artistFontPresent = false;

// 蓝牙连接与音量保存状态
bool a2dpConnected = false;
bool volumeRestorePending = false;
bool volumeSavePending = false;
uint8_t savedA2dpVolume = DEFAULT_A2DP_VOLUME;
uint8_t pendingSavedA2dpVolume = DEFAULT_A2DP_VOLUME;
uint32_t a2dpConnectedAtMs = 0;
uint32_t volumeChangedAtMs = 0;
uint32_t schedulerPendingFrames = 0;
uint8_t lowPriorityTaskCursor = 0;

// 左右声道电平颜色缓存
uint16_t meterGradient[METER_W];

// 中断共享数据保护锁
portMUX_TYPE audioMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE metaMux = portMUX_INITIALIZER_UNLOCKED;

// 低优先级任务调度结构
using SchedulerTaskFn = void (*)(uint32_t nowMs);

struct SchedulerTask {
  SchedulerTaskFn run;
  uint32_t intervalMs;
  uint32_t lastRunMs;
};

// 位图字体文件结构
struct __attribute__((packed)) BitmapFontHeader {
  char magic[4];
  uint16_t version;
  uint16_t pixelSize;
  uint16_t ascent;
  uint16_t descent;
  uint32_t glyphCount;
  uint32_t dataOffset;
};

struct __attribute__((packed)) BitmapFontGlyph {
  uint32_t codepoint;
  uint32_t bitmapOffset;
  uint32_t bitmapSize;
  uint16_t width;
  uint16_t height;
  uint16_t stride;
  int16_t advance;
  int16_t offsetX;
  int16_t offsetY;
};

static_assert(sizeof(BitmapFontHeader) == 20, "BitmapFontHeader size mismatch");
static_assert(sizeof(BitmapFontGlyph) == 24, "BitmapFontGlyph size mismatch");

// 字符缓存与字体状态
struct CachedGlyph {
  bool valid;
  uint32_t codepoint;
  BitmapFontGlyph glyph;
  uint8_t bitmap[FONT_CACHE_MAX_BITMAP];
};

constexpr size_t FONT_BMP_PAGE_CACHE_SLOTS = 256;
struct FontPageRange {
  bool valid;
  uint32_t start;
  uint32_t end;
};

struct BitmapFont {
  BitmapFontHeader header = {};
  File indexFile;
  CachedGlyph glyphCache[FONT_CACHE_SLOTS] = {};
  uint32_t missingGlyphCache[FONT_MISSING_CACHE_SLOTS] = {};
  FontPageRange bmpPageCache[FONT_BMP_PAGE_CACHE_SLOTS] = {};
  size_t nextCacheSlot = 0;
  size_t nextMissingGlyphSlot = 0;
  bool ready = false;
};


// 歌曲信息文字缓存
struct TextSpriteCache {
  std::string text;
  uint16_t color = COLOR_TEXT;
  int width = 0;
  int renderWidth = 0;
  int baseline = 10;
  bool ready = false;
  LGFX_Sprite sprite{&tft};
};

struct LineCanvasCache {
  int height = 0;
  bool ready = false;
  LGFX_Sprite sprite{&tft};
};

struct TextPreheatLine {
  std::string text;
  size_t pos = 0;
  int width = 0;
  bool done = false;
};

struct MetaPreheatState {
  bool active = false;
  char titleRaw[META_TEXT_MAX_LEN] = "-";
  char artistRaw[META_TEXT_MAX_LEN] = "-";
  std::string title;
  std::string artist;
  TextPreheatLine titleLine;
  TextPreheatLine artistLine;
};

// 字体与文字运行状态
BitmapFont titleFont;
BitmapFont artistFont;
TextSpriteCache titleSprite;
TextSpriteCache artistSprite;
LineCanvasCache titleLineCanvas;
LineCanvasCache artistLineCanvas;
Print *a2dpNullOutput = nullptr;
MetaPreheatState metaPreheat;
// 性能统计状态
uint32_t perfFrameCount = 0;
uint32_t perfLastSampleMs = 0;
float perfFps = 0.0f;
int16_t perfLastDrawnFps = -1;
bool perfRamDirty = true;

// 性能统计工具
void drawSpectrum();

inline void perfCountPixels(uint32_t pixels) {
  if (SHOW_PERF_OVERLAY) {
    perfSpiBytes += pixels * 2;
  }
}

inline void perfCountRect(int w, int h) {
  if (w > 0 && h > 0) {
    perfCountPixels(static_cast<uint32_t>(w) * static_cast<uint32_t>(h));
  }
}

void drawSpiOverlay() {
  int16_t shownKbps = static_cast<int16_t>(perfSpiKbps + 0.5f);
  if (shownKbps == perfLastDrawnSpiKbps) {
    return;
  }

  perfLastDrawnSpiKbps = shownKbps;

  char buf[18];
  snprintf(buf, sizeof(buf), " LCD:%4uKbps",
           static_cast<unsigned>(shownKbps));

  tft.startWrite();
  tft.fillRect(PERF_SPI_X, PERF_OVERLAY_Y, PERF_SPI_W, PERF_OVERLAY_H, COLOR_BG);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_PERF_TEXT, COLOR_BG);
  tft.setCursor(PERF_SPI_X, PERF_OVERLAY_Y + 2);
  tft.print(buf);
  tft.endWrite();

  perfCountRect(PERF_SPI_W, PERF_OVERLAY_H);
}

// 基础工具函数
uint16_t gradColor(float t) {
  t = constrain(t, 0.0f, 1.0f);
  uint8_t r, g, b;
  if (t < 0.33f) {
    float k = t / 0.33f;
    r = static_cast<uint8_t>(k * 180);
    g = 255;
    b = 0;
  } else if (t < 0.66f) {
    float k = (t - 0.33f) / 0.33f;
    r = 180 + static_cast<uint8_t>(k * 75);
    g = 255 - static_cast<uint8_t>(k * 80);
    b = 0;
  } else {
    float k = (t - 0.66f) / 0.34f;
    r = 255;
    g = 175 - static_cast<uint8_t>(k * 150);
    b = 0;
  }
  return tft.color565(r, g, b);
}

bool readExact(File &file, void *dst, size_t size) {
  return file.read(reinterpret_cast<uint8_t *>(dst), size) == static_cast<int>(size);
}

int textTopOffset() {
  return 0;
}

int bitmapFontLineHeight(BitmapFont &font) {
  return font.ready ? (font.header.ascent + font.header.descent) : META_H;
}

bool isMissingGlyphCached(BitmapFont &font, uint32_t cp) {
  if (cp == 0) {
    return true;
  }

  for (size_t i = 0; i < FONT_MISSING_CACHE_SLOTS; ++i) {
    if (font.missingGlyphCache[i] == cp) {
      return true;
    }
  }
  return false;
}

void rememberMissingGlyph(BitmapFont &font, uint32_t cp) {
  if (cp == 0 || isMissingGlyphCached(font, cp)) {
    return;
  }

  font.missingGlyphCache[font.nextMissingGlyphSlot] = cp;
  font.nextMissingGlyphSlot = (font.nextMissingGlyphSlot + 1) % FONT_MISSING_CACHE_SLOTS;
}

void clearMissingGlyphCache(BitmapFont &font) {
  font.nextMissingGlyphSlot = 0;
  for (size_t i = 0; i < FONT_MISSING_CACHE_SLOTS; ++i) {
    font.missingGlyphCache[i] = 0;
  }
}

bool isUnicodeSpace(uint32_t cp) {
  return cp == 0x20 ||
         cp == 0x00A0 ||
         cp == 0x1680 ||
         cp == 0x202F ||
         cp == 0x205F ||
         cp == 0x3000 ||
         (cp >= 0x2000 && cp <= 0x200A);
}

// 字体加载与查找
bool loadBitmapFont(BitmapFont &font, const char *path) {
  font.ready = false;
  if (!sdOk) {
    return false;
  }

  font.indexFile.close();
  font.indexFile = SD.open(path, FILE_READ);
  if (!font.indexFile) {
    return false;
  }

  if (!readExact(font.indexFile, &font.header, sizeof(font.header))) {
    font.indexFile.close();
    return false;
  }

  if (memcmp(font.header.magic, "BFN1", 4) != 0 || font.header.version != 1) {
    font.indexFile.close();
    return false;
  }

  font.nextCacheSlot = 0;

  for (size_t i = 0; i < FONT_CACHE_SLOTS; ++i) {
    font.glyphCache[i].valid = false;
  }

  for (size_t i = 0; i < FONT_BMP_PAGE_CACHE_SLOTS; ++i) {
    font.bmpPageCache[i].valid = false;
    font.bmpPageCache[i].start = 0;
    font.bmpPageCache[i].end = 0;
  }

  clearMissingGlyphCache(font);
  font.ready = true;
  return true;
}

bool readGlyphRecord(BitmapFont &font, uint32_t glyphIndex, BitmapFontGlyph &glyph);

bool lowerBoundGlyphIndex(BitmapFont &font, uint32_t cp, uint32_t &index) {
  uint32_t lo = 0;
  uint32_t hi = font.header.glyphCount;

  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    BitmapFontGlyph probe;
    if (!readGlyphRecord(font, mid, probe)) {
      return false;
    }

    if (probe.codepoint < cp) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }

  index = lo;
  return true;
}

bool getBmpPageRange(BitmapFont &font, uint32_t cp, uint32_t &lo, uint32_t &hi) {
  if (cp > 0xFFFF) {
    lo = 0;
    hi = font.header.glyphCount;
    return true;
  }

  uint32_t page = cp >> 8;
  FontPageRange &range = font.bmpPageCache[page];

  if (!range.valid) {
    uint32_t startCp = page << 8;
    uint32_t endCp = startCp + 0x100;

    if (!lowerBoundGlyphIndex(font, startCp, range.start)) {
      return false;
    }
    if (!lowerBoundGlyphIndex(font, endCp, range.end)) {
      return false;
    }

    range.valid = true;
  }

  lo = range.start;
  hi = range.end;
  return true;
}

bool readGlyphRecord(BitmapFont &font, uint32_t glyphIndex, BitmapFontGlyph &glyph) {
  if (!font.indexFile || glyphIndex >= font.header.glyphCount) {
    return false;
  }
  uint32_t recordOffset = sizeof(BitmapFontHeader) + glyphIndex * sizeof(BitmapFontGlyph);
  if (!font.indexFile.seek(recordOffset)) {
    return false;
  }
  return readExact(font.indexFile, &glyph, sizeof(glyph));
}

bool findGlyphRecord(BitmapFont &font, uint32_t cp, BitmapFontGlyph &glyph) {
  if (!font.ready) {
    return false;
  }

  uint32_t lo = 0;
  uint32_t hi = font.header.glyphCount;

  if (!getBmpPageRange(font, cp, lo, hi)) {
    return false;
  }

  if (lo >= hi) {
    return false;
  }

  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    BitmapFontGlyph probe;
    if (!readGlyphRecord(font, mid, probe)) {
      return false;
    }

    if (probe.codepoint == cp) {
      glyph = probe;
      return true;
    }

    if (probe.codepoint < cp) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }

  return false;
}

CachedGlyph *loadCachedGlyph(BitmapFont &font, uint32_t cp) {
  if (!font.ready || isMissingGlyphCached(font, cp)) {
    return nullptr;
  }

  for (size_t i = 0; i < FONT_CACHE_SLOTS; ++i) {
    if (font.glyphCache[i].valid && font.glyphCache[i].codepoint == cp) {
      return &font.glyphCache[i];
    }
  }

  BitmapFontGlyph glyph;
  if (!findGlyphRecord(font, cp, glyph)) {
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  if (glyph.bitmapSize > FONT_CACHE_MAX_BITMAP) {
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  if (!font.indexFile.seek(font.header.dataOffset + glyph.bitmapOffset)) {
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  CachedGlyph &slot = font.glyphCache[font.nextCacheSlot];
  font.nextCacheSlot = (font.nextCacheSlot + 1) % FONT_CACHE_SLOTS;

  if (!readExact(font.indexFile, slot.bitmap, glyph.bitmapSize)) {
    slot.valid = false;
    rememberMissingGlyph(font, cp);
    return nullptr;
  }

  slot.valid = true;
  slot.codepoint = cp;
  slot.glyph = glyph;
  return &slot;
}

// UTF-8 解码与文字测量
uint32_t decodeUtf8Next(const std::string &text, size_t &pos) {
  if (pos >= text.size()) {
    return 0;
  }

  uint8_t b0 = static_cast<uint8_t>(text[pos++]);
  if (b0 < 0x80) {
    return b0;
  }

  if ((b0 & 0xE0) == 0xC0 && pos < text.size()) {
    uint8_t b1 = static_cast<uint8_t>(text[pos]);
    if ((b1 & 0xC0) == 0x80) {
      ++pos;
      return ((b0 & 0x1F) << 6) | (b1 & 0x3F);
    }
  }

  if ((b0 & 0xF0) == 0xE0 && pos + 1 < text.size()) {
    uint8_t b1 = static_cast<uint8_t>(text[pos]);
    uint8_t b2 = static_cast<uint8_t>(text[pos + 1]);
    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
      pos += 2;
      return ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
    }
  }

  if ((b0 & 0xF8) == 0xF0 && pos + 2 < text.size()) {
    uint8_t b1 = static_cast<uint8_t>(text[pos]);
    uint8_t b2 = static_cast<uint8_t>(text[pos + 1]);
    uint8_t b3 = static_cast<uint8_t>(text[pos + 2]);
    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
      pos += 3;
      return ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
    }
  }

  return '?';
}


void warmTextGlyphCache(BitmapFont &font, const std::string &text) {
  if (!font.ready) {
    return;
  }

  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (isUnicodeSpace(cp)) {
      continue;
    }
    loadCachedGlyph(font, cp);
  }
}

int measureUtf8Text(BitmapFont &font, const std::string &text) {
  if (!font.ready) {
    return tft.textWidth(text.c_str());
  }

  int width = 0;
  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (isUnicodeSpace(cp)) {
      width += SPACE_ADVANCE;
      continue;
    }
    CachedGlyph *glyph = loadCachedGlyph(font, cp);
    width += glyph ? glyph->glyph.advance : UNKNOWN_GLYPH_ADVANCE;
  }
  return width;
}

int measureCodepointAdvance(BitmapFont &font, uint32_t cp) {
  if (isUnicodeSpace(cp)) {
    return SPACE_ADVANCE;
  }

  if (!font.ready) {
    char ascii[2] = { static_cast<char>(cp < 0x80 ? cp : '?'), 0 };
    return tft.textWidth(ascii);
  }

  CachedGlyph *glyph = loadCachedGlyph(font, cp);
  return glyph ? glyph->glyph.advance : UNKNOWN_GLYPH_ADVANCE;
}

// 歌曲信息预热，分多次加载字形
void resetTextPreheatLine(TextPreheatLine &line, const std::string &text) {
  line.text = text;
  line.pos = 0;
  line.width = 0;
  line.done = false;
}

void beginMetaPreheat(const char *title, const char *artist) {
  metaPreheat.active = true;
  strncpy(metaPreheat.titleRaw, title, META_TEXT_MAX_LEN - 1);
  metaPreheat.titleRaw[META_TEXT_MAX_LEN - 1] = '\0';
  strncpy(metaPreheat.artistRaw, artist, META_TEXT_MAX_LEN - 1);
  metaPreheat.artistRaw[META_TEXT_MAX_LEN - 1] = '\0';
  metaPreheat.title = metaPreheat.titleRaw;
  metaPreheat.artist = metaPreheat.artistRaw;
  resetTextPreheatLine(metaPreheat.titleLine, metaPreheat.title);
  resetTextPreheatLine(metaPreheat.artistLine, metaPreheat.artist);
}

bool processTextPreheatLine(BitmapFont &font, TextPreheatLine &line, uint32_t deadlineMs, int &glyphBudget) {
  if (line.done) {
    return true;
  }

  if (!font.ready) {
    line.width = max(1, tft.textWidth(line.text.c_str()));
    line.done = true;
    return true;
  }

  while (line.pos < line.text.size() && glyphBudget > 0) {
    uint32_t cp = decodeUtf8Next(line.text, line.pos);
    if (cp == 0) {
      break;
    }

    line.width += measureCodepointAdvance(font, cp);
    --glyphBudget;

    if ((int32_t)(millis() - deadlineMs) >= 0) {
      return false;
    }
  }

  if (line.pos >= line.text.size()) {
    line.width = max(1, line.width);
    line.done = true;
  }

  return line.done;
}

void invalidateTextSprites() {
  titleSprite.ready = false;
  artistSprite.ready = false;
  titleLineCanvas.ready = false;
  artistLineCanvas.ready = false;
  titleLineDirty = true;
  artistLineDirty = true;
}

void commitMetaPreheat(uint32_t nowMs) {
  drawTitle = metaPreheat.title;
  drawArtist = metaPreheat.artist;
  titleWidthPx = metaPreheat.titleLine.width;
  artistWidthPx = metaPreheat.artistLine.width;

  titleScrollX = 0;
  artistScrollX = 0;
  lastScrollMs = nowMs;

  invalidateTextSprites();
  metaDirty = true;
  metaPreheat.active = false;
}

void processMetaPreheat(uint32_t nowMs) {
  if (!metaPreheat.active) {
    return;
  }

  uint32_t deadlineMs = nowMs + META_PREHEAT_BUDGET_MS;
  int glyphBudget = META_PREHEAT_MAX_GLYPHS_PER_LOOP;

  processTextPreheatLine(titleFont, metaPreheat.titleLine, deadlineMs, glyphBudget);
  processTextPreheatLine(artistFont, metaPreheat.artistLine, deadlineMs, glyphBudget);

  if (metaPreheat.titleLine.done && metaPreheat.artistLine.done) {
    commitMetaPreheat(nowMs);
  }
}

// UTF-8 文字绘制
void drawFallbackQuestionTo(LovyanGFX *target, int x, int topY, uint16_t color) {
  static const uint8_t rows[8] = {
      0b00111100,
      0b01100110,
      0b00000110,
      0b00001100,
      0b00011000,
      0b00000000,
      0b00011000,
      0b00000000,
  };

  int y = topY + 4;
  for (int row = 0; row < 8; ++row) {
    int runStart = -1;
    for (int col = 0; col < 8; ++col) {
      bool on = (rows[row] & (0x80 >> col)) != 0;
      if (on) {
        if (runStart < 0) {
          runStart = col;
        }
      } else if (runStart >= 0) {
        target->drawFastHLine(x + runStart, y + row, col - runStart, color);
        runStart = -1;
      }
    }
    if (runStart >= 0) {
      target->drawFastHLine(x + runStart, y + row, 8 - runStart, color);
    }
  }
}

void drawUtf8TextTo(BitmapFont &font, LovyanGFX *target, int x, int topY, const std::string &text, uint16_t color) {
  if (!font.ready) {
    target->setTextColor(color, COLOR_BG);
    target->setCursor(x, topY);
    target->print(text.c_str());
    return;
  }

  int penX = x;
  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (isUnicodeSpace(cp)) {
      penX += SPACE_ADVANCE;
      continue;
    }
    CachedGlyph *glyph = loadCachedGlyph(font, cp);
    if (glyph) {
      const BitmapFontGlyph &g = glyph->glyph;
      int drawX = penX + g.offsetX;
      int drawY = topY + g.offsetY;
      for (uint16_t row = 0; row < g.height; ++row) {
        const uint8_t *rowData = glyph->bitmap + row * g.stride;
        int runStart = -1;
        for (uint16_t col = 0; col < g.width; ++col) {
          bool on = (rowData[col >> 3] & (0x80 >> (col & 7))) != 0;
          if (on) {
            if (runStart < 0) {
              runStart = col;
            }
          } else if (runStart >= 0) {
            target->drawFastHLine(drawX + runStart, drawY + row, col - runStart, color);
            runStart = -1;
          }
        }
        if (runStart >= 0) {
          target->drawFastHLine(drawX + runStart, drawY + row, g.width - runStart, color);
        }
      }
      penX += g.advance;
    } else {
      drawFallbackQuestionTo(target, penX, topY, color);
      penX += UNKNOWN_GLYPH_ADVANCE;
    }
  }
}

void drawUtf8Text(BitmapFont &font, int x, int topY, const std::string &text, uint16_t color) {
  drawUtf8TextTo(font, &tft, x, topY, text, color);
}

void ensureTextSprite(BitmapFont &font, TextSpriteCache &cache, const std::string &text, uint16_t color) {
  if (cache.ready && cache.text == text && cache.color == color) {
    return;
  }

  cache.ready = false;
  cache.text = text;
  cache.color = color;
  cache.width = max(1, measureUtf8Text(font, text));
  cache.baseline = textTopOffset();
  int spriteWidth = min<int>(TEXT_RENDER_W, max(METER_W + TEXT_PAD_X * 2, cache.width + TEXT_PAD_X * 2));
  cache.renderWidth = spriteWidth;
  int spriteHeight = max<int>(TEXT_RENDER_H, bitmapFontLineHeight(font) + 4);
  cache.sprite.deleteSprite();
  cache.sprite.setColorDepth(16);
  if (!cache.sprite.createSprite(spriteWidth, spriteHeight)) {
    return;
  }
  cache.sprite.fillSprite(COLOR_BG);
  drawUtf8TextTo(font, &cache.sprite, TEXT_PAD_X, cache.baseline + 1, text, color);
  cache.ready = true;
}



void drawTextSpriteTo(TextSpriteCache &cache, LGFX_Sprite &target, int x, int y) {
  if (cache.ready) {
    cache.sprite.pushSprite(&target, x, y);
  }
}

bool ensureLineCanvas(LineCanvasCache &canvas, int height) {
  if (canvas.ready && canvas.height == height) {
    return true;
  }

  canvas.ready = false;
  canvas.height = height;
  canvas.sprite.deleteSprite();
  canvas.sprite.setColorDepth(16);
  if (!canvas.sprite.createSprite(METER_W, height)) {
    return false;
  }
  canvas.ready = true;
  return true;
}

bool isTenDbSeg(int seg) {
  if (seg <= 0) {
    return false;
  }

  for (int i = 1; i <= 6; ++i) {
    int lineSeg = static_cast<int>((MAX_SEG * i) / 6.0f + 0.5f);
    if (seg == lineSeg) {
      return true;
    }
  }

  return false;
}

uint16_t spectrumCellBgColor(int seg) {
  return isTenDbSeg(seg) ? COLOR_SPECTRUM_CELL_10DB : COLOR_SPECTRUM_CELL;
}

uint16_t spectrumCellColor(int seg, int barSeg, int peakSeg) {
  if (peakSeg > 0 && seg == peakSeg) {
    return COLOR_PEAK;
  }

  if (seg <= barSeg) {
    return COLOR_BAR;
  }

  return spectrumCellBgColor(seg);
}

void drawSpectrumBackground() {
  tft.startWrite();

  for (int i = 0; i < BANDS; ++i) {
    int x = BAR_X0 + i * (BAR_W + BAR_GAP);
    for (int s = 1; s <= MAX_SEG; ++s) {
      int y = BAR_BASE_Y - s * SEG_PITCH;
      tft.fillRect(x, y, BAR_W, SEG_H, spectrumCellBgColor(s));
      perfCountRect(BAR_W, SEG_H);
    }
  }

  tft.endWrite();
}

// 频谱初始化
void buildGradientCache() {
  for (int i = 0; i < METER_W; ++i) {
    meterGradient[i] = gradColor(static_cast<float>(i) / METER_W);
  }
}

void buildBandMap() {
  for (int i = 0; i < BANDS; ++i) {
    float c = centers[i];
    float low = c / 1.1224620483f;
    float high = c * 1.1224620483f;

    int b0 = max(1, static_cast<int>(low * FFT_SIZE / SAMPLE_RATE));
    int b1 = min((FFT_SIZE / 2) - 1, static_cast<int>(high * FFT_SIZE / SAMPLE_RATE));
    if (b1 < b0) {
      b1 = b0;
    }
    bandBinStart[i] = b0;
    bandBinEnd[i] = b1;

    float tiltDb = 0.0f;
    if (c >= HF_TILT_START_HZ) {
      tiltDb = log2f(c / HF_TILT_START_HZ) * HF_TILT_DB_PER_OCT;
    }

    int n = b1 - b0 + 1;
    bandTiltDb[i] = tiltDb + 20.0f * log10f(FFT_NORM * FFT_SCALE) - 10.0f * log10f(static_cast<float>(n));
  }
}

void buildHammingWindow() {
  for (int i = 0; i < (FFT_SIZE / 2); ++i) {
    float ratio = static_cast<float>(i) / static_cast<float>(FFT_SIZE - 1);
    hammingWindow[i] = 0.54f - 0.46f * cosf(2.0f * PI * ratio);
  }
}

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

// FFT 取样与计算
bool copyLatestWindow() {
  uint32_t writePos = 0;
  uint32_t frameCount = 0;

  portENTER_CRITICAL(&audioMux);
  writePos = ringWritePos;
  frameCount = ringFrameCount;
  portEXIT_CRITICAL(&audioMux);

  if (frameCount < FFT_SIZE) {
    return false;
  }

  uint32_t advanced = snapshotPrimed ? (writePos + RING_FRAMES - lastSnapshotWritePos) % RING_FRAMES : FFT_SIZE;
  if (snapshotPrimed && advanced < SNAPSHOT_HOP) {
    return false;
  }

  uint32_t start = (writePos + RING_FRAMES - FFT_SIZE) % RING_FRAMES;
  uint32_t firstLen = min<uint32_t>(FFT_SIZE, RING_FRAMES - start);
  uint32_t dst = 0;

  for (uint32_t i = 0; i < firstLen; ++i) {
    uint32_t src = start + i;
    vReal[dst] = static_cast<float>(sampleRing[0][src]);
    vImag[dst] = static_cast<float>(sampleRing[1][src]);
    ++dst;
  }

  for (uint32_t i = firstLen; i < FFT_SIZE; ++i) {
    uint32_t src = i - firstLen;
    vReal[dst] = static_cast<float>(sampleRing[0][src]);
    vImag[dst] = static_cast<float>(sampleRing[1][src]);
    ++dst;
  }

  lastSnapshotWritePos = writePos;
  snapshotPrimed = true;
  return true;
}

void runFftFromSnapshot(float *outPowBands) {
  float leftAcc = 0.0f;
  float rightAcc = 0.0f;
  float mean = 0.0f;

  for (int i = 0; i < FFT_SIZE; ++i) {
    float left = vReal[i];
    float right = vImag[i];
    float mono = 0.5f * (left + right);

    leftAcc += left * left;
    rightAcc += right * right;
    mean += mono;
    vReal[i] = mono;
    vImag[i] = 0.0f;
  }

  leftRms = sqrtf(leftAcc / FFT_SIZE) * FFT_NORM;
  rightRms = sqrtf(rightAcc / FFT_SIZE) * FFT_NORM;
  mean /= FFT_SIZE;

  for (int i = 0; i < (FFT_SIZE / 2); ++i) {
    int j = FFT_SIZE - 1 - i;
    float w = hammingWindow[i];
    vReal[i] = (vReal[i] - mean) * w;
    vReal[j] = (vReal[j] - mean) * w;
  }

  FFT.compute(vReal, vImag, FFT_SIZE, FFT_FORWARD);

  for (int i = 0; i < BANDS; ++i) {
    int b0 = bandBinStart[i];
    int b1 = bandBinEnd[i];
    float p = 0.0f;
    for (int k = b0; k <= b1; ++k) {
      p += vReal[k] * vReal[k] + vImag[k] * vImag[k];
    }
    outPowBands[i] = p;
  }
}

// 蓝牙状态与音量回调
void avrcConnectionCallback(bool) {}

void a2dpAudioStateCallback(esp_a2d_audio_state_t state, void *) {
  audioState = state;
}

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

void copyMetaText(char *dst, const char *src) {
  strncpy(dst, src, META_TEXT_MAX_LEN - 1);
  dst[META_TEXT_MAX_LEN - 1] = '\0';
}

// 歌曲信息回调
void avrcMetadataCallback(uint8_t attr_id, const uint8_t *text) {
  if (!text) {
    return;
  }

  char buf[META_TEXT_MAX_LEN];
  copyMetaText(buf, reinterpret_cast<const char *>(text));

  portENTER_CRITICAL(&metaMux);
  if (attr_id == ESP_AVRC_MD_ATTR_TITLE) {
    memcpy(titleText, buf, META_TEXT_MAX_LEN);
  } else if (attr_id == ESP_AVRC_MD_ATTR_ARTIST) {
    memcpy(artistText, buf, META_TEXT_MAX_LEN);
  }
  portEXIT_CRITICAL(&metaMux);
}

void applyTextFont() {
  tft.setTextSize(1.0f);
}

// 静态界面与绘制辅助
void drawStaticUI() {
  tft.fillScreen(COLOR_BG);
  perfCountRect(SCREEN_WIDTH, SCREEN_HEIGHT);

  drawSpectrumBackground();

  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 1, DRAW_W, COLOR_GRID_LIGHT);
  perfCountRect(DRAW_W, 1);

  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 2, DRAW_W, COLOR_GRID_DARK);
  perfCountRect(DRAW_W, 1);

  tft.drawRect(MARGIN_L, L_METER_Y, METER_W, 6, COLOR_METER_FRAME);
  perfCountPixels(METER_W * 2 + 6 * 2 - 4);

  tft.drawRect(MARGIN_L, R_METER_Y, METER_W, 6, COLOR_METER_FRAME);
  perfCountPixels(METER_W * 2 + 6 * 2 - 4);

  tft.setTextColor(COLOR_TEXT, COLOR_BG);
  tft.setTextSize(1);

  tft.setCursor(MARGIN_L - 10, L_METER_Y + 1);
  tft.print("L");
  perfCountRect(6, 8);

  tft.setCursor(MARGIN_L - 10, R_METER_Y + 1);
  tft.print("R");
  perfCountRect(6, 8);
}

bool isSpectrumActive() {
  return playState != ESP_AVRC_PLAYBACK_PAUSED && audioState == ESP_A2D_AUDIO_STATE_STARTED;
}

void clearSpectrumState() {
  for (int i = 0; i < BANDS; ++i) {
    barNow[i] = 0.0f;
    peakNow[i] = 0.0f;
  }

  leftRms = 0.0f;
  rightRms = 0.0f;
  leftMeterSmoothed = 0.0f;
  rightMeterSmoothed = 0.0f;
  snapshotPrimed = false;
  lastSnapshotWritePos = ringWritePos;
  drawSpectrum();
}

// 频谱数据更新
bool computeSpectrum() {
  if (!copyLatestWindow()) {
    return false;
  }

  float monoPow[BANDS];
  runFftFromSnapshot(monoPow);

  for (int i = 0; i < BANDS; ++i) {
    float pwr = monoPow[i];
    float db = 10.0f * log10f(pwr + 1e-24f) + bandTiltDb[i];

    float norm = constrain((db + 70.0f) / 65.0f, 0.0f, 1.0f);
    float target = norm * MAX_SEG;

    if (target > barNow[i]) {
      barNow[i] += (target - barNow[i]) * 0.80f;
    } else {
      float diff = barNow[i] - target;
      float fullness = barNow[i] / MAX_SEG;
      float release = 0.25f + diff * 0.35f + fullness * fullness * 2.35f;

      if (release > diff) {
        release = diff;
      }

      barNow[i] -= release;

      if (barNow[i] < 0.0f) {
        barNow[i] = 0.0f;
      }
}

    if (barNow[i] > peakNow[i]) {
      peakNow[i] = barNow[i];
    } else {
      peakNow[i] = max(0.0f, peakNow[i] - PEAK_DROP_PER_FRAME);
    }

    if (peakNow[i] < barNow[i] + 1.0f) {
      peakNow[i] = min(static_cast<float>(MAX_SEG), barNow[i] + 1.0f);
    }
  }

  return true;
}

// 歌曲信息滚动绘制
void drawMetaMarqueeLine(int y, const std::string &text, int16_t scrollX, uint16_t color, int16_t widthPx) {
  BitmapFont &font = (y == META_Y_TITLE) ? titleFont : artistFont;
  int lineHeight = bitmapFontLineHeight(font);
  int topY = y - 10;
  int clearH = max(META_H, lineHeight + 2);
  int textY = 1;

  TextSpriteCache &cache = (y == META_Y_TITLE) ? titleSprite : artistSprite;
  LineCanvasCache &lineCanvas = (y == META_Y_TITLE) ? titleLineCanvas : artistLineCanvas;

  if (!ensureLineCanvas(lineCanvas, clearH)) {
    // 极端情况下 Sprite 创建失败，必须加 clipRect，防止文字跑出去
    tft.setClipRect(MARGIN_L, topY - 1, METER_W, clearH);
    tft.fillRect(MARGIN_L, topY - 1, METER_W, clearH, COLOR_BG);
    perfCountRect(METER_W, clearH);

    int x = MARGIN_L;
    if (widthPx > METER_W) {
      int baseX = -scrollX;
      if (scrollX > widthPx) {
        baseX = METER_W + TEXT_SCROLL_GAP - (scrollX - widthPx - 1);
      }
      x = MARGIN_L + baseX;
    }

    drawUtf8Text(font, x, topY, text, color);
    tft.clearClipRect();
    return;
  }

  lineCanvas.sprite.fillSprite(COLOR_BG);

  if (widthPx <= METER_W) {
    drawUtf8TextTo(font, &lineCanvas.sprite, 0, textY, text, color);
  } else {
    ensureTextSprite(font, cache, text, color);

    int baseX = -scrollX;
    if (scrollX > widthPx) {
      baseX = METER_W + TEXT_SCROLL_GAP - (scrollX - widthPx);
    }
    if (cache.ready) {
      drawTextSpriteTo(cache, lineCanvas.sprite, baseX - TEXT_PAD_X, textY);
    } else {
      drawUtf8TextTo(font, &lineCanvas.sprite, baseX, textY, text, color);
    }
  }

  lineCanvas.sprite.pushSprite(MARGIN_L, topY - 1);
  perfCountRect(METER_W, clearH);
}

void drawMetaMarquee(uint16_t titleColor, uint16_t artistColor, bool drawTitleLine, bool drawArtistLine) {
  if (!drawTitleLine && !drawArtistLine) {
    return;
  }

  tft.startWrite();

  if (drawTitleLine) {
    drawMetaMarqueeLine(META_Y_TITLE, drawTitle, titleScrollX, titleColor, titleWidthPx);
  }

  if (drawArtistLine) {
    drawMetaMarqueeLine(META_Y_ARTIST, drawArtist, artistScrollX, artistColor, artistWidthPx);
  }

  tft.endWrite();

  if (drawTitleLine) {
    titleLineDirty = false;
  }

  if (drawArtistLine) {
    artistLineDirty = false;
  }

  metaDirty = titleLineDirty || artistLineDirty;
}

// 频谱与电平绘制
void updateMeterRow(int y, int nowValue, int &prevValue) {
  if (nowValue == prevValue) {
    return;
  }

  if (nowValue > prevValue) {
    int w = nowValue - prevValue;
    int x0 = MARGIN_L + 1 + prevValue;
    const uint16_t *src = meterGradient + prevValue;

    tft.setAddrWindow(x0, y + 1, w, 4);

    for (int row = 0; row < 4; ++row) {
      tft.writePixels(reinterpret_cast<const lgfx::rgb565_t *>(src), w);
    }

    perfCountRect(w, 4);
  } else {
    int w = prevValue - nowValue;
    tft.fillRect(MARGIN_L + 1 + nowValue, y + 1, w, 4, COLOR_BG);
    perfCountRect(w, 4);
  }

  prevValue = nowValue;
}

void drawSpectrum() {
  tft.startWrite();

  for (int i = 0; i < BANDS; ++i) {
    int x = BAR_X0 + i * (BAR_W + BAR_GAP);
    int newSeg = constrain(static_cast<int>(barNow[i]), 0, MAX_SEG);
    int newPeakSeg = constrain(static_cast<int>(peakNow[i]), 0, MAX_SEG);
    int oldSeg = max(0, static_cast<int>(prevSeg[i]));
    int oldPeakSeg = max(0, static_cast<int>(prevPeakSeg[i]));

    if (prevSeg[i] < 0 || prevPeakSeg[i] < 0) {
      for (int s = 1; s <= MAX_SEG; ++s) {
        int y = BAR_BASE_Y - s * SEG_PITCH;
        tft.fillRect(x, y, BAR_W, SEG_H, spectrumCellColor(s, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }
    } else {
      int minSeg = min(newSeg, oldSeg);
      int maxSeg = max(newSeg, oldSeg);

      for (int s = minSeg + 1; s <= maxSeg; ++s) {
        int y = BAR_BASE_Y - s * SEG_PITCH;
        tft.fillRect(x, y, BAR_W, SEG_H, spectrumCellColor(s, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }

      if (oldPeakSeg > 0 && oldPeakSeg != newPeakSeg) {
        int yOldPeak = BAR_BASE_Y - oldPeakSeg * SEG_PITCH;
        tft.fillRect(x, yOldPeak, BAR_W, SEG_H, spectrumCellColor(oldPeakSeg, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }

      if (newPeakSeg > 0 && newPeakSeg != oldPeakSeg) {
        int yNewPeak = BAR_BASE_Y - newPeakSeg * SEG_PITCH;
        tft.fillRect(x, yNewPeak, BAR_W, SEG_H, spectrumCellColor(newPeakSeg, newSeg, newPeakSeg));
        perfCountRect(BAR_W, SEG_H);
      }
    }

    prevSeg[i] = newSeg;
    prevPeakSeg[i] = newPeakSeg;
  }

  int meterFillMax = METER_W - 2;
  float lNormRaw = constrain((20.0f * log10f(leftRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  float rNormRaw = constrain((20.0f * log10f(rightRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  leftMeterSmoothed = leftMeterSmoothed * 0.85f + lNormRaw * 0.15f;
  rightMeterSmoothed = rightMeterSmoothed * 0.85f + rNormRaw * 0.15f;
  int lNow = constrain(static_cast<int>(leftMeterSmoothed * meterFillMax), 0, meterFillMax);
  int rNow = constrain(static_cast<int>(rightMeterSmoothed * meterFillMax), 0, meterFillMax);

  updateMeterRow(L_METER_Y, lNow, leftMeterPrev);
  updateMeterRow(R_METER_Y, rNow, rightMeterPrev);

  tft.endWrite();
}

// 歌曲信息刷新
void updateMetaDisplay(uint32_t nowMs) {
  char titleBuf[META_TEXT_MAX_LEN];
  char artistBuf[META_TEXT_MAX_LEN];

  portENTER_CRITICAL(&metaMux);
  memcpy(titleBuf, titleText, META_TEXT_MAX_LEN);
  memcpy(artistBuf, artistText, META_TEXT_MAX_LEN);
  portEXIT_CRITICAL(&metaMux);

  const char *titleShown = titleBuf[0] ? titleBuf : "-";
  const char *artistShown = artistBuf[0] ? artistBuf : "-";

  bool paused = (playState == ESP_AVRC_PLAYBACK_PAUSED) || (audioState != ESP_A2D_AUDIO_STATE_STARTED);
  bool stateChanged = (paused != lastPaused);
  bool textChanged = strcmp(titleShown, drawTitle.c_str()) != 0 || strcmp(artistShown, drawArtist.c_str()) != 0;

  if (textChanged) {
    if (!metaPreheat.active ||
        strcmp(titleShown, metaPreheat.titleRaw) != 0 ||
        strcmp(artistShown, metaPreheat.artistRaw) != 0) {
      beginMetaPreheat(titleShown, artistShown);
    }
  } else if (metaPreheat.active) {
    metaPreheat.active = false;
  }

  processMetaPreheat(nowMs);

  if (stateChanged) {
    lastPaused = paused;
    titleSprite.ready = false;
    artistSprite.ready = false;
    titleLineDirty = true;
    artistLineDirty = true;
    metaDirty = true;
  }

  bool titleNeedsScroll = titleWidthPx > METER_W;
  bool artistNeedsScroll = artistWidthPx > METER_W;
  bool dualScroll = titleNeedsScroll && artistNeedsScroll;
  uint32_t scrollIntervalMs = dualScroll ? META_SCROLL_INTERVAL_DUAL_MS : META_SCROLL_INTERVAL_MS;

  bool titleScrollTick = false;
  bool artistScrollTick = false;

  if ((titleNeedsScroll || artistNeedsScroll) && (nowMs - lastScrollMs) >= scrollIntervalMs) {
    lastScrollMs = nowMs;

    if (titleNeedsScroll) {
      titleScrollX = (titleScrollX + 1) % (titleWidthPx + METER_W + TEXT_SCROLL_GAP + 1);
      titleScrollTick = true;
      titleLineDirty = true;
    }

    if (artistNeedsScroll) {
      artistScrollX = (artistScrollX + 1) % (artistWidthPx + METER_W + TEXT_SCROLL_GAP + 1);
      artistScrollTick = true;
      artistLineDirty = true;
    }
  }

  if (titleNeedsScroll && !titleSprite.ready) {
    titleLineDirty = true;
  }

  if (artistNeedsScroll && !artistSprite.ready) {
    artistLineDirty = true;
  }

  bool drawTitleLine = titleLineDirty;
  bool drawArtistLine = artistLineDirty;

  bool bothScrollingThisTick = titleScrollTick && artistScrollTick;
  bool onlyScrollDirty = bothScrollingThisTick && !stateChanged && !metaDirty;

  if (drawTitleLine && drawArtistLine && onlyScrollDirty) {
    if (dualScrollDrawTitleNext) {
      drawArtistLine = false;
    } else {
      drawTitleLine = false;
    }
    dualScrollDrawTitleNext = !dualScrollDrawTitleNext;
  }

  if (drawTitleLine || drawArtistLine) {
    uint16_t textColor = paused ? COLOR_TEXT_PAUSED : COLOR_TEXT;
    uint16_t artistColor = paused ? COLOR_DIM_PAUSED : COLOR_DIM;
    drawMetaMarquee(textColor, artistColor, drawTitleLine, drawArtistLine);
  }
}

// 性能叠加层
void drawFpsOverlay() {
  int16_t shownFps = static_cast<int16_t>(perfFps + 0.5f);
  if (shownFps == perfLastDrawnFps) {
    return;
  }

  perfLastDrawnFps = shownFps;

  char buf[12];
  snprintf(buf, sizeof(buf), "FPS:%4d", shownFps);

  tft.startWrite();
  tft.fillRect(PERF_FPS_X, PERF_OVERLAY_Y, PERF_FPS_W, PERF_OVERLAY_H, COLOR_BG);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_PERF_TEXT, COLOR_BG);
  tft.setCursor(PERF_FPS_X + 2, PERF_OVERLAY_Y + 2);
  tft.print(buf);
  tft.endWrite();

  perfCountRect(PERF_FPS_W, PERF_OVERLAY_H);
}

void drawRamOverlay() {
  char buf[20];
  snprintf(buf, sizeof(buf), " RAM:%3uk/%2u%%",
           static_cast<unsigned>(perfRamUsedKb),
           static_cast<unsigned>(perfRamUsedPercent));

  tft.startWrite();
  tft.fillRect(PERF_RAM_X, PERF_OVERLAY_Y, PERF_RAM_W, PERF_OVERLAY_H, COLOR_BG);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_PERF_TEXT, COLOR_BG);
  tft.setCursor(PERF_RAM_X, PERF_OVERLAY_Y + 2);
  tft.print(buf);
  tft.endWrite();

  perfCountRect(PERF_RAM_W, PERF_OVERLAY_H);
}

bool updateRamStatsIfNeeded(uint32_t nowMs) {
  if (perfRamLastSampleMs != 0 && (nowMs - perfRamLastSampleMs) < PERF_RAM_INTERVAL_MS) {
    return false;
  }

  uint32_t totalHeap = ESP.getHeapSize();
  uint32_t freeHeap = ESP.getFreeHeap();
  uint32_t usedHeap = totalHeap > freeHeap ? totalHeap - freeHeap : 0;

  perfRamUsedKb = usedHeap / 1024;
  perfRamUsedPercent = totalHeap > 0
                           ? static_cast<uint8_t>((usedHeap * 100UL) / totalHeap)
                           : 0;

  perfRamLastSampleMs = nowMs;
  perfRamDirty = true;
  return true;
}

void updatePerformanceOverlay(uint32_t frameCount, uint32_t nowMs) {
  perfFrameCount += frameCount;

  bool ramUpdated = updateRamStatsIfNeeded(nowMs);

  if (SHOW_PERF_OVERLAY && (ramUpdated || perfRamDirty)) {
    drawRamOverlay();
    perfRamDirty = false;
  }

  if (perfLastSampleMs == 0) {
    perfLastSampleMs = nowMs;
    perfSpiBytes = 0;
    return;
  }

  uint32_t elapsed = nowMs - perfLastSampleMs;
  uint32_t sampleIntervalMs = SHOW_PERF_OVERLAY ? PERF_OVERLAY_INTERVAL_MS : PERF_SERIAL_INTERVAL_MS;
  if (elapsed < sampleIntervalMs) {
    return;
  }

  float rawFps = static_cast<float>(perfFrameCount) * 1000.0f / static_cast<float>(elapsed);
  float rawSpiKbps = static_cast<float>(perfSpiBytes) / 1024.0f * 1000.0f / static_cast<float>(elapsed);

  if (perfFps <= 0.0f) {
    perfFps = rawFps;
  } else {
    perfFps += (rawFps - perfFps) * PERF_FPS_SMOOTHING;
  }

  if (perfSpiKbps <= 0.0f) {
    perfSpiKbps = rawSpiKbps;
  } else {
    perfSpiKbps += (rawSpiKbps - perfSpiKbps) * PERF_SPI_SMOOTHING;
  }

  perfFrameCount = 0;
  perfSpiBytes = 0;
  perfLastSampleMs = nowMs;

  if (SHOW_PERF_OVERLAY) {
    drawFpsOverlay();
    drawSpiOverlay();
  } else {
    Serial.printf("PERF FPS:%.1f RAM:%uk/%u%% LCD:%.1fKB/s\n",
                  perfFps,
                  static_cast<unsigned>(perfRamUsedKb),
                  static_cast<unsigned>(perfRamUsedPercent),
                  perfSpiKbps);
    perfRamDirty = false;
  }
}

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

// 初始化硬件、字体、绘图缓存和蓝牙音频
void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BTN, INPUT_PULLUP);

  prefs.begin("spectrum", false);
  savedA2dpVolume = prefs.getUChar("bt_vol", DEFAULT_A2DP_VOLUME);
  if (savedA2dpVolume < MIN_VALID_A2DP_VOLUME || savedA2dpVolume > MAX_VALID_A2DP_VOLUME) {
    savedA2dpVolume = DEFAULT_A2DP_VOLUME;
  }
  pendingSavedA2dpVolume = savedA2dpVolume;

  tft.init();
  tft.setRotation(1);
  tft.setBrightness(255);
  tft.fillScreen(COLOR_BG);
  tft.setTextDatum(lgfx::v1::textdatum_t::top_left);

  sdSpi.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);
  sdOk = SD.begin(SD_CS, sdSpi, 36000000);
  if (sdOk) {
    titleFontPresent = SD.exists(TITLE_FONT_BIN_PATH);
    if (titleFontPresent) {
      loadBitmapFont(titleFont, TITLE_FONT_BIN_PATH);
    }

    artistFontPresent = SD.exists(ARTIST_FONT_BIN_PATH);
    if (artistFontPresent) {
      loadBitmapFont(artistFont, ARTIST_FONT_BIN_PATH);
    }
  }
  Serial.printf("SD init: %s, title font: %s/%s, artist font: %s/%s, saved BT volume: %u\n",
                sdOk ? "OK" : "FAIL",
                titleFontPresent ? "present" : "missing",
                titleFont.ready ? "ready" : "fallback",
                artistFontPresent ? "present" : "missing",
                artistFont.ready ? "ready" : "fallback",
                savedA2dpVolume);

  applyTextFont();
  buildBandMap();
  buildHammingWindow();
  buildGradientCache();
  drawStaticUI();

  for (int i = 0; i < BANDS; ++i) {
    barNow[i] = 0.0f;
    peakNow[i] = 0.0f;
    prevSeg[i] = -1;
    prevPeakSeg[i] = -1;
  }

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

// 主循环：有新音频窗口才重绘频谱，其余任务按时间片处理
void loop() {
  bool spectrumActive = isSpectrumActive();

  if (!spectrumActive) {
    if (spectrumActiveLastLoop) {
      clearSpectrumState();
      spectrumActiveLastLoop = false;
    }
    runLowPriorityTasks(LOW_PRIORITY_TIME_SLICE_MS);
    delay(0);
    return;
  }

  spectrumActiveLastLoop = true;
  bool spectrumUpdated = computeSpectrum();

  if (spectrumUpdated) {
    drawSpectrum();
    ++schedulerPendingFrames;
  }

  runLowPriorityTasks(LOW_PRIORITY_TIME_SLICE_MS);

  delay(0);
}