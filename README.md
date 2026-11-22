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

### Combined
- **Arcade** (`games/Arcade/`) — all playable games in one sketch with a rotary-encoder menu. Encoder scrolls, button launches, encoder button returns to the menu. Jukebox is excluded for now.

### Games
- **HardwareTest** (`games/HardwareTest/`) — cycles LEDs, shows button/encoder counts, and reports SD and YM3812 status. Use this to verify the full hardware stack.
- **EncoderTest** (`games/EncoderTest/`) — shows the encoder count and raw CLK / DT / SW levels. Use this to check the encoder and the GPIO 34/35 pull-ups.
- **Orbital** (`games/Orbital/`) — classic timing game on the 60/40/24 rings. A cursor spins; press the button when it lands on the target. Encoder reverses direction.
- **Obsession** (`games/Obsession/`) — timing game on every ring except the center. A colored comet spins; press when it hits the random planet. The planet takes your color. Reach the center to finish. Same scoring as Orbital. Comet color changes each new game. OPL2 sound effects.
- **RadialSync** (`games/RadialSync/`) — several rings move at once. Press when most of them are aligned on their targets. Encoder reverses one ring.
- **SequenceEcho** (`games/SequenceEcho/`) — watch a sequence of rings light up, then reproduce it by selecting the matching ring with the encoder and confirming with the button.
- **OrbitDefender** (`games/OrbitDefender/`) — threats drift inward from the outer rings. Aim a cursor with the encoder and fire with the button before they reach the center.
- **PhaseLock** (`games/PhaseLock/`) — rings spin at different speeds. Press when their relative phases line up. Encoder tweaks one ring’s speed.
- **ColorMemory** (`games/ColorMemory/`) — rings flash a color pattern. Remember the special ring, then select it with the encoder and confirm with the button.
- **GravityWell** (`games/GravityWell/`) — a particle orbits the outer ring. Timed button presses pull it inward; mistimed presses push it back. Encoder adjusts the timing window.
- **Jukebox** (`games/Jukebox/`) — plays `.VGM` / `.DRO` / `.IMF` files from the SD card. Button advances the track; rings visualize the music.

### Generated music (from Interfacing YMF chat)
- **CatchyArcade** (`games/CatchyArcade/`) — short looping arcade theme.
- **ClassicArcade** (`games/ClassicArcade/`) — classic arcade style with a drums-like feel.
- **SciFiLead** (`games/SciFiLead/`) — sci-fi lead melody.
- **BossBattle** (`games/BossBattle/`) — heavier boss-battle theme.

Shared pin definitions are in `pins.h`.

## LED matrix
Outer → center: **60, 48, 40, 32, 24, 16, 12, 8, 1** (total 241).  
Classic Orbital timing mode is locked to the **60 / 40 / 24** rings.  
Obsession uses every ring except the single center LED.

## Libraries
- FastLED
- Adafruit GFX + Adafruit GC9A01A
- SD / SPI (for card access)
- ArduinoOPL2 (optional)

## Status
Standalone game sketches are playable for mechanic testing. The combined Arcade sketch is ready for multi-game testing.
