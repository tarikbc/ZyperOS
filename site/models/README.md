# Pixel 2 product asset

`pixel2.glb` is the website's static product model. It uses the supplied GKD
Pixel II dimensioned drawing (63 x 81 x 17 mm body) and matching six-view
reference. It is a visual reconstruction, not manufacturer CAD or a printable
part. Controls and screw heads extend beyond the body dimensions.

The rear pixel logo traces the supplied drawing, including its connected
frame and detached square.

The model includes a cut screen recess, cross-shaped D-pad bore, round button
bores, separate plastic caps, unequal shoulder keys with thin rear lips,
rounded outer corners and open lower cutouts, a round
three-dot MENU key, a separate diagonal POWER key, a two-ended volume rocker,
a card slit with a finger scallop, bottom ports, and fourteen recessed rear grooves. Material primitives separate green
anodized aluminium, plastic, glass, steel, markings and battery lenses.

## Rebuild

With Blender 5.2:

```sh
blender --background --python-exit-code 1 --python tools/build-pixel2-model.py -- --render
```

The script writes:

- `site/models/pixel2.glb`: self-contained glTF 2.0, metres, Y up, front +Z.
  No compression decoder or external textures are required.
- `site/models/pixel2-poster.webp`: transparent fallback render using the same
  rest pose and the `systems.png` screenshot. Every poster is WebP: its alpha
  lossless, its colours at quality 90, about a twentieth of the PNG's bytes.
- `site/models/pixel2-thumb.png`: a quarter of the poster, for the hero's row.
- `site/models/pixel2-music.png`: the native player capture from
  `site/music/now-playing.png` on the same product.
- `build/pixel2-model/pixel2.blend`: editable parts, materials and studio setup.
- `build/pixel2-model/{front,back,left,right,top,bottom,hero,music}.png`: review renders.

The GLB combines the housing and controls into material primitives to reduce
render calls. The Blender scene keeps each part separate. Its named `Screen`
mesh has 4:3 UVs; `site/pixel2.js` supplies the screenshot texture at runtime.

The preview uses a perspective camera and a slow turntable rotation. The
camera is 3.7 times the handheld's longest side from its middle, the same
camera as the launcher's tutorial handheld, the poster, thumbnail and music
renders, and the videos' handhelds (DESIGN.md 11.10, "One camera"). A turned
handheld's near side is larger than its far side. The six review renders stay
orthographic, to compare with the drawings.
A full turn takes about 42 seconds after a gentle speed ramp. The first turn
adds a small tilt over 1.4 seconds. Fixed studio lights and narrow reflection
strips create a moving glint on the metal. The model does not orbit or bob.
Hover, drag, and visible keyboard focus pause the turn and screenshot changes.
Dragging and the arrow keys rotate the product. The turn resumes from that
angle, with a gentle speed ramp, after pointer or keyboard focus leaves.
Touch release also resumes the turn unless visible keyboard focus remains.
There is no automatic return to the rest pose after user input.
Reduced motion and the page's Pause motion control stop all automatic motion.
Hidden pages and off-screen canvases stop it too. Each stop keeps the current
angle. Manual rotation remains available while automatic motion is off.
One animation loop controls the turn and the four-second screenshot changes.
The loop starts when the model becomes visible, including after a later scroll.
When automatic motion stops, rendering only occurs after input or resize.
The first screen always shows `systems.png` before the other screens load.

## Review

