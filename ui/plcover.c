/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "plcover.h"
#include <stdio.h>
#include <string.h>

static int album_blank(const char *a){ return !a || !a[0]; }

int plcover_pick(const plcover_song_t *s, int n, int out[PLCOVER_MAX]){
    int k = 0;
    for(int i = 0; s && i < n && k < PLCOVER_MAX; i++){
        int seen = 0;
        for(int j = 0; j < k && !seen; j++){
            const plcover_song_t *p = &s[out[j]];
            if(s[i].path && p->path && !strcmp(s[i].path, p->path)) seen = 1;
            else if(!album_blank(s[i].album) && !album_blank(p->album) && !strcmp(s[i].album, p->album)) seen = 1;
        }
        if(!seen) out[k++] = i;
    }
    return k;
}

plcover_layout_t plcover_layout(int found, int quad[PLCOVER_MAX]){
    if(found <= 0) return PLCOVER_NONE;
    if(found > PLCOVER_MAX) found = PLCOVER_MAX;
    if(found == 1){ quad[0] = 0; return PLCOVER_WHOLE; }
    for(int q = 0; q < PLCOVER_MAX; q++) quad[q] = q % found;
    return PLCOVER_QUAD;
}

int plcover_window(int first, int last, int total, int slack, int *lo, int *hi){
    if(total <= 0 || first > last) return 0;
    int a = first - slack, b = last + slack;
    if(a < 0) a = 0;
    if(b > total - 1) b = total - 1;
    if(a > b) return 0;
    *lo = a; *hi = b;
    return b - a + 1;
}

void plcover_dur_text(int dur_ms, char *out, int cap){
    if(!out || cap <= 0) return;
    out[0] = 0;
    if(dur_ms <= 0) return;
    long long sec = ((long long)dur_ms + 500) / 1000;
    snprintf(out, (size_t)cap, "%lld:%02lld", sec / 60, sec % 60);
}

int plcover_grid_rows(int playlists){
    if(playlists < 0) playlists = 0;
    return (playlists + 1 + 1) / 2;
}
plcard_kind_t plcover_grid_card(int row, int col, int playlists, int *playlist_index){
    if(playlist_index) *playlist_index = -1;
    if(row < 0 || col < 0 || col > 1 || playlists < 0) return PLCARD_NONE;
    long c = (long)row * 2 + col;
    if(c < playlists){ if(playlist_index) *playlist_index = (int)c; return PLCARD_PLAYLIST; }
    return c == playlists ? PLCARD_NEW : PLCARD_NONE;
}
