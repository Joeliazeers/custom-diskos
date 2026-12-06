/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "dacscreen.h"
#include "dacinfo.h"
#include "theme.h"
#include "theme_kit.h"
#include "screens.h"
#include "ipc.h"
#include "volcap.h"
#include "config.h"
#include "i18n.h"
#include <stdio.h>
#include <string.h>

int ui_label_set_changed(lv_obj_t *obj, const char *txt);   /* ui.c: a label's text only when its input changes */

#define RING_D     348    /* the ring hugs the bezel; 8 px wide */
#define RING_W     8

static lv_obj_t *g_panel, *g_veil, *g_arc, *g_time, *g_row, *g_bicon, *g_btxt, *g_usb, *g_rate, *g_vol;
static lv_timer_t *g_timer;
static int g_on;                       /* the panel is up */
static char g_clock[24];
static int g_pct = -1, g_chg;

static const char *batt_symbol(int pct, int chg)
{
    if(chg) return LV_SYMBOL_CHARGE;
    return pct >= 88 ? LV_SYMBOL_BATTERY_FULL : pct >= 63 ? LV_SYMBOL_BATTERY_3 : pct >= 38 ? LV_SYMBOL_BATTERY_2 :
           pct >= 13 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY;
}

static void paint_battery(void)
{
    if(!g_row) return;
    if(g_pct < 0){ lv_obj_add_flag(g_row, LV_OBJ_FLAG_HIDDEN); return; }   /* unknown: nothing, never a guess */
    char t[8];
    snprintf(t, sizeof t, "%d%%", g_pct > 100 ? 100 : g_pct);
    ui_label_set_changed(g_bicon, batt_symbol(g_pct, g_chg));
    ui_label_set_changed(g_btxt, t);
    lv_obj_remove_flag(g_row, LV_OBJ_FLAG_HIDDEN);
}

