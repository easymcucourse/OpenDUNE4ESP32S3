/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 OpenDUNE4ESP32S3 contributors */

/*
 * Minimal stand-in for AdPlug's player.h / fprovide.h, just enough for
 * third_party/adplug/adl.cpp to compile unmodified. OpenDUNE4ESP32S3 does
 * not use CadlPlayer::load(); adl_music.cpp drives AdLibDriver directly
 * from an in-memory ADL file.
 */

#ifndef H_ADPLUG_PLAYER
#define H_ADPLUG_PLAYER

#include <string>
#include <strings.h>

#include "opl.h"

class binistream
{
public:
	virtual ~binistream() {}
	virtual void readString(char *str, unsigned long amount) = 0;
	virtual unsigned long size() const = 0;
};

class CFileProvider
{
public:
	virtual ~CFileProvider() {}
	virtual binistream *open(std::string filename) const = 0;
	virtual void close(binistream *f) const = 0;

	static bool extension(const std::string &filename, const std::string &extension)
	{
		if (filename.size() < extension.size()) return false;
		return strcasecmp(filename.c_str() + filename.size() - extension.size(), extension.c_str()) == 0;
	}

	static unsigned long filesize(binistream *f)
	{
		return f->size();
	}
};

class CPlayer
{
public:
	CPlayer(Copl *newopl) : opl(newopl) {}
	virtual ~CPlayer() {}

	virtual bool load(const std::string &filename, const CFileProvider &fp) = 0;
	virtual bool update() = 0;
	virtual void rewind(int subsong = -1) = 0;
	virtual float getrefresh() = 0;
	virtual std::string gettype() = 0;
	virtual unsigned int getsubsongs() { return 1; }
	virtual unsigned int getsubsong() { return 0; }

protected:
	Copl *opl;
};

#endif /* H_ADPLUG_PLAYER */
