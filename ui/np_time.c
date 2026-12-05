/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* np_time.c - the Stock Now Playing time line (see np_time.h). */
#include "np_time.h"
#include <stdio.h>

void np_time_text(char *out, size_t n, const char *elapsed, long span_ms){
    if(!out || !n) return;
    if(!elapsed) elapsed = "";
    if(span_ms <= 0){ snprintf(out, n, "%s", elapsed); return; }
    long total = span_ms / 1000, sec = total % 60, hr = total / 3600;
    if(hr > 999) hr = 999;
    if(hr > 0) snprintf(out, n, "%s / %ld:%02ld:%02ld", elapsed, hr, (total / 60) % 60, sec);
    else snprintf(out, n, "%s / %ld:%02ld", elapsed, total / 60, sec);
}
