/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* addedsort.h - the order of the Library's "Recently Added" list: whole albums, newest first, tracks in play order. */
#ifndef ADDEDSORT_H
#define ADDEDSORT_H

/* One song. album may be NULL or "" (no album tag: the song stands alone). mtime is the file's modification time (seconds).
 * idx is the caller's own row number and is never changed. gmax is filled by added_sort(). */
typedef struct { const char *album; long mtime; int disc, track, idx; long gmax; } added_key_t;

/* Sorts k[0..n) in place: albums by their newest song (newest first), a tie by album name; inside an album by disc, then
 * track, then idx; songs with no album are each their own group, placed by their own mtime. */
void added_sort(added_key_t *k, int n);

#endif
