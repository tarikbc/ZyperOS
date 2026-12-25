#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Which languages tools/pixel-gate.py --targeted adds to its first look for
a change to the strings (string_langs), in a scratch repository of its own:
this tree's pixel-gate.py and i18n.py beside made-up res/strings and src/, a
base commit, and each change below in the working tree against it.

A language counts where a screen can draw a text differently while English
draws the same there:

- an existing string's Spanish text changed, its Spanish translation added
  (it drew English's) or taken away (it draws English's now): Spanish
- an existing string's English changed: English and the pseudo-locale only
- a plural's German "one" form changed: German
- a line of C that drew one string now drawing another with the same English
  and another Spanish, the strings themselves unchanged: Spanish
- the same with the second string new (split in two for Spanish): Spanish
- a string renamed with every text as it was: none

and none where English's frames show the change, or nothing is drawn:

- a new string in every language, drawn by a new line: none (it used to be
  every language, and so twice the first look)
- a new string with the same English as an old one, on a line of its own:
  none
- a string taken away in every language, with its line: none
- a note changed, a string moved to another file, nothing changed: none

make check-pixelgate-langs. Standard library and git; no launcher.
"""
import importlib.util
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
fails = []

LANGS = ("en", "zh-Hans", "es", "pt-BR", "fr", "de", "ja", "it", "vi", "ko", "ru")


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


def block(sid, texts, note=None):
    lines = ["[%s]" % sid]
    if note:
        lines.append("note = " + note)
    for code in LANGS:
        v = texts.get(code)
        if isinstance(v, tuple):
            lines += ["%s.one = %s" % (code, v[0]), "%s.other = %s" % (code, v[1])]
        elif v is not None:
            lines.append("%s = %s" % (code, v))
    return "\n".join(lines) + "\n"


def every(word):
    """A string in all eight, each language's word its code after the English"""
    return {code: word if code == "en" else "%s %s" % (word, code) for code in LANGS}


BACK = every("Back")
BACK_TOO = dict(every("Back"), es="Volver")
OLD = every("Old line")
SOLO = {"en": "Only English"}
GONE = every("Going away")
COUNT = {code: ("%d thing " + code, "%d things " + code) for code in LANGS}

A_TXT = (block("a.old", OLD, "a row") + "\n" + block("a.solo", SOLO) + "\n" +
         block("a.gone", GONE) + "\n" + block("a.back", BACK) + "\n" +
         block("a.back_too", BACK_TOO) + "\n" + block("a.count", COUNT))
B_TXT = block("b.other", every("Other"))

A_C = """#include "i18n.h"

void a_draw(void)
{
    draw(T(S_A_OLD));
    draw(T(S_A_SOLO));
    draw(T(S_A_GONE));
    draw(T(S_A_BACK));
    draw(T(S_A_COUNT));
    draw(T(S_B_OTHER));
}

void a_back_too(void)
{
    draw(T(S_A_BACK_TOO));
}
"""


def sh(cwd, *args):
    r = subprocess.run(args, cwd=cwd, text=True, capture_output=True)
    if r.returncode:
        raise SystemExit("%s: %s" % (" ".join(args), r.stderr))
    return r.stdout.strip()


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def edit(d, path, old, new):
    p = d / path
    text = p.read_text(encoding="utf-8")
    assert old in text, (path, old)
    p.write_text(text.replace(old, new, 1), encoding="utf-8")


