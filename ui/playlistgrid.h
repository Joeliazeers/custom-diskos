/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* playlistgrid.h - the Stock theme's Playlists list as a cover grid: two cards a row, each a 100 px picture (a collage of
 * up to four albums' covers) with the playlist's name under it, then a "New playlist" card. It reuses the Library's list
 * and row pool: library.c starts the pool with plgrid_bind and these helpers draw into the rows. */
#ifndef PLAYLISTGRID_H
#define PLAYLISTGRID_H
#include "lvgl/lvgl.h"
#include "rowpool.h"
#include "musicdb.h"

#define PLGRID_ROW_H 140   /* a row: the 100 px picture, the name under it, a little air */
#define PLGRID_GAP   8

typedef struct { void (*open)(long pid, const char *name); void (*create)(void); } plgrid_actions_t;

/* The playlists to show (ids[i] / names[i], n of them): kept by pointer until the next call, and read for each one's covers
 * (call it inside the Library's database read). Replaces the previous data. */
void plgrid_set(const long *ids, const char (*names)[MDB_STR], int n, const plgrid_actions_t *act);
int plgrid_row_count(void);
void plgrid_bind(row_slot_t *slot, int fresh);          /* the row_bind_t for row_pool_start */
/* After row_pool_start succeeded: hook scrolling and arriving covers and draw the first covers. */
void plgrid_attach(row_pool_t *pool, lv_obj_t *list);
/* The grid is going away (another view, or a rebuild): stop the cover requests, clear every picture, forget the data.
 * Call it while the rows still exist, before they are cleaned. */
void plgrid_detach(void);

#endif
