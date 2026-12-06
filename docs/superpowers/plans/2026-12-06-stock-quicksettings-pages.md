# Stock Quick Settings: two pages — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In the Stock theme, Quick Settings holds up to 12 tiles (10 with Playback controls) on two swipeable pages.

**Architecture:** One kit flag, `qs_pages`, set only in the Stock kit. When it is set, `quicksettings.c` puts the tile grid in a two-page horizontal scroller (brightness and Playback controls stay outside it), adds two page dots, and raises the tile cap through a small pure module (`qspage.c`) that the drawer and Choose tiles share. Every other theme keeps flag 0, so its cap, layout and hook stay as today.

**Tech Stack:** C, LVGL 9.2 (software renderer, MIPS), host tests in `ui/tests` (fork per case, ASan/UBSan), emulator at `localhost:8081`.

**Spec:** `docs/superpowers/specs/2026-12-06-stock-quicksettings-pages-design.md`

## Global Constraints

- Colours only through `TC(...)`, fonts only through `TF(...)` (`make -C ui check-theme`).
- No per-frame scaling or re-rendering; swiping pages and opening the drawer must not stutter.
- Other themes: cap 6 (5 with Playback controls), layout and `theme_kit()->quicksettings` hook unchanged. `qs_parts_t.tile[]` holds `QS_TILES_MAX` (6); a hook is never given more.
- The drawer is rebuilt from config on every open (`quicksettings_build`); it always opens on page 1.
- On `SCR_QUICK` the left-edge Back swipe is off; swipe up still closes the drawer.
- Never deploy to the DISC without the owner's explicit OK.

## Review Focus

- A drag that starts on a tile and moves sideways flips the page and must not fire the tile (no toggle, no long-press).
- Dragging the brightness slider never flips a page, and a vertical swipe up still closes the drawer from either page.
- With six or fewer enabled tiles (five with Playback controls) there is one page, no dots, and every tile sits where it sits today.
- With Playback controls on, each page holds five tiles and the cap is ten; turning Playback controls on is refused when more than ten tiles are chosen.
- A tile on page 2 shows the right lit state (for example Shuffle with `work_mode` 1) right after the drawer opens, and its tap works.
- A theme without the flag, with seven tiles enabled, still shows six and no dots.

---

### Task 1: Page arithmetic

**Files:**
- Create: `ui/qspage.h`, `ui/qspage.c`, `ui/tests/qspage_test.c`
- Modify: `ui/tests/Makefile` (new test target, as for `volcap_test`), `ui/Makefile` (`qspage.c` into `APP_SRCS`), `ui/.gitignore` (`tests/qspage_test`)

**Interfaces:**
- Produces (all pure, `transport` and `paged` are 0 or 1):
  - `int qs_page_cap(int transport);` tiles per page: 6, or 5 with Playback controls.
  - `int qs_total_cap(int transport, int paged);` `qs_page_cap` for a single page, twice that when paged.
  - `int qs_pages_needed(int n, int transport, int paged);` 1, or 2 when `paged` and `n` exceeds `qs_page_cap`; `n <= 0` gives 1.
  - `int qs_page_of(int idx, int transport);` 0 when `idx < qs_page_cap(transport)`, else 1.

- [ ] **Step 1: Write the failing test `ui/tests/qspage_test.c`** in the style of `np_time_test.c`. Cases: `page_cap` (6 and 5); `total_cap` (6, 5 unpaged; 12, 10 paged); `pages_needed` (n 0, 1, 6 → 1 page; 7 paged → 2; 7 unpaged → 1; transport: 5 → 1, 6 paged → 2); `page_of` (index 0 and 5 → 0, index 6 → 1 without transport; index 4 → 0, index 5 → 1 with transport).
- [ ] **Step 2: Run it and see it fail.** Run: `make -C ui/tests run`. Expected: build error, `qspage.h` missing.
- [ ] **Step 3: Implement the four functions** in `ui/qspage.c` (header guard and licence lines as in `ui/volcap.h`). Wire the Makefiles and `.gitignore`.
- [ ] **Step 4: Run the suite.** Run: `make -C ui/tests run`. Expected: every test PASS (the new one 100%), 0 FAIL.
- [ ] **Step 5: Commit** `Quick Settings: page arithmetic for two pages of tiles`.

### Task 2: Flag and caps

