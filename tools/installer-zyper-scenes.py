#!/usr/bin/env python3
"""Zyper's scenes on the installer's choice tiles, played by app.js
(scenePlayer): What to do's Update (Tinkering), New Install (Super Zyper
builds a castle) and Add games and files (Bone pile); the ZyperOS page's
Latest release (Best in Show) and Image file (Clone and snap back).

Each scene is frames of layers: Zyper's own frames (installer/ui/zyper/,
tools/installer-zyper.py's bodies()), his extra poses here (drawn by the
launcher's src/zyperbody.c through tools/installer-zyper-poses.c), and the
props drawn here, in cells of the same size. tools/installer-zyper.py writes
them all with its own pictures: pose-*.svg, scene-*.svg and scenes.json.
"""
import importlib.util
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
spec = importlib.util.spec_from_file_location("iz", os.path.join(HERE, "installer-zyper.py"))
iz = importlib.util.module_from_spec(spec)
spec.loader.exec_module(iz)

C = iz.COLORS
C.update({
    "m": "#6d6a5e",   # an old collar
    "M": "#9a968a",   # ...its tag
    "o": "#e0a92a",   # a gold tag
    "O": "#fff3b0",   # ...its shine
    "n": "#c98a4b",   # planks
    "N": "#9c6533",   # ...their grain
    "h": "#3a2a1c",   # the doghouse's door
    "x": "#8d939a",   # wrench and hammer steel
    "X": "#c9ced3",   # ...its shine
    "v": "#b9382b",   # the wagon
    "V": "#e2604c",   # ...catching the light
    "z": "#2b2d2c",   # wheel
    "Z": "#7a7f84",   # ...its hub
    "D": "#8fd3ff",   # sweat
    "G": "#e9ecef",   # a dull card's grey
    "S": "#e8c983",   # sand
    "T": "#c9a35a",   # ...its shade
    "W": "#d9c9a3",   # dust
    "A": "#8d949b",   # a castle's stone
    "E": "#b6bcc2",   # ...catching the light
    "u": "#d8432f",   # the roof
    "U": "#f2856a",   # ...catching the light
    "F": "#e9b48c",   # the judge's hand
    "f": "#c98d63",   # ...its shade
    "J": "#34405e",   # ...the sleeve
    "j": "#4d5c82",   # ...catching the light
})

POSES = iz.bodies()


def extra_poses():
    """His extra poses (installer-zyper-poses.c), by the same model and the same text"""
    import subprocess, tempfile
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "zposes")
        subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-I" + os.path.join(ROOT, "src"), "-o", exe,
                        os.path.join(HERE, "installer-zyper-poses.c"), os.path.join(ROOT, "src", "zyperbody.c"),
                        os.path.join(ROOT, "src", "zyperhead.c"), "-lm"], check=True)
        text = subprocess.run([exe], check=True, capture_output=True, text=True).stdout
    colors, pics = {}, {}
    lines = iter(text.splitlines())
    for line in lines:
        part = line.split()
        if part[0] == "color":
            colors["0123456789abcdef"[int(part[1])]] = "#" + part[2]
        elif part[0] == "frame":
            w, h = int(part[2]), int(part[3])
            q = iz.Pic(w, h)
            for y in range(h):
                for x, ch in enumerate(next(lines)):
                    if ch != ".":
                        q.cells[(x, y)] = colors[ch]
            pics[part[1]] = q
    return pics


NEW = extra_poses()
POSES.update(NEW)
TONGUE = iz.Z.hexf(iz.Z.PIXEL_RGB["tongue"]).lower()
EAR = "#de929e"


def pose(name):
    return POSES[name]


def nose(p):
    ink = p.ink()
    nx = max(x for x, _ in ink)
    ny = max(y for x, y in ink if x == nx)
    return nx, ny


def neck(p):
    """Where his collar goes: the back of his head, where it meets the body"""
    ink = p.ink()
    rows = range(20, 26)
    xs = [min(x for x, y in ink if y == r and x >= 24) for r in rows if any(y == r and x >= 24 for x, y in ink)]
    return min(xs) + 2, 21


sprites = {}


def sprite(name, rows):
    p = iz.Pic(0, 0)
    p.put(rows, 0, 0)
    sprites[name] = p
    return name


def recolor(rows, a, b):
    return tuple(r.replace(a, b) for r in rows)


# ---- props ---------------------------------------------------------------
CART = iz.CART
CARTS = [sprite("cart-" + n, recolor(CART, "L", ch)) for n, ch in (("lime", "L"), ("blue", "t"), ("red", "R"), ("amber", "y"))]
BONE = sprite("bone", iz.BONE)
def bone_at(deg):
    """A bone at an angle: its shaft, a pair of knobs at each end"""
    name = "bone%+d" % deg
    if name in sprites:
        return name
    t = math.radians(deg)
    ux, uy = math.cos(t), math.sin(t)
    vx, vy = -uy, ux
    cells = {}
    for py in range(-9, 10):
        for px in range(-9, 10):
            a = px * ux + py * uy
            b = px * vx + py * vy
            knob = min(math.hypot(a - e, b - sd) for e in (-4.2, 4.2) for sd in (-1.3, 1.3))
            body = (abs(a) <= 4.2 and abs(b) <= 0.9) or knob <= 1.2
            ring = (abs(a) <= 4.6 and abs(b) <= 1.9) or knob <= 2.2
            if body:
                cells[(px, py)] = "w"
            elif ring:
                cells[(px, py)] = "k"
    x0 = min(x for x, _ in cells)
    y0 = min(y for _, y in cells)
    p = iz.Pic(0, 0)
    for (x, y), ch in cells.items():
        p.cells[(x - x0, y - y0)] = C[ch]
    p.w = max(x for x, _ in cells) - x0 + 1
    p.h = max(y for _, y in cells) - y0 + 1
    sprites[name] = p
    return name


BONE_UP = sprite("bone-up", tuple("".join(r[i] for r in iz.BONE) for i in range(len(iz.BONE[0]))))

COLLAR_OLD = sprite("collar-old", ("kkkk.", "kbbk.", "kbbk.", "kbbk.", "kbbk.", "kbbk.", "kkkk.", ".kMk.", "kMMMk", ".kMk.", "..k.."))
COLLAR_NEW = sprite("collar-new", ("kkkk.", "kLLk.", "kLlk.", "kLLk.", "kLlk.", "kLLk.", "kkkk.", ".kOk.", "kooOk", ".kok.", "..k.."))
SPARK = sprite("spark", ("..w..", "..L..", "wLwLw", "..L..", "..w.."))
SPARK_S = sprite("spark-s", (".w.", "wLw", ".w."))
SPARK_Y = sprite("spark-y", ("..O..", "..o..", "OoOoO", "..o..", "..O.."))
DROP = sprite("drop", (".k.", "kDk", "kDk", ".k."))
HEART = sprite("heart", (".kk.kk.", "kRRkRRk", "kRrRRRk", ".kRRRk.", "..kRk..", "...k..."))
CHECK = sprite("check", ("........kk", ".......kLk", "kk....kLk.", "kLk..kLk..", ".kLkkLk...", "..kLLk....", "...kk....."))

# A big SD card standing up, twice the held one
SD2 = tuple("".join(ch * 2 for ch in r) for r in iz.SD for _ in (0, 1))
BIGSD = sprite("sd-big", SD2)
WRENCH = sprite("wrench", ("...........kkk.", "kkkkkkkkkkkXXk.", "kXXXXXXXXXXXk..", "kxxxxxxxxxxxk..", "kkkkkkkkkkkxxk.", "...........kkk."))
HAMMER = sprite("hammer", ("..........kkkkk", "..........kXXXk", "kkkkkkkkkkkxXxk", "knnnnnnnnnkxxxk", "kNNNNNNNNNkxxxk", "kkkkkkkkkkkxxxk", "..........kxxxk", "..........kkkkk"))
PLANK = sprite("plank", ("kkkkkkkkkkkk", "knnnnNnnnnnk", "knNnnnnnNnnk", "kkkkkkkkkkkk"))

