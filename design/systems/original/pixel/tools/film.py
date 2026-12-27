#!/usr/bin/python3
"""film.py KEY [KEY...]: the whole loop, frame by frame, as sheets in work/film/.
KEY-new-N.png: every frame of the new loop in order (equal neighbours joined), name and ms on each, cut to the moving region plus a margin.
KEY-old.png: the shipped loop's own frames from the checkout, the same way (for comparison only).
KEY-still.png: the old source drawing (left) beside the new still (right), whole frame."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import px, acts
from PIL import Image, ImageDraw
S = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); REPO = os.path.join(px.HOME, '..'); MAIN = os.path.join(px.WORK, 'main')      # the loops as main has them, put there to compare: git archive origin/main design/systems/original/animations
BG = (60, 62, 66, 255)
def tiles(ims, labels, sc, maxw=1240, maxh=1500):
    w, h = ims[0].width * sc + 4, ims[0].height * sc + 14; per = max(1, maxw // w); rows = max(1, maxh // h); out = []
    for s in range(0, len(ims), per * rows):
        part = ims[s:s + per * rows]; sheet = Image.new('RGB', (min(per, len(part)) * w, -(-len(part) // per) * h), (0, 0, 0)); d = ImageDraw.Draw(sheet)
        for i, im in enumerate(part):
            bg = Image.new('RGBA', im.size, BG); bg.alpha_composite(im.convert('RGBA')); x, y = i % per * w, i // per * h
            sheet.paste(bg.convert('RGB').resize((im.width * sc, im.height * sc), Image.NEAREST), (x, y + 14)); d.text((x + 2, y + 1), labels[s + i], fill=(255, 220, 90))
        out.append(sheet)
    return out
def grow(r, m=10): return (max(0, r[0] - m), max(0, r[1] - m), min(256, r[0] + r[2] + m), min(256, r[1] + r[3] + m))
def film(key):
    d = px.D(key); o = os.path.join(px.WORK, 'film'); os.makedirs(o, exist_ok=True); names = []
    if os.path.exists(d + '/scene.json'):
        sc_, case, full = acts.load(d); pal = px.load_palette(d + '/palette.txt'); fr = []
        for n, ms in sc_['frames']:
            if fr and fr[-1][0] == n: fr[-1][1] += ms
            else: fr.append([n, ms])
        box = grow(sc_['region']) if sc_.get('region') else (0, 0, 256, 256); t = 0; ims, labels = [], []
        for i, (n, ms) in enumerate(fr): ims.append(px.image(full[n], pal).crop(box)); labels.append('%d %s %dms @%d' % (i + 1, n, ms, t)); t += ms
        sc = 3 if (box[2] - box[0]) * 3 <= 420 else 2
        for i, s in enumerate(tiles(ims, labels, sc)): p = '%s/%s-new-%d.png' % (o, key, i + 1); s.save(p); names.append(p)
        still = px.image(full[sc_['still']], pal)
    else: still = None
    mj = MAIN + '/%s.json' % key
    if os.path.exists(mj):
        m = json.load(open(mj)); at = Image.open(MAIN + '/%s.png' % key).convert('RGBA'); b = m.get('motion_bounds'); box = grow(b) if b else (0, 0, 256, 256); fr = []
        for f in m['frames']:
            if fr and fr[-1][0] == f['tile']: fr[-1][1] += f['ms']
            else: fr.append([f['tile'], f['ms']])
        t = 0; ims, labels = [], []
        for i, (tile, ms) in enumerate(fr):
            x, y = tile % m['cols'] * 256, tile // m['cols'] * 256; ims.append(at.crop((x, y, x + 256, y + 256)).crop(box)); labels.append('%d t%d %dms @%d' % (i + 1, tile, ms, t)); t += ms
        if len(ims) > 30: ims, labels = ims[::2], labels[::2]
        for i, s in enumerate(tiles(ims, labels, 2, maxh=1300)): p = '%s/%s-old-%d.png' % (o, key, i + 1); s.save(p); names.append(p)
    src = REPO + '/source/%s.png' % key
    if os.path.exists(src):
        a = Image.open(src).convert('RGBA'); bg = Image.new('RGBA', a.size, BG); bg.alpha_composite(a); a = bg.convert('RGB').resize((640, 640), Image.LANCZOS)
        if still is None: still = Image.open(REPO + '/animations/%s-still.png' % key).convert('RGBA')
        bg = Image.new('RGBA', still.size, BG); bg.alpha_composite(still); b = bg.convert('RGB').resize((640, 640), Image.NEAREST)
        s = Image.new('RGB', (1284, 640), (0, 0, 0)); s.paste(a, (0, 0)); s.paste(b, (644, 0)); p = '%s/%s-still.png' % (o, key); s.save(p); names.append(p)
    return names
if __name__ == '__main__':
    for k in sys.argv[1:]: print(k, ' '.join(os.path.basename(n) for n in film(k)))
