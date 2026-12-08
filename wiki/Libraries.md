# Libraries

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
