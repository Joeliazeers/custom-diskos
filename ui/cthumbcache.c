/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "cthumbcache.h"
#include <string.h>

uint64_t ctc_key(const char *path, int px){
    uint64_t h = 1469598103934665603ULL;
    for(const unsigned char *p = (const unsigned char *)(path ? path : ""); *p; p++){ h ^= *p; h *= 1099511628211ULL; }
    h ^= (uint64_t)(unsigned)px; h *= 1099511628211ULL;
    return h;
}
void ctc_init(ctc_t *c, ctc_entry_t *storage, int n){
    memset(storage, 0, sizeof *storage * (size_t)n);
    c->e = storage; c->n = n; c->frame = 1; c->seq = 0;   /* frame 1: a never-used slot (used_frame 0) is never "used this frame" */
}
void ctc_new_frame(ctc_t *c){ c->frame++; }
static void touch(ctc_t *c, ctc_entry_t *e){ e->used_frame = c->frame; e->seq = ++c->seq; }
int ctc_lookup(ctc_t *c, uint64_t key, ctc_state_t *st){
    for(int i = 0; i < c->n; i++)
        if(c->e[i].st != CTC_FREE && c->e[i].key == key){ touch(c, &c->e[i]); if(st) *st = c->e[i].st; return i; }
    return -1;
}
int ctc_reserve(ctc_t *c, uint64_t key, int *evicted){
    if(evicted) *evicted = -1;
    int hit = ctc_lookup(c, key, NULL);
    if(hit >= 0) return hit;
    int slot = -1;
    for(int i = 0; i < c->n; i++) if(c->e[i].st == CTC_FREE){ slot = i; break; }
    if(slot < 0){
        for(int i = 0; i < c->n; i++){
            if(c->e[i].used_frame == c->frame) continue;
            if(slot < 0 || c->e[i].seq < c->e[slot].seq) slot = i;
        }
        if(slot < 0) return -1;
        if(evicted) *evicted = slot;
    }
    c->e[slot].key = key; c->e[slot].st = CTC_PENDING; touch(c, &c->e[slot]);
    return slot;
}
int ctc_finish(ctc_t *c, int slot, uint64_t key, int ok){
    if(slot < 0 || slot >= c->n) return 0;
    ctc_entry_t *e = &c->e[slot];
    if(e->st != CTC_PENDING || e->key != key) return 0;
    e->st = ok ? CTC_READY : CTC_FAILED;
    return 1;
}
int ctc_abort(ctc_t *c, int slot, uint64_t key){
    if(slot < 0 || slot >= c->n) return 0;
    ctc_entry_t *e = &c->e[slot];
    if(e->st != CTC_PENDING || e->key != key) return 0;
    memset(e, 0, sizeof *e);
    return 1;
}
int ctc_victim(const ctc_t *c){
    int best = -1;
    for(int i = 0; i < c->n; i++){
        if(c->e[i].st != CTC_READY || c->e[i].used_frame == c->frame) continue;
        if(best < 0 || c->e[i].seq < c->e[best].seq) best = i;
    }
    return best;
}
int ctc_release(ctc_t *c, int slot){
    if(slot < 0 || slot >= c->n) return 0;
    ctc_entry_t *e = &c->e[slot];
    if(e->st != CTC_READY || e->used_frame == c->frame) return 0;
    memset(e, 0, sizeof *e);
    return 1;
}
int ctc_next_pending(ctc_t *c){
    int best = -1;
    for(int i = 0; i < c->n; i++)
        if(c->e[i].st == CTC_PENDING && (best < 0 || c->e[i].seq > c->e[best].seq)) best = i;
    return best;
}
int ctc_drop_stale_pending(ctc_t *c){
    int n = 0;
    for(int i = 0; i < c->n; i++)
        if(c->e[i].st == CTC_PENDING && c->e[i].used_frame != c->frame){ memset(&c->e[i], 0, sizeof c->e[i]); n++; }
    return n;
}
