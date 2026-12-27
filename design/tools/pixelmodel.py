#!/usr/bin/env python3
"""A small 3D model drawn as cells: the drafting tool for the moving parts of
the system art (design/systems/original/pixel). Standard library only.

A scene is flat faces in the case's own space. A camera is three image
vectors: the case's across, depth and up axes, measured from the case's own
edges. The result is one letter a cell, the nearest face winning each cell by
the most of its nine samples, with no half cell and no blend. A design's
model.py draws its poses with this and writes them as text; a pose is then
kept by hand. The model does not ship: the launcher gets the cells."""
import math

def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, k): return (a[0] * k, a[1] * k, a[2] * k)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)

class Cam:
    """Parallel camera: a point p draws at O + x*ex + y*ey + z*ez (cells)."""
    def __init__(self, O, ex, ey, ez):
        self.O, self.ex, self.ey, self.ez = O, ex, ey, ez
        v = cross((ex[0], ey[0], ez[0]), (ex[1], ey[1], ez[1]))
        if v[2] < 0: v = mul(v, -1)
        self.v = norm(v)            # toward the camera
    def proj(self, p):
        return (self.O[0] + p[0] * self.ex[0] + p[1] * self.ey[0] + p[2] * self.ez[0],
                self.O[1] + p[0] * self.ex[1] + p[1] * self.ey[1] + p[2] * self.ez[1],
                dot(p, self.v))

class Face:
    __slots__ = ('pts', 'part', 'mat', 'n', 'two', 'bias')
    def __init__(self, pts, part, mat, two=False, bias=0.0, n=None):
        self.pts, self.part, self.mat, self.two, self.bias = pts, part, mat, two, bias
        self.n = n or norm(cross(sub(pts[1], pts[0]), sub(pts[2], pts[0])))

def rot_x(p, a, pivot=(0, 0, 0)):
    """Turn about the across axis through pivot: +a lifts the near (-y) side."""
    y, z = p[1] - pivot[1], p[2] - pivot[2]
    c, s = math.cos(a), math.sin(a)
    return (p[0], pivot[1] + y * c + z * s, pivot[2] - y * s + z * c)

def xform(faces, fn):
    return [Face([fn(p) for p in f.pts], f.part, f.mat, f.two, f.bias) for f in faces]

def circle(r, n, z=0.0, cx=0.0, cy=0.0, start=0.0):
    return [(cx + r * math.cos(start + 2 * math.pi * i / n), cy + r * math.sin(start + 2 * math.pi * i / n), z) for i in range(n)]

def disc(r, z, part, mat, up=True, n=48, r0=0.0, cx=0.0, cy=0.0, bias=0.0):
    """A flat ring (or disc) facing up or down."""
    out = []; o = circle(r, n, z, cx, cy); i_ = circle(r0, n, z, cx, cy) if r0 else None
    for k in range(n):
        a, b = o[k], o[(k + 1) % n]
        pts = [a, b, i_[(k + 1) % n], i_[k]] if r0 else [(cx, cy, z), a, b]
        if r0 and not up: pts = pts[::-1]
        if not r0 and not up: pts = [pts[0], pts[2], pts[1]]
        out.append(Face(pts, part, mat, bias=bias))
    return out

def wall(r, z0, z1, part, mat, outward=True, n=48, cx=0.0, cy=0.0):
    """A cylinder's side between z0 (low) and z1 (high), seen from outside or inside."""
    lo, hi = circle(r, n, z0, cx, cy), circle(r, n, z1, cx, cy); out = []
    for k in range(n):
        j = (k + 1) % n
        pts = [lo[k], lo[j], hi[j], hi[k]]
        if not outward: pts = pts[::-1]
        out.append(Face(pts, part, mat))
    return out

def box(x0, y0, z0, x1, y1, z1, part, mat):
    P = lambda x, y, z: (x, y, z)
    return [Face([P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)], part, mat),      # top
            Face([P(x0, y1, z0), P(x1, y1, z0), P(x1, y0, z0), P(x0, y0, z0)], part, mat),      # bottom
            Face([P(x0, y0, z0), P(x1, y0, z0), P(x1, y0, z1), P(x0, y0, z1)], part, mat),      # near (-y)
            Face([P(x1, y1, z0), P(x0, y1, z0), P(x0, y1, z1), P(x1, y1, z1)], part, mat),      # far
            Face([P(x1, y0, z0), P(x1, y1, z0), P(x1, y1, z1), P(x1, y0, z1)], part, mat),      # right
            Face([P(x0, y1, z0), P(x0, y0, z0), P(x0, y0, z1), P(x0, y1, z1)], part, mat)]      # left

def poly(pts2, z, part, mat, up=True, bias=0.0):
    """A flat convex outline at height z (points as x, y)."""
    pts = [(x, y, z) for x, y in pts2]
    f = Face(pts, part, mat, bias=bias)
    if (f.n[2] > 0) != up: f = Face(pts[::-1], part, mat, bias=bias)
    return [f]

def ramp(steps):
    """A material: steps = [(least n.L, letter), ...] from light to dark."""
    def mat(n, light):
        d = dot(n, light)
        for least, letter in steps:
            if d >= least: return letter
        return steps[-1][1]
    return mat

