# Stock theme: Playlists in Now Playing's place on Home, and a mini player on top

Design agreed in conversation on 2026-12-07 from mockups (variant A). Builds on the Stock Home carousel
(`theme_kit_stock.c`, `stock_home`) and the Home Now Playing capsule (`home.c`, `home_parts_t.np`).

## Why

Playlists is now a Home tile, but Now Playing still takes a carousel slot of its own and shows nothing when no song is
loaded. The owner wants the tile slot (and its purple) given to Playlists and Now Playing shown as a small player at the
top of Home, and wants the tile icons and page dots a little smaller to make room.

## What the owner chose

- **Order:** Files, **Playlists**, Streaming, Category, Settings. The Now Playing tile is gone. Playlists takes Now Playing's
  slot and its **purple** (the tile picture recoloured to the stock Now Playing hue, saturation and brightness).
- **Mini player, variant A:** a dark pill under the battery: a round cover (26 px), title and artist on two lines (13 / 10 px,
  cut with "..."), and one white round play/pause key (26 px) at the right. A tap on the pill opens Now Playing; a tap on the key
  plays or pauses. **Paused:** the cover dims (its size does not change) and the key shows play.
- It shows **only while a song is loaded**; with none, the top of Home is as today (battery only).
- **Smaller** tile icons and page dots, "a little": centre icon about 13 % smaller (164 to about 142 px), side icons the same
  proportion, dots 7 to 5 px, caption 25 to 23 px. The mini player is also a little smaller than first drawn.

## Goals

- The Home carousel has five tiles in the order above; five page dots; it opens on Playlists.
- The existing capsule is re-laid out as the mini player (no second widget): the same title, artist, accent-less cover and play
  key code keeps feeding it, so its behaviour (play/pause, open Now Playing, the cover) cannot drift from Default's.
- Paused dims the cover only. The pill is hidden whenever Home's progress hook reports no track.
- Other themes: untouched, byte for byte in behaviour.

## Non-goals

- Changing the Now Playing screen, its transport, or how Home learns the track.
- Progress on the pill (variant B's line), a seek, or any key besides play/pause.
- A way to open an empty Now Playing from Home (there is nothing to show).

## Anti-goals

- A pill that stays after the song is gone, shows the last title, or overlaps the battery, the tiles or the bezel.
- A cover that changes size when paused, a key that does nothing, a title that spills out of the pill.
- Playlists keeping the teal picture, or two tiles for it; the carousel opening on a different tile than Playlists.
- Stutter on Home: the side icons stay pre-shrunk copies (no live resampling), as the carousel code already does.

## Constraints

- LVGL 9.2 on a 360 x 360 round panel; colours through `TC(...)`, fonts through `TF(...)` (`make -C ui check-theme`).
- The pill must fit the bezel: at y 44 to 80 the usable width is about 250 px, so the pill is 224 px wide.
- Deploying to the DISC needs the owner's explicit OK each time.

## Approaches considered

1. **Re-lay out the Home capsule from the Stock `home` hook. Chosen.** The capsule already has cover, two labels and a play
   key wired to the right actions; Stock only moves, resizes and restyles them, and shows or hides the pill from its
   `home_progress` hook.
2. A new mini player widget fed from the same data. Duplicates the play/pause and navigation wiring. Rejected.
3. Variants B (ring-less strip) and C (cover disc) from the mockups: the owner chose A.

## Calls made without the owner (change any of them)

- The carousel opens on **Playlists**, the tile in the old Now Playing slot.
- Pause and cover dimming come from a new kit flag read by `home.c` (`home_np_dims_paused`), so only Stock dims.
- The carousel moves down about 9 px so the pill clears the tiles; caption and dots follow the smaller icons.

## Left to the builder

- Exact pixel positions (start from the mockup: pill x 68, y 44, 224 x 36; cover 26 px at x 5; key 26 px).
- How the recoloured tile picture is produced (a script in `tools/` from `playlist_p.png`, or the saved
  `playlist_purple_p.png`) and embedded.

## As built (2026-12-07)

- **Carousel:** Files, Playlists, Streaming, Category, Settings; five dots; it opens on Playlists. The Playlists picture is the
  stock Now Playing tile recoloured (`playlist_purple_p.png`, embedded as `stock_tile_playlist.c`). The centre icon is about 13 %
  smaller (scale 294 to 255), the side icons 136 to 118, the dots 5 px, and the carousel sits 9 px lower.
- **Mini player:** the Home Now Playing capsule restyled by `mini_dress` (theme_kit_stock.c): a 224 x 40 pill at (68, 44), a
  28 px round cover, the title in Stock's 15 px face over the artist in its 13 px face (both with the CJK chain behind them), and a 28 px white key. It is shown only while Home's progress hook
  reports a track. Paused dims the cover (kit flag `home_np_dims_paused`, applied in `home.c` from the player state and at once
  from the key's tap).
- **Changed from the mockup:** the pill is 40 px high with 15 px / 13 px text (the mockup had 36 px with 13 / 10 px), so the
  Disc's real faces fit. First built with the 16 px user face for both lines; the owner asked for it a little smaller, and
  Stock's UI_14 / UI_12 faces turned out to carry the CJK fallback too.
- **Verified:** host tests and `check-theme` pass. In the emulator: no track hides the pill; a playing song shows cover, title,
  artist and a pause key; the key pauses (cover dims, key shows play) and resumes; the pill opens Now Playing; it is back after
  returning to Home; Quick Settings opens over Home; the default theme's Home is unchanged.
- **NOT verified (only the DISC can show):** how the pill sits against the real bezel and how legible 14 px is there, a Japanese
  title and artist inside the pill, the dimmed cover over a real cover, the purple tile on the real panel.

- **Swapped on the owner's suggestion (after the first run on the Disc):** the page dots now sit under the battery (y 52) and
  the mini player at the bottom (y 266, below the caption), the carousel moved up from y 85 to y 66, and the pill is raised to the
  front so the carousel's box does not cover it. This gives the carousel the room the pill took at the top. At y 266 to 306
  the bezel still leaves 264 px at the pill's lower edge (pill 224 px); not yet seen on the real panel.
