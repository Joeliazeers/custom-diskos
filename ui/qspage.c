/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "qspage.h"

int qs_page_cap(int transport){ return transport ? 5 : 6; }
int qs_total_cap(int transport, int paged){ return qs_page_cap(transport) * (paged ? 2 : 1); }
int qs_pages_needed(int n, int transport, int paged){ return (paged && n > qs_page_cap(transport)) ? 2 : 1; }
int qs_page_of(int idx, int transport){ return idx >= qs_page_cap(transport) ? 1 : 0; }
