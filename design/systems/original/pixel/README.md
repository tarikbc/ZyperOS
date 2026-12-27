# System art drawn as cells

A design here is pixel art on one grid, in one palette: the case, and every
part that moves. No part is a bitmap that is scaled, turned or blended, no
pixel is half transparent, and no color is outside the design's palette.

The grid is 128 or 256 cells square; it is the one `case.txt` has. Every
design here is on 256 now. On the 128 grid a cell is two pixels in the
256-pixel atlas. On the 256 grid a cell is one pixel, which holds the small print a case has: a mark, the words on a
key, a port.

`design/tools/systemart-pixel.py` builds a design into `../animations/`, as the
pack does for the designs that are not here yet, and
`tools/systemart-original-check.py` holds it: every cell whole, every pixel
solid or empty, every color one of the palette's, the same budgets.

## A design's files

| File | What |
|---|---|
| `palette.txt` | one letter a color, `k #131622  outline`; `.` is empty |
| `case.txt` | the whole picture with nothing moved: 128 rows of 128 letters, or 256 rows of 256 |
| `poses/<name>.txt` | each pose of the loop: the cells of the region that moves |
| `scene.json` | the region (`x, y, w, h` in cells), the frames (`[pose, ms]`) and the still's pose |
| `make.py` | the design's own kit: it draws every pose again from the case and the model |
| `draft-case.txt`, `bare.txt` | the case as it was taken from the drawing, before the clean-up and the hand-set cells |
| `palette-auto.txt`, `bare-<pose>.txt` | for a design that keeps its drawing as the first pose (`tools/keep.py`): the drawing's own colors, and its own second pose where the loop uses it |
| `touch.txt` | the cells set by hand on the case: small print, ports, vents, outlines (`tools/polish.py` says how a line reads) |
| `part-touch.txt` | the same for the part that moves |
| `slot.txt` | the empty slot, as a place: its dark inside, its far wall, its lit lip |
| `play.txt` | the keys of the pad and what the player does with them (`second.py` says how a line reads; for a handheld, `screens.py`) |
| `screen/<name>.txt` | a handheld's pose as its own layer on the whole grid: the screen's cells, `.` where the case shows |
| `screen/loop.json` | a handheld's screen loop (`[pose, ms]`); `play.txt` puts the keys and the power light on it |

A design that does not move has one frame, no region and no poses: its picture
is `case.txt`. A design that is not a shelf's names its `kind` in `scene.json`
(`utility`, `card-folder`).

The cells are the source of the atlas: `design/tools/systemart-pixel.py` reads
`palette.txt`, `case.txt`, `poses/` and `scene.json`, and nothing else. The
other files are what a design's kit draws those from; keep them, or a design
cannot be changed.

## How a design is made

1. **The case.** Its cells come from the drawing in `../source/`: the loose
   grid of the drawing is found, one color is taken a cell, the colors are cut
   to a palette of about twenty, and the cells are put where the picture sat
   in its 256-pixel cell, so its place and size stay. What that leaves wrong
   is repaired by hand in `case.txt`: marks and words, keys, lights, ports.
2. **The camera.** A case is drawn in a parallel view. Its across, depth and
   up axes are measured from its own edges (the PlayStation's from the ring of
   its lid, the NES's from the strip of its chamber lid), and the design's kit
   (`make.py`) records them.
3. **The moving parts.** Each is a small model in that camera, at its size
   against the case, on its own hinge or rail: it has thickness, an underside
   and a rim. `design/tools/pixelmodel.py` draws a pose as cells: the nearest
   face wins a cell, a face takes its letter from the light, and a part gets
   the cell of outline round it where it is in front.
4. **The loop.** Few poses with clear timing: a part starts slowly, meets its
   stop, and settles. Nothing fades and nothing appears from nothing: a
   cartridge lives in its slot. Where the hardware shows a light or a disc
   that turns, the loop uses it. The first frame is the still's pose, and the
   loop ends there.
5. **The facts** come from the hardware: its manual, its measures and how its
   mechanism works. No pixel of a photograph or of another artist's work goes
   in. A design's kit names what it rests on and what it estimates.

```sh
cd design/systems/original/pixel && /usr/bin/python3 second.py NES   # a console's poses, from its kit
/usr/bin/python3 screens.py GG                                    # a handheld's
cd -
/usr/bin/python3 design/tools/systemart-pixel.py                # animations/ and the catalogue
/usr/bin/python3 design/tools/systemart.py                      # the launcher's atlases and frame tables
/usr/bin/python3 tools/systemart-original-check.py
```

## The designs

| Key | Loop | Rests on | Estimated |
|---|---|---|---|
| `PS1` | The open key goes down, the lid springs up on its back hinge and passes its stop, the disc runs down; the lid is pushed shut. 16 poses. | The lid is hinged at the back and lifted by a spring; a disc sits on the spindle and stops when the lid opens. | The lid's full angle (69 degrees). |
| `NES` | Power off, the chamber lid lifts, the Game Pak comes up and out, goes back in level and is pressed down, the lid shuts, power on. 14 poses. | The manual: open the chamber lid, insert the Game Pak label up, press it down. POWER latches in while the power is on. The Game Pak is 120 x 133 x 17 mm. | The lid's angle (90 degrees); the Game Pak is drawn 7 percent wider, to the lid of this drawing. |

The marks and names of the hardware stay their makers'.

## Which designs are finished

| State | Designs |
|---|---|
| Finished | every design in this folder |

`PS1` and `DC` are also closed in `second.py` (`DONE`): no kit draws them
again. Take art for another use (the site, a video, a mock) from
`../animations/` as `main` has it.

## The kits

The folder is also where a design is drawn. Run a kit here; it writes the
design's cells and then builds the design.

    /usr/bin/python3 second.py GENESIS        one console: its kit, its controls, its build
    /usr/bin/python3 second.py                every console

| File | What |
|---|---|
| `second.py` | each console's own controls (power, reset, the pad's keys, a stick, a light) and the order of its loop; it runs the console's kit first |
| `carts2.py` | the kit of the consoles with a cartridge or a board that is pulled and put back |
| `<KEY>/make.py` | the kit of a console with a lid, a tray, a card or a door of its own |
| `screens.py` | the kit of the handhelds: the case on the fine grid with `touch.txt`, and the screen's loop from `<KEY>/screen/` (a pose's own cells, `.` where the case shows) |
| `tools/motion.py` | how a part moves with weight: grip, slow start, fast middle, a stop that it passes and settles on |
| `tools/polish.py` | the clean case: a cell takes the color most of the old drawing has under it, then the hand-set cells of `touch.txt` |
| `tools/acts.py` | a key that goes down, a light, a switch, a stick, a cross that tips; and how they are put round a kit's loop |
| `tools/calm.py` | for a design with no kit: a flat face loses its specks, a straight outline its small bumps |
| `tools/pm.py`, `lidkit.py`, `traykit.py` | the small 3D model and the lid and tray kits; a tool, nothing of it ships |
| `tools/film.py`, `posesheet.py`, `beside.py`, `ruled.py`, `lint.py` | pictures to look at a design: the whole loop frame by frame, poses side by side, the cells beside the old drawing with a ruler |

A finished design is named in `second.py` (`DONE`): its cells are the design and
no kit draws it again. The designs with no kit here (the symbols, the
folders) are their cells; change a cell in `case.txt` or a pose.
The pictures the tools write go to `.work/`, which is not kept.
