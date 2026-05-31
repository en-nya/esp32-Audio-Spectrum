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

constexpr int FFT_SIZE = 1024;
constexpr int BANDS = 32;
constexpr int SAMPLE_RATE = 44100;
constexpr float FFT_NORM = 1.0f / 32768.0f;
constexpr float WINDOW_GAIN = 0.54f;
constexpr float FFT_SCALE = 2.0f / (FFT_SIZE * WINDOW_GAIN);

static const float centers[BANDS] = {
    50.0f, 63.0f, 80.0f, 100.0f,
    125.0f, 160.0f, 200.0f, 250.0f,
    315.0f, 400.0f, 500.0f, 630.0f,
    800.0f, 1000.0f, 1250.0f, 1600.0f,
    2000.0f, 2500.0f, 3150.0f, 4000.0f,
    5000.0f, 6300.0f, 8000.0f, 10000.0f,
    11200.0f, 12500.0f, 14000.0f, 16000.0f,
    17000.0f, 18000.0f, 19000.0f, 20000.0f
};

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

constexpr int METER_W = DRAW_W;
constexpr int L_METER_Y = 156;
constexpr int R_METER_Y = 168;

constexpr int META_Y_TITLE = 198;
constexpr int META_Y_ARTIST = 218;
constexpr int META_H = 16;
constexpr char FONT_BIN_PATH[] = "/font/unifont-15.0.01_16px.bin";

constexpr size_t FONT_CACHE_SLOTS = 96;
constexpr size_t FONT_CACHE_MAX_BITMAP = 96;
constexpr int SPACE_ADVANCE = 6;
constexpr int TEXT_PAD_X = 2;
constexpr int TEXT_SCROLL_GAP = 24;
constexpr uint16_t TEXT_RENDER_W = 1536;
constexpr uint16_t TEXT_RENDER_H = 24;

constexpr float PEAK_DROP_PER_FRAME = 0.7f;
constexpr float ATTACK_PER_FRAME = 3.5f;
constexpr float RELEASE_PER_FRAME = 1.1f;

constexpr uint8_t DEFAULT_A2DP_VOLUME = 100;
constexpr uint8_t MIN_VALID_A2DP_VOLUME = 1;
constexpr uint8_t MAX_VALID_A2DP_VOLUME = 127;
constexpr uint32_t VOLUME_RESTORE_DELAY_MS = 1200;
constexpr uint32_t VOLUME_SAVE_DEBOUNCE_MS = 800;

constexpr uint16_t COLOR_BG = TFT_BLACK;
constexpr uint16_t COLOR_BAR = 0x07E0;
constexpr uint16_t COLOR_PEAK = TFT_RED;
constexpr uint16_t COLOR_GRID_DARK = 0x18C3;
constexpr uint16_t COLOR_GRID_LIGHT = 0x2945;
constexpr uint16_t COLOR_METER_FRAME = 0x2945;
constexpr uint16_t COLOR_TEXT = 0xBDF7;
constexpr uint16_t COLOR_DIM = 0x7BEF;

LGFX tft;
SPIClass sdSpi(VSPI);
BluetoothA2DPSink a2dp_sink;
ArduinoFFT<float> FFT;
Preferences prefs;

float vReal[FFT_SIZE];
float vImag[FFT_SIZE];

volatile int16_t sampleBuf[2][2][FFT_SIZE];
volatile int wrBufIdx = 0;
volatile int wrPos = 0;
volatile int readyBufIdx = -1;
volatile bool processingBusy = false;

float barNow[BANDS];
float peakNow[BANDS];
int16_t prevSeg[BANDS];
int16_t prevPeakSeg[BANDS];

int bandBinStart[BANDS];
int bandBinEnd[BANDS];

int leftMeterPrev = 0;
int rightMeterPrev = 0;
float leftMeterSmoothed = 0.0f;
float rightMeterSmoothed = 0.0f;
float leftRms = 0.0f;
float rightRms = 0.0f;
float levelOffsetDb = 0.0f;

