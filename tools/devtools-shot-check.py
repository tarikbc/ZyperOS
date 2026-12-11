#!/usr/bin/env python3
"""Developer Tools drawn as every handheld draws it, in both themes.

    make check-devtools-shots
    python3 tools/devtools-shot-check.py --keep DIR    and keeps the frames

Each handheld (config/handhelds), each theme: the groups' list, Buttons and
Input, its test under way (a few keys in its log, A and R1 lit, B's ring
part full), GPIO and one line's facts (src/devtools_screen.h,
devtools_shot). Every frame is drawn (the launcher says nothing is cut:
"devtools: cut: ..." where a word did not fit its place, src/
devtools_screen.c's fits), the test is a frame of its own, the two themes
differ, and the R36S's stick gauges stand where a Pixel 2 has its F keys'
room empty. And MENU > About, opened on its last row: Developer Tools is
there with Developer Mode on, and the tab is the one without it once it is
off (src/sys_menu.h, PM_DEVTOOLS).

Its words are English only and in no res/strings file, so check-i18n-shots
does not shoot it in every language; this does, in English.
"""
import argparse
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIN = ROOT / "build-native" / "zyperos"
sys.path.insert(0, str(ROOT / "tools"))
from handhelds import ids  # noqa: E402

SHOTS = ["list", "buttons", "buttons-test", "gpio", "gpio-line"]
fails = 0


def ck(cond, what):
    global fails
    if not cond:
        print("  FAIL", what)
        fails += 1


def card(d):
    for sub in ("root", "Roms/Game Boy", "userdata", "shared"):
        (d / sub).mkdir(parents=True, exist_ok=True)
    shutil.copy(ROOT / "config" / "systems.cfg", d / "root")
    (d / "Roms/Game Boy/Tetris.gb").touch()


def devmode(d, on):
    with closing(sqlite3.connect(d / "userdata" / "zyperos.db")) as db, db:
        db.execute("CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)")
        if on:
            db.execute("INSERT OR REPLACE INTO settings(key,value) VALUES('devmode','1')")
        else:
            db.execute("DELETE FROM settings WHERE key='devmode'")


def env(d):
    return dict(os.environ, ZYPEROS_HEADLESS="1", SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                ZYPEROS_ROOT=str(d / "root"), ZYPEROS_CARD=str(d), ZYPEROS_ROMS=str(d / "Roms"),
                ZYPEROS_USERDATA=str(d / "userdata"), ZYPEROS_SHARED=str(d / "shared"), ZYPEROS_WEB=str(d),
                ZYPEROS_FONT=str(ROOT / "res" / "fonts" / "menu.ttf"))


def shot(d, out, name, *args):
    path = out / (name + ".png")
    r = subprocess.run([str(BIN), "--shot", str(path), "--status", "10:08 wifi=off batt=82", *args],
                       env=env(d), cwd=ROOT, text=True, errors="replace",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    cut = [l for l in r.stdout.splitlines() if l.startswith(("devtools: cut:", "--devtools:", "i18n: "))]
    ck(r.returncode == 0 and path.is_file(), "%s: the shot failed (exit %d)" % (name, r.returncode))
    ck(not cut, "%s: %s" % (name, "; ".join(cut)))
    return path.read_bytes() if path.is_file() else None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--keep", type=Path, help="keep the frames in DIR/<device>/")
    ap.add_argument("--device", action="append", help="this handheld only (more than once for more)")
    args = ap.parse_args()
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_ttf", "SDL2_image"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL):
        print("skipped: no SDL2 for Developer Tools' shots")
        return 0
    if not BIN.is_file():
        print("FAIL no build-native/zyperos: make native first")
        return 1
    tmp = Path(tempfile.mkdtemp(prefix="zyperos-devtools-shots-"))
    try:
        d = tmp / "card"
        card(d)
        for dev in args.device or ids():
            out = (args.keep.resolve() / dev) if args.keep else tmp / dev
            out.mkdir(parents=True, exist_ok=True)
            print("%s:" % dev)
            frames = {}
            for theme in ("light", "dark"):
                devmode(d, True)
                for s in SHOTS:
                    frames[(s, theme)] = shot(d, out, "%s-%s" % (s, theme), "--device", dev, "--theme", theme,
                                              "--devtools", s)
                # MENU > About on its last row: Developer Tools with
                # Developer Mode on, Show Tutorial the last without it
                on = shot(d, out, "menu-about-on-%s" % theme, "--device", dev, "--theme", theme,
                          "--menu-tab", "5", "--menu", "Developer Tools")
                devmode(d, False)
                off = shot(d, out, "menu-about-off-%s" % theme, "--device", dev, "--theme", theme,
                           "--menu-tab", "5", "--menu", "0")
                ck(on is not None and off is not None and on != off,
                   "%s %s: About's tab is the same with Developer Mode on and off" % (dev, theme))
                ck(frames[("buttons", theme)] != frames[("buttons-test", theme)],
                   "%s %s: the test draws as the page at rest" % (dev, theme))
                ck(frames[("gpio", theme)] != frames[("gpio-line", theme)],
                   "%s %s: a line's facts draw as the list" % (dev, theme))
            for s in SHOTS:
                ck(frames[(s, "light")] != frames[(s, "dark")], "%s %s: the same in both themes" % (dev, s))
            print("  %d frames%s" % (len(frames) + 4, (" in " + str(out)) if args.keep else ""))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print("check-devtools-shots: %d failure%s" % (fails, "" if fails == 1 else "s"))
        return 1
    print("check-devtools-shots: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
