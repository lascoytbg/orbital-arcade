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
#include "opl2_optional.h"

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
String localIP = "";
int alarmH = 7, alarmM = 0;
bool alarmOn = false;
int alarmTone = 0;  // 0 gong, 1 chime, 2 ring, 3 beep, 4 siren
bool alarmRinging = false;
bool alarmFiredToday = false;
int lastAlarmDay = -1;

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
  alarmH = prefs.getInt("ah", 7);
  alarmM = prefs.getInt("am", 0);
  alarmOn = prefs.getBool("aon", false);
  alarmTone = prefs.getInt("atone", 0);
}

void saveSettings(const String &ssid, const String &pass, const String &tz,
                  int ah, int am, bool aon, int atone) {
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.putString("tz", tz);
  prefs.putInt("ah", ah);
  prefs.putInt("am", am);
  prefs.putBool("aon", aon);
  prefs.putInt("atone", atone);
}

const char *FORM = R"raw(
<!DOCTYPE html><html><head><meta name=viewport content="width=device-width,initial-scale=1">
<title>Orbital Clock</title>
<style>body{font-family:sans-serif;background:#111;color:#eee;padding:1em}
input,select,button{font-size:1.1em;width:100%;margin:.4em 0;padding:.5em}
button{background:#0af;color:#000;border:0}
h3{margin-top:1.2em;color:#0af}</style></head>
<body><h2>Orbital Clock</h2>
<form method=POST action=/save>
<label>WiFi SSID</label><input name=ssid value="%SSID%">
<label>Password</label><input name=pass type=password value="%PASS%">
<label>Timezone</label><input name=tz value="%TZ%">
<button type=submit>Save and restart</button>
</form>
<p>Timezone example: EET-2EEST,M3.5.0/3,M10.5.0/4</p>
<h3>Alarm</h3>
<form method=POST action=/alarm>
<label>Hour</label><input name=ah type=number min=0 max=23 value="%AH%">
<label>Minute</label><input name=am type=number min=0 max=59 value="%AM%">
<label><input name=aon type=checkbox %AON% style="width:auto"> Alarm on</label>
<label>Tone</label>
<select name=atone>
<option value=0 %T0%>Gong</option>
<option value=1 %T1%>Short chime</option>
<option value=2 %T2%>Ring</option>
<option value=3 %T3%>Beep</option>
<option value=4 %T4%>Siren</option>
</select>
<button type=submit>Set</button>
</form>
<p>Hold the play button 3 s to open this page again.</p>
</body></html>
)raw";

void handleRoot() {
  String page = FORM;
  page.replace("%SSID%", wifiSSID);
  page.replace("%PASS%", wifiPass);
  page.replace("%TZ%", tzString);
  page.replace("%AH%", String(alarmH));
  page.replace("%AM%", String(alarmM));
  page.replace("%AON%", alarmOn ? "checked" : "");
  for (int i = 0; i < 5; i++)
    page.replace("%T" + String(i) + "%", (alarmTone == i) ? "selected" : "");
  server.send(200, "text/html", page);
}

void handleSave() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  String tz = server.arg("tz");
  saveSettings(ssid, pass, tz, alarmH, alarmM, alarmOn, alarmTone);
  server.send(200, "text/html", "<h2>Saved. Restarting...</h2>");
  delay(500);
  ESP.restart();
}

bool forceRedraw = false;

void handleAlarm() {
  int ah = server.arg("ah").toInt();
  int am = server.arg("am").toInt();
  bool aon = server.hasArg("aon");
  int atone = server.arg("atone").toInt();
  if (ah < 0) ah = 0; if (ah > 23) ah = 23;
  if (am < 0) am = 0; if (am > 59) am = 59;
  if (atone < 0 || atone > 4) atone = 0;
  alarmH = ah; alarmM = am; alarmOn = aon; alarmTone = atone;
  alarmFiredToday = false;
  prefs.putInt("ah", ah);
  prefs.putInt("am", am);
  prefs.putBool("aon", aon);
  prefs.putInt("atone", atone);
  forceRedraw = true;
  server.sendHeader("Location", "/");
  server.send(303);
}

void startPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID);
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/alarm", HTTP_POST, handleAlarm);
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
  localIP = WiFi.localIP().toString();
  centerText(localIP.c_str(), 175, 1, GC9A01A_YELLOW);
  configTime(0, 0, NTP_SERVER);
  setenv("TZ", tzString.c_str(), 1);
  tzset();
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/alarm", HTTP_POST, handleAlarm);
  server.begin();
  return true;
}

int mapToRing(int value, int ring) {
  int n = numLeds[ring];
  return (value * n + n / 2) / 60 % n;
}

