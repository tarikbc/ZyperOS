#!/usr/bin/python3
"""Paths with weight for a part that is pulled out and put back (a cartridge, a card, a board).
A path is a list of (lift in cells, ms). Lift 0 is the seated place; a negative lift is deeper than seated.
  pull(L, n)   the part is gripped (it gives one cell), slips slowly, comes up fast, passes the top by two cells and settles
  hold(L, ms)  it is held: one slow cell down and up again, so it is alive
  push(L, n)   it starts slowly, drops, touches the connector (three cells high) and waits, is loaded and pushed one cell too deep, and comes back
n is the count of fast frames: 4 for a light part, 5 or 6 for a middle one, 7 or more for a heavy one."""
import math
def _s(t): return (1 - math.cos(math.pi * t)) / 2
def steps(a, b, n, ms=60, curve=_s):
    out = []
    for i in range(1, n + 1):
        v = int(round(a + (b - a) * curve(i / float(n))))
        if not out or out[-1][0] != v: out.append((v, ms))
        else: out[-1] = (v, out[-1][1] + ms)
    return out
def pull(L, n=5, ms=60, over=2):
    p = [(1, 100), (2, 70)] + steps(2, L, n, ms, lambda t: _s(t) ** 0.8)
    p[-1] = (L + over, 80); return p + [(L + 1, 70)]
def hold(L, ms=700):
    a = int(ms * 0.3 / 10) * 10; b = int(ms * 0.4 / 10) * 10; return [(L, a), (L - 1, b), (L, ms - a - b)]
def push(L, n=5, ms=60, touch=3, wait=170):
    p = [(L + 1, 80)] + steps(L + 1, touch, n, ms)
    p[-1] = (touch, wait); return p + [(touch + 1, 70), (-1, 60)]
def total(p): return sum(ms for _, ms in p)
if __name__ == '__main__':
    for L, n in ((27, 4), (30, 5), (43, 8)):
        a, h, b = pull(L, n), hold(L), push(L, n); print(L, n, [v for v, _ in a], [v for v, _ in h], [v for v, _ in b], total(a), total(h), total(b))
