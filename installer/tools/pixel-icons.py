#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The installer's own pixel icons, for Add Files' list: one for each kind
of file it copies that the site's icons (design/tools/site-pixel-icons.py)
have none for. Drawn as that tool draws its icons, with its own helpers: 20 x
20 cells, flat colours lit from the top left and shaded on the bottom right,
an outline in a dark shade of the icon's own colour, written at 4 pixels a
cell, so the page shows them at 20 px, one pixel a cell. None in the lime,
which marks the launcher's choice.

    python3 tools/pixel-icons.py           writes icons/<name>.png
    python3 tools/pixel-icons.py --check   fails when a written icon's pixels
                                           differ from its drawing here

tools/design-files.py copies them into ui/px/ before each build. Needs Pillow.
Run it again after an icon changes, and commit what it writes.
"""
import argparse
import importlib.util
import sys
from math import hypot
from pathlib import Path

from PIL import Image

INSTALLER = Path(__file__).resolve().parents[1]
REPO = INSTALLER.parent
OUT = INSTALLER / 'icons'

# The site's tool, for its grid, outline, palettes and drawing
_spec = importlib.util.spec_from_file_location('site_pixel_icons', REPO / 'design' / 'tools' / 'site-pixel-icons.py')
site = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(site)
G, N, CREAM, DARK = site.G, site.N, site.CREAM, site.DARK
GOLD = {'P': '#fff1a8', 'Q': '#f2c43c', 'R': '#c9891c'}


def paint(g, cells, light, fill, dark):
    """Light a set of cells into g as the site's icons are lit: light on the
    top and left edges, shade on the bottom and right, its own colour inside"""
    for x, y in cells:
        if (x + 1, y) not in cells or (x, y + 1) not in cells:
            g.px(x, y, dark)
        elif (x - 1, y) not in cells or (x, y - 1) not in cells:
            g.px(x, y, light)
        else:
            g.px(x, y, fill)


def rect(x0, y0, x1, y1):
    return {(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}


def oval(cx, cy, rx, ry=None):
    ry = ry or rx
    return {(x, y) for y in range(N) for x in range(N) if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.05}


def note(x0, y0):
    """An eighth note: its head at the bottom left, its flag on the right"""
    return (oval(x0 + 1.5, y0 + 6, 1.9, 1.4) | rect(x0 + 3, y0, x0 + 3, y0 + 6)
            | {(x0 + 4, y0), (x0 + 4, y0 + 1), (x0 + 5, y0 + 1), (x0 + 5, y0 + 2), (x0 + 5, y0 + 3)})


def songs():
    """Two beamed notes, coral"""
    cells = oval(5, 15.5, 2.4, 1.8) | oval(13, 13.5, 2.4, 1.8) | rect(6, 5, 7, 15) | rect(14, 3, 15, 13)
    for x in range(6, 16):
        top = round(5 - (x - 6) * 2 / 9)
        cells |= {(x, top), (x, top + 1), (x, top + 2)}
    g = G()
    paint(g, cells, 'A', 'B', 'C')
    return g.outline(), {'A': '#ffc9a3', 'B': '#ff8a4c', 'C': '#cf5c26', '#': '#4f1f0b'}


def menu_music():
    """A wooden music box, its lid open, its crank out, a gold note rising"""
    g = G()
    paint(g, rect(2, 11, 17, 17), 'A', 'B', 'C')
    g.rect(4, 13, 15, 13, 'C')
    paint(g, rect(3, 8, 16, 10), 'E', 'D', 'F')
    paint(g, rect(18, 13, 19, 14), 'E', 'D', 'F')
    paint(g, note(8, 0), 'P', 'Q', 'R')
    return g.outline(), {'A': '#e3ae70', 'B': '#b97a3d', 'C': '#844f22', **CREAM, **GOLD, '#': '#3a210c'}


def audiobook():
    """A red book, its pages on the edge, a gold note on its cover"""
    g = G()
    paint(g, rect(15, 3, 16, 17), 'D', 'D', 'E')
    for y in range(5, 17, 2):
        g.px(16, y, 'F')
    paint(g, rect(3, 2, 15, 18), 'A', 'B', 'C')
    g.rect(4, 2, 4, 18, 'C')
    paint(g, note(7, 5), 'P', 'Q', 'R')
    return g.outline(), {'A': '#ff98ab', 'B': '#c93a58', 'C': '#8e2239', **CREAM, **GOLD, '#': '#3f0d1b'}


def video():
    """A film clapperboard, its striped arm raised on a red hinge"""
    g = G()
    paint(g, rect(2, 9, 17, 18), 'H', 'I', 'J')
    g.rect(4, 12, 15, 12, 'E'); g.rect(4, 15, 10, 15, 'E'); g.rect(12, 15, 15, 15, 'E')
    for x in range(2, 18):
        top = 6 - round((x - 2) * 4 / 15)
        for y in range(top, top + 3):
            g.px(x, y, 'D' if ((x + (8 - y)) // 3) % 2 == 0 else 'J')
    g.rect(2, 6, 3, 8, 'K')
    return g.outline(), {**DARK, **CREAM, 'K': '#ff6b5a', '#': '#111312'}


def album():
    """A record sliding out of its sleeve, the sleeve's picture sky blue"""
    g = G()
    paint(g, oval(12.5, 10, 7.2), 'H', 'I', 'J')
    for c in oval(12.5, 10, 4.6) - oval(12.5, 10, 3.6):
        g.px(*c, 'H')
    for c in oval(12.5, 10, 2.1):
        g.px(*c, 'M')
    g.px(12, 10, 'J'); g.px(13, 10, 'J')
    paint(g, rect(1, 3, 11, 17), 'K', 'K', 'L')
    g.rect(3, 12, 9, 15, 'L'); g.rect(4, 11, 7, 11, 'L'); g.rect(7, 5, 8, 6, 'P')
    return g.outline(), {**DARK, 'K': '#8cc4ff', 'L': '#4f8fd9', 'M': '#ff8a4c', **GOLD, '#': '#12233d'}


