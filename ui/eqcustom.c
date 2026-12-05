/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "screens.h"
#include "theme.h"
#include "theme_kit.h"
#include "config.h"
#include "musicdb.h"
#include "fwcaps.h"
#include "ipc.h"
#include "i18n.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Ten-band graphic EQ. Older players use the existing cfg/write-and-select path.
 * V2.57 uses stock single-control commands and treats song.db as authoritative. */

int ui_apply_eq(int preset);             /* main.c: 0689 select; <0 = send failed */
#define NBAND 10
#define SLOT_MIN 11                      /* USER1  = STYLE_PRESET 11 */
#define SLOT_MAX 20                      /* USER10 = STYLE_PRESET 20 */

static const int         FREQHZ[NBAND] = { 32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
static const char *const FREQLBL[NBAND]= { "32","64","125","250","500","1k","2k","4k","8k","16k" };

static int       g_slot = SLOT_MIN;      /* currently-edited USER slot (11..20) */
static lv_obj_t *g_band[NBAND];          /* band sliders */
static lv_obj_t *g_bval[NBAND];          /* band value labels */
static lv_obj_t *g_master;               /* master gain slider */
static lv_obj_t *g_mval;                 /* master value label */
static lv_obj_t *g_slotlbl;              /* "USER1" selector label */
static lv_obj_t *g_eq_root, *g_pp, *g_pp_fval, *g_pp_qval, *g_pp_gval;   /* the editor screen; its band panel */
static int       g_curve_known;          /* editing requires a successful slot read; a failed refresh keeps
                                          * the previously displayed curve and its slot identity */
static int       g_slot_parametric = 0;  /* 1 when the loaded stock slot uses parametric params (filterType/Q/
                                          * fractional gain) the graphic editor can't represent: block edits so
                                          * an accidental drag doesn't FLATTEN a real stock PEQ preset */
static int       g_slot_foreign = 0;     /* 1 when a slot we own in cfg has DIVERGED from the live DB curve
                                          * (the stock player changed it under us): select it, never overwrite -
                                          * a plain re-select must not clobber the external change */

/* ---- USER slot names: STYLE_NAME in the player's PEQ row (the player keeps it through band, master and Flat edits -
 * verified in the V2.57 emulator). Empty, or the stock "USERn", shows "USERn". Tap the slot name to rename it. ---- */
char g_eq_user_names[10][EQ_NAME_MAX] = { "USER1","USER2","USER3","USER4","USER5","USER6","USER7","USER8","USER9","USER10" };
/* copy at most EQ_NAME_MAX-1 bytes, never splitting a UTF-8 character */
static void name_copy(char *dst, const char *src){
    size_t n = strlen(src);
    if(n > EQ_NAME_MAX - 1){ n = EQ_NAME_MAX - 1; while(n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--; }
    memcpy(dst, src, n); dst[n] = 0;
}
static void eq_name_default(int i){ snprintf(g_eq_user_names[i], EQ_NAME_MAX, "USER%d", i + 1); }
void eq_names_load(void){
    if(!mdb_ui_read_begin()) return;   /* keep what is shown; the next load tries again */
    for(int i = 0; i < 10; i++){
        char nm[64];
        if(mdb_peq_name(SLOT_MIN + i, nm, sizeof nm) < 0) continue;
        if(nm[0]) name_copy(g_eq_user_names[i], nm); else eq_name_default(i);
    }
    mdb_ui_read_end();
}
static void slot_label(void){
    if(g_slotlbl && g_slot >= SLOT_MIN && g_slot <= SLOT_MAX) lv_label_set_text(g_slotlbl, g_eq_user_names[g_slot - SLOT_MIN]);
}
static int g_rename_slot = -1;
static void rename_done(const char *text){
    int slot = g_rename_slot; g_rename_slot = -1;
    if(!text || slot < SLOT_MIN || slot > SLOT_MAX) return;   /* cancelled (an empty entry cancels too) */
    char nm[EQ_NAME_MAX]; name_copy(nm, text);
    char *e = nm + strlen(nm); while(e > nm && e[-1] == ' ') *--e = 0;   /* no trailing spaces */
    char *b = nm; while(*b == ' ') b++;
    if(!*b) return;
    char def[EQ_NAME_MAX]; snprintf(def, sizeof def, "USER%d", slot - 10);
    if(!mdb_peq_set_name(slot, strcmp(b, def) ? b : "")){ ui_toast(tr("Couldn't rename - try again")); return; }
    eq_names_load();
    slot_label();
    ui_toast(tr("Preset renamed"));
}
static void rename_cb(lv_event_t *e){
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(g_slot < SLOT_MIN || g_slot > SLOT_MAX) return;
    g_rename_slot = g_slot;
    kbinput_open_limited("Preset name", g_eq_user_names[g_slot - SLOT_MIN], rename_done, EQ_NAME_MAX - 1);
}

/* The existing generation-checked sender refuses edits across player reattach. */
static mdb_peq_snapshot g_peq, g_expected;
static lv_timer_t *g_peq_timer;
static int g_peq_pending, g_peq_slot, g_drag_slot = -1;
static unsigned g_peq_gen;
static uint32_t g_peq_started;
static void peq_poll(lv_timer_t *t);
static int g_peq_flat;   /* the pending edit is Flat: 0675 zeroes gains and master; the Disc keeps each band's Q */

/* An edit is the user's own action, sent like the 0689 slot select (ipc_send_cmd), not as an automatic intention:
 * those wait for the player's first a2 state report, which never comes while nothing has played since the UI
 * started (after a boot or a hot deploy every edit was refused with "Couldn't apply EQ"). The player that the open
 * slot was read from must still be the one connected; the edit is read back from song.db as before. */
static int peq_send(const char *frame){
    if(g_peq_gen != ipc_generation()) return -1;
    return ipc_send_cmd(frame);
}
/* U257@4717bc..4717d4 -> 48b680; 41a4e8 serializes a one-element array,
 * 48b700..48b724 formats tag + length + count(1) + JSON. P257@4ef774 ->
 * 45e9e4 consumes it by position and persists at 45ec40..45ec4c. */
/* V2.57 values are TENTHS of a dB: -21 -> "-2.1". */
/* The player keeps whatever frequency and Q the band names (verified in the V2.57 emulator: stored and audible);
 * it forces filterType to 0 (peaking), so only peaking bands are offered. */
static int peq_send_band(int band, int gain, int freq, int q100){
    char json[180], frame[200];
    int a = gain < 0 ? -gain : gain;
    int n = snprintf(json, sizeof json,
        "[{\"filterType\":0,\"frequency\":%d,\"position\":%d,\"gain\":\"%s%d.%d\",\"qValue\":\"%d.%02d\"}]",
        freq, band, gain < 0 ? "-" : "", a / 10, a % 10, q100 / 100, q100 % 100);
    snprintf(frame, sizeof frame, "0678%04X0001%s", n + 12, json);
    return peq_send(frame);
}
/* U257@471844..47188c passes signed slider tenths to 48b28c, masked to
 * 16 bits at 48b3c0. P257@4f025c..4f0270 loads signed16 and divides by 10. */
static int peq_send_master(int gain){   /* gain already in tenths */
    char frame[16]; snprintf(frame, sizeof frame, "0630000C%04X", (unsigned)gain & 0xffff);
    return peq_send(frame);
}
/* U257@471500..471510: 0675, value 0, no string -> 48b3bc..48b3e0.
 * P257@4ef4a8 -> 45ee30..45effc resets and persists the current USER slot. */
static int peq_send_flat(void){ return peq_send("0675000C0000"); }

/* per-slot cfg keys: slot 11 (USER1) -> "eq1_b0".."eq1_b9" + "eq1_master", etc. So every
 * user slot keeps its own 10-band curve + master preamp independently. */
static void band_key(char *buf, int n, int slot, int band){ snprintf(buf, n, "eq%d_b%d", slot-10, band); }
static void master_key(char *buf, int n, int slot){ snprintf(buf, n, "eq%d_master", slot-10); }

/* One-time upgrade: the old single-slot editor stored USER1's curve in the flat keys
 * eq_b0..eq_b9 + eq_master. Seed the new per-slot USER1 keys (eq1_*) from them so an
 * upgraded install keeps its Custom EQ curve. Never overwrites a value the user has already
 * saved under a new key (a new key that is present, even 0, is left alone). A sentinel well
 * outside the -12..12 range distinguishes "absent" from a real 0. */
#define EQ_ABSENT (-1000)
static void migrate_legacy_user1(void){
    int moved = 0;
    for(int i=0;i<NBAND;i++){
        char nk[24]; band_key(nk, sizeof nk, SLOT_MIN, i);
        if(cfg_get_int(nk, EQ_ABSENT) != EQ_ABSENT) continue;   /* already has a new value */
        char ok[16]; snprintf(ok, sizeof ok, "eq_b%d", i);
        int lv = cfg_get_int(ok, EQ_ABSENT);
        if(lv != EQ_ABSENT){ cfg_set_int_deferred(nk, lv); moved = 1; }
    }
    char nmk[24]; master_key(nmk, sizeof nmk, SLOT_MIN);
    if(cfg_get_int(nmk, EQ_ABSENT) == EQ_ABSENT){
        int lm = cfg_get_int("eq_master", EQ_ABSENT);
        if(lm != EQ_ABSENT){ cfg_set_int_deferred(nmk, lm); moved = 1; }
    }
    if(moved) cfg_flush();   /* every migrated key in one rewrite */
}

/* build the stock PARAMS_JSON from the current band values + write+select the current PEQ
 * slot. Returns 1 if the curve actually reached the player (DB write + select), 0 otherwise. */
static int apply_now(void){
    if(!fw_custom_peq_writable()) return 0;   /* view-only firmware: never write or select a PEQ slot */
    char json[1100]; int n = 0;
    n += snprintf(json+n, sizeof json-n, "[");
    for(int i=0;i<NBAND;i++){
        if(n < 0 || n > (int)sizeof json - 90) return 0;   /* truncation guard (never hit at 10 bands) */
        int g = g_band[i] ? lv_slider_get_value(g_band[i]) : 0;
        n += snprintf(json+n, sizeof json-n,
            "%s{\"filterType\":0,\"frequency\":%d,\"position\":%d,\"gain\":\"%d.0\",\"qValue\":\"0.7\"}",
            i?",":"", FREQHZ[i], i, g);
    }
    if(n < 0 || n > (int)sizeof json - 2) return 0;
    n += snprintf(json+n, sizeof json-n, "]");
    int master = g_master ? lv_slider_get_value(g_master) : 0;
    if(mdb_set_peq(g_slot, (double)master, json)){
        if(ui_eq_select(g_slot) < 0) return 0;   /* select + persist eq_preset/eq_last; failed = curve never reached the player */
        return 1;
    }
    return 0;
}

/* Slider units: tenths of a dB where the player takes single-band edits (V2.57), whole dB elsewhere. */
static int gscale(void){ return fw_peq_band_edit() ? 10 : 1; }
/* "+1.2", "-2.1", "0" (tenths) or "+3", "0" (whole dB). */
static void gain_text(lv_obj_t *lbl, int v){
    if(!lbl) return;
    char b[12];
    if(!v) snprintf(b, sizeof b, "0");
    else if(gscale() == 10){ int a = v < 0 ? -v : v; snprintf(b, sizeof b, "%c%d.%d", v < 0 ? '-' : '+', a / 10, a % 10); }
    else snprintf(b, sizeof b, "%+d", v);
    lv_label_set_text(lbl, b);
}
/* frequency label under a band: "32", "125", "1k", "1.2k", "16k" */
#define FREQ_TXT 32
static void freq_text(char *b, int f){   /* b: FREQ_TXT bytes */
    const size_t n = FREQ_TXT;
    if(f < 1000){ snprintf(b, n, "%d", f); return; }
    if(f >= 10000){ snprintf(b, n, "%dk", (f + 500) / 1000); return; }
    int t = (f + 50) / 100;   /* tenths of a kHz */
    if(t % 10) snprintf(b, n, "%d.%dk", t / 10, t % 10); else snprintf(b, n, "%dk", t / 10);
}
static lv_obj_t *g_flbl[NBAND];          /* band frequency labels (tap = frequency / Q) */
static int band_freq(const mdb_peq_snapshot *row, int i){ return row && row->freq[i] > 0 ? row->freq[i] : FREQHZ[i]; }
static int band_q100(const mdb_peq_snapshot *row, int i){ return row && row->q100[i] > 0 ? row->q100[i] : 70; }
/* ---- band count (V2.57): the player runs ten peaking bands (positions 0..9; an 11th is ignored - measured). Fewer
 * bands = the last ones hidden and kept transparent (0 dB, stock frequency, Q 0.7). Per slot in cfg "eqN_nb". ---- */
static int g_nb = NBAND;
static lv_obj_t *g_nb_minus, *g_nb_plus, *g_eq_scr, *g_nb_lbl;   /* g_eq_scr: the row of columns */
static void nb_key(char *b, int n, int slot){ snprintf(b, n, "eq%d_nb", slot - 10); }
static int band_active(const mdb_peq_snapshot *row, int i){
    int q = band_q100(row, i);
    return row->gains[i] != 0 || band_freq(row, i) != FREQHZ[i] || (q != 70 && q != 71);
}
static void nb_show(void){
    for(int i=0;i<NBAND;i++){
        if(!g_band[i]) continue;
        lv_obj_t *col = lv_obj_get_parent(g_band[i]);
        if((i >= g_nb) != lv_obj_has_flag(col, LV_OBJ_FLAG_HIDDEN)){
            if(i >= g_nb) lv_obj_add_flag(col, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(col, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if(g_eq_scr){   /* fewer columns: never leave the row scrolled past its new end (an empty strip) */
        lv_obj_update_layout(g_eq_scr);
        int32_t r = lv_obj_get_scroll_right(g_eq_scr);
        if(r < 0){ int32_t x = lv_obj_get_scroll_x(g_eq_scr) + r; lv_obj_scroll_to_x(g_eq_scr, x > 0 ? x : 0, LV_ANIM_OFF); }
    }
    if(g_nb_lbl){ char b[24]; snprintf(b, sizeof b, "%d %s", g_nb, tr(g_nb == 1 ? "band" : "bands")); lv_label_set_text(g_nb_lbl, b); }
    if(g_nb_minus) lv_obj_set_style_opa(g_nb_minus, g_nb > 1 ? LV_OPA_COVER : LV_OPA_40, 0);
    if(g_nb_plus)  lv_obj_set_style_opa(g_nb_plus, g_nb < NBAND ? LV_OPA_COVER : LV_OPA_40, 0);
}
/* row NULL (a curve diskOS cannot edit, or older firmware): every band. Otherwise the slot's count, grown so that no
 * band that changes the sound is ever hidden (one edited elsewhere, or a removal still being confirmed). */
static void nb_resolve(const mdb_peq_snapshot *row){
    int n = NBAND;
    if(row){
        char k[24]; nb_key(k, sizeof k, g_slot);
        n = cfg_get_int(k, NBAND);
        if(n < 1) n = 1; else if(n > NBAND) n = NBAND;
        for(int i = NBAND - 1; i >= n; i--) if(band_active(row, i)){ n = i + 1; break; }
    }
    g_nb = n;
    nb_show();
}
/* row NULL: the fixed graphic bands. A band moved off its stock frequency or Q is drawn in the accent. */
static void freq_labels(const mdb_peq_snapshot *row){
    nb_resolve(row);
    for(int i=0;i<NBAND;i++){
        if(!g_flbl[i]) continue;
        int f = band_freq(row, i), q = band_q100(row, i);
        char b[FREQ_TXT]; freq_text(b, f);
        if(strcmp(lv_label_get_text(g_flbl[i]), b)) lv_label_set_text(g_flbl[i], b);
        int moved = f != FREQHZ[i] || (q != 70 && q != 71);
        lv_obj_set_style_text_color(g_flbl[i], moved ? TC(ACCENT_PRIMARY) : TC(TEXT_MUTED), 0);
    }
}
/* push explicit band + master values into the sliders and value labels (display only). */
static void show_curve(const int *gains, int master){
    freq_labels(fw_peq_band_edit() && gains == g_peq.gains ? &g_peq : NULL);
    int lim = 12 * gscale();
    for(int i=0;i<NBAND;i++){
        int v = gains ? gains[i] : 0;
        if(v < -lim) v = -lim; else if(v > lim) v = lim;
        if(g_band[i]) lv_slider_set_value(g_band[i], v, LV_ANIM_OFF);
        gain_text(g_bval[i], v);
    }
    if(master < -lim) master = -lim; else if(master > lim) master = lim;
    if(g_master) lv_slider_set_value(g_master, master, LV_ANIM_OFF);
    gain_text(g_mval, master);
}

/* does diskOS already hold a saved curve for this slot? (any band or master key present) */
static int slot_has_cfg(int slot){
    char k[24];
    for(int i=0;i<NBAND;i++){ band_key(k,sizeof k,slot,i); if(cfg_get_int(k,EQ_ABSENT)!=EQ_ABSENT) return 1; }
    master_key(k,sizeof k,slot); return cfg_get_int(k,EQ_ABSENT)!=EQ_ABSENT;
}

/* persist the WHOLE current curve to this slot's cfg keys (one flush). Persisting every band
 * (not just the touched one) captures a stock-derived slot in full the first time it is edited,
 * so its untouched bands keep their real values instead of snapping to 0 on the next select. */
static void persist_slot(int slot){
    char k[24];
    for(int i=0;i<NBAND;i++){ int v=g_band[i]?lv_slider_get_value(g_band[i]):0; band_key(k,sizeof k,slot,i); cfg_set_int_deferred(k,v); }
    int m=g_master?lv_slider_get_value(g_master):0; master_key(k,sizeof k,slot); cfg_set_int_deferred(k,m);
    cfg_flush();
}

/* pull a slot's curve into the sliders (no apply). A diskOS-owned slot comes from cfg; a slot we
 * have never edited shows the player's EXISTING (stock) PEQ curve, so selecting or first-editing
 * it never silently zeroes a stock USER preset. */
static int load_slot_read(int slot){
    if(fw_peq_band_edit()){
        mdb_peq_snapshot row;
        int r = mdb_get_peq_snapshot(slot, &row);
        if(r < 0) return 0;
        g_curve_known = r == 1;
        g_slot_parametric = r == 0;
        g_slot_foreign = 0;
        if(r == 1){ g_peq = row; show_curve(g_peq.gains, g_peq.master); }
        else {                                           /* not a plain curve (or no row): show its gains read-only */
            int dg[NBAND] = {0}, dm = 0;
            if(mdb_get_peq_tenths(slot, &dm, dg) >= 0) show_curve(dg, dm);
        }
        return 1;
    }
    int dg[NBAND]={0}, dm=0;
    int r=mdb_get_peq(slot,&dm,dg);
    if(r<0) return 0;
    int gr=r>0 ? mdb_peq_is_graphic(slot) : 1;
    if(gr<0) return 0;
    g_slot_parametric=(gr==0);
    g_slot_foreign=0;
    g_curve_known=(gr==1);
    if(slot_has_cfg(slot)){
        int cg[NBAND]; char k[24];
        for(int i=0;i<NBAND;i++){ band_key(k,sizeof k,slot,i); cg[i]=cfg_get_int(k,0); }
        master_key(k,sizeof k,slot);
        int cm=cfg_get_int(k,0);
        g_slot_foreign=gr==0 || dm!=cm || memcmp(dg,cg,sizeof dg)!=0;
    }
    show_curve(dg,dm);
    return 1;
}

static int load_slot(int slot){
    if(!mdb_ui_read_begin()){
        g_curve_known=0; g_slot_foreign=1;
        ui_toast("EQ read failed, try again"); return 0;
    }
    int ok=load_slot_read(slot);
    mdb_ui_read_end();
    if(!ok){
        g_curve_known=0; g_slot_foreign=1;
        ui_toast("EQ read failed, try again");
    }
    return ok;
}

static int peq_same_gains(const mdb_peq_snapshot *a, const mdb_peq_snapshot *b){
    return a->master == b->master && !memcmp(a->gains, b->gains, sizeof a->gains);
}
/* The player stores Q to one decimal (0.75 -> "0.8", 1.25 -> "1.2", 0.71 -> "0.7": measured on V2.57), so Q is
 * compared in tenths; the spelling (0.7 / 0.70) never matters. */
static int q_tenths(int q100){ return (q100 + 5) / 10; }
static int peq_same(const mdb_peq_snapshot *a, const mdb_peq_snapshot *b){
    if(!peq_same_gains(a, b)) return 0;
    for(int i=0;i<NBAND;i++) if(a->freq[i] != b->freq[i] || q_tenths(a->q100[i]) != q_tenths(b->q100[i])) return 0;
    return 1;
}
/* One outstanding operation. Each poll ends its transaction so delayed player writes
 * become visible. Never show the dragged value as a confirmed save. No cfg curve on V257. */
static void peq_wait(int selecting, int slot){
    g_curve_known = 0;
    g_peq_pending = selecting ? 1 : 2;
    g_peq_slot = slot; g_peq_started = lv_tick_get();
    if(!g_peq_timer) g_peq_timer = lv_timer_create(peq_poll, 100, NULL);
    if(!g_peq_timer){ g_peq_pending = 0; ui_toast(tr("Couldn't apply EQ")); }
}
/* The player has switched to `slot` (its EQ_TYPE says so): the screen follows it, whatever the curve. */
static void peq_follow_slot(int slot){
    g_slot = slot; cfg_set_int("eq_slot", g_slot);
    slot_label();
}
#define PEQ_SELECT_WAIT_MS 6000   /* a slot switch: the player's database write can take seconds on the device */
#define PEQ_EDIT_WAIT_MS   2000
static void peq_poll(lv_timer_t *t){
    mdb_peq_snapshot row;
    int r = -1, selected = mdb_peq_selected();
    if(g_peq_gen == ipc_generation() && selected == g_peq_slot && mdb_ui_read_begin()){
        r = mdb_get_peq_snapshot(g_peq_slot, &row);
        if(r == 0 && g_peq_pending == 1){
            /* selected, but not a plain ten-band curve (half-dB gains, other frequencies or Q, other filter types):
             * show its gains read-only instead of staying on the previous slot */
            int dg[NBAND] = {0}, dm = 0;
            if(mdb_get_peq_tenths(g_peq_slot, &dm, dg) >= 0){
                peq_follow_slot(g_peq_slot);
                show_curve(dg, dm); g_curve_known = 0; g_slot_parametric = 1;
                ui_toast(tr("Advanced preset - edit it on the stock player"));
                mdb_ui_read_end();
                g_peq_pending = 0; g_peq_timer = NULL; lv_timer_del(t); return;
            }
        }
        mdb_ui_read_end();
    }
    int done = r == 1 && (g_peq_flat ? peq_same_gains(&row, &g_expected) : peq_same(&row, &g_expected));
    if(r == 1 && (g_peq_pending == 1 || (done && !peq_same(&row, &g_peq)))){
        if(g_peq_pending == 1) peq_follow_slot(g_peq_slot);
        g_peq = row; show_curve(g_peq.gains, g_peq.master); g_curve_known = 1; g_slot_parametric = 0;
    } else if(lv_tick_elaps(g_peq_started) < (g_peq_pending == 1 ? PEQ_SELECT_WAIT_MS : PEQ_EDIT_WAIT_MS) &&
              g_peq_gen == ipc_generation()) return;
    else if(g_peq_pending == 1 && mdb_peq_selected() == g_peq_slot){
        peq_follow_slot(g_peq_slot);                    /* switched, but its curve could not be read: no edits until it is */
        g_curve_known = 0;
        ui_toast(tr("EQ read failed, try again"));
    }
    else {
        fprintf(stderr, "peq %s: slot %d not confirmed (r=%d selected=%d)\n", g_peq_pending == 1 ? "select" : "edit",
                g_peq_slot, r, selected);
        ui_toast(tr("Couldn't apply EQ"));
    }
    g_peq_pending = 0; g_peq_timer = NULL; lv_timer_del(t);
}
/* freq/q100 > 0: a frequency/Q change of `band`, keeping its gain unless gain_set != PEQ_KEEP; otherwise a gain
 * (slider) edit. Returns 1 sent (confirmation pending), 0 nothing to change, -1 refused or failed. */
#define PEQ_KEEP (-100000)
static int peq_edit_ex(int band, int flat, int freq, int q100, int gain_set){
    int param = !flat && band < NBAND && freq > 0 && q100 > 0;
    int value = flat || param || gain_set != PEQ_KEEP ? 0 : lv_slider_get_value(band == NBAND ? g_master : g_band[band]);
    show_curve(g_peq.gains, g_peq.master);
    if(g_peq_pending) return -1;
    /* A drag started on an earlier slot must never be applied to this one. */
    if((g_drag_slot >= 0 && g_drag_slot != g_slot) || !g_curve_known ||
       g_peq_gen != ipc_generation() || cfg_get_int("eq_preset", g_slot) != g_slot || mdb_peq_selected() != g_slot){
        fprintf(stderr, "peq edit refused: slot=%d drag=%d known=%d gen=%u/%u preset=%d selected=%d\n", g_slot, g_drag_slot,
                g_curve_known, (unsigned)g_peq_gen, (unsigned)ipc_generation(), cfg_get_int("eq_preset", -1), mdb_peq_selected());
        g_curve_known = 0; ui_toast(tr("Couldn't apply EQ")); return -1;
    }
    mdb_peq_snapshot row;
    int r = -1;
    if(mdb_ui_read_begin()){
        r = mdb_get_peq_snapshot(g_slot, &row); mdb_ui_read_end();
    }
    if(r != 1 || g_peq_gen != ipc_generation() ||
       cfg_get_int("eq_preset", g_slot) != g_slot || mdb_peq_selected() != g_slot){
        fprintf(stderr, "peq edit: slot %d read failed (r=%d)\n", g_slot, r);
        g_curve_known = 0; ui_toast(tr("EQ read failed, try again")); return -1;
    }
    g_peq = row; show_curve(g_peq.gains, g_peq.master); g_expected = row;
    g_peq_flat = flat;
    if(flat){
        g_expected.master = 0;
        for(int i=0;i<NBAND;i++) g_expected.gains[i] = 0;
    } else if(param){
        g_expected.freq[band] = freq; g_expected.q100[band] = q100;
        value = gain_set != PEQ_KEEP ? gain_set : row.gains[band];
        g_expected.gains[band] = value;
    }
    else if(band == NBAND) g_expected.master = value = gain_set != PEQ_KEEP ? gain_set : value;
    else g_expected.gains[band] = value = gain_set != PEQ_KEEP ? gain_set : value;
    /* No change needs no command or acknowledgement (also drops duplicate release events). */
    if(flat ? peq_same_gains(&row, &g_expected) : peq_same(&row, &g_expected)){ fprintf(stderr, "peq edit: no change\n"); return 0; }
    int rc = flat ? peq_send_flat() : band == NBAND ? peq_send_master(value)
           : peq_send_band(band, value, g_expected.freq[band], g_expected.q100[band]);
    fprintf(stderr, "peq edit: slot %d band %d -> %d, send rc=%d\n", g_slot, band, value, rc);
    g_curve_known = 0;
    if(rc != 0){ ui_toast(tr("Couldn't apply EQ")); return -1; }
    peq_wait(0, g_slot);
    return g_peq_pending ? 1 : -1;
}
static void peq_edit(int band, int flat){ peq_edit_ex(band, flat, -1, -1, PEQ_KEEP); }

/* switch the edited slot: show its curve, then apply it live. A diskOS-owned slot is written
 * back + selected; a slot we have never edited is only SELECTED (0689) - never overwritten with
 * a flat curve, which would destroy a stock USER preset. */
static void set_slot(int slot){
    if(fw_peq_band_edit() && (g_peq_pending || g_drag_slot >= 0)) return;
    if(slot < SLOT_MIN) slot = SLOT_MIN;
    if(slot > SLOT_MAX) slot = SLOT_MAX;
    if(fw_peq_band_edit()){
        g_curve_known = 0; g_peq_gen = ipc_generation();
        if(ui_eq_select(slot) < 0){ ui_toast(tr("Couldn't apply EQ")); return; }
        peq_wait(1, slot); return;
    }
    if(!load_slot(slot)) return;
    g_slot = slot;
    cfg_set_int("eq_slot", g_slot);
    slot_label();
    if(!fw_custom_peq_writable()) return;               /* view-only: show the slot's curve, select nothing */
    if(slot_has_cfg(g_slot) && !g_slot_foreign){
        if(!apply_now()) ui_toast("Couldn't apply EQ");   /* our curve, DB agrees -> write back + select */
    } else if(ui_eq_select(g_slot) < 0){
        ui_toast("Couldn't apply EQ");                    /* stock OR diverged slot -> select only, never overwrite */
    }
}

/* Opening the already-active USER slot must not add another loader repair. */
static void peq_open(int slot){
    if(g_peq_pending || g_drag_slot >= 0) return;
    if(cfg_get_int("eq_preset", -1) != slot || mdb_peq_selected() != slot){ set_slot(slot); return; }
    if(!load_slot(slot)) return;
    if(!g_curve_known){ ui_toast(tr("Couldn't apply EQ")); return; }
    g_slot = slot; g_peq_gen = ipc_generation();
    cfg_set_int("eq_slot", slot);
    slot_label();
}

/* A press the input layer reset without a release must not block navigation forever. */
static void peq_cancel_drag(void){
    if(g_drag_slot < 0) return;
    g_drag_slot = -1;
    show_curve(g_peq.gains, g_peq.master);
}

static void slot_dir_cb(lv_event_t *e){
    if(lv_event_get_code(e)!=LV_EVENT_CLICKED) return;
    if(fw_peq_band_edit()) peq_cancel_drag();
    int dir = (int)(intptr_t)lv_event_get_user_data(e);
    set_slot(g_slot + dir);              /* clamps at USER1 / USER10 (no wrap) */
}

/* live preview of the value label (no persist/apply on every drag tick) */
static void band_cb(lv_event_t *e){
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    int v = lv_slider_get_value(lv_event_get_target(e));
    lv_obj_t *lbl = (i==NBAND) ? g_mval : (i>=0 && i<NBAND ? g_bval[i] : NULL);
    gain_text(lbl, v);
}
/* persist this control (to the current slot) + apply the whole curve when the finger lifts */
static void band_release_cb(lv_event_t *e){
    if(fw_peq_band_edit()){
        if(g_drag_slot < 0){ fprintf(stderr, "peq release: no drag armed\n"); return; }
        int band = (int)(intptr_t)lv_event_get_user_data(e);
        if(band >= 0 && band <= NBAND) peq_edit(band, 0);
        g_drag_slot = -1; return;
    }
    if(!fw_custom_peq_writable()){ ui_toast("Custom EQ: not on this firmware yet"); load_slot(g_slot); return; }
    /* Blocked edit: either a stock PARAMETRIC preset (which the 10-band graphic editor would flatten), or a
     * slot whose stock curve we FAILED to read (persisting the placeholder-flat would clobber it). Either
     * way, drop the edit and reload the real curve rather than destroy it. */
    if(!g_curve_known){
        ui_toast(g_slot_parametric ? "Advanced preset - edit it on the stock player" : "EQ read failed, try again");
        load_slot(g_slot); return;
    }
    /* apply first; persist the whole curve only once it actually reached the player, so a PEQ
     * write/select failure can't leave cfg/UI showing a band the audio engine never received.
     * Persisting every band (not just the touched one) captures a stock-derived slot in full on
     * its first edit, so the untouched bands keep their real values. */
    if(apply_now()) persist_slot(g_slot);
    else ui_toast("Couldn't apply EQ");
}

/* − removes the last band (resetting it to a transparent 0 dB stock band first when it is in use); + adds one back */
static void nb_cb(lv_event_t *e){
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    int dir = (int)(intptr_t)lv_event_get_user_data(e);
    if(g_peq_pending || g_drag_slot >= 0) return;
    if(!g_curve_known){
        ui_toast(tr(g_slot_parametric ? "Advanced preset - edit it on the stock player" : "EQ read failed, try again"));
        return;
    }
    int n = g_nb + (dir < 0 ? -1 : 1);
    if(n < 1 || n > NBAND) return;
    if(dir < 0 && band_active(&g_peq, g_nb - 1) &&
       peq_edit_ex(g_nb - 1, 0, FREQHZ[g_nb - 1], 70, 0) < 0) return;   /* the band could not be cleared: keep it */
    char k[24]; nb_key(k, sizeof k, g_slot); cfg_set_int(k, n);
    nb_resolve(&g_peq);
    if(dir > 0 && g_band[n - 1] && g_eq_scr){   /* bring the new band in only when the row overflows */
        lv_obj_update_layout(g_eq_scr);
        int32_t end = lv_obj_get_scroll_x(g_eq_scr) + lv_obj_get_scroll_right(g_eq_scr);   /* the row's last column at the right edge */
        if(end > 0) lv_obj_scroll_to_x(g_eq_scr, end, LV_ANIM_OFF);
    }
}
static lv_obj_t *nb_button(lv_obj_t *root, const char *sym, int dir, int x){
    lv_obj_t *b = lv_button_create(root);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, 34, 34); lv_obj_set_pos(b, x, 296);
    lv_obj_set_ext_click_area(b, 6);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, TC(SURFACE_PRESSED), LV_STATE_PRESSED);
    ui_on(b, nb_cb, LV_EVENT_CLICKED, (void *)(intptr_t)dir, "eqcustom.bands", UI_CORE);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, sym);
    lv_obj_set_style_text_font(l, TF(UI_14), 0);
    lv_obj_set_style_text_color(l, TC(TEXT_PRIMARY), 0);
    lv_obj_center(l);
    return b;
}
static void flat_cb(lv_event_t *e){
    if(lv_event_get_code(e)!=LV_EVENT_CLICKED) return;
    if(fw_peq_band_edit()){ peq_edit(0, 1); return; }
    if(!fw_custom_peq_writable()){ ui_toast("Custom EQ: not on this firmware yet"); return; }
    /* LV_ANIM_OFF so the slider VALUES are actually 0 when apply_now() reads them below - with
     * LV_ANIM_ON the sliders are still mid-animation and apply_now() would send the old/intermediate
     * curve to the player while cfg + labels already said 0. */
    for(int i=0;i<NBAND;i++){
        lv_slider_set_value(g_band[i], 0, LV_ANIM_OFF);
        if(g_bval[i]) lv_label_set_text(g_bval[i], "0");
    }
    lv_slider_set_value(g_master, 0, LV_ANIM_OFF);
    if(g_mval) lv_label_set_text(g_mval, "0");
    /* apply FIRST; persist the flat curve (to the current slot) only if it reached the player.
     * Flat is an explicit user choice, so it is allowed even after a failed read - and it makes the
     * slot's curve known again (flat), so a following band edit persists normally. */
    if(apply_now()){ persist_slot(g_slot); g_curve_known = 1; }
    else ui_toast("Couldn't apply EQ");
}

/* A held slider owns the finger: the row of bands may not scroll sideways under it (LVGL chains a vertical slider's
 * sideways drag to the row, so a slightly slanted pull moved the bands). The row scrolls again on release. */
static void row_scroll_lock(int on){
    if(!g_eq_scr) return;
    if(on) lv_obj_remove_flag(g_eq_scr, LV_OBJ_FLAG_SCROLLABLE); else lv_obj_add_flag(g_eq_scr, LV_OBJ_FLAG_SCROLLABLE);
}
static void band_press_cb(lv_event_t *e){ (void)e; g_drag_slot = g_slot; row_scroll_lock(1); }
static void band_unlock_cb(lv_event_t *e){ (void)e; row_scroll_lock(0); }
static void peq_delete_cb(lv_event_t *e){
    (void)e;
    if(g_peq_timer){ lv_timer_del(g_peq_timer); g_peq_timer = NULL; }
    g_peq_pending = 0; g_curve_known = 0; g_drag_slot = -1; g_slotlbl = NULL;
    g_pp = g_pp_fval = g_pp_qval = g_pp_gval = NULL; g_eq_root = NULL; g_nb_minus = g_nb_plus = g_eq_scr = g_nb_lbl = NULL;
    for(int i=0;i<NBAND;i++) g_flbl[i] = NULL;
}

/* ---- band panel (V2.57): tap a band's dB value or frequency label (or the preamp's). Gain in 0.1 dB steps,
 * frequency and Q; edits stay local until Done, which sends ONE command for the band (0678: gain + frequency + Q) or
 * the preamp (0630). A tap outside the card cancels. Holding - / + repeats, in 0.5 dB steps after about a second. */
static int g_pp_band, g_pp_freq, g_pp_q, g_pp_gain, g_pp_rep;
static void pp_close(void){ if(g_pp){ lv_obj_del(g_pp); g_pp = NULL; g_pp_fval = g_pp_qval = g_pp_gval = NULL; } }
static void pp_refresh(void){
    char b[24];
    if(g_pp_gval){
        int a = g_pp_gain < 0 ? -g_pp_gain : g_pp_gain;
        if(!g_pp_gain) snprintf(b, sizeof b, "0 dB");
        else snprintf(b, sizeof b, "%c%d.%d dB", g_pp_gain < 0 ? '-' : '+', a / 10, a % 10);
        lv_label_set_text(g_pp_gval, b);
    }
    if(g_pp_fval){ snprintf(b, sizeof b, "%d Hz", g_pp_freq); lv_label_set_text(g_pp_fval, b); }
    if(g_pp_qval){ int t = q_tenths(g_pp_q); snprintf(b, sizeof b, "%d.%d", t / 10, t % 10); lv_label_set_text(g_pp_qval, b); }
}
/* 1/12 octave a step; Q in 0.1 to 3, 0.5 above (the player keeps one decimal) */
static int freq_step(int f, int up){
    int nf = up ? (int)(((long)f * 10595 + 5000) / 10000) : (int)(((long)f * 10000 + 5297) / 10595);
    if(up && nf <= f) nf = f + 1;
    if(!up && nf >= f) nf = f - 1;
    return nf < MDB_PEQ_FREQ_MIN ? MDB_PEQ_FREQ_MIN : nf > MDB_PEQ_FREQ_MAX ? MDB_PEQ_FREQ_MAX : nf;
}
static int q_step(int q, int up){
    q = q_tenths(q) * 10;
    int ref = up ? q : q - 1, st = ref < 300 ? 10 : 50;
    int nq = up ? q + st : q - st;
    return nq < MDB_PEQ_Q100_MIN ? MDB_PEQ_Q100_MIN : nq > MDB_PEQ_Q100_MAX ? MDB_PEQ_Q100_MAX : nq;
}
enum { PP_G_DOWN, PP_G_UP, PP_F_DOWN, PP_F_UP, PP_Q_DOWN, PP_Q_UP, PP_RESET, PP_DONE, PP_CANCEL };
static void pp_cb(lv_event_t *e){
    lv_event_code_t c = lv_event_get_code(e);
    int what = (int)(intptr_t)lv_event_get_user_data(e);
    if(what == PP_CANCEL){   /* the scrim: only a tap on it, never one that bubbled up from the card */
        if(c == LV_EVENT_CLICKED && lv_event_get_target(e) == lv_event_get_current_target(e)) pp_close();
        return;
    }
    if(c == LV_EVENT_PRESSED){ g_pp_rep = 0; return; }
    if(c != LV_EVENT_SHORT_CLICKED && c != LV_EVENT_LONG_PRESSED_REPEAT) return;
    if(c == LV_EVENT_LONG_PRESSED_REPEAT){ if(what >= PP_RESET) return; g_pp_rep++; }
    int lim = 12 * gscale(), gst = g_pp_rep > 10 ? 5 : 1;   /* 0.1 dB, then 0.5 dB once a hold has run ~1 s */
    switch(what){
        case PP_G_DOWN: g_pp_gain -= gst; if(g_pp_gain < -lim) g_pp_gain = -lim; break;
        case PP_G_UP:   g_pp_gain += gst; if(g_pp_gain >  lim) g_pp_gain =  lim; break;
        case PP_F_DOWN: g_pp_freq = freq_step(g_pp_freq, 0); break;
        case PP_F_UP:   g_pp_freq = freq_step(g_pp_freq, 1); break;
        case PP_Q_DOWN: g_pp_q = q_step(g_pp_q, 0); break;
        case PP_Q_UP:   g_pp_q = q_step(g_pp_q, 1); break;
        case PP_RESET:  g_pp_gain = 0; if(g_pp_band < NBAND){ g_pp_freq = FREQHZ[g_pp_band]; g_pp_q = 70; } break;
        case PP_DONE: {
            int band = g_pp_band, f = g_pp_freq, q = g_pp_q, gn = g_pp_gain;
            pp_close();
            if(band == NBAND){ if(gn != g_peq.master) peq_edit_ex(NBAND, 0, -1, -1, gn); }
            else if(f != band_freq(&g_peq, band) || q_tenths(q) != q_tenths(band_q100(&g_peq, band)) || gn != g_peq.gains[band])
                peq_edit_ex(band, 0, f, q, gn);
            return;
        }
    }
    pp_refresh();
}
static lv_obj_t *pp_button(lv_obj_t *card, const char *text, int what, int w, int x, int y, int accent){
    lv_obj_t *b = lv_button_create(card);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, w, 40); lv_obj_set_pos(b, x, y);
    lv_obj_set_style_radius(b, 20, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, accent ? TC(ACCENT_PRIMARY) : TC(CONTROL_TRACK), 0);
    lv_obj_set_style_bg_color(b, TC(SURFACE_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, pp_cb, LV_EVENT_PRESSED, (void *)(intptr_t)what);
    lv_obj_add_event_cb(b, pp_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)what);
    lv_obj_add_event_cb(b, pp_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)what);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, tr(text));
    lv_obj_set_style_text_font(l, TF(UI_16), 0);
    lv_obj_set_style_text_color(l, accent ? TC(ON_ACCENT) : TC(TEXT_PRIMARY), 0);
    lv_obj_center(l);
    return b;
}
/* ---- typed entry: tap a value in the panel. Accepts "+2.5", "-3", "3,5", "270", "1.2k", "0.85"; an optional
 * unit (dB / Hz) is ignored. Values are rounded to the step the player stores: 0.1 dB, 1 Hz, 0.01 Q. ---------- */
