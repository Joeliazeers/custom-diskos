# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
# Off-device host tests for diskOS pure-logic modules (arch#5 harness).
# Native x86-64 build with sanitizers + CFG_* paths pointed at a temp dir. Does NOT touch the
# device build (separate dir, separate Makefile). Run: make -C tests run
CC ?= cc
CFLAGS := -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
TDIR := /tmp/diskos_cfgtest
DEFS := -DCFG_PATH='"$(TDIR)/diskos.conf"' -DCFG_DIR='"$(TDIR)"' \
        -DLEGACY_CONF='"$(TDIR)/nolegacy1"' -DLEGACY_SWIPE='"$(TDIR)/nolegacy2"'

config_test: ../config.c config_test.c ../config.h
	$(CC) $(CFLAGS) $(DEFS) -I.. ../config.c config_test.c -o $@

playstate_test: ../playstate.c playstate_test.c ../playstate.h
	$(CC) $(CFLAGS) -I.. ../playstate.c playstate_test.c -o $@

argb_resample_test: ../argb_resample.c argb_resample_test.c ../argb_resample.h
	$(CC) $(CFLAGS) -I.. ../argb_resample.c argb_resample_test.c -o $@

np_time_test: ../np_time.c np_time_test.c ../np_time.h
	$(CC) $(CFLAGS) -I.. ../np_time.c np_time_test.c -o $@

volcap_test: ../volcap.c volcap_test.c ../volcap.h
	$(CC) $(CFLAGS) -I.. ../volcap.c volcap_test.c -o $@

qspage_test: ../qspage.c qspage_test.c ../qspage.h
	$(CC) $(CFLAGS) -I.. ../qspage.c qspage_test.c -o $@

dacinfo_test: ../dacinfo.c dacinfo_test.c ../dacinfo.h
	$(CC) $(CFLAGS) -I.. ../dacinfo.c dacinfo_test.c -o $@

btmedia_test: ../btmedia.c btmedia_test.c ../btmedia.h
	$(CC) $(CFLAGS) -I.. ../btmedia.c btmedia_test.c -o $@

addedsort_test: ../addedsort.c addedsort_test.c ../addedsort.h
	$(CC) $(CFLAGS) -I.. ../addedsort.c addedsort_test.c -o $@

plcover_test: ../plcover.c plcover_test.c ../plcover.h
	$(CC) $(CFLAGS) -I.. ../plcover.c plcover_test.c -o $@

netharden_test: ../netharden.c netharden_test.c ../netharden.h
	$(CC) $(CFLAGS) -pthread -I.. ../netharden.c netharden_test.c -o $@

addedload_test: ../addedload.c ../addedsort.c addedload_test.c ../addedload.h
	$(CC) $(CFLAGS) -pthread -I.. ../addedload.c ../addedsort.c addedload_test.c -o $@

artbind_test: ../artbind.c artbind_test.c ../artbind.h
	$(CC) $(CFLAGS) -pthread -I.. ../artbind.c artbind_test.c -o $@

cthumbcache_test: ../cthumbcache.c cthumbcache_test.c ../cthumbcache.h
	$(CC) $(CFLAGS) -I.. ../cthumbcache.c cthumbcache_test.c -o $@

stocktile_test: ../stock_tile_playlist.c stocktile_test.c ../stock_tile_playlist.h
	$(CC) $(CFLAGS) -I.. ../stock_tile_playlist.c stocktile_test.c -o $@

cover_backdrop_test: ../cover_backdrop.c ../argb_resample.c cover_backdrop_test.c ../cover_backdrop.h
	$(CC) $(CFLAGS) -I.. ../cover_backdrop.c ../argb_resample.c cover_backdrop_test.c -o $@

lyrline_test: ../lyrline.c lyrline_test.c ../lyrline.h ../lrc.h
	$(CC) $(CFLAGS) -I.. ../lyrline.c lyrline_test.c -o $@

genbox_test: ../genbox.c genbox_test.c ../genbox.h
	$(CC) $(CFLAGS) -I.. ../genbox.c genbox_test.c -o $@

plmatch_test: ../plmatch.c plmatch_test.c ../plmatch.h
	$(CC) $(CFLAGS) -I.. ../plmatch.c plmatch_test.c -o $@

.PHONY: run clean
run: config_test playstate_test argb_resample_test np_time_test volcap_test cover_backdrop_test lyrline_test genbox_test plmatch_test qspage_test dacinfo_test btmedia_test addedsort_test plcover_test cthumbcache_test stocktile_test netharden_test addedload_test artbind_test
	./config_test
	@echo "--- playstate ---"
	./playstate_test
	@echo "--- argb_resample ---"
	./argb_resample_test
	@echo "--- np_time ---"
	./np_time_test
	@echo "--- volcap ---"
	./volcap_test
	@echo "--- cover_backdrop ---"
	./cover_backdrop_test
	@echo "--- lyrline ---"
	./lyrline_test
	@echo "--- genbox ---"
	./genbox_test
	@echo "--- plmatch ---"
	./plmatch_test
	@echo "--- qspage ---"
	./qspage_test
	@echo "--- dacinfo ---"
	./dacinfo_test
	@echo "--- btmedia ---"
	./btmedia_test
	@echo "--- addedsort ---"
	./addedsort_test
	@echo "--- netharden ---"
	./netharden_test
	@echo "--- addedload ---"
	./addedload_test
	@echo "--- artbind ---"
	./artbind_test
	@echo "--- plcover ---"
	./plcover_test
	@echo "--- cthumbcache ---"
	./cthumbcache_test
	@echo "--- stocktile ---"
	./stocktile_test

clean:
	rm -f config_test playstate_test argb_resample_test np_time_test volcap_test cover_backdrop_test lyrline_test genbox_test plmatch_test qspage_test dacinfo_test btmedia_test addedsort_test plcover_test cthumbcache_test stocktile_test netharden_test addedload_test artbind_test
