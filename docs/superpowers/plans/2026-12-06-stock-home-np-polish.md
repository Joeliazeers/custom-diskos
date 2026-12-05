# Stock Home and Now Playing Polish Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Tidy the Stock theme's Home carousel (mockup H2) and the Now Playing controls layer (mockup O1) without
touching other themes or the resting Now Playing cover.

**Architecture:** Almost everything changes in `ui/theme_kit_stock.c`.
- **Picture resizing:** a small pure module, `ui/argb_resample.c`, replaces the shrink loop inside
  `stock_img_small()`. It also makes the centre icon's enlarged copy, and has host unit tests.
- **Track length:** a one-line getter added to `ui/ui.c` gives Stock the track (or chapter) length for its time
  label.

**Tech Stack:** C (gnu11), LVGL 9.2.
- Host tests: `ui/tests/Makefile`, ASan/UBSan.
- Emulator: `tools/diskos-emu/build.sh`, `restart.sh`, and the viewer at `localhost:8081`.
- Device build: `tools/diskos-device/build.sh` (`-Werror`, with `check-theme`).

**Spec:** `docs/superpowers/specs/2026-12-06-stock-home-np-polish-design.md`

## Global Constraints

- Other themes do not change. Every new behaviour is reached only through `theme_kit_stock`.
- Now Playing at rest stays the bare spinning cover. Seeking stays the cover jog; the ring is display only.
- No live image scaling at rest on Home: at rest, every carousel picture is drawn at `lv_image_set_scale(…, 256)`.
- No `lv_obj_set_style_opa()` on carousel items or their children while scrolling. It forces a layer per frame.
  Use `image_opa` and `text_opa` instead.
- Keep the full-height draw buffers (`FBPAN_BAND_ROWS 360`) and `plain_slides` as they are.
- Colours only through `TC(...)`, fonts only through `TF(...)` (`check-theme` enforces this).
- The device build must pass with zero warnings (`-Werror`).
- Deploying to the DISC needs the owner's explicit OK each time.

Two decisions differ from the spec's wording:
- **Title is larger, not bolder.** The Stock face is FiiO's single-weight TTC, so there is no bold. The title goes
  from `UI_24` to `UI_28`.
- **The ring keeps ui.c's horseshoe** (`ARC_SWEEP 286`, open at the bottom). The time sits in that gap.

## Review Focus

1. **A device without FiiO's launcher pictures (symbol fallback).** The carousel still centres, still fades side
   captions, and still moves the dots. Pinned by Task 2, Step 6.
2. **A long title,** for example a 40+ character Japanese title. It scrolls inside the round edge at y≈52 and is
   never clipped by the circle. Pinned by Task 3, Step 5.
3. **Unknown length** (span 0, e.g. a stream before its length arrives). The time shows the elapsed time alone,
   never "1:24 / 0:00". Pinned by Task 3, Step 1 (the `np_time_text` span-0 cases).
4. **Audiobook.** The moon key takes the + slot at the same size, and the time and ring follow the chapter. Pinned
   by Task 3, Step 6.
5. **Repeat One / Single.** The "1" badge stays readable on the white loop icon, and the icon stays white in every
   mode, also after a track change. ui.c recolours `mode_icon` to the album accent at `ui.c:798` and `:1267`.
   Pinned by Task 3, Step 5.

---

### Task 1: ARGB resample module (no visible change)

**Files:**
- Create: `ui/argb_resample.h`, `ui/argb_resample.c`
- Create: `ui/tests/argb_resample_test.c`
- Modify: `ui/tests/Makefile` (new target, added to `run`)
- Modify: `ui/Makefile` (append `$(APP)/argb_resample.c` to `APP_SRCS`, after `theme_kit_stock.c`)
- Modify: `ui/theme_kit_stock.c:58-93` (`stock_img_small` uses the module)

**Interfaces:**
- Produces: `uint8_t *argb_resample(const uint8_t *src, int sw, int sh, int sstride, int dw, int dh);`
  - Input and output are BGRA, 4 bytes per pixel, straight (non-premultiplied) alpha.
  - Returns `malloc`'d `dw*dh*4` bytes with stride `dw*4`, or NULL on bad arguments or out of memory.
  - Shrinking (`dw<=sw && dh<=sh`) uses an alpha-weighted area average: the current loop, moved verbatim.
  - Growing (`dw>sw || dh>sh`) uses alpha-weighted bilinear, so transparent edges keep no dark fringe.

