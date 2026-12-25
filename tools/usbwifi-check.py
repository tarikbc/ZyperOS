#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-usbwifi: SSH over USB in a Wi-Fi adapter's way is said where Wi-Fi
is looked for (DESIGN.md 11.36). On a handheld whose USB port is a host by
default (the R36S's), Developer Mode's SSH over USB keeps the port for a
computer, so an adapter in it has no 5 V and is never seen. MENU >
Connections had no Wi-Fi row then, and nothing said why.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, with desk mode's stand-in cable, a stand-in usbrole
beside it (both tools/usbmode-check.py's) and a stand-in for the adapter (the
cable's `radio` file):

  - SSH over USB on, no adapter seen: Connections' first row is Wi-Fi, "Turn
    off SSH over USB first"; A opens the Developer page with the cursor on
    SSH over USB; B comes back to the row, which still says it;
  - A there turns it off, the port a host again and the adapter in it up, as
    the kernel brings it once the port has its 5 V; B: the row is Wi-Fi's own
    again, and A on it opens Wi-Fi;
  - turned off with no adapter in: B comes back to Connections with no Wi-Fi
    row, as on any R36S without one; the adapter plugged in then brings the
    row with the menu still open, the cursor staying on the row it was on;
  - SSH over USB off from the start, no adapter: no Wi-Fi row;
  - an adapter seen, or a radio of the board's own, with the switch on: Wi-Fi's
    own row, whose A opens Wi-Fi.

Every wait is for an event (tools/deskwalk.py).

    python3 tools/usbwifi-check.py          (make check-usbwifi, after make native)
    python3 tools/usbwifi-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import shutil
import sqlite3
import sys
import tempfile
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WHY = 'Turn off SSH over USB first'


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


um = module('usbmode_check', ROOT / 'tools/usbmode-check.py')
dw, check = um.dw, um.check


def card(tmp, name, usb):
    """The sample card with Developer Mode on and SSH over USB as `usb`"""
    base = tmp / f'base-{name}'
    um.desk.make_card(base, 'r36s', False)
    with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as db, db:
        db.executemany('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)',
                       [('devmode', '1'), ('devmode.usb', str(usb))])
    return base


class R36S:
    """One launcher as the R36S, `adapter` seen or not as it starts"""

    def __init__(self, binary, tmp, name, usb, adapter):
        def prep(root):
            um.r36s_cable(root)
            self.radio(root, adapter)

        self.s = um.Start(binary, tmp, card(tmp, name, usb), name, 'none', 'usbdrive usbdrive-hold',
                          device='r36s', prep=prep)
        self.by = um.Beside(self.s.root)
        self.by.start()
        self.w = self.s.walk

    @staticmethod
    def radio(root, seen):
        um.put(root / 'radio', 'here\n' if seen else 'none\n')

    def adapter(self, seen):
        self.radio(self.s.root, seen)

    def kept(self):
        return (self.s.root / 'usbrole/device').exists()

    def host(self):
        return (self.s.root / 'usb_role/sw/role').read_text().strip() == 'host'

    def connections(self):
        """MENU from the shelf, R1 to Connections"""
        w = self.w
        if not (w.up() and dw.until(lambda: um.shelf(w))):
            return False
        if not w.step('menu', None, then=lambda: not um.shelf(w) and bool(w.state().get('screen'))):
            return False
        for _ in range(8):
            if w.at('Connections'):
                return True
            was = w.state().get('screen')
            w.step('r1', None, then=lambda: w.state().get('screen') != was)
        return w.at('Connections')

    def stop(self):
        self.by.done = True
        self.by.join()
        self.s.stop()


def said_and_off(binary, tmp, adapter):
    """The row, the jump and the way back; turned off with an adapter in the
    port (`adapter`) or none"""
    name = 'on, an adapter in the port' if adapter else 'on, no adapter'
    print(f'{name}:')
    h = R36S(binary, tmp, 'in' if adapter else 'out', 1, False)
    w = h.w
    try:
        check(h.connections() and h.kept(), f'{name}: MENU > Connections, the port kept for a computer')
        check(w.at('Connections', 'Wi-Fi') and dw.until(lambda: WHY in w.drawn()),
              f'{name}: the first row is Wi-Fi, "{WHY}" ({w.state().get("focus")!r})')
        check(w.step('a', 'Developer (SSH)', 'SSH over USB'),
              f'{name}: A: the Developer page, the cursor on SSH over USB '
              f'({w.state().get("screen")!r}, {w.state().get("focus")!r})')
        check(w.step('b', 'Connections', 'Wi-Fi'), f'{name}: B: back on the row')
        check(w.step('a', 'Developer (SSH)', 'SSH over USB') and h.kept(), f'{name}: A again, the switch still on')
        w.press('a')
        check(dw.until(lambda: not h.kept() and h.host()), f'{name}: A turns it off: the port a host again')
        if adapter:
            h.adapter(True)
            check(w.step('b', 'Connections', 'Wi-Fi'), f'{name}: B: the Wi-Fi row, the adapter up')
        else:
            check(w.step('b', 'Connections') and w.state().get('focus') != 'Wi-Fi' and 'Wi-Fi' not in w.rows(),
                  f'{name}: B: no Wi-Fi row, as with no adapter on any R36S')
            here = w.state()
            h.adapter(True)
            # The row in on top: every row one place down, the cursor with its own
            check(dw.until(lambda: w.state().get('cursor') == here.get('cursor', 0) + 1) and
                  w.state().get('focus') == here.get('focus'),
                  f'{name}: the adapter plugged in: the cursor stays on {here.get("focus")!r} '
                  f'({w.state().get("focus")!r})')
            check(w.to('up', 'Wi-Fi', 'Connections') or w.to('up', 'Wi-Fi', 'Connections'),
                  f'{name}: the adapter plugged in: the row comes with the menu open')
        check(w.step('a', 'Wi-Fi'), f'{name}: A on it opens Wi-Fi ({w.state().get("screen")!r})')
    finally:
        h.stop()


def as_before(binary, tmp, name, key, usb, adapter):
    """The switch off with no adapter: no row. A radio seen: Wi-Fi's own"""
    print(f'{name}:')
    h = R36S(binary, tmp, key, usb, adapter)
    w = h.w
    try:
        check(h.connections(), f'{name}: MENU > Connections')
        if adapter:
            check(w.at('Connections', 'Wi-Fi') and w.step('a', 'Wi-Fi'), f'{name}: Wi-Fi\'s own row, A opens Wi-Fi')
        else:
            check('Wi-Fi' not in w.rows(), f'{name}: no Wi-Fi row')
        check(WHY not in w.drawn(), f'{name}: and nothing of SSH over USB')
    finally:
        h.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    binary = Path(ap.parse_args().binary)
    if not binary.is_file():
        print('check-usbwifi: no build-native/zyperos (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-usbwifi-'))
    try:
        said_and_off(binary, tmp, True)
        said_and_off(binary, tmp, False)
        as_before(binary, tmp, 'SSH over USB off, no adapter', 'off', 0, False)
        as_before(binary, tmp, 'SSH over USB on, a radio seen', 'radio', 1, True)
    finally:
        if not um.fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if um.fails:
        print(f'check-usbwifi: {len(um.fails)} FAILED (the cards and logs kept in {tmp})')
        return 1
    print('check-usbwifi: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
