/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/** @file audio_i2s.h I2S audio output (pulls samples from the engine mixer). */

#ifndef AUDIO_I2S_H
#define AUDIO_I2S_H

#include <stdbool.h>

/** Output sample rate (Hz), 16-bit stereo */
#define AUDIO_SAMPLE_RATE  22050

/** Set up the I2S channel and start the audio task. */
bool audio_init(void);

/** Output volume 0..100 (percent). */
void audio_set_volume(int percent);

#endif /* AUDIO_I2S_H */
