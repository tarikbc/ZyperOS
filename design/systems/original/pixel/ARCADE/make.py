"""Arcade: the drawing's own control panel, cell for cell: the stick with its red ball, six buttons, the coin.
The loop: the stick goes left and right on its foot, three buttons go down one after the other (the red one
is the drawing's own pressed button), and the coin hops, comes down and bounces once.
The ball, the caps and the coin move by whole cells; the stick's rows lean by whole cells.
Run from pixel/:  /usr/bin/python3 ARCADE/make.py   then   ../../../tools/systemart-pixel.py ARCADE"""
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools'))
import keep
k = keep.Kept(here); case = k.g
LIGHT = 'BnopFMN'
def part(letters, box, edge=4):                                        # a colored part with its lights and its dark line
    cells = max(keep.groups(case, letters, box), key=len)
    for _ in range(3): cells |= {(x + i, y + j) for (x, y) in cells for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)) if case[y + j][x + i] in LIGHT + letters}
    body = set(cells)
    for _ in range(edge): cells |= {(x + i, y + j) for (x, y) in cells for i in (-1, 0, 1) for j in (-1, 0, 1) if case[y + j][x + i] in 'abcd' and box[0] <= x + i <= box[2] and box[1] <= y + j <= box[3]}
    x0, y0, x1, y1 = keep.bounds(cells); out = set(); st = [(x0 - 1, y0 - 1)]     # the cells it closes in are its own too
    while st:
        p = st.pop()
        if p in out or p in cells or not (x0 - 1 <= p[0] <= x1 + 1 and y0 - 1 <= p[1] <= y1 + 1): continue
        out.add(p); st += [(p[0] + 1, p[1]), (p[0] - 1, p[1]), (p[0], p[1] + 1), (p[0], p[1] - 1)]
    cells |= {(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if (x, y) not in out}
    return body, {p: case[p[1]][p[0]] for p in cells}
_, ball = part('AE', (54, 60, 106, 108)); ball = {p: c for p, c in ball.items() if not (74 <= p[0] <= 88 and p[1] > 105)}
SHAFT = (74, 88, 106, 128)                                             # the stick's columns and rows, between the ball and the foot
caps = {'yellow': part('CD', (146, 96, 176, 126), 0)[0], 'green': part('Je', (176, 96, 208, 126), 0)[0]}
_, coin = part('CD', (134, 150, 190, 206), 6)
red = [l.rstrip('\n') for l in open(os.path.join(here, 'bare-red.txt')) if l.strip()]   # the drawing's own pressed button: 26 x 22 cells at 116, 99
CREAM = next(c for c in case[110] if c in 'Bop')                       # the panel's light edge
def behind(x, y):                                                       # the panel's corner that the ball covers: its two edges go on to where they meet
    if y < 86: return '.'
    edge = 64 + (104 - y) * 0.7                                         # the left edge leans as it does lower down
    if x < edge - 3: return '.'
    if x < edge: return 'a'
    if y < 90: return 'a'
    if x < edge + 4 or y < 94: return CREAM
    return 'f'
def stick(g, lean):
    if not lean: return
    for (x, y) in ball: g[y][x] = behind(x, y)
    x0, x1, y0, y1 = SHAFT
    for y in range(y0, y1 + 1):
        d = int(round(lean * (y1 + 1 - y) / float(y1 + 1 - y0)))
        if not d: continue
        row = [case[y][x] for x in range(x0, x1 + 1)]
        for x in range(x0, x1 + 1): g[y][x] = case[y][x0 - 1] if d > 0 else case[y][x1 + 1]
        for i, c in enumerate(row): g[y][x0 + i + d] = c
    keep.paste(g, ball, lean, 1 if abs(lean) > 2 else 0)
def press(g, name):
    if name == 'red':
        for j, row in enumerate(red):
            for i, c in enumerate(row): g[99 + j][116 + i] = c
    elif name:
        cap = caps[name]; moved = {(x, y + 2) for (x, y) in cap}
        for (x, y) in cap - moved: g[y][x] = 'a'
        for (x, y) in cap: g[y + 2][x] = case[y][x]
def hop(g, up):
    if not up: return
    for (x, y) in coin:
        left = min(px for (px, py) in coin if py == y) - 1; g[y][x] = case[y][left]
    keep.paste(g, coin, 0, -up)
def scene(lean, button, up):
    g = keep.copy(case); press(g, button); hop(g, up); stick(g, lean); return g
loop = [('rest', (0, None, 0), 1200), ('left', (-5, None, 0), 110), ('rest', (0, None, 0), 50), ('right', (5, None, 0), 110), ('back', (-1, None, 0), 70),
        ('red', (0, 'red', 0), 100), ('yellow', (0, 'yellow', 0), 100), ('green', (0, 'green', 0), 100), ('c1', (0, None, 6), 50), ('c2', (0, None, 10), 90), ('c1', (0, None, 6), 50), ('rest', (0, None, 0), 60), ('c3', (0, None, 2), 70)]
poses = {}
for n, st, _ in loop: poses.setdefault(n, scene(*st))
box = (50, 58, 210, 206)
if __name__ == '__main__':
    keep.write(k, 'ARCADE', 'Arcade', 'The stick goes left and right, three buttons go down one after the other, and the coin hops, comes down and bounces once',
               case, poses, box, 'rest', [(n, ms) for n, _, ms in loop])
    print('ARCADE', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms', 'ball', len(ball), 'coin', len(coin), {n: len(c) for n, c in caps.items()})
    if '--view' in sys.argv: keep.strip(k, poses, ('left', 'right', 'yellow', 'c2'), os.path.join(here, '..', '.work', 'ar-all.png'), (24, 54, 232, 208), 3)
