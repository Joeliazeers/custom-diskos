/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* addedload.h - the file times behind "Recently Added", read off the UI thread: one stat() a song on the card is too slow
 * to wait for on a large library. The UI thread reads the rows from the database, hands them over, and asks again later;
 * the finished order is kept until the library changes. No database or LVGL use here. */
#ifndef ADDEDLOAD_H
#define ADDEDLOAD_H
#include <stdint.h>

#define ADDEDLOAD_MAX 100            /* ids kept */

typedef struct { char *path, *album; long fallback; int disc, track, id; } addedload_row_t;   /* path and album are heap strings */

/* Starts the worker for the library state `key`. Takes the rows (array and strings) in every case.
 * 1 = working (or already busy with an earlier request), 0 = could not start. */
int addedload_start(addedload_row_t *rows, int n, uint64_t key);
/* 1 while a worker runs. */
int addedload_busy(void);
/* The finished order for `key`: fills ids (newest album first, tracks in play order) and returns how many, or -1 when there
 * is none. An order built while not one file could be read is returned once and not kept. */
int addedload_get(uint64_t key, int *ids, int cap);

#endif
