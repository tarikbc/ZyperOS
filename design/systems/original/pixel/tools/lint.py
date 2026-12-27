#!/usr/bin/python3
"""lint.py KEY [KEY...]: find cells that look like mistakes, and mark them on a picture (work/lint/KEY.png, the still at 4x).
  tooth  (yellow)  a one-cell bump or dent on a straight edge, inside the picture or on its outline
  color  (magenta) a cell whose color is far from both main colors of the old drawing under it (a blend, or a shade the palette lost)
  alone  (cyan)    a cell with no neighbour of its own color
Prints the counts, and for each kind the boxes where the marks crowd. lint.grid(G, pal) gives the marks for any grid (a pose too)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import px, acts
from PIL import Image, ImageDraw
S = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); SRC = px.SRC
N4 = ((1, 0), (-1, 0), (0, 1), (0, -1))
def at(G, x, y): return G[y][x] if 0 <= x < 256 and 0 <= y < 256 else '.'
def teeth(G):
    out = []
    for y in range(256):
        for x in range(256):
            c = G[y][x]
            for dx, dy in N4:                       # the one neighbour that carries the cell
                n = at(G, x + dx, y + dy)
                if n != c: continue
                others = [at(G, x + ex, y + ey) for ex, ey in N4 if (ex, ey) != (dx, dy)]
                if others[0] == c or len(set(others)) != 1: continue
                px_, py_ = -dy, dx                  # the carrier's edge must run on, three cells at least
                if at(G, x + dx + px_, y + dy + py_) == c and at(G, x + dx - px_, y + dy - py_) == c and at(G, x + px_, y + py_) == others[0] and at(G, x - px_, y - py_) == others[0]:
                    if at(G, x + px_ * 2, y + py_ * 2) == others[0] and at(G, x - px_ * 2, y - py_ * 2) == others[0]: out.append((x, y))
    return out
def alone(G):
    return [(x, y) for y in range(256) for x in range(256) if G[y][x] != '.' and all(at(G, x + dx, y + dy) != G[y][x] for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy)]
def dist(a, b):
    dr, dg, db = a[0] - b[0], a[1] - b[1], a[2] - b[2]; return (dr * dr * 0.3 + dg * dg * 0.59 + db * db * 0.11) ** 0.5 * 1.0
def colors(G, pal, src, vb=None, T=30):
    im = Image.open(src).convert('RGBA'); W = im.size[0]; vb = vb or (0, 0, W, W); k = vb[2] / 256.0; p = im.load(); out = []
    for y in range(256):
        for x in range(256):
            c = G[y][x]; x0, y0 = int(vb[0] + x * k), int(vb[1] + y * k); x1, y1 = int(vb[0] + (x + 1) * k), int(vb[1] + (y + 1) * k)
            pts = [p[i, j] for j in range(max(0, y0), min(W, y1)) for i in range(max(0, x0), min(W, x1))]
            solid = [q[:3] for q in pts if q[3] >= 128]
            if c == '.':
                if len(solid) == len(pts) and pts: out.append((x, y))
                continue
            if not solid: out.append((x, y)); continue
            if min(dist(pal[c], q) for q in solid) > T: out.append((x, y))
    return out
def crowd(pts, cell=16, least=4):
    b = {}
    for x, y in pts: b.setdefault((x // cell, y // cell), []).append((x, y))
    return sorted(((len(v), (min(p[0] for p in v), min(p[1] for p in v), max(p[0] for p in v) + 1, max(p[1] for p in v) + 1)) for v in b.values() if len(v) >= least), reverse=True)
def grid(G, pal, src=None, vb=None): return dict(tooth=teeth(G), alone=alone(G), color=colors(G, pal, src, vb) if src else [])
def mark(G, pal, marks, sc=4):
    im = px.image(G, pal); bg = Image.new('RGBA', im.size, (60, 62, 66, 255)); bg.alpha_composite(im); big = bg.convert('RGB').resize((256 * sc, 256 * sc), Image.NEAREST); d = ImageDraw.Draw(big)
    for kind, col in (('color', (255, 0, 255)), ('alone', (0, 255, 255)), ('tooth', (255, 240, 0))):
        for x, y in marks[kind]: d.rectangle([x * sc, y * sc, x * sc + sc - 1, y * sc + sc - 1], outline=col)
    return big
if __name__ == '__main__':
    os.makedirs(os.path.join(px.WORK, 'lint'), exist_ok=True)
    for key in sys.argv[1:]:
        d = px.D(key); sc_, case, full = acts.load(d); pal = px.load_palette(d + '/palette.txt'); G = full[sc_['still']]
        src = SRC + '/%s.png' % key; m = grid(G, pal, src if os.path.exists(src) else None)
        mark(G, pal, m).save(os.path.join(px.WORK, 'lint', key + '.png'))
        print('%-10s tooth %4d  alone %4d  color %5d' % (key, len(m['tooth']), len(m['alone']), len(m['color'])), ' '.join('%s%d@%s' % (k[0], n, ','.join(map(str, b))) for k in ('tooth', 'color') for n, b in crowd(m[k])[:4]))
