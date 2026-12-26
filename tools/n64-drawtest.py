#!/usr/bin/env python3
"""Writes a small Nintendo 64 program of our own that draws in 3D.

Every picture is one display list: a cleared screen, a triangle with a
texture and shaded corners, a shaded triangle, a flat one, a textured
rectangle, a filled one. Each takes another combine mode, so the graphics
plugin makes a shader program for each, and one texel changes every fourth
picture, so its texture cache is used too. No code and no data of anybody
else is in it.

It has no graphics microcode. An emulator that draws display lists itself
(HLE, both N64 cores' way here) only wants to know which kind of list it is:
Glide64 by the sum of the microcode's first 3 KB, GLideN64 by the name in its
data. The program gives them that sum and that name. It draws nothing on a
real Nintendo 64.

    python3 tools/n64-drawtest.py OUT.z64
"""
import struct
import sys

REG = {n: i for i, n in enumerate(
    "zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 "
    "s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra".split())}
IMM = {"addiu": 9, "sltiu": 11, "andi": 12, "ori": 13, "lui": 15, "lw": 35, "sw": 43, "beq": 4, "bne": 5}
SPECIAL = {"sll": 0, "srl": 2, "jr": 8, "addu": 33}


def assemble(text, base):
    """The few MIPS instructions the program needs, delay slots written out."""
    lines, labels = [], {}
    for line in text.splitlines():
        line = line.split("#")[0].strip()
        if line.endswith(":"):
            labels[line[:-1]] = base + 4 * len(lines)
        elif line.startswith("li "):          # always two words
            r, v = line[3:].split(",")
            v = int(v, 0)
            lines += [f"lui {r}, {v >> 16}", f"ori {r}, {r}, {v & 0xffff}"]
        elif line:
            lines.append(line)
    out = b""
    for i, line in enumerate(lines):
        op, _, rest = line.partition(" ")
        a = [x.strip() for x in rest.split(",")] if rest else []
        if op == "nop":
            w = 0
        elif op == "jr":
            w = REG[a[0]] << 21 | 8
        elif op == "addu":
            w = REG[a[1]] << 21 | REG[a[2]] << 16 | REG[a[0]] << 11 | 33
        elif op in ("sll", "srl"):
            w = REG[a[1]] << 16 | REG[a[0]] << 11 | int(a[2]) << 6 | SPECIAL[op]
        elif op in ("lw", "sw"):
            off, r = a[1].rstrip(")").split("(")
            w = IMM[op] << 26 | REG[r] << 21 | REG[a[0]] << 16 | int(off, 0) & 0xffff
        elif op in ("beq", "bne"):
            d = (labels[a[2]] - (base + 4 * i + 4)) >> 2
            w = IMM[op] << 26 | REG[a[0]] << 21 | REG[a[1]] << 16 | d & 0xffff
        elif op == "lui":
            w = 15 << 26 | REG[a[0]] << 16 | int(a[1], 0)
        else:
            w = IMM[op] << 26 | REG[a[1]] << 21 | REG[a[0]] << 16 | int(a[2], 0) & 0xffff
        out += struct.pack(">I", w)
    return out


# Where things are in the N64's memory; the file has them 0xc00 further on
CODE, LISTS, VIEW, MATRIX, VERTS, TEXTURE, UCODE, UDATA = 0x400, 0x3000, 0x3800, 0x3840, 0x3900, 0x4000, 0x5000, 0x6000
SCREEN = 0x100000                             # two of them, 0x30000 apart

BOOT = """
    li t0, 0xa4600000                         # copy the program to 0x400
    li t1, 0x400
    sw t1, 0(t0)
    li t1, 0x10001000
    sw t1, 4(t0)
    li t1, 0x7fff
    sw t1, 12(t0)
copying:
    lw t1, 16(t0)
    andi t1, t1, 3
    bne t1, zero, copying
    nop
    li t0, 0x80000400
    jr t0
    nop
"""

