#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The parts of the programs' files that a start needs first, for zystart
(buildroot/package/zystart), which reads them with every core before they are
asked for.

    start-hot.py fill PROGRAM TARGET_DIR LIST
        LIST's parts, as they lie in TARGET_DIR's files, into PROGRAM's empty
        table (src/hot.h). At each image, by board/zyperos/start-first.sh
    start-hot.py files TARGET_DIR LIST
        LIST's files as they are in TARGET_DIR, for the image's file order
    start-hot.py list TOUCH TARGET_DIR > LIST
        LIST from a start that was measured: TOUCH has a line "PATH PAGE" for
        each page of 4096 that the launcher had touched when its home was
        there, TARGET_DIR the image of that start

A list says where in a file's sections the pages lie, not where in the file:
a new build moves the sections, and what a start touches in them stays about
where it was. A part that is not hot any more costs its read, one that is
missing is read when the start comes to it; neither stops a start, so a list
is measured again when a start has become slower, not at each build. A file
that is not there stops the build.
"""
import collections
import glob
import os
import re
import struct
import sys

PAGE = 4096
BLOCK = 262144
FILES, RUNS, NAME = 40, 120, 72     # src/hot.h
MAGIC = b"ZYHOT1\0\0"
HEAD = "<HHI"
# What the system's loader does not read: the rest (names, relocations,
# tables of pointers) comes first, for all files, then these
CODE = (".text", ".rodata", ".eh_frame", ".eh_frame_hdr", ".gcc_except_table")
# The launcher's own files, in the order it needs them; any other is the
# graphics', and comes after these
FIRST = ("lib/ld-linux-aarch64.so.1", "lib/libc.so.6", "usr/share/zyperos/card/ZyperOS/zyperos.elf",
         "usr/lib/libSDL2-2.0.so.0", "usr/lib/libSDL2_image-2.0.so.0", "usr/lib/libSDL2_ttf-2.0.so.0",
         "usr/lib/libsqlite3.so.0", "usr/lib/libz.so.1", "usr/lib/liblzma.so.5", "usr/lib/libasound.so.2",
         "lib/libm.so.6", "usr/lib/libfreetype.so.6", "usr/lib/libpng16.so.16", "usr/lib/libbz2.so.1.0")


def sections(path):
    """{name: (offset, size)} of an ELF's sections that a start maps"""
    with open(path, "rb") as f:
        d = f.read()
    if d[:6] != b"\x7fELF\x02\x01":
        sys.exit("start-hot: %s is not a program of 64 bits" % path)
    at, = struct.unpack_from("<Q", d, 40)
    size, n, names = struct.unpack_from("<HHH", d, 58)
    head = [struct.unpack_from("<IIQQQQ", d, at + i * size) for i in range(n)]
    text = head[names][4]
    out = {}
    for name, kind, flags, _, off, length in head:
        if flags & 2 and kind != 8 and length:      # mapped, and in the file
            end = d.index(b"\0", text + name)
            out[d[text + name:end].decode()] = (off, length)
    return out


def found(target, name):
    """The file a list's name stands for, as the start opens it"""
    got = glob.glob(os.path.join(target, name))
    if len(got) != 1:
        sys.exit("start-hot: %s is %s times in the image" % (name, len(got)))
    p = got[0]
    while os.path.islink(p):
        to = os.readlink(p)
        p = target + to if to.startswith("/") else os.path.join(os.path.dirname(p), to)
    return os.path.relpath(p, target)


def runs(blocks):
    out = []
    for b in sorted(blocks):
        if out and out[-1][0] + out[-1][1] == b and out[-1][1] < 255:
            out[-1][1] += 1
        else:
            out.append([b, 1])
    return out