# The wagon: its bed and two wheel frames
WAGON_BED = ("k.......................k",
             "kk.....................kk",
             "kVkkkkkkkkkkkkkkkkkkkkkVk",
             "kVVVVVVVVVVVVVVVVVVVVVVVk",
             "kvvvvvvvvvvvvvvvvvvvvvvvk",
             "kvvvvvvvvvvvvvvvvvvvvvvvk",
             "kkkkkkkkkkkkkkkkkkkkkkkkk")
WHEEL = ((".kkk.", "kzZzk", "kZkZk", "kzZzk", ".kkk."), (".kkk.", "kZzZk", "kzkzk", "kZzZk", ".kkk."))
WAGONS = []
for i, wh in enumerate(WHEEL):
    p = iz.Pic(0, 0)
    p.put(WAGON_BED, 0, 0)
    p.put(wh, 2, 7)
    p.put(wh, 18, 7)
    sprites["wagon-%d" % i] = p
    WAGONS.append("wagon-%d" % i)
WAGON_W, WAGON_H = 25, 12
# Its front, drawn again over what's in it, so the load sits inside
sprite("wagon-front", ("kVkkkkkkkkkkkkkkkkkkkkkVk", "kVVVVVVVVVVVVVVVVVVVVVVVk", "kvvvvvvvvvvvvvvvvvvvvvvvk", "kvvvvvvvvvvvvvvvvvvvvvvvk", "kkkkkkkkkkkkkkkkkkkkkkkkk"))


# The doghouse, built in stages: walls from the bottom, the roof, its door,
# its sign
def house(stage):
    W, H = 26, 28
    rows = [["."] * W for _ in range(H)]

    def px(x, y, c):
        if 0 <= x < W and 0 <= y < H:
            rows[y][x] = c
    # walls, y 12..27, x 2..23, in 4 courses of 4 rows from the bottom
    courses = min(stage, 4)
    top = 27 - courses * 4 + 1
    if courses:
        for y in range(top, 28):
            for x in range(2, 24):
                edge = x in (2, 23) or y in (top, 27)
                grain = (y - top) % 4 == 3
                px(x, y, "k" if edge else ("N" if grain else "n"))
    if stage >= 5:   # the roof
        for y in range(0, 12):
            half = y + 1
            for x in range(13 - half, 13 + half):
                edge = x in (13 - half, 13 + half - 1) or y == 11
                px(x, y, "k" if edge else ("U" if x < 13 - half + 3 else "u"))
    if stage >= 6:   # the door
        for y in range(18, 27):
            for x in range(9, 17):
                px(x, y, "k" if x in (9, 16) or y == 18 else "h")
    if stage >= 7:   # the sign over it
        for y in (13, 14, 15):
            for x in range(8, 18):
                px(x, y, "k" if y in (12, 14) or x in (8, 17) else "L")
    return tuple("".join(r) for r in rows)


HOUSE = [sprite("house-%d" % s, house(s)) for s in range(8)]


# ---- scenes --------------------------------------------------------------
def z(name):
    """One of Zyper's frames, from the installer's own folder"""
    return ("Z:" + name, pose(name).w, pose(name).h)


def lay(src, x, y, flip=False, alpha=None):
    if src.startswith("Z:"):
        n = src[2:]
        where = "zyper/pose-" if n in NEW else "zyper/"
        out = [where + n + ".svg", x, y, pose(n).w, pose(n).h, flip]
    else:
        p = sprites[src]
        out = ["zyper/scene-" + src + ".svg", x, y, p.w, p.h, flip]
    if alpha is not None:
        out.append(alpha)
    return out


GROUND = 41
W = 100


def run_at(cells):
    """His running picture once he has gone that far: a gallop's step is 26 cells"""
    return int(abs(cells) / 26.1 * 8) % 8


def walk(frames, name, n, x0, x1, steps, still=(), flip=False, carry=None):
    """Zyper walking from x0 to x1 in steps frames, his frames cycling"""
    # (two cells of ground a frame, his picture by the ground gone by: his paws stay where they are put)
    steps = max(2, math.ceil(abs(x1 - x0) / 2) + 1)
    for i in range(steps):
        x = round(x0 + (x1 - x0) * i / (steps - 1))
        f = "%s-%d" % (name, abs(x - x0) % 12)
        layers = list(still) + [lay("Z:" + f, x, 0, flip)]
        frames.append(layers)


# Add games A: a pile of bones, one brought at a time, to 8
# Thrown on as they come: every one at its own angle, the heap lopsided
PILE = [(x, y, bone_at(d)) for x, y, d in (
    (63, 33, 8), (75, 32, -14), (85, 31, 31), (69, 27, -38), (80, 24, 62),
    (59, 25, 74), (73, 20, 19), (88, 23, -57))]


