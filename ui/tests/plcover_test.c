/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for plcover.c: which covers a playlist shows, how they tile, which rows need one. */
#include <stdio.h>
#include <string.h>
#include "plcover.h"

static int g_fail;
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); g_fail = 1; } }while(0)

static void test_pick_first_song_of_each_distinct_album(void){
    plcover_song_t s[] = { {"A","p1"}, {"A","p2"}, {"B","p3"}, {"C","p4"}, {"D","p5"}, {"E","p6"} };
    int o[PLCOVER_MAX] = {-1,-1,-1,-1};
    CHECK(plcover_pick(s, 6, o) == 4, "six songs over five albums give four picks (the cap)");
    CHECK(o[0]==0 && o[1]==2 && o[2]==3 && o[3]==4, "first song of A, B, C, D in order");
}
static void test_pick_one_album_gives_one(void){
    plcover_song_t s[] = { {"A","p1"}, {"A","p2"} };
    int o[PLCOVER_MAX];
    CHECK(plcover_pick(s, 2, o) == 1 && o[0] == 0, "two songs of one album give one cover");
}
static void test_pick_untagged_songs_are_their_own_albums(void){
    plcover_song_t s[] = { {"","p1"}, {"","p2"}, {NULL,"p3"} };
    int o[PLCOVER_MAX];
    CHECK(plcover_pick(s, 3, o) == 3, "empty and NULL albums are never merged");
}
static void test_pick_skips_a_repeated_path(void){
    plcover_song_t s[] = { {"","p1"}, {"","p1"} };
    int o[PLCOVER_MAX];
    CHECK(plcover_pick(s, 2, o) == 1 && o[0] == 0, "the same song twice is one cover, not two decodes");
}
static void test_pick_empty(void){
    int o[PLCOVER_MAX];
    CHECK(plcover_pick(NULL, 0, o) == 0, "no songs give no covers");
}
static void test_layout(void){
    int q[PLCOVER_MAX];
    CHECK(plcover_layout(0, q) == PLCOVER_NONE, "0 found: none");
    CHECK(plcover_layout(1, q) == PLCOVER_WHOLE && q[0] == 0, "1 found: whole");
    CHECK(plcover_layout(2, q) == PLCOVER_QUAD && q[0]==0 && q[1]==1 && q[2]==0 && q[3]==1, "2 found: 0,1,0,1");
    CHECK(plcover_layout(3, q) == PLCOVER_QUAD && q[0]==0 && q[1]==1 && q[2]==2 && q[3]==0, "3 found: 0,1,2,0");
    CHECK(plcover_layout(4, q) == PLCOVER_QUAD && q[0]==0 && q[1]==1 && q[2]==2 && q[3]==3, "4 found: 0,1,2,3");
}
static void test_window(void){
    int lo, hi;
    CHECK(plcover_window(5, 8, 100, 1, &lo, &hi) == 6 && lo == 4 && hi == 9, "rows 5..8 with one spare each side");
    CHECK(plcover_window(0, 3, 100, 1, &lo, &hi) == 5 && lo == 0 && hi == 4, "clamped at the top");
    CHECK(plcover_window(98, 99, 100, 1, &lo, &hi) == 3 && lo == 97 && hi == 99, "clamped at the bottom");
    CHECK(plcover_window(0, 0, 0, 1, &lo, &hi) == 0, "an empty list needs nothing");
    CHECK(plcover_window(5, 2, 100, 1, &lo, &hi) == 0, "first after last needs nothing");
}
static void test_dur_text(void){
    char b[16];
    plcover_dur_text(204471, b, sizeof b); CHECK(!strcmp(b, "3:24"), "204471 ms is 3:24");
    plcover_dur_text(59500, b, sizeof b);  CHECK(!strcmp(b, "1:00"), "59.5 s rounds up to 1:00");
    plcover_dur_text(5000, b, sizeof b);   CHECK(!strcmp(b, "0:05"), "5 s is 0:05");
    plcover_dur_text(3600000, b, sizeof b);CHECK(!strcmp(b, "60:00"), "minutes are not capped at 59");
    plcover_dur_text(0, b, sizeof b);      CHECK(b[0] == 0, "0 ms is empty");
    plcover_dur_text(-1, b, sizeof b);     CHECK(b[0] == 0, "negative is empty");
    char s[3]; plcover_dur_text(204471, s, sizeof s);
    CHECK(strlen(s) < sizeof s, "a 3-byte buffer is cut and stays NUL-terminated");
}
static void test_grid_rows(void){
    CHECK(plcover_grid_rows(0) == 1, "no playlists: one row holding only the New card");
    CHECK(plcover_grid_rows(1) == 1, "one playlist and New fit one row");
    CHECK(plcover_grid_rows(2) == 2, "two playlists and New need two rows");
    CHECK(plcover_grid_rows(3) == 2, "three playlists and New fill two rows");
    CHECK(plcover_grid_rows(4) == 3, "four playlists and New need three rows");
}
static void test_grid_cards(void){
    int pi = -9;
    CHECK(plcover_grid_card(0, 0, 0, &pi) == PLCARD_NEW && pi == -1, "no playlists: the first card is New");
    CHECK(plcover_grid_card(0, 1, 0, &pi) == PLCARD_NONE, "and the second is empty");
    CHECK(plcover_grid_card(0, 0, 2, &pi) == PLCARD_PLAYLIST && pi == 0, "row 0 col 0 is playlist 0");
    CHECK(plcover_grid_card(0, 1, 2, &pi) == PLCARD_PLAYLIST && pi == 1, "row 0 col 1 is playlist 1");
    CHECK(plcover_grid_card(1, 0, 2, &pi) == PLCARD_NEW, "the New card comes right after the last playlist");
    CHECK(plcover_grid_card(1, 1, 2, &pi) == PLCARD_NONE, "then nothing");
    CHECK(plcover_grid_card(1, 1, 3, &pi) == PLCARD_NEW, "three playlists: New is the last card of row 1");
    CHECK(plcover_grid_card(5, 0, 3, &pi) == PLCARD_NONE && plcover_grid_card(-1, 0, 3, &pi) == PLCARD_NONE, "out of range is empty");
    CHECK(plcover_grid_card(0, 0, 2, NULL) == PLCARD_PLAYLIST, "the index out-parameter is optional");
}
int main(void){
    test_pick_first_song_of_each_distinct_album(); test_pick_one_album_gives_one();
    test_pick_untagged_songs_are_their_own_albums(); test_pick_skips_a_repeated_path(); test_pick_empty();
    test_layout(); test_window(); test_dur_text(); test_grid_rows(); test_grid_cards();
    if(g_fail){ fprintf(stderr, "plcover_test: FAILED\n"); return 1; }
    printf("plcover_test: all passed\n"); return 0;
}
