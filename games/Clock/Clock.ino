/**
#include <math.h>
 * Clock — analog clock on the LED rings
 * Outer ring (60) = seconds, mid ring = minutes, inner ring = hours.
 * Time comes from NTP over WiFi.
 *
 * Pins match the arcade:
 *   TFT CS=5 DC=2 RST=4  MOSI=23 SCK=18
 *   WS2812=27
 *
 * Fill in WIFI_SSID and WIFI_PASS before uploading.
 */

#include <WiFi.h>
#include <time.h>
#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4
#define LED_PIN  27

#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASS "YOUR_PASSWORD"

// NTP: adjust TZ to your offset. Example "EET-2EEST,M3.5.0/3,M10.5.0/4" for Sofia.
#define TZ_STRING "EET-2EEST,M3.5.0/3,M10.5.0/4"
#define NTP_SERVER "pool.ntp.org"

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

// Hands live on these rings (outer to inner)
const int SEC_RING  = 0;   // 60 LEDs — one per second
const int MIN_RING  = 2;   // 40 LEDs
const int HOUR_RING = 4;   // 24 LEDs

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

void centerText(const char *str, int y, uint8_t size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(str, 0, 0, &x1, &y1, &w, &h);
  int x = (240 - w) / 2;
  if (x < 8) x = 8;
  tft.setCursor(x, y);
  tft.print(str);
}

bool connectWiFi() {
  tft.fillScreen(GC9A01A_BLACK);
  centerText("CLOCK", 70, 2, GC9A01A_CYAN);
  centerText("Connecting...", 110, 1, GC9A01A_WHITE);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(250);
  }
  if (WiFi.status() != WL_CONNECTED) {
    centerText("WiFi failed", 150, 1, GC9A01A_RED);
    return false;
  }
  centerText("WiFi OK", 150, 1, GC9A01A_GREEN);
  configTime(0, 0, NTP_SERVER);
  setenv("TZ", TZ_STRING, 1);
  tzset();
  return true;
}

// Map a 0-59 value onto a ring of arbitrary length
int mapToRing(int value, int ring) {
  int n = numLeds[ring];
  return (value * n) / 60;
}

// Pick the LED on a ring closest to angle (0.0 = 12 o'clock, clockwise, 0..1)
int ledAtAngle(int ring, float angle) {
  int n = numLeds[ring];
  if (n <= 0) return 0;
  // wrap into 0..1
  angle = angle - floor(angle);
  int idx = (int)(angle * n + 0.5f);
  return idx % n;
}

void drawHand(float angle, CRGB color, int maxRing) {
  // Straight radial line: on every ring from center to maxRing,
  // light the LED whose angle is closest to the target.
  for (int r = 0; r <= maxRing && r < NUM_RINGS - 1; r++) {
    int n = numLeds[r];
    int pos = ledAtAngle(r, angle);
    uint8_t scale = 70 + (r * 185) / (maxRing + 1);
    if (scale > 255) scale = 255;
    setRingPixel(r, pos, color.nscale8(scale));
    // soft neighbor on wider rings so the line looks continuous
    if (n >= 24) {
      setRingPixel(r, (pos + 1) % n, color.nscale8(scale / 4));
    }
  }
}

void drawHands(int h, int m, int s) {
  FastLED.clear();

  // Dim hour marks on the outer ring
  for (int i = 0; i < 12; i++) {
    int pos = ledAtAngle(0, i / 12.0f);
    setRingPixel(0, pos, CRGB(16, 16, 24));
  }

  // Hour — short orange line
  float hourAngle = ((h % 12) * 60.0f + m) / 720.0f;
  drawHand(hourAngle, CRGB(255, 140, 40), 3);

  // Minute — medium cyan line
  float minAngle = m / 60.0f;
  drawHand(minAngle, CRGB(0, 210, 255), 5);

  // Second — full red line
  float secAngle = s / 60.0f;
  drawHand(secAngle, CRGB(255, 30, 30), 7);

  leds[totalLeds - 1] = CRGB(40, 40, 50);
  FastLED.show();
}

void drawTime(int h, int m, int s, int day, int mon, int year) {
  static int lastMin = -1;
  if (m == lastMin) return;
  lastMin = m;
  tft.fillScreen(GC9A01A_BLACK);
  char buf[20];
  snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
  centerText(buf, 70, 4, GC9A01A_WHITE);
  snprintf(buf, sizeof(buf), "%02d", s);
  centerText(buf, 120, 2, GC9A01A_RED);
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d", day, mon, year);
  centerText(buf, 160, 2, GC9A01A_CYAN);
}

void setup() {
  Serial.begin(115200);
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(40);
  FastLED.clear();
  FastLED.show();
  connectWiFi();
}

void loop() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 100)) {
    // still waiting for NTP
    delay(200);
    return;
  }
  int h = timeinfo.tm_hour;
  int m = timeinfo.tm_min;
  int s = timeinfo.tm_sec;
  drawHands(h, m, s);
  drawTime(h, m, s, timeinfo.tm_mday, timeinfo.tm_mon + 1, timeinfo.tm_year + 1900);
  delay(50);
}
