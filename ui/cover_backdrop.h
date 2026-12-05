/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* cover_backdrop.h - a blurred, darkened copy of a cover for a full-screen backdrop (Stock lyrics page). Made once per
 * cover, off the UI thread; pure, tested on the host. */
#ifndef COVER_BACKDROP_H
#define COVER_BACKDROP_H
#include <stdint.h>

/* A new out_d x out_d BGRA picture (opaque, stride out_d*4, malloc'd) from src (sw x sh, sstride bytes a row): src
 * shrunk to 16x16 and grown back (a cheap wide blur), at 45% brightness, falling off to about 20% at the corners.
 * NULL on a NULL src, bad sizes or no memory. */
uint8_t *cover_backdrop(const uint8_t *src, int sw, int sh, int sstride, int out_d);

#endif
