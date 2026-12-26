#!/usr/bin/env python3
"""Fetch, the game zyperos.com's Player 2 demo plays: its pixel art.

The demo's two players are Zyper and his friend Shurastey, a golden
retriever, each in a cape of his own color, in the dogs' heaven: a meadow
over the clouds, where they fetch the pack's toys out of bubbles. Everything
it draws is made here, on the game's own 288 x 216 pixels, a pixel for a cell, as palette
indices (the play page's picture is indices too, src/p2d/codec.h):

- Zyper, from the launcher's own drawing of him (src/zyperbody.c, the same
  file design/tools/genzyperside.py compiles): standing, walking, running,
  in a jump, flying in his cape, lying, asleep, barking, in a play bow
- Shurastey, from design/tools/shurasteydef.py, his definition: the same
  poses, on his own larger grid
- the toys of design/pixel/toys, each in a color of design/pixel/palette.txt
- the meadow over the clouds: sky, the peaks that stand out of the clouds,
  hills, pines and a cabin, drawn here, one picture whose
  colors are a day's or a night's (two palettes)
- the small things: bubbles, clouds, hearts, halos, z's, a butterfly, a
  rainbow

    design/tools/genfetch.py            writes site/player-two-art.js
    design/tools/genfetch.py --check    fails when that file is stale
    design/tools/genfetch.py --sheet OUT.png
                                        every sprite and both valleys on one
                                        sheet, for a review (needs Pillow)

Needs a C compiler (CC=, else cc). Run it again after Zyper's body, a toy or
anything here changes, and commit what it writes.
"""
import base64
import importlib.util
import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "site/player-two-art.js"
W, H = 288, 216
# Where the meadow begins, and where the players' paws are
MEADOW = 168
GROUND = 188
# The cabin's left wall, and its foot (valley() finds it on the hill)
CABIN = [212, 0]

