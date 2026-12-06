# Stock theme: AirPlay receiving drawn like Now Playing

Design agreed in conversation on 2026-12-06. Owner's choices: the AirPlay view looks like the Stock Now Playing
(without lyrics), the cover turns, Beam is hidden, and any bottom control the receiver cannot honour is not shown.

## Why

While the Disc receives AirPlay, the Stock theme draws Default's composition (a ring around a small framed cover,
text under it, three keys). Everything else in the Stock theme is a full-bleed turning cover with the title above and
round keys below. The owner wants AirPlay to feel like the same product.

## What the receiver can and cannot do (read from the code)

- Transport: only previous, play/pause, next (`0201000C0002`, `...0000`, `...0001`, sent by `ui_receiver_transport`).
  There is no shuffle, repeat or queue frame for a receiver: AirPlay sends the item that is playing (title, artist,
  album, cover, position, state), never the sender's queue or play order. So **no shuffle, repeat, queue, favourite,
  sleep, Beam or lyrics** on this view.
- Cover: `receiver_art_*` gives a decoded cover for the current item, or none. Position and duration come through
  `receiver_progress` and are shown only when trusted (`rx_state_t.show`).
- Paused is the state byte (0 = playing, nonzero = paused); the view already derives `paused`.

## Goals

- **A `receiver` hook for the Stock kit** (`theme_kit_t.receiver`, called each tick with `rx_parts_t` and `rx_state_t`).
  For RX_RECEIVING and RX_PAUSED it lays the view out like Stock Now Playing; RX_WAITING gets the same calm styling;
  RX_OTHER (starting, Wi-Fi lost, failed, returning) keeps Default's placement, as the hook contract says.
- **The cover edge to edge** (360 px, round panel), under the same dark scrim as Stock Now Playing, **turning
  clockwise while playing** and still while paused, at the same speed (`NP_SPIN_MS_PER_REV`) and with the same
  cost rules (no new angle while a page slides; nothing while the panel is dark).
- **Title and artist** where Stock Now Playing puts them (title 28 px scrolling, artist 16 px), the album left out,
  as Stock does. No title: the same fallback text Default uses.
- **Controls:** previous, play/pause, next, round white keys as in Stock. Nothing else: no mode, favourite, sleep or
  Beam. A tap on the cover shows or hides the controls; they hide on their own after the same idle time.
- **Progress:** a thin display-only ring, shown with the controls, only when the progress model is trusted (no
  trusted position: no ring, no times). No seek, no knob (the hook contract forbids it, and the receiver has no seek).
- No cover (the sender sent none, or it is not decoded yet): a dark panel with the AirPlay glyph, never a made-up
  picture.
- Other themes and every non-receiving state behave exactly as today.

## Non-goals

- Lyrics, queue, shuffle, repeat, favourite, sleep, Beam, seeking, volume changes from this view.
- Changing what the receiver module, `ipc.c` or the player do.
- A different look for the waiting / failed / Wi-Fi-lost / returning states beyond what the hook contract allows.

## Anti-goals (any of these makes it a failure)

- A control that does nothing or lies: every key shown must send its frame; the exit-to-Local path (`key[4]`) and
  Wi-Fi retry (`key[3]`) stay reachable in the states that need them.
- A cover from the previous track shown for the new one longer than Default already does (the art key binds it), or a
  cover that is not what the sender sent.
- Stutter: the turning cover must cost no more per frame than Stock Now Playing's, and must stop while paused, while
  the panel is dark, and while a page slides.
- Text clipped by the round bezel; unreadable text on a bright cover (same scrim as Stock Now Playing).
- The turning cover left running (a timer, a buffer) after receiving ends, or Home / Now Playing broken after a
  receive session.
- Leaving the Local view with Stock's local controls visible while receiving.

## Constraints

- LVGL 9.2 software renderer on MIPS. Colours through `TC(...)`, fonts through `TF(...)` (`make -C ui check-theme`).
- The hook is called every tick: guarded setters only; it must not retain `rx_state_t`.
- Pure logic (what the controls show for a state, the spin angle from playing/paused/elapsed) gets host tests.
- Deploying to the DISC needs the owner's explicit OK each time.

## Approaches considered

1. **A Stock `receiver` hook that re-lays out the existing receiver view. Chosen.** Reuses the receiver state machine,
   the cover and art key binding, the exit paths and the existing hook contract; the cost is the turning cover.
2. A new receiving screen. Duplicates the state machine and every exit path. Rejected.
3. Turn the cover with LVGL's image rotation. Software rotation of a full-screen image every frame is what Stock
   Now Playing avoids with a pre-turned copy; too slow here. Rejected.

## Calls made without the owner (change any of them)

- Progress is a thin ring (as in Stock) shown with the controls, not a bar, and only with a trusted position.
- Paused: the cover stops turning and shows dimmer (as Default's 75 % opacity), the play key shows play.
- Title scrolling and sizes copy Stock Now Playing; no album line.
- Beam hidden also in the Quick Settings tile while receiving is not changed here (out of scope).

## As built (2026-12-06)

- `art_receiver_sharp` (art.c) decodes the receiver's cover snapshot to 360 px BGRA in the helper's saver mode; the shared
  snapshot code also serves `art_receiver_decode`. `sharp_cover_set_receiver` (saver.c) makes it the sharp cover through the
  existing worker, so Stock's `sharp_cover_turned` turns it as for a local track.
- The Stock `receiver` hook (theme_kit_stock.c) moves Default's parts into a holder that shows for every state but
  receiving and paused, and builds its own cover, scrim, ring, title, artist, time and three keys. Waiting stays Default's.
- Verified in the emulator through a build-only seam (`DISKOS_RX_SEAM`, `rx_fake=<scene>`, never in the device build): layout,
  paused, no cover, long title, Wi-Fi lost, waiting, and the spin on a stand-in 360 px picture. NOT verified: the real
  decode of an iPhone/Mac cover, and a real AirPlay session (device only).

- Owner's call after the first run on the Disc: while Stock is receiving AirPlay the Home and Back swipes are locked to the
  receiving view, as the DAC and Bluetooth panels hold Home (`rx_locked()` in main.c). The ways out are Options (swipe
  left: Return to Local, Source), Quick Settings and Return to Local. A screen opened over it returns to it on a Home
  swipe. Other themes keep the earlier behaviour.

## Left to the builder

- **How the turned cover is produced.** Stock Now Playing turns `sharp_cover_get()`, a 360 px copy that only the
  local-track path (`saver.c`, `vinyl_worker` on the track's file) fills. Receiver art arrives as an image file
  (`RECEIVER_ART_PATH`) that `art_receiver_decode` copies to a temp file and decodes to the regular (smaller) cover.
  Likely approach: a receiver-keyed 360 px decode into the same sharp buffer through the same helper (`art_run_helper`
  accepts a plain image path, as `art_make_saver` does for sidecar covers), bound by `receiver_art_key`, off the UI
  thread, with the same generation / supersede rules. If the decode cannot be made safe or cheap, fall back to a still
  (not turning) cover and say so; do not ship a slow spin.
- Exact positions (start from Stock Now Playing's: title y 58, artist y 98, keys y ~140-158).
- How the hook reaches `rx_parts_t.key[0..2]` and the turning cover with `g_rx_art` living inside a 148 px frame today.
