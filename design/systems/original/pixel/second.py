#!/usr/bin/python3
"""The second movements of each console: its light, its pad's keys, its joystick. They play in the rest at the end of the loop."""
import os, sys, json
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, 'tools'))
import px, acts
D = px.D
def recolor(box, table): return lambda g: acts.recolor(g, box, table)
def put(x, y, t): return lambda g: acts.put(g, x, y, t)
def sides(case, box):
    """What a stick hid: the cells left and right of it go on behind it."""
    x0, y0, x1, y1 = box; mid = (x0 + x1) // 2
    return lambda x, y: case[y][x0 - 1] if x < mid else case[y][x1]
def lean(box, pivot, n, behind): return lambda g: acts.lean(g, box, pivot, n, behind)
def move(box, dx, dy, fill): return lambda g: acts.move(g, box, dx, dy, fill)

def stick(case, box, n):
    """A stick that leans by n cells at its top. Its own cells are the box without the runs of ground at each row's two ends."""
    x0, y0, x1, y1 = box; ground = set()
    for y in range(y0, y1):
        for xs, side in ((range(x0, x1), [case[y][x] for x in range(x0 - 3, x0)]), (range(x1 - 1, x0 - 1, -1), [case[y][x] for x in range(x1, x1 + 3)])):
            for x in xs:
                if case[y][x] not in side: break
                ground.add((x, y))
    mid = (x0 + x1) // 2; behind = lambda x, y: case[y][x0 - 2] if x < mid else case[y][x1 + 1]      # from beyond the line and the shade round the stick
    return lambda g: acts.lean(g, box, y1, n, behind, lambda x, y: (x, y) not in ground)
def K(P, case, box, g=3, **kw):
    """A key of the coarse design's box, found again on the fine grid. A key too small to find goes darker as a box."""
    x0, y0, x1, y1 = box; fn = P.cap(case, (2 * x0 - g, 2 * y0 - g, 2 * x1 + g, 2 * y1 + g), **kw)
    return fn if len(fn.cells) >= 8 else P.press((2 * x0, 2 * y0, 2 * x1, 2 * y1))
def extra(d, P, case, moves):
    """KEY/play.txt: the console's own keys and what its player does. Lines:
      cap NAME x0 y0 x1 y1 [depth=1] [wide=1] [spread=26] [color=0]   a key that goes down (the key under the middle of the box; wide: all the box)
      tip NAME x0 y0 x1 y1 [edge=1]  with the cap NAME (above this line): the far arm of the cross, which comes up as the near arm goes down
      lean NAME x0 y0 x1 y1 N        a stick that leans N cells at its top (the last row of the box is its foot)
      nudge NAME x0 y0 x1 y1 DX DY   a stick seen from above: its cap moves DX, DY cells inside its ring (the box holds the ring)
      phrase NAME MS NAME MS ...     the play, in order; rest is the still; A+B is two movements at a time. More phrase lines go on.
    -> the phrase, or None"""
    path = os.path.join(d, 'play.txt'); phrase = []
    if not os.path.exists(path): return None
    for line in open(path):
        t = line.split('#')[0].split()
        if not t: continue
        nums = [int(v) for v in t[2:] if v.lstrip('-').isdigit()]; kw = {k: int(v) for k, v in (w.split('=') for w in t[2:] if '=' in w)}
        if t[0] == 'cap': moves[t[1]] = [P.cap(case, tuple(nums[:4]), **kw)]
        elif t[0] == 'tip': moves[t[1]] = moves[t[1]] + [P.lift(case, tuple(nums[:4]), **kw)]
        elif t[0] == 'lean': moves[t[1]] = [stick(case, tuple(nums[:4]), nums[4])]
        elif t[0] == 'nudge': moves[t[1]] = [acts.nudge(case, P.pal, tuple(nums[:4]), nums[4], nums[5])]
        elif t[0] == 'phrase': phrase += [(t[i], int(t[i + 1])) for i in range(1, len(t), 2)]
        else: raise SystemExit('play.txt: ' + line)
    return phrase or None
def played(d, P, case, m, default, pre=''):
    """-> the play (play.txt's phrase, or the default) and its poses, for a console that composes its own loop."""
    play = extra(d, P, case, m) or default
    return [('rest' if n == 'rest' else pre + n, ms) for n, ms in play], {pre + n: sum((m[p] for p in n.split('+')), []) for n, _ in play if n != 'rest'}
