#!/usr/bin/python3
"""Clean cells from a loose drawing: sample.py's job, with three changes that take the specks and the pale fringes away.
1. A cell takes the color that most of the drawing under it has (the densest group of its pixels), not the middle one:
   a seam's blend and the thin halo beside a dark line lose against the flat color.
2. The palette is cut from the cells that are flat in the drawing; a mixed cell takes the nearest of those colors.
3. A cell that stands alone and is close in color to what is around it takes that color (a speck); a strong one stays (a rivet, print).
clean.cells(src, N, vb) -> {(i, j): rgb}, flat; clean.sample(srcs, N, vb, ngrey, nacc) -> grids, letters (same shape as sample.sample)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
import sample as S0
def d2(a, b):
    dr, dg, db = a[0] - b[0], a[1] - b[1], a[2] - b[2]; return 0.3 * dr * dr + 0.59 * dg * dg + 0.11 * db * db
def cells(src, N=256, vb=None, T=18):
    im = Image.open(src).convert('RGBA'); sw, sh = im.size; vb = vb or [0, 0, sw, sh]
    s = min(N / vb[2], N / vb[3]); ox = (N - vb[2] * s) / 2 - vb[0] * s; oy = (N - vb[3] * s) / 2 - vb[1] * s
    p = im.load(); out, flat = {}, set(); T2 = T * T
    for j in range(N):
        y0, y1 = int(round((j - oy) / s)), int(round((j + 1 - oy) / s))
        for i in range(N):
            x0, x1 = int(round((i - ox) / s)), int(round((i + 1 - ox) / s))
            pts = [p[x, y] for y in range(max(0, y0), min(sh, y1)) for x in range(max(0, x0), min(sw, x1))]
            if not pts: continue
            solid = [q[:3] for q in pts if q[3] >= 128]
            if len(solid) * 2 <= len(pts): continue
            best, group = -1, None
            for q in solid[::2] if len(solid) > 16 else solid:
                g = [r for r in solid if d2(q, r) <= T2]
                if len(g) > best: best, group = len(g), g
            out[(i, j)] = tuple(round(sum(c[k] for c in group) / len(group)) for k in range(3))
            if best >= 0.8 * len(pts): flat.add((i, j))
    return out, flat
def sample(srcs, N=256, vb=None, ngrey=16, nacc=14):
    one = isinstance(srcs, str); layers = {'case': srcs} if one else srcs
    all_ = {n: cells(pth, N, vb) for n, pth in layers.items()}
    count = {}
    for cs, flat in all_.values():
        for k in flat: count[cs[k]] = count.get(cs[k], 0) + 1
    sat = lambda c: max(c) - min(c)
    greys = [c for c in count if sat(c) < 48]; accs = [c for c in count if sat(c) >= 48]
    gmap, gg = S0.cut(count, greys, ngrey) if greys else ({}, {}); amap, ag = S0.cut(count, accs, nacc) if accs else ({}, {})
    letters = {}
    for i, (c, n_) in enumerate(sorted({v[0]: v[1] for v in gg.values()}.items(), key=lambda kv: 0.3 * kv[0][0] + 0.59 * kv[0][1] + 0.11 * kv[0][2])): letters[c] = 'abcdefghijklmnopqrstuvwxyz'[i]
    for i, (c, n_) in enumerate(sorted({v[0]: v[1] for v in ag.values()}.items(), key=lambda kv: -kv[1])): letters[c] = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'[i]
    cols = list(letters); near = {}
    def L(c):
        if c not in near: near[c] = letters[min(cols, key=lambda k: d2(k, c) + (400 if (sat(k) >= 48) != (sat(c) >= 48) else 0))]
        return near[c]
    rgb = {v: k for k, v in letters.items()}; grids = {}
    for n, (cs, flat) in all_.items():
        G = [[L(cs[(i, j)]) if (i, j) in cs else '.' for i in range(N)] for j in range(N)]
        for _ in range(2): G = despeck(G, rgb)
        grids[n] = G
    return (grids['case'] if one else grids), letters
def despeck(G, rgb, T=34):
    N = len(G); R = [row[:] for row in G]; T2 = T * T
    for y in range(N):
        for x in range(N):
            c = G[y][x]
            if c == '.': continue
            nb = [G[y + dy][x + dx] for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)) if 0 <= x + dx < N and 0 <= y + dy < N]
            if c in nb: continue
            diag = [G[y + dy][x + dx] for dx in (-1, 1) for dy in (-1, 1) if 0 <= x + dx < N and 0 <= y + dy < N]
            if c in diag and sum(1 for v in nb if v != '.') == 4:      # a diagonal line's cell: keep
                continue
            solid = [v for v in nb if v != '.']
            if not solid: continue
            m = max(set(solid), key=lambda v: (solid.count(v), -d2(rgb[v], rgb[c])))
            if d2(rgb[m], rgb[c]) <= T2: R[y][x] = m
    return R
if __name__ == '__main__':
    import px
    key = sys.argv[1]; SRC = os.path.join(px.SRC, '%s.png' % key)
    G, letters = sample(SRC, 256, None, int(sys.argv[2]) if len(sys.argv) > 2 else 20, int(sys.argv[3]) if len(sys.argv) > 3 else 14)
    pal = {L: c + (255,) for c, L in letters.items()}; out = sys.argv[4] if len(sys.argv) > 4 else 'work/clean-%s.png' % key
    box = tuple(int(v) for v in sys.argv[5:9]) if len(sys.argv) > 8 else (0, 0, 256, 256); sc = int(sys.argv[9]) if len(sys.argv) > 9 else 3
    im = px.image(G, pal).crop(box); bg = Image.new('RGBA', im.size, (60, 62, 66, 255)); bg.alpha_composite(im); bg.convert('RGB').resize((im.width * sc, im.height * sc), Image.NEAREST).save(out); print(out, len(letters))
