/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* artbind.c - see artbind.h. */
#include "artbind.h"

void artbind_reset(artbind_t *b){ b->held = 0; }

int artbind_notice(artbind_t *b, int has_art, uint64_t item){
    b->held = has_art && !item;
    return has_art && item;
}

int artbind_item(artbind_t *b, uint64_t item){
    if(!b->held || !item) return 0;
    b->held = 0;
    return 1;
}
