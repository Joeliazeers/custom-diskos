/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for qspage.c: how many Quick Settings tiles fit, and which page a tile is on. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include "qspage.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

static void c_page_cap(void){
    CHECK(qs_page_cap(0) == 6, "six tiles per page");
    CHECK(qs_page_cap(1) == 5, "five with Playback controls");
    CASE_DONE();
}
static void c_total_cap(void){
    CHECK(qs_total_cap(0, 0) == 6 && qs_total_cap(1, 0) == 5, "one page: 6 / 5");
    CHECK(qs_total_cap(0, 1) == 12 && qs_total_cap(1, 1) == 10, "two pages: 12 / 10");
    CASE_DONE();
}
static void c_pages_needed(void){
    CHECK(qs_pages_needed(0, 0, 1) == 1 && qs_pages_needed(-3, 0, 1) == 1, "no tiles is one page");
    CHECK(qs_pages_needed(1, 0, 1) == 1 && qs_pages_needed(6, 0, 1) == 1, "up to six is one page");
    CHECK(qs_pages_needed(7, 0, 1) == 2 && qs_pages_needed(12, 0, 1) == 2, "seven to twelve is two pages");
    CHECK(qs_pages_needed(7, 0, 0) == 1, "an unpaged theme never has a second page");
    CHECK(qs_pages_needed(5, 1, 1) == 1 && qs_pages_needed(6, 1, 1) == 2, "with Playback controls the first page holds five");
    CASE_DONE();
}
static void c_page_of(void){
    CHECK(qs_page_of(0, 0) == 0 && qs_page_of(5, 0) == 0 && qs_page_of(6, 0) == 1, "index 6 starts page 2");
    CHECK(qs_page_of(4, 1) == 0 && qs_page_of(5, 1) == 1, "with Playback controls index 5 starts page 2");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"page_cap",     c_page_cap},
        {"total_cap",    c_total_cap},
        {"pages_needed", c_pages_needed},
        {"page_of",      c_page_of},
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
