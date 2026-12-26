#!/usr/bin/python3
"""PC Engine (the TurboGrafx-16 case) on the fine grid. The case is the old drawing's own cells with an empty card bay.
The card is new: a thin slab from a small model in the bay's own view (across = the slot's line, depth = the ribs' lean),
so its edges are straight, it has its outline, and it lies on the bay's floor and slides on it."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools')); sys.path.insert(0, os.path.join(here, '..'))
import px, pm, traykit
W, L, T = 32.0, 38.0, 1.0            # the card in cells: across, long, thick
AT = (155.0, 125.0)                  # where the card's top face leaves the slot, left end
LEAN = 0.40                          # cells left a row toward the viewer (the ribs' lean)
SEAT = 14                            # rows of the card that stay outside when it is home
BODY, EDGE, SIDE, LINE, DARK = 'r', 'o', 'm', 'a', 'b'
def card(out):
    """The card with `out` rows outside the slot -> faces (y = 0 is the slot's mouth, the viewer is at -y)."""
    y0 = -float(out); P = lambda x, v: (x, y0 + v)          # v = along the card from its near end
    f = pm.box(0.0, y0, 0.0, W, y0 + L, T, 'card', pm.ramp([(0.66, BODY), (0.2, EDGE), (-2, SIDE)]))
    def patch(x0, v0, x1, v1, L_, b): return pm.poly([P(x0, v0), P(x1, v0), P(x1, v1), P(x0, v1)], T, 'card', L_, bias=b)
    f += patch(0.0, L - 11.0, W, L, DARK, 0.002)                                   # the dark band at the contact end
    for i in range(8): f += patch(1.5 + 4 * i, L - 5.0, 3.5 + 4 * i, L - 0.6, 'D', 0.004)   # the gold contacts
    f += patch(7.0, 3.0, 25.0, 8.0, DARK, 0.002); f += patch(8.0, 4.0, 24.0, 7.0, 'C', 0.004)  # the name tag
    for i in range(5): f += patch(9.5 + 3 * i, 5.0, 11.0 + 3 * i, 6.0, 'F', 0.006)             # its print
    f += patch(0.0, 0.0, 1.0, L - 11.0, 's', 0.002)                                # the lit left edge
    return pm.clip(f, 1, 0.0)
def pose(case, out, floor):
    cam = pm.Cam(O=(AT[0], AT[1] + T), ex=(1.0, 0.0), ey=(LEAN, -1.0), ez=(0.0, -1.0))
    grid = pm.render(card(out), cam, pm.norm((-0.3, -0.5, 0.81)), 256, 256); res = [row[:] for row in case]
    cells = {(x, y) for y in range(256) for x in range(256) if grid[y][x]}
    ring = {(x + dx, y + dy) for (x, y) in cells for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))} - cells
    for (x, y) in cells | ring:                                                   # the card's shade on the bay's floor
        for sx, sy in ((x + 1, y + 1), (x + 1, y + 2), (x + 2, y + 2)):
            if (sx, sy) in floor and (sx, sy) not in cells | ring: res[sy][sx] = DARK
    for (x, y) in cells: res[y][x] = grid[y][x][1]
    for (x, y) in ring: res[y][x] = LINE
    return res
if __name__ == '__main__':
    import polish
    case = polish.case(px.load(os.path.join(here, 'bare.txt')), here, 'PCE')
    floor = {(x, y) for y in range(127, 147) for x in range(140, 190) if case[y][x] in 'cdefh' and 152 - LEAN * (y - 127) <= x <= 187 - LEAN * (y - 127)}
    import motion                                        # gripped, a slow start, past its top and back, held alive, down to the connector, pushed one cell too deep
    L = 27; path = motion.pull(L, 4) + motion.hold(L, 700) + motion.push(L, 4); name = lambda v: 'seated' if v == 0 else 'deep' if v < 0 else 'l%d' % v
    out = {'seated': pose(case, SEAT, floor)}; frames = [('seated', 1000)]
    for v, ms in path:
        r = SEAT + v
        if name(v) not in out: out[name(v)] = pose(case, r, floor)
        frames.append((name(v), ms))
    left = 6000 - sum(ms for _, ms in frames)
    while left > 0: frames.append(('seated', min(left, 1500))); left -= min(left, 1500)
    px.save(os.path.join(here, 'case.txt'), out['seated'])
    traykit.finish(here, out['seated'], out, frames, 'PCE', 'PC Engine', 'The card is pulled out of the front slot, put back and pushed home; the power switch locks it', still='seated')
