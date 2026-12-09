/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* theme_kit_stock.c - "stock": the look and flow of FiiO's own V2.57 interface on diskOS.
 *
 * Home is stock's carousel of large icons (Browse files, Now playing, Streaming, Category, Settings), Now Playing is
 * the sharp cover filling the screen under a dim, with a scrolling title, a round maroon play key and a row of round
 * keys, and lists are plain rows under a centred red title. The pictures and the face are FiiO's own, read from the
 * device's firmware at runtime (/usr/project/config): nothing of FiiO's is bundled, and without them the theme falls
 * back to LVGL symbols and Default's fonts. Home drops Search and play/pause, as on stock; Now Playing
 * keeps every key and the ring's turn-to-seek band around the edge. */
#include "theme.h"
#include "theme_kit.h"
#include "screens.h"
#include "folderbrowser.h"
#include "system.h"
#include "custom_saver_apply.h"
#include "argb_resample.h"
#include "np_time.h"
#include "i18n.h"
#include "cover_backdrop.h"
#include "genbox.h"
#include "dacscreen.h"
#include "stock_tile_playlist.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

lv_obj_t *kit_edge_header(lv_obj_t *root, const char *title, lv_event_cb_t back_cb);   /* ui.c */

/* ---- FiiO's pictures, from the device's own firmware ---- */
#define STOCK_IMG_DIR "/usr/project/config/img/"
enum { IMG_FILES, IMG_PLAYING, IMG_STREAMING, IMG_CATEGORY, IMG_SETTINGS, IMG_PLAYLISTS, IMG_COUNT };
static struct { const char *rel; lv_image_dsc_t dsc; int tried; lv_image_dsc_t small; int small_tried;
                lv_image_dsc_t large; int large_tried; } g_img[IMG_COUNT] = {
    [IMG_FILES]     = { "apps/launcher/file_p.png" },
    [IMG_PLAYING]   = { "apps/launcher/playing_p.png" },
    [IMG_STREAMING] = { "apps/launcher/streaming_media_p.png" },
    [IMG_CATEGORY]  = { "apps/launcher/all_songs_p.png" },
    [IMG_SETTINGS]  = { "apps/launcher/setting_p.png" },
    [IMG_PLAYLISTS] = { NULL },   /* not in the firmware: drawn by us, built into the program (stock_tile_playlist.c) */
};
/* decoded once and kept (six ~80 KB icons); NULL = the file is missing or unreadable */
static const lv_image_dsc_t *stock_img(int i){
    if(i < 0 || i >= IMG_COUNT) return NULL;
    if(g_img[i].tried) return g_img[i].dsc.data ? &g_img[i].dsc : NULL;
    g_img[i].tried = 1;
    if(i == IMG_PLAYLISTS){                                /* the built-in picture: read-only data, never freed */
        lv_image_dsc_t *e = &g_img[i].dsc;
        e->header.magic = LV_IMAGE_HEADER_MAGIC;
        e->header.cf = LV_COLOR_FORMAT_ARGB8888;
        e->header.w = STOCK_TILE_PLAYLIST_W; e->header.h = STOCK_TILE_PLAYLIST_H; e->header.stride = STOCK_TILE_PLAYLIST_W * 4;
        e->data_size = sizeof stock_tile_playlist_px;
        e->data = stock_tile_playlist_px;
        return e;
    }
    char path[160];
    snprintf(path, sizeof path, STOCK_IMG_DIR "%s", g_img[i].rel);
    int w = 0, h = 0;
    unsigned char *px = custom_still_load(path, &w, &h);   /* bounded PNG read, already BGRA */
    if(!px || w <= 0 || h <= 0){ if(px) custom_still_free(px); return NULL; }
    lv_image_dsc_t *d = &g_img[i].dsc;
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_ARGB8888;
    d->header.w = w; d->header.h = h; d->header.stride = w * 4;
    d->data_size = w * h * 4;
    d->data = px;
    return d;
}

/* A side item's picture, shrunk once (area average over premultiplied colour, so edges keep no dark fringe). Drawing it
 * at rest is a plain copy; LVGL resampling it on every frame is what made Home and every slide over it stutter. */
#define CAR_REST_SCALE 118            /* 256 - 138: a neighbour's size, as car_shape() puts it */
/* One cached copy of picture i at scale/256 of its size (made once by argb_resample); the full picture if it can't be. */
static const lv_image_dsc_t *stock_img_copy(int i, int scale, lv_image_dsc_t *d, int *tried){
    const lv_image_dsc_t *big = stock_img(i);
    if(!big) return NULL;
    if(*tried) return d->data ? d : big;
    *tried = 1;
    int sw = big->header.w, sh = big->header.h;
    int dw = (sw * scale + 128) / 256, dh = (sh * scale + 128) / 256;
    if(dw < 1 || dh < 1) return big;
    uint8_t *out = argb_resample(big->data, sw, sh, (int)big->header.stride, dw, dh);
    if(!out) return big;
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_ARGB8888;
    d->header.w = dw; d->header.h = dh; d->header.stride = dw * 4;
    d->data_size = (uint32_t)dw * dh * 4;
    d->data = out;
    return d;
}
static const lv_image_dsc_t *stock_img_small(int i){
    if(i < 0 || i >= IMG_COUNT) return NULL;
    return stock_img_copy(i, CAR_REST_SCALE, &g_img[i].small, &g_img[i].small_tried);
}
/* the centre item's picture, a little smaller than FiiO's now (146x143 -> 146x142, inside CAR_ITEM_W) */
#define CAR_CENTER_SCALE 255
static const lv_image_dsc_t *stock_img_large(int i){
    if(i < 0 || i >= IMG_COUNT) return NULL;
    return stock_img_copy(i, CAR_CENTER_SCALE, &g_img[i].large, &g_img[i].large_tried);
}

/* ---- header and lists: a centred red title, plain rows, ">" chevrons ---- */
static lv_obj_t *stock_header(lv_obj_t *root, const char *title, lv_event_cb_t back_cb){
    lv_obj_t *t = kit_edge_header(root, title, back_cb);
    lv_obj_set_style_text_color(t, TC(ACCENT_PRIMARY), 0);
    return t;
}
static void stock_style(lv_obj_t *o, kit_role_t r){
    switch(r){
    case KIT_TITLE:
        lv_obj_set_style_text_color(o, TC(ACCENT_PRIMARY), 0);
        break;
    case KIT_ROW:   /* no cards: text on the canvas, a faint press */
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(o, 0, 0);
        lv_obj_set_style_shadow_width(o, 0, 0);
        lv_obj_set_style_radius(o, 12, 0);
        lv_obj_set_style_bg_color(o, TC(LIST_PRESSED), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_STATE_PRESSED);
        break;
    case KIT_ROW_CHEVRON:   /* stock's lists carry no drill-down marks */
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        break;
    case KIT_SECTION:
        lv_obj_set_style_text_color(o, TC(TEXT_MUTED), 0);
        break;
    case KIT_POPUP:
        lv_obj_set_style_radius(o, 24, 0);
        lv_obj_set_style_border_width(o, 0, 0);
        break;
    case KIT_SLIDER: case KIT_BAR:
        lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
        break;
    default: break;
    }
}

/* ---- Home: stock's carousel ---- */
#define CAR_ITEM_W 170
#define CAR_ITEM_H 190   /* picture 142 + caption: ends above the mini player (y 266), which a taller box used to overlap */
#define CAR_BOX_H  290
static lv_obj_t *g_car;

/* the item at the centre is enlarged and captioned; its neighbours shrink and dim on the same line */
#define CAR_MAX 8
static lv_obj_t *g_car_btn[CAR_MAX], *g_car_pic[CAR_MAX], *g_car_sym[CAR_MAX], *g_car_cap[CAR_MAX], *g_car_dot[CAR_MAX];
static int g_car_img[CAR_MAX], g_car_n, g_car_dot_on = -1;
static int car_find(lv_obj_t *btn){ for(int i = 0; i < g_car_n; i++) if(g_car_btn[i] == btn) return i; return -1; }
/* Each item by its distance from the centre: smaller and dimmer towards the sides, all on one line, and only the
 * centre one captioned. At rest every picture is a ready copy drawn unscaled (the large one in the centre, the
 * pre-shrunk one beside it); only while the carousel moves is the full picture scaled live. Fading uses image_opa
 * and text_opa, never an object's opa, which would draw each item through its own layer on every frame. */
