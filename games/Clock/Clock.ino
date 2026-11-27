/**
 * Clock — single-LED hands on the rings
 * Outer ring: hour ticks + seconds (red)
 * Ring 1: ticks at ~20%
 * Ring 2: minutes (blue)
 * Ring 3: hours (orange)
 * Ticks: cyan
 * Encoder shifts hue. Button cycles 5 brightness levels.
 * Time from NTP. If WiFi is not configured or fails, the board
 * opens a hotspot "Orbital-Clock" (no password) at 192.168.4.1
 * where you can set SSID, password, and timezone.
 *
 * Pins: TFT CS=5 DC=2 RST=4 MOSI=23 SCK=18  WS2812=27
 *       Encoder CLK=34 DT=33  Button=32
 */

#include <WiFi.h>
#include <WebServer.h>
#include <time.h>
#include <Preferences.h>
#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4
#define LED_PIN  27
#define ENCODER_CLK 34
#define ENCODER_DT  33
#define BUTTON_PIN  32

#define AP_SSID "Orbital-Clock"
#define NTP_SERVER "pool.ntp.org"

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;

CRGB leds[totalLeds];
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);
Preferences prefs;
WebServer server(80);

uint8_t baseHue = 0;
const uint8_t brightLevels[] = {10, 25, 40, 70, 110};
int brightIdx = 2;
unsigned long lastBtn = 0;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

String wifiSSID, wifiPass, tzString;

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
  int16_t x1, y1; uint16_t w, h;
  tft.getTextBounds(str, 0, 0, &x1, &y1, &w, &h);
  int x = (240 - w) / 2;
  if (x < 8) x = 8;
  tft.setCursor(x, y);
  tft.print(str);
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
  if (votes[state] < 7) return 0;
  if (state == stableState) return 0;
  unsigned long now = millis();
  if (now - lastStep < 25) { stableState = state; return 0; }
  int idx = (stableState << 2) | state;
  int delta = encTable[idx & 0x0F];
  stableState = state;
  if (delta != 0) lastStep = now;
  return delta;
}

void loadSettings() {
  prefs.begin("clock", false);
  wifiSSID = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
  tzString = prefs.getString("tz", "EET-2EEST,M3.5.0/3,M10.5.0/4");
}

void saveSettings(const String &ssid, const String &pass, const String &tz) {
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.putString("tz", tz);
}

const char *FORM = R"raw(
<!DOCTYPE html><html><head><meta name=viewport content="width=device-width,initial-scale=1">
<title>Orbital Clock</title>
<style>body{font-family:sans-serif;background:#111;color:#eee;padding:1em}
input,button{font-size:1.1em;width:100%;margin:.4em 0;padding:.5em}
button{background:#0af;color:#000;border:0}</style></head>
<body><h2>Orbital Clock</h2>
<form method=POST action=/save>
<label>WiFi SSID</label><input name=ssid value="%SSID%">
<label>Password</label><input name=pass type=password value="%PASS%">
<label>Timezone</label><input name=tz value="%TZ%">
<button type=submit>Save and restart</button>
</form>
<p>Timezone example: EET-2EEST,M3.5.0/3,M10.5.0/4</p>
</body></html>
)raw";

void handleRoot() {
  String page = FORM;
  page.replace("%SSID%", wifiSSID);
  page.replace("%PASS%", wifiPass);
  page.replace("%TZ%", tzString);
  server.send(200, "text/html", page);
}

void handleSave() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  String tz = server.arg("tz");
  saveSettings(ssid, pass, tz);
  server.send(200, "text/html", "<h2>Saved. Restarting...</h2>");
  delay(500);
  ESP.restart();
}

void startPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID);
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  tft.fillScreen(GC9A01A_BLACK);
  centerText("SETUP", 60, 2, GC9A01A_YELLOW);
  centerText("Connect to", 100, 1, GC9A01A_WHITE);
  centerText(AP_SSID, 120, 1, GC9A01A_CYAN);
  centerText("192.168.4.1", 150, 1, GC9A01A_GREEN);
}

bool connectWiFi() {
  if (wifiSSID.length() == 0) return false;
  tft.fillScreen(GC9A01A_BLACK);
  centerText("CLOCK", 70, 2, GC9A01A_CYAN);
  centerText("Connecting...", 110, 1, GC9A01A_WHITE);
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSSID.c_str(), wifiPass.c_str());
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(250);
  if (WiFi.status() != WL_CONNECTED) {
    centerText("WiFi failed", 150, 1, GC9A01A_RED);
    return false;
  }
  centerText("WiFi OK", 150, 1, GC9A01A_GREEN);
  configTime(0, 0, NTP_SERVER);
  setenv("TZ", tzString.c_str(), 1);
  tzset();
  return true;
}

int mapToRing(int value, int ring) {
  int n = numLeds[ring];
  return (value * n) / 60;
}

void drawClock(int h, int m, int s) {
  FastLED.clear();
  for (int i = 0; i < 12; i++) {
    int p0 = (i * 5) % 60;
    int p1 = (i * numLeds[1]) / 12;
    CRGB tick = CHSV(128 + baseHue, 255, (i == 0) ? 200 : 140);
    setRingPixel(0, p0, tick);
    setRingPixel(1, p1, tick.nscale8(50));
  }
  int hourVal = (h % 12) * 5 + m / 12;
  setRingPixel(3, mapToRing(hourVal, 3), CHSV(20 + baseHue, 255, 220));
  setRingPixel(2, mapToRing(m, 2), CHSV(160 + baseHue, 255, 230));
  setRingPixel(0, mapToRing(s, 0), CHSV(0 + baseHue, 255, 255));
  leds[totalLeds - 1] = CHSV(128 + baseHue, 80, 40);
  FastLED.show();
}

void drawTime(int h, int m, int day, int mon, int year) {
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

bool portalMode = false;

void setup() {
  Serial.begin(115200);
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(40);
  FastLED.clear();
  FastLED.show();
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);
  lastEncState = (digitalRead(ENCODER_CLK) << 1) | digitalRead(ENCODER_DT);
  loadSettings();
  if (!connectWiFi()) {
    portalMode = true;
    startPortal();
  }
}

void loop() {
  if (portalMode) {
    server.handleClient();
    delay(2);
    return;
  }

  int delta = readEncoder();
  if (delta != 0) baseHue += delta * 4;

  if (digitalRead(BUTTON_PIN) == LOW && millis() - lastBtn > 300) {
    lastBtn = millis();
    brightIdx = (brightIdx + 1) % 5;
    FastLED.setBrightness(brightLevels[brightIdx]);
  }

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 100)) { delay(200); return; }
  drawClock(timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  drawTime(timeinfo.tm_hour, timeinfo.tm_min,
           timeinfo.tm_mday, timeinfo.tm_mon + 1, timeinfo.tm_year + 1900);
  delay(40);
}
