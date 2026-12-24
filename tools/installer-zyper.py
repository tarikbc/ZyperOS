#!/usr/bin/env python3
"""Zyper for the installer's screens: his head in its looks and his whole
body in Try It's poses, frame by frame, as SVGs in installer/ui/zyper/.

    python3 tools/installer-zyper.py           write them
    python3 tools/installer-zyper.py --check   say if any differs (make check-installer-zyper)

Drawn by ZyperOS's own models, as everywhere he is (DESIGN.md 10): his head
by tools/zyperdef.py's cells(), as tools/genzyper.py draws the web page's,
and his body by the launcher's src/zyperbody.c, through
tools/installer-zyper.c, built here with the computer's compiler ($CC, else
cc). What he holds or wears on top is drawn here, in cells of the same size:
an SD card or a game cartridge in his mouth, headphones; and for the working
screen's scenes (scenes.js) a bone, the paper, a sock or a boot in his mouth,
and those and a fire hydrant on their own (prop-*.svg). The choice tiles'
scenes come from tools/installer-zyper-scenes.py: pose-*.svg, scene-*.svg
and scenes.json.

The heads share one box, so they lay exactly over each other (a blink is
head-shut over head); so do a pose's frames. app.js's ZYPER says how many
frames each pose has and how fast they go. intro-data.js is the opening
scene's (intro.js): his head in each pose and the word's strokes, as data. And mark-blink.svg: the header's
lockup with only his head, eyes shut, laid over it for a blink.
"""
import json
import os
import re
import subprocess
import sys
import tempfile

# (zyperdef and genzyper are ZyperOS's design, in design/tools)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "design", "tools"))
import zyperdef as Z  # noqa: E402
import genzyper as G  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "installer", "ui", "zyper")

HEAD_N = 30
# The looks his head has: (name, cells() pose)
HEADS = (
    ("head", {}),
    ("head-shut", {"shut": True}),
    # Puzzled, at a file the installer doesn't know: his head further over
    ("head-tilt", {"tilt": Z.TILT + 18, "ears": 14.0}),
    # Worried, beside Erase: his tongue in
    ("head-worried", {"tilt": 2.0, "tongue": 0.0}),
    # Tired, when there is a long way to go: eyes shut, mouth shut
    ("head-tired", {"shut": True, "tongue": 0.0, "mouth": 1.0}),
    # Happy: eyes shut, panting
    ("head-happy", {"shut": True, "pant": True}),
    # For what he wears and holds: his mouth shut
    ("head-closed", {"tongue": 0.0}),
)

OUTLINE = Z.hexf(Z.PIXEL_RGB["out"])
LIME = "#bef23c"
LIME_IN = "#7b9934"   # Try It's cape lining, the lime 11 parts to the outline's 9
COLORS = {
    "k": OUTLINE,
    "w": "#f5f4ee",     # the beard's shine
    "d": "#2b3036",     # an SD card's dark body
    "g": "#4a525b",     # its ridge, catching the light
    "a": Z.hexf(Z.PIXEL_RGB["coat"]),
    "c": Z.hexf(Z.PIXEL_RGB["cap"]),
    "L": LIME,
    "l": LIME_IN,
    "y": "#d9a521",     # contacts
    "e": "#8a5a2b",     # earth
    "p": "#e9e4d6",     # newsprint
    "q": "#c94a3a",     # the paper's rubber band
    "b": "#7a4a26",     # an old boot's leather
    "B": "#5a3418",     # ...its sole
    "s": "#f5f4ee",     # a sock
    "t": "#3a7bd5",     # ...its stripe
    "R": "#d8432f",     # a fire hydrant
    "r": "#f2856a",     # ...catching the light
}

# An SD card, upright, as one is held: taller than wide, dark, its corner
# cut at the top right, gold contacts along its top, a lime label, held by
# its foot in his mouth
SD = ("kkkkkk..",
      "kydydyk.",
      "kydydydk",
      "kddddddk",
      "kgLLLLdk",
      "kgLLLLdk",
      "kgLLLLdk",
      "kddddddk",
      "kkkkkkkk")
# A game cartridge: grey, a lime label, its grip lines
CART = ("kkkkkkkk",
        "kaaaaaak",
        "kaLLLLak",
        "kaLLLLak",
        "kaaaaaak",
        "kacacaak",
        "kkkkkkkk")

