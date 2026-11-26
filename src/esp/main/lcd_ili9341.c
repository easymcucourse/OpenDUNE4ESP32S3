/* SPDX-License-Identifier: GPL-2.0-only AND BSD-3-Clause */
/*
 * ILI9341 SPI panel driver.
 *
 * Derived from tiny386hen src/esp/main/lcd_ili9341.c
 *   (https://github.com/easymcucourse/tiny386hen)
 *   Copyright (c) 2024-2025, Chunhui He. BSD-3-Clause, see
 *   copyright/TINY386HEN-LICENSE.txt.
 * Modifications Copyright (C) 2026 OpenDUNE4ESP32S3 contributors, GPL-2.0-only:
 *   panel setup split out of tiny386hen's vga_task (no splash/VM logic),
 *   counting semaphore for multiple in-flight transfers.
 */

#include <stdio.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_ili9341.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "lcd_ili9341.h"

static const char *TAG = "lcd_ili9341";

static esp_lcd_panel_handle_t s_panel = NULL;
static SemaphoreHandle_t s_flush_done = NULL;

static bool lcd_color_trans_done(esp_lcd_panel_io_handle_t panel_io,
                                 esp_lcd_panel_io_event_data_t *edata,
                                 void *user_ctx)
{
	BaseType_t task_woken = pdFALSE;

	(void)panel_io;
	(void)edata;
	(void)user_ctx;
	xSemaphoreGiveFromISR(s_flush_done, &task_woken);
	return task_woken == pdTRUE;
}

bool lcd_init(int max_band_bytes)
{
	esp_lcd_panel_io_handle_t io_handle = NULL;

	ESP_LOGI(TAG, "init ILI9341 %dx%d, SPI %d MHz", LCD_WIDTH, LCD_HEIGHT, LCD_SPI_CLK_HZ / 1000000);

#if LCD_SPI_BL >= 0
	{
		gpio_config_t blk_cfg = {
			.pin_bit_mask = 1ULL << LCD_SPI_BL,
			.mode = GPIO_MODE_OUTPUT,
		};
		ESP_ERROR_CHECK(gpio_config(&blk_cfg));
		gpio_set_level(LCD_SPI_BL, 1);
	}
#endif

	spi_bus_config_t bus_cfg = {
		.sclk_io_num = LCD_SPI_SCLK,
		.mosi_io_num = LCD_SPI_MOSI,
		.miso_io_num = LCD_SPI_MISO,
		.quadwp_io_num = -1,
		.quadhd_io_num = -1,
		.max_transfer_sz = max_band_bytes,
	};
	ESP_ERROR_CHECK(spi_bus_initialize(LCD_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO));

	s_flush_done = xSemaphoreCreateCounting(16, 0);
	if (s_flush_done == NULL) return false;

	esp_lcd_panel_io_spi_config_t io_cfg = {
		.dc_gpio_num = LCD_SPI_DC,
		.cs_gpio_num = LCD_SPI_CS,
		.pclk_hz = LCD_SPI_CLK_HZ,
		.lcd_cmd_bits = 8,
		.lcd_param_bits = 8,
		.spi_mode = 0,
		.trans_queue_depth = 10,
		.on_color_trans_done = lcd_color_trans_done,
	};
	ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST, &io_cfg, &io_handle));

	esp_lcd_panel_dev_config_t panel_cfg = {
		.reset_gpio_num = LCD_SPI_RST,
		.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
		.bits_per_pixel = 16,
	};
	ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(io_handle, &panel_cfg, &s_panel));
	ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
	ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
	/* native portrait 240x320 -> landscape 320x240 */
	ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(s_panel, true));
	ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, true, true));
	ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, false));
	ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));

	return true;
}

void lcd_draw(int x_start, int y_start, int x_end, int y_end, const void *src)
{
	ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(s_panel, x_start, y_start, x_end, y_end, src));
}

void lcd_wait_flush_done(void)
{
	xSemaphoreTake(s_flush_done, portMAX_DELAY);
}
