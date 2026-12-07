/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* cthumb.c - see cthumb.h. The worker follows albumwall.c's cover worker: same guards (media and library generation,
 * artcache_resolution_current), same decode lock; only the pixels it keeps differ. */
#include "cthumb.h"
#include "cthumbcache.h"
#include "screens.h"
#include "artcache.h"
#include "art.h"
#include "sdio.h"
#include "ipc.h"
#include "config.h"
#include "track_path.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CT_SLOTS 36      /* up to ~30 visible covers (grid quadrants) plus the neighbours; ARGB8888 so at most ~360 KB */
#define CT_SRC   148     /* the cover derivative's native size (artcache's c.bmp) */
#define CT_BYTES_MAX (480 * 1024)   /* pixels kept: a 100 px cover is 40 KB, so the slot count alone would allow ~1.4 MB */

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static ctc_entry_t g_ent[CT_SLOTS];
static ctc_t g_c;
static int g_inited, g_started, g_busy, g_arrived;
static unsigned g_cancel_gen;
static size_t g_bytes;           /* pixels held by READY entries (g_mu) */
static char *g_path[CT_SLOTS];
static int g_px[CT_SLOTS];
static uint8_t *g_buf[CT_SLOTS];
static lv_image_dsc_t g_dsc[CT_SLOTS];
static lv_timer_t *g_timer;
static void (*g_ready_cb)(void);

/* ---- slots (UI thread, g_mu held) ---------------------------------------------------------------------------------- */
static void slot_free(int s){
    lv_image_cache_drop(&g_dsc[s]);
    if(g_buf[s]) g_bytes -= (size_t)g_px[s] * g_px[s] * 4;
    free(g_buf[s]); g_buf[s] = NULL;
    free(g_path[s]); g_path[s] = NULL;
    memset(&g_dsc[s], 0, sizeof g_dsc[s]);
}
/* Entries the cache forgot (dropped pending ones) still own a path: release it. */
static void sweep_free(void){
    for(int i = 0; i < CT_SLOTS; i++)
        if(g_ent[i].st == CTC_FREE && (g_path[i] || g_buf[i])) slot_free(i);
}
static void set_dsc(int s){
    lv_image_dsc_t *d = &g_dsc[s];
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_ARGB8888;
    d->header.w = g_px[s]; d->header.h = g_px[s]; d->header.stride = g_px[s] * 4;
    d->data = g_buf[s]; d->data_size = (uint32_t)g_px[s] * g_px[s] * 4;
}

