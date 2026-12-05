# Stock theme: volume dial, lyrics page and a live lyric line on Now Playing

Design approved in conversation on 2026-12-06. Mockups were made with the visual companion: V1 (volume), L1 (lyrics
page), S2 (lyric shortcut). It follows the Home and Now Playing polish in
`2026-12-06-stock-home-np-polish-design.md`, and uses the same visual language:
- white;
- a thin horseshoe ring at the edge (ui.c's `ARC_SWEEP 286`, open at the bottom);
- the cover behind, dimmed.

## Why

The owner listens while studying, travelling, when bored, and during power cuts. They find the volume dial and the
lyrics page "not nice to look at". Reaching the lyrics now takes three steps: swipe to Options, scroll, then tap
Lyrics. They asked whether a lyrics shortcut fits on Now Playing besides Options.

## Already done (not part of this design)

These are in the working tree, uncommitted, and not yet deployed:
- **Play-order change shows no toast on Stock:** kit flag `mode_quiet`.
- **Max Volume is respected for every level diskOS sends.**
  - `ui/volcap.c` adds `vol_cap()` and `vol_clamp()`, with host tests.
  - `ui_set_volume()` clamps to the cap.
  - The dial's range is 0..cap.
  - Cause: the V2.57 player caps only its own keys at MAX_VOL, and accepts an absolute 0715 level above it.

## Goals

**Volume (V1).** This is the dial that appears when a volume key is pressed or a volume control is used.
- No black disc. The whole screen dims behind the dial. Over Now Playing that is the cover; elsewhere, whatever
  screen is showing.
- The level is a thick white horseshoe ring along the screen edge, the same shape as the progress ring but thicker
  (about 8 px), with a faint track. It is still draggable to set the volume, as today.
- In the centre: a small speaker glyph, the level as a large number, and below it "of 90" (the cap; the device's
  Max Volume setting).
- The cast-target name line keeps working when the output is a remote receiver (Beam/Cast). Its percent display
  stays.
- It hides by itself, as today, about 1.8 s after the last change.
- **Touch while the dial shows (owner's choice "A"):**
  - Only the ring band (about 30 px in from the edge) sets the volume, by dragging along it.
  - A tap anywhere else (the dim or the centre) only closes the dial. It never passes through to the screen
    underneath.
  - While the dial shows, Back and the left-edge back swipe are not available: tap once to close the dial, or
    wait.
  - Other themes keep today's routing, where only presses inside the 200 px disc belong to the dial.

**Lyrics page (L1)**
- The background is the current cover, blurred and darkened (radial, darker at the edge). When there is no cover,
  the background is plain dark.
- At the top in small grey: "title · artist".
- Timed lyrics:
  - the current line is large and white, centred vertically;
  - the other lines fade with distance: the neighbours light grey, farther lines darker;
  - every line stays inside the round screen and never touches the edge or the ring.
- Plain (untimed) lyrics and messages ("No lyrics found.", "Fetching…") use the same background and stay readable
  inside the circle.
- A progress ring at the edge, as on Now Playing.
- The red "Lyrics" header goes. Back stays reachable, as everywhere else in Stock.
- Manual scrolling and the "hold, then come back to the current line" behaviour stay as they are.

**Live lyric line on Now Playing (S2)**
- When the controls are shown and the current track has timed lyrics available locally, one line shows under the
  artist: the line being sung now, prefixed with ♪, in a faint pill.
- It follows the song.
- A tap on it opens the lyrics page.
- With no local timed lyrics (or before the first line), the line is absent and the layout shows no gap.
- **Source (owner's choice "A"):** on every track change, only local lyrics are loaded in the background: the
  sibling `.lrc` file and lyrics embedded in the audio file. Online lyrics (lrclib.net) are still fetched only when
  the lyrics page is opened. Once fetched, that track's live line also shows.
- The layout of title, artist, live line, play key, key row and time must still fit inside the progress ring.
  Today the title is at y=58 (width 210) and the artist at y=98. Elements may move down a little, as in the S2
  mockup.

## Non-goals

- Other themes: unchanged.
- Now Playing at rest: unchanged (bare spinning cover).
- Online lyrics behaviour, the Online Lyrics setting and `PRIVACY.md`: unchanged. No new network traffic.
- Lyric word-by-word highlighting (karaoke).
- A lyrics key in Now Playing's key row. It does not fit within the ring.

## Anti-goals

Any of these makes the change a failure, even if the new look works:
- Stutter. The rules are:
  - nothing new is scaled, blurred or re-rendered per frame;
  - the blur is made once per track, off the draw path;
  - no object `opa` on large parents during animation.
- The volume dial ever lets a level above Max Volume through.
- Extra SD-card reads that block the UI thread. Background loading must use the existing worker and `sd_io_begin()`
  pattern.
- Text clipped by the round edge or crossing the rings.

## Constraints

- LVGL 9.2, software renderer on MIPS. `LV_USE_DRAW_SW_COMPLEX_GRADIENTS` is 0, so there are no true radial
  gradients. The Now Playing dim uses a wide circular border instead.
- Colours only through `TC(...)`, fonts only through `TF(...)` (`check-theme`).
- Lyrics text uses the `USER_*` fonts (CJK fallback), as today.
- `lrc.h` provides `lrc_parse()` and `lrc_index_at()`. `lyrics.c` owns fetching (`lyrics_thread`: local `.lrc`, then
  embedded, then online), the timed view and following.
- The full-size cover for blurring is available as `sharp_cover_get()` (360 px, BGRA).
  `argb_resample()` (`ui/argb_resample.c`) can shrink and grow it: shrink to a few dozen pixels, then grow back, for
  a cheap blur.
- Deploying to the DISC needs the owner's explicit OK each time.

## Approaches

The theme-hook approach was chosen, as for Home and Now Playing.

- **Chosen: Stock styles shared screens through kit hooks.**
  - Add kit hooks so `theme_kit_stock.c` restyles the shared volume dial (ui.c) and lyrics page (lyrics.c).
  - Add two small capabilities to `lyrics.c`:
    - a background local-only load on track change;
    - a getter for the current line's text.
  - The behaviour (drag, cap, auto-hide, fetch, follow) stays in one place.
- **Rejected: Stock builds its own volume and lyrics screens.** It duplicates drag, cap and follow logic, so every
  fix is needed twice, and the Max Volume bug could reappear in one copy.
- **Rejected: restyle the shared screens for all themes.** It changes every other diskOS theme.

## Calls made after the builder check (the designer's, open to the owner's correction)

- **Mockups:** they live outside the repo, in
  `~/code/project/disc-firmware/.superpowers/brainstorm/871377-1796497551/content/vol-lyrics.html` (V1, L1, S2) and
  `tidy.html` (the Now Playing layout they build on).
- **Lyrics background source:** blur the small cover ui.c already decodes on every track change, not
  `sharp_cover_get()`.
  - The full-size cover is only requested while Now Playing is on screen, and is cleared on a track change.
  - A blur needs little resolution anyway.
  - With no cover at all, the background is plain dark.
- **Background local lyrics load:** a separate, short-lived thread with its own state and buffers, using
  `sd_io_begin()` and `sd_io_end()`.
  - It never touches the lyrics page's `g_linflight` slot, `g_lbuf`, or the `g_req` / `g_done_req` tracking, so
    neither can delay or cancel the other.
  - A newer track change supersedes an older load by a generation number.
- **Live line layout:** the slot is decided when the track's local lyrics load, or when the page's online fetch
  lands. It is never decided per lyric line.
  - If the track has timed lyrics, Now Playing uses the S2 layout with a fixed slot: title and artist a little
    higher, the play key, key row and time a little lower.
  - Otherwise it uses today's layout.
  - While watching, only the line's text changes. Nothing moves.
  - During an instrumental pause (an empty timed line) and before the first line, the slot shows nothing.

## Left to the builder

- **Hook shape:** for example a parts struct like `np_parts_t`, or individual hooks. Default themes must get today's
  look unchanged.
- **Blur:** shrink size and passes, and the dim strength. The cover must still read as the cover, and the text must
  read clearly over a bright cover.
- **Lyrics fading:** how many lines fade, and how. A line's colour or `text_opa`, never a parent's `opa`.
- **Live line:** where its state lives, so it does not collide with the lyrics page's own `g_ll` and `g_lbuf`
  buffers, and how it refreshes. It must cost nothing when unchanged.
- **Exact positions and sizes.** Start from the mockups and check them on emulator frames.
