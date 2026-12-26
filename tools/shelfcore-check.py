#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game with a core of its own changes no shelf's core, and nothing else kept over a game, or over the screensaver, is kept by a
shelf's place.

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
with a stand-in Diatom (tools/fakediatom.py) whose games last a second. From Middle Test, the game
with its own core is started with A; then another game of its shelf, one of
the shelf before it and one of the shelf after it, each on its own shelf's
core, read from the launcher's "launch: <folder>/<file> on <core>" lines:

- the first game ever, which makes Recents;
- Recents there from the start, so no shelf moves;
- Recents gone when the game ends (the play history cleared while it ran),
  so every shelf moves back a place;
- the first game ever again, started by px2-open's open with core=
  (src/ctl_channel.c), which lends the shelf a core the same way.

The shelves moved the same way at four more moments, with core options of
the player's on each shelf and, for the others, Sync's engine on
tools/sync-fake.py, whose Recents come from another handheld's plays:

- a first game ever that crashes before its first frame (a stand-in
  resident): the question names its own shelf, and Reset takes that shelf's
  core options and no other's;
- the screensaver on a game's cover as Recents comes: the picture goes on to
  the next one, and START starts the game that was on the screen;
- a start that waits for the other handheld as Recents comes: the game that was
  asked for starts, on its own core;
- a start that asks about its cheats as Recents comes: the game that was asked
  for starts, with its own system's states and settings.
