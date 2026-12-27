#!/usr/bin/python3
"""The cartridge consoles on the fine grid. The case and the cartridge are the old drawings' own cells
(256 a side, one palette). The cartridge is one rigid layer: it moves by whole cells on its rail and the
slot's edge hides what is inside. Places and travel are the old renderer's own figures, in its 1254 px frame.
carts2.py [KEY ...]"""
import os, sys, json
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, 'tools'))
from PIL import Image, ImageDraw
import px, sample, traykit
SRC = px.SRC
TMP = px.WORK; os.makedirs(TMP, exist_ok=True)
M = {
 '32X':     dict(crop=[55, 300, 1138, 681], width=310, at=[589, 34], travel=[0, 150], lip=[[551, 278], [930, 278]], file='32X-cartridge-v2.png'),
 'A2600':   dict(crop=[248, 202, 759, 891], width=178, at=[579, 220], travel=[0, 132], lip=[[568, 509], [770, 509]]),
 'A5200':   dict(crop=[138, 250, 976, 791], width=250, at=[583, 145], travel=[0, 151], shearY=.055, lip=[[553, 437], [846, 459]]),
 'A7800':   dict(crop=[247, 260, 753, 819], width=278, at=[549, 28], travel=[0, 125], shearY=.012, lip=[[521, 368], [846, 373]]),
 'GENESIS': dict(crop=[107, 352, 1042, 625], width=300, at=[622, 122], travel=[0, 149], lip=[[609, 404], [941, 404]]),
 'N64':     dict(crop=[154, 348, 946, 570], width=334, at=[539, 78], travel=[0, 135], lip=[[520, 358], [882, 358]]),
 'NEOGEO':  dict(crop=[138, 208, 976, 855], width=490, at=[474, -105], travel=[0, 235], lip=[[438, 344], [1000, 344]], vb=[-70, -140, 1394, 1394]),
 'PCE':     dict(crop=[202, 375, 862, 531], width=235, at=[658, 690], travel=[68, -145], shearX=.23, mode='card', lip=[[745, 615], [925, 623]]),
 'SMS':     dict(crop=[188, 322, 878, 802], width=300, at=[693, 117], travel=[0, 150], lip=[[672, 479], [1015, 479]]),
 'VB':      dict(crop=[155, 443, 947, 382], width=250, at=[406, 631], travel=[56, -114], shearX=-.14, mode='underside'),
 'COLECO':  dict(crop=[231, 229, 791, 829], width=191, at=[785, 199], travel=[0, 137], lip=[[780, 487], [984, 487]], slot=[[785, 474], [978, 474], [978, 487], [785, 487]]),
 'MSX2':    dict(crop=[150, 401, 956, 590], width=235, at=[793, 207], travel=[0, 158], lip=[[775, 501], [1060, 501]], mode='flap'),
 'AW':      dict(src=[[515, 398], [991, 548], [270, 650]], dst=[[492, 348], [786, 421], [308, 551]], rect=[250, 390, 760, 490], lift=210, file='AW-cartridge.png',
                 front=[[[275, 544], [306, 544], [475, 593], [475, 624], [576, 653], [610, 680], [835, 680], [835, 705], [275, 705]]]),
 'NAOMI':   dict(src=[[500, 510], [1100, 532], [191, 794]], dst=[[390, 373], [785, 390], [125, 699]], rect=[175, 500, 955, 380], lift=210, file='NAOMI-rom-case.png',
                 front=[[[0, 692], [125, 692], [563, 718], [740, 741], [1254, 741], [1254, 1254], [0, 1254]]]),
 'SNES':    dict(crop=[246, 216, 1044, 660], width=400, at=[548, 115], travel=[0, 275], lip=[[0, 570], [1254, 570]],
                 poly=[[246, 322], [281, 280], [386, 266], [386, 243], [422, 216], [1146, 216], [1155, 265], [1254, 266], [1290, 302], [1290, 824], [1260, 873], [246, 873]]),
}
BOUNDS = {'32X': [575, 25, 340, 260], 'A2600': [570, 210, 200, 305], 'A5200': [575, 135, 270, 330], 'A7800': [540, 20, 300, 360], 'GENESIS': [615, 115, 315, 295],
          'N64': [530, 70, 350, 295], 'NEOGEO': [465, -115, 510, 465], 'PCE': [650, 605, 315, 245], 'SMS': [685, 110, 320, 375], 'VB': [380, 485, 355, 255],
          'COLECO': [775, 190, 215, 305], 'MSX2': [755, 195, 320, 320], 'SNES': [0, 0, 1254, 1254], 'AW': [0, 0, 1254, 1254], 'NAOMI': [0, 0, 1254, 1254]}
