/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for plmatch.c: which playlists a search query finds. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "plmatch.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

static const char *names[] = { "Belajar Malam", "Roadtrip", "lagu belajar", "Chill", "Mati Lampu" };

static void c_case_insensitive(void){
    int out[5]; int n = plmatch(names, 5, "BELAJAR", out, 5);
    CHECK(n == 2 && out[0] == 0 && out[1] == 2, "both, in list order");
    CASE_DONE();
}
static void c_empty_query(void){ int out[5]; CHECK(plmatch(names, 5, "", out, 5) == 0, "empty"); CHECK(plmatch(names, 5, NULL, out, 5) == 0, "null"); CASE_DONE(); }
static void c_no_match(void){ int out[5]; CHECK(plmatch(names, 5, "jazz", out, 5) == 0, "none"); CASE_DONE(); }
static void c_cap(void){
    int out[1]; int n = plmatch(names, 5, "a", out, 1);
    CHECK(n == 1 && out[0] == 0, "stops at cap");
    CASE_DONE();
}
static void c_null_name_skipped(void){
    const char *with_null[] = { NULL, "Roadtrip" };
    int out[2]; CHECK(plmatch(with_null, 2, "road", out, 2) == 1 && out[0] == 1, "a missing name never matches");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"case_insensitive", c_case_insensitive}, {"empty_query", c_empty_query}, {"no_match", c_no_match},
        {"cap", c_cap}, {"null_name_skipped", c_null_name_skipped},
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
