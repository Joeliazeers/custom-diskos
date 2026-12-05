# Stock Volume, Lyrics Page and Live Lyric Line Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the Stock theme a full-screen edge-ring volume dial (V1), a blurred-cover lyrics page (L1) and a live
lyric line on Now Playing (S2), without changing any other theme.

**Architecture:**
- Three pure, host-tested modules do the work that can be tested off the device:
  - the blurred backdrop pixels;
  - the live lyric line's timing;
  - the Max Volume cap, already written.
- `ui.c` and `lyrics.c` gain small kit hooks and one background local-lyrics loader.
- `theme_kit_stock.c` does all of the look.

**Tech Stack:** C, LVGL 9.2 (software renderer, MIPS), host tests in `ui/tests` (gcc + ASan/UBSan), the QEMU
emulator viewer at `localhost:8081`.

**Spec:** `docs/superpowers/specs/2026-12-06-stock-volume-lyrics-design.md`

## Global Constraints

- Other themes: unchanged. Every new hook is NULL in the default kit, and ui.c / lyrics.c keep today's behaviour
  when it is NULL.
- Colours only through `TC(...)`, fonts only through `TF(...)`. `make -C ui check-theme` must pass.
- Lyrics text uses the `USER_*` fonts (CJK fallback).
- No per-frame scale, blur or re-render. The blur is made once per cover, off the UI thread. No object `opa` on
  large parents during animation.
- SD reads off the UI thread, inside `sd_io_begin()` / `sd_io_end()`.
- No new network traffic. Online lyrics are fetched only by the lyrics page, as today.
- The volume dial never sends or shows a level above `vol_cap(cfg_get_int("max_vol", -1))` for local output.
- Deploying to the DISC needs the owner's explicit OK each time.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **The track changes while the lyrics page is open.** The backdrop, the "title · artist" line and the lines must
   all switch to the new track. The previous cover must not stay behind the new words. (Task 6, emulator step.)
2. **A track with no cover.** The lyrics backdrop must be plain dark and must not keep the previous track's cover.
   (Task 2 test `null_source`; Task 6 emulator step.)
3. **Remote output (Beam/Cast).**
   - The dial shows the receiver's percent and the target name.
   - The 0..120 local cap does not apply.
   - A tap off the ring still only closes the dial.
   (Task 5, step 6.)
4. **A long or CJK lyric line on Now Playing.** It stays on one line inside the pill, cut with "…". The layout never
   grows. (Task 7, emulator step with a long `.lrc` line.)
5. **Volume keys pressed again and again while the dial shows.**
   - The dial stays up.
   - The ring and number follow.
   - The level never passes the cap.
   - Max Volume changed in Settings is picked up the next time the dial shows.
   (Task 5, steps 5 and 6.)

---

### Task 1: Commit the fixes already in the tree

**Files:**
- Already modified: `ui/ui.c`, `ui/main.c`, `ui/theme_kit.h`, `ui/theme_kit_stock.c`, `ui/Makefile`,
  `ui/tests/Makefile`
- Already created: `ui/volcap.c`, `ui/volcap.h`, `ui/tests/volcap_test.c`
- Docs: `docs/superpowers/specs/2026-12-06-stock-home-np-polish-design.md`,
  `docs/superpowers/plans/2026-12-06-stock-home-np-polish.md`,
  `docs/superpowers/specs/2026-12-06-stock-volume-lyrics-design.md`, this plan

**Interfaces:**
- Produces:
  - `int vol_cap(int max_vol_setting)` and `int vol_clamp(int vol, int cap)` (`volcap.h`);
  - kit flag `int mode_quiet`.

- [ ] **Step 1: Run the host tests**

Run: `make -C ui/tests run 2>&1 | tail -3`
Expected: the last block reads `8/8 passed` (volcap), and no `FAIL` appears anywhere in the output.

- [ ] **Step 2: Commit**

Two commits. The first holds `volcap.*`, its test, the `ui_set_volume` and dial-range changes and the Makefiles:
"Respect Max Volume for every level diskOS sends". The second holds `mode_quiet` in `theme_kit.h`, `ui.c` and
`theme_kit_stock.c`, plus the docs: "Stock: no toast on play-order change; volume/lyrics design and plan".

