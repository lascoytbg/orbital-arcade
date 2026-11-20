/**
 * Orbital Arcade — Jukebox
 * Streams VGM and IMF from SD.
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

enum FileType { FT_NONE, FT_VGM, FT_IMF };
FileType fileType = FT_NONE;

File vgmFile;
uint32_t vgmSize = 0;
uint32_t vgmPos = 0;
uint32_t dataOff = 0;
unsigned long nextCmdUs = 0;
bool vgmOpen = false;
uint32_t writeCount = 0;
uint32_t lastShownWrites = 0;

#define BUF_SIZE 256
uint8_t buf[BUF_SIZE];
int bufPos = 0;
int bufLen = 0;

const uint16_t IMF_HZ = 700;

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

void deselectTFT() {
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
}

// Silence all channels and clear key-on before a track
void opl2Silence() {
  if (!opl2Present) return;
  for (int i = 0; i < 9; i++)
    opl2Write(0xB0 + i, 0x00);
}

void scanTracks() {
  trackCount = 0;
  deselectTFT();
  File root = SD.open("/");
  if (!root) return;
  while (true) {
    File entry = root.openNextFile();
    if (!entry) break;
    String name = entry.name();
    String lower = name;
    lower.toLowerCase();
    if (lower.endsWith(".vgm") || lower.endsWith(".dro") || lower.endsWith(".imf")) {
      if (trackCount < MAX_TRACKS) {
        if (!name.startsWith("/")) name = "/" + name;
        tracks[trackCount++] = name;
      }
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
    centerText("Put .VGM/.IMF on SD", 120, 1, GC9A01A_WHITE);
    return;
  }

  String name = tracks[currentTrack >= 0 ? currentTrack : 0];
  if (name.length() > 18) name = name.substring(0, 16) + "..";
  centerText(name.c_str(), 65, 1, playing ? GC9A01A_GREEN : GC9A01A_YELLOW);

  char bufs[40];
  snprintf(bufs, sizeof(bufs), "%d / %d", currentTrack + 1, trackCount);
  centerText(bufs, 85, 1, GC9A01A_WHITE);

  centerText(playing ? "PLAYING" : "READY", 115, 2, playing ? GC9A01A_GREEN : GC9A01A_DARKGREY);

  if (statusMsg.length() > 0) {
    String s = statusMsg;
    if (s.length() > 20) s = s.substring(0, 18) + "..";
    centerText(s.c_str(), 145, 1, GC9A01A_ORANGE);
  }

  snprintf(bufs, sizeof(bufs), "writes %u", (unsigned)writeCount);
  centerText(bufs, 165, 1, GC9A01A_DARKGREY);
  lastShownWrites = writeCount;

  centerText("Btn=next  Enc=stop", 185, 1, GC9A01A_DARKGREY);
}

// Partial update of the write counter so we don't full-clear every frame
void updateWriteCounter() {
  if (writeCount == lastShownWrites) return;
  lastShownWrites = writeCount;
  tft.fillRect(40, 160, 160, 14, GC9A01A_BLACK);
  char bufs[24];
  snprintf(bufs, sizeof(bufs), "writes %u", (unsigned)writeCount);
  centerText(bufs, 165, 1, GC9A01A_DARKGREY);
}

File openPath(const char *path) {
  deselectTFT();
  String p = path;
  File f = SD.open(p.c_str());
  if (!f && p.startsWith("/")) f = SD.open(p.substring(1).c_str());
  if (!f && !p.startsWith("/")) f = SD.open(("/" + p).c_str());
  if (!f) {
    String up = p; up.toUpperCase();
    f = SD.open(up.c_str());
  }
  return f;
}

bool openVgm(const char *path) {
  if (vgmOpen) { vgmFile.close(); vgmOpen = false; }
  bufPos = 0; bufLen = 0;
  fileType = FT_NONE;
  writeCount = 0;

  vgmFile = openPath(path);
  if (!vgmFile) { statusMsg = String("open:") + path; return false; }

  vgmSize = vgmFile.size();
  if (vgmSize < 0x40) { vgmFile.close(); statusMsg = "too small"; return false; }

  char sig[4];
  if (vgmFile.read((uint8_t*)sig, 4) != 4) { vgmFile.close(); statusMsg = "read err"; return false; }
  if (sig[0] != 'V' || sig[1] != 'g' || sig[2] != 'm' || sig[3] != ' ') {
    vgmFile.close();
    statusMsg = "not VGM";
    return false;
  }

  vgmFile.seek(0x34);
  uint32_t rel = 0;
  vgmFile.read((uint8_t*)&rel, 4);
  dataOff = (rel == 0) ? 0x40 : (0x34 + rel);
  if (dataOff >= vgmSize) dataOff = 0x40;

  vgmFile.seek(dataOff);
  vgmPos = dataOff;
  vgmOpen = true;
  fileType = FT_VGM;
  nextCmdUs = micros();
  statusMsg = "VGM";
  opl2Silence();
  return true;
}

bool openImf(const char *path) {
  if (vgmOpen) { vgmFile.close(); vgmOpen = false; }
  bufPos = 0; bufLen = 0;
  fileType = FT_NONE;
  writeCount = 0;

  vgmFile = openPath(path);
  if (!vgmFile) { statusMsg = String("open:") + path; return false; }

  vgmSize = vgmFile.size();
  if (vgmSize < 4) { vgmFile.close(); statusMsg = "too small"; return false; }

  uint8_t hdr[2];
  vgmFile.read(hdr, 2);
  uint16_t lenWords = hdr[0] | (hdr[1] << 8);
  if (lenWords > 0 && (uint32_t)lenWords * 4 + 2 <= vgmSize + 4) {
    vgmPos = 2;
  } else {
    vgmFile.seek(0);
    vgmPos = 0;
  }

  vgmOpen = true;
  fileType = FT_IMF;
  nextCmdUs = micros();
  statusMsg = "IMF";
  opl2Silence();
  return true;
}

int readVgmByte() {
  if (!vgmOpen || vgmPos >= vgmSize) return -1;
  if (bufPos >= bufLen) {
    deselectTFT();
    int want = min((uint32_t)BUF_SIZE, vgmSize - vgmPos);
    bufLen = vgmFile.read(buf, want);
    bufPos = 0;
    if (bufLen <= 0) return -1;
  }
  vgmPos++;
  return buf[bufPos++];
}

void processVgm() {
  if (!vgmOpen || !playing || fileType != FT_VGM) return;
  unsigned long nowUs = micros();

  int budget = 48;
  while (budget-- > 0 && vgmPos < vgmSize) {
    if (nowUs < nextCmdUs) return;

    int cmd = readVgmByte();
    if (cmd < 0) { stopPlayback(); statusMsg = "eof"; displayDirty = true; return; }

    if (cmd == 0x5A) {
      int reg = readVgmByte();
      int val = readVgmByte();
      if (reg < 0 || val < 0) return;
      opl2Write((uint8_t)reg, (uint8_t)val);
      writeCount++;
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
      vgmFile.seek(vgmPos);
      bufPos = bufLen = 0;
    }
  }
}

void processImf() {
  if (!vgmOpen || !playing || fileType != FT_IMF) return;
  unsigned long nowUs = micros();

  int budget = 24;
  while (budget-- > 0 && vgmPos + 3 < vgmSize) {
    if (nowUs < nextCmdUs) return;

    int reg = readVgmByte();
    int val = readVgmByte();
    int dlo = readVgmByte();
    int dhi = readVgmByte();
    if (reg < 0 || val < 0 || dlo < 0 || dhi < 0) {
      stopPlayback();
      statusMsg = "eof";
      displayDirty = true;
      return;
    }

    if (reg < 0xFF) {
      opl2Write((uint8_t)reg, (uint8_t)val);
      writeCount++;
    }
    activity = min(255, activity + 20);

    uint16_t delay = dlo | (dhi << 8);
    if (delay > 0) {
      nextCmdUs = nowUs + (unsigned long)delay * 1000000UL / IMF_HZ;
      return;
    }
  }

  if (vgmPos + 3 >= vgmSize) {
    stopPlayback();
    statusMsg = "done";
    displayDirty = true;
  }
}

void playCurrent() {
  if (trackCount == 0) return;
  if (currentTrack < 0) currentTrack = 0;

  stopPlayback();
  String name = tracks[currentTrack];
  String lower = name;
  lower.toLowerCase();

  playing = true;
  activity = 120;
  statusMsg = "";
  writeCount = 0;

  if (lower.endsWith(".vgm"))
    openVgm(name.c_str());
  else if (lower.endsWith(".imf"))
    openImf(name.c_str());
  else
    statusMsg = "unsupported";

  displayDirty = true;
}

void stopPlayback() {
  playing = false;
  fileType = FT_NONE;
  if (vgmOpen) {
    vgmFile.close();
    vgmOpen = false;
  }
  bufPos = bufLen = 0;
  opl2Silence();
}

void updateVisualizer() {
  unsigned long now = millis();
  FastLED.clear();

  if (playing && vgmOpen) {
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
  pinMode(ENCODER_SW, INPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(TFT_CS, OUTPUT);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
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

  if (fileType == FT_VGM) processVgm();
  else if (fileType == FT_IMF) processImf();

  updateVisualizer();
  drawUI();
  updateWriteCounter();
  delay(5);
}
