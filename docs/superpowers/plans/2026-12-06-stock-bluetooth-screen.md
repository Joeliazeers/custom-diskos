# Stock Bluetooth Receiving Screen Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** While the Disc receives audio from a phone (Source > Bluetooth Receiving), the Stock theme shows a quiet panel with the song's title and artist, a thin progress bar and the battery, over the saver's image, dimming then switching off like the saver.

**Architecture:** The USB DAC panel (`ui/dacscreen.c`) becomes a panel with two contents. A new pure module `ui/btmedia.c` parses BlueZ's `org.bluez.MediaPlayer1` property dump (the text `dbus-send` prints), decides what to show, estimates the position between reads, and detects a running `bluetoothd --mode=sink`. The panel reads the phone's state through the bounded child-process facility (`procrun.c`), one read in flight, every 3 s, never while the panel is dark.

**Tech Stack:** C, LVGL 9.2 (software renderer, MIPS), host tests in `ui/tests` (fork per case, ASan/UBSan), emulator at `localhost:8081`.

**Spec:** `docs/superpowers/specs/2026-12-06-stock-bluetooth-screen-design.md` (builds on `2026-12-06-stock-dac-screen-design.md`)

## Global Constraints

- Colours only through `TC(...)`, fonts only through `TF(...)` (`make -C ui check-theme`). User text (title, artist) uses a `TF(USER_*)` or `TF(HEADER)` face: those carry the CJK fallback.
- No per-frame scaling or re-rendering; the panel changes at most once a second.
- The phone's state is read off the UI thread through `proc_start`/`proc_poll`, bounded (`timeout_ms` 2500, output cap 4096), at most one read in flight.
- No reads, scans or spawns while `ui_screen_backlight_on()` is 0.
- An unknown field is left out, never guessed; a read that yields no player clears the media (idle wording).
- The USB DAC content and every other theme are unchanged; DAC content wins when both would apply.
- Never deploy to the DISC without the owner's explicit OK.

## Review Focus

- An app that sends no title (YouTube Music): the app's name is the title line, no artist line, no track number, the bar stays.
- A read that fails, times out, or finds no player (phone gone, `bluetoothd` dead) leaves "Bluetooth / Waiting for a song from the phone" with no bar, never the last song.
- A Japanese title ("言えない") draws in full; a very long title is cut with an ellipsis on one line and stays inside the round bezel.
- Paused or stopped: the bar stops; the position never runs past the duration or below zero; an unknown duration hides the bar.
- Bluetooth receiving is found after a UI restart (a running `bluetoothd --mode=sink`), and `--mode=source` (the Disc playing to headphones) does not trigger the panel.

---

### Task 1: The pure Bluetooth media module

**Files:**
- Create: `ui/btmedia.h`, `ui/btmedia.c`, `ui/tests/btmedia_test.c`
- Modify: `ui/tests/Makefile` (target `btmedia_test`, add to `run` and `clean`, as for `dacinfo_test`), `ui/Makefile` (`$(APP)/btmedia.c` into `APP_SRCS`), `ui/.gitignore` (`tests/btmedia_test`)

**Interfaces:**
- Produces (all pure; strings are UTF-8, always terminated):
  - `typedef struct { int have_player; char app[64], title[160], artist[160]; int playing; long position_ms, duration_ms; } bt_media_t;`
  - `int btmedia_parse(const char *text, bt_media_t *out);` parses the text `dbus-send --print-reply ... GetAll string:org.bluez.MediaPlayer1` prints; returns 1 and `have_player = 1` when at least a `Name` or a `Status` key was read, else 0 with `*out` zeroed. Keys: `Name` (app), `Status` (`playing` sets `playing`, anything else clears it), `Position`, and inside the `Track` array `Title`, `Artist`, `Duration`. A key's value is the next `variant` line; `variant array [` is skipped; unknown keys are ignored; a title longer than the buffer is cut at a UTF-8 character boundary.
  - `typedef struct { char line1[160], line2[160]; int idle; } bt_view_t;`
  - `void btmedia_view(const bt_media_t *m, bt_view_t *v);` `m` NULL or `have_player == 0` gives `idle = 1` and empty lines. Else a non-empty title gives `line1 = title`, `line2 = artist` (may be empty); else a non-empty app gives `line1 = app`, `line2 = ""`; else `idle = 1`.
  - `long btmedia_position(const bt_media_t *m, long elapsed_ms);` the position now: `position_ms + elapsed_ms` while `playing`, else `position_ms`; clamped to `[0, duration_ms]` when `duration_ms > 0`, to `>= 0` otherwise.
  - `int btmedia_bar_permille(long position_ms, long duration_ms);` 0..1000, or -1 when `duration_ms <= 0` (no bar).
  - `int btmedia_sink_active(const char *proc_root);` 1 when some `proc_root/<pid>/cmdline` (only all-digit directory names) contains both `bluetoothd` and `--mode=sink` (the NUL separators read as spaces); 0 otherwise, including a missing root.
  - `#define BTMEDIA_CMD ...` the shell command the panel runs: finds the sink's device from `bluealsa-cli list-pcms` (the `dev_XX_XX_XX_XX_XX_XX` part of `.../a2dpsnk/...`), finds the `playerN` node under `/org/bluez/hci0/<dev>` with `dbus-send ... Introspect`, and prints that player's `GetAll string:org.bluez.MediaPlayer1`; prints nothing when there is no device or no player. It is read-only and ends in a plain `exit 0`.

