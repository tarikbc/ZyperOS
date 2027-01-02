# Pixel art

Every sprite ZyperOS draws on cells lives here, once, so the launcher, the
website, the Board and the blog all draw the same bug, the same bone and the
same laptop. The rules for how pixel art looks are DESIGN.md 10.1: whole
cells, Zyper's palette, and one cell of outline round a thing.

## The format

A sprite is a text file of rows, one letter a cell. The letters are
[palette.txt](palette.txt)'s, and the colors named there in capitals are
Zyper's own, from `design/tools/zyperdef.py`, so the things beside him match him.
`.` is empty. A line that starts with `#` is a note. The app Files' sprites
(`files/`) have a palette of their own, in their folder.

```
..X.....X..
...X...X...
....XXX....
```

- **One-color art** uses `X`, and `x` for a shaded edge. It has no color of
  its own: it takes the color of the text around it, so it reads in both
  themes, as a glyph in a sentence does.
- **Colored art** uses the palette's letters. Leave the outline out: the
  tools add the one cell of `k` round it, as Zyper has. Where one thing
  lies over another in a sprite, draw the line between them yourself, in
  `k` (`asks/card.txt`, a folder over the card).
- **Its hand**: a thing's own color flat, a lit cell or a lit top edge, a
  shaded foot in the color's shade (the palette's pairs: `l` `L`, `y` `Y`,
  `u` `U`, `g` `d`), and the fewest cells that say the thing. No dither, no
  letters, no maker's sign.

## The folders

| Folder | What | Drawn as |
|---|---|---|
| `glyphs/` | small icons in the text's color: bug, idea, bell, find, term, check... | the Board's `px()` |
| `toys/` | the pack's toys and marks: bone, ball, frisbee, lock... | the Board's pack page |
| `stations/` | the marks of the Control Room's eleven stations, one color with a shaded tone, their outline drawn in the file | the Board's `station()` |
| `things/` | colored things: a laptop, the five steps of a Board item, an arrow, Album's own albums (`album-*`); a handheld, a phone and a TV | `design/tools/board-art.py` scenes; the launcher's `src/pixelart.h` (`make design`), the last three on its Share Screen |
| `color/` | the full-color drawings of Quick Settings and of a toast, which takes some from `store/`, `things/` and `parts/` too (`TOAST_ART` in the Makefile): 20 x 20 cells, a slider's mark 16 x 16, a toast's sign (`s-`) 9 x 9, each with its own dark outline drawn in the file. `-2`, `-3` are a drawing's next frames; `wifi-0` to `-3`, `speaker-0` to `-7`, `game-speaker-0` to `-4` (a gamepad in front of the speaker: Game Volume's) and `sun-0` to `-5` its levels, `-off` and `-boost` past their ends. `switch-` is a tile's switch, 15 x 9: on, on under the cursor, off (under the cursor too), and off in dark | the launcher |
| `zyper/` | Zyper lies down, falls asleep and breathes. `design/tools/genpad.py` reads the poses from `src/zyperbody.c`. | Player 2 and the animation gallery use `sleep.js` for timing. |
| `pad/` | the Player 2 page's controller: the d-pad, its held arms and their light, B and A, SELECT and START, the wells, the bar's switch and dot, in two sets (light, dark). Written by `design/tools/genpad.py`, never by hand | the play page's canvas, from `res/web/play/art.js` |
| `marks/` | the marks of the controls, one color on 16 cells: Wi-Fi, Bluetooth, the sun, the speaker, Night Mode, Rumble, LED Lights, Lock, Record Screen... and five on 8 cells (`small-*`) | the level pill, through `src/osdbar_marks.h`, and the Quick Settings sheet, through `src/quick_marks.h`; of the five small ones only `small-check` is drawn |
| `ranks/` | the pack's ranks, in color | `design/tools/board-art.py` marks |
| `asks/` | what an app asks for, in color: rumble, the LEDs, the internet, the whole card, a card folder | the launcher's `ds_pixel_draw` |
| `store/` | the store's states, in color: the world, the world with its color gone, a handheld with an arrow up, a sheet torn in two, a shop with its shutter down, a box standing empty, an app's plate behind a lock, the shop open | the launcher's `ds_pixel_stand` beside Zyper, and `ds_pixel_draw` on an app's page |
| `parts/` | what moves on a `store/` picture, on the same cells: the shop's shutter and its lock, an empty seat of the Apps symbol, the store's key up and landing. An outline a part needs is drawn in its file | the launcher's `ds_pixel_part` (`src/store_pic.c`) |
| `files/` | the small pictures of the app Files' lists, in color: a picture, a page with lines and one without, a zip, a book, and what stands in for the system's design of a song, a film, a save and a BIOS file. Each is drawn on a grid of 16 and carries the edge it needs itself: the two pages one of a cell all round, which fills the grid from its top to its foot, the record and the chip a lighter rim. No outline is added, and the app draws a shadow under it | Files' `art.c` |

The drawings in `files/` belong to the Files app and are under its MIT license. All other art here is under the GPL, and no other app gets art from this folder.

