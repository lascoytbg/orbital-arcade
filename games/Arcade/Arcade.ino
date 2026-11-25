/**
 * Orbital Arcade — combined sketch
 * Menu: encoder scrolls, button opens a game.
 * Attract mode (starfield, orbits, warp, pulse) loops on the LEDs
 * while the menu is showing. Stops as soon as a game starts.
 *
 * Pins:
 *   TFT CS=5 DC=2 RST=4  MOSI=23 SCK=18
 *   WS2812=27  Button=32  Encoder=33/34/35  Buzzer=25
 *   OPL2 A0=14 LATCH=15 RESET=21 DATA=22 SHIFT=26
 */

#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <Preferences.h>
#include "opl2_optional.h"

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4
#define LED_PIN  27
#define BUTTON_PIN 32
#define ENCODER_CLK 34
#define ENCODER_DT  33
#define ENCODER_SW  35
#define BUZZER_PIN  25
#define USE_BUZZER  1

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);
Preferences prefs;

enum Game { MENU = -1, ORBITAL = 0, OBSESSION, RADIAL, SEQUENCE, DEFENDER, PHASE, COLOR, GRAVITY, NUM_GAMES };
enum Phase { INTRO, PLAY };

const char *gameNames[] = {
  "Orbital", "Obsession", "Radial Sync", "Sequence",
  "Defender", "Phase Lock", "Color", "Gravity"
};
const char *gameHelp[] = {
  "Time the hit on each ring",
  "Paint planets your color",
  "Sync the moving dots",
  "Repeat the sequence",
  "Shoot the threats",
  "Lock the phases",
  "Match the colors",
  "Pulse in the window"
};

Game currentGame = MENU;
Phase phase = INTRO;
int menuSel = 0;
bool displayDirty = true;
String statusMsg = "";

int score = 0;
int level = 1;
int lives = 3;
int highscore[NUM_GAMES];

int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
unsigned long btnDownSince = 0;
bool btnWasDown = false;

int pos[6];
int dir[6];
int target[6];
unsigned long lastMove[6];
int activeIdx = 0;
int selectedRing = 0;
int sequence[6];
int seqLen = 3;
int playerStep = 0;
bool seqShowing = false;
float phasev[5] = {0};
float speedv[5] = {0.8, 1.1, 0.6, 1.4, 0.9};
uint8_t colorPat[6];
int colorTarget = 0;
bool colorShowing = true;
unsigned long colorShowUntil = 0;
int gravRing = 0;
int gravPos = 0;
unsigned long lastPulse = 0;
int windowMs = 280;

const int PLAY_RINGS = 8;
int obsPos = 0;
int obsDir = 1;
int obsPlanet = 0;
int obsRing = 0;
int obsessed[8];
uint8_t obsHue = 160;
unsigned long obsMove = 0;

struct Threat { int ring; int pos; unsigned long lastMove; bool active; };
Threat threats[6];
int cursorPos = 0;

// Attract mode
int attractScene = 0;
unsigned long attractStart = 0;
const unsigned long ATTRACT_MS = 7000;

void centerText(const char *str, int y, uint8_t size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(str, 0, 0, &x1, &y1, &w, &h);
  int x = (240 - w) / 2;
  if (x < 16) x = 16;
  tft.setCursor(x, y);
  tft.print(str);
}

int ringOffset(int ring) {
  int off = 0;
  for (int i = 0; i < ring; i++) off += numLeds[i];
  return off;
}

void setRingPixel(int ring, int index, CRGB color) {
  if (ring < 0 || ring >= NUM_RINGS) return;
  int n = numLeds[ring];
  if (n <= 0) return;
  index %= n;
  if (index < 0) index += n;
  leds[ringOffset(ring) + index] = color;
}

