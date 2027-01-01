#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-ssh-game: SSH over USB on a start that goes straight into a game
(src/usblink.h's usblink_first_look).

The R36S's port is a USB host until SSH over USB keeps it for a computer
(src/usbport.h), and only the gadget's link, once bound, can tell a computer
is there. The home's loop bound it, so a handheld that came back into the
game its power-off left had no link and no SSH until that game ended.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window, with tools/usbmode-check.py's stand-in cable, usbrole and computer,
and tools/mp4resume-start.py's stand-in Diatom for the game:

  - as the R36S, Developer Mode and SSH over USB on, back into a game: the
    link is bound with the game up, a computer takes it, SSH waits until
    usb0 has the handheld's own address and is started then, and nothing is
    said over the game; the game left, the home tells of the computer
    once;
  - the same with the start on the home, as it always was;
  - SSH over USB off, or Developer Mode off: the port is a host all along
    and nothing is bound;
  - as the Pixel 2, whose link the start itself asks for: bound in the game;
  - as both, the unified USB sheet leaves the two SSH switches in Developer
    Mode. An R36S adapter keeps its port, even after unplugging it, until
    the player asks for SSH over USB;
  - as the Brick, the SSH tile switches both ways together.

Every wait is for an event (tools/deskwalk.py), but the second in which
nothing may be bound, and the one in which SSH may not start.

    python3 tools/ssh-game-check.py          (make check-ssh-game, after make native)
    python3 tools/ssh-game-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# SSH cannot start on this computer, so the toast's line is Charge Only's
TOLD = r'usb: told of a computer: '
DEV = 'Developer (SSH)'
WIFI = 'SSH over Wi-Fi'
USB = 'SSH over USB'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


um = module('usbmode', ROOT / 'tools/usbmode-check.py')
mr = module('mp4resume', ROOT / 'tools/mp4resume-start.py')
dw, desk = um.dw, um.desk


class Game(mr.Diatom):
    """The stand-in Diatom, whose game can end by itself"""

    def talk(self, c):
        self.conn = c
        super().talk(c)

    def end(self):
        self.conn.sendall(b'EXIT\treason=user\n')


class Run:
    """One start: `keys` the device database's settings, `game` back into the
    game a power-off left"""

    def __init__(self, binary, tmp, base, name, device, keys, game):
        self.dsock = Path(tempfile.gettempdir()) / f'zyperos-sshgame-{os.getpid()}.sock'
        if self.dsock.exists():
            self.dsock.unlink()
        card = tmp / f'base-{name}'
        shutil.copytree(base, card, symlinks=True)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            db.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)')
            for k in keys:
                db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)', (k, '1'))
        if game:
            mr.game_left_running(card)
        os.environ.update(ZYPEROS_DIATOM_SOCKET=str(self.dsock),
                          ZYPEROS_DIATOM_PIDFILE=str(tmp / f'{name}-diatom.pid'))
        self.diatom = Game(self.dsock) if game else None
        r36s = device == 'r36s'
        self.beside = None
        root = tmp / f'cable-{name}'
        if r36s:
            um.r36s_cable(root)
            um.put(root / 'own', '0\n')
            self.beside = um.Beside(root)
            self.beside.start()
        self.s = um.Start(binary, tmp, card, name, 'none', 'usbdrive usbdrive-hold', device=device,
                          prep=(lambda _root: None) if r36s else um.cable)
        self.w = self.s.walk
        self.root = root
        self.card = tmp / f'card-{name}'      # the copy it runs on

    def bound(self):
        return (self.root / 'gadget/UDC').read_text().strip() == 'fake.udc'

    def role(self):
        return (self.root / 'usb_role/sw/role').read_text().strip()

    def in_game(self):
        """The game's menu, which it comes back with, up"""
        return dw.until(lambda: self.w.at('Continue') or self.w.state().get('focus') == 'Continue')

    def stop(self):
        self.s.stop()
        if self.beside:
            self.beside.done = True
            self.beside.join()
        if self.diatom:
            self.diatom.close()
        if self.dsock.exists():
            self.dsock.unlink()


