#!/usr/bin/env python3
"""Build the system art that is drawn as cells; Python 3.9+ and Pillow 9.1+.

A design in design/systems/original/pixel/<KEY>/ is pixel art on one grid,
128 or 256 cells square, written as text (design/pixel's way: one letter a
cell, '.' empty):

  palette.txt     one letter a color: "k #131622  outline"
  case.txt        the whole picture with nothing moved: 128 rows of 128 cells,
                  or 256 rows of 256 (the grid is the one case.txt has)
  poses/<n>.txt   each pose of the loop: the cells of the region that moves
  scene.json      the region (x, y, w, h in cells), the frames ([pose, ms]) and
                  the pose the still shows

A design that does not move has one frame and no region and no poses: its
picture is case.txt.

This writes what design/tools/systemart-original-pack.py writes for the other
designs, so the launcher's compiler (design/tools/systemart.py) and the PNG
check read them the same way: animations/<KEY>.png (each pose a 256-pixel
tile; a cell is two pixels on the 128 grid and one on the 256 grid),
<KEY>-still.png, <KEY>.json, and the catalogue.

    systemart-pixel.py            every design in pixel/
    systemart-pixel.py KEY ...    these designs
    systemart-pixel.py --check    fail when animations/ differs from the cells
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "design/systems/original"
PIXEL = ART / "pixel"
OUT = ART / "animations"
GRIDS, CELL = (128, 256), 256
KINDS = ("system", "utility", "card-folder")     # as design/systems/original/export.js names them
MAX_POSES, MAX_FRAMES = 64, 72
SELF = "../../tools/systemart-pixel.py"     # as the catalogue names a renderer: from design/systems/original


class CellError(ValueError):
    pass


def sha(data):
    return hashlib.sha256(data).hexdigest()


def palette(path):
    colors = {}
    for number, line in enumerate(path.read_text().splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        parts = line.split()
        if len(parts) < 2 or len(parts[0]) != 1 or len(parts[1]) != 7 or parts[1][0] != "#" or parts[0] in colors or parts[0] == ".":
            raise CellError(f"{path}: line {number} is not 'letter #rrggbb name'")
        colors[parts[0]] = tuple(int(parts[1][i:i + 2], 16) for i in (1, 3, 5)) + (255,)
    return colors


def cells(path, width, height):
    rows = [line for line in path.read_text().splitlines() if line.strip() and not line.startswith("#")]
    if len(rows) != height or any(len(row) != width for row in rows):
        raise CellError(f"{path}: not {width} x {height} cells")
    return rows


def grid_of(path):
    """A design's grid: the number of rows case.txt has."""
    count = sum(1 for line in path.read_text().splitlines() if line.strip() and not line.startswith("#"))
    if count not in GRIDS:
        raise CellError(f"{path}: {count} rows; a design is {' or '.join(map(str, GRIDS))} cells square")
    return count


def picture(case, region, rows, colors, name):
    """One pose whole: the case with the region's cells put over it, a cell CELL / grid pixels."""
    x0, y0, w, h = region
    GRID = len(case)
    image = Image.new("RGBA", (GRID, GRID))
    pixels = image.load()
    for y in range(GRID):
        inside = rows is not None and y0 <= y < y0 + h
        for x in range(GRID):
            letter = rows[y - y0][x - x0] if inside and x0 <= x < x0 + w else case[y][x]
            if letter == ".":
                continue
            if letter not in colors:
                raise CellError(f"{name}: the letter {letter!r} at {x}, {y} is not in the palette")
            pixels[x, y] = colors[letter]
    box = image.getbbox()
    if not box or box[0] < 1 or box[1] < 1 or box[2] > GRID - 1 or box[3] > GRID - 1:
        raise CellError(f"{name}: the picture is empty or touches the edge of the grid")
    return image.resize((CELL, CELL), Image.Resampling.NEAREST)


def png(image):
    stream = io.BytesIO()
    image.save(stream, format="PNG", optimize=True, compress_level=9)
    return stream.getvalue()