# What he carries in the working screen's scenes (scenes.js), held across
# his mouth: a bone, the rolled-up paper, a sock, an old boot he dug up
BONE = (".kk.....kk.", "kwwkkkkkwwk", ".kwwwwwwwk.", "kwwkkkkkwwk", ".kk.....kk.")
PAPER = ("kkkkkkkkkkk", "kppqppppqpk", "kppqppppqpk", "kkkkkkkkkkk")
SOCK = ("kkkk....", "ksssk...", "kttsk...", "ksssk...", "ksssskk.", "kssssssk", ".kkkkkkk")
BOOT = ("kkkk.....", "kbbk.....", "kbbk.....", "kbbk.....", "kbbbkkkk.", "kbbbbbbbk", "kBBBBBBBk", "kkkkkkkkk")
# And on their own: those, and the street's fire hydrant
HYDRANT = ("....kkkk....", "...kRRrRk...", "..kRRRRrRk..", "..kkkkkkkk..", "...kRRrRk...", ".kkkRRrRkkk.",
           "kRRkRRrRkRRk", "kRRkRRrRkRRk", ".kkkRRrRkkk.", "...kRRrRk...", "...kRRrRk...", "...kRRrRk...",
           "...kRRrRk...", "...kRRrRk...", "..kkkkkkkk..", "..kRRRRRRk..", "kkkkkkkkkkkk")
PROPS = (("bone", BONE, -1), ("paper", PAPER, 0), ("sock", SOCK, -1), ("boot", BOOT, -2))


class Pic:
    """Cells {(x, y): "#rrggbb"} in a box w x h"""

    def __init__(self, w, h, cells=None):
        self.w, self.h = w, h
        self.cells = dict(cells or {})

    def copy(self):
        return Pic(self.w, self.h, self.cells)

    def put(self, rows, x0, y0):
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                if ch != ".":
                    self.cells[(x0 + i, y0 + j)] = COLORS[ch]
        self.w = max(self.w, x0 + max(len(r) for r in rows))
        self.h = max(self.h, y0 + len(rows))

    def ink(self):
        return {p for p, c in self.cells.items() if c != OUTLINE}

    def svg(self, label):
        out = {}
        for y in range(self.h):
            x = 0
            while x < self.w:
                c = self.cells.get((x, y))
                if c is None:
                    x += 1
                    continue
                e = x
                while self.cells.get((e, y)) == c:
                    e += 1
                out.setdefault(c, []).append("M%d %dh%dv1h-%dz" % (x, y, e - x, e - x))
                x = e
        paths = "".join('<path fill="%s" d="%s"/>' % (c, "".join(d)) for c, d in sorted(out.items()))
        return G.svg_doc((0, 0, self.w, self.h), paths, label)


def heads():
    frames = [(name, G.frame(HEAD_N, **pose)) for name, pose in HEADS]
    box = G.union([f for _, f in frames])
    pics = {}
    for name, (i0, j0, rows) in frames:
        p = Pic(box[2], box[3])
        for y, row in enumerate(rows):
            for x, c in enumerate(row):
                if c is not None:
                    p.cells[(i0 - box[0] + x, j0 - box[1] + y)] = Z.hexf(Z.PIXEL_RGB[c])
        pics[name] = p
    rest, shut = pics["head"], pics["head-shut"]
    # A wink: the eye on the right shut, the left open
    wink = rest.copy()
    mid = rest.w / 2
    for p in set(rest.cells) | set(shut.cells):
        if p[0] >= mid and rest.cells.get(p) != shut.cells.get(p):
            if p in shut.cells:
                wink.cells[p] = shut.cells[p]
            else:
                wink.cells.pop(p, None)
    pics["head-wink"] = wink
    # Where his tongue is, for what goes in his mouth
    tongue = Z.hexf(Z.PIXEL_RGB["tongue"])
    t = [p for p, c in rest.cells.items() if c == tongue]
    tx = (min(x for x, _ in t) + max(x for x, _ in t)) // 2
    ty = min(y for _, y in t)
    closed = pics.pop("head-closed")
    card = closed.copy()
    card.put(SD, tx - 4, ty)
    pics["head-card"] = card
    # Headphones: a lime band over his head from cup to cup
    music = rest.copy()
    ink = rest.ink()
    x0 = min(x for x, _ in ink)
    x1 = max(x for x, _ in ink)
    cy = min(y for _, y in ink) + rest.h * 4 // 10
    band = {}
    for x in range(x0 + 1, x1):
        col = [y for (xx, y) in ink if xx == x]
        if col:
            band[x] = min(col) - 2
    # Smooth it: never lower than the column either side's halfway
    for x in sorted(band):
        music.cells[(x, band[x])] = LIME
        music.cells[(x, band[x] - 1)] = LIME
        music.cells[(x, band[x] - 2)] = OUTLINE
        music.cells.setdefault((x, band[x] + 1), OUTLINE)
    for xc in (x0 - 1, x1 - 1):
        music.put(("kkk", "kLk", "kLk", "kLk", "kLk", "kkk"), xc, cy)
    for x in (x0, x1):
        top = min(band.values())
        for y in range(band.get(x + 1 if x == x0 else x - 1, top), cy):
            music.cells[(x, y)] = LIME
    pics["head-music"] = music
    return pics


