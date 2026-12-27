"""Favorites: the drawing's own heart, cell for cell, and its own smaller heart for the beat.
The loop: the heart pulls in and lets go, twice (the second beat a little longer), and on each beat
two lime sparks jump from its upper right; then they go out.
Run from pixel/:  /usr/bin/python3 FAVORITES/make.py   then   ../../../tools/systemart-pixel.py FAVORITES"""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import keep
k = keep.Kept(here, [('lime', '#a6d23a', 'a spark'), ('limehi', '#d6f277', "a spark's middle")]); case = k.g
LINE = case[57][70] if case[57][70] != '.' else k.near('#141220')        # the heart's own outline
small = keep.blank()                                                     # the drawing's own smaller heart: 168 x 161 cells at 44, 57
for j, row in enumerate(l.rstrip('\n') for l in open(os.path.join(here, 'bare-move.txt')) if l.strip()):
    for i, c in enumerate(row): small[57 + j][44 + i] = c
def spark(g, cx, cy, arm, w):                                            # a plus of square cells, as coarse as the heart's own
    part = keep.blank()
    keep.rect(part, cx - arm, cy - w, cx + arm, cy + w - 1, k.c('lime')); keep.rect(part, cx - w, cy - arm, cx + w - 1, cy + arm, k.c('lime'))
    keep.rect(part, cx - w, cy - w, cx + w - 1, cy + w - 1, k.c('limehi'))
    for _ in range(2): keep.outline(part, LINE)
    for y in range(256):
        for x in range(256):
            if part[y][x] != '.': g[y][x] = part[y][x]
def scene(heart, sparks):
    g = keep.copy(case if heart == 'full' else small)
    for s in sparks: spark(g, *s)
    return g
A, B = (228, 64), (240, 98)
loop = [('rest', ('full', ()), 1100), ('in', ('small', ()), 110), ('beat', ('full', ((A[0], A[1], 11, 4), (B[0], B[1], 6, 3))), 130), ('in', ('small', ()), 110),
        ('beat2', ('full', ((A[0] + 3, A[1] - 4, 8, 3), (B[0] + 1, B[1] + 2, 8, 3))), 170), ('out', ('full', ((A[0] + 6, A[1] - 8, 4, 2), (B[0] + 3, B[1] + 5, 4, 2))), 110)]
poses = {}
for n, st, _ in loop: poses.setdefault(n, scene(*st))
box = (40, 44, 251, 220)
if __name__ == '__main__':
    keep.write(k, 'FAVORITES', 'Favorites', 'The heart pulls in and lets go, twice; on each beat two lime sparks jump from its upper right, then they go out',
               case, poses, box, 'rest', [(n, ms) for n, _, ms in loop])
    print('FAVORITES', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms', 'line', LINE)
    if '--view' in sys.argv: keep.strip(k, poses, ('rest', 'in', 'beat', 'beat2', 'out'), os.path.join(here, '..', '.work', 'fv-all.png'), (30, 36, 255, 226), 2)