"""
import importlib.util
import json
import os
import re
import shutil
import socket
import sqlite3
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from contextlib import closing
from pathlib import Path

import fakediatom

ROOT = Path(__file__).resolve().parents[1]
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
_spec = importlib.util.spec_from_file_location('homekeys', ROOT / 'tools/homekeys-check.py')
H = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(H)
ask, tap, until, settle = H.ask, H.tap, H.until, H.settle

# tools/sync-fake.py's other handheld
OTHER = 'P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2'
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


def socks():
    d = Path('/tmp') / f'zyshs-{os.getpid()}'
    d.mkdir(exist_ok=True)
    return d


def px2_open(base, path, core):
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as c:
        c.settimeout(20)
        c.connect(str(ctl_dir(base) / 'ctl.sock'))
        c.sendall(f'open\tpath={path}\tcore={core}\n'.encode())
        return c.recv(4096).decode(errors='replace').strip()


def card(base, while_running):
    for d in ('ZyperOS/cores', 'Roms', 'userdata/logs', 'shared', 'web', 'flags'):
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
    fakediatom.install(root)
    (root / 'diatom-plays').write_text(f'[ -e "{base}/ran" ] || {{ : > "{base}/ran"; {while_running or ":"}; }}\n'
                                       'sleep 1.2\n')
    # Its own socket for each card: a stand-in outlives its launcher by some seconds
    sock = socks() / base.name[:40]
    env = dict(os.environ, ZYPEROS_ROOT=str(root), ZYPEROS_CARD=str(base), ZYPEROS_ROMS=str(base / 'Roms'),
               ZYPEROS_USERDATA=str(base / 'userdata'), ZYPEROS_SHARED=str(base / 'shared'),
               ZYPEROS_WEB=str(base / 'web'), ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'),
               ZYPEROS_FLAG_DIR=str(base / 'flags'), ZYPEROS_CTL_DIR=str(ctl_dir(base)),
               ZYPEROS_DIATOM_SOCKET=f'{sock}.sock', ZYPEROS_DIATOM_PIDFILE=f'{sock}.pid', SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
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


class Crash:
    """A resident Diatom whose games crash before their first frame"""

    def __init__(self, path):
        self.srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.srv.bind(str(path))
        self.srv.listen(4)
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            try:
                c, _ = self.srv.accept()
            except OSError:
                return
            threading.Thread(target=self.talk, args=(c,), daemon=True).start()

    def talk(self, c):
        try:
            with c, c.makefile('rb') as lines:
                c.sendall(b'READY\n')
                for line in lines:
                    if line.startswith(b'RUN'):
                        time.sleep(0.3)
                        c.sendall(b'EXIT\treason=crash\tsignal=SIGSEGV\n')
        except OSError:
            pass


class Up:
    """The launcher up on its home, on `env`"""

    def __init__(self, base, env):
        self.sock = Path(tempfile.gettempdir()) / f'zyperos-shelfcore-{os.getpid()}.sock'
        self.log = base / 'log'
        env = env | {'ZYPEROS_DESK_FORCE': '1', 'ZYPEROS_DESK_SOCK': str(self.sock)}
        env.pop('ZYPEROS_HEADLESS')
        with open(self.log, 'w') as f:
            self.p = subprocess.Popen([str(BIN), '--device', 'pixel2'], env=env, stdout=f, stderr=subprocess.STDOUT)

    def __enter__(self):
        until(lambda: self.sock.exists() or self.p.poll() is not None, bool, 20)
        self.screen('systems')
        return self

    def __exit__(self, *_):
        try:
            ask(self.sock, 'quit')
            self.p.wait(timeout=10)
        except Exception:
            self.p.kill()
            self.p.wait()
        if self.sock.exists():
            self.sock.unlink()

    def text(self):
        return self.log.read_text(errors='replace')

    def said(self, what, secs=30):
        return until(lambda: what in self.text(), bool, secs)

    def tap(self, *keys):
        for k in keys:
            tap(self.sock, k)
            settle(self.sock)

    def screen(self, want):
        got = until(lambda: ask(self.sock, 'state').get('screen'), lambda s: s == want, 20)
        settle(self.sock)
        return got == want

    def launches(self):
        return re.findall(r'^launch: (.+/.+ on \S+)$', self.text(), re.M)


def options(base):
    """Core options of the player's: one of each shelf's own"""
    for _, tag, core in SHELVES:
        put(base / 'shared/.zyperos/library.db', f'coreopt.{tag}.{core}_speed', 'fast')


def options_left(base):
    with closing(sqlite3.connect(base / 'shared/.zyperos/library.db')) as d:
        return sorted(k for k, in d.execute("SELECT key FROM settings WHERE key LIKE 'coreopt.%\\_speed' ESCAPE '\\'"))


def crash(tmp):
    print('the first game ever crashes before its first frame:')
    base = tmp / 'crash'
    env = card(base, None)
    options(base)
    path = Path('/tmp') / f'zyshc-{os.getpid()}.res'
    srv = Crash(path)
    try:
        with Up(base, env | {'ZYPEROS_DIATOM_SOCKET': str(path), 'ZYPEROS_DIATOM_PIDFILE': f'{path}.pid'}) as up:
            up.tap('a')
            up.screen('games')
            tap(up.sock, 'a')
            asked = up.said('picks of')
            check(asked and 'scan: Recents' in up.text(), 'it asks about the core options, with Recents come')
            settle(up.sock)
            check('picks of MID: asked' in up.text(), 'about its own shelf\'s')
            up.tap('right', 'a')
            up.said('forgotten')
            left = options_left(base)
            check(left == ['coreopt.FRS.first_speed', 'coreopt.THR.third_speed'],
                  f'Reset takes its shelf\'s options and no other\'s ({left})')
    finally:
        srv.srv.close()
        path.unlink(missing_ok=True)


class Sync:
    """Sync's engine on tools/sync-fake.py, and what its world says"""

    def __init__(self, base, env):
        self.base, self.now = base, {}
        self.file = base / 'world.json'
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            port = s.getsockname()[1]
        put(base / 'userdata/zyperos.db', 'sync.on', '1')
        put(base / 'userdata/zyperos.db', 'sync.trusted', OTHER.replace('-', ''))
        self.say()
        self.env = env | {'ZYPEROS_SYNCTHING': str(ROOT / 'tools/sync-fake.py'), 'ZYPEROS_SYNC_PORT': str(port),
                          'ZYPEROS_SYNC_FAKE_LOG': str(base / 'fake.log'), 'ZYPEROS_SYNC_FAKE_WORLD': str(self.file),
                          'ZYPEROS_DESK_ROUTE': 'wlan0 00000000 0101A8C0 0003 0 0 0\n'}

    def say(self, **more):
        self.now |= more
        new = self.file.with_suffix('.new')
        new.write_text(json.dumps({k: v for k, v in self.now.items() if v}))
        new.rename(self.file)

    def ready(self):
        """Until the launcher follows its events"""
        log = self.base / 'fake.log'
        return until(lambda: log.exists() and '/rest/events' in log.read_text(), bool, 30)

    def recents(self):
        """Another handheld's play arrives: the first Recents"""
        d = self.base / 'shared/sync/lists'
        d.mkdir(parents=True, exist_ok=True)
        (d / 'P56IOI7.txt').write_text('zyperos-lists\t1\nname\tBrick 1234\n'
                                       f'sess\t{int(time.time()) - 3600}.1.THR\tPlain.rom\t600\tquit\n')
        self.say(arrived=['zyperos-lists'])


