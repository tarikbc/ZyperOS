#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-shelffolders: one shelf with the games of every folder its system
has on the card (src/library.h, "The folders of one shelf"), on the real
launcher (build-native/zyperos, make native), headless.

A card from Knulli has Arcade's games in Roms/cps1, Roms/cps2 and Roms/cps3,
all EmulationStation names of the one system (config/systems.cfg's es line).
The shelf read only the one with the most games, and the other two's were
nowhere (the Board's 333). On a scratch card with those three folders and an
empty Roms/Arcade:

1. a start with no saved library: every folder's games on the shelf, a set
   that is in two of them once, and the log says what it left out;
2. a start from the saved library: the same shelf at once, and the card as
   the shelves show it;
3. a game put in cps1 while it was off: the check after the start sees that
   folder changed, and the cursor stays on its game, which is in cps1 too;
4. cps2 gone from the card: its games go;
5. a game of cps1 started (px2-open's command): Diatom is given Roms/cps1's
   file, and its save state's folder is cps1's, as when cps1 was the shelf's
   own; with an auto state there it goes on from it, and px2-open --fresh
   starts it from its beginning;
6. Delete Game on it: its file, cover, state and details in cps1 go, and
   what the same name has in another folder stays;
7. the copy on the shelf of a set in two folders deleted: the other one is
   listed in its place;
8. a set in two folders with a save state in the one that comes later: that
   one is the shelf's, from the card and from the saved library alike;
9. a card with one folder a system: the log says nothing new, and the saved
   library is the file it always was.

Every wait is for a line of the launcher's log or a file. --binary runs
another launcher, to show this check fails there."""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import shutil
import socket
import sqlite3
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

import fakediatom
import scratch

ROOT = Path(__file__).resolve().parents[1]
CPS = {'cps1': ['ffight', 'sf2', 'pang'],
       'cps2': ['ssf2t', 'PANG', 'xmcota'],
       'cps3': ['jojo', 'redearth', 'sfiii3', 'warzard', 'sfiii2']}
# an empty zip archive: the launcher starts no file shorter than one
GAME = b'PK\x05\x06' + bytes(18) + b'game'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}', flush=True)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


desk = module('desk', ROOT / 'tools/desk')


def env_of(card):
    # Memory comes filled, not as it happens to be: a field nobody set is a
    # wrong answer every time (macOS's malloc, which wants both, and glibc's)
    return dict(desk.card_env(card, None), ZYPEROS_HEADLESS='1', SDL_VIDEODRIVER='dummy',
                SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software',
                MallocScribble='1', MallocPreScribble='1', MALLOC_PERTURB_='85')


def until(ok):
    """True as soon as ok() says so; False at a ceiling far beyond a busy
    machine's answer"""
    end = time.monotonic() + 30
    while not ok():
        if time.monotonic() > end:
            return False
        time.sleep(0.02)
    return True


class Start:
    """One start of the launcher on the card, up to its read of the card"""

    def __init__(self, binary, card, tmp, name):
        # a socket's path is short: not in the scratch folder
        self.ctl = Path(scratch.folder('zysf-'))
        flags = tmp / f'{name}-flags'
        flags.mkdir(exist_ok=True)
        env = dict(env_of(card), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(self.ctl),
                   ZYPEROS_DIATOM_SOCKET=str(self.ctl / 'd.sock'), ZYPEROS_DIATOM_PIDFILE=str(self.ctl / 'd.pid'))
        self.logp = tmp / f'{name}.log'
        self.out = open(self.logp, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, cwd=ROOT,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.up = until(lambda: self.checked() or self.proc.poll() is not None) and self.proc.poll() is None

    def log(self):
        return self.logp.read_text(errors='replace')

    def checked(self):
        """The read after the start is over, and what it changed is on the
        shelves"""
        return re.search(r'^saved library: (the card is as the shelves show it|\d+ new games?, .*\n(.*\n)*?'
                         r'saved library: still on )', self.log(), re.M)

    def games(self, folder):
        """The shelf's games, from its scan lines, one a build"""
        return [int(n) for n in re.findall(rf'^scan: {folder} +(\d+) games?(?:, .*)?$', self.log(), re.M)]

    def has(self, text):
        return text in self.log()

    def open(self, path, more=''):
        """px2-open's command (src/ctl.h): the game started as A on it does"""
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(30)
        s.connect(str(self.ctl / 'ctl.sock'))
        s.sendall(f'open\tpath={path}{more}\n'.encode())
        try:
            return s.recv(1400).decode(errors='replace').strip()
        except OSError as e:
            return str(e)
        finally:
            s.close()

    def end(self):
        if self.proc.poll() is None:
            self.proc.terminate()
        try:
            self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        shutil.rmtree(self.ctl, ignore_errors=True)


def card_of(binary, card, folders):
    shutil.rmtree(card, ignore_errors=True)
    for d in ('ZyperOS', 'userdata', 'shared', 'web'):
        (card / d).mkdir(parents=True)
    shutil.copy(ROOT / 'config/systems.cfg', card / 'ZyperOS/systems.cfg')
    for folder, names in folders.items():
        (card / 'Roms' / folder).mkdir(parents=True)
        for n in names:
            (card / 'Roms' / folder / n).write_bytes(GAME)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env_of(card), cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def walk(binary, card, tmp, name, body):
    s = Start(binary, card, tmp, name)
    try:
        if check(s.up, 'the launcher up and the card read'):
            body(s)
    finally:
        s.end()


def three_folders(binary, card, tmp):
    card_of(binary, card, {'Arcade': [], 'NES': ['Contra.nes'],
                           **{f: [g + '.zip' for g in v] for f, v in CPS.items()}})
    print('a start that reads the card: cps1, cps2 and cps3 on one shelf')

    def first(s):
        check(s.games('cps3') == [10], f'10 games on the shelf of cps3, the one with the most ({s.games("cps3")})')
        check(s.has('reads Roms/cps1 too (3 games)') and s.has('reads Roms/cps2 too (3 games)'),
              'the log names the other two')
        check(s.has('left out 1 of Roms/cps2: on the shelf from a folder before it') and
              not s.has('left out 1 of Roms/cps1'), 'the set in two folders is left out of the later one, and said')
    walk(binary, card, tmp, '1-first', first)

    print('a start from the saved library')

    def second(s):
        check(s.games('cps3') == [10], f'the 10 at once ({s.games("cps3")})')
        check(s.has('saved library: the card is as the shelves show it'), 'and the card is as they show it')
    walk(binary, card, tmp, '2-saved', second)

    print('a game put in cps1 while it was off')
    (card / 'Roms/cps1/strider.zip').write_bytes(GAME)
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')

    def third(s):
        check(s.has('saved library: the card changed (cps1)'), 'the check sees cps1 changed')
        check(s.games('cps3') == [10, 11], f'and the shelf has it ({s.games("cps3")})')
        check(s.has('saved library: still on ARCADE, sf2.zip'), "the cursor stays on cps1's game")
    walk(binary, card, tmp, '3-added', third)

    print('cps2 taken off the card')
    shutil.rmtree(card / 'Roms/cps2')

    def fourth(s):
        check(s.has('saved library: the card changed (cps2)'), 'the check sees it gone')
        check(s.games('cps3') == [11, 9], f'its two games go ({s.games("cps3")})')
    walk(binary, card, tmp, '4-gone', fourth)


def one_game(binary, card, tmp):
    print("a game of cps1, played: Diatom's own words")
    # A stand-in the launcher starts itself: RUN's keys and values, one a line
    argv = fakediatom.install(card / 'ZyperOS').with_name('diatom-args.txt')
    (card / 'ZyperOS/cores').mkdir(exist_ok=True)
    for c in ('fbneo', 'fbalpha2012'):
        (card / f'ZyperOS/cores/{c}_libretro.so').write_bytes(b'')
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')

    def played(s):
        said = s.open(card / 'Roms/cps1/sf2.zip')
        ok = until(lambda: argv.is_file() and 'sf2.zip' in argv.read_text())
        check(ok, f'Diatom is started with it ({said})')
        words = argv.read_text().splitlines() if argv.is_file() else []
        check(str(card / 'Roms/cps1/sf2.zip') in words, "on Roms/cps1's file")
        state = [w for w in words if w.endswith('.state')]
        check(bool(state) and all('/.zyperos/cps1/' in w for w in state), f"its state in cps1's folder ({state[:1]})")
    walk(binary, card, tmp, '5-play', played)

    # With an auto state: it goes on from there, but for --fresh
    auto = Path(fakediatom.games(card / 'ZyperOS')[-1]['--exit_state'])
    auto.parent.mkdir(parents=True, exist_ok=True)
    auto.write_text('x')
    for name, more, resume in (('5-goes-on', '', str(auto)), ('5-fresh', '\tfresh=1', '')):
        def again(s):
            n = len(fakediatom.games(card / 'ZyperOS'))
            said = s.open(card / 'Roms/cps1/sf2.zip', more)
            ok = until(lambda: len(fakediatom.games(card / 'ZyperOS')) > n)
            got = fakediatom.games(card / 'ZyperOS')[-1].get('--resume', '') if ok else said
            check(ok and got == resume, f'px2-open{" --fresh" if more else ""}: '
                  f'{"from its beginning" if more else "on from its auto state"} ({got!r})')
        walk(binary, card, tmp, name, again)

    print('Delete Game on it')
    for rel in ('Roms/cps1/.media/sf2.png', 'Roms/cps3/.media/sf2.png', 'shared/.zyperos/cps1/sf2.zip.auto.state',
                'shared/.zyperos/cps3/sf2.zip.auto.state'):
        (card / rel).parent.mkdir(parents=True, exist_ok=True)
        (card / rel).write_text('x')
    lib = sqlite3.connect(card / 'shared/.zyperos/library.db')
    with lib:
        for folder in ('cps1', 'cps3'):
            lib.execute('INSERT OR REPLACE INTO games(folder, file, title) VALUES (?, ?, ?)',
                        (folder, 'sf2.zip', 'Street Fighter II'))
    lib.close()
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')
    r = subprocess.run([str(binary), '--shot', str(tmp / 'deleted.png'), '--screen', 'games', '--delete-now'],
                       env=env_of(card), cwd=ROOT, capture_output=True, text=True)
    (tmp / '6-delete.log').write_text(r.stderr)
    check('delete: deleted.' in r.stderr, 'it is deleted')
    check(not (card / 'Roms/cps1/sf2.zip').exists() and not (card / 'Roms/cps1/.media/sf2.png').exists() and
          not (card / 'shared/.zyperos/cps1/sf2.zip.auto.state').exists(), 'its file, its cover and its state go')
    check((card / 'Roms/cps3/.media/sf2.png').exists() and
          (card / 'shared/.zyperos/cps3/sf2.zip.auto.state').exists(), "cps3's of the same name stay")
    lib = sqlite3.connect(card / 'shared/.zyperos/library.db')
    rows = [f for (f,) in lib.execute("SELECT folder FROM games WHERE file = 'sf2.zip'")]
    lib.close()
    check(rows == ['cps3'], f"and its details, cps1's alone ({rows})")


def twice(binary, card, tmp):
    print('a set in two folders, the one on the shelf deleted')
    (card / 'Roms/cps2').mkdir(exist_ok=True)
    (card / 'Roms/cps2/pang.zip').write_bytes(GAME)
    (card / 'ZyperOS/.last').write_text('ARCADE\npang.zip\n')
    r = subprocess.run([str(binary), '--shot', str(tmp / 'twice.png'), '--screen', 'games', '--delete-now'],
                       env=env_of(card), cwd=ROOT, capture_output=True, text=True)
    (tmp / '7-twice.log').write_text(r.stderr)
    check('delete: deleted.' in r.stderr and not (card / 'Roms/cps1/pang.zip').exists() and
          (card / 'Roms/cps2/pang.zip').exists(), "cps1's goes, cps2's stays")
    n = len(list((card / 'Roms').glob('cps[123]/*.zip')))

    def back(s):
        check(s.has('reads Roms/cps2 too (1 game)') or s.has('the card changed (cps2)'), 'the read finds it')
        check(s.games('cps3')[-1:] == [n], f'and it is on the shelf ({s.games("cps3")}, {n} on the card)')
    walk(binary, card, tmp, '8-twice', back)


def played_copy(binary, card, tmp):
    print('a set in two folders, played from the one with fewer games')
    card_of(binary, card, {'cps1': ['ffight.zip', 'sf2.zip'], 'cps2': ['ssf2t.zip', 'sf2.zip', 'xmcota.zip']})
    state = card / 'shared/.zyperos/cps1/sf2.zip.auto.state'
    state.parent.mkdir(parents=True)
    state.write_bytes(b'state')

    def first(s):
        check(s.has("left out 1 of Roms/cps2: a save of it is another folder's") and s.games('cps2') == [4],
              f"cps1's copy, with its state, is the one listed ({s.games('cps2')})")
    walk(binary, card, tmp, '11-played', first)

    def second(s):
        check(s.has('saved library: the card is as the shelves show it') and s.games('cps2') == [4],
              'and from the saved library, the card as they show it')
    walk(binary, card, tmp, '12-played-saved', second)
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')
    r = subprocess.run([str(binary), '--shot', str(tmp / 'played.png'), '--screen', 'games', '--delete-now'],
                       env=env_of(card), cwd=ROOT, capture_output=True, text=True)
    (tmp / '13-played-delete.log').write_text(r.stderr)
    check('delete: deleted.' in r.stderr and not (card / 'Roms/cps1/sf2.zip').exists() and not state.exists() and
          (card / 'Roms/cps2/sf2.zip').exists(), "Delete Game on it takes cps1's, with its state")

    def third(s):
        check(s.games('cps2')[-1:] == [4] and not s.has('a save of it is'), "and cps2's is listed then")
    walk(binary, card, tmp, '14-played-back', third)


def shots(binary, card, tmp):
    print('Screenshots: two of the folders\', one of a game that is gone, OpenBOR\'s own and the launcher\'s')
    card_of(binary, card, {'cps1': ['sf2.zip', 'ffight.zip', 'pang.zip'], 'cps2': ['ssf2t.zip'],
                           'OpenBOR': ['Streets Demo.pak']})
    newest = ['Screenshots/cps1/sf2 2026-11-20 09.12.45.png', 'Screenshots/cps2/ssf2t 2026-11-20 09.12.44.png',
              'Screenshots/cps2/xmcota 2026-11-20 09.12.43.png', 'Screenshots/ZyperOS/ZyperOS 2026-11-20 09.12.42.png',
              'Saves/openbor/ScreenShots/Streets Demo - 0000.png', 'Saves/openbor/ScreenShots/Gone Mod - 0000.png']
    for k, f in enumerate(newest):
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(b'x')
        if 'openbor' in f:      # its time is its file's
            # in the launcher's zone (src/db.c's timezone), not this computer's
            t = datetime(2026, 11, 20, 9, 12, 45 - k, tzinfo=ZoneInfo('America/New_York')).timestamp()
            os.utime(card / f, (t, t))
    subprocess.run([str(binary), '--set', 'startup_system=Screenshots'], env=env_of(card), cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    r = subprocess.run([str(binary), '--shot', str(tmp / 'shots.png'), '--screen', 'games', '--shelf-press',
                        ','.join(['a'] + ['right'] * (len(newest) - 1))],
                       env=env_of(card), cwd=ROOT, capture_output=True, text=True)
    (tmp / '10-shots.log').write_text(r.stderr)
    seen = re.findall(r'^shelf-press: \w+ -> top \[(.*?)\] \d+/(\d+)', r.stderr, re.M)
    check(r.returncode == 0, f'the shelf is built ({r.returncode})')
    check([f for f, _ in seen] == newest and {n for _, n in seen} == {str(len(newest))},
          f'each by its own folder, the newest first ({seen})')


def one_folder(binary, card, tmp):
    print('a card with one folder a system')
    card_of(binary, card, {'NES': ['Contra.nes', 'Kirby.nes'], 'cps2': ['ssf2t.zip', 'xmcota.zip']})

    def body(s):
        check(s.games('cps2') == [2] and s.games('NES') == [2], 'its shelves')
        check(s.has('reads Roms/cps2 (2 games): Roms/Arcade has none') and ' too' not in ''.join(
              x for x in s.log().splitlines() if x.startswith('scan: ')), 'the log says what it always did')
    walk(binary, card, tmp, '9-one', body)
    text = (card / 'userdata/saved-library').read_text().splitlines()
    check([x.split('\t')[1] for x in text if x.startswith('shelf\t') and x.split('\t')[-1] in CPS] == ['2'] and
          sum(x.startswith('game\t') for x in text) == 4, 'and the saved library has its one listing')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    ap.add_argument('--keep', help='keep the card and logs in this folder')
    args = ap.parse_args()
    if subprocess.run(['pkg-config', '--exists', 'sdl2', 'SDL2_image', 'SDL2_ttf']).returncode != 0:
        print('skipped: no SDL2 here to build the launcher with')
        return 0
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(f'FAIL no {binary}: make native first')
        return 1
    tmp = Path(args.keep).resolve() if args.keep else Path(scratch.folder('shelffolders-'))
    tmp.mkdir(parents=True, exist_ok=True)
    card = tmp / 'card'
    try:
        three_folders(binary, card, tmp)
        one_game(binary, card, tmp)
        twice(binary, card, tmp)
        played_copy(binary, card, tmp)
        shots(binary, card, tmp)
        one_folder(binary, card, tmp)
    finally:
        if not args.keep and not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f"\n{len(fails)} FAILED (the launcher's logs: {tmp})")
        return 1
    print("\nok: one shelf has the games of every folder its system has on the card, each kept by its own")
    return 0


if __name__ == '__main__':
    sys.exit(main())