def tool(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / f"design/tools/{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


pixelart = tool("pixelart")
shurasteydef = tool("shurasteydef")

# ---- the colors -----------------------------------------------------------------
#
# An index a color. Zyper's own come first, in src/zyper.h's order, then the
# two capes (player 2's is ZyperOS's accent, as Try It's cape is the accent
# the player chose; player 1's is the sky's blue), then palette.txt's letters
# the toys use, then the valley's, which are this game's own: each has a
# day's color and a night's. Zyper, the toys and the capes keep theirs.
ACCENT = 0xBEF23C
BLUE = 0x5CB8F5


def mix(a, b, t):
    return sum(round((a >> s & 255) * (1 - t) + (b >> s & 255) * t) << s for s in (16, 8, 0))


SCENE = (
    # name        day       night
    ("sky1",      0x4E9FE3, 0x0C1230),
    ("sky2",      0x66B1EC, 0x121A3F),
    ("sky3",      0x84C4F2, 0x1A2450),
    ("sky4",      0xA6D7F7, 0x243062),
    ("sky5",      0xC9E8FA, 0x2F3D74),
    ("sun",       0xFFE27A, 0xE9EEF8),
    ("glow",      0xDDF0FB, 0x3A4A86),
    ("cloud",     0xFFFFFF, 0x4A5890),
    ("cloud2",    0xD3E6F4, 0x36437A),
    ("far",       0x93A9CC, 0x2B356A),
    ("far2",      0x7388B3, 0x212A58),
    ("snow",      0xF4F8FC, 0x9AA6D0),
    ("snow2",     0xCBD9EC, 0x6C79AC),
    ("bank",      0xFFFFFF, 0x56659E),
    ("bank2",     0xE3EEF8, 0x414E86),
    ("bank3",     0xC2D6EC, 0x303B6E),
    ("halo",      0xFFE27A, 0xFFE27A),
    ("halo2",     0xE0A93A, 0xE0A93A),
    ("hill",      0x79C45F, 0x1F4548),
    ("hill2",     0x5BAA52, 0x18383E),
    ("pine",      0x2F7F53, 0x0F2A30),
    ("pine2",     0x215F42, 0x0A1F26),
    ("trunk",     0x7A5A3C, 0x1C1A24),
    ("wood",      0xBE8E5C, 0x4A3A3C),
    ("wood2",     0x93693F, 0x35292F),
    ("roof",      0x6B4238, 0x261C28),
    ("roof2",     0x4E2F2A, 0x1A1320),
    ("window",    0x3F5368, 0xFFD45E),
    ("grasstop",  0xA6E873, 0x35705A),
    ("grass",     0x6CC055, 0x24544A),
    ("grass2",    0x55A64B, 0x1B443F),
    ("grass3",    0x44903F, 0x143735),
    ("shadow",    0x3A7F3A, 0x0F2B2B),
    ("petal",     0xFFFFFF, 0x8E9AC8),
    ("petal2",    0xF7A8C4, 0x7A5E94),
    ("petal3",    0xFFD75E, 0x8C7A4E),
    ("ghost",     0x3F86C9, 0x2A3568),
    ("star",      0x4E9FE3, 0xF4F6FF),
    ("heart",     0xF2617F, 0xF2617F),
    ("heart2",    0xC43E63, 0xC43E63),
    ("panel",     0x111310, 0x111310),
    ("bow1",      0xF2617F, 0xF2617F),
    ("bow2",      0xFFA94D, 0xFFA94D),
    ("bow3",      0xFFE27A, 0xFFE27A),
    ("bow4",      0x8EDB6A, 0x8EDB6A),
    ("bow5",      0x6CB6F2, 0x6CB6F2),
    ("bow6",      0xA78BE8, 0xA78BE8),
)
ZY = ("coat", "cap", "pink", "beard", "ink", "tongue", "out", "shine")
LETTERS = {"k": "out", "s": "ink", "d": "cap", "g": "coat", "w": "beard", "W": "shine", "p": "pink", "t": "tongue"}
OWN = ("l", "L", "b", "B", "y", "Y")   # palette.txt's letters with an index of their own


def colors(zy_rgb):
    """[(name, day, night)], the index its place; 0 is no cell"""
    pal = pixelart.palette()
    out = [("none", 0, 0)]
    out += [(n, v, v) for n, v in zip(ZY, zy_rgb)]
    edge = zy_rgb[ZY.index("out")]
    for name, c in (("cape", ACCENT), ("cape1", BLUE)):
        out += [(name, c, c), (name + "in", mix(c, edge, 0.45), mix(c, edge, 0.45))]
    out += [(l, int(pal[l][1:], 16), int(pal[l][1:], 16)) for l in OWN]
    # Shurastey's coat: his own colors, by day and by night
    for name, (r, g, b) in shurasteydef.COLORS.items():
        out.append((name, r << 16 | g << 8 | b, r << 16 | g << 8 | b))
    out += list(SCENE)
    return out


# ---- Zyper ----------------------------------------------------------------------
#
# Every frame is the launcher's whole grid, ZY_BODY_COLS x ZY_BODY_ROWS, so he
# keeps his place from frame to frame: his middle between columns 23 and 24,
# the ground under row 40.
POSES = r"""
	int i;
	/* standing in his cape, his tail wagging */
	for (i = 0; i < 8; i++) { now = (unsigned)(i * 285.6f / 8); P(.gait = ZY_BODY_STAND, .squash = 1, .pitch = 0.2f, .wag = 1, .pant = 0.8f, .cape = 1); }
	/* walking and running: a frame for each twelfth of a step */
	for (i = 0; i < 12; i++) { now = (unsigned)(i * 285.6f / 12); P(.phase = i * 2.0f / 12, .gait = ZY_BODY_WALK, .squash = 1, .pant = 0.8f, .wag = 0.6f, .cape = 1, .cape_fly = 0.3f); }
	for (i = 0; i < 12; i++) { now = (unsigned)(i * 285.6f / 12); P(.phase = i * 2.0f / 12, .gait = ZY_BODY_RUN, .squash = 1, .pant = 1, .ear = 0.6f, .wag = 0.3f, .cape = 1, .cape_fly = 0.7f); }
	now = 0;
	/* a jump: up, over, down; then the landing */
	P(.air = true, .jump_t = 0.15f, .squash = 1, .cape = 1, .cape_fly = 0.4f, .ear = 0.3f);
	P(.air = true, .jump_t = 0.5f, .squash = 1, .cape = 1, .cape_fly = 0.5f, .ear = 0.5f);
	P(.air = true, .jump_t = 0.9f, .squash = 1, .cape = 1, .cape_fly = 1, .ear = 1);
	P(.gait = ZY_BODY_STAND, .squash = 0.88f, .cape = 1);
	P(.gait = ZY_BODY_STAND, .squash = 1, .duck = 1, .cape = 1, .wag = 1);
	/* flying: his nose up, level, down; his cape's ripple */
	for (i = 0; i < 6; i++) { now = (unsigned)(i * 166.7f / 6); P(.squash = 1, .pitch = 0.3f, .ear = 1, .pant = 0.8f, .fly = 1, .rock = -0.35f, .cape = 1, .cape_fly = 1); }
	for (i = 0; i < 6; i++) { now = (unsigned)(i * 166.7f / 6); P(.squash = 1, .pitch = 0.1f, .ear = 1, .pant = 0.8f, .fly = 1, .cape = 1, .cape_fly = 1); }
	for (i = 0; i < 6; i++) { now = (unsigned)(i * 166.7f / 6); P(.squash = 1, .ear = 1, .fly = 1, .rock = 0.35f, .cape = 1, .cape_fly = 1); }
	now = 0;
	/* asleep, a breath out and in; a bark; looking up; the play bow */
	P(.gait = ZY_BODY_STAND, .squash = 1, .sleep = 1, .curled = true, .shut = true, .breath = 0);
	P(.gait = ZY_BODY_STAND, .squash = 1, .sleep = 1, .curled = true, .shut = true, .breath = 1);
	P(.gait = ZY_BODY_STAND, .squash = 1, .yawn = 1, .pitch = 0.6f, .cape = 1, .wag = 1);
	P(.gait = ZY_BODY_STAND, .squash = 1, .pitch = 1, .cape = 1, .wag = 1);
	P(.gait = ZY_BODY_STAND, .squash = 1, .bow = 1, .yawn = 1, .cape = 1, .wag = 1);
	/* Try It's other moves (src/stickhero.c). Lying down by steps, and the
	 * crawl, a frame for each twelfth of a step */
	P(.gait = ZY_BODY_STAND, .squash = 1, .duck = 0.34f, .cape = 1);
	P(.gait = ZY_BODY_STAND, .squash = 1, .duck = 0.67f, .cape = 1);
	for (i = 0; i < 12; i++) P(.phase = i * 2.0f / 12, .gait = ZY_BODY_CRAWL, .squash = 1, .duck = 1, .cape = 1);
	/* His secret: dozing off, his head going down onto his paws, then his
	 * eyes shut; and asleep, curled up, five steps of a breath */
	for (i = 0; i < 8; i++) P(.gait = ZY_BODY_STAND, .squash = 1, .duck = 1, .sleep = i / 7.0f, .cape = 1);
	P(.gait = ZY_BODY_STAND, .squash = 1, .duck = 1, .sleep = 1, .shut = true, .cape = 1);
	for (i = 0; i < 5; i++) P(.gait = ZY_BODY_STAND, .squash = 1, .sleep = 1, .curled = true, .shut = true, .breath = i / 4.0f, .cape = 1);
	/* Waking, his stretch at twelve moments of zyper-stretch: into a play
	 * bow, yawning in it; then his hind legs stretched back; then up */
	for (i = 0; i < 12; i++) {
		const float s = (i + 0.5f) / 12;
		const float bow = s < 0.3f ? ds_turn(s / 0.3f) : s < 0.48f ? 1.0f : s < 0.62f ? 1.0f - ds_turn((s - 0.48f) / 0.14f) : 0.0f;
		const float reach = s < 0.48f ? 0.0f : s < 0.62f ? ds_turn((s - 0.48f) / 0.14f) : s < 0.8f ? 1.0f : 1.0f - ds_turn((s - 0.8f) / 0.2f);
		const float yawn = s > 0.1f && s < 0.44f ? sinf(3.14159265f * (s - 0.1f) / 0.34f) : 0.0f;
		P(.gait = ZY_BODY_STAND, .squash = 1, .bow = bow, .reach = reach, .yawn = yawn, .duck = s < 0.3f ? 1.0f - ds_turn(s / 0.3f) : 0.0f,
		  .shut = yawn > 0.35f, .ear = 0.5f * yawn, .wag = s < 0.62f ? 1.0f : 0.4f, .cape = 1);
	}
"""
FRAMES = ([f"stand{i}" for i in range(8)] + [f"walk{i}" for i in range(12)] + [f"run{i}" for i in range(12)]
          + ["jump0", "jump1", "jump2", "squash", "lie"]
          + [f"flyu{i}" for i in range(6)] + [f"fly{i}" for i in range(6)] + [f"flyd{i}" for i in range(6)]
          + ["sleep0", "sleep1", "bark", "up", "bow"]
          + ["duck1", "duck2"] + [f"crawl{i}" for i in range(12)] + [f"doze{i}" for i in range(8)] + ["dozeshut"]
          + [f"nap{i}" for i in range(5)] + [f"stretch{i}" for i in range(12)])
PROGRAM = r"""
#include <math.h>
#include <stdio.h>
#include "design.h"
#include "zyper.h"
static unsigned now;
static void put(const zy_body_pose *p)
{
	static uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
	zy_body(p, now, c);
	zy_outline(&c[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	fwrite(c, 1, sizeof c, stdout);
}
#define P(...) put(&(zy_body_pose){ __VA_ARGS__ })
int main(void)
{
	int z;
	for (z = 1; z <= ZY_SHINE; z++) printf("%06x ", (unsigned)zy_rgb[z]);
	printf("%d %d %d %d %d\n", ZY_BODY_COLS, ZY_BODY_ROWS, ZY_CAPE, ZY_CAPE_IN, ZY_ZEE_MAX);
""" + POSES + r"""
	/* his z's, each on its own small grid: the size, then the cells */
	for (z = 0; z < ZY_ZEES; z++) {
		static uint8_t c[ZY_ZEE_MAX][ZY_ZEE_MAX];
		int w, h;
		zy_zee(z, c, &w, &h);
		fputc(w, stdout);
		fputc(h, stdout);
		fwrite(c, 1, sizeof c, stdout);
	}
	return 0;
}
"""


def zyper():
    """His colors, his frames {name: rows of indices} and his z's"""
    with tempfile.TemporaryDirectory() as tmp:
        main, exe = Path(tmp) / "fetch.c", Path(tmp) / "fetch"
        main.write_text(PROGRAM)
        subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-ffp-contract=off", "-I", str(ROOT / "src"), str(main),
                        str(ROOT / "src/zyperbody.c"), str(ROOT / "src/zyperhead.c"), "-lm", "-o", str(exe)], check=True)
        data = subprocess.run([str(exe)], check=True, stdout=subprocess.PIPE).stdout
    head, data = data.split(b"\n", 1)
    *rgb, w, h, cape, cape_in, zmax = head.decode().split()
    w, h, cape, cape_in, zmax = int(w), int(h), int(cape), int(cape_in), int(zmax)
    rgb = [int(v, 16) for v in rgb]
    if (cape, cape_in) != (9, 10) or len(rgb) != 8:
        raise SystemExit("genfetch: src/zyper.h's colors are not the eight and the cape this tool knows")
    frames, at = {}, 0
    for name in FRAMES:
        cells = data[at:at + w * h]
        at += w * h
        frames["zy-" + name] = [list(cells[y * w:(y + 1) * w]) for y in range(h)]
    for z in range(3):
        zw, zh = data[at], data[at + 1]
        cells = data[at + 2:at + 2 + zmax * zmax]
        at += 2 + zmax * zmax
        frames[f"zee{z}"] = [list(cells[y * zmax:y * zmax + zw]) for y in range(zh)]
    if at != len(data):
        raise SystemExit("genfetch: the frames and the list of their names differ")
    return rgb, frames


