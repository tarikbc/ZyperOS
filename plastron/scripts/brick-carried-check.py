#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""make check-brick-carried: a handheld the Brick's card names.

The Brick's image can carry a handheld of its own chip on another board (a
line "ID brick" in config/handhelds), whose device tree sits in each slot
beside brick.dtb. The card says which handheld it is for with one line,
zy_handheld=ID, in brick-boot.txt on its boot partition (ZyperOS Installer
writes it). This runs the Brick's boot scripts, boot-prelude.cmd then
boot-slot.cmd, for each kind of card (plastron/scripts/ubootsh.py, U-Boot's
hush as far as they use it) and holds:

  - a card with no brick-boot.txt boots brick.dtb with the kernel's line it
    had before the line existed, and names no handheld;
  - a card that names a handheld boots that handheld's tree from the slot
    that starts (a or b) and adds zyperos.handheld=ID to the kernel's line,
    and nothing else on the line changes;
  - a slot whose system does not carry that handheld (no ID.dtb in it) boots
    brick.dtb and names none;
  - only the zy_handheld line is taken from the file: a zy_dtb=, bootargs=
    or any other line there changes nothing;
  - a zy_handheld left in U-Boot's environment is not the card's;
  - the Smart Pro, whose prelude is the Brick's, does the same with
    smartpro.dtb;
  - the release's system pack takes every device tree of the image, and
    zyperos-update puts every boot/ file of a pack into the slot, so a
    carried handheld's tree reaches the slot with each System Update.

Host Python, no device."""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ubootsh import Hush  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
fails = 0

# U-Boot's own addresses on the A133 (include/configs/sunxi-common.h), each
# its own value, so what was loaded where is told apart
ENV = {
    'kernel_addr_r': '0x40080000', 'kernel_comp_addr_r': '0x44000000',
    'ramdisk_addr_r': '0x4ff00000', 'fdt_addr_r': '0x4fa00000',
    'scriptaddr': '0x4fc00000', 'trial': '0', 'zy_theme': '',
}


def check(ok, what):
    global fails
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        fails += 1


def read(rel):
    with open(os.path.join(ROOT, rel)) as f:
        return f.read()


def boot(board, slot, card, env=None):
    """Run board's prelude and slot boot on a card (path -> text on its boot
    partition) with slot `slot` starting; the shell after"""
    files = {'/%s/Image.lz4' % slot: 'k', '/%s/initramfs.cpio.gz' % slot: 'i'}
    files.update(card)
    e = dict(ENV, **(env or {}))
    e['slot'] = slot
    h = Hush(e, files, mem={'0x07000114': 0, '0x03001000': 0})
    h.run(read('plastron/buildroot/board/%s/boot-prelude.cmd' % board))
    h.run(read('plastron/buildroot/board/%s/boot-slot.cmd' % board))
    return h


def words(h):
    return h.env.get('bootargs', '').split()


def tree(h):
    return h.loaded.get('${fdt_addr_r}')


def main():
    for board in ('brick', 'smartpro'):
        own = '%s.dtb' % board
        print(board)
        for slot in ('a', 'b'):
            mine = {'/%s/%s' % (slot, own): 't'}
            with_pro = dict(mine, **{'/%s/brickpro.dtb' % slot: 't'})
            line = {'/brick-boot.txt': 'zy_handheld=brickpro\n'}

            plain = boot(board, slot, mine)
            check(tree(plain) == '/%s/%s' % (slot, own) and
                  not any(w.startswith('zyperos.handheld') for w in words(plain)),
                  'slot %s, no brick-boot.txt: %s, no handheld on the kernel\'s line' % (slot, own))
            check(words(plain)[:6] == ['console=ttyS0,115200', 'loglevel=1', 'rdinit=/rdinit', 'cma=64M',
                                       'bootscr=1', 'zyperos.root=/dev/mmcblk0p'] and
                  'zyperos.slot=%s' % slot in words(plain),
                  'slot %s, no brick-boot.txt: the kernel\'s line as before' % slot)

            named = boot(board, slot, dict(with_pro, **line))
            check(tree(named) == '/%s/brickpro.dtb' % slot,
                  'slot %s, zy_handheld=brickpro and brickpro.dtb in the slot: brickpro.dtb' % slot)
            check(words(named) == words(plain) + ['zyperos.handheld=brickpro'],
                  'slot %s: the kernel\'s line gets zyperos.handheld=brickpro last, nothing else changes' % slot)

            missing = boot(board, slot, dict(mine, **line))
            check(tree(missing) == '/%s/%s' % (slot, own) and words(missing) == words(plain),
                  'slot %s, the card names brickpro but the slot has no brickpro.dtb: %s, no handheld'
                  % (slot, own))

            other = {'/brick-boot.txt': 'zy_dtb=evil.dtb\nbootargs=init=/bin/sh\nzy_theme=x\n'}
            extra = boot(board, slot, dict(with_pro, **other))
            check(tree(extra) == '/%s/%s' % (slot, own) and words(extra) == words(plain),
                  'slot %s, brick-boot.txt with other lines only: nothing taken from them' % slot)

            mixed = boot(board, slot, dict(with_pro, **{'/brick-boot.txt':
                                                         'zy_dtb=evil.dtb\nzy_handheld=brickpro\n'}))
            check(tree(mixed) == '/%s/brickpro.dtb' % slot and words(mixed) == words(named),
                  'slot %s, zy_handheld beside other lines: only zy_handheld is taken' % slot)

            left = boot(board, slot, with_pro, env={'zy_handheld': 'brickpro'})
            check(tree(left) == '/%s/%s' % (slot, own) and words(left) == words(plain),
                  'slot %s, zy_handheld left in U-Boot\'s environment, no card line: not the card\'s' % slot)

    # The system pack and the update: every tree the image's kernel build
    # made, each into the slot
    rel = read('plastron/scripts/release.sh')
    check(re.search(r'for dtb in "\$OUTPUT/images/"\*\.dtb; do cp "\$dtb" "\$SYS/boot/"; done', rel) is not None,
          'release.sh: the system pack takes every device tree in the image\'s images/')
    upd = read('update/main.c')
    check(upd.count('if (strncmp(f->path, "boot/", 5) || strchr(f->path + 5, \'/\')) continue;') >= 2,
          'zyperos-update: every boot/ file of a system pack goes into the slot (and counts for its room)')

    if fails:
        print('check-brick-carried: %d failed' % fails)
        sys.exit(1)
    print('check-brick-carried: all passed')


if __name__ == '__main__':
    main()
