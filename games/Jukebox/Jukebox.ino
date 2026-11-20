/**
 * Orbital Arcade — Jukebox
 * Loads VGM into RAM and plays it on the Cheerful YM3812.
 *
 * Button = next track. Encoder button = stop.
 *
 * NOTE: Encoder SW is on GPIO 35 (input-only, no internal pull-up).
 * Add a 10k external pull-up to 3.3V if the switch is unreliable.
 */

#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <SPI.h>
#include <SD.h>
#include "opl2_optional.h"

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4
#define SD_CS    13

#define LED_PIN      27
#define BUTTON_PIN   32
#define ENCODER_CLK  33
#define ENCODER_DT   34
#define ENCODER_SW   35
#define BUZZER_PIN   25

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

#define MAX_TRACKS 20
String tracks[MAX_TRACKS];
int trackCount = 0;
int currentTrack = -1;
bool playing = false;
int volume = 10;
bool displayDirty = true;
String statusMsg = "";

#define VGM_MAX 120000
uint8_t *vgmBuf = nullptr;
uint32_t vgmLen = 0;
uint32_t vgmPos = 0;
unsigned long nextCmdUs = 0;
bool vgmLoaded = false;

unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

float beatPhase = 0;
uint8_t activity = 40;

int ringOffset(int ring) {
  int off = 0;
  for (int i = 0; i < ring; i++) off += numLeds[i];
  return off;
}

void setRingPixel(int ring, int idx, CRGB color) {
  if (ring < 0 || ring >= NUM_RINGS) return;
  idx = (idx + numLeds[ring]) % numLeds[ring];
  leds[ringOffset(ring) + idx] = color;
}

void fillRing(int ring, CRGB color) {
  int off = ringOffset(ring);
  for (int i = 0; i < numLeds[ring]; i++) leds[off + i] = color;
}

void centerText(const char *str, int y, uint8_t size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(str, 0, 0, &x1, &y1, &w, &h);
  int x = (240 - w) / 2;
  if (x < 20) x = 20;
  tft.setCursor(x, y);
  tft.print(str);
}

int readEncoder() {
  int clk = digitalRead(ENCODER_CLK);
  int dt  = digitalRead(ENCODER_DT);
  int state = (clk << 1) | dt;
  int idx = (lastEncState << 2) | state;
  int delta = encTable[idx & 0x0F];
  lastEncState = state;
  return delta;
}

void scanTracks() {
  trackCount = 0;
  File root = SD.open("/");
  if (!root) return;
  while (true) {
    File entry = root.openNextFile();
    if (!entry) break;
    String name = entry.name();
    String lower = name;
    lower.toLowerCase();
    if (lower.endsWith(".vgm") || lower.endsWith(".dro") || lower.endsWith(".imf")) {
      if (trackCount < MAX_TRACKS)
        tracks[trackCount++] = name;
    }
    entry.close();
  }
  root.close();
}

void drawUI() {
  if (!displayDirty) return;
  displayDirty = false;

  tft.fillScreen(GC9A01A_BLACK);
  centerText("JUKEBOX", 30, 2, GC9A01A_CYAN);

  if (trackCount == 0) {
    centerText("No tracks", 100, 1, GC9A01A_RED);
    centerText("Put .VGM on SD", 120, 1, GC9A01A_WHITE);
    return;
  }

  String name = tracks[currentTrack >= 0 ? currentTrack : 0];
  if (name.length() > 18) name = name.substring(0, 16) + "..";
  centerText(name.c_str(), 65, 1, playing ? GC9A01A_GREEN : GC9A01A_YELLOW);

  char buf[32];
  snprintf(buf, sizeof(buf), "%d / %d", currentTrack + 1, trackCount);
  centerText(buf, 85, 1, GC9A01A_WHITE);

  centerText(playing ? "PLAYING" : "READY", 115, 2, playing ? GC9A01A_GREEN : GC9A01A_DARKGREY);

  if (statusMsg.length() > 0)
    centerText(statusMsg.c_str(), 145, 1, GC9A01A_ORANGE);

  // free heap for debug
  snprintf(buf, sizeof(buf), "heap %u", (unsigned)ESP.getFreeHeap());
  centerText(buf, 165, 1, GC9A01A_DARKGREY);

  centerText("Btn=next  Enc=stop", 185, 1, GC9A01A_DARKGREY);
}

