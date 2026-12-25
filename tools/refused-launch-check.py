#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game its core refuses comes back to the shelf with the reason said.

    make check-refused-launch

DSperate refuses every DS game for a firmware.bin that is no dump (0 bytes,
Board #310), and Flycast an Atomiswave game with no awbios.zip in Bios/dc
(Board #323): both went straight back to the shelf with nothing on the screen.
The real host launcher, a card with a game of each and a stand-in Diatom
(tools/fakediatom.py) that plays every game or refuses every one, each game
started by ZYPEROS_AUTOLAUNCH:

- a DS game beside a 0-byte firmware.bin goes to no Diatom, the file named;
- with a good one, or none, it starts;
- an MSX2 game goes to no Diatom while Bios/ has no Machines folder, which
  blueMSX refuses every game without (Board #316), and starts with one;
- a refused game is tried twice and no more;
- a refused Atomiswave game names Bios/dc/awbios.zip when that is not there,
  and is only said not to have started when it is;
- a refused DS game, whose shelf has no set to ask for, the same;
- one of the two, never both: with a pick of the player's in the core's
  settings, the question about them (Board #315's) and no word beside it; a
  missing awbios.zip is named and nothing asked;
- a game that ran says nothing."""
import os
import re
import shutil
import signal
import sqlite3
import subprocess
import tempfile
import time
from contextlib import closing
from pathlib import Path

import fakediatom

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build-native/refused-launch'
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
GAMES = {'NDS': ('Nintendo DS', 'Mario Kart DS (USA).nds'),
         'AW': ('Atomiswave', 'mslug6.zip'),
         'MSX2': ('MSX2', 'Aleste (Japan).rom')}
ASKED = 'before its first frame with'        # the question about the core's settings
SAID = 'launch: said of '                    # a word with no reason in it
NAMED = 'flycast2021 refused the game, and there is no Bios/dc/awbios.zip\n'
fails = []


def check(name, ok, got=None):
    print(('  ok   ' if ok else '  FAIL ') + name + ('' if ok else f'\n         got  {got}'))
    if not ok:
        fails.append(name)


def card(sock):
    if OUT.exists():
        shutil.rmtree(OUT)
    for d in ('root', 'Roms', 'Bios/dc', 'userdata', 'shared/.zyperos', 'flags'):
        (OUT / d).mkdir(parents=True)
    rows = []
    for line in (ROOT / 'config/systems.cfg').read_text().splitlines():
        f = line.split('|')
        if line.startswith('sys|') and f[4] in GAMES:
            rows.append(line)
            folder, game = GAMES[f[4]]
            (OUT / 'Roms' / folder).mkdir(parents=True, exist_ok=True)
            (OUT / 'Roms' / folder / game).write_bytes(b'PK\3\4' + b'\0' * 4096)
        elif line.startswith('firmware|') or (not line.startswith('sys|') and len(f) >= 3 and f[1] in GAMES):
            rows.append(line)
    (OUT / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (OUT / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    fakediatom.install(OUT / 'root')
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(OUT / 'root'),
                        'ZYPEROS_CARD': str(OUT), 'ZYPEROS_ROMS': str(OUT / 'Roms'),
                        'ZYPEROS_USERDATA': str(OUT / 'userdata'), 'ZYPEROS_SHARED': str(OUT / 'shared'),
                        # Its own flags: another run's power-off flag in /tmp
                        # ends the launcher before anything is said
                        'ZYPEROS_FLAG_DIR': str(OUT / 'flags'),
                        'ZYPEROS_WEB': str(OUT), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'),
                        'ZYPEROS_DIATOM_SOCKET': str(sock), 'ZYPEROS_DIATOM_PIDFILE': f'{sock}.pid'}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    return env


def ended():
    """No stand-in left over from the start before"""
    f = OUT / 'root/diatom-lines.txt'
    for pid in re.findall(r'^START (\d+)$', f.read_text(), re.M) if f.exists() else []:
        try:
            os.kill(int(pid), signal.SIGKILL)
        except ProcessLookupError:
            pass


def start(env, tag, refuses=False):
    """ZYPEROS_AUTOLAUNCH on `tag`'s game: how many times a Diatom was sent
    it, and the launcher's log. A question waits for an answer nobody gives
    here, so the launcher is told to stop then, which is one: what comes after
    the question is in the log too"""
    root, sock, log = OUT / 'root', Path(env['ZYPEROS_DIATOM_SOCKET']), OUT / 'launcher.log'
    ended()
    for f in (root / 'diatom-lines.txt', root / 'diatom-args.txt', root / 'diatom-core-refuses', sock):
        f.unlink(missing_ok=True)
    if refuses:
        (root / 'diatom-core-refuses').touch()
    with open(log, 'w') as f:
        p = subprocess.Popen([str(BIN)], cwd=ROOT, stdout=f, stderr=subprocess.STDOUT,
                             env=env | {'ZYPEROS_AUTOLAUNCH': f'{tag}\t{GAMES[tag][1]}'})
        end = time.time() + 40
        while time.time() < end and p.poll() is None and ASKED not in log.read_text(errors='replace'):
            time.sleep(0.05)
        if p.poll() is None:
            p.terminate()
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
    ended()
    f = root / 'diatom-lines.txt'
    n = sum(ln.startswith('RUN\t') for ln in f.read_text().splitlines()) if f.exists() else 0
    return n, log.read_text(errors='replace')


def quiet(log):
    """Nothing said and nothing asked: the game ran"""
    return 'refused' not in log and SAID not in log and ASKED not in log


def pick(tag, on):
    """A pick of the player's in `tag`'s core settings, or none"""
    with closing(sqlite3.connect(OUT / 'shared/.zyperos/library.db')) as d, d:
        d.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
        d.execute("DELETE FROM settings WHERE key LIKE 'coreopt%'")
        if on:
            d.execute('INSERT INTO settings(key, value) VALUES(?, ?)', (f'coreopt.{tag}.check_option', 'on'))


if not BIN.exists():
    print(f'check-refused-launch: no {BIN} (make native)')
    raise SystemExit(1)
tmp = tempfile.mkdtemp(prefix='zrl', dir='/tmp')     # a socket's path is 104 characters at most
try:
    env = card(Path(tmp) / 'd.sock')
    bios = OUT / 'Bios'
    (bios / 'firmware.bin').write_bytes(b'')
    n, log = start(env, 'NDS')
    check('a DS game beside a 0-byte firmware.bin goes to no Diatom', n == 0, n)
    check('and the file is named', 'refused: Bios/firmware.bin is 0 bytes' in log, log[-600:])
    (bios / 'firmware.bin').write_bytes(b'\0' * 262144)
    n, log = start(env, 'NDS')
    check('with a 256 KB one it starts', n == 1 and quiet(log), (n, log[-600:]))
    (bios / 'firmware.bin').unlink()
    n, log = start(env, 'NDS')
    check('and with none', n == 1 and quiet(log), (n, log[-600:]))
    n, log = start(env, 'MSX2')
    check('an MSX2 game with no Bios/Machines goes to no Diatom, the folder named',
          n == 0 and 'refused: Bios/Machines/ is not on the card\n' in log, (n, log[-600:]))
    (bios / 'Machines').mkdir()
    n, log = start(env, 'MSX2')
    check('and with it, it starts', n == 1 and quiet(log), (n, log[-600:]))

    n, log = start(env, 'NDS', refuses=True)
    check('a DS game the core refuses: tried twice, then said not to have started, once, and nothing asked',
          n == 2 and log.count(SAID) == 1 and ASKED not in log, (n, log[-900:]))
    n, log = start(env, 'AW', refuses=True)
    check('a refused Atomiswave game asks for Bios/dc/awbios.zip, and nothing else is said',
          n == 2 and NAMED in log and SAID not in log and ASKED not in log, (n, log[-900:]))
    (bios / 'awbios.zip').write_bytes(b'PK')
    n, log = start(env, 'AW', refuses=True)
    check('loose in Bios/ is not where the core looks', NAMED in log, log[-900:])
    pick('AW', True)
    n, log = start(env, 'AW', refuses=True)
    check('with a pick in its core settings too: the file named, and nothing asked',
          NAMED in log and SAID not in log and ASKED not in log, (n, log[-900:]))
    pick('AW', False)
    (bios / 'dc/awbios.zip').write_bytes(b'PK')
    n, log = start(env, 'AW', refuses=True)
    check('with the file there, it is not asked for: only said not to have started',
          n == 2 and 'there is no Bios/' not in log and log.count(SAID) == 1, (n, log[-900:]))
    n, log = start(env, 'AW')
    check('a game that ran says nothing', n == 1 and quiet(log), (n, log[-600:]))
    pick('NDS', True)
    n, log = start(env, 'NDS', refuses=True)
    check('refused with a pick in its core settings: the question, and no word beside it',
          n == 2 and log.count(ASKED) == 1 and SAID not in log, (n, log[-900:]))
finally:
    ended()
    shutil.rmtree(tmp, ignore_errors=True)
if fails:
    print(f'check-refused-launch: {len(fails)} FAILED')
    raise SystemExit(1)
print('check-refused-launch: ok')
