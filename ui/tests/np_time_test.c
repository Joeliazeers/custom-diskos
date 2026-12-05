/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for np_time.c: the Stock Now Playing time line ("1:24 / 4:41"). */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "np_time.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

static void expect(const char *elapsed, long span, const char *want){
    char out[40];
    np_time_text(out, sizeof out, elapsed, span);
    if(strcmp(out, want)){ fprintf(stderr, "    got \"%s\", want \"%s\"\n", out, want); _exit(1); }
}
static void c_minutes(void){ expect("1:24", 281000, "1:24 / 4:41"); CASE_DONE(); }
static void c_span_zero_elapsed_only(void){ expect("0:00", 0, "0:00"); CASE_DONE(); }
static void c_span_negative_elapsed_only(void){ expect("12:05", -1, "12:05"); CASE_DONE(); }
static void c_hours(void){ expect("1:02:03", 3723000, "1:02:03 / 1:02:03"); CASE_DONE(); }
static void c_truncates_like_mmss(void){ expect("0:59", 59999, "0:59 / 0:59"); CASE_DONE(); }
static void c_small_buffer_terminated(void){
    char buf[12];
    memset(buf, 'x', sizeof buf);
    np_time_text(buf, 8, "12:34", 600000);
    CHECK(memchr(buf, 0, 8) != NULL, "not NUL-terminated inside n");
    CHECK(buf[8] == 'x' && buf[11] == 'x', "wrote past n");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"minutes",                   c_minutes},
        {"span_zero_elapsed_only",    c_span_zero_elapsed_only},
        {"span_negative_elapsed_only", c_span_negative_elapsed_only},
        {"hours",                     c_hours},
        {"truncates_like_mmss",       c_truncates_like_mmss},
        {"small_buffer_terminated",   c_small_buffer_terminated},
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
