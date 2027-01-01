#!/usr/bin/env python3
"""The ground between two tiles of Quick Settings keeps its color while the
cursor crosses it (DESIGN.md 11.99).

    python3 tools/quick-glide-check.py       (make check-quick-glide)

The host launcher draws single frames of the cursor's way from a tile to its
neighbor, sideways and down, over small tiles, wide ones and the levels, in
both themes, with Rounded and with Square corners, headless. Every pixel that
is ground in the picture before the move and in the one after it must be ground in
each frame between them, and one of those frames at least must be neither of
the two: so the cursor was seen on its way.
"""
import importlib.util
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    Image = None

ROOT = Path(__file__).resolve().parents[1]
# Keep the adaptive grid and the two-column USB layout under the same
# pixel check. Cross the levels from both sides and move on page two too.
WAYS = (("brick", "night", "rumble"), ("brick", "song", "brightness"),
        ("brick", "brightness", "volume"), ("brick", "transfer", "power"),
        ("pixel2", "song", "night"), ("pixel2", "night", "brightness"),
        ("pixel2", "brightness", "volume"), ("pixel2", "volume", "transfer"),
        ("pixel2", "lock", "power"))
FRAMES = (15, 40)


def module(name, file):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / file)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


R = module("rs", "readme-shots.py")
Z = module("zees", "charging-zees-check.py")


def shot(card, out, device, theme, corners, a, b, way):
    subprocess.run([str(ROOT / "build-native/zyperos"), "--shot", str(out), "--lang", "en", "--screen", "systems",
                    "--status", "10:08 24h wifi=3 batt=82 date=2026-03-04", "--device", device, "--theme", theme,
                    "--look", "lime,warm,black,%s,on" % corners, "--quick", "0", "glide=%s:%s:%d" % (a, b, way)],
                   cwd=ROOT, env=R.env_for(card), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   timeout=180, check=True)
    # Decode the 144 captures in native code when Pillow is available.
    # The launcher writes RGB or RGBA and the check compares RGB alone.
    if Image is not None:
        with Image.open(out) as img:
            w, h = img.size
            rgb = img.convert("RGB").tobytes()
        return w, h, [rgb[i:i + 3 * w] for i in range(0, len(rgb), 3 * w)]
    w, h, bpp, rows = Z.png_pixels(out)
    return w, h, [bytes(v for i in range(0, w * bpp, bpp) for v in row[i:i + 3]) for row in rows]


def boxes(first, last, w, h):
    """The rows and columns the move may touch: where the two ends differ"""
    ys = [y for y in range(h) if first[y] != last[y]]
    xs = [x for x in range(w) if any(first[y][x * 3:x * 3 + 3] != last[y][x * 3:x * 3 + 3] for y in ys[::4])]
    return min(xs), max(xs), min(ys), max(ys)


def main():
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    fails, frames = [], 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        card = tmp / "card"
        R.demo_card(card, None, {"artwork": {}})
        (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")
        for theme in ("light", "dark"):
            for corners in ("rounded", "square"):
                for device, a, b in WAYS:
                    what = "%s, %s, %s, %s to %s" % (device, theme, corners, a, b)
                    w, h, first = shot(card, tmp / "s.png", device, theme, corners, a, b, 0)
                    _, _, last = shot(card, tmp / "s.png", device, theme, corners, a, b, 100)
                    if first == last:
                        fails.append(what + ": no move in the picture")
                        continue
                    x0, x1, y0, y1 = boxes(first, last, w, h)
                    ground = first[y0 - 8][x0 * 3 - 24:x0 * 3 - 21]
                    moved = 0
                    for way in FRAMES:
                        _, _, now = shot(card, tmp / "s.png", device, theme, corners, a, b, way)
                        frames += 1
                        moved += now != first and now != last
                        bad = sum(1 for y in range(y0, y1 + 1) for x in range(x0 * 3, x1 * 3 + 3, 3)
                                  if now[y][x:x + 3] != ground
                                  and first[y][x:x + 3] == ground and last[y][x:x + 3] == ground)
                        if bad:
                            fails.append("%s, %d of 100: %d pixels of the ground between the tiles are lit"
                                         % (what, way, bad))
                    if not moved:
                        fails.append(what + ": the cursor was in no frame on its way")
                print(f"{theme}, {corners}: {frames} intermediate frames checked so far")
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("check-quick-glide: %d frames of the cursor's way, the ground between the tiles unlit in each" % frames)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
