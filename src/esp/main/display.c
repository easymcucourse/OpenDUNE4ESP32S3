/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file display.c
 * Pushes the engine's 320x200 8bpp frame to the LCD.
 *
 * OpenDUNE_Port_PresentFrame() runs in the game task: it only merges the
 * dirty rectangle into a pending one and wakes the display task. The display
 * task (core 0) converts the pending rectangle to RGB565 in bands of
 * DISPLAY_BAND_ROWS lines, ping-ponging two internal DMA buffers so the
 * conversion of one band overlaps the SPI transfer of the previous one.
 * The game never waits for the LCD; updates that arrive while a frame is
 * being sent are merged into the next one.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "opendune_port.h"
#include "lcd_ili9341.h"
#include "display.h"

static const char *TAG = "display";

#define FRAME_W            OPENDUNE_FRAME_WIDTH
#define FRAME_H            OPENDUNE_FRAME_HEIGHT
#define FRAME_X0           ((LCD_WIDTH - FRAME_W) / 2)   /* 0 */
#define FRAME_Y0           ((LCD_HEIGHT - FRAME_H) / 2)  /* 20: letterbox */
#define DISPLAY_BAND_ROWS  40
#define DISPLAY_BAND_BYTES (LCD_WIDTH * DISPLAY_BAND_ROWS * 2)
#define DISPLAY_TASK_CORE  0
#define DISPLAY_TASK_PRIO  4

static uint16_t *s_band[2];
static TaskHandle_t s_task = NULL;

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static struct {
	bool dirty;
	int left, top, right, bottom;
	const uint8_t *fb;
	const uint16_t *pal;
} s_pending;

/* statistics */
static uint32_t s_frames = 0;
static uint64_t s_pixels = 0;
static int64_t s_busy_us = 0;

static void display_fill_black(void)
{
	int y, inflight = 0, i = 0;

	memset(s_band[0], 0, DISPLAY_BAND_BYTES);
	memset(s_band[1], 0, DISPLAY_BAND_BYTES);
	for (y = 0; y < LCD_HEIGHT; y += DISPLAY_BAND_ROWS) {
		int rows = (LCD_HEIGHT - y) < DISPLAY_BAND_ROWS ? (LCD_HEIGHT - y) : DISPLAY_BAND_ROWS;
		if (inflight == 2) { lcd_wait_flush_done(); inflight--; }
		lcd_draw(0, y, LCD_WIDTH, y + rows, s_band[i]);
		inflight++;
		i ^= 1;
	}
	while (inflight-- > 0) lcd_wait_flush_done();
}

/* Convert and send rows [top, bottom) x columns [left, right) of the frame */
static void display_push(const uint8_t *fb, const uint16_t *pal, int left, int top, int right, int bottom)
{
	const int w = right - left;
	int rows_per_band = DISPLAY_BAND_BYTES / (w * 2);
	int y, inflight = 0, i = 0;

	if (rows_per_band > DISPLAY_BAND_ROWS) rows_per_band = DISPLAY_BAND_ROWS;

	for (y = top; y < bottom; y += rows_per_band) {
		const int rows = (bottom - y) < rows_per_band ? (bottom - y) : rows_per_band;
		uint16_t *dst;
		int r;

		/* reuse a buffer only once its previous transfer is done */
		if (inflight == 2) { lcd_wait_flush_done(); inflight--; }

		dst = s_band[i];
		for (r = 0; r < rows; r++) {
			const uint8_t *src = fb + (y + r) * FRAME_W + left;
			int x;
			for (x = 0; x < w; x++) dst[x] = pal[src[x]];
			dst += w;
		}

		lcd_draw(FRAME_X0 + left, FRAME_Y0 + y, FRAME_X0 + right, FRAME_Y0 + y + rows, s_band[i]);
		inflight++;
		i ^= 1;
	}
	while (inflight-- > 0) lcd_wait_flush_done();

	s_pixels += (uint64_t)w * (bottom - top);
}

static void display_task(void *arg)
{
	int64_t last_report = esp_timer_get_time();

	(void)arg;

	display_fill_black();

	for (;;) {
		bool dirty;
		int left, top, right, bottom;
		const uint8_t *fb;
		const uint16_t *pal;
		int64_t t0;

		ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));

		taskENTER_CRITICAL(&s_lock);
		dirty = s_pending.dirty;
		left = s_pending.left; top = s_pending.top;
		right = s_pending.right; bottom = s_pending.bottom;
		fb = s_pending.fb; pal = s_pending.pal;
		s_pending.dirty = false;
		taskEXIT_CRITICAL(&s_lock);

		if (dirty) {
			t0 = esp_timer_get_time();
			display_push(fb, pal, left, top, right, bottom);
			s_busy_us += esp_timer_get_time() - t0;
			s_frames++;
		}

		if (esp_timer_get_time() - last_report >= 5000000) {
			int64_t now = esp_timer_get_time();
			ESP_LOGI(TAG, "%lu updates, %llu kpixel, LCD busy %lld%% (last 5s)",
			         (unsigned long)s_frames, s_pixels / 1000,
			         s_busy_us * 100 / (now - last_report));
			s_frames = 0; s_pixels = 0; s_busy_us = 0;
			last_report = now;
		}
	}
}

bool display_init(void)
{
	if (!lcd_init(DISPLAY_BAND_BYTES)) return false;

	s_band[0] = heap_caps_malloc(DISPLAY_BAND_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
	s_band[1] = heap_caps_malloc(DISPLAY_BAND_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
	if (s_band[0] == NULL || s_band[1] == NULL) {
		ESP_LOGE(TAG, "cannot allocate 2x%d bytes of DMA memory", DISPLAY_BAND_BYTES);
		return false;
	}

	if (xTaskCreatePinnedToCore(display_task, "display", 4096, NULL, DISPLAY_TASK_PRIO,
	                            &s_task, DISPLAY_TASK_CORE) != pdPASS) {
		ESP_LOGE(TAG, "cannot create display task");
		return false;
	}
	return true;
}

/* Engine hook (game task): merge the dirty rectangle and wake the display task */
void OpenDUNE_Port_PresentFrame(const uint8 *fb, const uint16 *pal565,
                                int left, int top, int right, int bottom)
{
	if (s_task == NULL) return;

	taskENTER_CRITICAL(&s_lock);
	if (s_pending.dirty) {
		if (left < s_pending.left) s_pending.left = left;
		if (top < s_pending.top) s_pending.top = top;
		if (right > s_pending.right) s_pending.right = right;
		if (bottom > s_pending.bottom) s_pending.bottom = bottom;
	} else {
		s_pending.left = left; s_pending.top = top;
		s_pending.right = right; s_pending.bottom = bottom;
		s_pending.dirty = true;
	}
	s_pending.fb = fb;
	s_pending.pal = pal565;
	taskEXIT_CRITICAL(&s_lock);

	xTaskNotifyGive(s_task);
}
