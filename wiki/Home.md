# Orbital Arcade

![Arcade Obsession cabinet](https://github.com/lascoytbg/orbital-arcade/raw/main/construction/photos/04-cabinet-front.jpg)

ESP32 multi-mode arcade machine built around a **241-LED concentric WS2812 matrix** (rings: 60 / 48 / 40 / 32 / 24 / 16 / 12 / 8 / 1), a **1.28" round 240×240 GC9A01 TFT** on the right, a single play button, a rotary encoder on the left, and **YM3812 (OPL2)** audio.

The machine was built on-site at **Sofia Game Jam 2026** in 48 hours. The project is free to build under a Creative Commons license (CC BY 4.0).

**Repository:** https://github.com/lascoytbg/orbital-arcade

## Pages

- [[Bill of Materials]]
- [[Construction]]
- [[Electronics]]
- [[Sketches]]
- [[Libraries]]

## Status

Standalone game sketches are playable for mechanic testing, with encoder-switch exit, per-game high scores, and YM3812 win melodies. The combined Arcade sketch is ready for multi-game testing. Clock, Jukebox, and the generated music sketches are in their own folders. Jukebox plays VGM/IMF with correct tempo and a full-ring channel visualizer. HardwareTest and Jukebox use Button2 and Rotary.
