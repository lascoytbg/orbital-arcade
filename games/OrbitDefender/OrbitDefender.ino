/**
 * Orbit Defender - Standalone test
 * Threats drift inward from outer rings.
 * Encoder aims a cursor on the 24-LED ring. Button fires.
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

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int CURSOR_RING = 4; // 24 LEDs

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

struct Threat {
  int ring;
  int pos;
  unsigned long lastMove;
  bool active;
};
Threat threats[6];
int cursorPos = 0;
int score = 0;
int lives = 3;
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

void spawnThreat() {
  for (int i = 0; i < 6; i++) {
    if (!threats[i].active) {
      threats[i].ring = random(3); // outer 3
      threats[i].pos = random(numLeds[threats[i].ring]);
      threats[i].lastMove = millis();
      threats[i].active = true;
      return;
    }
  }
}

void setup() {
  tft.begin(); tft.fillScreen(0); tft.setTextColor(0xF800); tft.setTextSize(2);
  tft.setCursor(40, 100); tft.print("DEFENDER");
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(70);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP); pinMode(ENCODER_DT, INPUT_PULLUP);
  attachInterrupt(BUTTON_PIN, btnISR, FALLING);
  attachInterrupt(ENCODER_CLK, encISR, CHANGE);
  delay(600);
  tft.fillScreen(0);
}

void loop() {
  unsigned long now = millis();
  static unsigned long lastSpawn = 0;
  if (now - lastSpawn > 1800) { spawnThreat(); lastSpawn = now; }

  if (enc != lastEnc) {
    cursorPos = (cursorPos + (enc > lastEnc ? 1 : -1) + numLeds[CURSOR_RING]) % numLeds[CURSOR_RING];
    lastEnc = enc;
  }

  FastLED.clear();
  // Draw threats
  for (int i = 0; i < 6; i++) {
    if (!threats[i].active) continue;
    if (now - threats[i].lastMove > 400) {
      threats[i].lastMove = now;
      threats[i].ring++;
      if (threats[i].ring >= 7) { // reached center area
        threats[i].active = false;
        lives--;
        if (lives <= 0) { /* game over */ score = 0; lives = 3; }
      }
    }
    if (threats[i].active)
      leds[offset(threats[i].ring) + threats[i].pos % numLeds[threats[i].ring]] = CRGB::Red;
  }
  // Cursor
  leds[offset(CURSOR_RING) + cursorPos] = CRGB::Cyan;
  FastLED.show();

  if (btn) {
    btn = false;
    for (int i = 0; i < 6; i++) {
      if (threats[i].active && threats[i].ring == CURSOR_RING &&
          abs(threats[i].pos - cursorPos) <= 1) {
        threats[i].active = false;
        score++;
        tft.fillScreen(0); tft.setTextSize(2); tft.setTextColor(0x07E0);
        tft.setCursor(90, 110); tft.print(score); playTone(1200, 40);
        break;
      }
    }
    delay(80);
  }

  // Lives on center-ish
  for (int i = 0; i < lives; i++)
    leds[totalLeds - 1 - i] = CRGB::Green;
  FastLED.show();
  delay(12);
}