def chip():
    """A chip, its pins on four sides, a gold die, pin one's dot"""
    g = G()
    for i in range(5, 15, 2):
        for c in (rect(i, 2, i, 4), rect(i, 15, i, 17), rect(2, i, 4, i), rect(15, i, 17, i)):
            paint(g, c, 'D', 'E', 'F')
    paint(g, rect(4, 4, 15, 15), 'H', 'I', 'J')
    paint(g, rect(7, 7, 12, 12), 'P', 'Q', 'R')
    g.px(5, 5, 'D')
    return g.outline()


CHIP = {**DARK, **CREAM, **GOLD, '#': '#111312'}


def bios():
    return chip(), CHIP


def bios_missing():
    """The chip, and the warning's red triangle on its corner"""
    tri = {(10 + x, 11 + y) for y, r in enumerate(["....X....", "...XXX...", "...XXX...", "..XXXXX..", "..XXXXX..",
                                                    ".XXXXXXX.", ".XXXXXXX.", "XXXXXXXXX"]) for x, v in enumerate(r) if v == 'X'}
    g = chip()
    for x, y in {(x + dx, y + dy) for x, y in tri for dx in (-1, 0, 1) for dy in (-1, 0, 1)} - tri:
        g.px(x, y, '#')
    paint(g, tri, 'K', 'L', 'M')
    g.rect(14, 13, 14, 15, 'J'); g.px(14, 17, 'J')
    return g, {**CHIP, 'K': '#ffb4a8', 'L': '#ff6b5a', 'M': '#c9402f'}


def cant_copy():
    """A page, its corner folded, a red cross over it"""
    g = G()
    paint(g, rect(3, 1, 16, 18) - {(x, y) for x in range(12, 17) for y in range(1, 6) if x - 12 > y - 1}, 'D', 'D', 'E')
    for j in range(5):
        for i in range(j + 1):
            g.px(12 + i, 1 + j, 'F')
    for i in range(8):
        for d in (0, 1):
            g.px(5 + i + d, 7 + i, 'L'); g.px(13 - i + d, 7 + i, 'L')
    for i in range(8):
        g.px(6 + i, 8 + i, 'M'); g.px(13 - i, 8 + i, 'M')
    return g.outline(), {**CREAM, 'L': '#ff6b5a', 'M': '#c9402f', '#': '#5c5b55'}