// Robust encoder: sample 6 times, require a stable Gray-code
// transition, and ignore anything that is not a clean step.
// GPIO 34 is input-only and has no internal pull-up, so it is noisy.
int readEncoder() {
  static int stableState = 0;
  static unsigned long lastStep = 0;
  int votes[4] = {0};
  for (int i = 0; i < 10; i++) {
    int clk = digitalRead(ENCODER_CLK);
    int dt  = digitalRead(ENCODER_DT);
    int st = (clk << 1) | dt;
    if (st >= 0 && st < 4) votes[st]++;
    delayMicroseconds(120);
  }
  int state = 0;
  for (int i = 1; i < 4; i++) if (votes[i] > votes[state]) state = i;
  if (votes[state] < 7) return 0;          // not stable enough
  if (state == stableState) return 0;
  unsigned long now = millis();
  if (now - lastStep < 25) {               // debounce window
    stableState = state;
    return 0;
  }
  int idx = (stableState << 2) | state;
  int delta = encTable[idx & 0x0F];
  stableState = state;
  if (delta != 0) lastStep = now;
  return delta;
};
  for (int i = 0; i < 6; i++) {
    int clk = digitalRead(ENCODER_CLK);
    int dt  = digitalRead(ENCODER_DT);
    int st = (clk << 1) | dt;
    if (st >= 0 && st < 4) votes[st]++;
    delayMicroseconds(80);
  }
  int state = 0;
  for (int i = 1; i < 4; i++) if (votes[i] > votes[state]) state = i;
  if (votes[state] < 4) return 0;          // not stable enough
  if (state == stableState) return 0;
  unsigned long now = millis();
  if (now - lastStep < 12) {               // debounce window
    stableState = state;
    return 0;
  }
  int idx = (stableState << 2) | state;
  int delta = encTable[idx & 0x0F];
  stableState = state;
  if (delta != 0) lastStep = now;
  return delta;
}

bool buttonPressed(unsigned long now, int debounce = 280) {
  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > (unsigned)debounce) {
    lastBtn = now;
    return true;
  }
  return false;
}

// Returns true once when the play button has been held > 3 s.
bool buttonLongPressed(unsigned long now) {
  // Require a continuous, multi-sample LOW for > 3 s.
  // A single noise spike cannot start or complete the timer.
  int low = 0;
  for (int i = 0; i < 5; i++) {
    if (digitalRead(BUTTON_PIN) == LOW) low++;
    delayMicroseconds(200);
  }
  bool down = (low >= 4);
  if (down && !btnWasDown) btnDownSince = now;
  if (!down) btnDownSince = now;   // release resets the timer
  btnWasDown = down;
  if (down && now - btnDownSince > 3000) {
    btnDownSince = now;
    return true;
  }
  return false;
}

bool encoderButtonPressed(unsigned long now) {
  // GPIO 35 is input-only (no pull-up). Require a stable LOW
  // and a clean high-to-low edge so bounce and float are ignored.
  static bool wasHigh = true;
  int low = 0;
  for (int i = 0; i < 8; i++) {
    if (digitalRead(ENCODER_SW) == LOW) low++;
    delayMicroseconds(250);
  }
  bool isLow = (low >= 6);
  bool pressed = false;
  if (isLow && wasHigh && now - lastEncSw > 450) {
    pressed = true;
    lastEncSw = now;
  }
  wasHigh = !isLow;
  return pressed;
}

// ── Attract scenes ──
void attractStarfield(unsigned long now) {
  fadeToBlackBy(leds, totalLeds, 30);
  for (int i = 0; i < 8; i++) {
    if (random(8) < 3) {
      int r = random(NUM_RINGS);
      setRingPixel(r, random(numLeds[r]),
                   CHSV(150 + random(70), 60 + random(40), random(60, 255)));
    }
  }
  if ((now / 200) % 5 == 0) leds[random(totalLeds)] = CRGB::White;
  leds[totalLeds - 1] = CHSV(200, 80, 40);
  FastLED.show();
}

void attractOrbit(unsigned long now) {
  FastLED.clear();
  uint32_t t = now / 18;
  for (int r = 0; r < NUM_RINGS; r++) {
    int n = numLeds[r];
    int dirv = (r % 2) ? -1 : 1;
    int spd = 1 + (r % 4);
    int p = (int)(t * spd * dirv / (1 + r / 4) + r * 5);
    p = (p % n + n) % n;
    setRingPixel(r, p, CHSV(r * 28, 220, 220));
    setRingPixel(r, (p + n / 3) % n, CHSV(r * 28 + 100, 180, 120));
    if (n > 12) setRingPixel(r, (p + (2 * n) / 3) % n, CHSV(r * 28 + 40, 140, 70));
  }
  leds[totalLeds - 1] = CHSV(now / 15, 200, 200);
  FastLED.show();
}

