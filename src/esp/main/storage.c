/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file storage.c
 * SD card (SDMMC 4-bit) mount at /sdcard, pins from board_*.h.
 * Same wiring as the tiny386hen reference board.
 */

#include <stdbool.h>

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"

#include "storage.h"

static const char *TAG = "storage";

bool storage_init(void)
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

	ret = esp_vfs_fat_sdmmc_mount(STORAGE_MOUNT_POINT, &host, &slot, &mount_config, &card);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "mount failed: %s", esp_err_to_name(ret));
		return false;
	}

	sdmmc_card_print_info(stdout, card);
	ESP_LOGI(TAG, "mounted at %s", STORAGE_MOUNT_POINT);
	return true;
}
