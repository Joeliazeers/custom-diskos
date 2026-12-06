/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* qspage.h - how many Quick Settings tiles fit, and which page a tile is on. Pure, tested on the host. */
#ifndef QSPAGE_H
#define QSPAGE_H

/* Tiles one page holds: 6 (two rows of three), or 5 when the Playback controls row takes the space of one. */
int qs_page_cap(int transport);
/* Tiles the drawer shows in all: one page's worth, or two pages' worth when the theme pages (paged != 0). */
int qs_total_cap(int transport, int paged);
/* Pages for n enabled tiles: 2 when paged and n exceeds one page, else 1 (also for n <= 0). */
int qs_pages_needed(int n, int transport, int paged);
/* The page (0 or 1) of the tile at position idx in the enabled list. */
int qs_page_of(int idx, int transport);

#endif
