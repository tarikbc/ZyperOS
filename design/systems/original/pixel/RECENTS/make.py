"""Recents: a desk clock. Its hands wind back an hour, pass their stop, settle, and run forward again.
Run from pixel/:  /usr/bin/python3 RECENTS/make.py   then   ../../../tools/systemart-pixel.py RECENTS"""
import math, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline, and the hands'), 'rim': ('#a6d23a', 'the rim'), 'rimhi': ('#d6f277', 'the rim, lit'),
     'rimlo': ('#6c9a2b', 'the rim, in shade'), 'rimin': ('#4a7024', "the rim's inner edge"), 'face': ('#fbf2d0', 'the face'),
     'facelo': ('#d8cdaa', "the rim's shadow on the face"), 'tick': ('#8d8877', 'a minute mark'), 'hub': ('#e5484d', 'the pin of the hands'),
     'hubhi': ('#ff8d86', 'the pin, lit'), 'shine': ('#fffdf0', 'light on the glass'), 'glint': ('#f4ffc4', "light on the rim's edge"), 'foot': ('#3a4160', 'a foot'), 'foothi': ('#59618a', 'a foot, lit')}
CX, CY = 64.0, 63.0
def at(deg, r): return CX + r * math.sin(math.radians(deg)), CY - r * math.cos(math.radians(deg))   # 0 = twelve, clockwise
def body():
    s = draw.Sheet(C)
    for deg in (148, 212):                                               # two feet, under the rim
        a, b = at(deg, 36), at(deg, 49); s.seg(a[0], a[1], b[0], b[1], 7, 'foot'); s.seg(a[0] - 1, a[1], b[0] - 1, b[1] - 1, 2, 'foothi')
    s.rect(60, 17, 67, 24, 'rim'); s.rect(60, 17, 67, 18, 'rimhi'); s.rect(66, 19, 67, 24, 'rimlo')   # the knob on top
    s.disc(CX, CY, 40, 'rim')
    s.where(lambda x, y: (x - CX) ** 2 + (y - CY) ** 2 <= 1600 and (x - CX) + (y - CY) < -22, 'rimhi', ('rim',))
    s.where(lambda x, y: (x - CX) ** 2 + (y - CY) ** 2 <= 1600 and (x - CX) + (y - CY) > 26, 'rimlo', ('rim',))
    s.disc(CX, CY, 34.2, 'rimin'); s.disc(CX, CY, 32.6, 'face')
    s.where(lambda x, y: (x - CX - 3) ** 2 + (y - CY - 3) ** 2 > 30.2 ** 2, 'facelo', ('face',))
    for h in range(12):
        a, b = at(30 * h, 25.5 if h % 3 == 0 else 27.5), at(30 * h, 30)
        s.seg(a[0], a[1], b[0], b[1], 3.2 if h % 3 == 0 else 1.6, 'line' if h % 3 == 0 else 'tick', ('face', 'facelo'))
    for k in (0, 1):                                                     # light on the glass, two short strokes
        a, b = at(52 + 9 * k, 12 + 7 * k), at(34 + 9 * k, 22 + 2 * k); s.seg(a[0], a[1], b[0], b[1], 1.7, 'shine', ('face',))
    for deg in range(296, 334, 2):                                       # light on the rim's upper left edge
        a = at(deg, 38.4); s.put(int(a[0]), int(a[1]), 'glint')
    s.outline('line', 2)
    return s
def hands(s, minute, hour):
    """minute: 0..11, the mark it points at; hour: degrees of the hour hand."""
    s = s.copy(); only = ('face', 'facelo', 'tick', 'line', 'hub', 'hubhi', 'shine')
    a = at(hour, 14.5); s.seg(CX, CY, a[0], a[1], 4.4, 'line', only)
    a = at(30 * minute, 22.5); s.seg(CX, CY, a[0], a[1], 3.1, 'line', only)
    s.disc(CX, CY, 3.4, 'line'); s.disc(CX, CY, 2.1, 'hub'); s.put(62, 61, 'hubhi'); s.put(63, 61, 'hubhi'); s.put(62, 62, 'hubhi')
    return s
B = body(); poses = {}; HOUR = 305.0                                     # ten past ten
def pose(i):                                                             # i minutes of five wound back
    n = 'w%02d' % i if i >= 0 else 'over'
    poses.setdefault(n, hands(B, (2 - i) % 12, HOUR - 10 * min(3, max(0, i) // 4 if i < 12 else 3))); return n
back = [110, 80, 60, 50, 45, 45, 45, 45, 50, 60, 80, 110]; fwd = [90, 70, 50, 40, 40, 40, 40, 40, 40, 50, 70]
frames = [(pose(0), 1600)] + [(pose(i), back[i - 1]) for i in range(1, 12)]
poses['past'] = hands(B, 1, HOUR - 30)                                   # past its stop, an hour back
poses['back'] = hands(B, 2, HOUR - 30)
frames += [('past', 110), ('back', 700)] + [(pose(i), fwd[11 - i]) for i in range(11, 0, -1)]
poses['over'] = hands(B, 3, HOUR + 3)                                    # past ten past ten, then it settles
frames += [('over', 90)]
box = (38, 37, 89, 88)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'RECENTS', 'Recents', 'The clock winds back an hour, passes its stop, and runs forward again',
           C, poses['w00'], poses, box, 'w00', frames)
print('RECENTS', len(poses), 'poses', sum(ms for _, ms in frames), 'ms')
