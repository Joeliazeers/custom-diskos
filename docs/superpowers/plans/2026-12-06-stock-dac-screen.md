# Stock DAC screen — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In the Stock theme, while the Disc is a USB sound card, Home shows a calm DAC display (volume ring, time, "USB DAC" and sample rate, battery) over the saver's Custom image, and goes back to the normal Home when Local returns.

**Architecture:** A full-size, opaque panel is the last child of Home's root (built from the Stock home hook, hidden by default). A 1 Hz tick shows it while DAC mode is detected. Pure helpers (`dacinfo.c`) hold the testable logic. The existing idle chain dims and switches off the panel; the saver is simply not opened over the panel. The background reuses the Custom saver's image loader.

**Tech Stack:** C, LVGL 9.2 (software renderer, MIPS), host tests in `ui/tests` (fork per case, ASan/UBSan), emulator at `localhost:8081`.

**Spec:** `docs/superpowers/specs/2026-12-06-stock-dac-screen-design.md`

**Plan note (ruling):** the spec says "a dedicated screen" and leaves the mechanism to the builder. This plan puts the panel inside Home's root, not behind a new `SCR_` id. Home is the root of the nav stack, so Back, the Home swipe and `screen_home()` all land on it, which keeps the "Home never shows in DAC mode" anti-goal true without touching `nav_swipe_ok`, `go_home` or the screen manager. A separate `SCR_DAC` would let a Back swipe reveal the real Home. Cost if wrong: none for the user; it is an internal choice.

## Global Constraints

- Colours only through `TC(...)`, fonts only through `TF(...)` (`make -C ui check-theme`).
- No per-frame scaling or re-rendering; the ring is an `lv_arc`, drawn once per value change.
- Stock-only: new kit flag `dac_screen`, default 0 for every other theme.
- The Disc never invents a value: when the rate or the connection state is unknown, that line is left out.
- The panel never opens `SCR_SAVER`; the existing dim and screen-off timings apply unchanged, and a touch only wakes.
- The `aa1b` payload and the ALSA stream names are unverified on a real Disc; every use is best-effort and fails to "line left out".
- Never deploy to the DISC without the owner's explicit OK.

## Review Focus

- Rate unknown (no stream, `closed`, garbage): no rate line and no layout jump. Test: Task 1 `rate_text_unknown`, `parse_closed`, `parse_garbage`; Task 2 emulator step.
- Volume above the cap, or a cap lowered below the current volume: the ring is full, never past full. Test: Task 1 `ring_clamps`.
- 12-hour time ("12:47 PM") fits inside the ring without touching it. Test: Task 2 emulator step with `time_24h=0`.
- Battery unknown (-1), 100 %, or charging: glyph and text stay inside the bezel. Test: Task 2 emulator steps.
- Several ALSA streams (playback ones, closed ones): only the first running capture stream is read. Test: Task 1 `scan_picks_running_capture`.
- Saver timeouts elapse while the panel is up: the panel stays, no saver screen replaces it, a touch never navigates. Test: Task 2 emulator step (30 s timers).

---

### Task 1: Pure helpers

**Files:**
- Create: `ui/dacinfo.h`, `ui/dacinfo.c`, `ui/tests/dacinfo_test.c`
- Modify: `ui/tests/Makefile` (new test target, as for `qspage_test`), `ui/Makefile` (`dacinfo.c` into `APP_SRCS`), `ui/.gitignore` (`tests/dacinfo_test`)

**Interfaces:**
- Produces (all pure except `dac_scan_asound`, which only reads files under `root`):
  - `int dac_ring_permille(int vol, int cap);` arc fill 0..1000; `cap <= 0` or `vol <= 0` gives 0, `vol >= cap` gives 1000.
  - `void dac_rate_text(char *out, size_t cap, int hz, int ch);` "96 kHz · 2 ch", "44.1 kHz · 2 ch", "352.8 kHz"; `hz <= 0` gives ""; `ch <= 0` drops the channel part. The separator is " · " (UTF-8 middle dot).
  - `int dac_parse_hw_params(const char *text, int *hz, int *ch);` the kernel `hw_params` text; 1 only when the stream is not `closed` and a `rate:` was read; `ch` stays 0 when absent.
  - `int dac_scan_asound(const char *root, int *hz, int *ch);` walks `root/card*/pcm*c/sub*/hw_params` (capture only, never `pcm*p`), returns 1 and the values of the first running one.
  - `int dac_mode_wanted(int detected_mode, int forced);` 1 when `detected_mode == 1` or `forced != 0`.

