"""Apps: four keys, two by two, each with its mark. The arrow drops and presses its key; the key springs back
past its rest, and the other three go down after it, one by one.
Run from pixel/:  /usr/bin/python3 APPS/make.py   then   ../../../tools/systemart-pixel.py APPS"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline, and the arrow'), 'ink': ('#fbf2d0', 'a mark'),
     'b': ('#4f86d6', 'the list key'), 'bhi': ('#86b6f2', 'the list key, lit'), 'blo': ('#3a67ad', 'the list key, in shade'), 'bside': ('#27477a', "the list key's side"),
     'l': ('#a6d23a', 'the arrow key'), 'lhi': ('#d6f277', 'the arrow key, lit'), 'llo': ('#7da82e', 'the arrow key, in shade'), 'lside': ('#4a7024', "the arrow key's side"),
     'p': ('#6a55b8', 'the disc key'), 'phi': ('#9a86e0', 'the disc key, lit'), 'plo': ('#51419a', 'the disc key, in shade'), 'pside': ('#332a63', "the disc key's side"),
     'g': ('#8a90a6', 'the plus key'), 'ghi': ('#bcc2d3', 'the plus key, lit'), 'glo': ('#6b7289', 'the plus key, in shade'), 'gside': ('#474d63', "the plus key's side")}
W, H, D, GAP = 38, 33, 5, 8
X0, Y0 = 64 - W - GAP // 2, 24
def key(s, x, y, t, press, mark):
    """One key, its face's upper left corner at x, y when it is up; press = cells it is down."""
    k = draw.Sheet(C); fy = y + press
    k.rrect(x, fy + 4, x + W - 1, y + H + D - 1, 4, t + 'side')                       # the side, down to the ground
    k.rrect(x, fy, x + W - 1, fy + H - 1, 4, t)                                       # the face
    k.rrect(x, fy, x + W - 1, fy + H - 1, 4, t + 'lo', None)
    k.rrect(x, fy, x + W - 3, fy + H - 3, 4, t + 'hi')
    k.rrect(x + 2, fy + 2, x + W - 3, fy + H - 3, 3, t)
    mark(k, x + W // 2, fy + H // 2)
    k.outline('line', 1); s.stamp(k)
def listed(k, cx, cy):
    for i, w in enumerate((22, 22, 13)): k.rect(cx - 11, cy - 9 + 7 * i, cx - 11 + w - 1, cy - 7 + 7 * i, 'ink')
def arrow(drop):
    def mark(k, cx, cy):
        cy += drop
        k.rect(cx - 3, cy - 11, cx + 2, cy - 1, 'line')
        for i in range(9): k.rect(cx - 9 + i, cy - 1 + i, cx + 8 - i, cy - 1 + i, 'line')
        k.rect(cx - 10, cy + 10 - drop, cx + 9, cy + 12 - drop, 'line')                  # the tray it falls on stays
    return mark
def disc(k, cx, cy):
    k.disc(cx, cy, 10.2, 'ink'); k.disc(cx, cy, 4.2, 'p'); k.disc(cx, cy, 1.6, 'ink')
def plus(k, cx, cy):
    k.rect(cx - 3, cy - 10, cx + 2, cy + 9, 'ink'); k.rect(cx - 10, cy - 3, cx + 9, cy + 2, 'ink')
def board(pb, pl, pp, pg, drop):
    s = draw.Sheet(C)
    key(s, X0, Y0, 'b', pb, listed); key(s, X0 + W + GAP, Y0, 'l', pl, arrow(drop))
    key(s, X0, Y0 + H + D + GAP, 'p', pp, disc); key(s, X0 + W + GAP, Y0 + H + D + GAP, 'g', pg, plus)
    s.outline('line', 1); return s
loop = [('rest', (0, 0, 0, 0, 0), 1300), ('up', (0, 0, 0, 0, -3), 110), ('hit', (0, 3, 0, 0, 2), 90), ('back', (0, 1, 0, 0, 1), 70), ('over', (0, -1, 0, 0, 0), 80),
        ('plus', (0, 0, 0, 2, 0), 80), ('disc', (0, 0, 2, 0, 0), 80), ('list', (2, 0, 0, 0, 0), 80)]
poses = {n: board(*st) for n, st, _ in loop}
box = (X0 - 2, Y0 - 3, X0 + 2 * W + GAP + 1, Y0 + 2 * (H + D) + GAP + 1)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'APPS', 'Apps', 'Four keys: the arrow drops and presses its key, the key springs back, and the other three go down in turn',
           C, poses['rest'], poses, box, 'rest', [(n, ms) for n, _, ms in loop])
print('APPS', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms')
