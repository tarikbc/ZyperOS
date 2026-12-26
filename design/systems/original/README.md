# Original ZyperOS system art

The set contains 65 designs: 54 systems and shelves, PortMaster, two generic folders, and eight card folders.
Every animated design has a 256 × 256 atlas and a separate still image.
The folders also have standalone PNGs for their actual display sizes.

## View

Open `gallery.html` through a local HTTP server to view the exported animations.
The gallery includes all 65 designs, pause, and a dark background.
It starts paused when the system requests reduced motion.

```sh
python3 -m http.server 8881 --bind 127.0.0.1 --directory design/systems/original
```

Then open `http://127.0.0.1:8881/gallery.html`.
`index.html` runs the source animation renderer for editing and export.

## Artwork and motion

The built-in image tool generated the hardware illustrations.
The selected source files contain no pixels from another artist's work or from a photograph.
The source images remain unchanged in `source/`.
`manifest.json` identifies selected sources and superseded drafts.

The GBA startup uses original wordmark geometry and a measured 3900 ms sequence.
Other handhelds show their own startup where one exists.
Game Gear, Lynx, and Java ME have documented startup exceptions.
The selected hardware uses its real display or power behavior in those cases.
Each symbol has a loop of its own: the heart beats twice, the Arcade stick, buttons and coin move, and MP4's film runs while its note hops.
Ports, Doom, PICO-8 and TIC-80 use two poses, with 400 ms per pose.
The old moving reflection sweeps are removed.

Home consoles now load their real cartridges or discs.
The added mechanisms include the Sega CD flap and tray.
Virtual Boy uses its underside slot. MSX2 opens its cartridge cover.
The AES cartridge fully clears its slot before insertion.
The 3DO tray moves along the case depth direction without changing shape.
The SNES cartridge enters behind the slot edge.
Cases and cables remain fixed. The keys, lights and pads of a console move with its loop.

The renderer separates raster size from physical screen shape.
For example, Game Gear retains its 160 × 144 raster on a 4:3 display.
The other displays keep their verified proportions.
Each animated layer stays inside its declared region.

## Designs drawn as cells

62 of the 65 designs are pixel art on one grid of 256 cells, written as text in `pixel/`; its README says how.
A cell is one pixel in the atlas, so the small print of a case holds.
The case's cells come from its drawing in `source/` and are repaired by hand.
Each moving part is drawn from a small 3D model in the case's own camera: the lid has a rim and an underside, the Game Pak is a box that keeps its shape.
Nothing is scaled, turned or blended, and nothing fades: the disc is on its spindle, and the Game Pak lives in its chamber.
The Game Boy, Game Boy Color and Game Boy Advance keep their drawings, as the sections around this one say.

## Sources and records

- `prompts.json` records the first batch and its corrections.
- `groups/consoles.json` records 16 home consoles.
- `groups/handhelds.json` records 12 handhelds and the GBA startup work.
- `groups/arcade.json` records 14 arcade, computer, software, and shelf images.
- `groups/console-lids.json` records five disc and front-loading mechanisms.
- `groups/console-cartridges.json` records 12 cartridge-loading mechanisms.
- `groups/utility.json` records PortMaster and both folder designs.
- `groups/card-folders.json` records the eight static card folders, full prompts, source hashes, and size reviews.
- `pixel/README.md` records the designs drawn as cells: their loops, the hardware facts they rest on, and what is estimated.
- `manifest.json` records the selected PNGs and source hashes.
- `animations/catalogue.json` records every exported atlas, still, frame duration, and source hash.

Each group record includes full prompts, hardware references, corrections, and perspective checks.
Startup marks, hardware names, and hardware designs remain associated with their respective makers.
The new hardware illustrations do not make those marks original ZyperOS work.
The startup sequences are visual reconstructions.
No boot ROM, captured video, or sound ships in this set.

## Export and checks

`export.js` samples each reviewed animation into at most 64 unique poses.
The output uses transparent PNG atlases and explicit frame durations.
Identical frames share one tile.
The source images and animation code have separate hashes.

Run `ZyperArtExporter.batch(keys)` on `index.html` through the browser tool.
Save its JSON result, then run:

