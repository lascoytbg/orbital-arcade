/**
 * Orbital Arcade — shared pin definitions
 * ESP32 WROOM-32 / NODEMCU-ESP32 DEVKIT1 (30-pin)
 *
 * Shared SPI bus (VSPI) for TFT + SD card:
 *   MOSI = 23, SCK = 18, MISO = 19
 *
 * OPL2 A0 moved to 14 because GPIO 16 is not broken out.
 */

#pragma once

// ── TFT (GC9A01) ──
#define TFT_CS    5
#define TFT_DC    2
#define TFT_RST   4
#define TFT_MOSI  23
#define TFT_SCLK  18

// ── SD card (shared VSPI with TFT) ──
#define SD_CS     13
#define SD_MOSI   23   // shared
#define SD_MISO   19
#define SD_SCK    18   // shared

// ── LEDs ──
#define LED_PIN   27

// ── Controls ──
#define BUTTON_PIN     32
#define ENCODER_CLK    33
#define ENCODER_DT     34
#define ENCODER_SW     35

// ── Audio ──
#define BUZZER_PIN     25

// ── Cheerful Electronics OPL2 board ──
// A0 = 14 (GPIO 16 not available on this board)
#define OPL2_A0        14
#define OPL2_LATCH     15
#define OPL2_RESET     21
#define OPL2_DATA      22
#define OPL2_SHIFT     26
