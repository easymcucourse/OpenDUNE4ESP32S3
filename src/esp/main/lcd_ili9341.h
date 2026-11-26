/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/** @file lcd_ili9341.h ILI9341 SPI panel (landscape LCD_WIDTH x LCD_HEIGHT, RGB565). */

#ifndef LCD_ILI9341_H
#define LCD_ILI9341_H

#include <stdbool.h>

/** Initialize SPI bus and panel; max_band_bytes is the largest single transfer. */
bool lcd_init(int max_band_bytes);

/**
 * Queue a rectangle (x_end/y_end exclusive) for DMA transfer.
 * src: RGB565, big-endian (byte-swapped), DMA-capable memory, must stay
 * untouched until the matching lcd_wait_flush_done().
 */
void lcd_draw(int x_start, int y_start, int x_end, int y_end, const void *src);

/** Wait for one queued lcd_draw() transfer to complete. */
void lcd_wait_flush_done(void);

#endif /* LCD_ILI9341_H */
