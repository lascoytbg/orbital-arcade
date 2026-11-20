/**
 * Color Memory - Standalone test
 * Rings light with colors. Remember the pattern, then select the matching ring
 * with the encoder and confirm with the button.
 *
 * Pins (see pins.h):
 *   TFT CS=5 DC=2 RST=4  MOSI=23 SCK=18
 *   WS2812=27  Button=32  Encoder=33/34  Buzzer=25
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
#define BUZZER_PIN 25
#define USE_BUZZER 1

const int numLeds[] = {60, 48, 40, 32, 24, 16};
const int totalLeds = 60+48+40+32+24+16;
const int RINGS = 6;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

uint8_t pattern[RINGS];
int targetRing;
int selected = 0;
int score = 0;
bool showing = true;
unsigned long showUntil = 0;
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
  int o = 0; for (int i = 0; i < r; i++) o += numLeds[i]; return o;
}

void newRound() {
  targetRing = random(RINGS);
  for (int r = 0; r < RINGS; r++) pattern[r] = random(255);
  pattern[targetRing] = 0; // special color for target (red)
  showing = true;
  showUntil = millis() + 1200;
  selected = 0;
}

void setup() {
  tft.begin(); tft.fillScreen(0); tft.setTextColor(0xF81F); tft.setTextSize(2);
  tft.setCursor(30, 100); tft.print("COLOR MEMORY");
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(70);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP); pinMode(ENCODER_DT, INPUT_PULLUP);
  attachInterrupt(BUTTON_PIN, btnISR, FALLING);
  attachInterrupt(ENCODER_CLK, encISR, CHANGE);
  delay(600);
  newRound();
}

void loop() {
  if (showing) {
    FastLED.clear();
    for (int r = 0; r < RINGS; r++) {
      CRGB c = CHSV(pattern[r], 255, 180);
      for (int i = 0; i < numLeds[r]; i++) leds[offset(r) + i] = c;
    }
    FastLED.show();
    if (millis() > showUntil) {
      showing = false;
      FastLED.clear(); FastLED.show();
    }
    return;
  }

  if (enc != lastEnc) {
    selected = (selected + (enc > lastEnc ? 1 : -1) + RINGS) % RINGS;
    lastEnc = enc;
  }

  FastLED.clear();
  for (int i = 0; i < numLeds[selected]; i += 3)
    leds[offset(selected) + i] = CRGB(40, 40, 80);
  FastLED.show();

  if (btn) {
    btn = false;
    if (selected == targetRing) {
      score++;
      tft.fillScreen(0); tft.setTextSize(3); tft.setTextColor(0x07E0);
      tft.setCursor(80, 110); tft.print(score); playTone(1200, 40);
    } else {
      tft.fillScreen(0); tft.setTextColor(0xF800); tft.setTextSize(2);
      tft.setCursor(70, 110); tft.print("WRONG"); playTone(200, 80);
      score = max(0, score - 1);
    }
    delay(500);
    tft.fillScreen(0);
    newRound();
  }
  delay(15);
}
