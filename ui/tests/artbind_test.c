/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include <assert.h>
#include <stdio.h>
#include "artbind.h"

int main(void){
    artbind_t b = {0};
    /* the usual order: details, then the cover */
    assert(artbind_item(&b, 1) == 0 && artbind_notice(&b, 1, 1) == 1 && artbind_item(&b, 2) == 0);

    artbind_reset(&b);                                    /* the cover first: held for the first song */
    assert(artbind_notice(&b, 1, 0) == 0);
    assert(artbind_item(&b, 0) == 0);                     /* still no song */
    assert(artbind_item(&b, 1) == 1);
    assert(artbind_item(&b, 2) == 0);                     /* given once: the next song never inherits it */

    artbind_reset(&b);                                    /* "no cover" before the first song cancels a held one */
    assert(artbind_notice(&b, 1, 0) == 0 && artbind_notice(&b, 0, 0) == 0 && artbind_item(&b, 1) == 0);

    artbind_reset(&b);                                    /* a new session forgets the old session's notice */
    assert(artbind_notice(&b, 1, 0) == 0); artbind_reset(&b); assert(artbind_item(&b, 1) == 0);

    assert(artbind_notice(&b, 0, 3) == 0);
    puts("artbind_test: all passed");
    return 0;
}
