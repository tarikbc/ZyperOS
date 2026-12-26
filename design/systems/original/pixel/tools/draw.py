"""A design drawn from nothing: shapes set cell by cell on a grid of 128, each cell two of the
256, in named colors. A make.py draws its case and poses with it and writes the design's files.
Nothing is scaled, turned or blended: a shape is the cells whose middle is inside it."""
import json, math, os
LETTERS = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ'
N = 128
# Our own block letters, 11 cells high and three cells a stroke: for a name that the old drawing had
BLOCK = {'M': ["XXX.....XXX", "XXXX...XXXX", "XXXXX.XXXXX", "XXXXXXXXXXX", "XXX.XXX.XXX", "XXX..X..XXX", "XXX.....XXX", "XXX.....XXX", "XXX.....XXX", "XXX.....XXX", "XXX.....XXX"],
         'A': ["..XXXXX..", ".XXXXXXX.", "XXX...XXX", "XXX...XXX", "XXX...XXX", "XXXXXXXXX", "XXXXXXXXX", "XXX...XXX", "XXX...XXX", "XXX...XXX", "XXX...XXX"],
         'E': ["XXXXXXXX", "XXXXXXXX", "XXX.....", "XXX.....", "XXXXXXX.", "XXXXXXX.", "XXX.....", "XXX.....", "XXX.....", "XXXXXXXX", "XXXXXXXX"]}
def block_width(words, gap=2): return sum(len(BLOCK[ch][0]) for ch in words) + gap * (len(words) - 1)
class Sheet:
    def __init__(self, colors):
        self.colors = colors                      # name -> (#hex, note), in the palette's order
        self.g = [[None] * N for _ in range(N)]
    def copy(self):
        s = Sheet(self.colors); s.g = [r[:] for r in self.g]; return s
    def put(self, x, y, c):
        if 0 <= x < N and 0 <= y < N: self.g[y][x] = c
    def rect(self, x0, y0, x1, y1, c):            # x1, y1 are the last cells
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1): self.put(x, y, c)
    def where(self, test, c, only=None):
        for y in range(N):
            for x in range(N):
                if (only is None or self.g[y][x] in only) and test(x + .5, y + .5): self.g[y][x] = c
    def disc(self, cx, cy, r, c, only=None):
        self.where(lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r, c, only)
    def seg(self, x0, y0, x1, y1, w, c, only=None):
        dx, dy = x1 - x0, y1 - y0; L = dx * dx + dy * dy or 1
        def test(x, y):
            t = max(0, min(1, ((x - x0) * dx + (y - y0) * dy) / L))
            return (x - x0 - t * dx) ** 2 + (y - y0 - t * dy) ** 2 <= w * w / 4
        self.where(test, c, only)
    def rrect(self, x0, y0, x1, y1, r, c, only=None):   # a box with round corners; x1, y1 are the last cells
        def test(x, y):
            if not (x0 <= x <= x1 + 1 and y0 <= y <= y1 + 1): return False
            dx = max(x0 + r - x, x - (x1 + 1 - r), 0); dy = max(y0 + r - y, y - (y1 + 1 - r), 0)
            return dx * dx + dy * dy <= r * r
        self.where(test, c, only)
    def stamp(self, other):                             # another sheet's cells over this one's
        for y in range(N):
            for x in range(N):
                if other.g[y][x] is not None: self.g[y][x] = other.g[y][x]
    def trap(self, y0, y1, l0, r0, l1, r1, c, only=None):  # four sides: from l0..r0 on row y0 to l1..r1 on row y1 (last cells)
        def test(x, y):
            if not y0 <= y <= y1 + 1: return False
            t = (y - y0) / max(1, y1 + 1 - y0)
            return l0 + (l1 - l0) * t <= x <= r0 + 1 + (r1 - r0) * t
        self.where(test, c, only)
    def text(self, x, y, words, c, size=3, gap=1):      # capital letters and digits of tools/font.py; x, y is the upper left cell
        import font
        for ch in words:
            rows = font.FONTS[size][ch].split('|')
            for j, row in enumerate(rows):
                for i, m in enumerate(row):
                    if m == 'X': self.put(x + i, y + j, c)
            x += len(rows[0]) + gap
        return x
    def block(self, x, y, words, c, top=None, gap=2):    # a word in BLOCK letters; top: the color of its first row
        for ch in words:
            for j, row in enumerate(BLOCK[ch]):
                for i, m in enumerate(row):
                    if m == 'X': self.put(x + i, y + j, top if top and j == 0 else c)
            x += len(BLOCK[ch][0]) + gap
        return x
    def outline(self, c, times=1):
        for _ in range(times):
            add = [(x, y) for y in range(N) for x in range(N) if self.g[y][x] is None and any(
                0 <= x + i < N and 0 <= y + j < N and self.g[y + j][x + i] is not None for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
            for x, y in add: self.g[y][x] = c
    def rows(self, box=None):
        """The 256 grid's rows of letters; with a box (x0, y0, x1, y1 in 128 cells, last cells) that part alone."""
        letter = {n: LETTERS[i] for i, n in enumerate(self.colors)}
        x0, y0, x1, y1 = box or (0, 0, N - 1, N - 1); out = []
        for y in range(y0, y1 + 1):
            row = ''.join((letter[self.g[y][x]] if self.g[y][x] else '.') * 2 for x in range(x0, x1 + 1))
            out += [row, row]
        return out
def write(folder, key, name, description, colors, case, poses, box, still, frames):
    """poses: name -> Sheet; box: the moving part in 128 cells (last cells included); frames: [(pose, ms)]."""
    os.makedirs(os.path.join(folder, 'poses'), exist_ok=True)
    with open(os.path.join(folder, 'palette.txt'), 'w') as f:
        for i, (n, (h, note)) in enumerate(colors.items()): f.write('%s %s %s\n' % (LETTERS[i], h, note))
    open(os.path.join(folder, 'case.txt'), 'w').write('\n'.join(case.rows()) + '\n')
    for old in os.listdir(os.path.join(folder, 'poses')): os.remove(os.path.join(folder, 'poses', old))
    for n, s in poses.items(): open(os.path.join(folder, 'poses', n + '.txt'), 'w').write('\n'.join(s.rows(box)) + '\n')
    x0, y0, x1, y1 = box
    scene = {'key': key, 'name': name, 'description': description, 'region': [2 * x0, 2 * y0, 2 * (x1 - x0 + 1), 2 * (y1 - y0 + 1)],
             'still': still, 'frames': [[n, ms] for n, ms in frames]}
    open(os.path.join(folder, 'scene.json'), 'w').write(json.dumps(scene, indent=1) + '\n')
