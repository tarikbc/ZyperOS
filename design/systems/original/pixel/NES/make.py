#!/usr/bin/python3
"""NES on the fine grid: the drawing's own cells at rest; the chamber lid, the chamber and the Game Pak from the model."""
import math, os, sys, json
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(here, '..', 'tools')); sys.path.insert(0, here)
import px, fit, acts, traykit
import polish
fit.start(here); px.save(os.path.join(here, 'case.txt'), polish.case(px.load(os.path.join(here, 'draft-case.txt')), here, 'NES'))
import model
model.T.update(fit.adopt(here, os.path.join(here, 'palette-128.txt')))
case = px.load(os.path.join(here, 'case.txt'))
pal = px.load_palette(os.path.join(here, 'palette.txt'))
ox, oy = model.CAM.O
for y in range(int(oy), int(oy + 2 * model.H)):                 # the lid's front on the case: its red cells are the word
    for x in range(int(ox), int(ox + 2 * model.W)):
        r, g, b = pal[case[y][x]][:3] if case[y][x] != '.' else (0, 0, 0)
        if r > 120 and r > g + 60 and r > b + 60: model.WORD.append(((x - ox) / 2, -(y - oy) / 2, case[y][x]))
print('word cells', len(model.WORD))
R = 10.0 / 3        # one row of depth
# name: lid angle (degrees), Game Pak out of the mouth (units), pressed down (units)
POSES = {'lid1': (12, 0, 3), 'lid2': (38, 0, 3), 'lid3': (68, 0, 3), 'lid-over': (85, 0, 3), 'lid-open': (80, 0, 3), 'pak-pop': (80, 0, -1), 'pak-up': (80, 0, 0),
         'out1': (80, 0.6 * R, 0), 'out2': (80, 2 * R, 0), 'out3': (80, 4.5 * R, 0), 'out4': (80, 7 * R, 0), 'out-over': (80, 9.5 * R, 0), 'out': (80, 8.5 * R, 0), 'out-low': (80, 8 * R, 0),
         'pak-half': (80, 0, 2)}
# the Game Pak: gripped, a slow start, a run, past its place and back, held alive; in again, slow at the connector, then pressed down
FRAMES = [('on', 700), ('off', 350), ('lid1', 70), ('lid2', 60), ('lid3', 60), ('lid-over', 80), ('lid-open', 200),
          ('pak-pop', 70), ('pak-up', 140), ('out1', 100), ('out2', 60), ('out3', 60), ('out4', 60), ('out-over', 80), ('out', 220), ('out-low', 280), ('out', 200),
          ('out4', 70), ('out3', 60), ('out2', 60), ('out1', 110), ('pak-up', 150), ('pak-half', 60), ('lid-open', 240),
          ('lid3', 70), ('lid2', 60), ('lid1', 60), ('off', 300), ('on', 1000), ('on', 970)]
LIGHT = (53, 144, 61, 153)        # the power light's place on the case
if __name__ == '__main__':
    P = acts.Pal(here); on = P.lamp(case, LIGHT, '#f2503f', 'power light, on', sat=30); key = P.cap(case, (64, 143, 88, 153), wide=True)    # power on: the light, and the key stays in
    P.lamp(case, LIGHT, '#5c1f22', 'power light, off', sat=30)(case)                # with power off the light is dark
    g = [row[:] for row in case]; on(g); key(g); out = {'on': g, 'off': [row[:] for row in case]}        # the drawing's own light is the light that is off
    for name, (deg, o, d) in POSES.items(): out[name] = model.pose(case, math.radians(deg), o, d)
    traykit.finish(here, case, out, FRAMES, 'NES', 'Nintendo Entertainment System',
                   'Power goes off, the chamber lid lifts, the Game Pak comes up and out, goes back in and is pressed down, the lid shuts, power on', still='on')
