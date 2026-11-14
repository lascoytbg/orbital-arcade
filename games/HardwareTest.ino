/**
 * Orbital Arcade - Full Hardware Test
 * ESP32 WROOM-32 + 241-LED WS2812 matrix + GC9A01 round TFT
 * + button + rotary encoder + YM3812 (or piezo fallback)
 *
 * Tests:
 *   - All 9 LED rings light in sequence, then a rotating comet
 *   - Round display shows live status (button, encoder, score)
 *   - Button press increments counter and triggers SFX
 *   - Encoder rotation changes a value on screen
 *   - Encoder button returns to menu / resets
 *   - Audio: short tones via piezo (or OPL2 when wired)
 *
 * Pins (same as main project):
 *   TFT: CS=5, DC=2, RST=4, MOSI=23, SCLK=18
 *   WS2812: 27
 *   Button: 32
 *   Encoder: CLK=33, DT=34, SW=35
 *   Buzzer / piezo: 25
 *   OPL2 example: A0=16, WR=17, CS=19, RESET=21
 */

#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4

#define LED_PIN          27
#define BUTTON_PIN       32
#define ENCODER_CLK      33
#define ENCODER_DT       34
#define ENCODER_SW       35
#define BUZZER_PIN       25

const byte NUM_RINGS = 9;
const int numLeds[NUM_RINGS] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int buttonCount = 0;
int encoderValue = 0;
volatile int encoderPos = 0;
int lastEncoderPos = 0;
bool buttonPressed = false;
bool encoderBtn = false;
unsigned long lastFrame = 0;
int testPhase = 0;
int currentRing = 0;
unsigned long phaseStart = 0;

void IRAM_ATTR buttonISR() { buttonPressed = true; }
void IRAM_ATTR encoderISR() {
  static int lastCLK = HIGH;
  int clk = digitalRead(ENCODER_CLK);
  if (clk != lastCLK && clk == LOW) {
    if (digitalRead(ENCODER_DT) != clk) encoderPos++;
    else encoderPos--;
  }
  lastCLK = clk;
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

void fillRing(int ring, CRGB color) {
  int off = ringOffset(ring);
  for (int i = 0; i < numLeds[ring]; i++) leds[off + i] = color;
}

void playTone(int freq, int ms) { tone(BUZZER_PIN, freq, ms); }

void setup() {
  Serial.begin(115200);
  Serial.println("Orbital Arcade Hardware Test");

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  tft.setTextColor(GC9A01A_CYAN);
  tft.setTextSize(2);
  tft.setCursor(40, 90);
  tft.println("HARDWARE");
  tft.setCursor(70, 120);
  tft.println("TEST");

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  FastLED.clear();
  FastLED.show();

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENCODER_SW, INPUT_PULLUP);
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), buttonISR, FALLING);
  attachInterrupt(digitalPinToInterrupt(ENCODER_CLK), encoderISR, CHANGE);

  playTone(880, 100);
  delay(150);
  playTone(1320, 100);

  delay(800);
  tft.fillScreen(GC9A01A_BLACK);
  phaseStart = millis();
}

void loop() {
  unsigned long now = millis();

  if (encoderPos != lastEncoderPos) {
    encoderValue += (encoderPos - lastEncoderPos);
    lastEncoderPos = encoderPos;
    playTone(600, 15);
  }

  if (digitalRead(ENCODER_SW) == LOW) {
    if (!encoderBtn) {
      encoderBtn = true;
      playTone(400, 50);
      buttonCount = 0;
      encoderValue = 0;
      testPhase = 0;
      currentRing = 0;
      phaseStart = now;
    }
  } else {
    encoderBtn = false;
  }

  if (buttonPressed) {
    buttonPressed = false;
    buttonCount++;
    playTone(1000 + (buttonCount % 8) * 100, 40);
  }

  if (now - lastFrame > 20) {
    lastFrame = now;
    FastLED.clear();

    if (testPhase == 0) {
      if (now - phaseStart > 400) {
        phaseStart = now;
        currentRing++;
        if (currentRing >= NUM_RINGS) {
          currentRing = 0;
          testPhase = 1;
          phaseStart = now;
        }
      }
      if (currentRing < NUM_RINGS) {
        fillRing(currentRing, CHSV(currentRing * 28, 255, 180));
      }
    } else {
      for (int r = 0; r < 4; r++) {
        int pos = (now / (30 + r * 5)) % numLeds[r];
        setRingPixel(r, pos, CHSV(160 + r * 20, 255, 220));
        setRingPixel(r, (pos + 1) % numLeds[r], CHSV(160 + r * 20, 200, 100));
      }
      uint8_t bri = (sin(now / 200.0) + 1.0) * 100;
      leds[totalLeds - 1] = CRGB(bri, bri, bri);

      if (now - phaseStart > 8000) {
        testPhase = 0;
        currentRing = 0;
        phaseStart = now;
      }
    }
    FastLED.show();
  }

  static unsigned long lastHud = 0;
  if (now - lastHud > 100) {
    lastHud = now;
    drawStatus();
  }
}

void drawStatus() {
  tft.fillRect(0, 0, 240, 240, GC9A01A_BLACK);

  tft.setTextSize(2);
  tft.setTextColor(GC9A01A_CYAN);
  tft.setCursor(50, 20);
  tft.println("HW TEST");

  tft.setTextSize(1);
  tft.setTextColor(GC9A01A_WHITE);

  tft.setCursor(20, 60);
  tft.print("Button presses: ");
  tft.setTextColor(GC9A01A_YELLOW);
  tft.println(buttonCount);

  tft.setTextColor(GC9A01A_WHITE);
  tft.setCursor(20, 85);
  tft.print("Encoder value:  ");
  tft.setTextColor(GC9A01A_GREEN);
  tft.println(encoderValue);

  tft.setTextColor(GC9A01A_WHITE);
  tft.setCursor(20, 110);
  tft.print("LED phase: ");
  tft.setTextColor(GC9A01A_MAGENTA);
  tft.println(testPhase == 0 ? "RING SWEEP" : "COMET");

  tft.setTextColor(GC9A01A_WHITE);
  tft.setCursor(20, 140);
  tft.println("Encoder SW = reset");
  tft.setCursor(20, 155);
  tft.println("Play btn   = count");

  tft.setCursor(20, 185);
  tft.print("Rings: ");
  for (int r = 0; r < NUM_RINGS; r++) {
    tft.setTextColor(r == currentRing ? GC9A01A_YELLOW : GC9A01A_DARKGREY);
    tft.print(r);
    tft.print(" ");
  }
}
