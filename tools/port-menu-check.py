#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-port-menu: the in-game menu over a program of its own, OpenBOR, a
PortMaster port, PortMaster itself and an app from the Apps shelf, whose
pages are its manifest's control lines (src/portmenu.h), is a game's in-game
menu, its tabs and places, with the rows the stopped program answers to
(1.1.0-rc.8: OpenBOR's lacked the menu other systems have, and the
ports get the same menu too; your PICO-8's own
rows are check-pico8-display's, check-pico8-keys' and check-p8fx's).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as portkeys starts it (--port-menu TAG GAME), on a card with the
made-up ports of tools/fixtures/ports and an OpenBOR module, wearing the
host's own profile and the Pixel 2's (--device after the game):
  - it opens on the Game tab, on Continue: Continue and Quit;
  - R1, the Display tab: Screen Colors alone where the display has a table
    (the Pixel 2), nothing of the program's picture, which is its own;
    nothing as the host's own profile;
  - R1, the Controls tab: All Controls alone; A opens the program's
    read-only pages (its README's and keymap's for a port, PortMaster's own
    buttons, OpenBOR's), B is back on the row;
  - X from the Controls tab is Quit (11);
  - the next menu over it opens where the last was left (the Controls tab,
    All Controls; /tmp/zyperos-port-menu-mem), and B is Continue (10);
  - over a program still starting (--waiting), Keep Waiting and Quit;
  - MENU's lock over it (--lock, src/portmenu.h's PORT_MENU_LOCK_ARG), the
    launcher's own lock as on every screen (on my R36S, 2026-12-03: it
    behaves like the other locks, the screen dark and the pop-up for
    holding START+SELECT), in its order:
    locked, the unlock keys with the screen lit, the screen dark by
    itself, a press lighting the pop-up again at the lowest rung, dark again,
    SELECT+START held for Hold to Unlock opening it, Continue (10), on which
    portkeys lets the program go on (check-portkeys-flow); and Auto Off while
    it is locked, POWER (12), on which portkeys ends the program and turns
    the handheld off. The clock landscape covers the port's green frame
    when the lock opens and when it wakes. It also works without a frame.
  - MENU again while the menu is still on its way: Quick Settings;
  - over a port with save states (the hand-over src/portstates.h describes, a
    stand-in for the helper on the socket): Save, Load and, with one there,
    Undo Load; each reason the helper gives said once and the menu kept; a
    save writes the slot and its picture; a load saves the game as it is first
    and is not asked for when that fails, and moves no state itself
    (portkeys does, once the port goes on); Quit saves Auto and makes it the
    next start's, and one that cannot be saved is asked about first, as is
    POWER (--ends).
Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the panel a key lands on, as desk's `state` says it,
the backlight as `state` says it (lit, dim), or the launcher's end.
"""
import importlib.machinery
import importlib.util
import os
import shutil
import socket
import sqlite3
from contextlib import closing
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import scratch

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
QUIT, CONTINUE, POWER, RECORD = 11, 10, 12, 15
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


def settings(card, put):
    """Settings into the handheld's database, as the launcher keeps them"""
    with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        for k, v in put.items():
            db.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', (k, v))


def png_pixels(path):
    """A shot's size and rows of (r, g, b), no Pillow: check-loadstate's reader"""
    return module('loadstate_check', ROOT / 'tools/loadstate-check.py').png_pixels(path)


def still(path, w, h):
    """A frame as portkeys keeps it (src/portmenu.h's PORT_MENU_STILL): "ZPST",
    the width and the height, then XRGB8888 rows; all green"""
    Path(path).write_bytes(b'ZPST' + struct.pack('<HH', w, h) + struct.pack('<I', 0x0000FF00) * (w * h))


def green(png, top, bottom, left=0.0, right=1.0):
    """The share of the shot's pixels in a band (fractions of its height and
    width) that are the green frame, scrim.game over it or not"""
    w, h, px = png_pixels(png)
    seen = [p for row in px[int(top * h):int(bottom * h):4] for p in row[int(left * w):int(right * w):4]]
    return sum(1 for r, g, b in seen if g > 25 and g > 2 * r + 8 and g > 2 * b + 8) / max(len(seen), 1)


