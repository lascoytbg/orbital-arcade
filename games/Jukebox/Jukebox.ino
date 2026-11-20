/**
 * Orbital Arcade — Jukebox
 * Plays VGM (and DRO/IMF) files from SD card.
 * LED rings react to the music.
 *
 * Pins (shared SPI):
 *   TFT CS=5 DC=2 RST=4
 *   SPI MOSI=23 SCK=18 MISO=19
 *   SD CS=13
 *   WS2812=27  Button=32  Encoder=33/34/35  Buzzer=25
 *   OPL2: A0=16 LATCH=17 RESET=21 DATA=22 SHIFT=26
 *
 * Button = next track. Encoder button = stop.
 * Put .VGM / .DRO / .IMF files in the SD card root.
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

// VGM player state
File vgmFile;
uint32_t vgmDataOffset = 0;
unsigned long nextCmdTime = 0;
bool vgmOpen = false;

unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

float beatPhase = 0;
uint8_t bassLevel = 0;
uint8_t midLevel = 0;
uint8_t activity = 0;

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
    name.toLowerCase();
    if (name.endsWith(".vgm") || name.endsWith(".dro") || name.endsWith(".imf")) {
      if (trackCount < MAX_TRACKS)
        tracks[trackCount++] = entry.name();
    }
    entry.close();
  }
  root.close();
}

void showTrackList() {
  tft.fillScreen(GC9A01A_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(GC9A01A_CYAN);
  tft.setCursor(50, 10);
  tft.println("JUKEBOX");

  tft.setTextSize(1);
  for (int i = 0; i < trackCount && i < 8; i++) {
    tft.setCursor(15, 40 + i * 18);
    if (i == currentTrack && playing)
      tft.setTextColor(GC9A01A_GREEN);
    else if (i == currentTrack)
      tft.setTextColor(GC9A01A_YELLOW);
    else
      tft.setTextColor(GC9A01A_WHITE);
    tft.print(tracks[i]);
  }
  if (trackCount == 0) {
    tft.setTextColor(GC9A01A_RED);
    tft.setCursor(20, 100);
    tft.println("No .VGM/.DRO/.IMF");
  }
}

bool openVgm(const char *path) {
  if (vgmOpen) { vgmFile.close(); vgmOpen = false; }
  vgmFile = SD.open(path);
  if (!vgmFile) return false;

  // Check "Vgm " signature
  char sig[4];
  vgmFile.read((uint8_t*)sig, 4);
  if (sig[0] != 'V' || sig[1] != 'g' || sig[2] != 'm' || sig[3] != ' ') {
    vgmFile.close();
    return false;
  }

  // Data offset at 0x34 (relative to 0x34)
  vgmFile.seek(0x34);
  uint32_t rel = 0;
  vgmFile.read((uint8_t*)&rel, 4);
  vgmDataOffset = (rel == 0) ? 0x40 : (0x34 + rel);
  vgmFile.seek(vgmDataOffset);

  vgmOpen = true;
  nextCmdTime = millis();
  return true;
}

void processVgm() {
  if (!vgmOpen || !playing) return;
  unsigned long now = millis();
  if (now < nextCmdTime) return;

  // Process a few commands per frame
  for (int n = 0; n < 8 && vgmFile.available(); n++) {
    uint8_t cmd = vgmFile.read();
    if (cmd == 0x5A) {           // YM3812 write
      uint8_t reg = vgmFile.read();
      uint8_t val = vgmFile.read();
      opl2Write(reg, val);
      activity = min(255, activity + 40);
    } else if (cmd == 0x61) {    // wait N samples
      uint16_t samples = 0;
      vgmFile.read((uint8_t*)&samples, 2);
      nextCmdTime = now + (samples / 44);   // ~44100 Hz → ms
      return;
    } else if (cmd == 0x62) {    // wait 1/60 s
      nextCmdTime = now + 16;
      return;
    } else if (cmd == 0x63) {    // wait 1/50 s
      nextCmdTime = now + 20;
      return;
    } else if (cmd == 0x66) {    // end
      stopPlayback();
      return;
    } else if (cmd >= 0x70 && cmd <= 0x7F) {
      nextCmdTime = now + ((cmd - 0x70 + 1) / 44);
      return;
    } else if (cmd == 0x67) {    // data block — skip
      vgmFile.seek(vgmFile.position() + 6);
      uint32_t size = 0;
      vgmFile.read((uint8_t*)&size, 4);
      vgmFile.seek(vgmFile.position() + size);
    }
    // ignore other commands
  }
}

void playCurrent() {
  if (currentTrack < 0 || currentTrack >= trackCount) return;
  stopPlayback();
  String name = tracks[currentTrack];
  name.toLowerCase();
  if (name.endsWith(".vgm")) {
    if (openVgm(tracks[currentTrack].c_str())) {
      playing = true;
      activity = 80;
    }
  } else {
    // DRO/IMF not yet implemented — short confirm tone
    playing = true;
    opl2TestTone();
  }
}

void stopPlayback() {
  playing = false;
  if (vgmOpen) {
    vgmFile.close();
    vgmOpen = false;
  }
  opl2Write(0xB0, 0x00);
  opl2Write(0xB1, 0x00);
  opl2Write(0xB2, 0x00);
}

void updateVisualizer() {
  unsigned long now = millis();
  FastLED.clear();

  if (playing) {
    activity = activity * 0.92;
    beatPhase += 0.06 + activity * 0.001;
    bassLevel = (sin(beatPhase) + 1.0) * 80 + activity / 3;
    midLevel  = (sin(beatPhase * 1.5) + 1.0) * 60 + activity / 4;

    uint8_t bri = map(bassLevel, 0, 255, 15, 200);
    for (int r = 0; r < 3; r++)
      fillRing(r, CHSV(160 + r * 8, 200, bri - r * 25));

    for (int r = 3; r < 6; r++) {
      int pos = (now / (35 + r * 4)) % numLeds[r];
      setRingPixel(r, pos, CHSV(midLevel, 255, 160 + activity / 4));
      setRingPixel(r, (pos + 2) % numLeds[r], CHSV(midLevel + 30, 180, 80));
    }

    for (int r = 6; r < NUM_RINGS; r++) {
      if (random(12) < (2 + activity / 40))
        setRingPixel(r, random(numLeds[r]), CHSV(random(255), 200, 120 + activity / 3));
    }
    leds[totalLeds - 1] = CRGB(bassLevel, activity, 255 - bassLevel);
  } else {
    int pos = (now / 60) % numLeds[0];
    setRingPixel(0, pos, CRGB::Blue);
    setRingPixel(0, (pos + 1) % numLeds[0], CRGB(0, 0, 40));
  }
  FastLED.show();
}

void setup() {
  Serial.begin(115200);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  tft.setTextColor(GC9A01A_CYAN);
  tft.setTextSize(2);
  tft.setCursor(50, 100);
  tft.println("JUKEBOX");

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(50);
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
    tft.setTextSize(1);
    tft.setTextColor(GC9A01A_RED);
    tft.setCursor(30, 140);
    tft.println("SD init failed");
    delay(2000);
  } else {
    scanTracks();
  }

  opl2Init();
  showTrackList();
}

void loop() {
  unsigned long now = millis();

  int delta = readEncoder();
  if (delta != 0)
    volume = constrain(volume + delta, 0, 15);

  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > 300) {
    lastBtn = now;
    if (trackCount > 0) {
      currentTrack = (currentTrack + 1) % trackCount;
      playCurrent();
      showTrackList();
    }
  }

  if (digitalRead(ENCODER_SW) == LOW && now - lastEncSw > 300) {
    lastEncSw = now;
    stopPlayback();
    showTrackList();
  }

  processVgm();
  updateVisualizer();
  delay(5);
}
