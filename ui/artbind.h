/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* artbind.h - the AirPlay cover notice that arrives before the first song's details. The notice is bound to the song that
 * is current when it comes in; before the first details there is no song, so it is held and given to the first one.
 * A notice that comes after a song exists is bound as before. The caller holds its own lock. */
#ifndef ARTBIND_H
#define ARTBIND_H
#include <stdint.h>

typedef struct { int held; } artbind_t;

void artbind_reset(artbind_t *b);                         /* a session began or ended */
/* A cover notice (has_art = "a cover was written") for song number `item` (0 = none yet). 1 = it applies now. */
int  artbind_notice(artbind_t *b, int has_art, uint64_t item);
/* The song details changed and the song number is now `item`. 1 = a held notice applies to it. */
int  artbind_item(artbind_t *b, uint64_t item);

#endif
