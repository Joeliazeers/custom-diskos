# Stock Playlists (Home tile, cover grid, richer playlist page) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In the Stock theme, add a Playlists tile to Home, show the playlist list as a 2-column cover grid, and give the playlist page round keys and rows with cover, duration and a now-playing mark.

**Architecture:** Two small pure modules (`plcover`: which covers a playlist shows; `cthumbcache`: a bounded cover cache/queue state machine) carry the logic and have host tests. A device-only loader (`cthumb`) decodes small covers on one worker thread through the existing `artcache_resolve_cover` path into that cache. A new Stock-only kit flag `playlist_cards` switches `library.c` to a new `playlistgrid.c` for `VIEW_PLAYLISTS` and switches `playlistview.c` to the new keys and rows. Rows and cards always ask the cache for the cover of their *current* song, so a recycled row can never show another song's cover.

**Tech Stack:** C, LVGL 9.2 (software renderer, 360 x 360 round), SQLite, pthreads, host tests in `ui/tests`, the diskos-emu emulator, Python 3 + PIL for the one-off picture generator.

**Spec:** `docs/superpowers/specs/2026-12-07-stock-playlists-design.md` (approved 2026-12-07). The drawn tile is `docs/superpowers/specs/2026-12-07-stock-playlists-assets/playlist_p.png`.

## Global Constraints

- LVGL 9.2 software renderer on MIPS, 360 x 360 round panel. Colours through `TC(...)`, fonts through `TF(...)` (`make -C ui check-theme` must pass).
- The grid and the new playlist page are Stock-only, switched by a new kit flag (like `fav_is_addpl`). The default and other themes keep today's Playlists list, playlist page and Home.
- Covers come from the existing art pipeline (`artcache_resolve_cover`, 148 px cover per track, cached). Do not add a second cache or decoder.
- Row, card and page layouts: cards 100 px at x 68 and x 192; name 16 px under the card; page rows 50 px with a 42 px cover; round keys 46 px.
- Covers are requested only for rows or cards inside the viewport plus one row either side, and dropped when they scroll away. Never decode on the UI thread.
- Pure logic gets host tests in `ui/tests` (`make -C ui/tests run`). Deploying to the DISC needs the owner's explicit OK each time.
- Commit trailer: `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Work on the `feature/stock-theme` branch.

## Review Focus

1. **A cover arriving for a recycled row/card** shows another song's cover. Pinned by Task 2 (cache keyed by path and size only) and Task 6/7 (every bind asks `cthumb_get` for its own path).
2. **A song whose cover cannot be read, or a path no longer in the library**: a placeholder, and no retry storm every tick. Pinned by Task 2 (`FAILED` is remembered until evicted).
3. **An empty playlist**: grid card shows the glyph, Play and Shuffle are disabled, "+" and the menu still work. Pinned by Task 1 (`PLCOVER_NONE`) and Task 7.
4. **A very long playlist (up to 8192 songs)**: covers only for the visible window, stale requests dropped on scroll and on leaving. Pinned by Task 1 (`plcover_window`) and Task 2 (`ctc_drop_stale_pending`).
5. **A playlist with 1, 2 or 3 albums, or the same song twice**: the right layout, no duplicate decode. Pinned by Task 1 (`plcover_pick`, `plcover_layout`).

---

### Task 1: `plcover`: which covers a playlist shows

**Files:**
- Create: `ui/plcover.h`, `ui/plcover.c`, `ui/tests/plcover_test.c`
- Modify: `ui/Makefile` (add `$(APP)/plcover.c` to `APP_SRCS`), `ui/tests/Makefile` (a `plcover_test` rule, add it to `run` and `clean`), `ui/.gitignore` (`tests/plcover_test`)

**Interfaces:**
- Produces:
  - `#define PLCOVER_MAX 4`
  - `typedef struct { const char *album; const char *path; } plcover_song_t;`
  - `int plcover_pick(const plcover_song_t *s, int n, int out[PLCOVER_MAX]);` indices of the first song of each distinct album, in order, at most 4; a song whose album is NULL or "" counts as its own album; a repeated path is skipped; returns the count.
  - `typedef enum { PLCOVER_NONE = 0, PLCOVER_WHOLE = 1, PLCOVER_QUAD = 4 } plcover_layout_t;`
  - `plcover_layout_t plcover_layout(int found, int quad[PLCOVER_MAX]);` 0 found: NONE; 1: WHOLE (`quad[0] = 0`); 2 to 4: QUAD with `quad[q] = q % found`.
  - `int plcover_window(int first, int last, int total, int slack, int *lo, int *hi);` rows needing covers: `first - slack .. last + slack` clamped to `[0, total-1]`; returns the count, 0 when `total <= 0` or `first > last`.
  - `void plcover_dur_text(int dur_ms, char *out, int cap);` the row's duration as `m:ss` (rounded to the nearest second, minutes not capped at 59); empty string when `dur_ms <= 0`.

