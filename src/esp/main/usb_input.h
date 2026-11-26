/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/**
 * @file usb_input.h USB host HID mouse/keyboard input.
 *
 * Reports are parsed in the USB tasks and queued; the engine drains the
 * queue from Video_Tick() (OpenDUNE_Port_PollInput) in the game task.
 */

#ifndef USB_INPUT_H
#define USB_INPUT_H

#include <stdbool.h>

/** Install the USB host and HID class drivers and start their tasks. */
bool usb_input_init(void);

/**
 * Wait until at least one HID interface is ready, up to timeout_ms.
 * Flash reads of the game data stall code running from flash (including
 * the USB interrupt handler); enumerating while the engine loads data can
 * fail, so app_main lets devices present at boot enumerate first.
 */
bool usb_input_wait_ready(int timeout_ms);

#endif /* USB_INPUT_H */
