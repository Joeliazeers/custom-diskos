/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for btmedia.c: the Bluetooth receiving screen's player parser, view rules, position estimate and sink scan. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "btmedia.h"

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)
#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

/* Real dumps read from the Disc on 2026-12-06 (iPhone, A2DP/AVRCP), in dbus-send's layout. */
#define HEAD "method return time=1796549028.749857 sender=:1.730 -> destination=:1.982 serial=154 reply_serial=2\n   array [\n"
#define STR(k, v)  "      dict entry(\n         string \"" k "\"\n         variant             string \"" v "\"\n      )\n"
#define NUM(k, v)  "      dict entry(\n         string \"" k "\"\n         variant             uint32 " v "\n      )\n"
#define TNUM(k, v) "               dict entry(\n                  string \"" k "\"\n                  variant                      uint32 " v "\n               )\n"
#define TSTR(k, v) "               dict entry(\n                  string \"" k "\"\n                  variant                      string \"" v "\"\n               )\n"
#define TRACK(body) "      dict entry(\n         string \"Track\"\n         variant             array [\n" body "            ]\n      )\n"
#define DEV "      dict entry(\n         string \"Device\"\n         variant             object path \"/org/bluez/hci0/dev_50_A6_D8_4D_DF_36\"\n      )\n"
#define TAIL "   ]\n"

static const char YTM[] = HEAD STR("Name", "YouTube Music") STR("Type", "Audio") STR("Subtype", "None") NUM("Position", "58945")
    STR("Status", "playing") TRACK(TNUM("Duration", "224001") TNUM("TrackNumber", "6") TNUM("NumberOfTracks", "23")) DEV TAIL;
static const char SPOT[] = HEAD STR("Name", "Spotify") STR("Type", "Audio") STR("Subtype", "None") NUM("Position", "17001")
    STR("Status", "playing") STR("Repeat", "off") STR("Shuffle", "alltracks")
    TRACK(TSTR("Title", "\xE8\xA8\x80\xE3\x81\x88\xE3\x81\xAA\xE3\x81\x84") TNUM("TrackNumber", "1") TNUM("Duration", "204471")
          TSTR("Album", "\xE8\xA8\x80\xE3\x81\x88\xE3\x81\xAA\xE3\x81\x84") TSTR("Artist", "MIMiNARI, asmi")) DEV TAIL;
#define TITLE_JA "\xE8\xA8\x80\xE3\x81\x88\xE3\x81\xAA\xE3\x81\x84"