static void paint_all(void)
{
    track_state_t st; ipc_get_state(&st);
    int cap = vol_cap(cfg_get_int("max_vol", -1));
    int vol = vol_clamp(st.volume, cap);
    int permille = dac_ring_permille(vol, cap);
    if(lv_arc_get_value(g_arc) != permille) lv_arc_set_value(g_arc, permille);
    char v[16];
    snprintf(v, sizeof v, "%s %d", tr("Vol"), vol);
    ui_label_set_changed(g_vol, v);
    ui_label_set_changed(g_time, g_clock[0] ? g_clock : "--:--");
    paint_battery();
    int hz = 0, ch = 0;
    char r[48] = "";
    if(dac_scan_asound("/proc/asound", &hz, &ch)) dac_rate_text(r, sizeof r, hz, ch);
    ui_label_set_changed(g_rate, r);
    if(r[0]) lv_obj_remove_flag(g_rate, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(g_rate, LV_OBJ_FLAG_HIDDEN);   /* unknown: the line is left out */
}

void dacscreen_tick(void)
{
    if(!g_panel) return;
    int want = dac_mode_wanted(ui_detect_source_mode(), cfg_get_int("dac_screen_force", 0));   /* dac_screen_force: hidden test seam */
    if(want != g_on){
        g_on = want;
        if(want){
            int img = saver_custom_bg_start(g_panel);              /* the saver's Custom image when it is the chosen style, else plain black */
            if(img) lv_obj_remove_flag(g_veil, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(g_veil, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(g_panel, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_panel, LV_OBJ_FLAG_HIDDEN);
            saver_custom_bg_stop();                                /* nothing left running behind a hidden panel */
        }
    }
    if(g_on) paint_all();
}

static void tick_cb(lv_timer_t *t){ (void)t; dacscreen_tick(); }

int dacscreen_shown(void){ return g_panel && g_on; }

void dacscreen_set_clock(const char *text)
{
    snprintf(g_clock, sizeof g_clock, "%s", text ? text : "");
    if(g_on && g_time) ui_label_set_changed(g_time, g_clock[0] ? g_clock : "--:--");
}

void dacscreen_set_battery(int pct, int charging)
{
    g_pct = pct; g_chg = charging;
    if(g_on) paint_battery();
}

static lv_obj_t *mk_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    if(font) lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, "");
    return l;
}

void dacscreen_create(lv_obj_t *home_root)
{
    if(g_timer){ lv_timer_delete(g_timer); g_timer = NULL; }
    saver_custom_bg_stop();   /* a rebuilt Home deletes the old panel and its image with it; drop the saver's bookkeeping */
    g_panel = g_veil = g_arc = g_time = g_row = g_bicon = g_btxt = g_usb = g_rate = g_vol = NULL;
    g_on = 0;
    if(!home_root) return;

    g_panel = lv_obj_create(home_root);
    lv_obj_remove_style_all(g_panel);
    kit_isolate(g_panel);                                     /* the kit's styling pass leaves the whole panel alone */
    lv_obj_set_size(g_panel, 360, 360);
    lv_obj_set_pos(g_panel, 0, 0);
    lv_obj_set_style_bg_color(g_panel, TC(CANVAS), 0);
    lv_obj_set_style_bg_opa(g_panel, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g_panel, LV_OBJ_FLAG_SCROLLABLE);       /* clickable: it takes the touches Home's carousel would */
    lv_obj_add_flag(g_panel, LV_OBJ_FLAG_HIDDEN);

    g_veil = lv_obj_create(g_panel);                          /* a dark layer over the image so the ring and time stay readable */
    lv_obj_remove_style_all(g_veil);
    lv_obj_set_size(g_veil, 360, 360);
    lv_obj_set_pos(g_veil, 0, 0);
    lv_obj_set_style_bg_color(g_veil, TC(CANVAS), 0);
    lv_obj_set_style_bg_opa(g_veil, LV_OPA_50, 0);
    lv_obj_clear_flag(g_veil, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_veil, LV_OBJ_FLAG_HIDDEN);

    g_arc = lv_arc_create(g_panel);
    lv_obj_set_size(g_arc, RING_D, RING_D);
    lv_obj_center(g_arc);
    lv_arc_set_rotation(g_arc, 135);
    lv_arc_set_bg_angles(g_arc, 0, 270);                      /* open at the bottom, like the volume dial */
    lv_arc_set_range(g_arc, 0, 1000);
    lv_arc_set_value(g_arc, 0);
    lv_obj_set_style_arc_width(g_arc, RING_W, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g_arc, RING_W, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g_arc, TC(CONTROL_TRACK_STRONG), LV_PART_MAIN);
    lv_obj_set_style_arc_color(g_arc, TC(CONTROL_FILL), LV_PART_INDICATOR);
    lv_obj_set_style_opa(g_arc, LV_OPA_TRANSP, LV_PART_KNOB);   /* a readout, not a control: no knob, no touch */
    lv_obj_remove_flag(g_arc, LV_OBJ_FLAG_CLICKABLE);

    g_row = lv_obj_create(g_panel);                           /* battery glyph and percent, side by side */
    lv_obj_remove_style_all(g_row);
    lv_obj_set_size(g_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(g_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_row, 6, 0);
    lv_obj_clear_flag(g_row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(g_row, LV_ALIGN_TOP_MID, 0, 44);
    g_bicon = mk_label(g_row, NULL, TC(TEXT_SECONDARY));      /* LVGL's default face carries the LV_SYMBOL_* glyphs */
    g_btxt  = mk_label(g_row, TF(UI_14), TC(TEXT_SECONDARY));

    g_time = mk_label(g_panel, TF(SAVER_CLOCK), TC(TEXT_PRIMARY));
    lv_obj_align(g_time, LV_ALIGN_TOP_MID, 0, 96);

    g_usb = mk_label(g_panel, TF(UI_20), TC(TEXT_PRIMARY));
    lv_label_set_text(g_usb, tr("USB DAC"));
    lv_obj_align(g_usb, LV_ALIGN_TOP_MID, 0, 190);

    g_rate = mk_label(g_panel, TF(UI_16), TC(TEXT_SECONDARY));
    lv_obj_align(g_rate, LV_ALIGN_TOP_MID, 0, 222);
    lv_obj_add_flag(g_rate, LV_OBJ_FLAG_HIDDEN);

    g_vol = mk_label(g_panel, TF(UI_16), TC(TEXT_PRIMARY));
    lv_obj_align(g_vol, LV_ALIGN_BOTTOM_MID, 0, -26);         /* the gap at the bottom of the ring */

    paint_battery();
    g_timer = lv_timer_create(tick_cb, 1000, NULL);
}
