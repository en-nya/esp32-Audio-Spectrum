#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <BluetoothA2DPSink.h>
#include <arduinoFFT.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <math.h>
#include <string>

constexpr int LCD_MOSI = 13;
constexpr int LCD_MISO = -1;
constexpr int LCD_SCLK = 14;
constexpr int LCD_CS = 15;
constexpr int LCD_DC = 2;
constexpr int LCD_RST = 12;
constexpr int LCD_BL = 21;
constexpr int BOOT_BTN = 0;

constexpr int SCREEN_WIDTH = 320;
constexpr int SCREEN_HEIGHT = 240;

constexpr int MARGIN_L = 16;
constexpr int MARGIN_R = 16;
constexpr int MARGIN_T = 16;
constexpr int MARGIN_B = 5;

constexpr int FFT_SIZE = 2048;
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
constexpr int META_Y_ARTIST = 214;

constexpr float PEAK_DROP_PER_FRAME = 0.7f;
constexpr float ATTACK_PER_FRAME = 3.5f;
constexpr float RELEASE_PER_FRAME = 1.1f;

constexpr uint16_t COLOR_BG = ST77XX_BLACK;
constexpr uint16_t COLOR_BAR = 0x07E0;
constexpr uint16_t COLOR_PEAK = ST77XX_RED;
constexpr uint16_t COLOR_GRID_DARK = 0x18C3;
constexpr uint16_t COLOR_GRID_LIGHT = 0x2945;
constexpr uint16_t COLOR_METER_FRAME = 0x2945;
constexpr uint16_t COLOR_TEXT = 0xBDF7;
constexpr uint16_t COLOR_DIM = 0x7BEF;

SPIClass lcdSpi(HSPI);
Adafruit_ST7789 tft(&lcdSpi, LCD_CS, LCD_DC, LCD_RST);
U8G2_FOR_ADAFRUIT_GFX u8g2Fonts;
BluetoothA2DPSink a2dp_sink;
ArduinoFFT<float> FFT;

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

volatile bool avrcConnected = false;
volatile esp_avrc_playback_stat_t playState = ESP_AVRC_PLAYBACK_PLAYING;
volatile esp_a2d_audio_state_t audioState = ESP_A2D_AUDIO_STATE_STOPPED;
std::string titleText = "-";
std::string artistText = "-";
std::string drawTitle = "";
std::string drawArtist = "";
bool lastPaused = false;
int16_t titleScrollX = 0;
int16_t artistScrollX = 0;
uint32_t lastScrollMs = 0;

uint32_t lastClickMs = 0;
uint32_t btnDebounceMs = 0;
bool pendingSingle = false;
bool btnStable = false;

portMUX_TYPE audioMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE metaMux = portMUX_INITIALIZER_UNLOCKED;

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

void avrcConnectionCallback(bool connected) {
  avrcConnected = connected;
}

void a2dpAudioStateCallback(esp_a2d_audio_state_t state, void *) {
  audioState = state;
}

void avrcPlaystatusCallback(esp_avrc_playback_stat_t playback) {
  playState = playback;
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

void drawStaticUI() {
  tft.fillScreen(COLOR_BG);
  tft.fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BG);
  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 1, DRAW_W, COLOR_GRID_LIGHT);
  tft.drawFastHLine(MARGIN_L, BAR_BASE_Y + 2, DRAW_W, COLOR_GRID_DARK);

  tft.drawRect(MARGIN_L, L_METER_Y, METER_W, 6, COLOR_METER_FRAME);
  tft.drawRect(MARGIN_L, R_METER_Y, METER_W, 6, COLOR_METER_FRAME);

  tft.setTextSize(1);
  tft.setTextColor(COLOR_TEXT);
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

    if (centers[i] < 80.0f) {
      db -= 6.0f;
    } else if (centers[i] < 250.0f) {
      db += 1.0f;
    } else if (centers[i] > 8000.0f) {
      db -= 3.5f;
    }


    float norm = constrain((db + 63.0f) / 63.0f, 0.0f, 1.0f);
    float target = norm * MAX_SEG;

    float d = target - barNow[i];
    if (d > 0.0f) {
      barNow[i] += min(d, ATTACK_PER_FRAME);
    } else {
      barNow[i] += max(d, -RELEASE_PER_FRAME);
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

  releaseFrame();
}

