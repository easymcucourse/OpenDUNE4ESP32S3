/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file dsp_esp.c
 * OpenDUNE digital sound driver for ESP32-S3 (implements src/audio/dsp.h).
 *
 * M0: stub. M3 will parse the VOC block passed to DSP_Play()
 * (sample rate = 1000000 / (256 - data[4]), 8-bit unsigned mono PCM),
 * resample it and hand it to the I2S mixer task.
 */

#include "types.h"
#include "audio/dsp.h"

bool DSP_Init(void)
{
	return false;
}

void DSP_Uninit(void)
{
}

void DSP_Play(const uint8 *data)
{
	VARIABLE_NOT_USED(data);
}

void DSP_Stop(void)
{
}

uint8 DSP_GetStatus(void)
{
	return 0;
}