void attractWarp(unsigned long now) {
  FastLED.clear();
  uint32_t t = now / 6;
  for (int r = 0; r < NUM_RINGS; r++) {
    int n = numLeds[r];
    int phase = (t * (r + 2)) % n;
    for (int k = 0; k < 4; k++) {
      int p = (phase + k) % n;
      uint8_t v = 255 - k * 55;
      setRingPixel(r, p, CHSV(190, 30, v));
    }
  }
  leds[totalLeds - 1] = CRGB(255, 255, 220);
  FastLED.show();
}

void attractPulse(unsigned long now) {
  uint8_t wave = (now / 50) % (NUM_RINGS * 2);
  FastLED.clear();
  for (int r = 0; r < NUM_RINGS; r++) {
    int dist = abs((int)wave - r);
    if (dist > NUM_RINGS) dist = NUM_RINGS * 2 - dist;
    if (dist < 3) {
      CRGB c = CHSV(140 + r * 10, 200, 220 - dist * 70);
      int off = ringOffset(r);
      for (int i = 0; i < numLeds[r]; i++) leds[off + i] = c;
    }
  }
  FastLED.show();
}

void attractUpdate(unsigned long now) {
  FastLED.setBrightness(14);
  if (now - attractStart > ATTRACT_MS) {
    attractStart = now;
    attractScene = (attractScene + 1) % 4;
  }
  switch (attractScene) {
    case 0: attractStarfield(now); break;
    case 1: attractOrbit(now); break;
    case 2: attractWarp(now); break;
    default: attractPulse(now); break;
  }
}

void opl2Tone(uint16_t fnum, uint8_t block, uint8_t vol) {
  if (!opl2Present) return;
  opl2Write(0x20, 0x21);
  opl2Write(0x23, 0x21);
  opl2Write(0x40, vol);
  opl2Write(0x43, vol / 2);
  opl2Write(0x60, 0xA4);
  opl2Write(0x63, 0xA4);
  opl2Write(0x80, 0x44);
  opl2Write(0x83, 0x44);
  opl2Write(0xA0, fnum & 0xFF);
  opl2Write(0xB0, ((block & 7) << 2) | 0x20 | ((fnum >> 8) & 3));
}

void opl2ToneOff() {
  if (opl2Present) opl2Write(0xB0, 0x00);
}

void playSfx(int kind) {
  if (opl2Present) {
    if (kind == 0) opl2Tone(0x1A0, 5, 0x10);
    else if (kind == 1) opl2Tone(0x080, 2, 0x10);
    else if (kind == 2) opl2Tone(0x100, 6, 0x18);
    else opl2Tone(0x120, 4, 0x28);
    delay(kind == 1 ? 60 : 30);
    opl2ToneOff();
    return;
  }
#if USE_BUZZER
  if (kind == 0) tone(BUZZER_PIN, 1200, 40);
  else if (kind == 1) tone(BUZZER_PIN, 200, 80);
  else if (kind == 2) tone(BUZZER_PIN, 1400, 25);
  else tone(BUZZER_PIN, 600, 15);
#endif
}

void playWinMelody(int game) {
  const uint16_t notes[8][4] = {
    {0x16B, 0x181, 0x1A0, 0x1C0},
    {0x140, 0x16B, 0x181, 0x140},
    {0x1A0, 0x1A0, 0x1C0, 0x200},
    {0x12A, 0x16B, 0x181, 0x1A0},
    {0x100, 0x181, 0x100, 0x1C0},
    {0x16B, 0x1A0, 0x16B, 0x1C0},
    {0x181, 0x1A0, 0x1C0, 0x200},
    {0x0C0, 0x100, 0x181, 0x1C0}
  };
  const uint8_t blocks[8] = {4, 4, 5, 4, 5, 4, 5, 3};
  uint8_t block = blocks[game];
  for (int i = 0; i < 4; i++) {
    if (opl2Present) {
      opl2Tone(notes[game][i], block + (i == 3 ? 1 : 0), 0x08);
      delay(110);
      opl2ToneOff();
      delay(20);
    } else {
#if USE_BUZZER
      tone(BUZZER_PIN, 600 + game * 80 + i * 120, 90);
      delay(120);
#endif
    }
  }
}

