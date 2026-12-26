"""Collections: three cartridges in a stack, each with its own label. One after the other lifts, falls and settles.
Run from pixel/:  /usr/bin/python3 COLLECTIONS/make.py   then   ../../../tools/systemart-pixel.py COLLECTIONS"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline'),
     'a': ('#3f8f8a', 'the back cartridge'), 'ahi': ('#62b8ae', 'the back cartridge, lit'), 'alo': ('#2a6468', 'the back cartridge, in shade'),
     'b': ('#d9573f', 'the middle cartridge'), 'bhi': ('#f58a6a', 'the middle cartridge, lit'), 'blo': ('#a23a34', 'the middle cartridge, in shade'),
     'c': ('#6a55b8', 'the front cartridge'), 'chi': ('#9a86e0', 'the front cartridge, lit'), 'clo': ('#463b83', 'the front cartridge, in shade'),
     'paper': ('#fbf2d0', 'a label'), 'paperlo': ('#d8cdaa', 'a label, in shade'), 'ink': ('#3a4160', 'the lines of a list'),
     'lime': ('#a6d23a', "the front label's ground"), 'limelo': ('#6c9a2b', "the front label's hills"), 'sun': ('#fbcf33', 'a sun, a star, the pins'),
     'sunlo': ('#c8922a', 'a pin, in shade'), 'sky': ('#2b3a67', "the back label's night"), 'edge': ('#232a47', "a cartridge's foot, round its pins")}
W, H = 60, 50
def cart(s, x, y, t, label):
    """One cartridge, its upper left corner at x, y; t = a, b or c."""
    s.rect(x - 1, y + 1, x + W, y + H - 2, 'line'); s.rect(x + 1, y - 1, x + W - 2, y + H, 'line'); s.rect(x, y, x + W - 1, y + H - 1, 'line')
    s.rect(x, y + 2, x + W - 1, y + H - 3, t); s.rect(x + 2, y, x + W - 3, y + H - 1, t); s.rect(x + 1, y + 1, x + W - 2, y + H - 2, t)
    s.rect(x + 2, y, x + W - 3, y + 1, t + 'hi'); s.rect(x, y + 2, x + 1, y + H - 12, t + 'hi'); s.put(x + 1, y + 1, t + 'hi')       # lit from the upper left
    s.rect(x + W - 2, y + 3, x + W - 1, y + H - 3, t + 'lo'); s.rect(x + 3, y + H - 2, x + W - 3, y + H - 1, t + 'lo'); s.put(x + W - 2, y + H - 2, t + 'lo')
    for i in range(3):                                                                    # the grip, three grooves a side
        s.rect(x + 4, y + 6 + 4 * i, x + 6, y + 7 + 4 * i, t + 'lo'); s.rect(x + W - 7, y + 6 + 4 * i, x + W - 5, y + 7 + 4 * i, t + 'lo')
    lx0, ly0, lx1, ly1 = x + 10, y + 4, x + W - 11, y + H - 17                                # the label
    s.rect(lx0 - 1, ly0 - 1, lx1 + 1, ly1 + 1, t + 'lo')
    label(s, lx0, ly0, lx1, ly1)
    s.rect(x + 6, y + H - 12, x + W - 7, y + H - 3, 'edge')                               # the foot and its pins
    for i in range(6):
        px = x + (W - 34) // 2 + 6 * i; s.rect(px, y + H - 10, px + 3, y + H - 4, 'sun'); s.rect(px + 3, y + H - 10, px + 3, y + H - 4, 'sunlo')
def night(s, x0, y0, x1, y1):
    s.rect(x0, y0, x1, y1, 'sky')
    cx, cy = (x0 + x1) // 2, y0 + 5                                                       # a star, high on the label: the stack hides the rest
    s.rect(cx, cy - 4, cx, cy + 4, 'sun'); s.rect(cx - 4, cy, cx + 4, cy, 'sun'); s.rect(cx - 1, cy - 2, cx + 1, cy + 2, 'sun'); s.rect(cx - 2, cy - 1, cx + 2, cy + 1, 'sun')
    for dx, dy in ((-11, -3), (-7, 2), (9, -2), (14, 3), (-15, 3)): s.put(cx + dx, cy + dy, 'paper')
def listed(s, x0, y0, x1, y1):
    s.rect(x0, y0, x1, y1, 'paper'); s.rect(x0, y1 - 1, x1, y1, 'paperlo')
    for i in range(5):                                                                    # a list: a mark and a line, five times
        y = y0 + 3 + 5 * i; s.rect(x0 + 3, y, x0 + 5, y + 1, 'b'); s.rect(x0 + 8, y, x1 - (4, 9, 6, 12, 7)[i], y + 1, 'ink')
def hills(s, x0, y0, x1, y1):
    s.rect(x0, y0, x1, y1, 'lime')
    for x in range(x0, x1 + 1):                                                           # two hills and a sun
        h = max(9 - abs(x - (x0 + 9)) * 2 // 3, 12 - abs(x - (x0 + 20)) * 3 // 4, 1)
        s.rect(x, y1 - h, x, y1, 'limelo')
    s.rect(x1 - 7, y0 + 3, x1 - 3, y0 + 7, 'sun'); s.put(x1 - 7, y0 + 3, 'lime'); s.put(x1 - 3, y0 + 3, 'lime'); s.put(x1 - 7, y0 + 7, 'lime'); s.put(x1 - 3, y0 + 7, 'lime')
X0, Y0, DX, DY = 21, 25, 12, 14
def stack(la, lb, lc):
    """The stack with each cartridge lifted by so many cells."""
    s = draw.Sheet(C)
    cart(s, X0, Y0 - la, 'a', night); cart(s, X0 + DX, Y0 + DY - lb, 'b', listed); cart(s, X0 + 2 * DX, Y0 + 2 * DY - lc, 'c', hills)
    return s
wave = [((0, 0, 0), 'rest', 1500), ((3, 0, 0), 'a1', 60), ((6, 3, 0), 'a2', 80), ((7, 6, 3), 'a3', 90), ((3, 7, 6), 'b1', 80), ((-1, 3, 7), 'b2', 80),
        ((0, -1, 3), 'c1', 70), ((0, 0, -1), 'c2', 80)]
poses = {n: stack(*l) for l, n, _ in wave}
box = (X0 - 1, Y0 - 8, X0 + 2 * DX + W, Y0 + 2 * DY + H + 1)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'COLLECTIONS', 'Collections', 'Three cartridges in a stack lift one after the other, fall and settle',
           C, poses['rest'], poses, box, 'rest', [(n, ms) for _, n, ms in wave])
print('COLLECTIONS', len(poses), 'poses', sum(ms for _, _, ms in wave), 'ms')
