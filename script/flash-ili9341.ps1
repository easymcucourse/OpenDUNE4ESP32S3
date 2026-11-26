# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors

param(
    [Parameter(Mandatory = $true)][string]$Port,
    [int]$Baud = 921600,
    [switch]$NoGameData
)

# Flash the merged firmware image, plus release/esp/gamedata.bin unless
# -NoGameData is given. Flashing gamedata.bin replaces the whole /data
# partition, including savegames; use -NoGameData to keep them.
#   .\script\flash-ili9341.ps1 -Port COM3

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "common.ps1")

if (!(Test-Path $FlashImage)) {
    throw "$FlashImage not found. Run .\script\build-ili9341.ps1 first."
}

$images = @("0x0", $FlashImage)
if (!$NoGameData) {
    if (!(Test-Path $GameData)) {
        throw "$GameData not found. Put the game files in gamesrc\ and rebuild, or pass -NoGameData."
    }
    $images += @(("0x{0:X}" -f $GameDataOffset), $GameData)
}

$python = Get-IdfPython
Invoke-Checked "esptool write_flash" {
    & $python -m esptool --chip esp32s3 -p $Port -b $Baud --before default_reset --after hard_reset `
        write_flash @images
}