```sh
python3 design/tools/systemart-original-pack.py /path/to/export.json
/usr/bin/python3 tools/systemart-original-check.py
/usr/bin/python3 tools/systemart-symbol-pixels-check.py
```

A design drawn as cells is built by `design/tools/systemart-pixel.py`, with no browser; `--check` fails when `animations/` differs from its cells.
The PNG check holds such a design to whole cells: no blended pixel, no half-transparent pixel, no part between two cells.

Run `check.js` through the Playwright `browser_run_code` tool against `index.html`.
The browser check covers every system, fixed case pixels, moving regions, clipping, loop return, controls, narrow layout, and reduced motion.
The PNG check covers full catalogue coverage, every unique pose, alpha, source hashes, renderer hashes, dimensions, and frame budgets.

The PNG check covers all 65 designs.
The independent visual review has no remaining material findings. 
The review corrected controller colors, cable plugs, screen proportions, and the TurboGrafx-16 regional model.
PICO-8 and TIC-80 use isolated symbols and whole-pixel motion.
Their pixel regression check protects nearby lettering and the symbols' colors.

## Designs drawn from nothing

The home's symbols and the SG-1000 were placeholders drawn by scripts. They are drawn as cells now, each with a `make.py` that draws its cells with `pixel/tools/draw.py`:
Recents, Collections, All Games, Apps, Add your games, the Album card, MAME and the SG-1000
(`pixel/RECENTS`, `pixel/COLLECTIONS`, `pixel/ALLGAMES`, `pixel/APPS`, `pixel/ADD`, `pixel/SCREENSHOTS`, `pixel/MAME`, `pixel/SG1000`).
Favorites, MP4, Arcade, ScummVM, OpenBOR and PortMaster keep their drawing as the first pose, cell for cell, and their `make.py` adds the loop to it with `pixel/tools/keep.py`.
No placeholder is left.

## Utility files

`utility/portmaster-icon.png` is the transparent PortMaster icon.
The two `portmaster-cover-*.png` files are 512 × 656 covers for the light and dark themes.
PortMaster also has a crane animation of seven poses in `animations/`.

`utility/folder-large.png` is the 256-pixel folder with a blank count label.
The small folder uses its own simple drawing.
`utility/folder-small-24.png`, `-32.png`, `-40.png`, `-48.png`, and `-64.png` support list rows.
The game count stays outside the small icon.
`utility/manifest.json` records dimensions, hashes, and the large label position.

## Card folders

The card folders use one static pose each. Their generic objects contain no brands or label text.

| Key | Folder | Artwork |
| --- | --- | --- |
| `ROMS` | ROMs | Purple game cartridge with an original label illustration |
| `MUSIC` | Music | Vinyl record with album sleeve |
| `BOOKS` | Audiobooks | Book with headphones |
| `VIDEOS` | Videos | Video tape |
| `BIOS` | BIOS | Chip |
| `SAVES` | Saves | Memory card |
| `STATES` | Save States | Floppy disk |
| `BGM` | Menu music (`Roms/BGM`) | Audio cassette |

`animations/<KEY>-still.png` contains each 256-pixel still.
Each card folder was reviewed at 256, 56 and 40 pixels on light and dark backgrounds, for subject recognition, perspective, transparent margins and visible glow; `groups/card-folders.json` records the review.
The Music folder uses `MUSIC`. MP4's shelf and player use `MP4`. Any other folder keeps the small folder (`FOLDER_SMALL`).
The File Transfer page and the Storage page show each card folder's still under its key.

## Runtime

This is the launcher's system art. `design/tools/systemart.py` compiles it into `design/systems/system-icons` and `src/systemart_data.h`.
Each design keeps its 256-pixel first pose whole, with the moving region of every pose packed under it.
The launcher writes the region of the pose due into the first pose's texture.
This keeps each decoded atlas under 4 MiB; the largest is 3.94 MiB (Neo Geo).
The 128-pixel stills serve the home's row, the Storage page and the File Transfer page.
The small folder is the launcher's `FOLDER`: a folder of no system.
The eight card folders keep their keys.
The payload copies PortMaster's covers and icon to the card's `portmaster` folder, as `cover-light.png`, `cover-dark.png` and `icon.png` (`mk/payload.sh`).
The payload carries only the compiled files, not this source directory.
