#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""One frame of the boot animation as the picture zystart puts on the panel
at once (buildroot/package/zystart/src/picture.h, pic_read):

    start-logo.py FRAMES.bin OUT.pic

FRAMES.bin is the splash's own (scripts/make-splash-frames.py says its form);
the frame is the loop's first, the logo at rest. "ZYPIC4", the width, the
height, the words, then the pixels as runs: a word n with the top bit set and
one pixel for n of them, or n and the n pixels.
"""
import struct
import sys
import zlib


def frame(d):
    if d[:4] != b"TSPY":
        sys.exit("start-logo: no boot animation")
    w, h, count, _, loop = struct.unpack_from("<5H", d, 4)
    px, row = bytearray(w * h * 4), w * 4
    for i in range(min(loop, count - 1) + 1):
        at, = struct.unpack_from("<I", d, 16 + 4 * i)
        first, rows, size = struct.unpack_from("<HHI", d, at)
        if not rows:
            continue
        b = bytearray(zlib.decompress(d[at + 8:at + 8 + size]))
        for y in range(rows):           # each pixel is its difference to the one before it
            for x in range(y * row + 4, (y + 1) * row):
                b[x] = (b[x] + b[x - 4]) & 255
        px[first * row:(first + rows) * row] = b
    return w, h, struct.unpack("<%dI" % (w * h), px)


def packed(px):
    out, plain, i = [], [], 0
    while i < len(px):
        j = i
        while j < len(px) and px[j] == px[i]:
            j += 1
        if j - i >= 3:
            if plain:
                out += [len(plain)] + plain
                plain = []
            out += [1 << 31 | (j - i), px[i]]
        else:
            plain += px[i:j]
        i = j
    return out + ([len(plain)] + plain if plain else [])


if len(sys.argv) != 3:
    sys.exit(__doc__)
with open(sys.argv[1], "rb") as f:
    W, H, PX = frame(f.read())
WORDS = packed(PX)
with open(sys.argv[2], "wb") as f:
    f.write(struct.pack("<8s4I", b"ZYPIC4", W, H, len(WORDS), 0) + struct.pack("<%dI" % len(WORDS), *WORDS))
