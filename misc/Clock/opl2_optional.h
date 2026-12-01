/**
 * Optional YM3812 support for Orbital Arcade
 * Designed for the Cheerful Electronics OPL2 Audio Board
 * (shift-register interface — no parallel data bus needed).
 *
 * Board pins: VCC, GND, A0, DATA, LATCH, SHIFT, RESET
 *
 * ESP32 wiring for NODEMCU-ESP32 DEVKIT1 (GPIO 16 not broken out):
 *   A0    → GPIO 14
 *   LATCH → GPIO 15
 *   RESET → GPIO 21
 *   DATA  → GPIO 22
 *   SHIFT → GPIO 26
 *   VCC   → 3.3V or 5V
 *   GND   → GND
 *
 * Uses bit-banged SPI so it does not share the TFT's VSPI pins.
 * Set USE_OPL2 to 0 to disable completely.
 */

#pragma once

#ifndef USE_OPL2
#define USE_OPL2 1
#endif

#if USE_OPL2

#define OPL2_A0     14
#define OPL2_LATCH  15
#define OPL2_RESET  21
#define OPL2_DATA   22
#define OPL2_SHIFT  26

bool opl2Present = false;

void opl2ShiftOut(uint8_t value) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(OPL2_DATA, (value >> i) & 1);
    delayMicroseconds(1);
    digitalWrite(OPL2_SHIFT, HIGH);
    delayMicroseconds(1);
    digitalWrite(OPL2_SHIFT, LOW);
  }
}

void opl2Write(uint8_t reg, uint8_t value) {
  digitalWrite(OPL2_A0, LOW);
  opl2ShiftOut(reg);
  digitalWrite(OPL2_LATCH, LOW);
  delayMicroseconds(1);
  digitalWrite(OPL2_LATCH, HIGH);
  delayMicroseconds(4);

  digitalWrite(OPL2_A0, HIGH);
  opl2ShiftOut(value);
  digitalWrite(OPL2_LATCH, LOW);
  delayMicroseconds(1);
  digitalWrite(OPL2_LATCH, HIGH);
  delayMicroseconds(23);
}

bool opl2Detect() {
  pinMode(OPL2_A0, OUTPUT);
  pinMode(OPL2_LATCH, OUTPUT);
  pinMode(OPL2_RESET, OUTPUT);
  pinMode(OPL2_DATA, OUTPUT);
  pinMode(OPL2_SHIFT, OUTPUT);

  digitalWrite(OPL2_LATCH, HIGH);
  digitalWrite(OPL2_SHIFT, LOW);
  digitalWrite(OPL2_RESET, LOW);
  delay(10);
  digitalWrite(OPL2_RESET, HIGH);
  delay(10);

  opl2Write(0x04, 0x80);
  delay(1);
  opl2Write(0x04, 0x00);
  opl2Write(0x02, 0xFF);
  opl2Write(0x04, 0x01);
  delay(5);
  opl2Write(0x04, 0x80);

  return true;
}

// Simple FM note on channel 0 (carrier/modulator pair 0/3)
void opl2Note(uint16_t fnum, uint8_t block, uint8_t vol, uint8_t ms) {
  if (!opl2Present) return;
  opl2Write(0x20, 0x21);          // modulator: AM, mult 1
  opl2Write(0x23, 0x21);          // carrier
  opl2Write(0x40, vol);           // modulator volume
  opl2Write(0x43, vol / 2);       // carrier volume
  opl2Write(0x60, 0xF0);          // attack/decay
  opl2Write(0x63, 0xF0);
  opl2Write(0x80, 0x77);          // sustain/release
  opl2Write(0x83, 0x77);
  opl2Write(0xA0, fnum & 0xFF);
  opl2Write(0xB0, ((block & 7) << 2) | 0x20 | ((fnum >> 8) & 3));
  delay(ms);
  opl2Write(0xB0, ((block & 7) << 2) | ((fnum >> 8) & 3)); // key off
}

void opl2SfxSelect() { opl2Note(0x140, 4, 0x20, 30); }
void opl2SfxHit()    { opl2Note(0x1A0, 5, 0x10, 50); }
void opl2SfxMiss()   { opl2Note(0x080, 2, 0x10, 80); }
void opl2SfxLevel()  { opl2Note(0x200, 5, 0x08, 80); }
void opl2SfxShot()   { opl2Note(0x100, 6, 0x18, 25); }
void opl2SfxMenu()   { opl2Note(0x120, 4, 0x28, 20); }

void opl2TestTone() {
  if (!opl2Present) return;
  opl2Note(0x140, 4, 0x10, 250);
}

void opl2Init() {
  opl2Present = opl2Detect();
  if (opl2Present) opl2TestTone();
}

#else

bool opl2Present = false;
void opl2Init() {}
void opl2TestTone() {}
void opl2SfxSelect() {}
void opl2SfxHit() {}
void opl2SfxMiss() {}
void opl2SfxLevel() {}
void opl2SfxShot() {}
void opl2SfxMenu() {}

#endif
