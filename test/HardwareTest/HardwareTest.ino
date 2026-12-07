/**
 * Orbital Arcade - Full Hardware Test
 * Uses Button2 (Lennart Hennigs) and Rotary (KAthiR).
 *
 * Pins:
 *   TFT CS=5 DC=2 RST=4
 *   SPI MOSI=23 SCK=18 MISO=19 (shared TFT + SD)
 *   SD CS=13
 *   WS2812=27  Button=32  Encoder CLK=33 DT=34 SW=35  Buzzer=25
 *   OPL2: A0=14 LATCH=15 RESET=21 DATA=22 SHIFT=26
 *
 * GPIO 34 (CLK) and 35 (SW) are input-only — add external 10k pull-ups.
 */

#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <SPI.h>
#include <SD.h>
#include <Button2.h>
#include <Rotary.h>
#include "opl2_optional.h"

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4
#define SD_CS    13

#define LED_PIN          27
#define BUTTON_PIN       32
#define ENCODER_CLK      34
#define ENCODER_DT       33
#define ENCODER_SW       35
#define BUZZER_PIN       25

const byte NUM_RINGS = 9;
const int numLeds[NUM_RINGS] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

Button2 playBtn;
Button2 encBtn;
Rotary rotary;

int buttonCount = 0;
int encSwCount = 0;
int encoderValue = 0;
int lastDisplayedEnc = -999;
int lastDisplayedBtn = -999;
int lastDisplayedSw = -999;
int lastDisplayedPhase = -1;
int lastDisplayedRing = -1;

unsigned long lastFrame = 0;
int testPhase = 0;
int currentRing = 0;
unsigned long phaseStart = 0;

bool sdOk = false;
int sdFileCount = 0;

int ringOffset(int ring) {
  int off = 0;
  for (int i = 0; i < ring; i++) off += numLeds[i];
  return off;
}

void setRingPixel(int ring, int index, CRGB color) {
  if (ring < 0 || ring >= NUM_RINGS) return;
  index = (index + numLeds[ring]) % numLeds[ring];
  leds[ringOffset(ring) + index] = color;
}

void fillRing(int ring, CRGB color) {
  int off = ringOffset(ring);
  for (int i = 0; i < numLeds[ring]; i++) leds[off + i] = color;
}

void playTone(int freq, int ms) { tone(BUZZER_PIN, freq, ms); }

int countSdFiles() {
  int count = 0;
  File root = SD.open("/");
  if (!root) return 0;
  while (true) {
    File entry = root.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory()) count++;
    entry.close();
  }
  root.close();
  return count;
}

void onPlayClick(Button2& b) {
  buttonCount++;
  playTone(1000 + (buttonCount % 6) * 80, 30);
}

void onEncClick(Button2& b) {
  encSwCount++;
  playTone(400, 40);
}

void setup() {
  Serial.begin(115200);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  tft.setTextColor(GC9A01A_CYAN);
  tft.setTextSize(2);
  tft.setCursor(40, 90);
  tft.println("HARDWARE");
  tft.setCursor(70, 120);
  tft.println("TEST");

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  FastLED.clear();
  FastLED.show();

  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);
  pinMode(ENCODER_SW, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);

  playBtn.begin(BUTTON_PIN);
  playBtn.setClickHandler(onPlayClick);
  encBtn.begin(ENCODER_SW);
  encBtn.setClickHandler(onEncClick);
  rotary.begin(ENCODER_CLK, ENCODER_DT, 1);

  playTone(880, 80);
  delay(120);
  playTone(1320, 80);

  sdOk = SD.begin(SD_CS);
  if (sdOk) sdFileCount = countSdFiles();

  opl2Init();

  tft.setTextSize(1);
  tft.setCursor(20, 150);
  tft.setTextColor(sdOk ? GC9A01A_GREEN : GC9A01A_RED);
  tft.print(sdOk ? "SD: OK" : "SD: FAIL");
  if (sdOk) {
    tft.print(" (");
    tft.print(sdFileCount);
    tft.print(" files)");
  }
  tft.setCursor(20, 165);
  tft.setTextColor(opl2Present ? GC9A01A_GREEN : GC9A01A_DARKGREY);
  tft.print(opl2Present ? "YM3812: FOUND" : "YM3812: none");

  delay(1200);
  tft.fillScreen(GC9A01A_BLACK);
  drawStaticLabels();
  phaseStart = millis();
}

