#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The controls over a clip are a film's (make check-clipcontrols). Diatom plays
a clip and the launcher a film, so the launcher draws the parts for it
(src/clipcontrols.c) and Diatom puts them together (diatom/src/clipfoot.c).
Here the launcher's own picture of a film's controls is held beside Diatom's of
a clip's in the same state, dot for dot: playing, standing, slow, a part being
chosen, and wound both ways, on a 4:3, a square and a 16:9 screen, light and
dark, in English, German and Russian (diatom/test/clipfoot_test.c). A film's
words are blended once and a clip's in steps, and each step rounds: how far
apart that can bring a dot is found with the SDL in use (diatom/test/clipblend.c),
2 or 3 of 255 on an arm64 and 4 or 5 on an x86_64, and no dot may be further.

With VHS Effect on both draw them with one code (diatom/src/tapelook.c,
deck_draw), so there only the words can differ: each has room in each language.

A game's rewind has one of a clip's keys, X, and its file is written too: it
stands where the clip's does, on the same band.

And the parts are drawn as each clip starts, so they are another theme's,
another language's and another screen's when those change."""
import argparse
import hashlib
import importlib.util
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
TEST = ROOT / "build-native/clipfoot-test"
BLEND = ROOT / "build-native/clipblend"
VSHOT_REC = 40          # src/video_player.h: a recording in each of the states below
TITLE = "S1 E5 \u00b7 Two Lamps"     # the sample film's


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


# As vplay_shot has them: 560 s of 1400. A recording's keys are a clip's, so the
# controls' band is held beside a recording's; what stands over the picture, which
# has the whole screen in a clip, beside a film's on Fill
FILM = {0: (50, ["top"]), 1: (51, ["top", "disc"]), 6: (54, ["top", "wind"]), 7: (55, ["top", "wind"])}
STATES = ["plays 0 0 560 1400 1", "stands 1 0 560 1400 1", "plays-slow 0 0 560 1400 .5", "stands-slow 1 0 560 1400 .5",
          "start 0 0 560 1400 1", "end 0 0 560 1400 1", "plays 0 -1 560 1400 1", "plays 0 1 560 1400 1"]
SCREENS = [("pixel2", "light", "en", range(8)), ("pixel2", "dark", "de", (0, 1, 3, 5)), ("pixel2", "light", "ru", (0, 3, 5)),
           ("r36splus", "light", "de", (0, 1, 3)), ("smartpro", "dark", "ru", (0, 1, 3, 7)), ("r36s", "light", "en", (0, 1))]


def still(path, w, h):
    row = b"\0" + b"\0\0\0" * w
    def chunk(kind, d): return struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(row * h)) + chunk(b"IEND", b""))


def corner(path):
    """The color of a PNG's first dot, which no filter changes"""
    d, at, idat = path.read_bytes(), 8, b""
    while at < len(d):
        n = struct.unpack(">I", d[at:at + 4])[0]
        if d[at + 4:at + 8] == b"IDAT":
            idat += d[at + 8:at + 8 + n]
        at += n + 12
    return zlib.decompress(idat)[1:4].hex()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--keep", help="keep the pictures and the files there")
    ap.add_argument("--film", help="a still in the film's place, in place of black, for a sheet: nothing is compared")
    o = ap.parse_args()
    shots = module("i18n_shots", ROOT / "tools/i18n-shots.py")
    R = shots.R
    bad = []
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        out = pathlib.Path(o.keep) if o.keep else tmp / "out"
        out.mkdir(parents=True, exist_ok=True)
        still(tmp / "black.png", 640, 360)
        R.media_card(tmp / "card")
        shots.set_files(tmp / "card", shots.SHOT_FILES["video-clip"], True)
        R.set_settings(tmp / "card", shots.SHOT_SETTINGS.get("video-clip"), True)
        (tmp / "card/ZyperOS/.last").write_text("MP4\n\n")

        def one(n):
            device, theme, lang, states = SCREENS[n]
            card, name = tmp / f"card{n}", f"{device}-{theme}-{lang}"
            shots.clone_card(tmp / "card", card)
            env = {**R.env_for(card), "ZYPEROS_SHOT_VIDEO": o.film or str(tmp / "black.png")}
            said, most = [], {}

            def launcher(*words):
                return subprocess.run([str(ROOT / "build-native/zyperos"), "--theme", theme, "--lang", lang, "--device", device, "--screen", "systems",
                                       "--phase", "3200", "--status", "10:08 24h wifi=off batt=82", *words], cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
            parts = out / f"{name}.dtcf"
            r = launcher("--shot", str(tmp / f"{name}.png"), "--clipcontrols", str(parts), TITLE)
            if r.returncode or not parts.exists():
                return [f"{name}: the parts were not written: {(r.stdout + r.stderr)[-400:]}"]
            game = out / f"{name}-game.dtcf"
            r = launcher("--shot", str(tmp / f"{name}.png"), "--clipcontrols", str(game), "")
            if r.returncode or not game.exists():
                return [f"{name}: the key of a game's rewind was not written: {(r.stdout + r.stderr)[-400:]}"]
            t = subprocess.run([str(TEST), "--key", str(game), str(parts)], capture_output=True, text=True)
            if t.returncode:
                said.append(f"{name}: {(t.stdout + t.stderr).strip()[-500:]}")
            for i in (() if o.film else states):
                for pose, look in ((VSHOT_REC + i, ["band"]), FILM.get(i, (0, []))):
                    if not look:
                        continue
                    shot = out / f"{name}-{pose}.png"
                    r = launcher("--shot", str(shot), "--music", "video-player", str(pose), "4")
                    if r.returncode or not shot.exists():
                        said.append(f"{name}: no picture of a film, {STATES[i]}: {(r.stdout + r.stderr)[-400:]}")
                        continue
                    # A recording's picture has the page beside it, at the screen's corner too; on Fill there is none
                    page = corner(shot) if look == ["band"] else "000000"
                    if page not in most:
                        t = subprocess.run([str(BLEND), str(parts), page], env=env, capture_output=True, text=True)
                        if t.returncode or not t.stdout.strip().isdigit():
                            return said + [f"{name}: how the SDL blends is not known: {(t.stdout + t.stderr).strip()[-400:]}"]
                        most[page] = t.stdout.strip()
                    for where in look:
                        t = subprocess.run([str(TEST), "--film", str(parts), str(shot), STATES[i], where, page, most[page]], capture_output=True, text=True)
                        if t.returncode:
                            said.append(f"{name}: {(t.stdout + t.stderr).strip()[-500:]}")
            t = subprocess.run([str(TEST), "--fit", str(parts)], capture_output=True, text=True)
            if t.returncode:
                said.append(f"{name}: {(t.stdout + t.stderr).strip()[-500:]}")
            return said

        with ThreadPoolExecutor(3) as pool:
            for said in pool.map(one, range(len(SCREENS))):
                bad += said
        sums = {}
        for device, theme, lang, _ in SCREENS:
            p = out / f"{device}-{theme}-{lang}.dtcf"
            if p.exists():
                sums.setdefault(hashlib.sha256(p.read_bytes()).hexdigest(), []).append(p.stem)
        # The R36S's screen is the Pixel 2's: the one pair that may be the same
        bad += [f"the same parts for {' and '.join(s)}" for s in sums.values() if len(s) > 1 and s != ["pixel2-light-en", "r36s-light-en"]]
    for b in bad:
        print("  FAIL", b)
    n = sum(len(s[3]) for s in SCREENS)
    if bad:
        sys.exit(f"check-clipcontrols: {len(bad)} wrong")
    print(f"check-clipcontrols: {n} pictures of a film's controls, each of them a clip's too, on {len(SCREENS)} screens")


if __name__ == "__main__":
    main()
