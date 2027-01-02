#!/usr/bin/env python3
"""The pictures of the design values (docs/system/design-values.md).

    make native
    make design-values           every pair, into design/illustrations/values/
    python3 design/tools/values-art.py --out DIR [NAME ...]

Each pair is NAME-do.png and NAME-dont.png. The launcher draws the "do": the
script takes a frame of it as tools/readme-shots.py does (headless, on a
demonstration card, with no art of any game) and cuts a part out, not a pixel
changed (the sprite's pair shows it four times as large, each pixel a block).
The "don't" is that same part broken on purpose, one fault at a time:
pieces of the frame moved, or words written again in the launcher's own fonts
and the colors of design/tools/designdef.py. No "don't" is a screen ZyperOS
had.

Over each picture stands a strip with a mark and a word, a tick and "Do" or a
cross and "Don't", and a dashed line goes round a fault that is in one place: a shape and a word
say which is which, never the color alone.

A screen that changed is drawn again by running this again. Where the words a
fault is made from are not where this script looks for them any more, it stops
and names the place. Needs Pillow.
"""
import argparse
import importlib.util
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'design/illustrations/values'
BINARY = ROOT / 'build-native/zyperos'


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# The frames: the card it is on, and the launcher's options
FRAMES = {
    'games': ('demo', ['--menu-tab', '0', '--menu', 'Search Games']),
    'games-next': ('demo', ['--menu-tab', '0', '--menu', 'Play Time']),
    'display': ('demo', ['--menu-tab', '1', '--menu', 'Theme']),
    'help': ('demo', ['--menu-tab', '5', '--menu', 'Controls']),
    'in-game': ('demo', ['--screen', 'games', '--gamemenu', '1', '--gm-tab', '1']),
    'wifi': ('demo', ['--wifi-page']),
    'shelf': ('demo', ['--screen', 'games']),
}
# These are tools/readme-shots.py's own, by its names
README = {'empty': 'empty', 'delete': 'delete-ask', 'downloads': 'downloads'}


