#!/usr/bin/python3
"""posesheet.py OUT.png SCALE 'KEY x0 y0 x1 y1 pose pose ...' ...: one row a design, the box cut out of each named pose (whole cells)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import px, acts
from PIL import Image, ImageDraw
S = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
def row(spec, sc):
    a = spec.split(); d = px.D(a[0].upper()); box = tuple(int(v) for v in a[1:5]); sc_, case, full = acts.load(d); pal = px.load_palette(d + '/palette.txt'); ims = []
    for n in a[5:]:
        im = px.image(full[n], pal).crop(box); bg = Image.new('RGBA', im.size, (60, 62, 66, 255)); bg.alpha_composite(im)
        t = Image.new('RGB', (im.width * sc + 4, im.height * sc + 12), (0, 0, 0)); t.paste(bg.convert('RGB').resize((im.width * sc, im.height * sc), Image.NEAREST), (0, 12))
        ImageDraw.Draw(t).text((1, 0), n, fill=(255, 220, 90)); ims.append(t)
    r = Image.new('RGB', (sum(i.width for i in ims), ims[0].height), (0, 0, 0)); x = 0
    for i in ims: r.paste(i, (x, 0)); x += i.width
    return r
if __name__ == '__main__':
    sc = int(sys.argv[2]); R = [row(s, sc) for s in sys.argv[3:]]
    s = Image.new('RGB', (max(r.width for r in R), sum(r.height for r in R)), (0, 0, 0)); y = 0
    for r in R: s.paste(r, (0, y)); y += r.height
    s.save(sys.argv[1]); print(s.size)