void loadHighscores() {
  prefs.begin("arcade", false);
  for (int i = 0; i < NUM_GAMES; i++) {
    char key[8];
    snprintf(key, sizeof(key), "hs%d", i);
    highscore[i] = prefs.getInt(key, 0);
  }
}

void noteHighscore() {
  if (currentGame < 0 || currentGame >= NUM_GAMES) return;
  if (score > highscore[currentGame]) {
    highscore[currentGame] = score;
    char key[8];
    snprintf(key, sizeof(key), "hs%d", (int)currentGame);
    prefs.putInt(key, score);
    statusMsg = "NEW BEST";
  }
}

void drawMenu() {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText("ORBITAL", 18, 2, GC9A01A_CYAN);
  centerText("ARCADE", 38, 2, GC9A01A_CYAN);
  for (int i = 0; i < NUM_GAMES; i++) {
    int y = 62 + i * 15;
    if (i == menuSel) {
      tft.fillRect(20, y - 2, 200, 13, GC9A01A_NAVY);
      centerText(gameNames[i], y, 1, GC9A01A_YELLOW);
    } else {
      centerText(gameNames[i], y, 1, GC9A01A_DARKGREY);
    }
  }
  centerText("Enc=move  EncSW=select", 205, 1, GC9A01A_DARKGREY);
}

void drawIntro() {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText(gameNames[currentGame], 40, 2, GC9A01A_CYAN);
  // Wrap the short description over two lines if needed
  String d = gameHelp[currentGame];
  if (d.length() > 20) {
    int mid = d.length() / 2;
    while (mid < (int)d.length() && d[mid] != ' ') mid++;
    if (mid >= (int)d.length()) mid = d.length() / 2;
    centerText(d.substring(0, mid).c_str(), 80, 1, GC9A01A_WHITE);
    centerText(d.substring(mid + 1).c_str(), 98, 1, GC9A01A_WHITE);
  } else {
    centerText(d.c_str(), 90, 1, GC9A01A_WHITE);
  }
  char buf[32];
  snprintf(buf, sizeof(buf), "Best %d", highscore[currentGame]);
  centerText(buf, 130, 2, GC9A01A_YELLOW);
  centerText("Press to start", 175, 1, GC9A01A_GREEN);
}

void drawHUD(const char *title) {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText(title, 28, 2, GC9A01A_CYAN);
  char buf[32];
  snprintf(buf, sizeof(buf), "Score %d", score);
  centerText(buf, 62, 1, GC9A01A_WHITE);
  snprintf(buf, sizeof(buf), "Best %d", highscore[currentGame]);
  centerText(buf, 80, 1, GC9A01A_DARKGREY);
  if (statusMsg.length() > 0) {
    String s = statusMsg;
    if (s.length() > 18) s = s.substring(0, 16) + "..";
    centerText(s.c_str(), 108, 1, GC9A01A_ORANGE);
  }
  centerText("EncSW = menu", 180, 1, GC9A01A_DARKGREY);
}

const int ORB_RINGS[3] = {0, 2, 4};

void orbitalReset() {
  for (int i = 0; i < 3; i++) {
    int r = ORB_RINGS[i];
    pos[i] = random(numLeds[r]);
    dir[i] = 1;
    target[i] = numLeds[r] / 2;
    lastMove[i] = millis();
  }
  activeIdx = 0;
  score = 0; level = 1; lives = 3;
  statusMsg = "";
  displayDirty = true;
}

void orbitalUpdate(unsigned long now) {
  int delta = readEncoder();
  if (delta != 0) dir[activeIdx] *= -1;
  int baseSpeed = 55 - min(level * 4, 30);
  FastLED.clear();
  for (int i = 0; i < 3; i++) {
    int r = ORB_RINGS[i];
    int n = numLeds[r];
    int spd = baseSpeed + i * 8;
    if (i == activeIdx && now - lastMove[i] > (unsigned)spd) {
      lastMove[i] = now;
      pos[i] = (pos[i] + dir[i] + n) % n;
    }
    setRingPixel(r, target[i], CRGB(40, 40, 40));
    setRingPixel(r, pos[i], (i == activeIdx) ? CHSV(160, 255, 220) : CHSV(160, 120, 60));
  }
  leds[totalLeds - 1] = CRGB(0, 40 + lives * 40, 0);
  FastLED.show();
  if (buttonPressed(now)) {
    int r = ORB_RINGS[activeIdx];
    int n = numLeds[r];
    int d = abs(pos[activeIdx] - target[activeIdx]);
    if (d > n / 2) d = n - d;
    if (d <= 1) {
      score += 10 + level;
      playSfx(0);
      statusMsg = "HIT";
      activeIdx++;
      if (activeIdx >= 3) {
        level++;
        activeIdx = 0;
        statusMsg = "LEVEL";
        noteHighscore();
        playWinMelody(ORBITAL);
      }
    } else {
      lives--;
      playSfx(1);
      statusMsg = "MISS";
      if (lives <= 0) {
        statusMsg = "GAME OVER";
        noteHighscore();
        score = 0; level = 1; lives = 3; activeIdx = 0;
      }
    }
    displayDirty = true;
  }
  drawHUD("ORBITAL");
}

