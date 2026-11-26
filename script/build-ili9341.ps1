# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors

param(
    [string]$BuildDir = "build_ili9341",
    [switch]$Clean,
    [switch]$NoMerge,
    [switch]$NoGameData
)

# Build the ESP32-S3 (ILI9341 board) firmware, and (if gamesrc/ exists)
# the game data partition image release/esp/gamedata.bin.
# Run inside an ESP-IDF 5.5 shell, e.g.:
#   . C:\Espressif\Initialize-Idf.ps1
#   .\script\build-ili9341.ps1

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "common.ps1")

$BuildPath = Join-Path $ProjectDir $BuildDir

if (!(Get-Command idf.py -ErrorAction SilentlyContinue)) {
    throw "idf.py was not found. Run . C:\Espressif\Initialize-Idf.ps1 first."
}

if (!(Test-Path (Join-Path $Root "refs\opendune\src\opendune.c"))) {
    Write-Host "Initializing submodules..."
    Invoke-Checked "git submodule update" { git -C $Root submodule update --init --recursive }
}

if ($Clean -and (Test-Path $BuildPath)) {
    Write-Host "Removing $BuildPath"
    Remove-Item -Recurse -Force $BuildPath
    $SdkConfig = Join-Path $ProjectDir "sdkconfig"
    if (Test-Path $SdkConfig) { Remove-Item -Force $SdkConfig }
}

Push-Location $ProjectDir
try {
    Invoke-Checked "idf.py build" { idf.py -B $BuildPath -D IDF_TARGET=esp32s3 build }

    New-Item -ItemType Directory -Force $ReleaseDir | Out-Null
    Copy-Item (Join-Path $BuildPath "bootloader\bootloader.bin") $ReleaseDir -Force
    Copy-Item (Join-Path $BuildPath "partition_table\partition-table.bin") $ReleaseDir -Force
    Copy-Item (Join-Path $BuildPath "opendune4esp32s3_ili9341.bin") $ReleaseDir -Force

    if (!$NoMerge) {
        Invoke-Checked "idf.py merge-bin" { idf.py -B $BuildPath merge-bin -o $FlashImage }
        Write-Host "Merged image: $FlashImage (flash at 0x0, no game data)"
    }
}
finally {
    Pop-Location
}

# Game data partition image (read-only FAT, no wear levelling: read through
# a memory mapping by the firmware). Copyrighted content:
# local use only, never publish gamedata.bin.
if (!$NoGameData) {
    if (Test-Path $GameSrcDir) {
        $python = Get-IdfPython
        $fatfsgen = Join-Path $env:IDF_PATH "components\fatfs\fatfsgen.py"
        Invoke-Checked "fatfsgen" {
            & $python $fatfsgen $GameSrcDir --output_file $GameData `
                --partition_size $GameDataSize --sector_size 4096 --long_name_support
        }
        Write-Host ("Game data image: {0} (flash at 0x{1:X})" -f $GameData, $GameDataOffset)
    } else {
        Write-Host "gamesrc/ not found: skipping gamedata.bin (put the Dune II 1.07 files there)"
    }
}
