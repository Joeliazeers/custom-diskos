/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* plmatch.c - see plmatch.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "plmatch.h"
#include <string.h>

int plmatch(const char *const *names, int n, const char *q, int *out, int cap){
    if(!q || !q[0] || !names) return 0;
    int k = 0;
    for(int i = 0; i < n && k < cap; i++)
        if(names[i] && strcasestr(names[i], q)) out[k++] = i;
    return k;
}