### Task 2: Blurred cover backdrop (pure + worker)

**Files:**
- Create: `ui/cover_backdrop.c`, `ui/cover_backdrop.h`
- Test: `ui/tests/cover_backdrop_test.c` (add a target to `ui/tests/Makefile` and to `run`, as for `np_time_test`)
- Modify: `ui/Makefile` (`APP_SRCS`), `ui/ui.c` (cover generation counter), `ui/screens.h`

**Interfaces:**
- Consumes: `argb_resample()` (`argb_resample.h`).
- Produces:
  - `uint8_t *cover_backdrop(const uint8_t *src, int sw, int sh, int sstride, int out_d)`: a malloc'd out_d×out_d
    BGRA, opaque. It is the source shrunk to 16×16, grown back to out_d, darkened to 45% brightness, with a radial
    falloff to 20% at the corners. NULL on bad arguments or a NULL src.
  - `unsigned ui_cover_gen(void)`: increments each time `coverdsc_valid` is set (ui.c, next to
    `load_cover_dsc`), including to 0.
  - `int ui_cover_copy(uint8_t *out148)`: copies the current 148×148 BGRA cover. Returns 0, or −1 when there is none.

- [ ] **Step 1: Write the failing tests** in `cover_backdrop_test.c`, using the fork-per-case harness from
  `np_time_test.c`:
  - `null_source`: `cover_backdrop(NULL, 148, 148, 592, 360) == NULL`.
  - `bad_size`: `out_d = 0`, and `sstride < sw*4`, both return NULL.
  - `opaque_square`: for a 148² source of alpha 255, every output pixel has alpha 255 and the size is 360².
  - `darker_than_source`: for a uniform white source, the centre pixel's R, G and B are each ≤ 0.45*255+2 and ≥ 100.
  - `edge_darker_than_centre`: for a uniform white source, the luminance at (0,0) is < 0.5 × the luminance at
    (180,180).
  - `smooth`: for a 148² source with the left half black and the right half white, no two horizontally adjacent
    output pixels on row 180 differ by more than 12 in G.

- [ ] **Step 2: Run them to verify they fail**

Run: `make -C ui/tests run 2>&1 | grep -A3 cover_backdrop`
Expected: the build fails with `cover_backdrop.h: No such file`.

- [ ] **Step 3: Implement `cover_backdrop()`** with two `argb_resample` calls, then one pass over the output that
  scales by brightness × falloff. The falloff is linear in distance from the centre: 1.0 at the centre, 0.44 at
  r = 255 (so 0.45 × 0.44 ≈ 20% at the corners).

- [ ] **Step 4: Run the tests to verify they pass**

Run: `make -C ui/tests run 2>&1 | grep -A8 cover_backdrop | tail -2`
Expected: `6/6 passed`.

- [ ] **Step 5: Add `ui_cover_gen()` and `ui_cover_copy()` to ui.c and declare them in screens.h.** Add
  `cover_backdrop.c` to `APP_SRCS`. Run `tools/diskos-emu/build.sh` from `~/code/project/disc-firmware`.
  Expected: it builds, with no new warnings.

- [ ] **Step 6: Commit** with the message "Add a cover backdrop blur for the lyrics page".

### Task 3: Live lyric line timing (pure)

**Files:**
- Create: `ui/lyrline.c`, `ui/lyrline.h`
- Test: `ui/tests/lyrline_test.c` (add a Makefile target)

**Interfaces:**
- Consumes: `lrc_parse()` and `lrc_index_at()` (`lrc.h`, static inline).
- Produces, with one module-level state owned by the UI thread:
  - `int lyrline_load(const char *lrc)`: parses the LRC into its own buffers. Returns 1 when it is timed (synced),
    0 otherwise. It is never cleared by a failed load: the caller calls `lyrline_clear()`.
  - `void lyrline_clear(void)`.
  - `int lyrline_timed(void)`.
  - `const char *lyrline_at(long ms)`: the text of the line at ms. Returns "" before the first line, on an empty
    (pause) line, or when nothing is loaded. Never NULL.
  - `int lyrline_index(long ms)`: −1 before the first line or when nothing is loaded.

