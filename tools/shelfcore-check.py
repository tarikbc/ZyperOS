#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game with a core of its own changes no shelf's core.

    make check-shelfcore

Core in a game's Details gives it a core of its own: the shelf's core stands
aside for that start and is back after it (src/launch_screen.c, launch). A
play can put a shelf on the home, or take one off it, while the game runs:
the first game ever makes Recents, a first screenshot makes Screenshots, and
every shelf after it moves a place. The core was put back by place, so the
shelf before the game's got the game's shelf's core (the Genesis started on
the NES's, and closed with a black screen), and the game's own shelf stayed
on the game's, both until the next restart.

The real host launcher in desk mode's dummy window, played with keys as a
player does, on a card of three test shelves of two stand-in cores each,
with a stand-in Diatom that runs for a second. From Middle Test, the game
with its own core is started with A; then another game of its shelf, one of
the shelf before it and one of the shelf after it, each on its own shelf's
core, read from the launcher's "launch: <folder>/<file> on <core>" lines:

- the first game ever, which makes Recents;
- Recents there from the start, so no shelf moves;
- Recents gone when the game ends (the play history cleared while it ran),
  so every shelf moves back a place;
- the first game ever again, started by px2-open's open with core=
  (src/ctl_channel.c), which lends the shelf a core the same way.
"""
import importlib.util
import os
import re
import shutil
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
_spec = importlib.util.spec_from_file_location('homekeys', ROOT / 'tools/homekeys-check.py')
H = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(H)
ask, tap, until, settle = H.ask, H.tap, H.until, H.settle

SHELVES = (('First Test', 'FRS', 'first'), ('Middle Test', 'MID', 'middle'), ('Third Test', 'THR', 'third'))
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def put(db, key, value):
    with closing(sqlite3.connect(db)) as d, d:
        d.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', (key, value))


def ctl_dir(base):
    """Short: a socket's path has 104 bytes on macOS"""
    return Path('/tmp') / f'zyshc-{os.getpid()}'


def px2_open(base, path, core):
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as c:
        c.settimeout(20)
        c.connect(str(ctl_dir(base) / 'ctl.sock'))
        c.sendall(f'open\tpath={path}\tcore={core}\n'.encode())
        return c.recv(4096).decode(errors='replace').strip()