# ---- the console's own controls: power off, the game out and in, power on with its light, then play ----
LONG = [('a', 240), ('rest', 90), ('b', 110), ('rest', 80), ('b', 110), ('rest', 140), ('c', 220), ('rest', 200), ('a', 200), ('rest', 100), ('c', 110), ('rest', 80), ('c', 110)]
PADS = [LONG, LONG[:7], [('a', 200), ('rest', 80), ('b', 110), ('rest', 80), ('b', 110), ('rest', 110), ('c', 200)], [('a', 200), ('rest', 80), ('b', 110), ('rest', 90), ('c', 180)]]
STICK = [('left', 320), ('rest', 110), ('right', 260), ('right-a', 110), ('right', 90), ('right-a', 110), ('right', 160), ('rest', 140), ('key-b', 110), ('rest', 90), ('key-b', 110), ('rest', 160), ('left', 240)]
def tail_ms(d):
    sc = json.load(open(os.path.join(d, 'scene.json'))); t = 0
    for n, ms in reversed(sc['frames'][1:]):
        if n != sc['still']: break
        t += ms
    return t
def power(d, moves, play=None, sw_on=None, sw_off=None, key=None, lamp=None, dark=None, half=None, after_on=(), first=(), mid=None, cut=None):
    """moves: {name: [movements]} of the play (a pad: a, b, c). The drawing is the console at rest.
    sw_off / dark: what shows that it is off, when the drawing shows it on (the switch at its other end, the light dark).
    sw_on / lamp: what shows that it is on (the switch moved when the drawing shows it off, the light bright).
    key: a power key that springs back. half: the switch half way. first: [(name, ms)] before the part moves, with power off
    (the open key, the eject key). after_on: [(name, ms)] right after power on (the reset key)."""
    case = px.load(os.path.join(d, 'case.txt')); P = power.P; more = extra(d, P, case, moves)
    if more: play = more
    if lamp and dark: acts.bake(d, [lamp]); lamp = None                                       # one lit level: the still shows the light as bright as it is in play
    if not (sw_off or dark) and (sw_on or lamp) and not (key and not lamp):                    # the drawing shows it off: the design shows it on, as it is when one plays
        def inverse(fn):
            g = [row[:] for row in case]; fn(g); return acts.differ(g, case)
        if key: dark = inverse(lamp); acts.bake(d, [lamp])
        else:
            sw_off = inverse(sw_on) if sw_on else None; dark = inverse(lamp) if lamp else None
            acts.bake(d, [f for f in (sw_on, lamp) if f])
        sw_on = lamp = None
    off = [f for f in (sw_off, dark) if f]; on = [f for f in (sw_on, lamp) if f]; poses = {}; pre = []; post = []
    if off:
        if key: pre.append(('pk', 110)); poses['pk'] = [key]
        elif sw_off and dark:
            if half: pre.append(('halfon', 50)); poses['halfon'] = [half]                      # the knob on its way
            pre.append(('offsw', 80)); poses['offsw'] = [sw_off]                              # the light is still on for a moment
        elif sw_off and half: pre.append(('half', 50)); poses['half'] = [half]
        pre.append(('off', 150)); poses['off'] = off
    if key and not off: pre.append(('pk', 110)); poses['pk'] = [key]                          # no light to show it: the key alone says that power goes off
    for n, ms in first: pre.append(('first-' + n, ms)); poses['first-' + n] = off + moves[n]
    post.append(('off', 150) if off else ('rest', 140))
    if key: post.append(('pk2', 110) if off else ('pk', 110)); poses['pk2' if off else 'pk'] = off + [key]
    elif sw_on:
        if half: post.append(('half', 50)); poses['half'] = [half]
        if lamp: post.append(('sw', 100)); poses['sw'] = [sw_on]
    elif sw_off:
        if half: post.append(('half', 50)); poses['half'] = [half] + ([dark] if dark else [])
        if dark: post.append(('sw', 90)); poses['sw'] = [dark]
    idle = 'on' if on else 'rest'
    if on: poses['on'] = on
    post.append((idle, 200)); end = [(idle, 160)]
    if not off:                                                                               # the drawing shows it off: it goes off again
        if key and on: end.append(('on-pk', 110)); poses['on-pk'] = on + [key]
        elif key: end += [('rest', 120), ('pk', 110)]
        elif sw_on and lamp: end.append(('glow', 90)); poses['glow'] = [lamp]
        elif sw_on and half: end.append(('half', 50))
    fixed = sum(ms for _, ms in post + end + list(after_on)); T = tail_ms(d)
    if play is None: play = next(p for p in PADS if sum(ms for _, ms in p) + fixed <= T)
    for n, ms in list(after_on) + list(play):
        post.append((idle if n == 'rest' else 'on-' + n, ms))
        if n != 'rest': poses['on-' + n] = on + sum((moves[p] for p in n.split('+')), [])
    acts.compose(d, pre=pre, post=post + end, poses=poses, onto=off, mid=mid, cut=cut)

