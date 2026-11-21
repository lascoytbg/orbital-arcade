/**
 * Orbital — classic timing game (standalone)
 * ESP32 + 241-LED matrix + round GC9A01 + button + encoder
 * + optional YM3812 + buzzer
 *
 * Locked to the original 3 rings: 60 / 40 / 24 (outer → inner).
 * Press the button when the moving cursor is on the target LED.
 * Encoder reverses direction. Encoder button resets.
 *
 * Pins (see pins.h):
 *   TFT CS=5 DC=2 RST=4  MOSI=23 SCK=18
 *   WS2812=27  Button=32  Encoder=33/34/35  Buzzer=25
 *   OPL2 A0=14 LATCH=15 RESET=21 DATA=22 SHIFT=26
 *
 * NOTE: GPIO 34/35 are input-only. Add 10k pull-ups to 3.3V
 *       on encoder DT and SW for reliable reading.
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
#define ENCODER_CLK 33
#define ENCODER_DT  34
#define ENCODER_SW  35
#define BUZZER_PIN  25
#define USE_BUZZER  1

// Full matrix (outer → center)
const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;

// Classic Orbital uses only these three (indices into numLeds)
const int ORBITAL_RINGS[3] = {0, 2, 4}; // 60, 40, 24
const int ACTIVE = 3;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int pos[ACTIVE];
int dir[ACTIVE];
int target[ACTIVE];
unsigned long lastMove[ACTIVE];
int activeRing = 0;   // which of the 3 is currently playable
int score = 0;
int level = 1;
int lives = 3;
bool displayDirty = true;
String statusMsg = "";

unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

void playTone(int freq, int ms) {
#if USE_BUZZER
  tone(BUZZER_PIN, freq, ms);
#endif
}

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

void centerText(const char *str, int y, uint8_t size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(str, 0, 0, &x1, &y1, &w, &h);
  int x = (240 - w) / 2;
  if (x < 20) x = 20;
  tft.setCursor(x, y);
  tft.print(str);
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

void resetRound() {
  for (int i = 0; i < ACTIVE; i++) {
    int r = ORBITAL_RINGS[i];
    pos[i] = random(numLeds[r]);
    dir[i] = random(2) ? 1 : -1;
    target[i] = numLeds[r] / 2;
    lastMove[i] = millis();
  }
  activeRing = 0;
}

void drawUI() {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText("ORBITAL", 30, 2, GC9A01A_CYAN);

  char buf[32];
  snprintf(buf, sizeof(buf), "Score %d", score);
  centerText(buf, 70, 1, GC9A01A_WHITE);

  snprintf(buf, sizeof(buf), "Level %d   Lives %d", level, lives);
  centerText(buf, 90, 1, GC9A01A_YELLOW);

  snprintf(buf, sizeof(buf), "Ring %d/3", activeRing + 1);
  centerText(buf, 115, 2, GC9A01A_GREEN);

  if (statusMsg.length() > 0) {
    String s = statusMsg;
    if (s.length() > 18) s = s.substring(0, 16) + "..";
    centerText(s.c_str(), 150, 1, GC9A01A_ORANGE);
  }

  centerText("Btn=hit  Enc=dir", 185, 1, GC9A01A_DARKGREY);
}

void setup() {
  Serial.begin(115200);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("ORBITAL", 100, 2, GC9A01A_CYAN);

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  FastLED.clear();
  FastLED.show();

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENCODER_SW, INPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  lastEncState = (digitalRead(ENCODER_CLK) << 1) | digitalRead(ENCODER_DT);

  opl2Init();
  resetRound();
  displayDirty = true;
  drawUI();
}

void loop() {
  unsigned long now = millis();
  int baseSpeed = 55 - min(level * 4, 30);

  FastLED.clear();

  // Draw the three orbital rings
  for (int i = 0; i < ACTIVE; i++) {
    int r = ORBITAL_RINGS[i];
    int n = numLeds[r];

    // Move only the active ring (and slightly slower previous ones as trail)
    int speed = baseSpeed + i * 8;
    if (i == activeRing && now - lastMove[i] > speed) {
      lastMove[i] = now;
      pos[i] = (pos[i] + dir[i] + n) % n;
    }

    // Dim target
    setRingPixel(r, target[i], CRGB(30, 30, 30));
    // Cursor
    if (i == activeRing)
      setRingPixel(r, pos[i], CHSV(160, 255, 220));
    else
      setRingPixel(r, pos[i], CHSV(160, 120, 60));
  }

  // Center marker for lives
  for (int i = 0; i < lives; i++)
    leds[totalLeds - 1] = CRGB(0, 40 + i * 40, 0);

  FastLED.show();

  // Encoder reverses active direction
  int delta = readEncoder();
  if (delta != 0) {
    dir[activeRing] *= -1;
    playTone(600, 15);
  }

  // Button: hit test
  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > 250) {
    lastBtn = now;
    int r = ORBITAL_RINGS[activeRing];
    int n = numLeds[r];
    int d = abs(pos[activeRing] - target[activeRing]);
    if (d > n / 2) d = n - d;

    if (d <= 1) {
      score += 10 + level;
      playTone(1200, 40);
      statusMsg = "HIT";
      activeRing++;
      if (activeRing >= ACTIVE) {
        level++;
        activeRing = 0;
        statusMsg = "LEVEL UP";
        playTone(1600, 60);
        resetRound();
      }
    } else {
      lives--;
      playTone(200, 80);
      statusMsg = "MISS";
      if (lives <= 0) {
        statusMsg = "GAME OVER";
        score = 0;
        level = 1;
        lives = 3;
        resetRound();
      }
    }
    displayDirty = true;
  }

  // Encoder button resets
  if (digitalRead(ENCODER_SW) == LOW && now - lastEncSw > 600) {
    lastEncSw = now;
    score = 0;
    level = 1;
    lives = 3;
    statusMsg = "RESET";
    resetRound();
    displayDirty = true;
    playTone(400, 40);
  }

  drawUI();
  delay(8);
}
