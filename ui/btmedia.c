/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "btmedia.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Copy src (n bytes) into dst (cap bytes): never split a UTF-8 sequence, always terminate. */
static void copy_utf8(char *dst, size_t cap, const char *src, size_t n)
{
    if(n > cap - 1) n = cap - 1;
    while(n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80 && src[n]) n--;   /* the cut would land inside a sequence: back up to its start */
    memcpy(dst, src, n);
    dst[n] = 0;
}

static const char *skip_ws(const char *p){ while(*p == ' ' || *p == '\t') p++; return p; }

int btmedia_parse(const char *text, bt_media_t *out)
{
    if(!out) return 0;
    memset(out, 0, sizeof *out);
    if(!text) return 0;
    char key[32] = "";
    const char *p = text;
    while(*p){
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[512];
        size_t m = len < sizeof line - 1 ? len : sizeof line - 1;
        memcpy(line, p, m); line[m] = 0;
        p = eol ? eol + 1 : p + len;
        const char *s = skip_ws(line);
        if(!strncmp(s, "string \"", 8)){                       /* a key line */
            const char *e = strrchr(s + 8, '"');
            size_t kl = e ? (size_t)(e - (s + 8)) : 0;
            if(kl >= sizeof key) kl = 0;
            memcpy(key, s + 8, kl); key[kl] = 0;
        } else if(!strncmp(s, "variant", 7) && key[0]){        /* its value line */
            const char *v = skip_ws(s + 7);
            if(!strncmp(v, "string \"", 8)){
                const char *e = strrchr(v + 8, '"');          /* a title may hold quotes: the last one closes it */
                size_t vl = e ? (size_t)(e - (v + 8)) : strlen(v + 8);
                if(!strcmp(key, "Name")){ copy_utf8(out->app, sizeof out->app, v + 8, vl); out->have_player = 1; }
                else if(!strcmp(key, "Title"))  copy_utf8(out->title,  sizeof out->title,  v + 8, vl);
                else if(!strcmp(key, "Artist")) copy_utf8(out->artist, sizeof out->artist, v + 8, vl);
                else if(!strcmp(key, "Status")){ out->playing = (vl == 7 && !strncmp(v + 8, "playing", 7)); out->have_player = 1; }
            } else if(!strncmp(v, "uint32 ", 7) && isdigit((unsigned char)v[7])){
                long n = atol(v + 7);
                if(!strcmp(key, "Position")) out->position_ms = n;
                else if(!strcmp(key, "Duration")) out->duration_ms = n;
            }
            key[0] = 0;                                        /* one value per key; arrays and paths fall through ignored */
        }
    }
    if(!out->have_player) memset(out, 0, sizeof *out);
    return out->have_player;
}

void btmedia_view(const bt_media_t *m, bt_view_t *v)
{
    if(!v) return;
    memset(v, 0, sizeof *v);
    if(!m || !m->have_player){ v->idle = 1; return; }
    if(m->title[0]){
        snprintf(v->line1, sizeof v->line1, "%s", m->title);
        snprintf(v->line2, sizeof v->line2, "%s", m->artist);
    } else if(m->app[0]){
        snprintf(v->line1, sizeof v->line1, "%s", m->app);
    } else v->idle = 1;
}

long btmedia_position(const bt_media_t *m, long elapsed_ms)
{
    if(!m) return 0;
    long pos = m->position_ms + (m->playing ? elapsed_ms : 0);
    if(m->duration_ms > 0 && pos > m->duration_ms) pos = m->duration_ms;
    if(pos < 0) pos = 0;
    return pos;
}

int btmedia_bar_permille(long position_ms, long duration_ms)
{
    if(duration_ms <= 0) return -1;
    if(position_ms <= 0) return 0;
    if(position_ms >= duration_ms) return 1000;
    return (int)(position_ms * 1000 / duration_ms);
}

int btmedia_sink_active(const char *proc_root)
{
    if(!proc_root) return 0;
    DIR *d = opendir(proc_root);
    if(!d) return 0;
    int found = 0;
    struct dirent *e;
    while(!found && (e = readdir(d))){
        const char *n = e->d_name;
        if(!*n) continue;
        int digits = 1;
        for(const char *c = n; *c; c++) if(!isdigit((unsigned char)*c)){ digits = 0; break; }
        if(!digits) continue;
        char path[512], buf[512];
        snprintf(path, sizeof path, "%s/%s/cmdline", proc_root, n);
        FILE *f = fopen(path, "r");
        if(!f) continue;
        size_t got = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        for(size_t i = 0; i < got; i++) if(!buf[i]) buf[i] = ' ';   /* argv separators read as spaces */
        buf[got] = 0;
        if(strstr(buf, "bluetoothd") && strstr(buf, "--mode=sink")) found = 1;
    }
    closedir(d);
    return found;
}