- [ ] **Step 1: Write the failing tests** in `lyrline_test.c`, using the fork harness:
  - `untimed`: `lyrline_load("just words\nmore") == 0`, and `lyrline_at(5000)` is "".
  - `follows`: load `"[00:01.00]one\n[00:03.00]two\n"`. Then `lyrline_at(500)` is "", `lyrline_at(1500)` is "one",
    and `lyrline_at(9000)` is "two".
  - `pause_line`: load `"[00:01.00]one\n[00:02.00]\n[00:03.00]two\n"`. Then `lyrline_at(2500)` is "".
  - `clear`: after `lyrline_clear()`, `lyrline_timed() == 0` and `lyrline_at(1500)` is "".
  - `reload_replaces`: load A, then load B. `lyrline_at` returns B's text.
  - `long_line_intact`: a 300-byte timed line comes back whole: `strlen` is 300.

- [ ] **Step 2: Run them to verify they fail**

Run: `make -C ui/tests run 2>&1 | grep -A3 lyrline`
Expected: the build fails with `lyrline.h: No such file`.

- [ ] **Step 3: Implement `lyrline.c`.** Use static buffers sized like lyrics.c's `g_ll` / `g_ltext` (`LY_MAXL`
  entries; text 16384). They are separate from lyrics.c's buffers.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `make -C ui/tests run 2>&1 | grep -A8 lyrline | tail -2`
Expected: `6/6 passed`.

- [ ] **Step 5: Commit** with the message "Add live lyric line timing". Also add `lyrline.c` to `APP_SRCS`.

### Task 4: Background local lyrics on track change

**Files:**
- Modify: `ui/lyrics.c`, `ui/screens.h`

**Interfaces:**
- Consumes: `lyrline_*` (Task 3).
- Produces:
  - `const char *lyrics_live_line(void)`: `lyrline_at(lyrics_position())`, or "" when there are no timed lyrics.
  - `int lyrics_live_timed(void)`.
  - `unsigned lyrics_live_gen(void)`: changes whenever `lyrics_live_timed()` or the loaded track changes.

- [ ] **Step 1: Add the loader in lyrics.c.**
  - **Trigger:** in `lyrics_poll`, on every screen, when the live track path (`ly_state`) differs from a new
    `g_bg_path`:
    1. bump `g_bg_gen`;
    2. call `lyrline_clear()` and bump the live gen;
    3. start a detached thread with its own job: path and gen.
  - **The thread:**
    - reads the sibling `.lrc` with `derive_lrc` + `read_lrc`, then the embedded lyrics with `lyr_embedded_read`,
      inside `sd_io_begin()` / `sd_io_end()`;
    - writes into its own malloc'd buffer;
    - publishes `{gen, buf}` under a new mutex.
  - **Consuming the result:** `lyrics_poll` takes a result whose gen equals `g_bg_gen`. It calls `lyrline_load`,
    bumps the live gen, and frees the buffer. It frees a stale result unused.
  - **Online result:** when the page's own fetch result is timed (`g_lkind == 2`) for the current track, also call
    `lyrline_load(g_lbuf)` and bump the live gen. This covers the online case of choice A.
  - **Must not touch:** `g_linflight`, `g_lbuf` (except reading it in the main-thread branch above), `g_req` or
    `g_done_req`.

- [ ] **Step 2: Verify in the emulator.** Prepare a test track with a sibling `.lrc`:
  ```
  docker exec diskos-stock sh -c 'printf "[00:01.00]satu\n[00:04.00]dua tiga\n" > "/work/rootfs/<Happy End track 1 path minus extension>.lrc"'
  ```
  Then build, restart and play track 1. Run:
  ```
  docker exec diskos-stock grep -c "lyrics bg" /work/rootfs/usr/data/diskos_boot.log
  ```
  - Add one `fprintf(stderr, "lyrics bg gen=%u timed=%d\n", …)` on consume.
  - Expected: a line `timed=1` within 2 s of the track starting, and no "Searching online" anywhere.
  - Play a track without an `.lrc`. Expected: `timed=0`.

