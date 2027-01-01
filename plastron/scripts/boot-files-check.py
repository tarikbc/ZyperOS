#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""A file of the boot partition that a person edits, in every form an editor
leaves it in (make check-boot-files).

r36s-boot.txt, g350-boot.txt, rg35xxsp-boot.txt and brick-boot.txt are plain
KEY=VALUE lines a person changes on a computer, and each board's start script
(boot-prelude.cmd) reads its own. Run as U-Boot runs it (ubootsh.py) with the
same words in five forms: Linux's line ends, Windows', the two mixed, and each
of the first two with no line end behind the last word. The words have to come
out the same, with no mark of the line's end in any of them. Every prelude that
imports a card's file has to be one of these: a new board's file is told."""

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ubootsh import Hush  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
BOARDS = ROOT / 'plastron/buildroot/board'

# board: its file, lines as a person has them, and a name with its value for each that has to come out
FILES = {
    'r36s': ('/r36s-boot.txt', ['#zy_audio=SPK', 'zy_args=ro rootwait', '', 'zy_start=plain'],
             {'zy_args': 'ro rootwait zyperos.start=plain', 'zy_start': 'plain'}),
    'g350': ('/g350-boot.txt', ['#zy_audio=SPK', 'zy_args=ro rootwait', '', 'zy_panel=1'],
             {'zy_args': 'ro rootwait', 'zy_panel': '1', 'zy_overlay': 'overlays/panel-1.dtbo'}),
    'rg35xxsp': ('/rg35xxsp-boot.txt', ['# the panel', '#zy_panel=plus', 'zy_theme=x', '', 'zy_panel=v2', 'zy_handheld=rg35xxplus'],
                 {'zy_panel': 'v2', 'zy_dtb': 'rg35xxsp-v2panel.dtb', 'zy_handheld': 'rg35xxplus', 'zy_theme': None}),
    'brick': ('/brick-boot.txt', ['# the handheld', 'zy_theme=x', '', 'zy_handheld=brickpro'],
              {'zy_handheld': 'brickpro', 'zy_theme': None}),
}
FILES['smartpro'] = FILES['brick']  # its prelude is the Brick's
FORMS = {
    'Linux line ends': lambda l: '\n'.join(l) + '\n',
    'Windows line ends': lambda l: '\r\n'.join(l) + '\r\n',
    'mixed line ends': lambda l: ''.join(x + ('\r\n' if i % 2 else '\n') for i, x in enumerate(l)),
    'Linux line ends, none behind the last word': lambda l: '\n'.join(l),
    'Windows line ends, none behind the last word': lambda l: '\r\n'.join(l),
}

fails = 0


def check(ok, what):
    global fails
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what))
    fails += not ok


def start(board, card):
    env = {'devtype': 'mmc', 'devnum': '0', 'distro_bootpart': '1', 'kernel_addr_r': '0x02200000'}
    h = Hush(env, card, mem={'0x07000114': 0, '0x03001000': 0})
    h.run((BOARDS / board / 'boot-prelude.cmd').read_text())
    return h


for board, (name, lines, want) in FILES.items():
    for form, text in FORMS.items():
        h = start(board, {name: text(lines)})
        got = {k: h.env.get(k) for k in want}
        marks = sorted(k for k, v in h.env.items() if '\r' in v)
        check(h.loads == [name] and got == want and not marks,
              '%s, %s with %s%s' % (board, name[1:], form, '' if got == want and not marks else ': %r, a mark in %s' % (got, marks)))

here = {p.parent.name for p in BOARDS.glob('*/boot-prelude.cmd')
        if re.search(r'^\s*load .*-boot\.txt', re.sub(r'\bif load', 'load', p.read_text()), re.M)}
check(here == set(FILES), "every board that reads a file of the card's is asked: %s" % ' '.join(sorted(here)))

print('boot-files: %s' % ('%d failed' % fails if fails else 'all fine'))
sys.exit(bool(fails))
