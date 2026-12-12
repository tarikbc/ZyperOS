#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The boot partition's room, for every board's post-image (post-image-slots.sh).

    boot-room.py GENIMAGE_CFG BINARIES_DIR CLOSED_LISTS_DIR

A card keeps the boot partition it was laid out with, and System Update
(ZyperOS's update/main.c, docs/updates.md) fills it over the card's life, so
an image whose boot partition is too small for that is refused here, at the
build, not on a player's card at its second update. The most it ever holds:

- both system slots, a/ and b/, each with this build's slot files (the
  genimage.cfg's a/ files: the kernel, its device trees, an initramfs);
- one slot file once more: the update copies each beside the old one before
  the rename (update/main.c, boot_room), the largest at most;
- the closed files three times over: while an update puts a new system's in
  closed/ (closed_place), the running system's and the other slot's
  system's are still there until the sweep after it (closed_sweep), and a
  file whose bytes change is a new name beside the old one (docs/updates.md,
  "Closed files"). The image's own lists in its root
  (/usr/share/zyperos/closed/*.list, a file a line: its size, then its
  name on the card) say which, each name once;
- the files outside the slots (boot.scr, bootstate.txt, a board's own), once;
- each folder's directory: a name of up to 39 characters takes three long
  entries and its short one, 32 bytes each, and a folder its "." and "..".

Every file takes whole clusters of the boot partition's FAT, read from the
built boot.vfat itself, against its data clusters. Python's standard library
only.
"""
import os
import re
import struct
import sys

MB = 1 << 20


def fat_geometry(path):
    """A FAT's cluster size and the number of clusters its data area has, from
    its boot sector (FAT12, FAT16 or FAT32), less a FAT32's root folder"""
    with open(path, "rb") as f:
        b = f.read(512)
    bps, spc = struct.unpack_from("<HB", b, 11)
    reserved, fats, roots, total16 = struct.unpack_from("<HBHH", b, 14)
    fat16 = struct.unpack_from("<H", b, 22)[0]
    total = total16 or struct.unpack_from("<I", b, 32)[0]
    fat_sectors = fat16 or struct.unpack_from("<I", b, 36)[0]
    if not bps or not spc or not total or not fat_sectors:
        sys.exit("boot-room: %s is not a FAT" % path)
    root_sectors = (roots * 32 + bps - 1) // bps
    clusters = (total - reserved - fats * fat_sectors - root_sectors) // spc
    return bps * spc, clusters - (0 if fat16 else 1)


def boot_files(genimage):
    """The boot.vfat's files in genimage.cfg: (path on the partition, the
    file in images/ it is made from)"""
    with open(genimage, encoding="utf-8") as f:
        text = f.read()
    m = re.search(r"^image boot\.vfat \{(.*?)^\}", text, re.S | re.M)
    if not m:
        sys.exit("boot-room: no boot.vfat in %s" % genimage)
    files = re.findall(r'^\s*file (\S+) \{ image = "([^"]+)" \}', m.group(1), re.M)
    if not any(p.startswith("a/") for p, _ in files):
        sys.exit("boot-room: %s's boot.vfat has no slot files (a/)" % genimage)
    return files


def closed_files(lists):
    """The closed files the image's lists name: {name on the card: size}"""
    out = {}
    if not os.path.isdir(lists):
        return out
    for name in sorted(os.listdir(lists)):
        if not name.endswith(".list"):
            continue
        with open(os.path.join(lists, name), encoding="utf-8") as f:
            for line in f:
                w = line.split()
                if w:
                    out[w[1]] = int(w[0])
    return out


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__.splitlines()[2].strip())
    genimage, images, lists = sys.argv[1:]
    cluster, have = fat_geometry(os.path.join(images, "boot.vfat"))

    def clusters(size):
        return (size + cluster - 1) // cluster

    def folder(entries):
        return clusters((entries * 4 + 2) * 32)

    files = boot_files(genimage)
    slot = [os.path.getsize(os.path.join(images, src)) for p, src in files if p.startswith("a/")]
    once = [os.path.getsize(os.path.join(images, src)) for p, src in files if not p.startswith("a/")]
    closed = closed_files(lists)
    folders = {p.rsplit("/", 1)[0] for p, _ in files if "/" in p and not p.startswith("a/")}
    need = (2 * (sum(map(clusters, slot)) + folder(len(slot)))
            + clusters(max(slot))
            + 3 * sum(map(clusters, closed.values())) + (folder(3 * len(closed)) if closed else 0)
            + sum(map(clusters, once))
            + sum(folder(sum(1 for p, _ in files if p.startswith(d + "/"))) for d in folders))
    said = "two slots of %.1f MB each, %s, and %.2f MB more: %.1f MB of the boot partition's %.1f MB" % (
        sum(slot) / MB,
        "%d closed file%s of %.1f MB three times over" % (len(closed), "s"[:len(closed) != 1], sum(closed.values()) / MB)
        if closed else "no closed files",
        sum(once) / MB, need * cluster / MB, have * cluster / MB)
    if need > have:
        sys.exit("boot-room: boot.vfat cannot hold %s. Make the boot partition bigger (%s's boot.vfat size),"
                 " which every card then needs a fresh install for, or the slot files smaller"
                 % (said, genimage))
    print("boot-room: boot.vfat holds %s (%d%%)" % (said, need * 100 // have))


if __name__ == "__main__":
    main()
