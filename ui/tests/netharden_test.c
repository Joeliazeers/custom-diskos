/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "netharden.h"

static int g_killed[16], g_nkilled;
static int fake_kill(int pid){ g_killed[g_nkilled++] = pid; return 0; }
static int was_killed(int pid){ for(int i = 0; i < g_nkilled; i++) if(g_killed[i] == pid) return 1; return 0; }

static char g_dir[256];
static const char *at(const char *rel){ static char b[8][512]; static int i; i = (i + 1) % 8; snprintf(b[i], sizeof b[i], "%s/%s", g_dir, rel); return b[i]; }
static void put(const char *rel, const char *text){ FILE *f = fopen(at(rel), "w"); assert(f); fputs(text, f); fclose(f); }
static void proc(int pid, const char *comm){
    char d[64]; snprintf(d, sizeof d, "proc/%d", pid); assert(mkdir(at(d), 0755) == 0);
    char c[80], line[64]; snprintf(c, sizeof c, "%s/comm", d); snprintf(line, sizeof line, "%s\n", comm); put(c, line);
}
static mode_t mode_of(const char *rel){ struct stat st; assert(lstat(at(rel), &st) == 0); return st.st_mode & 0777; }

int main(void){
    snprintf(g_dir, sizeof g_dir, "/tmp/netharden-XXXXXX"); assert(mkdtemp(g_dir));
    assert(mkdir(at("proc"), 0755) == 0);
    proc(10, "dnsmasq"); proc(11, "rpc.mountd"); proc(12, "rpcbind"); proc(13, "rpc.statd");
    proc(14, "mq_player"); proc(15, "mq_ui"); proc(16, "dnsmasq-helper");
    assert(mkdir(at("proc/self"), 0755) == 0); put("proc/self/comm", "dnsmasq\n");   /* not a pid: ignored */

    put("exports", "# nothing shared\n\n   \n");
    assert(netharden_services(at("proc"), at("exports"), fake_kill) == 2);
    assert(was_killed(10) && was_killed(11) && g_nkilled == 2);          /* rpcbind, statd, player, ui untouched */

    g_nkilled = 0; put("exports", "/usr/data *(ro)\n");                  /* a share exists: mountd stays */
    assert(netharden_services(at("proc"), at("exports"), fake_kill) == 1 && was_killed(10) && !was_killed(11));

    g_nkilled = 0;                                                       /* no exports file = nothing shared */
    assert(netharden_services(at("proc"), at("missing"), fake_kill) == 2);
    assert(netharden_services(at("no-proc"), at("exports"), fake_kill) == 0);

    put("wpa", "psk=x\n"); put("hostapd", "wpa_passphrase=y\n"); put("private", "z\n"); put("target", "t\n");
    assert(chmod(at("wpa"), 0644) == 0 && chmod(at("hostapd"), 0664) == 0 && chmod(at("private"), 0600) == 0);
    assert(chmod(at("target"), 0644) == 0 && symlink(at("target"), at("link")) == 0);
    const char *files[] = { strdup(at("wpa")), strdup(at("hostapd")), strdup(at("private")), strdup(at("link")), strdup(at("absent")) };   /* at() reuses its buffers */
    assert(netharden_files(files, 5) == 2);
    assert(mode_of("wpa") == 0600 && mode_of("hostapd") == 0600 && mode_of("private") == 0600);
    assert(mode_of("target") == 0644);                                   /* a link is never followed */
    assert(netharden_files(files, 5) == 0);
    for(int i = 0; i < 5; i++) free((char *)files[i]);

    char cmd[300]; snprintf(cmd, sizeof cmd, "rm -rf %s", g_dir); if(system(cmd)) {}
    puts("netharden_test: all passed");
    return 0;
}
