/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file board_ili9341.h
 * Board definition: ESP32-S3 (16MB flash, 8MB OPI PSRAM) + ILI9341 320x240 SPI
 * LCD + SDMMC 4-bit + I2S DAC + USB host. Pin-compatible with the tiny386hen
 * reference board (make/esp-ili9341 in easymcucourse/tiny386hen).
 *
 * Force-included into the main component (-include), so keep it to macros.
 */

#ifndef BOARD_ILI9341_H
#define BOARD_ILI9341_H

#define BOARD_NAME "ili9341"

/* LCD: ILI9341 panel (native portrait 240x320), used in landscape */
#define LCD_WIDTH          320
#define LCD_HEIGHT         240
#define LCD_SPI_HOST       SPI2_HOST
#define LCD_SPI_CLK_HZ     (60 * 1000 * 1000)
#define LCD_SPI_CS         14
#define LCD_SPI_RST        13
#define LCD_SPI_DC         12
#define LCD_SPI_MOSI       11
#define LCD_SPI_SCLK       10
#define LCD_SPI_BL         -1
#define LCD_SPI_MISO       -1

/* SD card: SDMMC 4-bit */
#define SD_USE_SDMMC       1
#define SD_D0              5
#define SD_D1              4
#define SD_D2              16
#define SD_D3              15
#define SD_CLK             7
#define SD_CMD             6

/* I2S audio output */
#define I2S_MCLK_GPIO      -1
#define I2S_BCLK_GPIO      41
#define I2S_WS_GPIO        42
#define I2S_DOUT_GPIO      40

#endif /* BOARD_ILI9341_H */
