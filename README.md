# CYD Mode 7 Racer

Standalone firmware application for the ESP32 CYD-2432S024R (320x240 ILI9341, XPT2046 touch, microSD, original ESP32 Bluetooth).

This is **not a CYA2 package** and does not replace the ESP32 Launcher. Build output is an ESP32 application image named `.pio/build/cyd_2432s024r/firmware.bin`. Install it only with the Launcher's `serial_flasher.py` into a Launcher-managed application slot. Do not write it at address 0x0 and do not erase/repartition flash.

## Features

- Standalone full-screen Mode 7-style pseudo-3D driving game.
- On-device track editor: draw thick strokes to create roads, clear, and save tracks to microSD.
- Xbox Wireless controller support through Bluepad32 (original ESP32 Bluetooth Classic).
- Touchscreen controls when no controller is connected.
- Touch calibration saved in its own NVS namespace (`m7os`), separate from CYD-OS calibration.
- Default oval test track if no saved track exists.

## Hardware

Target: ESP32-2432S024R / CYD 2.4-inch clone, ILI9341 320x240, XPT2046 touch, microSD. Display/touch share SPI (SCLK 14, MISO 12, MOSI 13, TFT CS 15, touch CS 33, DC 2, backlight 27). SD uses CS 5, SCLK 18, MISO 19, MOSI 23.

## Build

Use Python 3.11 and PlatformIO 6.1.19:

```powershell
py -3.11 -m venv .venv
.\.venv\Scripts\python.exe -m pip install --upgrade pip
.\.venv\Scripts\python.exe -m pip install "platformio==6.1.19"
.\.venv\Scripts\python.exe -m platformio run -e cyd_2432s024r
```

The build bootstraps the pinned Bluepad32 Arduino/ESP-IDF template and display/touch components from GitHub during CMake configuration. A network connection is required for the first build.

Output: `.pio/build/cyd_2432s024r/firmware.bin`.

## Launcher installation

Use the Launcher-provided `serial_flasher.py` and its `flash firmware` command to install `firmware.bin` into a Launcher-managed app slot. The exact slot and install command depend on the Launcher's detected partition layout. Keep the Launcher partition and existing data partition intact.

## Controls

- Xbox controller: left stick steers; triggers accelerate/brake; Start returns to the game menu.
- Touch: on-screen left/right and accelerator/brake controls.
- Track editor: draw directly on the map; SAVE writes `/DATA/RACER.TRK` to the SD card.

## Status

Initial implementation is under active development. CI compilation and physical CYD/Launcher testing are required before treating a firmware image as ready to install.
