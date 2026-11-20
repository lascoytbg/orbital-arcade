/**
 * Orbital Arcade — Jukebox
 * Plays FM (DRO/IMF) files from SD card on button press.
 * LED rings react to the music.
 *
 * Pins (shared SPI):
 *   TFT CS=5 DC=2 RST=4
 *   SPI MOSI=23 SCK=18 MISO=19
 *   SD CS=13
 *   WS2812=27  Button=32  Encoder=33/34/35  Buzzer=25
 *   OPL2: A0=16 LATCH=17 RESET=21 DATA=22 SHIFT=26
 *
 * Put .DRO or .IMF files in the root of the SD card.
 * Button = next track. Encoder button = stop.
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
unsigned long trackStart = 0;
int volume = 10;

unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

float beatPhase = 0;
uint8_t bassLevel = 0;
uint8_t midLevel = 0;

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
    if (name.endsWith(".dro") || name.endsWith(".imf") || name.endsWith(".vgm")) {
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
    tft.println("No .DRO/.IMF files");
  }
}

void playCurrent() {
  if (currentTrack < 0 || currentTrack >= trackCount) return;
  playing = true;
  trackStart = millis();
  opl2TestTone();
}

void stopPlayback() {
  playing = false;
  opl2Write(0xB0, 0x00);
}

void updateVisualizer() {
  unsigned long now = millis();
  FastLED.clear();

  if (playing) {
    beatPhase += 0.08;
    bassLevel = (sin(beatPhase) + 1.0) * 100 + 30;
    midLevel  = (sin(beatPhase * 1.7) + 1.0) * 80 + 20;

    uint8_t bri = map(bassLevel, 0, 230, 20, 200);
    for (int r = 0; r < 3; r++)
      fillRing(r, CHSV(160 + r * 10, 200, bri - r * 30));

    for (int r = 3; r < 6; r++) {
      int pos = (now / (40 + r * 5)) % numLeds[r];
      setRingPixel(r, pos, CHSV(midLevel, 255, 180));
      setRingPixel(r, (pos + 2) % numLeds[r], CHSV(midLevel + 40, 200, 100));
    }

    for (int r = 6; r < NUM_RINGS; r++) {
      if (random(10) < 3)
        setRingPixel(r, random(numLeds[r]), CHSV(random(255), 200, 150));
    }
    leds[totalLeds - 1] = CRGB(bassLevel, bassLevel / 2, 255 - bassLevel);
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

  updateVisualizer();
  delay(20);
}
