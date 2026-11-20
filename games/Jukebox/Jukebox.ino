/**
 * Orbital Arcade — Jukebox
 * Plays VGM files from SD on the Cheerful YM3812 board.
 * Rings react to the music.
 *
 * Button = next track. Encoder button = stop.
 * Put .VGM files in the root of the SD card.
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

// VGM player — stream from SD, process commands with proper 44100 Hz timing
File vgmFile;
uint32_t vgmPos = 0;
uint32_t vgmSize = 0;
unsigned long nextCmdUs = 0;
bool vgmOpen = false;
bool vgmValid = false;
uint32_t cmdCount = 0;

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

  centerText("Btn=next  Enc=stop", 180, 1, GC9A01A_DARKGREY);
}

bool openVgm(const char *path) {
  if (vgmOpen) { vgmFile.close(); vgmOpen = false; }

  // Try path as-is, then with leading slash
  vgmFile = SD.open(path);
  if (!vgmFile) {
    String withSlash = String("/") + path;
    vgmFile = SD.open(withSlash.c_str());
  }
  if (!vgmFile) {
    statusMsg = "open fail";
    return false;
  }

  vgmSize = vgmFile.size();
  if (vgmSize < 0x40) { vgmFile.close(); statusMsg = "too small"; return false; }

  char sig[4];
  if (vgmFile.read((uint8_t*)sig, 4) != 4) { vgmFile.close(); return false; }
  if (sig[0] != 'V' || sig[1] != 'g' || sig[2] != 'm' || sig[3] != ' ') {
    vgmFile.close();
    statusMsg = "not VGM";
    return false;
  }

  // Data offset at 0x34 (relative to 0x34)
  vgmFile.seek(0x34);
  uint32_t rel = 0;
  vgmFile.read((uint8_t*)&rel, 4);
  uint32_t dataOff = (rel == 0) ? 0x40 : (0x34 + rel);
  if (dataOff >= vgmSize) dataOff = 0x40;

  vgmFile.seek(dataOff);
  vgmPos = dataOff;
  vgmOpen = true;
  vgmValid = true;
  nextCmdUs = micros();
  cmdCount = 0;
  statusMsg = "VGM ok";
  return true;
}

// Read one byte from the VGM stream
int readVgmByte() {
  if (!vgmOpen || !vgmFile.available()) return -1;
  int b = vgmFile.read();
  if (b >= 0) vgmPos++;
  return b;
}

void processVgm() {
  if (!vgmOpen || !playing || !vgmValid) return;
  unsigned long nowUs = micros();

  // Catch up if we're behind
  int budget = 32;
  while (budget-- > 0 && vgmFile.available()) {
    if (nowUs < nextCmdUs) return;

    int cmd = readVgmByte();
    if (cmd < 0) { stopPlayback(); displayDirty = true; return; }

    if (cmd == 0x5A) {           // YM3812 write
      int reg = readVgmByte();
      int val = readVgmByte();
      if (reg < 0 || val < 0) return;
      opl2Write((uint8_t)reg, (uint8_t)val);
      activity = min(255, activity + 40);
      cmdCount++;
    } else if (cmd == 0x61) {    // wait N samples (44100 Hz)
      uint16_t samples = 0;
      int lo = readVgmByte();
      int hi = readVgmByte();
      if (lo < 0 || hi < 0) return;
      samples = lo | (hi << 8);
      // 44100 samples/sec → microseconds
      nextCmdUs = nowUs + (unsigned long)samples * 1000000UL / 44100UL;
      return;
    } else if (cmd == 0x62) {    // wait 735 samples (~1/60 s)
      nextCmdUs = nowUs + 16667UL;
      return;
    } else if (cmd == 0x63) {    // wait 882 samples (~1/50 s)
      nextCmdUs = nowUs + 20000UL;
      return;
    } else if (cmd == 0x66) {    // end of sound data
      stopPlayback();
      statusMsg = "done";
      displayDirty = true;
      return;
    } else if (cmd >= 0x70 && cmd <= 0x7F) {
      // wait (cmd-0x70+1) samples
      nextCmdUs = nowUs + (unsigned long)(cmd - 0x70 + 1) * 1000000UL / 44100UL;
      return;
    } else if (cmd == 0x67) {    // data block — skip
      for (int i = 0; i < 6; i++) readVgmByte();
      uint32_t size = 0;
      for (int i = 0; i < 4; i++) {
        int b = readVgmByte();
        if (b < 0) return;
        size |= ((uint32_t)b << (i * 8));
      }
      for (uint32_t i = 0; i < size && vgmFile.available(); i++)
        readVgmByte();
    }
    // ignore other commands (0x50 SN76489, 0x5E YM2612, etc.)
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
  vgmValid = false;
  statusMsg = "";

  if (lower.endsWith(".vgm")) {
    vgmValid = openVgm(name.c_str());
    if (!vgmValid) statusMsg = "VGM fail";
  } else {
    statusMsg = "not VGM";
  }

  if (opl2Present) opl2TestTone();
  displayDirty = true;
}

void stopPlayback() {
  playing = false;
  vgmValid = false;
  if (vgmOpen) {
    vgmFile.close();
    vgmOpen = false;
  }
  if (opl2Present) {
    opl2Write(0xB0, 0x00);
    opl2Write(0xB1, 0x00);
    opl2Write(0xB2, 0x00);
  }
}

void updateVisualizer() {
  unsigned long now = millis();
  FastLED.clear();

  if (playing) {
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
  pinMode(ENCODER_SW, INPUT_PULLUP);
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

  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > 350) {
    lastBtn = now;
    if (trackCount > 0) {
      currentTrack = (currentTrack + 1) % trackCount;
      playCurrent();
    }
  }

  if (digitalRead(ENCODER_SW) == LOW && now - lastEncSw > 350) {
    lastEncSw = now;
    stopPlayback();
    statusMsg = "stopped";
    displayDirty = true;
  }

  processVgm();
  updateVisualizer();
  drawUI();
  delay(5);
}
