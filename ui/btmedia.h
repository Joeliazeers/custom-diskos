/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* btmedia.h - the logic behind the Stock Bluetooth receiving screen: parse the phone's player state (BlueZ MediaPlayer1, as
 * dbus-send prints it), decide what to show, estimate the position between reads, and find a running Bluetooth sink. Pure, tested on the host. */
#ifndef BTMEDIA_H
#define BTMEDIA_H

typedef struct {
    int have_player;                  /* a Name or a Status was read */
    char app[64], title[160], artist[160];
    int playing;
    long position_ms, duration_ms;
} bt_media_t;

/* Parse the text `dbus-send --print-reply ... GetAll string:org.bluez.MediaPlayer1` prints. 1 (and have_player) when a Name or Status
 * key was read; else 0 with *out zeroed. Keys read: Name (app), Status ("playing" sets playing, anything else clears it), Position, and
 * inside Track: Title, Artist, Duration. Unknown keys and a title longer than the buffer (cut on a UTF-8 boundary) are tolerated. */
int btmedia_parse(const char *text, bt_media_t *out);

typedef struct { char line1[160], line2[160]; int idle; } bt_view_t;
/* What to show: a title gives line1 = title and line2 = artist (may be empty); no title but an app name gives line1 = the app and no
 * artist; nothing to show (m NULL, no player, no title and no app) is idle with empty lines. */
void btmedia_view(const bt_media_t *m, bt_view_t *v);

/* The position now: position_ms plus elapsed_ms while playing, else position_ms; clamped to [0, duration_ms] when the duration is
 * known, to >= 0 otherwise. */
long btmedia_position(const bt_media_t *m, long elapsed_ms);
/* Progress bar fill 0..1000, or -1 when the duration is unknown (no bar). */
int btmedia_bar_permille(long position_ms, long duration_ms);

/* 1 when a process under proc_root (all-digit directory names) has bluetoothd and --mode=sink on its command line, i.e. the Disc is
 * receiving from a phone; --mode=source (the Disc playing to headphones) is 0. A missing root is 0. */
int btmedia_sink_active(const char *proc_root);

/* The shell command the panel runs to read the connected phone's player: the sink's device from bluealsa-cli, the playerN node under it,
 * then that player's properties. Prints nothing when there is no device or player. Read-only; always ends in exit 0. */
#define BTMEDIA_CMD \
    "d=$(bluealsa-cli list-pcms 2>/dev/null | sed -n 's#.*/\\(dev_[0-9A-Fa-f_]*\\)/a2dpsnk/.*#\\1#p' | head -n 1); " \
    "[ -n \"$d\" ] || exit 0; " \
    "o=/org/bluez/hci0/$d; " \
    "p=$(dbus-send --system --print-reply --dest=org.bluez $o org.freedesktop.DBus.Introspectable.Introspect 2>/dev/null | grep -o 'player[0-9]*' | head -n 1); " \
    "[ -n \"$p\" ] || exit 0; " \
    "dbus-send --system --print-reply --dest=org.bluez $o/$p org.freedesktop.DBus.Properties.GetAll string:org.bluez.MediaPlayer1 2>/dev/null; exit 0"

#endif