Compare all six face renders to the supplied orthographic drawings. Check
screen and control positions before evaluating lighting. On the right, the
three-dot circle is MENU; the black capsule below it is POWER. Check both
shoulder projections: thin lips at the rear, deeper wraps on the outer sides.
L1/R1 use a 3.1 mm outside corner radius and a 0.7 mm inside corner radius.
The curved housing pockets follow their L-shaped outlines with 0.2 mm clearance.
Each shoulder keeps a 2.6 mm main pad, then steps down underneath to a
1.25 mm rear lip over the last 1.8 mm of depth. L1/R1 also use the thinner
rear lip along the outer arm. The ledge is abrupt, with only a 0.12 mm
molded edge break. It is not a gradual thickness taper.
The case retains its original shape. The generator checks the underside
height on both sides of the step for all four caps before exporting.
L2/R2 use 0.81 mm upper corner radii and 0.405 mm lower corner radii.
Each L2/R2 cap is 7.4 mm wide and 9.6 mm deep. L1/R1 follow the longer outer
arms in the supplied photo reference.
The [TortOS Pixel 2 manual](https://tortos.games/manual#pixel-2) and its rear
photo supply the shoulder shape reference. The generator creates original
geometry; it does not copy the reference model or its photo textures.
On the left, check both chevrons, the vertical TF CARD label and finger scallop.
On the bottom, check separate diagonal speaker slots, both ports and screw crosses. Check the hero on
both website backgrounds, then check desktop and phone layouts, drag,
keyboard operation, and the fallback with WebGL unavailable. A Blender render
proves the asset's appearance in that renderer, not browser lighting parity.

Rebuild the poster when the model, rest pose, or `systems.png` changes. The
regular static site build copies the checked-in assets without requiring
Blender:

```sh
sh mk/site.sh
```

## The page's handhelds

The landing page shows the handhelds in `site/devices.json`; `mk/site_devices.py`
builds the page's parts for them, and `make check-site-devices` builds the page
with made-up ones added. Each handheld here has its `.glb`, its poster, a
quarter-size thumbnail for the hero's row (`<id>-thumb.png`) and the music
section's picture (`<id>-music.png`, the poster's pose with its own Now Playing
on the screen), all written by its `tools/build-<id>-model.py`.

ZyperOS Installer shows the same handhelds, with the same files: its Handheld
step's cards show each poster, the chosen card and the side after it the
`.glb` through `site/pixel2.js`. `installer/tools/site-3d.py` copies them,
`site/pixel2.js` and
`site/devices.json` into `installer/ui/3d`: after one changes, run it and
commit the copy, or `installer/tools/check-design.sh` fails.

