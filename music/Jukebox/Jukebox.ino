/**
 * Orbital Arcade — Jukebox
 * Loads VGM and IMF fully into RAM.
 * Button = start current track. Rotary = stop and next track.
 *
 * TFT and SD are on separate SPI buses.
 *   TFT  VSPI: MOSI 23, SCK 18, CS 5, DC 2, RST 4
 *   SD   HSPI: MOSI 17, SCK 12, MISO 19, CS 13
 * D12 is a strapping pin, so it is the SD clock (idles low).
 * SD init retries several times. Button retries if it fails.
 *
 * NOTE: Encoder SW is on GPIO 35 (input-only, no internal pull-up).
 * Add a 10k external pull-up to 3.3V if the switch is unreliable.
 */

#include <FastLED.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <SPI.h>
#include <SD.h>
#include <Button2.h>
#include <Rotary.h>
#include "opl2_optional.h"

#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4

// SD on its own HSPI bus. D12 = SCK (strapping, idles low).
// SD MOSI is GPIO 17, silkscreen TX2 on this board. RX2 (GPIO 16) is unused.
#define SD_CS    13
#define SD_MOSI  17
#define SD_MISO  19
#define SD_SCK   12

#define LED_PIN      27
#define BUTTON_PIN   32
#define ENCODER_CLK  34
#define ENCODER_DT   33
#define ENCODER_SW   35
#define BUZZER_PIN   25

#define SD_SPI_HZ    4000000UL
#define SD_RETRIES   10

SPIClass sdSPI(HSPI);

const int numLeds[] = {60, 48, 40, 32, 24, 16, 12, 8, 1};
const int totalLeds = 241;
const int NUM_RINGS = 9;

CRGB leds[totalLeds];

Button2 playBtn;
Button2 encBtn;
Rotary rotary;
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

#define MAX_TRACKS 20
String tracks[MAX_TRACKS];
uint8_t *trackBuf[MAX_TRACKS] = {nullptr};
uint32_t trackLen[MAX_TRACKS] = {0};
int trackCount = 0;
int currentTrack = -1;
bool playing = false;
bool paused = false;
int volume = 10;
bool displayDirty = true;
String statusMsg = "";
String displayTitle = "";
bool sdOk = false;

enum FileType { FT_NONE, FT_VGM, FT_IMF };
FileType fileType = FT_NONE;

uint8_t *vgmData = nullptr;
uint32_t vgmSize = 0;
uint32_t vgmPos = 0;
uint32_t dataOff = 0;
unsigned long nextCmdUs = 0;
uint32_t writeCount = 0;
uint32_t lastShownWrites = 0;

const uint16_t IMF_HZ = 700;

unsigned long lastBtn = 0;
unsigned long lastEncSw = 0;
int lastEncState = 0;
const int8_t encTable[] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

float beatPhase = 0;
uint8_t activity = 40;

// One OPL2 channel per ring, inside out. ch 0 = center, ch 8 = outer.
struct OplCh { uint16_t fnum; uint8_t block; bool key; uint8_t vel; };
OplCh oplCh[9];

void noteChannel(uint8_t reg, uint8_t val) {
  if (reg >= 0xA0 && reg <= 0xA8) {
    int c = reg - 0xA0;
    oplCh[c].fnum = (oplCh[c].fnum & 0x300) | val;
  } else if (reg >= 0xB0 && reg <= 0xB8) {
    int c = reg - 0xB0;
    oplCh[c].fnum = (oplCh[c].fnum & 0x0FF) | ((val & 0x03) << 8);
    oplCh[c].block = (val >> 2) & 0x07;
    bool on = val & 0x20;
    if (on && !oplCh[c].key) oplCh[c].vel = 255;
    oplCh[c].key = on;
  }
}

int ringOffset(int ring) {
  int off = 0;
  for (int i = 0; i < ring; i++) off += numLeds[i];
  return off;
}

void setRingPixel(int ring, int idx, CRGB color) {
  if (ring < 0 || ring >= NUM_RINGS) return;
  idx = (idx + numLeds[ring]) % numLeds[ring];
  leds[ringOffset(ring) + idx] = color;
}

