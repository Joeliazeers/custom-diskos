/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for genbox.c: a one-slot hand-over from worker threads where only the newest generation wins. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "genbox.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

static int a, b, c;   /* distinct addresses stand in for buffers */

static void c_empty_take(void){ genbox_t g = {0}; unsigned gen = 9; CHECK(genbox_take(&g, &gen) == NULL, "nothing"); CASE_DONE(); }
static void c_put_take(void){
    genbox_t g = {0}; unsigned gen = 0;
    CHECK(genbox_put(&g, 3, &a) == NULL, "nothing to free");
    CHECK(genbox_take(&g, &gen) == &a && gen == 3, "taken");
    CHECK(genbox_take(&g, &gen) == NULL, "emptied");
    CASE_DONE();
}
static void c_older_after_newer_is_dropped(void){
    /* the review's case: B (gen 2) lands, then a slow A (gen 1) finishes before the poll */
    genbox_t g = {0}; unsigned gen = 0;
    genbox_put(&g, 2, &b);
    CHECK(genbox_put(&g, 1, &a) == &a, "the older result comes back to be freed");
    CHECK(genbox_take(&g, &gen) == &b && gen == 2, "the newer one stays");
    CASE_DONE();
}
static void c_newer_replaces_older(void){
    genbox_t g = {0}; unsigned gen = 0;
    genbox_put(&g, 1, &a);
    CHECK(genbox_put(&g, 2, &b) == &a, "the replaced one comes back to be freed");
    CHECK(genbox_take(&g, &gen) == &b && gen == 2, "newest");
    CASE_DONE();
}
static void c_null_result_still_counts(void){
    /* a worker that found nothing (or ran out of memory) still reports its generation */
    genbox_t g = {0}; unsigned gen = 0; int got = 0;
    genbox_put(&g, 4, NULL);
    CHECK(genbox_take_ex(&g, &gen, &got) == NULL && got && gen == 4, "an empty result is a result");
    CHECK(genbox_put(&g, 5, &c) == NULL, "nothing to free");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"empty_take", c_empty_take}, {"put_take", c_put_take}, {"older_after_newer_is_dropped", c_older_after_newer_is_dropped},
        {"newer_replaces_older", c_newer_replaces_older}, {"null_result_still_counts", c_null_result_still_counts},
    };
    int pass = 0, total = sizeof cases / sizeof cases[0];
    for(int i = 0; i < total; i++){
        fflush(NULL);
        pid_t pid = fork();
        if(pid < 0){ perror("fork"); return 2; }
        if(pid == 0){ cases[i].fn(); _exit(g_case_done ? CASE_OK : 3); }
        int st = 0;
        if(waitpid(pid, &st, 0) != pid){ perror("waitpid"); return 2; }
        int ok = WIFEXITED(st) && WEXITSTATUS(st) == CASE_OK;
        printf("[%s] %s\n", ok ? "PASS" : "FAIL", cases[i].name);
        pass += ok;
    }
    printf("\n%d/%d passed\n", pass, total);
    return pass == total ? 0 : 1;
}
