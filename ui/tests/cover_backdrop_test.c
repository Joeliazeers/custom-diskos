/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for cover_backdrop.c: the Stock lyrics page's blurred, darkened cover. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "cover_backdrop.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

static uint8_t *solid(int d, uint8_t b, uint8_t g, uint8_t r, uint8_t a){
    uint8_t *p = malloc((size_t)d * d * 4);
    for(int i = 0; i < d * d; i++){ p[i*4] = b; p[i*4+1] = g; p[i*4+2] = r; p[i*4+3] = a; }
    return p;
}
static const uint8_t *px(const uint8_t *o, int x, int y){ return o + ((size_t)y * 360 + x) * 4; }
static int lum(const uint8_t *q){ return (q[0] + q[1] * 2 + q[2]) / 4; }

static void c_null_source(void){ CHECK(cover_backdrop(NULL, 148, 148, 592, 360) == NULL, "NULL src"); CASE_DONE(); }
static void c_bad_size(void){
    uint8_t *s = solid(148, 255, 255, 255, 255);
    CHECK(cover_backdrop(s, 148, 148, 592, 0) == NULL, "out_d 0");
    CHECK(cover_backdrop(s, 148, 148, 100, 360) == NULL, "short stride");
    CASE_DONE();
}
static void c_opaque_square(void){
    uint8_t *o = cover_backdrop(solid(148, 10, 200, 90, 255), 148, 148, 592, 360);
    CHECK(o != NULL, "made");
    for(int i = 0; i < 360 * 360; i++) CHECK(o[i*4+3] == 255, "opaque");
    CASE_DONE();
}
static void c_darker_than_source(void){
    uint8_t *o = cover_backdrop(solid(148, 255, 255, 255, 255), 148, 148, 592, 360);
    const uint8_t *c = px(o, 180, 180);
    for(int k = 0; k < 3; k++){ CHECK(c[k] <= 0.45 * 255 + 2, "dimmed to 45%"); CHECK(c[k] >= 100, "still the cover"); }
    CASE_DONE();
}
static void c_edge_darker_than_centre(void){
    uint8_t *o = cover_backdrop(solid(148, 255, 255, 255, 255), 148, 148, 592, 360);
    CHECK(lum(px(o, 0, 0)) * 2 < lum(px(o, 180, 180)), "corner under half the centre");
    CASE_DONE();
}
static void c_smooth(void){
    uint8_t *s = solid(148, 0, 0, 0, 255);
    for(int y = 0; y < 148; y++) for(int x = 74; x < 148; x++) memset(s + ((size_t)y * 148 + x) * 4, 255, 4);
    uint8_t *o = cover_backdrop(s, 148, 148, 592, 360);
    for(int x = 1; x < 360; x++){
        int d = (int)px(o, x, 180)[1] - (int)px(o, x - 1, 180)[1];
        if(d < 0) d = -d;
        CHECK(d <= 12, "no hard step");
    }
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"null_source", c_null_source}, {"bad_size", c_bad_size}, {"opaque_square", c_opaque_square},
        {"darker_than_source", c_darker_than_source}, {"edge_darker_than_centre", c_edge_darker_than_centre},
        {"smooth", c_smooth},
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