- [ ] **Step 1: Write the failing tests** in `ui/tests/argb_resample_test.c`. Use the `CHECK` and fork-per-case
  pattern from `config_test.c`.
  - `same_size_is_identity`: 4×4 random opaque → 4×4 equals the input byte for byte.
  - `shrink_average`: 2×2 opaque pixels B=0,0,200,200 (other channels equal) → 1×1 has B=100, A=255.
  - `shrink_ignores_transparent_colour`: 2×1, one red opaque and one blue with A=0 → 1×1 is red (R=255, B=0),
    A=127 or 128.
  - `grow_keeps_opaque_flat`: 3×3 all (10,20,30,255) → 7×7 all (10,20,30,255).
  - `grow_no_dark_fringe`: 2×1, white A=255 and black A=0 → 4×1, every pixel with A>0 has B, G, R ≥ 250.
  - `bad_args_null`: `dw=0`, `sw=0`, and `src=NULL` each return NULL.
- [ ] **Step 2: Run and see it fail.** `make -C ui/tests run`. Expected: a compile error, `argb_resample.h` not
  found.
- [ ] **Step 3: Implement `argb_resample()`** in `ui/argb_resample.c`. Move the area-average loop from
  `stock_img_small` unchanged, and add the bilinear branch (premultiply, interpolate, divide by alpha). Then make
  `stock_img_small()` call `argb_resample(big->data, sw, sh, big->header.stride, dw, dh)`. Its `lv_image_dsc_t`
  setup stays.
- [ ] **Step 4: Run the tests and see them pass.** `make -C ui/tests run`. Expected: all argb cases PASS, plus the
  existing config and playstate cases.
- [ ] **Step 5: Check there is no visible change.** Run `tools/diskos-emu/build.sh`, then
  `tools/diskos-emu/restart.sh`, then grab `curl -s localhost:8081/frame` on Home. Expected: the same picture as
  before the change, with side icons at the old size.
- [ ] **Step 6: Commit.**
  `git add ui/argb_resample.[ch] ui/tests/argb_resample_test.c ui/tests/Makefile ui/Makefile ui/theme_kit_stock.c`
  `git commit -m "Move Stock's icon shrink into argb_resample with host tests"`

### Task 2: Home carousel (H2)

**Files:**
- Modify: `ui/theme_kit_stock.c`
  - picture cache: `:23-93`
  - carousel: `:127-252`

**Interfaces:**
- Consumes: `argb_resample()` (Task 1).
- Produces, all static to the file:
  - `stock_img_large(int i)`: the centre copy at `CAR_CENTER_SCALE`. Falls back to `stock_img(i)`.
  - `g_car_cap[CAR_MAX]`: each item's caption.
  - `g_car_dot[CAR_MAX]`: the page dots.

**Values:**
- `CAR_CENTER_SCALE 294`: 146×143 → 168×164, which fits `CAR_ITEM_W 170`.
- `CAR_REST_SCALE 136`: unchanged.
- Vertical drop `dy` is 0 for every item; neighbours no longer drop.
- Picture `image_opa`: 255 at distance 0, `LV_OPA_50` at distance ≥ `CAR_ITEM_W`, linear in between.
- Caption `text_opa`: 255 at distance 0, 0 at distance ≥ `CAR_ITEM_W/2`, linear in between.
- Caption: `LV_ALIGN_TOP_MID, 0, 176`. It was 160.
- Dots:
  - one per carousel item (5), size 6×6, circle, 10 px apart, centred;
  - children of `p->root` at y=300;
  - colours `TC(PAGE_DOT_ACTIVE)` for the item nearest the centre and `TC(PAGE_DOT_INACTIVE)` for the rest.

- [ ] **Step 1: Capture the baseline.** Restart the emulator and grab Home on "Now playing" as
  `scratchpad/h2_before.png`.
- [ ] **Step 2: Add `stock_img_large(int i)`.** It caches like `small`, using a `large` / `large_tried` pair in
  `g_img[]`. Size is `(w*294+128)/256 × (h*294+128)/256`, made by `argb_resample`.
- [ ] **Step 3: Rework `car_shape()` with the values above.**
  - The live scale is relative to the native picture and runs from 294 at d=0 to 136 at d=`CAR_ITEM_W`.
  - At rest:
    - d=0 uses `stock_img_large`;
    - scale ≤ 136 uses `stock_img_small`;
    - both are drawn at scale 256.
  - In motion, the native picture is scaled live, pivot top centre as today.
  - Set `image_opa` on `g_car_pic[k]`, or `text_opa` on the fallback symbol label, and `text_opa` on `g_car_cap[k]`.
  - Update the dots only when the nearest index changes. Keep the lit index in a static `g_car_dot_on`, reset to −1
    in `stock_home()`.
