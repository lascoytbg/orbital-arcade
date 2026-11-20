/**
 * Radial Sync - Standalone test sketch
 * ESP32 + 241-LED matrix + round GC9A01 + button + encoder
 *
 * Goal: Press when multiple rings are simultaneously on their target LEDs.
 * Encoder can reverse one ring's direction.
 *
 * Pins (see pins.h):
 *   TFT CS=5 DC=2 RST=4  MOSI=23 SCK=18
 *   WS2812=27  Button=32  Encoder=33/34  Buzzer=25
 *   SD CS=13 MISO=19 (shared SPI)
 *   OPL2 A0=14 LATCH=15 RESET=21 DATA=22 SHIFT=26
 */

#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#define TFT_CS 5
#define TFT_DC 2
#define TFT_RST 4
#define LED_PIN 27
#define BUTTON_PIN 32
#define ENCODER_CLK 33
#define ENCODER_DT 34
#define SD_CS     13
#define SD_MISO   19
#define BUZZER_PIN 25
#define USE_BUZZER 1

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int ACTIVE_RINGS = 4;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int pos[ACTIVE_RINGS];
int dir[ACTIVE_RINGS];
int target[ACTIVE_RINGS];
unsigned long lastMove[ACTIVE_RINGS];
int score = 0;
bool btn = false;
volatile int enc = 0, lastEnc = 0;

void playTone(int freq, int ms) {
#if USE_BUZZER
  tone(BUZZER_PIN, freq, ms);
#endif
}

void IRAM_ATTR btnISR() { btn = true; }
void IRAM_ATTR encISR() {
  static int last = HIGH;
  int c = digitalRead(ENCODER_CLK);
  if (c != last && c == LOW)
    enc += (digitalRead(ENCODER_DT) != c) ? 1 : -1;
  last = c;
}

int offset(int r) {
  int o = 0;
  for (int i = 0; i < r; i++) o += numLeds[i];
  return o;
}

void setup() {
  tft.begin(); tft.fillScreen(0); tft.setTextSize(2); tft.setTextColor(0x07FF);
  tft.setCursor(40, 100); tft.print("RADIAL SYNC");

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT_PULLUP);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  attachInterrupt(BUTTON_PIN, btnISR, FALLING);
  attachInterrupt(ENCODER_CLK, encISR, CHANGE);

  for (int r = 0; r < ACTIVE_RINGS; r++) {
    pos[r] = random(numLeds[r]);
    dir[r] = random(2) ? 1 : -1;
    target[r] = numLeds[r] / 2;
  }
  delay(800);
  tft.fillScreen(0);
}

void loop() {
  unsigned long now = millis();
  int speed = 50 - min(score / 5, 30);

  for (int r = 0; r < ACTIVE_RINGS; r++) {
    if (now - lastMove[r] > speed + r * 6) {
      lastMove[r] = now;
      pos[r] = (pos[r] + dir[r] + numLeds[r]) % numLeds[r];
    }
    leds[offset(r) + pos[r]] = CHSV(160, 255, 220);
    leds[offset(r) + target[r]] = CRGB(40, 40, 40);
  }
  fadeToBlackBy(leds, totalLeds, 50);
  FastLED.show();

  if (enc != lastEnc) {
    dir[0] *= -1;
    lastEnc = enc;
  }

  if (btn) {
    btn = false;
    int aligned = 0;
    for (int r = 0; r < ACTIVE_RINGS; r++) {
      int d = abs(pos[r] - target[r]);
      if (d > numLeds[r]/2) d = numLeds[r] - d;
      if (d <= 1) aligned++;
    }
    if (aligned >= 3) {
      score++;
      tft.fillScreen(0); tft.setCursor(80, 110); tft.setTextSize(3);
      tft.setTextColor(0x07E0); tft.print(score); playTone(1200, 40);
    } else {
      score = max(0, score - 1);
      tft.fillScreen(0); tft.setCursor(90, 110); tft.setTextSize(2);
      tft.setTextColor(0xF800); tft.print("MISS"); playTone(200, 80);
    }
    delay(300);
    tft.fillScreen(0);
  }
  delay(10);
}
