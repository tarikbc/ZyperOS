#!/usr/bin/env python3
"""The Player 2 page's controller in pixel art: design/pixel/pad/.

    python3 design/tools/genpad.py            writes every sprite, and the page's art.js
    python3 design/tools/genpad.py --check    fails when a file is stale

The pad a friend's phone shows (res/web/play, DESIGN.md 11.43) is drawn on
cells, as Zyper is (10.1): a d-pad of 48 cells, round buttons of 28, pills
for SELECT and START, the wells they sit in and the bar's switch. Every part
is a shape put on the grid here, in the palette's letters
(design/pixel/palette.txt), with its light from the top left: a cell of
highlight along its upper and left edges, two of shade along its lower and
right ones. A held part is the accent, sunk: no highlight, the shade all
round. The tools add the one cell of outline round a part
(design/tools/pixelart.py), so it is not in the files.

A set is the same shapes in other colors of the one palette, and the page
wears the one for its ground (my picks in the Player 2 Pixel Pad lab,
2026-12-24):

    beard   off-white keys in a cap-grey well, as Zyper's beard on his cap:
            on a light page
    ink     ink keys in a grey well, as the handheld's own: on a dark page

The page draws them itself, on whole device pixels, from res/web/play/art.js,
which this tool writes from the same sprites: the palette's colors by their
letters and every sprite's rows, the outline already round each part at
rest. The accent's two letters (l and L) stay letters there, and the page
gives them the player's own accent.

A computer plays with its keys, and the page and the site's demo show them as
keycaps in the pad's own look: the same faces, the same light from the top
left, the cap's front under it, and held it is the accent, down on its front.
`cap-x-held` is a held one, in both sets the same, as a held button is.

The d-pad's held arms are sprites of their own, laid over the d-pad at rest,
so a diagonal is two of them; and the d-pad leaning to a held side is drawn
again on the cells for each of the eight directions, half way and all the
way. B and A go down into their wells the same way, in the same two steps.
Nothing is ever a picture turned.

With Picture off the page shows Zyper fall asleep where the game's picture
was, as in Try It and on the clock: he lies down, his head goes down onto
his paws, his eyes shut, and he curls up and breathes under his three z's.
They are the launcher's own cells (src/zyperbody.c, compiled here and asked
for each pose), with the launcher's own cell round them, in the palette's
letters, so the page and the handheld show the same dog. `down-N` is him
lying down, `doze-N` his head going down (`doze-shut` the last of it, his
eyes shut), `nap-N` a breath's frame (the same frame is never written
twice) and `zee-N` a z; art.js has, beside them, the cell his z's start
from. Python's
standard library, and a C compiler for those.
"""
import importlib.util
import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "design/pixel/pad"
PAGE = ROOT / "res/web/play/art.js"

# face, highlight, shade, legend; the well and its rim; a pill's face and its words
SETS = {
    "beard": dict(face="w", hi="W", shade="g", ink="d", well="d", rim="s", pill="g", pill_hi="w", pill_shade="d", word="s"),
    "ink":   dict(face="d", hi="g", shade="s", ink="W", well="g", rim="d", pill="d", pill_hi="g", pill_shade="s", word="W"),
}
# The accent, sunk; what is written on it is X, the text's own color there
HELD = dict(face="l", hi="L", shade="L", ink="X")

# The d-pad leans to the held side, as a real one tips on its pivot: the held
# side goes away from the eye and is drawn smaller, the other side comes
# nearer and larger. Two frames a direction: half way and all the way.
LEAN_DEG = (13, 26)
LEAN_EYE = 1.5 * 48             # how far the eye is, in cells: near, so the lean is plain at a phone's size
LEAN_SINK = (1, 3)              # and it slides this many cells to the held side, half way and all the way
LEAN = 54                       # a leaned d-pad's side: three cells more room all round

