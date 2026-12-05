/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for volcap.c: the user's Max Volume caps every level diskOS sets. */
#include <stdio.h>
#include "volcap.h"

static int fails;
#define EQ(got, want, what) do{ int g_ = (got), w_ = (want); if(g_ != w_){ printf("[FAIL] %s: got %d, want %d\n", what, g_, w_); fails++; } else printf("[PASS] %s\n", what); }while(0)

int main(void){
    EQ(vol_cap(90),   90,  "cap follows a set Max Volume");
    EQ(vol_cap(120),  120, "cap at the device maximum");
    EQ(vol_cap(200),  120, "cap never above the device maximum");
    EQ(vol_cap(3),    10,  "cap never below the setting's minimum (10)");
    EQ(vol_cap(-1),   120, "unset Max Volume means the device maximum");
    EQ(vol_clamp(100, 90), 90, "a level above the cap is cut to the cap");
    EQ(vol_clamp(49, 90),  49, "a level under the cap is kept");
    EQ(vol_clamp(-5, 90),  0,  "a negative level is 0");
    printf("\n%s\n", fails ? "FAILED" : "8/8 passed");
    return fails ? 1 : 0;
}
