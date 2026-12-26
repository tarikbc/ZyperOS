#!/usr/bin/python3
"""A front disc tray, for the consoles whose tray comes out of the front.
The tray's front panel is the case's own cells, moved whole cells along the
case's depth (toward the viewer: down, and left or right as the case is
drawn). Behind it comes the tray: a thin box with a disc lying in it, drawn
from a small model in the same camera and cut where it is still inside the
case. The slot it left is dark."""
import math, os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pm, px

class Tray:
    def __init__(s, d, cfg):
        s.d, s.c = d, cfg
        s.case = px.load(os.path.join(d, 'case.txt'))
        s.light = pm.norm((-0.3, -0.5, 0.81))

    def pose(s, r, spin=0.6, touch=None, lift=0.0):
        c = s.c; res = [list(row) for row in s.case]
        if touch: touch(res)
        if r <= 0: return res
        x0, y0, x1, y1 = c['panel']; sl = c['slant']; ry = c['rows']       # cells right a row toward the viewer; rows a unit
        dx, dy = int(round(sl * r)), r
        for y in range(y0, y1):                                             # the slot it left
            for x in range(x0, x1): res[y][x] = c['slot']
        cam = pm.Cam(O=(x0 + dx, y0 + dy + c.get('top', 1)), ex=(1.0, 0.0), ey=(-sl * ry, -ry), ez=(0.0, -1.0))
        W = x1 - x0; out = r / ry; L = c['length']; ins = c.get('inset', 1.0); zt = 0.0; zb = -c.get('thick', 3.0)
        body = pm.ramp([(0.66, c['top_letter']), (0.25, c['front_letter']), (-2, c['side_letter'])])
        f = pm.box(ins, 0.0, zb, W - ins, L, zt, 'tray', body)
        cx, cy, R = W / 2, c.get('disc_at', L * 0.5), c['disc_r']
        f += pm.disc(R + 1.2, zt, 'tray', c['well_letter'], cx=cx, cy=cy, bias=0.002)
        zd = zt + lift
        if lift > 0: f += pm.disc(R * (1.0 - min(lift, 12.0) / 40.0), zt, 'tray', c.get('shade_letter', c['side_letter']), cx=cx + lift * 0.25, cy=cy, bias=0.003)      # the disc's shadow in the well
        f += pm.disc(R, zd, 'disc', '2', r0=R * 0.12, cx=cx, cy=cy, bias=0.004)
        f += pm.disc(R * 0.34, zd, 'disc', '3', r0=R * 0.12, cx=cx, cy=cy, bias=0.006)
        for a0 in (spin, spin + math.pi):
            n = 6; wdt = 0.34
            for k in range(n):
                a, b = a0 - wdt / 2 + wdt * k / n, a0 - wdt / 2 + wdt * (k + 1) / n
                f += pm.poly([(cx + R * 0.36 * math.cos(a), cy + R * 0.36 * math.sin(a)), (cx + R * 0.98 * math.cos(a), cy + R * 0.98 * math.sin(a)),
                              (cx + R * 0.98 * math.cos(b), cy + R * 0.98 * math.sin(b)), (cx + R * 0.36 * math.cos(b), cy + R * 0.36 * math.sin(b))], zd, 'disc', '1', bias=0.006)
        f = pm.clip(f, 1, out)                                              # what is still inside the case does not show
        N = len(s.case); grid = pm.render(f, cam, s.light, N, N)
        for y, row in enumerate(grid):
            for x, g in enumerate(row):
                if g: res[y][x] = g[1]
        for y, row in enumerate(grid):                                      # the cell round the tray; the disc's own line
            for x, g in enumerate(row):
                if g is None: continue
                for ddx, ddy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    o = grid[y + ddy][x + ddx]
                    if o is None and not (y0 <= y + ddy < y1 and x0 <= x + ddx < x1 and ddy == -1):
                        res[y + ddy][x + ddx] = c['k'] if s.case[y + ddy][x + ddx] == '.' else c['line']
                    elif o is not None and g[0] == 'disc' and o[0] != 'disc': res[y + ddy][x + ddx] = c['line']
        for y in range(y0, y1):                                             # the panel, whole, in front
            for x in range(x0, x1):
                src = s.case[y][x]
                if touch:
                    t = [list(row) for row in s.case]; touch(t); src = t[y][x]
                res[y + dy][x + dx] = src
        if c.get('own_line'): return res                                    # the panel is the tray's head alone, with its own line round it
        for x in range(x0, x1):                                             # a dark cell under the panel where it hangs free
            if 0 <= y1 + dy < len(res) and res[y1 + dy][x + dx] != '.': res[y1 + dy][x + dx] = c['line'] if s.case[y1 + dy][x + dx] != '.' else c['k']
            elif 0 <= y1 + dy < len(res): res[y1 + dy][x + dx] = c['k']
        for y in range(y0, y1 + 1):
            for xx in (x0 + dx - 1, x1 + dx):
                res[y + dy][xx] = c['k'] if s.case[y + dy][xx] == '.' else c['line']
        return res

