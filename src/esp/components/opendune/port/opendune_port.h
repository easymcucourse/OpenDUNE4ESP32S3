/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file opendune_port.h
 * Interface between the OpenDUNE engine component and the ESP32 platform.
 *
 * The engine side (this component) calls the OpenDUNE_Port_* hooks below;
 * the platform side (main / board drivers) provides weak-overridable
 * implementations. Defaults in port_hooks.c do nothing, so the engine links
 * and runs headless before the LCD / input / audio drivers exist.
 */

#ifndef OPENDUNE_PORT_H
#define OPENDUNE_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "types.h"

struct dirty_area;

/* Entry point of the upstream engine (opendune.c main(), renamed at compile time) */
extern int opendune_main(int argc, char **argv);

/* --- hooks implemented by the platform (weak defaults in port_hooks.c) --- */

/**
 * Present the 320x200 8bpp frame.
 * @param fb       320 bytes per line, 200 lines (already offset by Video_SetOffset)
 * @param pal565   256-entry RGB565 palette, byte-swapped for SPI panels
 * @param area     dirty rectangle, or NULL for a full repaint
 */
extern void OpenDUNE_Port_PresentFrame(const uint8 *fb, const uint16 *pal565, const struct dirty_area *area);

/** Drain queued input events into the engine. Called from Video_Tick() in the game task. */
extern void OpenDUNE_Port_PollInput(void);

/* --- functions the platform may call (from the game task only) --- */

/** Relative mouse motion plus current button state. */
extern void OpenDUNE_Port_MouseEvent(int32 dx, int32 dy, bool left, bool right);

/** PC set-1 scancode, 0x80 bit set on key release (same as the SDL driver). */
extern void Input_EventHandler(uint8 key);

#endif /* OPENDUNE_PORT_H */