volatile esp_avrc_playback_stat_t playState = ESP_AVRC_PLAYBACK_PLAYING;
volatile esp_a2d_audio_state_t audioState = ESP_A2D_AUDIO_STATE_STOPPED;
std::string titleText = "-";
std::string artistText = "-";
std::string drawTitle = "";
std::string drawArtist = "";

int16_t titleScrollX = 0;
int16_t artistScrollX = 0;
int16_t titleWidthPx = 6;
int16_t artistWidthPx = 6;
uint32_t lastScrollMs = 0;
bool lastPaused = false;
float lastDrawnLevelOffsetDb = 999.0f;
bool metaDirty = true;

uint32_t lastClickMs = 0;
uint32_t btnDebounceMs = 0;
bool pendingSingle = false;
bool btnStable = false;
bool sdOk = false;
bool extFontPresent = false;
bool bitmapFontReady = false;

bool a2dpConnected = false;
bool volumeRestorePending = false;
bool volumeSavePending = false;
uint8_t savedA2dpVolume = DEFAULT_A2DP_VOLUME;
uint8_t pendingSavedA2dpVolume = DEFAULT_A2DP_VOLUME;
uint32_t a2dpConnectedAtMs = 0;
uint32_t volumeChangedAtMs = 0;

uint16_t meterGradient[METER_W];

portMUX_TYPE audioMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE metaMux = portMUX_INITIALIZER_UNLOCKED;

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

struct CachedGlyph {
  bool valid;
  uint32_t codepoint;
  BitmapFontGlyph glyph;
  uint8_t bitmap[FONT_CACHE_MAX_BITMAP];
};

struct TextSpriteCache {
  std::string text;
  uint16_t color = COLOR_TEXT;
  int width = 0;
  int renderWidth = 0;
  int baseline = 10;
  bool ready = false;
  LGFX_Sprite sprite{&tft};
};

BitmapFontHeader fontHeader = {};
File fontIndexFile;
CachedGlyph glyphCache[FONT_CACHE_SLOTS] = {};
TextSpriteCache titleSprite;
TextSpriteCache artistSprite;
size_t nextCacheSlot = 0;
Print *a2dpNullOutput = nullptr;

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

int bitmapFontLineHeight() {
  return bitmapFontReady ? (fontHeader.ascent + fontHeader.descent) : META_H;
}

bool loadBitmapFont() {
  if (!sdOk) {
    return false;
  }

  fontIndexFile.close();
  fontIndexFile = SD.open(FONT_BIN_PATH, FILE_READ);
  if (!fontIndexFile) {
    return false;
  }

  if (!readExact(fontIndexFile, &fontHeader, sizeof(fontHeader))) {
    fontIndexFile.close();
    return false;
  }

  if (memcmp(fontHeader.magic, "BFN1", 4) != 0 || fontHeader.version != 1) {
    fontIndexFile.close();
    return false;
  }

  nextCacheSlot = 0;
  for (size_t i = 0; i < FONT_CACHE_SLOTS; ++i) {
    glyphCache[i].valid = false;
  }

  return true;
}

bool readGlyphRecord(uint32_t glyphIndex, BitmapFontGlyph &glyph) {
  if (!fontIndexFile || glyphIndex >= fontHeader.glyphCount) {
    return false;
  }
  uint32_t recordOffset = sizeof(BitmapFontHeader) + glyphIndex * sizeof(BitmapFontGlyph);
  if (!fontIndexFile.seek(recordOffset)) {
    return false;
  }
  return readExact(fontIndexFile, &glyph, sizeof(glyph));
}

