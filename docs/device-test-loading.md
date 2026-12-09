# Device test: the loading picture at the hold

DESIGN.md 11.73's target: a game's start or resume still loading at
**hold-load** (500 ms) has its loading picture up at the hold. Diatom asks
for the picture as the load starts, the launcher draws it and writes its
file while the hold runs (170 to 340 ms on a Pixel 2), and from the hold
Diatom looks for the file once a frame (33 ms). On target, the file is
complete at the first look.

`check-loadstate` checks the order only (no picture before the hold, the
picture once its file is complete, then the game): a shared runner's own
load can make the launcher late, and the time it gives is not a
handheld's. The time is measured here, on the handheld, from the lines
Diatom and the launcher write to its log at each load that reaches the hold:

```
loading: the start's picture, 640x480 over the panel's frame, 3 lines, written in 212 ms
diatom: loading: the hold, 500 ms, at 503 ms in: its picture's file complete
diatom: loading: its picture at look 1 (one each 33 ms from the hold), 503 ms in
```

`tools/loading-hold.py` reads them: one line a load, `ok` for a picture up
at the first look, `LATE` for one that came at a later look (and how far
past the hold) or never came though the load went on past it. It exits 0
when every one was ready, 1 when one was not, and 2 when the log has no load
past the hold.

## When

Before each release and each release candidate, on the Pixel 2, with the
exact files that will ship (docs/releases/README.md, "Making one" step 3
and "Release candidates" step 2). Also after a change to the launcher's
picture (`src/loadstate.c`) or to Diatom's (`diatom/src/loading.c`).

## Steps

1. The Pixel 2 on the cable, with a development image or Developer Mode, as
   `tools/px2` needs (its lock, its card check).
2. Restart it, so this boot's log holds this test alone.
3. Start each of these 5 times, each time waiting for the game, then MENU >
   Quit:
   - an N64 game in a `.zip` (its start about 1.2 s);
   - a Dreamcast game, the first start after the restart (about 1 s);
   - then, in one of them, MENU > Reset: the resume's picture.

   By hand on the handheld, or over the cable with `tools/px2 open PATH`
   (a game under `/mnt/SDCARD/Roms`), `tools/px2 status` until it says
   `state=running`, and `tools/px2 quit`.
4. `tools/loading-hold.py --px2` reads this boot's log over the cable
   (`tools/px2 log`) and says each load. On a card other than the 32 GB
   test card, `--real-card` as well, as `tools/px2` asks: the log is only
   read.
5. Every load `ok`: the target holds. A `LATE` one: compare the launcher's
   "written in N ms" with the hold. The launcher's drawing is the usual
   cause (DESIGN.md 11.73, "Who draws it"); find it before the release.

A tester's handheld (a Brick, a Smart Pro, an R36S): File Transfer's
**Download logs**, then `tools/loading-hold.py <the .tar.gz>`, which reads
each boot's `zyperos.log` in it, oldest first.
