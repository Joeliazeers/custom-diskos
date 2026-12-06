/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "dacscreen.h"
#include "dacinfo.h"
#include "btmedia.h"
#include "procrun.h"
#include "theme.h"
#include "theme_kit.h"
#include "screens.h"
#include "system.h"
#include "config.h"
#include "i18n.h"
#include <stdio.h>
#include <string.h>

int ui_label_set_changed(lv_obj_t *obj, const char *txt);   /* ui.c: a label's text only when its input changes */

enum { KIND_NONE, KIND_DAC, KIND_BT };
#define BT_BAR_W      180
#define BT_READ_EVERY 3       /* ticks (seconds) between reads of the phone's player */
#define BT_READ_MS    2500    /* a read that takes longer is dropped */
#define BT_OUT        4096

static lv_obj_t *g_panel, *g_veil, *g_time, *g_row, *g_bicon, *g_btxt, *g_usb, *g_rate;
static lv_obj_t *g_title, *g_artist, *g_bar, *g_fill;
static lv_timer_t *g_timer;
static int g_kind;                     /* what the panel shows: KIND_NONE (hidden), KIND_DAC or KIND_BT */
static char g_clock[24];
static int g_pct = -1, g_chg;
static bt_media_t g_media;             /* the phone's player as last read; have_player 0 = nothing (idle) */
static uint32_t g_media_ms;            /* lv_tick of that read: the position is estimated from it */
static unsigned g_proc;                /* the read in flight (0 = none) */
static int g_bt_tick;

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

static void show(lv_obj_t *o, int on)
{
    if(on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void paint_dac(void)
{
    ui_label_set_changed(g_time, g_clock[0] ? g_clock : "--:--");
    paint_battery();
    int hz = 0, ch = 0;
    char r[48] = "";
    if(dac_scan_asound("/proc/asound", &hz, &ch)) dac_rate_text(r, sizeof r, hz, ch);
    ui_label_set_changed(g_rate, r);
    show(g_rate, r[0] != 0);   /* unknown: the line is left out */
}

/* ---- the Bluetooth content: what the phone's player says, read off the UI thread ---- */

static int read_file(const char *path, char *out, size_t cap)
{
    FILE *f = fopen(path, "r");
    if(!f) return 0;
    size_t n = fread(out, 1, cap - 1, f);
    fclose(f);
    out[n] = 0;
    return 1;
}

/* Whatever the read gave, the media is replaced by it; anything that is not a parsed player is "nothing" (idle), never the last song. */
static void media_take(const char *text)
{
    btmedia_parse(text, &g_media);
    g_media_ms = lv_tick_get();
}

static void bt_poll(void)
{
    static char out[BT_OUT];
    if(cfg_get_int("bt_screen_force", 0)){                     /* hidden test seam: bt_screen_fake names a file holding a dump */
        static char last[BT_OUT];                              /* only a changed file counts as a new read: a static dump keeps advancing */
        const char *fake = cfg_get_str("bt_screen_fake", "");
        if(!(fake[0] && read_file(fake, out, sizeof out))) out[0] = 0;
        if(strcmp(out, last) || !g_media_ms){ snprintf(last, sizeof last, "%s", out); media_take(out); }
        return;
    }
    if(g_proc){
        int r = proc_poll(g_proc, out, sizeof out);
        if(!r) return;                                         /* still pending */
        g_proc = 0;
        media_take(r == PROC_COMPLETE ? out : "");             /* failed, timed out, truncated or cancelled: nothing */
        return;
    }
    if(g_bt_tick++ % BT_READ_EVERY == 0) g_proc = proc_start(BTMEDIA_CMD, BT_READ_MS, BT_OUT);   /* 0 = no capacity: try again */
}

static void paint_bt(void)
{
    paint_battery();
    bt_view_t v;
    btmedia_view(&g_media, &v);
    if(v.idle){
        ui_label_set_changed(g_title, tr("Bluetooth"));
        ui_label_set_changed(g_artist, tr("Waiting for a song"));
        show(g_artist, 1);
        show(g_bar, 0);
        return;
    }
    ui_label_set_changed(g_title, v.line1);
    ui_label_set_changed(g_artist, v.line2);
    show(g_artist, v.line2[0] != 0);
    int pm = btmedia_bar_permille(btmedia_position(&g_media, (long)lv_tick_elaps(g_media_ms)), g_media.duration_ms);
    if(pm < 0){ show(g_bar, 0); return; }                      /* unknown duration: no bar */
    int w = BT_BAR_W * pm / 1000;
    if(lv_obj_get_width(g_fill) != w) lv_obj_set_width(g_fill, w);
    show(g_bar, 1);
}

/* Switch the content: the other kind's labels go, this kind's come. */
static void set_kind(int kind)
{
    int was = g_kind;
    g_kind = kind;
    if(kind == KIND_NONE){
        show(g_panel, 0);
        saver_custom_bg_stop();                                /* nothing left running behind a hidden panel */
    } else if(was == KIND_NONE){
        int img = saver_custom_bg_start(g_panel);              /* the saver's Custom image when it is the chosen style, else plain black */
        show(g_veil, img);
        show(g_panel, 1);
    }
    if(was == KIND_BT && kind != KIND_BT){
        if(g_proc){ proc_cancel(g_proc); g_proc = 0; }
        memset(&g_media, 0, sizeof g_media);
    }
    if(kind == KIND_BT && was != KIND_BT){ memset(&g_media, 0, sizeof g_media); g_bt_tick = 0; g_media_ms = lv_tick_get(); }
    show(g_time, kind == KIND_DAC);
    show(g_usb, kind == KIND_DAC);
    if(kind != KIND_DAC) show(g_rate, 0);
    show(g_title, kind == KIND_BT);
    if(kind != KIND_BT){ show(g_artist, 0); show(g_bar, 0); }
}

void dacscreen_tick(void)
{
    if(!g_panel) return;
    if(!ui_screen_backlight_on()) return;                      /* dark: no scan, no read, no repaint */
    int dac = dac_mode_wanted(ui_detect_source_mode(), cfg_get_int("dac_screen_force", 0));   /* dac_screen_force: hidden test seam */
    int kind = dac ? KIND_DAC : (cfg_get_int("bt_screen_force", 0) || btmedia_sink_active("/proc")) ? KIND_BT : KIND_NONE;
    if(kind != g_kind) set_kind(kind);
    if(g_kind == KIND_DAC) paint_dac();
    else if(g_kind == KIND_BT){ bt_poll(); paint_bt(); }
}

static void tick_cb(lv_timer_t *t){ (void)t; dacscreen_tick(); }

int dacscreen_shown(void){ return g_panel && g_kind != KIND_NONE; }

void dacscreen_set_clock(const char *text)
{
    snprintf(g_clock, sizeof g_clock, "%s", text ? text : "");
    if(g_kind == KIND_DAC && g_time) ui_label_set_changed(g_time, g_clock[0] ? g_clock : "--:--");
}

void dacscreen_set_battery(int pct, int charging)
{
    g_pct = pct; g_chg = charging;
    if(g_kind != KIND_NONE) paint_battery();
}

static lv_obj_t *mk_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    if(font) lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, "");
    return l;
}