- [ ] **Step 4: Store and create the new parts.** Store the caption in `car_dress()` (`g_car_cap[k]`) and move it to
  y=176. In `stock_home()`, after the five `car_dress` calls, create the `g_car_n` dots, then call `car_shape`.
- [ ] **Step 5: Verify in the emulator.**
  - Build, restart, and grab Home three times: on Now playing, after swiping left once, and after swiping right
    twice.
  - Expected on each:
    - one caption, centred under a larger centre icon, with no cut-off text at the edges;
    - side icons smaller, dimmer, and on the same vertical centre as the middle icon;
    - five dots at y≈300 with the right one lit.
  - Compare against `h2_before.png` and the H2 mockup.
- [ ] **Step 6: Review Focus 1, the symbol fallback.**
  - Hide the launcher picture with
    `docker exec diskos-stock mv /work/rootfs/usr/project/config/img/apps/launcher/playing_p.png{,.off}`, then
    restart.
  - Expected: the Now playing item shows the play symbol, fades and centres like the others, and the dots still
    move.
  - Restore with `mv …{.off,}`, then restart.
- [ ] **Step 7: Check for stutter.**
  - Swipe the carousel 5 times with `curl …/swipe`.
  - Expected: no `fbpan` or slow-frame warnings in `docker exec diskos-stock tail -50 /work/rootfs/usr/data/diskos_boot.log`.
  - The final check is by hand on the DISC in Task 4.
- [ ] **Step 8: Commit.** `git commit -am "Stock Home: one caption, larger centre icon, level dimmed neighbours, page dots"`

### Task 3: Now Playing controls (O1)

**Files:**
- Modify: `ui/ui.c`: add `long ui_np_span_ms(void){ return g_seek_hi - g_seek_lo; }` next to `ui_np_progress()`
  at `:618`.
- Modify: `ui/screens.h`: declare it beside the other `ui_np_*` getters.
- Modify: `ui/theme_kit_stock.c`
  - Now Playing block: `:256-488`
  - `stock_np_progress`
  - `np_layout`
  - `np_tick`
  - `stock_np`
- Create: `ui/tests/np_time_test.c` and a `np_time_test` target.
  - `np_time_text` lives in `theme_kit_stock.c`, which pulls in LVGL, so it goes in a tiny pure file
    `ui/np_time.c` / `np_time.h`.
  - Add that file to `APP_SRCS`.

**Interfaces:**
- Produces:
  - `long ui_np_span_ms(void)`: the track length, or the chapter length for a book, in ms. 0 when unknown.
  - `void np_time_text(char *out, size_t n, const char *elapsed, long span_ms)`
    - It writes `"<elapsed> / <m:ss>"`, or `"<elapsed> / <h:mm:ss>"` when span ≥ 1 h.
    - When `span_ms <= 0` it writes `elapsed` alone.

**Values (all positions in root coordinates, 360×360):**
- **Dim** (`g_np_dim`): `bg_opa LV_OPA_60`, plus a darker edge:
  - `radius LV_RADIUS_CIRCLE`;
  - `border_color TC(SCRIM)`, `border_width 44`, `border_opa LV_OPA_50`.
- **Title:** `TF(UI_28)`, width 250, `TOP_MID` y=52, scrolling.
- **Artist:** `TF(UI_16)`, `TC(TEXT_SECONDARY)`, width 220, y=94.
- **Play/pause:**
  - an 80×80 circle at `TOP_MID` y=140;
  - `bg TC(ON_ACCENT)`, `LV_OPA_COVER`;
  - glyph `TC(CANVAS)`, held with the existing `LV_STATE_USER_3` state-style trick;
  - pad_top tuned so the glyph sits centred.
- **Prev/next:** `TF(UI_36)`, `TOP_MID` x=±112, y=158, `ext_click_area 16`.
- **Key row:**
  - `round_key(…, 52)` at `TOP_MID` y=246, x = −72 (mode), 0 (+, or the moon for books), +72 (queue);
  - bg `TC(ON_ACCENT)` at `LV_OPA_20`, pressed `LV_OPA_40`.
- **Mode icon:** `TC(ON_ACCENT)` via `LV_STATE_USER_3` on `p->mode_icon`. The "1" badge is unchanged.
- **Ring** (`p->ring`):
  - indicator and main colours set as `LV_STATE_USER_3` styles, so ui.c's accent recolour can't win:
    indicator `TC(ON_ACCENT)` `LV_OPA_COVER`, main `TC(ON_ACCENT)` `LV_OPA_20`;
  - arc width 5 on both parts;
  - knob `bg_opa` transparent;
  - shown only while the controls are: `np_layout` sets `opa` to COVER or TRANSP, and never hides it with
    `LV_OBJ_FLAG_HIDDEN`, because ui.c's seek code reads its coords.
