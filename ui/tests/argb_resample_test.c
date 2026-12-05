/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for argb_resample.c (the Stock theme's icon shrink and grow). BGRA, straight alpha.
 * Each case runs in a fork()ed child under ASan/UBSan, as in config_test.c. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "argb_resample.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

static void px(uint8_t *p, int b, int g, int r, int a){ p[0] = (uint8_t)b; p[1] = (uint8_t)g; p[2] = (uint8_t)r; p[3] = (uint8_t)a; }

static void c_same_size_is_identity(void){
    uint8_t src[4 * 4 * 4];
    srand(7);
    for(int i = 0; i < 16; i++) px(src + i * 4, rand() & 255, rand() & 255, rand() & 255, 255);
    uint8_t *out = argb_resample(src, 4, 4, 16, 4, 4);
    CHECK(out, "returned NULL");
    CHECK(!memcmp(out, src, sizeof src), "same size is not a byte-for-byte copy");
    free(out);
    CASE_DONE();
}
static void c_shrink_average(void){
    uint8_t src[2 * 2 * 4];
    px(src + 0, 0, 50, 50, 255); px(src + 4, 0, 50, 50, 255);
    px(src + 8, 200, 50, 50, 255); px(src + 12, 200, 50, 50, 255);
    uint8_t *out = argb_resample(src, 2, 2, 8, 1, 1);
    CHECK(out, "returned NULL");
    CHECK(out[0] == 100, "blue is not the average");
    CHECK(out[3] == 255, "alpha is not opaque");
    free(out);
    CASE_DONE();
}
static void c_shrink_ignores_transparent_colour(void){
    uint8_t src[2 * 1 * 4];
    px(src + 0, 0, 0, 255, 255);     /* opaque red */
    px(src + 4, 255, 0, 0, 0);       /* fully transparent blue */
    uint8_t *out = argb_resample(src, 2, 1, 8, 1, 1);
    CHECK(out, "returned NULL");
    CHECK(out[2] == 255 && out[0] == 0, "transparent colour leaked into the average");
    CHECK(out[3] == 127 || out[3] == 128, "alpha is not half");
    free(out);
    CASE_DONE();
}
static void c_grow_keeps_opaque_flat(void){
    uint8_t src[3 * 3 * 4];
    for(int i = 0; i < 9; i++) px(src + i * 4, 10, 20, 30, 255);
    uint8_t *out = argb_resample(src, 3, 3, 12, 7, 7);
    CHECK(out, "returned NULL");
    for(int i = 0; i < 49; i++){
        const uint8_t *q = out + i * 4;
        CHECK(q[0] == 10 && q[1] == 20 && q[2] == 30 && q[3] == 255, "a flat picture did not stay flat");
    }
    free(out);
    CASE_DONE();
}
static void c_grow_no_dark_fringe(void){
    uint8_t src[2 * 1 * 4];
    px(src + 0, 255, 255, 255, 255);  /* opaque white */
    px(src + 4, 0, 0, 0, 0);          /* fully transparent black */
    uint8_t *out = argb_resample(src, 2, 1, 8, 4, 1);
    CHECK(out, "returned NULL");
    for(int i = 0; i < 4; i++){
        const uint8_t *q = out + i * 4;
        if(q[3]) CHECK(q[0] >= 250 && q[1] >= 250 && q[2] >= 250, "a dark fringe at a transparent edge");
    }
    free(out);
    CASE_DONE();
}
static void c_bad_args_null(void){
    uint8_t src[4] = { 1, 2, 3, 255 };
    CHECK(!argb_resample(src, 1, 1, 4, 0, 1), "dw=0 accepted");
    CHECK(!argb_resample(src, 0, 1, 4, 1, 1), "sw=0 accepted");
    CHECK(!argb_resample(NULL, 1, 1, 4, 1, 1), "NULL src accepted");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"same_size_is_identity",              c_same_size_is_identity},
        {"shrink_average",                     c_shrink_average},
        {"shrink_ignores_transparent_colour",  c_shrink_ignores_transparent_colour},
        {"grow_keeps_opaque_flat",             c_grow_keeps_opaque_flat},
        {"grow_no_dark_fringe",                c_grow_no_dark_fringe},
        {"bad_args_null",                      c_bad_args_null},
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