- [ ] **Step 3: Run the host tests**

Run: `make -C ui/tests run 2>&1 | grep -c FAIL`
Expected: `0`.

- [ ] **Step 4: Commit** with the message "Load local lyrics in the background on track change".

### Task 5: Volume dial V1 (hooks, Stock look, touch rule A)

**Files:**
- Modify: `ui/theme_kit.h`, `ui/ui.c:3887-4052`, `ui/theme_kit_stock.c`

**Interfaces:**
- Consumes: `vol_cap()` and `vol_clamp()`.
- Produces, in `theme_kit.h`:
  ```c
  typedef struct { lv_obj_t *panel, *arc, *speaker, *num, *of, *target; } vol_parts_t;
  void (*volume)(const vol_parts_t *p);            /* dial layout, once after ui.c builds it */
  void (*vol_value)(const vol_parts_t *p, int vol, int cap, int remote, int receiver);   /* each value shown */
  int vol_full;                                    /* 1: the panel covers the screen; a press off the ring closes it */
  ```
  - `of` is a new label ui.c creates hidden.
  - When `vol_value` is set, ui.c does not write `num` itself. This applies at both sites: `ui_show_volume` and
    `vol_arc_cb`.

- [ ] **Step 1: In ui.c, keep the speaker glyph in a static `g_vol_spk`.**
  1. Create `g_vol_of` hidden.
  2. Call `theme_kit()->volume` once after the build.
  3. At each number write, call `vol_value` when it is set.
  4. When `vol_full` is set:
     - the panel's own `LV_EVENT_CLICKED` (not a click on the arc) hides it through `vol_hide_cb`'s body;
     - no other change is needed for routing, because `ui_volume_hit` already hit-tests the (now full-screen) panel,
       so main.c latches the whole gesture as modal and the left-edge back swipe cannot start.

- [ ] **Step 2: Implement Stock's `volume` hook.**
  - **Panel:** 360×360, centred, bg `SCRIM` at `LV_OPA_60`, radius 0, plus a circular border like `g_np_dim` (border
    `SCRIM` 44 px at `LV_OPA_50`).
  - **Arc:** 340×340, rotation `ARC_ROT` 127, bg angles 0..`ARC_SWEEP` 286.
    - Main: `ON_ACCENT` at `LV_OPA_20`, width 8. Indicator: `ON_ACCENT` at full, width 8.
    - Knob: 14 px white (`ON_ACCENT`).
    - `ext_click_area` 22, so the press band is about 30 px inward from the edge.
  - **Speaker:** `UI_16` at y −46.
  - **num:** `UI_64` if the kit has it, else `UI_48`, `TEXT_PRIMARY`, centred.
  - **of:** `UI_16`, `TEXT_SECONDARY`, at y +40.
  - **target:** stays at +70 (two lines, as today).

  Stock's `vol_value` sets num = `"%d"` of vol and of = `"of %d"` of cap. When remote, it sets num = `"%d%%"` of
  receiver (or "--") and hides `of`.

- [ ] **Step 3: Build and restart the emulator.** Set Max Volume to 90 (`max_vol=90` in `diskos.conf`, as in the
  session). Press `volume_up` once and capture `/frame`.
  Expected:
  - a white ring at the edge with the knob;
  - "49" (or the current level) large, with "of 90" under it;
  - the cover dimmed behind, with no black disc.

- [ ] **Step 4: Check touch rule A.**
  1. **Drag along the ring** from 7 o'clock to past 5 o'clock, using the same `/down` → `/move` → `/up` path as the
     max-vol check.
     Expected: the log's highest `set volume` is 90, and the number reads 90.
  2. **Press volume up again, tap the centre (180,180),** then capture `/frame` after 300 ms.
     Expected: the dial is gone, and the Now Playing controls did not toggle (the cover tap did not pass through).
  3. **Press volume up again, then swipe from (5,180) to (200,180).**
     Expected: still on the same screen, the dial closed or still up, and no Back.