def bones():
    f = []
    # running with a bone: the run, the bone across his mouth as carry-bone has it
    def run_with(name):
        p = pose(name)
        nx, ny = nose(p)
        return nx, ny

    def trip_in(k, pile, stop):
        if k < 1:
            walk(f, "carry-bone", 8, -26, stop, 7, pile)
        else:   # excited now: running
            steps = math.ceil((stop + 30) / 6.5) + 1
            for i in range(steps):
                x = round(-30 + (stop + 30) * i / (steps - 1))
                nm = "runcarry-%d" % run_at(x + 30)
                nx, ny = run_with(nm)
                f.append(pile + [lay("Z:" + nm, x, 0), lay(BONE, x + nx - 3, ny - 1)])

    def trip_out(k, pile, stop):
        if k < 1:
            walk(f, "walk", 8, stop, -26, 7, pile, flip=True)
        else:
            steps = math.ceil((stop + 34) / 6.5) + 1
            for i in range(steps):
                x = round(stop + (-34 - stop) * i / (steps - 1))
                f.append(pile + [lay("Z:run-%d" % run_at(stop - x), x, 0, True)])

    for k in range(len(PILE)):
        pile = [lay(b, x, y) for x, y, b in PILE[:k]]
        stop = min(PILE[k][0], 64) - 50
        trip_in(k, pile, stop)
        f.append(pile + [lay("Z:sniff-0", stop, 0), lay(PILE[k][2], PILE[k][0], PILE[k][1] - 2)])
        pile = pile + [lay(PILE[k][2], PILE[k][0], PILE[k][1])]
        # a happy hop at each one, a heart once the pile is getting big
        for i in range(6):
            extra = [lay(HEART, stop + 34, 6 - i)] if k >= 4 and i > 1 else []
            f.append(pile + [lay("Z:hop-%d" % i, stop, 0)] + extra)
        if k < len(PILE) - 1:
            trip_out(k, pile, stop)
    pile = [lay(b, x, y) for x, y, b in PILE]
    zx = 10
    # done: a play bow at it
    for i in range(6):
        f.append(pile + [lay("Z:bow-%d" % i, zx, 0)])
    # zoomies: flat out across and back, twice
    for lap in range(2):
        # (the first lap from where he bowed: he had hopped 20 back to start it)
        a = zx if lap == 0 else 0
        for i in range(8):
            f.append(pile + [lay("Z:run-%d" % run_at(i * 6.5), round(min(52, a + i * 6.5)), 0, False)])
        for i in range(9):
            f.append(pile + [lay("Z:run-%d" % run_at(i * 6.5), round(52 - i * 6.5), 0, True)])
    # (back to where he stops)
    walk(f, "walk", 8, 0, zx, 0, pile)
    # chasing his tail: round and round
    for i in range(12):
        f.append(pile + [lay("Z:shake-%d" % (i % 6), zx, 0, i % 4 in (1, 2))])
    # two big jumps, hearts popping
    for i in range(16):
        hearts = [lay(HEART, zx + 26 + (j * 9) - 9, 8 - (i % 8) - j * 2) for j in range(3)] if i >= 4 else []
        f.append(pile + [lay("Z:jump-%d" % (i % 8), zx, 0)] + hearts)
    # flopped down beside the pile, tongue out, thumping his tail
    for i in range(18):
        hearts = [lay(HEART, zx + 30, 12 - (i % 9))] if i % 9 < 7 else []
        f.append(pile + [lay("Z:flop-%d" % (i % 6), zx, 0)] + hearts)
    # Back to the start without a cut (the user, 2026-12-21: the pile had just vanished): the bones tumble off the
    # page, rolling end over end off the right edge one after another; he watches, then runs off left as he does for
    # each bone, and the scene begins again with him bringing the first one in
    order = sorted(range(len(PILE)), key=lambda k: -PILE[k][0])
    bits = {k: [float(PILE[k][0]), float(PILE[k][1]), 0.0, 0.0, None] for k in range(len(PILE))}
    for i in range(60):
        layers = []
        for j, k in enumerate(order):
            b = bits[k]
            if i == j * 2:
                b[2] = 3.0 + (k % 3) * 0.6; b[3] = -2.0; b[4] = 0
            if b[4] is not None:
                b[0] += b[2]; b[1] += b[3]; b[3] += 0.7
                floor = GROUND + 1 - sprites[bone_at((int(PILE[k][2][4:]) // 45 * 45 + (b[4] + 1) * 45) % 360 - 180)].h
                if b[1] > floor:
                    b[1] = floor; b[3] = -b[3] * 0.45
                b[4] += 1
            if b[0] < W:
                deg = PILE[k][2] if b[4] is None else (int(PILE[k][2][4:]) // 45 * 45 + b[4] * 45) % 360 - 180
                layers.append(lay(PILE[k][2] if b[4] is None else bone_at(deg), round(b[0]), round(b[1])))
        if not layers:
            break
        z_ = lay("Z:flop-%d" % (i % 6), zx, 0)
        f.append(layers + [z_])
    # all gone: off he runs, to where he comes in with the first one
    for i in range(1, 9):
        x = round(zx - i * 6.5)
        f.append([lay("Z:run-%d" % run_at(zx - x), x, 0, True)])
    return {"ms": 70, "frames": f}


# Add games C: filling a wagon, then pushing it off
LOAD = [(2, 31), (9, 31), (16, 31), (5, 26), (12, 26), (9, 21)]


def wagon():
    f = []
    wx = 64
    wy = GROUND - WAGON_H + 1
    stop = wx - 44
    for k in range(len(LOAD)):
        load = [lay(CARTS[i % 4], wx + LOAD[i][0], LOAD[i][1]) for i in range(k)]
        still = [lay(WAGONS[0], wx, wy)] + load + [lay("wagon-front", wx, wy)]
        walk(f, "carry-game", 8, -26, stop, 7, still)
        c = CARTS[k % 4]
        f.append(still[:-1] + [lay(c, wx + LOAD[k][0], LOAD[k][1] - 5), still[-1], lay("Z:sniff-0", stop, 0)])
        load.append(lay(c, wx + LOAD[k][0], LOAD[k][1]))
        still = [lay(WAGONS[0], wx, wy)] + load + [lay("wagon-front", wx, wy)]
        f.append(still + [lay("Z:sniff-1", stop, 0)])
        if k < len(LOAD) - 1:
            walk(f, "walk", 8, stop, -26, 7, still, flip=True)
    # full: pushed off to the right, nose to the wagon
    load = [(CARTS[i % 4], LOAD[i][0], LOAD[i][1]) for i in range(len(LOAD))]
    for i in range(16):
        dx = i * 3
        lay_load = [lay(c, wx + dx + x, y) for c, x, y in load]
        layers = [lay(WAGONS[i % 2], wx + dx, wy)] + lay_load + [lay("wagon-front", wx + dx, wy),
                  lay("Z:walk-%d" % (i % 8), stop + 4 + dx, 0)]
        f.append(layers)
    # an empty one rolls in from the left
    for i in range(12):
        x = round(-30 + (wx + 30) * i / 11)
        f.append([lay(WAGONS[i % 2], x, wy), lay("wagon-front", x, wy)])
    return {"ms": 80, "frames": f}


# Update A: a new collar, a sparkle, a shake
def collar():
    f = []

    def at(name, c, extra=()):
        p = pose(name)
        x, y = neck(p)
        return [lay("Z:" + name, 26, 0), lay(c, 26 + x, y)] + list(extra)
    for i in range(12):
        f.append(at("wag-%d" % (i % 6), COLLAR_OLD))
    spots = [(-4, -3), (5, -1), (-2, 6), (6, 7), (1, 10), (-5, 3)]
    for i in range(8):
        p = pose("wag-%d" % (i % 6))
        x, y = neck(p)
        sx, sy = spots[i % len(spots)]
        sp = [lay(SPARK if i % 2 else SPARK_S, 26 + x + sx, y + sy), lay(SPARK_S, 26 + x - sx + 2, y + 9 - sy)]
        f.append(at("wag-%d" % (i % 6), COLLAR_OLD if i < 4 else COLLAR_NEW, sp))
    for i in range(12):
        f.append(at("shake-%d" % (i % 6), COLLAR_NEW))
    for i in range(18):
        sp = [lay(SPARK_S, 26 + 36, 4 + (i // 3) % 2)] if i % 6 < 3 else []
        f.append(at("wag-%d" % (i % 6), COLLAR_NEW, sp))
    return {"ms": 110, "frames": f}


# Update C: tinkering at a card with a wrench held in his mouth by its grip,
# swung with his head as its fulcrum: raised, brought down onto the card,
# three taps, a check mark


def mouth(p):
    """His mouth: the tongue's pixels, its top left, where a grip sits"""
    e = [(x, y) for (x, y), c in p.cells.items() if c.lower() in ("#d67692", TONGUE)]
    return min(x for x, _ in e) + 1, min(y for _, y in e) + 1


def head_angle(p):
    """Which way his head points: from his ear to his mouth, degrees, down
    positive. A tool in his mouth turns with it, his head its fulcrum"""
    ear = [(x, y) for (x, y), c in p.cells.items() if c.lower() == EAR]
    mx, my = mouth(p)
    ex = sum(x for x, _ in ear) / len(ear)
    ey = sum(y for _, y in ear) / len(ear)
    return math.degrees(math.atan2(my - ey, mx - ex))


def held_tool(name, tool_at, base):
    """A tool in his mouth in frame `name`: its angle his head's, offset so
    that with his head level (nod-4) it points at `base`"""
    off = base - head_angle(pose("nod-4"))
    deg = round(head_angle(pose(name)) + off)
    mx, my = mouth(pose(name))
    w, ox, oy = tool_at(deg)
    return w, mx - ox, my - oy, deg, mx, my


WRENCH_L = 15


def wrench_at(deg):
    """The wrench at an angle (down is positive), its grip's end at (0, 0):
    a sprite name and where (0, 0) falls in it"""
    name = "wrench-%+d" % deg
    t = math.radians(deg)
    ux, uy = math.cos(t), math.sin(t)
    jx, jy = ux * WRENCH_L, uy * WRENCH_L
    cells = {}

    def seg(px, py):
        # distance from the handle's line, and along it
        a = px * ux + py * uy
        a = max(0.0, min(WRENCH_L - 2, a))
        return math.hypot(px - a * ux, py - a * uy)
    for py in range(-22, 23):
        for px in range(-4, 24):
            dh = seg(px, py)
            dj = math.hypot(px - jx, py - jy)
            # the jaw's open mouth, facing out along the handle
            ax, ay = px - jx, py - jy
            notch = dj < 2.2 and (ax * ux + ay * uy) > 0.3 and abs(-ax * uy + ay * ux) < 1.0
            if notch:
                continue
            if dh <= 0.9 or dj <= 2.6:
                side = -px * uy + py * ux   # which side of the handle: the top catches light
                cells[(px, py)] = "X" if (side < -0.2 and dj > 2.6) or (dj <= 2.6 and ay < -0.8) else "x"
            elif dh <= 1.9 or dj <= 3.6:
                cells.setdefault((px, py), "k")
    x0 = min(x for x, _ in cells)
    y0 = min(y for _, y in cells)
    pic = iz.Pic(0, 0)
    for (x, y), ch in cells.items():
        pic.cells[(x - x0, y - y0)] = C[ch]
    pic.w = max(x for x, _ in cells) - x0 + 1
    pic.h = max(y for _, y in cells) - y0 + 1
    sprites[name] = pic
    return name, -x0, -y0


HAMMER_L = 13


def hammer_at(deg):
    """The hammer at an angle, its handle's end at (0, 0): a wooden handle,
    a steel head across its end"""
    name = "hammer-%+d" % deg
    t = math.radians(deg)
    ux, uy = math.cos(t), math.sin(t)
    vx, vy = -uy, ux          # across the handle
    cells = {}
    for py in range(-24, 25):
        for px in range(-4, 24):
            a = px * ux + py * uy       # along
            b = px * vx + py * vy       # across
            head = HAMMER_L - 1.6 <= a <= HAMMER_L + 1.6 and -3.6 <= b <= 3.6
            head_o = HAMMER_L - 2.6 <= a <= HAMMER_L + 2.6 and -4.6 <= b <= 4.6
            handle = 0 <= a <= HAMMER_L - 1.6 and abs(b) <= 0.9
            handle_o = -1 <= a <= HAMMER_L - 1.6 and abs(b) <= 1.9
            if head:
                cells[(px, py)] = "X" if a > HAMMER_L + 0.6 or b < -2.6 else "x"
            elif handle:
                cells[(px, py)] = "n"
            elif head_o or handle_o:
                cells.setdefault((px, py), "k")
    x0 = min(x for x, _ in cells)
    y0 = min(y for _, y in cells)
    pic = iz.Pic(0, 0)
    for (x, y), ch in cells.items():
        pic.cells[(x - x0, y - y0)] = C[ch]
    pic.w = max(x for x, _ in cells) - x0 + 1
    pic.h = max(y for _, y in cells) - y0 + 1
    sprites[name] = pic
    return name, -x0, -y0


def card(stage):
    """The card at each stage of its update: dull and small, then bigger, its
    label lime, its contacts gold, at last big and glowing"""
    name = "card-%d" % stage
    if name in sprites:
        return name, sprites[name]
    size = (16, 20, 24, 28)[stage]
    sx, sy = size / 8, size * 9 / 8 / 9
    rows = iz.SD
    if stage == 0:
        rows = recolor(recolor(rows, "L", "G"), "y", "M")
    out = []
    H = round(9 * sy)
    for j in range(H):
        r = rows[min(8, int(j / sy))]
        out.append("".join(r[min(7, int(i / sx))] for i in range(size)))
    p = iz.Pic(0, 0)
    if stage == 3:   # a glow round it, a cell out
        glow = [["."] * (size + 4) for _ in range(H + 4)]
        for j, r in enumerate(out):
            for i, ch in enumerate(r):
                if ch != ".":
                    for dj in range(-2, 3):
                        for di in range(-2, 3):
                            glow[j + 2 + dj][i + 2 + di] = "L" if abs(di) + abs(dj) > 1 or glow[j + 2 + dj][i + 2 + di] == "L" else glow[j + 2 + dj][i + 2 + di]
        p.put(["".join(r) for r in glow], 0, 0)
        p.put(out, 2, 2)
    else:
        p.put(out, 0, 0)
    sprites[name] = p
    return name, p


GLINT = sprite("glint", ("w", "w", "w", "w"))


def tinker():
    f = []
    cx = 62           # the card's left edge, where the wrench lands
    HIT = "nod-8"
    w, tx, ty, deg, mx, my = held_tool(HIT, wrench_at, 0)
    t = math.radians(deg)
    tip = (mx + math.cos(t) * WRENCH_L, my + math.sin(t) * WRENCH_L)
    zx = round(cx - tip[0]) + 1
    hit = (cx - 1, round(tip[1]))
    sparks = []        # live sparks: [x, y, vx, vy, kind, age]

    def frame(name, stage, extra=(), flip_tool=False):
        cn, cp = card(stage)
        off = 2 if stage == 3 else 0
        layers = [lay(cn, cx - off, GROUND + 1 - cp.h)]
        w, ox, oy, _, _, _ = held_tool(name, wrench_at, 0)
        layers += [lay("Z:" + name, zx, 0), lay(w, zx + ox, oy)]
        for sp in sparks:
            layers.append(lay(sp[4], round(sp[0]) - 2, round(sp[1]) - 2))
        layers += list(extra)
        f.append(layers)
        # sparks fly on and fall
        for sp in sparks:
            sp[0] += sp[2]; sp[1] += sp[3]; sp[3] += 0.7; sp[5] += 1
        sparks[:] = [sp for sp in sparks if sp[5] < 4]

    def burst(k):
        for i in range(5 + k):
            a = math.radians(-170 + i * (140 / (4 + k)))
            v = 2.2 + (i % 3) * 0.8
            sparks.append([hit[0], hit[1], math.cos(a) * v, math.sin(a) * v - 0.6,
                           (SPARK, SPARK_S, SPARK_Y)[i % 3], 0])

    def swing(stage, seq, k):
        for n in seq:
            frame("nod-%d" % n if n != 8 else HIT, stage)
            if n == 8:
                burst(k)

    def growing(stage, drops=True):
        # the card pops to its next stage; he shakes, sweat flying off him
        cn, cp = card(stage)
        for i in range(8):
            extra = []
            if i < 3:
                for j in range(6):
                    a = math.radians(j * 60 + i * 20)
                    extra.append(lay(SPARK_S if j % 2 else SPARK, round(cx + cp.w / 2 + math.cos(a) * (cp.w / 2 + 3 + i * 2)) - 2,
                                     round(GROUND - cp.h / 2 + math.sin(a) * (cp.h / 2 + 3 + i * 2)) - 2))
            if drops:
                hx = zx + 30
                for j, (dx, dy) in enumerate(((-3, -2), (5, -4), (1, -6))):
                    extra.append(lay(DROP, hx + dx * (1 + i // 2) - j, 10 + dy + i * i // 3))
            nm = "shake-%d" % (i % 6)
            cn2, cp2 = card(stage)
            off = 2 if stage == 3 else 0
            f.append([lay(cn2, cx - off, GROUND + 1 - cp2.h), lay("Z:" + nm, zx, 0)] + extra)

    for i in range(4):
        frame("nod-%d" % (i % 2), 0)
    # burst 1: three steady hits
    for _ in range(3):
        swing(0, (0, 2, 4, 6, 8, 7, 5, 3, 1), 0)
    growing(1)
    # burst 2: four quicker
    for _ in range(4):
        swing(1, (0, 3, 6, 8, 6, 3), 1)
    growing(2)
    # burst 3: six fast, the card's contacts glinting
    for _ in range(6):
        swing(2, (1, 5, 8, 4), 2)
    growing(3, drops=False)
    # done: the card glowing, sparkles going round it; he hops, thrilled
    cn, cp = card(3)
    for i in range(30):
        a = math.radians(i * 24)
        orbit = [lay(SPARK_S, round(cx + cp.w / 2 - 2 + math.cos(a + k * 2.1) * (cp.w / 2 + 2)) - 1,
                     round(GROUND - cp.h / 2 + math.sin(a + k * 2.1) * (cp.h / 2 + 1)) - 1) for k in range(3)]
        gl = [lay(GLINT, cx + 2 + (i % 12) * 2, GROUND + 1 - cp.h + 3)] if i % 12 < 10 else []
        nm = "hop-%d" % (i % 6) if i < 12 else "thrill-%d" % (i % 6)
        f.append([lay(cn, cx - 2, GROUND + 1 - cp.h), lay("Z:" + nm, zx - 4, 0)] + orbit + gl +
                 [lay(CHECK, cx + cp.w // 2 - 5, 2 - (1 if i % 6 < 3 else 0))])
    # Back to the start without a cut (the user, 2026-12-21: the big card had just become the small one): it shrinks
    # back down a stage at a time, a puff at each, as he steps back to his place and nods
    for stage in (2, 1, 0):
        cn, cp = card(stage)
        for i in range(4):
            puff = [lay(PUFF[min(2, i)], cx + cp.w // 2 - 3, GROUND - cp.h - 3)] if i < 3 else []
            frame("nod-%d" % (i % 2), stage, puff)
    for i in range(2):
        frame("nod-%d" % (i % 2), 0)
    return {"ms": 70, "frames": f}


# New Install A: a doghouse, plank by plank, hammered, roofed, a door, a sign
def doghouse():
    f = []
    hx = 70
    hy = GROUND - 28 + 1
    stop = hx - 50

    def tip(n):
        w, ox, oy, deg, mx, my = held_tool("nod-%d" % n, hammer_at, 0)
        t = math.radians(deg)
        return mx + math.cos(t) * HAMMER_L, my + math.sin(t) * HAMMER_L

    # where he stands to hammer: the nod whose hammer head lands on the
    # wall's top course (the roof's eaves once it's on), his head swinging it
    def aim(stage):
        top = hy + (27 - min(stage, 4) * 4 + 1) if stage <= 4 else hy + 13
        n = min(range(4, 9), key=lambda n: abs(tip(n)[1] + 3 - top))
        x = round(hx + 3 - tip(n)[0])
        return n, x, top

    def hammer(stage, n=2):
        hn, hz, top = aim(stage)
        seq = [k for k in (0, 2, 4, 6, 8) if k < hn] + [hn, max(0, hn - 2), 1]
        for i in range(n):
            for k in seq:
                nm = "nod-%d" % k
                w, ox, oy, _, _, _ = held_tool(nm, hammer_at, 0)
                layers = [lay(HOUSE[stage], hx, hy), lay("Z:" + nm, hz, 0), lay(w, hz + ox, oy)]
                if k == hn:
                    layers += [lay(SPARK, hx + 1, top - 5), lay(SPARK_Y, hx + 6, top - 7), lay(SPARK_S, hx - 3, top - 2)]
                f.append(layers)
    for s in range(4):
        walk(f, "prance", 8, -26, stop, 7, [lay(HOUSE[s], hx, hy)])
        # the plank in his mouth: drawn over his frames as he comes
        for fr in f[-7:]:
            zxp = fr[-1][1]
            n = fr[-1][0].split("/")[-1][:-4]
            nx, ny = nose(pose(n))
            fr.append(lay(PLANK, zxp + nx - 3, ny - 1))
        f.append([lay(HOUSE[s + 1], hx, hy), lay("Z:sniff-0", stop, 0)])
        hammer(s + 1, 1)
        if s < 3:
            walk(f, "walk", 8, stop, -26, 7, [lay(HOUSE[s + 1], hx, hy)], flip=True)
    for s in (5, 6, 7):
        hammer(s, 1)
    for i in range(18):
        f.append([lay(HOUSE[7], hx, hy), lay("Z:wag-%d" % (i % 6), stop - 6, 0)])
    return {"ms": 80, "frames": f}


# ---- New Install A: Super Zyper builds a castle ------------------------------
BLOCK_W, BLOCK_H = 8, 6
BLOCK = sprite("block", tuple(["kkkkkkkk", "kEEEEEEk"] + ["kAAAAAAk"] * 3 + ["kkkkkkkk"]))
BLOCK_L = sprite("block-l", tuple(["kkkkkkkk", "kLLLLLLk"] + ["klllllLk", "kLLLLLLk", "klllllLk"] + ["kkkkkkkk"]))
CRENEL = sprite("crenel", ("kkkk", "kEEk", "kAAk", "kkkk"))
DOOR = sprite("door", (".kkkk.", "khhhhk", "khhhhk", "khhhhk", "khhhhk", "khhhhk", "khhhhk"))
FLAG = sprite("flag", ("kkkkkkkk.", "kEkLLLLLk", "kEkLlLLLk", "kEkLLLLkk", "kEkkkkk..", "kEk......", "kEk......", "kEk......", "kEk......", "kEk......"))
PUFF = [sprite("puff-%d" % i, r) for i, r in enumerate((
    ("..W..", ".WWW.", "WW.WW"),
    (".W..W.", "W.WW.W", ".W..W."),
    ("W....W", "......", "W....W")))]

CX = 54   # the castle's left
BALL = sprite("cannonball", (".kkk.", "kkkEk", "kkkkk", "kkkkk", ".kkk."))


def stone(w, h, seed):
    """A stone block w x h: its top catching the light, a mortar line"""
    rows = []
    for y in range(h):
        r = ""
        for x in range(w):
            if x in (0, w - 1) or y in (0, h - 1):
                r += "k"
            elif y == 1:
                r += "E"
            elif y == h // 2 + 1 and (x + seed) % 6 == 0:
                r += "k"
            else:
                r += "A"
        rows.append(r)
    return tuple(rows)


TOWER = sprite("tower-block", stone(10, 5, 0))
TOWER2 = sprite("tower-block2", stone(10, 5, 3))
WALL = sprite("wall-block", stone(12, 5, 2))
WALL2 = sprite("wall-block2", stone(11, 5, 5))
WALL_TOP = sprite("wall-crenels", tuple(["kkkk...kkkk...kkkk...kk", "kEEk...kEEk...kEEk...kk", "kAAkkkkkAAkkkkkAAkkkkkk"]))
TOWER_TOP = sprite("tower-crenels", ("kkkk.kkkk.kk", "kEEk.kEEk.kk", "kAAkkkAAkkkk"))
CONE = sprite("cone", tuple("".join("k" if x in (6 - i, 6 + i) or i == 6 else ("U" if x < 6 else "u") if 6 - i < x < 6 + i else "." for x in range(13)) for i in range(7)))
PENNANT = sprite("pennant", ("kk....", "kEkkk.", "kEkLLk", "kEkLlkk", "kEkkk..", "kEk....", "kEk...."))
SLIT = sprite("slit", ("kk", "kk", "kk", "kk"))
GATE = sprite("gate", ("..kkkkkk..", ".khhhhhhk.", "khhkhhkhhk", "khhkhhkhhk", "kkkkkkkkkk", "khhkhhkhhk", "khhkhhkhhk", "khhkhhkhhk", "khhkhhkhhk"))
BANNER = sprite("banner", ("kkkkk", "kLLLk", "kLlLk", "kLLLk", "kLkLk", "kk.kk"))

G = GROUND + 1
LT, WX, RT = CX, CX + 10, CX + 33          # left tower, the wall, right tower
# The pieces, in the order he drops them: course by course, the towers and
# the wall between; the towers on up; the battlements; the roofs
CASTLE = []
for row in range(3):
    y = G - 5 * (row + 1)
    CASTLE += [(LT, y, TOWER if row % 2 else TOWER2), (WX, y, WALL if row % 2 else WALL2),
               (WX + 12 if row % 2 else WX + 11, y, WALL2 if row % 2 else WALL), (RT, y, TOWER2 if row % 2 else TOWER)]
for row in range(3, 5):
    y = G - 5 * (row + 1)
    CASTLE += [(LT, y, TOWER if row % 2 else TOWER2), (RT, y, TOWER2 if row % 2 else TOWER)]
CASTLE += [(WX, G - 15 - 3, WALL_TOP), (LT - 1, G - 25 - 3, TOWER_TOP), (RT - 1, G - 25 - 3, TOWER_TOP)]
CASTLE += [(LT - 2, G - 28 - 7, CONE), (RT - 2, G - 28 - 7, CONE)]


def castle(n, door=False, flag=False):
    out = [lay(b, x, y) for x, y, b in CASTLE[:n]]
    if door:
        out += [lay(GATE, WX + 6, G - 9), lay(BANNER, WX + 8, G - 17),
                lay(SLIT, LT + 4, G - 14), lay(SLIT, LT + 4, G - 22), lay(SLIT, RT + 4, G - 14), lay(SLIT, RT + 4, G - 22)]
    if flag:
        out += [lay(PENNANT, LT + 4, G - 35 - 7), lay(PENNANT, RT + 4, G - 35 - 7)]
    return out


def super_zyper():
    f = []
    zx = 6
    for i in range(6):
        f.append([lay("Z:wag-%d" % i, zx, 0)])
    for i in range(6):
        f.append([lay("Z:caping-%d" % i, zx, 0)])
    for i in range(4):
        f.append([lay("Z:takeoff-%d" % i, zx, -i * 2)])
    # passes: across and back, high, dropping two blocks a pass
    falling = []    # [x, y, ty, sprite, age]
    puffs = []      # [x, y, age]
    n = 0
    left = True
    built = 0
    # (the first pass flies on from where he took off, not from off the left edge: he had jumped back there)
    first = True
    while built < len(CASTLE) or falling:
        xs = range(zx, 70, 7) if first else range(-30, 70, 7) if left else range(70, -30, -7)
        first = False
        drops = [CASTLE[i] for i in range(built, min(built + 3, len(CASTLE)))]
        built += len(drops)
        for x in xs:
            # a block let go as he passes over its place
            for d in list(drops):
                if (left and x + 26 >= d[0]) or (not left and x + 22 <= d[0]):
                    falling.append([d[0], 4, d[1], d[2]])
                    drops.remove(d)
            landed = sum(1 for _ in range(0))
            layers = castle(n)
            for b in falling:
                layers.append(lay(b[3], b[0], round(b[1])))
            for pf in puffs:
                layers.append(lay(PUFF[min(2, pf[2])], pf[0], pf[1]))
            layers.append(lay("Z:fly-%d" % (len(f) % 6), x, -8 + round(2 * math.sin(len(f) / 2)), not left))
            f.append(layers)
            for b in falling:
                b[1] += 5
            done = [b for b in falling if b[1] >= b[2]]
            for b in done:
                falling.remove(b)
                n += 1
                puffs.append([b[0] + 1, b[2] + 2, 0])
            for pf in puffs:
                pf[2] += 1
            puffs[:] = [pf for pf in puffs if pf[2] < 3]
        left = not left
    # the last pass: the flag planted
    for i, x in enumerate(range(70, 6, -7)):
        flag = x < CX + 20
        f.append(castle(n, door=True, flag=flag) + [lay("Z:fly-%d" % (len(f) % 6), x, -10, True)])
    # and comes down where he stands as a hero, his takeoff played back (he had jumped there from the air)
    for i, (x, y) in enumerate([(5, -7), (3, -4), (2, -2), (2, 0)]):
        f.append(castle(n, door=True, flag=True) + [lay("Z:takeoff-%d" % (3 - i), x, y, True)])
    # lands a hero, fireworks over the castle
    sparks = []
    for i in range(26):
        if i in (2, 9, 16):
            cx0, cy0 = CX + (4, 38, 21)[i // 7], 4 + (i // 7) * 2
            for k in range(8):
                a = math.radians(k * 45)
                sparks.append([cx0, cy0, math.cos(a) * 2.4, math.sin(a) * 2.4, (SPARK, SPARK_Y, SPARK_S)[k % 3], 0])
        layers = castle(n, door=True, flag=True) + [lay("Z:hero-%d" % (i % 6), 2, 0)]
        for sp in sparks:
            layers.append(lay(sp[4], round(sp[0]) - 2, round(sp[1]) - 2))
            sp[0] += sp[2]; sp[1] += sp[3]; sp[3] += 0.25; sp[5] += 1
        sparks[:] = [sp for sp in sparks if sp[5] < 6]
        f.append(layers)
    # Back to the start without a cut (the user, 2026-12-21: the castle had just vanished as the scene began again):
    # a cannonball comes in from the right and blows the castle apart, every piece flying off the edges; he jumps at
    # the bang, then walks back to where he wagged at the start
    whole = castle(n, door=True, flag=True)
    hit = (CX + 20, G - 16)
    for i in range(8):
        t = i / 7
        bx = round(W + 4 - (W + 4 - hit[0]) * t)
        by = round(hit[1] - 14 * math.sin(math.pi * min(1, t * 0.9 + 0.1)) * (1 - t) - 2)
        f.append(whole + [lay("Z:hero-%d" % (i % 6), 2, 0), lay(BALL, bx - 2, by - 2)])
    bits = []          # [layer, vx, vy]
    for k, l in enumerate(whole):
        cx_, cy_ = l[1] + l[3] / 2, l[2] + l[4] / 2
        dx, dy = cx_ - hit[0], cy_ - hit[1]
        d = max(4, math.hypot(dx, dy))
        v = 3.2 + (k % 4) * 0.9
        bits.append([list(l), dx / d * v + (k % 3 - 1) * 0.6, dy / d * v - 2.6 - (k % 5) * 0.4])
    booms = [(hit[0] - 6, hit[1] - 4, 0), (hit[0] + 4, hit[1] - 8, 1), (hit[0] - 1, hit[1] + 2, 2), (hit[0] + 8, hit[1] + 1, 3)]
    for i in range(16):
        layers = []
        for b in bits:
            l = b[0]
            if -l[3] < l[1] < W and l[2] < 42:
                layers.append([l[0], round(l[1]), round(l[2])] + l[3:])
            l[1] += b[1]; l[2] += b[2]; b[2] += 0.55
        for bx, by, at in booms:
            if at <= i < at + 6:
                layers.append(lay(PUFF[min(2, (i - at) // 2)], bx, by))
        pose_ = "jump-%d" % (i % 8) if i < 8 else "hero-%d" % (i % 6)
        f.append(layers + [lay("Z:" + pose_, 2, 0)])
    walk(f, "walk", 8, 2, 6, 3)
    return {"ms": 70, "frames": f}


# ---- New Install B: Zoomie Zyper whips up a sandcastle -----------------------
def sandcastle(stage):
    """The sand, stage by stage: a heap, a bigger heap, a mound, towers on it,
    a door, a flag"""
    name = "sand-%d" % stage
    if name in sprites:
        return name, sprites[name]
    W, H = 34, 36
    g = [["."] * W for _ in range(H)]

    def fill(test):
        for y in range(H):
            for x in range(W):
                if test(x, y):
                    g[y][x] = "S"
    hts = (5, 9, 13, 13, 13, 13)[stage]
    cxm = W / 2
    fill(lambda x, y: y >= H - hts and abs(x - cxm) <= (W / 2 - 1) * math.sqrt(max(0, 1 - ((H - 1 - y) / hts) ** 2)))
    if stage >= 3:   # towers, each side and the middle
        for tx, th in ((5, 9), (W - 11, 9), (W // 2 - 3, 14)):
            fill(lambda x, y, tx=tx, th=th: tx <= x < tx + 6 and H - 13 - th <= y < H - 12)
            for k in range(3):
                fill(lambda x, y, tx=tx, th=th, k=k: x == tx + k * 2 + 1 and y == H - 13 - th - 1)
    # its shade: the right side of every part
    for y in range(H):
        for x in range(W - 1, -1, -1):
            if g[y][x] == "S" and (x + 1 >= W or g[y][x + 1] == "."):
                g[y][x] = "T"
                if x - 1 >= 0 and g[y][x - 1] == "S":
                    g[y][x - 1] = "T"
                break
    if stage >= 4:   # a doorway
        for y in range(H - 7, H):
            for x in range(W // 2 - 2, W // 2 + 2):
                g[y][x] = "h"
    out = ["".join(r) for r in g]
    p = iz.Pic(0, 0)
    p.put(out, 0, 0)
    # the cell round it
    ink = set(p.cells)
    for (x, y) in list(ink):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            q = (x + dx, y + dy)
            if q not in ink and q[0] >= 0 and q[1] >= 0 and q[1] < H:
                p.cells[q] = C["k"]
    p.w, p.h = W + 1, H
    if stage >= 5:
        p.put(("kkkkk.", "kLLLLk", "kLlLLk", "kkkkk.", "k.....", "k.....", "k....."), W // 2 - 0, H - 13 - 14 - 8)
    sprites[name] = p
    return name, p


def zoomie():
    f = []
    sx = 60
    dust = []   # [x, y, age]

    def scene(stage):
        if stage < 0:
            return []
        n, p = sandcastle(stage)
        return [lay(n, sx, GROUND + 1 - p.h)]
    zx = 4
    for i in range(6):
        f.append([lay("Z:look-%d" % i, zx, 0)])
    for i in range(8):   # a wiggle: down into a bow and up, faster
        f.append([lay("Z:bow-%d" % (i % 6), zx, 0)])
    stage = -1
    for lap in range(6):
        rightward = lap % 2 == 0
        xs = list(range(-10, 64, 9)) if rightward else list(range(64, -12, -9))
        for i, x in enumerate(xs):
            dust.append([x + (2 if rightward else 40), 34, 0])
            layers = scene(stage)
            for d in dust:
                layers.append(lay(PUFF[min(2, d[2])], d[0], d[1] - d[2]))
            layers.append(lay("Z:run-%d" % (i % 8), x, 0, not rightward))
            # dust swirling in toward the sand
            for k in range(3):
                a = math.radians(len(f) * 40 + k * 120)
                layers.append(lay(PUFF[k % 3], sx + 14 + round(math.cos(a) * 16), 22 + round(math.sin(a) * 6)))
            f.append(layers)
            for d in dust:
                d[2] += 1
            dust[:] = [d for d in dust if d[2] < 3]
        stage = min(5, stage + 1)
    # skids to a stop, tongue flapping, a burst of dust
    for i in range(4):
        f.append(scene(5) + [lay("Z:skid-%d" % i, 18 - i * 2, 0)] + [lay(PUFF[min(2, i)], 18 + 10 - i * 3, 34 - i)])
    for i in range(10):
        f.append(scene(5) + [lay("Z:thrill-%d" % (i % 6), 12, 0)])
    # flops down beside it, panting
    for i in range(18):
        hearts = [lay(HEART, 40, 10 - (i % 9))] if i % 9 < 7 else []
        f.append(scene(5) + [lay("Z:flop-%d" % (i % 6), 10, 0)] + hearts)
    return {"ms": 70, "frames": f}


# ---- the ZyperOS page ---------------------------------------------------
# Latest release: Best in Show. A podium, the judge's hand, a rosette
PODIUM_W, PODIUM_H = 28, 7
def podium():
    rows = []
    for y in range(PODIUM_H):
        r = ""
        for x in range(PODIUM_W):
            edge = x in (0, PODIUM_W - 1) or y in (0, PODIUM_H - 1)
            r += "k" if edge else ("L" if y == 1 else ("E" if x < 4 else "A"))
        rows.append(list(r))
    for y, line in enumerate((".w", "ww", ".w", ".w")):   # a 1 on its front
        for x, ch in enumerate(line):
            if ch == "w":
                rows[2 + y][13 + x] = "w"
    return tuple("".join(r) for r in rows)
PODIUM = sprite("podium", podium())
HAND = sprite("hand", (
    "...kkkkkkkk.kkkkkkk",
    "..kFFFFFFFFkkjjjjjj",
    ".kFFFFFFFFFFkJJJJJJ",
    "kFFFFFFFFFFFkJJJJJJ",
    ".kkkkkfFFFFFkJJJJJJ",
    ".....kfffffkkJJJJJJ",
    "......kkkkkk.kkkkkk"))
ROSETTE = sprite("rosette", (
    "..kkkkk..", ".kLlLlLk.", "kLlooolLk", "kLoOOOoLk", "kLooOooLk", "kLlooolLk", ".kLlLlLk.", "..kkkkk..",
    "..kLkLk..", "..kLkLk..", ".kLk.kLk.", ".kk...kk."))
HUFF = sprite("huff", (".k.", "kyk", "kyk", "kyk", ".k.", "kyk", ".k."))
CONFETTI = [sprite("conf-" + c, (c + c, c + c)) for c in "Ltyw"] + [sprite("conf-r", ("RR", "RR"))]


def best_in_show():
    import random
    rnd = random.Random(7)
    f = []
    PX = 66                                   # the podium's left
    pod = [lay(PODIUM, PX, GROUND + 1 - PODIUM_H)]
    SX = 6                                    # where he stands to be judged
    # trots in, head high
    walk(f, "prance", 8, -44, SX, 0, pod)
    for i in range(8):
        f.append(pod + [lay("Z:show-%d" % (i % 6), SX, 0)])
    nx, ny = nose(pose("show-0"))
    # the judge's hand: in from the right to his mouth; he grins
    hx = SX + nx + 1
    for i, x in enumerate((100, 88, 76, hx + 4, hx, hx, hx, hx, hx, hx, hx + 6, 84, 100)):
        held = 3 <= i <= 10
        f.append(pod + [lay("Z:grin-%d" % (i % 4) if held else "Z:show-%d" % (i % 6), SX, 0), lay(HAND, x, ny - 2)])
    # ...then in from the left to his tail; he looks back, offended
    tx = SX + 10
    for i, x in enumerate((-20, -12, tx - 18, tx - 16, tx - 16, tx - 16, tx - 16, tx - 16, tx - 18, -12, -20)):
        held = 2 <= i <= 8
        layers = pod + [lay("Z:look-%d" % (i % 6) if held else "Z:show-%d" % (i % 6), SX, 0), lay(HAND, x, 16, True)]
        if held and i > 3:
            layers.append(lay(HUFF, SX + 40, 6))
        f.append(layers)
    # the rosette pinned on his chest; confetti and camera flashes
    rx, ry = SX + 34, 24
    for i, y in enumerate((-12, -2, 8, 16, ry)):
        f.append(pod + [lay("Z:show-%d" % (i % 6), SX, 0), lay(ROSETTE, rx, y), lay(HAND, rx + 6, y + 2)])
    conf = []
    def party(layers, k):
        if k % 2 == 0:
            for _ in range(2):
                conf.append([rnd.randrange(0, W), -2, rnd.choice(CONFETTI), rnd.choice((-1, 0, 1))])
        for c in conf:
            layers.append(lay(c[2], c[0], c[1]))
            c[1] += 2; c[0] += c[3] if k % 3 == 0 else 0
        conf[:] = [c for c in conf if c[1] < GROUND]
        if k % 7 in (1, 2):
            sx, sy = [(20, 4), (84, 8), (52, 2), (8, 12)][(k // 7) % 4]
            layers.append(lay(SPARK if k % 7 == 1 else SPARK_S, sx, sy))
        return layers
    k = 0
    for i in range(14):
        f.append(party(pod + [lay("Z:thrill-%d" % (i % 6), SX, 0), lay(ROSETTE, rx, ry)], k)); k += 1
    # hops up onto the podium
    TX, TY = PX + 14 - 28, -PODIUM_H
    for i in range(6):
        t = i / 5
        x = round(SX + (TX - SX) * t); y = round(TY * t)
        f.append(party(pod + [lay("Z:hop-%d" % i, x, y), lay(ROSETTE, x + 34, y + ry - 2 - round(10 * math.sin(math.pi * t)))], k)); k += 1
    for i in range(26):
        f.append(party(pod + [lay("Z:proud-%d" % (i % 6), TX, TY), lay(ROSETTE, TX + 34, TY + ry)], k)); k += 1
    # Back to the start without a cut (the user, 2026-12-21: he had jumped from the podium back off the left): he hops
    # down off its far side and prances off the right edge with his rosette, the last confetti settling; the scene
    # begins again with him trotting in from the left
    def falling(layers):
        for c in conf:
            layers.append(lay(c[2], c[0], c[1]))
            c[1] += 2
        conf[:] = [c for c in conf if c[1] < GROUND]
        return layers
    DX = TX + 24
    for i in range(6):
        t = i / 5
        x = round(TX + (DX - TX) * t); y = round(TY * (1 - t) - 6 * math.sin(math.pi * t))
        f.append(falling(pod + [lay("Z:hop-%d" % i, x, y), lay(ROSETTE, x + 34, y + ry)]))
    x = DX
    i = 0
    while x < W or conf:
        x += 2
        f.append(falling(pod + ([lay("Z:prance-%d" % ((x - DX) % 12), x, 0), lay(ROSETTE, x + 34, ry)] if x < W else [])))
        i += 1
    return {"ms": 70, "frames": f}


# Image file: Zyper copied, a lime see-through Zyper, snapping back in
def ghost(name):
    gname = "g-" + name
    if gname in sprites:
        return gname
    p = pose(name)
    q = iz.Pic(p.w, p.h)
    out = C["k"].lower()
    for xy, col in p.cells.items():
        h = col.lstrip("#")
        r, g, b = (int(h[i:i + 2], 16) for i in (0, 2, 4))
        lum = (0.3 * r + 0.59 * g + 0.11 * b) / 255
        q.cells[xy] = "#3f5a10" if col.lower() == out or lum < 0.12 else "#e6ff9e" if lum > 0.7 else "#bef23c" if lum > 0.4 else "#8fb82a"
    sprites[gname] = q
    return gname


def file_icon():
    W_, H_ = 15, 18
    rows = []
    for y in range(H_):
        r = ""
        for x in range(W_):
            fold = x - (W_ - 6) + 5 - y
            if x > W_ - 6 and y < 5 and x - (W_ - 6) > y:
                r += "."
            elif x == 0 or y == H_ - 1 or x == W_ - 1 or y == 0 or (x - (W_ - 6) == y and y < 5):
                r += "k"
            elif x >= W_ - 6 and y <= 5 and x - (W_ - 6) <= y and y == 5:
                r += "k"
            elif 9 <= y <= 12:
                r += "L" if y in (9, 10) else "l"
            elif y in (3, 5, 7) and 2 <= x <= (8 if y == 3 else 11):
                r += "M"
            elif y == 15 and 2 <= x <= 7:
                r += "M"
            else:
                r += "w"
        rows.append(r)
    return tuple(rows)
FILE = sprite("file-img", file_icon())
FILE_LIT = sprite("file-img-lit", tuple(r.replace("w", "O") for r in file_icon()))


def clone():
    f = []
    FX = 84
    fl = lambda lit=False: [lay(FILE_LIT if lit else FILE, FX, GROUND + 1 - 18)]
    ZX = 37
    nx, ny = nose(pose("sniff-0"))
    # beside his file, then a sniff at it
    for i in range(8):
        f.append(fl() + [lay("Z:wag-%d" % (i % 6), ZX, 0)])
    for i in range(8):
        f.append(fl() + [lay("Z:sniff-%d" % i, ZX, 0)])
    # it lights up; a copy of him slides out to the left
    for i in range(4):
        f.append(fl(i % 2 == 0) + [lay("Z:look-0", ZX, 0), lay(SPARK, FX + 2 + (i % 2) * 8, 18 + i * 2)])
    CX = -8
    for i in range(7):
        x = round(ZX + (CX - ZX) * i / 6)
        f.append(fl() + [lay(ghost("look-0"), x, 0, False, 0.35 + 0.05 * i), lay("Z:look-0", ZX, 0)])
    # he turns round: face to face. The mirror routine, the copy half a beat late
    me = lambda n, flip=True: lay("Z:" + n, ZX, 0, flip)
    cp = lambda n: lay(ghost(n), CX, 0, False, 0.55)
    seq = ["tilt-%d" % (i % 6) for i in range(12)] + ["wag-%d" % (i % 6) for i in range(12)]
    for i, n in enumerate(seq):
        f.append(fl() + [cp(seq[max(0, i - 3)]), me(n)])
    # a double take
    for n, flip in (("look-2", False), ("look-3", False), ("look-4", True), ("look-5", True), ("look-0", True)):
        f.append(fl() + [cp("wag-0"), me(n, flip)])
    # a third one starts to come; he shakes his head, it fizzles
    for i in range(10):
        a = (0.15, 0.3, 0.2, 0.4, 0.3, 0.45, 0.2, 0.1, 0.05, 0)[i]
        layers = fl() + [cp("wag-%d" % (i % 6)), lay(ghost("look-0"), 56, -2, False, a) if a else None,
                         me("shake-%d" % (i % 6))]
        if i >= 6:
            layers.append(lay(SPARK_S, 70 + (i % 2) * 8, 14 + i))
        f.append([l for l in layers if l])
    # he goes into the copy, not it into him (the user, 2026-12-21: the copy is the main one now): he slides to it,
    # fading, as it firms up
    for i, x in enumerate((ZX - 4, ZX - 12, CX + 22, CX + 12, CX + 5, CX)):
        f.append(fl() + [lay(ghost("look-0"), CX, 0, False, round(0.6 + 0.07 * i, 2)), lay("Z:look-0", x, 0, True, round(1 - 0.16 * i, 2))])
    # a flash, and the copy is him: a wobble, sparks
    for i in range(6):
        layers = fl() + [lay("Z:boing-%d" % i, CX, 0)]
        if i < 3:
            layers += [lay(SPARK, CX + 4 - i * 4, 10 - i * 2), lay(SPARK_S, CX + 36 + i * 4, 12 - i * 2)]
        f.append(layers)
    # back over to his file, to where the scene begins, wagging
    walk(f, "walk", 8, CX, ZX, 7, fl())
    for i in range(12):
        f.append(fl() + [lay("Z:wag-%d" % (i % 6), ZX, 0)])
    return {"ms": 70, "frames": f}


def files():
    """Every picture the scenes use and scenes.json, by file name"""
    import json
    scenes = {"bones": bones(), "tinker": tinker(), "super": super_zyper(), "show": best_in_show(), "clone": clone()}
    out = {}
    for n, p in NEW.items():
        out["pose-" + n + ".svg"] = p.svg("Zyper")
        if n.startswith("runcarry-"):
            nx, ny = nose(p)
            for kind, rows, dy in iz.PROPS + (("card", iz.SD, iz.SD and len(iz.CART) - len(iz.SD) - 2), ("game", iz.CART, 1)):
                q = p.copy()
                q.put(rows, nx - 3, ny + dy)
                q.w = p.w + (4 if kind in ("card", "game") else 9)
                out["dash-" + kind + "-" + n.split("-")[1] + ".svg"] = q.svg("Zyper")
    used = {l[0] for s in scenes.values() for f in s["frames"] for l in f}
    for n, p in sprites.items():
        if "zyper/scene-" + n + ".svg" in used:
            out["scene-" + n + ".svg"] = p.svg("")
    for s in scenes.values():
        s["w"], s["h"] = W, 42
    out["scenes.json"] = json.dumps(scenes, separators=(",", ":"), sort_keys=True) + "\n"
    return out