void obsessionReset(bool freshColor) {
  obsRing = 0;
  obsPos = 0;
  obsDir = 1;
  for (int i = 0; i < PLAY_RINGS; i++) obsessed[i] = -1;
  if (freshColor) obsHue = random(256);
  obsPlanet = random(numLeds[0]);
  if (obsPlanet < 4) obsPlanet = 8;
  obsMove = millis();
  score = 0; level = 1; lives = 3;
  statusMsg = "";
  displayDirty = true;
}

void obsessionUpdate(unsigned long now) {
  if (obsRing < 0 || obsRing >= PLAY_RINGS) obsRing = 0;
  int n = numLeds[obsRing];
  if (n < 1) n = 1;
  int delta = readEncoder();
  if (delta != 0) obsDir *= -1;
  if (now - obsMove >= 36) {
    obsMove = now;
    obsPos = (obsPos + obsDir + n) % n;
  }
  FastLED.clear();
  for (int r = 0; r < obsRing; r++) {
    if (obsessed[r] >= 0 && obsessed[r] < numLeds[r])
      setRingPixel(r, obsessed[r], CHSV(obsHue, 200, 120));
  }
  setRingPixel(obsRing, obsPlanet, CRGB::White);
  setRingPixel(obsRing, obsPos, CHSV(obsHue, 255, 230));
  setRingPixel(obsRing, (obsPos - obsDir + n) % n, CHSV(obsHue, 180, 70));
  leds[totalLeds - 1] = CHSV(obsHue, 160, 30 + lives * 40);
  FastLED.show();
  if (buttonPressed(now)) {
    int d = abs(obsPos - obsPlanet);
    if (d > n / 2) d = n - d;
    if (d <= 1) {
      score += 10 + level;
      obsessed[obsRing] = obsPlanet;
      playSfx(0);
      statusMsg = "OBSESSED";
      obsRing++;
      if (obsRing >= PLAY_RINGS) {
        level++;
        statusMsg = "CENTER";
        noteHighscore();
        playWinMelody(OBSESSION);
        obsHue = random(256);
        obsRing = 0;
        for (int i = 0; i < PLAY_RINGS; i++) obsessed[i] = -1;
      }
      obsPos = 0;
      obsPlanet = random(numLeds[obsRing]);
      if (obsPlanet < 3) obsPlanet = numLeds[obsRing] / 2;
      obsMove = millis();
    } else {
      lives--;
      playSfx(1);
      statusMsg = "MISS";
      if (lives <= 0) {
        statusMsg = "GAME OVER";
        noteHighscore();
        obsessionReset(true);
      }
    }
    displayDirty = true;
  }
  // Always show live score + ring so a stale value cannot stick
  if (displayDirty) drawHUD("OBSESSION");
  else {
    char buf[24];
    snprintf(buf, sizeof(buf), "Score %d  R%d", score, obsRing + 1);
    tft.fillRect(20, 58, 200, 16, GC9A01A_BLACK);
    centerText(buf, 62, 1, GC9A01A_WHITE);
  }
}

void radialReset() {
  for (int r = 0; r < 4; r++) {
    pos[r] = random(numLeds[r]);
    dir[r] = 1;
    target[r] = numLeds[r] / 2;
    lastMove[r] = millis();
  }
  score = 0; statusMsg = ""; displayDirty = true;
}

