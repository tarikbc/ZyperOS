# The design system

Every color, size, font, sound and picture of ZyperOS has one source, in `design/`, and a tool makes every copy from it. This page says where each source is, which command makes the copies, and which check fails when a copy is behind. Read it before you change how anything looks.

## One source, and copies that are made

Everything of the design is in `design/`: the rules, the tokens, the fonts, the sounds, Zyper, the icons and pixel art, the system art, the handhelds' models, and the tools that make the rest from them.

- **No other folder keeps a design file by hand.** The launcher, Diatom, the File Transfer page, the Board, the site and both installers take what they need from `design/` when they are built.
- **A picture at another size or under another name** comes from `design/export/`, which a tool writes.
- **`make check-design-files` holds it.** It fails on a file outside `design/` that is a copy of one in it, and on a font, a 3D model or an interface sound kept anywhere else.

[design/DESIGN.md](../../design/DESIGN.md) has the rules: color, type, space, shape, motion, sound, Zyper, and every part a screen is built from. A screen that it does not describe goes by the nearest thing it does describe, and is then added to it. [design/README.md](../../design/README.md) maps every folder and says what makes each one.

## A color, a size, a duration

A value is typed in one place, `design/tools/designdef.py`, and has a name. Code uses the name, never the value.

```sh title="Terminal"
make design
```

It writes the values to every part that draws:

| It writes | For |
|---|---|
| `src/design.h` and `src/ds/layout.h` | The launcher, in C |
| `diatom/port/design.h` | Diatom, a copy of the launcher's |
| `res/web/app.css` and `res/web/play/frame.css` | The File Transfer page and the page of Player 2 on a phone |
| `portal/public/board/board.css` | The Board |
| `installer/ui/style.css` | ZyperOS Installer for a computer |
| `design/mock/tokens.js` | The mock kit |
| The tables of `design/DESIGN.md` marked as generated | A person who reads the rules |

It also writes the colors, sizes and motion of ZyperOS Installer for Android. `make check-installer` compares the colors of the computer's installer with the block in `res/web/app.css`.

`make check-design` fails when one of these files is behind the source. It also fails when a text color has less contrast than its ground needs, so a new color comes with the grounds it is read on.

The website's style sheets are not written by `make design`. `site/blog.css` has the site's colors, and `make check-docs` holds the colors of these docs, in `site/docs.css`, to them, value for value.

## Two themes, and the player's own look

**Beard** is the light theme and the default. **Salt & Pepper** is the dark theme. Each role of a color has one value in each theme, and a screen works in both.

A player can also pick an accent and a tone. `src/look.c` makes that look from the theme while the launcher runs. `make check-look` holds every accent with every tone, in both themes, to its contrast.

Console sprites and game covers are never recolored for a theme.

## Fonts

| Font | Files | Where it comes from |
|---|---|---|
| Lexend, for Latin text and Vietnamese | `design/fonts/menu.ttf` and `design/fonts/title.ttf`, and the site's in `design/fonts/web/` | As its makers give it |
| Caveat, for the handwriting on MP4's tape labels | `design/fonts/hand.ttf` | As its makers give it |
| Chinese and Japanese | Cuts of Noto Sans with only the characters the strings use | `design/tools/cjkfont.py`, with `make cjk-font` |
| Korean | A cut of Noto Sans KR | `design/tools/korean-font.py`; `design/fonts/KOREAN.md` says how |

`make check-strings` fails when a string has a character that its font lacks. Only then is a cut made again. [Translate ZyperOS](../contributing/translate.md) has the strings' side.

## Pixel art and icons

Each kind of drawing has its own source, and none is drawn two times.

- **A sprite on cells** is a text file in `design/pixel/`, one letter a cell, with the colors of `design/pixel/palette.txt`. The launcher, the Board and the site all draw from these files, so a thing looks the same in each. `design/tools/pixelart.py` loads a sprite, adds its outline, and writes it as a picture or as C. [design/pixel/README.md](../../design/pixel/README.md) has the format.
- **Zyper** is cells in `design/tools/zyperdef.py`. `design/tools/genzyper.py` writes his head, the lockup and the wordmark to `design/brand/`.
- **System and folder art** is drawn by hand in `design/systems/original/`. All but the three Game Boys are cells, one letter a cell, on a grid of 256 ([the README](../../design/systems/original/pixel/README.md) has the format). `make system-art` makes the launcher's atlases from it, and `make check-systemart` holds them.
- **The marks of the launcher's own screens** are strokes in `src/ds/glyph.c`, held by `make check-glyphs`.
- **The website's icons** are drawn by code in `design/tools/site-pixel-icons.py`, which writes `site/pixel/icons/`.

Pixel art is on whole cells, in Zyper's palette, with one cell of outline round a thing. The tools add the outline.

## One picture at each size

`design/tools/export.py` draws what a web page or the Android app needs at its own size: the lockup, Zyper's head, the wordmark, and every sprite of `design/pixel/`. A sprite, the head and the wordmark come at 1x, 2x and 3x. Each size is drawn again from the source, never a picture resized, so every cell is on whole pixels.

`make design` writes them to `design/export/`, and you commit what it writes. `make check-design-export` fails when one is behind, missing or extra. Both need Pillow.

## Sounds

The interface sounds are files in `design/sounds/`. `design/tools/gensounds.py` makes them from the tones in `design/tools/designdef.py`, and `make check-sounds` holds them to it.

## The mock kit

`design/mock/` has the handheld's screens as web pages, drawn from the same tokens. A design is tried there, with its motion and its sounds, before anything is built. What was decided then goes into `design/DESIGN.md`, and its values into `design/tools/designdef.py`.

How a thing looks is agreed before it is code. On the Board, an item with the mark Needs design is not ready to build yet: [Find something to do](../contributing/find-work.md) says how that goes.

## For your change

- **A color, a size or a duration:** change it in `design/tools/designdef.py`, run `make design`, and commit everything it wrote. Then run `make check-design`.
- **A new sprite:** add its text file to `design/pixel/`, run `make design`, and commit the pictures it wrote. Then run `make check-design-export`.
- **A new screen:** build it from the tokens of `src/design.h`, the places of `src/ds/layout.h` and the parts in `src/ds/`. A part that is missing goes into `src/ds/` first. Section 15 of [design/DESIGN.md](../../design/DESIGN.md) lists the parts, and `make check-ds` fails when a screen types the place of its key hints, or of Zyper beside a heading, as a number of its own. Section 13 is the list a new screen is checked against: both themes, no text cut to fit, every word from `res/strings/`.
- **A new font file, model or sound:** it goes into `design/` and nowhere else. `make check-design-files` fails on a second copy.
