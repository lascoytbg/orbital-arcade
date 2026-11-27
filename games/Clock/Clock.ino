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

int ledAtAngle(int ring, float angle) {
  int n = numLeds[ring];
  if (n <= 1) return 0;
  while (angle < 0) angle += 1.0f;
  while (angle >= 1.0f) angle -= 1.0f;
  int idx = (int)(angle * n + 0.5f) % n;
  return idx;
}

// Rings: 0 = outer (60), 7 = innermost ring (8), 8 = center LED.
// Hand is a solid radial line from the center out to stopRing (inclusive).
void drawHand(float angle, CRGB color, int stopRing) {
  // center
  leds[totalLeds - 1] = color;
  // rings from innermost (7) out to stopRing
  for (int r = 7; r >= stopRing; r--) {
    int pos = ledAtAngle(r, angle);
    setRingPixel(r, pos, color);
  }
}

void drawHands(int h, int m, int s) {
  FastLED.clear();

  // Hour — center out to ring 3 (orange)
  float hourAngle = ((h % 12) + m / 60.0f) / 12.0f;
  drawHand(hourAngle, CRGB(255, 110, 15), 3);

  // Minute — center out to ring 2 (cyan)
  float minAngle = (m + s / 60.0f) / 60.0f;
  drawHand(minAngle, CRGB(0, 170, 255), 2);

  // Second — center out to outer ring 0 (red)
  float secAngle = s / 60.0f;
  drawHand(secAngle, CRGB(255, 15, 15), 0);

  // Hour ticks on the outer ring, drawn last so they stay visible.
  // LED 0 is 12 o'clock; every 5 LEDs is one hour.
  for (int i = 0; i < 12; i++) {
    int pos = (i * 5) % 60;
    if (i == 0) {
      setRingPixel(0, pos, CRGB(40, 40, 70));          // 12 o'clock, brighter
      setRingPixel(1, ledAtAngle(1, 0.0f), CRGB(20, 20, 36));
    } else {
      setRingPixel(0, pos, CRGB(22, 22, 36));
    }
  }

  FastLED.show();
}

void drawTime(int h, int m, int s, int day, int mon, int year) {
  static int lastMin = -1;
  if (m == lastMin) return;
  lastMin = m;
  tft.fillScreen(GC9A01A_BLACK);
  char buf[20];
  snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
  centerText(buf, 85, 4, GC9A01A_WHITE);
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d", day, mon, year);
  centerText(buf, 140, 2, GC9A01A_CYAN);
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
