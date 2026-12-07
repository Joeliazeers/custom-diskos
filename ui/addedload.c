/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* addedload.c - see addedload.h. One detached worker at a time; everything it shares is under g_mu. */
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "addedload.h"
#include "addedsort.h"

typedef struct { addedload_row_t *rows; int n; uint64_t key; } job_t;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_busy, g_have, g_keep, g_n;
static uint64_t g_key;
static int g_ids[ADDEDLOAD_MAX];

static void rows_free(addedload_row_t *rows, int n){
    if(!rows) return;
    for(int i = 0; i < n; i++){ free(rows[i].path); free(rows[i].album); }
    free(rows);
}

static void *worker(void *arg){
    job_t *j = arg;
    added_key_t *k = calloc((size_t)j->n, sizeof *k);
    int ids[ADDEDLOAD_MAX], got = 0, read = 0;
    if(k){
        for(int i = 0; i < j->n; i++){
            const addedload_row_t *r = &j->rows[i];
            struct stat st; long mt = r->fallback;
            if(r->path && r->path[0] && stat(r->path, &st) == 0){ mt = (long)st.st_mtime; read++; }
            k[i] = (added_key_t){ r->album, mt, r->disc, r->track, i, 0 };
        }
        added_sort(k, j->n);
        for(; got < j->n && got < ADDEDLOAD_MAX; got++) ids[got] = j->rows[k[got].idx].id;
        free(k);
    }
    pthread_mutex_lock(&g_mu);
    memcpy(g_ids, ids, (size_t)got * sizeof *ids);
    g_n = got; g_key = j->key; g_have = 1; g_keep = read > 0; g_busy = 0;
    pthread_mutex_unlock(&g_mu);
    rows_free(j->rows, j->n); free(j);
    return NULL;
}

int addedload_start(addedload_row_t *rows, int n, uint64_t key){
    if(!rows || n <= 0){ rows_free(rows, n); return 0; }
    job_t *j = malloc(sizeof *j);
    pthread_mutex_lock(&g_mu);
    if(g_busy){ pthread_mutex_unlock(&g_mu); free(j); rows_free(rows, n); return 1; }
    int ok = 0;
    if(j){
        *j = (job_t){ rows, n, key };
        g_busy = 1; g_have = 0;
        pthread_t th;
        ok = pthread_create(&th, NULL, worker, j) == 0;
        if(ok) pthread_detach(th); else g_busy = 0;
    }
    pthread_mutex_unlock(&g_mu);
    if(!ok){ free(j); rows_free(rows, n); }
    return ok;
}

int addedload_busy(void){
    pthread_mutex_lock(&g_mu);
    int busy = g_busy;
    pthread_mutex_unlock(&g_mu);
    return busy;
}

int addedload_get(uint64_t key, int *ids, int cap){
    int n = -1;
    pthread_mutex_lock(&g_mu);
    if(g_have && g_key == key){
        n = g_n < cap ? g_n : cap;
        if(n > 0) memcpy(ids, g_ids, (size_t)n * sizeof *ids);
        if(!g_keep) g_have = 0;
    }
    pthread_mutex_unlock(&g_mu);
    return n;
}