Every script lights the product the same way: Blender's own studio light
(`studio.exr`, Poly Haven's studio_small_01, CC0) for its reflections, the
area lights for clean highlights, and a broad softbox behind the camera that a
metal face mirrors back. The colours are the makers' own, sampled from their
product photos: the Pixel 2's green face `#9bba4d` (GKD's six-view, as its
sellers show it), the Brick's purple `#564f78` (TrimUI's photo on trimui.com).
On the page, three.js lights the `.glb` with its own studio, and each
handheld's `model.studio` in `site/devices.json` (reflections, a tone on the
colours, the softbox, the clear coat) holds its face near that colour.
Those values are set for three.js 0.187.0, the version in `site/index.html`'s
import map and in `installer/ui/vendor/three`. A new three.js can light the
same values differently (r181's reflections are lighter, r183 moved the room):
after an update, set them again until each face, light and dark, matches the
old version's.

## TrimUI Brick

`brick.glb`, `brick-poster.webp` and `brick-thumb.png` are the TrimUI Brick, built by
`tools/build-brick-model.py` from the published outline (73.2 x 109.9 mm; 11.8
deep above the back ledge, 19.9 below) and the key places measured for `src/device/brick_model.c`, the numbers it
draws the launcher's own Brick with. The product images those were measured on are reference
only: nothing is traced from them, and none of TrimUI's marks is on the model.
It is the purple Brick: the shell and keys purple, F1 and F2 light grey, as
TrimUI's photo shows them. Its shell is plastic, so no metal: a satin finish
under a clear coat gives it its highlights.

```sh
blender --background --python-exit-code 1 --python tools/build-brick-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 800 x 1100 for the taller Brick, with `res/readme/brick/systems.png`
on its screen. Its `Screen` mesh has the same 4:3 UVs; `site/pixel2.js` draws
the Brick's own captures on it.

## R36S

`r36s.glb`, `r36s-poster.webp` and `r36s-thumb.png` are the R36S, built by
`tools/build-r36s-model.py` from the maker's product sheet (80 x 119 x 35 mm,
the sticks included) and the key places measured on straight-on photos of a
real one for `src/device/r36s_model.c` (`docs/devices/r36s.md` names them).
The photos are reference only: nothing is traced from them, and no maker's
mark is on the model. It is a visual reconstruction, not CAD: every number
the script marks GUESS was not measured, and a caliper's number replaces it.
It is the white R36S of the maker's product photos: a white shell, glossy
black keys and d-pad, A B X Y's letters in their four colours, the sticks
as Nintendo Switch-style sticks in light grey rings (a black collar, the
cap with a raised rim and a dished top, as the Smart Pro's), the seam under the glass, the grille's dot
and the microphone's hole, one volume rocker, the ribs down the sides' lower
part, the panel and the ribbed grip on the back, and the shoulders as black
paddles angled out past it. 1.1.1 is its first release.

```sh
R36S_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-r36s-model.py -- --render
```

The poster's screen is `res/readme/r36s/systems.png`, the Pixel 2 poster's
home as the R36S draws it (`tools/readme-shots.py`'s `systems` shot with its
DEVICE set to `r36s`); `R36S_SCREEN` puts another 1024x768 shot there. The video's
straight-on render: `blender --background build/r36s-model/r36s.blend
--python video/device/render-device.py -- OUT_DIR 2000`, which writes
`r36s-front.png` and its `.json` at the Pixel 2's and the Brick's 22 px a
millimetre.

## TrimUI Smart Pro

`smartpro.glb`, `smartpro-poster.webp`, `smartpro-thumb.png` and
`smartpro-music.png` are the TrimUI Smart Pro, built by
`tools/build-smartpro-model.py` from the published outline (188 x 80 x 17
mm) and the key places measured on the line drawing in TrimUI's user manual,
the numbers `src/device/smartpro_model.c` and `src/tourdevice.c`'s Smart Pro
art draw the launcher's own Smart Pro with. The drawing is reference only:
nothing is traced from it, and none of TrimUI's marks is on the model. Like
the launcher's art, the body is one block with rounded ends, r 27: its back's
grips are not measured, so they are not drawn. Its screen is 113.3 x 63.7 mm,
16:9; its `Screen` mesh's UVs fill it, and `site/pixel2.js` draws a picture of
any shape into it whole. It is the black Smart Pro, sampled from a seller's
product photo of it (Data Frog's listing of the original Smart Pro, which
came in white, black and grey): the shell dark grey (`#333333` on its flat
face), the keys darker (`#1f1f1f`) with their letters raised in the same
plastic, the caps dark grey, the sticks' light rings frosted white. The shoulders' heights and depths and
the sticks' shape are measured on TrimUI's six-view product image (the white
Smart Pro, 5.54 px a millimetre): L and R 1 mm proud down the corner, L2
and R2 no taller but triggers reaching behind the back, and Switch-style
sticks, a cap 11.6 across with a raised rim and a dished top on a collar.

```sh
blender --background --python-exit-code 1 --python tools/build-smartpro-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 1720 x 880 for the wide Smart Pro, with
`res/readme/smartpro/systems.png` (1368 x 768, the launcher's 16:9 canvas)
on its screen, or `SMARTPRO_SCREEN`.

## BatleXP G350

`g350.glb`, `g350-poster.webp`, `g350-thumb.png` and `g350-music.png` are the
BatleXP G350, built by `tools/build-g350-model.py` from the published outline
(81 x 128 x 22 mm; 14.5 mm deep above the back ledge, 22.0 mm below) and the
key places measured on orthographic six-view product images (4.0 px/mm front,
1.61 px/mm sides and back) for `src/device/g350_model.c` (`docs/devices/g350.md`).
The images are reference only: nothing is traced from them, and no maker's mark
or vendor logo is on the model. It is a visual reconstruction, not CAD: every
number the script marks GUESS was not measured on the orthographic images, and
a caliper measurement replaces it.

It is the DMG retro grey BatleXP G350 (`#c5bdb3` on its flat face): warm grey
plastic shell with the asymmetric curved Game Boy-style bottom-right corner
(`r = 12.5 mm`) and six diagonal speaker slots, recessed screen bezel groove,
circular grooves framing the charcoal D-pad and A/B/X/Y diamond (glossy black
X and Y, glossy burgundy A and B, white letters), small round M button level
with X, angled SELECT and START pills with printed labels below them, dual
concave analog sticks in molded circular dish wells, left volume rocker and
TF2 slot, right POWER pill, round RESET button and TF1 slot, top USB-C port,
two LED lenses and 3.5 mm jack, bottom centered USB-C port surround, and
four contoured rear shoulder paddles flanking the central arch above three
horizontal grip ribs, six recessed screws and a plain upper back plate.