bool findGlyphRecord(uint32_t cp, BitmapFontGlyph &glyph) {
  if (!bitmapFontReady) {
    return false;
  }

  uint32_t lo = 0;
  uint32_t hi = fontHeader.glyphCount;
  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    BitmapFontGlyph probe;
    if (!readGlyphRecord(mid, probe)) {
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

CachedGlyph *loadCachedGlyph(uint32_t cp) {
  if (!bitmapFontReady) {
    return nullptr;
  }

  for (size_t i = 0; i < FONT_CACHE_SLOTS; ++i) {
    if (glyphCache[i].valid && glyphCache[i].codepoint == cp) {
      return &glyphCache[i];
    }
  }

  BitmapFontGlyph glyph;
  if (!findGlyphRecord(cp, glyph)) {
    return nullptr;
  }

  if (glyph.bitmapSize > FONT_CACHE_MAX_BITMAP) {
    return nullptr;
  }

  if (!fontIndexFile.seek(fontHeader.dataOffset + glyph.bitmapOffset)) {
    return nullptr;
  }

  CachedGlyph &slot = glyphCache[nextCacheSlot];
  nextCacheSlot = (nextCacheSlot + 1) % FONT_CACHE_SLOTS;

  if (!readExact(fontIndexFile, slot.bitmap, glyph.bitmapSize)) {
    slot.valid = false;
    return nullptr;
  }

  slot.valid = true;
  slot.codepoint = cp;
  slot.glyph = glyph;
  return &slot;
}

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

void warmTextGlyphCache(const std::string &text) {
  if (!bitmapFontReady) {
    return;
  }

  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (cp == 0x20) {
      continue;
    }
    loadCachedGlyph(cp);
  }
}

int measureUtf8Text(const std::string &text) {
  if (!bitmapFontReady) {
    return tft.textWidth(text.c_str());
  }

  int width = 0;
  size_t pos = 0;
  while (pos < text.size()) {
    uint32_t cp = decodeUtf8Next(text, pos);
    if (cp == 0) {
      break;
    }
    if (cp == 0x20) {
      width += SPACE_ADVANCE;
      continue;
    }
    CachedGlyph *glyph = loadCachedGlyph(cp);
    width += glyph ? glyph->glyph.advance : tft.textWidth("?");
  }
  return width;
}

void drawUtf8TextTo(LovyanGFX *target, int x, int topY, const std::string &text, uint16_t color) {
  if (!bitmapFontReady) {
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
    if (cp == 0x20) {
      penX += SPACE_ADVANCE;
      continue;
    }
    CachedGlyph *glyph = loadCachedGlyph(cp);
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
      target->setTextColor(color, COLOR_BG);
      target->setCursor(penX, topY);
      target->print("?");
      penX += target->textWidth("?");
    }
  }
}

void drawUtf8Text(int x, int topY, const std::string &text, uint16_t color) {
  drawUtf8TextTo(&tft, x, topY, text, color);
}

void ensureTextSprite(TextSpriteCache &cache, const std::string &text, uint16_t color) {
  if (cache.ready && cache.text == text && cache.color == color) {
    return;
  }

  cache.ready = false;
  cache.text = text;
  cache.color = color;
  cache.width = max(1, measureUtf8Text(text));
  cache.baseline = textTopOffset();
  int spriteWidth = min<int>(TEXT_RENDER_W, max(METER_W + TEXT_PAD_X * 2, cache.width + TEXT_PAD_X * 2));
  cache.renderWidth = spriteWidth;
  int spriteHeight = max<int>(TEXT_RENDER_H, bitmapFontLineHeight() + 6);
  cache.sprite.deleteSprite();
  cache.sprite.setColorDepth(16);
  if (!cache.sprite.createSprite(spriteWidth, spriteHeight)) {
    return;
  }
  cache.sprite.fillSprite(COLOR_BG);
  drawUtf8TextTo(&cache.sprite, TEXT_PAD_X, cache.baseline + 1, text, color);
  cache.ready = true;
}

void invalidateTextSprites() {
  titleSprite.ready = false;
  artistSprite.ready = false;
}

