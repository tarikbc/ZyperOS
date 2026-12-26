#!/usr/bin/python3
"""Cells as text: one letter a cell, '.' empty. What every kit here uses."""
import sys
from PIL import Image, ImageDraw
import os
HOME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))      # the folder of the designs: design/systems/original/pixel
SRC = os.path.join(HOME, '..', 'source')                                # the drawings the cells were taken from
WORK = os.path.join(HOME, '.work')                                      # pictures to look at; not kept
def D(key): return os.path.join(HOME, key)
LETTERS = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
def load_palette(path):
    pal = {}
    for line in open(path):
        line = line.split('#!')[0]
        p = line.split()
        if len(p) >= 2 and len(p[0]) == 1 and p[1].startswith('#'):
            h = p[1][1:]; pal[p[0]] = (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), 255)
    return pal
def load(path):
    return [list(l.rstrip('\n')) for l in open(path) if l.strip() and not l.startswith('#')]
def save(path, grid, note=''):
    with open(path, 'w') as f:
        if note: f.write('# ' + note + '\n')
        for row in grid: f.write(''.join(row) + '\n')
def image(grid, pal, scale=1):
    h, w = len(grid), max(len(r) for r in grid)
    im = Image.new('RGBA', (w, h)); px = im.load()
    for y, row in enumerate(grid):
        for x, c in enumerate(row):
            if c != '.' and c != ' ': px[x, y] = pal[c]
    return im.resize((w * scale, h * scale), Image.NEAREST) if scale != 1 else im
def view(grid, pal, out, box=None, scale=10, bg=(40, 42, 48, 255), ticks=True):
    h, w = len(grid), max(len(r) for r in grid)
    x0, y0, x1, y1 = box or (0, 0, w, h)
    im = image(grid, pal).crop((x0, y0, x1, y1))
    M = 22 if ticks else 0
    big = Image.new('RGBA', ((x1 - x0) * scale + M, (y1 - y0) * scale + M), bg)
    big.alpha_composite(im.resize(((x1 - x0) * scale, (y1 - y0) * scale), Image.NEAREST), (M, M))
    if ticks:
        d = ImageDraw.Draw(big)
        for x in range(x0, x1):
            if x % 4 == 0:
                d.line([(M + (x - x0) * scale, M - (8 if x % 8 == 0 else 4)), (M + (x - x0) * scale, M)], fill=(255, 255, 0, 255))
                if x % 8 == 0: d.text((M + (x - x0) * scale + 1, 0), str(x), fill=(255, 255, 0, 255))
        for y in range(y0, y1):
            if y % 4 == 0:
                d.line([(M - (8 if y % 8 == 0 else 4), M + (y - y0) * scale), (M, M + (y - y0) * scale)], fill=(255, 255, 0, 255))
                if y % 8 == 0: d.text((0, M + (y - y0) * scale + 1), str(y), fill=(255, 255, 0, 255))
    big.save(out)
def png2txt(png, txt, palpath):
    im = Image.open(png).convert('RGBA'); w, h = im.size
    cols = {}
    for p in im.getdata():
        if p[3]: cols[p[:3]] = cols.get(p[:3], 0) + 1
    order = sorted(cols, key=lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2])
    letter = {c: LETTERS[i] for i, c in enumerate(order)}
    with open(palpath, 'w') as f:
        for c in order: f.write(f'{letter[c]} #{c[0]:02x}{c[1]:02x}{c[2]:02x}  #! {cols[c]} cells\n')
    px = im.load()
    save(txt, [[letter[px[x, y][:3]] if px[x, y][3] else '.' for x in range(w)] for y in range(h)])
if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'png2txt': png2txt(*sys.argv[2:5])
    elif cmd == 'view':
        g = load(sys.argv[2]); pal = load_palette(sys.argv[3])
        box = tuple(map(int, sys.argv[5:9])) if len(sys.argv) > 8 else None
        view(g, pal, sys.argv[4], box, int(sys.argv[9]) if len(sys.argv) > 9 else 10)