static void c_parse_spotify(void){
    bt_media_t m;
    CHECK(btmedia_parse(SPOT, &m) == 1 && m.have_player == 1, "a player was read");
    CHECK(!strcmp(m.app, "Spotify"), "app name");
    CHECK(!strcmp(m.title, TITLE_JA), "Japanese title in full");
    CHECK(!strcmp(m.artist, "MIMiNARI, asmi"), "artist");
    CHECK(m.playing == 1 && m.position_ms == 17001 && m.duration_ms == 204471, "status, position, duration");
    CASE_DONE();
}
static void c_parse_youtube_music(void){
    bt_media_t m;
    CHECK(btmedia_parse(YTM, &m) == 1 && m.have_player == 1, "a player was read");
    CHECK(!strcmp(m.app, "YouTube Music"), "app name");
    CHECK(m.title[0] == 0 && m.artist[0] == 0, "no title, no artist");
    CHECK(m.duration_ms == 224001 && m.position_ms == 58945 && m.playing == 1, "duration, position, playing");
    CASE_DONE();
}
static void c_parse_paused_and_other_status(void){
    static const char *st[] = { "paused", "stopped", "forward-seek" };
    for(int i = 0; i < 3; i++){
        char buf[512];
        snprintf(buf, sizeof buf, HEAD STR("Name", "App") "      dict entry(\n         string \"Status\"\n         variant             string \"%s\"\n      )\n" TAIL, st[i]);
        bt_media_t m;
        CHECK(btmedia_parse(buf, &m) == 1 && m.playing == 0, "anything but playing is not playing");
    }
    CASE_DONE();
}
static void c_parse_no_player(void){
    bt_media_t m;
    static const char *bad[] = { "", "Error org.freedesktop.DBus.Error.UnknownObject: Method \"GetAll\" doesn't exist\n", "garbage \"x\" variant", "   array [\n   ]\n" };
    for(int i = 0; i < 4; i++){
        memset(&m, 0x7f, sizeof m);
        CHECK(btmedia_parse(bad[i], &m) == 0 && m.have_player == 0 && m.app[0] == 0 && m.title[0] == 0 && m.artist[0] == 0 &&
              m.playing == 0 && m.position_ms == 0 && m.duration_ms == 0, "no player: zeroed");
    }
    memset(&m, 0x7f, sizeof m);
    CHECK(btmedia_parse(NULL, &m) == 0 && m.have_player == 0, "NULL text");
    CASE_DONE();
}
static void c_parse_truncated_and_long(void){
    bt_media_t m;
    char cut[256];
    snprintf(cut, sizeof cut, "%.*s", 150, YTM);   /* ends inside the Name entry or just after it */
    (void)btmedia_parse(cut, &m);                  /* must not crash; whatever was read is kept */
    char big[1400]; char title[401];
    for(int i = 0; i < 200; i++){ title[2 * i] = (char)0xC3; title[2 * i + 1] = (char)0xA9; }   /* 200 x "e acute" = 400 bytes */
    title[400] = 0;
    snprintf(big, sizeof big, HEAD STR("Name", "App") TRACK(TSTR("Title", "%s")) TAIL, title);
    CHECK(btmedia_parse(big, &m) == 1, "long title parses");
    size_t n = strlen(m.title);
    CHECK(n > 0 && n < sizeof m.title && n % 2 == 0, "cut on a character boundary");
    for(size_t i = 0; i < n; i += 2) CHECK((unsigned char)m.title[i] == 0xC3 && (unsigned char)m.title[i + 1] == 0xA9, "still whole characters");
    CASE_DONE();
}
static void c_view_title_artist(void){
    bt_media_t m; bt_view_t v;
    btmedia_parse(SPOT, &m); btmedia_view(&m, &v);
    CHECK(!strcmp(v.line1, TITLE_JA) && !strcmp(v.line2, "MIMiNARI, asmi") && v.idle == 0, "title and artist");
    CASE_DONE();
}
static void c_view_app_name_fallback(void){
    bt_media_t m; bt_view_t v;
    btmedia_parse(YTM, &m); btmedia_view(&m, &v);
    CHECK(!strcmp(v.line1, "YouTube Music") && v.line2[0] == 0 && v.idle == 0, "the app name stands in, no artist line");
    CASE_DONE();
}
static void c_view_idle(void){
    bt_media_t m; bt_view_t v;
    memset(&v, 0x7f, sizeof v); btmedia_view(NULL, &v);
    CHECK(v.idle == 1 && v.line1[0] == 0 && v.line2[0] == 0, "NULL is idle");
    memset(&m, 0, sizeof m);
    memset(&v, 0x7f, sizeof v); btmedia_view(&m, &v);
    CHECK(v.idle == 1 && v.line1[0] == 0, "have_player 0 is idle");
    m.have_player = 1;
    memset(&v, 0x7f, sizeof v); btmedia_view(&m, &v);
    CHECK(v.idle == 1 && v.line1[0] == 0 && v.line2[0] == 0, "a player with no title and no app is idle");
    CASE_DONE();
}
static void c_position_estimate(void){
    bt_media_t m;
    btmedia_parse(SPOT, &m);
    CHECK(btmedia_position(&m, 3000) == 20001, "playing advances");
    CHECK(btmedia_position(&m, 999999999L) == 204471, "never past the duration");
    CHECK(btmedia_position(&m, -100000) == 0, "never below zero");
    m.playing = 0;
    CHECK(btmedia_position(&m, 3000) == 17001, "paused is frozen");
    m.playing = 1; m.position_ms = -5;
    CHECK(btmedia_position(&m, 0) == 0, "a negative position is zero");
    m.position_ms = 5000; m.duration_ms = 0;
    CHECK(btmedia_position(&m, 2000) == 7000, "unknown duration only clamps below");
    CHECK(btmedia_position(NULL, 100) == 0, "NULL");
    CASE_DONE();
}
static void c_bar_permille(void){
    CHECK(btmedia_bar_permille(17001, 204471) == 83, "about 8 percent");
    CHECK(btmedia_bar_permille(999999, 204471) == 1000, "past the end is full");
    CHECK(btmedia_bar_permille(0, 204471) == 0, "start");
    CHECK(btmedia_bar_permille(100, 0) == -1 && btmedia_bar_permille(100, -4) == -1, "no duration, no bar");
    CASE_DONE();
}
static void put(const char *root, const char *rel, const char *data, size_t n){
    char p[512], d[512];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    snprintf(d, sizeof d, "%s", p);
    for(char *s = d + strlen(root) + 1; *s; s++) if(*s == '/'){ *s = 0; mkdir(d, 0755); *s = '/'; }
    FILE *f = fopen(p, "w"); if(!f){ perror("fopen"); _exit(2); } fwrite(data, 1, n, f); fclose(f);
}
static void c_sink_active(void){
    static const char sink[] = "/usr/project/bluetoothd\0-n\0--noplugin=sap\0--plugin=a2dp,avrcp\0--mode=sink";
    static const char src[]  = "/usr/project/bluetoothd\0-n\0--noplugin=sap\0--plugin=a2dp,avrcp\0--mode=source";
    char a[] = "/tmp/btmedia_test_XXXXXX", b[] = "/tmp/btmedia_test_XXXXXX", c[] = "/tmp/btmedia_test_XXXXXX";
    CHECK(mkdtemp(a) && mkdtemp(b) && mkdtemp(c), "temp dirs");
    put(a, "1/cmdline", "init", 4);
    put(a, "412/cmdline", sink, sizeof sink - 1);
    CHECK(btmedia_sink_active(a) == 1, "bluetoothd --mode=sink is found");
    put(b, "412/cmdline", src, sizeof src - 1);
    CHECK(btmedia_sink_active(b) == 0, "--mode=source is not the panel's business");
    put(c, "self/cmdline", sink, sizeof sink - 1);
    put(c, "7/cmdline", "/usr/bin/other\0--mode=sink", 26);
    CHECK(btmedia_sink_active(c) == 0, "a non-numeric directory and a different program do not count");
    CHECK(btmedia_sink_active("/tmp/btmedia_test_missing_root") == 0, "a missing root");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"parse_spotify",                  c_parse_spotify},
        {"parse_youtube_music",            c_parse_youtube_music},
        {"parse_paused_and_other_status",  c_parse_paused_and_other_status},
        {"parse_no_player",                c_parse_no_player},
        {"parse_truncated_and_long",       c_parse_truncated_and_long},
        {"view_title_artist",              c_view_title_artist},
        {"view_app_name_fallback",         c_view_app_name_fallback},
        {"view_idle",                      c_view_idle},
        {"position_estimate",              c_position_estimate},
        {"bar_permille",                   c_bar_permille},
        {"sink_active",                    c_sink_active},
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