def main():
    tmp = Path(tempfile.mkdtemp(prefix="zyperos-gatelangs-"))
    try:
        d = tmp / "repo"
        for sub in ("tools", "res/strings", "src"):
            (d / sub).mkdir(parents=True)
        shutil.copy(ROOT / "tools" / "pixel-gate.py", d / "tools" / "pixel-gate.py")
        shutil.copy(ROOT / "tools" / "i18n.py", d / "tools" / "i18n.py")
        shutil.copy(ROOT / "tools" / "scratch.py", d / "tools" / "scratch.py")
        (d / "res/strings/a.txt").write_text(A_TXT, encoding="utf-8")
        (d / "res/strings/b.txt").write_text(B_TXT, encoding="utf-8")
        (d / "src/a.c").write_text(A_C, encoding="utf-8")
        sh(d, "git", "init", "-q", "-b", "main")
        sh(d, "git", "config", "user.name", "gate")
        sh(d, "git", "config", "user.email", "gate@localhost")
        sh(d, "git", "config", "commit.gpgsign", "false")
        sh(d, "git", "add", "-A")
        sh(d, "git", "commit", "-qm", "base")
        base = sh(d, "git", "rev-parse", "HEAD")
        i18n = load("i18n_scratch", d / "tools" / "i18n.py")
        gate = load("pixel_gate_scratch", d / "tools" / "pixel-gate.py")

        def case(what, want, *edits):
            sh(d, "git", "reset", "-q", "--hard", base)
            sh(d, "git", "clean", "-qfd")
            for e in edits:
                e()
            got = gate.string_langs(base, i18n)
            check(got == set(want), "%s: %s (got %s)" % (
                what, ", ".join(sorted(want)) or "none", ", ".join(sorted(got)) or "none"))

        def add(path, text):
            def go():
                p = d / path
                p.write_text(p.read_text(encoding="utf-8") + "\n" + text, encoding="utf-8")
            return go

        def sub(path, old, new):
            return lambda: edit(d, path, old, new)

        def new_line(name):
            return sub("src/a.c", "    draw(T(S_B_OTHER));\n",
                       "    draw(T(S_B_OTHER));\n    draw(T(%s));\n" % name)

        case("a new string in every language, on a new line", [],
             add("res/strings/b.txt", block("b.new", every("Brand new"))), new_line("S_B_NEW"))
        case("an existing string's Spanish text changed", ["es"],
             sub("res/strings/a.txt", "es = Old line es", "es = Old line es, again"))
        case("an existing English-only string's Spanish translation added", ["es"],
             sub("res/strings/a.txt", "en = Only English\n", "en = Only English\nes = Solo inglés\n"))
        case("an existing string's Spanish translation taken away", ["es"],
             sub("res/strings/a.txt", "es = Old line es\n", ""))
        case("a string taken away in every language, with its line", [],
             sub("res/strings/a.txt", block("a.gone", GONE) + "\n", ""),
             sub("src/a.c", "    draw(T(S_A_GONE));\n", ""))
        case("an existing string's English changed", ["en", "xx"],
             sub("res/strings/a.txt", "en = Old line\n", "en = Old line, again\n"))
        case("a plural's German one form changed", ["de"],
             sub("res/strings/a.txt", "de.one = %d thing de", "de.one = %d Ding"))
        case("a string renamed, every text as it was", [],
             sub("res/strings/a.txt", "[a.back]", "[a.go_back]"),
             sub("src/a.c", "S_A_BACK)", "S_A_GO_BACK)"))
        case("a line of C that drew one string now draws an existing one with the same "
             "English and another Spanish", ["es"],
             sub("src/a.c", "    draw(T(S_A_BACK));\n", "    draw(T(S_A_BACK_TOO));\n"))
        case("a string split in two for Spanish: the line draws the new one", ["es"],
             add("res/strings/b.txt", block("b.back", dict(BACK, es="Regresar"))),
             sub("src/a.c", "    draw(T(S_A_BACK));\n", "    draw(T(S_B_BACK));\n"))
        case("a new string with an old one's English, on a line of its own", [],
             add("res/strings/b.txt", block("b.back", dict(BACK, es="Regresar"))),
             new_line("S_B_BACK"))
        case("a note changed", [],
             sub("res/strings/a.txt", "note = a row", "note = a row of the menu"))
        case("a string moved to another file", [],
             sub("res/strings/a.txt", block("a.gone", GONE) + "\n", ""),
             add("res/strings/b.txt", block("a.gone", GONE)))
        case("nothing changed", [])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("check-pixelgate-langs: %s" % ("all passed" if not fails else "%d FAILED" % len(fails)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