def card(base, while_running):
    for d in ('ZyperOS/cores', 'Roms', 'userdata', 'shared', 'web', 'flags'):
        (base / d).mkdir(parents=True)
    root = base / 'ZyperOS'
    (root / 'systems.cfg').write_text(''.join(
        f'sys|{name}|{name}|{core}_one,{core}_two|{tag}|{tag}.png|808080|rom\n' for name, tag, core in SHELVES))
    (root / 'system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    for name, _, core in SHELVES:
        for c in ('one', 'two'):
            (root / f'cores/{core}_{c}_libretro.so').write_bytes(b'\0' * 64)
        (base / 'Roms' / name).mkdir()
        for g in ('Own', 'Plain'):
            (base / 'Roms' / name / f'{g}.rom').write_bytes(b'\0' * 4096)
    (root / 'diatom').write_text(f'#!/bin/sh\n[ -e "{base}/ran" ] || {{ : > "{base}/ran"; {while_running or ":"}; }}\n'
                                 'sleep 1.2\nexit 0\n')
    (root / 'diatom').chmod(0o755)
    env = dict(os.environ, ZYPEROS_ROOT=str(root), ZYPEROS_CARD=str(base), ZYPEROS_ROMS=str(base / 'Roms'),
               ZYPEROS_USERDATA=str(base / 'userdata'), ZYPEROS_SHARED=str(base / 'shared'),
               ZYPEROS_WEB=str(base / 'web'), ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'),
               ZYPEROS_FLAG_DIR=str(base / 'flags'), ZYPEROS_CTL_DIR=str(ctl_dir(base)),
               ZYPEROS_DIATOM_SOCKET=str(base / 'none.sock'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               ZYPEROS_HEADLESS='1', SDL_RENDER_DRIVER='software')
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    subprocess.run([str(BIN), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    # The game's own core, as Core in its Details keeps it (core_game_set)
    put(base / 'userdata/zyperos.db', 'core.MID.Own.rom', 'middle_two')
    (root / '.last').write_text('MID\nOwn.rom\n\n')
    return env


def walk(tmp, name, before=None, while_running=None, command=False):
    print(f'{name}:')
    base = tmp / re.sub(r'\W+', '-', name)
    cmd, script, code = while_running(base) if while_running else (None, None, None)
    env = card(base, cmd)
    if script:
        script.write_text(code)
    if before:
        before(base)
    sock = Path(tempfile.gettempdir()) / f'zyperos-shelfcore-{os.getpid()}.sock'
    env.update(ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock))
    env.pop('ZYPEROS_HEADLESS')
    log = base / 'log'
    with open(log, 'w') as f:
        p = subprocess.Popen([str(BIN), '--device', 'pixel2'], env=env, stdout=f, stderr=subprocess.STDOUT)

    def text():
        return log.read_text(errors='replace')

    def screen(want):
        got = until(lambda: ask(sock, 'state').get('screen'), lambda s: s == want, 20)
        settle(sock)
        return got == want

    def play(folder, file, start=lambda: tap(sock, 'a')):
        """A on the game under the cursor (or `start`), and the core it
        started on"""
        n = text().count('exit: back in')
        start()
        until(lambda: text().count('exit: back in'), lambda c: c > n, 30)
        settle(sock)
        got = re.findall(rf'^launch: {re.escape(folder)}/{re.escape(file)} on (\S+)$', text(), re.M)
        return got[-1] if got else None

    try:
        until(lambda: sock.exists() or p.poll() is not None, bool, 20)
        if not sock.exists() or not screen('systems'):
            check(False, f'the launcher is up on its home\n{text()[-1500:]}')
            return
        tap(sock, 'a')
        screen('games')
        if command:
            got = play('Middle Test', 'Own.rom',
                       lambda: print('       px2-open:', px2_open(base, base / 'Roms/Middle Test/Own.rom', 'middle_two')))
        else:
            got = play('Middle Test', 'Own.rom')
        check(got == 'middle_two', f'the game starts on its own core, middle_two ({got})')
        tap(sock, 'right')
        settle(sock)
        got = play('Middle Test', 'Plain.rom')
        check(got == 'middle_one', f'the next game of its shelf on the shelf\'s core, middle_one ({got})')
        for key, folder, want in (('left', 'First Test', 'first_one'), ('right', 'Third Test', 'third_one')):
            tap(sock, 'b')
            screen('systems')
            for _ in range(1 if key == 'left' else 2):
                tap(sock, key)
                settle(sock)
            tap(sock, 'a')
            screen('games')
            got = play(folder, 'Own.rom')
            check(got == want, f'the shelf {"before" if key == "left" else "after"} it on its own core, {want} ({got})')
    finally:
        try:
            ask(sock, 'quit')
            p.wait(timeout=10)
        except Exception:
            p.kill()
            p.wait()
        if sock.exists():
            sock.unlink()
    return text()


def played(base):
    """A game played an hour ago, so Recents is on the home from the start"""
    put(base / 'shared/.zyperos/library.db', f'sess.{int(time.time()) - 3600}.1.THR\tPlain.rom', '600\tquit')


def plays_gone(base):
    """The play history cleared while the game ran, and this play not kept
    (the trigger), so no game is left for Recents as it ends"""
    script = base / 'gone.py'
    lib = base / 'shared/.zyperos/library.db'
    return f'"{sys.executable}" -I "{script}"', script, f"""import sqlite3
d = sqlite3.connect({str(lib)!r}, timeout=20)
d.execute("DELETE FROM settings WHERE key LIKE 'sess.%'")
d.execute("CREATE TRIGGER none BEFORE INSERT ON settings WHEN NEW.key LIKE 'sess.%' "
          "BEGIN SELECT RAISE(IGNORE); END")
d.commit()
d.close()
"""


def main():
    if not BIN.exists():
        print(f'check-shelfcore: no {BIN} (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-shelfcore-'))
    try:
        log = walk(tmp, 'the first game ever makes Recents')
        check(bool(log) and 'scan: Recents' in log, 'and Recents came')
        walk(tmp, 'Recents there from the start', before=played)
        log = walk(tmp, 'Recents gone when the game ends', before=played, while_running=plays_gone)
        plays = (log or '').split('exit: back in')
        check('scan: Recents' in plays[0].split('launch: ')[0] and 'scan: Recents' not in ''.join(
            [plays[0].split('launch: ')[-1]] + plays[1:]), 'and Recents was there, and went')
        log = walk(tmp, 'the first game ever by px2-open', command=True)
        check(bool(log) and 'scan: Recents' in log, 'and Recents came')
    finally:
        shutil.rmtree(ctl_dir(tmp), ignore_errors=True)
        if os.environ.get('KEEP'):
            print(tmp)
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f'check-shelfcore: {len(fails)} FAILED' if fails else 'check-shelfcore: ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
