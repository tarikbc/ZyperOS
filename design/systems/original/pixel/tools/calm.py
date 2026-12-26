#!/usr/bin/env python3
"""A flat face is one color: a cell or two that differ a little from all that is round them take the color round them.
calm.py KEY...   the case and every pose of a design with no kit (a symbol, a folder). It tells how many cells changed.
A cell that differs much (print, an outline, a light) is a drawing's own and stays. A straight outline loses its small bumps."""
import os, sys, json, subprocess
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, here)
import px, acts
NEAR = 30

def calm(g, pal):
    n = len(g); done = 0
    dist = lambda a, b: sum((u - v) ** 2 for u, v in zip(pal[a][:3], pal[b][:3])) ** 0.5
    for _ in range(2):
        src = [r[:] for r in g]
        for y in range(1, n - 1):
            for x in range(1, n - 1):
                L = src[y][x]
                if L == '.': continue
                nb = [src[y + dy][x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy]
                if nb.count(L) > 1 or '.' in nb: continue                    # part of a line or a shape, or on the drawing's edge
                cnt = {}
                for o in nb: cnt[o] = cnt.get(o, 0) + 1
                top = max(cnt, key=cnt.get)
                if cnt[top] >= 5 and dist(L, top) <= NEAR: g[y][x] = top; done += 1
    return done

def nubs(g):
    """A straight outline has no bumps: a run of five cells or fewer that stands one cell out of an edge, where the edge goes on
    six cells or more to both sides, goes. A pointed tip or a corner is not on a straight edge and stays."""
    n = len(g); done = 0
    def flat(get, put):
        d = 0
        for y in range(1, n - 1):
            x = 0
            while x < n:
                if get(x, y) == '.': x += 1; continue
                x0 = x
                while x < n and get(x, y) != '.': x += 1
                if x - x0 > 5 or x0 < 6 or x > n - 6: continue
                if any(get(i, y - 1) != '.' for i in range(x0 - 1, x + 1)): continue                 # the far side is empty
                if all(get(i, y + 1) != '.' for i in range(x0 - 6, x + 6)):
                    for i in range(x0, x): put(i, y); d += 1
        return d
    def setc(x, y): g[y][x] = '.'
    done += flat(lambda x, y: g[y][x], setc)                                                           # bumps on a top edge
    done += flat(lambda x, y: g[n - 1 - y][x], lambda x, y: setc(x, n - 1 - y))                        # a bottom edge
    done += flat(lambda x, y: g[x][y], lambda x, y: setc(y, x))                                        # a left edge
    done += flat(lambda x, y: g[x][n - 1 - y], lambda x, y: setc(n - 1 - y, x))                        # a right edge
    return done

if __name__ == '__main__':
    for key in sys.argv[1:]:
        d = px.D(key); sc = json.load(open(os.path.join(d, 'scene.json'))); pal = px.load_palette(os.path.join(d, 'palette.txt'))
        if 'region' in sc:
            sc, case, full = acts.load(d); c = calm(case, pal) + nubs(case); c += sum(calm(g, pal) + nubs(g) for g in full.values())
            px.save(os.path.join(d, 'case.txt'), case); acts.store(d, sc, case, full, sc['frames'])
        else:
            case = px.load(os.path.join(d, 'case.txt')); c = calm(case, pal) + nubs(case); px.save(os.path.join(d, 'case.txt'), case)
        print(key, 'cells', c)
        subprocess.check_output([sys.executable, os.path.join(here, '..', '..', '..', '..', 'tools', 'systemart-pixel.py'), key])
