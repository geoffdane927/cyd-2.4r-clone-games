# Install through ESP32 Launcher

This project produces an ESP32 application image. It is not a CYA2 package.

1. Build the project with PlatformIO.
2. Locate `.pio/build/cyd_2432s024r/firmware.bin`.
3. Connect the CYD by USB and open the existing ESP32 Launcher.
4. Use the Launcher's `flash firmware` command and its `serial_flasher.py` helper to install the image into a Launcher-managed application slot.
5. Select the Mode 7 Racer slot in Launcher to start it.

Do not use esptool to write this image at 0x0. Do not erase the whole flash, change the partition table, or erase the Launcher's DATA/spiffs partition. The Launcher owns the slot addresses and validates the target slot.

The app stores its own touch calibration in NVS namespace `m7os`, so it does not overwrite the CYA2 OS calibration namespace. Track data is stored on the SD card at `/DATA/RACER.TRK`.
