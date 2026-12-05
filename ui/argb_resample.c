/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* argb_resample.c - resize a BGRA picture once (see argb_resample.h). Pure: no LVGL, tested on the host. */
#include "argb_resample.h"
#include <stdlib.h>
#include <string.h>

/* area average over premultiplied colour (each output pixel covers a block of source pixels) */
static void shrink(const uint8_t *src, int sw, int sh, int sstride, uint8_t *out, int dw, int dh){
    for(int y = 0; y < dh; y++){
        int y0 = y * sh / dh, y1 = (y + 1) * sh / dh; if(y1 <= y0) y1 = y0 + 1;
        for(int x = 0; x < dw; x++){
            int x0 = x * sw / dw, x1 = (x + 1) * sw / dw; if(x1 <= x0) x1 = x0 + 1;
            uint32_t b = 0, g = 0, r = 0, a = 0, n = 0;
            for(int yy = y0; yy < y1; yy++) for(int xx = x0; xx < x1; xx++){
                const uint8_t *q = src + (size_t)yy * sstride + (size_t)xx * 4;
                b += (uint32_t)q[0] * q[3]; g += (uint32_t)q[1] * q[3]; r += (uint32_t)q[2] * q[3]; a += q[3]; n++;
            }
            uint8_t *o = out + ((size_t)y * dw + x) * 4;
            o[3] = (uint8_t)(a / n);
            if(a){ o[0] = (uint8_t)(b / a); o[1] = (uint8_t)(g / a); o[2] = (uint8_t)(r / a); }
            else o[0] = o[1] = o[2] = 0;
        }
    }
}

/* bilinear over premultiplied colour, pixel centres aligned; positions in 1/256 of a source pixel */
static void grow(const uint8_t *src, int sw, int sh, int sstride, uint8_t *out, int dw, int dh){
    for(int y = 0; y < dh; y++){
        int fy = (int)(((int64_t)(2 * y + 1) * sh * 256 / (2 * dh)) - 128);
        if(fy < 0) fy = 0;
        int y0 = fy >> 8, wy = fy & 255, y1 = y0 + 1 < sh ? y0 + 1 : y0;
        if(y0 >= sh){ y0 = y1 = sh - 1; wy = 0; }
        for(int x = 0; x < dw; x++){
            int fx = (int)(((int64_t)(2 * x + 1) * sw * 256 / (2 * dw)) - 128);
            if(fx < 0) fx = 0;
            int x0 = fx >> 8, wx = fx & 255, x1 = x0 + 1 < sw ? x0 + 1 : x0;
            if(x0 >= sw){ x0 = x1 = sw - 1; wx = 0; }
            const uint8_t *q[4] = {
                src + (size_t)y0 * sstride + (size_t)x0 * 4, src + (size_t)y0 * sstride + (size_t)x1 * 4,
                src + (size_t)y1 * sstride + (size_t)x0 * 4, src + (size_t)y1 * sstride + (size_t)x1 * 4 };
            uint32_t w[4] = { (uint32_t)(256 - wx) * (256 - wy), (uint32_t)wx * (256 - wy),
                              (uint32_t)(256 - wx) * wy, (uint32_t)wx * wy };
            uint64_t b = 0, g = 0, r = 0, a = 0;
            for(int i = 0; i < 4; i++){
                uint64_t wa = (uint64_t)w[i] * q[i][3];
                b += wa * q[i][0]; g += wa * q[i][1]; r += wa * q[i][2]; a += wa;
            }
            uint8_t *o = out + ((size_t)y * dw + x) * 4;
            o[3] = (uint8_t)((a + 32768) >> 16);
            if(a){ o[0] = (uint8_t)((b + a / 2) / a); o[1] = (uint8_t)((g + a / 2) / a); o[2] = (uint8_t)((r + a / 2) / a); }
            else o[0] = o[1] = o[2] = 0;
        }
    }
}

uint8_t *argb_resample(const uint8_t *src, int sw, int sh, int sstride, int dw, int dh){
    if(!src || sw < 1 || sh < 1 || dw < 1 || dh < 1 || sstride < sw * 4) return NULL;
    uint8_t *out = malloc((size_t)dw * dh * 4);
    if(!out) return NULL;
    if(dw == sw && dh == sh){
        for(int y = 0; y < sh; y++) memcpy(out + (size_t)y * dw * 4, src + (size_t)y * sstride, (size_t)sw * 4);
    } else if(dw <= sw && dh <= sh) shrink(src, sw, sh, sstride, out, dw, dh);
    else grow(src, sw, sh, sstride, out, dw, dh);
    return out;
}