void drawClock(int h, int m, int s) {
  FastLED.clear();
  for (int i = 0; i < 12; i++) {
    int p0 = (i * 5) % 60;
    CRGB tick = CHSV(128 + baseHue, 255, (i == 0) ? 200 : 140);
    setRingPixel(0, p0, tick);
    // inner ring: only 12, 3, 6, 9
    if (i % 3 == 0) {
      int p1 = (i * numLeds[1]) / 12;
      setRingPixel(1, p1, tick.nscale8(50));
    }
  }
  // Hours: fill ring 3, brightest at 12, gentle fade toward the tip
  int hourVal = (h % 12) * 5 + m / 12;
  int hourPos = (mapToRing(hourVal, 3) + 1) % numLeds[3];
  CRGB hourCol = CHSV(20 + baseHue, 255, 220);
  for (int i = 0; i <= hourPos && hourPos > 0; i++) {
    uint8_t sc = 165 + (i * 90) / hourPos;   // ~165 at 12, 255 at tip
    setRingPixel(3, i, hourCol.nscale8(sc));
  }

  // Minutes: same, brightest at 12, gentle fade toward the tip
  int minPos = mapToRing(m, 2);
  CRGB minCol = CHSV(160 + baseHue, 255, 230);
  for (int i = 0; i <= minPos && minPos > 0; i++) {
    uint8_t sc = 165 + (i * 90) / minPos;
    setRingPixel(2, i, minCol.nscale8(sc));
  }
  setRingPixel(0, mapToRing(s, 0), CHSV(0 + baseHue, 255, 255));
  leds[totalLeds - 1] = CHSV(128 + baseHue, 80, 40);
  FastLED.show();
}

void drawTime(int h, int m, int day, int mon, int year) {
  static int lastMin = -1;
  static bool lastRing = false;
  if (m == lastMin && alarmRinging == lastRing && !forceRedraw) return;
  forceRedraw = false;
  lastMin = m;
  lastRing = alarmRinging;
  tft.fillScreen(GC9A01A_BLACK);
  char buf[24];
  snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
  centerText(buf, 70, 4, GC9A01A_WHITE);
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d", day, mon, year);
  centerText(buf, 125, 2, GC9A01A_CYAN);
  if (alarmRinging) {
    centerText("ALARM", 155, 2, GC9A01A_RED);
  } else if (alarmOn) {
    snprintf(buf, sizeof(buf), "Alarm %02d:%02d", alarmH, alarmM);
    centerText(buf, 155, 1, GC9A01A_YELLOW);
  } else {
    centerText("Alarm off", 155, 1, GC9A01A_DARKGREY);
  }
  if (localIP.length() > 0) centerText(localIP.c_str(), 185, 1, GC9A01A_DARKGREY);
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
  opl2Init();
  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);
  lastEncState = (digitalRead(ENCODER_CLK) << 1) | digitalRead(ENCODER_DT);
  loadSettings();
  if (!connectWiFi()) {
    portalMode = true;
    startPortal();
  }
}

void playAlarmTone() {
  if (!opl2Present) return;
  static unsigned long last = 0;
  unsigned long now = millis();
  if (now - last < 500) return;
  last = now;
  switch (alarmTone) {
    case 0: // gong — falling
      opl2Note(0x200, 4, 0x08, 80);
      opl2Note(0x180, 3, 0x10, 100);
      opl2Note(0x100, 2, 0x18, 140);
      break;
    case 1: // short chime
      opl2Note(0x1A0, 5, 0x10, 70);
      opl2Note(0x240, 5, 0x0C, 100);
      break;
    case 2: // ring
      for (int i = 0; i < 3; i++) opl2Note(0x280, 6, 0x10, 50);
      break;
    case 3: // beep
      opl2Note(0x160, 5, 0x12, 150);
      break;
    default: // siren — rising
      for (uint16_t f = 0x100; f < 0x280; f += 0x30) opl2Note(f, 5, 0x10, 25);
      break;
  }
}

void loop() {
  server.handleClient();
  if (portalMode) {
    delay(2);
    return;
  }

  // Hold button 3 s to open setup
  static unsigned long holdStart = 0;
  if (digitalRead(BUTTON_PIN) == LOW) {
    if (holdStart == 0) holdStart = millis();
    if (millis() - holdStart > 3000) {
      portalMode = true;
      startPortal();
      return;
    }
  } else {
    holdStart = 0;
  }

  int delta = readEncoder();
  if (delta != 0) baseHue += delta * 4;

  if (digitalRead(BUTTON_PIN) == LOW && millis() - lastBtn > 300) {
    lastBtn = millis();
    if (alarmRinging) {
      alarmRinging = false;
      if (opl2Present) opl2Write(0xB0, 0x00);
    } else {
      brightIdx = (brightIdx + 1) % 5;
      FastLED.setBrightness(brightLevels[brightIdx]);
    }
  }

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 100)) { delay(200); return; }

  // reset daily latch at midnight
  if (timeinfo.tm_yday != lastAlarmDay) {
    lastAlarmDay = timeinfo.tm_yday;
    alarmFiredToday = false;
  }
  if (alarmOn && !alarmFiredToday &&
      timeinfo.tm_hour == alarmH && timeinfo.tm_min == alarmM) {
    alarmRinging = true;
    alarmFiredToday = true;
  }
  if (alarmRinging) playAlarmTone();

  drawClock(timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  drawTime(timeinfo.tm_hour, timeinfo.tm_min,
           timeinfo.tm_mday, timeinfo.tm_mon + 1, timeinfo.tm_year + 1900);
  delay(40);
}
