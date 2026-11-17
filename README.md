# Orbital Arcade

ESP32 multi-mode arcade machine built around a **241-LED concentric WS2812 matrix** (rings: 60 / 48 / 40 / 32 / 24 / 16 / 12 / 8 / 1), a **1.28" round 240×240 GC9A01 TFT** in the center, a single play button, a rotary encoder, and **YM3812 (OPL2)** audio.

## Hardware
- ESP32 WROOM-32
- 241-LED circular WS2812 matrix
- 1.28" IPS round TFT (GC9A01)
- Rotary encoder (CLK / DT / SW)
- Single play button
- YM3812 FM synthesis chip (music + SFX) — **optional**
- Piezo buzzer / speaker (simple tone feedback)

## Display note (important)
The **GC9A01 is SPI-only**. It does not support I2C.

Many modules label the SPI pins as **SDA** and **SCL**, which makes them look like I2C devices. They are still SPI:
- **SDA** = SPI data (MOSI)
- **SCL** = SPI clock (SCK)

There is no reliable I2C driver for the GC9A01, and using I2C would be far too slow for a 240×240 color display. Stick with the SPI wiring below.

## Pinout (non-overlapping)
| Function | GPIO | Notes |
|----------|------|-------|
| TFT CS / DC / RST | 5 / 2 / 4 | SPI control |
| TFT MOSI (SDA) / SCLK (SCL) | 23 / 18 | VSPI hardware pins |
| WS2812 data | 27 | |
| Play button | 32 | Active low, INPUT_PULLUP |
| Encoder CLK / DT / SW | 33 / 34 / 35 | |
| Buzzer / piezo | 25 | Simple tones (set `USE_BUZZER 0` to disable) |
| YM3812 A0 / WR / CS / RESET | 16 / 17 / 19 / 21 | Optional |
| YM3812 D0–D7 | 13, 14, 15, 22, 26, 12, 0, 1 | No overlap with other functions |

### GC9A01 wiring
| Display pin | ESP32 | Function |
|-------------|-------|----------|
| VCC | 3.3V | Power |
| GND | GND | Ground |
| SCL | 18 | SPI clock |
| SDA | 23 | SPI data (MOSI) |
| CS | 5 | Chip select |
| DC | 2 | Data / Command |
| RST | 4 | Reset |

## Sketches (Arduino IDE structure)
Each sketch lives in its own folder so the Arduino IDE can open it directly:

- `games/HardwareTest/HardwareTest.ino` — full hardware test (LED rings, display, button, encoder, piezo, optional YM3812)
- `games/RadialSync/RadialSync.ino`
- `games/SequenceEcho/SequenceEcho.ino`
- `games/OrbitDefender/OrbitDefender.ino`
- `games/PhaseLock/PhaseLock.ino`
- `games/ColorMemory/ColorMemory.ino`
- `games/GravityWell/GravityWell.ino`

All sketches include a simple buzzer option (`BUZZER_PIN 25`, controlled by `USE_BUZZER`). Score / miss events play short tones. Connect a piezo or small speaker between GPIO 25 and GND (or use a transistor if needed).

### Optional YM3812
`opl2_optional.h` provides a minimal parallel interface and a startup detection routine. `HardwareTest` includes it and shows "YM3812: FOUND" / "YM3812: none" on the display, then plays a short test tone if the chip responds. Set `#define USE_OPL2 0` to disable. A full status-bit read requires the data bus to be bidirectional; the current version is optimistic and relies on hearing the test tone.

Data bus pins were remapped so they no longer collide with the TFT, button, or buzzer.

`Orbital_MultiMode_ESP32.ino` (multi-mode framework) is still local and will be added in the same style when ready.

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
