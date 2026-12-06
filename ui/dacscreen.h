/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* dacscreen.h - the Stock theme's quiet panel: a full-size layer on top of Home with two contents. While the Disc is a computer's
 * sound card: the time, "USB DAC", the sample rate when known, the battery. While it receives from a phone over Bluetooth: the
 * title and artist (the app's name when the app sends no title), a progress bar, the battery.
 * See docs/superpowers/specs/2026-12-06-stock-dac-screen-design.md and 2026-12-06-stock-bluetooth-screen-design.md. */
#ifndef DACSCREEN_H
#define DACSCREEN_H
#include "lvgl/lvgl.h"

/* Build the hidden panel as the last child of Home's root. Resets its state first: a rebuilt Home calls it again. */
void dacscreen_create(lv_obj_t *home_root);
/* Once a second (its own LVGL timer; callable directly): shows or hides the panel when the wanted state changes and, while
 * shown, refreshes what the content shows from changed values only; it does nothing while the panel is dark. */
void dacscreen_tick(void);
/* 1 while the panel is up: the idle chain then never opens the saver over it (the panel still dims and turns off). */
int  dacscreen_shown(void);
/* The Home clock text (as formatted for the 12/24-hour setting) and the battery percent (-1 unknown) with its charging state. */
void dacscreen_set_clock(const char *text);
void dacscreen_set_battery(int pct, int charging);

#endif