DPAD, ARM = 48, 16              # the d-pad's side and an arm's width, in cells
ROUND = 28                      # B's and A's side
WELL, ROUND_WELL = 54, 32       # the wells' sides: three cells of well round the d-pad, two round a key
PILL_W, PILL_H = 34, 12

# Letters on 5 by 7 cells, drawn at two cells a dot on B and A
BIG = {
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
}
# And on 3 by 5, for the pills
SMALL = {
    "S": ["###", "#..", "###", "..#", "###"], "E": ["###", "#..", "##.", "#..", "###"],
    "L": ["#..", "#..", "#..", "#..", "###"], "C": ["###", "#..", "#..", "#..", "###"],
    "T": ["###", ".#.", ".#.", ".#.", ".#."], "A": ["###", "#.#", "###", "#.#", "#.#"],
    "R": ["##.", "#.#", "##.", "#.#", "#.#"],
}


# A computer's keys: a cap's top, its light, its right and lower edge, and its
# front's two rows; the letter's or the mark's color is the pad's ink
CAPS = {
    "beard": dict(face="w", hi="W", shade="g", front="g", foot="d", ink="d"),
    "ink":   dict(face="d", hi="g", shade="k", front="k", foot="s", ink="w"),
}
CAP_W, CAP_H, CAP_FRONT = 16, 17, 3             # a letter's key
CAP_LOW_H, CAP_LOW_FRONT = 11, 2                # an arrow's and Esc's: a laptop's low keys
CAP_WIDE_W, CAP_WIDE_H = 20, 13                 # Shift's and Enter's: wide ones
MARKS = {
    "x": ["##....##", "##....##", ".##..##.", "..####..", "...##...", "..####..", ".##..##.", "##....##", "##....##"],
    "z": ["########", "########", ".....##.", "....##..", "...##...", "..##....", ".##.....", "########", "########"],
    "a": [".######.", "########", "##....##", "##....##", "########", "########", "##....##", "##....##", "##....##"],
    "s": [".#######", "########", "##......", "#######.", ".#######", "......##", "......##", "########", "#######."],
    "q": [".######.", "########", "##....##", "##....##", "##....##", "##.##.##", "##..####", "#######.", ".####.##"],
    "w": ["##....##", "##....##", "##....##", "##....##", "##.##.##", "##.##.##", "########", "###..###", "##....##"],
    "enter": ["..........##", "..........##", "..##......##", ".###......##", "############", "############", ".###........", "..##........"],
    "shift": [".....##.....", "....####....", "...##..##...", "..##....##..", ".####..####.", "...##..##...", "...##..##...", "...######..."],
    "up": ["...#...", "..###..", ".#####.", "#######"], "down": ["#######", ".#####.", "..###..", "...#..."],
    "left": ["...#", "..##", ".###", "####", ".###", "..##", "...#"], "right": ["#...", "##..", "###.", "####", "###.", "##..", "#..."],
    "esc": ["####.####.####", "#....#....#...", "###..####.#...", "#.......#.#...", "####.####.####"],
}
LOW = ("up", "down", "left", "right", "esc")
WIDE = ("shift", "enter")

# The sign of the keys' own button in the bar: a keyboard, in a cap's colors
BOARD = ["..............", ".#.#.#.#.#.##.", "..............", ".#.#.#.#.#.##.", "..............", ".##.######.##.", ".............."]


def grid(w, h):
    return [["."] * w for _ in range(h)]


def text(g):
    return "\n".join("".join(r) for r in g) + "\n"


def lit(g, inside, c):
    """A shape's cells: the face, a cell of highlight where the light comes
    from (up and left), two of shade where it does not"""
    h, w = len(g), len(g[0])
    for y in range(h):
        for x in range(w):
            if not inside(x, y):
                continue
            v = c["face"]
            light = not inside(x - 1, y) or not inside(x, y - 1)
            dark = not inside(x + 1, y) or not inside(x, y + 1)
            if light and not dark:
                v = c["hi"]
            elif not light and (dark or not inside(x + 2, y) or not inside(x, y + 2)):
                v = c["shade"]
            if c is HELD or c.get("sunk"):
                v = c["shade"] if not all(inside(x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))) else c["face"]
            g[y][x] = v


