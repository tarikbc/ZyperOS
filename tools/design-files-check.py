#!/usr/bin/env python3
"""Hold design/ as the one place a design file is kept (design/README.md).

    python3 tools/design-files-check.py

Fails, naming each file, when a tracked file outside design/:
  - is a byte copy of a file in design/: a copy kept by hand, which drifts the
    day its source changes. Take it from design/ at build time instead, or
    from design/export/ when it needs another size or name;
  - is a font, a 3D model or an interface sound: those are kept in design/
    alone (design/fonts, design/handhelds, design/sounds).
And when a tracked PNG, in design/ or not, carries a path of the computer that
made it in its text data (Blender writes the .blend's into each render).
Files that are no design but share a kind (a test's own fixture) are named
in ALLOWED below, each with why.
"""
import hashlib
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# The kinds a design file comes in: pictures, fonts, models, sounds, video
KINDS = {".png", ".svg", ".webp", ".jpg", ".jpeg", ".gif", ".ico", ".icns",
         ".ttf", ".otf", ".woff", ".woff2", ".glb", ".gltf", ".wav", ".mp4"}
# Of those, the kinds that live in design/ alone
ONLY_HERE = {".ttf", ".otf", ".woff", ".woff2", ".glb", ".gltf", ".wav"}

# path: why it may be where it is
ALLOWED = {
}


# A folder of someone's computer, as a tool writes it into a picture
PATH = re.compile(rb"/(?:Users|home|private|tmp|var|root)/|[A-Za-z]:\\")


def png_text(data):
    """A PNG's text chunks, unpacked, name and value"""
    at = 8
    while at + 8 <= len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"tEXt":
            yield body
        elif kind == b"zTXt":
            name, _, packed = body.partition(b"\0")
            yield name + b"\0" + zlib.decompress(packed[1:])
        elif kind == b"iTXt":
            name, _, rest = body.partition(b"\0")
            text = rest[2:].split(b"\0", 2)[2]
            yield name + b"\0" + (zlib.decompress(text) if rest[:1] == b"\1" else text)
        at += size + 12


def tracked():
    out = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z"],
                         capture_output=True, check=True).stdout
    return [p for p in out.decode().split("\0") if p]


def digest(path):
    return hashlib.sha256((ROOT / path).read_bytes()).hexdigest()


def main():
    files = [f for f in tracked() if Path(f).suffix.lower() in KINDS
             and (ROOT / f).is_file() and not (ROOT / f).is_symlink()]
    inside = {}
    for f in files:
        if f.startswith("design/"):
            inside.setdefault(digest(f), f)
    fails = []
    for f in files:
        if f.lower().endswith(".png") and any(PATH.search(t) for t in png_text((ROOT / f).read_bytes())):
            fails.append("%s: a path of the computer that made it is in its text data: write it without "
                         "(a Blender script sets its use_stamp_ values to False)" % f)
    outside = 0
    for f in files:
        if f.startswith("design/") or f in ALLOWED:
            continue
        outside += 1
        suffix = Path(f).suffix.lower()
        if suffix in ONLY_HERE:
            fails.append("%s: a %s outside design/: keep it in design/ and take it from there at build time"
                         % (f, suffix[1:]))
            continue
        twin = inside.get(digest(f))
        if twin:
            fails.append("%s: a copy of %s: take it from design/ at build time, or from design/export/"
                         % (f, twin))
    for f in sorted(ALLOWED):
        if not (ROOT / f).is_file():
            fails.append("%s: named in ALLOWED but not there: take it out of the list" % f)
    if fails:
        for line in fails:
            print("FAIL " + line)
        print("design-files: %d broken, with %d files outside design/ looked at" % (len(fails), outside))
        return 1
    print("design-files: %d design files in design/, none copied outside it; no PNG carries a computer's path; "
          "%d pictures outside are no copies, and no font, model or sound is" % (len(inside), outside))
    return 0


if __name__ == "__main__":
    sys.exit(main())
