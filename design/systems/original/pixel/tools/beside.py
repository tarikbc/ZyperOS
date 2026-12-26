#!/usr/bin/python3
"""beside.py OUT.png DIR x0 y0 x1 y1 [scale] [pose] [src=FILE.png] [vb=x,y,w,h]: the old drawing (left, smooth) beside the design's cells (right, with a ruler of cell numbers).
DIR is a design folder (its still, or the named pose). Keep the box small enough: both halves together under 1300 px wide."""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import px, acts, ruled, polish
from PIL import Image
SRC = px.SRC
def old(src, box, sc, vb=None):
    a = Image.open(src).convert('RGBA'); bg = Image.new('RGBA', a.size, (60, 62, 66, 255)); bg.alpha_composite(a); W, H = a.size; vb = vb or (0, 0, W, H); f = max(vb[2], vb[3]) / 256.0; ox, oy = vb[0] - (max(vb[2], vb[3]) - vb[2]) / 2, vb[1] - (max(vb[2], vb[3]) - vb[3]) / 2
    c = bg.convert('RGB').crop((int(ox + box[0] * f), int(oy + box[1] * f), int(ox + box[2] * f), int(oy + box[3] * f))); return c.resize(((box[2] - box[0]) * sc, (box[3] - box[1]) * sc), Image.LANCZOS)
def beside(d, box, sc=5, pose=None, src=None, vb=None):
    scn, case, full = acts.load(d); key = scn['key']
    if not src: src, vb = polish.source(key)
    b = ruled.ruled(d, box, sc, grid=full[pose] if pose else None)
    if not src or not os.path.exists(src): return b
    a = old(src, box, sc, vb); s = Image.new('RGB', (a.width + b.width + 4, b.height), (0, 0, 0)); s.paste(a, (0, b.height - a.height)); s.paste(b, (a.width + 4, 0)); return s
if __name__ == '__main__':
    o = dict(v.split('=') for v in sys.argv[1:] if '=' in v); a = [v for v in sys.argv[1:] if '=' not in v]
    s = beside(a[1].rstrip('/'), tuple(int(v) for v in a[2:6]), int(a[6]) if len(a) > 6 else 5, a[7] if len(a) > 7 else None, o.get('src'), list(map(float, o['vb'].split(','))) if 'vb' in o else None); s.save(a[0]); print(a[0], s.size)