# The migration's rows: what it brings from the other system
STEEL = {'S': '#eef2f7', 'T': '#b4bfcd', 'U': '#75839a', '#': '#232c3a'}


def saves():
    """A 3.5" floppy, blue: its metal shutter at the top, its label at the bottom, the corner cut"""
    g = G()
    paint(g, rect(2, 2, 17, 17) - {(17, 2), (16, 2), (17, 3)}, 'K', 'L', 'M')
    paint(g, rect(5, 2, 13, 7), 'D', 'E', 'F')
    g.rect(10, 3, 11, 6, 'J')
    paint(g, rect(4, 10, 15, 17), 'D', 'D', 'E')
    g.rect(6, 12, 13, 12, 'L'); g.rect(6, 14, 13, 14, 'E'); g.rect(6, 16, 10, 16, 'E')
    return g.outline(), {**DARK, **CREAM, 'K': '#a9cdff', 'L': '#5b93e6', 'M': '#3563ac', '#': '#12233d'}


def compress():
    """A folder closed with a zipper, manila"""
    g = G()
    paint(g, rect(2, 4, 8, 7) | rect(2, 6, 17, 16), 'A', 'B', 'C')
    for y in range(6, 13): g.px(12 + y % 2, y, 'S' if y % 2 else 'U')
    paint(g, rect(11, 12, 14, 15), 'S', 'T', 'U'); g.rect(12, 14, 13, 14, '#')
    return g.outline(), {**STEEL, 'A': '#ffe9b0', 'B': '#eebd5c', 'C': '#b98328', '#': '#45300c'}


def coll():
    """Three cartridges' cards fanned one behind the other: red, gold, blue"""
    g = G()
    for x, y, c in ((8, 2, 'ABC'), (5, 5, 'PQR'), (2, 8, 'KLM')):
        paint(g, rect(x, y, x + 9, y + 9), *c)
        g.rect(x, y + 10, x + 9, y + 10, '#'); g.rect(x + 10, y, x + 10, y + 10, '#')
    g.rect(4, 10, 9, 12, 'D'); g.rect(4, 14, 9, 14, 'K')
    return g.outline(), {**CREAM, **GOLD, 'A': '#ffb3a8', 'B': '#e8604f', 'C': '#a83527', 'K': '#a9cdff', 'L': '#5b93e6', 'M': '#3563ac', '#': '#1b2233'}


def states():
    """A bookmark, violet, a star on it"""
    g = G()
    paint(g, {(x, y) for x, y in rect(4, 2, 15, 17) if y <= 17 - max(0, 4 - abs(x - 9.5) * .9)}, 'A', 'B', 'C')
    for x, y in ((9, 4), (10, 4), (9, 5), (10, 5), (6, 6), (7, 6), (8, 6), (9, 6), (10, 6), (11, 6), (12, 6), (13, 6), (7, 7), (8, 7), (9, 7), (10, 7), (11, 7), (12, 7), (8, 8), (9, 8), (10, 8), (11, 8), (7, 9), (8, 9), (9, 9), (10, 9), (11, 9), (12, 9), (7, 10), (8, 10), (11, 10), (12, 10)): g.px(x, y, 'Q')
    return g.outline(), {**GOLD, 'A': '#dcc6ff', 'B': '#9a75e0', 'C': '#6242a5', '#': '#271745'}


def library():
    """Three books on a shelf"""
    g = G()
    paint(g, rect(3, 4, 6, 15), 'A', 'B', 'C'); paint(g, rect(8, 2, 11, 15), 'K', 'L', 'M'); paint(g, rect(13, 5, 16, 15), 'P', 'Q', 'R')
    g.rect(4, 6, 5, 6, 'A'); g.rect(9, 4, 10, 5, 'K'); g.rect(14, 7, 15, 7, 'P')
    paint(g, rect(1, 17, 18, 18), 'G', 'H', 'I')
    return g.outline(), {**GOLD, 'A': '#ffb3a8', 'B': '#e8604f', 'C': '#a83527', 'K': '#a9cdff', 'L': '#5b93e6', 'M': '#3563ac', 'G': '#d9a878', 'H': '#a9713f', 'I': '#74481f', '#': '#2a1a10'}


