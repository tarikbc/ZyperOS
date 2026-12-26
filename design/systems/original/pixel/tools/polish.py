#!/usr/bin/python3
"""polish.py DIR [vb=x,y,w,h] [src=FILE.png] [out=PICTURE.png]: take the specks, the pale fringes and the mottled faces out of a built design.
The palette's letters stay. Works on the still, then gives every pose the same change where the pose shows the still's own cell.
1. source: a cell takes the palette color nearest to what most of the old drawing under it has (clean.cells), when that is close to
   what the cell has now (a cell of another layer, a repaired logo or a moving part keeps its color).
2. majority: a cell in the minority among its eight neighbours takes the color most of them have, when the two colors are close.
3. touch: DIR/touch.txt, cells by hand, one a line: `rect x0 y0 x1 y1 L` (x1, y1 not included), `cell x y L`, `copy x0 y0 x1 y1 dx dy`, `# note`.
Without a source drawing only 2 and 3 run. polish.still(G, pal, src, vb) -> the clean grid."""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import px, clean
from PIL import Image
SRC = px.SRC
TABLE = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sources.json')))
def source(key):
    """-> (the old drawing's file, its view box or None) for a design"""
    t = TABLE.get(key, {}); p = SRC + '/' + t.get('src', key + '.png'); return (p if os.path.exists(p) else None), t.get('vb')
def majority(G, pal, T=30, rounds=2, lock=None):
    T2 = T * T; N = len(G)
    for _ in range(rounds):
        R = [row[:] for row in G]
        for y in range(1, N - 1):
            for x in range(1, N - 1):
                c = G[y][x]
                if c == '.' or (lock and (x, y) in lock): continue
                nb = [G[y + dy][x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)]
                if nb.count(c) > 3: continue
                best = max(set(nb), key=nb.count)
                if best != '.' and best != c and nb.count(best) >= 5 and clean.d2(pal[best], pal[c]) <= T2: R[y][x] = best
        G = R
    return G
def still(G, pal, src=None, vb=None, T=62):
    R = [row[:] for row in G]; lock = set(); stats = [0, 0, 0]
    if src:
        cs, flat = clean.cells(src, 256, vb); near = {}; letters = [L for L in pal]
        for (i, j), c in cs.items():
            cur = G[j][i]
            if cur == '.': continue
            if c not in near: near[c] = min(letters, key=lambda L: clean.d2(pal[L], c))
            L = near[c]; stats[0] += 1
            if L == cur: continue
            if clean.d2(pal[cur], c) > T * T: lock.add((i, j)); stats[2] += 1; continue
            R[j][i] = L; stats[1] += 1
    R = majority(R, pal, lock=lock)
    return R, stats
def colors(d, name='touch.txt'):
    """`color L #rrggbb [note]` lines of the touch file go into the palette file (a new letter, or a letter's new color)."""
    path = os.path.join(d, name)
    if not os.path.exists(path): return
    want = [l.split('#!')[0].split() for l in open(path) if l.startswith('color ')]
    if not want: return
    lines = open(os.path.join(d, 'palette.txt')).read().rstrip('\n').split('\n'); have = {l.split()[0]: i for i, l in enumerate(lines) if l.split()}
    for a in want:
        line = '%s %s  %s' % (a[1], a[2], ' '.join(a[3:]) or 'set by hand')
        if a[1] in have: lines[have[a[1]]] = line
        else: have[a[1]] = len(lines); lines.append(line)
    open(os.path.join(d, 'palette.txt'), 'w').write('\n'.join(lines) + '\n')
