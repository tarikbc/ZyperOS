#!/usr/bin/python3
"""PlayStation on the fine grid: the drawing's own cells, the bay's own cells, and the lid's loop."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import px, lidkit, fit, acts
K = 256 / 1448; OFF = (0, (256 - 1086 * K) / 2)          # the drawing is 1448 x 1086: it sits in the middle of the cell
LID = [[529,420],[540,365],[570,327],[620,286],[676,254],[730,234],[776,222],[918,220],[965,237],[1003,268],[1042,310],[1064,355],
       [1066,406],[1045,453],[1006,491],[951,524],[894,546],[817,559],[744,556],[675,541],[615,518],[570,484],[542,453]]
if __name__ == '__main__':
    pal = fit.start(here, '1 #e4e7ee  disc, lit\n2 #bfc6d4  disc\n3 #949cb0  disc, shade\n4 #6f7890  disc, deep shade\n')
    for n in ('case', 'bay'): px.save(os.path.join(here, n + '.txt'), px.load(os.path.join(here, f'draft-{n}.txt')))
    low = [L for L in pal if L.islower()]; N = lambda h: fit.near(pal, h, low)
    CFG = dict(hinge=fit.P(894, 222, K, OFF), ex=fit.V(270, 15, K), ey=fit.V(94, -168, K), ez=fit.V(0, -230, K),
               outline=[fit.P(x, y, K, OFF) for x, y in LID], thick=0.07, open=69, depth=0.12,
               side=(N('#b9b5bc'), N('#8d8d99'), N('#777782')), under=(N('#777782'), N('#a6a2aa')), line=N('#393b48'), k=N('#15171f'), keep=''.join(pal), word_from=0.8,
               ribs=[(0.66, 0.60, N('#8d8d99')), (0.30, 0.25, N('#8d8d99'))],
               hinge_block=dict(w=0.30, d=0.14, h=0.07, mat=(N('#b9b5bc'), N('#8d8d99'), N('#777782'))),
               disc=dict(at=fit.P(800, 404, K, OFF), a=fit.V(222, 12, K), b=fit.V(77, -138, K), hub=N('#393b48')))        # a disc nearly fills the well; its middle is the spindle
    CFG['press'] = acts.Pal(here).key(px.load(os.path.join(here, 'case.txt')), (180, 112, 208, 132))      # the open key, right of the lid
    lidkit.make(here, CFG, 'PS1', 'PlayStation', 'The open key goes down, the lid springs up on its back hinge, the disc runs down; the lid is pushed shut')
