#!/usr/bin/python3
"""Neo Geo CD on the fine grid: the drawing's own cells, the bay's own cells, and the lid's loop."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import px, lidkit, fit
OUT = [[96.0, 70.0], [188.6, 70.0], [186.0, 79.86], [182.0, 93.12], [178.88, 107.0], [175.84, 118.36], [172.34, 121.5], [163.0, 124.0], [157.14, 125.42], [103.72, 125.42], [94.88, 123.56], [88.92, 121.16], [82.66, 118.0], [84.88, 108.22], [88.62, 95.0], [91.56, 81.14]]
if __name__ == '__main__':
    pal = fit.start(here, '1 #e4e7ee  disc, lit\n2 #bfc6d4  disc\n3 #949cb0  disc, shade\n4 #6f7890  disc, deep shade\n')
    import polish
    px.save(os.path.join(here, 'case.txt'), polish.case(px.load(os.path.join(here, 'draft-case.txt')), here, 'NEOCD'))        # the clean case with its hand-set cells (touch.txt)
    px.save(os.path.join(here, 'bay.txt'), px.load(os.path.join(here, 'draft-bay.txt')))
    low = [L for L in pal if L.islower()]; N = lambda h: fit.near(pal, h, low)
    CFG = dict(hinge=(96.0, 70.0), ex=(92.07, 0.0), ey=(14.29, -55.12), ez=(0.0, -66.348),
               outline=[tuple(p) for p in OUT], thick=0.045, open=62, depth=0.12,
               side=(N('#61606d'), N('#444451'), N('#3d3e4d')), under=(N('#3d3e4d'), N('#2e3240')),
               line=N('#1d1f2c'), k=N('#0b0f19'), keep=''.join(pal), word_from=0.8,
               disc=dict(at=(141.0, 103.0), a=(30.0, 0.0), b=(6.4, -20.8), hub=N('#1d1f2c')))
    lidkit.make(here, CFG, 'NEOCD', 'Neo Geo CD', 'The lid lifts on its back hinge, the disc runs down; the lid is pushed shut')
