"""All Games: a crate with every kind of game in it: two cartridges, a game card and a disc.
The disc turns half a turn while the tall cartridge comes up out of the crate, falls back and settles.
Run from pixel/:  /usr/bin/python3 ALLGAMES/make.py   then   ../../../tools/systemart-pixel.py ALLGAMES"""
import math, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline'),
     'crate': ('#4f5b82', 'the crate'), 'cratehi': ('#7684b3', "the crate's rim, lit"), 'cratelo': ('#3a4363', 'the crate, in shade'), 'slot': ('#232a47', "the crate's grip"),
     'tag': ('#a6d23a', "the crate's tag, and the tall cartridge's label"), 'taglo': ('#6c9a2b', 'lime, in shade'),
     'cart': ('#8a90a6', 'the tall cartridge'), 'carthi': ('#bcc2d3', 'the tall cartridge, lit'), 'cartlo': ('#636a82', 'the tall cartridge, in shade'),
     'blue': ('#4f86d6', 'the short cartridge'), 'bluehi': ('#86b6f2', 'the short cartridge, lit'), 'bluelo': ('#3a67ad', 'the short cartridge, in shade'),
     'paper': ('#fbf2d0', 'a label'), 'red': ('#d9573f', 'the game card'), 'redhi': ('#f58a6a', 'the game card, lit'), 'redlo': ('#a23a34', 'the game card, in shade'),
     'disc': ('#c6ccda', 'the disc'), 'dischi': ('#eef1f7', 'the disc, lit'), 'disclo': ('#9097ab', 'the disc, in shade'),
     'pink': ('#f29ac0', "the disc's sheen"), 'gold': ('#fbcf33', "the disc's sheen, and the card's pins"), 'sky': ('#7fd3ee', "the disc's sheen")}
def piece(s, f):
    k = draw.Sheet(C); f(k); k.outline('line', 1); s.stamp(k)
def tall(lift):
    def f(k):
        x, y = 27, 38 - lift
        k.rect(x, y, x + 19, 104, 'cart'); k.rect(x, y, x + 19, y + 1, 'carthi'); k.rect(x, y, x + 1, 104, 'carthi'); k.rect(x + 18, y + 2, x + 19, 104, 'cartlo')
        for i in range(3): k.rect(x + 5, y + 4 + 3 * i, x + 14, y + 4 + 3 * i, 'cartlo')          # the grip
        k.rect(x + 3, y + 15, x + 16, y + 34, 'tag'); k.rect(x + 3, y + 15, x + 16, y + 18, 'paper'); k.rect(x + 3, y + 31, x + 16, y + 34, 'taglo')
    return f
def short(k):
    x, y = 49, 50
    k.rect(x, y, x + 16, 104, 'blue'); k.rect(x, y, x + 16, y + 1, 'bluehi'); k.rect(x, y, x + 1, 104, 'bluehi'); k.rect(x + 15, y + 2, x + 16, 104, 'bluelo')
    k.rect(x + 3, y + 5, x + 13, y + 20, 'paper'); k.rect(x + 3, y + 5, x + 13, y + 9, 'bluelo')
def card(k):
    x, y = 67, 58
    k.rect(x, y + 2, x + 12, 104, 'red'); k.rect(x + 2, y, x + 12, y + 2, 'red'); k.put(x + 1, y + 1, 'red')            # one corner cut, as a game card has
    k.rect(x + 2, y, x + 12, y, 'redhi'); k.rect(x, y + 3, x, 104, 'redhi'); k.rect(x + 12, y + 1, x + 12, 104, 'redlo')
    k.rect(x + 3, y + 4, x + 10, y + 10, 'paper')
def disc(turn):
    def f(k):
        cx, cy, R = 88.0, 52.0, 23.0
        k.disc(cx, cy, R, 'disc')
        k.where(lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= R * R and (x - cx) + (y - cy) < -17, 'dischi', ('disc',))
        k.where(lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= R * R and (x - cx) + (y - cy) > 19, 'disclo', ('disc',))
        def sheen(x, y, lo, hi):
            r = math.hypot(x - cx, y - cy)
            if not 8.5 <= r <= R - 2.5: return False
            a = (math.degrees(math.atan2(y - cy, x - cx)) - turn) % 180                                              # two fans, opposite each other
            return lo <= a < hi
        for name, lo, hi in (('pink', 0, 11), ('gold', 11, 22), ('sky', 22, 33)):
            k.where(lambda x, y, lo=lo, hi=hi: sheen(x, y, lo, hi), name, ('disc', 'dischi', 'disclo'))
        k.disc(cx, cy, 6.6, 'disclo'); k.disc(cx, cy, 5.0, 'dischi'); k.disc(cx, cy, 2.6, 'line')
    return f
def crate(k):
    k.rect(22, 70, 105, 106, 'crate'); k.rect(22, 70, 105, 73, 'cratehi'); k.rect(22, 74, 105, 75, 'cratelo')            # the rim
    k.rect(22, 70, 23, 106, 'cratehi'); k.rect(104, 72, 105, 106, 'cratelo'); k.rect(24, 104, 105, 106, 'cratelo')
    k.rect(24, 89, 103, 89, 'cratelo')                                                                                # two boards
    k.rrect(50, 80, 77, 85, 3, 'slot')                                                                                # the grip
    k.rect(84, 92, 99, 100, 'tag'); k.rect(84, 99, 99, 100, 'taglo'); k.rect(87, 94, 96, 95, 'line'); k.rect(87, 97, 93, 97, 'line')   # the tag: ALL, as two lines
def scene(lift, turn):
    s = draw.Sheet(C)
    piece(s, disc(turn)); piece(s, tall(lift)); piece(s, short); piece(s, card); piece(s, crate)
    s.outline('line', 1); return s
loop = [('rest', (0, 20), 1300), ('a', (3, 65), 70), ('b', (6, 110), 80), ('top', (7, 155), 100), ('c', (3, 200), 70), ('land', (-1, 200), 80)]
poses = {n: scene(*st) for n, st, _ in loop}
box = (24, 26, 114, 71)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'ALLGAMES', 'All Games', 'In a crate of games the disc turns half a turn while the tall cartridge comes up, falls back and settles',
           C, poses['rest'], poses, box, 'rest', [(n, ms) for n, _, ms in loop])
print('ALLGAMES', len(poses), 'poses', sum(ms for _, _, ms in loop), 'ms')