def cross(x, y):
    lo, hi = (DPAD - ARM) // 2, (DPAD + ARM) // 2
    if not (0 <= x < DPAD and 0 <= y < DPAD) or not (lo <= x < hi or lo <= y < hi):
        return False
    # an arm's two outer corners, a cell in, as a pixel artist rounds them
    ends = {(lo, 0), (hi - 1, 0), (lo, DPAD - 1), (hi - 1, DPAD - 1), (0, lo), (0, hi - 1), (DPAD - 1, lo), (DPAD - 1, hi - 1)}
    return (x, y) not in ends


ARMS = {"up": (0, -1), "down": (0, 1), "left": (-1, 0), "right": (1, 0)}


def in_arm(name):
    lo, hi = (DPAD - ARM) // 2, (DPAD + ARM) // 2
    vx, vy = ARMS[name]
    def f(x, y):
        if not cross(x, y):
            return False
        if vy < 0: return y < lo
        if vy > 0: return y >= hi
        if vx < 0: return x < lo
        return x >= hi
    return f


def arrow(g, name, ink):
    """An arm's arrow: six rows of a triangle, its point 5 cells from the arm's end"""
    vx, vy = ARMS[name]
    mid = DPAD // 2
    for i in range(6):
        for j in range(-i - 1, i + 1):
            if vy: x, y = mid + j, (5 + i if vy < 0 else DPAD - 6 - i)
            else: x, y = (5 + i if vx < 0 else DPAD - 6 - i), mid + j
            g[y][x] = ink


def dpad(c):
    g = grid(DPAD, DPAD)
    lit(g, cross, c)
    for name in ARMS:
        arrow(g, name, c["ink"])
    # the hub's dimple: a ring of shade, lit from the other side as a hollow is
    mid = DPAD / 2 - 0.5
    for y in range(DPAD):
        for x in range(DPAD):
            d = math.hypot(x - mid, y - mid)
            if 3.2 <= d < 4.4:
                g[y][x] = c["shade"] if x + y < DPAD - 1 else c["hi"]
    return g


def arm(name):
    g = grid(DPAD, DPAD)
    lit(g, in_arm(name), HELD)
    arrow(g, name, HELD["ink"])
    return g


def leaned(c, name, step):
    """The d-pad with the arms of `name` held, leaned that way. Only its
    shape is leaned: which cell is the cross, which a held arm, an arrow or
    the hub's ring. Then it is lit and edged again on the cells as every
    other part is, so each edge has its highlight or its shade and the
    outline is whole, and nothing is a picture turned or stretched."""
    vx, vy = DIRS[name]
    held = [a for a, (ax, ay) in ARMS.items() if (ax and ax == vx) or (ay and ay == vy)]
    # the flat d-pad as marks: N the cross, H a held arm, a and A their arrows, r and R the hub's ring
    flat = grid(DPAD, DPAD)
    for y in range(DPAD):
        for x in range(DPAD):
            if cross(x, y):
                flat[y][x] = "H" if any(in_arm(a)(x, y) for a in held) else "N"
    for a in ARMS:
        arrow(flat, a, "A" if a in held else "a")
    mid = DPAD / 2 - 0.5
    for y in range(DPAD):
        for x in range(DPAD):
            d = math.hypot(x - mid, y - mid)
            if 3.2 <= d < 4.4:
                flat[y][x] = "r" if x + y < DPAD - 1 else "R"
    # A corner is the lean to one side and then to the other, each less:
    # every step is along the grid
    t = math.radians(LEAN_DEG[step - 1]) * (0.62 if vx and vy else 1)
    sink = LEAN_SINK[step - 1] * (0.67 if vx and vy else 1)
    m = tip(flat, DPAD, vx, 0, t, sink) if vx else tip(flat, DPAD, 0, 0, 0, 0)
    if vy:
        m = tip(m, LEAN, 0, vy, t, sink)
    at = lambda x, y: m[y][x] if 0 <= x < LEAN and 0 <= y < LEAN else "."
    body = lambda x, y: at(x, y) != "."
    sunk = lambda x, y: at(x, y) in "HA"
    g = grid(LEAN, LEAN)
    lit(g, body, c)
    lit(g, sunk, HELD)
    # where a held arm meets the rest, the rest keeps its own light: only the cross's own edge is lit
    for y in range(LEAN):
        for x in range(LEAN):
            ch = at(x, y)
            if ch == "a": g[y][x] = c["ink"]
            elif ch == "A": g[y][x] = HELD["ink"]
            elif ch == "r": g[y][x] = c["shade"]
            elif ch == "R": g[y][x] = c["hi"]
    return g


