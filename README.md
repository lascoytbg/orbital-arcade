# Orbital Arcade

ESP32 multi-mode arcade machine built around a **241-LED concentric WS2812 matrix** (rings: 60 / 48 / 40 / 32 / 24 / 16 / 12 / 8 / 1), a **1.28" round 240×240 GC9A01 TFT** in the center, a single play button, a rotary encoder, and **YM3812 (OPL2)** audio.

## Hardware
- ESP32 WROOM-32
- 241-LED circular WS2812 matrix
- 1.28" IPS round TFT (GC9A01, SPI)
- Rotary encoder (CLK / DT / SW)
- Single play button
- YM3812 FM synthesis chip (music + SFX)

## Pinout (generic ESP32 DevKit)
| Function | GPIO |
|----------|------|
| TFT CS / DC / RST | 5 / 2 / 4 |
| TFT MOSI / SCLK | 23 / 18 (VSPI) |
| WS2812 data | 27 |
| Play button | 32 |
| Encoder CLK / DT / SW | 33 / 34 / 35 |
| YM3812 example | A0=16, WR=17, CS=19, RESET=21 |

## Sketches
- `Orbital_MultiMode_ESP32.ino` — full multi-mode arcade framework (menu, HUD, all six modes, OPL2 stubs)
- `games/` — standalone test sketches for each mode so you can quickly check if a mechanic is fun:
  - `RadialSync.ino`
  - `SequenceEcho.ino`
  - `OrbitDefender.ino`
  - `PhaseLock.ino`
  - `ColorMemory.ino`
  - `GravityWell.ino`

## LED matrix
Outer → center: **60, 48, 40, 32, 24, 16, 12, 8, 1** (total 241).  
Classic Orbital timing mode is locked to the **60 / 40 / 24** rings. All other modes may use any rings.

## Libraries
- FastLED
- Adafruit GFX + Adafruit GC9A01A
- Preferences (built-in)
- ArduinoOPL2 (optional, for real YM3812 audio)

## Status
Standalone game sketches are playable for mechanic testing. The multi-mode framework has menu, HUD, LED helpers, and mode dispatch; individual game logic is still being refined.
