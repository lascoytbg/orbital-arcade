# Orbital Arcade

![Arcade Obsession cabinet](construction/photos/04-cabinet-front.jpg)

## 1. Introduction
ESP32 multi-mode arcade machine built around a **241-LED concentric WS2812 matrix** (rings: 60 / 48 / 40 / 32 / 24 / 16 / 12 / 8 / 1), a **1.28\" round 240×240 GC9A01 TFT** on the right, a single play button, a rotary encoder on left side, and **YM3812 (OPL2)** audio.

The machine was built on-site at **Sofia Game Jam 2026** in 48 hours. The project is free to build under a Creative Commons license (CC BY 4.0).


## 2. BOM

| Part | Qty | Notes | Where to buy |
|------|-----|-------|--------------|
| ESP32 DevKit V1 / NODEMCU-ESP32 (30-pin, WROOM-32) | 1 | Must be the 30-pin layout. GPIO 16 is not broken out. | [Amazon](https://www.amazon.com/s?k=NODEMCU+ESP32+DEVKIT1+30+pin) · [AliExpress](https://www.aliexpress.com/w/wholesale-esp32-devkit-v1-30-pin.html) |
| WS2812B LED rings | 1 set | Nine concentric rings (60/48/40/32/24/16/12/8/1), 241 LEDs total. 5 V, data to GPIO 27. | [AliExpress](https://www.aliexpress.com/item/1005006533647337.html) |
| 1.28" round TFT, 240×240, GC9A01, SPI | 1 | SPI only (SDA = MOSI, SCL = SCK). 3.3 V. | [Amazon](https://www.amazon.com/s?k=GC9A01+1.28+round+TFT) · [LaskaKit](https://www.laskakit.cz/en/1-28--240x240-tft-ips-kulaty-barevny-displej-gc9a01--spi/) |
| Rotary encoder (KY-040 style) | 1 | CLK / DT / SW. DT and SW need 10k pull-ups to 3.3 V. | [Amazon](https://www.amazon.com/s?k=KY-040+rotary+encoder) |
| Momentary push button | 1 | Play button, active low. | [Amazon](https://www.amazon.com/s?k=momentary+push+button+6mm) |
| Piezo buzzer or small speaker | 1 | Fallback audio on GPIO 25. | [Amazon](https://www.amazon.com/s?k=piezo+buzzer+module) |
| Micro SD SPI reader module | 1 | Shared SPI with the TFT. Prefer a module with its own 3.3 V regulator. | [Amazon](https://www.amazon.com/dp/B07BJ2P6X6) |
| Micro SD card (FAT32, ≤32 GB) | 1 | For Jukebox `.VGM` / `.IMF` files. | any |
| Cheerful Electronics OPL2 Audio Board (YM3812) | 1 | Optional. Shift-register interface. | [Tindie](https://www.tindie.com/products/cheerful/opl2-audio-board/) · [Lectronz](https://lectronz.com/products/opl2-audio-board) · [cheerful.nl](https://www.cheerful.nl/) |
| 10k resistors | 3 | Optional. Pull-ups for encoder A/B/SW (GPIO 34/33/35). | any |
| 10k series resistors | 3 | Optional. Encoder debounce, one per line. | any |
| 1N4148 diodes | 3 | Optional. Across each series resistor, cathode toward the encoder. | any |
| 10 nF capacitors | 3 | Optional. To GND on the MCU side of each encoder line. | any |
| USB-C battery charger (TP4056, with protection) | 1 | Charges the cells from USB-C. Use a board with DW01/8205 protection. | [Amazon](https://www.amazon.com/s?k=TP4056+USB-C+charger+protection) · [AliExpress](https://www.aliexpress.com/w/wholesale-tp4056-type-c.html) |
| 18650 Li-ion cells | 2 | Matched cells, wired in parallel (1S2P). | [Amazon](https://www.amazon.com/s?k=18650+li-ion+battery) |
| Dual 18650 holder, parallel | 1 | Two-slot holder with wires, parallel wiring. | [Amazon](https://www.amazon.com/s?k=18650+dual+holder+parallel) · [AliExpress](https://www.aliexpress.com/w/wholesale-18650-dual-holder-parallel.html) |
| Small stereo 5 V amplifier | 1 | PAM8403 class-D, 2×3 W. Feeds the two speakers. | [Amazon](https://www.amazon.com/s?k=PAM8403+amplifier) · [AliExpress](https://www.aliexpress.com/w/wholesale-pam8403.html) |
| 2" full-range speakers | 2 | Driven by the stereo amp. | [Amazon](https://www.amazon.com/s?k=2+inch+speaker+8+ohm) |
| 50k potentiometer | 1 | Volume control, side mounted. | [Amazon](https://www.amazon.com/s?k=50k+potentiometer+knob) |
| Small power switch | 1 | Side mounted main power switch. | [Amazon](https://www.amazon.com/s?k=mini+rocker+switch+SPST) |
| 5 V supply, ≥2 A | 1 | LEDs need real current. USB alone is usually not enough. Boost the pack to 5 V if the charger only outputs cell voltage. | any |

Prices and stock change. Search links stay valid longer than product pages.

## 3. Construction

Files for the physical build live in `construction/`.

- **Schematic_Orbital-Arcade-Machine_2026-11-30.pdf** - wiring schematic for the arcade machine.
- **arcade_obsession_cabinet_plans.pdf** - cabinet plans for the Arcade Obsession enclosure.
- **cabinet_base.blend** - Blender model of the cabinet base.
- **3dprint/** - printable parts for the cabinet:
  - `simple_legs.blend` - Blender source for the simple legs
  - `simple_legs_leg.stl` - leg
  - `simple_legs_cap.stl` - leg cap
- **photos/** - build and demo photos:
  - `01-desk-setup.jpg` - cabinet next to the laptop during development
  - `02-matrix-top.jpg` - top view of the 241-LED ring matrix
  - `03-display-lens.jpg` - close-up of the round display lens
  - `04-cabinet-front.jpg` - front of the finished cabinet
  - `05-matrix-controls.jpg` - rings with encoder, play button, and display
  - `06-display-radial-sync.jpg` - display showing Radial Sync

## 4. Electronics

### Hardware
- ESP32 WROOM-32 / NODEMCU-ESP32 DEVKIT1 (30-pin)
- 241-LED circular WS2812 matrix
- 1.28\" IPS round TFT (GC9A01)
- Rotary encoder (CLK / DT / SW)
- Single play button
- Cheerful Electronics OPL2 Audio Board (YM3812) - **optional**
- Piezo buzzer / speaker
- SD card reader (SPI, shared bus with TFT)

### LED matrix
Outer → center: **60, 48, 40, 32, 24, 16, 12, 8, 1** (total 241).  
Classic Orbital timing mode is locked to the **60 / 40 / 24** rings.  
Obsession uses every ring except the single center LED.


### Display note (important)
The **GC9A01 is SPI-only**. It does not support I2C.

Many modules label the SPI pins as **SDA** and **SCL**, which makes them look like I2C devices. They are still SPI:
- **SDA** = SPI data (MOSI)
- **SCL** = SPI clock (SCK)

### Full pinout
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
| Encoder CLK | 34 | Input-only, needs external pull-up |
| Encoder DT | 33 | |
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
| TFT | 5 | - |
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

### Encoder debounce (recommended)

GPIO 34 and 35 are input-only and have no internal pull-ups. For reliable CLK / DT / SW:

- 10 kΩ pull-up to 3.3 V on each of A, B, and SW
- 10 kΩ series resistor on each line
- 1N4148 diode across each series resistor (cathode toward the encoder)
- 10 nF capacitor to GND on the MCU side of each line

This matches the classic RC + diode encoder filter.

## 5. Sketches

### Games (`games/`)
- **Arcade** (`games/Arcade/`) - all playable games in one sketch with a rotary-encoder menu. Encoder scrolls, button launches, encoder button returns to the menu.
- **Orbital** (`games/Orbital/`) - classic timing game on the 60/40/24 rings. A cursor spins; press the button when it lands on the target. Encoder reverses direction.
- **Obsession** (`games/Obsession/`) - timing game on every ring except the center. A colored comet spins; press when it hits the random planet. The planet takes your color. Reach the center to finish. Same scoring as Orbital. Comet color changes each new game. OPL2 sound effects.
- **RadialSync** (`games/RadialSync/`) - several rings move at once. Press when most of them are aligned on their targets. Encoder reverses one ring.
- **SequenceEcho** (`games/SequenceEcho/`) - watch a sequence of rings light up, then reproduce it by selecting the matching ring with the encoder and confirming with the button.
- **OrbitDefender** (`games/OrbitDefender/`) - threats drift inward from the outer rings. Aim a cursor with the encoder and fire with the button before they reach the center.
- **PhaseLock** (`games/PhaseLock/`) - rings spin at different speeds. Press when their relative phases line up. Encoder tweaks one ring’s speed.
- **ColorMemory** (`games/ColorMemory/`) - rings flash a color pattern. Remember the special ring, then select it with the encoder and confirm with the button.
- **GravityWell** (`games/GravityWell/`) - a particle orbits the outer ring. Timed button presses pull it inward; mistimed presses push it back. Encoder adjusts the timing window.

### Music (`music/`)
- **Jukebox** (`music/Jukebox/`) - plays `.VGM` and `.IMF` from the SD card root. The file is loaded into RAM so the shared SPI bus is free during playback.
  - Play button starts the track, and pauses / resumes it.
  - Rotary encoder (1 step per detent) stops the current track and advances to the next.
  - VGM waits are timed at 44100 Hz with 64-bit math, so long waits do not overflow and the tempo stays true.
  - Rings show the nine YM3812 channels, one per ring (center = channel 0, outer = channel 8). The f-number sweeps the full ring, each channel is rotated into a different quadrant, and a faint echo lights the opposite side.
  - Shared SPI with the TFT: both chip-selects are forced high and any open SPI transaction is ended before the card is touched. SD init retries on first power-up.
- **CatchyArcade** (`music/CatchyArcade/`) - short looping arcade theme.
- **ClassicArcade** (`music/ClassicArcade/`) - classic arcade style with a drums-like feel.
- **SciFiLead** (`music/SciFiLead/`) - sci-fi lead melody.
- **BossBattle** (`music/BossBattle/`) - heavier boss-battle theme.

### Misc (`misc/`)
- **Clock** (`misc/Clock/`) - analog clock on the rings, time from NTP over WiFi.
  - Outer ring: hour ticks + seconds (red)
  - Ring 1: ticks at 12 / 3 / 6 / 9
  - Ring 2: minutes (blue), fill at half brightness with a full-bright tip
  - Ring 3: hours (orange), single dot
  - Ticks: cyan
  - Encoder shifts the hue of all elements together
  - Play button cycles 5 brightness levels (10 / 25 / 40 / 70 / 110)
  - Date on the TFT as DD/MM/YYYY, local IP shown under the alarm line
  - Settings page stays up on the home WiFi at `http://<local-ip>`. WiFi save restarts; alarm Set applies immediately.
  - Alarm: hour/minute, on/off, and a tone (gong, short chime, ring, beep, siren) on the YM3812. Press the play button to stop it.
  - If WiFi is not set or fails, or you hold the play button for 3 s, the board opens hotspot **Orbital-Clock** (open) at http://192.168.4.1.

### Controls used by the game sketches
All game sketches share the same pinout (play button 32, encoder CLK 34 / DT 33 / SW 35). The encoder scrolls or steers in-game; the encoder switch returns to the menu. Exit is a short press on the encoder switch, not a long press on the play button. High scores are kept per game in Preferences and shown before each round. A short instruction stays on the TFT until the play button starts the round. Each game has its own win melody on the YM3812, with a buzzer fallback.

### Test (`test/`)
- **HardwareTest** (`test/HardwareTest/`) - cycles LEDs, shows button and encoder counts, and reports SD and YM3812 status. Play button and encoder switch use Button2; the encoder uses Rotary at 1 step per detent. Use this to verify the full hardware stack.
- **EncoderTest** (`test/EncoderTest/`) - shows the encoder count and raw CLK / DT / SW levels. Use this to check the encoder and the GPIO 34/35 pull-ups.

## 6. Libraries and status

### Libraries
- FastLED — WS2812 rings
- Adafruit GFX + Adafruit GC9A01A — round TFT
- SD / SPI — card access (Jukebox, HardwareTest)
- ArduinoOPL2 — optional YM3812, with startup detection and a buzzer fallback
- Preferences — high scores and Clock settings
- WiFi / WebServer / time — Clock setup page and NTP
- [Button2](https://github.com/LennartHennigs/Button2) by Lennart Hennigs — play button and encoder switch in Jukebox and HardwareTest
- [Rotary](https://github.com/KathiR/Rotary) by KAthiR — encoder in Jukebox and HardwareTest, 1 step per detent

Game sketches read the encoder directly. Jukebox and HardwareTest use Button2 + Rotary.

### Status
Standalone game sketches are playable for mechanic testing, with encoder-switch exit, per-game high scores, and YM3812 win melodies. The combined Arcade sketch is ready for multi-game testing. Clock, Jukebox, and the generated music sketches are in their own folders. Jukebox plays VGM/IMF with correct tempo and a full-ring channel visualizer. HardwareTest and Jukebox use Button2 and Rotary.
