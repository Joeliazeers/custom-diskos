/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* volcap.c - see volcap.h. The player caps its own volume keys at MAX_VOL, but not an absolute level sent with
 * 0715 (measured on V2.57: MAX_VOL 90, then 0715 100 -> VOLUME 100), so diskOS caps what it sends itself. */
#include "volcap.h"

int vol_cap(int max_vol_setting){
    if(max_vol_setting < 0) return VOLCAP_DEVICE_MAX;
    if(max_vol_setting < VOLCAP_SETTING_MIN) return VOLCAP_SETTING_MIN;
    if(max_vol_setting > VOLCAP_DEVICE_MAX) return VOLCAP_DEVICE_MAX;
    return max_vol_setting;
}
int vol_clamp(int vol, int cap){
    if(vol < 0) return 0;
    return vol > cap ? cap : vol;
}
