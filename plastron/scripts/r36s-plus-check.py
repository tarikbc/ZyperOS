#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""make check-r36s-plus: the R36S Plus on the R36S's card.

The R36S Plus (board R36S Plus-V20 2025-03-18) is the R36S's board with a
720x720 panel, so the R36S's card runs it: r36s-boot.txt's zy_panel=plus
lays its panel's overlay, overlays/panel-plus.dtbo, on the R36S's device
tree, and names the handheld on the kernel's line (zyperos.handheld=r36splus)
so the launcher wears the Plus's profile (src/profile.c).

This holds:
  - overlays/panel-plus.dtbo is dtc's build of panel-plus.dts, and both hold
    the panel's lines as its stock trees have them, written out here by hand
    apart from the script that makes them (r36s-panel.py): the mode, the
    lanes, the format, the 19 init commands with their waits in hex (as
    generic-dsi reads them), and the size, 72 x 72 mm, not the trees' 153 x 85;
  - the card carries it (genimage.cfg; post-image.sh copies panel-*.dtbo);
  - what the boot puts on the kernel's line, the R36S's boot-prelude.cmd and
    boot-slots.cmd run here for each kind of card (U-Boot's hush, the few
    commands they use): a card that names a handheld (zy_handheld=ID) gets
    zyperos.handheld=ID whatever its panel; one that names none gets
    zyperos.handheld=r36splus for zy_panel=plus alone, zyperos.handheld=rgb20s
    for the Powkiddy RGB20S's panel, zy_panel=rgb20s, and nothing for any
    other panel or none; a clone board (zy_clone=) gets nothing either way,
    but the R36 Ultra X's own, zy_clone=ultrax: zyperos.handheld=r36ultrax,
    whatever else the card names;
    and a value left in U-Boot's environment from before is not the card's;
  - the id is a handheld the R36S's image carries (config/handhelds);
  - r36s-boot.txt tells an R36S Plus's owner the line.

Host Python and dtc, no device."""
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
BOARD = os.path.join(ROOT, 'plastron', 'buildroot', 'board', 'r36s')
fails = 0

# The panel's lines, from its stock trees (dArkOSen-R36S's, dArkOSRE-R36's,
# arkos4clone's, the same in all three): an ST7703 (SETEXTC, b9 f1 12 83,
# first after sleep out), 720x720 at 36.5 MHz, four lanes, rgb888. The waits
# are generic-dsi's, in hex: fa is 250 ms after sleep out, 32 is 50 ms after
# display on.
WANT = [
    'G size=72,72 delays=20,150,20,120,20 format=rgb888 lanes=4 flags=0xe03',
    'M clock=36500 horizontal=720,45,4,45 vertical=720,15,3,11 default=1',
    'I seq=11 wait=fa',
    'I seq=b9f11283',
    'I seq=ba338105f90e0e2000000000000000442500900a0000014f01000037',
    'I seq=b82522f063',
    'I seq=bf021100',
    'I seq=b31010282803ff00000000',
    'I seq=c0737350500000127000',
    'I seq=bc46',
    'I seq=cc0b',
    'I seq=b480',
    'I seq=b23c1230',
    'I seq=e307070b0b030b00000000ff00c010',
    'I seq=c13600323277f1cccc77773333',
    'I seq=b50a0a',
    'I seq=b68888',
    'I seq=e9c8100a100fa1801231234786a180470800000d00000000000d00000048028baf4602888888888848138baf5713888888888800000000000000000000000000',
    'I seq=ea9612010101780200000000004f318ba8317588888888884f208ba820648888888888230000010200000000000000000000000000000040a18000000000',
    'I seq=e0000a0f293b3f4239060d10131514151017000a0f293b3f4239060d10131514151017',
    'I seq=29 wait=32',
]


def check(ok, what):
    global fails
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        fails += 1


def read(rel):
    with open(os.path.join(ROOT, rel), encoding='utf-8') as f:
        return f.read().replace('\r\n', '\n')


def described(text):
    """The panel_description strings in a .dts text, in order. A string list
    is the same bytes written either way, "a", "b" or "a\\0b": dtc 1.8
    prints a .dtb's list the first way and 1.7 (Ubuntu 24.04's) the second,
    so a string's \\0 ends one string and starts the next"""
    m = re.search(r'panel_description\s*=\s*(.*?);', text, re.S)
    if not m:
        return []
    return [part for s in re.findall(r'"([^"]*)"', m.group(1)) for part in re.split(r'(?<!\\)\\0', s)]


