# Stock theme: a quiet screen for USB DAC mode

Design agreed in conversation on 2026-12-06. Owner's choices: look B (volume ring), dim then off like the normal
saver, background the same as the saver (an image from the SD card), build approach 1 (a new screen).

## Why

When the Disc is a computer's sound card (Source > USB DAC) the owner uses it as a listening companion (studying,
travelling, blackouts). Today the UI in that mode is the ordinary local UI: Home, library and Now Playing, none of
which does anything while a PC supplies the audio. The owner wants the Disc to show a calm, good-looking display
instead, like a screensaver, and the normal Home again when they return to Local through Quick Settings.

## What the Disc can and cannot show (checked)

USB Audio carries sound and basic controls (volume, mute) only. **No title, artist or cover ever reaches the Disc
in DAC mode**; this is a property of the protocol, and the owner has been told. What the Disc can know:

- the time and date, and the battery level and charging state (all known to the UI today);
- that DAC mode is active (`ui_get_source_mode() == 1`, from the bound `uac_demo` gadget);
- the sample rate the host is using (player frame `aa1b`, "UAC sample-rate change"), and the volume (`a714`/`a715`).

## Goals

- **A dedicated DAC screen in the Stock theme**, shown instead of Home whenever DAC mode is active, including after a
  UI restart while the gadget is still bound (`ui_detect_source_mode()` reads the real gadget state).
- **Layout B**, 360x360 round, black by default, text white/grey (`TC(...)` colours only):
  - a thin ring along the screen edge, open at the bottom, showing the volume against the Max Volume cap (the same
    ring language as Now Playing and the volume screen; the existing `volcap` rule gives the full-scale value);
  - the time large in the middle (the 12/24-hour setting is honoured, as everywhere);
  - under it "USB DAC" and, when known, "96 kHz · 2 ch" (rate and channels as the player reports them);
  - a battery glyph with the percentage near the top (with the charging mark while charging), and "Vol 49" at the
    bottom gap of the ring.
- **Dim, then off, like the saver.** The existing idle chain in `main.c` already dims and then switches the panel
  off whether or not the saver screen is up (the "suppressed art saver" case). The DAC screen uses the same Screensaver
  and Screen Off timings and never opens `SCR_SAVER`: it stays the current screen, the panel dims, then goes off; a
  touch wakes it and leaves it where it was (the wake code only calls `screen_back()` when `SCR_SAVER` is current).
- **Background = the saver's image.** When the Saver Style is Custom and an image (GIF or still) is installed, the DAC
  screen shows it behind everything, using the saver's own checks and size/dimension limits, with a dark veil so the
  white ring and time stay readable. Any other saver style, or no usable image, gives plain black.
- **Way out:** swipe down from the top opens Quick Settings as everywhere; Source > Local Playback switches back, and
  when Local is confirmed the DAC screen goes away and Home shows as usual.
- Other themes are unchanged and keep today's behaviour in DAC mode.

## Non-goals

- Song title, artist, cover or any "now playing" from the PC (not available).
- Telling laptop from phone from PC, or naming the host (USB does not give that to the device).
- Whether the PC is playing or paused (the Disc is only told about rate changes). No animation implies playback.
- New saver styles, a separate DAC-only background, or a new background picker: the Custom saver's picker stays the one
  place to choose an image.
- DAC modes other than "Be a USB sound card" (Bluetooth receive, AirPlay and USB storage keep what they have).

## Anti-goals (any of these makes it a failure)

- Home or the library visible while DAC mode is active, or the DAC screen still showing after Local is confirmed.
- The panel never dimming or switching off in DAC mode, or a dark panel that a touch does not wake.
- A stuck screen: no way back to Local except by power-cycling.
- Stutter or a long first draw from a too-large background image (the saver's size gate must apply).
- Text clipped by the round bezel, or time/ring unreadable on a bright image.
- Any burn-in risk made worse than the existing saver (a static bright image is the owner's choice, but the panel
  still dims and turns off).
- A made-up rate or status: if the rate or connection state is unknown the line is left out, never guessed.

## Constraints

- LVGL 9.2 software renderer on MIPS; no per-frame scaling or re-rendering; the ring is drawn the way Now Playing's is.
- Colours only through `TC(...)`, fonts through `TF(...)` (`make -C ui check-theme`).
- Stock-only: a kit flag (like `qs_pages` and `hub_lean`), default 0 for every other theme.
- New pure logic gets host tests in `ui/tests` (format of the rate line, volume-to-arc fraction against the cap).
- The player's `aa1b` frame is not parsed by the UI today and its payload is documented only as "rate; `usbAudio`":
  the builder must confirm the layout from a real frame or the player strings before relying on it.
- Deploying to the DISC needs the owner's explicit OK each time.

## Approaches considered

1. **A new screen (`SCR_DAC`) for the Stock theme. Chosen.** Own layout, entered when DAC mode is detected, left when
   Local is confirmed. Reuses the saver's image loader and the existing dim/off timers. Saver code stays untouched, so
   the risk is small; the cost is one new screen registered in the screen manager.
2. **Use `SCR_SAVER` itself as the DAC screen.** It already has the background, clock and dim/off, but the saver is
   built to vanish on touch and return to Home, and Quick Settings cannot open from it. Making it stay would rewrite
   saver rules that every user depends on. Rejected.
3. **Extend the receiver view (AirPlay/Bluetooth).** It already hides the local UI and has a "return to Local" flow, but
   it is a metadata/cover display driven by a phase/generation state machine that DAC mode does not use. Rejected as
   too heavy for a clock and a sample rate.

## Calls made without the owner (change any of them)

- The image shows only when the Saver Style is Custom; otherwise black. (Alternative: show the installed custom image
  whatever the style. Rejected: the Saver Style setting should stay the one switch.)
- The ring shows volume against the Max Volume cap, not the raw 0..120 scale.
- No animation at all on the screen: the Disc cannot tell playing from paused.
- "Vol N" sits in the bottom gap of the ring; the ring is open at the bottom so it never crosses the bezel's clipped
  corners.
- Touching the DAC screen while lit does nothing (no tap targets); only a swipe from the top opens Quick Settings.

## Left to the builder

- How the screen is registered and shown/hidden (kit hook or a direct screen id in the screen manager), and how the
  existing "return to Local" confirmation interacts with it. It must pass the anti-goals above.
- Which frame carries the live volume while in DAC mode (`a714` as for Local, or `a715`), and the `aa1b` payload.
- Whether `/sys/class/udc/*/state` can add a "Waiting for PC" / "Connected" line; if it cannot be read on the device,
  leave the line out.
- The dark-veil strength and how the image and veil are drawn without per-frame cost (reuse what the Custom saver does).
- Exact sizes and positions (start from the owner-approved mockup B: ring 8 px, time ~72 px weight 300, info 17-20 px).
