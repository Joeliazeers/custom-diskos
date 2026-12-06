/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for dacinfo.c: the DAC screen's ring fill, rate line, ALSA stream scan and mode rule. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "dacinfo.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

static void c_ring_clamps(void){
    CHECK(dac_ring_permille(45, 90) == 500, "half volume is half the ring");
    CHECK(dac_ring_permille(200, 90) == 1000, "above the cap is full");
    CHECK(dac_ring_permille(90, 90) == 1000, "at the cap is full");
    CHECK(dac_ring_permille(-5, 90) == 0 && dac_ring_permille(0, 90) == 0, "no volume is empty");
    CHECK(dac_ring_permille(10, 0) == 0 && dac_ring_permille(10, -4) == 0, "no cap is empty");
    CASE_DONE();
}
static void c_rate_text_formats(void){
    char b[64];
    dac_rate_text(b, sizeof b, 44100, 2);  CHECK(!strcmp(b, "44.1 kHz \xC2\xB7 2 ch"), "44.1 kHz and channels");
    dac_rate_text(b, sizeof b, 48000, 2);  CHECK(!strcmp(b, "48 kHz \xC2\xB7 2 ch"), "whole kHz has no decimal");
    dac_rate_text(b, sizeof b, 96000, 0);  CHECK(!strcmp(b, "96 kHz"), "no channels drops the channel part");
    dac_rate_text(b, sizeof b, 352800, 2); CHECK(!strcmp(b, "352.8 kHz \xC2\xB7 2 ch"), "352.8 kHz");
    CASE_DONE();
}
static void c_rate_text_unknown(void){
    char b[64] = "x"; char s[4] = "abc";
    dac_rate_text(b, sizeof b, 0, 2);  CHECK(b[0] == 0, "unknown rate is empty");
    dac_rate_text(b, sizeof b, -1, 2); CHECK(b[0] == 0, "negative rate is empty");
    dac_rate_text(s, sizeof s, 96000, 2); CHECK(memchr(s, 0, sizeof s) != NULL, "a small buffer stays terminated");
    dac_rate_text(NULL, 0, 96000, 2);  /* must not crash */
    CASE_DONE();
}
static void c_parse_running(void){
    int hz = 0, ch = 0;
    CHECK(dac_parse_hw_params("access: RW_INTERLEAVED\nformat: S16_LE\nchannels: 2\nrate: 48000 (48000/1)\nperiod_size: 96\n", &hz, &ch) == 1, "running stream parses");
    CHECK(hz == 48000 && ch == 2, "rate and channels");
    CASE_DONE();
}
static void c_parse_closed(void){
    int hz = 7, ch = 7;
    CHECK(dac_parse_hw_params("closed\n", &hz, &ch) == 0, "closed is not running");
    CASE_DONE();
}
static void c_parse_garbage(void){
    int hz = 0, ch = 0;
    CHECK(dac_parse_hw_params("", &hz, &ch) == 0, "empty");
    CHECK(dac_parse_hw_params("rate: x\n", &hz, &ch) == 0, "non-numeric rate");
    CHECK(dac_parse_hw_params(NULL, &hz, &ch) == 0, "NULL text");
    CASE_DONE();
}
static void c_parse_no_channels(void){
    int hz = 0, ch = 9;
    CHECK(dac_parse_hw_params("rate: 44100 (44100/1)\n", &hz, &ch) == 1 && hz == 44100 && ch == 0, "rate only keeps channels at 0");
    CASE_DONE();
}
static void put(const char *root, const char *rel, const char *text){
    char p[512], d[512];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    snprintf(d, sizeof d, "%s", p);
    for(char *s = d + strlen(root) + 1; *s; s++) if(*s == '/'){ *s = 0; mkdir(d, 0755); *s = '/'; }
    FILE *f = fopen(p, "w"); if(!f){ perror("fopen"); _exit(2); } fputs(text, f); fclose(f);
}
static void c_scan_picks_running_capture(void){
    char root[] = "/tmp/dacinfo_test_XXXXXX";
    CHECK(mkdtemp(root) != NULL, "temp dir");
    put(root, "card0/pcm0p/sub0/hw_params", "access: RW_INTERLEAVED\nchannels: 2\nrate: 44100 (44100/1)\n");   /* playback: ignored */
    put(root, "card1/pcm0c/sub0/hw_params", "closed\n");
    put(root, "card2/pcm0c/sub0/hw_params", "access: RW_INTERLEAVED\nchannels: 2\nrate: 96000 (96000/1)\n");
    int hz = 0, ch = 0;
    CHECK(dac_scan_asound(root, &hz, &ch) == 1 && hz == 96000 && ch == 2, "first running capture stream wins");
    char only[] = "/tmp/dacinfo_test_XXXXXX";
    CHECK(mkdtemp(only) != NULL, "temp dir 2");
    put(only, "card0/pcm0p/sub0/hw_params", "channels: 2\nrate: 44100 (44100/1)\n");
    put(only, "card1/pcm0c/sub0/hw_params", "closed\n");
    CHECK(dac_scan_asound(only, &hz, &ch) == 0, "only playback or closed streams: none");
    CHECK(dac_scan_asound("/tmp/dacinfo_test_missing_root", &hz, &ch) == 0, "a missing root: none");
    CASE_DONE();
}
static void c_mode_wanted(void){
    CHECK(dac_mode_wanted(1, 0) == 1, "DAC mode");
    CHECK(dac_mode_wanted(0, 0) == 0 && dac_mode_wanted(-1, 0) == 0 && dac_mode_wanted(3, 0) == 0, "other modes");
    CHECK(dac_mode_wanted(0, 1) == 1, "forced");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"ring_clamps",               c_ring_clamps},
        {"rate_text_formats",         c_rate_text_formats},
        {"rate_text_unknown",         c_rate_text_unknown},
        {"parse_running",             c_parse_running},
        {"parse_closed",              c_parse_closed},
        {"parse_garbage",             c_parse_garbage},
        {"parse_no_channels",         c_parse_no_channels},
        {"scan_picks_running_capture", c_scan_picks_running_capture},
        {"mode_wanted",               c_mode_wanted},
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
