/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>
#include "addedload.h"

static char g_dir[256];
static char *file(const char *name, long mtime){
    char p[512]; snprintf(p, sizeof p, "%s/%s", g_dir, name);
    if(mtime >= 0){
        FILE *f = fopen(p, "w"); assert(f); fclose(f);
        struct utimbuf t = { mtime, mtime }; assert(utime(p, &t) == 0);
    }
    return strdup(p);
}
static addedload_row_t *rows_of(int n){ addedload_row_t *r = calloc((size_t)n, sizeof *r); assert(r); return r; }
static void row(addedload_row_t *r, char *path, const char *album, long fallback, int track, int id){
    *r = (addedload_row_t){ path, strdup(album), fallback, 1, track, id };
}
static int wait_for(uint64_t key, int *ids){
    for(int i = 0; i < 500; i++){ int n = addedload_get(key, ids, ADDEDLOAD_MAX); if(n >= 0) return n; usleep(10000); }
    assert(!"worker never finished"); return -1;
}

int main(void){
    snprintf(g_dir, sizeof g_dir, "/tmp/addedload-XXXXXX"); assert(mkdtemp(g_dir));
    int ids[ADDEDLOAD_MAX];
    assert(addedload_get(1, ids, ADDEDLOAD_MAX) == -1 && !addedload_busy());

    /* "New" holds the newest file; "Old" is older although the database says otherwise; a missing file uses its fallback */
    addedload_row_t *r = rows_of(4);
    row(&r[0], file("o1", 1000), "Old", 9999, 1, 11);
    row(&r[1], file("n2", 3000), "New", 1, 2, 22);
    row(&r[2], file("n1", 1500), "New", 1, 1, 21);
    row(&r[3], file("gone", -1), "Gone", 2000, 1, 31);
    assert(addedload_start(r, 4, 1) == 1);
    assert(wait_for(1, ids) == 4);
    assert(ids[0] == 21 && ids[1] == 22 && ids[2] == 31 && ids[3] == 11);
    assert(addedload_get(1, ids, ADDEDLOAD_MAX) == 4);          /* kept */
    assert(addedload_get(1, ids, 2) == 2 && ids[1] == 22);      /* the caller's cap */
    assert(addedload_get(2, ids, ADDEDLOAD_MAX) == -1);         /* another library state: nothing for it */
    while(addedload_busy()) usleep(1000);

    /* more songs than are kept */
    int n = ADDEDLOAD_MAX + 20;
    r = rows_of(n);
    for(int i = 0; i < n; i++){ char name[32]; snprintf(name, sizeof name, "m%d", i); row(&r[i], file(name, 5000 + i), "", 0, 1, i + 1); }
    assert(addedload_start(r, n, 3) == 1);
    assert(wait_for(3, ids) == ADDEDLOAD_MAX && ids[0] == n && ids[ADDEDLOAD_MAX - 1] == 21);
    while(addedload_busy()) usleep(1000);

    /* no card: not one file can be read, so the order is handed over once and not kept */
    r = rows_of(2);
    row(&r[0], file("x1", -1), "A", 10, 1, 1);
    row(&r[1], file("x2", -1), "B", 20, 1, 2);
    assert(addedload_start(r, 2, 4) == 1);
    assert(wait_for(4, ids) == 2 && ids[0] == 2 && ids[1] == 1);
    assert(addedload_get(4, ids, ADDEDLOAD_MAX) == -1);

    assert(addedload_start(NULL, 0, 5) == 0);

    char cmd[300]; snprintf(cmd, sizeof cmd, "rm -rf %s", g_dir); if(system(cmd)) {}
    puts("addedload_test: all passed");
    return 0;
}
