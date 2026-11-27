/**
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

void drawHands(int h, int m, int s) {
  FastLED.clear();

  // Hour marks on the outer ring (dim)
  for (int i = 0; i < 12; i++) {
    int pos = (i * numLeds[SEC_RING]) / 12;
    setRingPixel(SEC_RING, pos, CRGB(20, 20, 30));
  }

  // Hour hand — short, warm
  int hourPos = mapToRing((h % 12) * 5 + m / 12, HOUR_RING);
  setRingPixel(HOUR_RING, hourPos, CRGB(255, 140, 40));
  setRingPixel(HOUR_RING, (hourPos - 1 + numLeds[HOUR_RING]) % numLeds[HOUR_RING], CRGB(120, 60, 10));

  // Minute hand — medium, cyan
  int minPos = mapToRing(m, MIN_RING);
  setRingPixel(MIN_RING, minPos, CRGB(0, 220, 255));
  setRingPixel(MIN_RING, (minPos - 1 + numLeds[MIN_RING]) % numLeds[MIN_RING], CRGB(0, 80, 100));

  // Second hand — outer ring, bright red
  int secPos = mapToRing(s, SEC_RING);
  setRingPixel(SEC_RING, secPos, CRGB(255, 30, 30));

  // Center LED as a soft hub
  leds[totalLeds - 1] = CRGB(40, 40, 60);

  FastLED.show();
}

void drawTime(int h, int m, int s) {
  static int lastMin = -1;
  if (m == lastMin) return;
  lastMin = m;
  tft.fillScreen(GC9A01A_BLACK);
  char buf[16];
  snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
  centerText(buf, 95, 4, GC9A01A_WHITE);
  snprintf(buf, sizeof(buf), "%02d", s);
  centerText(buf, 145, 2, GC9A01A_RED);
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
  drawTime(h, m, s);
  delay(50);
}
