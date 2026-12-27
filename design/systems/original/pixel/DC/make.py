#!/usr/bin/python3
"""Sega Dreamcast on the fine grid: the drawing's own cells, the bay's own cells, and the lid's loop."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import px, lidkit, fit
OUT = [[135.84, 67.78], [171.16, 67.78], [175.12, 70.42], [180.44, 73.84], [184.9, 79.82], [188.4, 84.3], [191.2, 90.0], [191.4, 96.44], [188.8, 102.6], [184.72, 107.46], [179.78, 113.6], [172.44, 117.34], [166.54, 122.8], [157.5, 126.88], [148.22, 129.8], [138.92, 131.66], [130.0, 131.66], [119.46, 129.8], [112.16, 127.12], [105.78, 122.6], [99.64, 117.12], [95.1, 113.8], [92.0, 108.0], [90.72, 104.88], [90.72, 99.0], [92.66, 95.0], [95.82, 88.44], [100.0, 84], [105.12, 80.44], [108.6, 75.4], [114.66, 72.0], [121.12, 70.0], [128.16, 68.44]]
if __name__ == '__main__':
    pal = fit.start(here, '1 #e4e7ee  disc, lit\n2 #bfc6d4  disc\n3 #949cb0  disc, shade\n4 #6f7890  disc, deep shade\n')
    for n in ('case', 'bay'): px.save(os.path.join(here, n + '.txt'), px.load(os.path.join(here, f'draft-{n}.txt')))
    low = [L for L in pal if L.islower()]; N = lambda h: fit.near(pal, h, low)
    CFG = dict(hinge=(135.84, 67.78), ex=(45.156, 0.0), ey=(13.026, -61.656), ez=(0.0, -79.892),
               outline=[tuple(p) for p in OUT], thick=0.1, open=64, depth=0.2,
               side=(N('#e1dde5'), N('#a8a6b9'), N('#8f8da3')), under=(N('#9b99ae'), N('#8f8da3')),
               line=N('#2d2d3a'), k=N('#11121c'), keep=''.join(pal), word_from=0.8,
               disc=dict(at=(139.0, 102.0), a=(32.0, 0.0), b=(5.8, -21.2), hub=N('#2d2d3a')))
    lidkit.make(here, CFG, 'DC', 'Sega Dreamcast', 'The lid springs up on its back hinge, the disc runs down; the lid is pushed shut')
