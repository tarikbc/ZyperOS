#!/usr/bin/python3
"""Cells straight from a loose drawing, with no search for its grid lines.
sample.py OUT_DIR SRC.png [name=SRC2.png ...] [grid=256] [greys=N] [accents=N] [vb=x,y,w,h]
Each cell takes the middle color of the part of the drawing under it; then one
small palette (greys and accents cut apart, so a small mark keeps its color).
Use it when the drawing's own cells are not finer than the target cells: the
shapes stay where they are and only the soft seams and the half-transparent
rim go. Writes draft-case.txt and palette-auto.txt."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image

def cut(count, colors, n):
    def dist(a, b):
        dr, dg, db = a[0] - b[0], a[1] - b[1], a[2] - b[2]; l = 0.3 * dr + 0.59 * dg + 0.11 * db
        return (l * l + 2.0 * ((dr - l) ** 2 + (dg - l) ** 2 + (db - l) ** 2)) ** 0.5
    buckets = {}
    for c in colors: buckets.setdefault((c[0] >> 3, c[1] >> 3, c[2] >> 3), []).append(c)
    groups, alias = {}, {}
    for b, cs in buckets.items():
        n_ = sum(count[c] for c in cs); groups[b] = (tuple(round(sum(c[k] * count[c] for c in cs) / n_) for k in range(3)), n_)
        for c in cs: alias[c] = b
    while len(groups) > n:
        ks = list(groups)
        a_, b_ = min(((x, y) for i, x in enumerate(ks) for y in ks[i + 1:]),
                     key=lambda p: dist(groups[p[0]][0], groups[p[1]][0]) * min(groups[p[0]][1], groups[p[1]][1]) ** 0.35)
        if groups[a_][1] < groups[b_][1]: a_, b_ = b_, a_
        n_ = groups[a_][1] + groups[b_][1]
        groups[a_] = (tuple(round((groups[a_][0][k] * groups[a_][1] + groups[b_][0][k] * groups[b_][1]) / n_) for k in range(3)), n_)
        del groups[b_]
        for c in alias:
            if alias[c] == b_: alias[c] = a_
    return {c: groups[alias[c]][0] for c in colors}, groups

def cells_of(src, N, vb):
    im = Image.open(src).convert('RGBA'); sw, sh = im.size; vb = vb or [0, 0, sw, sh]
    s = min(N / vb[2], N / vb[3]); ox = (N - vb[2] * s) / 2 - vb[0] * s; oy = (N - vb[3] * s) / 2 - vb[1] * s
    px = im.load(); cells = {}
    for j in range(N):
        y0, y1 = (j - oy) / s, (j + 1 - oy) / s
        for i in range(N):
            x0, x1 = (i - ox) / s, (i + 1 - ox) / s
            # the middle half of the cell: the seam's blend stays out
            xa, xb = int(x0 + (x1 - x0) * 0.25), max(int(x0 + (x1 - x0) * 0.25) + 1, int(x0 + (x1 - x0) * 0.75))
            ya, yb = int(y0 + (y1 - y0) * 0.25), max(int(y0 + (y1 - y0) * 0.25) + 1, int(y0 + (y1 - y0) * 0.75))
            pts = [px[x, y] for y in range(max(0, ya), min(sh, yb)) for x in range(max(0, xa), min(sw, xb))]
            if not pts: continue
            pts.sort(key=lambda p: (p[3] >= 128, 0.3 * p[0] + 0.59 * p[1] + 0.11 * p[2])); solid = [p for p in pts if p[3] >= 128]
            if len(solid) * 2 > len(pts): cells[(i, j)] = solid[len(solid) // 2][:3]
    return cells

def sample(srcs, N=256, vb=None, ngrey=16, nacc=14):
    """srcs: one path, or {name: path} for layers that share one palette. -> grid or {name: grid}, letters"""
    one = isinstance(srcs, str); layers = {'case': srcs} if one else srcs
    all_ = {n: cells_of(p, N, vb) for n, p in layers.items()}
    count = {}
    for cells in all_.values():
        for c in cells.values(): count[c] = count.get(c, 0) + 1
    sat = lambda c: max(c) - min(c)
    greys = [c for c in count if sat(c) < 48]; accs = [c for c in count if sat(c) >= 48]
    gmap, gg = cut(count, greys, ngrey) if greys else ({}, {}); amap, ag = cut(count, accs, nacc) if accs else ({}, {})
    letters = {}
    for i, (c, n_) in enumerate(sorted({v[0]: v[1] for v in gg.values()}.items(), key=lambda kv: 0.3 * kv[0][0] + 0.59 * kv[0][1] + 0.11 * kv[0][2])): letters[c] = 'abcdefghijklmnopqrstuvwxyz'[i]
    for i, (c, n_) in enumerate(sorted({v[0]: v[1] for v in ag.values()}.items(), key=lambda kv: -kv[1])): letters[c] = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'[i]
    cmap = {**gmap, **amap}
    grids = {n: [[letters[cmap[cells[(i, j)]]] if (i, j) in cells else '.' for i in range(N)] for j in range(N)] for n, cells in all_.items()}
    return (grids['case'] if one else grids), letters

if __name__ == '__main__':
    out = sys.argv[1]; args = sys.argv[2:]
    opt = dict(a.split('=') for a in args if a.split('=')[0] in ('grid', 'greys', 'accents', 'vb'))
    layers = dict(a.split('=') for a in args if '=' in a and a.split('=')[0] not in opt)
    for a in args:
        if '=' not in a: layers = {'case': a, **layers}
    vb = list(map(float, opt['vb'].split(','))) if 'vb' in opt else None
    grids, letters = sample(layers, int(opt.get('grid', 256)), vb, int(opt.get('greys', 16)), int(opt.get('accents', 14)))
    os.makedirs(out, exist_ok=True)
    for n, grid in grids.items(): open(os.path.join(out, f'draft-{n}.txt'), 'w').write('\n'.join(''.join(r) for r in grid) + '\n')
    with open(os.path.join(out, 'palette-auto.txt'), 'w') as f:
        for c, L in sorted(letters.items(), key=lambda kv: kv[1].swapcase()): f.write(f'{L} #{c[0]:02x}{c[1]:02x}{c[2]:02x}\n')
    print(out, 'layers', list(grids), 'colors', len(letters))
