#!/usr/bin/env sh
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors
# Build the ESP32-S3 (ILI9341 board) firmware.
# Run inside an ESP-IDF 5.5 shell:  . /path/to/esp-idf/export.sh
# Options (env): BUILD_DIR=build_ili9341 CLEAN=1 NO_MERGE=1 NO_GAMEDATA=1
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
PROJECT_DIR="$ROOT/make/esp-ili9341"
RELEASE_DIR="$ROOT/release/esp"
BUILD_PATH="$PROJECT_DIR/${BUILD_DIR:-build_ili9341}"
FLASH_IMAGE="$RELEASE_DIR/flash_image_ILI9341.bin"

command -v idf.py >/dev/null 2>&1 || { echo "idf.py not found; source esp-idf/export.sh first" >&2; exit 1; }

if [ ! -f "$ROOT/refs/opendune/src/opendune.c" ]; then
    git -C "$ROOT" submodule update --init --recursive
fi

if [ "${CLEAN:-0}" = "1" ]; then
    rm -rf "$BUILD_PATH" "$PROJECT_DIR/sdkconfig"
fi

cd "$PROJECT_DIR"
idf.py -B "$BUILD_PATH" -D IDF_TARGET=esp32s3 build

mkdir -p "$RELEASE_DIR"
cp "$BUILD_PATH/bootloader/bootloader.bin" "$RELEASE_DIR/"
cp "$BUILD_PATH/partition_table/partition-table.bin" "$RELEASE_DIR/"
cp "$BUILD_PATH/opendune4esp32s3_ili9341.bin" "$RELEASE_DIR/"

if [ "${NO_MERGE:-0}" != "1" ]; then
    idf.py -B "$BUILD_PATH" merge-bin -o "$FLASH_IMAGE"
    echo "Merged image: $FLASH_IMAGE (flash at 0x0)"
fi

# Game data partition image (read-only FAT, no wear levelling: read through
# a memory mapping by the firmware) from gamesrc/.
# Copyrighted content: local use only, never publish gamedata.bin.
# Size must match the "gamedata" row of make/esp-ili9341/partitions.csv.
if [ "${NO_GAMEDATA:-0}" != "1" ]; then
    if [ -d "$ROOT/gamesrc" ]; then
        python "$IDF_PATH/components/fatfs/fatfsgen.py" "$ROOT/gamesrc" \
            --output_file "$RELEASE_DIR/gamedata.bin" \
            --partition_size $((0xA00000)) --sector_size 4096 --long_name_support
        echo "Game data image: $RELEASE_DIR/gamedata.bin (flash at 0x310000)"
    else
        echo "gamesrc/ not found: skipping gamedata.bin"
    fi
fi