def take_frames(folder, names, more=None):
    """{name: the launcher's frame}, 1024x768, in Light. `more` has frames as FRAMES does"""
    shots = module('readme_shots', ROOT / 'tools/readme-shots.py')
    cards = {'demo': folder / 'demo', 'empty': folder / 'empty'}
    shots.demo_card(cards['demo'], None, {'artwork': {}, 'screenshots': []})
    shots.card_dirs(cards['empty'])
    frames = {}
    for name in names:
        if name in README:
            card, _, flags = shots.SHOTS[README[name]]
        else:
            card, flags = {**FRAMES, **(more or {})}[name]
        (cards[card] / 'ZyperOS/.last').write_text('PS1\n' + shots.FOCUS + '.chd\n')
        target = folder / (name + '.png')
        run = subprocess.run([str(BINARY), '--shot', str(target), '--theme', 'light', '--screen', 'systems',
                              '--phase', '3200', '--status', '10:08 24h wifi=off batt=82', '--device', 'pixel2', *flags],
                             cwd=ROOT, env=shots.env_for(cards[card]), text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if run.returncode or not target.is_file():
            sys.exit(f'values-art: the launcher did not draw "{name}":\n{run.stdout}')
        frames[name] = Image.open(target).convert('RGB')
    return frames


# ---- the launcher's fonts and colors -------------------------------------

DEF = module('designdef', ROOT / 'design/tools/designdef.py')
LIGHT = {role: '#' + light for role, light, *_ in DEF.COLORS}
SIZE = {role: size for role, size, *_ in DEF.TYPE}
MENU, META, SUPPORT, CHROME, TITLE = (SIZE[r] for r in ('menu', 'meta', 'support', 'chrome', 'title'))


def font(size, name='menu'):
    return ImageFont.truetype(str(ROOT / f'design/fonts/{name}.ttf'), size)


def write(im, text, x, base, size, color, align='l', face='menu'):
    """Words on their baseline, at the left, middle or right of x"""
    ImageDraw.Draw(im).text((x, base), text, font=font(size, face), fill=LIGHT[color], anchor=align + 's')


def ink(im, box):
    """The box round what is drawn in box, on the ground its corner has"""
    part = im.crop(box)
    ground = part.getpixel((0, 0))
    bands = ImageChops.difference(part, Image.new('RGB', part.size, ground)).split()
    most = ImageChops.lighter(ImageChops.lighter(bands[0], bands[1]), bands[2])
    found = most.point(lambda v: 255 if v > 24 else 0).getbbox()
    if not found:
        sys.exit(f'values-art: nothing is drawn at {box} any more: look at the frame and set the place again')
    return tuple(box[i % 2] + found[i] for i in range(4))


def clear(im, box):
    ImageDraw.Draw(im).rectangle((box[0], box[1], box[2] - 1, box[3] - 1), fill=im.getpixel((box[0], box[1])))


def move(im, box, dx, dy):
    """What is drawn in box, moved"""
    ink(im, box)
    part = im.crop(box)
    clear(im, box)
    im.paste(part, (box[0] + dx, box[1] + dy))


def reword(im, box, text, size, color, align='l', face='menu', base=None):
    """Other words in the place of the ones in box: their ink starts (or, on
    the right, ends) where the old ink did, on the same baseline"""
    left, _, right, bottom = ink(im, box)
    clear(im, box)
    edges = font(size, face).getbbox(text, anchor=align + 's')
    x = left - edges[0] if align == 'l' else right - edges[2]
    write(im, text, x, bottom if base is None else base, size, color, align, face)
    return ink(im, box)


# MENU's panel inside its frame, from side to side; a row's middle, 72 from
# the next; and the line its words stand on, under that middle
PANEL = 56, 968
ROW_BASE = 16


def row(n):
    return 272 + 72 * n


def label(n):
    return 100, row(n) - 30, 540, row(n) + 30


def value(n):
    return 640, row(n) - 30, 930, row(n) + 30


# ---- the strip over a picture and the line round a fault --------------------

BAND = 72


def dashed(draw, box, color, width=5, dash=16, gap=10):
    x0, y0, x1, y1 = box
    for a, b, flat in ((x0, x1, True), (y0, y1, False)):
        at = a
        while at < b:
            end = min(at + dash, b)
            for side in ((y0, y1) if flat else (x0, x1)):
                draw.line((at, side, end, side) if flat else (side, at, side, end), fill=color, width=width)
            at += dash + gap


def finish(part, good, faults=()):
    """The picture with its strip: the mark, the word, and the faults' lines.
    A part is 640 or 1024 across; the strip is the same share of each."""
    k = part.width / 640
    band = round(BAND * k)
    out = Image.new('RGB', (part.width, part.height + band), LIGHT['accent-ink' if good else 'warning'])
    out.paste(part, (0, band))
    draw = ImageDraw.Draw(out)
    for x0, y0, x1, y1 in faults:
        pad = 10
        dashed(draw, (max(4, x0 - pad), max(band + 4, y0 - pad + band),
                      min(out.width - 5, x1 + pad), min(out.height - 5, y1 + pad + band)), LIGHT['warning'])
    white, mid, r = LIGHT['surface'], band / 2, 16 * k
    cx = 24 * k + r
    wide = round(7 * k)
    if good:
        draw.line([(cx - r, mid), (cx - r * .3, mid + r * .7), (cx + r, mid - r * .7)], fill=white, width=wide, joint='curve')
    else:
        for s in (1, -1):
            draw.line([(cx - r * .8, mid - s * r * .8), (cx + r * .8, mid + s * r * .8)], fill=white, width=wide)
    draw.text((cx + r + 16 * k, mid + 13 * k), 'Do' if good else "Don't", font=font(round(38 * k), 'title'), fill=white, anchor='ls')
    return out


def inside(box, crop):
    return box[0] - crop[0], box[1] - crop[1], box[2] - crop[0], box[3] - crop[1]


def below(box, crop, top):
    """A place of a screen, in the picture that has crop of it at top"""
    x0, y0, x1, y1 = inside(box, crop)
    return x0, y0 + top, x1, y1 + top


def stacked(parts):
    """Two parts of screens, one over the other, each under its own line"""
    head, gap = 60, 12
    w = parts[0][1].width
    out = Image.new('RGB', (w, sum(p.height + head for _, p in parts) + gap), LIGHT['ground'])
    at, tops = 0, []
    for words, part in parts:
        write(out, words, 28, at + 43, META, 'text')
        out.paste(part, (0, at + head))
        tops.append(at + head)
        at += head + part.height + gap
    return out, tops


# ---- the pairs ------------------------------------------------------------

def whole(frame, broken, faults):
    return finish(frame, True), finish(broken, False, faults)


def cut(frame, broken, crop, faults):
    return finish(frame.crop(crop), True), finish(broken.crop(crop), False, [inside(f, crop) for f in faults])


def press(f):
    """Speed: Down was pressed. The cursor is on the next row, or nothing happened"""
    crop = PANEL[0], 228, PANEL[1], 384
    before, after = f['games'].crop(crop), f['games-next'].crop(crop)
    good, _ = stacked([('Before the press', before), ('After Down', after)])
    bad, tops = stacked([('Before the press', before), ('After Down', before)])
    return finish(good, True), finish(bad, False, [(28, tops[1] + 12, 882, tops[1] + 76)])


def start(f):
    """Ease of use: a card with no games says what to do"""
    im = f['empty'].copy()
    title = reword(im, (200, 110, 1000, 186), 'Error: no ROMs found', TITLE, 'text', face='title', base=172)
    line = reword(im, (200, 190, 1000, 226), '/mnt/card/Roms is empty (code 2)', SUPPORT, 'text-soft', base=218)
    ImageDraw.Draw(im).rectangle((0, 250, 1023, 690), fill=LIGHT['ground'])
    return whole(f['empty'], im, [(title[0], title[1], max(title[2], line[2]), line[3])])


def question(f):
    """Ease of use: a question says what is lost, and the safe answer is under the cursor"""
    im = f['delete'].copy()
    for box in ((80, 276, 944, 336), (80, 344, 944, 404), (80, 410, 944, 472)):
        ink(im, box)
        clear(im, box)
    write(im, 'Are you sure?', 512, 392, MENU, 'text-dim', 'm')
    clear(im, (160, 508, 420, 574))
    write(im, 'Yes', 288, 558, MENU, 'on-accent', 'm')
    clear(im, (600, 508, 880, 574))
    write(im, 'No', 734, 558, MENU, 'text-soft', 'm')
    return whole(f['delete'], im, [(340, 350, 684, 404), (78, 505, 499, 577)])


def settings(f):
    """Simplicity: four rows, or every switch there is"""
    im = f['in-game'].copy()
    ImageDraw.Draw(im).rectangle((40, 218, 984, 680), fill=LIGHT['surface'])
    rows = [('Scale Mode', 'Integer + Overscan'), ('Filter', 'Bilinear, Pass 2'), ('Filter Strength', '0.35'),
            ('Sync Source', 'Audio Clock'), ('Frame Delay', '4 ms'), ('Buffer Count', '3'),
            ('Gamma Table', 'sRGB (Approx.)'), ('Color Depth', '16-bit Dithered'), ('Thread Affinity', 'Cores 2-3')]
    draw = ImageDraw.Draw(im)
    for n, (name, what) in enumerate(rows):
        base = 262 + 49 * n
        if n == 1:
            draw.rounded_rectangle((52, base - 36, 971, base + 12), 12, fill=LIGHT['accent'])
        write(im, name, 81, base, 34, 'on-accent' if n == 1 else 'text-soft')
        write(im, what, 943, base, 34, 'on-accent' if n == 1 else 'text-dim', 'r')
    return whole(f['in-game'], im, [(66, 232, 958, 668)])


def button(f):
    """Familiarity: X is Details on every screen"""
    a, b = (40, 432, 984, 640), (40, 664, 984, 768)
    im = f['wifi'].copy()
    fault = reword(im, (570, 540, 700, 580), 'Forget', CHROME, 'text-soft')
    good, _ = stacked([('Wi-Fi', f['wifi'].crop(a)), ('A shelf of games', f['shelf'].crop(b))])
    bad, tops = stacked([('Wi-Fi', im.crop(a)), ('A shelf of games', f['shelf'].crop(b))])
    x, details = (528, 543, fault[2], 575), (834, 704, 960, 736)
    return finish(good, True), finish(bad, False, [below(x, a, tops[0]), below(details, b, tops[1])])


def name(f):
    """Familiarity: the row and the page it opens have one name"""
    a, b = (PANEL[0], 380, PANEL[1], 526), (30, 84, 942, 250)
    im = f['downloads'].copy()
    fault = reword(im, (200, 110, 1000, 180), 'Scraper Queue', TITLE, 'text', face='title', base=171)
    good, _ = stacked([('The row in the menu', f['games'].crop(a)), ('The page it opens', f['downloads'].crop(b))])
    bad, tops = stacked([('The row in the menu', f['games'].crop(a)), ('The page it opens', im.crop(b))])
    return finish(good, True), finish(bad, False, [below(fault, b, tops[1])])


def line(f):
    """Details: a label and a value out of line"""
    im = f['display'].copy()
    move(im, label(2), 12, 0)
    move(im, value(3), 0, 9)
    return cut(f['display'], im, (PANEL[0], 228, PANEL[1], 668),
               [ink(im, label(2)), ink(im, (640, row(3) - 24, 930, row(3) + 35))])


def space(f):
    """Details: rows with a different gap each"""
    im = f['help'].copy()
    parts = []
    for n, dy in ((2, -14), (3, 10), (4, -6)):
        box = ink(im, (100, row(n) - 30, 640, row(n) + 32))
        parts.append((im.crop(box), box[0], box[1] + dy))
        ImageDraw.Draw(im).rectangle(box, fill=LIGHT['surface'])
    for part, x, y in parts:
        im.paste(part, (x, y))
    return cut(f['help'], im, (PANEL[0], 228, PANEL[1], 668), [(108, row(1) - 20, 520, row(4) + 14)])


def words(f):
    """Details: words cut to fit"""
    im = f['downloads'].copy()
    a = reword(im, (104, 440, 580, 492), 'Names and D...', MENU, 'text-soft', base=483)
    b = reword(im, (650, 500, 980, 548), '150 to dow...', META, 'text-dim', 'r', base=535)
    return cut(f['downloads'], im, (30, 324, 994, 606), [a, b])


def sprite(f):
    """Details: pixel art at a size that is no whole number of its cells"""
    good = f['downloads'].crop((38, 82, 208, 252))
    small = good.resize((round(good.width * .23), round(good.height * .23)), Image.BILINEAR)
    size = good.width * 4, good.height * 4
    return finish(good.resize(size, Image.NEAREST), True), finish(small.resize(size, Image.BICUBIC), False)


def capital(f):
    """Details: capitals with no rule"""
    im = f['games'].copy()
    for n, text in ((1, 'Play time'), (2, 'random game'), (3, 'DOWNLOADS')):
        reword(im, label(n), text, MENU, 'text-soft', base=row(n) + ROW_BASE)
    return cut(f['games'], im, (PANEL[0], 228, PANEL[1], 540), [(112, row(1) - 20, 456, row(3) + 20)])


PAIRS = {
    'press': (press, ['games', 'games-next']), 'start': (start, ['empty']), 'question': (question, ['delete']),
    'settings': (settings, ['in-game']), 'button': (button, ['wifi', 'shelf']), 'name': (name, ['games', 'downloads']),
    'line': (line, ['display']), 'space': (space, ['help']), 'words': (words, ['downloads']),
    'sprite': (sprite, ['downloads']), 'capital': (capital, ['games']),
}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('names', nargs='*', metavar='NAME', help='these pairs alone: ' + ', '.join(PAIRS))
    ap.add_argument('--out', type=Path, default=OUT)
    args = ap.parse_args()
    for n in args.names:
        if n not in PAIRS:
            ap.error(f'no pair is called {n}')
    if not BINARY.is_file():
        ap.error('run make native first')
    pairs = {n: PAIRS[n] for n in args.names or PAIRS}
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='zyperos-values-') as tmp:
        frames = take_frames(Path(tmp), sorted({x for _, need in pairs.values() for x in need}))
    for n, (draw, _) in pairs.items():
        for end, picture in zip(('do', 'dont'), draw(frames)):
            picture.save(args.out / f'{n}-{end}.png', optimize=True)
    print(f'values-art: {len(pairs)} pairs in {args.out}')


if __name__ == '__main__':
    main()