class Hush:
    """The part of U-Boot's hush the R36S's boot scripts use, enough to run
    them on a card: setenv, if/then/else/fi on `test` (-n, -z, =, !=) and on
    `load` (true when the card has the file: r36s-boot.txt alone here),
    `env import` (the card's KEY=VALUE lines over the environment). Any
    other command is one the boot runs for its effect on the device (the
    kernel's load, fdt, zypmicrst) and changes no variable here; a command
    in a condition this does not know fails the check."""

    def __init__(self, env, card):
        self.env, self.card = dict(env), card

    def expand(self, text):
        return re.sub(r'\$\{(\w+)\}', lambda m: self.env.get(m.group(1), ''), text)

    def words(self, text):
        out = []
        for m in re.finditer(r'"([^"]*)"|(\S+)', text):
            out.append(self.expand(m.group(1) if m.group(1) is not None else m.group(2)))
        return out

    def cond(self, text):
        w = self.words(text)
        if w[:1] == ['test']:
            a = w[1:]
            if len(a) == 2 and a[0] in ('-n', '-z'):
                return (a[1] != '') == (a[0] == '-n')
            if len(a) == 3 and a[1] in ('=', '!='):
                return (a[0] == a[2]) == (a[1] == '=')
        if w[:1] == ['load']:
            return self.card is not None and w[-1] == '/r36s-boot.txt'
        raise ValueError('a condition the check cannot run: %s' % text)

    def command(self, text):
        w = self.words(text)
        if w[:1] == ['setenv']:
            if len(w) == 2:
                self.env.pop(w[1], None)
            else:
                self.env[w[1]] = ' '.join(w[2:])
        elif w[:2] == ['env', 'import']:
            for line in self.card or []:
                k, _, v = line.partition('=')
                self.env[k] = v

    def run(self, text):
        # one statement a piece: split each line at "; " outside quotes
        stmts = []
        for line in text.split('\n'):
            line = line.split('#', 1)[0] if line.lstrip().startswith('#') else line
            stmts += [t.strip() for t in re.split(r';\s+(?=(?:[^"]*"[^"]*")*[^"]*$)', line) if t.strip()]
        # each open if: (its branch runs, a branch of it ran)
        stack = []
        live = lambda: all(r for r, _ in stack)
        for t in stmts:
            if t.startswith('if '):
                ran = live() and self.cond(t[3:])
                stack.append((ran, ran))
            elif t == 'then':
                continue
            elif t.startswith('then '):
                if live():
                    self.command(t[5:])
            elif t == 'else':
                _, took = stack.pop()
                outer = live()
                stack.append((outer and not took, True))
            elif t == 'fi':
                stack.pop()
            elif live():
                self.command(t)
        if stack:
            raise ValueError('an if with no fi')
        return self


def boot_line(card, env=None):
    """The kernel's line the R36S's boot scripts make on this card (a list
    of KEY=VALUE lines, None for no r36s-boot.txt), from U-Boot's own
    environment `env`"""
    pre = read('plastron/buildroot/board/r36s/boot-prelude.cmd')
    tail = read('plastron/buildroot/board/r36s/boot-slots.cmd')
    h = Hush(env or {}, card).run(pre).run(tail)
    return h.env.get('bootargs', '').split()


def handheld_words(card, env=None):
    return [w for w in boot_line(card, env) if w.startswith('zyperos.handheld')]


