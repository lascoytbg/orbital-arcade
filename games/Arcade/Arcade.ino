/**
 * Orbital Arcade — combined sketch
 * All games except Jukebox, selectable with the rotary encoder.
 *
 * Menu: encoder scrolls, button launches, encoder button returns to menu.
 * Sound effects go through the OPL2 when present, otherwise the buzzer.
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

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

enum Game { MENU = -1, ORBITAL = 0, OBSESSION, RADIAL, SEQUENCE, DEFENDER, PHASE, COLOR, GRAVITY, NUM_GAMES };
const char *gameNames[] = {
  "Orbital",
  "Obsession",
  "Radial Sync",
  "Sequence Echo",
  "Orbit Defender",
  "Phase Lock",
  "Color Memory",
  "Gravity Well"
};

Game currentGame = MENU;
int menuSel = 0;
bool displayDirty = true;
String statusMsg = "";

int score = 0;
int level = 1;
int lives = 3;

// Shared encoder
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;

// Game-specific state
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
float phase[5] = {0};
float speed[5] = {0.8, 1.1, 0.6, 1.4, 0.9};
uint8_t colorPat[6];
int colorTarget = 0;
bool colorShowing = true;
unsigned long colorShowUntil = 0;
int gravRing = 0;
int gravPos = 0;
unsigned long lastPulse = 0;
int windowMs = 280;

// Obsession
const int PLAY_RINGS = 8;
int obsPos = 0;
int obsDir = 1;
int obsPlanet = 0;
int obsRing = 0;
int obsessed[8];
uint8_t obsHue = 160;
unsigned long obsMove = 0;
int obsEncAccum = 0;
unsigned long obsEncTick = 0;

struct Threat { int ring; int pos; unsigned long lastMove; bool active; };
Threat threats[6];
int cursorPos = 0;

enum Sfx { SFX_MENU, SFX_SELECT, SFX_HIT, SFX_MISS, SFX_LEVEL, SFX_SHOT };

void playSfx(Sfx s) {
  if (opl2Present) {
    switch (s) {
      case SFX_MENU:   opl2SfxMenu(); break;
      case SFX_SELECT: opl2SfxSelect(); break;
      case SFX_HIT:    opl2SfxHit(); break;
      case SFX_MISS:   opl2SfxMiss(); break;
      case SFX_LEVEL:  opl2SfxLevel(); break;
      case SFX_SHOT:   opl2SfxShot(); break;
    }
    return;
  }
#if USE_BUZZER
  switch (s) {
    case SFX_MENU:   tone(BUZZER_PIN, 600, 15); break;
    case SFX_SELECT: tone(BUZZER_PIN, 800, 20); break;
    case SFX_HIT:    tone(BUZZER_PIN, 1200, 40); break;
    case SFX_MISS:   tone(BUZZER_PIN, 200, 80); break;
    case SFX_LEVEL:  tone(BUZZER_PIN, 1600, 60); break;
    case SFX_SHOT:   tone(BUZZER_PIN, 1400, 25); break;
  }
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

bool buttonPressed(unsigned long now, int debounce = 250) {
  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > debounce) {
    lastBtn = now;
    return true;
  }
  return false;
}

bool encoderButtonPressed(unsigned long now) {
  if (digitalRead(ENCODER_SW) == LOW && now - lastEncSw > 500) {
    lastEncSw = now;
    return true;
  }
  return false;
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
  centerText("Enc=scroll  Btn=start", 205, 1, GC9A01A_DARKGREY);
}

void drawGameHUD(const char *title) {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText(title, 30, 2, GC9A01A_CYAN);
  char buf[32];
  snprintf(buf, sizeof(buf), "Score %d", score);
  centerText(buf, 70, 1, GC9A01A_WHITE);
  if (statusMsg.length() > 0) {
    String s = statusMsg;
    if (s.length() > 18) s = s.substring(0, 16) + "..";
    centerText(s.c_str(), 100, 1, GC9A01A_ORANGE);
  }
  centerText("EncSW = menu", 200, 1, GC9A01A_DARKGREY);
}

// ── Orbital (60/40/24) ──
const int ORB_RINGS[3] = {0, 2, 4};

void orbitalReset() {
  for (int i = 0; i < 3; i++) {
    int r = ORB_RINGS[i];
    pos[i] = random(numLeds[r]);
    dir[i] = random(2) ? 1 : -1;
    target[i] = numLeds[r] / 2;
    lastMove[i] = millis();
  }
  activeIdx = 0;
  score = 0; level = 1; lives = 3;
  statusMsg = "";
  displayDirty = true;
}

void orbitalUpdate(unsigned long now) {
  int baseSpeed = 55 - min(level * 4, 30);
  FastLED.clear();
  for (int i = 0; i < 3; i++) {
    int r = ORB_RINGS[i];
    int n = numLeds[r];
    int spd = baseSpeed + i * 8;
    if (i == activeIdx && now - lastMove[i] > spd) {
      lastMove[i] = now;
      pos[i] = (pos[i] + dir[i] + n) % n;
    }
    setRingPixel(r, target[i], CRGB(30, 30, 30));
    setRingPixel(r, pos[i], (i == activeIdx) ? CHSV(160, 255, 220) : CHSV(160, 120, 60));
  }
  for (int i = 0; i < lives; i++) leds[totalLeds - 1] = CRGB(0, 40 + i * 40, 0);
  FastLED.show();

  int delta = readEncoder();
  if (delta != 0) { dir[activeIdx] *= -1; playSfx(SFX_MENU); }

  if (buttonPressed(now)) {
    int r = ORB_RINGS[activeIdx];
    int n = numLeds[r];
    int d = abs(pos[activeIdx] - target[activeIdx]);
    if (d > n / 2) d = n - d;
    if (d <= 1) {
      score += 10 + level;
      playSfx(SFX_HIT);
      statusMsg = "HIT";
      activeIdx++;
      if (activeIdx >= 3) { level++; activeIdx = 0; statusMsg = "LEVEL UP"; playSfx(SFX_LEVEL); }
    } else {
      lives--;
      playSfx(SFX_MISS);
      statusMsg = "MISS";
      if (lives <= 0) { statusMsg = "GAME OVER"; score = 0; level = 1; lives = 3; activeIdx = 0; }
    }
    displayDirty = true;
  }
  drawGameHUD("ORBITAL");
}

// ── Obsession ──
void obsessionReset(bool freshColor) {
  obsRing = 0;
  obsPos = random(numLeds[0]);
  obsDir = random(2) ? 1 : -1;
  for (int i = 0; i < PLAY_RINGS; i++) obsessed[i] = -1;
  if (freshColor) obsHue = random(256);
  obsPlanet = random(numLeds[0]);
  if (obsPlanet == obsPos) obsPlanet = (obsPlanet + 20) % numLeds[0];
  obsMove = millis();
  obsEncAccum = 0;
  score = 0; level = 1; lives = 3;
  statusMsg = "";
  displayDirty = true;
}

void obsessionUpdate(unsigned long now) {
  int n = numLeds[obsRing];
  int speed = 48 - min(level * 2, 16);
  if (speed < 22) speed = 22;

  int steps = 0;
  while (now - obsMove >= (unsigned)speed && steps < 2) {
    obsMove += speed;
    obsPos = (obsPos + obsDir + n) % n;
    steps++;
  }
  if (now - obsMove > 1000) obsMove = now;

  FastLED.clear();
  for (int i = 0; i < n; i += 2)
    setRingPixel(obsRing, i, CRGB(8, 8, 12));
  for (int r = 0; r < obsRing && r < PLAY_RINGS; r++) {
    if (obsessed[r] >= 0)
      setRingPixel(r, obsessed[r], CHSV(obsHue, 220, 140));
  }
  setRingPixel(obsRing, obsPlanet, CRGB(220, 220, 220));
  setRingPixel(obsRing, obsPos, CHSV(obsHue, 255, 230));
  setRingPixel(obsRing, (obsPos - obsDir + n) % n, CHSV(obsHue, 200, 90));
  leds[totalLeds - 1] = CHSV(obsHue, 180, 40 + lives * 40);
  FastLED.show();

  // Ignore single glitches on the floating DT pin; reverse only on a clear turn
  int delta = readEncoder();
  if (delta != 0) {
    if (now - obsEncTick > 200) obsEncAccum = 0;
    obsEncAccum += delta;
    obsEncTick = now;
  }
  if (abs(obsEncAccum) >= 3) {
    obsDir *= -1;
    obsEncAccum = 0;
  }

  if (buttonPressed(now)) {
    int d = abs(obsPos - obsPlanet);
    if (d > n / 2) d = n - d;
    if (d <= 1) {
      score += 10 + level;
      obsessed[obsRing] = obsPlanet;
      playSfx(SFX_HIT);
      statusMsg = "OBSESSED";
      obsRing++;
      if (obsRing >= PLAY_RINGS) {
        level++;
        statusMsg = "CENTER";
        playSfx(SFX_LEVEL);
        obsHue = random(256);
        obsRing = 0;
        obsPos = random(numLeds[0]);
        obsPlanet = random(numLeds[0]);
        for (int i = 0; i < PLAY_RINGS; i++) obsessed[i] = -1;
      } else {
        obsPos = random(numLeds[obsRing]);
        obsPlanet = random(numLeds[obsRing]);
        if (obsPlanet == obsPos) obsPlanet = (obsPlanet + numLeds[obsRing] / 3) % numLeds[obsRing];
      }
      obsMove = now;
    } else {
      lives--;
      playSfx(SFX_MISS);
      statusMsg = "MISS";
      if (lives <= 0) {
        statusMsg = "GAME OVER";
        obsessionReset(true);
      }
    }
    displayDirty = true;
  }
  drawGameHUD("OBSESSION");
}

// ── Radial Sync ──
void radialReset() {
  for (int r = 0; r < 4; r++) {
    pos[r] = random(numLeds[r]);
    dir[r] = random(2) ? 1 : -1;
    target[r] = numLeds[r] / 2;
    lastMove[r] = millis();
  }
  score = 0; statusMsg = ""; displayDirty = true;
}

void radialUpdate(unsigned long now) {
  int spd = 50 - min(score / 5, 30);
  FastLED.clear();
  for (int r = 0; r < 4; r++) {
    if (now - lastMove[r] > spd + r * 6) {
      lastMove[r] = now;
      pos[r] = (pos[r] + dir[r] + numLeds[r]) % numLeds[r];
    }
    setRingPixel(r, pos[r], CHSV(160, 255, 220));
    setRingPixel(r, target[r], CRGB(40, 40, 40));
  }
  FastLED.show();

  int delta = readEncoder();
  if (delta != 0) { dir[0] *= -1; playSfx(SFX_MENU); }

  if (buttonPressed(now)) {
    int aligned = 0;
    for (int r = 0; r < 4; r++) {
      int d = abs(pos[r] - target[r]);
      if (d > numLeds[r] / 2) d = numLeds[r] - d;
      if (d <= 1) aligned++;
    }
    if (aligned >= 3) { score++; statusMsg = "SYNC"; playSfx(SFX_HIT); }
    else { score = max(0, score - 1); statusMsg = "MISS"; playSfx(SFX_MISS); }
    displayDirty = true;
  }
  drawGameHUD("RADIAL SYNC");
}

// ── Sequence Echo ──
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
    drawGameHUD("SEQUENCE");
    return;
  }

  int delta = readEncoder();
  if (delta != 0) {
    selectedRing = (selectedRing + delta + 6) % 6;
    playSfx(SFX_SELECT);
  }

  FastLED.clear();
  for (int j = 0; j < numLeds[selectedRing]; j += 4)
    leds[ringOffset(selectedRing) + j] = CRGB(20, 20, 40);
  FastLED.show();

  if (buttonPressed(now)) {
    if (selectedRing == sequence[playerStep]) {
      playerStep++;
      if (playerStep >= seqLen) { score++; statusMsg = "OK"; playSfx(SFX_HIT); sequenceNew(); }
    } else {
      statusMsg = "WRONG"; playSfx(SFX_MISS);
      score = max(0, score - 1);
      sequenceNew();
    }
    displayDirty = true;
  }
  drawGameHUD("SEQUENCE");
}

// ── Orbit Defender ──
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
  if (delta != 0) {
    cursorPos = (cursorPos + delta + numLeds[4]) % numLeds[4];
  }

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
        if (lives <= 0) { statusMsg = "GAME OVER"; score = 0; lives = 3; }
      }
    }
    if (threats[i].active)
      setRingPixel(threats[i].ring, threats[i].pos, CRGB::Red);
  }
  setRingPixel(4, cursorPos, CRGB::Cyan);
  for (int i = 0; i < lives; i++) leds[totalLeds - 1] = CRGB(0, 40 + i * 30, 0);
  FastLED.show();

  if (buttonPressed(now, 100)) {
    for (int i = 0; i < 6; i++) {
      if (threats[i].active && threats[i].ring == 4 && abs(threats[i].pos - cursorPos) <= 1) {
        threats[i].active = false;
        score++;
        statusMsg = "SHOT";
        playSfx(SFX_SHOT);
        displayDirty = true;
        break;
      }
    }
  }
  drawGameHUD("DEFENDER");
}

// ── Phase Lock ──
void phaseReset() {
  for (int r = 0; r < 5; r++) { phase[r] = 0; speed[r] = 0.8 + r * 0.15; }
  score = 0; statusMsg = ""; displayDirty = true;
}

void phaseUpdate(unsigned long now) {
  int delta = readEncoder();
  if (delta != 0) {
    speed[0] = constrain(speed[0] + delta * 0.05f, 0.2f, 2.5f);
    playSfx(SFX_SELECT);
  }

  FastLED.clear();
  for (int r = 0; r < 5; r++) {
    phase[r] += speed[r] * 0.03f;
    if (phase[r] > 1.0f) phase[r] -= 1.0f;
    int idx = (int)(phase[r] * numLeds[r]) % numLeds[r];
    setRingPixel(r, idx, CHSV(r * 50, 255, 200));
    setRingPixel(r, 0, CRGB(30, 30, 30));
  }
  FastLED.show();

  if (buttonPressed(now)) {
    float avg = 0;
    for (int r = 0; r < 5; r++) avg += phase[r];
    avg /= 5;
    bool locked = true;
    for (int r = 0; r < 5; r++) {
      float d = fabs(phase[r] - avg);
      if (d > 0.5f) d = 1.0f - d;
      if (d > 0.08f) locked = false;
    }
    if (locked) { score++; statusMsg = "LOCKED"; playSfx(SFX_HIT); }
    else { statusMsg = "UNLOCKED"; playSfx(SFX_MISS); }
    displayDirty = true;
  }
  drawGameHUD("PHASE LOCK");
}

// ── Color Memory ──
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
    drawGameHUD("COLOR");
    return;
  }

  int delta = readEncoder();
  if (delta != 0) {
    selectedRing = (selectedRing + delta + 6) % 6;
    playSfx(SFX_SELECT);
  }

  FastLED.clear();
  for (int i = 0; i < numLeds[selectedRing]; i += 3)
    leds[ringOffset(selectedRing) + i] = CRGB(40, 40, 80);
  FastLED.show();

  if (buttonPressed(now)) {
    if (selectedRing == colorTarget) { score++; statusMsg = "OK"; playSfx(SFX_HIT); }
    else { statusMsg = "WRONG"; playSfx(SFX_MISS); score = max(0, score - 1); }
    colorNew();
  }
  drawGameHUD("COLOR");
}

// ── Gravity Well ──
void gravityReset() {
  gravRing = 0;
  gravPos = random(numLeds[0]);
  score = 0;
  windowMs = 280;
  lastPulse = 0;
  statusMsg = "";
  displayDirty = true;
}

void gravityUpdate(unsigned long now) {
  int delta = readEncoder();
  if (delta != 0) {
    windowMs = constrain(windowMs + delta * 10, 120, 500);
    playSfx(SFX_SELECT);
  }

  static unsigned long lastMove = 0;
  if (now - lastMove > 40) {
    lastMove = now;
    gravPos = (gravPos + 1) % numLeds[gravRing];
  }

  FastLED.clear();
  for (int r = 0; r < NUM_RINGS; r++)
    for (int i = 0; i < numLeds[r]; i += 8)
      leds[ringOffset(r) + i] = CRGB(8, 8, 12);
  setRingPixel(gravRing, gravPos, CRGB::White);
  leds[totalLeds - 1] = (gravRing >= NUM_RINGS - 2) ? CRGB::Yellow : CRGB::Blue;
  FastLED.show();

  if (buttonPressed(now, 150)) {
    unsigned long dt = now - lastPulse;
    lastPulse = now;
    if (dt > 200 && dt < 200 + windowMs) {
      if (gravRing < NUM_RINGS - 1) {
        gravRing++;
        gravPos = gravPos * numLeds[gravRing] / numLeds[gravRing - 1];
        statusMsg = "IN";
        playSfx(SFX_HIT);
      } else {
        score++;
        statusMsg = "CAPTURE";
        playSfx(SFX_LEVEL);
        gravRing = 0;
      }
    } else {
      if (gravRing > 0) gravRing--;
      statusMsg = "PUSH";
      playSfx(SFX_MISS);
    }
    displayDirty = true;
  }
  drawGameHUD("GRAVITY");
}

void launchGame(Game g) {
  currentGame = g;
  FastLED.clear();
  FastLED.show();
  switch (g) {
    case ORBITAL:    orbitalReset(); break;
    case OBSESSION:  obsessionReset(true); break;
    case RADIAL:     radialReset(); break;
    case SEQUENCE:   sequenceReset(); break;
    case DEFENDER:   defenderReset(); break;
    case PHASE:      phaseReset(); break;
    case COLOR:      colorReset(); break;
    case GRAVITY:    gravityReset(); break;
    default: break;
  }
  displayDirty = true;
  playSfx(SFX_SELECT);
}

void returnToMenu() {
  currentGame = MENU;
  displayDirty = true;
  FastLED.clear();
  FastLED.show();
  playSfx(SFX_MENU);
}

void setup() {
  Serial.begin(115200);
  randomSeed(analogRead(0) ^ millis());

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("ORBITAL", 90, 2, GC9A01A_CYAN);
  centerText("ARCADE", 115, 2, GC9A01A_CYAN);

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
  delay(600);
  displayDirty = true;
}

void loop() {
  unsigned long now = millis();

  if (currentGame != MENU && encoderButtonPressed(now))
    returnToMenu();

  if (currentGame == MENU) {
    int delta = readEncoder();
    if (delta != 0) {
      menuSel = (menuSel + delta + NUM_GAMES) % NUM_GAMES;
      displayDirty = true;
      playSfx(SFX_MENU);
    }
    if (buttonPressed(now, 300))
      launchGame((Game)menuSel);
    drawMenu();
  } else {
    switch (currentGame) {
      case ORBITAL:    orbitalUpdate(now); break;
      case OBSESSION:  obsessionUpdate(now); break;
      case RADIAL:     radialUpdate(now); break;
      case SEQUENCE:   sequenceUpdate(now); break;
      case DEFENDER:   defenderUpdate(now); break;
      case PHASE:      phaseUpdate(now); break;
      case COLOR:      colorUpdate(now); break;
      case GRAVITY:    gravityUpdate(now); break;
      default: break;
    }
  }

  delay(8);
}