void radialUpdate(unsigned long now) {
  int delta = readEncoder();
  if (delta != 0) dir[0] *= -1;
  int spd = 50 - min(score / 5, 30);
  FastLED.clear();
  for (int r = 0; r < 4; r++) {
    if (now - lastMove[r] > (unsigned)(spd + r * 6)) {
      lastMove[r] = now;
      pos[r] = (pos[r] + dir[r] + numLeds[r]) % numLeds[r];
    }
    setRingPixel(r, pos[r], CHSV(160, 255, 220));
    setRingPixel(r, target[r], CRGB(50, 50, 50));
  }
  FastLED.show();
  if (buttonPressed(now)) {
    int aligned = 0;
    for (int r = 0; r < 4; r++) {
      int d = abs(pos[r] - target[r]);
      if (d > numLeds[r] / 2) d = numLeds[r] - d;
      if (d <= 1) aligned++;
    }
    if (aligned >= 3) {
      score++;
      statusMsg = "SYNC";
      playSfx(0);
      if (score % 5 == 0) { noteHighscore(); playWinMelody(RADIAL); }
    } else {
      statusMsg = "MISS";
      playSfx(1);
    }
    noteHighscore();
    displayDirty = true;
  }
  drawHUD("RADIAL");
}

void sequenceNew() {
  seqLen = min(3 + score / 3, 6);
  for (int i = 0; i < seqLen; i++) sequence[i] = random(6);
  playerStep = 0;
  seqShowing = true;
  selectedRing = 0;
  statusMsg = "WATCH";
  displayDirty = true;
}

void sequenceReset() { score = 0; sequenceNew(); }

void sequenceUpdate(unsigned long now) {
  if (seqShowing) {
    static int step = 0;
    static unsigned long t0 = 0;
    if (t0 == 0) t0 = now;
    if (now - t0 > 500) {
      t0 = now;
      step++;
      if (step >= seqLen) { seqShowing = false; step = 0; statusMsg = "REPEAT"; displayDirty = true; }
    }
    FastLED.clear();
    if (step < seqLen) {
      int r = sequence[step];
      for (int j = 0; j < numLeds[r]; j++) leds[ringOffset(r) + j] = CHSV(r * 40, 255, 180);
    }
    FastLED.show();
    drawHUD("SEQUENCE");
    return;
  }
  int delta = readEncoder();
  if (delta != 0) selectedRing = (selectedRing + delta + 6) % 6;
  FastLED.clear();
  for (int j = 0; j < numLeds[selectedRing]; j += 3)
    leds[ringOffset(selectedRing) + j] = CRGB(30, 30, 70);
  FastLED.show();
  if (buttonPressed(now)) {
    if (selectedRing == sequence[playerStep]) {
      playerStep++;
      if (playerStep >= seqLen) {
        score++;
        statusMsg = "OK";
        playSfx(0);
        noteHighscore();
        if (score % 3 == 0) playWinMelody(SEQUENCE);
        sequenceNew();
      }
    } else {
      statusMsg = "WRONG";
      playSfx(1);
      sequenceNew();
    }
    displayDirty = true;
  }
  drawHUD("SEQUENCE");
}

void defenderReset() {
  for (int i = 0; i < 6; i++) threats[i].active = false;
  cursorPos = 0; score = 0; lives = 3; statusMsg = ""; displayDirty = true;
}

void spawnThreat() {
  for (int i = 0; i < 6; i++) {
    if (!threats[i].active) {
      threats[i].ring = random(3);
      threats[i].pos = random(numLeds[threats[i].ring]);
      threats[i].lastMove = millis();
      threats[i].active = true;
      return;
    }
  }
}