def main():
    dts = read('plastron/buildroot/board/r36s/overlays/panel-plus.dts')
    lines = described(dts)
    check(lines == WANT, 'panel-plus.dts holds the R36S Plus panel\'s lines as its stock trees have them '
          '(720x720, 36.5 MHz, 19 init commands, waits in hex, 72 x 72 mm)')
    if lines != WANT:
        for k, (a, b) in enumerate(zip(lines + [''] * len(WANT), WANT + [''] * len(lines))):
            if a != b:
                print('       line %d: %r, not %r' % (k + 1, a, b))
    check('compatible = "rocknix,generic-dsi";' in dts and '&internal_display {' in dts,
          'panel-plus.dts is a generic-dsi overlay on the R36S\'s internal_display')
    try:
        out = subprocess.run(['dtc', '-q', '-I', 'dtb', '-O', 'dts',
                              os.path.join(BOARD, 'overlays', 'panel-plus.dtbo')],
                             check=True, capture_output=True, text=True).stdout
        check(described(out) == lines, 'panel-plus.dtbo is dtc\'s build of panel-plus.dts')
        check('target = <&internal_display>;' in out or '__fixups__' in out,
              'panel-plus.dtbo targets internal_display')
    except (OSError, subprocess.CalledProcessError) as e:
        check(False, 'dtc reads panel-plus.dtbo (%s)' % e)

    cfg = read('plastron/buildroot/board/r36s/genimage.cfg')
    check('file overlays/panel-plus.dtbo { image = "panel-plus.dtbo" }' in cfg,
          'genimage.cfg puts overlays/panel-plus.dtbo on the card\'s boot partition')
    post = read('plastron/buildroot/board/r36s/post-image.sh')
    check('"$BOARD_DIR"/overlays/panel-*.dtbo' in post, 'post-image.sh copies the panels\' overlays, panel-plus\'s too')

    try:
        check(handheld_words(['zy_panel=plus']) == ['zyperos.handheld=r36splus'],
              'a card that names no handheld, zy_panel=plus: zyperos.handheld=r36splus on the kernel\'s line')
        for card in (['zy_panel=rgb20s'], ['zy_panel=rgb20s', 'zy_board=rgb20s'],
                     ['zy_board=rgb20s', 'zy_panel=rgb20s']):
            check(handheld_words(card) == ['zyperos.handheld=rgb20s'],
                  'a card that names no handheld, %s: zyperos.handheld=rgb20s, the Powkiddy RGB20S\'s '
                  'panel names it' % ' '.join(card))
        check(handheld_words(['zy_board=rgb20s']) == [],
              'its board\'s line alone, zy_board=rgb20s: no zyperos.handheld (the panel names it)')
        check(handheld_words(['zy_handheld=r36h', 'zy_panel=rgb20s']) == ['zyperos.handheld=r36h'],
              'a card that names a handheld and the RGB20S\'s panel: the card\'s, zyperos.handheld=r36h')
        for card in (['zy_panel=4'], ['zy_panel=4v22'], [], None):
            check(handheld_words(card) == [],
                  'a card that names no handheld, %s: no zyperos.handheld on the kernel\'s line'
                  % (' '.join(card) if card else 'no panel' if card is not None else 'no r36s-boot.txt'))
        for card in (['zy_handheld=r36h', 'zy_panel=4'], ['zy_panel=4v22', 'zy_handheld=r36h'],
                     ['zy_handheld=r36h', 'zy_panel=plus'], ['zy_handheld=r36h']):
            check(handheld_words(card) == ['zyperos.handheld=r36h'],
                  'a card that names a handheld, %s: zyperos.handheld=r36h, the card\'s, whatever the panel'
                  % ' '.join(card))
        check(handheld_words(['zy_handheld=r36splus', 'zy_panel=plus']) == ['zyperos.handheld=r36splus'],
              'a card that names the Plus and its panel: one zyperos.handheld=r36splus')
        for card in (['zy_panel=plus', 'zy_clone=k36'], ['zy_handheld=r36h', 'zy_clone=k36'],
                     ['zy_panel=rgb20s', 'zy_clone=k36']):
            check(handheld_words(card) == [],
                  'a clone board, %s: no zyperos.handheld (its board is no carried handheld\'s)'
                  % ' '.join(card))
        for card in (['zy_clone=ultrax'], ['zy_panel=plus', 'zy_clone=ultrax'],
                     ['zy_clone=ultrax', 'zy_handheld=r36h']):
            check(handheld_words(card) == ['zyperos.handheld=r36ultrax'],
                  'the R36 Ultra X\'s board, %s: zyperos.handheld=r36ultrax, its board names it'
                  % ' '.join(card))
        check(handheld_words(['zy_panel=4'], {'zy_handheld': 'r36splus'}) == [],
              'a zy_handheld left in U-Boot\'s environment is not the card\'s: nothing on the line')
        line = boot_line(['zy_panel=plus'])
        check(line[:1] == ['root=/dev/mmcblk0p'] and 'rootfstype=squashfs' in line,
              'the run makes the whole kernel\'s line (root=, zy_args), not the handheld\'s word alone')
    except ValueError as e:
        check(False, 'the boot scripts run here (%s)' % e)
    pre = read('plastron/buildroot/board/r36s/boot-prelude.cmd')
    check(len(re.findall(r'zyperos\.handheld', ''.join(l for l in pre.split('\n') if not l.lstrip().startswith('#')))) == 0,
          'boot-prelude.cmd sets the id alone; boot-slots.cmd makes the kernel\'s word from it, for any handheld')

    rows = [l.split('#', 1)[0].split() for l in read('config/handhelds').split('\n')]
    check(['r36splus', 'r36s'] in rows, 'config/handhelds: r36splus is a handheld the R36S\'s image carries')
    prof = read('src/device/r36splus_profile.c')
    check('.id = "r36splus",' in prof and '.panel_w = 720, .panel_h = 720' in prof,
          'src/device/r36splus_profile.c is r36splus, its panel 720x720')

    txt = read('plastron/buildroot/board/r36s/r36s-boot.txt').split('\n')
    check('#zy_panel=plus' in txt, 'r36s-boot.txt shows an R36S Plus\'s owner the line, zy_panel=plus')
    # Every handheld the R36S's image carries has a line in r36s-boot.txt,
    # its # taken off, that names it on the kernel's line: the R36S Plus's
    # panel, the R36H's zy_handheld=r36h (its panels are the R36S's)
    examples = [l[1:].strip() for l in txt if re.match(r'#zy_[a-z_]+=\S+$', l.strip())]
    for row in rows:
        if len(row) != 2 or row[1] != 'r36s':
            continue
        try:
            named = any(handheld_words([e]) == ['zyperos.handheld=%s' % row[0]] for e in examples)
        except ValueError as e:
            named = False
            print('  (%s)' % e)
        check(named, 'r36s-boot.txt has a line that names %s, a handheld the R36S\'s image carries, '
              'once its # is off' % row[0])

    if fails:
        print('r36s-plus-check: %d failed' % fails)
        return 1
    print('r36s-plus-check: all held')
    return 0


if __name__ == '__main__':
    sys.exit(main())
