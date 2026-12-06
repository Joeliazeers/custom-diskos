# Stock theme: two pages of tiles in Quick Settings

Small change. Design agreed in conversation on 2026-12-06; the owner picked option A (tile order follows the fixed
palette order).

## Why

The drawer shows at most 6 tiles (5 when the Playback controls row is on). The owner wants more than six, with a swipe
left to a second page.

## Goals

- **Two pages of tiles.** The first six enabled tiles (five with Playback controls on) go on page 1, the rest on
  page 2. The cap rises to 12 tiles (10 with Playback controls). Order is the palette order in `quicksettings.c`
  (`QT_*`), as today; the owner cannot reorder (that was option B, not chosen).
- **Brightness and Playback controls stay put** and show on both pages. Only the tile grid pages, so dragging the
  brightness slider never flips a page.
- **Swipe left** on the tile area opens page 2; **swipe right** returns to page 1. The drawer always opens on page 1.
- **Page dots** (two) under the tiles, only when page 2 exists. With six or fewer tiles the drawer looks and behaves
  exactly as today.
- **Choose tiles** (`SCR_QSCONFIG`): the counter reads "x of 12 tiles selected" (10 with Playback controls), and the
  refusal toast says "Up to 12 tiles shown" (10). The Playback controls row follows the same rule, one fewer per page.
- Tiles on page 2 are fully live: tap, long-press, lit/unlit state and the Favourite dim while casting all behave as on
  page 1 (`quicksettings_refresh` already walks every tile).

## Non-goals

- Reordering tiles; a third page; tile folders.
- Any other theme. Themes with their own drawer layout (`theme_kit()->quicksettings`, e.g. Terminal) place up to
  `QS_TILES_MAX` (6) tiles by absolute coordinates and keep today's cap and layout.
- Changing the swipe-up-to-close gesture, or the brightness slider.

## Anti-goals (any of these makes it a failure)

- Stutter while swiping between pages or when the drawer opens.
- A page swipe that also taps (or long-presses) a tile under the finger.
- Brightness dragging that flips the page, or a page swipe that closes the drawer.
- A tile the owner enabled becoming unreachable (every enabled tile up to the cap is on page 1 or 2).
- A tile hidden by the cap being switched off for the owner.

## Constraints

- LVGL 9.2 software renderer on MIPS; no per-frame scaling or re-rendering. Colours only through `TC(...)`, fonts
  through `TF(...)` (`check-theme`).
- The cap is shared by `qs_cap()` (drawer) and `qscfg_sw_cb` / `qscfg_count_paint` (Choose tiles): one definition, so
  they cannot disagree.
- On `SCR_QUICK` the left-edge Back swipe is off (`nav_swipe_ok` excludes it), so horizontal swipes are free.
- Deploying to the DISC needs the owner's explicit OK each time.

## Approaches

- **Chosen: a Stock-only kit flag (`qs_pages`) switches `quicksettings.c` to two pages**, keeping one build path and one
  refresh path; every other theme leaves the flag 0 and gets today's 6-tile layout.
- Rejected: turn paging on for every theme. Themes with their own drawer layout assume 6 tiles and root-parented
  coordinates, so they would break.
- Rejected: a second drawer screen. It duplicates the build and refresh logic.

## Left to the builder

- How the pages are held (an LVGL scroll container with snap, or two panels moved by an animation). It must pass the
  anti-goals above; measure on emulator frames.
- Dot size and position (they must stay inside the round bezel above the grabber), and the swipe distance that flips a
  page.
- Whether the tile area's height changes when only one page exists (it must not move anything on a one-page drawer).