- [ ] **Step 1: Write the failing test `ui/tests/btmedia_test.c`** in the style of `dacinfo_test.c`. Embed two real dumps as string literals: the YouTube Music one (`Name` "YouTube Music", `Position` 58945, `Status` "playing", `Track` with `Duration` 224001, `TrackNumber` 6, `NumberOfTracks` 23, no Title) and the Spotify one (`Name` "Spotify", `Position` 17001, `Status` "playing", `Repeat` "off", `Shuffle` "alltracks", `Track` with `Title` "言えない", `TrackNumber` 1, `Duration` 204471, `Album` "言えない", `Artist` "MIMiNARI, asmi"), both in `dbus-send` layout (`dict entry(` / `string "Key"` / `variant   string "value"` or `variant   uint32 N`). Cases:
  - `parse_spotify`: returns 1; app, title, artist as above; `playing` 1; position 17001; duration 204471.
  - `parse_youtube_music`: returns 1; app "YouTube Music"; title and artist empty; duration 224001; position 58945.
  - `parse_paused_and_other_status`: `Status` "paused", "stopped" and "forward-seek" each give `playing` 0.
  - `parse_no_player`: `""`, NULL, an error line (`Error org.freedesktop.DBus.Error.UnknownObject: ...`) and garbage each return 0 with `have_player` 0 and empty strings.
  - `parse_truncated_and_long`: a dump cut mid-entry still returns what was read before the cut (no crash); a 400-byte title is cut to the buffer at a UTF-8 boundary (the copy stays valid UTF-8 and terminated).
  - `view_title_artist`: Spotify gives `line1 "言えない"`, `line2 "MIMiNARI, asmi"`, `idle` 0.
  - `view_app_name_fallback`: YouTube Music gives `line1 "YouTube Music"`, `line2 ""`, `idle` 0.
  - `view_idle`: NULL, `have_player` 0, and a player with no title and no app all give `idle` 1 and empty lines.
  - `position_estimate`: playing at 17001 with 3000 elapsed gives 20001; paused ignores elapsed; elapsed past the duration clamps to the duration; a negative elapsed or position gives 0; unknown duration (0) only clamps below.
  - `bar_permille`: 17001/204471 gives 83; position past duration gives 1000; duration 0 or negative gives -1; position 0 gives 0.
  - `sink_active`: build a fake root in a temp dir with `1/cmdline` = `/usr/project/bluetoothd\0-n\0--mode=sink\0` gives 1; only `--mode=source` gives 0; an unrelated process, a non-numeric directory (`self/cmdline` with the sink text) and a missing root give 0.
- [ ] **Step 2: Run it and see it fail.** Run: `make -C ui/tests run`. Expected: build error, `btmedia.h` missing.
- [ ] **Step 3: Implement the interfaces** in `ui/btmedia.c` (licence and header-guard lines as in `ui/dacinfo.h`); line-by-line parse, a key being the last `string "..."` line that is not a `variant` line. Wire the Makefiles and `.gitignore`. `BTMEDIA_CMD` is a single C string literal in `btmedia.h`.
- [ ] **Step 4: Run the suite.** Run: `make -C ui/tests run`. Expected: every test PASS (the new suite 100%), 0 FAIL.
- [ ] **Step 5: Commit** `Bluetooth screen: pure parser, view rules and sink detection`.

### Task 2: The Bluetooth content on the panel

**Files:**
- Modify: `ui/dacscreen.c`, `ui/dacscreen.h` (header comment only), `ui/Makefile` only if a file is added (none planned)

**Interfaces:**
- Consumes: `bt_media_t`, `bt_view_t`, `btmedia_parse`, `btmedia_view`, `btmedia_position`, `btmedia_bar_permille`, `btmedia_sink_active`, `BTMEDIA_CMD` (Task 1); `proc_start(const char *cmd, int timeout_ms, int cap)`, `proc_poll(unsigned handle, char *out, int cap)`, `proc_cancel(unsigned)` from `procrun.h`; `ui_screen_backlight_on()` (declared in `system.h`); `cfg_get_str` (`config.h`).
- Produces: no new public functions. `dacscreen_shown()` is now true while either content is up.

