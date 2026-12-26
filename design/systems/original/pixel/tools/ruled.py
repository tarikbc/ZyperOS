#!/usr/bin/python3
"""ruled.py OUT.png DIR [x0 y0 x1 y1] [scale]: the still's cells with a ruler of cell numbers on the top and the left."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import px
from PIL import Image, ImageDraw
def ruled(d, box=None, sc=None, grid=None):
    g = grid or px.load(os.path.join(d, 'case.txt')); pal = px.load_palette(os.path.join(d, 'palette.txt')); n = len(g)
    if not box:
        xs = [x for y in range(n) for x in range(n) if g[y][x] != '.']; ys = [y for y in range(n) for x in range(n) if g[y][x] != '.']
        box = (max(0, min(xs) - 2), max(0, min(ys) - 2), min(n, max(xs) + 3), min(n, max(ys) + 3))
    x0, y0, x1, y1 = box; sc = sc or max(2, min(12, 900 // (x1 - x0)))
    im = px.image(g, pal).crop(box); bg = Image.new('RGBA', im.size, (60, 62, 66, 255)); bg.alpha_composite(im)
    M = 22; s = Image.new('RGB', ((x1 - x0) * sc + M, (y1 - y0) * sc + M), (20, 20, 22)); s.paste(bg.convert('RGB').resize(((x1 - x0) * sc, (y1 - y0) * sc), Image.NEAREST), (M, M))
    dr = ImageDraw.Draw(s); step = 10 if sc < 6 else 5 if sc < 12 else 2
    for x in range(x0, x1):
        if x % step == 0: dr.line([(M + (x - x0) * sc, M - 5), (M + (x - x0) * sc, M - 1)], fill=(255, 220, 90)); dr.text((M + (x - x0) * sc + 2, 0), str(x), fill=(255, 220, 90))
    for y in range(y0, y1):
        if y % step == 0: dr.line([(M - 5, M + (y - y0) * sc), (M - 1, M + (y - y0) * sc)], fill=(255, 220, 90)); dr.text((0, M + (y - y0) * sc + 1), str(y), fill=(255, 220, 90))
    return s
if __name__ == '__main__':
    a = sys.argv; box = tuple(int(v) for v in a[3:7]) if len(a) >= 7 else None; sc = int(a[7]) if len(a) > 7 else None
    s = ruled(a[2], box, sc); s.save(a[1]); print(s.size)
