/**
 * EncoderTest — simple rotary encoder check
 * Shows raw CLK / DT / SW and a running count on the round display.
 *
 * Pins:
 *   TFT CS=5 DC=2 RST=4  MOSI=23 SCK=18
 *   Encoder CLK=33  DT=34  SW=35
 *
 * GPIO 34 and 35 are input-only and have no internal pull-up.
 * Add a 10k resistor from each to 3.3V if the readings jump.
 */

#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4

#define ENCODER_CLK 33
#define ENCODER_DT  34
#define ENCODER_SW  35

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

long count = 0;
int clkCount = 0;
int dtCount = 0;
int swCount = 0;
int lastClk = 1;
int lastDt = 1;
int lastSw = 1;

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

void draw() {
  tft.fillScreen(GC9A01A_BLACK);
  centerText("ENCODER", 30, 2, GC9A01A_CYAN);

  char buf[32];
  snprintf(buf, sizeof(buf), "Count %ld", count);
  centerText(buf, 70, 2, GC9A01A_YELLOW);

  int clk = digitalRead(ENCODER_CLK);
  int dt  = digitalRead(ENCODER_DT);
  int sw  = digitalRead(ENCODER_SW);

  snprintf(buf, sizeof(buf), "CLK %d", clk);
  centerText(buf, 110, 1, clk ? GC9A01A_GREEN : GC9A01A_RED);

  snprintf(buf, sizeof(buf), "DT  %d", dt);
  centerText(buf, 128, 1, dt ? GC9A01A_GREEN : GC9A01A_RED);

  snprintf(buf, sizeof(buf), "SW  %d", sw);
  centerText(buf, 146, 1, sw ? GC9A01A_GREEN : GC9A01A_RED);

  snprintf(buf, sizeof(buf), "edges %d %d %d", clkCount, dtCount, swCount);
  centerText(buf, 175, 1, GC9A01A_DARKGREY);

  centerText("turn = count", 200, 1, GC9A01A_DARKGREY);
}

void setup() {
  Serial.begin(115200);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("ENCODER", 100, 2, GC9A01A_CYAN);

  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);   // input-only, no pull-up
  pinMode(ENCODER_SW, INPUT);   // input-only, no pull-up

  lastClk = digitalRead(ENCODER_CLK);
  lastDt  = digitalRead(ENCODER_DT);
  lastSw  = digitalRead(ENCODER_SW);
  lastEncState = (lastClk << 1) | lastDt;

  draw();
}

void loop() {
  int clk = digitalRead(ENCODER_CLK);
  int dt  = digitalRead(ENCODER_DT);
  int sw  = digitalRead(ENCODER_SW);

  if (clk != lastClk) { clkCount++; lastClk = clk; }
  if (dt  != lastDt)  { dtCount++;  lastDt = dt; }
  if (sw  != lastSw)  { swCount++;  lastSw = sw; }

  int state = (clk << 1) | dt;
  int idx = (lastEncState << 2) | state;
  int delta = encTable[idx & 0x0F];
  lastEncState = state;

  bool changed = false;
  if (delta != 0) {
    count += delta;
    changed = true;
    Serial.printf("count %ld  CLK %d DT %d SW %d\n", count, clk, dt, sw);
  }

  static int shownSw = -1;
  if (sw != shownSw) { shownSw = sw; changed = true; }

  static unsigned long lastDraw = 0;
  if (changed || millis() - lastDraw > 200) {
    lastDraw = millis();
    draw();
  }

  delay(2);
}
