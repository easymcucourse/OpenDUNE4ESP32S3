/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file storage.c
 * Game data / savegame storage (see storage.h for the layout and why the
 * game data is read through a memory mapping).
 */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <dirent.h>

#include "esp_log.h"
#include "esp_partition.h"
#include "esp_vfs_fat.h"
#include "diskio_impl.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "wear_levelling.h"

#include "storage.h"

static const char *TAG = "storage";

/* ---- /data: read-only FAT image, sectors copied from the mmapped partition ---- */

#define DATA_SECTOR_SIZE 4096   /* must match fatfsgen.py --sector_size */

static const uint8_t *s_data_map = NULL;
static size_t s_data_size = 0;
static esp_partition_mmap_handle_t s_data_map_handle;

static DSTATUS mmap_disk_initialize(BYTE pdrv)
{
	(void)pdrv;
	return 0;
}

static DSTATUS mmap_disk_status(BYTE pdrv)
{
	(void)pdrv;
	return 0;
}

static DRESULT mmap_disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	size_t offset = (size_t)sector * DATA_SECTOR_SIZE;
	size_t len = (size_t)count * DATA_SECTOR_SIZE;

	(void)pdrv;
	if (offset + len > s_data_size) return RES_PARERR;
	memcpy(buff, s_data_map + offset, len);
	return RES_OK;
}

static DRESULT mmap_disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	(void)pdrv; (void)buff; (void)sector; (void)count;
	return RES_WRPRT;
}

static DRESULT mmap_disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
	(void)pdrv;
	switch (cmd) {
	case CTRL_SYNC:
		return RES_OK;
	case GET_SECTOR_COUNT:
		*(LBA_t *)buff = (LBA_t)(s_data_size / DATA_SECTOR_SIZE);
		return RES_OK;
	case GET_SECTOR_SIZE:
		*(WORD *)buff = DATA_SECTOR_SIZE;
		return RES_OK;
	case GET_BLOCK_SIZE:
		*(DWORD *)buff = 1;
		return RES_OK;
	default:
		return RES_ERROR;
	}
}

static const ff_diskio_impl_t s_mmap_diskio = {
	.init = mmap_disk_initialize,
	.status = mmap_disk_status,
	.read = mmap_disk_read,
	.write = mmap_disk_write,
	.ioctl = mmap_disk_ioctl,
};

static void log_dir(const char *path)
{
	uint64_t total = 0, free_bytes = 0;
	DIR *dir = opendir(path);
	int count = 0;

	if (dir != NULL) {
		while (readdir(dir) != NULL) count++;
		closedir(dir);
	}
	esp_vfs_fat_info(path, &total, &free_bytes);
	ESP_LOGI(TAG, "%s mounted: %d entries, %llu KB total, %llu KB free",
	         path, count, total / 1024, free_bytes / 1024);
}

bool storage_mount_data(void)
{
	const esp_partition_t *part;
	const void *map;
	esp_err_t ret;
	BYTE pdrv = 0xFF;
	char drv[3];
	FATFS *fs = NULL;
	FRESULT fres;

	part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, STORAGE_DATA_PARTITION);
	if (part == NULL) {
		ESP_LOGE(TAG, "partition '%s' not found", STORAGE_DATA_PARTITION);
		return false;
	}

	ret = esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA, &map, &s_data_map_handle);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "mmap of '%s' (%u KB) failed: %s", STORAGE_DATA_PARTITION,
		         (unsigned)(part->size / 1024), esp_err_to_name(ret));
		return false;
	}
	s_data_map = map;
	s_data_size = part->size;

	if (ff_diskio_get_drive(&pdrv) != ESP_OK) {
		ESP_LOGE(TAG, "no free FATFS drive");
		return false;
	}
	ff_diskio_register(pdrv, &s_mmap_diskio);
	drv[0] = (char)('0' + pdrv);
	drv[1] = ':';
	drv[2] = '\0';

	esp_vfs_fat_conf_t conf = {
		.base_path = STORAGE_DATA_MOUNT_POINT,
		.fat_drive = drv,
		.max_files = 8,
	};
	ret = esp_vfs_fat_register_cfg(&conf, &fs);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "VFS register failed: %s", esp_err_to_name(ret));
		ff_diskio_unregister(pdrv);
		return false;
	}

	fres = f_mount(fs, drv, 1);
	if (fres != FR_OK) {
		ESP_LOGE(TAG, "mount of '%s' failed (FRESULT %d): was gamedata.bin flashed?",
		         STORAGE_DATA_PARTITION, (int)fres);
		esp_vfs_fat_unregister_path(STORAGE_DATA_MOUNT_POINT);
		ff_diskio_unregister(pdrv);
		return false;
	}

	log_dir(STORAGE_DATA_MOUNT_POINT);
	return true;
}

/* ---- /save: wear-levelled FAT, read/write ---- */

static wl_handle_t s_save_wl = WL_INVALID_HANDLE;

bool storage_mount_save(void)
{
	const esp_vfs_fat_mount_config_t mount_config = {
		.format_if_mount_failed = true,   /* own partition: empty on first boot */
		.max_files = 4,
		.allocation_unit_size = 4096,
	};
	esp_err_t ret;

	ret = esp_vfs_fat_spiflash_mount_rw_wl(STORAGE_SAVE_MOUNT_POINT, STORAGE_SAVE_PARTITION,
	                                       &mount_config, &s_save_wl);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "mount of '%s' failed: %s", STORAGE_SAVE_PARTITION, esp_err_to_name(ret));
		return false;
	}
	log_dir(STORAGE_SAVE_MOUNT_POINT);
	return true;
}

/* ---- SD card (optional) ---- */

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