**Files:**
- Modify: `ui/theme_kit.h` (field `int qs_pages;` beside `hub_lean`, with a one-line comment), `ui/theme_kit_stock.c` (`.qs_pages = 1`), `ui/quicksettings.c`

**Interfaces:**
- Consumes: `qs_total_cap` from Task 1.
- Produces: `qs_cap()` in `quicksettings.c` returns `qs_total_cap(transport, theme_kit()->qs_pages)`; `qscfg_sw_cb` refuses to turn Playback controls on when `qscfg_chosen() > qs_total_cap(1, theme_kit()->qs_pages)`. Choose tiles' counter and toast already print `qs_cap()`, so they read "x of 12" and "Up to 12 tiles shown" (10 with Playback controls) without further change.

- [ ] **Step 1: Make the edits.** `QS_MAX_TILES` stays as the one-page size for themes without the flag (the hook array limit stays `QS_TILES_MAX`).
- [ ] **Step 2: Build the emulator and check Choose tiles.** Run: `tools/diskos-emu/build.sh`, restart, open Choose tiles. Expected: the counter reads "6 of 12 tiles selected" in Stock; with another theme it reads "of 6".
- [ ] **Step 3: Check the refusals.** Enable tiles until 12 are chosen, then try a 13th: toast "Up to 12 tiles shown", and `qs_t_*` for that tile stays 0 in `diskos.conf`.
- [ ] **Step 4: Commit** `Quick Settings: Stock may choose up to twelve tiles`.

### Task 3: Two-page drawer

**Files:**
- Modify: `ui/quicksettings.c` (`quicksettings_build`, `build_tile` unchanged apart from its parent)

**Interfaces:**
- Consumes: `qs_pages_needed`, `qs_page_of`, `qs_page_cap` (Task 1), `theme_kit()->qs_pages` (Task 2).
- Produces: `quicksettings_build` places tile `i` of the enabled list on page `qs_page_of(i, transport)`. Each page is 360 px wide inside a horizontally scrolling, snapping container that holds the tile rows (row positions inside a page match today's rows); brightness, Playback controls and the grabber stay children of `g_qs_root`. Two dots sit under the tiles above the grabber, only when `qs_pages_needed(...) == 2`; the dot of the page in view is lit.

- [ ] **Step 1: Capture the baseline.** With six tiles enabled and Stock, save an emulator frame of the drawer (before any change to the build).
- [ ] **Step 2: Implement** the paged build behind `theme_kit()->qs_pages && nt > page_cap`; otherwise run today's code path untouched, so the one-page drawer is the same frame. The container scrolls `LV_DIR_HOR` only, snaps one page at a time, hides its scrollbar, and updates the dots on scroll end. Guard the `qs_parts_t` loop at `QS_TILES_MAX`.
- [ ] **Step 3: Check the one-page drawer.** With six tiles, compare against the Step 1 frame. Expected: identical pixels.
- [ ] **Step 4: Check two pages.** Enable eight tiles (add Shuffle and Gapless, with `work_mode` 1 so Shuffle should be lit). Swipe left on the tile area: page 2 shows two tiles, Shuffle lit, dots flipped. Tap Shuffle: `work_mode` flips. Swipe right: page 1 again.
- [ ] **Step 5: Check the gestures.** A sideways drag that starts on a tile flips the page and leaves every `qs_t_*` and `work_mode` state as it was. Dragging brightness changes the brightness and not the page. Swipe up closes the drawer from page 2. Reopen: page 1.
- [ ] **Step 6: Check Playback controls on.** With 10 tiles chosen: five per page; the 11th is refused.
- [ ] **Step 7: Check another theme** with seven tiles chosen: six shown, no dots, no scroller.
- [ ] **Step 8: Commit** `Quick Settings: two swipeable pages in the Stock theme`.

### Task 4: Verify and build for the DISC

**Files:** none changed unless a check fails.

- [ ] **Step 1: Run the host suite and the theme check.** Run: `make -C ui/tests run` and `make -C ui check-theme`. Expected: 0 FAIL; no check-theme errors.
- [ ] **Step 2: Build the device UI.** Run: `tools/diskos-device/build.sh`. Expected: no new warnings; note the md5 of `work/diskos-device/mq_ui`.
- [ ] **Step 3: Report** the result and ask the owner before deploying. Do not deploy.
