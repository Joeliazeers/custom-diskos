# Stock Home: Playlists in Now Playing's slot and a mini player Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (the owner chose inline execution). Steps use checkbox (`- [ ]`) syntax.

**Goal:** Replace the Now Playing carousel tile with Playlists (purple), show Now Playing as a pill-shaped mini player on top of Stock's Home, and shrink the tile icons and dots a little.

**Architecture:** `stock_home` (theme_kit_stock.c) stops dressing the Home Now Playing capsule as a tile and instead moves and restyles it as the mini player; `stock_home_progress` shows the pill only while a track is loaded; a kit flag lets `home.c` dim the cover when paused. The Playlists tile picture is regenerated in purple.

**Tech Stack:** C, LVGL 9.2, the existing host tests (`make -C ui/tests run`), the emulator (`tools/diskos-emu`).

**Spec:** `docs/superpowers/specs/2026-12-07-stock-home-mini-player-design.md`

## Global Constraints

- Colours via `TC(...)`, fonts via `TF(...)`; `make -C ui check-theme` passes. Stock only: other themes unchanged.
- Order Files, Playlists, Streaming, Category, Settings; five page dots; opens on Playlists.
- Pill: 224 x 36 at screen x 68, y 44; cover 26 px; title 13 px, artist 10 px; key 26 px white round; hidden with no track.
- Deploy only with the owner's explicit OK.

## Review Focus

- No track loaded at boot or after the queue ends: the pill must be hidden, not "Not Playing / Library".
- Paused: the cover keeps its size and only dims; the key shows play.
- A long or Japanese title and artist stay inside the pill (cut with "...").
- The pill never sits over the battery or the tiles; tapping it opens Now Playing, tapping the key does not.
- Rebuilding Home (theme change, return from a screen) leaves five tiles, five dots and the pill state right.

---

### Task 1: The carousel: Playlists in slot two (purple), smaller icons and dots

**Files:**
- Modify: `ui/theme_kit_stock.c` (`stock_home`, `CAR_CENTER_SCALE`, `CAR_REST_SCALE`, caption/dot/carousel positions)
- Modify: `ui/stock_tile_playlist.c/.h` (regenerated from the purple picture via `tools/png2bgra.py`), `ui/tests/stocktile_test.c` if its expectations change
- Asset: `docs/superpowers/specs/2026-12-07-stock-playlists-assets/playlist_purple_p.png` (copy of the recoloured picture)

**Interfaces:** Consumes `car_new`, `car_dress`, `IMG_PLAYLISTS`. Produces a five-item carousel (`g_car_n == 5`).

- [ ] **Step 1:** Save the recoloured picture into the assets folder, regenerate `stock_tile_playlist.c/.h` with `tools/png2bgra.py`, run `make -C ui/tests run` (stocktile test still passes).
- [ ] **Step 2:** In `stock_home`: drop `car_dress(p->np, ...)`; keep the order Files, Playlists, Streaming, Category, Settings (keep the Playlists button in a local so it can be scrolled to); hide nothing else. Open on Playlists (`lv_obj_scroll_to_view`).
- [ ] **Step 3:** Shrink: `CAR_CENTER_SCALE` 294 to about 255, `CAR_REST_SCALE` 136 to about 118, caption font to `TF(UI_20)` kept but moved up with the smaller picture, dots 6 to 5 px at the new y, carousel moved down about 9 px. Update the comments that quote sizes.
- [ ] **Step 4:** Build the emulator; Home shows five tiles, Playlists purple and centred, five dots; tapping it opens the Playlists grid; swiping reaches Files and Settings; the default theme's Home is unchanged. Run `make -C ui/tests run` and `make -C ui check-theme`.
- [ ] **Step 5:** Commit.

### Task 2: The mini player

**Files:**
- Modify: `ui/theme_kit.h` (`int home_np_dims_paused;`), `ui/home.c` (`now_playing_apply`: dim `g_np_thumb`/art when the flag is set and not playing), `ui/theme_kit_stock.c` (`stock_home`: restyle the capsule; `stock_home_progress`: show/hide it; set the flag in the Stock kit)

**Interfaces:** Consumes `home_parts_t` (np, np_thumb, np_art, np_glyph, np_title, np_artist, pp, pp_label). Produces the pill.

- [ ] **Step 1:** `stock_home` moves `p->np` to (68, 44), 224 x 36, radius 18, dark fill; the thumb 26 px round at (5, 5) with its art image 26 px; the title and artist labels at x 38, 13 px and 10 px; the key 26 px white round at the right with a dark glyph (`theme_on_color`); `kit_keep` each; keep `p->np`'s click handler (opens Now Playing) and the key's own handler.
- [ ] **Step 2:** `stock_home_progress(pill, ..., have_track, ...)` hides the pill when `have_track` is 0 and shows it otherwise; the pill starts hidden.
- [ ] **Step 3:** `home.c now_playing_apply`: when `theme_kit()->home_np_dims_paused`, set the cover thumb opacity to 50 % while not playing, 100 % while playing (size never changes).
- [ ] **Step 4:** Emulator: with a playing track the pill shows cover, title, artist and a pause key; pausing dims the cover and shows play; with no track the pill is hidden; a long and a Japanese title are cut inside the pill; tapping the pill opens Now Playing, tapping the key plays or pauses. Default theme Home unchanged. Run both checks.
- [ ] **Step 5:** Commit.

### Task 3: Whole-feature check and the device build

- [ ] **Step 1:** `make -C ui/tests run`, `make -C ui check-theme`.
- [ ] **Step 2:** Emulator walk-through: Home with and without a track, Quick Settings over Home, Back from Playlists to Home, the DAC panel still covers Home.
- [ ] **Step 3:** `cd ~/code/project/disc-firmware && tools/diskos-device/build.sh`; note the md5 of `work/diskos-device/mq_ui`.
- [ ] **Step 4:** Add an "As built" section to the design doc (verified in the emulator; real panel look, pill fit at the bezel and text legibility at 10 to 13 px are DISC-only); commit.
- [ ] **Step 5:** Stop and report; do not deploy without the owner's OK.