UNDER = [[[280, 120], [1140, 120], [1140, 570], [850, 603], [610, 595], [430, 590], [280, 520]], [[610, 590], [850, 590], [1150, 1150], [800, 1200], [600, 770]]]
FLAP = [[779, 442], [1055, 442], [1055, 499], [765, 499], [765, 461]]
NAMES = {'32X': 'Sega 32X', 'A2600': 'Atari 2600', 'A5200': 'Atari 5200', 'A7800': 'Atari 7800', 'GENESIS': 'Sega Genesis', 'N64': 'Nintendo 64', 'NEOGEO': 'Neo Geo',
         'PCE': 'PC Engine', 'SMS': 'Sega Master System', 'VB': 'Virtual Boy', 'COLECO': 'ColecoVision', 'MSX2': 'MSX2', 'SNES': 'Super Nintendo', 'AW': 'Atomiswave', 'NAOMI': 'NAOMI'}
TEXT = {'AW': 'The cartridge is lifted out of its bay and put back on its connector; the test key, then two coins on the service key', 'NAOMI': 'The ROM case is lifted off its connectors, put back and pressed home; the test key, then two coins on the service key', 'PCE': 'The card is pulled out of the front slot, put back and pushed home', 'VB': 'The Game Pak is pulled out of the slot under the visor, put back and pushed home'}
T = 'The cartridge is pulled up out of the top slot, put back on the connector, and seated with a push'

def inside(poly, x, y):
    r = False
    for i in range(len(poly)):
        (x1, y1), (x2, y2) = poly[i], poly[(i + 1) % len(poly)]
        if (y1 > y) != (y2 > y) and x < x1 + (y - y1) * (x2 - x1) / (y2 - y1): r = not r
    return r

