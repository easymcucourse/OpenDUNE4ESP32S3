/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file mpu_adl.c
 * Replacement for upstream src/audio/mt32mpu.c: implements the MPU_* API
 * (audio/mt32mpu.h) on top of the Westwood ADL player (adl_music.cpp), so
 * the engine plays Dune II's original AdLib music and sound effects.
 *
 * The overlay copy of audio/driver.c loads "DUNExx.ADL" files instead of
 * .C55/.XMI. The engine hands those to MPU_SetData() for both music (the
 * g_bufferMusic slot) and sound effects (the g_bufferSound[] slots); both
 * come from the same file, so a single ADL player serves both, like the
 * original AdLib driver.
 *
 * Synthesis (fmopl) runs in the platform audio task (mpu_adl_mix(), called from
 * OpenDUNE_Audio_Mix()), which also clocks the driver at 72 ticks/second;
 * MPU_Interrupt() therefore has nothing to do. A mutex serializes the game
 * task (MPU_*) and the audio task.
 */

#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "types.h"
#include "file.h"
#include "audio/driver.h"
#include "audio/mt32mpu.h"

#include "adl_music.h"
#include "dsp_esp_internal.h"

static const char *TAG = "music";

#define MPU_HANDLE_MUSIC    0
#define MPU_HANDLE_SOUND0   1      /* 1..4: g_bufferSound[0..3] */
#define MPU_HANDLES         5
#define MPU_INVALID         0xFFFF

#define ADL_TRACK_HALT      0      /* as ScummVM's SoundAdLibPC::haltTrack() */
#define ADL_TRACK_FADEOUT   1      /* as SoundAdLibPC::beginFadeOut() for v3 */

/* fmopl's level already matches the 8-bit voices */
#define MUSIC_GAIN          1
#define MIX_FRAMES_MAX      256

static AdlMusic *s_adl = NULL;
static SemaphoreHandle_t s_mutex = NULL;
static const void *s_loadedFile = NULL;   /* engine buffer last loaded into the player */
static uint16 s_track[MPU_HANDLES];
static bool s_used[MPU_HANDLES];

static void lock(void)   { xSemaphoreTake(s_mutex, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_mutex); }

bool MPU_Init(void)
{
	int rate = dsp_esp_output_rate();

	if (rate <= 0) return false;   /* no audio device */

	s_mutex = xSemaphoreCreateMutex();
	s_adl = adl_music_create((uint32_t)rate);
	if (s_mutex == NULL || s_adl == NULL) {
		ESP_LOGE(TAG, "cannot create the ADL player");
		return false;
	}
	memset(s_used, 0, sizeof(s_used));
	s_loadedFile = NULL;
	ESP_LOGI(TAG, "AdLib (ADL) music on fmopl OPL2 at %d Hz", rate);
	return true;
}

void MPU_Uninit(void)
{
	if (s_adl == NULL) return;
	lock();
	adl_music_destroy(s_adl);
	s_adl = NULL;
	unlock();
}

uint16 MPU_GetDataSize(void)
{
	return 4;   /* per-buffer state is kept here, not in the engine's buffers */
}

void MPU_Interrupt(void)
{
	/* the driver is clocked from the audio task, see mpu_adl_mix() */
}

/* size of the engine's loaded music/sound file, found through its name */
static uint32 adl_file_size(const void *file)
{
	const char *name = NULL;
	uint32 size = 0;

	if (file == g_driverMusic->content) name = g_driverMusic->filename;
	else if (file == g_driverSound->content) name = g_driverSound->filename;

	if (name == NULL || name[0] == '\0') return 0;
	if (!File_Exists_Ex(SEARCHDIR_GLOBAL_DATA_DIR, name, &size)) return 0;
	return size;
}

