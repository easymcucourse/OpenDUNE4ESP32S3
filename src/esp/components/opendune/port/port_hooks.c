/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file port_hooks.c
 * Weak default implementations of the platform hooks (see opendune_port.h).
 * The board layer overrides them as drivers are brought up (M1+).
 */

#include "types.h"

#include "opendune_port.h"

__attribute__((weak)) void OpenDUNE_Port_PresentFrame(const uint8 *fb, const uint16 *pal565,
                                                      int left, int top, int right, int bottom)
{
	VARIABLE_NOT_USED(fb);
	VARIABLE_NOT_USED(pal565);
	VARIABLE_NOT_USED(left);
	VARIABLE_NOT_USED(top);
	VARIABLE_NOT_USED(right);
	VARIABLE_NOT_USED(bottom);
}

__attribute__((weak)) void OpenDUNE_Port_PollInput(void)
{
}
