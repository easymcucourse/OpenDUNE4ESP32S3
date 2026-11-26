/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/** @file storage.h Game data / savegame storage. */

#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>

/** Flash FAT partition with the game data and savegames */
#define STORAGE_DATA_MOUNT_POINT  "/data"
#define STORAGE_DATA_PARTITION    "gamedata"

/** SD card mount point (not used by default, see storage_mount_sdcard) */
#define STORAGE_SD_MOUNT_POINT    "/sdcard"

/** Mount the wear-levelled FAT "gamedata" partition at /data (read/write). */
bool storage_mount_data(void);

/**
 * Mount a FAT32 SD card at /sdcard (SDMMC 4-bit). Not called by default:
 * on the reference board the card holds tiny386hen's raw DOS disk image.
 */
bool storage_mount_sdcard(void);

#endif /* STORAGE_H */