def saturn(d, P, case):
    m = dict(a=[P.press((34, 196, 42, 202))], b=[P.press((101, 200, 109, 207))], c=[P.press((108, 185, 116, 192))], open=[P.cap(case, (114, 118, 147, 130))])
    power(d, m, sw_on=P.cap(case, (70, 112, 88, 126)), lamp=recolor((91, 122, 96, 126), {'h': P.get('#7cf06a', 'power light, on'), 'L': P.get('#7cf06a', 'power light, on')}), first=[('open', 130)])
def dc(d, P, case):
    m = dict(a=[P.key(case, (47, 203, 55, 211))], b=[P.key(case, (95, 196, 106, 208))], c=[P.key(case, (103, 189, 114, 201))], open=[P.key(case, (173, 118, 192, 134), sink=True, four=True)])
    box = (129, 131, 141, 140)
    power(d, m, key=P.key(case, (75, 114, 94, 131), sink=True, four=True), lamp=P.lamp(case, box, '#ffb04a', 'power light, bright'), dark=P.lamp(case, box, '#6e3a1e', 'power light, off'), first=[('open', 130)])
def neocd(d, P, case):
    knob = (37, 198, 53, 216); box = (124, 137, 132, 145)
    m = dict(a=[move(knob, -2, 0, lambda x, y: case[y][x + 2])], b=[P.key(case, (100, 208, 115, 222))], c=[P.key(case, (94, 193, 109, 206))])
    power(d, m, key=P.cap(case, (50, 126, 73, 146)), lamp=P.lamp(case, box, '#ff5a4a', 'power light, bright', sat=40), dark=P.lamp(case, box, '#4a1c24', 'power light, off', sat=40))
def ps1(d, P, case):
    m = dict(a=[K(P, case, (27, 83, 30, 86))], b=[K(P, case, (49, 86, 52, 88))], c=[K(P, case, (45, 83, 48, 85))]); box = (74, 112, 86, 119)
    power(d, m, key=P.key(case, (68, 109, 90, 125), sink=True, four=True), lamp=P.lamp(case, box, '#b4ffd0', 'power light, bright'), dark=P.lamp(case, box, '#3f6a55', 'power light, off'))
def segacd(d, P, case):
    m = dict(a=[P.key(case, (28, 207, 37, 215))], b=[P.key(case, (76, 211, 85, 220))], c=[P.key(case, (87, 207, 96, 216))], reset=[P.cap(case, (75, 103, 99, 114))])
    green = P.get('#7cf06a', 'ready light, on'); red = P.get('#ff4a44', 'light, on')
    ready = lambda g: acts.fill(g, (145, 157, 151, 162), green); access = lambda g: acts.fill(g, (187, 157, 190, 162), red)
    led = P.lamp(case, (154, 99, 162, 106), '#ff4a44', 'light, on', sat=20, inner=True)
    acts.bake(d, [ready, led])                                                                # it is on, as it is when one plays: READY and the power light are lit
    play, poses = played(d, P, case, m, PADS[2]); poses.update({'reset': m['reset'], 'read': [access]})
    post = [('rest', 180), ('read', 90), ('rest', 70), ('read', 90), ('rest', 110), ('read', 320), ('rest', 220)] + play
    acts.compose(d, pre=[('reset', 130), ('rest', 110)], post=post, poses=poses)
def _3do(d, P, case):
    m = dict(a=[P.key(case, (48, 179, 57, 187))], b=[P.key(case, (114, 177, 125, 188))], c=[P.key(case, (126, 173, 137, 184))])
    key = P.key(case, (142, 122, 153, 130)); dx, dy = -21, 16                                  # the key is on the tray's own front: it goes out with it
    def moved(g):
        for (x, y) in key.cells: g[y + dy][x + dx] = P.darker(g[y + dy][x + dx])
    post, poses = played(d, P, case, m, PADS[1], 'play-'); poses['key'] = [key]
    acts.compose(d, pre=[('key', 130)], post=post, poses=poses, cut={'new': (130, [moved])})
