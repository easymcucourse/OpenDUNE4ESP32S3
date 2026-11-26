/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/*
 * Minimal stand-in for AdPlug's opl.h: the OPL chip interface used by
 * third_party/adplug/adl.cpp (only write() and init() are called).
 */

#ifndef H_ADPLUG_OPL
#define H_ADPLUG_OPL

class Copl
{
public:
	Copl() {}
	virtual ~Copl() {}

	virtual void write(int reg, int val) = 0;  /* register select + data write */
	virtual void init(void) = 0;               /* reinitialize the chip */
};

#endif /* H_ADPLUG_OPL */