def fill(program, target, listed):
    hot, order = {}, []
    with open(listed) as f:
        for line in f:
            w = line.split()
            if not w or w[0].startswith("#"):
                continue
            path = found(target, w[0])
            have = sections(os.path.join(target, path))
            link, code = {0}, set()
            for part in w[1:]:
                name, a, z = re.fullmatch(r"(\S+):(\d+)-(\d+)", part).groups()
                if name not in have:
                    continue
                off, length = have[name]
                a, z = off + int(a) * PAGE, off + min((int(z) + 1) * PAGE, length)
                if a < z:
                    (code if name in CODE else link).update(range(a // BLOCK, (z - 1) // BLOCK + 1))
            hot[path] = (link, code - link)
            order.append((w[0] in FIRST, path))
    first = [p for own, p in order if own]
    table = [(p, r) for p in first for r in runs(hot[p][0])] + [(p, r) for p in first for r in runs(hot[p][1])]
    n = len(table)
    table += [(p, r) for own, p in order if not own for r in runs(hot[p][0] | hot[p][1])]
    files = [p for _, p in order]
    if len(files) > FILES or len(table) > RUNS or any(len(p) + 2 > NAME for p in files):
        sys.exit("start-hot: %d files and %d parts do not fit in src/hot.h" % (len(files), len(table)))
    out = MAGIC + struct.pack(HEAD, len(table), n, 0)
    out += b"".join(("/" + p).encode().ljust(NAME, b"\0") for p in files).ljust(FILES * NAME, b"\0")
    out += b"".join(struct.pack("<BBH", files.index(p), k, at) for p, (at, k) in table).ljust(RUNS * 4, b"\0")
    with open(program, "rb") as f:
        d = f.read()
    if d.count(MAGIC) != 1:
        sys.exit("start-hot: %s has no table to fill" % program)
    at = d.index(MAGIC)
    if any(d[at + len(MAGIC):at + len(out)]):
        sys.exit("start-hot: %s's table is filled already" % program)
    with open(program, "r+b") as f:
        f.seek(at)
        f.write(out)
    kb = [sum(k for _, (_, k) in t) * BLOCK // 1024 for t in (table[:n], table[n:])]
    print("start-hot: %d KB for the launcher, %d KB for the graphics, %d parts" % (kb[0], kb[1], len(table)))


def listing(touch, target):
    pages = collections.defaultdict(set)
    with open(touch) as f:
        for line in f:
            path, page = line.split()
            if path.startswith(("/lib/", "/usr/lib/", "/usr/share/zyperos/card/")):
                pages[path[1:]].add(int(page))
    named = {}
    for path in pages:
        # By the name that programs load it by, which stays when its version
        # changes: the shortest link to it with a number after .so
        where = os.path.dirname(path)
        links = [n for n in os.listdir(os.path.join(target, where)) if re.search(r"\.so\.\d", n) and
                 os.path.realpath(os.path.join(target, where, n)) == os.path.realpath(os.path.join(target, path))]
        name = os.path.join(where, min(links, key=len)) if links else path
        named[re.sub(r"(libgallium-)[\d.]+(\.so)$", r"\1*\2", name)] = path
    names = [n for n in FIRST if n in named] + sorted(n for n in named if n not in FIRST)
    print("# Where the R36S's start reads in the programs' files until its home is there:\n"
          "# scripts/start-hot.py list, from a measured start. A part is SECTION:FIRST-LAST,\n"
          "# in pages of 4096 from the section's start.")
    for n in names:
        parts = []
        for s, (off, length) in sorted(sections(os.path.join(target, named[n])).items(), key=lambda x: x[1]):
            base = off // PAGE
            p = sorted(x - base for x in pages[named[n]] if base <= x <= (off + length - 1) // PAGE)
            got = []
            for x in p:                 # a gap of less than a block's quarter costs less than a part
                if got and x - got[-1][1] <= 16:
                    got[-1][1] = x
                else:
                    got.append([x, x])
            parts += ["%s:%d-%d" % (s, a, z) for a, z in got]
        print(n, *parts)


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 4 and a[0] == "fill":
        fill(*a[1:])
    elif len(a) == 3 and a[0] == "files":
        with open(a[2]) as listed:
            print("\n".join(found(a[1], x.split()[0]) for x in listed if x.strip() and x[0] != "#"))
    elif len(a) == 3 and a[0] == "list":
        listing(*a[1:])
    else:
        sys.exit(__doc__)
