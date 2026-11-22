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
int encAccum = 0;
unsigned long lastEncTick = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

// Non-blocking SFX: key on now, key off from loop
unsigned long sfxOffAt = 0;
bool sfxOn = false;

void sfxKeyOff() {
  if (!opl2Present) return;
  opl2Write(0xB0, 0x00);
  sfxOn = false;
}

void playSfx(int kind) {
  if (sfxOn) sfxKeyOff();
  if (opl2Present) {
    uint16_t fnum = 0x140;
    uint8_t block = 4;
    uint8_t vol = 0x18;
    int ms = 40;
    if (kind == 0) { fnum = 0x1A0; block = 5; vol = 0x10; ms = 50; }      // hit
    else if (kind == 1) { fnum = 0x080; block = 2; vol = 0x10; ms = 70; } // miss
    else if (kind == 2) { fnum = 0x200; block = 5; vol = 0x08; ms = 80; } // level
    opl2Write(0x20, 0x21);
    opl2Write(0x23, 0x21);
    opl2Write(0x40, vol);
    opl2Write(0x43, vol / 2);
    opl2Write(0x60, 0xF0);
    opl2Write(0x63, 0xF0);
    opl2Write(0x80, 0x77);
    opl2Write(0x83, 0x77);
    opl2Write(0xA0, fnum & 0xFF);
    opl2Write(0xB0, ((block & 7) << 2) | 0x20 | ((fnum >> 8) & 3));
    sfxOn = true;
    sfxOffAt = millis() + ms;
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
  if (numLeds[ring] <= 0) return;
  index = (index % numLeds[ring] + numLeds[ring]) % numLeds[ring];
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

// Only reverse on a clear turn. GPIO 34 floats, so single glitches are ignored.
void handleEncoder(unsigned long now) {
  int delta = readEncoder();
  if (delta != 0) {
    if (now - lastEncTick > 200) encAccum = 0;
    encAccum += delta;
    lastEncTick = now;
  }
  if (abs(encAccum) >= 3) {
    cometDir *= -1;
    encAccum = 0;
  }
}

void newPlanet() {
  int n = numLeds[currentRing];
  planetPos = random(n);
  if (planetPos == cometPos) planetPos = (planetPos + n / 3) % n;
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
  encAccum = 0;
}

void fullReset() {
  score = 0;
  level = 1;
  lives = 3;
  statusMsg = "";
  resetRound(true);
  displayDirty = true;
}

void advanceRing() {
  currentRing++;
  if (currentRing >= PLAY_RINGS) {
    level++;
    statusMsg = "CENTER";
    playSfx(2);
    resetRound(true);
    return;
  }
  int n = numLeds[currentRing];
  cometPos = random(n);
  newPlanet();
  lastMove = millis();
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
  randomSeed(esp_random());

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

  if (sfxOn && now >= sfxOffAt) sfxKeyOff();

  int n = numLeds[currentRing];
  int speed = 48 - min(level * 2, 16);
  if (speed < 22) speed = 22;

  // Catch up if a previous frame was slow, but never skip a whole ring
  int steps = 0;
  while (now - lastMove >= (unsigned)speed && steps < 2) {
    lastMove += speed;
    cometPos = (cometPos + cometDir + n) % n;
    steps++;
  }
  if (now - lastMove > 1000) lastMove = now;

  FastLED.clear();

  // Dim outline of the current ring so the full circle is always visible
  for (int i = 0; i < n; i += 2)
    setRingPixel(currentRing, i, CRGB(8, 8, 12));

  // Obsessed planets stay on earlier rings in your color
  for (int r = 0; r < currentRing && r < PLAY_RINGS; r++) {
    if (obsessed[r] >= 0)
      setRingPixel(r, obsessed[r], CHSV(cometHue, 220, 140));
  }

  // Current planet
  setRingPixel(currentRing, planetPos, CRGB(220, 220, 220));

  // Comet with a short trail
  setRingPixel(currentRing, cometPos, CHSV(cometHue, 255, 230));
  setRingPixel(currentRing, (cometPos - cometDir + n) % n, CHSV(cometHue, 200, 90));

  leds[totalLeds - 1] = CHSV(cometHue, 180, 40 + lives * 40);
  FastLED.show();

  handleEncoder(now);

  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > 250) {
    lastBtn = now;
    int d = abs(cometPos - planetPos);
    if (d > n / 2) d = n - d;

    if (d <= 1) {
      score += 10 + level;
      obsessed[currentRing] = planetPos;
      playSfx(0);
      statusMsg = "OBSESSED";
      advanceRing();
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
  delay(6);
}
