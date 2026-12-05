/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* np_time.h - the Stock Now Playing time line. Pure, tested on the host. */
#ifndef NP_TIME_H
#define NP_TIME_H
#include <stddef.h>

/* "<elapsed> / <length>" into out (n bytes, always terminated). The length is M:SS, or H:MM:SS from an hour, cut
 * down to whole seconds as ui.c's mmss() does. With no length known (span_ms <= 0) only the elapsed text. */
void np_time_text(char *out, size_t n, const char *elapsed, long span_ms);

#endif
