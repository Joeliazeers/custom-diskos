/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* cthumb.h - small covers (42/50 px) for the Stock playlist grid and page. One worker thread decodes through the
 * existing artcache path into a bounded cache (cthumbcache.c); the UI thread only ever looks things up. */
#ifndef CTHUMB_H
#define CTHUMB_H
#include "lvgl/lvgl.h"

/* The cached cover of the track at path, px x px ARGB8888 (px 8..148), or NULL while it is pending, unreadable or when
 * path is empty. Never blocks; a miss queues a request. Call it for every picture that is on screen in each refresh pass:
 * the image stays valid while it keeps being asked for, and is freed only after a frame in which it was not. */
const lv_image_dsc_t *cthumb_get(const char *path, int px);
/* Start of a refresh pass: what is asked after this call is protected from eviction in this pass. */
void cthumb_frame(void);
/* Called on the UI thread (from a 150 ms timer) after at least one cover arrived; the screen then refreshes its rows. */
void cthumb_set_ready_cb(void (*cb)(void));
/* Leaving a screen: forgets requests nobody asked for in the current pass and abandons the decode in flight. Covers
 * already decoded stay cached. */
void cthumb_cancel(void);

#endif
