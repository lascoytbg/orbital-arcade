# Orbital Arcade

ESP32 multi-mode arcade machine built around a **241-LED concentric WS2812 matrix** (rings: 60 / 48 / 40 / 32 / 24 / 16 / 12 / 8 / 1), a **1.28" round 240×240 GC9A01 TFT** in the center, a single play button, a rotary encoder, and **YM3812 (OPL2)** audio.

## Hardware
- ESP32 WROOM-32 / NODEMCU-ESP32 DEVKIT1 (30-pin)
- 241-LED circular WS2812 matrix
- 1.28" IPS round TFT (GC9A01)
- Rotary encoder (CLK / DT / SW)
- Single play button
- Cheerful Electronics OPL2 Audio Board (YM3812) — **optional**
- Piezo buzzer / speaker
- SD card reader (SPI, shared bus with TFT)

## Display note (important)
The **GC9A01 is SPI-only**. It does not support I2C.

Many modules label the SPI pins as **SDA** and **SCL**, which makes them look like I2C devices. They are still SPI:
- **SDA** = SPI data (MOSI)
- **SCL** = SPI clock (SCK)

## Full pinout
| Function | GPIO | Notes |
|----------|------|-------|
| TFT CS | 5 | |
| TFT DC | 2 | |
| TFT RST | 4 | |
| **SPI MOSI** | **23** | Shared: TFT + SD |
| **SPI SCK** | **18** | Shared: TFT + SD |
| **SPI MISO** | **19** | SD card |
| SD CS | 13 | |
| WS2812 data | 27 | |
| Play button | 32 | Active low, INPUT_PULLUP |
| Encoder CLK | 33 | |
| Encoder DT | 34 | Input-only, needs external 10k pull-up |
| Encoder SW | 35 | Input-only, needs external 10k pull-up |
| Buzzer | 25 | |
| OPL2 A0 | 14 | Cheerful board (GPIO 16 not broken out) |
| OPL2 LATCH | 15 | Cheerful board |
| OPL2 RESET | 21 | Cheerful board |
| OPL2 DATA | 22 | Cheerful board (bit-banged) |
| OPL2 SHIFT | 26 | Cheerful board (bit-banged) |

### Shared SPI (TFT + SD)
Both devices share MOSI (23) and SCK (18). Only CS lines differ.

| Device | CS | MISO |
|--------|----|------|
| TFT | 5 | — |
| SD card | 13 | 19 |

### Cheerful Electronics OPL2 Audio Board
| Board pin | ESP32 |
|-----------|-------|
| VCC | 3.3V (or 5V) |
| GND | GND |
| A0 | **14** |
| DATA | 22 |
| LATCH | 15 |
| SHIFT | 26 |
| RESET | 21 |

### GC9A01 wiring
| Display pin | ESP32 |
|-------------|-------|
| VCC | 3.3V |
| GND | GND |
| SCL | 18 |
| SDA | 23 |
| CS | 5 |
| DC | 2 |
| RST | 4 |

### SD card (SPI)
| SD pin | ESP32 |
|--------|-------|
| VCC | 3.3V |
| GND | GND |
| MOSI | 23 |
| MISO | 19 |
| SCK | 18 |
| CS | 13 |

## Sketches
Each sketch lives in its own folder:

### Games
- `games/HardwareTest/HardwareTest.ino`
- `games/Orbital/Orbital.ino` — classic timing game on 60/40/24 rings
- `games/RadialSync/RadialSync.ino`
- `games/SequenceEcho/SequenceEcho.ino`
- `games/OrbitDefender/OrbitDefender.ino`
- `games/PhaseLock/PhaseLock.ino`
- `games/ColorMemory/ColorMemory.ino`
- `games/GravityWell/GravityWell.ino`
- `games/Jukebox/Jukebox.ino` — plays .VGM/.DRO/.IMF from SD; button = next track; rings visualize

### Generated music (from Interfacing YMF chat)
- `games/CatchyArcade/CatchyArcade.ino` — catchy arcade loop
- `games/ClassicArcade/ClassicArcade.ino` — classic arcade with drums style
- `games/SciFiLead/SciFiLead.ino` — sci-fi strong lead
- `games/BossBattle/BossBattle.ino` — boss battle theme

Shared pin definitions are in `pins.h`.

## LED matrix
Outer → center: **60, 48, 40, 32, 24, 16, 12, 8, 1** (total 241).  
Classic Orbital timing mode is locked to the **60 / 40 / 24** rings.

## Libraries
- FastLED
- Adafruit GFX + Adafruit GC9A01A
- SD / SPI (for card access)
- ArduinoOPL2 (optional)

## Status
Standalone game sketches are playable for mechanic testing.
