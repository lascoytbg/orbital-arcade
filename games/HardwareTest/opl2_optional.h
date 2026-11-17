/**
 * Optional YM3812 support for Orbital Arcade
 * Designed for the Cheerful Electronics OPL2 Audio Board
 * (shift-register interface — no parallel data bus needed).
 *
 * Board pins: VCC, GND, A0, DATA, LATCH, SHIFT, RESET
 *
 * ESP32 wiring (no conflicts with TFT / button / encoder / buzzer):
 *   A0    → GPIO 16
 *   LATCH → GPIO 17
 *   RESET → GPIO 21
 *   DATA  → GPIO 22   (MOSI)
 *   SHIFT → GPIO 26   (SCK)
 *   VCC   → 3.3V or 5V (board accepts both; 3.3V is safer with ESP32)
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

#define OPL2_A0     16
#define OPL2_LATCH  17
#define OPL2_RESET  21
#define OPL2_DATA   22
#define OPL2_SHIFT  26

bool opl2Present = false;

void opl2ShiftOut(uint8_t value) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(OPL2_DATA, (value >> i) & 1);
    digitalWrite(OPL2_SHIFT, HIGH);
    delayMicroseconds(1);
    digitalWrite(OPL2_SHIFT, LOW);
  }
}

void opl2Write(uint8_t reg, uint8_t value) {
  // Address
  digitalWrite(OPL2_A0, LOW);
  opl2ShiftOut(reg);
  digitalWrite(OPL2_LATCH, LOW);
  delayMicroseconds(1);
  digitalWrite(OPL2_LATCH, HIGH);
  delayMicroseconds(4);

  // Data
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

  // Simple timer test write
  opl2Write(0x04, 0x80);
  delay(1);
  opl2Write(0x04, 0x00);
  opl2Write(0x02, 0xFF);
  opl2Write(0x04, 0x01);
  delay(5);
  opl2Write(0x04, 0x80);

  return true;   // optimistic — confirm by hearing the test tone
}

void opl2TestTone() {
  if (!opl2Present) return;
  opl2Write(0x01, 0x20);   // wave select enable
  opl2Write(0x20, 0x01);
  opl2Write(0x23, 0x01);
  opl2Write(0x40, 0x10);
  opl2Write(0x43, 0x00);
  opl2Write(0x60, 0xF0);
  opl2Write(0x63, 0xF0);
  opl2Write(0x80, 0x77);
  opl2Write(0x83, 0x77);
  opl2Write(0xA0, 0x40);
  opl2Write(0xB0, 0x32);   // key on
  delay(250);
  opl2Write(0xB0, 0x12);   // key off
}

void opl2Init() {
  opl2Present = opl2Detect();
  if (opl2Present) opl2TestTone();
}

#else

bool opl2Present = false;
void opl2Init() {}
void opl2TestTone() {}

#endif
