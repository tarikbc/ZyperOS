"""SG-1000: the white console with its cartridge, and its joystick on a fixed cable.
The hold key goes down; the lever goes left with the left side key, back past the middle, right with the right
side key, and settles; then the cartridge is pulled, the power light goes dark, and it is pushed home again.
Run from pixel/:  /usr/bin/python3 SG1000/make.py   then   ../../../tools/systemart-pixel.py SG1000"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline'), 'case': ('#e4e2da', 'the case'), 'casehi': ('#fbfaf4', 'the case, lit'), 'caselo': ('#b9b7ae', 'the case, in shade'), 'under': ('#8d8b84', "the case's underside"),
     'slot': ('#8a8c92', "the cartridge slot's frame"), 'slotin': ('#3d4048', 'the slot'), 'vent': ('#c9c7be', 'a vent slat'),
     'silver': ('#d2d6dc', "the label's bright band"), 'blue': ('#1f55b8', "the label's blue band, and the maker's word"), 'red': ('#e5484d', "the label's stripe, the model's word, the hold key and the side keys"),
     'redlo': ('#a8263a', 'red, in shade'), 'word': ('#fbfaf4', "the label's small words"), 'on': ('#ff6a5a', 'the power light'), 'off': ('#5a2a2e', 'the power light, dark'),
     'cart': ('#2a2d38', 'the cartridge'), 'carthi': ('#4a4f63', 'the cartridge, lit'), 'tag': ('#a6d23a', "the cartridge's label"), 'taglo': ('#6c9a2b', "the label's lower band"), 'tagink': ('#fbf2d0', "the label's picture"),
     'pad': ('#8a8c92', 'the joystick'), 'padhi': ('#b4b6bb', 'the joystick, lit'), 'padlo': ('#5f6168', 'the joystick, in shade'), 'ring': ('#6f7178', "the lever's ring"),
     'lever': ('#23252d', 'the lever, and the cable'), 'leverhi': ('#565a66', 'the lever, lit')}
def console(k, light, hold):
    k.trap(40, 70, 28, 106, 12, 118, 'case'); k.trap(40, 41, 28, 106, 28, 106, 'casehi')                       # the top
    k.trap(40, 70, 28, 29, 12, 13, 'casehi'); k.trap(40, 70, 105, 106, 117, 118, 'caselo')
    k.trap(71, 84, 12, 118, 16, 114, 'casehi'); k.trap(83, 84, 16, 114, 16, 114, 'caselo')                       # the slope to the front
    k.trap(85, 87, 17, 113, 19, 111, 'under')
    k.rect(119, 60, 120, 66, 'slotin')                                                                           # the second port, on the right side
    k.rect(50, 43, 82, 53, 'slot'); k.rect(53, 45, 79, 50, 'slotin')                                             # the cartridge slot
    for vx in (32, 87):                                                                                         # two vents
        for i in range(4): k.rect(vx, 44 + 2 * i, vx + 12, 44 + 2 * i, 'vent')
    k.trap(56, 68, 22, 112, 17, 117, 'silver')                                                                   # the label
    k.trap(62, 63, 20, 114, 19, 115, 'red'); k.trap(64, 68, 19, 115, 17, 117, 'blue')
    k.text(26, 56, 'SG-1000', 'red', 3); x = k.text(60, 56, 'SEGA', 'blue', 4)
    for wx, ww in ((48, 14), (64, 10), (76, 9)): k.rect(wx, 66, wx + ww, 66, 'word')                            # "Computer Video Game", too small to read
    k.rect(63, 74, 65, 74, 'on' if light else 'off')                                                             # the power light
    hy = 76 + (1 if hold else 0)
    k.rect(92, hy, 103, hy + 3, 'red'); k.rect(92, hy + 3, 103, hy + 3, 'redlo')                                 # the hold key
    if not hold: k.rect(92, hy, 103, hy, 'on')
def cartridge(k, up):
    y = 22 - up
    k.rect(54, y, 78, 47, 'cart'); k.rect(54, y, 78, y + 1, 'carthi'); k.rect(54, y, 55, 47, 'carthi')
    for i in range(3): k.rect(60, y + 3 + 2 * i, 72, y + 3 + 2 * i, 'carthi')                                    # the grip
    k.rect(58, y + 10, 74, y + 21, 'tag'); k.rect(58, y + 18, 74, y + 21, 'taglo'); k.rect(60, y + 12, 66, y + 16, 'tagink')
def slot_lip(k):
    k.rect(50, 48, 82, 53, 'slot'); k.rect(50, 48, 82, 48, 'slotin')
def joystick(k, lean, left, right):
    k.trap(100, 119, 18, 50, 12, 46, 'pad'); k.trap(100, 101, 18, 50, 18, 50, 'padhi'); k.trap(120, 124, 12, 46, 13, 45, 'padlo')
    k.trap(102, 105, 20, 30, 19, 29, 'blue'); k.rect(21, 106, 28, 106, 'word')                                   # the maker's small label
    k.rect(14 + (1 if left else 0), 106, 16, 112, 'red'); k.rect(48, 104, 50 - (1 if right else 0), 110, 'red') # a key on each side
    bx, by = 36, 112
    k.where(lambda x, y: ((x - bx) / 8.0) ** 2 + ((y - by) / 5.0) ** 2 <= 1, 'ring'); k.where(lambda x, y: ((x - bx) / 5.0) ** 2 + ((y - by) / 3.0) ** 2 <= 1, 'lever')
def lever(k, lean):
    bx, by = 36, 111; tx, ty = bx + lean * 3, 99 + abs(lean)
    k.seg(bx, by, tx, ty, 4.4, 'lever'); k.disc(tx, ty, 2.7, 'lever'); k.put(int(tx - 1), int(ty - 1), 'leverhi'); k.put(int(tx - 1), int(ty), 'leverhi')
def cable(k):
    for a, b in (((24, 100), (22, 95)), ((22, 95), (10, 93)), ((10, 93), (5, 86)), ((5, 86), (5, 66)), ((5, 66), (15, 58))): k.seg(a[0], a[1], b[0], b[1], 2.2, 'lever')
def scene(light, hold, lean, left, right, up):
    s = draw.Sheet(C)
    def piece(f, *a):
        k = draw.Sheet(C); f(k, *a); k.outline('line', 1); s.stamp(k)
    piece(cable); piece(console, light, hold); piece(cartridge, up); piece(slot_lip); piece(joystick, lean, left, right); piece(lever, lean)
    s.outline('line', 1); return s
#                light  hold   lean left   right  up
loop = [('rest', (True, False, 0, False, False, 0), 1300), ('hold', (True, True, 0, False, False, 0), 160), ('rest', (True, False, 0, False, False, 0), 260),
        ('l1',   (True, False, -1, False, False, 0), 60), ('left', (True, False, -2, True, False, 0), 240), ('l1', (True, False, -1, False, False, 0), 50),
        ('over', (True, False, 1, False, False, 0), 60), ('right', (True, False, 2, False, True, 0), 240), ('over', (True, False, 1, False, False, 0), 60),
        ('l1', (True, False, -1, False, False, 0), 70), ('rest', (True, False, 0, False, False, 0), 320),
        ('u1',   (False, False, 0, False, False, 5), 80), ('u2', (False, False, 0, False, False, 11), 110), ('u3', (False, False, 0, False, False, 13), 260),
        ('u2',   (False, False, 0, False, False, 11), 70), ('u1', (False, False, 0, False, False, 5), 60), ('home', (False, False, 0, False, False, -1), 110)]
poses = {}
for n, st, _ in loop: poses.setdefault(n, scene(*st))
box = (2, 6, 123, 126)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'SG1000', 'SG-1000', 'The hold key goes down, the lever goes left and right with a side key each time, and the cartridge is pulled and pushed home; the power light follows it',
           C, poses['rest'], poses, box, 'rest', [(n, ms) for n, _, ms in loop])
print('SG1000', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms')
