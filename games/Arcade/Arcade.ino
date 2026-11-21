/**
 * Orbital Arcade — combined sketch
 * All games except Jukebox, selectable with the rotary encoder.
 *
 * Menu: encoder scrolls, button launches, encoder button returns to menu.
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

enum Game { MENU = -1, ORBITAL = 0, RADIAL, SEQUENCE, DEFENDER, PHASE, COLOR, GRAVITY, NUM_GAMES };
const char *gameNames[] = {
  "Orbital",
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

struct Threat { int ring; int pos; unsigned long lastMove; bool active; };
Threat threats[6];
int cursorPos = 0;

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
  centerText("ORBITAL", 25, 2, GC9A01A_CYAN);
  centerText("ARCADE", 48, 2, GC9A01A_CYAN);

  for (int i = 0; i < NUM_GAMES; i++) {
    int y = 80 + i * 16;
    if (i == menuSel) {
      tft.fillRect(20, y - 2, 200, 14, GC9A01A_NAVY);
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
  if (delta != 0) { dir[activeIdx] *= -1; playTone(600, 15); }

  if (buttonPressed(now)) {
    int r = ORB_RINGS[activeIdx];
    int n = numLeds[r];
    int d = abs(pos[activeIdx] - target[activeIdx]);
    if (d > n / 2) d = n - d;
    if (d <= 1) {
      score += 10 + level;
      playTone(1200, 40);
      statusMsg = "HIT";
      activeIdx++;
      if (activeIdx >= 3) { level++; activeIdx = 0; statusMsg = "LEVEL UP"; playTone(1600, 60); }
    } else {
      lives--;
      playTone(200, 80);
      statusMsg = "MISS";
      if (lives <= 0) { statusMsg = "GAME OVER"; score = 0; level = 1; lives = 3; activeIdx = 0; }
    }
    displayDirty = true;
  }
  drawGameHUD("ORBITAL");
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
  if (delta != 0) { dir[0] *= -1; playTone(500, 10); }

  if (buttonPressed(now)) {
    int aligned = 0;
    for (int r = 0; r < 4; r++) {
      int d = abs(pos[r] - target[r]);
      if (d > numLeds[r] / 2) d = numLeds[r] - d;
      if (d <= 1) aligned++;
    }
    if (aligned >= 3) { score++; statusMsg = "SYNC"; playTone(1200, 40); }
    else { score = max(0, score - 1); statusMsg = "MISS"; playTone(200, 80); }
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
    playTone(400, 10);
  }

  FastLED.clear();
  for (int j = 0; j < numLeds[selectedRing]; j += 4)
    leds[ringOffset(selectedRing) + j] = CRGB(20, 20, 40);
  FastLED.show();

  if (buttonPressed(now)) {
    if (selectedRing == sequence[playerStep]) {
      playerStep++;
      if (playerStep >= seqLen) { score++; statusMsg = "OK"; playTone(1200, 40); sequenceNew(); }
    } else {
      statusMsg = "WRONG"; playTone(200, 80);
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
        playTone(1200, 30);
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
    playTone(500, 10);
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
    if (locked) { score++; statusMsg = "LOCKED"; playTone(1200, 40); }
    else { statusMsg = "UNLOCKED"; playTone(250, 60); }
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
    playTone(400, 10);
  }

  FastLED.clear();
  for (int i = 0; i < numLeds[selectedRing]; i += 3)
    leds[ringOffset(selectedRing) + i] = CRGB(40, 40, 80);
  FastLED.show();

  if (buttonPressed(now)) {
    if (selectedRing == colorTarget) { score++; statusMsg = "OK"; playTone(1200, 40); }
    else { statusMsg = "WRONG"; playTone(200, 80); score = max(0, score - 1); }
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
    playTone(400, 10);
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
        playTone(800, 20);
      } else {
        score++;
        statusMsg = "CAPTURE";
        playTone(1500, 100);
        gravRing = 0;
      }
    } else {
      if (gravRing > 0) gravRing--;
      statusMsg = "PUSH";
      playTone(180, 50);
    }
    displayDirty = true;
  }
  drawGameHUD("GRAVITY");
}

// ── Launch / return ──
void launchGame(Game g) {
  currentGame = g;
  FastLED.clear();
  FastLED.show();
  switch (g) {
    case ORBITAL:  orbitalReset(); break;
    case RADIAL:   radialReset(); break;
    case SEQUENCE: sequenceReset(); break;
    case DEFENDER: defenderReset(); break;
    case PHASE:    phaseReset(); break;
    case COLOR:    colorReset(); break;
    case GRAVITY:  gravityReset(); break;
    default: break;
  }
  displayDirty = true;
}

void returnToMenu() {
  currentGame = MENU;
  displayDirty = true;
  FastLED.clear();
  FastLED.show();
  playTone(400, 40);
}

void setup() {
  Serial.begin(115200);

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

  // Encoder button always returns to menu
  if (currentGame != MENU && encoderButtonPressed(now))
    returnToMenu();

  if (currentGame == MENU) {
    int delta = readEncoder();
    if (delta != 0) {
      menuSel = (menuSel + delta + NUM_GAMES) % NUM_GAMES;
      displayDirty = true;
      playTone(600, 10);
    }
    if (buttonPressed(now, 300))
      launchGame((Game)menuSel);
    drawMenu();
  } else {
    switch (currentGame) {
      case ORBITAL:  orbitalUpdate(now); break;
      case RADIAL:   radialUpdate(now); break;
      case SEQUENCE: sequenceUpdate(now); break;
      case DEFENDER: defenderUpdate(now); break;
      case PHASE:    phaseUpdate(now); break;
      case COLOR:    colorUpdate(now); break;
      case GRAVITY:  gravityUpdate(now); break;
      default: break;
    }
  }

  delay(8);
}
