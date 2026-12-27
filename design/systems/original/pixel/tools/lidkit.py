#!/usr/bin/python3
"""A hinged disc lid over a bay, for the consoles that load a disc from the top.
The closed case and the open bay are two pictures on the same cells. The lid
is a plate with thickness that turns on its hinge line in the case's camera:
its top keeps the closed picture's own cells, its sides and underside are
shaded, it has the cell of outline round it, and it throws a shadow into the
bay. A disc lies on the spindle, drawn flat in the bay's own ellipse."""
import math, os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pm, px, regrid_lib as rl

class Lid:
    def __init__(s, d, cfg):
        s.d, s.c = d, cfg
        s.pal = px.load_palette(os.path.join(d, 'palette.txt'))
        s.case = px.load(os.path.join(d, 'case.txt')); s.bay = px.load(os.path.join(d, 'bay.txt')); s.N = len(s.case)
        ex, ey, ez = tuple(cfg['ex']), tuple(cfg['ey']), tuple(cfg['ez'])
        # depth and up are scaled together until the three axes are one parallel camera of equal lengths
        t = math.sqrt((ey[1] ** 2 + ez[1] ** 2 - ey[0] ** 2) / (ex[0] ** 2 - ex[1] ** 2))
        ey, ez = (ey[0] / t, ey[1] / t), (ez[0] / t, ez[1] / t)
        s.cam = pm.Cam(O=tuple(cfg['hinge']), ex=ex, ey=ey, ez=ez)
        s.light = pm.norm(tuple(cfg.get('light', (-0.5, 0.15, 0.85))))
        s.poly = [pm.unproject(s.cam, x, y)[:2] for x, y in cfg['outline']]      # the lid on its plane, hinge at the origin
        area = sum(s.poly[i][0] * s.poly[(i + 1) % len(s.poly)][1] - s.poly[(i + 1) % len(s.poly)][0] * s.poly[i][1] for i in range(len(s.poly)))
        if area < 0: s.poly = s.poly[::-1]                                       # counter-clockwise, seen from above
        s.T = cfg['thick']
        greys = sorted([L for L in s.pal if L.islower()], key=lambda L: sum(s.pal[L][:3]))
        s.shade = {L: greys[max(0, i - cfg.get('shadow_steps', 2))] for i, L in enumerate(greys)}
        plain = [L for L in greys if max(s.pal[L][:3]) - min(s.pal[L][:3]) < 36]     # a grey cell in the lid's shade stays grey: it does not take a light's color
        s.shade.update({L: plain[max(0, i - cfg.get('shadow_steps', 2))] for i, L in enumerate(plain)})
        s.shade.update({'1': '2', '2': '3', '3': '4', '4': '4'})
        cx = sum(p[0] for p in s.poly) / len(s.poly); cy = sum(p[1] for p in s.poly) / len(s.poly); s.mid = (cx, cy)
        # the lid's own cells in the closed picture, and its most common letter
        g = pm.render(s.faces(0.0), s.cam, s.light, s.N, s.N); cnt = {}
        for y, row in enumerate(g):
            for x, c in enumerate(row):
                if c and c[0] == 'lidtop' and s.case[y][x] != '.': cnt[s.case[y][x]] = cnt.get(s.case[y][x], 0) + 1
        s.body = max(cnt, key=cnt.get)
        s.keep = set(cfg.get('keep', '')) | {s.body}

    def faces(s, angle):
        P, T, c = s.poly, s.T, s.c; n = len(P); mx, my = s.mid; f = []
        side = pm.ramp([(0.55, c['side'][0]), (0.0, c['side'][1]), (-2, c['side'][2])])
        for i in range(n):
            a, b = P[i], P[(i + 1) % n]
            f.append(pm.Face([(mx, my, 0.0), (a[0], a[1], 0.0), (b[0], b[1], 0.0)], 'lidtop', s.c['side'][0]))
            f.append(pm.Face([(mx, my, -T), (b[0], b[1], -T), (a[0], a[1], -T)], 'lid', c['under'][0]))
            q = [(a[0], a[1], -T), (b[0], b[1], -T), (b[0], b[1], 0.0), (a[0], a[1], 0.0)]
            fc = pm.Face(q, 'lid', side)
            out = (a[0] + b[0]) / 2 - mx, (a[1] + b[1]) / 2 - my
            if fc.n[0] * out[0] + fc.n[1] * out[1] < 0: fc = pm.Face(q[::-1], 'lid', side)
            f.append(fc)
            k = c.get('inset', 0.84)        # the panel inside the rim, under the lid
            ia, ib = (mx + (a[0] - mx) * k, my + (a[1] - my) * k), (mx + (b[0] - mx) * k, my + (b[1] - my) * k)
            f.append(pm.Face([(mx, my, -T), (ib[0], ib[1], -T), (ia[0], ia[1], -T)], 'lid', c['under'][1], bias=0.004))
        for k0, k1, L in c.get('ribs', []):               # moulded rings under the lid: a band between two insets of the outline
            for i in range(n):
                a, b = P[i], P[(i + 1) % n]; I = lambda p, k: (mx + (p[0] - mx) * k, my + (p[1] - my) * k, -T)
                f.append(pm.Face([I(a, k1), I(b, k1), I(b, k0), I(a, k0)], 'lid', L, bias=0.006))
        hb = c.get('hinge_block')                         # the hinge's housing under the lid, at its back edge: it joins the open lid to the case
        if hb:
            f += pm.box(mx - hb['w'], -hb['d'], -T - hb['h'], mx + hb['w'], 0.0, -T, 'lid', pm.ramp([(0.55, hb['mat'][0]), (0.0, hb['mat'][1]), (-2, hb['mat'][2])]))
        return pm.xform(f, lambda p: pm.rot_x(p, angle)) if angle else f

    def shadowed(s, p, angle):
        q = pm.rot_x(p, -angle); l = pm.rot_x(s.light, -angle)
        if abs(l[2]) < 1e-6: return False
        t = (-s.T / 2 - q[2]) / l[2]
        if t <= 1e-6: return False
        x, y = q[0] + t * l[0], q[1] + t * l[1]; inside = False; P = s.poly
        for i in range(len(P)):
            (x1, y1), (x2, y2) = P[i], P[(i + 1) % len(P)]
            if (y1 > y) != (y2 > y) and x < x1 + (y - y1) * (x2 - x1) / (y2 - y1): inside = not inside
        return inside

    def pose(s, angle, spin=0.0):
        c = s.c
        N = s.N; closed = pm.render(s.faces(0.0), s.cam, s.light, N, N)
        # the bay shows where the closed lid and its outline were; the case is the case everywhere else
        res = [list(r) for r in s.case]
        for y in range(1, N - 1):
            for x in range(1, N - 1):
                if any(closed[y + dy][x + dx] is not None for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1))) and s.bay[y][x] != '.':
                    res[y][x] = s.bay[y][x]
        # the disc, flat in the bay's own ellipse
        dc = c.get('disc')
        if dc:
            (cx, cy), a, b = dc['at'], dc['a'], dc['b']; det = a[0] * b[1] - a[1] * b[0]; cells = set()
            for y in range(N):
                for x in range(N):
                    dx, dy = x + 0.5 - cx, y + 0.5 - cy
                    u, v = (dx * b[1] - dy * b[0]) / det, (a[0] * dy - a[1] * dx) / det; r = math.hypot(u, v)
                    if r > 1.0: continue
                    cells.add((x, y))
                    if r < dc.get('hole', 0.12): res[y][x] = dc.get('hub', res[y][x]); continue
                    ang = (math.atan2(v, u) - spin) % math.pi; w = dc.get('wedge', 0.34)
                    res[y][x] = '3' if r < 0.34 else ('1' if (ang < w / 2 or ang > math.pi - w / 2) else '2')
            for (x, y) in cells:
                for ddx, ddy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    if (x + ddx, y + ddy) not in cells and closed[y + ddy][x + ddx] is not None: res[y + ddy][x + ddx] = c['k']
        if angle <= 0.0: return [list(r) for r in s.case]
        grid = pm.render(s.faces(angle), s.cam, s.light, N, N)
        # the lid's shadow in the bay
        for y in range(N):
            for x in range(N):
                if closed[y][x] is None or res[y][x] == '.': continue
                p = pm.unproject(s.cam, x + 0.5, y + 0.5, -c.get('depth', 0.1))
                if s.shadowed(p, angle): res[y][x] = s.shade.get(res[y][x], res[y][x])
        flat = abs(math.sin(angle) * s.cam.v[1] * -1 - 0) if False else None
        # how much of the top's face the camera sees: its word is left out when it is seen flat
        nrm = pm.rot_x((0.0, 0.0, 1.0), angle); facing = pm.dot(nrm, s.cam.v) / max(1e-6, s.cam.v[2])
        lum = lambda L: 0.3 * s.pal[L][0] + 0.59 * s.pal[L][1] + 0.11 * s.pal[L][2]
        if c.get('say'): print('angle', round(math.degrees(angle)), 'facing', round(facing, 2))
        for y, row in enumerate(grid):
            for x, g in enumerate(row):
                if g is None: continue
                if g[0] == 'lidtop':
                    q = pm.rot_x(pm.point(s.cam, g[3], x + 0.5, y + 0.5), -angle)
                    sx, sy, _ = s.cam.proj((q[0], q[1], 0.0)); ix, iy = int(math.floor(sx)), int(math.floor(sy))
                    L = s.case[iy][ix] if 0 <= ix < N and 0 <= iy < N and closed[iy][ix] is not None and closed[iy][ix][0] == 'lidtop' else s.body
                    if L == '.' or L not in s.keep: L = s.body        # a moving lid shows no word: it would break up
                    elif facing < c.get('word_from', -9) and abs(lum(L) - lum(s.body)) > c.get('word_step', 30): L = s.body   # seen flat, its light marks go
                    res[y][x] = L
                else: res[y][x] = g[1]
        for y, row in enumerate(grid):
            for x, g in enumerate(row):
                if g is None: continue
                for ddx, ddy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + ddx, y + ddy
                    if grid[ny][nx] is None: res[ny][nx] = c['k'] if s.case[ny][nx] == '.' else c['line']
        return res

