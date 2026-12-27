#!/usr/bin/python3
"""Virtual Boy on the fine grid. The case is the old drawing's own cells. The Game Pak is new: a slab from a small model
that lies flat, label up, and slides straight into the slot under the visor (the edge under the dark block), with its own outline."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools')); sys.path.insert(0, os.path.join(here, '..'))
import px, pm, traykit
W, L, T = 36.0, 22.0, 3.0            # the Pak in cells: across, long, thick
AT = (101.0, 113.0)                  # where its top face leaves the slot, left end
LEAN = 0.49                          # cells left a row toward the viewer
SEAT = 5
def pak(out):
    y0 = -float(out); P = lambda x, v: (x, y0 + v)
    f = pm.box(0.0, y0, 0.0, W, y0 + L, T, 'pak', pm.ramp([(0.66, 'm'), (0.2, 'j'), (-2, 'h')]))
    def patch(x0, v0, x1, v1, L_, b): return pm.poly([P(x0, v0), P(x1, v0), P(x1, v1), P(x0, v1)], T, 'pak', L_, bias=b)
    f += patch(3.0, 2.0, W - 3.0, L - 5.0, 'D', 0.002); f += patch(4.0, 3.0, W - 4.0, L - 6.0, 'A', 0.004)     # the label
    for i in range(5): f += patch(6.0 + 3 * i, L - 9.0, 8.0 + 3 * i, L - 8.0, 't', 0.006)                       # its print
    for i in range(8): f += patch(4.0 + 3.6 * i, L - 3.0, 6.0 + 3.6 * i, L - 0.5, 'r', 0.004)                   # the contacts
    f += patch(0.0, 0.0, 1.0, L, 'N', 0.002)                                                                    # the lit left edge
    f += [pm.Face([(4.0, y0, 1.0), (W - 4.0, y0, 1.0), (W - 4.0, y0, 2.0), (4.0, y0, 2.0)], 'pak', 'f', bias=0.004)]   # the grip's groove
    return pm.clip(f, 1, 0.0)
def pose(case, out):
    cam = pm.Cam(O=(AT[0], AT[1] + T), ex=(1.0, 0.0), ey=(LEAN, -1.0), ez=(0.0, -1.0))
    grid = pm.render(pak(out), cam, pm.norm((-0.3, -0.5, 0.81)), 256, 256); res = [row[:] for row in case]
    cells = {(x, y) for y in range(256) for x in range(256) if grid[y][x]}
    ring = {(x + dx, y + dy) for (x, y) in cells for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))} - cells
    for (x, y) in cells: res[y][x] = grid[y][x][1]
    for (x, y) in ring:
        if y > AT[1]: res[y][x] = 'a'
    return res
if __name__ == '__main__':
    import polish
    case = polish.case(px.load(os.path.join(here, 'bare.txt')), here, 'VB')
    import motion                                        # gripped, a slow start, past its top and back, held alive, down to the connector, pushed one cell too deep
    L = 19; path = motion.pull(L, 4) + motion.hold(L, 700) + motion.push(L, 4); name = lambda v: 'seated' if v == 0 else 'deep' if v < 0 else 'l%d' % v
    out = {'seated': pose(case, SEAT)}; frames = [('seated', 1000)]
    for v, ms in path:
        r = SEAT + v
        if name(v) not in out: out[name(v)] = pose(case, r)
        frames.append((name(v), ms))
    left = 6000 - sum(ms for _, ms in frames)
    while left > 0: frames.append(('seated', min(left, 1500))); left -= min(left, 1500)
    px.save(os.path.join(here, 'case.txt'), out['seated'])
    traykit.finish(here, out['seated'], out, frames, 'VB', 'Virtual Boy', 'The Game Pak is pulled out of the slot under the visor, put back and pushed home; the power switch on the controller', still='seated')