/* A one-line, centred, 280 px wide label that ends in an ellipsis when the text is longer: the height is fixed to one line, or LVGL wraps. */
static lv_obj_t *mk_line(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int y)
{
    lv_obj_t *l = mk_label(parent, font, color);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_size(l, 280, lv_font_get_line_height(font));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    return l;
}

void dacscreen_create(lv_obj_t *home_root)
{
    if(g_timer){ lv_timer_delete(g_timer); g_timer = NULL; }
    if(g_proc){ proc_cancel(g_proc); g_proc = 0; }
    saver_custom_bg_stop();   /* a rebuilt Home deletes the old panel and its image with it; drop the saver's bookkeeping */
    g_panel = g_veil = g_time = g_row = g_bicon = g_btxt = g_usb = g_rate = g_title = g_artist = g_bar = g_fill = NULL;
    g_kind = KIND_NONE;
    memset(&g_media, 0, sizeof g_media);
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

    g_veil = lv_obj_create(g_panel);                          /* a dark layer over the image so the text stays readable */
    lv_obj_remove_style_all(g_veil);
    lv_obj_set_size(g_veil, 360, 360);
    lv_obj_set_pos(g_veil, 0, 0);
    lv_obj_set_style_bg_color(g_veil, TC(CANVAS), 0);
    lv_obj_set_style_bg_opa(g_veil, LV_OPA_50, 0);
    lv_obj_clear_flag(g_veil, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_veil, LV_OBJ_FLAG_HIDDEN);

    g_row = lv_obj_create(g_panel);                           /* battery glyph and percent, side by side */
    lv_obj_remove_style_all(g_row);
    lv_obj_set_size(g_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(g_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_row, 6, 0);
    lv_obj_clear_flag(g_row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(g_row, LV_ALIGN_TOP_MID, 0, 72);
    g_bicon = mk_label(g_row, NULL, TC(TEXT_SECONDARY));      /* LVGL's default face carries the LV_SYMBOL_* glyphs */
    g_btxt  = mk_label(g_row, TF(UI_14), TC(TEXT_SECONDARY));

    /* the USB DAC content */
    g_time = mk_label(g_panel, TF(SAVER_CLOCK), TC(TEXT_PRIMARY));
    lv_obj_align(g_time, LV_ALIGN_TOP_MID, 0, 124);
    g_usb = mk_label(g_panel, TF(UI_20), TC(TEXT_PRIMARY));
    lv_label_set_text(g_usb, tr("USB DAC"));
    lv_obj_align(g_usb, LV_ALIGN_TOP_MID, 0, 218);
    g_rate = mk_label(g_panel, TF(UI_16), TC(TEXT_SECONDARY));
    lv_obj_align(g_rate, LV_ALIGN_TOP_MID, 0, 250);
    lv_obj_add_flag(g_rate, LV_OBJ_FLAG_HIDDEN);

    /* the Bluetooth content: the user's own text (title, artist) takes the faces that carry CJK */
    g_title  = mk_line(g_panel, TF(HEADER), TC(TEXT_PRIMARY), 156);
    g_artist = mk_line(g_panel, TF(USER_16), TC(TEXT_SECONDARY), 196);
    g_bar = lv_obj_create(g_panel);
    lv_obj_remove_style_all(g_bar);
    lv_obj_set_size(g_bar, BT_BAR_W, 6);
    lv_obj_set_pos(g_bar, (360 - BT_BAR_W) / 2, 244);
    lv_obj_set_style_radius(g_bar, 3, 0);
    lv_obj_set_style_bg_color(g_bar, TC(CONTROL_TRACK_STRONG), 0);
    lv_obj_set_style_bg_opa(g_bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g_bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    g_fill = lv_obj_create(g_bar);
    lv_obj_remove_style_all(g_fill);
    lv_obj_set_size(g_fill, 0, 6);
    lv_obj_set_pos(g_fill, 0, 0);
    lv_obj_set_style_radius(g_fill, 3, 0);
    lv_obj_set_style_bg_color(g_fill, TC(CONTROL_FILL), 0);
    lv_obj_set_style_bg_opa(g_fill, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g_fill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_title, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_artist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_bar, LV_OBJ_FLAG_HIDDEN);

    paint_battery();
    g_timer = lv_timer_create(tick_cb, 1000, NULL);
}
