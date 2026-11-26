/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/** @file display.h LCD output of the engine frame (implements OpenDUNE_Port_PresentFrame). */

#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>

/** Initialize the LCD, clear it and start the display task. */
bool display_init(void);

#endif /* DISPLAY_H */
