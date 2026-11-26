/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file video_esp.c
 * OpenDUNE video driver for ESP32-S3 (implements src/video/video.h).
 *
 * M0: owns the 8bpp frame buffer (SCREEN_0) and the RGB565 palette, tracks
 * mouse position/region; nothing is pushed to the LCD yet (that is M1).
 */

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"

#include "types.h"
#include "os/error.h"
#include "gfx.h"
#include "input/mouse.h"
#include "video/video.h"

#include "opendune_port.h"

/* 4 extra lines: Video_SetOffset() is used to shake the screen on explosions */
#define FRAMEBUFFER_SIZE (SCREEN_WIDTH * (SCREEN_HEIGHT + 4))

static uint8 *s_framebuffer = NULL;
static bool s_video_initialized = false;
static bool s_screen_needrepaint = false;
static uint16 s_screenOffset = 0;

/* RGB565, byte-swapped for SPI panels (big-endian on the wire) */
static uint16 s_palette565[256];

static uint16 s_mouseX = SCREEN_WIDTH / 2;
static uint16 s_mouseY = SCREEN_HEIGHT / 2;
static uint16 s_mouseMinX = 0;
static uint16 s_mouseMaxX = SCREEN_WIDTH - 1;
static uint16 s_mouseMinY = 0;
static uint16 s_mouseMaxY = SCREEN_HEIGHT - 1;

static uint16 Video_Clamp(int32 v, uint16 min, uint16 max)
{
	if (v < min) return min;
	if (v > max) return max;
	return (uint16)v;
}

bool Video_Init(int screen_magnification, VideoScaleFilter filter)
{
	VARIABLE_NOT_USED(screen_magnification);
	VARIABLE_NOT_USED(filter);

	if (s_video_initialized) return true;

	s_framebuffer = heap_caps_calloc(1, FRAMEBUFFER_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
	if (s_framebuffer == NULL) {
		Error("Video_Init: failed to allocate %d bytes\n", FRAMEBUFFER_SIZE);
		return false;
	}

	memset(s_palette565, 0, sizeof(s_palette565));
	s_screen_needrepaint = true;
	s_video_initialized = true;
	return true;
}

void Video_Uninit(void)
{
	s_video_initialized = false;
	heap_caps_free(s_framebuffer);
	s_framebuffer = NULL;
}

void Video_Tick(void)
{
	if (!s_video_initialized) return;

	OpenDUNE_Port_PollInput();

	if (s_screen_needrepaint || GFX_Screen_IsDirty(SCREEN_0)) {
		const uint8 *fb = s_framebuffer + s_screenOffset * 4;

		if (s_screen_needrepaint) {
			OpenDUNE_Port_PresentFrame(fb, s_palette565, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
		} else {
			const struct dirty_area *area = GFX_Screen_GetDirtyArea(SCREEN_0);
			int right = area->right > SCREEN_WIDTH ? SCREEN_WIDTH : area->right;
			int bottom = area->bottom > SCREEN_HEIGHT ? SCREEN_HEIGHT : area->bottom;

			if (area->left < right && area->top < bottom) {
				OpenDUNE_Port_PresentFrame(fb, s_palette565, area->left, area->top, right, bottom);
			}
		}
		GFX_Screen_SetClean(SCREEN_0);
		s_screen_needrepaint = false;
	}
}

void Video_SetPalette(void *palette, int from, int length)
{
	const uint8 *p = palette;
	int i;

	for (i = from; i < from + length && i < 256; i++) {
		/* VGA DAC is 6 bits per component */
		uint16 r = (p[0] & 0x3F) >> 1;
		uint16 g = (p[1] & 0x3F);
		uint16 b = (p[2] & 0x3F) >> 1;
		uint16 c = (uint16)((r << 11) | (g << 5) | b);
		s_palette565[i] = (uint16)((c >> 8) | (c << 8));
		p += 3;
	}

	s_screen_needrepaint = true;
}

void Video_Mouse_SetPosition(uint16 x, uint16 y)
{
	s_mouseX = Video_Clamp(x, s_mouseMinX, s_mouseMaxX);
	s_mouseY = Video_Clamp(y, s_mouseMinY, s_mouseMaxY);
}

void Video_Mouse_SetRegion(uint16 minX, uint16 maxX, uint16 minY, uint16 maxY)
{
	s_mouseMinX = minX;
	s_mouseMaxX = maxX;
	s_mouseMinY = minY;
	s_mouseMaxY = maxY;
	Video_Mouse_SetPosition(s_mouseX, s_mouseY);
}

/* Equivalent of the VGA Start Address Register; granularity is 4 bytes */
void Video_SetOffset(uint16 offset)
{
	s_screenOffset = offset;
	s_screen_needrepaint = true;
}

void *Video_GetFrameBuffer(uint16 size)
{
	VARIABLE_NOT_USED(size);
	return s_framebuffer;
}

/* Called by the platform input layer (from the game task) with relative motion */
void OpenDUNE_Port_MouseEvent(int32 dx, int32 dy, bool left, bool right)
{
	s_mouseX = Video_Clamp((int32)s_mouseX + dx, s_mouseMinX, s_mouseMaxX);
	s_mouseY = Video_Clamp((int32)s_mouseY + dy, s_mouseMinY, s_mouseMaxY);
	Mouse_EventHandler(s_mouseX, s_mouseY, left, right);
}
