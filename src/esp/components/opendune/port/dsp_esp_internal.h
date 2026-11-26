/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/** @file dsp_esp_internal.h Audio plumbing shared inside the engine port. */

#ifndef DSP_ESP_INTERNAL_H
#define DSP_ESP_INTERNAL_H

#include <stdint.h>

/** Output sample rate set by OpenDUNE_Audio_SetOutputRate(), 0 without audio. */
int dsp_esp_output_rate(void);

/** Add the ADL music/effects to a 16-bit stereo buffer (audio task). */
void mpu_adl_mix(int16_t *stereo, int frames);

#endif /* DSP_ESP_INTERNAL_H */