- [ ] **Step 1: Add the Bluetooth content** to the panel: a title label (one line, `LV_LABEL_LONG_DOT`, 280 px wide, centred, a `TF(USER_20)`-class face, `TC(TEXT_PRIMARY)`), an artist label (same width, `TF(USER_16)`, `TC(TEXT_SECONDARY)`), and a progress bar (a 180x6 track in `TC(CONTROL_TRACK_STRONG)` with a fill in `TC(CONTROL_FILL)`, centred). Start from these positions on the 360x360 panel: battery row as now, title near y 140, artist near y 176, bar near y 226; adjust on emulator frames. The clock label, "USB DAC" and the rate line belong to the DAC content only.
- [ ] **Step 2: Choose the content each tick.** `kind = dac_mode_wanted(...) ? DAC : (bt_screen_force || btmedia_sink_active("/proc")) ? BT : none`, where `bt_screen_force` is the hidden config key (`cfg_get_int("bt_screen_force", 0)`). Show the matching labels and hide the other content's; kind none hides the panel as today (and stops the image). If `!ui_screen_backlight_on()` the tick returns before any read, scan or spawn (the shown state stays as it was).
- [ ] **Step 3: Read the phone's state.** While kind is BT and the panel is lit, every third tick, if no read is in flight, start one `proc_start(BTMEDIA_CMD, 2500, 4096)`; each tick `proc_poll` it. A finished read is parsed with `btmedia_parse`; whatever does not parse as a player (including failure, timeout, truncation, empty output) clears the media (idle). Hidden test seam: when `bt_screen_force` is set and `cfg_get_str("bt_screen_fake", "")` names a file, read that file's text instead of spawning (so the real parser runs in the emulator); a missing file is "no player". Remember the monotonic time of the last good read.
- [ ] **Step 4: Paint it.** From `btmedia_view`: title line and artist line (the artist label hidden when empty); idle shows `tr("Bluetooth")` and `tr("Waiting for a song from the phone")` in the two label slots and no bar. The bar's fill width is `180 * btmedia_bar_permille(btmedia_position(&m, now - last_read), m.duration_ms) / 1000`, the bar hidden for -1 or idle. Use `ui_label_set_changed` and set the bar only when its width changes.
- [ ] **Step 5: Check Spotify.** Build the emulator (`tools/diskos-emu/build.sh`), put the Spotify dump from Task 1 in a file inside the emulator's rootfs, set `bt_screen_force=1` and `bt_screen_fake=<that file>` in `diskos.conf`, restart. Expected: the battery, "言えない" large, "MIMiNARI, asmi" under it, a bar at about 8 %, no clock, no track number. Take frames 6 s apart: the bar advances.
- [ ] **Step 6: Check YouTube Music, idle, long title.** The YouTube Music dump: "YouTube Music" as the title, no artist line, no track number, the bar at about 26 % (58945/224001). Remove the file: "Bluetooth" and the waiting line, no bar, nothing stale. A Spotify dump with a 90-character title: one line cut with an ellipsis inside the round bezel. A dump with `Status` "paused": two frames 6 s apart show the same bar.
- [ ] **Step 7: Check the shared behaviour.** With the saver set to Custom and an image installed (as for the DAC panel): the image shows under the veil behind the Bluetooth content. With `dac_screen_force=1` as well, the DAC content shows (it wins). With neither force key, Home is unchanged. A Saver timeout of 30 s with the panel up: the panel stays and no saver opens.
- [ ] **Step 8: Run** `make -C ui/tests run` and `make -C ui check-theme`. Expected: 0 FAIL.
- [ ] **Step 9: Commit** `Stock: the Bluetooth receiving content on the quiet panel`.

### Task 3: Verify and build for the DISC

**Files:** none changed unless a check fails.

- [ ] **Step 1: Run the host suite and the theme check.** Run: `make -C ui/tests run` and `make -C ui check-theme`. Expected: 0 FAIL; no check-theme errors.
- [ ] **Step 2: Prove the command on the Disc, read-only.** If the Disc is reachable over SSH with a phone connected and playing, run `BTMEDIA_CMD` there, save its output and feed it to `btmedia_parse` through a throwaway host harness in the scratchpad. Expected: the title, artist and position match what the phone is playing. If the Disc is not reachable, record that the command is unverified on the Disc.
- [ ] **Step 3: Build the device UI.** Run: `tools/diskos-device/build.sh`. Expected: no new warnings; note the md5 of `work/diskos-device/mq_ui`.
- [ ] **Step 4: Report** the result, the device-only checks (a real Bluetooth receive session; finding sink mode after a UI restart; dim and off on the Bluetooth content; a Japanese title on the real font; a phone that stops playing or disconnects), and ask the owner before deploying. Do not deploy.
