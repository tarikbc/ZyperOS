#!/usr/bin/python3
"""The handhelds: the case on the fine grid, the screen's loop as it was drawn.

screens.py KEY...          build: draft-case.txt -> case.txt (the clean-up and touch.txt), the poses from
                           screen/, scene.json, then the atlas (../../../tools/systemart-pixel.py)
screens.py --fine KEY...   once, for a design on the 128 grid: the case is taken again from the drawing on
                           256 cells; each pose's own cells (the screen, a light) become two cells by two
                           in screen/NAME.txt, placed where the drawing has that part

screen/NAME.txt is a pose's own layer on the whole grid: a letter where the pose differs from the case,
`.` where the case shows. It is the pose's source from then on; change a cell there.
screen/loop.json is the screen's loop; play.txt puts the keys and the power light on it (see play)."""
import bisect, json, os, shutil, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, 'tools'))
import px, acts, clean, polish
from PIL import Image
LETTERS = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'

def parts(cells):
    """-> the groups of cells that touch (corners count)"""
    left, out = set(cells), []
    while left:
        todo = [left.pop()]; grp = set(todo)
        while todo:
            x, y = todo.pop()
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    p = (x + dx, y + dy)
                    if p in left: left.remove(p); grp.add(p); todo.append(p)
        out.append(grp)
    return out