def touch(G, path):
    """Cells by hand. One command a line; x1 and y1 are not included; `#` starts a note (not inside a color line).
    color L #rrggbb note | rect x0 y0 x1 y1 L | cell x y L | row y x0 x1 L | col x y0 y1 L | line x0 y0 x1 y1 L
    text x y L WORD [font=3|4|5] [gap=1] [rise=a/b] [slant=a/b] [tall=1]
      x y is the word's top left. rise: the baseline goes up a cells every b cells to the right (a word on a slanted face);
      slant: each row up moves a/b cells to the right. An underscore in WORD is a space. font 3 = 3x5 capitals and digits, 4 = 4x5, 5 = 5x7."""
    if not os.path.exists(path): return G
    import font
    R = [row[:] for row in G]
    def put(x, y, L):
        if 0 <= x < len(R[0]) and 0 <= y < len(R): R[y][x] = L
    for raw in open(path):
        if raw.startswith('color '): continue
        a = raw.split(' #')[0].split()
        if not a or a[0].startswith('#'): continue
        if a[0] == 'rect':
            for y in range(int(a[2]), int(a[4])):
                for x in range(int(a[1]), int(a[3])): put(x, y, a[5])
        elif a[0] == 'cell': put(int(a[1]), int(a[2]), a[3])
        elif a[0] == 'row':
            for x in range(int(a[2]), int(a[3])): put(x, int(a[1]), a[4])
        elif a[0] == 'col':
            for y in range(int(a[2]), int(a[3])): put(int(a[1]), y, a[4])
        elif a[0] == 'line':
            x0, y0, x1, y1 = map(int, a[1:5]); n = max(abs(x1 - x0), abs(y1 - y0), 1)
            for i in range(n + 1): put(int(round(x0 + (x1 - x0) * i / n)), int(round(y0 + (y1 - y0) * i / n)), a[5])
        elif a[0] == 'text':
            o = dict(v.split('=') for v in a[5:]); fr = lambda v: (lambda p: float(p[0]) / float(p[1]) if len(p) > 1 else float(p[0]))(v.split('/'))
            cs, w = font.cells(a[4].replace('_', ' '), int(o.get('font', 3)), int(o.get('gap', 1))); rise, slant = fr(o.get('rise', '0')), fr(o.get('slant', '0')); h = max(j for _, j in cs) + 1 if cs else 0
            for i, j in cs:
                for t in range(int(o.get('tall', 1))): put(int(a[1]) + i + int(round((h - 1 - j) * slant)), int(a[2]) + j * int(o.get('tall', 1)) + t - int(round(i * rise)), a[3])
        else: raise SystemExit('touch: ' + raw)
    return R
def case(G, d, key=None, src=None, vb=None, name='touch.txt', quiet=False):
    """The kit's hook: the sampled case -> the clean case with the hand-set cells. Call it before the kit draws its parts."""
    colors(d, name); pal = px.load_palette(os.path.join(d, 'palette.txt')); stats = None
    if src is None and key: src, vb = source(key)
    if src and os.path.exists(src):
        R, stats = still(G, pal, src, vb)
        if stats[0] and stats[2] > 0.25 * stats[0]:                       # the drawing does not lie under these cells: only the neighbours decide
            R = majority(G, pal); stats = None
    else: R = majority(G, pal)
    if not quiet: print('polish', key or os.path.basename(d), 'cells from the drawing %d, kept apart %d' % (stats[1], stats[2]) if stats else 'neighbours only')
    return touch(R, os.path.join(d, name))
def part(G, d, name='part-touch.txt'):
    """A moving part's own layer (a cartridge): neighbours only, then its hand-set cells."""
    colors(d, name); pal = px.load_palette(os.path.join(d, 'palette.txt')); return touch(majority(G, pal), os.path.join(d, name))
def run(d, src=None, vb=None):
    sc = json.load(open(d + '/scene.json')); pal = px.load_palette(d + '/palette.txt'); case = px.load(d + '/case.txt')
    def whole(n):
        if not sc.get('region'): return [row[:] for row in case]
        g = [row[:] for row in case]; x0, y0, w, h = sc['region']; part = px.load(d + '/poses/%s.txt' % n)
        for y in range(h):
            for x in range(w): g[y0 + y][x0 + x] = part[y][x]
        return g
    names = sorted({n for n, _ in sc['frames']}); full = {n: whole(n) for n in names}; S = full[sc['still']]
    colors(d); pal = px.load_palette(d + '/palette.txt'); new, stats = still(S, pal, src, vb); new = touch(new, d + '/touch.txt')
    changed = [(x, y) for y in range(256) for x in range(256) if new[y][x] != S[y][x]]
    for n in names:
        g = full[n]
        for x, y in changed:
            if g[y][x] == S[y][x]: g[y][x] = new[y][x]
    px.save(d + '/case.txt', new)
    if sc.get('region'):
        x0, y0, w, h = sc['region']
        for n in names: px.save(d + '/poses/%s.txt' % n, [row[x0:x0 + w] for row in full[n][y0:y0 + h]])
    return stats, len(changed), S, new, pal
if __name__ == '__main__':
    d = sys.argv[1].rstrip('/'); opt = dict(a.split('=') for a in sys.argv[2:]); key = json.load(open(d + '/scene.json'))['key']
    src, vb = source(key)
    if 'src' in opt: src = None if opt['src'] == 'none' else opt['src']
    if 'vb' in opt: vb = list(map(float, opt['vb'].split(',')))
    stats, n, S, new, pal = run(d, src, vb)
    print(key, 'cells', stats[0], 'from the drawing', stats[1], 'kept apart', stats[2], 'changed in all', n)
