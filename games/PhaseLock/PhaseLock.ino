/**
 * Phase Lock - Standalone test
 * Rings spin at different speeds. Press when relative phases match.
 * Encoder adjusts the speed of one ring.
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

const int numLeds[] = {60, 48, 40, 32, 24};
const int totalLeds = 60+48+40+32+24;
const int RINGS = 5;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

float phase[RINGS] = {0};
float speed[RINGS] = {0.8, 1.1, 0.6, 1.4, 0.9};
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
  int o = 0; for (int i = 0; i < r; i++) o += numLeds[i]; return o;
}

void setup() {
  tft.begin(); tft.fillScreen(0); tft.setTextColor(0xFFE0); tft.setTextSize(2);
  tft.setCursor(40, 100); tft.print("PHASE LOCK");
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP); pinMode(ENCODER_DT, INPUT_PULLUP);
  attachInterrupt(BUTTON_PIN, btnISR, FALLING);
  attachInterrupt(ENCODER_CLK, encISR, CHANGE);
  delay(600);
  tft.fillScreen(0);
}

void loop() {
  if (enc != lastEnc) {
    speed[0] += (enc > lastEnc) ? 0.05f : -0.05f;
    speed[0] = constrain(speed[0], 0.2f, 2.5f);
    lastEnc = enc;
  }

  FastLED.clear();
  for (int r = 0; r < RINGS; r++) {
    phase[r] += speed[r] * 0.03f;
    if (phase[r] > 1.0f) phase[r] -= 1.0f;
    int idx = (int)(phase[r] * numLeds[r]) % numLeds[r];
    leds[offset(r) + idx] = CHSV(r * 50, 255, 200);
    // mark 0-phase
    leds[offset(r) + 0] = CRGB(30, 30, 30);
  }
  FastLED.show();

  if (btn) {
    btn = false;
    // Check if all phases are close to each other
    float avg = 0;
    for (int r = 0; r < RINGS; r++) avg += phase[r];
    avg /= RINGS;
    bool locked = true;
    for (int r = 0; r < RINGS; r++) {
      float d = fabs(phase[r] - avg);
      if (d > 0.5f) d = 1.0f - d;
      if (d > 0.08f) locked = false;
    }
    if (locked) {
      score++;
      tft.fillScreen(0); tft.setTextSize(3); tft.setTextColor(0x07E0);
      tft.setCursor(80, 110); tft.print(score); playTone(1200, 40);
    } else {
      tft.fillScreen(0); tft.setTextColor(0xF800); tft.setTextSize(2);
      tft.setCursor(70, 110); tft.print("UNLOCKED"); playTone(250, 60);
    }
    delay(400);
    tft.fillScreen(0);
  }
  delay(15);
}
