/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* volcap.h - the user's Max Volume as a cap on every level diskOS sets. Pure, tested on the host. */
#ifndef VOLCAP_H
#define VOLCAP_H

#define VOLCAP_DEVICE_MAX 120   /* the player's 0..120 scale (VOL_MAX in ipc.h) */
#define VOLCAP_SETTING_MIN 10   /* Settings > Audio > Max Volume's lowest step */

/* The cap from the Max Volume setting: unset (< 0) is the device maximum; otherwise kept within 10..120. */
int vol_cap(int max_vol_setting);
/* A level within 0..cap. */
int vol_clamp(int vol, int cap);

#endif
