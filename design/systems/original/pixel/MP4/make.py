"""MP4, the shelf of music and video: the drawing's own film frame with its play mark, and its note, cell for cell.
The loop: the film runs (its holes go down two places, in steps of a third) and the note hops on it: it bends,
goes up fast, hangs, comes down, lands a cell too low and settles. The note and the holes move by whole cells.
Run from pixel/:  /usr/bin/python3 MP4/make.py   then   ../../../tools/systemart-pixel.py MP4"""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import keep
k = keep.Kept(here); case = k.g
CREAM = 'opB'
note = {(x, y): case[y][x] for y in range(256) for x in range(166, 256) if case[y][x] != '.'}
strips = []                                                            # a strip of film: its columns, its holes' first rows, a hole's cells
for x0, x1 in ((24, 50), (132, 158)):
    lights = sorted(keep.groups(case, CREAM, (x0, 96, x1, 172)), key=lambda c: keep.bounds(c)[1]); assert len(lights) == 3, len(lights)
    a, b, c, d = keep.bounds(lights[0]); t = 0
    while case[(b + d) // 2][a - 1 - t] == 'a': t += 1                 # the hole's dark edge
    hole = {(x - (a - t), y - (b - t)): case[y][x] for y in range(b - t, d + t + 1) for x in range(a - t, c + t + 1)}
    tops = [keep.bounds(l)[1] - t for l in lights]; ground = case[(tops[0] + d + t + tops[1]) // 2 + 1][(a + c) // 2]
    strips.append((a - t, c + t, tops, hole, ground, d + t - (b - t) + 1))
PITCH = (strips[0][2][2] - strips[0][2][0]) / 2.0
def scene(film, hop):                                                  # film: thirds of a place the holes went down; hop: cells the note is up
    g = keep.copy(case)
    if film % 3:
        for xa, xb, tops, hole, ground, h in strips:
            for y in range(tops[0] - 2, tops[2] + h + 2):
                for x in range(xa, xb + 1): g[y][x] = ground
            for n in range(-1, 3):
                y0 = int(round(tops[0] + (n + (film % 3) / 3.0) * PITCH))
                for (i, j), c in hole.items():
                    if tops[0] - 2 <= y0 + j < tops[2] + h + 2: g[y0 + j][xa + i] = c
    if hop:
        for (x, y) in note: g[y][x] = '.'
        keep.paste(g, note, 0, -hop)
    return g
loop = [('rest', (0, 0), 1200), ('bend', (1, -2), 80), ('up1', (2, 7), 60), ('up2', (3, 12), 60), ('hang', (4, 13), 100), ('down', (5, 6), 60), ('land', (6, -1), 80)]
poses = {n: scene(*st) for n, st, _ in loop}
box = (24, 80, 242, 190)
if __name__ == '__main__':
    keep.write(k, 'MP4', 'MP4', 'The film runs, its holes going down, and the note hops on it: it bends, goes up fast, hangs, comes down, lands a cell too low and settles',
               case, poses, box, 'rest', [(n, ms) for n, _, ms in loop])
    print('MP4', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms', 'pitch', PITCH, [s[2] for s in strips])
    if '--view' in sys.argv: keep.strip(k, poses, ('rest', 'bend', 'up1', 'hang', 'land'), os.path.join(here, '..', '.work', 'mp-all.png'), (18, 66, 246, 196), 2)
