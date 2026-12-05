/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* genbox.c - see genbox.h. */
#include "genbox.h"
#include <stddef.h>

void *genbox_put(genbox_t *g, unsigned gen, void *buf){
    if(g->set && g->gen > gen) return buf;   /* a newer result is already waiting: drop this one */
    void *old = g->set ? g->buf : NULL;
    g->gen = gen; g->buf = buf; g->set = 1;
    return old;
}
void *genbox_take_ex(genbox_t *g, unsigned *gen, int *got){
    *got = g->set;
    if(!g->set) return NULL;
    void *b = g->buf;
    *gen = g->gen; g->buf = NULL; g->set = 0;
    return b;
}
void *genbox_take(genbox_t *g, unsigned *gen){ int got; return genbox_take_ex(g, gen, &got); }
