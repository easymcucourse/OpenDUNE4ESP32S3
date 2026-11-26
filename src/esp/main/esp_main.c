/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file esp_main.c
 * OpenDUNE4ESP32S3 entry point.
 *
 * Mounts the game data partition, points OpenDUNE at it and runs the engine's main()
 * in its own task (64KB stack in internal RAM, pinned to core 1).
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"

#include "opendune_port.h"
#include "storage.h"

static const char *TAG = "opendune";

#define OPENDUNE_TASK_STACK  (64 * 1024)
#define OPENDUNE_TASK_PRIO   5
#define OPENDUNE_TASK_CORE   1

static void log_heap(const char *when)
{
	ESP_LOGI(TAG, "heap %s: internal %u free (largest %u), psram %u free (largest %u)",
	         when,
	         (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
	         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
	         (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
	         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

static void opendune_task(void *arg)
{
	char *argv[] = { "opendune", NULL };
	int ret;

	(void)arg;

	ESP_LOGI(TAG, "starting engine");
	ret = opendune_main(1, argv);
	ESP_LOGW(TAG, "engine returned %d", ret);
	log_heap("after engine");
	ESP_LOGI(TAG, "stack high water mark: %u bytes", (unsigned)uxTaskGetStackHighWaterMark(NULL));

	/* M5: return to a launcher instead */
	vTaskDelay(pdMS_TO_TICKS(3000));
	esp_restart();
}

void app_main(void)
{
	ESP_LOGI(TAG, "OpenDUNE4ESP32S3");
	log_heap("at boot");

	if (!storage_mount_data()) {
		ESP_LOGE(TAG, "no game data: build release/esp/gamedata.bin from gamesrc/ and flash it");
		return;
	}

	/* Upstream looks for opendune.ini and the save directory under $HOME:
	 *   $HOME/.config/opendune/opendune.ini, saves in $HOME/.config/opendune
	 * Game data itself is read from DUNE_DATA_DIR (/data). */
	setenv("HOME", STORAGE_DATA_MOUNT_POINT, 1);

	/* The stack must be in internal RAM: the engine writes savegames to the
	 * flash FAT partition, and flash erase/write freezes the caches, which
	 * ESP-IDF only allows from a task whose stack is not in PSRAM. */
	if (xTaskCreatePinnedToCoreWithCaps(opendune_task, "opendune", OPENDUNE_TASK_STACK, NULL,
	                                    OPENDUNE_TASK_PRIO, NULL, OPENDUNE_TASK_CORE,
	                                    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) != pdPASS) {
		ESP_LOGE(TAG, "failed to create engine task");
	}
}
