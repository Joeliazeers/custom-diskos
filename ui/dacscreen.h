/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* dacscreen.h - the Stock theme's USB DAC panel: a full-size layer on top of Home, shown while the Disc is a computer's sound
 * card (volume ring, time, "USB DAC" and the sample rate when known, battery). See docs/superpowers/specs/2026-12-06-stock-dac-screen-design.md. */
#ifndef DACSCREEN_H
#define DACSCREEN_H
#include "lvgl/lvgl.h"

/* Build the hidden panel as the last child of Home's root. Resets its state first: a rebuilt Home calls it again. */
void dacscreen_create(lv_obj_t *home_root);
/* Once a second (its own LVGL timer; callable directly): shows or hides the panel when the wanted state changes and, while
 * shown, refreshes the ring, "Vol N" and the rate line from changed values only. */
void dacscreen_tick(void);
/* 1 while the panel is up: the idle chain then never opens the saver over it (the panel still dims and turns off). */
int  dacscreen_shown(void);
/* The Home clock text (as formatted for the 12/24-hour setting) and the battery percent (-1 unknown) with its charging state. */
void dacscreen_set_clock(const char *text);
void dacscreen_set_battery(int pct, int charging);

#endif
