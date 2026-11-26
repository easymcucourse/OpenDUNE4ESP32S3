/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file adl_music.h
 * Westwood ADL (AdLib) music/sound effect player: AdPlug's AdLibDriver
 * (ScummVM Kyra/Dune II driver) on the fmopl OPL2 emulator.
 *
 * Portable (no ESP-IDF dependencies) so it can be tested on the host,
 * see tools/adl_render. Not thread-safe: callers serialize access.
 */

#ifndef ADL_MUSIC_H
#define ADL_MUSIC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AdlMusic AdlMusic;

/** Create a player rendering mono samples at sample_rate Hz. */
AdlMusic *adl_music_create(uint32_t sample_rate);
void adl_music_destroy(AdlMusic *m);

/**
 * Load an ADL file (copied, the caller's buffer may be freed afterwards).
 * Stops everything that is playing. Returns false for invalid data.
 */
bool adl_music_load(AdlMusic *m, const uint8_t *file, uint32_t size);

/** ADL format version detected by the last successful load (1..4), 0 if none. */
int adl_music_version(const AdlMusic *m);

/** Number of tracks (subsongs) in the loaded file. */
int adl_music_num_tracks(const AdlMusic *m);

/** Start track (music or sound effect) with volume 0..255. */
void adl_music_play(AdlMusic *m, int track, int volume);

/** Stop all channels and silence the chip. */
void adl_music_stop_all(AdlMusic *m);

/** Is the given driver channel (0..9) active? Channel 0 carries music. */
bool adl_music_channel_playing(const AdlMusic *m, int channel);

/** Render `frames` mono samples, running the driver at 72 ticks per second. */
void adl_music_render(AdlMusic *m, int16_t *out, int frames);

#ifdef __cplusplus
}
#endif

#endif /* ADL_MUSIC_H */