void drawTextSprite(TextSpriteCache &cache, int x, int y) {
  if (cache.ready) {
    cache.sprite.pushSprite(x, y);
  }
}

void beginMetaClip(int topY, int height) {
  tft.setClipRect(MARGIN_L, topY, METER_W, height);
}

void endMetaClip() {
  tft.clearClipRect();
}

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
  }
}

void audioDataCallback(const uint8_t *data, uint32_t len) {
  const int16_t *samples = reinterpret_cast<const int16_t *>(data);
  const int frames = len / 4;

  portENTER_CRITICAL_ISR(&audioMux);
  for (int i = 0; i < frames; ++i) {
    if (wrPos >= FFT_SIZE) {
      if (!processingBusy) {
        readyBufIdx = wrBufIdx;
        wrBufIdx ^= 1;
        wrPos = 0;
      } else {
        continue;
      }
    }

    sampleBuf[wrBufIdx][0][wrPos] = samples[i * 2];
    sampleBuf[wrBufIdx][1][wrPos] = samples[i * 2 + 1];
    wrPos++;
  }
  portEXIT_CRITICAL_ISR(&audioMux);
}

bool claimReadyFrame(int &idx) {
  idx = -1;
  portENTER_CRITICAL(&audioMux);
  if (readyBufIdx >= 0 && !processingBusy) {
    idx = readyBufIdx;
    readyBufIdx = -1;
    processingBusy = true;
  }
  portEXIT_CRITICAL(&audioMux);
  return idx >= 0;
}

void releaseFrame() {
  portENTER_CRITICAL(&audioMux);
  processingBusy = false;
  if (wrPos >= FFT_SIZE) {
    readyBufIdx = wrBufIdx;
    wrBufIdx ^= 1;
    wrPos = 0;
  }
  portEXIT_CRITICAL(&audioMux);
}

float computeRmsFromBuf(volatile int16_t *s, float gain) {
  double acc = 0.0;
  for (int i = 0; i < FFT_SIZE; ++i) {
    float x = static_cast<float>(s[i]) * FFT_NORM * gain;
    acc += x * x;
  }
  return sqrtf(static_cast<float>(acc / FFT_SIZE));
}

void runFftFromBuf(volatile int16_t *in, float *outPowBands, float gain) {
  float mean = 0.0f;
  for (int i = 0; i < FFT_SIZE; ++i) {
    float v = static_cast<float>(in[i]) * FFT_NORM * gain;
    mean += v;
    vReal[i] = v;
    vImag[i] = 0.0f;
  }
  mean /= FFT_SIZE;

  for (int i = 0; i < FFT_SIZE; ++i) {
    vReal[i] -= mean;
  }

  FFT.windowing(vReal, FFT_SIZE, FFT_WIN_TYP_HAMMING, FFT_FORWARD);
  FFT.compute(vReal, vImag, FFT_SIZE, FFT_FORWARD);
  FFT.complexToMagnitude(vReal, vImag, FFT_SIZE);

  for (int i = 0; i < BANDS; ++i) {
    int b0 = bandBinStart[i];
    int b1 = bandBinEnd[i];
    float p = 0.0f;
    for (int k = b0; k <= b1; ++k) {
      float a = vReal[k] * FFT_SCALE;
      p += a * a;
    }
    outPowBands[i] = p;
  }
}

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

void avrcMetadataCallback(uint8_t attr_id, const uint8_t *text) {
  if (!text) {
    return;
  }

  std::string s(reinterpret_cast<const char *>(text));
  portENTER_CRITICAL(&metaMux);
  if (attr_id == ESP_AVRC_MD_ATTR_TITLE) {
    titleText = s;
  } else if (attr_id == ESP_AVRC_MD_ATTR_ARTIST) {
    artistText = s;
  }
  portEXIT_CRITICAL(&metaMux);
}

void applyTextFont() {
  tft.setTextSize(1.0f);
}

