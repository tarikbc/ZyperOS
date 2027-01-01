#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A new card's home starts on the SNES, once, after the tutorial.

    make check-starter-home

DESIGN.md 11.97. The real host launcher in desk mode's dummy window, on a
card of four consoles, the SNES the last by name, played with keys; where
the home's cursor is comes from desk's `state`:

- free games alone, the tutorial not seen: START skips it, and the home is on
  the SNES, where Fetch is; Add your games is the last card, and Right from it
  goes round to MP4 and then to the first console;
- on its page, MENU and SELECT open the home's menu and MP4, and B on them
  comes back to the page: MP4 Home on cards with a film or a song;
- the tutorial cut off by POWER, or with no word of where it was: the SNES
  again, as the home was not seen yet;
- a power cut as the tutorial ends, or on the home right after it, before the
  player did anything: the next start is on the SNES still, and in an early
  start (src/startearly.h) the home that is drawn before the card is there,
  from the record in the system's partition, stands on the same shelf;
- the next start is where the player left, and with no place kept it is not
  the SNES again;
- a place kept wins over it (a card used in another handheld), and so does a
  startup_system somebody set; one kept on a home with no shelf is no place;
- the SNES turned off by ZyperOS Installer, or with no games: the first
  system.
"""
import importlib.util
import os
import re
import sqlite3
import struct
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

import deskwalk as dw
import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
_spec = importlib.util.spec_from_file_location('homekeys', ROOT / 'tools/homekeys-check.py')
H = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(H)
ask, tap, until, settle = H.ask, H.tap, H.until, H.settle
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


# A step of the tutorial takes no press for its first moment (src/tour.c)
DEAF = int(re.search(r'^#define DEAF_MS +(\d+)', (ROOT / 'src/tour.c').read_text(), re.M)[1]) / 1000 + 0.01
TAGS = ('NES', 'MD', 'SFC', 'GBA')   # by name, as the home has them: GBA, MD, NES, SFC
# Like tour-chords-check, time the first input by tour_press's rule. Six
# frames on the early start can be shorter than the step's input lockout.
DEAF = int(re.search(r'^#define DEAF_MS +(\d+)', (ROOT / 'src/tour.c').read_text(), re.M)[1]) / 1000


def card(base, own=False, tags=TAGS, last=None, startup=None, hidden=None):
    env = H.card(base, 0)
    config = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines() if l.startswith('sys|')]
    lines = [l for l in config if l.split('|')[4] in tags]
    for line in lines:
        (base / 'Roms' / line.split('|')[2]).mkdir(parents=True)
    (base / 'ZyperOS/systems.cfg').write_text('\n'.join(lines) + '\n')
    rows = [line.split('|') for line in (base / 'ZyperOS/systems.cfg').read_text().splitlines()]
    lines = []
    for f in rows:
        name = 'Free.' + f[7].split(',')[0]
        (base / 'Roms' / f[2] / name).write_bytes(b'\0' * 4096)
        lines.append(f'game|{f[2]}|{name}|4096|{"0" * 64}|Somebody|MIT|https://example.com\n')
    (base / 'shared/starter.txt').write_text(''.join(lines))
    if own:
        f = rows[1]
        (base / 'Roms' / f[2] / ('Mine.' + f[7].split(',')[0])).write_bytes(b'\0' * 8192)
    for kv in ['tour.done=0'] + ([f'startup_system={startup}'] if startup else []):
        subprocess.run([str(BIN), '--set', kv], env=env, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    if last is not None:
        (base / 'ZyperOS/.last').write_text(last)
    if hidden:
        (base / 'userdata/home-setup.txt').write_text(f'hidden={hidden}\n')
    (base / 'flags').mkdir()
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_FLAG_DIR=str(base / 'flags'), ZYPEROS_CTL_DIR=str(base / 'ctl'),
               ZYPEROS_MP4_SOCKET=str(base / 'mp4.sock'))
    env.pop('ZYPEROS_HEADLESS', None)
    return env


def media(base, name):
    (base / name).parent.mkdir(parents=True, exist_ok=True)
    (base / name).write_bytes(b'\0' * 32)


def page(sock, key, what, shown):
    """Add your games' page is up: `key` or the MP4 tile opens `what`, drawn in front (desk's
    `state` has what the last frame drew), and B comes back to the page, where
    Right moves nothing"""
    def screen():
        return ask(sock, 'state').get('screen')

    at = until(screen, lambda s: s == 'add')
    if key == 'mp4':
        check(dw.to_mp4(sock), 'SELECT reaches the song tile over Add your games')
        action = 'A on the song'
    else:
        tap(sock, key)
        settle(sock)
        action = key.upper()
    seen = until(screen, shown)
    check(at == 'add' and shown(seen), f'{action} opens {what} over the page ({at}, then {seen!r})')
    settle(sock)
    for k in ('b', 'right'):
        tap(sock, k)
        settle(sock)
    st = ask(sock, 'state')
    check((st.get('screen'), st.get('focus')) == ('add', 'ADD'),
          f'B comes back to the page ({st.get("screen")}, {st.get("focus")})')


def first_home(state):
    """What an early start draws its first home from (src/startword.h's
    room_home, written by src/shelf_draw.c): the shelf it stands on, None when
    the next start is to draw none"""
    room = int(re.search(r'#define ROOM_HOME (\d+)', (ROOT / 'src/startword.h').read_text()).group(1)) * 4096
    with open(state, 'rb') as f:
        f.seek(room)
        head = f.read(65536)
    magic, _sum, rows, text, plain, cursor = struct.unpack_from('<4I2i', head)
    if magic != 0x3248595a or not plain:
        return None
    shelves = head[96 + rows:96 + rows + text - 1].decode().splitlines()[1:]
    return shelves[cursor].split('\t')[0]


def start(base, env, tour, walk=False, song=False, cut=None, early=False):
    """The home's focus as the launcher comes to it, and after Right from Add
    your games. `cut`: the launcher ends in the tutorial instead, by POWER or
    killed as a power cut is, or killed as the tutorial `ends` or on the `home`
    after it. `early`: the handheld's early start"""
    sock = Path(tempfile.gettempdir()) / f'zyperos-sthome-{os.getpid()}.sock'
    log = base / 'log'
    with open(log, 'w') as f:
        p = subprocess.Popen([str(BIN)] + ([] if early else ['--device', 'pixel2']), env=env | {'ZYPEROS_DESK_SOCK': str(sock)},
                             stdout=f, stderr=subprocess.STDOUT)
    try:
        until(lambda: sock.exists() or p.poll() is not None, bool, 20)
        until(lambda: 'tour: the ' in log.read_text() or not tour, bool, 20)
        check(('tour: the ' in log.read_text()) == tour, 'the tutorial comes first' if tour else 'no tutorial')
        if tour:
            time.sleep(DEAF)
            if cut in ('power', 'kill'):
                if cut == 'power':
                    tap(sock, 'power')
                    p.wait(timeout=30)
                return None, None
            # Its step is on by now, and in an early start 224 to 243 ms old
            # here (2026-12-31): START was let go by, and the tutorial went on
            time.sleep(DEAF)
            tap(sock, 'start')
            if cut == 'ends':
                def done():
                    with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as db:
                        return db.execute("SELECT value FROM settings WHERE key = 'tour.done'").fetchone()[0]
                check(until(done, lambda v: v == '1') == '1', 'the tutorial is over, and the power goes')
                return None, None
        state = until(lambda: ask(sock, 'state'), lambda s: s.get('screen') == 'systems', 20)
        check(state.get('screen') == 'systems', f'the home comes up ({state.get("screen")})')
        settle(sock)
        first = state.get('focus')
        if cut == 'home' and early:
            state = until(lambda: first_home(env['ZYPEROS_DESK_STATE']), bool, 10)
            check(state == 'SFC', f'the next first home is kept, on the SNES ({state})')
        if not walk:
            return first, None
        for _ in range(12):
            if ask(sock, 'state').get('focus') == 'ADD':
                break
            tap(sock, 'left')
            settle(sock)
        tap(sock, 'a')
        settle(sock)
        if song:
            page(sock, 'mp4', "MP4's Library", lambda s: s.startswith('MP4 / Library'))
        else:
            page(sock, 'menu', 'the menu', lambda s: s not in ('add', 'mp4', 'systems'))
            page(sock, 'select', 'Quick Settings', lambda s: s == 'Quick Settings')
            page(sock, 'mp4', "MP4 Home", lambda s: s == 'MP4 / Library')
        tap(sock, 'b')
        settle(sock)
        tap(sock, 'right')
        settle(sock)
        front = ask(sock, 'state').get('focus')
        check(front == 'MP4', f'Right from Add your games wraps to MP4 ({front})')
        tap(sock, 'right')
        settle(sock)
        return first, ask(sock, 'state').get('focus')
    finally:
        if not cut:
            try:
                ask(sock, 'quit')
                p.wait(timeout=10)
            except Exception:
                pass
        if p.poll() is None:
            p.kill()
            p.wait()
        sock.unlink(missing_ok=True)