enum { PP_TYPE_GAIN, PP_TYPE_FREQ, PP_TYPE_Q };
static int g_pp_typing, g_pp_typed;
/* number -> hundredths; *kilo set by a trailing k. 0 = not a number. */
static int parse_hundredths(const char *t, long *out, int *kilo){
    char b[24]; int n = 0;
    for(const char *p = t; *p && n < (int)sizeof b - 1; p++) if(*p != ' ') b[n++] = *p;
    b[n] = 0;
    *kilo = 0;
    while(n > 0 && ((b[n-1] | 32) == 'b' || (b[n-1] | 32) == 'd' || (b[n-1] | 32) == 'h' || (b[n-1] | 32) == 'z')) b[--n] = 0;
    if(n > 0 && (b[n-1] | 32) == 'k'){ *kilo = 1; b[--n] = 0; }
    const char *p = b; int neg = 0;
    if(*p == '+' || *p == '-'){ neg = *p == '-'; p++; }
    if(!(*p >= '0' && *p <= '9') && !((*p == '.' || *p == ',') && p[1] >= '0' && p[1] <= '9')) return 0;
    long v = 0; while(*p >= '0' && *p <= '9'){ if(v > 1000000) return 0; v = v * 10 + (*p++ - '0'); }
    v *= 1000;   /* thousandths, for rounding */
    if(*p == '.' || *p == ','){
        p++; long m = 100;
        while(*p >= '0' && *p <= '9'){ v += (*p++ - '0') * m; m /= 10; }
    }
    if(*p) return 0;
    v = (v + 5) / 10;   /* hundredths, rounded */
    *out = neg ? -v : v;
    return 1;
}
/* text -> the value of the field being typed; NULL ok, else why not */
static const char *pp_type_parse(const char *t, int *val){
    long v; int k;
    if(!t || !parse_hundredths(t, &v, &k)) return "Type a number";
    switch(g_pp_typing){
        case PP_TYPE_GAIN: {
            if(k) return "Type a number";
            long g = v >= 0 ? (v + 5) / 10 : -((-v + 5) / 10);   /* tenths of a dB */
            int lim = 12 * gscale();
            if(g < -lim || g > lim) return "Between -12 and +12 dB";
            *val = (int)g; return NULL;
        }
        case PP_TYPE_FREQ: {
            long f = k ? v * 10 : (v + 50) / 100;               /* Hz */
            if(v < 0 || f < MDB_PEQ_FREQ_MIN || f > MDB_PEQ_FREQ_MAX) return "Between 20 and 20000 Hz";
            *val = (int)f; return NULL;
        }
        default:
            if(!k && v >= 0) v = (v + 5) / 10 * 10;   /* one decimal, as the player keeps it */
            if(k || v < MDB_PEQ_Q100_MIN || v > MDB_PEQ_Q100_MAX) return "Q between 0.1 and 10";
            *val = (int)v; return NULL;
    }
}
static const char *pp_type_validate(const char *t){ return pp_type_parse(t, &g_pp_typed); }
static void pp_type_done(const char *t){
    int v;
    if(!g_pp || !t || pp_type_parse(t, &v)) return;   /* cancelled, or the panel went away */
    if(g_pp_typing == PP_TYPE_GAIN) g_pp_gain = v;
    else if(g_pp_typing == PP_TYPE_FREQ) g_pp_freq = v;
    else g_pp_q = v;
    pp_refresh();
}
static void pp_type_cb(lv_event_t *e){
    if(lv_event_get_code(e) != LV_EVENT_CLICKED || !g_pp) return;
    g_pp_typing = (int)(intptr_t)lv_event_get_user_data(e);
    char b[16]; const char *title;
    if(g_pp_typing == PP_TYPE_GAIN){
        int a = g_pp_gain < 0 ? -g_pp_gain : g_pp_gain;
        snprintf(b, sizeof b, "%s%d.%d", g_pp_gain < 0 ? "-" : "", a / 10, a % 10); title = "Gain (dB)";
    } else if(g_pp_typing == PP_TYPE_FREQ){ snprintf(b, sizeof b, "%d", g_pp_freq); title = "Frequency (Hz)"; }
    else { int t = q_tenths(g_pp_q); snprintf(b, sizeof b, "%d.%d", t / 10, t % 10); title = "Q"; }
    kbinput_numeric_next();
    kbinput_open_validated(tr(title), b, pp_type_done, pp_type_validate);
    kbinput_set_byte_limit(10);
}
/* one row: caption, then - value + ; the value itself opens typed entry */
static lv_obj_t *pp_row(lv_obj_t *card, const char *caption, int y, int down, int up){
    lv_obj_t *c = lv_label_create(card);
    lv_label_set_text(c, tr(caption));
    lv_obj_set_width(c, 62); lv_obj_set_pos(c, 16, y + 11);
    lv_obj_set_style_text_font(c, TF(UI_14), 0);
    lv_obj_set_style_text_color(c, TC(TEXT_MUTED), 0);
    pp_button(card, LV_SYMBOL_MINUS, down, 44, 74, y, 0);
    lv_obj_t *v = lv_label_create(card);
    lv_obj_set_width(v, 104); lv_obj_set_pos(v, 118, y + 8);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(v, TF(UI_20), 0);
    lv_obj_set_style_text_color(v, TC(TEXT_PRIMARY), 0);
    lv_obj_add_flag(v, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(v, 6);
    lv_obj_add_event_cb(v, pp_type_cb, LV_EVENT_CLICKED,
                        (void *)(intptr_t)(down == PP_G_DOWN ? PP_TYPE_GAIN : down == PP_F_DOWN ? PP_TYPE_FREQ : PP_TYPE_Q));
    pp_button(card, LV_SYMBOL_PLUS, up, 44, 222, y, 0);
    return v;
}
static void pp_open(int band){
    if(!fw_peq_band_edit()){ ui_toast(tr("Not on this firmware")); return; }
    if(g_peq_pending || g_drag_slot >= 0 || !g_eq_root) return;
    if(!g_curve_known){
        ui_toast(tr(g_slot_parametric ? "Advanced preset - edit it on the stock player" : "EQ read failed, try again"));
        return;
    }
    pp_close();
    int pre = band == NBAND;
    g_pp_band = band;
    g_pp_gain = pre ? g_peq.master : g_peq.gains[band];
    g_pp_freq = pre ? 0 : band_freq(&g_peq, band);
    g_pp_q = pre ? 0 : band_q100(&g_peq, band);   /* kept as stored; only a change rounds it to 0.1 */
    g_pp = lv_obj_create(g_eq_root);
    lv_obj_remove_style_all(g_pp);
    lv_obj_set_size(g_pp, 360, 360); lv_obj_set_pos(g_pp, 0, 0);
    lv_obj_set_style_bg_color(g_pp, TC(SCRIM), 0);
    lv_obj_set_style_bg_opa(g_pp, LV_OPA_70, 0);
    lv_obj_add_flag(g_pp, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_pp, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(g_pp, pp_cb, LV_EVENT_CLICKED, (void *)(intptr_t)PP_CANCEL);

    int rows = pre ? 1 : 3, h = 44 + rows * 48 + 56;   /* title, rows, Reset / Done */
    lv_obj_t *card = lv_obj_create(g_pp);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, 282, h); lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(card, 32, 0);
    lv_obj_set_style_bg_color(card, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);   /* a tap on the card never reaches the scrim's cancel */
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(card);
    char t[32];
    if(pre) snprintf(t, sizeof t, "%s", tr("Preamp"));
    else snprintf(t, sizeof t, "%s %d", tr("Band"), band + 1);
    lv_label_set_text(title, t);
    lv_obj_set_width(title, 282); lv_obj_set_pos(title, 0, 12);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(title, TF(UI_16), 0);
    lv_obj_set_style_text_color(title, TC(ACCENT_PRIMARY), 0);

    int y = 44;
    g_pp_gval = pp_row(card, "Gain", y, PP_G_DOWN, PP_G_UP); y += 48;
    if(!pre){
        g_pp_fval = pp_row(card, "Freq", y, PP_F_DOWN, PP_F_UP); y += 48;
        g_pp_qval = pp_row(card, "Q", y, PP_Q_DOWN, PP_Q_UP); y += 48;
    }
    pp_button(card, "Reset", PP_RESET, 110, 26, y + 6, 0);
    pp_button(card, "Done", PP_DONE, 110, 146, y + 6, 1);
    pp_refresh();
}
static void freq_tap_cb(lv_event_t *e){
    if(lv_event_get_code(e) == LV_EVENT_CLICKED) pp_open((int)(intptr_t)lv_event_get_user_data(e));
}

/* one EQ column: value label on top, vertical slider, freq label below. idx==NBAND = master.
 * Built inside the horizontal scroller. Slider starts at 0; load_slot() fills the real value. */
static int g_eq_drop;   /* px the header's filled title cap pushes everything down (0 for a plain title) */
static void make_col(lv_obj_t *parent, int idx, const char *flabel,
                     lv_obj_t **slot_slider, lv_obj_t **slot_val){
    lv_obj_t *col = lv_obj_create(parent);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, 42, 206 - g_eq_drop);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *val = lv_label_create(col);
    lv_obj_set_pos(val, 0, 0); lv_obj_set_width(val, 42);
    lv_obj_set_style_text_align(val, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(val, TF(UI_14), 0);
    lv_obj_set_style_text_color(val, TC(ACCENT_PRIMARY), 0);
    lv_label_set_text(val, "0");

    lv_obj_t *sl = lv_slider_create(col);
    lv_obj_set_size(sl, 16, 150 - g_eq_drop);
    lv_obj_set_ext_click_area(sl, 8);
    lv_obj_set_pos(sl, 13, 22);
    lv_slider_set_mode(sl, LV_SLIDER_MODE_SYMMETRICAL);   /* fill from 0 dB centre */
    lv_slider_set_range(sl, -12 * gscale(), 12 * gscale());   /* 0.1 dB steps on V2.57 */
    lv_slider_set_value(sl, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, TC(CONTROL_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, TC(ACCENT_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, TC(CONTROL_KNOB), LV_PART_KNOB);
    ui_on(sl, band_cb, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)idx, "eqcustom.band.value", UI_CORE);
    lv_obj_add_event_cb(sl, band_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(sl, band_unlock_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(sl, band_unlock_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(sl, band_release_cb, LV_EVENT_RELEASED, (void*)(intptr_t)idx);
    lv_obj_add_event_cb(sl, band_release_cb, LV_EVENT_PRESS_LOST, (void*)(intptr_t)idx);

    lv_obj_t *fl = lv_label_create(col);
    lv_obj_set_pos(fl, 0, 182 - g_eq_drop); lv_obj_set_width(fl, 42);
    lv_label_set_text(fl, flabel);
    lv_obj_set_style_text_align(fl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(fl, TF(UI_14), 0);
    lv_obj_set_style_text_color(fl, (idx==NBAND ? TC(TEXT_SECONDARY) : TC(TEXT_MUTED)), 0);
    if(idx < NBAND) g_flbl[idx] = fl;
    if(fw_peq_band_edit()){   /* the dB value and the frequency label open the band panel (exact dB, frequency, Q) */
        lv_obj_t *taps[] = { fl, val };
        for(int k = 0; k < 2; k++){
            lv_obj_add_flag(taps[k], LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_ext_click_area(taps[k], 10);
            ui_on(taps[k], freq_tap_cb, LV_EVENT_CLICKED, (void*)(intptr_t)idx, "eqcustom.band.params", UI_CORE);
        }
    }

    *slot_slider = sl;
    *slot_val = val;
}

/* View-only firmware: a slider looks unavailable, and a tap on its column says why. The slider stops taking the
 * touch, so the tap lands on the column; a drag still scrolls the row of bands (no tap is sent after a scroll). */
static void view_only_tap_cb(lv_event_t *e){
    if(lv_event_get_code(e) == LV_EVENT_CLICKED) ui_toast("Not on this firmware");
}
static void view_only_slider(lv_obj_t *sl){
    if(!sl) return;
    lv_obj_add_state(sl, LV_STATE_DISABLED);
    lv_obj_set_style_opa(sl, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_remove_flag(sl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *col = lv_obj_get_parent(sl);
    lv_obj_add_flag(col, LV_OBJ_FLAG_CLICKABLE);
    ui_on(col, view_only_tap_cb, LV_EVENT_CLICKED, NULL, "eqcustom.view_only", UI_CORE);
}

/* small "< USERn >" slot selector; two 44px-touch arrows around a centred label. */
static void make_slot_selector(lv_obj_t *root){
    lv_obj_t *sel = lv_obj_create(root);
    lv_obj_remove_style_all(sel);
    lv_obj_set_pos(sel, 70, 48 + g_eq_drop); lv_obj_set_size(sel, 220, 32);   /* its arrows clear the back chevron's column */
    lv_obj_clear_flag(sel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lb = lv_button_create(sel); lv_obj_remove_style_all(lb);
    lv_obj_set_size(lb, 40, 30); lv_obj_align(lb, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_ext_click_area(lb, 8);
    lv_obj_t *li = lv_label_create(lb); lv_label_set_text(li, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(li, TC(TEXT_PRIMARY), 0); lv_obj_center(li);
    ui_on(lb, slot_dir_cb, LV_EVENT_CLICKED, (void*)(intptr_t)-1, "eqcustom.slot_dir", UI_CORE);

    g_slotlbl = lv_label_create(sel);
    lv_obj_set_width(g_slotlbl, 136); lv_obj_align(g_slotlbl, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_long_mode(g_slotlbl, LV_LABEL_LONG_DOT);
    lv_obj_add_flag(g_slotlbl, LV_OBJ_FLAG_CLICKABLE);   /* tap the name to rename the slot */
    lv_obj_set_ext_click_area(g_slotlbl, 8);
    ui_on(g_slotlbl, rename_cb, LV_EVENT_CLICKED, NULL, "eqcustom.rename", UI_CORE);
    lv_obj_set_style_text_align(g_slotlbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(g_slotlbl, TF(UI_16), 0);
    lv_obj_set_style_text_color(g_slotlbl, TC(ACCENT_PRIMARY), 0);
    slot_label();

    lv_obj_t *rb = lv_button_create(sel); lv_obj_remove_style_all(rb);
    lv_obj_set_size(rb, 40, 30); lv_obj_align(rb, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_ext_click_area(rb, 8);
    lv_obj_t *ri = lv_label_create(rb); lv_label_set_text(ri, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_color(ri, TC(TEXT_PRIMARY), 0); lv_obj_center(ri);
    ui_on(rb, slot_dir_cb, LV_EVENT_CLICKED, (void*)(intptr_t)1, "eqcustom.slot_dir", UI_CORE);
}

/* Re-resolve the edited slot on every entry (display-only, no audio re-apply): if a USER slot is the
 * live preset, edit that one; else keep the last-edited slot. Without this the editor stays on the slot
 * it was BUILT with, so selecting a different USER slot via Tune/Settings would edit the wrong curve. */
void eqcustom_refresh(void){
    if(!g_slotlbl) return;   /* not built yet */
    pp_close();              /* a panel left open belongs to the curve shown before */
    eq_names_load();         /* a name may have changed elsewhere (another slot's rename, the stock UI) */
    int init = cfg_get_int("eq_slot", SLOT_MIN);
    int pre  = cfg_get_int("eq_preset", -1);
    if(pre >= SLOT_MIN && pre <= SLOT_MAX) init = pre;
    if(init < SLOT_MIN || init > SLOT_MAX) init = SLOT_MIN;
    if(fw_peq_band_edit()){ peq_cancel_drag(); peq_open(init); return; }
    if(!load_slot(init)) return;
    g_slot = init;
    cfg_set_int("eq_slot", g_slot);
    slot_label();
}

void eqcustom_create(lv_obj_t *root){
    g_eq_root = root;
    lv_obj_set_style_bg_color(root, TC(CANVAS), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);

    if(!fw_peq_band_edit()) migrate_legacy_user1();   /* carry a pre-slots Custom EQ curve into USER1 (one-time, non-destructive) */

    /* Resolve which slot to edit: if a USER slot is the live preset, edit that one; else fall
     * back to the editor's last-edited slot; default USER1. */
    int init = cfg_get_int("eq_slot", SLOT_MIN);
    int pre  = cfg_get_int("eq_preset", -1);
    if(pre >= SLOT_MIN && pre <= SLOT_MAX) init = pre;
    if(init < SLOT_MIN || init > SLOT_MAX) init = SLOT_MIN;
    g_slot = init;
    cfg_set_int("eq_slot", g_slot);

    lv_obj_t *title = ui_header(root, "Custom EQ");   /* shared standard header */
    /* the slot selector sits under the title as it does under Default's (whose title ends at y 56): a taller title
     * face moves it down by the difference, a filled title cap puts it below the cap; the sliders give up the room */
    g_eq_drop = 0;
    kit_pass(root);
    lv_obj_update_layout(root);
    if(title){
        lv_area_t a; lv_obj_get_coords(title, &a);
        g_eq_drop = a.y2 + 8 - 48;
        if(g_eq_drop < 0) g_eq_drop = 0;
    }

    eq_names_load();
    make_slot_selector(root);

    /* horizontally-scrollable row of EQ columns (master + 10 bands) */
    lv_obj_t *scr = lv_obj_create(root);
    lv_obj_remove_style_all(scr);
    /* exactly SIX columns wide (6 x 42 + 5 x 4 = 272, x 44..316): the next column is either fully in view or fully
     * hidden, never cut by the round glass - a full-width strip left the 7th column's label sliced by the rim ("1k"
     * read "1'"). x 44 still clears an edge back arrow; the label row (y ~262) is inside the circle across 44..316. */
    lv_obj_set_pos(scr, 44, 80 + g_eq_drop);
    lv_obj_set_size(scr, 272, 212 - g_eq_drop);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(scr, LV_DIR_HOR);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_column(scr, 4, 0);
    lv_obj_set_scroll_snap_x(scr, LV_SCROLL_SNAP_START);   /* scrolling stops on a whole column */

    g_eq_scr = scr;
    make_col(scr, NBAND, "MSTR", &g_master, &g_mval);    /* master first */
    for(int i=0;i<NBAND;i++)
        make_col(scr, i, FREQLBL[i], &g_band[i], &g_bval[i]);

    load_slot(g_slot);   /* construction is display-only (screens are built at startup); refresh handles entry */
    lv_obj_add_event_cb(root, peq_delete_cb, LV_EVENT_DELETE, NULL);

    if(fw_peq_band_edit()){   /* V2.57: no Flat; the band count sits between − and + */
        g_nb_lbl = lv_label_create(root);
        lv_obj_set_width(g_nb_lbl, 120); lv_obj_align(g_nb_lbl, LV_ALIGN_TOP_MID, 0, 304);
        lv_obj_set_style_text_align(g_nb_lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(g_nb_lbl, TF(UI_14), 0);
        lv_obj_set_style_text_color(g_nb_lbl, TC(TEXT_SECONDARY), 0);
        g_nb_minus = nb_button(root, LV_SYMBOL_MINUS, -1, 78);
        g_nb_plus  = nb_button(root, LV_SYMBOL_PLUS, 1, 248);
        nb_show();
        return;
    }
    lv_obj_t *flat = lv_button_create(root);
    lv_obj_remove_style_all(flat);
    lv_obj_set_size(flat, 120, 34); lv_obj_align(flat, LV_ALIGN_TOP_MID, 0, 296);
    lv_obj_set_ext_click_area(flat, 6);   /* 34px pill -> ~46px touch target */
    lv_obj_set_style_radius(flat, 17, 0);
    lv_obj_set_style_bg_color(flat, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(flat, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(flat, TC(SURFACE_PRESSED), LV_STATE_PRESSED);
    ui_on(flat, flat_cb, LV_EVENT_CLICKED, NULL, "eqcustom.flat", UI_CORE);
    lv_obj_t *fll=lv_label_create(flat); lv_label_set_text(fll, "Flat");
    lv_obj_set_style_text_font(fll, TF(UI_14), 0);
    lv_obj_set_style_text_color(fll, TC(TEXT_PRIMARY), 0); lv_obj_center(fll);
    if(!fw_custom_peq_writable()){
        /* View-only firmware: sliders and Flat are disabled (the slot arrows still browse curves), and the
         * Flat pill says why instead of offering a change the player would reject or repair. */
        for(int i=0;i<=NBAND;i++) view_only_slider(i < NBAND ? g_band[i] : g_master);
        lv_obj_set_width(flat, 196);   /* inside the round glass at this height (y 296..330), square corners too */
        lv_label_set_text(fll, "Not on this firmware");
        lv_obj_set_style_text_color(fll, TC(TEXT_MUTED), 0);
    }
}