def cover(path):
    """A 64x64 gray PNG"""
    def part(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', 64, 64, 8, 0, 0, 0, 0)) +
                     part(b'IDAT', zlib.compress((b'\0' + b'\x80' * 64) * 64)) + part(b'IEND', b''))


def saver(tmp):
    for start in (True, False):
        print('Recents comes while the screensaver runs' + (', and START:' if start else ':'))
        base = tmp / f'saver-{start}'
        env = card(base, None)
        cover(base / 'Roms/Middle Test/.media/Plain.png')
        sync = Sync(base, env)
        put(base / 'userdata/zyperos.db', 'saver', '6')
        with Up(base, sync.env) as up:
            check(sync.ready(), 'Sync runs')
            check(up.said('saver: Middle Test/Plain.rom'), 'the screensaver shows Middle Test\'s Plain')
            n = up.text().count('saver: Middle Test/Plain.rom')
            sync.recents()
            check(up.said('scan: Recents'), 'Recents comes from another handheld')
            if start:
                tap(up.sock, 'start')
                up.said('exit: back in')
                got = up.launches()
                check(got == ['Middle Test/Plain.rom on middle_one'], f'START starts the game on the screen ({got})')
            else:
                check(until(lambda: up.text().count('saver: Middle Test/Plain.rom') > n, bool, 20) and
                      'saver: ended' not in up.text(), 'the screensaver goes on to its next picture')


def wait(tmp):
    """The other handheld connected, and its word on this game's saves not
    come yet: a start waits for it"""
    print('Recents comes while a start waits for the other handheld:')
    base = tmp / 'wait'
    sync = Sync(base, card(base, None))
    (base / 'Saves/Middle Test').mkdir(parents=True)
    (base / 'Saves/Middle Test/Own.srm').write_bytes(b'\0' * 64)
    sync.say(connected=[OTHER], cc_pending=[OTHER])
    with Up(base, sync.env) as up:
        check(sync.ready(), 'Sync runs')
        up.tap('a')
        up.screen('games')
        tap(up.sock, 'a')
        time.sleep(2)
        check(not up.launches() and 'the start waited' not in up.text(), 'the start waits')
        sync.recents()
        check(up.said('scan: Recents') and 'the start waited' not in up.text(), 'Recents comes as it waits')
        sync.say(cc_pending=None)
        up.said('exit: back in')
        got = up.launches()
        check(got == ['Middle Test/Own.rom on middle_two'], f'the game asked for starts, on its own core ({got})')


def question(tmp):
    """The game stopped with cheats on last time: the start asks, and Sync
    goes on under the question"""
    print('Recents comes while a start asks about its cheats:')
    base = tmp / 'question'
    sync = Sync(base, card(base, None))
    lib = base / 'shared/.zyperos/library.db'
    put(lib, 'cheats.MID.Own.rom', '1')
    put(lib, 'cheats-crash.MID.Own.rom', '1')
    given = base / 'ZyperOS/diatom-args.txt'
    sync.say(connected=[OTHER])
    with Up(base, sync.env) as up:
        check(sync.ready(), 'Sync runs')
        up.tap('a')
        up.screen('games')
        tap(up.sock, 'a')
        check(up.said('launch: Middle Test/Own.rom') and not given.exists(), 'the start asks first')
        settle(up.sock)
        sync.recents()
        check(up.said('scan: Recents') and not given.exists(), 'Recents comes under the question')
        settle(up.sock)
        tap(up.sock, 'a')
        up.said('exit: back in')
        args = given.read_text() if given.exists() else ''
        check('Middle Test/Own.rom' in args, f'it starts ({args.strip()})')
        check('First Test' not in args and 'FRS' not in args, 'with its own system\'s states and settings')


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
        crash(tmp)
        saver(tmp)
        wait(tmp)
        question(tmp)
    finally:
        shutil.rmtree(ctl_dir(tmp), ignore_errors=True)
        shutil.rmtree(socks(), ignore_errors=True)
        if os.environ.get('KEEP'):
            print(tmp)
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f'check-shelfcore: {len(fails)} FAILED' if fails else 'check-shelfcore: ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
