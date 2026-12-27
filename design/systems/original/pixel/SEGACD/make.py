#!/usr/bin/python3
"""Sega CD (the first model, under the Genesis) on the fine grid: the drawing's own cells, and the tray's loop."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import px, traykit, fit, acts
LED, SAT = None, 40        # the access light's place on the case
if __name__ == '__main__':
    pal = fit.start(here, '1 #e4e7ee  disc, lit\n2 #bfc6d4  disc\n3 #949cb0  disc, shade\n')
    import polish
    px.save(os.path.join(here, 'case.txt'), polish.case(px.load(os.path.join(here, 'draft-case.txt')), here, 'SEGACD'))
    low = [L for L in pal if L.islower()]; N = lambda h: fit.near(pal, h, low)
    # the door is the part inside the outlined frame on the case; the tray is narrower than its door
    CFG = dict(door=(44, 151, 137, 167), slant=-0.4, rows=0.55, length=88.0, thick=6.0, tray_z=12.0, inset=14.0, door_thick=2.0, in_frame=True,
               door_ramp=[(0.7, N('#5d5e77')), (0.4, N('#484a61')), (0.1, N('#42424f')), (-2, N('#373742'))],
               disc_r=30.0, disc_at=34.0, top_letter=N('#5d5e77'), front_letter=N('#484a61'), side_letter=N('#373742'), well_letter=N('#42424f'), slot=N('#14171f'), k=N('#14171f'), line=N('#2b2e3c'))
    t = traykit.DoorTray(here, CFG)
    led = acts.Pal(here).lamp(t.case, LED, '#ff5a4a', 'access light, on', sat=SAT) if LED else None
    # the door: a slow start, a fall, its stop, a small bounce. The tray: a slow start, a run, two cells past its stop, back.
    P = {'closed': (0, 0), 'door1': (12, 0), 'door2': (38, 0), 'door3': (68, 0), 'flat': (90, 0), 'bounce': (82, 0),
         'out1': (90, 3), 'out2': (90, 8), 'out3': (90, 15), 'out4': (90, 23), 'out5': (90, 29), 'over': (90, 33), 'open': (90, 31), 'grip': (90, 30)}
    out = {n: t.pose(a, r) for n, (a, r) in P.items()}
    out['disc1'] = t.pose(90, 31, lift=3); out['disc2'] = t.pose(90, 31, lift=8, spin=0.9); out['disc3'] = t.pose(90, 31, lift=11, spin=1.5)     # the disc is changed: the new one comes down turned
    out['disc4'] = t.pose(90, 31, lift=6, spin=1.5); out['disc5'] = t.pose(90, 31, lift=1, spin=1.5); out['new'] = t.pose(90, 31, spin=1.5)
    for n, (a, r) in P.items():
        if r and n not in ('over', 'open'): out[n + 'b'] = t.pose(a, r, spin=1.5)        # the way in, with the new disc
    frames = [('closed', 800), ('door1', 90), ('door2', 60), ('door3', 60), ('flat', 70), ('bounce', 60), ('flat', 90),
              ('out1', 90), ('out2', 60), ('out3', 60), ('out4', 60), ('out5', 60), ('over', 80), ('open', 420),
              ('disc1', 80), ('disc2', 70), ('disc3', 260), ('disc4', 70), ('disc5', 60), ('new', 380),
              ('gripb', 110), ('out5b', 60), ('out4b', 60), ('out3b', 60), ('out2b', 60), ('out1b', 80), ('flat', 140),
              ('door3', 60), ('door2', 60), ('door1', 70)]
    same = {}                                            # two names of one picture: the first name stays
    for n in list(out):
        first = next(o for o in out if out[o] == out[n])
        if first != n: same[n] = first; del out[n]
    frames = [(same.get(n, n), ms) for n, ms in frames]
    rest = 6000 - sum(ms for _, ms in frames)
    while rest > 0: frames.append(('closed', min(rest, 1500))); rest -= min(rest, 1500)
    traykit.finish(here, t.case, out, frames, 'SEGACD', 'Sega CD', 'The door folds down to its stop, the tray comes out over it, the disc is changed, the tray goes back in and the door shuts; the access light reads the disc')
