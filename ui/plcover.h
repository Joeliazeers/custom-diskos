/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* plcover.h - which covers a playlist card shows, how they tile, which rows are near enough the viewport to need one,
 * and a row's duration text. Pure logic: no LVGL, no database. */
#ifndef PLCOVER_H
#define PLCOVER_H

#define PLCOVER_MAX 4

/* One playlist song. album may be NULL or "" (no album tag: the song counts as its own album). */
typedef struct { const char *album; const char *path; } plcover_song_t;

/* Indices (into s) of the first song of each distinct album, in order, at most PLCOVER_MAX. A song whose path was
 * already picked is skipped, so the same song twice is one decode. Returns how many were picked. */
int plcover_pick(const plcover_song_t *s, int n, int out[PLCOVER_MAX]);

typedef enum { PLCOVER_NONE = 0, PLCOVER_WHOLE = 1, PLCOVER_QUAD = 4 } plcover_layout_t;

/* How `found` covers fill a card: none, one whole, or four quadrants where quad[q] says which cover (0..found-1)
 * goes in quadrant q (top-left, top-right, bottom-left, bottom-right); fewer than four repeat from the first. */
plcover_layout_t plcover_layout(int found, int quad[PLCOVER_MAX]);

/* Rows that need a cover: first-slack .. last+slack clamped to [0,total-1]. Returns how many; 0 when total <= 0 or
 * first > last (lo and hi are then untouched). */
int plcover_window(int first, int last, int total, int slack, int *lo, int *hi);

/* A row's duration as m:ss (nearest second, minutes not capped); an empty string when dur_ms <= 0. Always terminated. */
void plcover_dur_text(int dur_ms, char *out, int cap);

typedef enum { PLCARD_NONE = 0, PLCARD_PLAYLIST, PLCARD_NEW } plcard_kind_t;

/* The Playlists grid holds two cards a row: every playlist in order, then one "New playlist" card. Rows for `playlists` playlists. */
int plcover_grid_rows(int playlists);
/* What sits at (row, col 0..1): a playlist (*playlist_index set, else -1), the New card, or nothing. */
plcard_kind_t plcover_grid_card(int row, int col, int playlists, int *playlist_index);

#endif