def lock_landscape(dw, w, tmp, name):
    """The clock replaces the port's solid green frame, also on wake."""
    f = tmp / f'{name}.png'
    # The text log precedes presentation. Read the completed frame.
    dw.ask(w.sock, 'wait-frames 1')
    dw.ask(w.sock, f'shot {f}')
    width, height, px = png_pixels(f)
    return (green(f, 0.80, 0.96) == 0 and
            px[height // 3][width // 2] != px[height - 5][width // 2] and
            len({p for row in px[:height // 2:4] for p in row[::4]}) > 12)


def lock_walk(dw, start, card, tmp, flags):
    """MENU's lock over a port, the launcher's half: its order, with a
    paused frame, then Auto Off while it is locked with no frame. Hold to Unlock at 0.5 s, so the hold is short"""
    port = ['PRT', f'{card}/Roms/Ports/Star Farm.sh', '--lock', '--device', 'pixel2']
    settings(card, {'menukeys': '1;shot:l1,lock:l2,hold:500', 'autooff': '120'})
    # the Pixel 2's panel as it is seen, as portkeys keeps it
    still(flags / 'zyperos-port-still.raw', 640, 480)
    print('MENU\'s lock over a port, as the pixel2:')
    w = start('lock', port)
    gone = lambda: w.proc.poll() is not None
    lit = lambda v: (lambda: gone() or w.state().get('lit') is v)
    ok = dw.until(lambda: gone() or (w.sock.exists() and "lock: locked (MENU's chord, over a port)" in w.text()))
    check(ok and not gone(), 'locked over the port, the launcher\'s own lock (lock: locked, over a port)')
    if gone():
        return
    ok = dw.until(lambda: gone() or '0.5 s to unlock' in w.drawn())
    check(ok and not gone() and w.state().get('lit') is True,
          'the clock and unlock instruction, the screen lit')
    check(lock_landscape(dw, w, tmp, 'lock-lit'),
          'the landscape hides the green frame the port stopped on')
    check(dw.until(lit(False)) and not gone(), 'then the screen dark, by itself (hold-lock-lit)')
    w.press('a')
    check(dw.until(lit(True)) and not gone() and w.state().get('dim') is True,
          'a press while dark: the pop-up again, the screen lit at its lowest rung')
    check(lock_landscape(dw, w, tmp, 'lock-again'), 'and the landscape returns')
    check(dw.until(lit(False)) and not gone(), 'and dark again after it, still locked')
    # SELECT+START held, never let go before the end: Hold to Unlock opens it
    try:
        dw.ask(w.sock, 'press select+start')
    except (OSError, ValueError):
        pass
    rc = w.ends()
    check(rc == CONTINUE and 'lock: unlocked' in w.text(),
          f'SELECT+START held for Hold to Unlock: open, Continue, and the program goes on ({rc})')
    print('Auto Off while locked over a port, no frame kept:')
    settings(card, {'autooff': '1'})
    (flags / 'zyperos-port-still.raw').unlink()
    w = start('lock-off', port)
    rc = w.ends()
    text = w.text()
    check(rc == POWER and "lock: locked (MENU's chord, over a port)" in text,
          f'Auto Off\'s time with nothing pressed: POWER, the program ended and the handheld off ({rc})')
    check('0.5 s to unlock' in dw.drawn_lines(text), 'with no frame kept, the lock still draws')
    settings(card, {'autooff': '120'})


def power_tile(dw, w):
    """Power Off on Quick Settings, which is up: asked, and answered yes"""
    dw.sheet_tiles(w, 'Power Off')
    if w.state().get('focus') != 'Power Off':
        return None
    w.press('a')
    if not dw.until(lambda: w.state().get('focus') == 'Cancel'):
        return None
    w.press('right')
    dw.until(lambda: w.state().get('focus') != 'Cancel', 2)
    if w.state().get('focus') == 'Cancel':
        w.press('left')
    return w.ends('a')


def sheet_walk(dw, start, card, flags):
    """Quick Settings over a port (src/sheetdoor.h): SELECT in the menu opens
    it, SELECT closes it; no Auto Off and no song there; Lock Screen is the
    port's lock, and opened the menu is back; Power Off ends the port as
    POWER in the menu does"""
    port = ['PRT', f'{card}/Roms/Ports/Star Farm.sh', '--device', 'pixel2']
    settings(card, {'menukeys': '1;shot:l1,lock:l2,hold:500', 'autooff': '120'})
    still(flags / 'zyperos-port-still.raw', 640, 480)
    print('Quick Settings over a port, as the pixel2:')
    w = start('sheet', port)
    ok = w.up('Game', 'Continue')
    check(ok, 'the menu')
    if not ok:
        return

    def tile(name):
        dw.sheet_tiles(w, name)
        return w.state().get('focus') == name

    check(w.step('menu', dw.SHEET) and w.step('b', 'Game', 'Continue'), 'MENU again then B: port still paused')
    check(w.step('select', dw.SHEET), 'SELECT: Quick Settings')
    seen = dw.sheet_tiles(w)
    check({'Brightness', 'Volume', 'Lock Screen', 'Power Off'} <= set(seen) and
          not {'MP4', 'Auto Off', 'Wi-Fi', 'SSH'} & set(seen), f'its tiles, what works there ({seen})')
    check(w.step('select', 'Game', 'Continue'), 'SELECT again: the menu')
    check(w.step('menu', dw.SHEET) and w.ends('menu') == CONTINUE, 'MENU on the sheet returns to the port')
    w = start('sheet', port)
    check(w.up('Game', 'Continue'), 'open the menu again')
    check(w.step('select', dw.SHEET) and tile('Lock Screen'), 'Lock Screen')
    w.press('a')
    check(dw.until(lambda: 'lock: locked (Quick Settings, over a port)' in w.text()), 'A: the lock, over the port')
    try:
        dw.ask(w.sock, 'press select+start')
        ok = dw.until(lambda: 'lock: unlocked' in w.text())
        dw.ask(w.sock, 'release select+start')
    except (OSError, ValueError):
        ok = False
    check(ok and w.up('Game', 'Continue'), 'opened: the menu again, and the port stopped still')
    check('Record Screen' not in seen, 'no Record Screen on a card with no recorder')
    check(w.step('select', dw.SHEET) and tile('Power Off'), 'Power Off')
    rc = power_tile(dw, w)
    check(rc == POWER, f'A asks first, on Cancel; yes: the program ended and the handheld off ({rc})')
    # The recorder on the card, for its tile; portkeys starts it, not this menu
    programs = [card / 'ZyperOS' / name for name in ('zycap', 'zyrec')]
    for p in programs:
        p.write_text('#!/bin/sh\nexit 1\n')
        p.chmod(0o755)
    w = start('sheet', port)
    check(w.up('Game', 'Continue') and w.step('select', dw.SHEET) and tile('Record Screen'), 'Record Screen')
    rc = w.ends('a')
    check(rc == RECORD, f'A: the sheet and the menu close, the program goes on and portkeys records it ({rc})')
    for p in programs:
        p.unlink()
    (flags / 'zyperos-port-still.raw').unlink()


def words_walk(dw, start, card, flags):
    """How to stop a recording, over a port (src/record.h, record_words_port):
    the menu makes the pill's words again as it closes, and they name the
    buttons that stop it there, which portkeys reads from the same settings:
    the Screenshot's as it is in Hotkeys, and the MENU Button as this handheld
    prints it. Each is told from the others by its picture"""
    port = lambda device: ['PRT', f'{card}/Roms/Ports/Star Farm.sh', '--device', device]
    file = flags / 'zyperos-port-rec-words.dtov'
    programs = [card / 'ZyperOS' / name for name in ('zycap', 'zyrec')]
    for p in programs:
        p.write_text('#!/bin/sh\nexit 1\n')
        p.chmod(0o755)
    print('How to stop a recording, over a port:')

    def words(device, shot, button='', nokey=0):
        file.unlink(missing_ok=True)
        settings(card, {'menukeys': f'1;shot:{shot},lock:l2,hold:500', 'menubutton': button, 'menubutton.nokey': str(nokey)})
        w = start('words', port(device))
        if not w.up('Game', 'Continue') or w.ends('b') != CONTINUE or not file.is_file():
            return None
        said[:] = dw.drawn_lines(w.text())
        return file.read_bytes()

    said = []
    try:
        l1, a = words('pixel2', 'l1'), words('pixel2', 'a')
        check(l1 and a and l1 != a, 'MENU+L1 and, moved in Hotkeys, MENU+A are not the same words')
        settings(card, {'menukeys': ''})
        fn, r3 = words('r36s', 'l1'), words('r36s', 'l1', 'r3')
        check(fn and l1 and fn != l1, "the R36S's MENU key is its FN, not the Pixel 2's three dots")
        check(r3 and fn and r3 != fn, 'and R3 where that is the MENU Button')
        sel = words('r36s', 'l1', 'select', 1)
        check(sel and sel not in (fn, r3), 'and SELECT on a unit with no MENU key, where SELECT is held to be MENU')
        # SELECT and L1 pressed together are Quick Load, and in a game L1
        # before MENU is the game's: the words have the held one first
        check('Hold' in said and ', then press' in said, 'they say to hold the one and then press the other')
    finally:
        for p in programs:
            p.unlink()
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            db.execute("DELETE FROM settings WHERE key IN ('menukeys', 'menubutton', 'menubutton.nokey')")


def twice_walk(dw, start, env, card, sock):
    """MENU again while the menu over a port is still on its way: portkeys read
    the first one's let-go and says when it was (src/portpad.h), and what came
    after it is the menu's. The second is a key of the computer's own, in the
    queue as soon as there is one, and gone with a flush (tools/desk's `key`)"""
    print('MENU twice over a port, the second while the menu starts:')
    lost, early = [], 0
    for n in range(6):
        env['ZYPEROS_MENU_PADS'] = f'up={int(time.clock_gettime(time.CLOCK_MONOTONIC) * 1e6)} motor=-1'
        try:
            w = start(f'twice{n}', ['PRT', f'{card}/Roms/Ports/Star Farm.sh', '--device', 'pixel2'])
        finally:
            del env['ZYPEROS_MENU_PADS']
        end = time.monotonic() + 30
        while not sock.exists() and w.proc.poll() is None and time.monotonic() < end:
            time.sleep(0.001)
        try:
            dw.ask(sock, 'key down menu')
            dw.ask(sock, 'key up menu')
        except (OSError, ValueError):
            pass
        early += 'ready in' not in w.text()
        if not dw.until(lambda: w.at(dw.SHEET)):
            lost.append(f'{n + 1}: "{w.state().get("screen")}"')
        elif n == 0:
            check(w.ends('menu') == CONTINUE, 'once more: the port goes on')
        if w.proc.poll() is None:
            w.proc.kill()
            w.proc.wait()
    check(early > 0, f'{early} of 6 came before the menu was there')
    check(not lost, 'each is Quick Settings' + (f' (not {"; ".join(lost)})' if lost else ''))


def net_walk(dw, start, env, card, device):
    """An app that wants the network (--net-wanted, portkeys's word for the
    file the SDK's zy_net_wanted makes). A computer has no radio to ask:
    ZYPEROS_DESK_NET says what is missing"""
    app = card / 'Apps/block-drop'
    app.mkdir(parents=True, exist_ok=True)
    args = ['APPS', str(app), '--net-wanted', '--device', device]
    print(f'an app that wants the network, as the {device}:')
    try:
        for net, allowed, want in (('off', 'rumble\ninternet\n', ['Continue', 'Turn On Wi-Fi', 'Quit']),
                                   ('off', 'rumble\n', ['Continue', 'Quit']),
                                   ('up', 'internet\n', ['Continue', 'Quit'])):
            env['ZYPEROS_DESK_NET'] = net
            (app / 'allowed').write_text(allowed)
            w = start('net', args)
            rows = w.rows() if w.up('Game', 'Continue') else []
            check(rows == want, f'Wi-Fi {net}, the player allowed it {allowed.split()}: {rows}')
            if len(want) == 3:
                # No network is saved here, so A opens Wi-Fi's own list, over
                # the app's frame; B is back on the row, the app still stopped
                check(w.step('down', 'Game', 'Turn On Wi-Fi') and w.step('a', 'Wi-Fi'),
                      'A with no network saved: the list of Wi-Fi\'s own screen')
                # The computer's Wi-Fi does not come on. Both words are the
                # toast's, over the list, which stays (DESIGN.md 11.8)
                w.press('a')
                dw.until(lambda: 'toast stands: Wi-Fi did not come' in w.text() or w.proc.poll() is not None)
                said = [l.split('stands: ', 1)[1] for l in w.text().splitlines() if 'toast stands: ' in l]
                check(said == ['Turning Wi-Fi on...', 'Wi-Fi did not come up'] and w.at('Wi-Fi'),
                      f'A on the switch: the toast says it is coming on, then that it did not ({said})')
                check(w.step('b', 'Game', 'Turn On Wi-Fi'), 'B, no network joined: back on the row')
            rc = w.ends('b')
            check(rc == CONTINUE, f'B is Continue ({rc})')
        # Off from Quick Settings over Wi-Fi's list: the menu's way out, as
        # POWER on that list is, so that the program is ended and can save
        env['ZYPEROS_DESK_NET'] = 'off'
        (app / 'allowed').write_text('internet\n')
        for how in ('Power Off', 'POWER'):
            w = start('net', args)
            there = w.up('Game', 'Continue') and w.step('down', 'Game', 'Turn On Wi-Fi') and w.step('a', 'Wi-Fi') and \
                w.step('select', dw.SHEET)
            check(there, 'SELECT over Wi-Fi\'s list: Quick Settings')
            rc = (power_tile(dw, w) if how == 'Power Off' else w.ends('power')) if there else None
            check(rc == POWER, f'{how} there: the menu\'s way off (12), the program ended by launch.sh ({rc})')
    finally:
        del env['ZYPEROS_DESK_NET']
        (app / 'allowed').unlink(missing_ok=True)


class Helper(threading.Thread):
    """The helper's stand-in (tools/portstate.c): answers by `says`, the first
    word asked to its answer, and writes the state a "saved" is about. A save
    can have the play so far and its place after a tab (keep_ask): `play` keeps
    those of the last one, `asked` the ask without them"""

    def __init__(self, path):
        super().__init__(daemon=True)
        self.asked, self.says, self.play = [], {}, None
        self.at = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.at.bind(str(path))
        self.at.listen(4)

    def run(self):
        while True:
            try:
                c, _ = self.at.accept()
            except OSError:
                return
            line, _, play = c.makefile().readline().rstrip('\n').partition('\t')
            self.play = play and [int(n) for n in play.split(' ')]
            word, _, path = line.partition(' ')
            says = self.says.get(word, 'yes' if word == 'can' else word.replace('save', 'saved 9 9').replace(
                'load', 'loaded 9'))
            if callable(says):
                says = says(path)
            if says == 'gone':        # it dies with the state written
                Path(path).write_text(f'state {len(self.asked)}')
                self.asked.append(line)
                c.close()
                continue
            if says.startswith('saved') and says != 'saved 0 0':      # 0 0: no file after all
                Path(path).write_text(f'state {len(self.asked)}')
            self.asked.append(line)
            c.sendall((says + '\n').encode())
            c.close()


SAVE_WHY = {'starting': 'The game is still starting', 'noanswer': 'The game is loading',
            'video': 'Cannot save during a video', 'memory': 'Not enough memory to save',
            'full': 'The card is full. Make room in MENU > System > Storage, then try again.', 'gl': 'Could not save here', 'newword': 'Could not save here'}
LOAD_WHY = {'system': 'From another ZyperOS version', 'foreign': 'Made on another card',
            'damaged': 'This state cannot be read', 'memory': 'Not enough memory to load',
            'failed': 'Could not load this state'}


def states_walk(dw, start, card, tmp, flags, env):
    print('a port with save states:')
    sock = Path(tempfile.gettempdir()) / f'zyportst-{os.getpid()}.sock'
    env['ZYPEROS_PORTSTATE_SOCK'] = str(sock)
    helper = Helper(sock)
    helper.start()
    stem = card / '.userdata/shared/.zyperos/Ports/Star Farm.sh'
    stem.parent.mkdir(parents=True, exist_ok=True)
    f = lambda end: Path(f'{stem}.{end}')
    port = ['PRT', f'{card}/Roms/Ports/Star Farm.sh', '--device', 'pixel2']
    hand = flags / 'zyperos-port-states'

    game = flags / 'zyperos-port-states-game'      # src/portkeep.h's keep_game
    waits = lambda: game.exists() and game.read_text().split()[-1]

    def handed(took, resume=''):
        hand.write_text(f'{stem}\n{resume}\n{"taken" if took else ""}\n')

    def opened(name):
        helper.asked.clear()
        w = start(name, port)
        return w, w.up('Game', 'Continue')

    def said(w, text):
        """`text` drawn, then away, the menu on its row again. A string is
        said once a run, so each reason is asked for once a menu"""
        ok = dw.until(lambda: shown(w, text) or w.proc.poll() is not None) and w.proc.poll() is None
        # Gone before the next: a toast takes no press, but one that comes
        # after it says itself in its place
        return ok and dw.until(lambda: w.proc.poll() is not None or w.state().get('message') is False)

    def shown(w, text):
        """The whole sentence, in one line or in as many as it takes"""
        return text in ' '.join(w.drawn())

    def question(w, reason, title, button):
        """The reason can be logged before the buttons on the same frame."""
        rows = w.drawn()
        text = ' '.join(rows)
        return title in text and reason in text and button in rows

    try:
        handed(False)
        still(flags / 'zyperos-port-still.raw', 480, 640)
        w, ok = opened('st-rows')
        rows = w.rows() if ok else []
        check(rows == ['Continue', 'Save', 'Load', 'Quit'], f'Save and Load, no Undo Load yet ({rows})')
        w.ends('b')
        for code, text in SAVE_WHY.items():
            helper.says = {'can': f'no {code}'}
            w, ok = opened('st-can')
            ok = ok and w.to('down', 'Save')
            w.press('a')
            ok = ok and said(w, text) and dw.until(lambda: w.at('Game', 'Save'))
            check(ok and helper.asked == ['can'], f'Save, no {code}: "{text}", the menu stays, nothing saved')
            check(w.ends('b') == CONTINUE, f'B after {code} resumes the port')
        helper.says = {}
        w, ok = opened('st-save')
        ok = ok and w.to('down', 'Save')
        w.press('a')
        ok = ok and dw.until(lambda: 'Save to' in w.drawn())
        rc = w.ends('a')
        saved = [a for a in helper.asked if a.startswith('save ')]
        check(ok and rc == CONTINUE and len(saved) == 1 and saved[0].startswith(f'save {stem}.'),
              f'Save: the slot saved, and the game goes on ({saved}, {rc})')
        slot = Path(saved[0][5:]) if saved else f('1.state')
        pic = slot.with_suffix('.png')
        b = pic.read_bytes() if pic.exists() else b''
        check(b[:4] == b'\x89PNG' and struct.unpack('>II', b[16:24]) == (640, 480) and b[-8:-4] == b'IEND',
              'its picture beside it, upright')
        f('undo.state').write_text('the undo from before')
        for code, text in LOAD_WHY.items():
            helper.says = {'load': f'no {code}'}
            w, ok = opened('st-load-no')
            ok = ok and w.to('down', 'Load')
            w.press('a')
            ok = ok and dw.until(lambda: 'Load from' in w.drawn())
            w.press('a')
            ok = ok and said(w, text)
            check(ok and [a.split()[0] for a in helper.asked] == ['save', 'load'] and
                  f('undo.state').read_text() == 'the undo from before' and not f('now.state').exists(),
                  f'Load, no {code}: "{text}", the undo state from before still there')
            check(w.ends('b') == CONTINUE, f'B after {code} resumes the port')
        helper.says = {'save': 'no full'}
        w, ok = opened('st-undo-no')
        ok = ok and w.to('down', 'Load')
        w.press('a')
        ok = ok and dw.until(lambda: 'Load from' in w.drawn())
        w.press('a')
        ok = ok and said(w, SAVE_WHY['full'])
        check(ok and helper.asked == [f'save {f("now.state")}'] and
              f('undo.state').read_text() == 'the undo from before',
              'no room for the undo state: no load is asked for, and the one from before stays')
        w.ends('b')
        helper.says = {}
        w, ok = opened('st-load')
        ok = ok and w.to('down', 'Load')
        w.press('a')
        ok = ok and dw.until(lambda: 'Load from' in w.drawn())
        rc = w.ends('a')
        check(ok and rc == CONTINUE and helper.asked == [f'save {f("now.state")}', f'load {slot}'] and
              f('now.state').read_text() == 'state 0' and waits() == slot.name.split('.')[-2] and
              f('undo.state').read_text() == 'the undo from before',
              f'Load: the game as it is saved first, and nothing moved before the port goes on ({helper.asked}, {rc})')
        w, ok = opened('st-load-waits')
        rc = w.ends('x')
        check(ok and rc == QUIT and not helper.asked and f('now.state').exists(),
              f'an end while a load waits for the port: portkeys saves it, not the menu ({helper.asked}, {rc})')
        game.unlink()
        f('now.state').unlink()
        w, ok = opened('st-undo')
        ok = ok and w.to('down', 'Undo Load')
        rc = w.ends('a')
        check(ok and rc == CONTINUE and helper.asked == [f'save {f("now.state")}', f'load {f("undo.state")}'] and
              waits() == 'undo', f'Undo Load: the game as it is saved first ({helper.asked}, {rc})')
        game.unlink()
        f('now.state').unlink()
        f('undo.state').unlink()
        f('kept.state').write_text('hours of play')
        w, ok = opened('st-undo-kept')
        ok = ok and w.to('down', 'Undo Load')
        rc = w.ends('a')
        check(ok and rc == CONTINUE and helper.asked[1:] == [f'load {f("kept.state")}'],
              f'no load yet, and play left behind by an earlier start: Undo Load is that ({helper.asked}, {rc})')
        game.unlink()
        f('now.state').unlink()
        f('kept.state').unlink()
        f('undo.state').write_text('the undo from before')
        helper.says = {'load': 'gone'}
        w, ok = opened('st-load-gone')
        ok = ok and w.to('down', 'Load')
        w.press('a')
        ok = ok and dw.until(lambda: 'Load from' in w.drawn())
        w.press('a')
        ok = ok and said(w, 'Could not load this state')
        check(ok and f('now.state').read_text() == 'state 0' and waits() == '?' and
              f('undo.state').read_text() == 'the undo from before',
              'the helper gone in the middle of a load: every state is kept')
        w.ends('b')
        slot.write_text('state')       # the stand-in writes at every "gone"
        f('now.state').unlink()
        game.unlink()
        helper.says = {}
        # The end: the Auto state this start took
        f('undo.state').write_text('the undo from before')
        f('auto.state').write_text('old')
        f('auto.state.used').write_text('')
        handed(True, f('auto.state'))
        # As portkeys left it at the first frame: resumed, ten hours in it
        game.write_text('1 1 0 0 36000 1 -\n')
        w, ok = opened('st-quit')
        rc = w.ends('x')
        check(helper.play and helper.play[0] >= 36000 and helper.play[1] > 0,
              f'the save on Quit is asked with the play in it, for a note that is lost ({helper.play})')
        check(ok and rc == QUIT and helper.asked == [f'save {f("now.state")}'] and f('auto.state').read_text() == 'state 0' and
              f('base.state').read_text() == 'old' and f('undo.state').read_text() == 'the undo from before' and
              not f('auto.state.used').exists() and f('auto.png').exists(),
              f'Quit: Auto saved, the next start goes on from it, and what it was made from waits ({helper.asked}, {rc})')
        f('auto.state').write_text('hours of play')
        f('base.state').unlink()
        game.write_text('1 0 0 0 0 1 -\n')
        w, ok = opened('st-quit-anew')
        rc = w.ends('x')
        check(ok and rc == QUIT and f('auto.state').read_text() == 'state 0' and
              f('kept.state').read_text() == 'hours of play',
              'Quit after a start from the beginning: the game from before is kept, not written over')
        f('kept.state').unlink()
        # "saved", and no file: the player is told, and nothing went. What the
        # next start does with it: tools/portkeep-check.c, no_file
        helper.says = {'save': 'saved 0 0'}
        for name, line, at in (('st-quit-nofile', '1 1 0 0 36000 1 -', 'base.state'),
                               ('st-quit-nofile-anew', '1 0 0 0 0 1 -', 'kept.state')):
            f('auto.state').write_text('hours of play')
            f('auto.state.used').write_text('')
            game.write_text(line + '\n')
            w, ok = opened(name)
            w.press('x')
            ok = ok and dw.until(lambda: question(w, 'Could not save here', 'Quit Without Saving', 'Keep Playing'))
            rc = w.ends('a')
            check(ok and rc == CONTINUE and not f('auto.state').exists() and f(at).read_text() == 'hours of play' and
                  f('auto.state.used').exists(),
                  f'Quit, "saved" with no file: the player is told, and the game from before is kept as {at} ({rc})')
            f(at).unlink()
        f('auto.state').write_text('old')
        f('auto.state.used').write_text('')
        helper.says = {'save': 'no starting'}
        w, ok = opened('st-quit-starting')
        rc = w.ends('x')
        check(ok and rc == QUIT and f('auto.state').read_text() == 'old' and not f('auto.state.used').exists(),
              f'Quit, no starting: nothing was played, so the next start goes on from it ({rc})')
        for code, answer, want in (('video', None, CONTINUE), ('full', 'right', QUIT)):
            f('auto.state.used').write_text('')
            helper.says = {'save': f'no {code}'}
            w, ok = opened('st-quit-no')
            w.press('x')
            ok = ok and dw.until(lambda: question(w, SAVE_WHY[code].rstrip('.') + '.',
                                                'Quit Without Saving', 'Keep Playing'))
            if answer:
                w.press(answer)
            rc = w.ends('a')
            check(ok and rc == want and f('auto.state').read_text() == 'old' and f('auto.state.used').exists() and
                  not f('now.state').exists(),
                  f'Quit, no {code}: why, and {"Quit" if answer else "Keep Playing"} ({rc}); nothing on the card moved')
        helper.says = {}
        helper.asked.clear()
        w = start('st-why', port[:2] + ['--why=held'] + port[2:])
        ok = said(w, 'Could not load this state')
        rc = w.ends()
        check(ok and rc == CONTINUE and not helper.asked,
              f'a load the port could not go on from: said over the game, which goes on ({rc})')
        for answer, want in ((None, CONTINUE), ('right', POWER)):
            w = start('st-ends-off' if answer else 'st-ends-keep', port[:2] + ['--ends=video'] + port[2:])
            ok = dw.until(lambda: question(w, SAVE_WHY['video'] + '.', 'Turn Off Without Saving', 'Turn Off'))
            if answer:
                w.press(answer)
            rc = w.ends('a')
            check(ok and rc == want and not helper.asked, f'POWER over a port that cannot be saved: asked ({rc})')
        hand.unlink()
        w, ok = opened('st-none')
        rows = w.rows() if ok else []
        rc = w.ends('x')
        check(rows == ['Continue', 'Quit'] and rc == QUIT and not helper.asked,
              f'a port not on the list: no Save, no Load, nothing asked ({rows})')
    finally:
        env.pop('ZYPEROS_PORTSTATE_SOCK', None)
        hand.unlink(missing_ok=True)
        game.unlink(missing_ok=True)
        helper.at.close()
        sock.unlink(missing_ok=True)


def main():
    states_only = '--states' in sys.argv[1:]
    if not BINARY.is_file():
        print('check-port-menu: build-native/zyperos missing (make native)')
        return 1
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zyperos-port-menu-'))
    card, flags = tmp / 'card', tmp / 'flags'
    flags.mkdir()
    rs.portdocs_card(card)
    desk.card_sounds(card)
    (card / 'Roms/OpenBOR').mkdir(parents=True, exist_ok=True)
    (card / 'Roms/OpenBOR/Beats of Rage.pak').write_bytes(b'')
    env = desk.card_env(card, None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    sock = Path(tempfile.gettempdir()) / f'zyportm-{os.getpid()}.sock'
    mem = flags / 'zyperos-port-menu-mem'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags))
    env.pop('ZYPEROS_HEADLESS', None)
    procs = []

    def start(name, args, keep=False):
        if sock.exists():
            sock.unlink()
        if not keep:
            mem.unlink(missing_ok=True)
        log = open(tmp / f'{name}.log', 'w')
        p = subprocess.Popen([str(BINARY), '--port-menu'] + args, env=env, stdout=log, stderr=subprocess.STDOUT)
        procs.append(p)
        return dw.Walk(sock, p, tmp / f'{name}.log')

    # An app from the Apps shelf (src/portmenu.h's APP_MENU_TAG): no line of
    # systems.cfg is its system, and its pages are its manifest's, which
    # launch.sh's run_app takes out of its pack into APP_MENU_DIR
    (flags / 'zyperos_app.d').mkdir()
    (flags / 'zyperos_app.d/zyper.manifest').write_text(
        'zyper-pack 1\nid block-drop\nname Block Drop\nby kaori\nkind games\nwhat Puzzle game\n'
        'line Falling blocks, forty lines, one more try.\nversion 3.2.0\nbuild 32\napi 1\n'
        'runtime native\nexec bin/aarch64/block-drop\nlicense GPL-3.0-or-later\n'
        'source https://git.example.org/kaori/block-drop\ncontrol a Rotate the piece\ncontrol b Drop it\n')
    programs = (('OpenBOR', ['OPENBOR', f'{card}/Roms/OpenBOR/Beats of Rage.pak']),
                ('a PortMaster port', ['PRT', f'{card}/Roms/Ports/Star Farm.sh']),
                ('PortMaster', ['PRT', f'{card}/Roms/Ports/PortMaster.sh']),
                ('an app', ['APPS', f'{card}/Apps/block-drop']))
    try:
        for device in () if states_only else ('desktop', 'pixel2'):
            for what, args in programs:
                name = f'{what}, as the {device}'
                print(f'{name}:')
                more = ['--device', device]
                w = start('menu', args + more)
                ok = w.up('Game', 'Continue')
                rows = w.rows() if ok else []
                check(rows == ['Continue', 'Quit'], f'it opens on the Game tab: Continue and Quit ({rows})')
                if what == 'an app':
                    # An app is never frozen and brought back by the system: its
                    # progress is its own, in its data folder (sdk/README.md)
                    check(not any('State' in r for r in rows),
                          f'over an app the menu offers no Save State and no Load State ({rows})')
                if not w.step('r1', 'Display'):
                    check(False, 'R1: the Display tab')
                    continue
                if device == 'desktop':
                    seen = w.drawn()
                    check(not any(x in seen for x in ('Screen Colors', 'Shader', 'Border', 'On-Screen Stats')),
                          'R1, the Display tab, no table here: nothing')
                else:
                    rows = w.rows()
                    check(rows == ['Screen Colors'],
                          f'R1, the Display tab: Screen Colors alone, nothing of its own picture ({rows})')
                check(w.step('r1', 'Controls', 'All Controls') and w.rows() == ['All Controls'],
                      'R1, the Controls tab: All Controls alone')
                # The pages draw with menu_draw_caption, not the runner, so
                # desk's `state` keeps the tab: what they draw is the event
                # (their heading, the page count, the buttons' words: none of
                # them drawn before, as a string is said once a run)
                before = len(w.drawn())
                w.press('a')
                ok = dw.until(lambda: len(w.drawn()) > before + 2 or w.proc.poll() is not None)
                said = w.drawn()[before:before + 3]
                check(ok and w.proc.poll() is None, f'A opens its read-only pages ({said})')
                if what == 'an app':
                    # Its last line: the page is said a line at a time, and a
                    # slow computer is between two of them here
                    dw.until(lambda: 'Drop it' in w.drawn()[before:] or w.proc.poll() is not None)
                    seen = w.drawn()[before:]
                    check(any('Block Drop' in x for x in seen) and 'Rotate the piece' in seen and
                          'Drop it' in seen,
                          f'its pages are its manifest\'s: its name and what each button does ({seen[:6]})')
                check(w.step('b', 'Controls', 'All Controls'), 'B is back on the row')
                rc = w.ends('x')
                check(rc == QUIT, f'X from the Controls tab is Quit ({rc})')
                w = start('again', args + more, keep=True)
                check(w.up('Controls', 'All Controls'), 'the next menu over it opens where the last was left')
                rc = w.ends('b')
                check(rc == CONTINUE, f'B is Continue ({rc})')
            net_walk(dw, start, env, card, device)
            print(f'OpenBOR still starting, as the {device}:')
            w = start('waiting', programs[0][1] + ['--waiting', '--device', device])
            ok = w.up('Game', 'Keep Waiting')
            rows = w.rows() if ok else []
            check(rows == ['Keep Waiting', 'Quit'], f'Keep Waiting and Quit ({rows})')
            rc = w.ends('b')
            check(rc == CONTINUE, f'B keeps waiting ({rc})')
        if not states_only:
            lock_walk(dw, start, card, tmp, flags)
            sheet_walk(dw, start, card, flags)
            twice_walk(dw, start, env, card, sock)
            words_walk(dw, start, card, flags)
        states_walk(dw, start, card, tmp, flags, env)
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()
                p.wait()
        if sock.exists():
            sock.unlink()
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-port-menu: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: the in-game menu over OpenBOR, a port, PortMaster and an app has a game\'s tabs, and MENU\'s '
          'lock over a port is the launcher\'s')
    return 0


if __name__ == '__main__':
    sys.exit(main())