void drawMetaMarquee(int y, std::string &cache, int16_t &scrollX, const std::string &now, uint16_t color, bool forceReset) {
  std::string text = now.empty() ? std::string("-") : now;
  if (forceReset || cache != text) {
    cache = text;
    scrollX = 0;
  }

  tft.fillRect(MARGIN_L, y - 13, DRAW_W, 16, COLOR_BG);
  u8g2Fonts.setForegroundColor(color);

  int16_t width = u8g2Fonts.getUTF8Width(text.c_str());
  if (width <= DRAW_W) {
    u8g2Fonts.setCursor(MARGIN_L, y);
    u8g2Fonts.print(text.c_str());
    return;
  }

  int baseX = MARGIN_L - scrollX;
  u8g2Fonts.setCursor(baseX, y);
  u8g2Fonts.print(text.c_str());
  u8g2Fonts.setCursor(baseX + width + 24, y);
  u8g2Fonts.print(text.c_str());
}

void drawSpectrum() {
  tft.startWrite();

  for (int i = 0; i < BANDS; ++i) {
    int x = BAR_X0 + i * (BAR_W + BAR_GAP);
    int newSeg = constrain(static_cast<int>(barNow[i]), 0, MAX_SEG);
    int newPeakSeg = constrain(static_cast<int>(peakNow[i]), 0, MAX_SEG);

    int oldSeg = max(0, static_cast<int>(prevSeg[i]));
    int oldPeakSeg = max(0, static_cast<int>(prevPeakSeg[i]));

    if (oldPeakSeg > 0) {
      int yOldPeak = BAR_BASE_Y - oldPeakSeg * SEG_PITCH;
      tft.writeFillRect(x, yOldPeak, BAR_W, SEG_H, COLOR_BG);
    }

    int maxSeg = max(newSeg, oldSeg);
    for (int s = 1; s <= maxSeg; ++s) {
      int y = BAR_BASE_Y - s * SEG_PITCH;
      bool on = (s <= newSeg);
      if (on) {
        float t = static_cast<float>(s) / MAX_SEG;
        tft.writeFillRect(x, y, BAR_W, SEG_H, COLOR_BAR);
      } else {
        tft.writeFillRect(x, y, BAR_W, SEG_H, COLOR_BG);
      }
    }

    if (newPeakSeg > 0) {
      int yNewPeak = BAR_BASE_Y - newPeakSeg * SEG_PITCH;
      tft.writeFillRect(x, yNewPeak, BAR_W, SEG_H, COLOR_PEAK);
    }

    prevSeg[i] = newSeg;
    prevPeakSeg[i] = newPeakSeg;
  }

  int meterFillMax = METER_W - 2;
  float lNormRaw = constrain((20.0f * log10f(leftRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  float rNormRaw = constrain((20.0f * log10f(rightRms + 1e-7f) + 60.0f) / 45.0f, 0.0f, 1.0f);
  leftMeterSmoothed = leftMeterSmoothed * 0.80f + lNormRaw * 0.20f;
  rightMeterSmoothed = rightMeterSmoothed * 0.80f + rNormRaw * 0.20f;

  int lNow = static_cast<int>(leftMeterSmoothed * meterFillMax);
  int rNow = static_cast<int>(rightMeterSmoothed * meterFillMax);

  if (lNow != leftMeterPrev) {
    for (int x = 0; x < meterFillMax; ++x) {
      uint16_t c = (x < lNow) ? gradColor(static_cast<float>(x) / meterFillMax) : COLOR_BG;
      tft.writeFastVLine(MARGIN_L + 1 + x, L_METER_Y + 1, 4, c);
    }
    leftMeterPrev = lNow;
  }

  if (rNow != rightMeterPrev) {
    for (int x = 0; x < meterFillMax; ++x) {
      uint16_t c = (x < rNow) ? gradColor(static_cast<float>(x) / meterFillMax) : COLOR_BG;
      tft.writeFastVLine(MARGIN_L + 1 + x, R_METER_Y + 1, 4, c);
    }
    rightMeterPrev = rNow;
  }

  tft.endWrite();

  tft.fillRect(MARGIN_L, MARGIN_T - 12, DRAW_W, 12, COLOR_BG);
  tft.setTextColor(COLOR_TEXT);
  tft.setTextSize(1);
  tft.setCursor(MARGIN_L + DRAW_W / 2 - 26, MARGIN_T - 11);
  tft.print(levelOffsetDb, 1);
  tft.print("dB");

  std::string t;
  std::string a;
  portENTER_CRITICAL(&metaMux);
  t = titleText;
  a = artistText;
  portEXIT_CRITICAL(&metaMux);

  bool paused = (playState == ESP_AVRC_PLAYBACK_PAUSED) || (audioState != ESP_A2D_AUDIO_STATE_STARTED);
  bool stateChanged = (paused != lastPaused);
  lastPaused = paused;

  uint32_t nowMs = millis();
  if (nowMs - lastScrollMs >= 60) {
    lastScrollMs = nowMs;
    int16_t titleW = u8g2Fonts.getUTF8Width((t.empty() ? std::string("-") : t).c_str());
    int16_t artistW = u8g2Fonts.getUTF8Width((a.empty() ? std::string("-") : a).c_str());
    if (titleW > DRAW_W) {
      titleScrollX = (titleScrollX + 1) % (titleW + 24);
    }
    if (artistW > DRAW_W) {
      artistScrollX = (artistScrollX + 1) % (artistW + 24);
    }
  }

  uint16_t textColor = paused ? tft.color565(150, 150, 150) : COLOR_TEXT;
  uint16_t artistColor = paused ? tft.color565(105, 105, 105) : COLOR_DIM;

  drawMetaMarquee(META_Y_TITLE, drawTitle, titleScrollX, t, textColor, stateChanged);
  drawMetaMarquee(META_Y_ARTIST, drawArtist, artistScrollX, a, artistColor, stateChanged);
}

void setup() {
  Serial.begin(115200);

  pinMode(LCD_BL, OUTPUT);
  analogWrite(LCD_BL, 255);
  pinMode(BOOT_BTN, INPUT_PULLUP);

  lcdSpi.begin(LCD_SCLK, LCD_MISO, LCD_MOSI, LCD_CS);
  tft.init(240, 320);
  tft.setRotation(3);
  tft.invertDisplay(false);
  tft.setSPISpeed(80000000);
  tft.fillScreen(COLOR_BG);
  tft.fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BG);

  u8g2Fonts.begin(tft);
  u8g2Fonts.setFontMode(1);
  u8g2Fonts.setFontDirection(0);
  u8g2Fonts.setForegroundColor(COLOR_TEXT);
  u8g2Fonts.setFont(u8g2_font_unifont_t_chinese3);

  buildBandMap();
  drawStaticUI();

  for (int i = 0; i < BANDS; ++i) {
    barNow[i] = 0.0f;
    peakNow[i] = 0.0f;
    prevSeg[i] = -1;
    prevPeakSeg[i] = -1;
  }

  a2dp_sink.set_avrc_metadata_attribute_mask(
      ESP_AVRC_MD_ATTR_TITLE |
      ESP_AVRC_MD_ATTR_ARTIST);
  a2dp_sink.set_avrc_connection_state_callback(avrcConnectionCallback);
  a2dp_sink.set_avrc_metadata_callback(avrcMetadataCallback);
  a2dp_sink.set_avrc_rn_playstatus_callback(avrcPlaystatusCallback);
  a2dp_sink.set_on_audio_state_changed(a2dpAudioStateCallback, nullptr);

  i2s_pin_config_t pinCfg = {
      .bck_io_num = I2S_PIN_NO_CHANGE,
      .ws_io_num = I2S_PIN_NO_CHANGE,
      .data_out_num = GPIO_NUM_26,
      .data_in_num = I2S_PIN_NO_CHANGE};

  a2dp_sink.set_pin_config(pinCfg);
  a2dp_sink.set_stream_reader(audioDataCallback, false);
  a2dp_sink.start("ESP32-Spectrum");
}

void loop() {
  handleBootButton();
  computeSpectrum();
  drawSpectrum();
  delay(6);
}
