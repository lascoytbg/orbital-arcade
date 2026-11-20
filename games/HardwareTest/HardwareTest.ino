/**
 * Orbital Arcade - Full Hardware Test
 * ESP32 WROOM-32 / NODEMCU-ESP32 DEVKIT1
 * + 241-LED WS2812 + GC9A01 + button + encoder
 * + buzzer + optional YM3812 + SD card (shared SPI)
 *
 * Pins (see pins.h):
 *   TFT CS=5 DC=2 RST=4
 *   SPI MOSI=23 SCK=18 MISO=19 (shared TFT + SD)
 *   SD CS=13
 *   WS2812=27  Button=32  Encoder=33/34/35  Buzzer=25
 *   OPL2: A0=14 LATCH=15 RESET=21 DATA=22 SHIFT=26
 *   (GPIO 16 not broken out on this board)
 *
 * ENCODER NOTE:
 *   GPIO 34 (DT) and GPIO 35 (SW) are input-only and have NO internal pull-up.
 *   Add external 10k pull-ups to 3.3V on both pins for reliable reading.
 *   GPIO 33 (CLK) can use internal pull-up.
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

#define LED_PIN          27
#define BUTTON_PIN       32
#define ENCODER_CLK      33
#define ENCODER_DT       34
#define ENCODER_SW       35
#define BUZZER_PIN       25

const byte NUM_RINGS = 9;
const int numLeds[NUM_RINGS] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int buttonCount = 0;
int encoderValue = 0;
int lastDisplayedEnc = -999;
int lastDisplayedBtn = -999;
int lastDisplayedPhase = -1;
int lastDisplayedRing = -1;

unsigned long lastFrame = 0;
int testPhase = 0;
int currentRing = 0;
unsigned long phaseStart = 0;

// Encoder state (interrupt-friendly)
volatile int encDelta = 0;
int lastClk = HIGH;
unsigned long lastEncChange = 0;

unsigned long lastBtnTime = 0;
unsigned long lastEncSwTime = 0;
bool lastBtnState = HIGH;
bool lastEncSwState = HIGH;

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

// Simple edge-based encoder: read on CLK falling edge
void IRAM_ATTR encoderISR() {
  int clk = digitalRead(ENCODER_CLK);
  int dt  = digitalRead(ENCODER_DT);
  if (clk == LOW && lastClk == HIGH) {
    encDelta += (dt == HIGH) ? 1 : -1;
  }
  lastClk = clk;
}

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

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENCODER_SW, INPUT);       // GPIO 35: no internal pull-up
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);       // GPIO 34: no internal pull-up
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);

  lastClk = digitalRead(ENCODER_CLK);
  attachInterrupt(digitalPinToInterrupt(ENCODER_CLK), encoderISR, CHANGE);

  playTone(880, 80);
  delay(120);
  playTone(1320, 80);

  // SD card
  sdOk = SD.begin(SD_CS);
  if (sdOk) sdFileCount = countSdFiles();

  // YM3812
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
  tft.setCursor(50, 15);
  tft.println("HW TEST");

  tft.setTextSize(1);
  tft.setTextColor(GC9A01A_WHITE);
  tft.setCursor(15, 50);  tft.print("Button:");
  tft.setCursor(15, 70);  tft.print("Encoder:");
  tft.setCursor(15, 90);  tft.print("Phase:");
  tft.setCursor(15, 110); tft.print("Rings:");

  tft.setCursor(15, 140);
  tft.setTextColor(sdOk ? GC9A01A_GREEN : GC9A01A_RED);
  tft.print(sdOk ? "SD OK" : "SD FAIL");
  if (sdOk) {
    tft.setTextColor(GC9A01A_WHITE);
    tft.print(" ");
    tft.print(sdFileCount);
    tft.print(" files");
  }

  tft.setCursor(15, 155);
  tft.setTextColor(opl2Present ? GC9A01A_GREEN : GC9A01A_DARKGREY);
  tft.print(opl2Present ? "YM3812 OK" : "YM3812 --");

  tft.setCursor(15, 175);
  tft.setTextColor(GC9A01A_DARKGREY);
  tft.print("Enc SW = reset");
  tft.setCursor(15, 190);
  tft.print("Play btn = count");
}

void updateDisplayValues() {
  if (buttonCount != lastDisplayedBtn) {
    tft.fillRect(80, 45, 80, 14, GC9A01A_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(GC9A01A_YELLOW);
    tft.setCursor(80, 50);
    tft.print(buttonCount);
    lastDisplayedBtn = buttonCount;
  }

  if (encoderValue != lastDisplayedEnc) {
    tft.fillRect(80, 65, 100, 14, GC9A01A_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(GC9A01A_GREEN);
    tft.setCursor(80, 70);
    tft.print(encoderValue);
    lastDisplayedEnc = encoderValue;
  }

  if (testPhase != lastDisplayedPhase) {
    tft.fillRect(60, 85, 120, 14, GC9A01A_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(GC9A01A_MAGENTA);
    tft.setCursor(60, 90);
    tft.print(testPhase == 0 ? "RING SWEEP" : "COMET");
    lastDisplayedPhase = testPhase;
  }

  if (currentRing != lastDisplayedRing) {
    tft.fillRect(60, 105, 140, 14, GC9A01A_BLACK);
    tft.setTextSize(1);
    tft.setCursor(60, 110);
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

  // Consume encoder delta with light debounce
  noInterrupts();
  int delta = encDelta;
  encDelta = 0;
  interrupts();
  if (delta != 0 && now - lastEncChange > 2) {
    encoderValue += delta;
    lastEncChange = now;
    playTone(700, 10);
  }

  bool btnState = digitalRead(BUTTON_PIN);
  if (btnState == LOW && lastBtnState == HIGH && (now - lastBtnTime > 50)) {
    buttonCount++;
    playTone(1000 + (buttonCount % 6) * 80, 30);
    lastBtnTime = now;
  }
  lastBtnState = btnState;

  bool encSw = digitalRead(ENCODER_SW);
  if (encSw == LOW && lastEncSwState == HIGH && (now - lastEncSwTime > 80)) {
    playTone(400, 40);
    buttonCount = 0;
    encoderValue = 0;
    testPhase = 0;
    currentRing = 0;
    phaseStart = now;
    lastEncSwTime = now;
  }
  lastEncSwState = encSw;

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
