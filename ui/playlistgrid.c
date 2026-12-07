/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "playlistgrid.h"
#include "plcover.h"
#include "cthumb.h"
#include "indic.h"
#include "screens.h"
#include "theme.h"
#include "theme_kit.h"
#include "i18n.h"
#include <stdlib.h>
#include <string.h>

#define PIC      100                       /* the picture area of a card */
#define CARD_W   100
#define CARD_H   124                       /* picture + the name line */
#define CARD_X0  38                        /* list-relative: the cards sit at screen x 68 and 192, the list starts at 30 */
#define CARD_DX  124
#define NAME_W   120
#define WINDOW_SLACK 1                     /* rows above and below the viewport that already get their covers */

typedef struct { char *p[PLCOVER_MAX]; int n; } covers_t;
typedef struct {
    lv_obj_t *card[2], *pic[2], *img[2][PLCOVER_MAX], *glyph[2], *name[2];
    int kind[2], pl[2];
} pslot_t;

static const long *g_ids;
static const char (*g_names)[MDB_STR];
static int g_n;
static plgrid_actions_t g_act;
static covers_t *g_cov;
static pslot_t g_ps[ROW_POOL_MAX_SLOTS];
static row_pool_t *g_pool;
static lv_obj_t *g_list;
static int g_active, g_hooked;

static void free_covers(void){
    for(int i = 0; g_cov && i < g_n; i++) for(int k = 0; k < g_cov[i].n; k++) free(g_cov[i].p[k]);
    free(g_cov); g_cov = NULL;
}
void plgrid_set(const long *ids, const char (*names)[MDB_STR], int n, const plgrid_actions_t *act){
    free_covers();
    g_ids = ids; g_names = names; g_n = n > 0 ? n : 0; if(act) g_act = *act;
    g_cov = g_n ? calloc((size_t)g_n, sizeof *g_cov) : NULL;
    if(g_n && !g_cov) return;                   /* no memory: the cards just keep their placeholder */
    for(int i = 0; i < g_n; i++){
        char (*paths)[TRACK_PATH_MAX] = malloc((size_t)PLCOVER_MAX * TRACK_PATH_MAX);
        if(!paths) break;
        int found = mdb_playlist_cover_paths(ids[i], paths);
        for(int k = 0; k < found; k++){ g_cov[i].p[k] = strdup(paths[k]); if(g_cov[i].p[k]) g_cov[i].n = k + 1; }
        free(paths);
    }
}
int plgrid_row_count(void){ return plcover_grid_rows(g_n); }

static int slot_no(const row_slot_t *s){ return (int)(s - s->pool->slots); }

static void card_cb(lv_event_t *e){
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    row_slot_t *s = lv_event_get_user_data(e);
    int si = s ? slot_no(s) : -1;
    if(si < 0 || si >= ROW_POOL_MAX_SLOTS || row_slot_index(s) < 0) return;
    lv_obj_t *me = lv_event_get_current_target(e);
    for(int k = 0; k < 2; k++){
        if(g_ps[si].card[k] != me) continue;
        if(g_ps[si].kind[k] == PLCARD_PLAYLIST && g_ps[si].pl[k] >= 0 && g_ps[si].pl[k] < g_n){
            cthumb_cancel();                    /* the playlist page asks for its own covers */
            if(g_act.open) g_act.open(g_ids[g_ps[si].pl[k]], g_names[g_ps[si].pl[k]]);
        } else if(g_ps[si].kind[k] == PLCARD_NEW && g_act.create) g_act.create();
        return;
    }
}