static void car_shape(lv_obj_t *car){
    lv_area_t ca; lv_obj_get_coords(car, &ca);
    int cx = (ca.x1 + ca.x2) / 2, near = -1, near_d = 1 << 30;
    for(uint32_t i = 0; i < lv_obj_get_child_count(car); i++){
        lv_obj_t *it = lv_obj_get_child(car, (int32_t)i);
        lv_area_t a; lv_obj_get_coords(it, &a);
        int d = LV_ABS((a.x1 + a.x2) / 2 - cx);
        int k = car_find(it);
        if(k >= 0 && d < near_d){ near_d = d; near = k; }
        if(d > CAR_ITEM_W) d = CAR_ITEM_W;
        if(lv_obj_get_style_translate_y(it, 0) != 0) lv_obj_set_style_translate_y(it, 0, 0);
        if(k < 0) continue;
        lv_opa_t pic_opa = (lv_opa_t)(LV_OPA_COVER - d * (LV_OPA_COVER - LV_OPA_50) / CAR_ITEM_W);
        int half = CAR_ITEM_W / 2;
        lv_opa_t cap_opa = (lv_opa_t)(d >= half ? 0 : LV_OPA_COVER - d * LV_OPA_COVER / half);
        if(g_car_cap[k] && lv_obj_get_style_text_opa(g_car_cap[k], 0) != cap_opa) lv_obj_set_style_text_opa(g_car_cap[k], cap_opa, 0);
        if(g_car_sym[k]){                                                 /* a symbol stand-in: left at its size */
            if(lv_obj_get_style_text_opa(g_car_sym[k], 0) != pic_opa) lv_obj_set_style_text_opa(g_car_sym[k], pic_opa, 0);
            continue;
        }
        if(!g_car_pic[k] || g_car_img[k] < 0) continue;
        if(lv_obj_get_style_image_opa(g_car_pic[k], 0) != pic_opa) lv_obj_set_style_image_opa(g_car_pic[k], pic_opa, 0);
        int32_t scale = CAR_CENTER_SCALE - d * (CAR_CENTER_SCALE - CAR_REST_SCALE) / CAR_ITEM_W;
        const lv_image_dsc_t *big = stock_img(g_car_img[k]), *want;
        int32_t live;
        if(d == 0){ want = stock_img_large(g_car_img[k]); live = 256; }
        else if(scale <= CAR_REST_SCALE){ want = stock_img_small(g_car_img[k]); live = 256; }
        else { want = big; live = scale; }
        if(!big || !want) continue;
        if(d == 0 && want == big) live = CAR_CENTER_SCALE;               /* no memory for the copy: scale the original */
        if(lv_image_get_src(g_car_pic[k]) != (const void *)want) lv_image_set_src(g_car_pic[k], want);
        if(want == big) lv_image_set_pivot(g_car_pic[k], big->header.w / 2, 0);
        if(lv_image_get_scale(g_car_pic[k]) != live) lv_image_set_scale(g_car_pic[k], live);
        /* every picture on the centre picture's middle line: drop it by half of what it lacks in height */
        int nh = big->header.h, py = (nh * CAR_CENTER_SCALE / 256 - nh * scale / 256) / 2;
        if(lv_obj_get_style_translate_y(g_car_pic[k], 0) != py) lv_obj_set_style_translate_y(g_car_pic[k], py, 0);
    }
    if(near != g_car_dot_on){                                             /* the page dots follow the centred item */
        for(int k = 0; k < g_car_n; k++) if(g_car_dot[k])
            lv_obj_set_style_bg_color(g_car_dot[k], k == near ? TC(PAGE_DOT_ACTIVE) : TC(PAGE_DOT_INACTIVE), 0);
        g_car_dot_on = near;
    }
}
static void car_scroll_cb(lv_event_t *e){ car_shape(lv_event_get_target(e)); }

