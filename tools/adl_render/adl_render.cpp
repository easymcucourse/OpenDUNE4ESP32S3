/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/*
 * Host test for the ADL player (src/esp/components/opendune/port/adl_music.cpp):
 * extracts an .ADL file from a Dune II PAK archive, plays one track and
 * writes a 16-bit mono WAV.
 *
 *   adl_render SOUND.PAK DUNE1.ADL <track> <seconds> out.wav [rate]
 *
 * Build: see build.ps1 / build.sh next to this file.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "adl_music.h"

static uint8_t *read_file(const char *path, uint32_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *buf;
	long len;

	if (f == NULL) return NULL;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = (uint8_t *)malloc((size_t)len);
	if (buf != NULL && fread(buf, 1, (size_t)len, f) != (size_t)len) {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	*size = (uint32_t)len;
	return buf;
}

/* Westwood PAK: list of (uint32 offset, zero-terminated name), offset 0 ends it */
static const uint8_t *pak_find(const uint8_t *pak, uint32_t pakSize, const char *name, uint32_t *size)
{
	uint32_t pos = 0;

	while (pos + 4 < pakSize) {
		uint32_t off = pak[pos] | (pak[pos + 1] << 8) | (pak[pos + 2] << 16) | ((uint32_t)pak[pos + 3] << 24);
		const char *entry = (const char *)pak + pos + 4;
		uint32_t next, nextOff;

		if (off == 0) break;
		next = pos + 4 + (uint32_t)strlen(entry) + 1;
		nextOff = pak[next] | (pak[next + 1] << 8) | (pak[next + 2] << 16) | ((uint32_t)pak[next + 3] << 24);
		if (nextOff == 0) nextOff = pakSize;
		if (strcasecmp(entry, name) == 0) {
			*size = nextOff - off;
			return pak + off;
		}
		pos = next;
	}
	return NULL;
}

static void put32(FILE *f, uint32_t v) { fputc(v & 0xFF, f); fputc((v >> 8) & 0xFF, f); fputc((v >> 16) & 0xFF, f); fputc(v >> 24, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 0xFF, f); fputc(v >> 8, f); }

int main(int argc, char **argv)
{
	uint32_t pakSize, adlSize, rate, total, done = 0;
	const uint8_t *adl;
	uint8_t *pak;
	AdlMusic *m;
	FILE *out;
	int track, seconds;
	int16_t buf[1024];
	int32_t peak = 0;

	if (argc < 6) {
		fprintf(stderr, "usage: %s SOUND.PAK DUNE1.ADL track seconds out.wav [rate]\n", argv[0]);
		return 2;
	}
	track = atoi(argv[3]);
	seconds = atoi(argv[4]);
	rate = argc > 6 ? (uint32_t)atoi(argv[6]) : 22050;

	pak = read_file(argv[1], &pakSize);
	if (pak == NULL) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
	adl = pak_find(pak, pakSize, argv[2], &adlSize);
	if (adl == NULL) { fprintf(stderr, "%s not in %s\n", argv[2], argv[1]); return 1; }

	m = adl_music_create(rate);
	if (m == NULL || !adl_music_load(m, adl, adlSize)) { fprintf(stderr, "ADL load failed\n"); return 1; }
	printf("%s: %u bytes, ADL version %d, %d tracks\n", argv[2], (unsigned)adlSize,
	       adl_music_version(m), adl_music_num_tracks(m));

	adl_music_play(m, track, 0xFF);

	out = fopen(argv[5], "wb");
	if (out == NULL) { fprintf(stderr, "cannot write %s\n", argv[5]); return 1; }
	total = rate * (uint32_t)seconds;
	fwrite("RIFF", 1, 4, out); put32(out, 36 + total * 2); fwrite("WAVEfmt ", 1, 8, out);
	put32(out, 16); put16(out, 1); put16(out, 1); put32(out, rate); put32(out, rate * 2); put16(out, 2); put16(out, 16);
	fwrite("data", 1, 4, out); put32(out, total * 2);

	while (done < total) {
		int n = (int)((total - done) < 1024 ? (total - done) : 1024), i;
		adl_music_render(m, buf, n);
		for (i = 0; i < n; i++) {
			int32_t a = buf[i] < 0 ? -buf[i] : buf[i];
			if (a > peak) peak = a;
			put16(out, (uint16_t)buf[i]);
		}
		done += (uint32_t)n;
	}
	fclose(out);
	printf("track %d: %d s rendered, peak %d, channel 0 still playing: %d\n",
	       track, seconds, (int)peak, adl_music_channel_playing(m, 0) ? 1 : 0);

	adl_music_destroy(m);
	free(pak);
	return 0;
}
