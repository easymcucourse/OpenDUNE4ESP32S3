# OpenDUNE4ESP32S3

Native port of [OpenDUNE](https://github.com/OpenDUNE/OpenDUNE) (the open-source Dune II engine) to the ESP32-S3.

> Status: **M0 skeleton**. The firmware builds and links, and the engine starts in its own task, but the LCD, input and audio drivers are still stubs. See [docs/porting-plan.md](docs/porting-plan.md).

## Hardware

Same board as [tiny386hen](https://github.com/easymcucourse/tiny386hen) (`make/esp-ili9341`):

- ESP32-S3, 16MB flash, 8MB octal PSRAM
- ILI9341 320x240 SPI LCD
- microSD card on SDMMC 4-bit (FAT32)
- I2S DAC/amplifier
- USB host for an HID mouse and keyboard

Pins are defined in [src/esp/main/board_ili9341.h](src/esp/main/board_ili9341.h).

## Game data

OpenDUNE is only the engine. You need the data files from **Dune II version 1.07 for DOS** (`DUNE.PAK`, `ENGLISH.PAK`, `ATRE.PAK`, …). This repository does not include or distribute them.

SD card layout:

```text
/DUNE2/                       <- Dune II 1.07 *.PAK files
/.config/opendune/            <- opendune.ini (optional) and savegames
```

## Repository layout

```text
refs/opendune/                upstream OpenDUNE (git submodule, unmodified)
src/esp/components/opendune/  engine as an ESP-IDF component
    overlay/                  upstream files with ESP changes (timer.c)
    port/                     ESP drivers: video_esp.c, dsp_esp.c, midi_esp.c, hooks
src/esp/main/                 app_main, SD card, board pins
make/esp-ili9341/             ESP-IDF project: CMake, sdkconfig defaults, partitions
script/                       build scripts
docs/                         porting plan
```

## Build

Requirements: ESP-IDF **v5.5.1**.

```sh
git submodule update --init --recursive
```

### Windows PowerShell

If ESP-IDF was installed with the Espressif Windows installer, initialize it with the installer script:

```powershell
. C:\Espressif\Initialize-Idf.ps1
```

`export.ps1` from the ESP-IDF directory also works, as long as it finds the Python environment the installer created. Then:

```powershell
.\script\build-ili9341.ps1
```

Options: `-Clean` (full rebuild), `-NoMerge` (skip the merged image).

### Linux / WSL / MSYS2

```sh
. /path/to/esp-idf/export.sh
./script/build-ili9341.sh
```

Options (environment variables): `CLEAN=1`, `NO_MERGE=1`.

### Output

```text
release/esp/bootloader.bin
release/esp/partition-table.bin
release/esp/opendune4esp32s3_ili9341.bin
release/esp/flash_image_ILI9341.bin    <- merged image, flash at 0x0
```

## Flash

```powershell
python -m esptool --chip esp32s3 -b 460800 write_flash 0x0 .\release\esp\flash_image_ILI9341.bin
```

## License

GPLv2, the same as OpenDUNE (see `refs/opendune/COPYING`). Dune II is © Westwood Studios / Electronic Arts.
