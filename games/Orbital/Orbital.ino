/**
 * ORBITAL — standalone
 * Encoder reverses direction. Button hits. Encoder switch exits.
 */
#define GAME_TITLE "ORBITAL"
#define GAME_HELP "Time the hit on each ring"
#define PREF_NS "orbital"
#define WIN_BLOCK 4
const uint16_t WIN_NOTES[4] = {0x16B, 0x181, 0x1A0, 0x1C0};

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

enum Phase { INTRO, PLAY };
Phase phase = INTRO;

int score = 0;
int level = 1;
int lives = 3;
int best = 0;
bool displayDirty = true;
String statusMsg = "";

unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
unsigned long btnDownSince = 0;
bool btnWasDown = false;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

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
  if (votes[state] < 4) return 0;
  if (state == stableState) return 0;
  unsigned long now = millis();
  if (now - lastStep < 12) { stableState = state; return 0; }
  int idx = (stableState << 2) | state;
  int delta = encTable[idx & 0x0F];
  stableState = state;
  if (delta != 0) lastStep = now;
  return delta;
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
void opl2ToneOff() { if (opl2Present) opl2Write(0xB0, 0x00); }

void playSfx(int kind) {
  if (opl2Present) {
    if (kind == 0) opl2Tone(0x1A0, 5, 0x10);
    else opl2Tone(0x080, 2, 0x10);
    delay(kind == 1 ? 60 : 30);
    opl2ToneOff();
    return;
  }
#if USE_BUZZER
  tone(BUZZER_PIN, kind == 0 ? 1200 : 200, 40);
#endif
}

void playWinMelody() {
  for (int i = 0; i < 4; i++) {
    if (opl2Present) {
      opl2Tone(WIN_NOTES[i], WIN_BLOCK + (i == 3), 0x08);
      delay(110);
      opl2ToneOff();
      delay(20);
    } else {
#if USE_BUZZER
      tone(BUZZER_PIN, 600 + i * 140, 90);
      delay(120);
#endif
    }
  }
}

void noteBest() {
  if (score > best) { best = score; prefs.putInt("best", best); statusMsg = "NEW BEST"; }
}

bool buttonPressed(unsigned long now, int debounce = 280) {
  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > (unsigned)debounce) {
    lastBtn = now;
    return true;
  }
  return false;
}
bool buttonLongPressed(unsigned long now) {
  int low = 0;
  for (int i = 0; i < 5; i++) { if (digitalRead(BUTTON_PIN) == LOW) low++; delayMicroseconds(200); }
  bool down = (low >= 4);
  if (down && !btnWasDown) btnDownSince = now;
  if (!down) btnDownSince = now;
  btnWasDown = down;
  if (down && now - btnDownSince > 3000) { btnDownSince = now; return true; }
  return false;
}

void drawIntro() {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText(GAME_TITLE, 50, 2, GC9A01A_CYAN);
  centerText(GAME_HELP, 95, 1, GC9A01A_WHITE);
  char buf[24];
  snprintf(buf, sizeof(buf), "Best %d", best);
  centerText(buf, 125, 2, GC9A01A_YELLOW);
  centerText("Press to start", 170, 1, GC9A01A_GREEN);
}

void drawHUD() {
  if (!displayDirty) return;
  displayDirty = false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText(GAME_TITLE, 28, 2, GC9A01A_CYAN);
  char buf[32];
  snprintf(buf, sizeof(buf), "Score %d", score);
  centerText(buf, 62, 1, GC9A01A_WHITE);
  snprintf(buf, sizeof(buf), "Best %d", best);
  centerText(buf, 82, 1, GC9A01A_DARKGREY);
  if (statusMsg.length() > 0) {
    String s = statusMsg;
    if (s.length() > 18) s = s.substring(0, 16) + "..";
    centerText(s.c_str(), 110, 1, GC9A01A_ORANGE);
  }
  centerText("EncSW = exit", 180, 1, GC9A01A_DARKGREY);
}

const int ORB_RINGS[3] = {0, 2, 4};
int pos[3], target[3], dirv[3];
unsigned long lastMove[3];
int activeIdx = 0;

void resetGame() {
  for (int i = 0; i < 3; i++) {
    int r = ORB_RINGS[i];
    pos[i] = 0;
    dirv[i] = 1;
    target[i] = numLeds[r] / 2;
    lastMove[i] = millis();
  }
  activeIdx = 0;
  score = 0; level = 1; lives = 3;
  statusMsg = "";
  displayDirty = true;
}

void playUpdate(unsigned long now) {
  if (readEncoder() != 0) dirv[activeIdx] *= -1;
  int baseSpeed = 55 - min(level * 4, 30);
  FastLED.clear();
  for (int i = 0; i < 3; i++) {
    int r = ORB_RINGS[i];
    int n = numLeds[r];
    int spd = baseSpeed + i * 8;
    if (i == activeIdx && now - lastMove[i] > (unsigned)spd) {
      lastMove[i] = now;
      pos[i] = (pos[i] + dirv[i] + n) % n;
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
        noteBest();
        playWinMelody();
      }
    } else {
      lives--;
      playSfx(1);
      statusMsg = "MISS";
      if (lives <= 0) {
        statusMsg = "GAME OVER";
        noteBest();
        resetGame();
        phase = INTRO;
      }
    }
    displayDirty = true;
  }
  drawHUD();
}

void setup() {
  Serial.begin(115200);
  randomSeed(esp_random());
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText(GAME_TITLE, 100, 2, GC9A01A_CYAN);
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
  prefs.begin(PREF_NS, false);
  best = prefs.getInt("best", 0);
  opl2Init();
  resetGame();
  phase = INTRO;
  displayDirty = true;
}

void loop() {
  unsigned long now = millis();
  if (digitalRead(ENCODER_SW) == LOW && now - lastEncSw > 500) {
    lastEncSw = now;
    phase = INTRO;
    resetGame();
    displayDirty = true;
    return;
  }
  if (phase == INTRO) {
    drawIntro();
    if (buttonPressed(now, 300)) {
      resetGame();
      phase = PLAY;
      displayDirty = true;
    }
    delay(8);
    return;
  }
  playUpdate(now);
  delay(6);
}
