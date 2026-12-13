# PixelRoot32 Game Shell — Waveshare ESP32-S3-Touch-AMOLED-1.8 & macOS Native

A PlatformIO starter shell for [PixelRoot32-Game-Engine](https://github.com/PixelRoot32-Game-Engine/PixelRoot32-Game-Engine) targeting:

- **macOS Native (`native`)** via SDL2 (display, mouse-to-touch, keyboard, and 8-voice APU audio)
- **Waveshare ESP32-S3-Touch-AMOLED-1.8 (`esp32s3_amoled` / `esp32s3_amoled_v2`)** with QSPI AMOLED display, capacitive touch, AXP2101 PMU, and TCA9554 IO expander

## Project Layout

```
├── platformio.ini                     # native (macOS SDL2), esp32s3_amoled (V1), esp32s3_amoled_v2 (V2)
├── scripts/platformio_native_sdl2.py  # Auto-resolves Homebrew SDL2 paths on macOS
├── include/board/WaveshareAmoled18Pins.h
└── src/
    ├── main.cpp                       # Platform selector
    ├── platforms/
    │   ├── native_app.h               # macOS SDL2 + AudioBackend bootstrap
    │   └── esp32s3_amoled_app.h       # ESP32-S3 AMOLED + Touch bootstrap
    ├── drivers/esp32/
    │   ├── BoardHardware.{h,cpp}      # I2C, AXP2101 PMU, TCA9554 reset/power sequencing
    │   ├── AmoledDisplaySurface.{h,cpp} # PixelRoot32 BaseDrawSurface for SH8601 / CO5300
    │   ├── AmoledTouchDriver.{h,cpp}  # Auto-detecting FT3168 (0x38) / CST820 (0x15) touch reader
    │   └── WaveshareAudioBackend.{h,cpp} # ES8311 I2S audio output
    └── game/
        ├── DinoSprites.h              # Compact embedded walking/crawling/flying/swimming animation frames
        ├── EnemySprites.h             # Embedded Pterodactyl and Megalodon animation frames
        ├── TrexSprites.h              # Embedded T-rex obstacle animation frames
        ├── GameMusic.h                # Looping land, air, and sea chiptune themes
        ├── sprites/                    # Source dinosaur, enemy, and T-rex sprite sheets
        └── GameShellScene.{h,cpp}     # Landscape dinosaur side-scroller
```

## Prerequisites (macOS)

```bash
brew install sdl2 platformio
```

## Build & Run

### macOS Native Simulation
```bash
pio run -e native
.pio/build/native/program
```
Or run directly via PlatformIO:
```bash
pio run -e native -t exec
```
Controls in native mode:
- **Mouse click / tap**: Start or restart
- **Space**: Jump
- **Right Shift**: Crouch and slow down
- **Enter**: Restart after a collision

### Waveshare ESP32-S3-Touch-AMOLED-1.8
- **V1 hardware (SH8601 + FT3168)**:
  ```bash
  pio run -e esp32s3_amoled
  pio run -e esp32s3_amoled -t upload
  pio device monitor -b 115200
  ```
- **V2 hardware (CO5300 + CST820)**:
  ```bash
  pio run -e esp32s3_amoled_v2 -t upload
  ```

## Resolution & Orientation

By default `LOGICAL_WIDTH=184` and `LOGICAL_HEIGHT=224`:
- `DISPLAY_ROTATION=1` turns the portrait panel into landscape. The engine exposes a 224×184 logical playfield after rotation.
- On **ESP32-S3**, `AmoledDisplaySurface` scales 2x cleanly onto the rotated 448×368 AMOLED while keeping the logical RGB565 framebuffer (~80.5 KB) in fast internal SRAM.
- On **macOS**, SDL renders the effective 224×184 landscape dimensions directly, without rotating the already-landscape framebuffer again.
- For full 1:1 panel resolution, set `LOGICAL_WIDTH=368` and `LOGICAL_HEIGHT=448` in `platformio.ini` `[base]` (allocates 322 KB in PSRAM on ESP32-S3).
- Use `DISPLAY_ROTATION=3` instead to select the opposite landscape direction.

## Game Controls

- **Touch / mouse tap**: Start or restart the game
- **AUDIO button (top-left)**: Open the paused audio settings; adjust Music and SFX independently in 10% steps, then tap Done
- On Waveshare, Music/SFX volume and the best score persist in flash; the best score appears on the title and game-over screens.
- On Waveshare, a battery icon and percentage appear in the top bar and refresh every 10 seconds.
- **Waveshare left BOOT button / Space**: Jump (hold longer to jump higher)
- Hold jump to clear ground-level T-rex obstacles.
- **Waveshare right PWR button / Right Shift**: Crouch (the dinosaur and scrolling world slow down; crawl under low Pterodactyls, but standing collides with them); descend while flying or swimming
- The soundtrack changes between land, air, and sea themes. Jumping, crawling, clearing an obstacle, and collisions have sound effects.
- At every 321-point score milestone, a randomly chosen cloud or puddle portal appears.
- Hold jump to land on the low special cloud, then jump again to take flight.
- While flying, hold BOOT / Space to rise and PWR / Right Shift to descend around Pterodactyls; fly off the bottom to return to the ground.
- Pterodactyls and Megalodons use animated frames from `src/game/sprites/enemies.png`.
- T-rexes move at 1.5x the dinosaur's current running speed; Pterodactyls fly at 2x.
- Ground hazards are randomly selected; airborne and underwater enemies appear at varied heights and randomized intervals.
- Walk into the puddle portal while crouching to swim. Hold BOOT / Space to swim up and PWR / Right Shift to swim down around Megalodon; swim off the top to return to land.
- Blue wave lines undulate at varying wavelengths and scroll through the sea background.
- **Enter**: Restart after a collision
- Running speed gradually increases while the dinosaur survives.

## Hardware Pinout (`WaveshareAmoled18Pins.h`)

| Peripheral | Interface | Pins / I2C Address |
|---|---|---|
| AMOLED (SH8601 / CO5300) | QSPI | `CS=12`, `SCLK=11`, `D0..D3=4,5,6,7`, `RST=TCA9554 EXIO0`, `PWR=EXIO1` |
| Touch (FT3168 / CST820) | I2C | `SDA=15`, `SCL=14`, `INT=21`, `RST=TCA9554 EXIO2`, `0x38` (V1) / `0x15` (V2) |
| PMU (AXP2101) | I2C | `0x34` |
| IO Expander (TCA9554) | I2C | `0x20` |
| Buttons | GPIO / PMU | Left BOOT (`GPIO 0`) jumps; hold right PWR to crouch |