void defenderUpdate(unsigned long now) {
  static unsigned long lastSpawn = 0;
  if (now - lastSpawn > 1800) { spawnThreat(); lastSpawn = now; }
  int delta = readEncoder();
  if (delta != 0) cursorPos = (cursorPos + delta + numLeds[4]) % numLeds[4];
  FastLED.clear();
  for (int i = 0; i < 6; i++) {
    if (!threats[i].active) continue;
    if (now - threats[i].lastMove > 400) {
      threats[i].lastMove = now;
      threats[i].ring++;
      if (threats[i].ring >= 7) {
        threats[i].active = false;
        lives--;
        statusMsg = "HIT";
        displayDirty = true;
        if (lives <= 0) {
          statusMsg = "GAME OVER";
          noteHighscore();
          score = 0; lives = 3;
        }
      }
    }
    if (threats[i].active)
      setRingPixel(threats[i].ring, threats[i].pos, CRGB::Red);
  }
  setRingPixel(4, cursorPos, CRGB::Cyan);
  leds[totalLeds - 1] = CRGB(0, 40 + lives * 30, 0);
  FastLED.show();
  if (buttonPressed(now, 120)) {
    for (int i = 0; i < 6; i++) {
      if (threats[i].active && threats[i].ring == 4 && abs(threats[i].pos - cursorPos) <= 1) {
        threats[i].active = false;
        score++;
        statusMsg = "SHOT";
        playSfx(2);
        noteHighscore();
        if (score % 8 == 0) playWinMelody(DEFENDER);
        displayDirty = true;
        break;
      }
    }
  }
  drawHUD("DEFENDER");
}

void phaseReset() {
  for (int r = 0; r < 5; r++) { phasev[r] = 0; speedv[r] = 0.8 + r * 0.15; }
  score = 0; statusMsg = ""; displayDirty = true;
}

void phaseUpdate(unsigned long now) {
  int delta = readEncoder();
  if (delta != 0) speedv[0] = constrain(speedv[0] + delta * 0.05f, 0.2f, 2.5f);
  FastLED.clear();
  for (int r = 0; r < 5; r++) {
    phasev[r] += speedv[r] * 0.03f;
    if (phasev[r] > 1.0f) phasev[r] -= 1.0f;
    int idx = (int)(phasev[r] * numLeds[r]) % numLeds[r];
    setRingPixel(r, idx, CHSV(r * 50, 255, 200));
    setRingPixel(r, 0, CRGB(30, 30, 30));
  }
  FastLED.show();
  if (buttonPressed(now)) {
    float avg = 0;
    for (int r = 0; r < 5; r++) avg += phasev[r];
    avg /= 5;
    bool locked = true;
    for (int r = 0; r < 5; r++) {
      float d = fabs(phasev[r] - avg);
      if (d > 0.5f) d = 1.0f - d;
      if (d > 0.08f) locked = false;
    }
    if (locked) {
      score++;
      statusMsg = "LOCKED";
      playSfx(0);
      noteHighscore();
      if (score % 3 == 0) playWinMelody(PHASE);
    } else {
      statusMsg = "MISS";
      playSfx(1);
    }
    displayDirty = true;
  }
  drawHUD("PHASE");
}

void colorNew() {
  colorTarget = random(6);
  for (int r = 0; r < 6; r++) colorPat[r] = random(255);
  colorPat[colorTarget] = 0;
  colorShowing = true;
  colorShowUntil = millis() + 1200;
  selectedRing = 0;
  statusMsg = "WATCH";
  displayDirty = true;
}

void colorReset() { score = 0; colorNew(); }

void colorUpdate(unsigned long now) {
  if (colorShowing) {
    FastLED.clear();
    for (int r = 0; r < 6; r++) {
      CRGB c = CHSV(colorPat[r], 255, 180);
      for (int i = 0; i < numLeds[r]; i++) leds[ringOffset(r) + i] = c;
    }
    FastLED.show();
    if (now > colorShowUntil) { colorShowing = false; statusMsg = "FIND RED"; displayDirty = true; }
    drawHUD("COLOR");
    return;
  }
  int delta = readEncoder();
  if (delta != 0) selectedRing = (selectedRing + delta + 6) % 6;
  FastLED.clear();
  for (int i = 0; i < numLeds[selectedRing]; i += 3)
    leds[ringOffset(selectedRing) + i] = CRGB(50, 20, 20);
  FastLED.show();
  if (buttonPressed(now)) {
    if (selectedRing == colorTarget) {
      score++;
      statusMsg = "OK";
      playSfx(0);
      noteHighscore();
      if (score % 3 == 0) playWinMelody(COLOR);
    } else {
      statusMsg = "WRONG";
      playSfx(1);
    }
    colorNew();
  }
  drawHUD("COLOR");
}

void gravityReset() {
  gravRing = 0;
  gravPos = 0;
  score = 0;
  windowMs = 260;
  lastPulse = 0;
  statusMsg = "";
  displayDirty = true;
}

