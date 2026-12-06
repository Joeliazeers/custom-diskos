/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* dacinfo.h - the logic behind the Stock USB DAC screen: ring fill, rate line, ALSA stream scan, mode rule. Tested on the host. */
#ifndef DACINFO_H
#define DACINFO_H
#include <stddef.h>

/* Ring fill 0..1000 for volume vol against the cap (the Max Volume setting): vol <= 0 or cap <= 0 gives 0, vol >= cap gives 1000. */
int dac_ring_permille(int vol, int cap);
/* "96 kHz · 2 ch", "44.1 kHz · 2 ch", "352.8 kHz": whole kHz without a decimal, else one decimal. hz <= 0 gives "" (never a
 * guess); ch <= 0 drops the channel part. out is always terminated; a NULL or zero-size out is ignored. */
void dac_rate_text(char *out, size_t cap, int hz, int ch);
/* Parse the kernel's hw_params text. 1 only when the stream is not "closed" and a "rate:" was read; ch stays 0 when absent. */
int dac_parse_hw_params(const char *text, int *hz, int *ch);
/* Walk root/card*\/pcm*c/sub*\/hw_params (capture streams only, never pcm*p): 1 and the values of the first running one. */
int dac_scan_asound(const char *root, int *hz, int *ch);
/* The DAC screen is wanted when the real gadget state says USB DAC (mode 1) or the hidden test key forces it. */
int dac_mode_wanted(int detected_mode, int forced);

#endif
