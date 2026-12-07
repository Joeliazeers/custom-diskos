/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* cthumbcache.h - the bookkeeping of the small-cover cache (cthumb.c): which key lives in which slot, whether it is
 * pending, ready or failed, who may be evicted, and which request to decode next. Pure logic: the pixels live in the
 * caller's own array, indexed by slot. Not thread safe: the caller holds its own lock. */
#ifndef CTHUMBCACHE_H
#define CTHUMBCACHE_H
#include <stdint.h>

typedef enum { CTC_FREE = 0, CTC_PENDING, CTC_READY, CTC_FAILED } ctc_state_t;
typedef struct { uint64_t key; ctc_state_t st; unsigned used_frame, seq; } ctc_entry_t;
typedef struct { ctc_entry_t *e; int n; unsigned frame, seq; } ctc_t;

/* 64-bit FNV-1a of the path, mixed with the picture size px. */
uint64_t ctc_key(const char *path, int px);
void ctc_init(ctc_t *c, ctc_entry_t *storage, int n);
/* Entries touched after this call count as "used this frame" and are never evicted in it. */
void ctc_new_frame(ctc_t *c);
/* Slot holding key (state in *st when non-NULL), or -1. Marks it used this frame. */
int ctc_lookup(ctc_t *c, uint64_t key, ctc_state_t *st);
/* The slot for key: an existing one as is, otherwise a new PENDING entry in a free slot or in the least recently used
 * slot not used this frame (*evicted = that slot so the caller frees its pixels, else -1). -1 when every slot is in use
 * this frame. */
int ctc_reserve(ctc_t *c, uint64_t key, int *evicted);
/* A worker's result for slot: 1 and the entry becomes READY (ok) or FAILED; 0 and nothing changes when the slot no longer
 * holds key (it was evicted and reused while decoding), so the caller drops its pixels. */
int ctc_finish(ctc_t *c, int slot, uint64_t key, int ok);
/* A temporary refusal (card busy, decoder busy): releases a PENDING entry still holding key so a later get asks again.
 * 1 released; 0 when the slot is not pending or holds another key. */
int ctc_abort(ctc_t *c, int slot, uint64_t key);
/* Memory pressure: the READY entry touched longest ago that was not used this frame, or -1. Only READY entries hold pixels. */
int ctc_victim(const ctc_t *c);
/* Frees a READY entry not used this frame (the caller frees its pixels); 1 released, 0 refused. */
int ctc_release(ctc_t *c, int slot);
/* The PENDING slot touched most recently, or -1. */
int ctc_next_pending(ctc_t *c);
/* Frees PENDING entries not touched this frame; returns how many. */
int ctc_drop_stale_pending(ctc_t *c);

#endif
