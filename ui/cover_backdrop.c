/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* cover_backdrop.c - see cover_backdrop.h. */
#include "cover_backdrop.h"
#include "argb_resample.h"
#include <stdlib.h>

#define CB_SMALL 16        /* the blur: shrink to this, then grow back */
#define CB_BRIGHT 115      /* 45% of 256 */
#define CB_EDGE 113        /* falloff at the far corner: 0.44 of 256 (0.45 x 0.44 ~ 20%) */

uint8_t *cover_backdrop(const uint8_t *src, int sw, int sh, int sstride, int out_d){
    if(!src || out_d < 1) return NULL;
    uint8_t *small = argb_resample(src, sw, sh, sstride, CB_SMALL, CB_SMALL);
    if(!small) return NULL;
    uint8_t *out = argb_resample(small, CB_SMALL, CB_SMALL, CB_SMALL * 4, out_d, out_d);
    free(small);
    if(!out) return NULL;
    /* falloff linear in squared distance would band less but needs no sqrt either way: use distance^2, scaled so
     * the corner (r^2 = 2 * half^2) reaches CB_EDGE */
    int half = out_d / 2;
    int64_t rmax2 = 2LL * half * half;
    if(rmax2 < 1) rmax2 = 1;
    for(int y = 0; y < out_d; y++){
        int dy = y - half;
        for(int x = 0; x < out_d; x++){
            int dx = x - half;
            int64_t r2 = (int64_t)dx * dx + (int64_t)dy * dy;
            int fall = 256 - (int)((256 - CB_EDGE) * r2 / rmax2);   /* 256 at the centre, CB_EDGE at the corners */
            int k = CB_BRIGHT * fall;                                 /* in 1/65536 */
            uint8_t *q = out + ((size_t)y * out_d + x) * 4;
            /* the source may have transparent pixels: compose over black so the backdrop is opaque */
            int a = q[3];
            for(int c = 0; c < 3; c++) q[c] = (uint8_t)((q[c] * a / 255) * k >> 16);
            q[3] = 255;
        }
    }
    return out;
}