def main():
    if not BIN.exists():
        print(f'check-starter-home: no {BIN} (make native)')
        return 1
    with tempfile.TemporaryDirectory(prefix='zyperos-sthome-') as d:
        d = Path(d)
        print('free games alone, after the tutorial:')
        new = d / 'new'
        env = card(new)
        media(new, 'Videos/A Film.mp4')
        start(new, env, True, cut='kill')         # a power cut in it: no place kept
        first, right = start(new, env, True, walk=True)
        check(first == 'SFC', f'the home is on the SNES ({first})')
        check(right == 'GBA', f'Right from MP4 reaches the first console ({right})')
        for cut, says in (('ends', 'as the tutorial ends'), ('home', 'on the home after it')):
            print(f'a power cut {says}:')
            cutenv = card(d / cut)
            start(d / cut, cutenv, True, cut=cut)
            first, _ = start(d / cut, cutenv, False)
            check(first == 'SFC', f'the next start is on the SNES ({first})')
            print('...and in an early start:')
            cutenv = card(d / f'{cut}-early')
            state = d / f'{cut}-early.img'
            with open(state, 'wb') as f:
                f.truncate(512 << 20)
            cutenv['ZYPEROS_DESK_STATE'] = str(state)
            start(d / f'{cut}-early', cutenv, True, cut=cut, early=True)
            drawn = first_home(state)
            first, _ = start(d / f'{cut}-early', cutenv, False, early=True)
            check(drawn in (None, first) and first == 'SFC',
                  f'the next start is on the SNES ({first}), its first picture too ({drawn or "none"})')
        print('the next start, with no place kept:')
        (new / 'ZyperOS/.last').unlink(missing_ok=True)
        media(new, 'Music/Somebody/An Album/01 A Song.mp3')
        first, _ = start(new, env, False, walk=True, song=True)
        check(first == 'NES', f'on the seeded startup_system ({first})')
        print('the next start, left on another shelf:')
        (new / 'ZyperOS/.last').write_text('MD\n\n\n')
        first, _ = start(new, env, False)
        check(first == 'MD', f'where the player left ({first})')
        for name, says, want, how in (
                ('own', "with a game of the player's own", 'SFC', {'own': True}),
                ('power', 'the tutorial cut off by POWER', 'SFC', {'cut': 'power'}),
                ('used', 'a place kept, by another handheld', 'MD', {'last': 'MD\n\n\n'}),
                ('noshelf', 'a place kept on a home with no shelf', 'SFC', {'last': '\n\n\n'}),
                ('startup', 'startup_system set', 'MD', {'startup': 'Genesis'}),
                ('hidden', 'the SNES turned off', 'GBA', {'hidden': 'SFC'}),
                ('none', 'no SNES, and no NES first', 'A2600', {'tags': ('A2600', 'NES', 'GBA')})):
            print(f'a new card, {says}:')
            cut = how.pop('cut', None)
            env = card(d / name, **how)
            if cut:
                start(d / name, env, True, cut=cut)
                check((d / name / 'ZyperOS/.last').read_text().startswith('SFC\n'), 'POWER keeps the SNES as the place')
            first, _ = start(d / name, env, True)
            check(first == want, f'on {want} ({first})')
            if name in ('hidden', 'none'):
                film = d / (name + '-film')
                env = card(film, **how)
                media(film, 'Videos/A Film.mp4')
                first, _ = start(film, env, True)
                check(first == want, f'{name} with a film: on {want} ({first})')
    print(f'check-starter-home: {len(fails)} FAILED' if fails else 'check-starter-home: ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