def tip(src, side, ux, uy, t, sink):
    """`src` (side cells square) leaned toward (ux, uy), one of the four
    sides, by t, and moved `sink` cells that way, on LEAN cells"""
    g = grid(LEAN, LEAN)
    mid, half = LEAN / 2 - 0.5, side / 2 - 0.5
    for y in range(LEAN):
        for x in range(LEAN):
            px, py = x - mid - ux * sink, y - mid - uy * sink
            a1, b1 = px * ux + py * uy, -px * uy + py * ux
            if not (ux or uy):
                a0, b0 = px, py
                sx, sy = round(half + a0), round(half + b0)
            else:
                den = LEAN_EYE * math.cos(t) - a1 * math.sin(t)
                if den <= 0:
                    continue
                a0 = a1 * LEAN_EYE / den
                b0 = b1 * (LEAN_EYE + a0 * math.sin(t)) / LEAN_EYE
                sx, sy = round(half + a0 * ux - b0 * uy), round(half + a0 * uy + b0 * ux)
            if 0 <= sx < side and 0 <= sy < side:
                g[y][x] = src[sy][sx]
    return g


def disk(side):
    mid, r = side / 2 - 0.5, side / 2 + 0.1
    return lambda x, y: 0 <= x < side and 0 <= y < side and math.hypot(x - mid, y - mid) <= r


def letter(g, rows, x0, y0, ink, dot=1):
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                for dy in range(dot):
                    for dx in range(dot):
                        g[y0 + j * dot + dy][x0 + i * dot + dx] = ink