void drawStaticUI() {
  tft.fillScreen(COLOR_BG);
  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 1, DRAW_W, COLOR_GRID_LIGHT);
  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 2, DRAW_W, COLOR_GRID_DARK);
  tft.drawRect(MARGIN_L, L_METER_Y, METER_W, 6, COLOR_METER_FRAME);
  tft.drawRect(MARGIN_L, R_METER_Y, METER_W, 6, COLOR_METER_FRAME);
  tft.setTextColor(COLOR_TEXT, COLOR_BG);
  tft.setTextSize(1);
  tft.setCursor(MARGIN_L - 10, L_METER_Y + 1);
  tft.print("L");
  tft.setCursor(MARGIN_L - 10, R_METER_Y + 1);
  tft.print("R");
}

void handleBootButton() {
  bool raw = (digitalRead(BOOT_BTN) == LOW);
  uint32_t now = millis();

  if (raw != btnStable && (now - btnDebounceMs) > 25) {
    btnDebounceMs = now;
    btnStable = raw;
    if (btnStable) {
      if (pendingSingle && (now - lastClickMs) < 280) {
        levelOffsetDb -= 0.5f;
        pendingSingle = false;
      } else {
        pendingSingle = true;
        lastClickMs = now;
      }
    }
  }

  if (pendingSingle && (now - lastClickMs) >= 280) {
    levelOffsetDb += 0.5f;
    pendingSingle = false;
  }

  levelOffsetDb = constrain(levelOffsetDb, -12.0f, 12.0f);
}

void computeSpectrum() {
  int idx = -1;
  if (!claimReadyFrame(idx)) {
    return;
  }

  volatile int16_t *left = sampleBuf[idx][0];
  volatile int16_t *right = sampleBuf[idx][1];
  float levelGain = powf(10.0f, levelOffsetDb / 20.0f);

  leftRms = computeRmsFromBuf(left, levelGain);
  rightRms = computeRmsFromBuf(right, levelGain);

  float powL[BANDS];
  float powR[BANDS];
  runFftFromBuf(left, powL, levelGain);
  runFftFromBuf(right, powR, levelGain);

  for (int i = 0; i < BANDS; ++i) {
    int n = bandBinEnd[i] - bandBinStart[i] + 1;
    float pwr = 0.5f * (powL[i] + powR[i]);
    float rms = sqrtf(pwr / max(1, n));
    float db = 20.0f * log10f(rms + 1e-12f);

    if (centers[i] < 80.0f) db -= 6.0f;
    else if (centers[i] < 250.0f) db += 1.0f;
    else if (centers[i] > 8000.0f) db -= 3.5f;

    float norm = constrain((db + 63.0f) / 63.0f, 0.0f, 1.0f);
    float target = norm * MAX_SEG;
    float d = target - barNow[i];
    if (d > 0.0f) barNow[i] += min(d, ATTACK_PER_FRAME);
    else barNow[i] += max(d, -RELEASE_PER_FRAME);

    if (barNow[i] > peakNow[i]) peakNow[i] = barNow[i];
    else peakNow[i] = max(0.0f, peakNow[i] - PEAK_DROP_PER_FRAME);
    if (peakNow[i] < barNow[i] + 1.0f) peakNow[i] = min(static_cast<float>(MAX_SEG), barNow[i] + 1.0f);
  }

  releaseFrame();
}

