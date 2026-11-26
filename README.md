# OpenDUNE4ESP32S3

Native port of [OpenDUNE](https://github.com/OpenDUNE/OpenDUNE) (the open-source Dune II engine) to the ESP32-S3.

> Status: **M0 skeleton**. On the board, the engine starts, loads the game data from flash and keeps running. The LCD, input and audio drivers are still stubs, so nothing shows on screen yet. See [docs/porting-plan.md](docs/porting-plan.md).

## Hardware

Same board as [tiny386hen](https://github.com/easymcucourse/tiny386hen) (`make/esp-ili9341`):

- ESP32-S3, 16MB flash, 8MB octal PSRAM
- ILI9341 320x240 SPI LCD
- microSD card on SDMMC 4-bit (not used by default: tiny386hen keeps a raw DOS disk on it)
- I2S DAC/amplifier
- USB host for an HID mouse and keyboard

Pins are defined in [src/esp/main/board_ili9341.h](src/esp/main/board_ili9341.h).

## Game data

OpenDUNE is only the engine. You need the data files from **Dune II version 1.07 for DOS** (`DUNE.PAK`, `ENGLISH.PAK`, `ATRE.PAK`, …). This repository does not include or distribute them.

Put the game files in `gamesrc/` at the repository root (git-ignored). The build packs them into `release/esp/gamedata.bin`, a FAT image for the 13MB `gamedata` flash partition at `0x310000`. On the board that partition is mounted at `/data`:

```text
/data/                        <- game files (*.PAK, *.VOC, *.WSA, ...)
/data/.config/opendune/       <- opendune.ini (optional), OPTIONS.CFG and savegames
```

`gamedata.bin` contains copyrighted game data. Keep it for local use and never publish it. The merged firmware image does not contain it.

## Repository layout

```text
refs/opendune/                upstream OpenDUNE (git submodule, unmodified)
src/esp/components/opendune/  engine as an ESP-IDF component
    overlay/                  upstream files with ESP changes (timer.c)
    port/                     ESP drivers: video_esp.c, dsp_esp.c, midi_esp.c, hooks
src/esp/main/                 app_main, storage (flash data partition / SD), board pins
make/esp-ili9341/             ESP-IDF project: CMake, sdkconfig defaults, partitions
script/                       build and flash scripts
docs/                         porting plan
copyright/                    third-party license texts and notes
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

Options: `-Clean` (full rebuild), `-NoMerge` (skip the merged image), `-NoGameData` (skip `gamedata.bin`).

### Linux / WSL / MSYS2

```sh
. /path/to/esp-idf/export.sh
./script/build-ili9341.sh
```

Options (environment variables): `CLEAN=1`, `NO_MERGE=1`, `NO_GAMEDATA=1`.

### Output

```text
release/esp/bootloader.bin
release/esp/partition-table.bin
release/esp/opendune4esp32s3_ili9341.bin
release/esp/flash_image_ILI9341.bin    <- merged image, flash at 0x0 (no game data)
release/esp/gamedata.bin               <- game data partition, flash at 0x310000 (local only)
```

## Flash

```powershell
.\script\flash-ili9341.ps1 -Port COM3
```

This writes the firmware and `gamedata.bin`. Writing `gamedata.bin` replaces the whole `/data` partition, savegames included. To update only the firmware and keep your saves, add `-NoGameData`.

## License

GPL-2.0, the same as OpenDUNE. See [LICENSE](LICENSE). Source files carry `SPDX-License-Identifier` headers.

Third-party components keep their own licenses. The component list, license texts, and notes on distributing firmware are in [copyright/README.zh-CN.md](copyright/README.zh-CN.md).

## Disclaimer

This is an independent, unofficial port. It is not affiliated with or endorsed by the OpenDUNE project, Westwood Studios, Electronic Arts, or the owners of the "Dune" trademarks. "Dune" and "Dune II" are trademarks of their respective owners and are used here only to describe compatibility.

Dune II game data is © Westwood Studios / Electronic Arts. Neither this repository nor any release firmware contains game data. Use data files from a copy of the game you own.