- [ ] **Step 1: Write `ui/tests/plcover_test.c`** with these cases (plain `main`, `CHECK` macro as in `tests/addedsort_test.c`):
  - `pick`: songs A/p1, A/p2, B/p3, C/p4, D/p5, E/p6 give 4 and `{0,2,3,4}`; A/p1, A/p2 give 1 and `{0}`; `""`/p1, `""`/p2, NULL/p3 give 3; `""`/p1, `""`/p1 give 1; n = 0 gives 0.
  - `layout`: found 0 is NONE; 1 is WHOLE; 2 gives QUAD `{0,1,0,1}`; 3 gives `{0,1,2,0}`; 4 gives `{0,1,2,3}`.
  - `window`: (5,8,100,1) gives 6 with lo 4, hi 9; (0,3,100,1) gives lo 0, hi 4; (98,99,100,1) gives lo 97, hi 99; total 0 gives 0; first > last gives 0.
  - `dur_text`: 204471 gives "3:24"; 59500 gives "1:00"; 5000 gives "0:05"; 3600000 gives "60:00"; 0 and -1 give ""; a 3-byte buffer is cut safely and stays NUL-terminated.
- [ ] **Step 2: Wire the tests Makefile and run** `make -C ui/tests plcover_test`. Expected: build fails (`plcover.c` missing).
- [ ] **Step 3: Implement** the four declarations above in `plcover.h`/`plcover.c` (pure C, no LVGL, no SQLite).
- [ ] **Step 4: Run** `make -C ui/tests run`. Expected: `plcover_test: all passed` and the whole suite green.
- [ ] **Step 5: Commit** `plcover: choose and tile a playlist's covers, and the viewport window`.

### Task 2: `cthumbcache`: the bounded cover cache state machine

**Files:**
- Create: `ui/cthumbcache.h`, `ui/cthumbcache.c`, `ui/tests/cthumbcache_test.c`
- Modify: `ui/Makefile`, `ui/tests/Makefile`, `ui/.gitignore` (as in Task 1)

