"""ScummVM, the shelf of point-and-click adventures: the drawing's own treasure map and compass, cell for cell.
The loop: the dotted way is drawn from its start to the cross, the cross is stamped, and the compass needle
swings to north (the drawing's own second needle), past it, back past its rest, and settles.
Run from pixel/:  /usr/bin/python3 SCUMMVM/make.py   then   ../../../tools/systemart-pixel.py SCUMMVM"""
import math, os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import keep
k = keep.Kept(here); case = k.g
PAPER = set('ABoFG')                                                   # the map's and the face's own tones
def group(g, x, y, ok, box):                                           # the cells joined to x, y that ok() takes, inside a box
    seen = {(x, y)}; st = [(x, y)]
    while st:
        cx, cy = st.pop()
        for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            n = (cx + i, cy + j)
            if n not in seen and box[0] <= n[0] <= box[2] and box[1] <= n[1] <= box[3] and ok(g[n[1]][n[0]]): seen.add(n); st.append(n)
    return seen
def paper_under(g, cells):                                             # what a mark covers: the paper beside it
    out = {}
    for (x, y) in cells:
        tones = [g[y + j][x + i] for d in (1, 2, 3, 4, 5) for i, j in ((d, 0), (-d, 0), (0, d), (0, -d)) if (x + i, y + j) not in cells and g[y + j][x + i] in 'ABo']
        out[(x, y)] = max(set(tones), key=tones.count) if tones else 'A'
    return out
# the way: its dots from the start to the cross (a cell of each)
DOTS = [(100, 154), (106, 150), (113, 148), (122, 149), (129, 153), (135, 156), (142, 157), (150, 155), (155, 151), (158, 145), (154, 138), (150, 132), (153, 126), (158, 122), (166, 120), (173, 120)]
dots = [group(case, x, y, lambda c: c in 'ab', (95, 115, 180, 160)) for x, y in DOTS]
for d in dots: assert 6 <= len(d) <= 24, len(d)
def rim(g, cells, times=1):                                            # a mark's soft edge: the cells beside it that are no paper and no fold
    for _ in range(times):
        cells |= {(x + i, y + j) for (x, y) in cells for i in (-1, 0, 1) for j in (-1, 0, 1) if g[y + j][x + i] not in PAPER and g[y + j][x + i] not in 'jkmn.'}
    return cells
dots = [rim(case, d, 2) for d in dots]
cross = set()
for y in range(104, 131):
    for x in range(176, 202):
        if case[y][x] in 'ENM': cross |= group(case, x, y, lambda c: c not in PAPER, (175, 103, 202, 131))
cross = rim(case, cross)
under_cross = paper_under(case, cross)
def way(g, n, cross_state):                                            # n dots drawn; the cross: 0 not yet, 1 as drawn, 2 stamped (a cell larger)
    for d in dots[n:]:
        for p, c in paper_under(case, d).items(): g[p[1]][p[0]] = c
    if cross_state == 0:
        for p, c in under_cross.items(): g[p[1]][p[0]] = c
    if cross_state == 2:
        red = {p for p in cross if case[p[1]][p[0]] in 'EN'}
        for (x, y) in cross: g[y][x] = 'E'
        for (x, y) in cross:
            for i in (-1, 0, 1):
                for j in (-1, 0, 1):
                    if (x + i, y + j) not in cross: g[y + j][x + i] = 'b'
# the compass: its needle on the hub
HUB = (61.5, 184.0); FACE = (40, 164, 86, 206)
needle = group(case, 70, 175, lambda c: c not in PAPER, FACE)           # needle, hub and their line
hub = {p: case[p[1]][p[0]] for p in needle if (p[0] + .5 - HUB[0]) ** 2 + (p[1] + .5 - HUB[1]) ** 2 <= 4.6 ** 2 and case[p[1]][p[0]] in 'DJpGHK'}
def swing(g, deg):                                                      # the needle at deg east of north, drawn in the drawing's own colors
    for (x, y) in needle: g[y][x] = 'B'
    a = math.radians(deg); ux, uy = math.sin(a), -math.cos(a)
    part = keep.blank()
    def half(sign, lit, shade):
        def test(x, y):
            u = ((x - HUB[0]) * ux + (y - HUB[1]) * uy) * sign; v = (x - HUB[0]) * -uy + (y - HUB[1]) * ux
            return 0 <= u <= 16.5 and abs(v) <= 4.6 * (1 - u / 17.0)
        keep.where(part, test, lit)
        keep.where(part, lambda x, y: test(x, y) and ((x - HUB[0]) * -uy + (y - HUB[1]) * ux) * sign > 0.4, shade)
    half(-1, 'k', 'j'); half(1, 'E', 'N')
    keep.outline(part, 'b')
    for y in range(256):
        for x in range(256):
            if part[y][x] != '.': g[y][x] = part[y][x]
    for (x, y), c in hub.items(): g[y][x] = c
    for (x, y) in hub:
        for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            if (x + i, y + j) not in hub and g[y + j][x + i] in 'EN' + 'kj': g[y + j][x + i] = 'b'
north = [list(l.rstrip('\n')) for l in open(os.path.join(here, 'bare-north.txt')) if l.strip()]   # the drawing's own needle at north: 25 x 33 cells at 50, 168
def scene(n, cross_state, needle_at):
    g = keep.copy(case); way(g, n, cross_state)
    if needle_at == 'north':
        for j, row in enumerate(north):
            for i, c in enumerate(row): g[168 + j][50 + i] = c
    elif needle_at is not None: swing(g, needle_at)
    return g
ALL = len(dots)
loop = [('rest', (ALL, 1, None), 1300), ('w0', (0, 0, None), 180), ('w3', (3, 0, None), 90), ('w6', (6, 0, None), 90), ('w9', (9, 0, None), 90), ('w12', (12, 0, None), 90), ('w16', (ALL, 0, None), 110),
        ('stamp', (ALL, 2, None), 90), ('n1', (ALL, 1, 20), 70), ('north', (ALL, 1, 'north'), 80), ('n2', (ALL, 1, -16), 100), ('north', (ALL, 1, 'north'), 70), ('n1', (ALL, 1, 20), 60), ('n3', (ALL, 1, 54), 100)]
poses = {}
for n, st, _ in loop: poses.setdefault(n, scene(*st))
box = (40, 103, 203, 207)
if __name__ == '__main__':
    keep.write(k, 'SCUMMVM', 'ScummVM', 'On a torn treasure map the dotted way is drawn from its start to the cross and the cross is stamped; the compass needle swings to north, past it, back past its rest, and settles',
               case, poses, box, 'rest', [(n, ms) for n, _, ms in loop])
    print('SCUMMVM', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms', 'needle', len(needle), 'hub', len(hub), 'cross', len(cross))
    if '--view' in sys.argv:
        for n in ('rest', 'w6', 'stamp', 'n1', 'north', 'n2', 'n3'): keep.view(k, poses[n], os.path.join(here, '..', '.work', 'sc-%s.png' % n), (26, 80, 215, 224), 3)
