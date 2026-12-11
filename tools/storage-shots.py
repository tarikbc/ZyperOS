#!/usr/bin/env python3
"""MENU > Storage's screens, every state in both themes and every language.

    make native
    python3 tools/storage-shots.py [--out DIR] [--lang en,fr|all] [--theme light,dark] [NAME ...]

Writes DIR/<theme>/<lang>/<name>.png (default build/storage-shots) from the
launcher's own --storage shots (src/storage_screen.c, storage_shot) on the README's
demonstration card (tools/readme-shots.py): the page on its stand-in card of
128 GB nearly full, a system's page, the two recommendations' questions,
Delete Game's question from a system's page, the page after Unused Art, the
first walk, the Music, Videos and Audiobooks pages with an album's question,
the lists in each of X's orders (A to Z, Last Played), and on a handheld
with a second card slot (the R36S) the tab for each card: the second card's
tab in each of its states, Eject's wait and its refusal, and Games on Both
Cards' question. For looking at, and for the README's and the site's shot:
the checks that hold what is drawn are check-storage (the numbers) and
check-i18n-shots (what does not fit, in every language).
"""
import argparse
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import i18n  # noqa: E402

_spec = importlib.util.spec_from_file_location("readme_shots", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(R)

SHOTS = {
    "main": ["main"],
    "system": ["system"],
    "art": ["art"],
    "states": ["states"],
    "ds": ["ds"],
    "ds-row": ["main", "0"],
    "delete": ["delete"],
    "done": ["done"],
    "first": ["first"],
    "zyperos": ["main", "zyperos"],
    "bios": ["main", "bios"],
    "music": ["music"],
    "videos": ["videos"],
    "books": ["books"],
    "music-rest": ["music", "rest"],
    "music-bgm": ["music", "bgm"],
    "media-delete": ["media-delete"],
    "videos-delete": ["videos-delete"],
    "main-az": ["main", "--storage-sort", "az"],
    "main-last": ["main", "--storage-sort", "last"],
    "system-az": ["system", "--storage-sort", "az"],
    "system-last": ["system", "--storage-sort", "last"],
    "music-az": ["music", "--storage-sort", "az"],
    # A handheld with a second card slot (the R36S): a tab for each card,
    # the second card's tab in each of its states, Eject and Games on Both
    # Cards (DESIGN.md 11.32)
    "tabs-main": ["main", "--device", "r36s"],
    "card2": ["card2", "--device", "r36s"],
    "card2-off": ["card2-off", "--device", "r36s"],
    "card2-eject": ["card2", "eject", "--device", "r36s"],
    "card2-both-row": ["card2", "both", "--device", "r36s"],
    "card2-system": ["card2", "system", "--device", "r36s"],
    "card2-other": ["card2", "other", "--device", "r36s"],
    "card2-both": ["card2-both", "--device", "r36s"],
    "card2-many": ["card2-many", "both", "--device", "r36s"],
    "card2-both-many": ["card2-both-many", "--device", "r36s"],
    "card2-ejecting": ["card2-ejecting", "--device", "r36s"],
    "card2-busy": ["card2-busy", "--device", "r36s"],
    "card2-out": ["card2-out", "--device", "r36s"],
    "card2-ejected": ["card2-ejected", "--device", "r36s"],
    "card2-reading": ["card2-reading", "--device", "r36s"],
    "card2-checking": ["card2-checking", "--device", "r36s"],
    "card2-unreadable": ["card2-unreadable", "--device", "r36s"],
    "card2-held": ["card2-held", "--device", "r36s"],
    "card2-first": ["card2-first", "--device", "r36s"],
    "card2-pop-joined": ["card2-pop-joined", "--device", "r36s"],
    "card2-pop-left": ["card2-pop-left", "--device", "r36s"],
    "card2-pop-ejected": ["card2-pop-ejected", "--device", "r36s"],
    "card2-az": ["card2", "--storage-sort", "az", "--device", "r36s"],
    "card2-unread": ["card2-unread", "unread", "--device", "r36s"],
    "card2-unread-many": ["card2-unread-many", "unread", "--device", "r36s"],
    "card2-pop-unread": ["card2-pop-unread", "unread", "--device", "r36s"],
    "card2-repair-row": ["card2-unread", "repair", "--device", "r36s"],
    "card2-checked": ["card2-checked", "repair", "--device", "r36s"],
    "card2-repair": ["card2-repair", "--device", "r36s"],
    "card2-repairing": ["card2-repairing", "--device", "r36s"],
    "card2-repaired": ["card2-repaired", "--device", "r36s"],
    "card2-repaired-some": ["card2-repaired-some", "--device", "r36s"],
    "card2-repaired-unread": ["card2-repaired-unread", "--device", "r36s"],
    "card2-repaired-unread-one": ["card2-repaired-unread-one", "--device", "r36s"],
    "card2-repair-busy": ["card2-repair-busy", "--device", "r36s"],
    "card2-repair-refused": ["card2-repair-refused", "--device", "r36s"],
}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, default=ROOT / "build/storage-shots")
    ap.add_argument("--lang", default="en", help="language codes with commas, or all (xx is the pseudo-locale)")
    ap.add_argument("--theme", default="light,dark")
    ap.add_argument("only", nargs="*")
    a = ap.parse_args()
    langs = i18n.CODES if a.lang == "all" else a.lang.split(",")
    a.theme = a.theme.split(",")
    binary = ROOT / "build-native/zyperos"
    if not binary.is_file():
        ap.error("run make native first")
    bad = 0
    with tempfile.TemporaryDirectory(prefix="zyperos-storage-") as t:
        card = Path(t) / "demo"
        R.demo_card(card, None, {"artwork": {}})
        (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")
        # The system on the card has cardslot ("has" in /etc/zyperos/system):
        # the R36S offers its second card (card2_offered)
        system = Path(t) / "system-cardslot"
        system.write_text("has cardslot\n")
        for theme in a.theme:
            for lang in langs:
                dest = a.out.resolve() / theme / lang
                dest.mkdir(parents=True, exist_ok=True)
                for name, flags in SHOTS.items():
                    if a.only and name not in a.only:
                        continue
                    target = dest / (name + ".png")
                    cmd = [str(binary), "--shot", str(target), "--theme", theme, "--lang", lang,
                           "--screen", "systems", "--status", "10:08 24h wifi=off batt=82",
                           "--storage", *flags]
                    r = subprocess.run(cmd, cwd=ROOT, env=dict(R.env_for(card), ZYPEROS_SYSTEM_FILE=str(system)),
                                       text=True,
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                    (dest / (name + ".log")).write_text(r.stdout)
                    cut = [l for l in r.stdout.splitlines() if l.startswith(("fit:", "i18n:"))]
                    if r.returncode or not target.is_file():
                        print(f"FAIL {theme}/{lang}/{name}: {r.stdout[-400:]}")
                        bad += 1
                    elif cut:
                        print(f"{theme}/{lang}/{name}: " + "; ".join(cut))
                    else:
                        print(f"{theme}/{lang}/{name}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