- [ ] **Step 1: Write the failing test `ui/tests/dacinfo_test.c`** in the style of `qspage_test.c`. Cases: `ring_clamps` (45/90 → 500; 200/90 → 1000; -5/90 → 0; 10/0 → 0); `rate_text_formats` (44100,2 → "44.1 kHz · 2 ch"; 48000,2 → "48 kHz · 2 ch"; 96000,0 → "96 kHz"; 352800,2 → "352.8 kHz · 2 ch"); `rate_text_unknown` (0,2 → ""; a 4-byte buffer is never overrun); `parse_running` ("access: RW_INTERLEAVED\nchannels: 2\nrate: 48000 (48000/1)\n" → 1, 48000, 2); `parse_closed` ("closed\n" → 0); `parse_garbage` ("", "rate: x" → 0); `parse_no_channels` ("rate: 44100 (44100/1)\n" → 1, 44100, 0); `scan_picks_running_capture` (a temp tree: `card0/pcm0p/sub0/hw_params` running, `card1/pcm0c/sub0/hw_params` closed, `card2/pcm0c/sub0/hw_params` running at 96000/2 → 1, 96000, 2; a tree with only closed or playback streams → 0; a missing root → 0); `mode_wanted` (1,0 → 1; 0,0 → 0; 0,1 → 1; -1,0 → 0).
- [ ] **Step 2: Run it and see it fail.** Run: `make -C ui/tests run`. Expected: build error, `dacinfo.h` missing.
- [ ] **Step 3: Implement the five functions** in `ui/dacinfo.c` (licence lines as in `ui/qspage.h`); wire the Makefiles and `.gitignore`. `dac_rate_text` prints whole kHz without a decimal and otherwise one decimal (hz/100 % 10).
- [ ] **Step 4: Run the suite.** Run: `make -C ui/tests run`. Expected: every test PASS (the new one 100 %), 0 FAIL.
- [ ] **Step 5: Commit** `DAC screen: pure helpers for the ring, rate line and stream scan`.

### Task 2: The panel

**Files:**
- Create: `ui/dacscreen.h`, `ui/dacscreen.c`
- Modify: `ui/theme_kit.h` (field `int dac_screen;` beside `qs_pages`), `ui/theme_kit_stock.c` (`.dac_screen = 1`; call `dacscreen_create(p->root)` at the end of `stock_home`, only when the flag is set; set `.home_clock` to a function that forwards to `dacscreen_set_clock`), `ui/main.c` (a 1 Hz call to `dacscreen_tick()` in the main loop; `dacscreen_set_battery(batt, charging)` beside `home_set_status(...)` at the line `home_set_status(batt, charging, wifi, bt);`; the saver gate), `ui/Makefile`

**Interfaces:**
- Consumes: Task 1; `ui_detect_source_mode()`, `power_battery_capacity()`, `ipc_get_state()` (`volume`), `vol_cap(cfg_get_int("max_vol", ...))` as `ui.c` uses it for the volume dial.
- Produces:
  - `void dacscreen_create(lv_obj_t *home_root);` builds the hidden panel as the last child; resets every static pointer first (a rebuilt Home calls it again).
  - `void dacscreen_tick(void);` once a second: `want = dac_mode_wanted(ui_detect_source_mode(), cfg_get_int("dac_screen_force", 0))` (a hidden test seam, not in Settings); shows or hides the panel when `want` changes; while shown, refreshes the volume ring and "Vol N", and the rate line from `dac_scan_asound("/proc/asound", ...)`, using only changed-value setters.
  - `int dacscreen_shown(void);` 1 while the panel is up.
  - `void dacscreen_set_clock(const char *text);` and `void dacscreen_set_battery(int pct, int charging);` store the values and update the labels when shown.
- Layout (mockup B, 360x360): `lv_arc` 8 px along the edge, 270 degrees open at the bottom, track `TC(CONTROL_TRACK)`, fill `TC(CONTROL_KNOB)`, no knob, not clickable; battery glyph and "NN %" centred near y 52 (with a charging mark when charging; nothing when `pct < 0`); time 72 px, weight 300, centred at about y 112; "USB DAC" about y 204; the rate line (grey, hidden when empty) about y 236; "Vol N" in the ring's bottom gap about y 300. The panel is opaque `TC(CANVAS)`, clickable, so it takes the touches Home's carousel would.
- The saver gate: in `main.c` the local `saver_ok` becomes `(!art_saver || playing) && !dacscreen_shown()`. Dimming and the screen-off timer stay as they are.

