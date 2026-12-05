/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* plmatch.h - which playlist names a search query finds (case-insensitive substring, like the song search). Pure,
 * tested on the host. */
#ifndef PLMATCH_H
#define PLMATCH_H

/* Writes the indices of the names containing q (list order) to out, up to cap; returns how many. An empty or NULL
 * query finds none; a NULL name never matches. */
int plmatch(const char *const *names, int n, const char *q, int *out, int cap);

#endif
