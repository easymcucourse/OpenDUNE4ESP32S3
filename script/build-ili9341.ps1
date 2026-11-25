# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors

param(
    [string]$BuildDir = "build_ili9341",
    [switch]$Clean,
    [switch]$NoMerge
)

# Build the ESP32-S3 (ILI9341 board) firmware.
# Run inside an ESP-IDF 5.5 shell, e.g.:
#   . 'C:\Espressif\frameworks\esp-idf-v5.5.1\export.ps1'
#   .\script\build-ili9341.ps1

$ErrorActionPreference = "Stop"

$Root       = [string](Resolve-Path (Join-Path $PSScriptRoot ".."))
$ProjectDir = Join-Path $Root "make\esp-ili9341"
$ReleaseDir = Join-Path $Root "release\esp"
$BuildPath  = Join-Path $ProjectDir $BuildDir
$FlashImage = Join-Path $ReleaseDir "flash_image_ILI9341.bin"

function Invoke-Checked {
    param([string]$Description, [scriptblock]$Command)
    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$Description failed with exit code $LASTEXITCODE"
    }
}

if (!(Get-Command idf.py -ErrorAction SilentlyContinue)) {
    throw "idf.py was not found. Run . 'C:\Espressif\frameworks\esp-idf-v5.5.1\export.ps1' first."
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
        Write-Host "Merged image: $FlashImage (flash at 0x0)"
    }
}
finally {
    Pop-Location
}
