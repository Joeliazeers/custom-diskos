/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* addedsort.c - the order of the Library's "Recently Added" list. See addedsort.h. */
#include <stdlib.h>
#include <string.h>
#include "addedsort.h"

static const char *alb(const added_key_t *a){ return a->album ? a->album : ""; }

/* Pass 1: gather one album's songs together (songs with no album go last, one by one) so its newest time can be read off. */
static int by_album(const void *x, const void *y){
    const added_key_t *a = x, *b = y;
    int na = !alb(a)[0], nb = !alb(b)[0];
    if(na != nb) return na - nb;
    if(!na){ int c = strcmp(alb(a), alb(b)); if(c) return c; }
    return (a->idx > b->idx) - (a->idx < b->idx);
}
/* Pass 2: newest group first; a tie by album name; inside an album by disc, track, then the caller's row number. */
static int by_newest(const void *x, const void *y){
    const added_key_t *a = x, *b = y;
    if(a->gmax != b->gmax) return a->gmax < b->gmax ? 1 : -1;
    int c = strcmp(alb(a), alb(b)); if(c) return c;
    if(a->disc != b->disc) return a->disc < b->disc ? -1 : 1;
    if(a->track != b->track) return a->track < b->track ? -1 : 1;
    return (a->idx > b->idx) - (a->idx < b->idx);
}

void added_sort(added_key_t *k, int n){
    if(!k || n < 2){ if(k && n == 1) k[0].gmax = k[0].mtime; return; }
    qsort(k, (size_t)n, sizeof *k, by_album);
    for(int i = 0; i < n; ){
        int j = i + 1;
        if(alb(&k[i])[0]) while(j < n && !strcmp(alb(&k[j]), alb(&k[i]))) j++;
        long m = k[i].mtime;
        for(int t = i + 1; t < j; t++) if(k[t].mtime > m) m = k[t].mtime;
        for(int t = i; t < j; t++) k[t].gmax = m;
        i = j;
    }
    qsort(k, (size_t)n, sizeof *k, by_newest);
}
