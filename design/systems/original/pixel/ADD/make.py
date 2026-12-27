"""Add your games: a blank cartridge with a lime plus on its corner. The cartridge hops, lands and settles;
as it lands the plus swells and two sparks flash.
Run from pixel/:  /usr/bin/python3 ADD/make.py   then   ../../../tools/systemart-pixel.py ADD"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline, and the plus'),
     'body': ('#c6ccda', 'the cartridge'), 'bodyhi': ('#eef1f7', 'the cartridge, lit'), 'bodylo': ('#9097ab', 'the cartridge, in shade'),
     'paper': ('#fbf2d0', 'the blank label'), 'paperlo': ('#d8cdaa', "the label's ruled lines"), 'slot': ('#232a47', "the cartridge's foot, round its pins"),
     'pin': ('#fbcf33', 'a pin'), 'pinlo': ('#c8922a', 'a pin, in shade'),
     'lime': ('#a6d23a', 'the plus disc, and the sparks'), 'limehi': ('#d6f277', 'the plus disc, lit'), 'limelo': ('#6c9a2b', 'the plus disc, in shade')}
X, W, H = 28, 56, 74
def cart(k, y):
    k.rrect(X, y, X + W - 1, y + H - 1, 4, 'body')
    k.rrect(X, y, X + W - 1, y + H - 1, 4, 'bodylo', ('body',)); k.rrect(X, y, X + W - 3, y + H - 3, 4, 'bodyhi', ('bodylo',)); k.rrect(X + 2, y + 2, X + W - 3, y + H - 3, 3, 'body')
    for i in range(2): k.rect(X + 16, y + 5 + 4 * i, X + W - 17, y + 6 + 4 * i, 'bodylo')                # the grip, two grooves
    for i in range(3):                                                                                    # the side grooves
        k.rect(X + 4, y + 18 + 5 * i, X + 6, y + 19 + 5 * i, 'bodylo'); k.rect(X + W - 7, y + 18 + 5 * i, X + W - 5, y + 19 + 5 * i, 'bodylo')
    k.rect(X + 9, y + 14, X + W - 10, y + 49, 'bodylo'); k.rect(X + 10, y + 15, X + W - 11, y + 48, 'paper')   # the label, blank
    for i in range(3): k.rect(X + 14, y + 23 + 8 * i, X + W - (15, 21, 27)[i], y + 24 + 8 * i, 'paperlo')
    k.rect(X + 8, y + 56, X + W - 9, y + H - 4, 'slot')                                                   # the foot and its pins
    for i in range(6):
        px = X + 11 + 6 * i; k.rect(px, y + 59, px + 3, y + H - 6, 'pin'); k.rect(px + 3, y + 59, px + 3, y + H - 6, 'pinlo')
def plus(k, cx, cy, grow):
    R = 13.2 + grow
    k.disc(cx, cy, R, 'lime')
    k.where(lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= R * R and (x - cx) + (y - cy) < -(R * 0.62), 'limehi', ('lime',))
    k.where(lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= R * R and (x - cx) + (y - cy) > R * 0.7, 'limelo', ('lime',))
    a, t = 8 + grow, 2
    k.rect(cx - t, cy - a, cx + t - 1, cy + a - 1, 'line'); k.rect(cx - a, cy - t, cx + a - 1, cy + t - 1, 'line')
def spark(k, cx, cy, size):
    if size == 0: return
    a = 2 if size == 1 else 5
    k.rect(cx, cy - a, cx + 1, cy + a + 1, 'lime'); k.rect(cx - a, cy, cx + a + 1, cy + 1, 'lime')
    if size == 2: k.rect(cx - 1, cy - 1, cx + 2, cy + 2, 'limehi')
def scene(hop, grow, sp):
    s = draw.Sheet(C); y = 22 - hop
    k = draw.Sheet(C); cart(k, y); k.outline('line', 1); s.stamp(k)
    k = draw.Sheet(C); plus(k, X + W - 1, y + H - 6, grow); k.outline('line', 1); s.stamp(k)
    k = draw.Sheet(C); spark(k, 97, 34, sp); spark(k, 106, 52, max(0, sp - 1) * 2 if sp < 2 else 1); k.outline('line', 1); s.stamp(k)
    s.outline('line', 1); return s
loop = [('rest', (0, 0, 1), 1400), ('up', (3, 0, 1), 70), ('top', (5, 0, 0), 100), ('down', (2, 0, 0), 60), ('land', (-1, 2, 2), 90), ('pop', (0, 1, 2), 100)]
poses = {n: scene(*st) for n, st, _ in loop}
box = (24, 13, 114, 112)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'ADD', 'Add your games', 'A blank cartridge hops and lands; its lime plus swells and two sparks flash',
           C, poses['rest'], poses, box, 'rest', [(n, ms) for n, _, ms in loop])
print('ADD', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms')
