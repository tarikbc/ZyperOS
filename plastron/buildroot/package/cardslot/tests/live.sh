#!/bin/sh
# cardslot itself, in a privileged container on Docker's own kernel: a loop
# device stands for the card in TF2. A loop device is there before its file
# is, and attaching one sends "change", not the "add" a card in a slot
# sends, so each case attaches the card first and starts cardslot after (its
# look at sysfs at its start, the same reading as an add). Real mounts, real
# fsck.fat and e2fsck, the real FIFO and state file. Run it from this folder:
#   docker run --rm --privileged -u 0 -v plastron-work:/work:ro -v $PWD/../src:/s:ro \
#     -v $PWD/live.sh:/live.sh:ro plastron-builder sh /live.sh
set -u
O=/work/release-output-r36s
cd /tmp
gcc -std=gnu11 -O2 -Wall -Wextra -o /usr/sbin/cardslot /s/cardslot.c /s/card.c || exit 1
mkdir -p /opt/bin && ln -sf $O/host/sbin/fsck.fat /opt/bin/fsck.fat
# fsck.exfat: the R36S image's own exfatprogs, run with its own loader
T=$O/target
printf '#!/bin/sh\nexport LC_ALL=C.UTF-8\nexec %s/lib/ld-linux-aarch64.so.1 --library-path %s/lib:%s/usr/lib %s/usr/sbin/fsck.exfat "$@"\n' $T $T $T $T > /opt/bin/fsck.exfat
chmod 755 /opt/bin/fsck.exfat
export PATH=/opt/bin:$PATH
mkdir -p /mnt/SDCARD2 /etc/default /mnt/SDCARD/logs
truncate -s 64M fat.img; $O/host/sbin/mkfs.fat -F 32 -s 1 -n GAMES fat.img >/dev/null
truncate -s 32M ext.img; mke2fs -q -t ext4 -L extgames ext.img
truncate -s 8M zero.img
D=$(losetup -f); D=${D#/dev/}
printf 'DISK=%s\nSLOT=TF2\nCHECK_LOG=/mnt/SDCARD/logs/second-card-check.txt\n' "$D" > /etc/default/cardslot
st() { sed -n 's/^state //p' /run/cardslot/state 2>/dev/null; }
waitfor() { i=0; while [ "$(st)" != "$1" ] && [ $i -lt 300 ]; do sleep 0.1; i=$((i+1)); done; echo "  state: $(st) (wanted $1, about $((i*100)) ms)"; }
start() { losetup "/dev/$D" "$1"; rm -f /run/cardslot/state; cardslot 2>>/tmp/cs.err & CS=$!; }
stop() { kill $CS; wait $CS; echo "  stopped: exit $?, mounts at SDCARD2 after: $(grep -c ' /mnt/SDCARD2 ' /proc/mounts)"; losetup -d "/dev/$D"; }
echo "== a clean FAT32 card"; start fat.img; waitfor mounted
grep " /mnt/SDCARD2 " /proc/mounts | sed 's/^/  /'
sed -n 's/^\(dev\|fs\|kind\|label\|serial\|checked\|mount_ms\) /  \1 /p' /run/cardslot/state
echo "== Eject with a file open on it"; touch /mnt/SDCARD2/x; exec 8>/mnt/SDCARD2/x
echo eject > /run/cardslot/ctl; i=0; while ! grep -q refused /run/cardslot/state && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
echo "  state: $(st); $(grep refused /run/cardslot/state)"
exec 8>&-
echo "== Eject again, the file closed"; echo eject > /run/cardslot/ctl; waitfor ejected
echo "  mounts at SDCARD2: $(grep -c ' /mnt/SDCARD2 ' /proc/mounts)"
echo "== Flash Drive's hold of the ejected card, then its release"; echo hold > /run/cardslot/ctl; waitfor held
echo release > /run/cardslot/ctl; waitfor mounted
echo "== a hold while mounted"; echo hold > /run/cardslot/ctl; waitfor held
echo "  mounts at SDCARD2: $(grep -c ' /mnt/SDCARD2 ' /proc/mounts)"
echo release > /run/cardslot/ctl; waitfor mounted
echo "== stop with the card mounted"; stop
echo "== the FAT32 card not unmounted cleanly (Linux's state byte set)"; printf '\001' | dd of=fat.img bs=1 seek=65 conv=notrunc 2>/dev/null
start fat.img; waitfor mounted
sed -n 's/^\(checked\|status\|check_ms\) /  \1 /p' /run/cardslot/state
echo "  report: $(grep -- '---' /mnt/SDCARD/logs/second-card-check.txt | tail -1 | cut -c1-110)"
stop
echo "  the dirty byte after: $(od -An -tu1 -j65 -N1 fat.img)"
echo "== an ext4 card"; start ext.img; waitfor mounted
sed -n 's/^\(kind\|label\|serial\) /  \1 /p' /run/cardslot/state
grep " /mnt/SDCARD2 " /proc/mounts | sed 's/^/  /'
stop
echo "== an empty card"; start zero.img; waitfor unreadable; stop
echo "== a damaged exFAT card, as a stock R36S card was: /gba's cluster free in the bitmap"
# /gba's files, counted in its clusters along the FAT's chain (no mount: the
# kernel refuses the folder)
cat > /tmp/gbacount.py <<'PY'
import struct, sys
f = open(sys.argv[1], 'rb'); b = f.read(512)
heap, root, fat = struct.unpack_from('<I', b, 88)[0], struct.unpack_from('<I', b, 96)[0], struct.unpack_from('<I', b, 80)[0]
bps, spc = 1 << b[108], 1 << b[109]
def chain(c, contig, n):
    out = []
    while 2 <= c < 0xFFFFFFF7 and len(out) < n:
        out.append(c)
        if contig: c += 1
        else: f.seek(fat * bps + 4 * c); c = struct.unpack('<I', f.read(4))[0]
    return out
def read(c): f.seek((heap + (c - 2) * spc) * bps); return f.read(bps * spc)
d = read(root); i = 0; n = 0
while i < len(d) and d[i]:
    if d[i] == 0x85:
        k = d[i + 1]; st = d[i + 32:i + 64]
        name = b''.join(d[i + 64 + 32 * j + 2:i + 64 + 32 * j + 32] for j in range(k - 1)).decode('utf-16-le').rstrip('\0')
        if name == 'gba':
            size = struct.unpack_from('<Q', st, 24)[0]
            cl = chain(struct.unpack_from('<I', st, 20)[0], st[1] & 2, max(1, size // (bps * spc)))
            n = sum(1 for c in cl for e in range(0, bps * spc, 32) if read(c)[e] == 0x85)
        i += 32 * (k + 1); continue
    i += 32
print(n)
PY
gzip -dc /f/damaged.img.gz > damaged.img; truncate -s 64M damaged.img
cp damaged.img old.img
echo "  what a repair (fsck.exfat -p, the old check) does to it:"
fsck.exfat -p old.img > /tmp/p.txt 2>&1; echo "    status $?: $(grep -c ERROR /tmp/p.txt) error(s); $(cmp -l damaged.img old.img | wc -l) byte(s) of the card changed"
echo "    /gba's files after it: $(python3 /tmp/gbacount.py old.img) of $(python3 /tmp/gbacount.py damaged.img); a read-only look after: $(fsck.exfat -n old.img 2>&1 | grep -c ERROR) error(s)"
cp damaged.img ro.img
fsck.exfat -n ro.img > /dev/null 2>&1
echo "  cardslot's check alone (fsck.exfat -n): $(cmp -l damaged.img ro.img | wc -l) byte(s) of the card changed"
echo "  what cardslot does: the card marked not unmounted cleanly, then cardslot"
printf '\002' | dd of=damaged.img bs=1 seek=106 conv=notrunc 2>/dev/null
start damaged.img; waitfor mounted
sed -n 's/^\(checked\|status\) /    \1 /p' /run/cardslot/state
echo "    /gba as the kernel reads it: $(ls /mnt/SDCARD2/gba 2>&1 | head -1)"
echo "    /snes: $(ls /mnt/SDCARD2/snes 2>&1 | head -1)"
echo "    report: $(grep -- '---' /mnt/SDCARD/logs/second-card-check.txt | tail -1 | cut -c1-100)"
echo "    $(grep 'gba' /mnt/SDCARD/logs/second-card-check.txt | tail -1)"
stop
fsck.exfat -n damaged.img > /tmp/n2.txt 2>&1; echo "  after cardslot, a read-only look: $(grep -c 'gba: cluster' /tmp/n2.txt) /gba error(s): the folder is as it was, its games there"
echo "  /gba's files, counted in its own clusters: $(python3 /tmp/gbacount.py damaged.img) (100 when it was made)"
echo "== the asked repair, on the same damaged card (fresh, not marked dirty)"
gzip -dc /f/damaged.img.gz > rep.img; truncate -s 64M rep.img; cp rep.img rep0.img
start rep.img; waitfor mounted
sed -n 's/^\(checked\) /    \1 /p' /run/cardslot/state
echo "    /gba before: $(ls /mnt/SDCARD2/gba 2>&1 | head -1)"
echo "    the start (no check: the card was not dirty) changed $(cmp -l rep0.img rep.img | wc -l) byte(s) of it"
exec 8</mnt/SDCARD2/snes/'Game (USA).sfc'
echo repair > /run/cardslot/ctl; i=0; while ! grep -q refused /run/cardslot/state && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
echo "    a repair with a file open: $(st), $(grep refused /run/cardslot/state)"
exec 8<&-
echo repair > /run/cardslot/ctl
i=0; while [ "$(st)" = mounted ] && [ $i -lt 50 ]; do sleep 0.05; i=$((i+1)); done; echo "    then: $(st)"
waitfor mounted
sed -n 's/^\(repaired\|left\) /    \1 /p' /run/cardslot/state
echo "    /gba after: $(ls /mnt/SDCARD2/gba | wc -l) files; /snes: $(ls /mnt/SDCARD2/snes | wc -l)"
echo "    report: $(grep -- '---' /mnt/SDCARD/logs/second-card-check.txt | tail -2 | cut -c1-100 | tr '\n' '|')"
stop
echo "    after it, a read-only look: $(fsck.exfat -n rep.img 2>&1 | grep -c ERROR) error(s); /gba's files in its clusters: $(python3 /tmp/gbacount.py rep.img)"
echo "== cardslot's own lines (its stderr, where /dev/kmsg is not writable)"; sed 's/^/  /' /tmp/cs.err | head -30
