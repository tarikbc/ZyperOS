#!/usr/bin/python3
"""MSX2 on the fine grid. The case is the old drawing's own cells, with the slot cover shut as it is drawn.
The cover is new as a moving part: a thin lid from a small model, hinged on its rear edge (as the old picture opened it).
It falls shut when the cartridge is out and is lifted before the cartridge goes in."""
import os, sys, math
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools')); sys.path.insert(0, os.path.join(here, '..'))
import px, pm, traykit, carts2
HINGE, W, D = (159.0, 91.0), 57.0, 11.0           # the cover's rear edge (left end), its width and its depth in cells
OPEN = 78
def lid(deg):
    a = math.radians(deg)
    f = pm.box(0.0, -D, -1.0, W, 0.0, 0.0, 'lid', None)
    f[0].mat, f[1].mat = 'd', 'c'                 # the top as the case has it; the underside
    for k in f[2:]: k.mat = 'f'
    return pm.xform(f, lambda p: pm.rot_x(p, a))
def picture(shut, cart, deg, a, extra=0, lamp=None):
    """The case with the cover at deg degrees and the cartridge at a (1 = home, 0 = up, None = no cartridge)."""
    res = [row[:] for row in shut]
    if deg > 0:
        for y in range(91, 102):
            for x in range(159, 215): res[y][x] = 'a'                               # the open slot
        for x in range(166, 208): res[95][x] = res[96][x] = 'b'                     # its connector
        cam = pm.Cam(O=HINGE, ex=(1.0, 0.0), ey=(0.1, -1.0), ez=(0.0, -1.25))
        grid = pm.render(lid(deg), cam, pm.norm((-0.3, -0.5, 0.81)), 256, 256)
        cells = {(x, y) for y in range(256) for x in range(256) if grid[y][x]}
        for (x, y) in cells: res[y][x] = grid[y][x][1]
        for (x, y) in cells:
            for dx, dy in ((1, 0), (-1, 0), (0, -1)):
                if (x + dx, y + dy) not in cells and y + dy < 91: res[y + dy][x + dx] = 'k'   # its line where it stands free
    if a is not None:
        m = carts2.M['MSX2']; k = 256 / 1254; oy = int(round(m['travel'][1] * k * a)) - extra
        bx, by, bw, bh = carts2.BOUNDS['MSX2']; lip = m['lip'][0][1] * k
        for x, y, L in cart:
            Y = y + oy
            if bx * k <= x + 0.5 < (bx + bw) * k and by * k <= Y + 0.5 < lip and 0 <= Y: res[Y][x] = L
    return res
if __name__ == '__main__':
    m = dict(carts2.M['MSX2']); m.pop('mode'); shut, cart, letters = carts2.layers('MSX2', m)
    with open(os.path.join(here, 'palette.txt'), 'w') as f:
        for c, L in sorted(letters.items(), key=lambda kv: kv[1].swapcase()): f.write(f'{L} #{c[0]:02x}{c[1]:02x}{c[2]:02x}\n')
    import polish
    shut = polish.case(shut, here, 'MSX2')                # the clean case with its hand-set cells (touch.txt)
    cart = [(x, y, cart[y][x]) for y in range(256) for x in range(256) if cart[y][x] != '.']
    import motion
    k = 256 / 1254; T = int(round(m['travel'][1] * k)); clear = max(y for _, y, _ in cart) + T - int(m['lip'][0][1] * k) + 1      # the lift at which the cartridge's foot is out of the slot
    L = clear + 16; Pl = lambda v, deg: picture(shut, cart, deg, 1.0, v)                                                         # v cells above home, the cover at deg degrees
    # the cartridge holds the cover open. Pulled out, the cover springs shut behind it and bounces once; put back, the cartridge's foot pushes the cover open
    seq = [(v, OPEN, ms) for v, ms in motion.pull(L, 5)]; i = next(n for n, f in enumerate(seq) if f[0] >= clear)
    fall = [46, 14, 0, 7, 0]
    for n in range(i + 1, len(seq)): seq[n] = (seq[n][0], fall.pop(0) if fall else 0, seq[n][2])
    seq += [(L, deg, 60) for deg in fall] + [(v, 0, ms) for v, ms in motion.hold(L, 600)]
    seq += [(v, OPEN if v < clear + 2 else 58 if v < clear + 7 else 24 if v < clear + 12 else 0, ms) for v, ms in motion.push(L, 5)]
    out = {'seated': Pl(0, OPEN)}; frames = [('seated', 1000)]
    for v, deg, ms in seq:
        g = Pl(v, deg); n = next((o for o in out if out[o] == g), None) or ('deep' if v < 0 else 'l%d-%d' % (v, deg))
        out[n] = g; frames.append((n, ms))
    left = 6000 - sum(ms for _, ms in frames)
    while left > 0: frames.append(('seated', min(left, 1500))); left -= min(left, 1500)
    print('MSX2 clear', clear, 'hover', L, [(v, deg) for v, deg, _ in seq])
    px.save(os.path.join(here, 'case.txt'), out['seated'])
    traykit.finish(here, out['seated'], out, frames, 'MSX2', 'MSX2', 'The cartridge is pulled out and the slot cover springs shut behind it; put back, the cartridge pushes the cover open and is seated', still='seated')