- **Time** (`g_np_time`):
  - a new label in `g_np_ctrl`, `TF(UI_14)`, `TC(TEXT_SECONDARY)`, `TOP_MID` y=306;
  - refreshed in `np_tick` only while `g_np_shown`, from `lv_label_get_text(g_np_elapsed)` and `ui_np_span_ms()`.
- **Page dots:** unchanged, at bottom −12.

- [ ] **Step 1: Write the failing test** `ui/tests/np_time_test.c`. Each case asserts `strcmp(out, expected) == 0`:
  - `("1:24", 281000)` → `"1:24 / 4:41"`
  - `("0:00", 0)` → `"0:00"`
  - `("12:05", -1)` → `"12:05"`
  - `("1:02:03", 3723000)` → `"1:02:03 / 1:02:03"`
  - `("0:59", 59999)` → `"0:59 / 0:59"`. Truncate, as ui.c's `mmss` does.
  - `n=8` with a long result: always NUL-terminated, never overflows.
- [ ] **Step 2: Run and see it fail.** `make -C ui/tests run`. Expected: a compile error, `np_time.h` not found.
- [ ] **Step 3: Implement.** Write `np_time_text` in `ui/np_time.c`, `ui_np_span_ms` in `ui.c`, and the declaration
  in `screens.h`. Run `make -C ui/tests run`. Expected: all PASS.
- [ ] **Step 4: Apply the O1 values above** in `stock_np()`, `np_layout()` and `np_tick()`.
  - Keep `stock_np_progress` a no-op: ui.c already writes the arc value.
  - Store `g_np_ring` and `g_np_time` statics beside `g_np_elapsed`.
- [ ] **Step 5: Verify in the emulator.**
  - Play "Happy End" track 1, open Now Playing, and wait 3 s.
  - Grab the frame. Expected: the bare spinning cover, no ring, no time.
  - Tap the cover and grab again. Expected:
    - the dimmed cover, darker at the edge;
    - the title on one line inside the circle;
    - the artist in grey;
    - a white play/pause disc with a dark glyph;
    - prev and next as large as the mockup;
    - three equal white round keys;
    - a white horseshoe ring with its fill matching the position;
    - "m:ss / 4:41" in the gap.
  - Wait 6 s. Expected: everything hides again.
  - Tap the mode key 5 times, grabbing after each. Expected: the icon is white in every mode, and the "1" shows for
    Repeat One and Single.
  - Skip to the next track and grab. Expected: the icon is still white.
  - Play track 2, whose title is the long "Kimino Koibitoni Nat…". Expected: the title scrolls and is never cut by
    the circle.
- [ ] **Step 6: Review Focus 4, the audiobook.**
  - If the emulator library has a book, open it, tap the cover, and grab.
  - Expected: the moon is in the middle slot at 52 px, and the time and ring follow the chapter.
  - If there is no book, note it in the report and check it on the DISC in Task 4.
- [ ] **Step 7: Commit.**
  `git add ui/np_time.[ch] ui/tests/np_time_test.c ui/tests/Makefile ui/Makefile ui/ui.c ui/screens.h ui/theme_kit_stock.c`
  `git commit -m "Stock Now Playing controls: stronger edge dim, white keys, progress ring and time"`

### Task 4: Device build and hand-off

**Files:** none new.

- [ ] **Step 1: Run the device build.** `tools/diskos-device/build.sh`. Expected: it ends with the md5 line and
  shows no `warning:` and no `check-theme: FAIL`.
- [ ] **Step 2: Run the host tests once more.** `make -C ui/tests run`. Expected: all PASS.
- [ ] **Step 3: Ask the owner before deploying.** Ask for the current Debug Mode password, then run
  `diskos/tools/diskos-deploy.sh work/diskos-device/mq_ui`. Expected: `deployed OK … mq_player alive`.
- [ ] **Step 4: Owner's hand check on the DISC.**
  - Swipe the carousel quickly: no stutter.
  - Tap the cover: the controls appear, and the cover keeps spinning smoothly underneath.
  - Turn the cover: the jog still seeks.
  - An audiobook, if one is on the card.
- [ ] **Step 5: Commit the spec and plan docs** with the code, if the owner wants them committed.