def walk(binary, tmp, base, name, label, device, keys, game, linked):
    print(f'{label}:')
    r = Run(binary, tmp, base, name, device, keys, game)
    try:
        up = r.in_game() if game else dw.until(lambda: um.shelf(r.w))
        check(up, f'the {"game" if game else "home"} is up ({r.w.state().get("screen")!r}, '
                  f'{r.w.state().get("focus")!r})')
        if not linked:
            # The launcher's looks are five a second: a second is five of them
            time.sleep(1)
            check(not r.bound() and r.role() == 'host', 'the port a host still, nothing bound')
            return
        check(dw.until(r.bound, 5), 'the link is bound')
        if device != 'r36s':
            return
        check(r.role() == 'device', 'the port kept for a computer')
        r.beside.computer = r.beside.network = True
        check(dw.until(lambda: (r.root / 'udc/fake.udc/state').read_text().strip() == 'configured', 5),
              'a computer takes the link')
        # Five looks, as above: a dropbear on an address that is not there
        # ends at once, and the plug would be spent
        time.sleep(1)
        check(not r.s.said(r'devmode: SSH (on|did not start)'), "no address on usb0 yet: SSH waits for it")
        um.put(r.root / 'own', '1\n')
        check(dw.until(lambda: r.s.said(r'devmode: SSH (on|did not start)'), 5),
              'usb0 has its address: SSH is started for it')
        if not game:
            check(dw.until(lambda: r.s.said(TOLD), 8), "told of on a toast, as at every plug")
            return
        check(not r.s.said('usb: told of') and r.w.state().get('focus') == 'Continue', 'nothing said over the game')
        r.w.press('a')
        check(dw.until(lambda: any(l.startswith('RESUME') for l in r.diatom.lines), 5), 'Continue: the game goes on')
        r.diatom.end()
        check(dw.until(lambda: r.s.said(TOLD), 10), "the game left: told of on a toast")
        check(r.bound(), 'and the link is bound still')
    finally:
        r.stop()


def setting(r, key):
    with closing(sqlite3.connect(r.card / 'userdata/zyperos.db')) as db:
        row = db.execute('SELECT value FROM settings WHERE key=?', (key,)).fetchone()
    return row[0] if row else None


def ways(r):
    """The two saved switches. A default host opts into USB, the others opt out."""
    return (setting(r, 'devmode.wifi') == '1',
            setting(r, 'devmode.usb') == '1' if r.beside else setting(r, 'devmode.nocable') != '1')


def tile(binary, tmp, base):
    """The Brick keeps Quick Settings' SSH switch for both ways."""
    print("Quick Settings' SSH, the Brick:")
    r = Run(binary, tmp, base, 'tile-brick', 'brick', ('devmode', 'devmode.wifi'), False)
    try:
        check(dw.until(lambda: um.shelf(r.w)), 'the home is up')
        check(dw.until(r.bound, 5), 'the link is bound')
        check(r.w.step('select', dw.SHEET), 'Quick Settings')
        seen = dw.sheet_tiles(r.w, 'SSH')
        ok = r.w.at(dw.SHEET, 'SSH')
        check(ok, f"SSH's tile ({seen})")
        if not ok:
            return
        r.w.press('a')
        check(dw.until(lambda: ways(r) == (False, False), 5), f'A: off, over Wi-Fi and over USB ({ways(r)})')
        check(dw.until(lambda: not r.bound(), 5), 'the link is let go')
        time.sleep(1)                   # five looks: nothing brings it back
        check(not r.bound(), 'and it stays so')
        r.w.press('a')
        check(dw.until(lambda: ways(r) == (True, True), 5), 'A again: on, both ways')
        check(dw.until(r.bound, 5), 'the link is bound again')
    finally:
        r.stop()


