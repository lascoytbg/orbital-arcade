# Bill of Materials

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
