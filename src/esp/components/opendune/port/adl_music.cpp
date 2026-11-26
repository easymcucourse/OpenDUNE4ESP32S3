/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file adl_music.cpp
 * Westwood ADL player (see adl_music.h).
 *
 * OPL2 emulator: fmopl (MAME fork from QEMU/tiny386, LGPL-2.1+). It
 * synthesizes directly at the output rate. emu8950 was tried first: more
 * accurate, but it always runs at the chip's native 49716 Hz plus a
 * resampler, which cost ~60% of a core on the ESP32-S3 (fmopl: ~2.7x less).
 *
 * AdPlug's adl.cpp is compiled into this translation unit unmodified, so
 * that its AdLibDriver class (defined only in that file) can be driven
 * directly. The file loading below follows CadlPlayer::load() from the
 * same file, reading from memory instead of an AdPlug file provider.
 */

#include <stdlib.h>
#include <string.h>

#include "adl.cpp"   /* third_party/adplug: AdLibDriver, CadlPlayer */

extern "C" {
#include "fmopl.h"
}

#include "adl_music.h"

#define OPL2_CLOCK      3579545   /* AdLib: 3.58 MHz -> 49716 Hz native rate */
#define ADL_TICK_RATE   72        /* AdLibDriver::callback() rate (CALLBACKS_PER_SECOND) */

/* OPL2 on fmopl */
class EmuOpl : public Copl
{
public:
	explicit EmuOpl(uint32_t rate) : m_rate((int)rate), m_opl(OPLCreate(OPL2_CLOCK, (int)rate)) {}
	~EmuOpl() override { if (m_opl != NULL) OPLDestroy(m_opl); }

	void write(int reg, int val) override
	{
		OPLWrite(m_opl, 0, reg);   /* address port */
		OPLWrite(m_opl, 1, val);   /* data port */
	}
	void init(void) override
	{
		/* fmopl's chip reset is internal: recreate the chip */
		OPLDestroy(m_opl);
		m_opl = OPLCreate(OPL2_CLOCK, m_rate);
	}

	void render(int16_t *out, int n) { YM3812UpdateOne(m_opl, out, n); }

	bool ok() const { return m_opl != NULL; }

private:
	int m_rate;
	FM_OPL *m_opl;
};

struct AdlMusic {
	EmuOpl *opl;
	AdLibDriver *driver;
	uint8_t trackEntries[500];
	uint8_t *soundData;
	int version;
	int numTracks;
	int numPrograms;
	uint32_t rate;
	uint32_t tickAcc;     /* samples until next tick, in 1/ADL_TICK_RATE units */
};

static void adl_reset_chip(AdlMusic *m)
{
	m->opl->init();
	m->opl->write(1, 32);   /* enable waveform select, as CadlPlayer::rewind() */
	m->driver->initDriver();
}

extern "C" AdlMusic *adl_music_create(uint32_t sample_rate)
{
	AdlMusic *m = (AdlMusic *)calloc(1, sizeof(AdlMusic));

	if (m == NULL) return NULL;
	m->opl = new EmuOpl(sample_rate);
	if (m->opl == NULL || !m->opl->ok()) {
		delete m->opl;
		free(m);
		return NULL;
	}
	m->driver = new AdLibDriver(m->opl);
	m->rate = sample_rate;
	adl_reset_chip(m);
	return m;
}

extern "C" void adl_music_destroy(AdlMusic *m)
{
	if (m == NULL) return;
	delete m->driver;
	delete m->opl;
	free(m->soundData);
	free(m);
}

