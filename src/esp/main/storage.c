/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file storage.c
 * Game data / savegame storage:
 *  - flash FAT partition "gamedata" at /data (default)
 *  - SD card (SDMMC 4-bit) at /sdcard, pins from board_*.h (optional)
 */

#include <stdbool.h>
#include <stdio.h>
#include <dirent.h>

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "wear_levelling.h"

#include "storage.h"

static const char *TAG = "storage";

static wl_handle_t s_wl_handle = WL_INVALID_HANDLE;

bool storage_mount_data(void)
{
	const esp_vfs_fat_mount_config_t mount_config = {
		.format_if_mount_failed = false,
		.max_files = 8,
		.allocation_unit_size = 4096,
	};
	esp_err_t ret;
	uint64_t total = 0, free_bytes = 0;
	DIR *dir;
	int count = 0;

	ret = esp_vfs_fat_spiflash_mount_rw_wl(STORAGE_DATA_MOUNT_POINT, STORAGE_DATA_PARTITION,
	                                       &mount_config, &s_wl_handle);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "mount of partition '%s' failed: %s (was gamedata.bin flashed?)",
		         STORAGE_DATA_PARTITION, esp_err_to_name(ret));
		return false;
	}

	dir = opendir(STORAGE_DATA_MOUNT_POINT);
	if (dir != NULL) {
		while (readdir(dir) != NULL) count++;
		closedir(dir);
	}
	esp_vfs_fat_info(STORAGE_DATA_MOUNT_POINT, &total, &free_bytes);
	ESP_LOGI(TAG, "%s mounted: %d entries, %llu KB total, %llu KB free",
	         STORAGE_DATA_MOUNT_POINT, count, total / 1024, free_bytes / 1024);
	return true;
}

bool storage_mount_sdcard(void)
{
	esp_vfs_fat_sdmmc_mount_config_t mount_config = {
		.format_if_mount_failed = false,
		.max_files = 8,
		.allocation_unit_size = 16 * 1024,
	};
	sdmmc_host_t host = SDMMC_HOST_DEFAULT();
	sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
	sdmmc_card_t *card = NULL;
	esp_err_t ret;

	host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;

	slot.width = 4;
	slot.clk = SD_CLK;
	slot.cmd = SD_CMD;
	slot.d0 = SD_D0;
	slot.d1 = SD_D1;
	slot.d2 = SD_D2;
	slot.d3 = SD_D3;
	slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

	ret = esp_vfs_fat_sdmmc_mount(STORAGE_SD_MOUNT_POINT, &host, &slot, &mount_config, &card);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "SD mount failed: %s", esp_err_to_name(ret));
		return false;
	}

	sdmmc_card_print_info(stdout, card);
	ESP_LOGI(TAG, "SD card mounted at %s", STORAGE_SD_MOUNT_POINT);
	return true;
}
