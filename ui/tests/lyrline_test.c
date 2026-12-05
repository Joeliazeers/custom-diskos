/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for lyrline.c: the live lyric line Stock shows on Now Playing. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "lyrline.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)
#define STR(got, want) do{ const char *g_ = (got); if(!g_ || strcmp(g_, want)){ fprintf(stderr, "    got \"%s\", want \"%s\" (%s:%d)\n", g_ ? g_ : "(null)", want, __FILE__, __LINE__); _exit(1); } }while(0)

static void c_untimed(void){ CHECK(lyrline_load("just words\nmore") == 0, "untimed"); STR(lyrline_at(5000), ""); CASE_DONE(); }
static void c_follows(void){
    CHECK(lyrline_load("[00:01.00]one\n[00:03.00]two\n") == 1, "timed");
    STR(lyrline_at(500), ""); STR(lyrline_at(1500), "one"); STR(lyrline_at(9000), "two");
    CHECK(lyrline_index(500) == -1 && lyrline_index(1500) == 0, "index");
    CASE_DONE();
}
static void c_pause_line(void){
    lyrline_load("[00:01.00]one\n[00:02.00]\n[00:03.00]two\n");
    STR(lyrline_at(2500), "");
    CASE_DONE();
}
static void c_clear(void){
    lyrline_load("[00:01.00]one\n[00:03.00]two\n");
    lyrline_clear();
    CHECK(lyrline_timed() == 0, "cleared"); STR(lyrline_at(1500), "");
    CASE_DONE();
}
static void c_reload_replaces(void){
    lyrline_load("[00:01.00]alpha\n[00:03.00]beta\n");
    lyrline_load("[00:01.00]gamma\n[00:03.00]delta\n");
    STR(lyrline_at(1500), "gamma");
    CASE_DONE();
}
static void c_long_line_intact(void){
    char src[400], want[301];
    memset(want, 'x', 300); want[300] = 0;
    snprintf(src, sizeof src, "[00:01.00]%s\n[00:05.00]end\n", want);
    lyrline_load(src);
    CHECK(strlen(lyrline_at(1500)) == 300, "whole line");
    CASE_DONE();
}
static void c_nothing_loaded(void){ STR(lyrline_at(1500), ""); CHECK(lyrline_index(1500) == -1, "no index"); CASE_DONE(); }

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"untimed", c_untimed}, {"follows", c_follows}, {"pause_line", c_pause_line}, {"clear", c_clear},
        {"reload_replaces", c_reload_replaces}, {"long_line_intact", c_long_line_intact}, {"nothing_loaded", c_nothing_loaded},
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
