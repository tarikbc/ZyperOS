#!/bin/sh
# A damaged exFAT card as a stock R36S card was found (2026-12-11, fsck.exfat
# -n: "/gba: cluster ... is marked as free"): a folder whose cluster the
# allocation bitmap says is free. Made by the real tools: mkfs.exfat (the R36S
# release build's target exfatprogs, run with its own loader), the kernel's
# exfat driver for the folder and its files, then the folder's bit cleared in
# the bitmap: the folder's second cluster, so a repair that cuts the folder
# there loses the games listed after it. Run in plastron-builder, privileged (a loop mount), as root:
#   docker run --rm --privileged -u 0 -v plastron-work:/work:ro -v <this folder>:/t \
#     plastron-builder sh /t/make-damaged.sh
set -eu
export LC_ALL=C.UTF-8
T=/work/release-output-r36s/target
X="$T/lib/ld-linux-aarch64.so.1 --library-path $T/lib:$T/usr/lib"
W=$(mktemp -d)
truncate -s 64M $W/d.img
$X $T/usr/sbin/mkfs.exfat -L DAMAGED $W/d.img > /dev/null
mkdir $W/m
mount -t exfat -o loop $W/d.img $W/m
mkdir $W/m/gba $W/m/snes
i=100; while [ $i -lt 200 ]; do echo "game $i" > "$W/m/gba/Game $i (World).gba"; i=$((i+1)); done
echo "a game" > "$W/m/snes/Game (USA).sfc"
head -c 16384 /dev/urandom > $W/m/cover.png
umount $W/m
python3 - $W/d.img <<'PY'
import struct, sys
p = sys.argv[1]
f = open(p, 'r+b')
b = f.read(512)
heap, root = struct.unpack_from('<II', b, 88)[0], struct.unpack_from('<I', b, 96)[0]
bps, spc = 1 << b[108], 1 << b[109]
clus = lambda c: (heap + (c - 2) * spc) * bps
f.seek(clus(root)); d = f.read(bps * spc)
bitmap = None; marks = {}; i = 0
fat = struct.unpack_from('<I', b, 80)[0] * bps
while i < len(d) and d[i]:
    t = d[i]
    if t == 0x81:
        bitmap = struct.unpack_from('<I', d, i + 20)[0]
    if t == 0x85:
        n = d[i + 1]
        stream = d[i + 32: i + 64]
        name = b''.join(d[i + 64 + 32 * k + 2: i + 64 + 32 * k + 32] for k in range(n - 1)).decode('utf-16-le').rstrip('\0')
        first = struct.unpack_from('<I', stream, 20)[0]
        length = struct.unpack_from('<Q', stream, 24)[0]
        if name in ('gba', 'cover.png'):
            assert length > bps * spc, name + ' fits one cluster'
            if stream[1] & 2:    # NoFatChain: contiguous
                marks[name] = first + 1
            else:                # the FAT's entry for its first cluster
                f.seek(fat + 4 * first); marks[name] = struct.unpack('<I', f.read(4))[0]
        i += 32 * (n + 1)
        continue
    i += 32
assert bitmap and len(marks) == 2, (bitmap, marks)
for name, c in marks.items():
    k = c - 2
    f.seek(clus(bitmap) + k // 8); byte = f.read(1)[0]
    f.seek(clus(bitmap) + k // 8); f.write(bytes([byte & ~(1 << (k % 8))]))
    print(name + "'s second cluster", c, 'cleared in the bitmap')
f.close()
PY
$X $T/usr/sbin/fsck.exfat -n $W/d.img || true
head -c 4194304 $W/d.img | gzip -9n > /t/fixtures/damaged.img.gz
ls -l /t/fixtures/damaged.img.gz
