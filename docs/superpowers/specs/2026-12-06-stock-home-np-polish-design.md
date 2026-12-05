# Stock theme: tidier Home and Now Playing controls

Short design, approved in conversation on 2026-12-06. Mockups were made with the visual companion: H2 (Home) and
O1 (Now Playing controls).

## Why

The owner listens on the DISC while studying, while travelling, when bored, and during power cuts. Everything
works, but Home and the Now Playing controls look untidy. They chose to go beyond FiiO's V2.57 look, but to keep
what they like:
- the spinning full-screen cover on Now Playing at rest;
- FiiO's carousel icons on Home.

## Goals

**Home (H2)**
- Keep the carousel and its FiiO pictures.
- Only the centre item has a caption, and the centre picture is a little larger than today.
- The neighbours are smaller and dimmed, and sit on the same vertical centre as the middle item. Today they drop
  48 px, and their captions are cut by the round edge.
- Five page dots under the caption show the position in the carousel: Browse files, Now playing, Streaming,
  Category, Settings.
- The top keeps only the battery.

**Now Playing, controls shown (O1)**
- The cover keeps spinning underneath.
- A stronger scrim behind the controls: a radial dim, darkest at the edge, so the title reads over a busy cover.
- Title in a heavier weight. Artist in a light grey.
- Play/pause is a white disc with a dark glyph. It replaces today's accent-coloured disc.
- Prev and next are bigger, as heavy as the other keys.
- Play mode, Add to Playlist (+) and Queue become three circles of the same size and style, all white.
- The play mode shows its state by the icon's shape (repeat, repeat-one, shuffle), no longer by red colour.
- A progress ring along the screen edge, and the time ("1:24 / 4:41") below the key row.
- Both appear only while the controls are shown.
- The page dots stay.

## Non-goals

- Now Playing at rest: no change. It stays the bare spinning cover.
- Turn-to-seek: no change. The ring is display only, and seeking stays the cover jog.
- Other themes: no change.
- New icon art: keep the theme's existing icons.

## Anti-goals

Any of these makes the change a failure, even if the new look works:
- Stutter on the Home carousel or the cover spin comes back. The earlier fixes must hold: pre-shrunk side pictures,
  no live scaling at rest, and full-height draw buffers.
- Text runs into the round edge.

## Approach

All in `ui/theme_kit_stock.c`. Nothing it needs is missing:
- The carousel is built there (`stock_home`, `car_dress`, and the scale/drop loop).
- The Now Playing ring and the elapsed/remaining labels already exist in `ui.c` and are drawn into. Stock only hides
  them: `p->ring` is transparent, and `np_layout` hides `g_np_elapsed` and `g_np_remain`.

Considered and dropped:
- **Changing the shared Home and Now Playing code:** it would change every other diskOS theme.
- **A new theme:** it would mostly duplicate Stock.

## Left to the builder

- Exact sizes, opacities and the ring's thickness. Start from the mockups: ring about 5 px, side items about 55%
  opacity.
- How to show the centre picture larger without scaling it live at rest. For example, a pre-scaled large copy,
  like the existing `stock_img_small`.
- The page dots on Home: a new small widget in the carousel, which follows the centred index.
- Checking the result in the emulator first, then deploying to the DISC only with the owner's approval.

## Adjustments found while planning

- **Title:** FiiO's face is a single-weight font, so there is no bold. The title is one size larger instead
  (`UI_24` → `UI_28`).
- **Ring:** keeps ui.c's horseshoe shape, open at the bottom. The time sits in that gap.
- **Track length:** Stock needs it for "1:24 / 4:41". A one-line getter, `ui_np_span_ms()`, is added to `ui.c`.
  Other themes don't use it.
