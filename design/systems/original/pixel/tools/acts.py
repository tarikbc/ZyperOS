#!/usr/bin/python3
"""Second movements of a design: a light, a pad's key, a joystick. They play
in the rest at the end of the loop, on the still pose. A movement is a
function that changes cells of the whole picture; a pose may use several."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import px

def put(g, x, y, t):
    for i, ch in enumerate(t):
        if ch != ' ': g[y][x + i] = ch
def recolor(g, box, table):
    x0, y0, x1, y1 = box
    for y in range(y0, y1):
        for x in range(x0, x1):
            if g[y][x] in table: g[y][x] = table[g[y][x]]
def move(g, box, dx, dy, fill):
    """Move the cells of a box by whole cells; what it leaves takes fill (a letter, or a function of x, y)."""
    x0, y0, x1, y1 = box; cut = [[g[y][x] for x in range(x0, x1)] for y in range(y0, y1)]
    for y in range(y0, y1):
        for x in range(x0, x1): g[y][x] = fill(x, y) if callable(fill) else fill
    for j, row in enumerate(cut):
        for i, ch in enumerate(row): g[y0 + j + dy][x0 + i + dx] = ch
def lean(g, box, pivot, top, behind, own=None):
    """A straight stick that leans on its foot: the rows of the box move sideways, a whole cell at a time,
    none at the pivot row and `top` cells at the box's first row. behind(x, y) is what the stick hid.
    own(x, y) says which cells of the box are the stick; the others stay where they are."""
    x0, y0, x1, y1 = box; cut = [[(g[y][x] if (own is None or own(x, y)) else None) for x in range(x0, x1)] for y in range(y0, y1)]
    for y in range(y0, y1):
        for x in range(x0, x1):
            if cut[y - y0][x - x0] is not None: g[y][x] = behind(x, y)
    for j, row in enumerate(cut):
        y = y0 + j; dx = int(round(top * (pivot - y) / float(pivot - y0)))
        for i, ch in enumerate(row):
            if ch is not None: g[y][x0 + i + dx] = ch

def fill(g, box, L):
    for y in range(box[1], box[3]):
        for x in range(box[0], box[2]): g[y][x] = L
def slide(case, box, dx, dy=0, col=None):
    """-> a movement: a switch's knob moves by whole cells in its track; the track shows where the knob was
    (the cells the knob goes to, or the track's cells of the column col)."""
    x0, y0, x1, y1 = box
    def fn(g):
        cut = [[case[y][x] for x in range(x0, x1)] for y in range(y0, y1)]
        for y in range(y0, y1):
            for x in range(x0, x1): g[y][x] = case[y][col] if col is not None else case[y + dy][x + dx]
        for j, row in enumerate(cut):
            for i, ch in enumerate(row): g[y0 + j + dy][x0 + i + dx] = ch
    return fn
def nudge(case, pal, box, dx, dy):
    """-> a movement: a stick seen from above. Its cap (the cells round the box's middle, out to the dark outline) moves by whole
    cells inside its ring; the ring shows where the cap was."""
    x0, y0, x1, y1 = box; cx, cy = (x0 + x1) // 2, (y0 + y1) // 2; lum = lambda L: sum(pal[L][:3]) / 3.0; ring = set()
    for ax, ay in ((1, 0), (-1, 0), (0, 1), (0, -1)):                           # outward from the middle: the cap, its dark outline, then the ring
        x, y, dark = cx, cy, False
        while x0 <= x < x1 and y0 <= y < y1:
            d = lum(case[y][x]) < 60
            if dark and not d: ring.add(case[y][x]); break
            dark = dark or d; x += ax; y += ay
    cap, todo = {(cx, cy)}, [(cx, cy)]
    while todo:
        x, y = todo.pop()
        for p in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if p not in cap and x0 <= p[0] < x1 and y0 <= p[1] < y1 and case[p[1]][p[0]] not in ring: cap.add(p); todo.append(p)
    def behind(x, y):                                                           # the ring's cell beside the cap, on the side the cap leaves
        sx, sy = (dx > 0) - (dx < 0), (dy > 0) - (dy < 0)
        while (x, y) in cap: x -= sx; y -= sy
        return case[y][x]
    def fn(g):
        for (x, y) in cap: g[y][x] = behind(x, y)
        for (x, y) in cap: g[y + dy][x + dx] = case[y][x]
    return fn
def stamp(case, src, at):
    """-> a movement: the cells of the box src are drawn again with their corner at `at` (a lever in its other place)."""
    x0, y0, x1, y1 = src
    def fn(g):
        for y in range(y0, y1):
            for x in range(x0, x1): g[at[1] + y - y0][at[0] + x - x0] = case[y][x]
    return fn

def load(d):
    """-> scene, case, {pose: whole grid}"""
    sc = json.load(open(os.path.join(d, 'scene.json'))); case = px.load(os.path.join(d, 'case.txt'))
    rx, ry, rw, rh = sc['region']; full = {}
    for fn in os.listdir(os.path.join(d, 'poses')):
        g = [row[:] for row in case]; p = px.load(os.path.join(d, 'poses', fn))
        for j in range(rh):
            for i in range(rw): g[ry + j][rx + i] = p[j][i]
        full[fn[:-4]] = g
    return sc, case, full
def store(d, sc, case, full, frames):
    used = {n for n, _ in frames}; full = {n: g for n, g in full.items() if n in used}; xs, ys = [], []
    for g in full.values():
        for y in range(len(case)):
            for x in range(len(case)):
                if g[y][x] != case[y][x]: xs.append(x); ys.append(y)
    reg = [min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1]
    for fn in os.listdir(os.path.join(d, 'poses')): os.remove(os.path.join(d, 'poses', fn))
    for n, g in full.items():
        px.save(os.path.join(d, 'poses', n + '.txt'), [row[reg[0]:reg[0] + reg[2]] for row in g[reg[1]:reg[1] + reg[3]]])
    merged = []
    for n, ms in frames:
        if merged and merged[-1][0] == n and merged[-1][1] + ms <= 1900: merged[-1][1] += ms
        else: merged.append([n, ms])
    assert sum(ms for _, ms in merged) == sum(ms for _, ms in sc['frames']), (sum(ms for _, ms in merged), 'ms')
    sc['region'] = reg; sc['frames'] = merged
    json.dump(sc, open(os.path.join(d, 'scene.json'), 'w'), indent=1)
    print(sc['key'], 'poses', len(full), 'region', reg, 'px', reg[2] * reg[3] * (len(full) - 1))

def compose(d, pre=(), post=(), poses=None, onto=None, mid=None, cut=None):
    """The kit's loop with the console's own controls round it.
    pre:  [(pose, ms)] played after the first rest; its time comes out of that rest.
    post: [(pose, ms)] played in place of the last rest; the time that is left stays as rest at the end.
    poses: {name: [movements]} drawn on the still; the name 'rest' is the still itself.
    onto: [movements] put on every pose of the kit between pre and post (a light that stays on, a switch that stays moved).
    mid:  {kit pose: [movements]} put on single poses of the kit (a key held while a part moves).
    cut:  {kit pose: (ms, [movements])} the last ms of the first frame with that pose show it with the movements."""
    sc, case, full = load(d); still = sc['still']; frames = [list(f) for f in sc['frames']]; T = 0
    while len(frames) > 1 and frames[-1][0] == still: T += frames.pop()[1]
    for n, (ms, fns) in (cut or {}).items():
        i = next(i for i, f in enumerate(frames) if f[0] == n); g = [row[:] for row in full[n]]
        for fn in fns: fn(g)
        full[n + '!'] = g; frames[i][1] -= ms; frames.insert(i + 1, [n + '!', ms])
    head, body = frames[0], frames[1:]
    for name, fns in (poses or {}).items():
        g = [row[:] for row in full[still]]
        for fn in fns: fn(g)
        full[name] = g
    used = sum(ms for _, ms in pre); assert head[1] - used >= 150, ('first rest too short', head[1], used)
    out = [[head[0], head[1] - used]] + [[still if n == 'rest' else n, ms] for n, ms in pre]
    for n, ms in body:
        fns = list(onto or []) + list((mid or {}).get(n, []))
        if fns:
            if n + '+' not in full:
                g = [row[:] for row in full[n]]
                for fn in fns: fn(g)
                full[n + '+'] = g
            n = n + '+'
        out.append([n, ms])
    used = sum(ms for _, ms in post); assert used <= T, ('tail too long', used, T)
    out += [[still if n == 'rest' else n, ms] for n, ms in post]
    left = T - used
    while left > 0: out.append([still, min(left, 1900)]); left -= min(left, 1900)
    store(d, sc, case, full, out)

def bake(d, fns):
    """The movements become part of the design: the still and every pose get them (a switch that the drawing shows off, drawn on)."""
    sc, case, full = load(d)
    for g in [case] + list(full.values()):
        for fn in fns: fn(g)
    px.save(os.path.join(d, 'case.txt'), case); store(d, sc, case, full, sc['frames'])
def differ(a, b):
    """-> a movement that turns grid a into grid b (only the cells that differ)."""
    cells = [(x, y, b[y][x]) for y in range(len(a)) for x in range(len(a[0])) if a[y][x] != b[y][x]]
    def fn(g):
        for x, y, L in cells: g[y][x] = L
    fn.cells = [(x, y) for x, y, _ in cells]
    return fn

def tail(d, seq, poses):
    """Play seq = [(pose, ms)] in place of the rest at the end of the loop."""
    compose(d, post=seq, poses=poses)

class Pal:
    """The design's palette, for a key that goes down (a darker letter of the same color) and a light that goes on."""
    def __init__(s, d):
        s.path = os.path.join(d, 'palette.txt'); s.pal = {k: v[:3] for k, v in px.load_palette(s.path).items()}; s.seen = []; s.made = {}
    def _new(s, rgb, name):
        for L in 'IJKLMNOPQRSTUVWXYZ0123456789':
            if L not in s.pal:
                s.pal[L] = rgb
                with open(s.path, 'a') as f: f.write('%s #%02x%02x%02x  %s\n' % ((L,) + tuple(rgb) + (name,)))
                return L
        raise SystemExit('no letter left')
    def get(s, hexa, name):
        rgb = tuple(int(hexa[i:i + 2], 16) for i in (1, 3, 5))
        for L, c in s.pal.items():
            if c == rgb: return L
        return s._new(rgb, name)
    def darker(s, L, k=0.68):
        if (L, k) in s.made: return s.made[(L, k)]
        r = s._darker(L, k); s.made[(L, k)] = r; return r
    def _darker(s, L, k):
        c = s.pal[L]; t = tuple(int(round(v * k)) for v in c); lum = lambda v: 0.3 * v[0] + 0.59 * v[1] + 0.11 * v[2]
        ch = lambda v: max(v) - min(v); warm = lambda v: v[0] - v[2]
        ok = [o for o in s.pal if abs(ch(s.pal[o]) - ch(t)) <= 14 and (ch(t) < 10 or warm(s.pal[o]) * warm(t) > 0)] or list(s.pal)        # a grey key does not go brown, a tan key does not go blue
        best = min(ok, key=lambda o: sum((a - b) ** 2 for a, b in zip(s.pal[o], t)))
        if sum((a - b) ** 2 for a, b in zip(s.pal[best], t)) <= 26 ** 2 and lum(s.pal[best]) < lum(c) - 6: return best
        same = [o for o in s.pal if s.pal[o] == t]                              # the shade is a color the design has: no second letter for it
        return same[0] if same else s._new(t, 'a key that is down')
    def lighter(s, L, k=1.14):
        if (L, -k) in s.made: return s.made[(L, -k)]
        c = s.pal[L]; t = tuple(min(255, int(round(v * k)) + 4) for v in c); lum = lambda v: 0.3 * v[0] + 0.59 * v[1] + 0.11 * v[2]
        ch = lambda v: max(v) - min(v); warm = lambda v: v[0] - v[2]
        ok = [o for o in s.pal if abs(ch(s.pal[o]) - ch(t)) <= 6 and abs(warm(s.pal[o]) - warm(t)) <= 6] or list(s.pal)                # a grey arm stays grey
        best = min(ok, key=lambda o: sum((a - b) ** 2 for a, b in zip(s.pal[o], t)))
        r = best if sum((a - b) ** 2 for a, b in zip(s.pal[best], t)) <= 20 ** 2 and lum(s.pal[best]) > lum(c) + 5 else s._new(t, "a key's end that is up")
        s.made[(L, -k)] = r; return r
    def lift(s, case, box, edge=0):
        """-> a movement: the far arm of a cross when its near arm goes down. The cross tips on its middle, so this arm comes up a
        little: its face takes more light (the outline stays). edge: only the arm's upper edge does."""
        lum = lambda L: 0.3 * s.pal[L][0] + 0.59 * s.pal[L][1] + 0.11 * s.pal[L][2]; x0, y0, x1, y1 = box
        cells = set(s.key(case, box, four=True, face=True).cells); s.seen.pop()        # the arm's face, out to its dark outline
        top = {(x, y) for (x, y) in cells if (x, y - 1) not in cells}
        def fn(g):
            for (x, y) in (top if edge else cells): g[y][x] = s.lighter(case[y][x], 1.4 if edge else 1.14)       # edge: a dark cross keeps its color; only its upper edge takes the light
        fn.cells = cells; return fn
    def press(s, box, only=None, sink=False):
        """-> a movement: the cells of the box go one step darker (the outline stays); a key that sinks shows the rim's shade on its top row."""
        lum = lambda v: 0.3 * v[0] + 0.59 * v[1] + 0.11 * v[2]
        def fn(g):
            x0, y0, x1, y1 = box
            if sink:
                for x in range(x0, x1): g[y0][x] = g[y0 - 1][x]
                y0 += 1
            for y in range(y0, y1):
                for x in range(x0, x1):
                    L = g[y][x]
                    if L == '.' or (only and L not in only) or (not only and lum(s.pal[L]) < 50): continue
                    g[y][x] = s.darker(L)
        return fn

    def key(s, case, box, spread=26, look=1, color=0, sink=False, four=False, face=False):
        """-> a movement: the key under the middle of the box goes one step darker. The key is the cells of about the
        same brightness that touch its middle, inside the box."""
        lum = lambda L: 0.3 * s.pal[L][0] + 0.59 * s.pal[L][1] + 0.11 * s.pal[L][2]
        x0, y0, x1, y1 = box; mx, my = (x0 + x1) // 2, (y0 + y1) // 2
        sx, sy = max(((x, y) for y in range(my - look, my + look + 1) for x in range(mx - look, mx + look + 1) if case[y][x] != '.'), key=lambda p: lum(case[p[1]][p[0]]))   # a letter on the key is not the key
        if face:                                                               # the key's face is the color most cells round the middle have: light print on a dark key is not the key
            near = [(x, y) for y in range(max(y0, my - 3), min(y1, my + 4)) for x in range(max(x0, mx - 4), min(x1, mx + 5)) if case[y][x] != '.']; cnt = {}
            for (x, y) in near: cnt[case[y][x]] = cnt.get(case[y][x], 0) + 1
            if cnt:
                top = max(cnt, key=cnt.get); sx, sy = min(((x, y) for (x, y) in near if case[y][x] == top), key=lambda p: abs(p[0] - mx) + abs(p[1] - my))
        ref = lum(case[sy][sx]); cells, todo = {(sx, sy)}, [(sx, sy)]; rc = s.pal[case[sy][sx]]
        like = (lambda L: sum((a - b) ** 2 for a, b in zip(s.pal[L], rc)) <= color ** 2) if color else (lambda L: abs(lum(L) - ref) <= spread)
        while todo:
            x, y = todo.pop()
            for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1), (x + 1, y + 1), (x - 1, y - 1), (x + 1, y - 1), (x - 1, y + 1))[:4 if four else 8]:
                if x0 <= nx < x1 and y0 <= ny < y1 and (nx, ny) not in cells and case[ny][nx] != '.' and like(case[ny][nx]):
                    cells.add((nx, ny)); todo.append((nx, ny))
        top = {x: min(y for (cx, y) in cells if cx == x) for (x, _) in cells}
        def fn(g):
            for (x, y) in cells: g[y][x] = s.darker(g[y][x])
            if sink:
                for x, y in top.items():
                    if (x, y + 1) in cells: g[y][x] = case[y - 1][x] if case[y - 1][x] != '.' else g[y][x]
        fn.cells = cells; s.seen = getattr(s, 'seen', []) + [sorted(cells)]
        return fn
    def cap(s, case, box, depth=1, spread=26, look=1, color=0, four=True, dim=0.86, wide=False):
        """-> a movement: the key under the middle of the box goes DOWN: its face and its print move `depth` cells down inside the key's own
        outline, the rim above it shows its shade, the top light goes, and the face is a little darker. wide: the key is all the box's
        cells that are not dark (a key with print that the flood cannot cross)."""
        lum = lambda L: 0.3 * s.pal[L][0] + 0.59 * s.pal[L][1] + 0.11 * s.pal[L][2]
        x0, y0, x1, y1 = box
        if wide: cells = {(x, y) for y in range(y0, y1) for x in range(x0, x1) if case[y][x] != '.'}
        else: cells = set(s.key(case, box, spread, look, color, four=four, face=True).cells); s.seen.pop()
        rows = {}; cols = {}
        for x, y in cells: rows.setdefault(y, []).append(x); cols.setdefault(x, []).append(y)
        cells = {(x, y) for y, xs in rows.items() for x in range(min(xs), max(xs) + 1) if x in cols and min(cols[x]) <= y <= max(cols[x]) and case[y][x] != '.'}   # the print on the face goes with it
        face = sorted(lum(case[y][x]) for x, y in cells); mid = face[len(face) // 2]
        top = [(x, y) for (x, y) in cells if (x, y - 1) not in cells]; lit = sum(1 for (x, y) in top if lum(case[y][x]) > mid + 22) >= 0.6 * len(top)      # a light along the key's top edge; bright print up there is not one
        def fn(g):
            old = {(x, y): case[y][x] for (x, y) in cells}
            for (x, y) in cells:
                src = old.get((x, y - depth))
                if src is None:                                              # the rim's shade where the face left
                    up = case[y - 1][x] if (x, y - 1) not in cells else old[(x, y - 1)]
                    g[y][x] = up if up != '.' and lum(up) < mid - 30 else s.darker(old[(x, y)], 0.6)
                else:
                    L = src
                    if lit and lum(L) > mid + 22 and (x, y - depth - 1) not in cells: L = min((c for c in old.values() if abs(lum(c) - mid) < 8), key=lambda c: abs(lum(c) - mid), default=L)   # the top light goes
                    g[y][x] = s.darker(L, dim) if dim and lum(L) > 45 else L
        fn.cells = cells; s.seen = getattr(s, 'seen', []) + [sorted(cells)]
        return fn
    def lamp(s, case, box, hexa, name='light, on', sat=28, inner=False):
        """-> a movement: the colored cells in the box take the lit color."""
        on = s.get(hexa, name); x0, y0, x1, y1 = box
        edge = {case[y][x] for y in range(y0, y1) for x in range(x0, x1) if y in (y0, y1 - 1) or x in (x0, x1 - 1)} if inner else set()       # a light in a colored plate: the plate's own colors stay
        cells = [(x, y) for y in range(y0, y1) for x in range(x0, x1) if case[y][x] != '.' and case[y][x] not in edge and max(s.pal[case[y][x]]) - min(s.pal[case[y][x]]) >= sat]
        def fn(g):
            for (x, y) in cells: g[y][x] = on
        fn.cells = cells; s.seen = getattr(s, 'seen', []) + [sorted(cells)]
        return fn

def pad(d, T, a, b, c, light=None):
    """The usual play: (the light goes on,) a direction, a key twice, another key; the time that is left is rest."""
    if light:
        poses = {'on': [light], 'on-a': [light, a], 'on-b': [light, b], 'on-c': [light, c]}
        seq = [('on', 220), ('on-a', 240), ('on', 90), ('on-b', 110), ('on', 80), ('on-b', 110), ('on', 140), ('on-c', 220), ('on', 260)]
        if T > 2400: seq += [('on-a', 200), ('on', 100), ('on-c', 110), ('on', 80), ('on-c', 110), ('on', 200)]
    else:
        poses = {'play-a': [a], 'play-b': [b], 'play-c': [c]}
        seq = [('play-a', 240), ('rest', 90), ('play-b', 110), ('rest', 80), ('play-b', 110), ('rest', 140), ('play-c', 220)]
        if T > 2400: seq += [('rest', 200), ('play-a', 200), ('rest', 100), ('play-c', 110), ('rest', 80), ('play-c', 110)]
    tail(d, seq, poses)
