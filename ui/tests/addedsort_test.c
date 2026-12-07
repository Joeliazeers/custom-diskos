/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for addedsort.c: the order of the "Recently Added" list. */
#include <stdio.h>
#include <string.h>
#include "addedsort.h"

static int g_fail;
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); g_fail = 1; } }while(0)
static void order(const added_key_t *k, int n, char *out){ out[0] = 0; for(int i = 0; i < n; i++){ char b[8]; snprintf(b, sizeof b, "%d,", k[i].idx); strcat(out, b); } }

static void test_newest_album_first_tracks_in_play_order(void){
    /* A (tracks 1,2) copied at t=100/101, but track 2's file was written first; B copied later at t=500. */
    added_key_t k[] = { {"A", 101, 1, 1, 0, 0}, {"A", 100, 1, 2, 1, 0}, {"B", 500, 1, 1, 2, 0}, {"B", 501, 1, 2, 3, 0} };
    char o[64]; added_sort(k, 4); order(k, 4, o);
    CHECK(!strcmp(o, "2,3,0,1,"), "album B (newest) first, then A; each in track order");
}
static void test_interleaved_mtimes_keep_albums_together(void){
    added_key_t k[] = { {"A", 10, 1, 1, 0, 0}, {"B", 20, 1, 1, 1, 0}, {"A", 30, 1, 2, 2, 0}, {"B", 15, 1, 2, 3, 0} };
    char o[64]; added_sort(k, 4); order(k, 4, o);
    CHECK(!strcmp(o, "0,2,1,3,"), "A newest song is 30 so A leads; B stays together after it");
}
static void test_tie_goes_by_album_name(void){
    added_key_t k[] = { {"Zed", 50, 1, 1, 0, 0}, {"Abe", 50, 1, 1, 1, 0} };
    char o[64]; added_sort(k, 2); order(k, 2, o);
    CHECK(!strcmp(o, "1,0,"), "equal newest time: album name ascending");
}
static void test_disc_before_track(void){
    added_key_t k[] = { {"A", 9, 2, 1, 0, 0}, {"A", 9, 1, 5, 1, 0}, {"A", 9, 1, 2, 2, 0} };
    char o[64]; added_sort(k, 3); order(k, 3, o);
    CHECK(!strcmp(o, "2,1,0,"), "disc 1 track 2, disc 1 track 5, then disc 2 track 1");
}
static void test_no_album_songs_stand_alone(void){
    added_key_t k[] = { {NULL, 10, 0, 0, 0, 0}, {"", 40, 0, 0, 1, 0}, {"A", 30, 1, 1, 2, 0}, {"", 20, 0, 0, 3, 0} };
    char o[64]; added_sort(k, 4); order(k, 4, o);
    CHECK(!strcmp(o, "1,2,3,0,"), "untagged songs are not merged into one group; each sorts by its own time");
}
static void test_empty_and_single(void){
    added_key_t one = {"A", 1, 1, 1, 7, 0}; added_sort(&one, 1); CHECK(one.idx == 7, "single song unchanged");
    added_sort(NULL, 0);
}
int main(void){
    test_newest_album_first_tracks_in_play_order(); test_interleaved_mtimes_keep_albums_together(); test_tie_goes_by_album_name();
    test_disc_before_track(); test_no_album_songs_stand_alone(); test_empty_and_single();
    if(g_fail){ fprintf(stderr, "addedsort_test FAILED\n"); return 1; }
    printf("addedsort_test: all passed\n"); return 0;
}