def make(d, cfg, key, name, description):
    """The tray starts slowly, runs, passes its stop by a row and comes back; the disc is changed; the tray is pushed and goes in."""
    tray = Tray(d, cfg); R = cfg['travel']; led = cfg.get('led'); new = 1.5
    steps = cfg.get('steps') or [max(1, round(R * f)) for f in (0.06, 0.2, 0.45, 0.72, 0.92)]
    poses = {'closed': 0}
    for i, r in enumerate(steps): poses[f'out{i + 1}'] = r
    poses['over'] = R + 1; poses['open'] = R; poses['grip'] = R - 1
    out = {n: tray.pose(r) for n, r in poses.items()}
    for n, (lift, spin) in {'disc1': (3, 0.6), 'disc2': (8, 0.9), 'disc3': (11, new), 'disc4': (6, new), 'disc5': (1, new), 'new': (0, new)}.items(): out[n] = tray.pose(R, spin=spin, lift=lift)
    for n in [f'out{i + 1}' for i in range(len(steps))] + ['grip']: out[n + 'b'] = tray.pose(poses[n], spin=new)       # the way in, with the new disc
    go = [(f'out{i + 1}', ms) for i, ms in zip(range(len(steps)), (100, 70, 60, 60, 70))]
    frames = [('closed', 900)] + go + [('over', 80), ('open', 460), ('disc1', 80), ('disc2', 70), ('disc3', 260), ('disc4', 70), ('disc5', 60), ('new', 400), ('gripb', 110)]
    frames += [(f'out{i + 1}b', ms) for i, ms in zip(reversed(range(len(steps))), (60, 60, 60, 70, 90))]
    if led:
        out['read'] = tray.pose(0, touch=led)
        frames += [('closed', 200), ('read', 90), ('closed', 70), ('read', 90), ('closed', 110), ('read', 320)]
    same = {}                                            # two names of one picture: the first name stays
    for n in list(out):
        first = next(o for o in out if out[o] == out[n])
        if first != n: same[n] = first; del out[n]
    frames = [(same.get(n, n), ms) for n, ms in frames]
    rest = 6000 - sum(ms for _, ms in frames)
    while rest > 0: frames.append(('closed', min(rest, 1500))); rest -= min(rest, 1500)
    case = tray.case; xs, ys = [], []
    for g in out.values():
        for y in range(len(case)):
            for x in range(len(case)):
                if g[y][x] != case[y][x]: xs.append(x); ys.append(y)
    region = [min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1]
    os.makedirs(os.path.join(d, 'poses'), exist_ok=True)
    for fn in os.listdir(os.path.join(d, 'poses')): os.remove(os.path.join(d, 'poses', fn))
    for n, g in out.items():
        px.save(os.path.join(d, 'poses', n + '.txt'), [row[region[0]:region[0] + region[2]] for row in g[region[1]:region[1] + region[3]]])
    json.dump({'key': key, 'name': name, 'description': description, 'region': region, 'still': 'closed', 'frames': frames},
              open(os.path.join(d, 'scene.json'), 'w'), indent=1)
    print(key, 'region', region, 'poses', len(out), 'ms', sum(ms for _, ms in frames))

def finish(d, case, out, frames, key, name, description, still='closed', ms=6000):
    """Write the poses (the cells of the region that changes) and the scene."""
    xs, ys = [], []
    for g in out.values():
        for y in range(len(case)):
            for x in range(len(case)):
                if g[y][x] != case[y][x]: xs.append(x); ys.append(y)
    region = [min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1]
    os.makedirs(os.path.join(d, 'poses'), exist_ok=True)
    for fn in os.listdir(os.path.join(d, 'poses')): os.remove(os.path.join(d, 'poses', fn))
    for n, g in out.items():
        px.save(os.path.join(d, 'poses', n + '.txt'), [row[region[0]:region[0] + region[2]] for row in g[region[1]:region[1] + region[3]]])
    assert sum(t for _, t in frames) == ms, sum(t for _, t in frames)
    json.dump({'key': key, 'name': name, 'description': description, 'region': region, 'still': still, 'frames': frames},
              open(os.path.join(d, 'scene.json'), 'w'), indent=1)
    print(key, 'region', region, 'poses', len(out), 'ms', sum(t for _, t in frames))