Beside the folders, three files are the clock screensaver's (DESIGN.md
11.37): `clock-sky.txt`, its colors through a day; `clock-colors.txt`, the
colors of what it draws by rule and not from a sprite (weather, fire,
flowers, lights); and `clock-scenes.txt`, what Zyper gets up to there, how
long each scene is, when it may play, and the pace of it all. Its sprites
are `things/clock-*`.

Zyper himself is not here. His head is a shape that the launcher poses (the
tilt, the tongue, a blink), so `design/tools/zyperdef.py` stays his definition, and
`design/tools/genzyper.py` draws him for every place (`res/web/zyper*.svg`,
`src/zypermark.h`). The tools here read his head from `res/web/zyper.svg`.

## The marks of the controls

`marks/` holds one mark for each control, on a grid of 16 cells, in one color
(`X`, and `x` for the shaded tone). A cell is whole pixels of the screen: 2
at 640 x 480 and 3 at 1024 x 768, so a mark is 48 units of the layout.

A mark that shows a level or a strength is one file a step, each a whole
drawing, so a program draws the step and joins nothing: `sun-0` to `sun-2`
and `speaker-0` to `speaker-2` grow with the level as the level pill's mark
does, and `wifi-1` to `wifi-3` are the signal and the steps while Wi-Fi
connects. A mark with no number is the full one (`wifi-3`).

The switch and its state are not in the sprite. What is on stands on a
solid square in the accent, what is off on an empty one; the mark keeps its
cells.

## Who reads it

- **The Board**: `portal/tools/gen-header.mjs` makes `glyphs/`, `toys/` and
  `stations/` into `portal/src/gen/pixel.js` on every build and test.
- **The Board**: `design/tools/board-art.py` draws its scenes and marks from
  `things/` and `ranks/` (`portal/public/board/dev-art.svg`, `rank-*.svg`).
  `--check` fails when they are stale.
- **The site, the blog and the README**: `design/tools/export.py` draws every
  sprite at 1x, 2x and 3x into `design/export/web/` (the five steps of an
  item are `things/step-*.png` there, what an app asks for `asks/*.png`).
- **The clock screensaver**: `design/tools/pixelart.py clock` writes
  `src/clockart.h` (every `things/clock-*` sprite, the digits, the sky, the
  colors and the scenes) and `clock-rules` writes `src/clockrules.h` (the
  pace); `make design` runs both.
  Zyper's friend there, Shurastey, and his Fusca are no sprites of this
  folder: `design/tools/shurasteydef.py` is the one drawing of them, and
  `design/tools/genclockfriend.py` writes the poses the clock needs into
  `src/clockfriend.h` (`make design` runs it too).
- **zyperos.com's Player 2 demo**: `design/tools/genfetch.py` writes the art of its
  game, Fetch, as palette indices (`site/player-two-art.js`): `toys/` in this
  palette's colors, Zyper from `src/zyperbody.c`, his friend Shurastey from
  `design/tools/shurasteydef.py` (a golden retriever's definition, as
  `zyperdef.py` is Zyper's, with his Fusca), and a meadow drawn by the tool. `--check` fails when it is stale.
- **The launcher**: `design/tools/pixelart.py launcher` writes
  `src/pixelart.h`, a C header of the palette and of every sprite in the
  folders the launcher draws from (the tool's `LAUNCHER`: `asks/`,
  `store/` and `parts/`), each `PIXEL_<FOLDER>_<NAME>` with its `_W` and `_H` and its
  cell of outline (`parts/` as drawn, with none added), and each set's grid, `PIXEL_<FOLDER>_CELLS`.
  `src/ds/pixel.c` draws them, a cell a whole number of the panel's pixels.
  `make design` writes the header and `make check-pixelart` fails when it
  is stale: never edit it, and never keep a sprite in `src/`.

  `asks/` is at most 14 cells a side with its outline (12 drawn), so a cell
  is three pixels of a 640 x 480 panel in the 68 units a row gives its
  picture. `store/` is at most 22 (20 drawn): a thing stands beside Zyper
  on his own cells, about three quarters as tall as he is at a page's size,
  as the laptop stands beside him on the Board; in a row's box it is two of
  that panel's pixels a cell, as Zyper is under 80 units. `pixelart.py c
  NAMES...` still writes any sprites to a header on the standard output.

  The things it draws as they are (Private Network's devices, Album's albums)
  are the Makefile's `PIXELART_C`: `src/meshart.c` adds their cell of outline;
  name a new one in both.
- **The app Files**: `design/tools/pixelart.py files` writes
  `apps/files/src/art_made.h`, every sprite of `files/` in the form Files'
  `art.c` draws from: 16 x 16 cells, eight colors at the most. `make design`
  writes it too, and `make check-pixelart` and `make check-files-app` fail
  when it is stale. These pictures are Files' own and under its license, MIT,
  as the header says.

`design/tools/pixelart.py` is the one reader: it loads a sprite, adds the outline,
and writes SVG, PNG or C.

## Adding a sprite

1. Draw it as a `.txt` in the folder it belongs to, with the palette's
   letters.
2. Use it: `px("name")` on the Board, a scene in `design/tools/board-art.py`, or
   `ds_pixel_draw` in the launcher (a name in `src/ds/pixel.h`).
3. Run the tool that draws it (`make design` for the launcher's header and
   the exports), and commit what it writes.
