/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* lyrline.h - the live lyric line: one timed lyric loaded on its own (apart from the lyrics page's buffers), asked
 * "what is sung at this position". UI thread only. Pure, tested on the host. */
#ifndef LYRLINE_H
#define LYRLINE_H

/* Parse an LRC text into this module's own buffers, replacing what was loaded. 1 = timed (synced), 0 = not timed
 * (then nothing is loaded). */
int lyrline_load(const char *lrc);
void lyrline_clear(void);
int lyrline_timed(void);
/* The line sung at ms: "" before the first line, on an empty (pause) line, or when nothing is loaded. Never NULL. */
const char *lyrline_at(long ms);
/* Its index, or -1 before the first line or when nothing is loaded. */
int lyrline_index(long ms);

#endif