**Interfaces:**
- Produces (pure C; the pixels live in the caller's parallel array indexed by slot):
  - `typedef enum { CTC_FREE = 0, CTC_PENDING, CTC_READY, CTC_FAILED } ctc_state_t;`
  - `typedef struct { uint64_t key; ctc_state_t st; unsigned used_frame, seq; } ctc_entry_t;`
  - `typedef struct { ctc_entry_t *e; int n; unsigned frame, seq; } ctc_t;`
  - `uint64_t ctc_key(const char *path, int px);` 64-bit FNV-1a of the path, mixed with `px`.
  - `void ctc_init(ctc_t *c, ctc_entry_t *storage, int n);`
  - `void ctc_new_frame(ctc_t *c);` entries touched after this call are "used this frame".
  - `int ctc_lookup(ctc_t *c, uint64_t key, ctc_state_t *st);` slot or -1; marks it used this frame.
  - `int ctc_reserve(ctc_t *c, uint64_t key, int *evicted);` an existing key returns its slot (no duplicate); otherwise adds a PENDING entry, evicting the least recently used entry not used this frame (`*evicted` = that slot, else -1); returns -1 when every slot is used this frame.
  - `void ctc_finish(ctc_t *c, int slot, int ok);` PENDING becomes READY or FAILED.
  - `int ctc_next_pending(ctc_t *c);` the PENDING slot touched most recently, or -1.
  - `int ctc_drop_stale_pending(ctc_t *c);` frees PENDING entries not used this frame; returns how many.

- [ ] **Step 1: Write `ui/tests/cthumbcache_test.c`**: `key` differs by path and by `px`, equal for equal input; `reserve` then `lookup` returns PENDING, and a second `reserve` of the same key returns the same slot; `finish(ok=0)` makes `lookup` return FAILED and a later `lookup` keeps it FAILED (no re-reserve needed); with 3 slots filled in frame 1, then `new_frame`, `lookup` of A and C, `reserve` of D evicts B and reports B's slot; when all slots were used this frame `reserve` returns -1; `next_pending` returns the most recently touched PENDING slot; `drop_stale_pending` frees only those not touched this frame.
- [ ] **Step 2: Run** `make -C ui/tests cthumbcache_test`. Expected: build fails (no implementation).
- [ ] **Step 3: Implement** in `cthumbcache.c`. Each touch sets `used_frame = c->frame` and `seq = ++c->seq`; eviction picks the smallest `seq` among entries whose `used_frame != c->frame`.
- [ ] **Step 4: Run** `make -C ui/tests run`. Expected: `cthumbcache_test: all passed`, suite green.
- [ ] **Step 5: Commit** `cthumbcache: a bounded cover cache and request queue state machine`.

### Task 3: `cthumb`: the device cover loader

**Files:**
- Create: `ui/cthumb.h`, `ui/cthumb.c`
- Modify: `ui/Makefile` (`$(APP)/cthumb.c`), `tools/diskos-emu/build.sh` (add `cthumb.c` to the files that get `#define DISKOS_RX_SEAM 1` prepended)

**Interfaces:**
- Consumes: `ctc_*` (Task 2); `artcache_resolve_cover(track, cover, thumb, bg, 3, token, NULL, &proof)`, `artcache_resolution_current`, `ui_decode_lock/unlock`, `ui_decode_speculative(&token)`, `sd_io_begin/end/generation`, `ipc_library_epoch` exactly as `albumwall.c`'s `aw_worker` uses them.
- Produces:
  - `const lv_image_dsc_t *cthumb_get(const char *path, int px);` the cached image (RGB565, `px` x `px`, valid until `cthumb_cancel()` or until it is evicted in a later frame) or NULL while pending, failed or when `path` is empty; never blocks; on a miss it queues a request. `px` is 42 or 50.
  - `void cthumb_frame(void);` call once at the start of each refresh pass; what is touched after it is protected from eviction.
  - `void cthumb_set_ready_cb(void (*cb)(void));` called from an LVGL timer on the UI thread when at least one image arrived.
  - `void cthumb_cancel(void);` leaving a screen: drops requests not touched this frame, tells the worker to skip them, and returns without freeing images still on screen.

- [ ] **Step 1: Implement** a 48-slot cache (`ctc_entry_t` array plus a parallel array of pixel buffers), one worker thread started on first use, a mutex/cond handoff, and a 150 ms LVGL poll timer that is paused when nothing is pending. The worker takes `ctc_next_pending`, decodes the track's 148 px cover into private `/tmp/cthumb-*.bmp` files (copy the guard sequence from `aw_worker`: media and library generation, `artcache_resolution_current`), reads the 24-bit BMP, box-downscales to `px` x `px` RGB565, then `ctc_finish`. A pixel buffer evicted by `ctc_reserve` is freed on the UI thread.
- [ ] **Step 2: Add the emulator seam**: under `#if defined(DISKOS_HOST) || defined(DISKOS_RX_SEAM)`, when `cfg_get_int("cthumb_fake", 0)` is non-zero the worker skips decoding and fills the buffer with a flat colour taken from the key, so layouts can be inspected without real covers.
- [ ] **Step 3: Build the emulator**: `cd ~/code/project/disc-firmware && bash tools/diskos-emu/build.sh`. Expected: builds, no new warnings from `cthumb.c`.
- [ ] **Step 4: Run** `make -C ui/tests run` and `make -C ui check-theme`. Expected: green.
- [ ] **Step 5: Commit** `cthumb: a bounded, cancellable small-cover loader on the existing art pipeline`.

### Task 4: Kit flag and the playlist database reads

**Files:**
- Modify: `ui/theme_kit.h`, `ui/theme_kit_stock.c`, `ui/musicdb.h`, `ui/musicdb.c`

**Interfaces:**
- Consumes: `plcover_pick` (Task 1).
- Produces:
  - `int playlist_cards;` in `theme_kit_t` (1 = the Playlists grid and the new playlist page), set to 1 in the Stock kit only.
  - `int mdb_playlist_cover_paths(long pid, char out[PLCOVER_MAX][TRACK_PATH_MAX]);` reads up to 64 rows (`PATH`, `ALBUM`) of `CUSTOM_PLAYLIST` in play order for `pid`, runs `plcover_pick`, copies the picked paths; returns the count (0 for an empty or unreadable playlist).
  - `int mdb_playlist_path(long pid, long long occurrence, char *out, int cap);` the `PATH` of one `CUSTOM_PLAYLIST` row (`PLAYLIST_ID = pid AND ID = occurrence`); 1 found, 0 absent.

- [ ] **Step 1: Add the flag** with a comment like its neighbours, and set it in the Stock kit initialiser (`.id = "stock"`).
- [ ] **Step 2: Implement both reads** next to `mdb_playlist_display` in `musicdb.c`, on the UI thread, with `colt`/`snprintf` like the neighbours.
- [ ] **Step 3: Run** `make -C ui/tests run` and `make -C ui check-theme`. Expected: green; `grep -n playlist_cards ui/*.c ui/*.h` shows only the Stock kit setting it.
- [ ] **Step 4: Commit** `Stock kit flag playlist_cards and the two playlist path reads`.

### Task 5: Home tile "Playlists"

**Files:**
- Create: `tools/png2bgra.py`, `ui/stock_tile_playlist.c` (generated), `ui/stock_tile_playlist.h`, `ui/tests/stocktile_test.c`
- Modify: `ui/theme_kit_stock.c`, `ui/library.c`, `ui/library.h`, `ui/Makefile`, `ui/tests/Makefile`, `ui/.gitignore`

**Interfaces:**
- Produces:
  - `extern const unsigned char stock_tile_playlist_px[]; #define STOCK_TILE_PLAYLIST_W 146` and `_H 143`, straight-alpha BGRA, `w * h * 4` bytes, generated from `docs/superpowers/specs/2026-12-07-stock-playlists-assets/playlist_p.png` by `python3 tools/png2bgra.py <png> ui/stock_tile_playlist.c ui/stock_tile_playlist.h`.
  - `void library_open_playlists(void);` in `library.h`/`library.c`: sets the view to `VIEW_PLAYLISTS` with `g_deeplink = 1` (as `library_open_album` does for albums).

- [ ] **Step 1: Write `ui/tests/stocktile_test.c`**: the array has exactly `W * H * 4` bytes (use `sizeof`), pixel (0,0) has alpha 0 (transparent corner), and a pixel inside the front square near (60,100) has alpha 255.
- [ ] **Step 2: Run** `make -C ui/tests stocktile_test`. Expected: build fails (files missing).
- [ ] **Step 3: Write the generator and run it**; add the two generated files; rerun the test. Expected: `stocktile_test: all passed`.
- [ ] **Step 4: Back from a deep-linked Playlists view.** In `library_back()` add, beside the artists case: when `g_deeplink && g_view == VIEW_PLAYLISTS`, clear `g_deeplink`, set `g_view = VIEW_MENU`, `place_forget()`, `library_reload()` and `return 0` so the caller leaves Library for Home.
- [ ] **Step 5: The tile.** In `theme_kit_stock.c` add `IMG_PLAYLISTS` before `IMG_COUNT` with no file path: `stock_img()` points `dsc.data` at `stock_tile_playlist_px` (never freed) for it. In `stock_home` add, between Category and Settings, `car_dress(car_new(car_playlists_cb, NULL, "home.playlists"), IMG_PLAYLISTS, tr("Playlists"), LV_SYMBOL_LIST)`, where `car_playlists_cb` calls `library_open_playlists(); screen_show(SCR_LIBRARY);`. The page dots follow `g_car_n` already.
- [ ] **Step 6: Verify in the emulator** (`bash tools/diskos-emu/build.sh && bash tools/diskos-emu/restart.sh`, then `curl localhost:8081/swipe...` and `/frame`): six dots; the centred Playlists tile is the same size and style as Category's; a tap opens the Playlists list; Back from it returns to Home; with another theme selected Home has no such tile.
- [ ] **Step 7: Run** `make -C ui/tests run` and `make -C ui check-theme`; **commit** `Stock Home: a Playlists tile that opens the playlist list`.

### Task 6: The Playlists cover grid

**Files:**
- Create: `ui/playlistgrid.h`, `ui/playlistgrid.c`
- Modify: `ui/library.c`, `ui/Makefile`

**Interfaces:**
- Consumes: `cthumb_get/frame/cancel/set_ready_cb` (Task 3), `plcover_layout/window` (Task 1), `mdb_playlist_cover_paths` (Task 4), `row_pool_*` (`rowpool.h`).
- Produces:
  - `typedef struct { void (*open)(long pid, const char *name); void (*create)(void); } plgrid_actions_t;`
  - `lv_obj_t *plgrid_create(lv_obj_t *parent);` a hidden vertical scroller, 360 wide, below the title.
  - `void plgrid_show(const long *ids, const char (*names)[MDB_STR], int n, const plgrid_actions_t *act);` shows the grid for `n` playlists plus the "+" card as the last card; keeps the scroll position when the id list is unchanged.
  - `void plgrid_hide(void);` and `lv_obj_t *plgrid_scroller(void);` (NULL unless shown).

- [ ] **Step 1: Build the grid** as a `row_pool_t` of grid rows (height 140, gap 8), each pooled row holding two cards (100 px picture area, name label 16 px with `LV_LABEL_LONG_DOT`, x 68 and 192). A card's picture area holds one whole-cover image or four quadrant images; its layout comes from `mdb_playlist_cover_paths` + `plcover_layout`. The "+" card is a dashed-outline card in the Stock accent colour. A card with no cover shows a dark rounded square with `LV_SYMBOL_LIST`. Every bind calls `cthumb_get(path, 50)` for its own paths; an arriving cover triggers `row_pool_update` through `cthumb_set_ready_cb`.
- [ ] **Step 2: Per pass** call `cthumb_frame()` first, then only ask for covers inside `plcover_window(first, last, rows, 1, ...)`; call `cthumb_cancel()` from `plgrid_hide()`.
- [ ] **Step 3: Wire `library.c`.** At the top of `library_reload_read` call `plgrid_hide()`; in the `VIEW_PLAYLISTS` branch, after `g_plids/g_plnames` are filled, if `theme_kit()->playlist_cards`: hide `g_list`, call `plgrid_show(g_plids, g_plnames, n, &actions)` (`open` = `plview_open`, `create` = the existing `pl_new_cb` flow) and return instead of `fill_start`; otherwise unhide `g_list`. `library_scroller()` returns `plgrid_scroller()` while the grid is shown.
- [ ] **Step 4: Verify in the emulator with `cthumb_fake=1`** (set it in `/work/rootfs/usr/data/diskos.conf` inside the `diskos-stock` container, restart): the grid shows two cards a row with coloured quadrants, the "+" card last, names cut with "..."; a tap on a card opens that playlist; a tap on "+" opens the name keyboard; scrolling a grid of 20+ playlists (create them through the keyboard) is smooth and Back from a playlist returns at the same scroll position; an empty playlist shows the glyph card; with another theme the old text list shows.
- [ ] **Step 5: Run** `make -C ui/tests run` and `make -C ui check-theme`; **commit** `Stock: the Playlists list as a cover grid`.

### Task 7: The playlist page with round keys and cover rows

**Files:**
- Modify: `ui/playlistview.c`

**Interfaces:**
- Consumes: `cthumb_*` (Task 3), `mdb_playlist_path` (Task 4), `plcover_window` and `plcover_dur_text` (Task 1), `ipc_get_state` for the playing track's `path`.

- [ ] **Step 1: Round keys.** In `plview_create`, when `theme_kit()->playlist_cards`, replace the pill row with three 46 px round keys centred under the title at y 64 (Play filled with the accent colour, Shuffle and the "..." key in `TC(SURFACE_RAISED)`), keeping the same callbacks (`play_cb`, `shuffle_cb`, `open_menu_cb`), the same two-dot-row "..." glyph, and the same `LV_STATE_DISABLED` look so `pl_set_transport_enabled` still works for an empty playlist. Move the song list to start at y 120.
- [ ] **Step 2: Rows.** In `plv_bind`, in Stock mode: row height 50, a 42 px image child at x 8 (kept as the row's fourth child), title and artist labels from x 58 (one line each, cut with "..."), the duration at the right in `TF(UI_14)` from `plcover_dur_text` (Task 1), hidden when it is empty. The cover comes from `cthumb_get(path, 42)` with `path` from `mdb_playlist_path(g_pid, song->occurrence, ...)`; a missing cover keeps a dark rounded placeholder.
- [ ] **Step 3: Now playing.** A static three-bar mark (heights 8, 14, 6) before the title and a red title for the row whose path equals the playing track's path, read once per refresh pass into a static string. Refresh the marks when the playing path changes, from the `cthumb` ready callback and the existing refresh path, with `row_pool_update(&g_rows)`.
- [ ] **Step 4: Per pass** `cthumb_frame()`, covers only inside `plcover_window(first, last, n, 1, ...)` of the visible rows; call `cthumb_cancel()` when the screen is left.
- [ ] **Step 5: Verify in the emulator** (`cthumb_fake=1`): three round keys under the title; rows show colour square, title, artist, duration; the playing song is marked red; tap plays, hold removes, the "..." menu still has Edit Name, Export to SD, Delete Playlist; an empty playlist has Play and Shuffle dimmed and the "Empty playlist" text; other themes unchanged.
- [ ] **Step 6: Run** `make -C ui/tests run` and `make -C ui check-theme`; **commit** `Stock: the playlist page with round keys and cover rows`.

### Task 8: Whole-feature check and the device build

**Files:**
- Modify: `docs/superpowers/specs/2026-12-07-stock-playlists-design.md` (an "As built" section)

- [ ] **Step 1: Full verification** from `~/code/project/disc-firmware/diskos`: `make -C ui/tests run` (all suites, 0 failures), `make -C ui check-theme`.
- [ ] **Step 2: Emulator walk-through with `cthumb_fake=1`**: Home tile, grid, playlist page, empty playlist, Back paths (page to grid, grid to Home), Quick Settings still opens over each; with a non-Stock theme none of it shows.
- [ ] **Step 3: Device build**: `cd ~/code/project/disc-firmware && tools/diskos-device/build.sh`; note the md5 of `work/diskos-device/mq_ui`.
- [ ] **Step 4: Write the "As built" section**: what was verified (emulator with fake covers) and what only the DISC can show (real cover decode and its speed on a long playlist, smooth scrolling, the tile's look on the real panel, memory use); commit it.
- [ ] **Step 5: Stop and report.** Do not deploy or flash: ask the owner, who must turn on Debug Mode and give the password for a temporary deploy.
