/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* netharden.c - see netharden.h. */
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "netharden.h"

/* 1 = the exports file lists at least one share (a line that is neither blank nor a comment). */
static int has_share(const char *path){
    FILE *f = path ? fopen(path, "r") : NULL; if(!f) return 0;
    char line[256]; int found = 0;
    while(!found && fgets(line, sizeof line, f)){
        const char *p = line; while(isspace((unsigned char)*p)) p++;
        found = *p && *p != '#';
    }
    fclose(f);
    return found;
}

int netharden_services(const char *proc_dir, const char *exports_path, netharden_kill_fn kill_fn){
    DIR *d = proc_dir && kill_fn ? opendir(proc_dir) : NULL; if(!d) return 0;
    int shared = has_share(exports_path), n = 0;
    struct dirent *e;
    while((e = readdir(d))){
        char *end; long pid = strtol(e->d_name, &end, 10);
        if(*end || pid <= 1) continue;
        char path[512], comm[32] = "";
        snprintf(path, sizeof path, "%s/%ld/comm", proc_dir, pid);
        FILE *f = fopen(path, "r"); if(!f) continue;
        if(fgets(comm, sizeof comm, f)) comm[strcspn(comm, "\n")] = 0;
        fclose(f);
        if(!strcmp(comm, "dnsmasq") || (!shared && !strcmp(comm, "rpc.mountd")))
            if(kill_fn((int)pid) == 0) n++;
    }
    closedir(d);
    return n;
}

int netharden_files(const char *const *paths, int count){
    int n = 0;
    for(int i = 0; i < count; i++){
        struct stat st;
        if(!paths[i] || lstat(paths[i], &st) != 0 || !S_ISREG(st.st_mode) || !(st.st_mode & 077)) continue;
        if(chmod(paths[i], 0600) == 0) n++;
    }
    return n;
}
