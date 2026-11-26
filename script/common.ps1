# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors
#
# Shared settings for build-ili9341.ps1 / flash-ili9341.ps1 (dot-sourced).

$Root       = [string](Resolve-Path (Join-Path $PSScriptRoot ".."))
$ProjectDir = Join-Path $Root "make\esp-ili9341"
$ReleaseDir = Join-Path $Root "release\esp"
$FlashImage = Join-Path $ReleaseDir "flash_image_ILI9341.bin"
$GameSrcDir = Join-Path $Root "gamesrc"
$GameData   = Join-Path $ReleaseDir "gamedata.bin"

# Must match the "gamedata" row of make/esp-ili9341/partitions.csv
$GameDataOffset = 0x310000
$GameDataSize   = 0xA00000

function Invoke-Checked {
    param([string]$Description, [scriptblock]$Command)
    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$Description failed with exit code $LASTEXITCODE"
    }
}

# Python of the active ESP-IDF environment (export.ps1 or the installer's Initialize-Idf.ps1)
function Get-IdfPython {
    $candidates = @()
    if (Get-Variable -Name PythonCommand -Scope Global -ErrorAction SilentlyContinue) {
        $candidates += (Get-Variable -Name PythonCommand -Scope Global).Value
    }
    if ($env:IDF_PYTHON_ENV_PATH) {
        $candidates += (Join-Path $env:IDF_PYTHON_ENV_PATH "Scripts\python.exe")
    }
    $py = Get-Command python -ErrorAction SilentlyContinue
    if ($py) { $candidates += $py.Source }
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { return $c }
    }
    throw "ESP-IDF Python not found. Run . C:\Espressif\Initialize-Idf.ps1 first."
}
