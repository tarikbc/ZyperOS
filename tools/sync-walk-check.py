#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-sync-walk: MENU > Connections > Sync with no Wi-Fi adapter in and no
other network (src/sync_screen.c), in the real launcher in desk mode's dummy
window whose stand-in USB port says so (src/device/deskcable.h).

With Sync on:
  - its row says Needs Wi-Fi, the cursor reaches it, and A opens the page;
  - Status there says Needs Wi-Fi, and so does A on Sync Now;
  - Devices still opens;
  - its first row turns Sync off, and that is the one setting that changes.
With Sync off the row is there and says Needs Wi-Fi, and the cursor passes
over it.
Every wait is for an event (tools/deskwalk.py).

    python3 tools/sync-walk-check.py [FOLDER]     (make check-sync-walk; FOLDER keeps the pictures)
"""
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
from importlib.machinery import SourceFileLoader  # noqa: E402

BINARY = ROOT / 'build-native/zyperos'
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)
    return ok


def settings(card):
    """The handheld's own settings on the card, as the launcher keeps them (src/db.c)"""
    with closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True, timeout=5)) as db:
        return dict(db.execute('SELECT key,value FROM settings'))


def launch(tmp, on):
    desk = SourceFileLoader('desk', str(ROOT / 'tools/desk')).load_module()
    rs = SourceFileLoader('readme_shots', str(ROOT / 'tools/readme-shots.py')).load_module()
    card, sock, log = tmp / 'card', tmp / 'd.sock', tmp / 'log'
    rs.demo_card(card, None, {'artwork': {}})
    (tmp / 'flags').mkdir()
    (tmp / 'port').mkdir()
    (tmp / 'port/radio').write_text('none')
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'),
               ZYPEROS_SYNCTHING=str(ROOT / 'tools/sync-fake.py'), ZYPEROS_DESK_CABLE=str(tmp / 'port'))
    for k in ('ZYPEROS_HEADLESS', 'ZYPEROS_DESK_NET'):
        env.pop(k, None)
    # The launcher's first start makes the card's own list; --set changes only what is in it
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        db.executemany('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)',
                       (('appearance', 'light'), ('sync.on', str(int(on)))))
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    return dw.Walk(sock, p, log), p, card


def connections(w):
    if not check(w.up(), 'the launcher is up'):
        return False
    w.step('menu', 'Games')
    for tab in ('Display', 'Sound', 'Connections'):
        w.step('r1', tab)
    return True


def walk(tmp, on, keep):
    w, p, card = launch(tmp, on)

    def shot(name):
        if keep:
            dw.ask(w.sock, f'shot {keep / name}.png')

    def says(text):
        return dw.until(lambda: any(text in s for s in w.drawn_afresh()), 5)

    def dead(what):
        """The row is there with its value, and the cursor passes over it"""
        check(says('Sync') and says('Needs Wi-Fi'), 'its row is there and says Needs Wi-Fi')
        check(not w.to('down', 'Sync', 'Connections'), what)

    try:
        if not connections(w):
            return
        w.afresh()
        check(says('USB File Transfer'), 'no adapter is in: File Transfer is over the USB cable')
        check(settings(card).get('sync.on') == str(int(on)), f'Sync is {"on" if on else "off"} on the card')
        before = settings(card)
        if not on:
            shot('row-off')
            dead('the cursor passes over it')
            check(settings(card) == before, 'and nothing is turned on')
            return
        if not check(w.to('down', 'Sync', 'Connections'), 'the cursor reaches its row'):
            return
        w.afresh()
        check(says('Needs Wi-Fi'), 'which says Needs Wi-Fi')
        shot('row-on')
        w.press('a')
        if not check(dw.until(lambda: w.at('Sync', 'Sync') and any('Sync Now' in s for s in w.drawn_afresh()), 5),
                     'A opens the page'):
            return
        check(says('Needs Wi-Fi'), 'Status says Needs Wi-Fi')
        shot('page-on')
        check(w.to('down', 'Sync Now', 'Sync'), 'Sync Now is there')
        w.afresh()
        w.press('a')
        check(says('Needs Wi-Fi'), 'A on it says Needs Wi-Fi')
        shot('sync-now')
        check(w.to('down', 'Devices', 'Sync'), 'Devices is there')
        check(w.leaves('a'), 'A opens it')
        w.step('b', 'Sync', 'Devices')
        check(w.to('up', 'Sync', 'Sync'), 'the first row turns it on and off')
        check(settings(card) == before, 'nothing has changed so far')
        w.press('a')
        check(dw.until(lambda: settings(card).get('sync.on') == '0', 10), 'A there turns Sync off')
        after = settings(card)
        check({k for k in after.keys() | before.keys() if after.get(k) != before.get(k)} == {'sync.on'},
              'and no other setting')
        shot('page-off')
        check(w.step('b', 'Connections'), 'B goes back to Connections')
        w.afresh()
        dead('off now, the cursor passes over it')
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()


def main():
    if not BINARY.is_file():
        print(f'check-sync-walk: {BINARY} missing (make native)')
        return 1
    keep = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else None
    if keep:
        keep.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix='zysw-'))
    try:
        for name, on in (('on', True), ('off', False)):
            print(f'  Sync {name}, no adapter and no network:')
            (tmp / name).mkdir()
            walk(tmp / name, on, keep)
    finally:
        if not fails and sys.exc_info()[0] is None:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'check-sync-walk: kept {tmp}')
    print('check-sync-walk: ' + (f'{len(fails)} FAILED' if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