def round_key(c, ch, held=False):
    g = grid(ROUND, ROUND)
    k = HELD if held else c
    lit(g, disk(ROUND), k)
    if not held:
        # a glint, where a real key catches the light
        for x, y in ((8, 5), (9, 5), (7, 6), (8, 6), (6, 7), (7, 7), (6, 8)):
            g[y][x] = c["hi"]
    letter(g, BIG[ch], (ROUND - 10) // 2, (ROUND - 14) // 2 + (1 if held else 0), k["ink"], 2)
    return g


def pressed_key(ch, step):
    """B or A going down into its well, as the d-pad leans: the key is the
    accent, sunk, a cell smaller all round and a cell lower half way, two
    and two all the way, its letter going down with it"""
    g = grid(ROUND, ROUND)
    mid, r = ROUND / 2 - 0.5, ROUND / 2 + 0.1 - step
    lit(g, lambda x, y: 0 <= x < ROUND and 0 <= y < ROUND and math.hypot(x - mid, y - (mid + step)) <= r, HELD)
    letter(g, BIG[ch], (ROUND - 10) // 2, (ROUND - 14) // 2 + 1 + step, HELD["ink"], 2)
    return g


def pill(c, word, held=False):
    r = PILL_H / 2
    def inside(x, y):
        if not (0 <= x < PILL_W and 0 <= y < PILL_H):
            return False
        cx = min(max(x, r - 0.5), PILL_W - r - 0.5)
        return math.hypot(x - cx, y - (r - 0.5)) <= r + 0.1
    g = grid(PILL_W, PILL_H)
    k = HELD if held else dict(face=c["pill"], hi=c["pill_hi"], shade=c["pill_shade"])
    lit(g, inside, k)
    wide = len(word) * 4 - 1
    x = (PILL_W - wide) // 2
    for ch in word:
        letter(g, SMALL[ch], x, (PILL_H - 5) // 2 + (1 if held else 0), HELD["ink"] if held else c["word"])
        x += 4
    return g


def keycap(name, c, held=False):
    """A key of a computer: its top and, under it, its front. Held, it is the
    accent and down on its front, the front's last row left"""
    low = name in LOW
    mark = MARKS[name]
    w, h, front = (CAP_W, CAP_LOW_H, CAP_LOW_FRONT) if low else (CAP_WIDE_W, CAP_WIDE_H, CAP_FRONT) if name in WIDE else (CAP_W, CAP_H, CAP_FRONT)
    # an arrow's mark is an odd number of cells wide or high, and is in the middle
    w = max(w, len(mark[0]) + 4)
    w += (len(mark[0]) - w) % 2
    down = front - 1 if held else 0
    top = h - front                             # the top's height, held or not
    g = grid(w, h)
    corner = lambda x, y, t, b: (x in (0, w - 1)) and y in (t, b)
    for y in range(down, h):
        for x in range(w):
            if corner(x, y, down, h - 1):
                continue
            g[y][x] = HELD["shade"] if held else c["foot"] if y == h - 1 or front > 2 and y >= down + top + 1 else c["front"]
    for y in range(down, down + top):
        for x in range(w):
            if corner(x, y, down, down + top - 1):
                continue
            v = HELD["face"] if held else c["face"]
            if not held:
                if y == down or x == 0: v = c["hi"]
                elif x == w - 1 or y == down + top - 1: v = c["shade"]
            g[y][x] = v
    letter(g, mark, (w - len(mark[0])) // 2, down + (top - len(mark) + 1) // 2, HELD["ink"] if held else c["ink"])
    return g


def well(c, side):
    g = grid(side, side)
    lit(g, disk(side), dict(face=c["well"], hi=c["rim"], shade=c["well"], sunk=False))
    # a hollow is lit the other way: its upper left edge in the rim's shade only
    return g


def glow(name):
    """The light of a held direction in the d-pad's well: the well's cells
    outside the cross, a sixth of the circle toward it, every second cell"""
    vx, vy = name
    g = grid(WELL, WELL)
    inside, mid, off = disk(WELL), WELL / 2 - 0.5, (WELL - DPAD) // 2
    want = math.atan2(vy, vx)
    for y in range(WELL):
        for x in range(WELL):
            if not inside(x, y) or cross(x - off, y - off):
                continue
            d = math.hypot(x - mid, y - mid)
            a = abs((math.atan2(y - mid, x - mid) - want + math.pi) % (2 * math.pi) - math.pi)
            if a <= math.radians(32) and d > 6:
                g[y][x] = "l" if d > WELL / 2 - 3 else ("L" if (x + y) % 2 == 0 else ".")
    return g


def switch(on):
    w, h = 22, 12
    r = h / 2
    def track(x, y):
        if not (0 <= x < w and 0 <= y < h):
            return False
        cx = min(max(x, r - 0.5), w - r - 0.5)
        return math.hypot(x - cx, y - (r - 0.5)) <= r + 0.1
    g = grid(w, h)
    lit(g, track, dict(face="l", hi="L", shade="L", sunk=True) if on else dict(face="g", hi="d", shade="d", sunk=True))
    kx = w - h + 1 if on else 1
    knob = disk(h - 2)
    k = grid(h - 2, h - 2)
    lit(k, knob, dict(face="w", hi="W", shade="g"))
    for y in range(h - 2):
        for x in range(h - 2):
            if k[y][x] != ".":
                g[y + 1][x + kx] = k[y][x]
    return g


def dot(on):
    g = grid(6, 6)
    lit(g, disk(6), dict(face="l", hi="W", shade="L") if on else dict(face="g", hi="w", shade="d"))
    return g


DIRS = {"up": (0, -1), "down": (0, 1), "left": (-1, 0), "right": (1, 0),
        "up-left": (-1, -1), "up-right": (1, -1), "down-left": (-1, 1), "down-right": (1, 1)}


# Zyper falling asleep and asleep, from the launcher's own cells with its own
# cell round them: lying down, his head going down, each breath's frame;
# then his z's, and the cell they start from
NAP_BREATHS = 9
NAP_DOWN = 2                    # between standing and lying
NAP_DOZE = 8                    # his head on its way down, 0 to 1
NAP = r"""
#include <stdio.h>
#include "zyper.h"
int main(void)
{
	static uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
	int i, z, col, row;

	zy_body_zee_cell(&col, &row);
	for (z = 1; z <= ZY_SHINE; z++) printf("%06x ", (unsigned)zy_rgb[z]);
	printf("%d %d %d %d %d %d\n", ZY_BODY_COLS, ZY_BODY_ROWS, col, row, ZY_ZEES, ZY_ZEE_MAX);
	for (i = 0; i < DOWN + DOZE + 1 + BREATHS; i++) {
		zy_body_pose p = { .gait = ZY_BODY_STAND, .squash = 1 };

		if (i < DOWN) p.duck = (float)(i + 1) / (DOWN + 1);
		else if (i < DOWN + DOZE) p.duck = 1, p.sleep = (float)(i - DOWN) / (DOZE - 1);
		else if (i == DOWN + DOZE) p.duck = 1, p.sleep = 1, p.shut = true;
		else p.duck = 1, p.sleep = 1, p.curled = p.shut = true, p.breath = (float)(i - DOWN - DOZE - 1) / (BREATHS - 1);
		zy_body(&p, 0, c);
		zy_outline(&c[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
		fwrite(c, 1, sizeof c, stdout);
	}
	for (z = 0; z < ZY_ZEES; z++) {
		static uint8_t e[ZY_ZEE_MAX][ZY_ZEE_MAX];
		int w, h;
		zy_zee(z, e, &w, &h);
		fputc(w, stdout);
		fputc(h, stdout);
		fwrite(e, 1, sizeof e, stdout);
	}
	return 0;
}
"""
_nap = None


def nap():
    """({name: grid}, the z's cell in the frames' own cells): Zyper asleep"""
    global _nap
    if _nap:
        return _nap
    spec = importlib.util.spec_from_file_location("pixelart", ROOT / "design/tools/pixelart.py")
    pa = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pa)
    with tempfile.TemporaryDirectory() as tmp:
        main, exe = Path(tmp) / "nap.c", Path(tmp) / "nap"
        main.write_text(NAP)
        subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-ffp-contract=off", f"-DBREATHS={NAP_BREATHS}", f"-DDOWN={NAP_DOWN}", f"-DDOZE={NAP_DOZE}",
                        "-I", str(ROOT / "src"), str(main), str(ROOT / "src/zyperbody.c"), str(ROOT / "src/zyperhead.c"),
                        "-lm", "-o", str(exe)], check=True)
        data = subprocess.run([str(exe)], check=True, stdout=subprocess.PIPE).stdout
    head, data = data.split(b"\n", 1)
    *rgb, w, h, col, row, zees, zmax = head.decode().split()
    w, h, col, row, zees, zmax = (int(v) for v in (w, h, col, row, zees, zmax))
    # His colors are the palette's: each index's letter by its color
    by_color = {v.upper(): k for k, v in pa.palette().items() if v and v.startswith("#") and k in "ksdgwWpt"}
    letter = ["."] + [by_color.get("#" + c.upper()) for c in rgb]
    frames, at = [], 0
    names = ([f"down-{i}" for i in range(NAP_DOWN)] + [f"doze-{i}" for i in range(NAP_DOZE)] + ["doze-shut"]
             + [None] * NAP_BREATHS)
    for _ in names:
        frames.append([list(data[at + y * w:at + (y + 1) * w]) for y in range(h)])
        at += w * h
    zs = []
    for _ in range(zees):
        zw, zh = data[at], data[at + 1]
        zs.append([list(data[at + 2 + y * zmax:at + 2 + y * zmax + zw]) for y in range(zh)])
        at += 2 + zmax * zmax
    if at != len(data):
        sys.exit("genpad: Zyper's sleep is not the frames this tool asked for")
    used = {v for f in frames for r in f for v in r if v}
    if any(letter[v] is None for v in used):
        sys.exit("genpad: one of Zyper's colors is not a letter of design/pixel/palette.txt")
    # One box for every breath, so he keeps his place from frame to frame
    xs = [x for f in frames for r in f for x, v in enumerate(r) if v]
    ys = [y for f in frames for y, r in enumerate(f) if any(r)]
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    out, seen = {}, []
    for name, f in zip(names, frames):
        g = [[letter[v] for v in r[x0:x1 + 1]] for r in f[y0:y1 + 1]]
        if name:
            out[name] = g
        elif g not in seen:
            seen.append(g)
    for i, g in enumerate(seen):
        out[f"nap-{i}"] = g
    # His z's, each on its own cells with the launcher's cell round it
    for i, z in enumerate(zs):
        out[f"zee-{i}"] = [[letter[v] for v in r] for r in z]
    _nap = out, (col - x0, row - y0)
    return _nap


def files():
    out = {}
    out.update(nap()[0])
    for name in ARMS:
        out[f"arm-{name}"] = arm(name)
    for name, v in DIRS.items():
        out[f"glow-{name}"] = glow(v)
    out["a-held"], out["b-held"] = round_key(SETS["beard"], "A", True), round_key(SETS["beard"], "B", True)
    for ch in "ab":
        for step in (1, 2):
            out[f"{ch}-press-{step}"] = pressed_key(ch.upper(), step)
    out["select-held"], out["start-held"] = pill(SETS["beard"], "SELECT", True), pill(SETS["beard"], "START", True)
    out["switch-off"], out["switch-on"], out["dot-off"], out["dot-on"] = switch(False), switch(True), dot(False), dot(True)
    for s in CAPS:
        out[f"{s}-board"] = [[CAPS[s]["ink" if c == "#" else "face"] for c in row] for row in BOARD]
    for name in MARKS:
        out[f"cap-{name}-held"] = keycap(name, None, True)
        for s, c in CAPS.items():
            out[f"{s}-cap-{name}"] = keycap(name, c)
    for s, c in SETS.items():
        out[f"{s}-dpad"] = dpad(c)
        out[f"{s}-a"], out[f"{s}-b"] = round_key(c, "A"), round_key(c, "B")
        out[f"{s}-select"], out[f"{s}-start"] = pill(c, "SELECT"), pill(c, "START")
        out[f"{s}-well"], out[f"{s}-well-round"] = well(c, WELL), well(c, ROUND_WELL)
        for name in DIRS:
            for step in (1, 2):
                out[f"{s}-lean-{name}-{step}"] = leaned(c, name, step)
    return {k: text(v) for k, v in out.items()}


def runs(row):
    """A row as its runs: each letter, and how many when more than one (wwww..k: w4.2k)"""
    out, i = "", 0
    while i < len(row):
        n = 1
        while i + n < len(row) and row[i + n] == row[i]:
            n += 1
        out += row[i] + (str(n) if n > 1 else "")
        i += n
    return out


def page(made):
    """res/web/play/art.js: the palette and the sprites as the page draws them"""
    spec = importlib.util.spec_from_file_location("pixelart", ROOT / "design/tools/pixelart.py")
    pa = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pa)
    sprites, used = {}, set()
    for name in sorted(made):
        rows = [r for r in made[name].splitlines()]
        # what lies over a part at rest has no outline of its own, and Zyper
        # and his z's come with the launcher's
        if not name.startswith(("arm-", "glow-", "down-", "doze-", "nap-", "zee-")):
            rows = pa.outlined(rows)
        used.update("".join(rows))
        sprites[name] = [runs(r) for r in rows]
    pal = {k: v for k, v in pa.palette().items() if k in used and v and v.startswith("#")}
    # Zyper asleep: how many frames of each part, and the cell his z's start
    # from, in a frame's own cells
    at = nap()[1]
    count = lambda part: sum(1 for k in made if k.startswith(part) and k[len(part):].isdigit())
    asleep = {"down": count("down-"), "doze": count("doze-"), "frames": count("nap-"), "zee": list(at)}
    return ("/* SPDX-License-Identifier: GPL-3.0-only */\n"
            "/* The play page's pad in pixel art: the palette's colors by their letters and\n"
            " * every sprite's rows, each row as its runs (a letter, then how many when more\n"
            " * than one). GENERATED by design/tools/genpad.py from design/pixel/pad:\n"
            " * edit there, never here. */\n"
            "window.P2ART = " + json.dumps({"pal": pal, "s": sprites, "nap": asleep}, separators=(",", ":")) + ";\n")


