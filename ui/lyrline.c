/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* lyrline.c - see lyrline.h. Sized like lyrics.c's timed view (400 lines, 16 KB of text). */
#include "lyrline.h"
/* lrc.h is a header of static helpers; this file uses only the parser and the index, not the embedded-tag reader */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "lrc.h"
#pragma GCC diagnostic pop

#define LL_MAXL 400
static lrc_line_t g_lines[LL_MAXL];
static char g_text[16384];
static int g_n;

int lyrline_load(const char *lrc){
    int synced = 0;
    g_n = 0;
    if(!lrc) return 0;
    int n = lrc_parse(lrc, g_lines, LL_MAXL, g_text, sizeof g_text, NULL, 0, &synced);
    g_n = synced ? n : 0;
    return g_n > 0;
}
void lyrline_clear(void){ g_n = 0; }
int lyrline_timed(void){ return g_n > 0; }
int lyrline_index(long ms){ return g_n > 0 ? lrc_index_at(g_lines, g_n, ms) : -1; }
const char *lyrline_at(long ms){
    int i = lyrline_index(ms);
    return i >= 0 ? g_text + g_lines[i].text : "";
}
