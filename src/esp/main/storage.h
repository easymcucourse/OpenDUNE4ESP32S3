/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/** @file storage.h Game data / savegame storage. */

#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>

/**
 * Game data: read-only FAT image in the "gamedata" partition, mounted at
 * /data and read through a memory mapping of the partition.
 *
 * Why memory-mapped: esp_partition_read()/esp_flash_read() disable the
 * caches for every read, which stalls everything not in internal RAM --
 * including the USB host interrupt handler. While the engine loads data,
 * that made USB transfers fail (a hub behind the root port was then
 * dropped, taking the mouse with it). Reads through the cache mapping do
 * not stall anything.
 */
#define STORAGE_DATA_MOUNT_POINT  "/data"
#define STORAGE_DATA_PARTITION    "gamedata"

/**
 * Savegames, dune.cfg, OPTIONS.CFG: small wear-levelled FAT partition
 * "savedata" mounted read/write at /save (formatted on first use).
 * Writes still stall the caches briefly, but only when the game saves.
 */
#define STORAGE_SAVE_MOUNT_POINT  "/save"
#define STORAGE_SAVE_PARTITION    "savedata"

/** SD card mount point (not used by default, see storage_mount_sdcard) */
#define STORAGE_SD_MOUNT_POINT    "/sdcard"

/** Mount the game data image (read-only, memory-mapped) at /data. */
bool storage_mount_data(void);

/** Mount (formatting if needed) the savegame partition at /save. */
bool storage_mount_save(void);

/**
 * Mount a FAT32 SD card at /sdcard (SDMMC 4-bit). Not called by default:
 * on the reference board the card holds tiny386hen's raw DOS disk image.
 */
bool storage_mount_sdcard(void);

#endif /* STORAGE_H */