void fillRing(int ring, CRGB color) {
  int off = ringOffset(ring);
  for (int i = 0; i < numLeds[ring]; i++) leds[off + i] = color;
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

void deselectTFT() {
  // Buses are separate now; still release any TFT transaction and raise both CS.
  SPI.endTransaction();
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
  delayMicroseconds(50);
}

bool reclaimSd() {
  for (int attempt = 0; attempt < 6; attempt++) {
    deselectTFT();
    digitalWrite(SD_CS, LOW);
    delayMicroseconds(50);
    digitalWrite(SD_CS, HIGH);
    delay(20 + attempt * 30);

    if (SD.begin(SD_CS, sdSPI, SD_SPI_HZ)) {
      Serial.print("reclaim OK on "); Serial.println(attempt + 1);
      return true;
    }
    Serial.print("reclaim miss "); Serial.println(attempt + 1);
    SD.end();
    delay(40);
  }
  Serial.println("reclaim failed");
  return false;
}

bool initSd() {
  deselectTFT();
  delay(300);                       // let the card settle after power-up
  for (int i = 0; i < SD_RETRIES; i++) {
    Serial.print("SD try "); Serial.println(i + 1);
    if (SD.begin(SD_CS, sdSPI, SD_SPI_HZ)) {
      sdOk = true;
      statusMsg = "SD OK";
      Serial.println("SD OK");
      return true;
    }
    delay(400);
    deselectTFT();
  }
  sdOk = false;
  statusMsg = "SD fail — reseat";
  Serial.println("SD fail");
  return false;
}

void opl2Silence() {
  if (!opl2Present) return;
  for (int i = 0; i < 9; i++)
    opl2Write(0xB0 + i, 0x00);
}

void clearNotes() {
  for (int i = 0; i < 9; i++) oplCh[i] = {};
}

void freeVgm() {
  if (vgmData) {
    free(vgmData);
    vgmData = nullptr;
  }
  vgmSize = 0;
  vgmPos = 0;
  fileType = FT_NONE;
}

bool loadFile(const char *path) {
  freeVgm();
  if (!reclaimSd()) {
    statusMsg = "sd reinit";
    return false;
  }

  String want = path;
  Serial.print("looking for: "); Serial.println(want);

  // Direct open by name. Root listing fails after the TFT has used SPI.
  File f;
  String tries[4] = { want, "/" + want, "/" + want + "\0", want };
  // drop the dummy third later; keep three real forms
  const char *forms[3];
  String withSlash = "/" + want;
  forms[0] = want.c_str();
  forms[1] = withSlash.c_str();
  forms[2] = want.c_str();

  for (int attempt = 0; attempt < 4 && !f; attempt++) {
    deselectTFT();
    delay(20);
    for (int i = 0; i < 2; i++) {
      const char *nm = (i == 0) ? want.c_str() : withSlash.c_str();
      if (i == 0 && want.startsWith("/")) { /* already absolute */ }
      Serial.print("try "); Serial.println(nm);
      Serial.flush();
      f = SD.open(nm, FILE_READ);
      Serial.println(f ? "  got file" : "  no");
      if (f) break;
    }
    if (!f) {
      // brief re-begin between attempts
      SD.end();
      delay(30);
      deselectTFT();
      SD.begin(SD_CS, sdSPI, SD_SPI_HZ);
    }
  }

  if (!f) {
    statusMsg = String("open:") + want;
    Serial.println("direct open failed");
    return false;
  }
  Serial.println("open OK");

  uint32_t sz = f.size();
  if (sz < 4 || sz > 200000) {
    f.close();
    statusMsg = "bad size";
    return false;
  }

  vgmData = (uint8_t*)malloc(sz);
  if (!vgmData) {
    f.close();
    statusMsg = "no mem";
    return false;
  }

  uint32_t got = f.read(vgmData, sz);
  f.close();
  if (got != sz) {
    freeVgm();
    statusMsg = "read err";
    return false;
  }
  vgmSize = sz;
  return true;
}

void rememberTrack(const String &path) {
  if (trackCount >= MAX_TRACKS) return;
  tracks[trackCount++] = path;
  Serial.print("found: "); Serial.println(path);
}

// Walk a directory and its subfolders. depth caps runaway nesting.
void scanDir(const char *path, int depth) {
  if (depth > 4 || trackCount >= MAX_TRACKS) return;
  deselectTFT();
  File dir = SD.open(path);
  if (!dir || !dir.isDirectory()) return;
  while (trackCount < MAX_TRACKS) {
    File entry = dir.openNextFile();
    if (!entry) break;
    String name = entry.name();
    if (name.startsWith("/")) name = name.substring(1);
    if (entry.isDirectory()) {
      String sub = String(path);
      if (!sub.endsWith("/")) sub += "/";
      // entry.name() may already be the full path
      String child = name;
      if (!child.startsWith("/")) {
        if (String(path) == "/") child = "/" + name;
        else child = String(path) + "/" + name;
      }
      entry.close();
      scanDir(child.c_str(), depth + 1);
    } else {
      String lower = name;
      lower.toLowerCase();
      if (lower.endsWith(".vgm") || lower.endsWith(".dro") || lower.endsWith(".imf")) {
        String full = name;
        if (String(path) != "/" && name.indexOf('/') < 0)
          full = String(path) + "/" + name;
        rememberTrack(full);
      }
      entry.close();
    }
  }
  dir.close();
}

void scanTracks() {
  trackCount = 0;
  scanDir("/", 0);
  Serial.print("listed "); Serial.print(trackCount); Serial.println(" tracks");
}

void drawUI() {
  if (!displayDirty) return;
  displayDirty = false;

  tft.fillScreen(GC9A01A_BLACK);
  centerText("JUKEBOX", 30, 2, GC9A01A_CYAN);

  if (!sdOk) {
    centerText("SD fail", 100, 1, GC9A01A_RED);
    centerText("Reseat card", 120, 1, GC9A01A_WHITE);
    centerText("Btn = retry", 140, 1, GC9A01A_YELLOW);
    return;
  }

  if (trackCount == 0) {
    centerText("No tracks", 100, 1, GC9A01A_RED);
    centerText("Put .VGM/.IMF on SD", 120, 1, GC9A01A_WHITE);
    return;
  }

  String name = displayTitle;
  if (name.length() == 0 && trackCount > 0)
    name = tracks[currentTrack >= 0 ? currentTrack : 0];
  int slash = name.lastIndexOf('/');
  if (slash >= 0) name = name.substring(slash + 1);
  if (name.length() > 18) name = name.substring(0, 16) + "..";
  centerText(name.c_str(), 65, 1, playing ? GC9A01A_GREEN : GC9A01A_YELLOW);

  char bufs[40];
  snprintf(bufs, sizeof(bufs), "%d / %d", currentTrack + 1, trackCount);
  centerText(bufs, 85, 1, GC9A01A_WHITE);

  centerText(playing ? "PLAYING" : (paused ? "PAUSED" : "READY"), 115, 2, playing ? GC9A01A_GREEN : (paused ? GC9A01A_YELLOW : GC9A01A_DARKGREY));

  if (statusMsg.length() > 0) {
    String s = statusMsg;
    if (s.length() > 20) s = s.substring(0, 18) + "..";
    centerText(s.c_str(), 145, 1, GC9A01A_ORANGE);
  }

  snprintf(bufs, sizeof(bufs), "writes %u", (unsigned)writeCount);
  centerText(bufs, 165, 1, GC9A01A_DARKGREY);
  lastShownWrites = writeCount;

  centerText("Btn=pause  Enc=track", 185, 1, GC9A01A_DARKGREY);
}

void updateWriteCounter() {
  if (writeCount == lastShownWrites) return;
  lastShownWrites = writeCount;
  tft.fillRect(40, 160, 160, 14, GC9A01A_BLACK);
  char bufs[24];
  snprintf(bufs, sizeof(bufs), "writes %u", (unsigned)writeCount);
  centerText(bufs, 165, 1, GC9A01A_DARKGREY);
}

bool openVgm() {
  if (!vgmData || vgmSize < 0x40) { statusMsg = "too small"; return false; }
  if (vgmData[0] != 'V' || vgmData[1] != 'g' || vgmData[2] != 'm' || vgmData[3] != ' ') {
    statusMsg = "not VGM";
    return false;
  }
  uint32_t rel = vgmData[0x34] | (vgmData[0x35] << 8) | (vgmData[0x36] << 16) | (vgmData[0x37] << 24);
  dataOff = (rel == 0) ? 0x40 : (0x34 + rel);
  if (dataOff >= vgmSize) dataOff = 0x40;
  vgmPos = dataOff;
  fileType = FT_VGM;
  nextCmdUs = micros();
  statusMsg = "VGM";
  opl2Silence();
  return true;
}

bool openImf() {
  if (!vgmData || vgmSize < 4) { statusMsg = "too small"; return false; }
  // Type-1 IMF starts with a 16-bit length of the data that follows.
  // Type-0 starts straight with commands. Treating the length as a
  // command writes garbage and the chip stays silent.
  uint16_t hdr = vgmData[0] | (vgmData[1] << 8);
  // Only a real type-1 header: the length equals the bytes that follow,
  // or it is a word count that accounts for the whole file. A loose test
  // was skipping the first command and shifting every delay.
  bool type1 = (hdr > 0 && (uint32_t)hdr + 2 == vgmSize)
            || (hdr > 0 && (uint32_t)hdr * 4 + 2 == vgmSize);
  vgmPos = type1 ? 2 : 0;
  Serial.print("IMF "); Serial.print(type1 ? "type1" : "type0");
  Serial.print(" start "); Serial.print(vgmPos);
  Serial.print(" hdr "); Serial.println(hdr);
  if (vgmPos + 3 < vgmSize) {
    Serial.print("first cmd reg "); Serial.print(vgmData[vgmPos], HEX);
    Serial.print(" val "); Serial.print(vgmData[vgmPos+1], HEX);
    Serial.print(" dly "); Serial.println(vgmData[vgmPos+2] | (vgmData[vgmPos+3]<<8));
  }
  fileType = FT_IMF;
  nextCmdUs = micros();
  statusMsg = "IMF";
  opl2Silence();
  return true;
}

int readByte() {
  if (!vgmData || vgmPos >= vgmSize) return -1;
  return vgmData[vgmPos++];
}

void processVgm() {
  if (!playing || fileType != FT_VGM || !vgmData) return;

  // Stay in here until a wait is still in the future. Returning to loop()
  // between short waits was stretching the tempo.
  int budget = 2000;
  while (budget-- > 0 && vgmPos < vgmSize) {
    unsigned long nowUs = micros();
    if ((long)(nowUs - nextCmdUs) < 0) return;

    int cmd = readByte();
    if (cmd < 0) { stopPlayback(); statusMsg = "eof"; displayDirty = true; return; }

    // Cheerful PlayVGM command set
    if (cmd == 0x5A) {                 // YM3812 write
      int reg = readByte();
      int val = readByte();
      if (reg < 0 || val < 0) return;
      opl2Write((uint8_t)reg, (uint8_t)val);
      noteChannel((uint8_t)reg, (uint8_t)val);
      writeCount++;
      activity = min(255, activity + 30);
      if (writeCount == 1) {
        Serial.print("first write reg "); Serial.print(reg, HEX);
        Serial.print(" val "); Serial.println(val, HEX);
      }
    } else if (cmd == 0x61 || cmd == 0x62 || cmd == 0x63 || (cmd >= 0x70 && cmd <= 0x7F)) {
      uint32_t waitUs;
      if (cmd == 0x61) {
        int lo = readByte();
        int hi = readByte();
        if (lo < 0 || hi < 0) return;
        uint16_t samples = lo | (hi << 8);
        waitUs = (uint32_t)((uint64_t)samples * 1000000ULL / 44100ULL);
      } else if (cmd == 0x62) {
        waitUs = 16667UL;
      } else if (cmd == 0x63) {
        waitUs = 20000UL;
      } else {
        waitUs = (uint32_t)((uint64_t)(cmd - 0x70 + 1) * 1000000ULL / 44100ULL);
      }
      // Advance the music timeline, not the wall clock. If the writes
      // already took longer than the wait, keep going and catch up.
      nextCmdUs += waitUs;
      if ((long)(micros() - nextCmdUs) < 0) return;
    } else if (cmd == 0x66) {
      playNext(1);
      return;
    } else if (cmd == 0x67) {
      for (int i = 0; i < 6; i++) readByte();
      uint32_t size = 0;
      for (int i = 0; i < 4; i++) {
        int b = readByte();
        if (b < 0) return;
        size |= ((uint32_t)b << (i * 8));
      }
      vgmPos += size;
    }
  }
}

void processImf() {
  if (!playing || fileType != FT_IMF || !vgmData) return;

  int budget = 2000;
  while (budget-- > 0 && vgmPos + 3 < vgmSize) {
    unsigned long nowUs = micros();
    if ((long)(nowUs - nextCmdUs) < 0) return;

    int reg = readByte();
    int val = readByte();
    int dlo = readByte();
    int dhi = readByte();
    if (reg < 0 || val < 0 || dlo < 0 || dhi < 0) {
      stopPlayback();
      statusMsg = "eof";
      displayDirty = true;
      return;
    }

    if (reg < 0xFF) {
      opl2Write((uint8_t)reg, (uint8_t)val);
      noteChannel((uint8_t)reg, (uint8_t)val);
      writeCount++;
    }
    activity = min(255, activity + 20);

    uint16_t delayTicks = dlo | (dhi << 8);
    if (delayTicks > 0) {
      uint32_t waitUs = (uint32_t)((uint64_t)delayTicks * 1000000ULL / IMF_HZ);
      nextCmdUs += waitUs;
      if ((long)(micros() - nextCmdUs) < 0) return;
    }
  }

  if (vgmPos + 3 >= vgmSize) {
    playNext(1);
  }
}

String gd3Field(int want) {
  String empty;
  if (!vgmData || vgmSize < 0x18) return empty;
  uint32_t gd3rel = vgmData[0x14] | (vgmData[0x15]<<8) | (vgmData[0x16]<<16) | (vgmData[0x17]<<24);
  if (gd3rel == 0) return empty;
  uint32_t off = 0x14 + gd3rel + 12;
  if (off >= vgmSize) return empty;
  int field = 0;
  while (field <= want && off + 1 < vgmSize) {
    String val;
    while (off + 1 < vgmSize) {
      uint16_t c = vgmData[off] | (vgmData[off+1]<<8);
      off += 2;
      if (c == 0) break;
      if (c < 128) val += (char)c;
    }
    if (field == want) return val;
    field++;
  }
  return empty;
}

void printGd3() {
  const char *labels[] = {"Track title: ", "Game: ", "System: ", "Composer: "};
  for (int i = 0; i < 4; i++) {
    String val = gd3Field(i * 2);   // English fields
    if (val.length()) {
      Serial.print(labels[i]);
      Serial.println(val);
    }
  }
  String title = gd3Field(0);
  if (title.length()) displayTitle = title;
}

void playCurrent() {
  Serial.println("--- play ---");
  if (!sdOk || trackCount == 0) {
    Serial.println("no SD or no tracks");
    statusMsg = trackCount == 0 ? "no tracks" : "no SD";
    displayDirty = true;
    return;
  }
  if (currentTrack < 0) currentTrack = 0;

  stopPlayback();
  String name = tracks[currentTrack];
  String lower = name;
  lower.toLowerCase();
  Serial.print("file: "); Serial.println(name);
  displayTitle = name;
  int slash = displayTitle.lastIndexOf('/');
  if (slash >= 0) displayTitle = displayTitle.substring(slash + 1);
  int dot = displayTitle.lastIndexOf('.');
  if (dot > 0) displayTitle = displayTitle.substring(0, dot);

  paused = false;
  playing = true;
  activity = 120;
  statusMsg = "loading";
  writeCount = 0;
  displayDirty = true;

  if (!loadFile(name.c_str())) {
    playing = false;
    Serial.print("load fail: "); Serial.println(statusMsg);
    displayDirty = true;
    return;
  }
  Serial.print("loaded "); Serial.print(vgmSize); Serial.println(" bytes");

  bool ok = false;
  if (lower.endsWith(".vgm")) {
    ok = openVgm();
    if (ok) {
      Serial.println("VGM open OK");
      printGd3();
    }
  } else if (lower.endsWith(".imf")) {
    ok = openImf();
    if (ok) Serial.println("IMF open OK");
  } else {
    statusMsg = "unsupported";
    Serial.println("unsupported type");
  }

  if (!ok) {
    playing = false;
    Serial.print("open fail: "); Serial.println(statusMsg);
  } else {
    statusMsg = "PLAYING";
    Serial.println("playing");
  }
  displayDirty = true;
}

void stopPlayback() {
  playing = false;
  paused = false;
  freeVgm();
  clearNotes();
  opl2Silence();
}

void playNext(int dir) {
  if (trackCount == 0) return;
  if (currentTrack < 0) currentTrack = 0;
  else currentTrack = (currentTrack + dir + trackCount) % trackCount;
  playCurrent();
}

void retrySd() {
  statusMsg = "retrying SD";
  displayDirty = true;
  drawUI();
  if (initSd()) {
    scanTracks();
    statusMsg = trackCount > 0 ? "SD OK" : "no tracks";
  }
  displayDirty = true;
}

void updateVisualizer() {
  static unsigned long lastLed = 0;
  unsigned long now = millis();
  if (now - lastLed < 40) return;   // ~25 fps, leave time for the player
  lastLed = now;
  FastLED.clear();

  if (playing && vgmData) {
    activity = activity * 0.92 + 4;

    // Channel c lives on ring (8 - c): center is ch 0, outer is ch 8.
    // f-number sweeps the whole ring; each channel is rotated so the
    // nine voices occupy different quadrants instead of stacking up.
    for (int c = 0; c < 9; c++) {
      int ring = 8 - c;
      if (oplCh[c].key) oplCh[c].vel = 255;
      else if (oplCh[c].vel > 8) oplCh[c].vel = oplCh[c].vel * 3 / 4;
      else oplCh[c].vel = 0;
      if (oplCh[c].vel == 0) continue;

      int n = numLeds[ring];
      int pos = 0;
      if (n > 1) {
        int sweep = (oplCh[c].fnum * n) / 1024;          // full circle
        int rot   = (c * n) / 4;                         // channel offset
        pos = (sweep + rot) % n;
      }
      uint8_t hue = c * 24;
      uint8_t bri = oplCh[c].vel;
      setRingPixel(ring, pos, CHSV(hue, 220, bri));
      if (n > 1) {
        setRingPixel(ring, pos - 1, CHSV(hue, 200, bri / 3));
        setRingPixel(ring, pos + 1, CHSV(hue, 200, bri / 3));
        // faint echo a quarter turn away, so the opposite side lights too
        setRingPixel(ring, pos + n / 4, CHSV(hue, 180, bri / 5));
      }
    }
  } else if (paused) {
    fillRing(0, CHSV(40, 200, 30));
    leds[totalLeds - 1] = CHSV(40, 200, 60);
  } else {
    int pos = (now / 80) % numLeds[0];
    setRingPixel(0, pos, CRGB::Blue);
    setRingPixel(0, (pos + 1) % numLeds[0], CRGB(0, 0, 40));
  }
  FastLED.show();
}


void onPlayClick(Button2& b) {
  if (!sdOk) {
    retrySd();
    return;
  }
  if (trackCount == 0) return;
  if (playing) {
    playing = false;
    paused = true;
    statusMsg = "paused";
    displayDirty = true;
  } else if (paused) {
    playing = true;
    paused = false;
    statusMsg = "PLAYING";
    nextCmdUs = micros();
    displayDirty = true;
  } else {
    if (currentTrack < 0) currentTrack = 0;
    playCurrent();
  }
}

void setup() {
  Serial.begin(115200);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);
  centerText("JUKEBOX", 100, 2, GC9A01A_CYAN);

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, totalLeds);
  FastLED.setBrightness(60);
  FastLED.clear();
  FastLED.show();

  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT);
  pinMode(ENCODER_SW, INPUT);
  playBtn.begin(BUTTON_PIN);
  playBtn.setClickHandler(onPlayClick);
  rotary.begin(ENCODER_CLK, ENCODER_DT, 1);   // 1 step per detent
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(TFT_CS, OUTPUT);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
  sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);


  delay(500);   // first-boot settle
  if (initSd())
    scanTracks();
  else {
    centerText("SD failed", 140, 1, GC9A01A_RED);
    centerText("Btn = retry", 160, 1, GC9A01A_YELLOW);
    delay(1500);
  }

  opl2Init();
  displayDirty = true;
  drawUI();
}

void loop() {
  unsigned long now = millis();

  playBtn.loop();

  rotary.loop();
  int pos = rotary.getPosition();
  static int lastPos = 0;
  if (pos != lastPos && trackCount > 0) {
    int dir = (pos > lastPos) ? 1 : -1;
    lastPos = pos;
    playNext(dir);
  }

  if (playing) {
    if (fileType == FT_VGM) processVgm();
    else if (fileType == FT_IMF) processImf();
  }

  // When the music is dense the player is the priority.
  if (!playing || (now & 1) == 0) updateVisualizer();
  drawUI();
  updateWriteCounter();
}