def shurastey(ix):
    """His frames, in Player 1's cape: names to indices"""
    key = {"cape": "cape1", "capein": "cape1in"}
    index = lambda rows: [[ix[key.get(v, v)] if v else 0 for v in r] for r in rows]
    out = {"sh-" + name: index(shurasteydef.pose(**args)) for name, args in shurasteydef.frames(1.0).items()
           if not name.startswith("sit")}
    # No frame may reach its grid's edge: a cell of him would be cut there
    cut = [n for n, rows in out.items() if any(rows[0]) or any(r[0] or r[-1] for r in rows)]
    if cut:
        raise SystemExit("genfetch: Shurastey reaches the edge of his grid in " + ", ".join(cut[:6]))
    return out


# ---- drawing on a grid of indices -------------------------------------------------

class Grid:
    def __init__(self, w, h, fill=0):
        self.w, self.h = w, h
        self.c = [[fill] * w for _ in range(h)]

    def px(self, x, y, v):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.c[y][x] = v

    def rect(self, x0, y0, x1, y1, v):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.px(x, y, v)

    def rows(self):
        return self.c


BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))


def dither(x, y, share):
    """True for `share` of the cells, 0 to 1, in an ordered pattern"""
    return share * 16 > BAYER[y & 3][x & 3] + 0.5