void drawStaticLabels() {
  tft.setTextSize(2);
  tft.setTextColor(GC9A01A_CYAN);
  {
    const char *title = "HW TEST";
    int16_t x1, y1; uint16_t w, h;
    tft.getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((240 - w) / 2, 20);
    tft.print(title);
  }

  tft.setTextSize(1);
  tft.setTextColor(GC9A01A_WHITE);
  tft.setCursor(40, 50);  tft.print("Button:");
  tft.setCursor(40, 70);  tft.print("Encoder:");
  tft.setCursor(40, 90);  tft.print("Enc SW:");
  tft.setCursor(40, 110); tft.print("Phase:");
  tft.setCursor(40, 130); tft.print("Rings:");

  tft.setCursor(40, 150);
  tft.setTextColor(sdOk ? GC9A01A_GREEN : GC9A01A_RED);
  tft.print(sdOk ? "SD OK" : "SD FAIL");
  if (sdOk) {
    tft.setTextColor(GC9A01A_WHITE);
    tft.print(" ");
    tft.print(sdFileCount);
    tft.print(" files");
  }
  tft.setCursor(40, 165);
  tft.setTextColor(opl2Present ? GC9A01A_GREEN : GC9A01A_DARKGREY);
  tft.print(opl2Present ? "YM3812 OK" : "YM3812 --");
}

void updateDisplayValues() {
  if (buttonCount != lastDisplayedBtn) {
    tft.fillRect(105, 48, 80, 14, GC9A01A_BLACK);
    tft.setCursor(105, 50);
    tft.setTextColor(GC9A01A_YELLOW);
    tft.print(buttonCount);
    lastDisplayedBtn = buttonCount;
  }
  if (encoderValue != lastDisplayedEnc) {
    tft.fillRect(105, 68, 80, 14, GC9A01A_BLACK);
    tft.setCursor(105, 70);
    tft.setTextColor(GC9A01A_YELLOW);
    tft.print(encoderValue);
    lastDisplayedEnc = encoderValue;
  }
  if (encSwCount != lastDisplayedSw) {
    tft.fillRect(105, 108, 80, 14, GC9A01A_BLACK);
    tft.setCursor(105, 110);
    tft.setTextColor(GC9A01A_YELLOW);
    tft.print(encSwCount);
    lastDisplayedSw = encSwCount;
  }
  if (testPhase != lastDisplayedPhase) {
    tft.fillRect(80, 108, 80, 14, GC9A01A_BLACK);
    tft.setCursor(80, 110);
    tft.setTextColor(GC9A01A_WHITE);
    tft.print(testPhase == 0 ? "rings" : "spin");
    lastDisplayedPhase = testPhase;
  }
  if (currentRing != lastDisplayedRing) {
    tft.fillRect(85, 128, 140, 14, GC9A01A_BLACK);
    tft.setCursor(85, 130);
    for (int r = 0; r < NUM_RINGS; r++) {
      tft.setTextColor(r == currentRing ? GC9A01A_YELLOW : GC9A01A_DARKGREY);
      tft.print(r);
      tft.print(" ");
    }
    lastDisplayedRing = currentRing;
  }
}

void loop() {
  unsigned long now = millis();

  playBtn.loop();
  encBtn.loop();

  rotary.loop();
  int pos = rotary.getPosition();
  if (pos != encoderValue) {
    playTone(pos > encoderValue ? 700 : 600, 10);
    encoderValue = pos;
  }

  if (now - lastFrame > 20) {
    lastFrame = now;
    FastLED.clear();
    if (testPhase == 0) {
      if (now - phaseStart > 400) {
        phaseStart = now;
        currentRing++;
        if (currentRing >= NUM_RINGS) {
          currentRing = 0;
          testPhase = 1;
          phaseStart = now;
        }
      }
      if (currentRing < NUM_RINGS)
        fillRing(currentRing, CHSV(currentRing * 28, 255, 180));
    } else {
      for (int r = 0; r < 4; r++) {
        int pos = (now / (30 + r * 5)) % numLeds[r];
        setRingPixel(r, pos, CHSV(160 + r * 20, 255, 220));
        setRingPixel(r, (pos + 1) % numLeds[r], CHSV(160 + r * 20, 200, 100));
      }
      uint8_t bri = (sin(now / 200.0) + 1.0) * 100;
      leds[totalLeds - 1] = CRGB(bri, bri, bri);
      if (now - phaseStart > 8000) {
        testPhase = 0;
        currentRing = 0;
        phaseStart = now;
      }
    }
    FastLED.show();
  }
  updateDisplayValues();
}
