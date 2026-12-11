#!/usr/bin/env python3
"""MENU > Storage's page and a panel opening on it, at the motion's ends.

    make check-storage

A on a game on a system's page asks Delete Game's question over the page.
The page is a base, as MP4's shelf is (src/storage_screen.c, store_base_open): MENU's
panel leaves over it when it opens, and a panel opened on it comes from
nothing. Without that, the question opened as a swap from the last panel
drawn - MENU's, or the question before - which left over the page first:
a panel there, gone, and back (seen on the Pixel 2, 2026-11-08).

--storage delete-open --shot-at T is that open as the handheld does it:
MENU's panel at rest and drawn, Storage's page a base, a second on it, then
the question opening (src/shots.c, shot_motion). Held to the pictures it
must be, byte for byte, in both themes:

  - at 0, the page with nothing on it (--storage system);
  - at quick, the question at rest (--storage delete);
  - halfway, neither.

On a handheld with a second card slot (the R36S) the page has a tab for
each card (DESIGN.md 11.32), and --press l1|r1 with --shot-at T is a turn
as the handheld does it, on the shot's clock (src/storage_screen.c,
store_turn). Held, in both themes:

  - R1 on the System Card's tab turns to the Second Card's: at move, the
    Second Card's tab at rest (--storage card2), and halfway neither; and
    L1 back, at move, the System Card's tab on its first row;
  - L1 on the first tab and R1 on the last are edge: nothing turns, the
    frame is the tab's own, and the launcher says "edge";
  - the two tabs are not the same page;
  - on a handheld with one slot (the Pixel 2) L1 and R1 do nothing on the
    page, which is the page it always was.

The host build's --shot, drawn by SDL's software renderer, so it needs SDL2
and skips cleanly without it. The card is tools/readme-shots.py's
demonstration card, whose PlayStation shelf the page shows.
"""
import argparse
import importlib.util
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("readme_shots", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(R)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--binary", type=Path, default=ROOT / "build-native" / "zyperos",
                    help="the launcher to hold to it (another tree's build, to show a check fails there)")
    args = ap.parse_args()
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    binary = args.binary
    if not binary.is_file():
        print("FAIL no build-native/zyperos: make native first", file=sys.stderr)
        return 1
    design = (ROOT / "src" / "design.h").read_text()
    quick = int(re.search(r"#define DS_MS_QUICK (\d+)", design).group(1))
    move = int(re.search(r"#define DS_MS_MOVE (\d+)", design).group(1))
    fails = 0
    print("a panel opened on Storage's page comes from nothing, and comes once")
    with tempfile.TemporaryDirectory(prefix="zyperos-storage-motion-") as t:
        card = Path(t) / "demo"
        R.demo_card(card, None, {"artwork": {}})
        (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")

        said = {}
        # The system on the card has cardslot (the "has" line of
        # /etc/zyperos/system): the second card is offered (card2_offered)
        system = Path(t) / "system-cardslot"
        system.write_text("has cardslot\n")

        def shot(name, theme, *flags):
            out = Path(t) / ("%s-%s.png" % (name, theme))
            r = subprocess.run([str(binary), "--shot", str(out), "--theme", theme, "--screen", "systems",
                                "--status", "10:08 24h wifi=off batt=82", *flags],
                               cwd=ROOT, env=dict(R.env_for(card), ZYPEROS_SYSTEM_FILE=str(system)), text=True,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if r.returncode or not out.is_file():
                print("  FAIL %s/%s: the shot failed: %s" % (theme, name, r.stdout.strip()[-300:]))
                return None
            said[(name, theme)] = [l for l in r.stdout.splitlines() if re.match(r"storage: (L1|R1): ", l)]
            return out.read_bytes()

        for theme in ("light", "dark"):
            page = shot("page", theme, "--storage", "system")
            asked = shot("asked", theme, "--storage", "delete")
            at0 = shot("open-0", theme, "--storage", "delete-open", "--shot-at", "0")
            half = shot("open-half", theme, "--storage", "delete-open", "--shot-at", str(quick // 2))
            end = shot("open-end", theme, "--storage", "delete-open", "--shot-at", str(quick))
            if None in (page, asked, at0, half, end):
                fails += 1
                continue
            for ok, what in ((at0 == page, "the open starts from the page, with nothing on it"),
                             (end == asked, "the open is the question at rest at quick"),
                             (half not in (page, asked), "and is neither halfway")):
                if not ok:
                    print("  FAIL %s: %s" % (theme, what))
                    fails += 1

        print("a tab for each card on a handheld with a second slot: L1 and R1 turn, edge at the ends")
        for theme in ("light", "dark"):
            r36 = ("--device", "r36s")
            first = shot("tab1", theme, "--storage", "main", "0", *r36)
            second = shot("tab2", theme, "--storage", "card2", *r36)
            r1_end = shot("r1-end", theme, "--storage", "main", "0", "--press", "r1", "--shot-at", str(move), *r36)
            r1_half = shot("r1-half", theme, "--storage", "main", "0", "--press", "r1",
                           "--shot-at", str(move // 2), *r36)
            l1_end = shot("l1-end", theme, "--storage", "card2", "--press", "l1", "--shot-at", str(move), *r36)
            l1_edge = shot("l1-edge", theme, "--storage", "main", "0", "--press", "l1", *r36)
            r1_edge = shot("r1-edge", theme, "--storage", "card2", "--press", "r1", *r36)
            one = shot("one", theme, "--storage", "main", "0", "--device", "pixel2")
            one_r1 = shot("one-r1", theme, "--storage", "main", "0", "--press", "r1", "--device", "pixel2")
            if None in (first, second, r1_end, r1_half, l1_end, l1_edge, r1_edge, one, one_r1):
                fails += 1
                continue
            for ok, what in ((first != second, "the two cards' tabs are two pages"),
                             (said.get(("r1-end", theme)) == ["storage: R1: turned"],
                              "R1 on the System Card's tab turns: %s" % said.get(("r1-end", theme))),
                             (r1_end == second, "R1's turn ends on the Second Card's tab at rest at move"),
                             (r1_half not in (first, second), "and is neither tab halfway"),
                             (said.get(("l1-end", theme)) == ["storage: L1: turned"],
                              "L1 on the Second Card's tab turns back: %s" % said.get(("l1-end", theme))),
                             (l1_end == first, "L1's turn ends on the System Card's tab, its first row"),
                             (said.get(("l1-edge", theme)) == ["storage: L1: edge"] and l1_edge == first,
                              "L1 on the first tab is edge, and nothing turns"),
                             (said.get(("r1-edge", theme)) == ["storage: R1: edge"] and r1_edge == second,
                              "R1 on the last tab is edge, and nothing turns"),
                             (not said.get(("one-r1", theme)) and one_r1 == one,
                              "one slot: R1 does nothing on the page")):
                if not ok:
                    print("  FAIL %s: %s" % (theme, what))
                    fails += 1
    if fails:
        print("storage-motion: %d FAILED" % fails)
        return 1
    print("ok: Delete Game's question opens on Storage's page from nothing to at rest, and the cards' tabs\n"
          "turn on L1 and R1 with edge at their ends, in both themes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