- [ ] **Step 1: Capture the baseline.** Emulator with Stock and no `dac_screen_force`: save frames of Home. Expected: nothing changes after this task (compare at Step 6).
- [ ] **Step 2: Implement** the files and edits above. Guard every `lv_` call on a NULL panel so a theme without the flag costs nothing.
- [ ] **Step 3: Build and look.** Run: `tools/diskos-emu/build.sh`; add `dac_screen_force=1` to `/work/rootfs/usr/data/diskos.conf` in the `diskos-stock` container; `tools/diskos-emu/restart.sh`. Expected: Home shows the panel within 2 s; time ticks; ring matches the volume (press volume keys through the viewer); no rate line (emulator has no UAC stream); no overlap with the bezel.
- [ ] **Step 4: Check the edge cases.** Set `time_24h=0` and wait for a "12:xx PM" style time; set the battery to 100 % and to charging if the emulator can; expected: text inside the ring, nothing clipped. With `max_vol` 90 and the volume dial dragged to the top, the ring is full and "Vol 90" shows.
- [ ] **Step 5: Check the way out and the saver.** Swipe down from the top: Quick Settings opens over the panel; swipe up: the panel is back. Open Settings from Quick Settings, then Back, then the Home swipe: always the panel, never the carousel. With `saver_idx=1` and `screenoff_idx=1` (30 s each) wait 40 s: the panel is still the screen (no saver clock), and a tap leaves it where it was.
- [ ] **Step 6: Check the normal case.** Remove `dac_screen_force`, restart. Expected: the carousel Home, pixel-identical to Step 1. Another theme with the force key set shows no panel.
- [ ] **Step 7: Run** `make -C ui/tests run` and `make -C ui check-theme`. Expected: 0 FAIL, no check-theme errors.
- [ ] **Step 8: Commit** `Stock: a quiet DAC panel on Home while the Disc is a sound card`.

### Task 3: Background image

**Files:**
- Modify: `ui/saver.c`, `ui/screens.h`, `ui/dacscreen.c`

**Interfaces:**
- Consumes: the static `cu_start`/`cu_stop`/`cu_asset` in `saver.c` and its own `cu_t`.
- Produces:
  - `int saver_custom_bg_start(lv_obj_t *parent);` builds the Custom saver's installed image (still or GIF, with its alpha) in a 360x360 black box on `parent`, with no overlay group and no weather hold beyond what `cu_start` already takes; returns 0 and builds nothing unless the configured Saver Style is Custom and the image passes the saver's own checks.
  - `void saver_custom_bg_stop(void);` deletes it and releases the hold; safe to call twice.
- `dacscreen.c` builds the image as the bottom child of the panel when it is first shown and whenever it is shown again, stops it when hidden, and adds a `TC(CANVAS)` veil at about 50 % opacity above it so the ring and time stay readable. No image gives plain black.

- [ ] **Step 1: Implement** a bg-only start from `cu_start` (an extra "with overlays" argument, or an empty model; confirm an all-zero `custom_ov_t` builds no overlay group before relying on it). Use its own `cu_t` so the lock screen's Custom and the Preview never share state.
- [ ] **Step 2: Check without an image.** With the force key and Saver Style not Custom: the panel is black. With Saver Style Custom but no installed image: black, no error toast.
- [ ] **Step 3: Check with an image.** Install a PNG and a GIF through Settings > Saver Style > Custom in the emulator (an image on the emulated card). Expected: the panel shows the image under a veil, text readable, no stutter; leaving the panel (force key off, restart) leaves nothing behind. If the emulator cannot install a Custom image, record that as a device-only check and say so in the report.
- [ ] **Step 4: Run** `make -C ui/tests run` and `make -C ui check-theme`. Expected: 0 FAIL.
- [ ] **Step 5: Commit** `DAC panel: the saver's Custom image as background`.

### Task 4: Capture the aa1b evidence

**Files:**
- Modify: `ui/ipc.c`

- [ ] **Step 1: Log the frame.** In the frame dispatcher (beside the `a714` branch), add a branch for a frame starting `aa1b` that writes the raw text to stderr once per distinct payload (`aa1b raw: <frame>`), changes no state, and never blocks. This is only evidence for a later session: the rate shown on the panel comes from `dac_scan_asound`.
- [ ] **Step 2: Check.** Emulator build runs with no new warnings; replaying a fake `aa1b0006...` line through the IPC test helper if one exists (otherwise by code reading) shows the log line and no other effect. Run `make -C ui/tests run`. Expected: 0 FAIL.
- [ ] **Step 3: Commit** `ipc: log raw aa1b frames for the DAC rate investigation`.

### Task 5: Verify and build for the DISC

**Files:** none changed unless a check fails.

- [ ] **Step 1: Run the host suite and the theme check.** Run: `make -C ui/tests run` and `make -C ui check-theme`. Expected: 0 FAIL; no check-theme errors.
- [ ] **Step 2: Build the device UI.** Run: `tools/diskos-device/build.sh`. Expected: no new warnings; note the md5 of `work/diskos-device/mq_ui`.
- [ ] **Step 3: Report** the result, the device-only checks still open (rate source, volume frame, real UAC mode switch, dim and screen-off, image on the panel, `aa1b` log from a real PC), and ask the owner before deploying. Do not deploy.
