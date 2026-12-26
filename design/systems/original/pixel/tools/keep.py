"""A design that keeps its drawing as the first pose: the drawing's own cells on the grid of 256 (bare.txt, in the
colors of palette-auto.txt), a few colors more, and parts that move by whole cells or are set cell by cell.
Nothing is scaled, turned or blended. A make.py changes a copy of the cells for each pose and writes the design's files."""
import json, os
N = 256
LETTERS = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
class Kept:
    def __init__(self, folder, more=()):                 # more: [(name, '#hex', note)], colors the drawing did not have
        self.folder = folder; self.lines = [l.rstrip('\n') for l in open(os.path.join(folder, 'palette-auto.txt')) if l.strip()]
        self.hex = {l.split()[0]: l.split()[1] for l in self.lines}; self.name = {}
        free = [c for c in LETTERS if c not in self.hex]
        for (n, h, note), c in zip(more, free): self.hex[c] = h; self.name[n] = c; self.lines.append('%s %s %s' % (c, h, note))
        self.g = [list(l.rstrip('\n')) for l in open(os.path.join(folder, 'bare.txt')) if l.strip()][:N]
    def c(self, n): return self.name.get(n, n)             # a color more by its name, or a letter of the drawing
    def near(self, h):                                     # the drawing's letter nearest to a color
        t = [int(h[i:i + 2], 16) for i in (1, 3, 5)]
        return min(self.hex, key=lambda k: sum((int(self.hex[k][i:i + 2], 16) - v) ** 2 for i, v in zip((1, 3, 5), t)))
def copy(g): return [r[:] for r in g]
def put(g, x, y, c):
    if 0 <= x < N and 0 <= y < N: g[y][x] = c
def rect(g, x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1): put(g, x, y, c)
def where(g, test, c, only=None):
    for y in range(N):
        for x in range(N):
            if (only is None or g[y][x] in only) and test(x + .5, y + .5): g[y][x] = c
def seg(g, x0, y0, x1, y1, w, c, only=None):
    dx, dy = x1 - x0, y1 - y0; L = dx * dx + dy * dy or 1
    def test(x, y):
        t = max(0, min(1, ((x - x0) * dx + (y - y0) * dy) / L)); return (x - x0 - t * dx) ** 2 + (y - y0 - t * dy) ** 2 <= w * w / 4
    where(g, test, c, only)
def disc(g, cx, cy, r, c, only=None): where(g, lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r, c, only)
def cut(g, mask):                                         # take the cells of a part out of the picture: {(x, y): letter}
    part = {}
    for (x, y) in mask:
        if g[y][x] != '.': part[(x, y)] = g[y][x]; g[y][x] = '.'
    return part
def paste(g, part, dx=0, dy=0):
    for (x, y), c in part.items(): put(g, x + dx, y + dy, c)
def blank():  return [['.'] * N for _ in range(N)]
def outline(g, c, only_new=None):                         # a line round the cells that are set, where the cell beside is empty
    add = [(x, y) for y in range(N) for x in range(N) if g[y][x] == '.' and any(0 <= x + i < N and 0 <= y + j < N and g[y + j][x + i] != '.' for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
    for x, y in add: g[y][x] = c
def view(k, g, out, box=None, scale=4, bg=(58, 60, 66, 255)):
    from PIL import Image
    x0, y0, x1, y1 = box or (0, 0, N - 1, N - 1); im = Image.new('RGBA', (x1 - x0 + 1, y1 - y0 + 1), bg); px = im.load()
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if g[y][x] != '.': h = k.hex[g[y][x]]; px[x - x0, y - y0] = tuple(int(h[i:i + 2], 16) for i in (1, 3, 5)) + (255,)
    im.resize((im.width * scale, im.height * scale), Image.NEAREST).save(out)
def write(k, key, name, description, case, poses, box, still, frames):
    """poses: name -> cells; box: the part that moves, in cells (last cells included); frames: [(pose, ms)]."""
    f = k.folder; os.makedirs(os.path.join(f, 'poses'), exist_ok=True)
    open(os.path.join(f, 'palette.txt'), 'w').write('\n'.join(k.lines) + '\n')
    open(os.path.join(f, 'case.txt'), 'w').write('\n'.join(''.join(r) for r in case) + '\n')
    for old in os.listdir(os.path.join(f, 'poses')): os.remove(os.path.join(f, 'poses', old))
    x0, y0, x1, y1 = box
    for n, g in poses.items():
        for y in range(N):
            for x in range(N):
                if not (x0 <= x <= x1 and y0 <= y <= y1) and g[y][x] != case[y][x]: raise SystemExit('%s: pose %s changes cell %d,%d outside its box' % (key, n, x, y))
        open(os.path.join(f, 'poses', n + '.txt'), 'w').write('\n'.join(''.join(g[y][x0:x1 + 1]) for y in range(y0, y1 + 1)) + '\n')
    scene = {'key': key, 'name': name, 'description': description, 'region': [x0, y0, x1 - x0 + 1, y1 - y0 + 1], 'still': still, 'frames': [[n, ms] for n, ms in frames]}
    open(os.path.join(f, 'scene.json'), 'w').write(json.dumps(scene, indent=1) + '\n')
def groups(g, letters, box):                              # the joined groups of cells in these letters, inside a box: a list of sets
    x0, y0, x1, y1 = box; seen = set(); out = []
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if g[y][x] in letters and (x, y) not in seen:
                st = [(x, y)]; seen.add((x, y)); grp = set()
                while st:
                    cx, cy = st.pop(); grp.add((cx, cy))
                    for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        n = (cx + i, cy + j)
                        if n not in seen and x0 <= n[0] <= x1 and y0 <= n[1] <= y1 and g[n[1]][n[0]] in letters: seen.add(n); st.append(n)
                out.append(grp)
    return out
def bounds(cells): xs = [p[0] for p in cells]; ys = [p[1] for p in cells]; return min(xs), min(ys), max(xs), max(ys)
def strip(k, poses, names, out, box, scale=2):            # some poses side by side, to look at
    from PIL import Image
    sheet = None
    for i, n in enumerate(names):
        view(k, poses[n], out, box, scale); im = Image.open(out)
        sheet = sheet or Image.new('RGB', (im.width * len(names), im.height)); sheet.paste(im, (i * im.width, 0))
    sheet.save(out)