- [ ] **Step 5: Hammer the volume key while the dial shows.** Send 30× `volume_up` at 80 ms intervals.
  Expected: the dial stays up throughout, the final number is 90, and `sqlite3 sysconfig.db "select VOLUME …"` is
  ≤ 90. Then change Max Volume to 60 in `diskos.conf`, press `volume_down` once, and expect "of 60".

- [ ] **Step 6: Check the other themes and remote output.**
  - Switch the theme to Default with `theme=` in `diskos.conf`, restart and press `volume_up`.
    Expected: today's 200 px black dial, unchanged.
  - Remote: if a Beam/Cast session can't be made in the emulator, ledger a ruling that the remote branch was checked
    by reading the code only: `vol_value` remote branch, with no cap applied.

- [ ] **Step 7: Run `make -C ui check-theme` and the host tests,** then commit with the message
  "Stock: full-screen edge-ring volume dial".

### Task 6: Lyrics page L1

**Files:**
- Modify: `ui/theme_kit.h`, `ui/lyrics.c`, `ui/theme_kit_stock.c`

**Interfaces:**
- Consumes:
  - `cover_backdrop()`, `ui_cover_gen()` and `ui_cover_copy()` (Task 2);
  - `ui_np_progress` / `ui_np_span_ms` (existing).
- Produces, in `theme_kit.h`:
  ```c
  typedef struct { lv_obj_t *root, *scroll, *text, *lines; } lyrics_parts_t;
  void (*lyrics)(const lyrics_parts_t *p);         /* page layout, once after lyrics_create */
  void (*lyrics_line)(lv_obj_t *line, int dist);   /* style one timed line; dist = |index - current|, 0 = current */
  void (*lyrics_tick)(void);                       /* each lyrics_poll while the page shows (backdrop, title, ring) */
  int lyrics_bare;                                  /* 1: lyrics_create skips ui_header */
  ```
  - With `lyrics_line` set, `lyrics_follow` restyles lines current ±4 on each index change. Lines outside that window
    get `dist = 5`.
  - `show_timed` calls `lyrics_line` with `dist = 5` for every new line.

- [ ] **Step 1: Wire the hooks in lyrics.c.**
  - `lyrics_bare` skips `ui_header`.
  - Call the hooks at the points named above.
  - When `lyrics_line` is NULL, the old colour code runs unchanged.

- [ ] **Step 2: Build Stock's page.**
  - **Backdrop:** an `lv_image` at the back of root, 360², from a module-static `lv_image_dsc_t`.
    - The pixels come from a detached worker that runs `cover_backdrop(copy, 148, 148, 592, 360)` on a copy taken by
      `ui_cover_copy` on the UI thread.
    - It is started by `lyrics_tick` whenever `ui_cover_gen()` changed.
    - The result is swapped in on the UI thread: `lv_image_cache_drop` on the old dsc, then the old buffer is freed.
    - With no cover, the image is hidden and root is bg `CANVAS`.
  - **"title · artist":** `UI_14`, `TEXT_SECONDARY`, width 200, `LV_LABEL_LONG_DOT`, y 34. It is refreshed in
    `lyrics_tick` only when the text differs.
  - **Scroll box:** x 50, y 64, 260×232, so every line stays inside the circle.
  - **Line width:** 260, `USER_16`. The current line uses `USER_20`, or `USER_16` if the kit has no 20.
  - **`lyrics_line` colours:**
    - dist 0: `TEXT_PRIMARY`;
    - dist 1: `TEXT_SECONDARY`;
    - dist 2: `TEXT_MUTED`;
    - dist ≥ 3: `TEXT_MUTED` with `text_opa` 40%.
  - **Plain text and messages:** the same box, `TEXT_SECONDARY`.
  - **Progress ring:** the same arc geometry as Now Playing's ring (width 5, `ON_ACCENT` 20% / full). Its value is
    set in `lyrics_tick` from `ui_np_progress`. It is display only and not clickable.

