/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* argb_resample.h - resize a BGRA picture (4 bytes a pixel, straight alpha) once, off the draw path. */
#ifndef ARGB_RESAMPLE_H
#define ARGB_RESAMPLE_H
#include <stdint.h>

/* A new dw x dh copy of src (sw x sh, sstride bytes a row), malloc'd, stride dw*4; NULL on bad arguments or no
 * memory. Shrinking averages each covered area, growing is bilinear; both weigh colour by alpha, so a transparent
 * edge leaves no dark fringe. */
uint8_t *argb_resample(const uint8_t *src, int sw, int sh, int sstride, int dw, int dh);

#endif