MAIN = f"""
    li s1, 0xa4400000                         # the picture: 320x240, 16 bits
    li t1, 0x3202
    sw t1, 0(s1)
    li t1, {SCREEN}
    sw t1, 4(s1)
    li t1, 320
    sw t1, 8(s1)
    li t1, 2
    sw t1, 12(s1)
    li t1, 0x03e52239
    sw t1, 20(s1)
    li t1, 0x20d
    sw t1, 24(s1)
    li t1, 0xc15
    sw t1, 28(s1)
    li t1, 0x0c150c15
    sw t1, 32(s1)
    li t1, 0x006c02ec
    sw t1, 36(s1)
    li t1, 0x002501ff
    sw t1, 40(s1)
    li t1, 0x000e0204
    sw t1, 44(s1)
    li t1, 0x200
    sw t1, 48(s1)
    li t1, 0x400
    sw t1, 52(s1)
    li s2, 0xa4000fc0                         # the graphics task
    li s3, 0xa4040000                         # the RSP
    li s4, 0xa4300000                         # the interrupts
    li s5, 0xa0002000                         # pictures so far, to be read
    addiu s0, zero, 0
frame:
    li t0, {0xa0000000 | TEXTURE}
    srl t1, s0, 2                             # a new texel every fourth picture
    sll t1, t1, 1
    sw t1, 0(t0)
    andi s6, s0, 1
    li t1, 1
    sw t1, 0(s2)                              # a display list
    sw zero, 4(s2)
    sw zero, 8(s2)
    li t1, 0x100
    sw t1, 12(s2)
    li t1, {UCODE}
    sw t1, 16(s2)
    li t1, 0x1000
    sw t1, 20(s2)
    li t1, {UDATA}
    sw t1, 24(s2)
    li t1, 0x800
    sw t1, 28(s2)
    sw zero, 32(s2)
    sw zero, 36(s2)
    sw zero, 40(s2)
    sw zero, 44(s2)
    sll t2, s6, 10
    li t1, {LISTS}
    addu t1, t1, t2
    sw t1, 48(s2)
    li t1, 0x400
    sw t1, 52(s2)
    sw zero, 56(s2)
    sw zero, 60(s2)
    li t1, 0x210d                             # go, and say when it is done
    sw t1, 16(s3)
drawing:
    lw t1, 16(s3)
    andi t1, t1, 1
    beq t1, zero, drawing
    nop
    addiu t1, zero, 8
    sw t1, 16(s3)
    li t1, 0x800
    sw t1, 0(s4)
low:
    lw t1, 16(s1)                             # the end of the picture
    andi t1, t1, 0x3ff
    sltiu t1, t1, 480
    bne t1, zero, low
    nop
    sll t2, s6, 17                            # 0x20000 + 0x10000 = 0x30000
    sll t3, s6, 16
    addu t2, t2, t3
    li t1, {SCREEN}
    addu t1, t1, t2
    sw t1, 4(s1)
high:
    lw t1, 16(s1)
    andi t1, t1, 0x3ff
    sltiu t1, t1, 100
    beq t1, zero, high
    nop
    addiu s0, s0, 1
    sw s0, 0(s5)
    beq zero, zero, frame
    nop
"""


