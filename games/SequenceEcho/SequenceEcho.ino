/**
 * SEQUENCE — standalone
 * Intro shows the instruction and best score. Button starts.
 * Encoder is not used. Encoder switch returns to the intro.
 */
#define GAME_TITLE "SEQUENCE"
#define GAME_HELP "Repeat the rings"
#define PREF_NS "seqecho"
#define WIN_BLOCK 4
const uint16_t WIN_NOTES[4] = {0x12A, 0x16B, 0x181, 0x1A0};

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
    else if (kind == 2) opl2Tone(0x100, 6, 0x18);
    else opl2Tone(0x080, 2, 0x10);
    delay(kind == 1 ? 60 : 30);
    opl2ToneOff();
    return;
  }
#if USE_BUZZER
  tone(BUZZER_PIN, kind == 0 ? 1200 : (kind == 2 ? 1400 : 200), 40);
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
  if (score > best) {
    best = score;
    prefs.putInt("best", best);
    statusMsg = "NEW BEST";
  }
}

bool buttonPressed(unsigned long now, int debounce = 280) {
  if (digitalRead(BUTTON_PIN) == LOW && now - lastBtn > (unsigned)debounce) {
    lastBtn = now;
    return true;
  }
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
  centerText("EncSW = exit", 200, 1, GC9A01A_DARKGREY);
}

void beginHardware() {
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
  pinMode(BUZZER_PIN, OUTPUT);
  prefs.begin(PREF_NS, false);
  best = prefs.getInt("best", 0);
  opl2Init();
}

int sequence[6];
int seqLen = 3;
int playerStep = 0;
int selectedRing = 0;
bool seqShowing = false;

void newRound() {
  seqLen = min(3 + score / 3, 6);
  for (int i = 0; i < seqLen; i++) sequence[i] = random(6);
  playerStep = 0;
  seqShowing = true;
  selectedRing = 0;
  statusMsg = "WATCH";
  displayDirty = true;
}

void resetGame() { score = 0; newRound(); }

void playUpdate(unsigned long now) {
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
    drawHUD();
    return;
  }
  static unsigned long cycle = 0;
  if (now - cycle > 450) { cycle = now; selectedRing = (selectedRing + 1) % 6; }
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
        noteBest();
        if (score % 3 == 0) playWinMelody();
        newRound();
      }
    } else {
      statusMsg = "WRONG";
      playSfx(1);
      newRound();
    }
    displayDirty = true;
  }
  drawHUD();
}

void setup() {
  beginHardware();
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
