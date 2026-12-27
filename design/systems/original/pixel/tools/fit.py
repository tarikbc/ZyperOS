#!/usr/bin/python3
"""Helpers for a design on the fine grid: a point of the drawing as cells, and a palette letter by its color."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import px
K = 256 / 1254
def P(x, y, k=K, off=(0, 0)): return (x * k + off[0], y * k + off[1])
def V(x, y, k=K): return (x * k, y * k)
def near(pal, hx, among=None):
    c = tuple(int(hx[i:i + 2], 16) for i in (1, 3, 5))
    return min((L for L in pal if among is None or L in among), key=lambda L: sum((pal[L][k] - c[k]) ** 2 for k in range(3)))
def start(d, extra=''):
    """palette.txt from the sampled palette plus the design's own colors; -> palette"""
    open(os.path.join(d, 'palette.txt'), 'w').write(open(os.path.join(d, 'palette-auto.txt')).read() + extra)
    return px.load_palette(os.path.join(d, 'palette.txt'))
def adopt(d, old_palette, tol=14):
    """-> {old letter: letter in d/palette.txt}. A color of the coarse design that the fine palette has not (within tol a channel) is added to it."""
    path = os.path.join(d, 'palette.txt'); pal = px.load_palette(path); old = px.load_palette(old_palette); out = {}
    pool = [c for c in 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789@$%&*+=?!<>^:;/|~' if c not in pal]
    for L, c in old.items():
        best = min(pal, key=lambda o: max(abs(pal[o][i] - c[i]) for i in range(3)))
        if max(abs(pal[best][i] - c[i]) for i in range(3)) <= tol: out[L] = best; continue
        n = pool.pop(0); pal[n] = c; out[L] = n
        with open(path, 'a') as f: f.write('%s #%02x%02x%02x  from the model\n' % (n, c[0], c[1], c[2]))
    return out