def layers(key, m):
    """-> case cells, cartridge cells (at the up place), letters; both on the frame's 256 grid."""
    vb = m.get('vb', [0, 0, 1254, 1254]); W, H = int(vb[2]), int(vb[3])
    case = Image.new('RGBA', (W, H)); case.alpha_composite(Image.open(f'{SRC}/{key}.png').convert('RGBA'), (int(-vb[0]), int(-vb[1])))
    if m.get('mode') == 'flap':                      # the slot cover stands open while a cartridge is in: the old renderer's own open cover
        d = ImageDraw.Draw(case); sh = 14 * (1 - 0.2079) / 57; dd = 0.2079 - 1.25 * 0.9781
        d.polygon([tuple(p) for p in FLAP], fill='#11131c')
        up = [(x + sh * (y - 442), 442 + dd * (y - 442)) for x, y in FLAP]
        d.polygon(up, fill='#303340'); d.line(up + [up[0]], fill='#676976', width=7)
    if m.get('src'):                                 # a flat part laid on the board by one fixed projection; it only lifts
        (s0, s1, s2), (d0, d1, d2) = m['src'], m['dst']
        ux, uy, vx, vy = s1[0] - s0[0], s1[1] - s0[1], s2[0] - s0[0], s2[1] - s0[1]; det = ux * vy - uy * vx
        ax, ay, bx, by = d1[0] - d0[0], d1[1] - d0[1], d2[0] - d0[0], d2[1] - d0[1]
        A, B, Cc, D = (ax * vy - bx * uy) / det, (ay * vy - by * uy) / det, (bx * ux - ax * vx) / det, (by * ux - ay * vx) / det
        E, F = d0[0] - A * s0[0] - Cc * s0[1] - vb[0], d0[1] - B * s0[0] - D * s0[1] - m['lift'] - vb[1]
        art = Image.open(f"{SRC}/{m['file']}").convert('RGBA'); rx, ry, rw, rh = m['rect']
        keep = Image.new('L', art.size, 0); keep.paste(255, (rx, ry, rx + rw, ry + rh)); art.putalpha(Image.composite(art.getchannel('A'), Image.new('L', art.size, 0), keep))
        dt = A * D - B * Cc
        cart = art.transform((W, H), Image.AFFINE, (D / dt, -Cc / dt, (-D * E + Cc * F) / dt, -B / dt, A / dt, (B * E - A * F) / dt), Image.NEAREST)
        a, b = os.path.join(TMP, key + '-case.png'), os.path.join(TMP, key + '-cart.png'); case.save(a); cart.save(b)
        grids, letters = sample.sample({'case': a, 'cart': b}, 256, None, 20, 14)
        os.remove(a); os.remove(b)
        return grids['case'], grids['cart'], letters
    sx, sy, sw, sh_ = m['crop']; s = m['width'] / sw
    art = Image.open(f"{SRC}/{m.get('file', key + '-cartridge.png')}").convert('RGBA')
    if m.get('poly'):                                # only the cartridge's own outline of the drawing
        mask = Image.new('L', art.size, 0); ImageDraw.Draw(mask).polygon([tuple(p) for p in m['poly']], fill=255)
        art.putalpha(Image.composite(art.getchannel('A'), Image.new('L', art.size, 0), mask))
    art = art.crop((sx, sy, sx + sw, sy + sh_)).resize((m['width'], round(sh_ * s)), Image.NEAREST)
    shx, shy = m.get('shearX', 0), m.get('shearY', 0); det = 1 - shx * shy; ax, ay = m['at'][0] - vb[0], m['at'][1] - vb[1]
    cart = art.transform((W, H), Image.AFFINE, (1 / det, -shx / det, (-ax + shx * ay) / det, -shy / det, 1 / det, (shy * ax - ay) / det), Image.NEAREST)
    a, b = os.path.join(TMP, key + '-case.png'), os.path.join(TMP, key + '-cart.png'); case.save(a); cart.save(b)
    grids, letters = sample.sample({'case': a, 'cart': b}, 256, None, 20, 14)
    os.remove(a); os.remove(b)
    return grids['case'], grids['cart'], letters

