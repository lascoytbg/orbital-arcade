# Sketches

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