void drawMetaMarqueeLine(int y, const std::string &text, int16_t scrollX, uint16_t color, int16_t widthPx) {
  int lineHeight = bitmapFontLineHeight();
  int topY = y - 10;
  int clearH = max(META_H, lineHeight + 2);

  beginMetaClip(topY - 1, clearH);
  tft.fillRect(MARGIN_L, topY - 1, METER_W, clearH, COLOR_BG);

  if (widthPx <= METER_W) {
    drawUtf8Text(MARGIN_L, topY, text, color);
    endMetaClip();
    return;
  }

  if (!bitmapFontReady) {
    int baseX = MARGIN_L - scrollX;
    drawUtf8Text(baseX, topY, text, color);
    drawUtf8Text(baseX + widthPx + TEXT_SCROLL_GAP, topY, text, color);
    endMetaClip();
    return;
  }

  TextSpriteCache &cache = (y == META_Y_TITLE) ? titleSprite : artistSprite;
  ensureTextSprite(cache, text, color);
  if (!cache.ready) {
    int baseX = MARGIN_L - scrollX;
    drawUtf8Text(baseX, topY, text, color);
    drawUtf8Text(baseX + widthPx + TEXT_SCROLL_GAP, topY, text, color);
    endMetaClip();
    return;
  }

  int baseX = MARGIN_L - scrollX - TEXT_PAD_X;
  int wrapSpan = widthPx + TEXT_SCROLL_GAP;
  drawTextSprite(cache, baseX, topY);
  drawTextSprite(cache, baseX + wrapSpan, topY);

  endMetaClip();
}

