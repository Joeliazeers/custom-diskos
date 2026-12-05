/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* genbox.h - a one-slot hand-over from short-lived worker threads to the UI thread where only the newest generation
 * wins: a slow older worker finishing after a newer one never replaces its result. The caller holds its own lock
 * around every call; pure, tested on the host. Generations only increase. */
#ifndef GENBOX_H
#define GENBOX_H

typedef struct { unsigned gen; void *buf; int set; } genbox_t;

/* Offer a worker's result (buf may be NULL: "found nothing"). Returns the buffer the caller must free: the one it
 * replaced, or buf itself when a newer result is already waiting. */
void *genbox_put(genbox_t *g, unsigned gen, void *buf);
/* Take the waiting result: its buffer (owned by the caller now) and its gen; NULL when none (or an empty result). */
void *genbox_take(genbox_t *g, unsigned *gen);
/* As genbox_take, with *got = 1 when a result (even an empty one) was waiting. */
void *genbox_take_ex(genbox_t *g, unsigned *gen, int *got);

#endif