WEIGHT = {'A2600': 4, 'COLECO': 4, 'SMS': 5, 'GENESIS': 5, '32X': 5, 'N64': 5, 'SNES': 5, 'A7800': 5, 'A5200': 5, 'NEOGEO': 7, 'AW': 7, 'NAOMI': 8}   # fast frames of the pull: a heavy part takes more
GAP = {'SNES': 5, 'NEOGEO': 5}                       # cells of air between the pulled part's foot and the slot's lip (6 if not named)
def make(key):
    import polish, motion, acts
    m = M[key]; d = px.D(key); os.makedirs(d, exist_ok=True)
    vb = m.get('vb', [0, 0, 1254, 1254]); k = 256 / vb[2]; C = lambda p: ((p[0] - vb[0]) * k, (p[1] - vb[1]) * k)
    if m.get('src'): m = dict(m, travel=[0, m['lift']])
    case, cart, letters = layers(key, m)
    with open(os.path.join(d, 'palette.txt'), 'w') as f:
        for c, L in sorted(letters.items(), key=lambda kv: kv[1].swapcase()): f.write(f'{L} #{c[0]:02x}{c[1]:02x}{c[2]:02x}\n')
    case = polish.case(case, d, key)                 # the clean case with its hand-set cells (touch.txt)
    polish.colors(d, 'slot.txt'); case = polish.touch(case, os.path.join(d, 'slot.txt'))      # the empty slot as a place: dark inside, a lit near lip
    cart = polish.part(cart, d)                      # the cartridge's own layer (part-touch.txt), in the place where it is drawn here: pulled
    P = acts.Pal(d); pal = px.load_palette(os.path.join(d, 'palette.txt')); lum = lambda L: 0.3 * pal[L][0] + 0.59 * pal[L][1] + 0.11 * pal[L][2]
    near = lambda hx: min(pal, key=lambda L: sum((pal[L][i] - int(hx[1 + 2 * i:3 + 2 * i], 16)) ** 2 for i in range(3)))
    bx, by, bw, bh = BOUNDS[key]; (bx0, by0), (bx1, by1) = C((bx, by)), C((bx + bw, by + bh))
    lip = [C(p) for p in m['lip']] if m.get('lip') else None
    under = [[C(p) for p in poly] for poly in m.get('front', [])]
    slot = [C(p) for p in m['slot']] if m.get('slot') else None
    base = [row[:] for row in case]
    if slot:
        dark = near('#11131c')
        for y in range(256):
            for x in range(256):
                if inside(slot, x + 0.5, y + 0.5): base[y][x] = dark
    cells = [(x, y, cart[y][x]) for y in range(256) for x in range(256) if cart[y][x] != '.']
    ty = int(round(m['travel'][1] * k)); foot = max(y for _, y, _ in cells); cx = sum(x for x, _, _ in cells) / float(len(cells))
    lipy = lambda X: lip[0][1] + (lip[1][1] - lip[0][1]) / (lip[1][0] - lip[0][0]) * (X + 0.5 - lip[0][0])
    def at(lift, dx=0, shade=True):
        """The picture with the part `lift` cells above its seated place (0 = seated, the old drawing's place)."""
        oy = ty - lift; res = [row[:] for row in base]; put = {}
        for x, y, L in cells:
            X, Y = x + dx, y + oy
            if not (bx0 <= X + 0.5 < bx1 and by0 <= Y + 0.5 < by1 and 0 <= X < 256 and 0 <= Y < 256): continue
            if lip and Y + 0.5 >= lipy(X): continue
            if any(inside(p, X + 0.5, Y + 0.5) for p in under) and case[Y][X] != '.': continue
            put[(X, Y)] = L
        for (X, Y), L in put.items(): res[Y][X] = L
        if not shade or lift <= 0: return res
        if not lip:                                  # a board that is lifted out of its bay: where it sat, the bay is in its shade, less as it rises
            k_ = 0.78 if lift < 12 else 0.88
            for x, y, L in cells:
                X, Y = x + dx, y + ty
                if (X, Y) not in put and 0 <= X < 256 and 0 <= Y < 256 and res[Y][X] != '.' and lum(res[Y][X]) > 34: res[Y][X] = P.darker(base[Y][X], k_)
            return res
        low = {}
        for (X, Y) in put: low[X] = max(low.get(X, 0), Y)
        if lip:
            out = foot + oy + 0.5 < lipy(int(cx))    # the foot is clear of the lip: the part is out
            for X, Y in list(put):                   # where it goes into the slot it is in the slot's shade
                if not out and Y == low[X] and lum(put[(X, Y)]) > 40: res[Y][X] = P.darker(put[(X, Y)], 0.8)
            if out:                                  # its shadow lies on the slot and the deck under its foot, a little to the right
                for X, Yb in low.items():
                    for j in (1, 2, 3):
                        x2, y2 = X + 2, Yb + j
                        if 0 <= x2 < 256 and y2 < 256 and (x2, y2) not in put and res[y2][x2] != '.' and lum(res[y2][x2]) > 34: res[y2][x2] = P.darker(base[y2][x2], 0.74 if j < 3 else 0.86)
        return res
    if lip: L = (foot + ty) - int(lipy(int(cx))) + GAP.get(key, 9)
    else: L = m.get('hover', 30)
    L = min(L, ty); n = WEIGHT.get(key, 5); name = lambda v: 'seated' if v == 0 else 'deep' if v < 0 else 'l%d' % v
    path = motion.pull(L, n) + motion.hold(L, 700) + motion.push(L, n); out = {'seated': at(0)}; frames = [('seated', 1000)]
    for v, ms in path:
        if name(v) not in out: out[name(v)] = at(v)
        frames.append((name(v), ms))
    left = 6000 - sum(t for _, t in frames)
    while left > 0: frames.append(('seated', min(left, 1500))); left -= min(left, 1500)
    px.save(os.path.join(d, 'case.txt'), out['seated'])
    traykit.finish(d, out['seated'], out, frames, key, NAMES[key], TEXT.get(key, T), still='seated')
    print(key, 'hover', L, 'path', [v for v, _ in path])

if __name__ == '__main__':
    for key in (sys.argv[1:] or list(M)): make(key)