def nes(d, P, case):
    m = dict(a=[K(P, case, (25, 102, 29, 105))], b=[K(P, case, (58, 102, 63, 107))], c=[K(P, case, (50, 102, 55, 107))], reset=[P.cap(case, (93, 143, 117, 153), wide=True)])
    play, poses = played(d, P, case, m, PADS[2]); poses['reset'] = m['reset']
    acts.compose(d, post=[('rest', 200), ('reset', 120), ('rest', 180)] + play, poses=poses)
def n64(d, P, case):
    m = dict(a=[K(P, case, (22, 86, 25, 89))], b=[K(P, case, (49, 90, 53, 93))], c=[K(P, case, (45, 85, 48, 90))], reset=[P.cap(case, (181, 83, 202, 99))]); box = (130, 128, 148, 140)
    def fwd(g):                                                                               # the power switch toward the front: its cells go 3 rows down and 2 left in their well
        ins = {}
        for y in range(81, 95):
            xs = [x for x in range(78, 100) if case[y][x] == 'a']; l = min(xs); r = max(xs)
            while case[y][l + 1] == 'a': l += 1
            while case[y][r - 1] == 'a': r -= 1
            ins[y] = (l + 1, r)
        for y in range(81, 95):
            for x in range(*ins[y]):
                sy, sx = y - 3, x + 2
                g[y][x] = case[sy][sx] if sy in ins and ins[sy][0] <= sx < ins[sy][1] else 'c'
    power(d, m, sw_off=fwd, lamp=P.lamp(case, box, '#ff6a6a', 'power light, bright'), dark=P.lamp(case, box, '#5a1a2a', 'power light, off'), after_on=[('reset', 120), ('rest', 140)])
def snes(d, P, case):
    def slid(box):                                                                            # a purple switch goes back: 2 rows up and 1 right; its front shows the well
        x0, y0, x1, y1 = box; cells = [(x, y) for y in range(y0, y1) for x in range(x0, x1) if max(P.pal[case[y][x]]) - min(P.pal[case[y][x]]) >= 50]
        def fn(g):
            for (x, y) in cells: g[y][x] = 'a'
            for (x, y) in cells: g[y - 2][x + 1] = case[y][x]
        return fn
    m = dict(a=[K(P, case, (22, 107, 26, 109))], b=[K(P, case, (57, 106, 62, 110))], c=[P.key(case, (90, 209, 104, 223), color=40)],
             eject=[P.cap(case, (129, 130, 157, 148))], reset=[slid((150, 131, 196, 150))])
    power(d, m, sw_on=slid((84, 131, 131, 150)), first=[('eject', 130)], mid={'l1': m['eject'], 'l2': m['eject']}, after_on=[('reset', 130), ('rest', 140)])
