/**
 * Sequence Echo - Standalone test
 * Watch a short sequence of rings light up, then reproduce it by pressing
 * when the scanner is on the correct ring.
 * Encoder selects which ring you are "answering" on.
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
const int MAX_SEQ = 6;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int sequence[MAX_SEQ];
int seqLen = 3;
int playerStep = 0;
int scannerRing = 0;
int scannerPos = 0;
unsigned long lastScan = 0;
int score = 0;
bool playing = false;
bool btn = false;
volatile int enc = 0, lastEnc = 0;
int selectedRing = 0;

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

void newSequence() {
  seqLen = min(3 + score / 3, MAX_SEQ);
  for (int i = 0; i < seqLen; i++) sequence[i] = random(6); // outer 6 rings
  playerStep = 0;
  playing = true;
}

void playSequence() {
  for (int i = 0; i < seqLen; i++) {
    int r = sequence[i];
    for (int j = 0; j < numLeds[r]; j++) leds[offset(r) + j] = CHSV(r * 40, 255, 180);
    FastLED.show();
    delay(350);
    FastLED.clear(); FastLED.show();
    delay(150);
  }
  playing = false;
  selectedRing = 0;
}

void setup() {
  tft.begin(); tft.fillScreen(0); tft.setTextColor(0x07FF); tft.setTextSize(2);
  tft.setCursor(30, 100); tft.print("SEQUENCE ECHO");
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP); pinMode(ENCODER_DT, INPUT_PULLUP);
  attachInterrupt(BUTTON_PIN, btnISR, FALLING);
  attachInterrupt(ENCODER_CLK, encISR, CHANGE);
  delay(800);
  newSequence();
  playSequence();
}

void loop() {
  if (playing) return;

  if (enc != lastEnc) {
    selectedRing = (selectedRing + (enc > lastEnc ? 1 : -1) + 6) % 6;
    lastEnc = enc;
  }

  // Highlight selected ring dimly
  FastLED.clear();
  for (int j = 0; j < numLeds[selectedRing]; j += 4)
    leds[offset(selectedRing) + j] = CRGB(20, 20, 40);
  FastLED.show();

  if (btn) {
    btn = false;
    if (selectedRing == sequence[playerStep]) {
      playerStep++;
      if (playerStep >= seqLen) {
        score++;
        tft.fillScreen(0); tft.setTextSize(3); tft.setTextColor(0x07E0);
        tft.setCursor(80, 110); tft.print(score); playTone(1200, 40);
        delay(600);
        newSequence();
        playSequence();
      }
    } else {
      tft.fillScreen(0); tft.setTextColor(0xF800); tft.setTextSize(2);
      tft.setCursor(70, 110); tft.print("WRONG"); playTone(200, 80);
      delay(800);
      score = max(0, score - 1);
      newSequence();
      playSequence();
    }
  }
  delay(15);
}
