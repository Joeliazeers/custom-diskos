/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "dacinfo.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int dac_ring_permille(int vol, int cap)
{
    if(cap <= 0 || vol <= 0) return 0;
    if(vol >= cap) return 1000;
    return (int)((long)vol * 1000 / cap);
}

void dac_rate_text(char *out, size_t cap, int hz, int ch)
{
    if(!out || cap == 0) return;
    out[0] = 0;
    if(hz <= 0) return;
    char b[64];
    int n = (hz % 1000 == 0) ? snprintf(b, sizeof b, "%d kHz", hz / 1000)
                             : snprintf(b, sizeof b, "%d.%d kHz", hz / 1000, (hz / 100) % 10);
    if(ch > 0) snprintf(b + n, sizeof b - (size_t)n, " \xC2\xB7 %d ch", ch);
    snprintf(out, cap, "%s", b);
}

/* The integer after "key:" on a line of text, or -1 when the key is absent or not followed by a number. */
static int field(const char *text, const char *key)
{
    size_t kl = strlen(key);
    for(const char *p = text; p && *p; ){
        if(!strncmp(p, key, kl) && p[kl] == ':'){
            const char *v = p + kl + 1;
            while(*v == ' ' || *v == '\t') v++;
            if(*v < '0' || *v > '9') return -1;
            return atoi(v);
        }
        const char *nl = strchr(p, '\n');
        p = nl ? nl + 1 : NULL;
    }
    return -1;
}

int dac_parse_hw_params(const char *text, int *hz, int *ch)
{
    if(!text || !hz || !ch) return 0;
    if(!strncmp(text, "closed", 6)) return 0;
    int r = field(text, "rate");
    if(r <= 0) return 0;
    int c = field(text, "channels");
    *hz = r;
    *ch = c > 0 ? c : 0;
    return 1;
}

static int read_file(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");
    if(!f) return 0;
    size_t n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = 0;
    return 1;
}

int dac_scan_asound(const char *root, int *hz, int *ch)
{
    if(!root || !hz || !ch) return 0;
    DIR *rd = opendir(root);
    if(!rd) return 0;
    int found = 0;
    struct dirent *c;
    while(!found && (c = readdir(rd))){
        if(strncmp(c->d_name, "card", 4)) continue;
        char cdir[512];
        snprintf(cdir, sizeof cdir, "%s/%s", root, c->d_name);
        DIR *cd = opendir(cdir);
        if(!cd) continue;
        struct dirent *p;
        while(!found && (p = readdir(cd))){
            size_t l = strlen(p->d_name);
            if(strncmp(p->d_name, "pcm", 3) || l < 5 || p->d_name[l - 1] != 'c') continue;   /* capture only: pcmNc */
            char pdir[1024];
            snprintf(pdir, sizeof pdir, "%s/%s", cdir, p->d_name);
            DIR *pd = opendir(pdir);
            if(!pd) continue;
            struct dirent *s;
            while(!found && (s = readdir(pd))){
                if(strncmp(s->d_name, "sub", 3)) continue;
                char path[1600], text[512];
                snprintf(path, sizeof path, "%s/%s/hw_params", pdir, s->d_name);
                if(read_file(path, text, sizeof text) && dac_parse_hw_params(text, hz, ch)) found = 1;
            }
            closedir(pd);
        }
        closedir(cd);
    }
    closedir(rd);
    return found;
}

int dac_mode_wanted(int detected_mode, int forced)
{
    return detected_mode == 1 || forced != 0;
}