def bodies():
    cc = os.environ.get("CC", "cc")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "installer-zyper")
        subprocess.run([cc, "-std=gnu11", "-O1", "-I" + os.path.join(ROOT, "src"), "-o", exe,
                        os.path.join(ROOT, "tools", "installer-zyper.c"),
                        os.path.join(ROOT, "src", "zyperbody.c"),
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
            p = Pic(w, h)
            for y in range(h):
                for x, ch in enumerate(next(lines)):
                    if ch != ".":
                        p.cells[(x, y)] = colors[ch]
            pics[part[1]] = p
    # What he carries, in his mouth: under his nose, the card's top at his
    # mouth's line. The box grows to the right for it, every frame alike
    for name in [n for n in pics if n.startswith("carry-")]:
        p = pics.pop(name)
        ink = p.ink()
        nx = max(x for x, _ in ink)
        ny = max(y for x, y in ink if x == nx)
        for kind, rows in (("card", SD), ("game", CART)):
            q = p.copy()
            # The card stands up from his mouth, its foot at the mouth's
            # line; the cartridge hangs below it as before
            q.put(rows, nx - 3, ny + 1 - (len(rows) - len(CART)) - 3 if kind == "card" else ny + 1)
            q.w = p.w + 4
            pics[name.replace("carry", "carry-" + kind)] = q
    # Prancing with something in his mouth, for the scenes: across it, its
    # middle at his mouth. The box grows to the right for it, every frame
    # alike
    for name in [n for n in pics if n.startswith("prance-")]:
        p = pics[name]
        ink = p.ink()
        nx = max(x for x, _ in ink)
        ny = max(y for x, y in ink if x == nx)
        for kind, rows, dy in PROPS:
            q = p.copy()
            q.put(rows, nx - 3, ny + dy)
            q.w = p.w + 9
            pics[name.replace("prance", "carry-" + kind)] = q
    # Earth thrown up behind him as he digs, a clod a frame along its arc
    for name in [n for n in pics if n.startswith("dig-")]:
        p = pics[name]
        i = int(name.split("-")[1])
        ink = p.ink()
        bx = min(x for x, _ in ink)
        gy = max(y for _, y in ink)
        for k in range(3):
            t = ((i + 2 * k) % 6) / 6
            x = bx - 1 - int(10 * t)
            y = gy - 2 - int(14 * t * (1 - t) * 2)
            p.put(("ee", "ee") if k else ("e",), max(0, x), y)
    return pics


def mark_blink():
    """The header's lockup (res/web/mark.svg, genzyper's svg_lockup) with
    nothing but his head, its eyes shut, in the same box: laid over the
    lockup for a blink"""
    f, box, (hx, hy), _, (W, H) = G.lockup_layout(G.MARK_N, G.MARK_CPX, pad=1)
    shut = G.frame(G.MARK_N, shut=True)
    return G.svg_doc((0, 0, round(W), H), G.svg_cells(shut, box, hx, hy, G.MARK_CPX), "", cells=False)


# The opening scene's poses (intro.js): his head as the OS's start draws it
# (design/tools/genboot.py), asleep, waking, hopping up and panting
INTRO_N = 36
INTRO = {
    "sleep": dict(tilt=0, tongue=0, ears=-8, shut=True),
    "sleep2": dict(tilt=0, tongue=0, ears=-8, shut=True, squash=Z.SQUASH),
    "twitch": dict(tilt=0, tongue=0, ears=2, shut=True),
    "peek": dict(tilt=0, tongue=0, ears=8),
    "awake": dict(tilt=0, tongue=0, ears=6),
    "up1": dict(tilt=-6, tongue=.5, ears=-8),
    "up2": dict(tilt=-10, tongue=1, ears=-12),
    "top": dict(tilt=0, tongue=1, ears=-4),
    "down": dict(tilt=6, tongue=.5, ears=12),
    "land": dict(tilt=10, tongue=.5, ears=-6, squash=Z.SQUASH),
    "rest": dict(tilt=10, tongue=1),
    "pant": dict(tilt=10, tongue=1, pant=True),
    "mid": dict(tilt=4, tongue=1),
    "left": dict(tilt=-10, tongue=1),
    "leftp": dict(tilt=-10, tongue=1, pant=True),
}


def intro_data():
    """The opening scene's drawings, for intro.js: his poses in cells (their
    corner, then rows of colors by number), his box's middle and his face's,
    and the word's pen strokes, a letter each, from the lockup"""
    names = list(Z.PIXEL)

    def cells(pose):
        i, j, rows = Z.cells(INTRO_N, outline=True, **pose)
        return {(i + x, j + y): names.index(c) for y, r in enumerate(rows) for x, c in enumerate(r) if c is not None}

    look = {k: cells(p) for k, p in INTRO.items()}
    # a wink: the eye on the right shut
    rest, shut = look["rest"], cells(dict(tilt=10, tongue=1, shut=True))
    eyes = [p for p in set(rest) | set(shut) if rest.get(p) != shut.get(p)]
    mid = sum(x for x, _ in eyes) / len(eyes)
    look["wink"] = {p: (shut if p in eyes and p[0] > mid else rest).get(p) for p in set(rest) | set(shut)}
    poses = {}
    for k, c in look.items():
        c = {p: v for p, v in c.items() if v is not None}
        x0, y0 = min(x for x, _ in c), min(y for _, y in c)
        x1, y1 = max(x for x, _ in c), max(y for _, y in c)
        poses[k] = [x0, y0, ["".join(str(c.get((x, y), ".")) for x in range(x0, x1 + 1)) for y in range(y0, y1 + 1)]]
    with open(os.path.join(ROOT, "res", "web", "mark.svg")) as f:
        letters = [d for d, attrs in re.findall(r'<path d="([^"]+)"([^>]*)>', f.read()) if "stroke=" in attrs]
    data = {
        "cx": round((Z.ZCX - Z.VX) / Z.VW * INTRO_N, 3), "cy": round((Z.ZCY - Z.VY) / Z.VW * INTRO_N, 3),
        "h": round(Z.ZH / Z.VW * INTRO_N, 3),
        # his whole face's middle: the box's is off to the right, where an ear reaches out of it
        "mx": round(sum(x + .5 for x, _ in rest) / len(rest), 2), "my": round(sum(y + .5 for _, y in rest) / len(rest), 2),
        "rgb": [Z.hexf(Z.PIXEL_RGB[n]) for n in names], "poses": poses,
        "word": [re.findall(r"M[^M]+", d) for d in letters],
    }
    return "// Drawn by tools/installer-zyper.py, for intro.js\nconst ZYPER_INTRO = %s;\n" % json.dumps(data, separators=(",", ":"))


def files():
    out = {"mark-blink.svg": mark_blink(), "intro-data.js": intro_data()}
    for name, p in heads().items():
        out[name + ".svg"] = p.svg("Zyper")
    for name, p in bodies().items():
        out[name + ".svg"] = p.svg("Zyper")
    for name, rows, _ in PROPS + (("hydrant", HYDRANT, 0),):
        p = Pic(0, 0)
        p.put(rows, 0, 0)
        out["prop-" + name + ".svg"] = p.svg("")
    # the choice tiles' scenes (tools/installer-zyper-scenes.py)
    import importlib.util
    spec = importlib.util.spec_from_file_location("izs", os.path.join(os.path.dirname(os.path.abspath(__file__)), "installer-zyper-scenes.py"))
    izs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(izs)
    out.update(izs.files())
    return out


def main():
    check = "--check" in sys.argv[1:]
    want = files()
    have = set(os.listdir(OUT)) if os.path.isdir(OUT) else set()
    if check:
        bad = sorted(n for n in want if n not in have or open(os.path.join(OUT, n)).read() != want[n])
        extra = sorted(have - set(want))
        if bad or extra:
            for n in bad:
                print("installer-zyper: installer/ui/zyper/%s is not what tools/installer-zyper.py draws" % n)
            for n in extra:
                print("installer-zyper: installer/ui/zyper/%s is not one it draws" % n)
            print("  run: python3 tools/installer-zyper.py")
            sys.exit(1)
        print("ok: installer/ui/zyper/'s %d pictures are what tools/installer-zyper.py draws" % len(want))
        return
    os.makedirs(OUT, exist_ok=True)
    for n in have - set(want):
        os.remove(os.path.join(OUT, n))
    for n, doc in want.items():
        with open(os.path.join(OUT, n), "w") as f:
            f.write(doc)
    print("  installer/ui/zyper/: %d pictures" % len(want))


if __name__ == "__main__":
    main()