def fine(key):
    d = px.D(key); sc, case, full = acts.load(d); n = len(case)
    assert n == 128, (key, 'is on', n, 'cells already')
    old = {L: c[:3] for L, c in px.load_palette(os.path.join(d, 'palette.txt')).items()}; m = json.load(open(os.path.join(d, 'map.json')))
    src, vb = polish.source(key); W = Image.open(src).size[0]; assert vb is None, 'a view box is not handled here'
    G, letters = clean.sample(src, 256, None, 20, 14); pal = {L: c for c, L in letters.items()}
    def letter(c):                                                             # the pose's color in the new palette: its own letter, or a new one
        for L, v in pal.items():
            if v == c: return L
        L = next(x for x in LETTERS if x not in pal); pal[L] = c; added.append(L); return L
    added = []
    def edge(table, lines, i, hi):                                             # a 128 cell's side in the drawing, as a 256 cell
        k = table.get(str(i))
        if k is None: return None
        return int(round(lines[k + hi] * 256.0 / W))
    names = [nm for nm, _ in sc['frames']]; changed = {nm: {(x, y) for y in range(n) for x in range(n) if full[nm][y][x] != case[y][x]} for nm in set(names)}
    union = set().union(*changed.values()); layers = {nm: [['.'] * 256 for _ in range(256)] for nm in changed}
    for grp in parts(union):
        x0, x1 = min(x for x, _ in grp), max(x for x, _ in grp); y0, y1 = min(y for _, y in grp), max(y for _, y in grp); w, h = x1 - x0 + 1, y1 - y0 + 1
        X0, X1 = edge(m['mx'], m['xs'], x0, 0), edge(m['mx'], m['xs'], x1, 1); Y0, Y1 = edge(m['my'], m['ys'], y0, 0), edge(m['my'], m['ys'], y1, 1)
        if None in (X0, X1, Y0, Y1) or max(abs(X0 - 2 * x0), abs(Y0 - 2 * y0)) > 8: X0, X1, Y0, Y1 = 2 * x0, 2 * x1 + 2, 2 * y0, 2 * y1 + 2      # the table is of another frame: the cells as they are, doubled
        ox, oy = (X1 - X0 - 2 * w) // 2, (Y1 - Y0 - 2 * h) // 2                # the part's middle stays in the middle of its place
        print(key, 'part', (x0, y0, x1 + 1, y1 + 1), '->', (X0, Y0, X1, Y1), 'fit', (X1 - X0 - 2 * w, Y1 - Y0 - 2 * h))
        for Y in range(Y0, Y1):
            sy = y0 + min(max((Y - Y0 - oy) // 2, 0), h - 1)
            for X in range(X0, X1):
                sx = x0 + min(max((X - X0 - ox) // 2, 0), w - 1)
                if (sx, sy) not in grp: continue
                for nm, ch in changed.items():
                    if (sx, sy) in ch: layers[nm][Y][X] = letter(old[full[nm][sy][sx]])
    for f in ('poses', 'screen'):
        shutil.rmtree(os.path.join(d, f), ignore_errors=True); os.makedirs(os.path.join(d, f))
    px.save(os.path.join(d, 'draft-case.txt'), G)
    with open(os.path.join(d, 'palette-auto.txt'), 'w') as f:
        for L in sorted((L for L in pal if L not in added), key=str.swapcase): f.write('%s #%02x%02x%02x\n' % ((L,) + pal[L]))
    with open(os.path.join(d, 'palette.txt'), 'w') as f:
        f.write(open(os.path.join(d, 'palette-auto.txt')).read())
        for L in added: f.write('%s #%02x%02x%02x  the screen\n' % ((L,) + pal[L]))
    for nm, g in layers.items(): px.save(os.path.join(d, 'screen', nm + '.txt'), g)
    os.remove(os.path.join(d, 'map.json'))                                     # the 128 grid's own table

def rim(d, case, full):
    """The unlit screen in the drawing can be a cell or two larger than the doubled layer: those cells of the case (the screen's own
    color, beside the layer) take the layer's nearest cell, so no pale line stays round a lit screen."""
    pal = px.load_palette(os.path.join(d, 'palette.txt')); n = len(case)
    lit = {(x, y) for g in full.values() for y in range(n) for x in range(n) if g[y][x] != case[y][x]}
    for grp in parts(lit):
        xs = [x for x, _ in grp]; ys = [y for _, y in grp]
        if len(grp) < 400 or len(grp) < 0.9 * (max(xs) - min(xs) + 1) * (max(ys) - min(ys) + 1): continue      # a light, or figures on an unlit screen: not a whole lit screen
        cnt = {}
        for (x, y) in grp: cnt[case[y][x]] = cnt.get(case[y][x], 0) + 1
        own = pal[max(cnt, key=cnt.get)]; like = lambda L: L != '.' and sum((a - b) ** 2 for a, b in zip(pal[L][:3], own[:3])) <= 40 ** 2
        for _ in range(2):
            add = {}
            for (x, y) in grp:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    p = (x + dx, y + dy)
                    if p not in grp and 0 <= p[0] < n and 0 <= p[1] < n and like(case[p[1]][p[0]]): add.setdefault(p, (x, y))
            for (X, Y), (x, y) in add.items():
                for g in full.values():
                    if g[y][x] != case[y][x]: g[Y][X] = g[y][x]
            grp |= set(add)

def play(d, sc, case, full):
    """KEY/play.txt: the keys and the power light of a handheld, on its screen's own loop (screen/loop.json). Lines:
      lamp x0 y0 x1 y1 POSE...        the power light (the colored cells in the box): dark in the poses named, as drawn in the others
      cap NAME x0 y0 x1 y1 [wide=1]   a key that goes down (second.py says how the line reads)
      tip NAME x0 y0 x1 y1            with the cap NAME: the far arm of the cross, which comes up
      at POSE N MS NAME MS NAME MS .. in the Nth frame of POSE in the loop, MS after its start: the keys in order, each for its
                                      time (rest: no key; A+B: two keys). The frame keeps its length.
    -> the frames"""
    lp = os.path.join(d, 'screen', 'loop.json')
    if not os.path.exists(lp): json.dump(sc['frames'], open(lp, 'w'))
    base = json.load(open(lp)); path = os.path.join(d, 'play.txt')
    if not os.path.exists(path): return base
    P = acts.Pal(d); moves = {}; at = {}; lum = lambda L: sum(P.pal[L][:3]) / 3.0
    for line in open(path):
        t = line.split('#')[0].split()
        if not t: continue
        if t[0] == 'lamp':
            x0, y0, x1, y1 = (int(v) for v in t[1:5])
            cells = [(x, y) for y in range(y0, y1) for x in range(x0, x1) if case[y][x] != '.' and max(P.pal[case[y][x]]) - min(P.pal[case[y][x]]) >= 28]
            assert cells, 'play.txt: no colored cell in the lamp box'
            for n in t[5:]:
                for (x, y) in cells: full[n][y][x] = P.darker(case[y][x], 0.42)
        elif t[0] == 'cap':
            nums = [int(v) for v in t[2:6]]; kw = {k: int(v) for k, v in (w.split('=') for w in t[6:])}; moves[t[1]] = [P.cap(case, tuple(nums), **kw)]
        elif t[0] == 'tip': moves[t[1]] = moves[t[1]] + [P.lift(case, tuple(int(v) for v in t[2:6]), **{k: int(v) for k, v in (w.split('=') for w in t[6:])})]
        elif t[0] == 'at': at[(t[1], int(t[2]))] = (int(t[3]), [(t[i], int(t[i + 1])) for i in range(4, len(t), 2)])
        else: raise SystemExit('play.txt: ' + line)
    frames = []; seen = {}
    for n, ms in base:
        seen[n] = seen.get(n, 0) + 1; a = at.pop((n, seen[n]), None)
        if not a: frames.append([n, ms]); continue
        left = ms - a[0] - sum(m for _, m in a[1]); assert left > 0, ('play.txt: the keys take longer than the frame', n, ms)
        frames.append([n, a[0]])
        for k, m in a[1]:
            name = n if k == 'rest' else n + '+' + k
            if name not in full:
                g = [r[:] for r in full[n]]
                for p in k.split('+'):
                    for fn in moves[p]: fn(g)
                full[name] = g
            frames.append([name, m])
        frames.append([n, left])
    assert not at, ('play.txt: no such frame', list(at))
    return frames

def build(key):
    d = px.D(key); sc = json.load(open(os.path.join(d, 'scene.json'))); draft = px.load(os.path.join(d, 'draft-case.txt'))
    pp = os.path.join(d, 'palette.txt'); keep = [l for l in open(pp) if not l.rstrip().endswith(('a key that is down', "a key's end that is up"))]
    open(pp, 'w').write(''.join(keep))                                                                # the keys' shades are made again each time
    case = polish.case(draft, d, key); px.save(os.path.join(d, 'case.txt'), case); full = {}
    for fn in sorted(os.listdir(os.path.join(d, 'screen'))):
        if not fn.endswith('.txt'): continue
        lay = px.load(os.path.join(d, 'screen', fn)); full[fn[:-4]] = [[(l if l != '.' else c) for l, c in zip(lr, cr)] for lr, cr in zip(lay, case)]
    rim(d, case, full); frames = play(d, sc, case, full); sc['frames'] = [list(f) for f in frames]
    os.makedirs(os.path.join(d, 'poses'), exist_ok=True); acts.store(d, sc, case, full, frames)
    subprocess.check_call([sys.executable, os.path.join(here, '..', '..', '..', 'tools', 'systemart-pixel.py'), key])

if __name__ == '__main__':
    args = sys.argv[1:]; first = args and args[0] == '--fine'
    for key in (args[1:] if first else args):
        if first: fine(key)
        build(key)