bool loadVgm(const char *path) {
  if (vgmBuf) { free(vgmBuf); vgmBuf = nullptr; }
  vgmLen = 0;
  vgmLoaded = false;

  File f = SD.open(path);
  if (!f) {
    String withSlash = String("/") + path;
    f = SD.open(withSlash.c_str());
  }
  if (!f) { statusMsg = "open fail"; return false; }

  uint32_t sz = f.size();
  if (sz < 0x40 || sz > VGM_MAX) {
    f.close();
    statusMsg = sz > VGM_MAX ? "too big" : "too small";
    return false;
  }

  vgmBuf = (uint8_t*)malloc(sz);
  if (!vgmBuf) {
    f.close();
    statusMsg = "no mem";
    return false;
  }

  uint32_t got = f.read(vgmBuf, sz);
  f.close();
  if (got != sz) {
    free(vgmBuf); vgmBuf = nullptr;
    statusMsg = "read err";
    return false;
  }

  if (vgmBuf[0] != 'V' || vgmBuf[1] != 'g' || vgmBuf[2] != 'm' || vgmBuf[3] != ' ') {
    free(vgmBuf); vgmBuf = nullptr;
    statusMsg = "not VGM";
    return false;
  }

  uint32_t rel = vgmBuf[0x34] | (vgmBuf[0x35] << 8) | (vgmBuf[0x36] << 16) | (vgmBuf[0x37] << 24);
  uint32_t dataOff = (rel == 0) ? 0x40 : (0x34 + rel);
  if (dataOff >= sz) dataOff = 0x40;

  vgmLen = sz;
  vgmPos = dataOff;
  vgmLoaded = true;
  nextCmdUs = micros();
  statusMsg = "loaded";
  return true;
}

int readVgmByte() {
  if (!vgmLoaded || vgmPos >= vgmLen) return -1;
  return vgmBuf[vgmPos++];
}

void processVgm() {
  if (!vgmLoaded || !playing) return;
  unsigned long nowUs = micros();

  int budget = 32;
  while (budget-- > 0 && vgmPos < vgmLen) {
    if (nowUs < nextCmdUs) return;

    int cmd = readVgmByte();
    if (cmd < 0) {
      stopPlayback();
      statusMsg = "eof";
      displayDirty = true;
      return;
    }

    if (cmd == 0x5A) {
      int reg = readVgmByte();
      int val = readVgmByte();
      if (reg < 0 || val < 0) return;
      opl2Write((uint8_t)reg, (uint8_t)val);
      activity = min(255, activity + 30);
    } else if (cmd == 0x61) {
      int lo = readVgmByte();
      int hi = readVgmByte();
      if (lo < 0 || hi < 0) return;
      uint16_t samples = lo | (hi << 8);
      nextCmdUs = nowUs + (unsigned long)samples * 1000000UL / 44100UL;
      return;
    } else if (cmd == 0x62) {
      nextCmdUs = nowUs + 16667UL;
      return;
    } else if (cmd == 0x63) {
      nextCmdUs = nowUs + 20000UL;
      return;
    } else if (cmd == 0x66) {
      stopPlayback();
      statusMsg = "done";
      displayDirty = true;
      return;
    } else if (cmd >= 0x70 && cmd <= 0x7F) {
      nextCmdUs = nowUs + (unsigned long)(cmd - 0x70 + 1) * 1000000UL / 44100UL;
      return;
    } else if (cmd == 0x67) {
      for (int i = 0; i < 6; i++) readVgmByte();
      uint32_t size = 0;
      for (int i = 0; i < 4; i++) {
        int b = readVgmByte();
        if (b < 0) return;
        size |= ((uint32_t)b << (i * 8));
      }
      vgmPos += size;
    }
  }
}

