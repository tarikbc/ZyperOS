"""OpenBOR, the shelf of beat-'em-ups: the drawing's own boxing glove, cell for cell, and the star of its own hit.
The loop: the glove draws back, goes, hits (the star comes out from behind it
and bursts), stays a moment, comes back past its rest and settles. The glove moves by whole cells.
Run from pixel/:  /usr/bin/python3 OPENBOR/make.py   then   ../../../tools/systemart-pixel.py OPENBOR"""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import keep
k = keep.Kept(here); case = k.g
body = {(x, y): case[y][x] for y in range(256) for x in range(256) if case[y][x] != '.'}
HIT = (6, -7)                                                          # where the drawing's own hit has the glove
old = keep.blank()                                                     # the drawing's hit: 140 x 168 cells at 59, 51
for j, row in enumerate(l.rstrip('\n') for l in open(os.path.join(here, 'bare-hit.txt')) if l.strip()):
    for i, c in enumerate(row): old[51 + j][59 + i] = c
star = {(x, y): old[y][x] for y in range(44, 135) for x in range(112, 206) if old[y][x] != '.' and (x - HIT[0], y - HIT[1]) not in body}
def scene(dx, dy, star_at):
    g = keep.blank()
    if star_at is not None: keep.paste(g, star, star_at, -star_at)      # the star, behind the glove; star_at cells back along its way out
    keep.paste(g, body, dx, dy); return g
loop = [('rest', (0, 0, None), 1300), ('back', (-3, 3, None), 150), ('go', (3, -3, None), 40), ('hit', (6, -7, -9), 50), ('burst', (7, -8, 0), 70), ('held', (6, -7, 0), 220),
        ('away', (2, -2, -9), 70), ('under', (-1, 1, None), 110)]
poses = {n: scene(*st) for n, st, _ in loop}
xs = [x for g in poses.values() for y in range(256) for x in range(256) if g[y][x] != '.']; ys = [y for g in poses.values() for y in range(256) if any(c != '.' for c in g[y])]
box = (min(xs), min(ys), max(xs), max(ys))
if __name__ == '__main__':
    keep.write(k, 'OPENBOR', 'OpenBOR', 'A boxing glove draws back and hits; a star comes out from behind it and bursts, and the glove comes back past its rest and settles',
               case, poses, box, 'rest', [(n, ms) for n, _, ms in loop])
    print('OPENBOR', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms', 'box', box, 'star', len(star))
    if '--view' in sys.argv:
        from PIL import Image
        ns = ('rest', 'back', 'hit', 'burst', 'away'); out = None
        for i, n in enumerate(ns):
            keep.view(k, poses[n], os.path.join(here, '..', '.work', 'ob-p.png'), (48, 40, 208, 226), 3); im = Image.open(os.path.join(here, '..', '.work', 'ob-p.png'))
            out = out or Image.new('RGB', (im.width * len(ns), im.height)); out.paste(im, (i * im.width, 0))
        out.save(os.path.join(here, '..', '.work', 'ob-all.png'))