def _gen(d, P, case, m, box, dx, col, led, reset):
    m = dict(m, reset=[P.cap(case, reset)])
    power(d, m, sw_off=acts.slide(case, box, dx, col=col), half=acts.slide(case, box, dx // 2, col=col), lamp=P.lamp(case, led, '#ff5a50', 'power light, bright', sat=20, inner=True), dark=P.lamp(case, led, '#3a1820', 'power light, off', sat=20, inner=True),
          after_on=[('reset', 120), ('rest', 140)])
def genesis(d, P, case):
    _gen(d, P, case, dict(a=[K(P, case, (30, 103, 33, 106))], b=[K(P, case, (61, 98, 66, 103))], c=[K(P, case, (55, 102, 60, 106))]), (75, 122, 84, 126), 13, 74, (151, 129, 161, 139), (74, 138, 96, 148))
def _32x(d, P, case):
    _gen(d, P, case, dict(a=[K(P, case, (24, 103, 28, 106))], b=[K(P, case, (55, 97, 60, 103))], c=[P.key(case, (96, 200, 110, 214), look=3)]), (68, 129, 77, 134), 10, 86, (146, 134, 155, 143), (62, 137, 85, 149))
def sms(d, P, case):
    box = (38, 200, 49, 221); cnt = {}
    for y in range(box[1], box[3]):
        for x in range(box[0], box[2]): cnt[case[y][x]] = cnt.get(case[y][x], 0) + 1
    m = dict(a=[P.press(box, max(cnt, key=cnt.get))], b=[K(P, case, (46, 105, 52, 110))], c=[K(P, case, (56, 105, 62, 110))], pause=[P.cap(case, (171, 105, 208, 112))])
    lab = (29, 150, 55, 157); red = [(x, y) for y in range(lab[1], lab[3]) for x in range(lab[0], lab[2]) if P.pal[case[y][x]][0] > 180 and P.pal[case[y][x]][1] < 110]
    def tint(hexa, name):
        L = P.get(hexa, name)
        def fn(g):
            for (x, y) in red: g[y][x] = L
        return fn
    play = PADS[1][:5] + [('pause', 130), ('rest', 120)] + PADS[1][5:]
    power(d, m, play=play, key=P.cap(case, (31, 157, 54, 168)), lamp=tint('#ff6a6a', 'power light, bright'), dark=tint('#6a1e2a', 'power light, off'))
def neogeo(d, P, case):
    box = BOX['NEOGEO']; L, R = stick(case, box, -6), stick(case, box, 6); A, B = K(P, case, (47, 98, 53, 102)), K(P, case, (52, 93, 58, 97))
    def at(s):                                                                                # the power switch's knob s cells along its track (9 = on)
        def fn(g):
            for y in range(141, 147):
                knob = case[y][51:63]; floor = case[y][68]
                for x in range(51, 72): g[y][x] = floor if (x <= 51 + s - 3 or x >= 63 + s + 2) else 'a'
                if s == 9:
                    for x in range(51, 58): g[y][x] = case[y][65 + x - 51]
                for i, ch in enumerate(knob): g[y][51 + s + i] = ch
        return fn
    m = {'left': [L], 'right': [R], 'right-a': [R, A], 'key-b': [B], 'reset': [P.cap(case, (73, 102, 88, 111))]}
    power(d, m, play=STICK[:8], sw_on=at(9), half=at(4), after_on=[('reset', 120), ('rest', 140)])
def coleco(d, P, case):
    m = dict(a=[K(P, case, (24, 89, 28, 93))], b=[K(P, case, (20, 95, 24, 98))], c=[K(P, case, (21, 100, 25, 103))], reset=[P.cap(case, (207, 100, 220, 113))])
    power(d, m, sw_on=acts.slide(case, (137, 108, 145, 113), 0, -5), after_on=[('reset', 130), ('rest', 140)])
def msx2(d, P, case):
    B = {'k1': (27, 62, 31, 65), 'k2': (38, 62, 42, 65), 'k3': (49, 62, 53, 65), 'k4': (24, 73, 28, 76), 'k5': (44, 62, 48, 65), 'k6': (30, 73, 34, 76)}
    seq = []
    for n in ('k2', 'k4', 'k1', 'k5', 'k6', 'k3', 'k2', 'k6', 'k4', 'k5'): seq += [(n, 100), ('rest', 70)]
    box = (198, 118, 206, 126)
    power(d, {n: [K(P, case, b, 1)] for n, b in B.items()}, play=seq, lamp=P.lamp(case, box, '#ff6a5a', 'power light, bright'), dark=P.lamp(case, box, '#5a1a22', 'power light, off'))
def a2600(d, P, case):
    box = BOX['A2600']; st = lambda n: stick(case, box, n); fire = K(P, case, (20, 90, 27, 95))
    up = acts.stamp(case, (84, 88, 93, 108), (67, 88)); down = acts.stamp(case, (66, 88, 76, 108), (197, 88))     # the power lever up as its neighbour stands; the reset lever down as the power lever lies
    m = {'left1': [st(-4)], 'left': [st(-8)], 'right1': [st(4)], 'right': [st(8)], 'rightfire': [st(8), fire], 'reset': [down]}
    play = [('left1', 60), ('left', 380), ('left1', 60), ('rest', 120), ('right1', 60), ('right', 300), ('rightfire', 110), ('right', 100), ('rightfire', 110), ('right', 180), ('right1', 60)]
    power(d, m, play=play, sw_on=up, after_on=[('reset', 140), ('rest', 140)])
def a7800(d, P, case):
    box = BOX['A7800']; L, R = stick(case, box, -4), stick(case, box, 4); A, B = K(P, case, (42, 97, 48, 103)), K(P, case, (52, 101, 59, 106)); led = (63, 128, 69, 133)
    m = {'left': [L], 'right': [R], 'right-a': [R, A], 'key-b': [B], 'reset': [P.cap(case, (174, 130, 201, 141))]}
    power(d, m, play=STICK[:8], key=P.cap(case, (35, 125, 61, 135)), lamp=P.lamp(case, led, '#ff4a44', 'power light, on', sat=20), after_on=[('reset', 120), ('rest', 140)])
def a5200(d, P, case):
    box = BOX['A5200']; L, R = stick(case, box, -4), stick(case, box, 4); fire = P.key(case, (10, 175, 17, 190))
    power(d, {'left': [L], 'right': [R], 'right-a': [R, fire]}, play=STICK[:8], key=P.press((183, 117, 213, 128)))
def pce(d, P, case):
    m = dict(a=[K(P, case, (20, 102, 25, 108), spread=10)], b=[K(P, case, (56, 103, 61, 108))], c=[K(P, case, (49, 103, 54, 108))])
    def at(n):                                                                                # the power switch n cells along its track
        def fn(g):
            for y in range(151, 159):
                knob = case[y][102:113]
                for x in range(103, 123): g[y][x] = case[y][min(x + 11, 122)] if x < 112 else case[y][118]
                for i, ch in enumerate(knob): g[y][102 + n + i] = ch
        return fn
    power(d, m, sw_on=at(10), half=at(5))
def vb(d, P, case):
    m = dict(a=[K(P, case, (23, 92, 26, 94))], b=[K(P, case, (47, 95, 51, 98))], c=[K(P, case, (42, 96, 46, 99))])
    def on(g):
        for y in range(179, 183):
            knob = case[y][69:80]
            for x in range(69, 73): g[y][x] = case[y][68]
            for i, ch in enumerate(knob): g[y][73 + i] = ch
    power(d, m, sw_on=on)
ARCADE = [('rest', 260), ('test', 150), ('rest', 420), ('service', 120), ('rest', 140), ('service', 120), ('rest', 500), ('service', 120), ('rest', 300), ('service', 120)]      # the test key, then four coins
def aw(d, P, case):
    acts.compose(d, post=ARCADE, poses=dict(test=[P.cap(case, (114, 186, 124, 192))], service=[P.cap(case, (124, 188, 133, 194))]))
def naomi(d, P, case):
    acts.compose(d, post=ARCADE, poses=dict(test=[P.cap(case, (28, 156, 35, 164))], service=[P.cap(case, (36, 156, 43, 164))]))
# a stick's own cells on the fine grid: x0, y0, x1, y1; the last row is its foot
BOX = {'NEOGEO': (53, 169, 74, 198), 'A2600': (60, 146, 79, 191), 'A7800': (62, 163, 79, 181), 'A5200': (34, 157, 45, 180)}
ALL = {'PS1': ps1, 'NES': nes, 'SATURN': saturn, 'DC': dc, 'NEOCD': neocd, 'SEGACD': segacd, '3DO': _3do, 'NEOGEO': neogeo, 'GENESIS': genesis, 'N64': n64, 'SNES': snes, 'SMS': sms,
       '32X': _32x, 'COLECO': coleco, 'MSX2': msx2, 'A2600': a2600, 'A7800': a7800, 'A5200': a5200, 'PCE': pce, 'VB': vb, 'AW': aw, 'NAOMI': naomi}
KIT = {'PS1': 'PS1/make.py', 'NES': 'NES/make.py', 'SATURN': 'SATURN/make.py', 'DC': 'DC/make.py', 'NEOCD': 'NEOCD/make.py', 'SEGACD': 'SEGACD/make.py', '3DO': '3DO/make.py', 'PCE': 'PCE/make.py', 'VB': 'VB/make.py', 'MSX2': 'MSX2/make.py'}
DONE = ('PS1', 'DC')                                 # finished designs: nothing here may change a cell of them
if __name__ == '__main__':
    import subprocess
    os.makedirs(px.WORK, exist_ok=True)
    for key in (sys.argv[1:] or ALL):
        if key in DONE: print(key, 'is finished: its cells are the design; the kit does not draw it again'); continue
        run = lambda c: subprocess.run(['/usr/bin/python3'] + c.split(), cwd=here, check=True, capture_output=True, text=True).stdout.strip()
        run(KIT.get(key, 'carts2.py ' + key))
        d = D(key); P = acts.Pal(d); power.P = P; ALL[key](d, P, px.load(os.path.join(d, 'case.txt')))
        json.dump(getattr(P, 'seen', []), open(os.path.join(px.WORK, 'keys-' + key + '.json'), 'w'))
        print(run(os.path.join('..', '..', '..', 'tools', 'systemart-pixel.py') + ' ' + key)[:90])