uint16 MPU_SetData(uint8 *file, uint16 index, void *msdata)
{
	uint16 handle = MPU_INVALID;
	int i;

	if (s_adl == NULL || file == NULL) return MPU_INVALID;

	if (msdata == g_bufferMusic->buffer) {
		handle = MPU_HANDLE_MUSIC;
	} else {
		for (i = 0; i < 4; i++) {
			if (msdata == g_bufferSound[i]->buffer) handle = (uint16)(MPU_HANDLE_SOUND0 + i);
		}
	}
	if (handle == MPU_INVALID) return MPU_INVALID;

	if (file != s_loadedFile) {
		uint32 size = adl_file_size(file);
		bool ok;

		lock();
		ok = size != 0 && adl_music_load(s_adl, file, size);
		unlock();
		if (!ok) {
			ESP_LOGW(TAG, "not a valid ADL file (%u bytes)", (unsigned)size);
			return MPU_INVALID;
		}
		s_loadedFile = file;
		ESP_LOGI(TAG, "loaded %s: ADL v%d, %d tracks",
		         file == g_driverMusic->content ? g_driverMusic->filename : g_driverSound->filename,
		         adl_music_version(s_adl), adl_music_num_tracks(s_adl));
	}

	s_track[handle] = index;
	s_used[handle] = true;
	return handle;
}

void MPU_ClearData(uint16 index)
{
	if (index < MPU_HANDLES) s_used[index] = false;
}

void MPU_Play(uint16 index)
{
	if (s_adl == NULL || index >= MPU_HANDLES || !s_used[index]) return;

	lock();
	adl_music_play(s_adl, s_track[index], 0xFF);
	unlock();
}

void MPU_Stop(uint16 index)
{
	if (s_adl == NULL || index != MPU_HANDLE_MUSIC) return;   /* effects end by themselves */

	lock();
	adl_music_play(s_adl, ADL_TRACK_HALT, 0);
	adl_music_play(s_adl, ADL_TRACK_HALT, 0);
	unlock();
}

uint16 MPU_IsPlaying(uint16 index)
{
	bool playing;

	if (s_adl == NULL || index != MPU_HANDLE_MUSIC) return 0;

	lock();
	playing = adl_music_channel_playing(s_adl, 0);   /* channel 0 carries the music */
	unlock();
	return playing ? 1 : 0;
}

void MPU_SetVolume(uint16 index, uint16 volume, uint16 time)
{
	/* The engine only ever sets full volume or fades music out to 0
	 * (Driver_Music_FadeOut); use the ADL file's own fade-out program. */
	if (s_adl == NULL || index != MPU_HANDLE_MUSIC || volume != 0 || time == 0) return;

	lock();
	adl_music_play(s_adl, ADL_TRACK_FADEOUT, 0xFF);
	unlock();
}

void mpu_adl_mix(int16_t *stereo, int frames)
{
	static int64_t s_statStart = 0, s_statBusy = 0;
	int16_t mono[MIX_FRAMES_MAX];
	int64_t t0 = esp_timer_get_time();

	if (s_adl == NULL) return;
	if (s_statStart == 0) s_statStart = t0;

	while (frames > 0) {
		int n = frames < MIX_FRAMES_MAX ? frames : MIX_FRAMES_MAX, i;

		lock();
		adl_music_render(s_adl, mono, n);
		unlock();

		for (i = 0; i < n; i++) {
			int32_t m = (int32_t)mono[i] * MUSIC_GAIN;
			int32_t l = stereo[2 * i] + m;
			int32_t r = stereo[2 * i + 1] + m;

			stereo[2 * i]     = (int16_t)(l > 32767 ? 32767 : (l < -32768 ? -32768 : l));
			stereo[2 * i + 1] = (int16_t)(r > 32767 ? 32767 : (r < -32768 ? -32768 : r));
		}
		stereo += 2 * n;
		frames -= n;
	}

	/* synthesis cost, logged every 10 seconds */
	s_statBusy += esp_timer_get_time() - t0;
	if (t0 - s_statStart >= 10000000) {
		ESP_LOGI(TAG, "OPL synthesis: %lld%% of a core", s_statBusy * 100 / (t0 - s_statStart));
		s_statStart = t0;
		s_statBusy = 0;
	}
}
