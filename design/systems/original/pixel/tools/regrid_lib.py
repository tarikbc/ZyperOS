"""Shared by draft.py: the grid lines of a loose drawing, and where its cells go on the 128 grid."""
import bisect
from PIL import Image, ImageChops

def profile(im, axis):
    w, h = im.size
    d = ImageChops.difference(im, ImageChops.offset(im, 1, 0) if axis == 0 else ImageChops.offset(im, 0, 1))
    r, g, b, a = d.split()
    m = ImageChops.lighter(ImageChops.lighter(r, g), ImageChops.lighter(b, a)).point(lambda v: 0 if v < 24 else min(255, v))
    return list(m.resize((w, 1), Image.BOX).getdata()) if axis == 0 else list(m.resize((1, h), Image.BOX).getdata())

def lines(prof, lo, hi):
    n = len(prof)
    sm = [prof[i] + 0.5 * (prof[i - 1] if i else 0) + 0.5 * (prof[i + 1] if i + 1 < n else 0) for i in range(n)]
    NEG = -1e18; best = [NEG] * (n + 1); prev = [-1] * (n + 1)
    for i in range(0, hi + 1): best[i] = sm[i] if i < n else 0
    for i in range(n + 1):
        if best[i] == NEG: continue
        for s in range(lo, hi + 1):
            j = i + s
            if j > n: break
            v = best[i] + (sm[j] if j < n else 0) - 0.15 * abs(s - (lo + hi) / 2)
            if v > best[j]: best[j] = v; prev[j] = i
    end = max(range(n - hi, n + 1), key=lambda i: best[i]); out = []
    while end >= 0: out.append(end); end = prev[end]
    return out[::-1]

def seam_map(lines_, n_native, thin_cost, offset, s, S=128):
    """Target cell -> native cell: steps of 0 (doubled), 1 or 2 (one left out), where they cost the fewest thin lines."""
    ideal = []
    for i in range(S):
        p = (i + 0.5 - offset) / s; k = bisect.bisect_right(lines_, p) - 1
        ideal.append(k if 0 <= k < n_native and lines_[0] <= p < lines_[-1] else None)
    tgt = [i for i in range(S) if ideal[i] is not None]; INF = 1e18
    states = [dict() for _ in tgt]
    for d in (-1, 0, 1):
        n = ideal[tgt[0]] + d
        if 0 <= n < n_native: states[0][n] = (d * d * 3.0, None)
    for t in range(1, len(tgt)):
        for d in (-1, 0, 1):
            n = ideal[tgt[t]] + d
            if not 0 <= n < n_native: continue
            best = (INF, None)
            for pn, (pc, _) in states[t - 1].items():
                if pn == n: c = pc + thin_cost[n]
                elif pn == n - 1: c = pc
                elif pn == n - 2: c = pc + 2 * thin_cost[n - 1]
                else: continue
                if c < best[0]: best = (c, pn)
            if best[1] is not None: states[t][n] = (best[0] + d * d * 3.0, best[1])
    n = min(states[-1], key=lambda k: states[-1][k][0]); m = {}
    for t in range(len(tgt) - 1, -1, -1): m[tgt[t]] = n; n = states[t][n][1]
    return m

def src2cell(mapping, x, y):
    """A point of the source drawing -> its place on the 128 grid (cells, with a fraction)."""
    def one(v, ls, m):
        k = max(0, min(len(ls) - 2, bisect.bisect_right(ls, v) - 1)); f = (v - ls[k]) / (ls[k + 1] - ls[k])
        cells = sorted(int(t) for t, n in m.items() if n == k)
        if not cells:
            below = [int(t) for t, n in m.items() if n < k]; return (max(below) + 1) if below else 0.0
        return cells[0] + f * len(cells)
    return one(x, mapping['xs'], mapping['mx']), one(y, mapping['ys'], mapping['my'])