/* ---- decoding (worker thread, no lock held) ---------------------------------------------------------------------- */
static int read_bmp(const char *path, uint8_t *buf){   /* 148 x 148, 24-bit, bottom-up -> top-down BGRA */
    FILE *f = fopen(path, "rb"); if(!f) return -1;
    uint8_t hdr[54]; if(fread(hdr, 1, 54, f) != 54){ fclose(f); return -1; }
    uint32_t off = hdr[10] | (hdr[11] << 8) | (hdr[12] << 16) | ((uint32_t)hdr[13] << 24);
    int w = hdr[18] | (hdr[19] << 8), h = hdr[22] | (hdr[23] << 8), bpp = hdr[28] | (hdr[29] << 8);
    uint32_t comp = hdr[30] | (hdr[31] << 8) | (hdr[32] << 16) | ((uint32_t)hdr[33] << 24);
    if(w != CT_SRC || h != CT_SRC || bpp != 24 || comp != 0){ fclose(f); return -1; }
    uint8_t row[CT_SRC * 3];
    if(fseek(f, off, SEEK_SET) != 0){ fclose(f); return -1; }
    for(int yy = 0; yy < CT_SRC; yy++){
        if(fread(row, 1, CT_SRC * 3, f) != (size_t)(CT_SRC * 3)){ fclose(f); return -1; }
        uint8_t *d = buf + (CT_SRC - 1 - yy) * CT_SRC * 4;
        for(int x = 0; x < CT_SRC; x++){ d[x*4] = row[x*3]; d[x*4+1] = row[x*3+1]; d[x*4+2] = row[x*3+2]; d[x*4+3] = 0xFF; }
    }
    fclose(f); return 0;
}
/* area average of the src x src picture down to px x px (every source pixel counts once) */
static void shrink(const uint8_t *src, uint8_t *dst, int px){
    for(int y = 0; y < px; y++){
        int y0 = y * CT_SRC / px, y1 = (y + 1) * CT_SRC / px; if(y1 <= y0) y1 = y0 + 1;
        for(int x = 0; x < px; x++){
            int x0 = x * CT_SRC / px, x1 = (x + 1) * CT_SRC / px; if(x1 <= x0) x1 = x0 + 1;
            unsigned b = 0, g = 0, r = 0, n = 0;
            for(int yy = y0; yy < y1; yy++) for(int xx = x0; xx < x1; xx++){
                const uint8_t *p = src + ((size_t)yy * CT_SRC + xx) * 4;
                b += p[0]; g += p[1]; r += p[2]; n++;
            }
            uint8_t *o = dst + ((size_t)y * px + x) * 4;
            o[0] = (uint8_t)(b / n); o[1] = (uint8_t)(g / n); o[2] = (uint8_t)(r / n); o[3] = 0xFF;
        }
    }
}
/* 1 decoded into *out (malloc'd px*px*4), 0 this track has no readable cover, -1 refused for now (try again later) */
static int ct_decode(const char *path, uint64_t key, int px, unsigned cgen, uint8_t **out){
    *out = NULL;
#if defined(DISKOS_HOST) || defined(DISKOS_RX_SEAM)
    if(cfg_get_int("cthumb_fake", 0)){   /* emulator only: a flat colour per track, so layouts can be seen without real covers */
        uint8_t *b = malloc((size_t)px * px * 4); if(!b) return -1;
        uint8_t r = (uint8_t)(64 + (key >> 8) % 160), g = (uint8_t)(64 + (key >> 24) % 160), bl = (uint8_t)(64 + (key >> 40) % 160);
        for(size_t i = 0; i < (size_t)px * px; i++){ b[i*4] = bl; b[i*4+1] = g; b[i*4+2] = r; b[i*4+3] = 0xFF; }
        *out = b; return 1;
    }
#endif
    (void)key;
    uint64_t lib = ipc_library_epoch(), media = sd_io_generation();
    uint8_t *src = malloc((size_t)CT_SRC * CT_SRC * 4), *dst = malloc((size_t)px * px * 4);
    if(!src || !dst){ free(src); free(dst); return -1; }
    if(!sd_io_begin()){ free(src); free(dst); return -1; }
    const char *cov = "/tmp/cthumb-cover.bmp", *thumb = "/tmp/cthumb-thumb.bmp", *bg = "/tmp/cthumb-bg.bmp";
    art_resolution proof; unsigned token;
    ui_decode_lock();
    int rc = ui_decode_speculative(&token) ? artcache_resolve_cover(path, cov, thumb, bg, 3, token, NULL, &proof) : -2;
    ui_decode_unlock();
    int moved = media != sd_io_generation() || lib != ipc_library_epoch();
    int loaded = rc == 0 && !moved && artcache_resolution_current(path, &proof) && read_bmp(cov, src) == 0;
    sd_io_end();
    pthread_mutex_lock(&g_mu); int cancelled = cgen != g_cancel_gen; pthread_mutex_unlock(&g_mu);
    int ret;
    if(rc == -2 || moved || cancelled) ret = -1;
    else if(!loaded) ret = 0;
    else { shrink(src, dst, px); *out = dst; dst = NULL; ret = 1; }
    free(src); free(dst);
    return ret;
}
static void *ct_worker(void *arg){
    (void)arg;
    for(;;){
        pthread_mutex_lock(&g_mu);
        int slot;
        while((slot = ctc_next_pending(&g_c)) < 0){ g_busy = 0; pthread_cond_wait(&g_cv, &g_mu); }
        g_busy = 1;
        uint64_t key = g_ent[slot].key; int px = g_px[slot]; unsigned cgen = g_cancel_gen;
        char *path = g_path[slot] ? strdup(g_path[slot]) : NULL;
        pthread_mutex_unlock(&g_mu);
        uint8_t *buf = NULL;
        int rc = path ? ct_decode(path, key, px, cgen, &buf) : 0;
        free(path);
        pthread_mutex_lock(&g_mu);
        if(rc < 0){
            ctc_abort(&g_c, slot, key); free(buf);
            pthread_mutex_unlock(&g_mu);
            struct timespec ts = { 0, 250 * 1000 * 1000 }; nanosleep(&ts, NULL);   /* refused for now: do not spin on it */
            continue;
        }
        if(ctc_finish(&g_c, slot, key, rc == 1 && buf)){
            if(rc == 1 && buf){ g_buf[slot] = buf; buf = NULL; set_dsc(slot); g_bytes += (size_t)px * px * 4; g_arrived = 1; }
        }
        free(buf);   /* the slot was reassigned meanwhile, or no cover: nothing to keep */
        pthread_mutex_unlock(&g_mu);
    }
    return NULL;
}

