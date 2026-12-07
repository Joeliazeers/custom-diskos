# Stock theme: Playlists on Home, a cover grid, and a richer playlist page

Design agreed in conversation on 2026-12-07 from mockups (H1, P-C, I-A). Builds on the Stock theme's Home carousel
(`theme_kit_stock.c`), the Library's Playlists view (`library.c`, `VIEW_PLAYLISTS`) and the playlist page (`playlistview.c`).

## Why

Playlists are buried: Home > Category > scroll to Playlists, a plain text list with a count at the right, and a playlist page
that is two pill buttons and bare title/artist rows. The owner wants playlists one tap from Home and wants both pages to look
like the rest of the Stock theme (pictures, round keys), the way the Stock Now Playing and Home already do.

## What the owner chose (from the mockups)

- **H1, a Playlists tile in the Home carousel**, a teal tile drawn in the stock tiles' style, between Category and Settings.
  One tap opens the playlist list. (Not H2, the tile showing the last-played playlist's collage.)
- **P-C, the playlist list as a 2-column grid** of cover cards: a 100 px picture, the name under it, a dashed "+" card to
  create a playlist. (Not a vertical list, not a one-card carousel.)
- **I-A, the playlist page with round keys and picture rows**: Play (red), Shuffle and "..." as round keys under the title;
  every song a row with a small cover, title, artist and duration at the right; the song now playing marked.

## Goals

- **Home:** a sixth carousel tile "Playlists" (picture in the stock tile style, caption from the existing "Playlists"
  string), after Category and before Settings; the page dots become six; it opens Library > Playlists directly, and Back from
  there returns to Home, as for the other deep links (`g_deeplink`, as `library_open_album` does).
- **Grid:** each playlist is a card with a 100 px picture: a 2 x 2 collage of up to four different albums' covers from its
  songs (one album: that cover whole; two or three: the covers tiled 2 x 2 in order, repeating from the first; none or none
  readable: a dark card with the playlist glyph). The name under it, one line, cut with an ellipsis. The last card is the
  dashed "+" card ("New Playlist"). A tap opens the playlist; whatever a press-and-hold does on a playlist row today
  stays (the builder reads `playlist_cb` and keeps it). The grid scrolls vertically, two cards a row.
- **Playlist page:** the title as now; under it three round keys (Play, red; Shuffle; menu), each doing what the pill it replaces
  does (same disabled look for an empty playlist, the "..." menu with Edit Name / Export to SD as M3U / Delete unchanged); then
  the song rows: a 42 px cover, the title, the artist under it (one line each, cut with "..."), the duration as m:ss at the
  right. The song that is playing now has a red title and a small static three-bar mark before it. Tapping a row plays it,
  holding a row removes that entry, exactly as today.
- Covers are filled in after the rows appear, never blocking the screen: a row or card shows its dark placeholder first.

## Non-goals

- Changing playlist storage, export/import, naming, or the M3U importer (the owner will not use import).
- A summary line ("24 songs . 1h 32m") on the page or the cards, the H2 collage tile, a cover carousel, drag-to-reorder.
- The default and other themes: they keep today's Playlists list, playlist page and Home, byte for byte in behaviour.
- Animated equaliser bars: the now-playing mark is static.
- Showing covers for audiobooks, CUE/ISO sub-tracks beyond what the cover code already resolves for them.

## Anti-goals (any of these makes it a failure)

- A cover that belongs to a different song or playlist: pages and rows are recycled (`row_pool_t`), so a finished decode
  must be matched to the row's current generation and song before it is shown, and dropped otherwise.
- Stutter: decoding on the UI thread, or covers requested for rows far off screen. Scrolling a long playlist must feel as
  smooth as the text list it replaces.
- Leaving the Playlists or playlist screens with a worker still decoding for them, or covers kept in memory without a bound.
- Any control that is shown but does nothing: the three keys, the "+" card, row tap and hold all keep working, including for an
  empty playlist (Play and Shuffle disabled, "+" and the menu still work) and a playlist with unreadable songs.
- Text clipped by the round bezel: the grid's outer cards and the page's rows stay inside the circle.
- Home losing a tile or its order, the carousel opening on a different tile than today, or the new tile showing when the
  Stock theme is not active.
- Raising memory or start-up cost noticeably for people who never open Playlists.

## Constraints

- LVGL 9.2 software renderer on MIPS, 360 x 360 round panel. Colours through `TC(...)`, fonts through `TF(...)`
  (`make -C ui check-theme`). The Playlists grid and the new page are Stock-only: a new kit flag (like `fav_is_addpl`) turns them on.
- The Stock theme's tile pictures are loaded from the firmware's own folder at run time; **there is no playlist picture there**.
  The drawn one is `docs/superpowers/specs/2026-12-07-stock-playlists-assets/playlist_p.png` (146 x 143, RGBA, from the
  stock "Now playing" tile recoloured teal with a list-and-note glyph; compare `tile-comparison.png`). It must be embedded in
  the program (a generated C array, produced by a script kept in `tools/`), because the Disc does not have it. The carousel code
  already makes the large and small copies it needs from the full-size picture.
- Cover pictures come from the existing art pipeline (`art_resolve` / `artcache_resolve_cover`: a 148 px cover and a 42 px
  thumb per track, cached), requested from a worker with a small bound on pictures in flight; the 42 px thumb suits the page rows,
  the 148 px cover scaled down suits the grid quadrants. Reuse this; do not add a second cache or decoder.
- Pure logic gets host tests in `ui/tests`: choosing the (up to four) covers of a playlist and tiling them for 1, 2, 3 and 4+
  albums; the m:ss duration text; deciding which rows are close enough to the viewport to ask for covers.
- Deploying to the DISC needs the owner's explicit OK each time.

## Approaches considered

1. **A Stock-only kit flag; the Library and the playlist page build the new look when it is set. Chosen.** The same screens,
   the same data and actions, so every existing path (add to playlist, export, remove, Back, deep links) keeps working; the
   cost is a second layout inside two files.
2. A new Playlists screen for Stock. Duplicates the creation, rename, delete and export flows and every Back path. Rejected.
3. Draw the grid cards and rows as plain list rows and add pictures later. Cheaper, but the owner chose the picture designs
   and a text-only grid would not be the design they approved. Rejected.

## Calls made without the owner (change any of them)

- The "+" card is the **last** card, as in the mockup. In a long list it is far down; making it the first card, as "+ New
  Playlist" is the first row today, is a one-line change.
- A collage of two or three albums repeats the covers to fill four quadrants.
- Placement: Playlists sits between Category and Settings; the carousel still opens on Now playing.
- The tile uses the stock tile style in teal; the "+" card's dashed outline uses the same teal.
- Covers are requested only for rows or cards inside the viewport plus one row either side, and dropped when they scroll away.
- A playlist's cards need its tracks' paths: a new database read gives, per playlist, up to four tracks from distinct albums
  (it must not read every song of every playlist for the grid).

## Left to the builder

- Exact card and row sizes and positions (start from the mockups: cards 100 px at x 68 and 192, name 16 px, rows 50 px with a
  42 px cover, keys 46 px).
- The worker and queue for the covers, the memory bound for decoded thumbnails, and how a finished decode finds its card or row.
- How "now playing" is matched to a row (the playing track's path against the row's song).
- Whether the carousel's picture slot index needs a new enum entry beside `IMG_FILES`..`IMG_SETTINGS`.
- Translations: none are expected (the strings already exist); if a new one appears, add it to `i18n/strings.tsv`.

## As built (2026-12-07)

- **Home:** a sixth Stock carousel tile "Playlists" between Category and Settings. Its picture is embedded in the program
  (`stock_tile_playlist.c`, generated by `tools/png2bgra.py` from `playlist_p.png`) because the firmware has none. It opens
  Library > Playlists as a deep link, and Back returns to Home.
- **Grid:** `playlistgrid.c` draws the Playlists view into the Library's own list and row pool, two cards a row (100 px
  picture, name under it, a "New Playlist" card last). It is on only when the theme kit sets `playlist_cards` (Stock). Pure
  parts: `plcover.c` (which covers, how they tile, which rows are near the viewport, m:ss text, grid row/card mapping) and
  `cthumbcache.c` (the bounded cache state machine). `cthumb.c` loads the pictures on one worker through
  `artcache_resolve_cover`, holds at most 36 pictures and 480 KB of pixels, and is cancelled when a page is left.
- **Playlist page:** three round keys instead of the pill row (same callbacks), and 50 px rows with a 42 px cover, title,
  artist, m:ss duration and a red title with a three-bar mark on the song playing now.
- **Verified:** host tests and `check-theme` pass. In the emulator, with `cthumb_fake=1` standing in for real covers: the Home
  tile and its Back route, every collage layout (1 to 5 albums, none), the empty playlist (Play and Shuffle dimmed), opening a
  playlist, Back keeping the grid's scroll place, the New card and the name keyboard, the rebuilt grid after creating a
  playlist, Quick Settings over both screens, and the default theme still showing the text list and pill buttons.
- **NOT verified (only the DISC can show):** real cover decode and its speed on a long playlist, smooth scrolling, memory use,
  the tile's look on the real panel, the real now-playing mark, and long-press remove on a cover row.
- **Known and left alone:** `eqcustom.c` prints one `-Wformat-truncation` warning in the device build; it predates this work.