class DoorTray:
    """A tray behind a door that folds down: the door is hinged on its bottom
    edge and lies flat toward the viewer; the tray then comes out over it,
    with its own plain front. The model's origin is the hinge's left end."""
    def __init__(s, d, cfg):
        s.d, s.c = d, cfg
        s.case = px.load(os.path.join(d, 'case.txt'))
        s.light = pm.norm((-0.3, -0.5, 0.81))

    def pose(s, theta, r, touch=None, spin=0.6, lift=0.0):
        """theta: the door's angle (90 = flat). r: the tray's way out, in rows. lift: the disc above its well, in cells."""
        c = s.c; res = [list(row) for row in s.case]
        if touch: touch(res)
        if theta <= 0 and r <= 0: return res
        x0, y0, x1, y1 = c['door']; sl = c['slant']; ry = c['rows']; W, H = x1 - x0, y1 - y0
        for y in range(y0, y1):                                             # the opening
            for x in range(x0, x1): res[y][x] = c['slot']
        cam = pm.Cam(O=(x0, y1), ex=(1.0, 0.0), ey=(-sl * ry, -ry), ez=(0.0, -1.0))
        a = -math.radians(theta)
        dmat = pm.ramp(c['door_ramp'])
        f = pm.xform(pm.box(0.0, 0.0, 0.0, W, c.get('door_thick', 1.0), H, 'door', dmat), lambda p: pm.rot_x(p, a))
        if r > 0:
            out = r / ry; L = c['length']; ins = c.get('inset', 2.0); zt = c['tray_z']; zb = zt - c.get('thick', 3.0)
            body = pm.ramp([(0.66, c['top_letter']), (0.25, c['front_letter']), (-2, c['side_letter'])])
            t = pm.box(ins, -out, zb, W - ins, L - out, zt, 'tray', body)
            cx, cy, R = W / 2, -out + c['disc_at'], c['disc_r']
            t += pm.disc(R + 1.2, zt, 'tray', c['well_letter'], cx=cx, cy=cy, bias=0.002)
            zd = zt + lift
            if lift > 0: t += pm.disc(R * (1.0 - min(lift, 12.0) / 40.0), zt, 'tray', c.get('shade_letter', c['side_letter']), cx=cx + lift * 0.25, cy=cy, bias=0.003)      # the disc's shadow in the well: smaller as the disc rises
            t += pm.disc(R, zd, 'disc', '2', r0=R * 0.12, cx=cx, cy=cy, bias=0.004)
            t += pm.disc(R * 0.34, zd, 'disc', '3', r0=R * 0.12, cx=cx, cy=cy, bias=0.006)
            for a0 in (spin, spin + math.pi):
                n = 6; wdt = 0.34
                for k in range(n):
                    p, q = a0 - wdt / 2 + wdt * k / n, a0 - wdt / 2 + wdt * (k + 1) / n
                    t += pm.poly([(cx + R * 0.36 * math.cos(p), cy + R * 0.36 * math.sin(p)), (cx + R * 0.98 * math.cos(p), cy + R * 0.98 * math.sin(p)),
                                  (cx + R * 0.98 * math.cos(q), cy + R * 0.98 * math.sin(q)), (cx + R * 0.36 * math.cos(q), cy + R * 0.36 * math.sin(q))], zd, 'disc', '1', bias=0.006)
            f += pm.clip(t, 1, 0.0)                                         # what is still inside the case does not show
        N = len(s.case); grid = pm.render(f, cam, s.light, N, N)
        inside = lambda x, y: y0 <= y < y1 and x0 <= x < x1
        if c.get('in_frame'):                                               # no part goes past the frame's two sides: the door is as wide as its frame, also when it lies flat
            for row in grid:
                for x in range(len(row)):
                    if row[x] is not None and not x0 <= x < x1: row[x] = None
        for y, row in enumerate(grid):
            for x, g in enumerate(row):
                if g: res[y][x] = g[1]
        hgt = int(round(H * (math.cos(-a) - ry * math.sin(-a))))            # the door's outer face, as high as the camera still sees it: its own print goes with it, in whole rows
        if hgt >= 3:
            lean = sl * ry * H * math.sin(-a)
            for j in range(hgt):
                sy = y0 + min(H - 1, int((j + 0.5) * H / hgt)); dy = y1 - hgt + j; dx = int(round(lean * (hgt - 1 - j) / max(1, hgt - 1)))
                for x in range(x0, x1):
                    X = x + dx
                    if 0 <= X < N and grid[dy][X] is not None and grid[dy][X][0] == 'door': res[dy][X] = s.case[sy][x]
        for y, row in enumerate(grid):                                      # the cell round the parts
            for x, g in enumerate(row):
                if g is None: continue
                for ddx, ddy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    o = grid[y + ddy][x + ddx]
                    if o is None:
                        if not inside(x + ddx, y + ddy): res[y + ddy][x + ddx] = c['k'] if s.case[y + ddy][x + ddx] == '.' else c['line']
                    elif o[0] != g[0] and o[2] < g[2] and not (g[0] == 'disc' and o[0] == 'tray'): res[y + ddy][x + ddx] = c['line']
                    elif g[0] == 'disc' and o[0] == 'tray': res[y + ddy][x + ddx] = c['line']
        return res
