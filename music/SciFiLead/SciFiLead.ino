/**
 * Sci-Fi Lead — generated OPL2 music
 * From the Interfacing YMF chat note data (strong lead).
 *
 * Pins: see pins.h / opl2_optional.h
 *   OPL2 A0=14 LATCH=15 RESET=21 DATA=22 SHIFT=26
 *   TFT CS=5 DC=2 RST=4  WS2812=27  Button=32
 *
 * Button = restart. Loops the sequence.
 */

#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include "opl2_optional.h"

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4
#define LED_PIN  27
#define BUTTON_PIN 32

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

// Note data from opl2_scifi_strong_lead.html (TEMPO 125 ms) — first 64 steps
const int8_t bass[] = {36,-1,-1,-1,41,-1,-1,-1,43,-1,-1,-1,36,-1,-1,-1,36,-1,-1,-1,41,-1,-1,-1,43,-1,-1,-1,39,-1,-1,-1,36,-1,-1,-1,41,-1,-1,-1,43,-1,-1,-1,36,-1,-1,-1,38,-1,-1,-1,41,-1,-1,-1,43,-1,-1,-1,36,-1,-1,-1};
const int8_t melody[] = {-1,-1,-1,79,-1,-1,-1,81,-1,-1,-1,79,-1,-1,-1,76,-1,-1,-1,74,-1,-1,-1,72,-1,-1,-1,74,-1,-1,-1,76,-1,-1,-1,79,-1,-1,-1,81,-1,-1,-1,84,-1,-1,-1,81,-1,-1,-1,79,-1,-1,-1,76,-1,-1,-1,74,-1,-1,-1,72};
const int8_t harmony[] = {-1,-1,-1,-1,-1,-1,-1,-1,67,-1,-1,-1,65,-1,-1,-1,64,-1,-1,-1,62,-1,-1,-1,60,-1,-1,-1,62,-1,-1,-1,64,-1,-1,-1,65,-1,-1,-1,67,-1,-1,-1,65,-1,-1,-1,64,-1,-1,-1,62,-1,-1,-1,60,-1,-1,-1,59,-1,-1,-1};
const int SEQ_LEN = 64;
const int TEMPO = 125;

int step = 0;
unsigned long lastStep = 0;
unsigned long lastBtn = 0;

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

void noteToOpl(int midi, uint8_t &block, uint16_t &fnum) {
  if (midi < 0) { block = 0; fnum = 0; return; }
  if (midi < 24) midi = 24;
  if (midi > 108) midi = 108;
  int octave = (midi / 12) - 1;
  if (octave < 0) octave = 0;
  if (octave > 7) octave = 7;
  int note = midi % 12;
  static const uint16_t ftab[12] = {363, 385, 408, 432, 458, 485, 514, 544, 577, 611, 647, 686};
  fnum = ftab[note];
  block = octave;
}

void playNote(uint8_t ch, int midi) {
  if (!opl2Present) return;
  uint8_t block; uint16_t fnum;
  noteToOpl(midi, block, fnum);
  if (midi < 0) { opl2Write(0xB0 + ch, 0x00); return; }
  opl2Write(0xA0 + ch, fnum & 0xFF);
  opl2Write(0xB0 + ch, ((block & 7) << 2) | ((fnum >> 8) & 3) | 0x20);
}

void setupVoice(uint8_t ch, uint8_t mul1, uint8_t mul2, uint8_t vol1, uint8_t vol2) {
  if (!opl2Present) return;
  opl2Write(0x20 + ch, 0x21 | (mul1 & 0x0F));
  opl2Write(0x23 + ch, 0x21 | (mul2 & 0x0F));
  opl2Write(0x40 + ch, vol1);
  opl2Write(0x43 + ch, vol2);
  opl2Write(0x60 + ch, 0xF0);
  opl2Write(0x63 + ch, 0xF0);
  opl2Write(0x80 + ch, 0x77);
  opl2Write(0x83 + ch, 0x77);
  opl2Write(0xC0 + ch, 0x00);
}

void centerText(const char *str, int y, uint8_t size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  int16_t x1, y1; uint16_t w, h;
  tft.getTextBounds(str, 0, 0, &x1, &y1, &w, &h);
  int x = (240 - w) / 2;
  if (x < 20) x = 20;
  tft.setCursor(x, y);
  tft.print(str);
}

void setup() {
  Serial.begin(115200);
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("SCI-FI", 80, 2, GC9A01A_MAGENTA);
  centerText("LEAD", 110, 2, GC9A01A_MAGENTA);

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(50);
  FastLED.clear();
  FastLED.show();

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  opl2Init();
  if (opl2Present) {
    opl2Write(0x01, 0x20);
    setupVoice(0, 1, 1, 0x10, 0x00);
    setupVoice(1, 1, 2, 0x08, 0x00); // brighter lead
    setupVoice(2, 1, 1, 0x20, 0x10);
  }

  delay(400);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("SCI-FI LEAD", 40, 1, GC9A01A_MAGENTA);
  centerText(opl2Present ? "OPL2 OK" : "no OPL2", 70, 1, opl2Present ? GC9A01A_GREEN : GC9A01A_RED);
  centerText("Btn = restart", 180, 1, GC9A01A_DARKGREY);
}

void loop() {
  unsigned long now = millis();

  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > 400) {
    lastBtn = now;
    step = 0;
  }

  if (now - lastStep >= TEMPO) {
    lastStep = now;
    int s = step % SEQ_LEN;
    playNote(0, bass[s]);
    playNote(1, melody[s]);
    playNote(2, harmony[s]);
    step++;

    FastLED.clear();
    if (bass[s] >= 0) setRingPixel(0, (bass[s] * 3) % 60, CRGB::Blue);
    if (melody[s] >= 0) setRingPixel(2, (melody[s] * 2) % 40, CRGB::Magenta);
    if (harmony[s] >= 0) setRingPixel(4, (harmony[s] * 2) % 24, CRGB::Purple);
    FastLED.show();
  }
}