- [ ] **Step 3: Check in the emulator.** Play the `.lrc` track from Task 4, open Lyrics (Options → Lyrics), and
  capture `/frame` at 2 s and 5 s.
  Expected:
  - a blurred cover backdrop;
  - "title · artist" at the top;
  - "satu", then "dua tiga", large and white in the middle;
  - the other lines dimmer;
  - the ring advancing;
  - no red "Lyrics" header;
  - no text crossing the edge.

- [ ] **Step 4: Check the review-focus cases.**
  - **Track change with the page open:** press next. Within 2 s the backdrop, top line and lines change.
  - **A track without a cover:** plain dark backdrop.
  - **Back:** the left-edge swipe still returns to Now Playing.
  - **Default theme:** the Lyrics page is unchanged.

- [ ] **Step 5: Run `check-theme` and the host tests,** then commit with the message
  "Stock: blurred-cover lyrics page".

### Task 7: Live lyric line on Now Playing (S2)

**Files:**
- Modify: `ui/theme_kit_stock.c`, `ui/screens.h` (if `lyrics_open` is not yet declared there)

**Interfaces:**
- Consumes: `lyrics_live_line()`, `lyrics_live_timed()` and `lyrics_live_gen()` (Task 4), and `lyrics_open()`
  + `screen_show(SCR_LYRICS)` as Options → Lyrics does.

- [ ] **Step 1: Add the pill to Stock's Now Playing.**
  - `g_np_lyr` is a clickable object with radius full, bg `ON_ACCENT` at `LV_OPA_10`, height 26, width
    `LV_SIZE_CONTENT` up to 220, and pad 12 horizontally.
  - Its label uses `USER_14` and `LV_LABEL_LONG_DOT`, with the text prefixed "♪ ". The ♪ glyph must exist in
    `USER_14`. If not, use `LV_SYMBOL_AUDIO`.
  - Shown only with the controls up and `lyrics_live_timed()`.
  - A tap opens the lyrics page.

- [ ] **Step 2: Add the two layouts in `np_layout`, chosen by `lyrics_live_timed()`.**
  - **Normal:** today's values.
  - **S2:** title 46, artist 82, pill 108, pp 146, prev/next 164, keys 250, time 308.
  - Check both on `/frame`: nothing may touch the ring, and the time stays in the ring's bottom gap.

- [ ] **Step 3: Drive the updates from `np_tick`.**
  - When `lyrics_live_gen()` differs from the last seen gen, rerun `np_layout`.
  - Otherwise, with the pill visible, read `lyrics_live_line()`. Set the label only when the text differs.
  - Hide the pill (do not remove it) when the text is "", so the slot stays fixed.

- [ ] **Step 4: Check in the emulator.**
  - Track with the `.lrc`, controls up: the pill shows "♪ satu", then "♪ dua tiga". Nothing moves between them.
  - A tap on the pill opens the lyrics page.
  - A track without an `.lrc`: today's layout and no pill.
  - Write a 200-character timed line in the `.lrc`: the pill stays one line wide, at most 220, with "…".

- [ ] **Step 5: Run `check-theme` and the host tests,** then commit with the message
  "Stock: live lyric line on Now Playing".

### Task 8: Device build and hand check

**Files:** none new.

- [ ] **Step 1: Build for the device**

Run: `tools/diskos-device/build.sh 2>&1 | grep -cE "error|warning:"`, from `~/code/project/disc-firmware`.
Expected: `1` (only the pre-existing `eqcustom.c` `gain_text` warning).

- [ ] **Step 2: Run the host tests and the theme check**

Run: `make -C ui/tests run 2>&1 | grep -c FAIL; make -C ui check-theme 2>&1 | tail -1`
Expected: `0`, then the check-theme pass line.

- [ ] **Step 3: Ask the owner before deploying.** On their OK, deploy with `diskos-deploy.sh` as in the session. Ask
  them to check on the device:
  - the volume dial is smooth while dragging, and a tap closes it;
  - the lyrics page backdrop and following;
  - the pill on Now Playing.