void updateMeterRow(int y, int nowValue, int &prevValue) {
  if (nowValue == prevValue) {
    return;
  }

  if (nowValue > prevValue) {
    for (int x = prevValue; x < nowValue; ++x) {
      tft.writeFastVLine(MARGIN_L + 1 + x, y + 1, 4, meterGradient[x]);
    }
  } else {
    tft.fillRect(MARGIN_L + 1 + nowValue, y + 1, prevValue - nowValue, 4, COLOR_BG);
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

    if (oldPeakSeg > 0 && oldPeakSeg != newPeakSeg) {
      int yOldPeak = BAR_BASE_Y - oldPeakSeg * SEG_PITCH;
      tft.fillRect(x, yOldPeak, BAR_W, SEG_H, COLOR_BG);
    }

    if (newSeg > oldSeg) {
      for (int s = oldSeg + 1; s <= newSeg; ++s) {
        int y = BAR_BASE_Y - s * SEG_PITCH;
        tft.fillRect(x, y, BAR_W, SEG_H, COLOR_BAR);
      }
    } else if (newSeg < oldSeg) {
      for (int s = newSeg + 1; s <= oldSeg; ++s) {
        int y = BAR_BASE_Y - s * SEG_PITCH;
        tft.fillRect(x, y, BAR_W, SEG_H, COLOR_BG);
      }
    }

    if (newPeakSeg > 0) {
      int yNewPeak = BAR_BASE_Y - newPeakSeg * SEG_PITCH;
      tft.fillRect(x, yNewPeak, BAR_W, SEG_H, COLOR_PEAK);
    }

    prevSeg[i] = newSeg;
    prevPeakSeg[i] = newPeakSeg;
  }

  int meterFillMax = METER_W - 2;
  float lNormRaw = constrain((20.0f * log10f(leftRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  float rNormRaw = constrain((20.0f * log10f(rightRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  leftMeterSmoothed = leftMeterSmoothed * 0.85f + lNormRaw * 0.15f;
  rightMeterSmoothed = rightMeterSmoothed * 0.85f + rNormRaw * 0.15f;
  int lNow = static_cast<int>(leftMeterSmoothed * meterFillMax);
  int rNow = static_cast<int>(rightMeterSmoothed * meterFillMax);

  updateMeterRow(L_METER_Y, lNow, leftMeterPrev);
  updateMeterRow(R_METER_Y, rNow, rightMeterPrev);

  tft.endWrite();

  static int16_t prevDbX = -1;
  char dbBuf[16];
  snprintf(dbBuf, sizeof(dbBuf), "%.1fdB", levelOffsetDb);
  int16_t dbX = MARGIN_L + DRAW_W / 2 - 26;
  if (levelOffsetDb != lastDrawnLevelOffsetDb || dbX != prevDbX) {
    prevDbX = dbX;
    lastDrawnLevelOffsetDb = levelOffsetDb;
    tft.fillRect(MARGIN_L, MARGIN_T - 12, DRAW_W, 12, COLOR_BG);
    tft.setTextColor(COLOR_TEXT, COLOR_BG);
    tft.setCursor(dbX, MARGIN_T - 11);
    tft.print(dbBuf);
  }

  std::string t;
  std::string a;
  portENTER_CRITICAL(&metaMux);
  t = titleText.empty() ? std::string("-") : titleText;
  a = artistText.empty() ? std::string("-") : artistText;
  portEXIT_CRITICAL(&metaMux);

  bool paused = (playState == ESP_AVRC_PLAYBACK_PAUSED) || (audioState != ESP_A2D_AUDIO_STATE_STARTED);
  bool stateChanged = (paused != lastPaused);
  bool textChanged = (t != drawTitle) || (a != drawArtist);

  uint32_t nowMs = millis();

  if (textChanged) {
    drawTitle = t;
    drawArtist = a;
    titleScrollX = 0;
    artistScrollX = 0;
    lastScrollMs = nowMs;
    applyTextFont();
    warmTextGlyphCache(drawTitle);
    warmTextGlyphCache(drawArtist);
    titleWidthPx = measureUtf8Text(drawTitle);
    artistWidthPx = measureUtf8Text(drawArtist);
    invalidateTextSprites();
    metaDirty = true;
  }

  if (stateChanged) {
    lastPaused = paused;
    titleSprite.ready = false;
    artistSprite.ready = false;
    metaDirty = true;
  }

  bool titleNeedsScroll = titleWidthPx > METER_W;
  bool artistNeedsScroll = artistWidthPx > METER_W;
  bool scrollTick = false;
  if ((titleNeedsScroll || artistNeedsScroll) && (nowMs - lastScrollMs) >= 50) {
    lastScrollMs = nowMs;
    if (titleNeedsScroll) titleScrollX = (titleScrollX + 1) % (titleWidthPx + TEXT_SCROLL_GAP);
    if (artistNeedsScroll) artistScrollX = (artistScrollX + 1) % (artistWidthPx + TEXT_SCROLL_GAP);
    scrollTick = true;
  }

  if (metaDirty || scrollTick || (titleNeedsScroll && !titleSprite.ready) || (artistNeedsScroll && !artistSprite.ready)) {
    uint16_t textColor = paused ? tft.color565(150, 150, 150) : COLOR_TEXT;
    uint16_t artistColor = paused ? tft.color565(105, 105, 105) : COLOR_DIM;
    drawMetaMarqueeLine(META_Y_TITLE, drawTitle, titleScrollX, textColor, titleWidthPx);
    drawMetaMarqueeLine(META_Y_ARTIST, drawArtist, artistScrollX, artistColor, artistWidthPx);
    metaDirty = false;
  }
}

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
  sdOk = SD.begin(SD_CS, sdSpi);
  if (sdOk) {
    extFontPresent = SD.exists(FONT_BIN_PATH);
    if (extFontPresent) {
      bitmapFontReady = loadBitmapFont();
    }
  }
  Serial.printf("SD init: %s, bitmap font bin: %s, bitmap font: %s, saved BT volume: %u\n",
                sdOk ? "OK" : "FAIL",
                extFontPresent ? "present" : "missing",
                bitmapFontReady ? "ready" : "fallback",
                savedA2dpVolume);

  applyTextFont();
  buildBandMap();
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

  a2dp_sink.set_output(Serial);
  a2dp_sink.set_stream_reader(audioDataCallback, false);
  a2dp_sink.start("ESP32-Spectrum");
}

void loop() {
  handleBootButton();
  restoreA2dpVolumeIfNeeded();
  saveA2dpVolumeIfNeeded();
  computeSpectrum();
  drawSpectrum();
  delay(8);
}