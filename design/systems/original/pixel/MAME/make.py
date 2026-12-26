"""MAME: an upright cabinet with the word on its lit sign. A game runs on its screen: the ship moves and shoots,
the lime invader is hit and comes back; the stick follows the ship, the fire button goes down, and the coin light blinks.
Run from pixel/:  /usr/bin/python3 MAME/make.py   then   ../../../tools/systemart-pixel.py MAME"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline'), 'body': ('#4f5b82', 'the cabinet'), 'bodyhi': ('#7684b3', 'the cabinet, lit'), 'bodylo': ('#333a57', 'the cabinet, in shade'),
     'sign': ('#1f55b8', 'the lit sign'), 'signdim': ('#17408a', 'the sign, dim'), 'word': ('#7fd3ee', 'the word'), 'wordhi': ('#eef9ff', "the word's lit row"), 'worddim': ('#4f86d6', 'the word, dim'),
     'bezel': ('#232a47', "the screen's bezel, and the coin door"), 'screen': ('#0f1326', 'the screen'), 'lime': ('#a6d23a', 'the invader, and the side stripe'), 'ship': ('#fbf2d0', 'the ship and its shot'),
     'boom': ('#fbcf33', 'the hit'), 'panel': ('#8a90a6', 'the control panel'), 'panelhi': ('#bcc2d3', 'the control panel, lit'), 'ball': ('#e5484d', "the stick's ball, a button, and the coin light"),
     'shaft': ('#d9dbe6', "the stick's shaft"), 'coinoff': ('#6b2a36', 'the coin light, off'), 'foot': ('#272c45', 'the base')}
INV = ["..XX.....", ".XXXXXXX.", "XXXXXXXXX", "XX...XXXX", "XX.X.XXXX", "XX...XXXX", "XXXXXXXXX", ".XX...XX.", "XXX...XXX"]   # a creature of our own: one eye, a tuft, two feet
def scene(ship, shot, inv, boom, lean, fire, coin, lit):
    s = draw.Sheet(C); k = draw.Sheet(C)
    k.rect(36, 12, 91, 116, 'body'); k.rect(36, 12, 37, 116, 'bodyhi'); k.rect(90, 12, 91, 116, 'bodylo')
    k.rect(38, 78, 40, 112, 'lime'); k.rect(87, 78, 89, 112, 'lime')                                               # the side stripes
    k.rect(34, 9, 93, 29, 'bodylo'); k.rect(36, 11, 91, 27, 'sign' if lit else 'signdim')                          # the sign
    k.block(42, 14, 'MAME', 'word' if lit else 'worddim', 'wordhi' if lit else None)                           # the word, in our own block letters
    k.rect(40, 31, 87, 66, 'bezel'); k.rect(43, 34, 84, 63, 'screen')                                               # the screen
    if inv is not None:
        for j, row in enumerate(INV):
            for i, m in enumerate(row):
                if m == 'X': k.put(47 + inv + i, 37 + j, 'lime')
    if boom is not None:
        bx, by = boom
        for dx, dy in ((0, -3), (0, 3), (-3, 0), (3, 0), (-2, -2), (2, 2), (-2, 2), (2, -2), (0, 0)): k.put(bx + dx, by + dy, 'boom')
    sx = 60 + ship
    k.rect(sx - 3, 59, sx + 3, 60, 'ship'); k.rect(sx - 1, 57, sx + 1, 58, 'ship'); k.put(sx, 56, 'ship')
    if shot is not None: k.rect(sx if shot[0] is None else shot[0], shot[1], sx if shot[0] is None else shot[0], shot[1] + 2, 'ship')
    k.trap(68, 76, 36, 91, 31, 96, 'panel'); k.trap(68, 68, 36, 91, 36, 91, 'panelhi'); k.rect(31, 77, 96, 79, 'bodylo')   # the control panel
    k.rect(46, 72, 52, 74, 'bezel'); k.rect(70 , 72 + (1 if fire else 0), 74, 73 + (1 if fire else 0), 'ball'); k.rect(79, 72, 83, 73, 'lime')
    k.rect(52, 86, 75, 104, 'bezel'); k.rect(54, 88, 73, 102, 'bodylo')                                             # the coin door
    for cx in (58, 67): k.rect(cx, 91, cx + 2, 98, 'ball' if coin else 'coinoff'); k.rect(cx + 1, 93, cx + 1, 96, 'bezel')
    k.rect(33, 113, 94, 117, 'foot')
    k.outline('line', 1); s.stamp(k)
    k = draw.Sheet(C); tx = 49 + lean * 3
    k.seg(49, 73, tx, 69, 2.4, 'shaft'); k.disc(tx, 66.5, 3.3, 'ball'); k.outline('line', 1); s.stamp(k)
    s.outline('line', 1); return s
#        ship shot        inv   boom      lean fire coin lit
loop = [('rest',  (0,  None,      0,    None,     0, False, True,  True), 1000),
        ('m1',    (-6, None,      2,    None,    -1, False, True,  True), 140),
        ('m2',    (-10, None,     4,    None,    -1, False, False, True), 140),
        ('fire',  (-10, (None, 52), 4,  None,     0, True,  False, True), 90),
        ('fly',   (-10, (50, 46), 2,    None,     0, False, True,  True), 90),
        ('hit',   (-6, None,      None, (53, 42), 1, False, True,  False), 110),
        ('gone',  (-2, None,      None, None,     1, False, False, True), 160),
        ('new',   (0,  None,      0,    None,     0, False, False, True), 180)]
poses = {n: scene(*st) for n, st, _ in loop}
box = (30, 7, 97, 119)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'MAME', 'MAME', 'On an upright cabinet the ship moves and shoots, the lime invader is hit and comes back; the stick, the fire button and the coin light follow',
           C, poses['rest'], poses, box, 'rest', [(n, ms) for n, _, ms in loop])
print('MAME', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms')