def lettered(rows, ix, main=None, shade=None):
    """A design/pixel sprite's letters as indices; X and x are `main` and `shade`"""
    out = []
    for r in rows:
        line = []
        for ch in r:
            if ch == ".":
                line.append(0)
            elif ch == "X":
                line.append(ix[main])
            elif ch == "x":
                line.append(ix[shade])
            else:
                line.append(ix[LETTERS.get(ch, ch)])
        out.append(line)
    return out


def outline(rows, edge):
    """One cell of `edge` round a thing, as pixelart.outlined: a cell of margin for it"""
    w, h = len(rows[0]) + 2, len(rows) + 2
    g = [[0] * w] + [[0] + list(r) + [0] for r in rows] + [[0] * w]
    out = [list(r) for r in g]
    for y in range(h):
        for x in range(w):
            if g[y][x] == 0 and any(0 <= y + dy < h and 0 <= x + dx < w and g[y + dy][x + dx] not in (0, edge)
                                    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                out[y][x] = edge
    return out


def art(text, ix, key):
    """Rows of one-letter cells, `key` a letter's color name"""
    return [[0 if ch == "." else ix[key[ch]] for ch in r] for r in text.strip().splitlines()]


# ---- the toys --------------------------------------------------------------------

TOYS = {            # design/pixel/toys: the color of its X, and of its shaded x
    "bone": ("shine", "beard"),
    "ball": ("cape", "L"),
    "frisbee": ("pink", "tongue"),
    "duck": ("y", "Y"),
    "rope": ("b", "B"),
    "stick": ("B", "B"),
}


def toys(ix):
    out = {}
    for name, (main, shade) in TOYS.items():
        rows = lettered(pixelart.load(f"toys/{name}"), ix, main, shade)
        full = outline(rows, ix["out"])
        out["toy-" + name] = full
        # Not fetched yet, in its place at the top: its shape alone
        out["ghost-" + name] = [[ix["ghost"] if v else 0 for v in r] for r in full]
    return out


# ---- the small things --------------------------------------------------------------

def bubble(ix, r=13):
    """A bubble in the cape's color, which the game turns into each player's:
    a ring, a lighter one inside it at the top left, and its shine"""
    n = 2 * r + 1
    g = Grid(n, n)
    for y in range(n):
        for x in range(n):
            d = math.hypot(x - r, y - r)
            if r - 1.0 <= d <= r + 0.2:
                g.px(x, y, ix["cape"])
            elif r - 2.2 <= d < r - 1.0 and (x - r) + (y - r) < -r * 0.55:
                g.px(x, y, ix["shine"])
    for x, y in ((r - 6, r - 7), (r - 7, r - 6), (r - 5, r - 8), (r + 7, r + 6)):
        g.px(x, y, ix["shine"])
    return g.rows()


def pop(ix, step, r=13):
    """The bubble as it bursts: its ring in pieces, going out"""
    rr = r + 2 + step * 3
    n = 2 * rr + 1
    g = Grid(n, n)
    for k in range(12):
        a = k * math.pi / 6 + 0.26
        for t in range(3 - step):
            x = round(rr + (rr - 1 - t) * math.cos(a))
            y = round(rr + (rr - 1 - t) * math.sin(a))
            g.px(x, y, ix["cape"] if (k + t) & 1 else ix["shine"])
    return g.rows()


def cloud(ix, w, h, bumps):
    g = Grid(w, h)
    for cx, cy, r in bumps:
        for y in range(h):
            for x in range(w):
                if (x - cx) ** 2 + ((y - cy) * 1.25) ** 2 <= r * r:
                    g.px(x, y, ix["cloud"])
    for x in range(w):               # a flat foot, shaded
        col = [y for y in range(h) if g.c[y][x]]
        if col:
            g.px(x, col[-1], ix["cloud2"])
            if len(col) > 3 and (x & 1):
                g.px(x, col[-2], ix["cloud2"])
    return g.rows()


def rainbow(ix):
    """Half a ring of six bands over the valley, the day's last toy's"""
    r0, band = 92, 3
    w, h = 2 * (r0 + 6 * band) + 1, r0 + 6 * band + 1
    cx, cy = w // 2, h - 1
    g = Grid(w, h)
    for y in range(h):
        for x in range(w):
            d = math.hypot(x - cx, y - cy)
            k = int((r0 + 6 * band - d) // band)
            if 0 <= k < 6 and d >= r0:
                # thinner toward its feet, as it goes behind the hills
                if dither(x, y, min(1.0, 0.35 + (cy - y) / 60)):
                    g.px(x, y, ix[f"bow{k + 1}"])
    return g.rows()


SMALL = {
    # Over each dog's head, in the dogs' heaven
    "halo": ("""
.hhhhhhh.
h.......H
.HHHHHHH.
""", {"h": "halo", "H": "halo2"}, False),
    "heart": ("""
.hh.hh.
hWhhhhh
hhhhhhH
.hhhhH.
..hhH..
...H...
""", {"h": "heart", "H": "heart2", "W": "shine"}, True),
    "spark0": ("""
..W..
..W..
WWWWW
..W..
..W..
""", {"W": "shine"}, False),
    "spark1": ("""
W...W
.W.W.
..W..
.W.W.
W...W
""", {"W": "shine"}, False),
    "spark2": ("""
.W.
WWW
.W.
""", {"W": "shine"}, False),
    # A bark: two marks of sound from his mouth, near and far
    "woof0": ("""
W.
.W
.W
.W
W.
""", {"W": "shine"}, True),
    "woof1": ("""
W..
.W.
..W
..W
..W
..W
.W.
W..
""", {"W": "shine"}, True),
    # Which one is the visitor's: a mark over his head, in his cape's color
    "you": ("""
ccccccc
.ccccc.
..ccc..
...c...
""", {"c": "cape"}, True),
    "fly0": ("""
p.p
ppp
.k.
""", {"p": "petal2", "k": "out"}, False),
    "fly1": ("""
.p.
.k.
""", {"p": "petal2", "k": "out"}, False),
    "glow0": ("""
l
""", {"l": "cape"}, False),
    "glow1": ("""
.l.
lWl
.l.
""", {"l": "cape", "W": "shine"}, False),
    "smoke0": ("""
.cc.
cccc
.cc.
""", {"c": "cloud"}, False),
    "smoke1": ("""
cc
cc
""", {"c": "cloud2"}, False),
}


def sign(ix, mark):
    """One of the picture's own signs, with no word in it: a dark plate with
    rounded corners and, in it, start's triangle or a pause's two bars"""
    w, h = 31, 21
    g = Grid(w, h, ix["panel"])
    for x, y in ((0, 0), (1, 0), (0, 1)):
        for fx in (x, w - 1 - x):
            for fy in (y, h - 1 - y):
                g.px(fx, fy, 0)
    if mark == "play":
        for i in range(6):                     # 11 rows, its point to the right
            for y in (5 + i, 15 - i):
                g.rect(12, y, 12 + i * 2, y, ix["cape"])
    else:
        g.rect(11, 6, 14, 14, ix["beard"])
        g.rect(17, 6, 20, 14, ix["beard"])
    return g.rows()


def small(ix):
    out = {"play": sign(ix, "play"), "pause": sign(ix, "pause")}
    for name, (text, key, edged) in SMALL.items():
        rows = art(text, ix, key)
        out[name] = outline(rows, ix["out"]) if edged else rows
    out["bubble"] = bubble(ix)
    for step in range(3):
        out[f"pop{step}"] = pop(ix, step)
    out["cloud0"] = cloud(ix, 40, 14, ((9, 9, 6), (18, 6, 8), (28, 8, 7), (34, 10, 4)))
    out["cloud1"] = cloud(ix, 28, 10, ((6, 7, 4), (13, 5, 6), (21, 7, 5)))
    out["cloud2"] = cloud(ix, 20, 8, ((5, 5, 3), (11, 4, 5), (16, 6, 3)))
    out["rainbow"] = rainbow(ix)
    return out


# ---- the valley --------------------------------------------------------------------

def ridge(points, x):
    """A line through `points` at column x, in steps of two rows, as drawn by hand"""
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        if x0 <= x <= x1:
            y = y0 + (y1 - y0) * (x - x0) / (x1 - x0)
            return int(y // 2) * 2, y1 < y0
    return H, False


def valley(ix):
    g = Grid(W, H, ix["sky1"])
    # The sky: five bands, each going into the next through a dither
    bands = ((0, "sky1"), (26, "sky2"), (54, "sky3"), (84, "sky4"), (112, "sky5"))
    for y in range(MEADOW):
        k = max(i for i, (top, _) in enumerate(bands) if y >= top)
        nxt = bands[k + 1] if k + 1 < len(bands) else None
        for x in range(W):
            v = ix[bands[k][1]]
            if nxt and nxt[0] - y <= 8 and dither(x, y, 1 - (nxt[0] - y) / 9):
                v = ix[nxt[1]]
            g.px(x, y, v)
    # The sun, or the night's moon: a disc in its glow
    sx, sy = 232, 40
    for y in range(sy - 20, sy + 21):
        for x in range(sx - 20, sx + 21):
            d = math.hypot(x - sx, y - sy)
            if d <= 10.4:
                g.px(x, y, ix["sun"])
            elif d <= 19 and dither(x, y, (19 - d) / 14):
                g.px(x, y, ix["glow"])
    # The far mountains, lit from the left, snow on their heads
    far = ((-6, 120), (20, 88), (38, 104), (66, 70), (90, 100), (116, 86), (138, 108), (168, 74),
           (200, 106), (230, 84), (258, 104), (294, 88))
    def lit_at(points, x, y):
        """Lit from the left: a peak's shade begins at the peak and leans right
        as it goes down, so each mountain has a face and a side"""
        peak = None
        for (x0, y0), (x1, y1), (x2, y2) in zip(points, points[1:], points[2:]):
            if y1 < y0 and y1 < y2 and x1 <= x:
                peak = (x1, y1)
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            if x0 <= x <= x1 and y1 < y0:
                return True                         # going up: the face
        return peak is not None and x - peak[0] < (y - peak[1]) * 0.3
    for x in range(W):
        top, _ = ridge(far, x)
        for y in range(top, MEADOW):
            lit = lit_at(far, x, y)
            v = ix["far"] if lit else ix["far2"]
            depth = y - top
            line = 10 - (top - 70) * 0.35 + (2 if (x // 3) % 2 else 0)
            if top < 96 and depth < line:
                v = ix["snow"] if lit else ix["snow2"]
            g.px(x, y, v)
    # The sea of clouds they stand out of: this meadow is over the clouds.
    # Rounded heads along its top, lit from the left, shaded toward its foot
    puffs = ((-8, 128, 20), (22, 120, 17), (50, 131, 15), (78, 122, 21), (112, 132, 16), (140, 124, 18), (172, 133, 15),
             (198, 121, 20), (232, 130, 17), (262, 123, 19), (296, 132, 16))
    for x in range(W):
        top = min((cy - math.sqrt(max(0, r * r - (x - cx) ** 2)) * 0.62 if abs(x - cx) <= r else MEADOW) for cx, cy, r in puffs)
        top = int(top)
        for y in range(top, MEADOW):
            d = y - top
            lit = any(abs(x - cx) <= r and x < cx - r * 0.15 for cx, cy, r in puffs)
            if d < 3 + (2 if lit else 0):
                v = ix["bank"]
            elif d < 14:
                v = ix["bank2"] if dither(x, y, 0.25 + d / 16) else ix["bank"]
            else:
                v = ix["bank3"] if dither(x, y, (d - 14) / 18) else ix["bank2"]
            g.px(x, y, v)
    # Two hills, the far one lighter
    for x in range(W):
        top = round(150 + 6 * math.sin(x / 31 + 0.6) + 3 * math.sin(x / 13 + 2))
        for y in range(top, MEADOW):
            g.px(x, y, ix["hill"] if y - top < 2 or dither(x, y, 0.2) else ix["hill2"])
    hill = lambda x: round(150 + 6 * math.sin(x / 31 + 0.6) + 3 * math.sin(x / 13 + 2))
    # Pines on the hills: three tiers and a trunk
    for px0, size in ((14, 2), (24, 3), (33, 2), (58, 2), (96, 3), (106, 2), (118, 3), (150, 2), (176, 3), (186, 2), (262, 3), (273, 2), (281, 3)):
        base = hill(px0) + 3
        g.rect(px0, base - 2, px0, base, ix["trunk"])
        for tier in range(3):
            half = size + 1 - tier if tier else size + 2
            top = base - 3 - tier * (size + 1)
            for row in range(size + 2):
                wide = max(0, half - (size + 1 - row) * half // (size + 1))
                for dx in range(-wide, wide + 1):
                    g.px(px0 + dx, top - (size + 1) + row, ix["pine"] if dx <= 0 else ix["pine2"])
    # The cabin, with a window that is lit at night
    cx, cy = CABIN[0], hill(CABIN[0] + 10) + 4
    CABIN[1] = cy
    g.rect(cx, cy - 11, cx + 21, cy, ix["wood"])
    for y in range(cy - 11, cy + 1, 3):
        g.rect(cx, y, cx + 21, y, ix["wood2"])
    for i in range(8):                                   # the roof
        g.rect(cx - 3 + i, cy - 12 - i, cx + 24 - i, cy - 12 - i, ix["roof"] if i else ix["roof2"])
    g.rect(cx + 15, cy - 22, cx + 17, cy - 15, ix["roof2"])   # the chimney
    g.rect(cx + 3, cy - 7, cx + 7, cy, ix["roof2"])           # the door
    g.rect(cx + 12, cy - 8, cx + 17, cy - 4, ix["window"])
    g.rect(cx + 14, cy - 8, cx + 14, cy - 4, ix["wood2"])
    g.rect(cx + 12, cy - 6, cx + 17, cy - 6, ix["wood2"])
    # The meadow: a bright edge, then darker toward the foot
    for y in range(MEADOW, H):
        for x in range(W):
            d = y - MEADOW
            if d < 1 or (d < 3 and (x * 7 + d) % 5 == 0):
                v = ix["grasstop"]
            elif d < 16:
                v = ix["grass2"] if dither(x, y, d / 22) else ix["grass"]
            elif d < 34:
                v = ix["grass3"] if dither(x, y, (d - 16) / 26) else ix["grass2"]
            else:
                v = ix["grass3"]
            g.px(x, y, v)
    # Blades over its edge, tufts and flowers in it: places from a fixed count
    seed = 12345
    def rnd(n):
        nonlocal seed
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        return (seed >> 8) % n
    for x in range(1, W, 3):
        if rnd(3):
            g.px(x + rnd(2), MEADOW - 1, ix["grasstop"])
    for _ in range(46):
        x, y = rnd(W - 4) + 2, MEADOW + 4 + rnd(H - MEADOW - 8)
        g.px(x, y, ix["grasstop"])
        g.px(x + 1, y - 1, ix["grasstop"])
        g.px(x + 2, y, ix["grass"])
    for i in range(30):
        x, y = rnd(W - 6) + 3, MEADOW + 5 + rnd(H - MEADOW - 9)
        petal = ix[("petal", "petal2", "petal3")[i % 3]]
        g.px(x, y - 1, petal)
        g.px(x - 1, y, petal)
        g.px(x + 1, y, petal)
        g.px(x, y + 1, petal)
        g.px(x, y, ix["petal3"] if i % 3 != 2 else ix["petal"])
    return g.rows()


# ---- the file ------------------------------------------------------------------------

def runs(rows):
    """A sprite's cells as (count, index) bytes, row after row, in base64"""
    flat = [v for r in rows for v in r]
    out, i = bytearray(), 0
    while i < len(flat):
        j = i
        while j < len(flat) and flat[j] == flat[i] and j - i < 255:
            j += 1
        out += bytes((j - i, flat[i]))
        i = j
    return base64.b64encode(bytes(out)).decode()


def build():
    zy_rgb, sprites = zyper()
    table = colors(zy_rgb)
    ix = {name: i for i, (name, _, _) in enumerate(table)}
    sprites.update(shurastey(ix))
    sprites.update(toys(ix))
    sprites.update(small(ix))
    sprites["valley"] = valley(ix)
    return table, ix, sprites


def page(table, ix, sprites):
    lines = [
        "/* Fetch, the Player 2 demo's game: its pixel art, as palette indices.",
        " * GENERATED by design/tools/genfetch.py: edit that, never this.",
        " * colors: a day's and a night's, rrggbb an index. ix: the indices the game",
        " * names. s: a sprite's width, height and cells, (count, index) bytes in",
        " * base64, row after row; index 0 is no cell. */",
        "window.P2FETCH = {",
        f"\tw: {W}, h: {H}, meadow: {MEADOW}, ground: {GROUND}, chimney: [{CABIN[0] + 16}, {CABIN[1] - 23}],",
        "\tday: '" + "".join("%06x" % d for _, d, _ in table) + "',",
        "\tnight: '" + "".join("%06x" % n for _, _, n in table) + "',",
        "\tix: " + json.dumps({n: i for n, i in ix.items() if i}, separators=(",", ":")) + ",",
        "\ttoys: " + json.dumps(list(TOYS), separators=(",", ":")) + ",",
        "\ts: {",
    ]
    for name in sorted(sprites):
        rows = sprites[name]
        lines.append(f"\t\t'{name}': [{len(rows[0])}, {len(rows)}, '{runs(rows)}'],")
    lines += ["\t},", "};", ""]
    return "\n".join(lines)


def sheet(table, sprites, path):
    from PIL import Image
    def picture(rows, pal, back):
        im = Image.new("RGB", (len(rows[0]), len(rows)), back)
        im.putdata([pal[v] if v else back for r in rows for v in r])
        return im
    day = [(d >> 16, d >> 8 & 255, d & 255) for _, d, _ in table]
    night = [(n >> 16, n >> 8 & 255, n & 255) for _, _, n in table]
    names = [n for n in sprites if n != "valley"]
    cols, cell_w, cell_h = 12, 62, 46
    rows_n = (len(names) + cols - 1) // cols
    im = Image.new("RGB", (max(W * 2 + 4, cols * cell_w), H + 4 + rows_n * cell_h), (40, 44, 48))
    im.paste(picture(sprites["valley"], day, (0, 0, 0)), (0, 0))
    im.paste(picture(sprites["valley"], night, (0, 0, 0)), (W + 4, 0))
    for i, name in enumerate(names):
        rows = sprites[name]
        if len(rows[0]) > cell_w or len(rows) > cell_h:
            continue
        back = (102, 177, 236) if (i // cols + i) % 2 else (36, 48, 98)
        tile = Image.new("RGB", (cell_w, cell_h), back)
        tile.paste(picture(rows, day, back), ((cell_w - len(rows[0])) // 2, (cell_h - len(rows)) // 2))
        im.paste(tile, (i % cols * cell_w, H + 4 + i // cols * cell_h))
    im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(path)


def main():
    table, ix, sprites = build()
    if len(table) > 256:
        raise SystemExit("genfetch: more than 256 colors")
    text = page(table, ix, sprites)
    if "--sheet" in sys.argv:
        sheet(table, sprites, sys.argv[sys.argv.index("--sheet") + 1])
        return
    if "--check" in sys.argv:
        if not OUT.is_file() or OUT.read_text() != text:
            raise SystemExit("genfetch: site/player-two-art.js is stale: run design/tools/genfetch.py")
        print(f"fetch art: {len(sprites)} sprites, {len(table) - 1} colors, current")
        return
    OUT.write_text(text)
    print(f"genfetch: {OUT.relative_to(ROOT)}, {len(sprites)} sprites, {len(text) // 1024} KB")


if __name__ == "__main__":
    main()
