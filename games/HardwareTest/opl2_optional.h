/**
 * Optional YM3812 (OPL2) support for Orbital Arcade
 *
 * Non-overlapping pinout:
 *   A0    = 16
 *   WR    = 17
 *   CS    = 19
 *   RESET = 21
 *   DATA  = D0=13, D1=14, D2=15, D3=22, D4=26, D5=12, D6=0, D7=1
 *
 * Avoids collisions with:
 *   TFT CS/DC/RST/MOSI/SCLK, WS2812, button, encoder, buzzer.
 *
 * Detection: reset + timer write sequence. If no status bus is wired the
 * function is optimistic and plays a short test tone so you can hear whether
 * the chip responded. Set USE_OPL2 to 0 to disable completely.
 */

#pragma once

#ifndef USE_OPL2
#define USE_OPL2 1
#endif

#if USE_OPL2

#define OPL2_A0    16
#define OPL2_WR    17
#define OPL2_CS    19
#define OPL2_RESET 21
#define OPL2_D0    13
#define OPL2_D1    14
#define OPL2_D2    15
#define OPL2_D3    22
#define OPL2_D4    26
#define OPL2_D5    12
#define OPL2_D6    0
#define OPL2_D7    1

const int opl2DataPins[8] = {
  OPL2_D0, OPL2_D1, OPL2_D2, OPL2_D3,
  OPL2_D4, OPL2_D5, OPL2_D6, OPL2_D7
};

bool opl2Present = false;

void opl2SetData(uint8_t value) {
  for (int i = 0; i < 8; i++) {
    digitalWrite(opl2DataPins[i], (value >> i) & 1);
  }
}

void opl2Write(uint8_t reg, uint8_t value) {
  digitalWrite(OPL2_A0, LOW);
  opl2SetData(reg);
  digitalWrite(OPL2_CS, LOW);
  digitalWrite(OPL2_WR, LOW);
  delayMicroseconds(1);
  digitalWrite(OPL2_WR, HIGH);
  digitalWrite(OPL2_CS, HIGH);
  delayMicroseconds(4);

  digitalWrite(OPL2_A0, HIGH);
  opl2SetData(value);
  digitalWrite(OPL2_CS, LOW);
  digitalWrite(OPL2_WR, LOW);
  delayMicroseconds(1);
  digitalWrite(OPL2_WR, HIGH);
  digitalWrite(OPL2_CS, HIGH);
  delayMicroseconds(23);
}

bool opl2Detect() {
  pinMode(OPL2_A0, OUTPUT);
  pinMode(OPL2_WR, OUTPUT);
  pinMode(OPL2_CS, OUTPUT);
  pinMode(OPL2_RESET, OUTPUT);
  for (int i = 0; i < 8; i++) pinMode(opl2DataPins[i], OUTPUT);

  digitalWrite(OPL2_CS, HIGH);
  digitalWrite(OPL2_WR, HIGH);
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

  // Optimistic: if the write sequence completed without hanging we assume
  // the chip may be present. A real status-bit check requires the read bus.
  return true;
}

void opl2TestTone() {
  if (!opl2Present) return;
  opl2Write(0x01, 0x20);
  opl2Write(0x20, 0x01);
  opl2Write(0x23, 0x01);
  opl2Write(0x40, 0x10);
  opl2Write(0x43, 0x00);
  opl2Write(0x60, 0xF0);
  opl2Write(0x63, 0xF0);
  opl2Write(0x80, 0x77);
  opl2Write(0x83, 0x77);
  opl2Write(0xA0, 0x40);
  opl2Write(0xB0, 0x32);
  delay(200);
  opl2Write(0xB0, 0x12);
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
