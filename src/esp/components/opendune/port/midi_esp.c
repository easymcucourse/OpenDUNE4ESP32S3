/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file midi_esp.c
 * OpenDUNE MIDI driver for ESP32-S3 (implements src/audio/midi.h).
 *
 * M0: stub (no music). M4 will feed these MIDI messages to an OPL2 FM
 * synthesizer (emu8950) mixed into the I2S output.
 */

#include "types.h"
#include "audio/midi.h"

bool midi_init(void)
{
	return false;
}

void midi_uninit(void)
{
}

void midi_send(uint32 data)
{
	VARIABLE_NOT_USED(data);
}

uint16 midi_send_string(const uint8 *data, uint16 len)
{
	VARIABLE_NOT_USED(data);
	return len;
}

void midi_reset(void)
{
}