/* restyle an existing Home button into a carousel item: its own children hidden, the stock picture and a caption */
static void car_dress(lv_obj_t *btn, int img, const char *caption, const char *fallback_symbol){
    for(uint32_t i = 0; i < lv_obj_get_child_count(btn); i++)
        lv_obj_add_flag(lv_obj_get_child(btn, (int32_t)i), LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_parent(btn, g_car);
    lv_obj_set_size(btn, CAR_ITEM_W, CAR_ITEM_H);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_set_style_opa(btn, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    kit_keep(btn);
    const lv_image_dsc_t *d = stock_img(img);
    lv_obj_t *pic;
    if(d){ pic = lv_image_create(btn); lv_image_set_src(pic, d); }
    else {   /* no stock picture on this device: a large symbol in its place */
        pic = lv_label_create(btn);
        lv_label_set_text(pic, fallback_symbol);
        lv_obj_set_style_text_font(pic, TF(UI_40), 0);
        lv_obj_set_style_text_color(pic, TC(ACCENT_PRIMARY), 0);
    }
    lv_obj_clear_flag(pic, LV_OBJ_FLAG_CLICKABLE);
    if(d) lv_obj_align(pic, LV_ALIGN_TOP_MID, 0, 0);
    else lv_obj_align(pic, LV_ALIGN_TOP_MID, 0, 71 - 22);   /* a symbol sits on the centre picture's middle line */
    kit_keep(pic);
    int k = car_find(btn);
    if(k < 0 && g_car_n < CAR_MAX) k = g_car_n++;
    if(k >= 0){ g_car_btn[k] = btn; g_car_pic[k] = d ? pic : NULL; g_car_sym[k] = d ? NULL : pic; g_car_img[k] = d ? img : -1; }
    lv_obj_t *cap = lv_label_create(btn);
    lv_label_set_text(cap, caption);
    lv_obj_set_style_text_font(cap, TF(UI_20), 0);
    lv_obj_set_style_text_color(cap, TC(TEXT_PRIMARY), 0);
    lv_obj_clear_flag(cap, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(cap, LV_ALIGN_TOP_MID, 0, 154);   /* under the centre picture (142 px) */
    kit_keep(cap);
    if(k >= 0) g_car_cap[k] = cap;
}
static void car_files_cb(lv_event_t *e){ (void)e; folderbrowser_open(); }
static void car_screen_cb(lv_event_t *e){ screen_show((int)(intptr_t)lv_event_get_user_data(e)); }
static void car_playlists_cb(lv_event_t *e){ (void)e; library_open_playlists(); screen_show(SCR_LIBRARY); }
static lv_obj_t *car_new(lv_event_cb_t cb, void *ud, const char *action){
    lv_obj_t *b = lv_button_create(g_car);
    lv_obj_remove_style_all(b);
    ui_on(b, cb, LV_EVENT_CLICKED, ud, action, UI_REACHABLE);
    return b;
}
/* Home's Now Playing capsule, restyled as the mini player at the bottom (the page dots are under the battery): a round cover, the title over the artist and
 * one white round play/pause key; the whole pill opens Now Playing, the key plays or pauses (home.c wires both). It is
 * hidden until a track is loaded (stock_home_progress). */
#define MINI_X 68
#define MINI_Y 266
#define MINI_W 224
#define MINI_H 40
#define MINI_COVER 28
static void mini_dress(const home_parts_t *p){
    lv_obj_t *np = p->np;
    if(!np) return;
    lv_obj_set_pos(np, MINI_X, MINI_Y);
    lv_obj_set_size(np, MINI_W, MINI_H);
    lv_obj_set_style_radius(np, MINI_H / 2, 0);
    lv_obj_set_style_bg_opa(np, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(np, 0, 0);
    lv_obj_set_ext_click_area(np, 14);                /* a thumb a little above or beside the pill still lands on it, not on the carousel item behind */
    kit_keep(np);
    if(p->np_thumb){
        lv_obj_set_pos(p->np_thumb, 6, (MINI_H - MINI_COVER) / 2);
        lv_obj_set_size(p->np_thumb, MINI_COVER, MINI_COVER);
        lv_obj_set_style_bg_opa(p->np_thumb, LV_OPA_TRANSP, 0);   /* no accent disc behind the cover: paused fades it into the pill */
        kit_keep(p->np_thumb);
    }
    if(p->np_art){                                    /* the cover is a 42 px picture: drawn smaller, clipped round by the thumb */
        lv_obj_set_style_transform_pivot_x(p->np_art, 21, 0);   /* turn about the picture's own centre */
        lv_obj_set_style_transform_pivot_y(p->np_art, 21, 0);
        lv_obj_set_style_transform_scale(p->np_art, 256 * MINI_COVER / 42, 0);
        kit_keep(p->np_art);
    }
    if(p->np_glyph){ lv_obj_set_style_text_font(p->np_glyph, TF(UI_14), 0); kit_keep(p->np_glyph); }
    if(p->np_title){
        lv_obj_set_x(p->np_title, 6 + MINI_COVER + 8);
        lv_obj_set_style_text_font(p->np_title, TF(UI_14), 0);      /* Stock's device face (15 px) with the CJK chain behind it */
        kit_keep(p->np_title);
    }
    if(p->np_artist){
        lv_obj_set_x(p->np_artist, 6 + MINI_COVER + 8);
        lv_obj_set_style_text_font(p->np_artist, TF(UI_12), 0);     /* 13 px */
        lv_obj_set_style_text_color(p->np_artist, TC(TEXT_SECONDARY), 0);
        kit_keep(p->np_artist);
    }
    if(p->pp){
        lv_obj_set_size(p->pp, MINI_COVER, MINI_COVER);
        lv_obj_set_pos(p->pp, MINI_W - 6 - MINI_COVER, (MINI_H - MINI_COVER) / 2);
        lv_obj_set_style_bg_color(p->pp, TC(TEXT_PRIMARY), 0);
        lv_obj_set_style_bg_opa(p->pp, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(p->pp, TC(TEXT_PRIMARY), LV_STATE_PRESSED);
        lv_obj_set_style_opa(p->pp, LV_OPA_70, LV_STATE_PRESSED);
        kit_keep(p->pp);
    }
    if(p->pp_label){
        lv_obj_set_style_text_font(p->pp_label, TF(UI_14), 0);
        lv_obj_set_style_text_color(p->pp_label, theme_on_color(TC(TEXT_PRIMARY)), 0);
        kit_keep(p->pp_label);
    }
}
static void stock_home(const home_parts_t *p){
    home_set_backdrop_enabled(0);                      /* stock's Home is plain black */
    lv_obj_t *hide[] = { p->clock, p->date, p->weather, p->hint };
    for(unsigned i = 0; i < sizeof hide / sizeof hide[0]; i++) if(hide[i]) lv_obj_add_flag(hide[i], LV_OBJ_FLAG_HIDDEN);

    g_car_n = 0; g_car_dot_on = -1;                    /* a rebuilt Home registers its items again */
    memset(g_car_dot, 0, sizeof g_car_dot);
    g_car = lv_obj_create(p->root);
    lv_obj_remove_style_all(g_car);
    lv_obj_set_size(g_car, 360, CAR_BOX_H);
    lv_obj_set_pos(g_car, 0, 66);                      /* below the page dots */
    lv_obj_set_flex_flow(g_car, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_left(g_car, (360 - CAR_ITEM_W) / 2, 0);
    lv_obj_set_style_pad_right(g_car, (360 - CAR_ITEM_W) / 2, 0);
    lv_obj_set_style_pad_column(g_car, 0, 0);
    lv_obj_set_scroll_dir(g_car, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(g_car, LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scrollbar_mode(g_car, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(g_car, LV_OBJ_FLAG_SCROLL_ONE);
    lv_obj_clear_flag(g_car, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_add_event_cb(g_car, car_scroll_cb, LV_EVENT_SCROLL, NULL);
    kit_keep(g_car);

    /* ours: Browse files, Playlists (in Now playing's old slot, in its purple), Streaming, Category, Settings; Now playing is
     * the mini player above the carousel instead */
    car_dress(car_new(car_files_cb, NULL, "home.files"), IMG_FILES, "Browse files", LV_SYMBOL_DIRECTORY);
    lv_obj_t *pl_btn = car_new(car_playlists_cb, NULL, "home.playlists");
    car_dress(pl_btn, IMG_PLAYLISTS, "Playlists", LV_SYMBOL_LIST);
    car_dress(car_new(car_screen_cb, (void *)(intptr_t)SCR_APPS, "home.apps"), IMG_STREAMING, "Streaming", LV_SYMBOL_WIFI);
    car_dress(p->library, IMG_CATEGORY, "Category", LV_SYMBOL_AUDIO);
    car_dress(car_new(car_screen_cb, (void *)(intptr_t)SCR_SETTINGS, "home.settings"), IMG_SETTINGS, "Settings",
              LV_SYMBOL_SETTINGS);

    /* stock's Home has no Search; its play key is the mini player's (the capsule's own key stays) */
    if(p->search) lv_obj_add_flag(p->search, LV_OBJ_FLAG_HIDDEN);

    /* one page dot an item, centred under the caption; car_shape() lights the centred one */
    for(int k = 0; k < g_car_n; k++){
        lv_obj_t *dot = g_car_dot[k] = lv_obj_create(p->root);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 5, 5);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(dot, TC(PAGE_DOT_INACTIVE), 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(dot, 180 - 2 + (k * 2 - (g_car_n - 1)) * 7, 52 - 2);    /* 14 px between centres, under the battery */
        kit_keep(dot);
    }

    mini_dress(p);
    /* open on Playlists, the old Now playing slot */
    lv_obj_update_layout(g_car);
    lv_obj_scroll_to_view(pl_btn, LV_ANIM_OFF);
    car_shape(g_car);
    if(p->np) lv_obj_move_foreground(p->np);           /* the carousel's box reaches down to it: the pill must stay tappable */
    dacscreen_create(p->root);                         /* last child: the USB DAC panel covers Home while the Disc is a sound card */
}
static void stock_home_clock(const char *time){ dacscreen_set_clock(time); }
/* Home's horizontal swipes belong to the carousel while it is on screen; Apps stays one tap away (Streaming) */
int kit_home_owns_swipe(void){ return g_car && lv_obj_is_valid(g_car) && theme_kit()->home == stock_home; }
static void stock_home_progress(lv_obj_t *pill, int progress, int have_track, lv_color_t accent){
    (void)progress; (void)accent;   /* the mini player shows no progress line */
    if(!pill) return;
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_HIDDEN);   /* always up: with nothing loaded home.c fills it as the idle pill */
    (void)have_track;
}

/* ---- Now Playing ----
 * Stock V2.57 with Cover Animation = Rotate (its factory setting): the bare cover fills the screen and turns clockwise
 * once every 24 s while playing (measured on stock in the emulator: 62-64 degrees per 4.24 s, steady), and stands still
 * while paused. A tap on the cover brings the controls up over a dim; another tap, or 5 s untouched, takes them away.
 * Hold the cover, then turn it: clockwise forward, counter-clockwise back (ui.c's jog seek). As on stock's Simple View,
 * the cover turns with the finger and a small pill shows the target and the length ("1:18/4:04 »"). */
#define NP_SPIN_MS_PER_REV 24000
#define NP_CONTROLS_MS     5000
static lv_obj_t *g_np_root, *g_np_cover_img, *g_np_ctrl, *g_np_dim, *g_np_elapsed, *g_np_remain, *g_np_pill, *g_np_pill_lbl,
                *g_np_ring, *g_np_time, *g_np_title, *g_np_artist,
                *g_np_prev, *g_np_next, *g_np_pp, *g_np_keys[4], *g_np_lyr, *g_np_lyr_lbl;
static unsigned g_np_lyr_gen; static int g_np_lyr_on = -1;
static char g_np_lyr_txt[512];   /* what the pill was given: LONG_DOT rewrites the label's own text, so compare to this */   /* the live line's layout: -1 = not placed yet */
static int32_t g_np_turn;            /* the live finger turn added to the spin (tenths of a degree) */
static int32_t g_np_ref; static int g_np_fwd = 1;   /* the pill arrow: last settled turn and its direction */
/* The play key's tap: the spin follows it at once. diskOS learns a pause only when the position stops moving
 * (about 2 s later); until it agrees, or for 3 s at most, the tap's intent drives the spin. */
static uint32_t g_np_pp_tick; static int g_np_pp_want;
static void np_pp_tap(lv_event_t *e){ (void)e; g_np_pp_tick = lv_tick_get(); if(!g_np_pp_tick) g_np_pp_tick = 1; g_np_pp_want = !ui_is_playing(); }
static lv_timer_t *g_np_timer;
static uint32_t g_np_tick, g_np_spin_ms;
static int32_t g_np_drawn = -1;      /* the angle last turned into the picture, -1 = none yet */
static int g_np_shown, g_np_scrub, g_np_was_here;

static void stock_np_progress(int value){ (void)value; }   /* no progress line on stock's first page */

static void np_show(lv_obj_t *o, int on){
    if(!o) return;
    if(on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
/* what is on screen follows two inputs: controls wanted, and a turn in progress (which shows the time instead) */
/* the time line under the keys: elapsed (ui.c keeps it current) and the length of the ring's window */
static void np_time_refresh(void){
    if(!g_np_time || !g_np_elapsed) return;
    char t[40];
    np_time_text(t, sizeof t, lv_label_get_text(g_np_elapsed), ui_np_span_ms());
    if(strcmp(lv_label_get_text(g_np_time), t)) lv_label_set_text(g_np_time, t);
}
/* Two fixed layouts, chosen once per track (never per lyric line, so nothing moves while watching): with timed
 * lyrics a slot for the live line opens under the artist (S2) and the keys step down a little; without, today's. */
static void np_place(int lyr){
    if(!g_np_title || lyr == g_np_lyr_on) return;
    g_np_lyr_on = lyr;
    lv_obj_align(g_np_title, LV_ALIGN_TOP_MID, 0, lyr ? 52 : 58);
    lv_obj_align(g_np_artist, LV_ALIGN_TOP_MID, 0, lyr ? 90 : 98);
    lv_obj_align(g_np_prev, LV_ALIGN_TOP_MID, -112, lyr ? 166 : 158);
    lv_obj_align(g_np_next, LV_ALIGN_TOP_MID, 112, lyr ? 166 : 158);
    lv_obj_align(g_np_pp, LV_ALIGN_TOP_MID, 0, lyr ? 148 : 140);
    static const int kx[4] = { -72, 0, 0, 72 };
    for(int i = 0; i < 4; i++) if(g_np_keys[i]) lv_obj_align(g_np_keys[i], LV_ALIGN_TOP_MID, kx[i], lyr ? 250 : 246);
    lv_obj_align(g_np_time, LV_ALIGN_TOP_MID, 0, lyr ? 308 : 306);
    np_show(g_np_lyr, 0);   /* shown again by the next live text */
    if(g_np_lyr_lbl) lv_label_set_text(g_np_lyr_lbl, "");
    g_np_lyr_txt[0] = 0;
}
/* the live line's text, set only when it changes; an empty line (before the first, a pause) hides the pill only */
static void np_lyr_refresh(void){
    if(!g_np_lyr || g_np_lyr_on != 1) return;
    const char *l = lyrics_live_line();
    char t[512];
    if(l[0]) snprintf(t, sizeof t, "\xE2\x99\xAA %s", l); else t[0] = 0;   /* ♪ */
    if(strcmp(g_np_lyr_txt, t)){
        snprintf(g_np_lyr_txt, sizeof g_np_lyr_txt, "%s", t);
        /* a fixed width (the text's, at most 196): LONG_DOT needs one, and the pill hugs a short line */
        lv_point_t sz;
        lv_text_get_size(&sz, t, lv_obj_get_style_text_font(g_np_lyr_lbl, 0), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        lv_obj_set_width(g_np_lyr_lbl, sz.x < 196 ? sz.x + 1 : 196);
        lv_label_set_text(g_np_lyr_lbl, t);
    }
    if(lv_obj_has_flag(g_np_lyr, LV_OBJ_FLAG_HIDDEN) == (t[0] != 0)) np_show(g_np_lyr, t[0] != 0);   /* only on change */
}
static void np_lyr_tap(lv_event_t *e){ (void)e; lyrics_open(); }
static void np_layout(void){
    int on = g_np_shown && !g_np_scrub;
    /* the progress ring shows with the controls; it is faded, never hidden, as ui.c's seek reads its place. The fade
     * is a state style: ui.c writes the arcs' default-state opa (40% while a book's chapters load, then full), which
     * must neither show the ring on the bare cover nor draw it through a layer on every spin frame. */
    if(g_np_ring && lv_obj_get_style_opa(g_np_ring, 0) != (on ? LV_OPA_COVER : LV_OPA_TRANSP))
        lv_obj_set_style_opa(g_np_ring, on ? LV_OPA_COVER : LV_OPA_TRANSP, LV_STATE_USER_3);
    if(on) np_time_refresh();
    np_show(g_np_ctrl, g_np_shown && !g_np_scrub);
    np_show(g_np_dim, g_np_shown && !g_np_scrub);   /* turning shows the bare cover, as stock */
    np_show(g_np_pill, g_np_scrub);
    np_show(g_np_elapsed, 0);
    np_show(g_np_remain, 0);
}
static void np_cover_tap(lv_event_t *e){
    (void)e;
    if(ui_np_scrubbing()) return;
    g_np_shown = !g_np_shown;
    np_layout();
}
static void np_tick(lv_timer_t *t){
    if(!g_np_root || !lv_obj_is_valid(g_np_root)){ lv_timer_delete(t); g_np_timer = NULL; return; }
    uint32_t now = lv_tick_get(), dt = now - g_np_tick;
    g_np_tick = now;
    int here = screen_current() == SCR_NOWPLAYING;
    if(here && !g_np_was_here){ g_np_shown = 0; np_layout(); }   /* every visit starts on the bare cover */
    g_np_was_here = here;
    if(!here || !ui_screen_backlight_on() || ui_receiver_active()) return;   /* receiving: the receiver view turns the cover */
    unsigned lg = lyrics_live_gen();
    if(lg != g_np_lyr_gen){ g_np_lyr_gen = lg; np_place(lyrics_live_timed()); }
    if(g_np_shown) np_lyr_refresh();
    if(screen_sliding()) return;   /* no new cover angle while a page slides: each one is a full-screen resample */

    int scrub = ui_np_scrubbing();
    if(scrub != g_np_scrub){ g_np_scrub = scrub; np_layout(); }
    int32_t turned = 0; long target = 0, span = 0;
    if(ui_np_jog(&turned, &target, &span)){
        g_np_turn = turned;                                               /* the cover follows the finger */
        char a[12], b[12], t[40];
        snprintf(a, sizeof a, "%ld:%02ld", target / 60000, target / 1000 % 60);
        snprintf(b, sizeof b, "%ld:%02ld", span / 60000, span / 1000 % 60);
        /* the arrow shows the way the finger goes now (3 degrees settle it), not the sum since the press */
        if(turned - g_np_ref > 30){ g_np_fwd = 1; g_np_ref = turned; } else if(g_np_ref - turned > 30){ g_np_fwd = 0; g_np_ref = turned; }
        snprintf(t, sizeof t, "%s/%s %s", a, b, g_np_fwd ? "\xC2\xBB" : "\xC2\xAB");   /* » forward, « back */
        if(strcmp(lv_label_get_text(g_np_pill_lbl), t)) lv_label_set_text(g_np_pill_lbl, t);
    } else {
        g_np_ref = 0; g_np_fwd = 1;
    }
    if(!ui_np_jog(NULL, NULL, NULL) && g_np_turn){                       /* let go: the spin carries on from there */
        int64_t ms = (int64_t)g_np_turn * NP_SPIN_MS_PER_REV / 3600;
        g_np_spin_ms = (uint32_t)(((int64_t)g_np_spin_ms + ms) % NP_SPIN_MS_PER_REV + NP_SPIN_MS_PER_REV) % NP_SPIN_MS_PER_REV;
        g_np_turn = 0;
    }
    if(g_np_shown && !scrub && lv_display_get_inactive_time(NULL) > NP_CONTROLS_MS){ g_np_shown = 0; np_layout(); }
    if(g_np_shown && !scrub) np_time_refresh();

    int playing = ui_is_playing();
    if(g_np_pp_tick){
        if(playing == g_np_pp_want || now - g_np_pp_tick > 3000) g_np_pp_tick = 0;
        else playing = g_np_pp_want;
    }
    if(playing && !g_np_turn && !scrub && dt < 1000) g_np_spin_ms = (g_np_spin_ms + dt) % NP_SPIN_MS_PER_REV;
    int32_t angle = (int32_t)((((int64_t)g_np_spin_ms * 3600 / NP_SPIN_MS_PER_REV + g_np_turn) % 3600 + 3600) % 3600);
    const void *src = lv_image_get_src(g_np_cover_img);
    const lv_image_dsc_t *sharp = sharp_cover_get();
    if(!sharp) { g_np_drawn = -1; return; }                            /* no full-size cover: ui.c's picture stays */
    int ours = g_np_drawn >= 0 && src && src != (const void *)sharp;   /* the turned copy is what is shown */
    if(ours && angle == g_np_drawn) return;                             /* paused, or under one step: nothing to do */
    const lv_image_dsc_t *d = sharp_cover_turned(angle);
    if(!d) return;
    g_np_drawn = angle;
    if(src != (const void *)d){
        lv_image_set_src(g_np_cover_img, d);
        lv_image_set_scale(g_np_cover_img, 256);
        lv_image_set_rotation(g_np_cover_img, 0);
        lv_obj_center(g_np_cover_img);
    } else lv_obj_invalidate(g_np_cover_img);
}
static void round_key(lv_obj_t *k, int d){
    lv_obj_set_size(k, d, d);
    lv_obj_set_style_radius(k, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(k, TC(ON_ACCENT), 0);
    lv_obj_set_style_bg_opa(k, LV_OPA_20, 0);
    lv_obj_set_style_bg_opa(k, LV_OPA_40, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(k, 0, 0);
    lv_obj_set_style_shadow_width(k, 0, 0);
    lv_obj_set_ext_click_area(k, 4);
}
static void stock_np(const np_parts_t *p){
    ui_np_backdrop_enabled(0);
    ui_np_seek_jog(1);
    g_np_root = p->root; g_np_cover_img = p->cover_img;
    g_np_elapsed = p->elapsed; g_np_remain = p->remain; g_np_ring = p->ring;
    g_np_title = p->title; g_np_artist = p->artist;
    g_np_prev = p->prev; g_np_next = p->next; g_np_pp = p->pp;
    g_np_keys[0] = p->mode; g_np_keys[1] = p->fav; g_np_keys[2] = p->sleep; g_np_keys[3] = p->beam;
    g_np_lyr_on = -1;
    lv_obj_set_style_bg_color(p->root, TC(CANVAS), 0);
    lv_obj_set_style_bg_opa(p->root, LV_OPA_COVER, 0);

    /* the sharp cover, edge to edge (ui.c keeps the 360 px picture for this theme) */
    lv_obj_set_size(p->cover, 360, 360);
    lv_obj_set_pos(p->cover, 0, 0);
    lv_obj_set_style_radius(p->cover, 0, 0);
    lv_obj_set_ext_click_area(p->cover, 0);
    lv_obj_clear_flag(p->cover, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_center(p->cover_img);
    lv_obj_move_to_index(p->cover, 0);
    lv_obj_add_event_cb(p->cover, np_cover_tap, LV_EVENT_SHORT_CLICKED, NULL);   /* a hold (to turn) is no tap */
    g_np_dim = lv_obj_create(p->cover);   /* inside the cover, over the art only: every control stays above it */
    lv_obj_remove_style_all(g_np_dim);
    lv_obj_set_size(g_np_dim, 360, 360);
    lv_obj_set_style_bg_color(g_np_dim, TC(SCRIM), 0);
    lv_obj_set_style_bg_opa(g_np_dim, LV_OPA_60, 0);
    /* darker towards the round edge: a wide circular border over the dim (radial gradients are off in lv_conf) */
    lv_obj_set_style_radius(g_np_dim, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(g_np_dim, TC(SCRIM), 0);
    lv_obj_set_style_border_width(g_np_dim, 44, 0);
    lv_obj_set_style_border_opa(g_np_dim, LV_OPA_50, 0);
    lv_obj_clear_flag(g_np_dim, LV_OBJ_FLAG_CLICKABLE);   /* a tap goes through to the cover */
    kit_keep(g_np_dim);

    /* the ring is display only (seeking is the jog): a thin white horseshoe shown with the controls. Its colours are
     * state styles, which outrank the album accent ui.c paints on every track. */
    lv_obj_set_style_arc_width(p->ring, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_width(p->ring, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(p->ring, TC(ON_ACCENT), LV_PART_MAIN | LV_STATE_USER_3);
    lv_obj_set_style_arc_opa(p->ring, LV_OPA_20, LV_PART_MAIN | LV_STATE_USER_3);
    lv_obj_set_style_arc_color(p->ring, TC(ON_ACCENT), LV_PART_INDICATOR | LV_STATE_USER_3);
    lv_obj_set_style_arc_opa(p->ring, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_USER_3);
    lv_obj_set_style_bg_opa(p->ring, LV_OPA_TRANSP, LV_PART_KNOB | LV_STATE_USER_3);
    lv_obj_add_state(p->ring, LV_STATE_USER_3);
    lv_obj_set_style_opa(p->ring, LV_OPA_TRANSP, LV_STATE_USER_3);

    /* every control lives in one layer the tap shows and hides */
    g_np_ctrl = lv_obj_create(p->root);
    lv_obj_remove_style_all(g_np_ctrl);
    lv_obj_set_size(g_np_ctrl, 360, 360);
    lv_obj_set_pos(g_np_ctrl, 0, 0);
    lv_obj_clear_flag(g_np_ctrl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_np_ctrl, LV_OBJ_FLAG_SCROLLABLE);
    kit_keep(g_np_ctrl);
    lv_obj_t *layer[] = { p->title, p->artist, p->prev, p->pp, p->next, p->mode, p->fav, p->sleep, p->beam,
                          p->dots[0], p->dots[1] };
    for(unsigned i = 0; i < sizeof layer / sizeof layer[0]; i++) if(layer[i]) lv_obj_set_parent(layer[i], g_np_ctrl);

    /* scrolling title and the artist, centred near the top, inside the progress ring (its inner edge is 161 px from
     * the centre: 210 px fits at the title's first glyph row, y~64). The face has one weight, so the title stands
     * out by size. */
    lv_obj_set_width(p->title, 210);
    lv_label_set_long_mode(p->title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(p->title, TF(UI_28), 0);
    lv_obj_set_style_text_color(p->title, TC(ON_ACCENT), 0);
    lv_obj_set_style_text_align(p->title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(p->title, LV_ALIGN_TOP_MID, 0, 58);
    lv_obj_set_width(p->artist, 200);
    lv_obj_set_style_text_font(p->artist, TF(UI_16), 0);
    lv_obj_set_style_text_color(p->artist, TC(TEXT_SECONDARY), 0);
    lv_obj_set_style_text_align(p->artist, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(p->artist, LV_ALIGN_TOP_MID, 0, 98);
    lv_obj_add_flag(p->album, LV_OBJ_FLAG_HIDDEN);
    if(p->pos) lv_obj_add_flag(p->pos, LV_OBJ_FLAG_HIDDEN);

    /* |<  (II)  >|: large white glyphs either side of a white disc */
    lv_obj_t *side[2] = { p->prev, p->next };
    for(int i = 0; i < 2; i++){
        lv_obj_set_style_text_font(side[i], TF(UI_36), 0);
        lv_obj_set_style_text_color(side[i], TC(ON_ACCENT), 0);
        lv_obj_set_style_bg_opa(side[i], LV_OPA_TRANSP, 0);
        lv_obj_align(side[i], LV_ALIGN_TOP_MID, i ? 112 : -112, 158);
        lv_obj_set_ext_click_area(side[i], 16);
    }
    lv_obj_set_size(p->pp, 80, 80);
    lv_obj_add_event_cb(p->pp, np_pp_tap, LV_EVENT_CLICKED, NULL);   /* the spin answers the tap at once */
    lv_obj_set_style_radius(p->pp, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(p->pp, TC(ON_ACCENT), 0);
    lv_obj_set_style_bg_opa(p->pp, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(p->pp, TF(UI_36), 0);
    /* dark glyph on the white disc: diskOS recolours the play key with the album accent on every track, so both are
     * held by state styles, which outrank the default-state colours whatever order they are set in */
    lv_obj_set_style_bg_color(p->pp, TC(ON_ACCENT), LV_STATE_USER_3);
    lv_obj_set_style_text_color(p->pp, TC(CANVAS), LV_STATE_USER_3);
    lv_obj_add_state(p->pp, LV_STATE_USER_3);
    lv_obj_set_style_text_align(p->pp, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(p->pp, 20, 0);
    lv_obj_align(p->pp, LV_ALIGN_TOP_MID, 0, 140);

    /* stock's jog pill: the target and the length, a little below the centre (the times stay hidden) */
    g_np_pill = lv_obj_create(p->root);
    lv_obj_remove_style_all(g_np_pill);
    lv_obj_set_size(g_np_pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(g_np_pill, TC(SCRIM), 0);
    lv_obj_set_style_bg_opa(g_np_pill, LV_OPA_60, 0);
    lv_obj_set_style_radius(g_np_pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(g_np_pill, 16, 0);
    lv_obj_set_style_pad_ver(g_np_pill, 6, 0);
    lv_obj_clear_flag(g_np_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(g_np_pill, LV_ALIGN_CENTER, 0, 52);
    kit_keep(g_np_pill);
    g_np_pill_lbl = lv_label_create(g_np_pill);
    lv_label_set_text(g_np_pill_lbl, "");
    lv_obj_set_style_text_font(g_np_pill_lbl, TF(UI_20), 0);
    lv_obj_set_style_text_color(g_np_pill_lbl, TC(ON_ACCENT), 0);
    kit_keep(g_np_pill_lbl);
    lv_obj_add_flag(p->sep, LV_OBJ_FLAG_HIDDEN);

    /* the row of round keys: play order, heart (the moon takes its slot for books), Up Next (the Beam key, re-aimed) */
    round_key(p->mode, 52); lv_obj_align(p->mode, LV_ALIGN_TOP_MID, -72, 246);
    round_key(p->fav, 52); lv_obj_align(p->fav, LV_ALIGN_TOP_MID, 0, 246);
    round_key(p->sleep, 52); lv_obj_align(p->sleep, LV_ALIGN_TOP_MID, 0, 246);
    round_key(p->beam, 52); lv_obj_align(p->beam, LV_ALIGN_TOP_MID, 72, 246);
    /* the play-order key is white in every mode (its shape tells the mode), held like the play key's glyph */
    if(p->mode_icon){
        lv_obj_set_style_text_color(p->mode_icon, TC(ON_ACCENT), LV_STATE_USER_3);
        lv_obj_add_state(p->mode_icon, LV_STATE_USER_3);
    }
    /* Repeat One / Single's "1": a small white badge with a dark figure at the key's top right, readable now
     * that the icon under it is white too */
    if(p->mode_one){
        lv_obj_set_size(p->mode_one, 16, 16);
        lv_obj_set_style_radius(p->mode_one, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(p->mode_one, TC(ON_ACCENT), 0);
        lv_obj_set_style_bg_opa(p->mode_one, LV_OPA_COVER, 0);
        lv_obj_set_style_text_font(p->mode_one, TF(UI_12), 0);
        lv_obj_set_style_text_color(p->mode_one, TC(CANVAS), 0);
        lv_obj_set_style_text_align(p->mode_one, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(p->mode_one, 0, 0);
        lv_obj_align(p->mode_one, LV_ALIGN_TOP_RIGHT, -2, 2);
    }
    lv_obj_t *icons[] = { p->mode_icon, p->fav_icon, p->sleep_icon };
    for(unsigned i = 0; i < sizeof icons / sizeof icons[0]; i++) if(icons[i]) lv_obj_center(icons[i]);
    lv_obj_t *beam_glyph = lv_obj_get_child(p->beam, 0);
    if(beam_glyph){
        lv_obj_set_style_text_font(beam_glyph, TF(UI_24), 0);
        lv_label_set_text(beam_glyph, LV_SYMBOL_LIST);
        lv_obj_set_style_text_color(beam_glyph, TC(ON_ACCENT), 0);
        lv_obj_center(beam_glyph);
    }

    /* the time, in the ring's gap under the keys */
    g_np_time = lv_label_create(g_np_ctrl);
    lv_label_set_text(g_np_time, "");
    lv_obj_set_style_text_font(g_np_time, TF(UI_14), 0);
    lv_obj_set_style_text_color(g_np_time, TC(TEXT_SECONDARY), 0);
    lv_obj_align(g_np_time, LV_ALIGN_TOP_MID, 0, 306);
    kit_keep(g_np_time);

    /* the live lyric line (S2): a faint pill under the artist, shown with the controls when the track has timed
     * lyrics; a tap opens the lyrics page */
    g_np_lyr = lv_obj_create(g_np_ctrl);
    lv_obj_remove_style_all(g_np_lyr);
    lv_obj_set_size(g_np_lyr, LV_SIZE_CONTENT, 26);
    lv_obj_set_style_radius(g_np_lyr, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g_np_lyr, TC(ON_ACCENT), 0);
    lv_obj_set_style_bg_opa(g_np_lyr, LV_OPA_10, 0);
    lv_obj_set_style_bg_opa(g_np_lyr, LV_OPA_30, LV_STATE_PRESSED);
    lv_obj_set_style_pad_hor(g_np_lyr, 12, 0);
    lv_obj_add_flag(g_np_lyr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_np_lyr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_ext_click_area(g_np_lyr, 6);
    lv_obj_add_event_cb(g_np_lyr, np_lyr_tap, LV_EVENT_CLICKED, NULL);
    lv_obj_align(g_np_lyr, LV_ALIGN_TOP_MID, 0, 116);
    lv_obj_add_flag(g_np_lyr, LV_OBJ_FLAG_HIDDEN);
    kit_keep(g_np_lyr);
    g_np_lyr_lbl = lv_label_create(g_np_lyr);
    lv_obj_set_width(g_np_lyr_lbl, 1);   /* set per text in np_lyr_refresh: the pill stays within 220 */
    lv_label_set_long_mode(g_np_lyr_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_np_lyr_lbl, TF(USER_14), 0);   /* CJK lines render via the user font's fallback */
    lv_obj_set_style_text_color(g_np_lyr_lbl, TC(TEXT_PRIMARY), 0);
    lv_label_set_text(g_np_lyr_lbl, "");
    lv_obj_center(g_np_lyr_lbl);
    kit_keep(g_np_lyr_lbl);
    g_np_lyr_gen = lyrics_live_gen();
    np_place(lyrics_live_timed());

    /* small page dots at the bottom edge, as on stock */
    for(int i = 0; i < 2; i++) if(p->dots[i]){
        lv_obj_set_size(p->dots[i], 6, 6);
        lv_obj_align(p->dots[i], LV_ALIGN_BOTTOM_MID, i ? 6 : -6, -12);
    }

    g_np_shown = 0; g_np_scrub = 0; g_np_was_here = 0; g_np_drawn = -1; g_np_turn = 0;
    np_layout();
    g_np_tick = lv_tick_get();
    if(!g_np_timer) g_np_timer = lv_timer_create(np_tick, 33, NULL);   /* ~30 fps, as diskOS's Vinyl spin */
}
static void stock_cover_state(lv_obj_t *cover, lv_obj_t *note, int show, int loading){
    if(!cover || !note) return;
    lv_obj_set_style_bg_color(cover, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(cover, 0, 0);
    lv_label_set_text(note, loading ? LV_SYMBOL_REFRESH : LV_SYMBOL_AUDIO);
    lv_obj_set_style_text_font(note, TF(UI_40), 0);
    lv_obj_set_style_text_color(note, TC(TEXT_MUTED), 0);
    if(show) lv_obj_align(note, LV_ALIGN_CENTER, 0, -100);   /* above the controls, where the art's centre would be */
}

/* ---- Volume (V1): the whole screen dims; the level is a thick white horseshoe at the edge (the progress ring's
 * shape), the number large in the middle with "of <Max Volume>" under it. ui.c keeps the drag, the cap and the
 * auto-hide; vol_full makes a press off the ring only close the dial. */
#define VOL_RING_D   340
#define VOL_RING_W   8
static void stock_volume(const vol_parts_t *p){
    lv_obj_set_size(p->panel, 360, 360);
    lv_obj_center(p->panel);
    lv_obj_set_style_bg_color(p->panel, TC(SCRIM), 0);
    lv_obj_set_style_bg_opa(p->panel, LV_OPA_60, 0);
    lv_obj_set_style_radius(p->panel, LV_RADIUS_CIRCLE, 0);   /* darker towards the edge, as on Now Playing */
    lv_obj_set_style_border_color(p->panel, TC(SCRIM), 0);
    lv_obj_set_style_border_width(p->panel, 44, 0);
    lv_obj_set_style_border_opa(p->panel, LV_OPA_50, 0);

    lv_obj_set_size(p->arc, VOL_RING_D, VOL_RING_D);
    lv_obj_center(p->arc);
    lv_arc_set_rotation(p->arc, 127);                 /* ui.c's ARC_ROT / ARC_SWEEP: open at the bottom */
    lv_arc_set_bg_angles(p->arc, 0, 286);
    lv_obj_set_style_arc_width(p->arc, VOL_RING_W, LV_PART_MAIN);
    lv_obj_set_style_arc_width(p->arc, VOL_RING_W, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(p->arc, TC(ON_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(p->arc, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_arc_color(p->arc, TC(ON_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(p->arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(p->arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(p->arc, TC(ON_ACCENT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(p->arc, 3, LV_PART_KNOB);   /* knob = ring width + 2*3 = 14 px */
    lv_obj_set_ext_click_area(p->arc, 22);              /* the press band: about 30 px in from the edge */
    lv_obj_add_flag(p->arc, LV_OBJ_FLAG_ADV_HITTEST);   /* only the band and the drawn sweep are the arc's: without it the
                                                         * arc owns its whole square and a tap inside never reaches the panel */

    lv_obj_align(p->speaker, LV_ALIGN_CENTER, 0, -46);
    lv_obj_set_style_text_font(p->speaker, TF(UI_16), 0);
    lv_obj_set_style_text_color(p->speaker, TC(TEXT_SECONDARY), 0);
    lv_obj_align(p->num, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_font(p->num, TF(UI_40), 0);
    lv_obj_set_style_text_color(p->num, TC(TEXT_PRIMARY), 0);
    lv_obj_align(p->of, LV_ALIGN_CENTER, 0, 36);
    lv_obj_set_style_text_font(p->of, TF(UI_16), 0);
    lv_obj_set_style_text_color(p->of, TC(TEXT_SECONDARY), 0);
    lv_obj_align(p->target, LV_ALIGN_CENTER, 0, 70);
}
static void stock_vol_value(const vol_parts_t *p, int vol, int cap, int remote, int receiver){
    char b[16];
    if(remote){
        if(receiver < 0) snprintf(b, sizeof b, "--"); else snprintf(b, sizeof b, "%d%%", receiver);
        lv_obj_add_flag(p->of, LV_OBJ_FLAG_HIDDEN);
    } else {
        snprintf(b, sizeof b, "%d", vol);
        char of[24]; snprintf(of, sizeof of, "%s %d", tr("of"), cap);
        lv_label_set_text(p->of, of);
        lv_obj_remove_flag(p->of, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(p->num, b);
}

/* ---- Lyrics page (L1): the cover blurred and darkened behind, "title · artist" small at the top, the sung line large
 * and white in the middle with the others fading by distance, and the progress ring at the edge. The blur is made
 * once per cover on a short-lived thread (cover_backdrop) from a copy of ui.c's 148 px cover. */
#define LY_COVER 148
static lv_obj_t *g_ly_root, *g_ly_bg, *g_ly_top, *g_ly_ring;
static lv_image_dsc_t g_ly_dsc;
static uint8_t *g_ly_px;                 /* the pixels g_ly_dsc shows (UI thread) */
static unsigned g_ly_px_gen;             /* the cover generation g_ly_px was made from */
static int g_ly_asked;                   /* 1 + the cover generation last sent to a worker (0 = none) */
static int g_ly_busy;                    /* a blur worker is running (UI thread) */
static pthread_mutex_t g_ly_mu = PTHREAD_MUTEX_INITIALIZER;
static genbox_t g_ly_box;                /* the newest finished blur (guarded by g_ly_mu) */
static char g_ly_top_txt[400];           /* what the top line was given (LONG_DOT rewrites the label's own text) */
typedef struct { uint8_t *copy; unsigned gen; } ly_job_t;

static void *ly_blur_thread(void *arg){
    ly_job_t *j = arg;
    uint8_t *px = cover_backdrop(j->copy, LY_COVER, LY_COVER, LY_COVER * 4, 360);
    free(j->copy);
    pthread_mutex_lock(&g_ly_mu);
    void *drop = genbox_put(&g_ly_box, j->gen, px);
    pthread_mutex_unlock(&g_ly_mu);
    free(drop);
    free(j);
    return NULL;
}
static void ly_show_px(uint8_t *px){
    if(g_ly_px){ lv_image_cache_drop(&g_ly_dsc); free(g_ly_px); }
    g_ly_px = px;
    if(!px){ lv_obj_add_flag(g_ly_bg, LV_OBJ_FLAG_HIDDEN); return; }   /* no cover: the plain dark page */
    memset(&g_ly_dsc, 0, sizeof g_ly_dsc);
    g_ly_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    g_ly_dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    g_ly_dsc.header.w = 360; g_ly_dsc.header.h = 360; g_ly_dsc.header.stride = 360 * 4;
    g_ly_dsc.data = px; g_ly_dsc.data_size = 360 * 360 * 4;
    lv_image_set_src(g_ly_bg, &g_ly_dsc);
    lv_obj_remove_flag(g_ly_bg, LV_OBJ_FLAG_HIDDEN);
}
static void stock_lyrics_tick(void){
    if(!g_ly_root || !lv_obj_is_valid(g_ly_root)) return;
    /* the backdrop: one blur per cover. The picture shown is always this cover's or none: on a cover change the old
     * one goes at once (plain dark) until the new blur lands; a result for an older cover is dropped. */
    unsigned gen = ui_cover_gen(), done_gen = 0; int got = 0;
    pthread_mutex_lock(&g_ly_mu);
    uint8_t *done = genbox_take_ex(&g_ly_box, &done_gen, &got);
    pthread_mutex_unlock(&g_ly_mu);
    if(got){
        g_ly_busy = 0;
        if(done && done_gen == gen){ ly_show_px(done); g_ly_px_gen = gen; } else free(done);
    }
    if(g_ly_px && g_ly_px_gen != gen) ly_show_px(NULL);
    if(!g_ly_busy && !g_ly_px && g_ly_asked != (int)gen + 1){
        g_ly_asked = (int)gen + 1;   /* one try per cover (+1: 0 = never asked) */
        uint8_t *copy = malloc(LY_COVER * LY_COVER * 4);
        ly_job_t *j = copy ? malloc(sizeof *j) : NULL;
        if(j && ui_cover_copy(copy) == 0){
            j->copy = copy; j->gen = gen;
            pthread_t th;
            if(pthread_create(&th, NULL, ly_blur_thread, j) == 0){ pthread_detach(th); g_ly_busy = 1; }
            else { free(copy); free(j); }
        } else { free(copy); free(j); }   /* no cover: the page stays plain dark */
    }
    /* "title · artist", as Now Playing shows them */
    if(g_np_title && g_np_artist && lv_obj_is_valid(g_np_title)){
        const char *t = lv_label_get_text(g_np_title), *a = lv_label_get_text(g_np_artist);
        char line[400];
        if(a && a[0]) snprintf(line, sizeof line, "%s \xC2\xB7 %s", t, a); else snprintf(line, sizeof line, "%s", t);
        if(strcmp(g_ly_top_txt, line)){ snprintf(g_ly_top_txt, sizeof g_ly_top_txt, "%s", line); lv_label_set_text(g_ly_top, line); }
    }
    int v = ui_np_progress();
    if(lv_arc_get_value(g_ly_ring) != v) lv_arc_set_value(g_ly_ring, v);
}
static void stock_lyrics(const lyrics_parts_t *p){
    g_ly_root = p->root;
    if(g_ly_px){ lv_image_cache_drop(&g_ly_dsc); free(g_ly_px); g_ly_px = NULL; }   /* a rebuilt page: the old image went */
    g_ly_asked = 0; g_ly_top_txt[0] = 0;
    g_ly_bg = lv_image_create(p->root);
    lv_obj_set_size(g_ly_bg, 360, 360);
    lv_obj_set_pos(g_ly_bg, 0, 0);
    lv_obj_add_flag(g_ly_bg, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(g_ly_bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_move_to_index(g_ly_bg, 0);
    kit_keep(g_ly_bg);

    g_ly_ring = lv_arc_create(p->root);
    lv_obj_set_size(g_ly_ring, 332, 332);
    lv_obj_center(g_ly_ring);
    lv_arc_set_rotation(g_ly_ring, 127);
    lv_arc_set_bg_angles(g_ly_ring, 0, 286);
    lv_arc_set_range(g_ly_ring, 0, 1000);
    lv_obj_set_style_arc_width(g_ly_ring, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g_ly_ring, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g_ly_ring, TC(ON_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(g_ly_ring, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_arc_color(g_ly_ring, TC(ON_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_ly_ring, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(g_ly_ring, 0, LV_PART_KNOB);
    lv_obj_remove_flag(g_ly_ring, LV_OBJ_FLAG_CLICKABLE);   /* display only */
    kit_keep(g_ly_ring);

    g_ly_top = lv_label_create(p->root);
    lv_obj_set_width(g_ly_top, 150);   /* inside the ring's inner edge (161 px) at its glyph rows */
    lv_label_set_long_mode(g_ly_top, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(g_ly_top, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(g_ly_top, TF(UI_14), 0);
    lv_obj_set_style_text_color(g_ly_top, TC(TEXT_SECONDARY), 0);
    lv_obj_align(g_ly_top, LV_ALIGN_TOP_MID, 0, 38);
    lv_label_set_text(g_ly_top, "");
    kit_keep(g_ly_top);

    /* 220 wide: a full-width row stays inside the ring (161 px) for |dy| <= 117, i.e. the whole box, y 64..296 */
    lv_obj_set_pos(p->scroll, 70, 64);
    lv_obj_set_size(p->scroll, 220, 232);
    lv_obj_set_width(p->lines, 220);
    lv_obj_set_width(p->text, 220);
    lv_obj_set_style_text_color(p->text, TC(TEXT_SECONDARY), 0);
}
static void stock_lyrics_line(lv_obj_t *line, int dist){
    lv_obj_set_style_text_font(line, dist == 0 ? TF(USER_20) : TF(USER_16), 0);
    lv_obj_set_style_text_color(line, dist == 0 ? TC(TEXT_PRIMARY) : dist == 1 ? TC(TEXT_SECONDARY) : TC(TEXT_MUTED), 0);
    lv_obj_set_style_text_opa(line, dist >= 3 ? LV_OPA_40 : LV_OPA_COVER, 0);
}

/* ---- AirPlay receiving, drawn like Now Playing: the cover edge to edge and turning, the title and artist inside the ring,
 * round keys below. Previous, play/pause and next are all a receiver has (no play order, queue, favourite, sleep or Beam,
 * no seek, no lyrics). The Default view's own parts are moved into one holder that shows for every other state. ---- */
#define RX_CONTROLS_MS 5000
static lv_obj_t *g_rx_orig, *g_rx_np, *g_rx_art, *g_rx_note, *g_rx_scrim, *g_rx_ctrl, *g_rx_ring, *g_rx_title, *g_rx_artist,
                *g_rx_time, *g_rx_pp_lbl;
static const void *g_rx_src148;      /* ui.c's decoded cover while it is the picture shown (the placeholder until the sharp copy lands) */
static int g_rx_lay = -1, g_rx_open, g_rx_mode = -1;
static uint32_t g_rx_tick, g_rx_spin_ms;
static int32_t g_rx_drawn = -1;      /* the angle last turned into the picture, -1 = none (the placeholder is shown) */
static lv_timer_t *g_rx_timer;

static void rx_show(lv_obj_t *o, int on){
    if(!o || lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == !on) return;   /* only on change: this runs every tick */
    if(on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static void rx_layout(void){
    int np = g_rx_lay == 1;
    rx_show(g_rx_np, np);
    rx_show(g_rx_orig, !np);
    rx_show(g_rx_ctrl, np && g_rx_open);
    rx_show(g_rx_scrim, np && g_rx_open);
}
/* the turned copy is about to be freed (ui_np_cover_changed): the picture goes back to the placeholder first */
void stock_rx_cover_released(void){
    if(!g_rx_art || !lv_obj_is_valid(g_rx_art) || g_rx_drawn < 0) return;
    lv_image_set_src(g_rx_art, g_rx_src148);
    g_rx_drawn = -1;
}
static void rx_art_tap(lv_event_t *e){ (void)e; g_rx_open = !g_rx_open; rx_layout(); }
static void rx_key_cb(lv_event_t *e){
    static const char *const frames[3] = { "0201000C0002", "0201000C0000", "0201000C0001" };   /* previous, play/pause, next */
    (void)ui_receiver_transport(frames[(int)(intptr_t)lv_event_get_user_data(e)]);
}
static void rx_spin_tick(lv_timer_t *t){
    if(!g_rx_art || !lv_obj_is_valid(g_rx_art)){ lv_timer_delete(t); g_rx_timer = NULL; return; }
    uint32_t now = lv_tick_get(), dt = now - g_rx_tick;
    g_rx_tick = now;
    if(g_rx_lay != 1 || screen_current() != SCR_NOWPLAYING || !ui_screen_backlight_on() || screen_sliding()) return;
    if(g_rx_open && lv_display_get_inactive_time(NULL) > RX_CONTROLS_MS){ g_rx_open = 0; rx_layout(); }
    const lv_image_dsc_t *sharp = sharp_cover_get();
    if(!sharp){ if(g_rx_drawn >= 0) stock_rx_cover_released(); return; }   /* no 360 px copy (yet): the placeholder stays */
    if(g_rx_mode == RX_RECEIVING && dt < 1000) g_rx_spin_ms = (g_rx_spin_ms + dt) % NP_SPIN_MS_PER_REV;
    int32_t angle = (int32_t)((int64_t)g_rx_spin_ms * 3600 / NP_SPIN_MS_PER_REV);
    if(g_rx_drawn >= 0 && angle == g_rx_drawn) return;                   /* paused, or under one step */
    const lv_image_dsc_t *d = sharp_cover_turned(angle);
    if(!d) return;
    g_rx_drawn = angle;
    if(lv_image_get_src(g_rx_art) != (const void *)d) lv_image_set_src(g_rx_art, d);
    else lv_obj_invalidate(g_rx_art);
}
static lv_obj_t *rx_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int w, int y){
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(l, w);
    lv_label_set_text(l, "");
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    kit_keep(l);
    return l;
}
static void rx_build(const rx_parts_t *p){
    g_rx_art = g_rx_note = g_rx_scrim = g_rx_ctrl = g_rx_ring = g_rx_title = g_rx_artist = g_rx_time = g_rx_pp_lbl = NULL;
    g_rx_src148 = NULL; g_rx_lay = g_rx_mode = -1; g_rx_open = 0; g_rx_drawn = -1; g_rx_spin_ms = 0;
    if(g_rx_timer){ lv_timer_delete(g_rx_timer); g_rx_timer = NULL; }
    lv_obj_t *root = p->root;
    /* Default's parts, untouched, in a holder that shows for waiting, failed, Wi-Fi lost and returning */
    g_rx_orig = lv_obj_create(root);
    lv_obj_remove_style_all(g_rx_orig);
    kit_isolate(g_rx_orig);
    lv_obj_set_size(g_rx_orig, 360, 360);
    lv_obj_clear_flag(g_rx_orig, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *mv[] = { p->arc, p->text[0], p->text[1], p->text[2], p->text[3], p->text[4], p->icon, p->warn, p->frame,
                       p->key[0], p->key[1], p->key[2], p->key[3], p->key[4], p->bar, p->elapsed, p->remain };
    for(unsigned i = 0; i < sizeof mv / sizeof mv[0]; i++) if(mv[i]) lv_obj_set_parent(mv[i], g_rx_orig);

    g_rx_np = lv_obj_create(root);
    lv_obj_remove_style_all(g_rx_np);
    kit_isolate(g_rx_np);
    lv_obj_set_size(g_rx_np, 360, 360);
    lv_obj_clear_flag(g_rx_np, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_rx_np, LV_OBJ_FLAG_CLICKABLE);          /* a tap anywhere not on a key shows and hides the controls, with or without a cover */
    lv_obj_add_event_cb(g_rx_np, rx_art_tap, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_flag(g_rx_np, LV_OBJ_FLAG_HIDDEN);

    g_rx_art = lv_image_create(g_rx_np);                      /* the cover, edge to edge */
    lv_obj_set_size(g_rx_art, 360, 360);
    lv_image_set_inner_align(g_rx_art, LV_IMAGE_ALIGN_STRETCH);   /* the 148 px placeholder fills it until the sharp copy lands */
    lv_obj_set_pos(g_rx_art, 0, 0);
    lv_obj_remove_flag(g_rx_art, LV_OBJ_FLAG_CLICKABLE);       /* the tap goes to the view under it */
    g_rx_note = lv_label_create(g_rx_np);                      /* no cover: a dark panel and the audio glyph, never a made-up picture */
    lv_obj_set_style_text_font(g_rx_note, TF(UI_36), 0);
    lv_obj_set_style_text_color(g_rx_note, TC(TEXT_SECONDARY), 0);
    lv_label_set_text(g_rx_note, LV_SYMBOL_AUDIO);
    lv_obj_align(g_rx_note, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(g_rx_note, LV_OBJ_FLAG_HIDDEN);
    kit_keep(g_rx_note);

    g_rx_scrim = lv_obj_create(g_rx_np);                       /* as on Now Playing: a dim over the art only, darker to the edge */
    lv_obj_remove_style_all(g_rx_scrim);
    lv_obj_set_size(g_rx_scrim, 360, 360);
    lv_obj_set_style_bg_color(g_rx_scrim, TC(SCRIM), 0);
    lv_obj_set_style_bg_opa(g_rx_scrim, LV_OPA_60, 0);
    lv_obj_set_style_radius(g_rx_scrim, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(g_rx_scrim, TC(SCRIM), 0);
    lv_obj_set_style_border_width(g_rx_scrim, 44, 0);
    lv_obj_set_style_border_opa(g_rx_scrim, LV_OPA_50, 0);
    lv_obj_clear_flag(g_rx_scrim, LV_OBJ_FLAG_CLICKABLE);      /* a tap goes through to the cover */
    lv_obj_add_flag(g_rx_scrim, LV_OBJ_FLAG_HIDDEN);
    kit_keep(g_rx_scrim);

    g_rx_ctrl = lv_obj_create(g_rx_np);                        /* everything a tap shows and hides */
    lv_obj_remove_style_all(g_rx_ctrl);
    lv_obj_set_size(g_rx_ctrl, 360, 360);
    lv_obj_clear_flag(g_rx_ctrl, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_rx_ctrl, LV_OBJ_FLAG_HIDDEN);
    kit_keep(g_rx_ctrl);

    g_rx_ring = lv_arc_create(g_rx_ctrl);                      /* display only: the sender owns the position, nothing seeks */
    lv_obj_set_size(g_rx_ring, 344, 344);
    lv_obj_center(g_rx_ring);
    lv_arc_set_rotation(g_rx_ring, 127);                       /* open at the bottom, as Now Playing's */
    lv_arc_set_bg_angles(g_rx_ring, 0, 286);
    lv_arc_set_range(g_rx_ring, 0, 1000);
    lv_arc_set_value(g_rx_ring, 0);
    lv_obj_set_style_arc_width(g_rx_ring, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g_rx_ring, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g_rx_ring, TC(ON_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(g_rx_ring, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_arc_color(g_rx_ring, TC(ON_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(g_rx_ring, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_rx_ring, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_remove_flag(g_rx_ring, LV_OBJ_FLAG_CLICKABLE);
    kit_keep(g_rx_ring);

    g_rx_title = rx_label(g_rx_ctrl, TF(UI_28), TC(ON_ACCENT), 210, 58);
    lv_label_set_long_mode(g_rx_title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    g_rx_artist = rx_label(g_rx_ctrl, TF(UI_16), TC(TEXT_SECONDARY), 200, 98);
    lv_label_set_long_mode(g_rx_artist, LV_LABEL_LONG_DOT);
    g_rx_time = rx_label(g_rx_ctrl, TF(UI_14), TC(TEXT_SECONDARY), 200, 306);

    static const char *const glyph[3] = { LV_SYMBOL_PREV, LV_SYMBOL_PLAY, LV_SYMBOL_NEXT };
    for(int i = 0; i < 3; i++){                                /* |<  (II)  >| as Now Playing */
        lv_obj_t *k = lv_button_create(g_rx_ctrl);
        lv_obj_remove_style_all(k);
        kit_keep(k);
        lv_obj_set_size(k, i == 1 ? 80 : 56, i == 1 ? 80 : 56);
        lv_obj_set_ext_click_area(k, 16);
        lv_obj_align(k, LV_ALIGN_TOP_MID, i == 1 ? 0 : (i ? 112 : -112), i == 1 ? 140 : 152);
        if(i == 1){
            lv_obj_set_style_radius(k, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(k, TC(ON_ACCENT), 0);
            lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
        }
        lv_obj_t *l = lv_label_create(k);
        lv_obj_set_style_text_font(l, TF(UI_36), 0);
        lv_obj_set_style_text_color(l, i == 1 ? TC(CANVAS) : TC(ON_ACCENT), 0);
        lv_label_set_text(l, glyph[i]);
        lv_obj_center(l);
        kit_keep(l);
        if(i == 1) g_rx_pp_lbl = l;
        lv_obj_add_event_cb(k, rx_key_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    g_rx_tick = lv_tick_get();
    g_rx_timer = lv_timer_create(rx_spin_tick, 33, NULL);      /* ~30 fps, as Now Playing's spin; it idles unless the cover is up and lit */
    rx_layout();
}
static void rx_set(lv_obj_t *l, const char *t){
    if(l && strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t);
}
static void stock_receiver(const rx_parts_t *p, rx_state_t *s){
    if(s->first){ rx_build(p); return; }
    if(!g_rx_np || !lv_obj_is_valid(g_rx_np)) return;
    g_rx_mode = s->mode;
    int np = s->mode == RX_RECEIVING || s->mode == RX_PAUSED;
    if(s->mode == RX_WAITING) s->mode = RX_OTHER;              /* waiting keeps Default's placement, like every state but receiving */
    if(np != (g_rx_lay == 1)){
        g_rx_lay = np; g_rx_open = 0;
        if(!np) stock_rx_cover_released();
        rx_layout();
    }
    if(!np) return;
    const void *src = lv_obj_has_flag(p->art, LV_OBJ_FLAG_HIDDEN) ? NULL : lv_image_get_src(p->art);   /* ui.c's cover, set after this call */
    if(src != g_rx_src148){
        g_rx_src148 = src;
        if(g_rx_drawn < 0) lv_image_set_src(g_rx_art, src);
    }
    rx_show(g_rx_art, src != NULL);
    rx_show(g_rx_note, src == NULL);
    lv_opa_t art_opa = s->mode == RX_PAUSED ? 191 : LV_OPA_COVER;      /* paused: dimmer, as Default */
    if(lv_obj_get_style_opa(g_rx_art, 0) != art_opa) lv_obj_set_style_opa(g_rx_art, art_opa, 0);
    rx_set(g_rx_title, s->text[1]);
    rx_set(g_rx_artist, s->text[2]);
    char t[160] = "";
    if(s->mode == RX_PAUSED) snprintf(t, sizeof t, "%s", s->text[4]);
    else if(s->show) snprintf(t, sizeof t, "%s / %s", s->elapsed, s->remain);
    rx_set(g_rx_time, t);
    rx_set(g_rx_pp_lbl, s->mode == RX_PAUSED ? LV_SYMBOL_PLAY : LV_SYMBOL_PAUSE);
    int v = s->show ? s->fraction : 0;
    if(lv_arc_get_value(g_rx_ring) != v) lv_arc_set_value(g_rx_ring, v);
    lv_opa_t opa = s->show ? LV_OPA_COVER : LV_OPA_TRANSP;
    if(lv_obj_get_style_arc_opa(g_rx_ring, LV_PART_INDICATOR) != opa) lv_obj_set_style_arc_opa(g_rx_ring, opa, LV_PART_INDICATOR);
    s->frame = 0; s->icon = 0;                                 /* Default's own pieces stay out of this layout */
}

const theme_kit_t theme_kit_stock = {
    .id = "stock",
    .plain_slides = 1, .np_keys_white = 1, .beam_is_queue = 1, .fav_is_addpl = 1, .mode_quiet = 1, .hub_lean = 1, .qs_pages = 1, .vol_full = 1, .lyrics_bare = 1, .playlist_cards = 1,
    .lyrics = stock_lyrics,
    .lyrics_line = stock_lyrics_line,
    .lyrics_tick = stock_lyrics_tick,
    .home_clock = stock_home_clock,
    .volume = stock_volume,
    .vol_value = stock_vol_value,
    .header = stock_header,
    .style = stock_style,
    .home = stock_home,
    .home_progress = stock_home_progress,
    .home_np_dims_paused = 1,
    .home_idle_pill = 1,
    .back_arrow_hidden = 1,
    .list_h = 236,   /* ends at y 306: row text at x 53 is still on the panel */
    .nowplaying = stock_np,
    .np_progress = stock_np_progress,
    .receiver = stock_receiver,
    .np_cover_state = stock_cover_state,
};
