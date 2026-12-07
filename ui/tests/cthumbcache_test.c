/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for cthumbcache.c: the bounded small-cover cache and its request queue. */
#include <stdio.h>
#include <string.h>
#include "cthumbcache.h"

static int g_fail;
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); g_fail = 1; } }while(0)

static void test_key_depends_on_path_and_size(void){
    CHECK(ctc_key("/a/1.flac", 42) == ctc_key("/a/1.flac", 42), "same path and size give the same key");
    CHECK(ctc_key("/a/1.flac", 42) != ctc_key("/a/2.flac", 42), "another path gives another key");
    CHECK(ctc_key("/a/1.flac", 42) != ctc_key("/a/1.flac", 50), "another size gives another key");
}
static void test_reserve_is_pending_and_never_duplicated(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    uint64_t k = ctc_key("/a", 42); int ev = 7; ctc_state_t s;
    int slot = ctc_reserve(&c, k, &ev);
    CHECK(slot >= 0 && ev == -1, "a free slot is taken without evicting anything");
    CHECK(ctc_lookup(&c, k, &s) == slot && s == CTC_PENDING, "a reserved key looks up as pending");
    CHECK(ctc_reserve(&c, k, &ev) == slot, "reserving the same key again returns its slot, no second request");
}
static void test_failed_is_remembered(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    uint64_t k = ctc_key("/bad", 42); ctc_state_t s;
    int slot = ctc_reserve(&c, k, NULL);
    CHECK(ctc_finish(&c, slot, k, 0) == 1, "finish applies to the slot that still holds the key");
    CHECK(ctc_lookup(&c, k, &s) == slot && s == CTC_FAILED, "an unreadable cover is remembered as failed");
    ctc_new_frame(&c);
    CHECK(ctc_lookup(&c, k, &s) == slot && s == CTC_FAILED, "and stays failed in later frames, so there is no retry storm");
    CHECK(ctc_next_pending(&c) == -1, "a failed entry is not queued again");
}
static void test_ready(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    uint64_t k = ctc_key("/ok", 42); ctc_state_t s;
    int slot = ctc_reserve(&c, k, NULL); ctc_finish(&c, slot, k, 1);
    CHECK(ctc_lookup(&c, k, &s) == slot && s == CTC_READY, "a decoded cover is ready");
}
static void test_evicts_least_recent_not_used_this_frame(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    uint64_t A = ctc_key("/A", 42), B = ctc_key("/B", 42), C = ctc_key("/C", 42), D = ctc_key("/D", 42);
    int sa = ctc_reserve(&c, A, NULL), sb = ctc_reserve(&c, B, NULL), sc = ctc_reserve(&c, C, NULL);
    (void)sa; (void)sc;
    ctc_new_frame(&c);
    ctc_state_t s; ctc_lookup(&c, A, &s); ctc_lookup(&c, C, &s);
    int ev = -2, sd = ctc_reserve(&c, D, &ev);
    CHECK(sd == sb && ev == sb, "D takes B's slot: B was the one not touched this frame");
    CHECK(ctc_lookup(&c, B, &s) == -1, "B is gone");
    CHECK(ctc_lookup(&c, A, &s) >= 0 && ctc_lookup(&c, C, &s) >= 0, "A and C stay");
}
static void test_everything_in_use_this_frame_refuses(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    ctc_reserve(&c, ctc_key("/A", 42), NULL); ctc_reserve(&c, ctc_key("/B", 42), NULL); ctc_reserve(&c, ctc_key("/C", 42), NULL);
    CHECK(ctc_reserve(&c, ctc_key("/D", 42), NULL) == -1, "no slot is stolen from what is on screen right now");
}
static void test_next_pending_is_the_most_recently_touched(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    uint64_t A = ctc_key("/A", 42), B = ctc_key("/B", 42), C = ctc_key("/C", 42); ctc_state_t s;
    int sa = ctc_reserve(&c, A, NULL), sb = ctc_reserve(&c, B, NULL), sc = ctc_reserve(&c, C, NULL);
    ctc_finish(&c, sc, C, 1);
    ctc_lookup(&c, A, &s);
    CHECK(ctc_next_pending(&c) == sa, "A was touched last among the pending ones");
    ctc_finish(&c, sa, A, 1);
    CHECK(ctc_next_pending(&c) == sb, "then B");
    ctc_finish(&c, sb, B, 1);
    CHECK(ctc_next_pending(&c) == -1, "then nothing");
}
static void test_stale_pending_is_dropped(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    uint64_t A = ctc_key("/A", 42), B = ctc_key("/B", 42); ctc_state_t s;
    ctc_reserve(&c, A, NULL); ctc_reserve(&c, B, NULL);
    ctc_new_frame(&c); ctc_lookup(&c, B, &s);
    CHECK(ctc_drop_stale_pending(&c) == 1, "only A, not touched this frame, is dropped");
    CHECK(ctc_lookup(&c, A, &s) == -1 && ctc_lookup(&c, B, &s) >= 0, "B still pending, A gone");
}
static void test_late_result_for_a_reassigned_slot_is_refused(void){
    ctc_entry_t st[2]; ctc_t c; ctc_init(&c, st, 2);
    uint64_t A = ctc_key("/A", 42), B = ctc_key("/B", 42), C = ctc_key("/C", 42); ctc_state_t s;
    int sa = ctc_reserve(&c, A, NULL); ctc_reserve(&c, B, NULL);
    ctc_new_frame(&c); ctc_lookup(&c, B, &s);
    int sc = ctc_reserve(&c, C, NULL);
    CHECK(sc == sa, "C takes A's slot");
    CHECK(ctc_finish(&c, sa, A, 1) == 0, "A's late result is refused: the slot belongs to C now");
    CHECK(ctc_lookup(&c, C, &s) == sc && s == CTC_PENDING, "C is untouched, still pending");
}
static void test_free_slot_is_used_before_evicting(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    ctc_reserve(&c, ctc_key("/A", 42), NULL); ctc_reserve(&c, ctc_key("/B", 42), NULL);
    ctc_new_frame(&c);
    int ev = -2; int s3 = ctc_reserve(&c, ctc_key("/C", 42), &ev);
    CHECK(s3 >= 0 && ev == -1, "an empty slot is used before anything is evicted");
}
static void test_abort_frees_a_pending_entry_for_a_later_retry(void){
    ctc_entry_t st[3]; ctc_t c; ctc_init(&c, st, 3);
    uint64_t A = ctc_key("/A", 42), B = ctc_key("/B", 42); ctc_state_t s;
    int sa = ctc_reserve(&c, A, NULL), sb = ctc_reserve(&c, B, NULL);
    CHECK(ctc_abort(&c, sa, B) == 0, "a wrong key is refused");
    CHECK(ctc_abort(&c, sa, A) == 1 && ctc_lookup(&c, A, &s) == -1, "a pending entry is released: a later get asks again");
    ctc_finish(&c, sb, B, 1);
    CHECK(ctc_abort(&c, sb, B) == 0 && ctc_lookup(&c, B, &s) == sb && s == CTC_READY, "a ready cover is never aborted");
}
static void test_victim_is_the_oldest_ready_cover_not_on_screen(void){
    ctc_entry_t st[4]; ctc_t c; ctc_init(&c, st, 4);
    uint64_t A = ctc_key("/A", 42), B = ctc_key("/B", 42), C = ctc_key("/C", 42), D = ctc_key("/D", 42); ctc_state_t s;
    int sa = ctc_reserve(&c, A, NULL), sb = ctc_reserve(&c, B, NULL), sc = ctc_reserve(&c, C, NULL), sd = ctc_reserve(&c, D, NULL);
    ctc_finish(&c, sa, A, 1); ctc_finish(&c, sb, B, 1); ctc_finish(&c, sc, C, 0);   /* D stays pending */
    CHECK(ctc_victim(&c) == -1, "everything was touched this frame: nothing may be freed");
    ctc_new_frame(&c); ctc_lookup(&c, B, &s);
    CHECK(ctc_victim(&c) == sa, "A: the oldest ready cover not asked for this frame (C has no pixels, D is pending)");
    CHECK(ctc_release(&c, sb) == 0, "B is on screen this frame: refused");
    CHECK(ctc_release(&c, sc) == 0 && ctc_release(&c, sd) == 0, "a failed or pending entry holds no pixels: not released here");
    CHECK(ctc_release(&c, sa) == 1 && ctc_lookup(&c, A, &s) == -1, "A is released and gone");
    CHECK(ctc_victim(&c) == -1, "B is the only ready one left and it is on screen");
}
int main(void){
    test_key_depends_on_path_and_size(); test_reserve_is_pending_and_never_duplicated(); test_failed_is_remembered();
    test_ready(); test_evicts_least_recent_not_used_this_frame(); test_everything_in_use_this_frame_refuses();
    test_next_pending_is_the_most_recently_touched(); test_stale_pending_is_dropped();
    test_late_result_for_a_reassigned_slot_is_refused(); test_free_slot_is_used_before_evicting(); test_abort_frees_a_pending_entry_for_a_later_retry(); test_victim_is_the_oldest_ready_cover_not_on_screen();
    if(g_fail){ fprintf(stderr, "cthumbcache_test: FAILED\n"); return 1; }
    printf("cthumbcache_test: all passed\n"); return 0;
}
