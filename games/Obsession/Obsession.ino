/**
 * Obsession — timing game (standalone)
 * ESP32 + 241-LED matrix + round GC9A01 + button + encoder
 * + YM3812 sound effects
 *
 * Start on the outer ring. A comet spins; a random planet sits on the ring.
 * Press when the comet lands on the planet. The planet takes your color
 * (it is obsessed) and you move inward. Reach the center to finish.
 * Uses every ring except the single center LED.
 *
 * Scoring matches Orbital: hit = +10+level, miss = -1 life, 3 lives.
 * Comet color is random and changes every new game.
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

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;
const int PLAY_RINGS = 8; // all except the center LED

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int cometPos = 0;
int cometDir = 1;
int planetPos = 0;
int currentRing = 0;
int obsessed[PLAY_RINGS];
uint8_t cometHue = 160;
unsigned long lastMove = 0;

int score = 0;
int level = 1;
int lives = 3;
bool displayDirty = true;
String statusMsg = "";

unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

void playSfx(int kind) {
  if (opl2Present) {
    if (kind == 0) opl2SfxHit();
    else if (kind == 1) opl2SfxMiss();
    else if (kind == 2) opl2SfxLevel();
    else opl2SfxMenu();
    return;
  }
#if USE_BUZZER
  if (kind == 0) tone(BUZZER_PIN, 1200, 40);
  else if (kind == 1) tone(BUZZER_PIN, 200, 80);
  else if (kind == 2) tone(BUZZER_PIN, 1600, 60);
  else tone(BUZZER_PIN, 600, 15);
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

void newPlanet() {
  planetPos = random(numLeds[currentRing]);
}

void newGameColor() {
  cometHue = random(256);
}

void resetRound(bool freshColor) {
  currentRing = 0;
  cometPos = random(numLeds[0]);
  cometDir = random(2) ? 1 : -1;
  for (int i = 0; i < PLAY_RINGS; i++) obsessed[i] = -1;
  if (freshColor) newGameColor();
  newPlanet();
  lastMove = millis();
}

void fullReset() {
  score = 0;
  level = 1;
  lives = 3;
  statusMsg = "";
  resetRound(true);
  displayDirty = true;
}

void drawUI() {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText("OBSESSION", 25, 2, GC9A01A_CYAN);

  char buf[32];
  snprintf(buf, sizeof(buf), "Score %d", score);
  centerText(buf, 60, 1, GC9A01A_WHITE);

  snprintf(buf, sizeof(buf), "Level %d   Lives %d", level, lives);
  centerText(buf, 80, 1, GC9A01A_YELLOW);

  snprintf(buf, sizeof(buf), "Ring %d/8", currentRing + 1);
  centerText(buf, 105, 2, GC9A01A_GREEN);

  if (statusMsg.length() > 0) {
    String s = statusMsg;
    if (s.length() > 18) s = s.substring(0, 16) + "..";
    centerText(s.c_str(), 140, 1, GC9A01A_ORANGE);
  }

  centerText("Btn=hit  Enc=dir", 185, 1, GC9A01A_DARKGREY);
}

void setup() {
  Serial.begin(115200);
  randomSeed(analogRead(0) ^ millis());

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("OBSESSION", 100, 2, GC9A01A_CYAN);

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
  fullReset();
  drawUI();
}

void loop() {
  unsigned long now = millis();
  int speed = 50 - min(level * 3, 25) - currentRing;
  if (speed < 18) speed = 18;

  if (now - lastMove > (unsigned)speed) {
    lastMove = now;
    cometPos = (cometPos + cometDir + numLeds[currentRing]) % numLeds[currentRing];
  }

  FastLED.clear();

  // Obsessed planets stay on earlier rings in your color
  for (int r = 0; r < currentRing && r < PLAY_RINGS; r++) {
    if (obsessed[r] >= 0)
      setRingPixel(r, obsessed[r], CHSV(cometHue, 220, 140));
  }

  // Current planet (not yet obsessed)
  setRingPixel(currentRing, planetPos, CRGB(50, 50, 50));

  // Comet with a short trail
  setRingPixel(currentRing, cometPos, CHSV(cometHue, 255, 230));
  setRingPixel(currentRing, (cometPos - cometDir + numLeds[currentRing]) % numLeds[currentRing],
               CHSV(cometHue, 200, 80));

  // Lives on the unused center LED
  leds[totalLeds - 1] = CHSV(cometHue, 180, 40 + lives * 40);

  FastLED.show();

  int delta = readEncoder();
  if (delta != 0) {
    cometDir *= -1;
    playSfx(3);
  }

  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > 250) {
    lastBtn = now;
    int n = numLeds[currentRing];
    int d = abs(cometPos - planetPos);
    if (d > n / 2) d = n - d;

    if (d <= 1) {
      score += 10 + level;
      obsessed[currentRing] = planetPos;
      playSfx(0);
      statusMsg = "OBSESSED";
      currentRing++;
      if (currentRing >= PLAY_RINGS) {
        level++;
        statusMsg = "CENTER";
        playSfx(2);
        resetRound(true);
      } else {
        cometPos = random(numLeds[currentRing]);
        newPlanet();
      }
    } else {
      lives--;
      playSfx(1);
      statusMsg = "MISS";
      if (lives <= 0) {
        statusMsg = "GAME OVER";
        fullReset();
      }
    }
    displayDirty = true;
  }

  if (digitalRead(ENCODER_SW) == LOW && now - lastEncSw > 600) {
    lastEncSw = now;
    statusMsg = "RESET";
    fullReset();
    playSfx(3);
  }

  drawUI();
  delay(8);
}