static void build_row(row_slot_t *s, pslot_t *ps){
    s->row = lv_obj_create(s->pool->list);
    lv_obj_remove_style_all(s->row);
    lv_obj_set_size(s->row, 286, PLGRID_ROW_H);
    lv_obj_clear_flag(s->row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    kit_keep(s->row);
    for(int k = 0; k < 2; k++){
        lv_obj_t *card = ps->card[k] = lv_obj_create(s->row);
        lv_obj_remove_style_all(card);
        lv_obj_set_size(card, CARD_W, CARD_H);
        lv_obj_set_pos(card, CARD_X0 + k * CARD_DX, 0);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);   /* the press must reach the row: it pins the slot */
        lv_obj_set_style_opa(card, LV_OPA_70, LV_STATE_PRESSED);
        ui_on(card, card_cb, LV_EVENT_CLICKED, s, "library.plgrid_card", UI_CORE);
        kit_keep(card);
        lv_obj_t *pic = ps->pic[k] = lv_obj_create(card);
        lv_obj_remove_style_all(pic);
        lv_obj_set_size(pic, PIC, PIC);
        lv_obj_clear_flag(pic, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(pic, 14, 0);
        lv_obj_set_style_clip_corner(pic, true, 0);
        kit_keep(pic);
        for(int q = 0; q < PLCOVER_MAX; q++){
            lv_obj_t *im = ps->img[k][q] = lv_image_create(pic);
            lv_obj_clear_flag(im, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_flag(im, LV_OBJ_FLAG_HIDDEN);
            kit_keep(im);
        }
        lv_obj_t *g = ps->glyph[k] = lv_label_create(pic);
        lv_obj_set_style_text_font(g, TF(UI_40), 0);
        lv_obj_center(g);
        lv_obj_clear_flag(g, LV_OBJ_FLAG_CLICKABLE);
        kit_keep(g);
        lv_obj_t *nm = ps->name[k] = indic_label_create(card);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(nm, -(NAME_W - CARD_W) / 2, PIC + 4); lv_obj_set_size(nm, NAME_W, 20);   /* wider than the picture: the cards are 124 apart */
        lv_obj_set_style_text_font(nm, TF(USER_16), 0);
        lv_obj_set_style_text_color(nm, TC(TEXT_PRIMARY), 0);
        lv_obj_set_style_text_align(nm, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_clear_flag(nm, LV_OBJ_FLAG_CLICKABLE);
        kit_keep(nm);
    }
}

void plgrid_bind(row_slot_t *s, int fresh){
    int si = slot_no(s);
    if(si < 0 || si >= ROW_POOL_MAX_SLOTS) return;
    pslot_t *ps = &g_ps[si];
    if(fresh) build_row(s, ps);
    for(int k = 0; k < 2; k++){
        int pl = -1;
        plcard_kind_t kind = plcover_grid_card(s->index, k, g_n, &pl);
        ps->kind[k] = kind; ps->pl[k] = pl;
        for(int q = 0; q < PLCOVER_MAX; q++){ lv_image_set_src(ps->img[k][q], NULL); lv_obj_add_flag(ps->img[k][q], LV_OBJ_FLAG_HIDDEN); }
        if(kind == PLCARD_NONE){ lv_obj_add_flag(ps->card[k], LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_clear_flag(ps->card[k], LV_OBJ_FLAG_HIDDEN);
        if(kind == PLCARD_NEW){
            lv_obj_set_style_bg_opa(ps->pic[k], LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(ps->pic[k], 2, 0);
            lv_obj_set_style_border_color(ps->pic[k], TC(ACCENT_PRIMARY), 0);
            lv_obj_set_style_border_opa(ps->pic[k], LV_OPA_50, 0);
            lv_label_set_text(ps->glyph[k], LV_SYMBOL_PLUS);
            lv_obj_set_style_text_color(ps->glyph[k], TC(ACCENT_PRIMARY), 0);
            lv_label_set_text(ps->name[k], tr("New Playlist"));
        } else {
            lv_obj_set_style_bg_color(ps->pic[k], TC(SURFACE), 0);
            lv_obj_set_style_bg_opa(ps->pic[k], LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(ps->pic[k], 0, 0);
            lv_label_set_text(ps->glyph[k], LV_SYMBOL_LIST);
            lv_obj_set_style_text_color(ps->glyph[k], TC(TEXT_MUTED), 0);
            lv_label_set_text(ps->name[k], pl >= 0 && pl < g_n ? g_names[pl] : "");
        }
        lv_obj_clear_flag(ps->glyph[k], LV_OBJ_FLAG_HIDDEN);
    }
}

/* Covers for the rows near the viewport; every other bound row has its pictures cleared, because the cache may free them. */
static void paint(void){
    if(!g_active || !g_pool || !g_list || !g_pool->count) return;
    cthumb_frame();
    int pitch = g_pool->pitch, top = lv_obj_get_scroll_y(g_list), h = lv_obj_get_height(g_list);
    int lo = 0, hi = -1;
    int have = plcover_window(top / pitch, (top + h - 1) / pitch, g_pool->count, WINDOW_SLACK, &lo, &hi);
    for(int j = 0; j < g_pool->capacity; j++){
        row_slot_t *s = &g_pool->slots[j];
        if(!s->row || s->index < 0) continue;
        pslot_t *ps = &g_ps[j];
        int near = have && s->index >= lo && s->index <= hi;
        for(int k = 0; k < 2; k++){
            if(ps->kind[k] != PLCARD_PLAYLIST || ps->pl[k] < 0 || ps->pl[k] >= g_n || !g_cov) continue;
            const covers_t *cv = &g_cov[ps->pl[k]];
            int quad[PLCOVER_MAX], any = 0;
            plcover_layout_t lay = plcover_layout(cv->n, quad);
            for(int q = 0; q < PLCOVER_MAX; q++){
                lv_obj_t *im = ps->img[k][q];
                const lv_image_dsc_t *d = NULL;
                if(near && lay != PLCOVER_NONE && (lay == PLCOVER_QUAD || q == 0)){
                    int px = lay == PLCOVER_WHOLE ? PIC : PIC / 2;
                    d = cthumb_get(cv->p[lay == PLCOVER_QUAD ? quad[q] : 0], px);
                    lv_obj_set_pos(im, lay == PLCOVER_QUAD ? (q % 2) * (PIC / 2) : 0, lay == PLCOVER_QUAD ? (q / 2) * (PIC / 2) : 0);
                }
                if(d){
                    if(lv_image_get_src(im) != d) lv_image_set_src(im, d);
                    lv_obj_clear_flag(im, LV_OBJ_FLAG_HIDDEN); any = 1;
                } else {
                    if(lv_image_get_src(im)) lv_image_set_src(im, NULL);
                    lv_obj_add_flag(im, LV_OBJ_FLAG_HIDDEN);
                }
            }
            if(any) lv_obj_add_flag(ps->glyph[k], LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(ps->glyph[k], LV_OBJ_FLAG_HIDDEN);
        }
    }
}
static void on_scroll(lv_event_t *e){ (void)e; paint(); }   /* registered after the pool's own handler, so the rows are bound first */
static void on_ready(void){ paint(); }

void plgrid_attach(row_pool_t *pool, lv_obj_t *list){
    g_pool = pool; g_list = list; g_active = 1;
    if(!g_hooked){ lv_obj_add_event_cb(list, on_scroll, LV_EVENT_SCROLL, NULL); g_hooked = 1; }
    cthumb_set_ready_cb(on_ready);
    paint();
}
void plgrid_detach(void){
    if(g_active && g_pool) for(int j = 0; j < g_pool->capacity; j++){
        row_slot_t *s = &g_pool->slots[j];
        if(!s->row) continue;
        for(int k = 0; k < 2; k++) for(int q = 0; q < PLCOVER_MAX; q++)
            if(g_ps[j].img[k][q] && lv_image_get_src(g_ps[j].img[k][q])) lv_image_set_src(g_ps[j].img[k][q], NULL);
    }
    g_active = 0; g_pool = NULL;
    cthumb_set_ready_cb(NULL);
    cthumb_cancel();
    free_covers(); g_n = 0; g_ids = NULL; g_names = NULL;
    memset(g_ps, 0, sizeof g_ps);
}