void gravityUpdate(unsigned long now) {
  int delta = readEncoder();
  if (delta != 0) windowMs = constrain(windowMs + delta * 10, 120, 500);
  static unsigned long lastStep = 0;
  if (now - lastStep > 40) {
    lastStep = now;
    gravPos++;
    if (gravPos >= numLeds[gravRing]) gravPos = 0;
  }
  FastLED.clear();
  setRingPixel(gravRing, gravPos, CRGB::White);
  leds[totalLeds - 1] = (gravRing >= NUM_RINGS - 2) ? CRGB::Yellow : CRGB::Blue;
  FastLED.show();
  if (buttonPressed(now, 150)) {
    unsigned long dt = now - lastPulse;
    lastPulse = now;
    if (dt > 200 && dt < 200 + windowMs) {
      if (gravRing < NUM_RINGS - 1) {
        gravRing++;
        gravPos = 0;
        statusMsg = "IN";
        playSfx(0);
      } else {
        score++;
        statusMsg = "CAPTURE";
        noteHighscore();
        playWinMelody(GRAVITY);
        gravRing = 0;
      }
    } else {
      if (gravRing > 0) gravRing--;
      statusMsg = "PUSH";
      playSfx(1);
    }
    displayDirty = true;
  }
  drawHUD("GRAVITY");
}

void launchGame(Game g) {
  currentGame = g;
  phase = INTRO;
  FastLED.setBrightness(40);
  FastLED.clear();
  FastLED.show();
  switch (g) {
    case ORBITAL:   orbitalReset(); break;
    case OBSESSION: obsessionReset(true); break;
    case RADIAL:    radialReset(); break;
    case SEQUENCE:  sequenceReset(); break;
    case DEFENDER:  defenderReset(); break;
    case PHASE:     phaseReset(); break;
    case COLOR:     colorReset(); break;
    case GRAVITY:   gravityReset(); break;
    default: break;
  }
  displayDirty = true;
}

void returnToMenu() {
  currentGame = MENU;
  phase = INTRO;
  displayDirty = true;
  attractStart = millis();
  playSfx(3);
}

void setup() {
  Serial.begin(115200);
  randomSeed(esp_random());
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("ORBITAL", 90, 2, GC9A01A_CYAN);
  centerText("ARCADE", 115, 2, GC9A01A_CYAN);
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(40);
  FastLED.clear();
  FastLED.show();
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENCODER_SW, INPUT);
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  lastEncState = (digitalRead(ENCODER_CLK) << 1) | digitalRead(ENCODER_DT);
  loadHighscores();
  opl2Init();
  attractStart = millis();
  delay(400);
  displayDirty = true;
}

int pollEncoder(int samples) {
  int sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += readEncoder();
    delayMicroseconds(300);
  }
  if (sum > 2) sum = 1;
  if (sum < -2) sum = -1;
  return sum;
}

void loop() {
  unsigned long now = millis();
  if (currentGame != MENU && encoderButtonPressed(now)) {
    returnToMenu();
    return;
  }
  if (currentGame == MENU) {
    int delta = pollEncoder(6);
    if (delta != 0) {
      menuSel = (menuSel + delta + NUM_GAMES) % NUM_GAMES;
      displayDirty = true;
    }
    // Encoder button selects the game. Play button also works.
    if (encoderButtonPressed(now) || buttonPressed(now, 300))
      launchGame((Game)menuSel);
    drawMenu();
    static unsigned long lastAttract = 0;
    if (now - lastAttract > 30) {
      lastAttract = now;
      attractUpdate(now);
    }
  } else if (phase == INTRO) {
    drawIntro();
    if (buttonPressed(now, 300)) {
      phase = PLAY;
      displayDirty = true;
      playSfx(3);
    }
  } else {
    switch (currentGame) {
      case ORBITAL:   orbitalUpdate(now); break;
      case OBSESSION: obsessionUpdate(now); break;
      case RADIAL:    radialUpdate(now); break;
      case SEQUENCE:  sequenceUpdate(now); break;
      case DEFENDER:  defenderUpdate(now); break;
      case PHASE:     phaseUpdate(now); break;
      case COLOR:     colorUpdate(now); break;
      case GRAVITY:   gravityUpdate(now); break;
      default: break;
    }
  }
  delay(6);
}