def developer(binary, tmp, base, name, label, device, adapter=False):
    """The unified USB sheet has no SSH tile, even with Developer Mode unlocked."""
    print(f'{label}:')
    keys = ('devmode', 'devmode.wifi') + (() if adapter else ('devmode.usb',))
    r = Run(binary, tmp, base, name, device, keys, False)
    w = r.w

    def host():
        return not (r.root / 'usbrole/device').exists() and r.role() == 'host' and not r.bound()

    try:
        check(dw.until(lambda: um.shelf(w)), 'the home is up')
        if adapter:
            (r.root / 'bus/1-1').mkdir()
            um.put(r.root / 'radio', 'here\n')
            check(host() and ways(r) == (True, False), 'the adapter has the port, Wi-Fi SSH on')
        else:
            check(dw.until(r.bound, 5), 'the link is bound')
        # A radio or sharing helper can change the page count. Follow
        # the packed pages until the cursor returns to Music.
        w.afresh()
        check(w.step('select', dw.SHEET, 'Music'), 'Quick Settings opens on Music')
        first = [0]
        for _ in range(4):
            was = first[-1]
            if not w.step('r1', dw.SHEET, then=lambda: w.state().get('cursor') != was):
                break
            at = w.state()['cursor']
            if at == 0:
                break
            first.append(at)
        check(first in ([0, 6], [0, 6, 12]) and w.at(dw.SHEET, 'Music') and
              w.step('l1', dw.SHEET, then=lambda: w.state().get('cursor') == first[-1]),
              'R1 visits every page and wraps to Music, L1 wraps to the last page')
        seen = set(w.drawn_afresh())
        check({dw.USB, 'Lock Screen', 'Auto Off'} <= seen and not {'SSH', USB, WIFI} & seen,
              f'no SSH tile on any page ({sorted(seen)})')
        if adapter:
            check(host() and ways(r) == (True, False) and not (r.root / 'usbrole/host').exists(),
                  'opening the sheet leaves the adapter powered and SSH off over USB')
            (r.root / 'bus/1-1').rmdir()
            um.put(r.root / 'radio', 'none\n')
            time.sleep(1)               # five looks: it is the player's to turn on
            check(host() and ways(r) == (True, False), 'unplugging the adapter does not bind the link')
        else:
            check(r.bound() and ways(r) == (True, True), 'the sheet leaves both switches on')
        opened = (w.step('b', None, then=lambda: um.shelf(w)) and w.leaves('menu') and w.tab('System') and
                  w.to('up', 'Developer Mode', 'System') and w.step('a', DEV, WIFI))
        check(opened, 'MENU > System > Developer Mode opens on SSH over Wi-Fi')
        if not opened:
            return
        w.press('a')
        check(dw.until(lambda: ways(r) == (False, not adapter)), 'Wi-Fi off leaves USB unchanged')
        if not adapter:
            check(w.step('down', DEV, USB), 'SSH over USB')
            w.press('a')
            check(dw.until(lambda: ways(r) == (False, False) and not r.bound()), 'USB off releases the link')
            check(w.step('up', DEV, WIFI), 'back to SSH over Wi-Fi')
        if r.beside:
            check(dw.until(host), 'the port is a host')
        w.press('a')
        check(dw.until(lambda: ways(r) == (True, False) and
                       any(line.startswith('Over Wi-Fi only a key') for line in w.drawn())),
              'Wi-Fi on alone, with the message about keys')
        check(w.step('b', DEV, WIFI) and w.step('down', DEV, USB), 'close the message and select SSH over USB')
        w.press('a')
        check(dw.until(lambda: ways(r) == (True, True) and r.bound(), 5), 'USB on binds the link')
        if r.beside:
            check(r.role() == 'device', 'the port is kept for a computer again')
    finally:
        r.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', type=Path, default=ROOT / 'build-native/zyperos')
    binary = ap.parse_args().binary.resolve()
    if not binary.is_file():
        print('check-ssh-game: build-native/zyperos missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-sshgame-'))
    on = ('devmode', 'devmode.usb')
    try:
        cards = {}
        for device in ('r36s', 'pixel2', 'brick'):
            cards[device] = tmp / f'card-of-{device}'
            desk.make_card(cards[device], device, False)
            mr.game_on(cards[device])
        for a in (('game', 'the R36S, SSH over USB on, back into a game', 'r36s', on, True, True),
                  ('home', 'the R36S, SSH over USB on, on the home', 'r36s', on, False, True),
                  ('usb-off', 'the R36S, Developer Mode on, SSH over USB off, back into a game', 'r36s',
                   ('devmode',), True, False),
                  ('dev-off', 'the R36S, Developer Mode off, back into a game', 'r36s', (), True, False),
                  ('pixel2', 'the Pixel 2, Developer Mode on, back into a game', 'pixel2', on, True, True)):
            walk(binary, tmp, cards[a[2]], *a)
        tile(binary, tmp, cards['brick'])
        for a in (('dev-r36s', 'Developer Mode, the R36S', 'r36s'),
                  ('dev-pixel2', 'Developer Mode, the Pixel 2', 'pixel2'),
                  ('dev-adapter', 'Developer Mode, the R36S with a Wi-Fi adapter in', 'r36s', True)):
            developer(binary, tmp, cards[a[2]], *a)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-ssh-game: {len(fails)} FAILED (the cards and logs kept in {tmp})')
        return 1
    print('check-ssh-game: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
