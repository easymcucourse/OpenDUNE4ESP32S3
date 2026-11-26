/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/* Minimal stand-in for AdPlug's debug.h (logging only used with ADL_DEBUG). */

#ifndef H_ADPLUG_DEBUG
#define H_ADPLUG_DEBUG

static inline void AdPlug_LogWrite(const char *fmt, ...) { (void)fmt; }

#endif /* H_ADPLUG_DEBUG */