def make(d, cfg, key, name, description):
    lid = Lid(d, cfg); S = cfg.get('spin0', 0.5); A = cfg.get('open', 68)
    poses = {'closed': (0, S), 'pop': (A * 0.10, S), 'up1': (A * 0.35, S + 0.9), 'up2': (A * 0.67, S + 1.7), 'up3': (A * 0.91, S + 2.35),
             'over': (A * 1.06, S + 2.85), 'back': (A * 0.96, S + 3.2 - math.pi), 'open-a': (A, S + 3.42 - math.pi), 'open-b': (A, S + 3.56 - math.pi),
             'open': (A, S + 3.64 - math.pi), 'down1': (A * 0.94, S + 3.64 - math.pi), 'down2': (A * 0.78, S + 3.64 - math.pi),
             'down3': (A * 0.54, S + 3.64 - math.pi), 'down4': (A * 0.28, S + 3.64 - math.pi), 'down5': (A * 0.07, S + 3.64 - math.pi)}
    frames = [('closed', 1030), ('pop', 60), ('up1', 60), ('up2', 60), ('up3', 70), ('over', 90), ('back', 100), ('open-a', 120), ('open-b', 170),
              ('open', 1900), ('down1', 120), ('down2', 90), ('down3', 80), ('down4', 70), ('down5', 60), ('closed', 1920)]
    out = {n: lid.pose(math.radians(a), sp) for n, (a, sp) in poses.items()}
    if cfg.get('press'):                              # the open key goes down before the lid springs up
        g = [row[:] for row in lid.case]; cfg['press'](g); out['press'] = g
        frames[0] = ('closed', frames[0][1] - 130); frames.insert(1, ('press', 130))
    for fix in cfg.get('touch', []): fix(out)
    case = lid.case; xs, ys = [], []
    for g in out.values():
        for y in range(lid.N):
            for x in range(lid.N):
                if g[y][x] != case[y][x]: xs.append(x); ys.append(y)
    region = [min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1]
    os.makedirs(os.path.join(d, 'poses'), exist_ok=True)
    for f in os.listdir(os.path.join(d, 'poses')): os.remove(os.path.join(d, 'poses', f))
    for n, g in out.items():
        px.save(os.path.join(d, 'poses', n + '.txt'), [row[region[0]:region[0] + region[2]] for row in g[region[1]:region[1] + region[3]]])
    json.dump({'key': key, 'name': name, 'description': description, 'region': region, 'still': 'closed', 'frames': frames},
              open(os.path.join(d, 'scene.json'), 'w'), indent=1)
    print(key, 'region', region, 'poses', len(out), 'ms', sum(ms for _, ms in frames), 'lid body', lid.body)
    return lid