def main():
    check = "--check" in sys.argv
    stale = []
    OUT.mkdir(parents=True, exist_ok=True)
    made = files()
    for name, body in made.items():
        p = OUT / f"{name}.txt"
        if check:
            if not p.is_file() or p.read_text() != body:
                stale.append(p.name)
        else:
            p.write_text(body)
    for p in OUT.glob("*.txt"):
        if p.stem not in made:
            stale.append(p.name + " (no shape makes it)") if check else p.unlink()
    # Every edge of a leaned d-pad is lit or shaded, never bare: a cell that
    # has the ground beside it is its highlight, its shade or, on a held
    # arm, the accent's shade; and with the outline round it no cell of any
    # part touches what is behind it
    spec = importlib.util.spec_from_file_location("pixelart", ROOT / "design/tools/pixelart.py")
    pa = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pa)
    for name, body in made.items():
        if name.startswith("glow-") or name.startswith("arm-") or "-well" in name or name.startswith(("switch", "dot", "down-", "doze-", "nap-", "zee-")):
            continue
        rows = body.splitlines()
        c = SETS.get(name.split("-")[0])
        edge = {HELD["shade"], HELD["face"]} | ({c["hi"], c["shade"], c.get("pill_hi"), c.get("pill_shade")} if c else set())
        for y, row in enumerate(rows):
            for x, ch in enumerate(row):
                if ch == ".":
                    continue
                out = lambda dx, dy: not (0 <= y + dy < len(rows) and 0 <= x + dx < len(row)) or rows[y + dy][x + dx] == "."
                light, dark = out(-1, 0) or out(0, -1), out(1, 0) or out(0, 1)
                # a cell with the ground on a lit side and on a shaded side too is a corner: the face
                bare = (light or dark) and not (light and dark)
                if bare and "lean" in name and ch not in edge:
                    stale.append(f"{name}: the cell at {x},{y} is on the edge and is neither lit nor shaded ({ch})")
        out = pa.outlined(rows)
        for y, row in enumerate(out):
            for x, ch in enumerate(row):
                if ch in ".k":
                    continue
                if any(not (0 <= y + dy < len(out) and 0 <= x + dx < len(row)) or out[y + dy][x + dx] == "."
                       for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    stale.append(f"{name}: the cell at {x},{y} has no outline between it and the ground")
    js = page(made)
    if check:
        if not PAGE.is_file() or PAGE.read_text() != js:
            stale.append("res/web/play/art.js")
    else:
        PAGE.write_text(js)
    if stale:
        sys.exit("genpad: " + "; ".join(stale[:12]) + (" ..." if len(stale) > 12 else "") + (" (run design/tools/genpad.py)" if check else ""))
    print(f"genpad: {len(made)} sprites in design/pixel/pad and res/web/play/art.js" + (" are current" if check else ""))


if __name__ == "__main__":
    main()