```sh
G350_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-g350-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 880 x 1280 for the 128 mm tall G350 (`frame_mm = 145.33`), with
`res/readme/g350/systems.png` on its screen (or `G350_SCREEN`), and
`res/readme/g350/nowplaying.png` for `g350-music.png`.

## TrimUI Smart Pro S

`smartpros.glb`, `smartpros-poster.webp`, `smartpros-thumb.png` and
`smartpros-music.png` are the TrimUI Smart Pro S. TrimUI keeps the Smart
Pro's body and layout (187.4 x 79.8 x 17.2 mm published, the Smart Pro's
188 x 80 x 17 within the model's precision), so `tools/build-smartpros-model.py`
runs `tools/build-smartpro-model.py` with `--smartpros`: the same body and
parts, with what the S changes on the outside. Those are measured on
TrimUI's six-view product image of the yellow Smart Pro S (5.54 px a
millimetre, the Smart Pro's six-view's scale) and on the key test picture in
its firmware 1.0.1, which is the Smart Pro's own drawing with one key added
(4.24 px a millimetre), the numbers `src/device/smartpros_model.c` draws the
launcher's Smart Pro S with:

- HOME, a round key 4.1 across on the top edge, its middle 20.8 mm left of
  the body's, between POWER and the USB-C port, as proud as POWER;
- POWER, 9.0 long, its middle 35.7 mm left (the Smart Pro's six-view shows
  its own 10.6 long);
- the fan's exhaust on the back under the top edge: two rows of round holes
  1.6 across and 2.2 apart, 12 over 13, their middle 38.9 mm right of the
  body's as the front faces you, 7.6 and 9.6 under the top edge;
- its intake lower on the back, under the exhaust, about (39.2, -1.1) and 24
  across. On the S its slots are cut in three discs that draw TrimUI's mark,
  which no model here carries: the model has one disc of slots with the
  three's area, 19.7 across.

Everything else is the Smart Pro's: TrimUI's key test pictures of the two
are one drawing but HOME, and the S's six-view shows the triggers reaching
as far behind the back. It is the yellow Smart Pro S of that image,
`#f5b34a` on its flat face below the glass, the keys, shoulders and d-pad
black, the sticks' caps dark grey in light grey rings. The posters' studio
and its AgX view wash a bright yellow toward white whatever the coat, so the
shell is `f0a000`, the photo's hue at full colour, and the poster's face
comes out about `#e8be86`, the nearest it keeps (`SMARTPROS_SHELL` sets
another). On the page its `model.studio` (less of the studio's reflections
and its softbox, a lighter tone, almost no clear coat) puts the face at
about `#e7bc54`, the nearest three.js keeps to the photo's with that shell.
The images are reference only: nothing is traced from them, and none of
TrimUI's marks is on the model.

```sh
blender --background --python-exit-code 1 --python tools/build-smartpros-model.py -- --render
```

The poster uses the Smart Pro's pose, studio and scale, 1720 x 880, with
`res/readme/smartpros/systems.png` on its screen (or `SMARTPROS_SCREEN`), and
`res/readme/smartpros/nowplaying.png` for `smartpros-music.png`.
