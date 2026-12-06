# Stock theme: a quiet screen for Bluetooth receiving

Design agreed in conversation on 2026-12-06. Owner's choices: layout C of the mockup without the clock, the saver's
image as background, and no track number for apps that send no title. Builds on the USB DAC panel
(`2026-12-06-stock-dac-screen-design.md`).

## Why

When the Disc receives audio from a phone (Source > Bluetooth Receiving) the owner uses it as a speaker. The UI in
that mode is the ordinary local UI, none of which does anything while the phone supplies the audio. The owner wants
the same calm screen as in USB DAC mode, showing what is playing when the phone says so.

## What the Disc receives (read live from the Disc on 2026-12-06, iPhone, A2DP/AVRCP)

BlueZ's `org.bluez.MediaPlayer1` on `/org/bluez/hci0/dev_<MAC>/player2` carries, per app:

| | Spotify | YouTube Music |
|---|---|---|
| Title, Artist, Album | yes | **no** (two samples 18 s apart) |
| Duration, Position (advances), Status | yes | yes |
| TrackNumber | yes | yes (and NumberOfTracks) |
| Repeat, Shuffle | yes | not seen |
| Player Name | "Spotify" | "YouTube Music" |

No cover art reaches the Disc (no BIP). Audio is AAC 44.1 kHz (SBC also offered). Other apps are unverified.

## Goals

- **A Bluetooth content for the same panel the DAC screen uses** (one panel, two contents: the Home hook, the saver
  gate, the battery row, the image background and the dim-then-off behaviour are identical). Stock theme only.
- **Layout C without the clock**, 360x360 round, black by default, `TC(...)`/`TF(...)` only:
  - battery glyph and percentage near the top (as on the DAC screen);
  - the title in large type, one line, cut with an ellipsis when too long; the artist under it, smaller and grey;
  - a thin progress bar under them (position over duration), no time labels;
  - no clock, no album, no track number, no shuffle/repeat marks.
- **An app that sends no title** (YouTube Music): the app's name stands in for the title ("YouTube Music"); no artist
  line, no track number; the progress bar stays.
- **Connected but nothing playing** (no player object, or no status): "Bluetooth" and "Waiting for a song from the
  phone", no bar.
- **Paused:** the same content with the bar frozen.
- **Background = the saver's image**, exactly as on the DAC screen (Custom saver only, the saver's own checks, a dark
  veil); otherwise black.
- **Dim, then off, like the saver**, via the existing idle chain; the saver never opens over the panel; a touch wakes it.
- **Way out:** swipe down from the top, Quick Settings > Source > Local Playback; Home comes back as usual.
- Other themes and the USB DAC content are unchanged.

## Non-goals

- Cover art, lyrics, queue, or controls (play/pause/next) on this screen.
- Telling which phone it is beyond what the Disc already stores; fixing the phone app that sends no title.
- Changing the Bluetooth stack, codec choice or `bluetoothd` (it crashed once on a reconnect this session; that is
  stock firmware and out of scope).
- Other receive modes (AirPlay keeps its receiver view; a metadata-rich AirPlay screen is a separate piece of work).

## Anti-goals (any of these makes it a failure)

- Home or the library visible while Bluetooth receiving is active, or the panel still showing after Local is
  confirmed; a stuck screen with no way back to Local.
- A made-up title, artist or position: an unknown field is left out, never guessed; a stale song shown after the
  phone moved on or disconnected.
- Stutter in the UI, or a hang, from reading the phone's state: a dead or slow `bluetoothd` must leave the screen on
  "waiting", never block the UI thread.
- Work (process spawns, polling) while the panel is dark or off.
- Garbled or empty text for a Japanese or other non-Latin title (the Disc's UI fonts must cover it).
- Text clipped by the round bezel; the panel never dimming or switching off.

## Constraints

- LVGL 9.2 software renderer on MIPS; no per-frame scaling or re-rendering. One progress update per second at most.
- Colours through `TC(...)`, fonts through `TF(...)` (`make -C ui check-theme`).
- New pure logic (choosing what to show from the player fields; the title fallback; the position estimate) gets host
  tests in `ui/tests`.
- Reading the phone's state must not run on the UI thread and must be bounded (the UI already has a bounded child
  process facility, `procrun.c`, used by `bt.c` for `bluealsa-cli`); at most one read in flight.
- Deploying to the DISC needs the owner's explicit OK each time.

## Approaches considered

1. **A second content on the existing DAC panel. Chosen.** Reuses everything that already passed review there;
   the cost is making the panel switch contents by source.
2. A separate Bluetooth panel. Duplicates the Home hook, the saver gate, the image and the battery row.
3. Extend the AirPlay receiver view (`receiver.c`). It is built for a different phase/generation state machine and
   knows only Local and AirPlay; too heavy.

## Calls made without the owner (change any of them)

- The battery glyph stays at the top (the owner said no clock, not no battery).
- Title and artist only: album, shuffle and repeat are left out, as in the mockup.
- "Waiting for a song from the phone" and "Bluetooth" as the idle wording.
- The app's name replaces a missing title; if there is neither a title nor an app name, the idle wording shows.
- The position is estimated between reads (position plus elapsed time while playing) so the bar moves smoothly
  without reading the phone more than every few seconds.

## Left to the builder

- Where the data is read from: BlueZ over D-Bus (verified live; `dbus-send` exists on the Disc) through `procrun`,
  or from the player's own IPC frames if they carry the same fields (not checked; a frame log would show it).
- How Bluetooth receiving is detected, including after a UI restart while the phone is connected
  (`ui_detect_source_mode()` reads 0 for Bluetooth today; the a607 mode 6 announcement and the running
  `bluetoothd --mode=sink` are candidates).
- The poll interval, and the font check for a Japanese title on the Disc (test with "言えない").
- Exact sizes and positions (start from the owner-approved mockup C).
