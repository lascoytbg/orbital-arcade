/**
 * Gravity Well - Standalone test
 * A particle starts on the outer ring. Timed button presses pull it inward.
 * Mistimed presses push it back. Encoder can slightly adjust timing window feel.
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
const int RINGS = 9;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int currentRing = 0;
int pos = 0;
int score = 0;
unsigned long lastPulse = 0;
int windowMs = 280;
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
  tft.begin(); tft.fillScreen(0); tft.setTextColor(0x07FF); tft.setTextSize(2);
  tft.setCursor(30, 100); tft.print("GRAVITY WELL");
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(70);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP); pinMode(ENCODER_DT, INPUT_PULLUP);
  attachInterrupt(BUTTON_PIN, btnISR, FALLING);
  attachInterrupt(ENCODER_CLK, encISR, CHANGE);
  delay(600);
  tft.fillScreen(0);
  pos = random(numLeds[0]);
}

void loop() {
  unsigned long now = millis();
  if (enc != lastEnc) {
    windowMs += (enc > lastEnc) ? 10 : -10;
    windowMs = constrain(windowMs, 120, 500);
    lastEnc = enc;
  }

  // Orbit the particle
  static unsigned long lastMove = 0;
  if (now - lastMove > 40) {
    lastMove = now;
    pos = (pos + 1) % numLeds[currentRing];
  }

  FastLED.clear();
  // Draw all rings faintly
  for (int r = 0; r < RINGS; r++)
    for (int i = 0; i < numLeds[r]; i += 8)
      leds[offset(r) + i] = CRGB(8, 8, 12);
  // Particle
  leds[offset(currentRing) + pos] = CRGB::White;
  // Center target
  leds[totalLeds - 1] = (currentRing >= RINGS - 2) ? CRGB::Yellow : CRGB::Blue;
  FastLED.show();

  if (btn) {
    btn = false;
    unsigned long dt = now - lastPulse;
    lastPulse = now;
    // Good timing = within window of ideal cadence
    if (dt > 200 && dt < 200 + windowMs) {
      if (currentRing < RINGS - 1) {
        currentRing++;
        pos = pos * numLeds[currentRing] / numLeds[currentRing - 1];
      } else {
        // captured!
        score++;
        tft.fillScreen(0); tft.setTextSize(3); tft.setTextColor(0xFFE0);
        tft.setCursor(70, 110); tft.print("CAPTURE"); playTone(1500, 100);
        delay(700);
        currentRing = 0;
        tft.fillScreen(0);
      }
    } else {
      // bad timing – push out
      if (currentRing > 0) currentRing--;
      tft.fillScreen(0); tft.setTextColor(0xF800); tft.setTextSize(2);
      tft.setCursor(80, 110); tft.print("PUSH"); playTone(180, 50);
      delay(300);
      tft.fillScreen(0);
    }
  }
  delay(10);
}
