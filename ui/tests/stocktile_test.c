/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for the embedded Playlists tile picture (stock_tile_playlist.c). */
#include <stdio.h>
#include <stdlib.h>
#include "stock_tile_playlist.h"

static int g_fail;
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); g_fail = 1; } }while(0)
static const unsigned char *px(int x, int y){ return stock_tile_playlist_px + ((size_t)y * STOCK_TILE_PLAYLIST_W + x) * 4; }

static void test_size_matches_the_stock_tiles(void){
    CHECK(STOCK_TILE_PLAYLIST_W == 146 && STOCK_TILE_PLAYLIST_H == 143, "146 x 143, like the firmware's tile pictures");
    CHECK(sizeof stock_tile_playlist_px == (size_t)STOCK_TILE_PLAYLIST_W * STOCK_TILE_PLAYLIST_H * 4, "exactly w * h * 4 bytes");
}
static void test_corners_are_transparent(void){
    CHECK(px(0, 0)[3] == 0, "top-left corner is transparent");
    CHECK(px(STOCK_TILE_PLAYLIST_W - 1, STOCK_TILE_PLAYLIST_H - 1)[3] == 0, "bottom-right corner is transparent");
}
static void test_body_is_opaque_purple_in_bgra_order(void){
    const unsigned char *p = px(60, 100);
    CHECK(p[3] >= 250, "a point inside the tile body is opaque");
    CHECK(abs(p[0] - 197) <= 2 && abs(p[1] - 91) <= 2 && abs(p[2] - 177) <= 2, "bytes are B,G,R,A: purple is (197,91,177), not swapped (R and B differ by 20)");
}
static void test_glyph_is_opaque_white(void){
    const unsigned char *p = px(73, 71);
    CHECK(p[0] == 255 && p[1] == 255 && p[2] == 255 && p[3] == 255, "the list glyph is opaque white");
}
int main(void){
    test_size_matches_the_stock_tiles(); test_corners_are_transparent();
    test_body_is_opaque_purple_in_bgra_order(); test_glyph_is_opaque_white();
    if(g_fail){ fprintf(stderr, "stocktile_test: FAILED\n"); return 1; }
    printf("stocktile_test: all passed\n"); return 0;
}
