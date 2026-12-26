#!/usr/bin/python3
"""3DO on the fine grid: the drawing's own cells, and the tray's loop."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import px, traykit, fit, acts
if __name__ == '__main__':
    pal = fit.start(here, '1 #e4e7ee  disc, lit\n2 #bfc6d4  disc\n3 #949cb0  disc, shade\n')
    import polish
    case = polish.case(px.load(os.path.join(here, 'draft-case.txt')), here, '3DO'); px.save(os.path.join(here, 'case.txt'), case)
    low = [L for L in pal if L.islower()]; N = lambda h: fit.near(pal, h, low)
    led = acts.Pal(here).lamp(case, (74, 120, 84, 126), '#e2ff8a', 'access light, bright')
    # the panel is the tray's own front with its line, as the case shows it; nothing else moves
    CFG = dict(panel=(84, 116, 158, 132), own_line=True, slant=-1.3, rows=0.26, travel=16, steps=[1, 3, 7, 11, 14], length=80.0, thick=6.0, top=4, inset=4.0,
               disc_r=28.0, disc_at=31.2, top_letter=N('#595a65'), front_letter=N('#3e3f4c'), side_letter=N('#31323b'), well_letter=N('#393a43'), slot=N('#08080a'), k=N('#08080a'), line=N('#131319'), led=led)
    traykit.make(here, CFG, '3DO', '3DO Interactive Multiplayer', 'The tray comes out of the front to its stop, the disc is changed, the tray is pushed and goes back in; the access light reads the disc')