def settings():
    """A gear, steel"""
    g = G()
    body = {(x, y) for y in range(20) for x in range(20) if 2.6 < hypot(x - 9.5, y - 9.5) <= 6.2}
    body |= rect(8, 1, 11, 4) | rect(8, 15, 11, 18) | rect(1, 8, 4, 11) | rect(15, 8, 18, 11) | rect(3, 3, 5, 5) | rect(14, 3, 16, 5) | rect(3, 14, 5, 16) | rect(14, 14, 16, 16)
    paint(g, body, 'S', 'T', 'U')
    return g.outline(), STEEL


def wifi():
    """Two waves over a dot, sky blue"""
    g = G()
    d = lambda x, y: hypot(x - 9.5, y - 16)
    up = {(x, y) for y in range(17) for x in range(20) if 16 - y >= abs(x - 9.5) * .85}
    for a, b in ((11, 13.6), (6, 8.6)): paint(g, {c for c in up if a < d(*c) <= b}, 'K', 'L', 'M')
    paint(g, rect(8, 14, 11, 17), 'K', 'L', 'M')
    return g.outline(), {'K': '#b9ecff', 'L': '#4fb9ea', 'M': '#2278a8', '#': '#0d2c40'}


def accounts():
    """A person's head and shoulders, teal"""
    g = G()
    paint(g, {(x, y) for x, y in oval(9.5, 18, 8, 6.6) if y <= 17}, 'K', 'L', 'M')
    paint(g, oval(9.5, 6.5, 4, 4.2), 'A', 'B', 'C')
    return g.outline(), {'K': '#a5efe0', 'L': '#36b39b', 'M': '#1c7564', 'A': '#ffe3c8', 'B': '#f0bd92', 'C': '#c08656', '#': '#142e2c'}


def fav():
    """A heart, red"""
    g = G()
    paint(g, oval(6, 7, 4, 4) | oval(13, 7, 4, 4) | {(x, y) for y in range(7, 18) for x in range(2, 18) if abs(x - 9.5) <= 17.5 - y and abs(x - 9.5) <= 7.6}, 'A', 'B', 'C')
    g.rect(5, 5, 6, 5, 'W'); g.px(4, 6, 'W')
    return g.outline(), {'A': '#ff9d9d', 'B': '#ea4553', 'C': '#a62335', 'W': '#ffffff', '#': '#420d16'}


ICONS = {'songs': songs, 'menu-music': menu_music, 'audiobook': audiobook, 'video': video, 'album': album,
         'bios': bios, 'bios-missing': bios_missing, 'cant-copy': cant_copy,
         'saves': saves, 'compress': compress, 'coll': coll, 'states': states, 'library': library,
         'settings': settings, 'wifi': wifi, 'accounts': accounts, 'fav': fav}


def image(name):
    grid, pal = ICONS[name]()
    return site.draw(site.rows_of(grid), pal, 4)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    if a.check:
        bad = []
        for name in ICONS:
            p = OUT / f'{name}.png'
            if not p.is_file():
                bad.append(f'{p.relative_to(REPO)} is missing')
            elif Image.open(p).convert('RGBA').tobytes() != image(name).tobytes():
                bad.append(f'{p.relative_to(REPO)} differs from its drawing')
        for line in bad:
            print(f'pixel-icons: {line}: run tools/pixel-icons.py', file=sys.stderr)
        if bad:
            sys.exit(1)
        print(f'pixel-icons: the {len(ICONS)} icons are as drawn')
        return
    OUT.mkdir(exist_ok=True)
    for p in OUT.glob('*.png'):
        if p.stem not in ICONS:
            p.unlink()
    for name in ICONS:
        image(name).save(OUT / f'{name}.png')
    print(f'pixel-icons: {len(ICONS)} icons in {OUT.relative_to(REPO)}')


if __name__ == '__main__':
    main()