def build(key):
    """-> (meta, atlas PNG, still PNG) of one design."""
    folder = PIXEL / key
    scene = json.loads((folder / "scene.json").read_text())
    if scene.get("key") != key:
        raise CellError(f"{key}: scene.json names another design")
    colors = palette(folder / "palette.txt")
    GRID = grid_of(folder / "case.txt")
    case = cells(folder / "case.txt", GRID, GRID)
    step = CELL // GRID
    kind = scene.get("kind", "system")
    if kind not in KINDS:
        raise CellError(f"{key}: the kind {kind!r} is not one of {', '.join(KINDS)}")
    order, timeline = [], scene["frames"]
    if not 1 <= len(timeline) <= MAX_FRAMES:
        raise CellError(f"{key}: frame count out of bounds")
    for name, ms in timeline:
        if type(ms) is not int or not 10 <= ms <= 2000:
            raise CellError(f"{key}: {name} is shown for {ms} ms")
        if name not in order:
            order.append(name)
    if not 1 <= len(order) <= MAX_POSES:
        raise CellError(f"{key}: pose count out of bounds")
    if scene["still"] not in order:
        raise CellError(f"{key}: the still's pose is not in the loop")
    static = len(order) == 1
    tiles, seen = {}, {}
    if static:
        # A design that does not move: its picture is the case, shown by one frame
        if len(timeline) != 1 or "region" in scene or any((folder / "poses").glob("*.txt")):
            raise CellError(f"{key}: a design of one pose has one frame, no region and no poses")
        x0, y0, w, h = 0, 0, GRID, GRID
        tiles[order[0]] = picture(case, (0, 0, 0, 0), None, colors, f"{key}/{order[0]}")
    else:
        x0, y0, w, h = region = scene["region"]
        if not (0 <= x0 and 0 <= y0 and w > 0 and h > 0 and x0 + w <= GRID and y0 + h <= GRID):
            raise CellError(f"{key}: the region is outside the grid")
        for name in order:
            tiles[name] = picture(case, region, cells(folder / "poses" / f"{name}.txt", w, h), colors, f"{key}/{name}")
            same = seen.setdefault(tiles[name].tobytes(), name)
            if same != name:
                raise CellError(f"{key}: the poses {same} and {name} are the same picture")
        extra = sorted(p.stem for p in (folder / "poses").glob("*.txt") if p.stem not in order)
        if extra:
            raise CellError(f"{key}: poses the loop never shows: {', '.join(extra)}")
    cols = min(8, len(order))
    rows = -(-len(order) // cols)
    atlas = Image.new("RGBA", (cols * CELL, rows * CELL))
    for index, name in enumerate(order):
        atlas.paste(tiles[name], (index % cols * CELL, index // cols * CELL))
    at, still_at = 0, None
    for name, ms in timeline:
        if name == scene["still"] and still_at is None:
            still_at = at
        at += ms
    inputs = [f"pixel/{key}/{name}" for name in ("palette.txt", "case.txt", "scene.json")] + \
             ([] if static else [f"pixel/{key}/poses/{name}.txt" for name in sorted(order)])
    atlas_png, still_png = png(atlas), png(tiles[scene["still"]])
    meta = {
        "key": key, "name": scene["name"], "description": scene["description"],
        "cell": CELL, "cols": cols, "rows": rows, "unique": len(order), "duration_ms": at,
        "kind": kind, "static": static, "expected_poses": len(order), "pixel": True, "grid": GRID,
        "motion_bounds": [x0 * step, y0 * step, w * step, h * step],
        "frames": [{"tile": order.index(name), "ms": ms} for name, ms in timeline],
        "still_time_ms": still_at, "decoded_atlas_bytes": atlas.width * atlas.height * 4,
        "inputs": inputs, "renderers": [SELF],
        "input_sha256": {name: sha((ART / name).read_bytes()) for name in inputs},
        "renderer_sha256": {SELF: sha(Path(__file__).read_bytes())},
        "atlas": f"{key}.png", "still": f"{key}-still.png",
        "atlas_sha256": sha(atlas_png), "still_sha256": sha(still_png),
    }
    return meta, atlas_png, still_png


def same_pixels(path, data):
    """PNGs match by decoded pixels: Pillow releases encode one image to different bytes."""
    try:
        with Image.open(path) as old, Image.open(io.BytesIO(data)) as new:
            return old.size == new.size and old.convert("RGBA").tobytes() == new.convert("RGBA").tobytes()
    except (OSError, ValueError):
        return False


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("keys", nargs="*")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    keys = args.keys or sorted(p.name for p in PIXEL.iterdir() if (p / "scene.json").is_file())
    try:
        for key in keys:
            meta, atlas, still = build(key)
            if args.check:
                kept = json.loads((OUT / f"{key}.json").read_text())
                for name in ("atlas_sha256", "still_sha256"):       # of the files as they were written
                    meta[name] = kept.get(name)
                if kept != meta or not same_pixels(OUT / f"{key}.png", atlas) or not same_pixels(OUT / f"{key}-still.png", still):
                    raise CellError(f"{key}: animations/ differs from its cells; run design/tools/systemart-pixel.py")
            else:
                (OUT / f"{key}.png").write_bytes(atlas)
                (OUT / f"{key}-still.png").write_bytes(still)
                (OUT / f"{key}.json").write_text(json.dumps(meta, indent=2) + "\n")
        if not args.check:
            # The catalogue again, the way the pack writes it
            assets = [json.loads(p.read_text()) for p in sorted(OUT.glob("*.json")) if p.name != "catalogue.json"]
            catalogue = {"schema": 1, "cell": CELL, "assets": assets,
                         "total_png_bytes": sum(p.stat().st_size for p in OUT.glob("*.png")),
                         "largest_decoded_atlas_bytes": max(a["decoded_atlas_bytes"] for a in assets)}
            (OUT / "catalogue.json").write_text(json.dumps(catalogue, indent=2) + "\n")
    except (CellError, OSError, KeyError, TypeError, json.JSONDecodeError) as error:
        print(f"systemart-pixel: {error}", file=sys.stderr)
        return 1
    print(f"systemart-pixel: {len(keys)} designs {'verified' if args.check else 'built'}: {', '.join(keys)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