extern "C" bool adl_music_load(AdlMusic *m, const uint8_t *file, uint32_t size)
{
	uint8_t entries[500];
	uint8_t *data;
	uint32_t ofs, dataSize;
	int version, numProgs, i;

	/*
	 * Layout (see CadlPlayer::load):
	 *   v1/2/3: 120-byte track table, then sound data (program + instrument
	 *           offset tables of 150 (v1) or 250 (v2/3) words, then data)
	 *   v4:     250-word track table, then sound data (500 + 500 words)
	 */
	if (size < 720) return false;

	memset(entries, 0xFF, sizeof(entries));
	memcpy(entries, file, size < sizeof(entries) ? size : sizeof(entries));

	version = 4;
	ofs = 500;
	for (i = 0; i < 500; i += 2) {
		uint16_t w = READ_LE_UINT16(&entries[i]);
		if (w >= 500 && w < 0xFFFF) {
			version = 3;   /* actually 1, 2 or 3 */
			ofs = 120;
			break;
		}
	}
	if (size <= ofs) return false;

	dataSize = size - ofs;
	data = (uint8_t *)malloc(dataSize);
	if (data == NULL) return false;
	memcpy(data, file + ofs, dataSize);
	if (ofs < sizeof(entries)) memset(&entries[ofs], 0xFF, sizeof(entries) - ofs);

	if (version < 4) {
		numProgs = 150;   /* v1 */
		for (i = 0; i < numProgs * 2; i += 2) {
			uint16_t w = READ_LE_UINT16(&data[i]);
			if (w > 0 && w < 600) goto bad_data;
			if (w > 0 && w < 1000) version = 1;
		}
		if (version > 1) {
			if (size < 1120) goto bad_data;
			numProgs = 250;
			for (i = 150 * 2; i < numProgs * 2; i += 2) {
				uint16_t w = READ_LE_UINT16(&data[i]);
				if (w > 0 && w < 1000) goto bad_data;
			}
		}
	} else {
		if (size < 2500) goto bad_data;
		numProgs = 500;
		for (i = 0; i < numProgs * 2; i += 2) {
			uint16_t w = READ_LE_UINT16(&data[i]);
			if (w > 0 && w < 2000) goto bad_data;
		}
	}

	/* swap in the new data only once it is known to be valid */
	m->driver->stopAllChannels();
	adl_reset_chip(m);
	free(m->soundData);
	m->soundData = data;
	memcpy(m->trackEntries, entries, sizeof(entries));
	m->version = version;
	m->numPrograms = numProgs;
	m->driver->setVersion((uint8_t)version);
	m->driver->setSoundData(m->soundData, dataSize);

	m->numTracks = 0;
	if (version == 4) {
		for (i = 2 * 250; i > 0; i -= 2) {
			if (READ_LE_UINT16(&m->trackEntries[i - 2]) < numProgs) { m->numTracks = i / 2; break; }
		}
	} else {
		for (i = 120; i > 0; i--) {
			if (m->trackEntries[i - 1] < numProgs) { m->numTracks = i; break; }
		}
	}
	return true;

bad_data:
	free(data);
	return false;
}

extern "C" int adl_music_version(const AdlMusic *m)
{
	return m->soundData != NULL ? m->version : 0;
}

extern "C" int adl_music_num_tracks(const AdlMusic *m)
{
	return m->numTracks;
}

extern "C" void adl_music_play(AdlMusic *m, int track, int volume)
{
	uint16_t soundId;

	/* as CadlPlayer::play() */
	if (m->soundData == NULL || track < 0 || track >= m->numTracks) return;
	if (m->version == 4) soundId = READ_LE_UINT16(&m->trackEntries[track << 1]);
	else soundId = m->trackEntries[track];
	if ((soundId == 0xFFFF && m->version == 4) || (soundId == 0xFF && m->version < 4)) return;

	m->driver->startSound(soundId, volume);
}

extern "C" void adl_music_stop_all(AdlMusic *m)
{
	m->driver->stopAllChannels();
	adl_reset_chip(m);
}

extern "C" bool adl_music_channel_playing(const AdlMusic *m, int channel)
{
	return m->driver->isChannelPlaying(channel);
}

extern "C" void adl_music_render(AdlMusic *m, int16_t *out, int frames)
{
	/* One driver tick every rate/72 samples, exactly on average: tickAcc
	 * counts down in 1/72-sample units; synthesize whole runs in between. */
	while (frames > 0) {
		int n;

		if (m->tickAcc < ADL_TICK_RATE) {
			m->driver->callback();
			m->tickAcc += m->rate;
		}
		n = (int)(m->tickAcc / ADL_TICK_RATE);   /* samples before the next tick */
		if (n > frames) n = frames;
		m->opl->render(out, n);
		m->tickAcc -= (uint32_t)n * ADL_TICK_RATE;
		out += n;
		frames -= n;
	}
}
