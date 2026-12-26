# Pixel art

Every sprite ZyperOS draws on cells lives here, once, so the launcher, the
website, the Board and the blog all draw the same bug, the same bone and the
same laptop. The rules for how pixel art looks are DESIGN.md 10.1: whole
cells, Zyper's palette, and one cell of outline round a thing.

## The format

A sprite is a text file of rows, one letter a cell. The letters are
[palette.txt](palette.txt)'s, and the colors named there in capitals are
Zyper's own, from `design/tools/zyperdef.py`, so the things beside him match him.
`.` is empty. A line that starts with `#` is a note.

```
..X.....X..
...X...X...
....XXX....
```

- **One-color art** uses `X`, and `x` for a shaded edge. It has no color of
  its own: it takes the color of the text around it, so it reads in both
  themes, as a glyph in a sentence does.
- **Colored art** uses the palette's letters. Leave the outline out: the
  tools add the one cell of `k` round it, as Zyper has.

## The folders

| Folder | What | Drawn as |
|---|---|---|
| `glyphs/` | small icons in the text's color: bug, idea, bell, find, term, check... | the Board's `px()` |
| `toys/` | the pack's toys and marks: bone, ball, frisbee, lock... | the Board's pack page |
| `stations/` | the marks of the Control Room's eleven stations, one color with a shaded tone, their outline drawn in the file | the Board's `station()` |
| `things/` | colored things: a laptop, the five steps of a Board item | `design/tools/board-art.py` scenes |
| `color/` | the full-color drawings of a toast and of Quick Settings: 20 x 20 cells, a slider's mark 16 x 16, a toast's sign (`s-`) 9 x 9, each with its own dark outline drawn in the file. `-2`, `-3` are a drawing's next frames; `wifi-0` to `-3`, `speaker-0` to `-7` and `sun-0` to `-5` its levels, `-off` and `-boost` past their ends. `switch-` is a tile's switch, 15 x 9: on, on under the cursor, off (under the cursor too), and off in dark | the launcher |
| `pad/` | the Player 2 page's controller: the d-pad, its held arms and their light, B and A, SELECT and START, the wells, the bar's switch and dot, in two sets (beard, ink). Written by `design/tools/genpad.py`, never by hand | the play page's canvas, from `res/web/play/art.js` |

Zyper himself is not here. His head is a shape that the launcher poses (the
tilt, the tongue, a blink), so `design/tools/zyperdef.py` stays his definition, and
`design/tools/genzyper.py` draws him for every place (`res/web/zyper*.svg`,
`src/zypermark.h`). The tools here read his head from `res/web/zyper.svg`.

## Who reads it

- **The Board**: `portal/tools/gen-header.mjs` makes `glyphs/`, `toys/` and
  `stations/` into `portal/src/gen/pixel.js` on every build and test.
- **The Board**: `design/tools/board-art.py` draws its scenes and marks from
  `things/` and `ranks/` (`portal/public/board/dev-art.svg`, `rank-*.svg`).
  `--check` fails when they are stale.
- **The site, the blog and the README**: `design/tools/export.py` draws every
  sprite at 1x, 2x and 3x into `design/export/web/` (the five steps of an
  item are `things/step-*.png` there).
- **zyperos.com's Player 2 demo**: `design/tools/genfetch.py` writes the art of its
  game, Fetch, as palette indices (`site/player-two-art.js`): `toys/` in this
  palette's colors, Zyper from `src/zyperbody.c`, his friend Shurastey from
  `design/tools/shurasteydef.py` (a golden retriever's definition, as
  `zyperdef.py` is Zyper's, with his Fusca), and a meadow drawn by the tool. `--check` fails when it is stale.
- **The launcher**: `design/tools/pixelart.py c NAMES...` writes a C header of the
  sprites and the palette, `PIXEL_<FOLDER>_<NAME>` with its `_W` and `_H`:

  ```bash
  python3 design/tools/pixelart.py c glyphs/bug toys/bone > src/pixelart.h
  ```

  Commit the header with the code that first draws from it.

`design/tools/pixelart.py` is the one reader: it loads a sprite, adds the outline,
and writes SVG, PNG or C.

## Adding a sprite

1. Draw it as a `.txt` in the folder it belongs to, with the palette's
   letters.
2. Use it: `px("name")` on the Board, a scene in `design/tools/board-art.py`, or a
   header for the launcher.
3. Run the tool that draws it, and commit what it writes.