/* ---- UI side --------------------------------------------------------------------------------------------------------- */
static void ct_poll(lv_timer_t *t){
    pthread_mutex_lock(&g_mu);
    int arrived = g_arrived; g_arrived = 0;
    int idle = ctc_next_pending(&g_c) < 0 && !g_busy;
    pthread_mutex_unlock(&g_mu);
    if(arrived && g_ready_cb) g_ready_cb();
    if(idle) lv_timer_pause(t);
}
void cthumb_set_ready_cb(void (*cb)(void)){ g_ready_cb = cb; }
void cthumb_frame(void){
    pthread_mutex_lock(&g_mu);
    if(!g_inited){ ctc_init(&g_c, g_ent, CT_SLOTS); g_inited = 1; }
    ctc_new_frame(&g_c);
    pthread_mutex_unlock(&g_mu);
}
const lv_image_dsc_t *cthumb_get(const char *path, int px){
    if(!path || !path[0] || px < 8 || px > CT_SRC) return NULL;
    pthread_mutex_lock(&g_mu);
    if(!g_inited){ ctc_init(&g_c, g_ent, CT_SLOTS); g_inited = 1; }
    uint64_t key = ctc_key(path, px); ctc_state_t st;
    const lv_image_dsc_t *ret = NULL; int queued = 0;
    int slot = ctc_lookup(&g_c, key, &st);
    if(slot >= 0){
        if(st == CTC_READY && g_buf[slot]) ret = &g_dsc[slot];
    } else {
        sweep_free();
        size_t need = (size_t)px * px * 4;
        while(g_bytes + need > CT_BYTES_MAX){   /* over budget: let go of the oldest cover that is not on screen */
            int v = ctc_victim(&g_c);
            if(v < 0 || !ctc_release(&g_c, v)) break;
            slot_free(v);
        }
        int ev; slot = ctc_reserve(&g_c, key, &ev);
        if(slot >= 0){
            if(ev >= 0) slot_free(slot);
            g_path[slot] = strdup(path); g_px[slot] = px;
            if(!g_path[slot]) ctc_finish(&g_c, slot, key, 0);
            else queued = 1;
        }
    }
    if(queued && !g_started){
        pthread_t th;
        if(pthread_create(&th, NULL, ct_worker, NULL) == 0){ pthread_detach(th); g_started = 1; }
    }
    if(queued) pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mu);
    if(queued){
        if(!g_timer) g_timer = lv_timer_create(ct_poll, 150, NULL);
        else lv_timer_resume(g_timer);
    }
    return ret;
}
void cthumb_cancel(void){
    pthread_mutex_lock(&g_mu);
    if(!g_inited){ pthread_mutex_unlock(&g_mu); return; }
    ctc_new_frame(&g_c);                 /* nothing has been asked for in this new pass: every pending request is stale */
    ctc_drop_stale_pending(&g_c);
    sweep_free();
    g_cancel_gen++;
    int busy = g_busy;
    pthread_mutex_unlock(&g_mu);
    if(busy) art_spec_cancel();
}
