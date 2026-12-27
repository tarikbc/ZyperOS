"""Album: two prints, a picture and a video. The front print is pulled out and goes behind, the other comes
forward and settles; then the same again, so the loop ends where it began.
Run from pixel/:  /usr/bin/python3 SCREENSHOTS/make.py   then   ../../../tools/systemart-pixel.py SCREENSHOTS"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import draw
C = {'line': ('#161b30', 'the outline'), 'paper': ('#fbf2d0', 'a print'), 'paperhi': ('#fffdf0', 'a print, lit'), 'paperlo': ('#d8cdaa', 'a print, in shade'),
     'dusk': ('#f58a6a', "the picture's sky"), 'glow': ('#fbcf33', "the picture's sky, low"), 'sun': ('#fff4d1', 'the sun'),
     'sea': ('#3a67ad', 'the sea'), 'wave': ('#86b6f2', 'a wave'), 'rock': ('#27477a', 'an island'),
     'night': ('#232a47', "the video's frame"), 'film': ('#3a4160', "the video's film edge"), 'hole': ('#fbf2d0', 'a hole of the film'),
     'lime': ('#a6d23a', 'the play mark, and the caption'), 'limelo': ('#6c9a2b', 'lime, in shade'), 'rec': ('#e5484d', 'the record light'), 'grey': ('#8a90a6', 'a caption')}
W, H = 58, 64
def picture(k, x0, y0, x1, y1):
    k.rect(x0, y0, x1, y1, 'dusk'); k.rect(x0, y0 + 14, x1, y0 + 25, 'glow')
    cx, hy = (x0 + x1) // 2 + 6, y0 + 26                                                    # the sun, half in the sea
    k.where(lambda x, y: (x - cx) ** 2 + (y - hy) ** 2 <= 81 and y < hy, 'sun', ('dusk', 'glow'))
    k.rect(x0, hy, x1, y1, 'sea')
    for dx, dy, w in ((4, 4, 9), (22, 3, 7), (34, 7, 10), (12, 10, 12), (30, 13, 8)): k.rect(x0 + dx, hy + dy, x0 + dx + w, hy + dy, 'wave')
    for i in range(7): k.rect(x0 + 3 + i, hy - 1 - min(i, 6 - i) * 2, x0 + 3 + i, hy, 'rock')   # an island
    k.rect(cx - 2, hy + 2, cx + 1, hy + 2, 'sun'); k.rect(cx - 1, hy + 5, cx, hy + 5, 'sun')  # the sun's path on the water
def video(k, x0, y0, x1, y1):
    k.rect(x0, y0, x1, y1, 'night'); k.rect(x0, y0, x1, y0 + 5, 'film'); k.rect(x0, y1 - 5, x1, y1, 'film')
    for x in range(x0 + 3, x1 - 2, 7): k.rect(x, y0 + 2, x + 2, y0 + 3, 'hole'); k.rect(x, y1 - 3, x + 2, y1 - 2, 'hole')
    cx, cy = (x0 + x1) // 2 - 3, (y0 + y1) // 2
    for i in range(12): k.rect(cx + i, cy - 8 + (i * 2 + 2) // 3, cx + i, cy + 8 - (i * 2 + 2) // 3, 'lime')   # the play mark
    k.rect(x1 - 6, y0 + 9, x1 - 4, y0 + 11, 'rec')
def a_print(s, x, y, kind):
    k = draw.Sheet(C)
    k.rect(x, y, x + W - 1, y + H - 1, 'paper'); k.rect(x, y, x + W - 1, y, 'paperhi'); k.rect(x, y, x, y + H - 1, 'paperhi')
    k.rect(x + W - 2, y + 1, x + W - 1, y + H - 1, 'paperlo'); k.rect(x + 1, y + H - 2, x + W - 1, y + H - 1, 'paperlo')
    k.rect(x + 3, y + 3, x + W - 4, y + 46, 'paperlo')
    (picture if kind == 'picture' else video)(k, x + 4, y + 4, x + W - 5, y + 45)
    if kind == 'picture': k.rect(x + 5, y + 52, x + 26, y + 56, 'lime'); k.rect(x + 5, y + 56, x + 26, y + 56, 'limelo'); k.rect(x + W - 15, y + 52, x + W - 6, y + 56, 'grey')
    else: k.rect(x + 5, y + 52, x + W - 20, y + 53, 'grey'); k.rect(x + 5, y + 52, x + 20, y + 53, 'lime'); k.rect(x + 19, y + 50, x + 21, y + 55, 'lime'); k.rect(x + W - 15, y + 52, x + W - 6, y + 56, 'grey')
    k.outline('line', 1); s.stamp(k)
FRONT, BACK = (22, 38), (44, 22)
def scene(back, back_at, front, front_at):
    s = draw.Sheet(C); a_print(s, back_at[0], back_at[1], back); a_print(s, front_at[0], front_at[1], front); s.outline('line', 1); return s
def swap(a, b, tag):
    """The front print a is pulled out and goes behind; b comes forward, passes its place by a cell and settles."""
    return [(tag + '1', scene(b, BACK, a, (17, 42)), 70), (tag + '2', scene(b, (40, 25), a, (13, 45)), 70),
            (tag + '3', scene(a, (22, 38), b, (32, 31)), 70), (tag + '4', scene(a, (36, 28), b, (25, 36)), 70),
            (tag + '5', scene(a, BACK, b, (21, 39)), 90)]
frames = [('rest', scene('video', BACK, 'picture', FRONT), 1300)] + swap('picture', 'video', 'a') + \
         [('turned', scene('picture', BACK, 'video', FRONT), 1100)] + swap('video', 'picture', 'b')
poses = {n: s for n, s, _ in frames}
box = (11, 20, 103, 111)
draw.write(os.path.dirname(os.path.abspath(__file__)), 'SCREENSHOTS', 'Album', 'Two prints, a picture and a video: the front one is pulled out and goes behind, the other comes forward, and back again',
           C, poses['rest'], poses, box, 'rest', [(n, ms) for n, _, ms in frames])
print('SCREENSHOTS', len(poses), 'poses', sum(ms for _, _, ms in frames), 'ms')
