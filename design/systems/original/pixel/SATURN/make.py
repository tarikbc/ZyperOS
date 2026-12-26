#!/usr/bin/python3
"""Sega Saturn on the fine grid: the drawing's own cells, the bay's own cells, and the lid's loop."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import px, lidkit, fit
OUT = [[552,311],[831,311],[839,321],[900,321],[932,333],[948,349],[956,369],[956,389],[944,420],[924,462],[907,495],[884,520],[849,541],[810,555],[785,564],[598,564],[544,552],[505,542],[472,528],[452,512],[443,495],[443,460],[454,422],[471,385],[489,359],[510,339],[533,321]]
if __name__ == '__main__':
    pal = fit.start(here, '1 #e4e7ee  disc, lit\n2 #bfc6d4  disc\n3 #949cb0  disc, shade\n4 #6f7890  disc, deep shade\n5 #7cf06a  power light, on\n')
    import polish
    px.save(os.path.join(here, 'case.txt'), polish.case(px.load(os.path.join(here, 'draft-case.txt')), here, 'SATURN'))        # the clean case with its hand-set cells (touch.txt)
    bay = polish.majority(px.load(os.path.join(here, 'draft-bay.txt')), pal)        # the bay under the lid: no lone cells, and no cell of the board's green (the bay is in the lid's shade)
    lum = lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]; grey = [L for L in pal if L.islower() and max(pal[L][:3]) - min(pal[L][:3]) < 40]
    for row in bay:
        for x, L in enumerate(row):
            if L != '.' and pal[L][1] > pal[L][0] + 18 and pal[L][1] > pal[L][2] + 10: row[x] = min(grey, key=lambda o: abs(lum(pal[o]) - 0.7 * lum(pal[L])))
    px.save(os.path.join(here, 'bay.txt'), bay)
    low = [L for L in pal if L.islower()]; N = lambda h: fit.near(pal, h, low)
    CFG = dict(hinge=fit.P(552, 311), ex=fit.V(350, 12), ey=fit.V(80, -250), ez=fit.V(0, -325),
               outline=[fit.P(x, y) for x, y in OUT], thick=0.07, open=62, depth=0.12,
               side=(N('#6f6b78'), N('#4e4a54'), N('#3b3a44')), under=(N('#3b3a44'), N('#35343f')), line=N('#1e202f'), k=N('#0f111a'), keep=''.join(pal), word_from=0.8,
               disc=dict(at=fit.P(695, 440), a=(29.2, 1.0), b=(6.6, -20.4), hub=N('#2b2c38')))
    lidkit.make(here, CFG, 'SATURN', 'Sega Saturn', 'The lid springs up on its back hinge, the disc runs down; the lid is pushed shut')