void playCurrent() {
  if (trackCount == 0) return;
  if (currentTrack < 0) currentTrack = 0;

  // stop any previous without the tone-kill that can race
  playing = false;
  vgmLoaded = false;
  if (vgmBuf) { free(vgmBuf); vgmBuf = nullptr; }
  vgmLen = 0;

  String name = tracks[currentTrack];
  String lower = name;
  lower.toLowerCase();

  playing = true;
  activity = 120;
  statusMsg = "";

  if (lower.endsWith(".vgm")) {
    if (!loadVgm(name.c_str()))
      statusMsg = "load fail";
  } else {
    statusMsg = "not VGM";
  }

  displayDirty = true;
}

void stopPlayback() {
  playing = false;
  vgmLoaded = false;
  if (vgmBuf) { free(vgmBuf); vgmBuf = nullptr; }
  vgmLen = 0;
  if (opl2Present) {
    opl2Write(0xB0, 0x00);
    opl2Write(0xB1, 0x00);
    opl2Write(0xB2, 0x00);
  }
}

void updateVisualizer() {
  unsigned long now = millis();
  FastLED.clear();

  if (playing && vgmLoaded) {
    activity = activity * 0.94 + 6;
    beatPhase += 0.07;

    uint8_t bri = 40 + (activity / 2);
    for (int r = 0; r < 3; r++)
      fillRing(r, CHSV(160 + r * 12, 220, bri - r * 20));

    for (int r = 3; r < 6; r++) {
      int pos = (now / (30 + r * 3)) % numLeds[r];
      setRingPixel(r, pos, CHSV(80 + r * 15, 255, 200));
      setRingPixel(r, (pos + 1) % numLeds[r], CHSV(80 + r * 15, 200, 100));
    }

    for (int r = 6; r < NUM_RINGS; r++) {
      if (random(10) < 3)
        setRingPixel(r, random(numLeds[r]), CHSV(random(255), 200, 160));
    }
    leds[totalLeds - 1] = CHSV((now / 20) % 255, 255, 200);
  } else {
    int pos = (now / 50) % numLeds[0];
    setRingPixel(0, pos, CRGB::Blue);
    setRingPixel(0, (pos + 1) % numLeds[0], CRGB(0, 0, 50));
  }
  FastLED.show();
}

void setup() {
  Serial.begin(115200);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("JUKEBOX", 100, 2, GC9A01A_CYAN);

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  FastLED.clear();
  FastLED.show();

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  // GPIO 35 is input-only — no internal pull-up. External 10k to 3.3V recommended.
  pinMode(ENCODER_SW, INPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);

  lastEncState = (digitalRead(ENCODER_CLK) << 1) | digitalRead(ENCODER_DT);

  if (!SD.begin(SD_CS)) {
    centerText("SD failed", 140, 1, GC9A01A_RED);
    delay(2000);
  } else {
    scanTracks();
  }

  opl2Init();
  displayDirty = true;
  drawUI();
}

void loop() {
  unsigned long now = millis();

  int delta = readEncoder();
  if (delta != 0)
    volume = constrain(volume + delta, 0, 15);

  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > 500) {
    lastBtn = now;
    if (trackCount > 0) {
      currentTrack = (currentTrack + 1) % trackCount;
      playCurrent();
    }
  }

  // Encoder switch: longer debounce, ignore if it reads low too often
  static int encLowCount = 0;
  if (digitalRead(ENCODER_SW) == LOW) {
    encLowCount++;
    if (encLowCount > 8 && now - lastEncSw > 600) {
      lastEncSw = now;
      stopPlayback();
      statusMsg = "stopped";
      displayDirty = true;
    }
  } else {
    encLowCount = 0;
  }

  processVgm();
  updateVisualizer();
  drawUI();
  delay(5);
}
