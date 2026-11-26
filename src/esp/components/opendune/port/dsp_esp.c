/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file dsp_esp.c
 * OpenDUNE digital sound driver for ESP32-S3 (implements src/audio/dsp.h).
 *
 * DSP_Play() receives a Creative VOC file (as the SDL driver does): the
 * first data block (type 1) holds 8-bit unsigned mono PCM whose rate is
 * 1000000 / (256 - time_constant). Dune II's VOC rates vary from file to
 * file, so samples are resampled (linear interpolation) to the platform
 * output rate while mixing in OpenDUNE_Audio_Mix(), which runs in the
 * platform audio task.
 *
 * Concurrency: the game task (DSP_*) and the audio task (mixer) share the
 * voice state under s_lock. DSP_Play() stops the voice before touching the
 * sample buffer, and the mixer only reads the buffer while status is 2.
 */

#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "types.h"
#include "os/endian.h"
#include "os/error.h"
#include "audio/dsp.h"

#include "opendune_port.h"
#include "dsp_esp_internal.h"

#define DSP_STATUS_IDLE     0
#define DSP_STATUS_PLAYING  2   /* value expected by Driver_Voice_IsPlaying() */

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static int s_outputRate = 0;

static uint8 *s_data = NULL;        /* PCM samples (copy of the VOC block) */
static uint32 s_dataCap = 0;        /* allocated size of s_data */

/* shared with the mixer, protected by s_lock */
static volatile uint8 s_status = DSP_STATUS_IDLE;
static uint32 s_len = 0;            /* number of samples */
static uint32 s_pos = 0;            /* position, 16.16 fixed point */
static uint32 s_step = 0;           /* increment per output frame, 16.16 */

void OpenDUNE_Audio_SetOutputRate(int rate)
{
	s_outputRate = rate;
}

int dsp_esp_output_rate(void)
{
	return s_outputRate;
}

bool DSP_Init(void)
{
	return s_outputRate > 0;
}

void DSP_Uninit(void)
{
	DSP_Stop();
	heap_caps_free(s_data);
	s_data = NULL;
	s_dataCap = 0;
}

void DSP_Stop(void)
{
	taskENTER_CRITICAL(&s_lock);
	s_status = DSP_STATUS_IDLE;
	s_len = 0;
	s_pos = 0;
	taskEXIT_CRITICAL(&s_lock);
}

void DSP_Play(const uint8 *data)
{
	uint32 len, freq;
	uint8 timeConstant;

	DSP_Stop();
	if (s_outputRate <= 0) return;

	/* VOC header: offset of the first data block at byte 20 */
	data += READ_LE_UINT16(data + 20);

	/* block type 1 = sound data; length is 24 bits after the type byte */
	if (*data != 1) {
		ESP_LOGW("dsp", "VOC block type %u not supported", (unsigned)*data);
		return;
	}

	len = (READ_LE_UINT32(data) >> 8) - 2;
	timeConstant = data[4];
	/* data[5] is the codec: 0 = 8-bit unsigned PCM (the only one Dune II uses) */
	if (data[5] != 0 || len == 0) {
		ESP_LOGW("dsp", "VOC codec %u / length %u not supported", (unsigned)data[5], (unsigned)len);
		return;
	}
	freq = 1000000 / (256 - timeConstant);

	if (s_dataCap < len) {
		uint8 *p = heap_caps_realloc(s_data, len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
		if (p == NULL) {
			Warning("DSP_Play: cannot allocate %u bytes\n", (unsigned)len);
			return;
		}
		s_data = p;
		s_dataCap = len;
	}
	memcpy(s_data, data + 6, len);

	taskENTER_CRITICAL(&s_lock);
	s_len = len;
	s_pos = 0;
	s_step = (uint32)(((uint64_t)freq << 16) / (uint32)s_outputRate);
	s_status = DSP_STATUS_PLAYING;
	taskEXIT_CRITICAL(&s_lock);

	ESP_LOGD("dsp", "voice %u samples @ %u Hz (%u ms)", (unsigned)len, (unsigned)freq,
	         (unsigned)(len * 1000 / freq));
}

uint8 DSP_GetStatus(void)
{
	return s_status;
}

void OpenDUNE_Audio_Mix(int16_t *stereo, int frames)
{
	int i = 0;

	taskENTER_CRITICAL(&s_lock);
	if (s_status == DSP_STATUS_PLAYING) {
		const uint8 *d = s_data;
		const uint32 len = s_len, step = s_step;
		uint32 pos = s_pos;

		for (; i < frames; i++) {
			uint32 idx = pos >> 16;
			int32 s0, s1, v;

			if (idx >= len) {
				s_status = DSP_STATUS_IDLE;
				break;
			}
			s0 = (int32)d[idx] - 128;
			s1 = (idx + 1 < len) ? (int32)d[idx + 1] - 128 : s0;
			v = s0 + (((s1 - s0) * (int32)(pos & 0xFFFF)) >> 16);
			v <<= 8;
			stereo[2 * i] = (int16_t)v;
			stereo[2 * i + 1] = (int16_t)v;
			pos += step;
		}
		s_pos = pos;
	}
	taskEXIT_CRITICAL(&s_lock);

	/* silence for the rest of the buffer */
	if (i < frames) memset(stereo + 2 * i, 0, (size_t)(frames - i) * 2 * sizeof(int16_t));

	/* AdLib music and sound effects (mpu_adl.c) on top of the voice */
	mpu_adl_mix(stereo, frames);
}
