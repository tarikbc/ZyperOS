#!/usr/bin/env python3
"""Every question with two answers fits, in every language, on every handheld
(src/confirmq.h, src/ds/confirm.h, DESIGN.md 11.3).

    python3 tools/confirm-fit-check.py          (make check-confirm)

The host launcher, as each handheld, lays out each question in each language
with the inventory's own words (--confirm-fit; src/shots.c's shot_ask_text:
Delete Game and Delete Screenshot with "Castlevania - Symphony of the Night")
and says, a line a question, how it laid it out. This fails on a question
whose answers are not side by side, whose words are not all shown whole (a
heading or an answer cut), whose question scrolls, or whose lines are not its
words (a space where a line was joined to a word that has none); and on a
question or a language missing.

Which questions there are is read from the table of src/confirmq.c, by name
(table_names), and the launcher's lines are held against those names, so a
question the launcher leaves out is named. No number of questions is written
here: one was, and two changes that each added a question each raised it by
one from the same number, so joined they agreed on a number one short, with
no conflict (tools/confirm-check.c says the same of its own).

The panel
is as wide on the Smart Pro's wide canvas as on the 4:3 screens (menu_most_w,
my rule for the 4:3 room); with its profile in the tree it is laid out
there too.

Then the fallbacks, with a name made long on purpose: Delete Game's question in
**meta** when **menu** does not fit, and scrolling in its room only past that,
the answers side by side all the while. It prints the table: per language and
handheld, the most lines a question takes and the questions in **meta**.
"""
import importlib.util
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("rs", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(spec)
spec.loader.exec_module(R)

# Every handheld in config/handhelds (tools/handhelds.py); on a wide canvas
# (the Smart Pro's, #398) the panel is its 4:3 width in the middle of it
sys.path.insert(0, str(ROOT / "tools"))
from handhelds import ids  # noqa: E402
DEVICES = tuple(ids())
LANGS = ("en", "zh-Hans", "es", "pt-BR", "fr", "de", "ja", "it", "vi", "ko")
# A row of the table of questions: [CQ_GAME_DELETE] = { "game-delete", ...
TABLE = re.compile(r'^\s*\[CQ_[A-Z0-9_]+\]\s*=\s*\{\s*"([^"]+)"', re.M)
# One answer alone, as wide as the panel (CQ_ONE): why a port closed, where no
# report can change it
ONE = {"why-retroarch", "why-memory", "why-portmaster", "why-files"}
LINE = re.compile(r"confirm-fit: (\S+) (\S+) side=(\d) small=(\d) meta=(\d) lines=(\d+) scroll=(\d) "
                  r"whole=(\d) heading=(\d) rule=(\d) w=(\d+) h=(\d+) words=(\d)")


def table_names(source=None):
    """The questions' names, as the table of src/confirmq.c has them: a source
    apart from the launcher's own lines, which are held against it"""
    return set(TABLE.findall(Path(source or ROOT / "src/confirmq.c").read_text()))


def unlike(where, laid, table):
    """What is wrong with the questions laid out at `where`, against the
    table: those not laid out, and those laid out that the table does not
    have, each by name. An empty list when they are the table's"""
    out = []
    gone, more = sorted(table - laid), sorted(laid - table)
    if gone:
        out.append("%s: %d of %d questions not laid out: %s" % (where, len(gone), len(table), ", ".join(gone)))
    if more:
        out.append("%s: laid out, and no question of src/confirmq.c: %s" % (where, ", ".join(more)))
    return out


def lay(device, tmp, item=None):
    card = Path(tmp) / "card"
    if not card.exists():
        R.demo_card(card, None, {"artwork": {}})
        (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")
    cmd = [str(ROOT / "build-native/zyperos"), "--shot", str(Path(tmp) / "s.png"), "--lang", "en",
           "--screen", "systems", "--status", "10:08 24h wifi=off batt=82", "--device", device,
           "--confirm-fit"]
    if item:
        cmd += ["--ask", "game-delete", item]
    r = subprocess.run(cmd, cwd=ROOT, env=R.env_for(card), text=True, errors="replace",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
    rows = {}
    for m in LINE.finditer(r.stdout):
        code, name, *v = m.groups()
        rows[(code, name)] = dict(zip(("side", "small", "meta", "lines", "scroll", "whole", "heading",
                                       "rule", "w", "h", "words"), map(int, v)))
    return r, rows


def canvas_h(png):
    """A shot's height: its canvas's, in units"""
    with open(png, "rb") as f:
        head = f.read(24)
    return struct.unpack(">I", head[20:24])[0]


def main():
    binary = ROOT / "build-native" / "zyperos"
    # Before anything is laid out: with no names to hold the launcher's lines
    # against, every question could be missing and nothing would say so
    table = table_names()
    if not table:
        print("FAIL no question's name found in src/confirmq.c: its table was not read")
        return 1
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    if not binary.is_file():
        print("FAIL no build-native/zyperos: make native first")
        return 1
    fails = []
    for device in DEVICES:
        with tempfile.TemporaryDirectory() as tmp:
            r, rows = lay(device, tmp)
            if r.returncode:
                fails.append("%s: the launcher ended with %d: %s" % (device, r.returncode, r.stdout[-400:]))
                continue
            fails += unlike(device, {n for (_, n) in rows}, table)
            print("  %s: the most lines a question takes, and the questions in meta" % device)
            for code in LANGS:
                mine = {n: v for (c, n), v in rows.items() if c == code}
                fails += unlike("%s %s" % (device, code), set(mine), table)
                for n, v in sorted(mine.items()):
                    if n in ONE:
                        if v["side"]:
                            fails.append("%s %s %s: one answer, laid out as two" % (device, code, n))
                    elif not v["side"]:
                        fails.append("%s %s %s: the answers stacked" % (device, code, n))
                    if v["scroll"]:
                        fails.append("%s %s %s: the question scrolls (%d lines in meta)" % (device, code, n, v["lines"]))
                    elif not v["whole"]:
                        fails.append("%s %s %s: a word cut (the heading or an answer)" % (device, code, n))
                    if not v["scroll"] and not v["words"]:
                        fails.append("%s %s %s: the lines do not say the question as it is written "
                                     "(a space put in a word, or one lost)" % (device, code, n))
                    if v["heading"] > 1:
                        print("    note: %s %s %s: the heading on two lines" % (device, code, n))
                most = max(mine.values(), key=lambda v: (v["meta"], v["lines"]), default=None)
                meta = sorted(n for n, v in mine.items() if v["meta"])
                worst = [n for n, v in mine.items() if most and v["lines"] == most["lines"] and v["meta"] == most["meta"]]
                print("    %-7s %s, %s; in meta: %s; small answers: %s" % (
                    code, "%d lines%s" % (most["lines"], " (meta)" if most["meta"] else "") if most else "-",
                    ", ".join(sorted(worst)[:3]), ", ".join(meta) or "none",
                    ", ".join(sorted(n for n, v in mine.items() if v["small"])) or "none"))
            gd = rows.get(("de", "game-delete"))
            if gd:
                print("    Delete Game, Castlevania - Symphony of the Night, de: %d lines in %s" % (
                    gd["lines"], "meta" if gd["meta"] else "menu"))
            # The fallbacks, on a name made long on purpose. A canvas taller
            # than 768 units (src/canvasfit.h: the R36S Plus's 1056, the
            # Smart Pro's 912, the Brick Pro's 888) gives the question the
            # added height: a long name fits whole in **menu** there, and
            # the longest a question's sentence holds (src/confirmq.c, 511
            # bytes) whole and not scrolling, in **menu** where the canvas
            # is 1024 high or more (its 8 lines), in **meta** where less
            # height was added
            long_name = "Castlevania - Symphony of the Night " * 3
            high = canvas_h(Path(tmp) / "s.png")
            tall, roomy = high > 768, high >= 1024
            r, rows = lay(device, tmp, long_name.strip())
            v = rows.get(("en", "game-delete"))
            if tall:
                if not v or v["meta"] or v["scroll"] or not v["side"] or not v["whole"]:
                    fails.append("%s: a long name does not fit Delete Game's question whole in the taller "
                                 "canvas's room: %s" % (device, v))
            elif not v or not v["meta"] or v["scroll"] or not v["side"] or not v["whole"]:
                fails.append("%s: a long name does not take Delete Game's question to meta, whole: %s" % (device, v))
            r, rows = lay(device, tmp, (long_name * 4).strip())
            v = rows.get(("en", "game-delete"))
            if tall:
                if not v or (roomy and v["meta"]) or v["scroll"] or not v["side"] or not v["whole"]:
                    fails.append("%s: the longest name does not fit Delete Game's question whole in the "
                                 "taller canvas's room (%d units high%s): %s"
                                 % (device, high, ", in menu" if roomy else "", v))
            elif not v or not v["meta"] or not v["scroll"] or not v["side"]:
                fails.append("%s: a name too long even for meta does not scroll: %s" % (device, v))
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("check-confirm: %d questions in %d languages on %s: side by side, nothing cut, nothing "
              "sliding" % (len(table), len(LANGS), ", ".join(DEVICES)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