def display_list(screen):
    c = []

    def w(a, b=0):
        c.append((a, b))

    def one_cycle(combine):
        w(0xE7000000)
        w(0xEF082C00, 0x0F0A4000)             # 1 cycle, bilinear, opaque
        w(*combine)

    w(0xE7000000)
    w(0xED000000, 0x005003C0)                 # scissor: all of it
    w(0xFF10013F, screen)                     # draw there
    w(0xEF300000)                             # fill: the background, dark blue
    w(0xF7000000, 0x000D000D)
    w(0xF64FC3BC)
    w(0xDC080008, VIEW)
    w(0xDA380007, MATRIX)                     # projection: as it is
    w(0xDA380003, MATRIX + 64)                # model: a hundredth
    w(0xD9000000, 0x00200004)                 # smooth shading
    w(0xD7000002, 0xFFFFFFFF)                 # texture on
    w(0xFD100000, TEXTURE)                    # 32x32, 16 bits
    w(0xF5100000, 0x07000000)
    w(0xE6000000)
    w(0xF3000000, 0x073FF100)
    w(0xE7000000)
    w(0xF5101000, 0x00014050)
    w(0xF2000000, 0x0007C07C)
    w(0x01000000 | 9 << 12 | 9 << 1, VERTS)
    one_cycle((0xFC127E24, 0xFFFFF9FC))       # texture times shade
    w(0x05000204)
    one_cycle((0xFCFFFFFF, 0xFFFE793C))       # shade
    w(0x0506080A)
    w(0xFA000000, 0xFFC020FF)                 # flat orange
    one_cycle((0xFCFFFFFF, 0xFFFDF6FB))
    w(0x050C0E10)
    one_cycle((0xFCFFFFFF, 0xFFFCF279))       # texture alone, a rectangle
    w(0xE4000000 | (120 * 4) << 12 | 60 * 4, (88 * 4) << 12 | 28 * 4)
    w(0xE1000000)
    w(0xF1000000, 0x04000400)
    w(0xE7000000)
    w(0xEF300000)                             # a green bar, filled
    w(0xF7000000, 0x07C107C1)
    w(0xF6000000 | (299 * 4) << 12 | 219 * 4, (20 * 4) << 12 | 210 * 4)
    w(0xE9000000)
    w(0xDF000000)
    return b"".join(struct.pack(">II", *x) for x in c)


def matrix(d):
    m = [0] * 16
    m[0] = m[5] = m[10] = int(d * 65536)
    m[15] = 65536
    return struct.pack(">16H", *(x >> 16 for x in m)) + struct.pack(">16H", *(x & 0xffff for x in m))


def vertex(x, y, s, t, r, g, b):
    return struct.pack(">hhhHhhBBBB", x, y, 0, 0, s * 32, t * 32, r, g, b, 255)


def rom():
    f = bytearray(0x100000)
    f[0:16] = struct.pack(">IIII", 0x80371240, 0x0000000F, 0x80000400, 0x00001444)
    f[0x20:0x34] = b"ZYPER DRAW TEST     "
    f[0x3B:0x40] = b"NZDE\0"

    def put(at, data):
        f[at + 0xC00:at + 0xC00 + len(data)] = data

    boot, main = assemble(BOOT, 0xA4000040), assemble(MAIN, 0x80000400)
    assert len(boot) < 0xFC0 and len(main) < 0x1C00
    f[0x40:0x40 + len(boot)] = boot
    put(CODE, main)
    for i in 0, 1:
        d = display_list(SCREEN + i * 0x30000)
        assert len(d) <= 0x400
        put(LISTS + i * 0x400, d)
    put(VIEW, struct.pack(">8h", 640, 480, 511, 0, 640, 480, 511, 0))
    put(MATRIX, matrix(1) + matrix(0.01))
    put(VERTS, b"".join((
        vertex(-90, -60, 0, 32, 255, 0, 0), vertex(-10, -60, 32, 32, 0, 255, 0), vertex(-50, 40, 16, 0, 255, 255, 255),
        vertex(10, -60, 0, 0, 255, 0, 255), vertex(90, -60, 0, 0, 0, 255, 255), vertex(50, 40, 0, 0, 255, 255, 0),
        vertex(-15, 50, 0, 0, 255, 255, 255), vertex(15, 50, 0, 0, 255, 255, 255), vertex(0, 90, 0, 0, 255, 255, 255))))
    put(TEXTURE, b"".join(struct.pack(">H", 0xFFFF if (x // 8 + y // 8) % 2 else 0x4211) for y in range(32) for x in range(32)))
    put(UCODE, struct.pack(">I", 0xAD0A6292))
    put(UDATA, b"\0" * 0x100 + b"RSP Gfx ucode F3DEX       fifo 2.05\0")
    return bytes(f)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with open(sys.argv[1], "wb") as o:
        o.write(rom())
