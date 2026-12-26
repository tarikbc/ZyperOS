"""PortMaster: the drawing's own harbor crane, cell for cell: the box with its screen and gear on the rope, the
containers, the dock. The loop: the box goes down on its rope, faster and faster, lands on the upper container
a cell too deep, comes up that cell and stays; then the crane lifts it, a cell past its place, and it settles.
The box moves by whole cells and the rope gets longer by its own rows.
Run from pixel/:  /usr/bin/python3 PORTMASTER/make.py   then   ../../../tools/systemart-pixel.py PORTMASTER"""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import keep
k = keep.Kept(here); case = k.g
TOP, END = 92, 143                                                     # the load's rows: the hook's collar and the box
load = {(x, y): case[y][x] for y in range(TOP, END + 1) for x in range(124, 181) if case[y][x] != '.'}
rope = {x: case[85][x] for x in range(124, 181) if case[85][x] != '.'}  # a row of the rope
def scene(drop):
    g = keep.copy(case)
    for (x, y) in load: g[y][x] = '.'
    for y in range(TOP, TOP + drop):
        for x, c in rope.items(): g[y][x] = c
    keep.paste(g, load, 0, drop); return g
loop = [('rest', 0, 1200), ('d1', 2, 80), ('d2', 5, 70), ('d3', 9, 60), ('land', 14, 80), ('down', 13, 420), ('d3', 9, 90), ('d2', 5, 90), ('d1', 2, 90), ('over', -1, 110)]
poses = {}
for n, d, _ in loop: poses.setdefault(n, scene(d))
box = (124, 90, 180, 158)
if __name__ == '__main__':
    keep.write(k, 'PORTMASTER', 'PortMaster', 'A harbor crane lowers its box onto the upper container: it lands a cell too deep, comes up and stays; then it is lifted a cell past its place and settles',
               case, poses, box, 'rest', [(n, ms) for n, _, ms in loop])
    print('PORTMASTER', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms')
    if '--view' in sys.argv:
        from PIL import Image
        ns = ('rest', 'd3', 'land', 'down', 'over'); out = None
        for i, n in enumerate(ns):
            keep.view(k, poses[n], os.path.join(here, '..', '.work', 'pm-p.png'), (36, 22, 222, 234), 2); im = Image.open(os.path.join(here, '..', '.work', 'pm-p.png'))
            out = out or Image.new('RGB', (im.width * len(ns), im.height)); out.paste(im, (i * im.width, 0))
        out.save(os.path.join(here, '..', '.work', 'pm-all.png'))