def render(faces, cam, light, W=128, H=128, SS=3):
    """-> grid[y][x] = (part, letter, depth) or None; the nearest face wins."""
    w, h = W * SS, H * SS
    zb = [-1e30] * (w * h); tag = [None] * (w * h)
    for f in faces:
        facing = dot(f.n, cam.v)
        if facing <= 1e-6 and not f.two: continue
        n = f.n if facing > 0 else mul(f.n, -1)
        letter = f.mat(n, light) if callable(f.mat) else f.mat
        P = [cam.proj(p) for p in f.pts]
        P = [(x * SS, y * SS, d + f.bias) for x, y, d in P]
        # depth plane d = A x + B y + C through three corners
        (x0, y0, d0) = P[0]; A = B = None
        for i in range(1, len(P) - 1):
            (x1, y1, d1), (x2, y2, d2) = P[i], P[i + 1]
            det = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
            if abs(det) > 1e-9:
                A = ((d1 - d0) * (y2 - y0) - (d2 - d0) * (y1 - y0)) / det
                B = ((x1 - x0) * (d2 - d0) - (x2 - x0) * (d1 - d0)) / det
                break
        if A is None: continue
        C = d0 - A * x0 - B * y0
        ys = [p[1] for p in P]
        for sy in range(max(0, int(math.floor(min(ys) - 0.5))), min(h - 1, int(math.ceil(max(ys) - 0.5))) + 1):
            yc = sy + 0.5; xs = []
            for i in range(len(P)):
                (xa, ya, _), (xb, yb, _) = P[i], P[(i + 1) % len(P)]
                if (ya <= yc < yb) or (yb <= yc < ya):
                    xs.append(xa + (yc - ya) * (xb - xa) / (yb - ya))
            if len(xs) < 2: continue
            for sx in range(max(0, int(math.ceil(min(xs) - 0.5))), min(w - 1, int(math.floor(max(xs) - 0.5))) + 1):
                d = A * (sx + 0.5) + B * yc + C
                k = sy * w + sx
                if d > zb[k]:
                    zb[k] = d; tag[k] = (f.part, letter, f)
    grid = [[None] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            votes = {}; 
            for j in range(SS):
                for i in range(SS):
                    k = (y * SS + j) * w + x * SS + i
                    t = tag[k]
                    e = votes.setdefault(t, [0, -1e30]); e[0] += 1; e[1] = max(e[1], zb[k])
            c = (y * SS + SS // 2) * w + x * SS + SS // 2
            best = max(votes, key=lambda t: (votes[t][0], t == tag[c]))
            if best is not None: grid[y][x] = (best[0], best[1], votes[best][1], best[2])
    return grid

def outline(grid, parts, base, line_on_art, line_on_empty, skip=()):
    """Paint the cell round each listed part: where the part is in front of what
    is there. base[y][x] is the letter under the model ('.' = empty)."""
    H, W = len(grid), len(grid[0]); marks = {}
    for y in range(H):
        for x in range(W):
            g = grid[y][x]
            if g is None or g[0] not in parts: continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if not (0 <= nx < W and 0 <= ny < H): continue
                o = grid[ny][nx]
                if o is not None and (o[0] == g[0] or (o[0], g[0]) in skip or o[2] > g[2]): continue
                marks[(nx, ny)] = g[0]
    return marks

def letters(grid, base, marks=None, line_on_art='f', line_on_empty='k'):
    H, W = len(grid), len(grid[0])
    out = [list(row) for row in base]
    for y in range(H):
        for x in range(W):
            if grid[y][x] is not None: out[y][x] = grid[y][x][1]
    for (x, y), _ in (marks or {}).items():
        out[y][x] = line_on_empty if (base[y][x] == '.' and grid[y][x] is None) else line_on_art
    return out

def point(cam, face, x, y):
    """The 3D point of a face under the cell center (x, y)."""
    q, n = face.pts[0], face.n
    # p = a*ex3 + ...: solve the 3x3 system [r1; r2; n] p = [x - Ox, y - Oy, n.q]
    r1 = (cam.ex[0], cam.ey[0], cam.ez[0]); r2 = (cam.ex[1], cam.ey[1], cam.ez[1])
    M = [r1, r2, n]; b = [x - cam.O[0], y - cam.O[1], dot(n, q)]
    det = dot(M[0], cross(M[1], M[2]))
    if abs(det) < 1e-12: return None
    def col(i): return tuple(M[r][i] for r in range(3))
    c0, c1, c2 = col(0), col(1), col(2); bb = tuple(b)
    return (dot(bb, cross(c1, c2)) / det, dot(c0, cross(bb, c2)) / det, dot(c0, cross(c1, bb)) / det)

def clip(faces, axis, limit, keep_below=True):
    """Cut faces by the plane p[axis] = limit; keep one side."""
    out = []
    for f in faces:
        pts = []; P = f.pts
        for i in range(len(P)):
            a, b = P[i], P[(i + 1) % len(P)]
            ia = (a[axis] <= limit) == keep_below; ib = (b[axis] <= limit) == keep_below
            if ia: pts.append(a)
            if ia != ib:
                t = (limit - a[axis]) / (b[axis] - a[axis])
                pts.append(tuple(a[k] + t * (b[k] - a[k]) for k in range(3)))
        if len(pts) >= 3: out.append(Face(pts, f.part, f.mat, f.two, f.bias, n=f.n))
    return out

def unproject(cam, x, y, z=0.0):
    """The point at height z that draws at the image point (x, y)."""
    dx, dy = x - cam.O[0] - z * cam.ez[0], y - cam.O[1] - z * cam.ez[1]
    det = cam.ex[0] * cam.ey[1] - cam.ex[1] * cam.ey[0]
    return ((dx * cam.ey[1] - dy * cam.ey[0]) / det, (cam.ex[0] * dy - cam.ex[1] * dx) / det, z)


def load_cells(path):
    """Rows of letters; a line that starts with # is a note."""
    return [list(l.rstrip('\n')) for l in open(path) if l.strip() and not l.startswith('#')]

def save_cells(path, grid, note=''):
    with open(path, 'w') as f:
        if note: f.write('# ' + note + '\n')
        for row in grid: f.write(''.join(row) + '\n')
