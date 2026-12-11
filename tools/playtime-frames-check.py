#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-playtime-frames: MENU > Play Time draws its frames from what it
worked out once, at the memory's full clock (src/stats_screen.c,
src/menu_runner.c).

On my Pixel 2 a held key on Play Time drew 55 to 57 frames a second, 53 to
55 on a canvas 1024 tall (2026-12-11). Two causes, both of the page's own
loop, which draws every frame: A on its row, after MENU sat still for 2 s,
opened it with the DDR at the slow 328 MHz the still menu had asked for,
which nothing on the page ever raised (MENU's loop acted on A before it
raised the memory, as it only did so once it drew); and each row on screen
looked its game's name up in the library database again on every frame,
two statements a row, 1.0 to 1.5 ms of every frame.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the Pixel 2, on the README's demonstration card with 16 games
played, one of them with a downloaded name and one renamed by the player:
  - MENU's Games tab, the cursor on Play Time and left there until the
    launcher asks for the memory's slow clock (desk's `state`, ram_slow),
    then A, until an A is read at that clock (ram_slow_pressed: no frame
    of the still menu came between, as on the handheld, where its frames
    are short): the page is up and the memory at its full clock;
  - on the page, frames drawn with nothing pressed read fewer pages of the
    library than there are frames (desk's `stats`, lib_reads: main read 13
    a frame), and once Down and Up held have been over the whole list, over
    it again does too: each row's name is made once, as the row first shows;
    what is left is the launcher's own reads by the clock (a setting now and
    then), which a busy runner's slow frames can catch;
  - the names are the shelf's: the downloaded one, the player's own, and a
    file's name less its brackets.
Every wait is for an event (tools/deskwalk.py): the home at rest (its art
in, the menu music's pop-up gone), the panel a key lands on, the cursor
there, the memory's clock asked for, or frames drawn.

    python3 tools/playtime-frames-check.py          (make check-playtime-frames, after make native)
    python3 tools/playtime-frames-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAMES = 16
SCRAPED = ('NES', 'Kart Racer 1 (USA).nes', 'Kart Racer Deluxe')
RENAMED = ('SNES', 'Space Fighter 1 (USA) (Rev 1).sfc', 'My Space Game')
BARE = 'Dragon Saga 1'          # 'Dragon Saga 1 (USA).nes': no name but its file's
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


dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
NAMES = ['Kart Racer', 'Space Fighter', 'Dragon Saga', 'Puzzle Tower', 'Ninja Run']


def card(desk, base, binary):
    """The demonstration card and 16 games played, most played first, each a
    day apart; a downloaded name for one and the player's own for another"""
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    rs.demo_card(base, None, {'artwork': {}})
    desk.card_sounds(base)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=desk.card_env(base, None), check=True,
                   stdout=subprocess.DEVNULL)
    games = []
    for i in range(GAMES):
        folder, ext = ('NES', 'nes') if i % 2 == 0 else ('SNES', 'sfc')
        name = NAMES[i // 2 % len(NAMES)] + f' {i // 10 + 1} (USA)' + (' (Rev 1)' if i % 4 == 3 else '')
        (base / 'Roms' / folder).mkdir(parents=True, exist_ok=True)
        (base / 'Roms' / folder / f'{name}.{ext}').write_text('game\n')
        games.append((folder, f'{name}.{ext}'))
    tags = {}
    for line in (ROOT / 'config/systems.cfg').read_text().splitlines():
        f = line.split('|')
        if line.startswith('sys|'):
            tags[f[2]] = f[4]
    now = int(time.time())
    with closing(sqlite3.connect(base / 'shared/.zyperos/library.db')) as db, db:
        db.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
        for n, (folder, file) in enumerate(games):
            start = now - 86400 * (n + 1)
            db.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)',
                       (f'sess.{start}.{start % 100000}.{tags[folder]}\t{file}', f'{60 * (GAMES - n)}\tquit'))
        db.execute("INSERT OR REPLACE INTO games(folder, file, title) VALUES (?, ?, ?)", SCRAPED)
        db.execute("INSERT OR REPLACE INTO user_titles(folder, file, title) VALUES (?, ?, ?)", RENAMED)
    return len(games)


def walk(binary, desk, tmp, base, played):
    sock = tmp / 'desk.sock'
    flags = tmp / 'flags'
    flags.mkdir()
    env = desk.card_env(base, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'
    with open(logp, 'w') as log:
        proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, cwd=ROOT,
                                stdout=log, stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, logp)
    try:
        if not w.up('systems'):
            check(False, 'the launcher is up on the home')
            return
        # The panel alone in the window, not the handheld drawn round it: a
        # still menu asks for the slow clock on the passes it does not draw,
        # and on a busy runner a frame that draws the handheld too lasts
        # past the next step of Zyper's breath, so every pass drew
        dw.ask(sock, 'frame 0')
        # The menu music's song pop-up keeps every screen busy while it is up
        # (pace_busy), so the memory stays at full under it: it goes first
        if not dw.until(lambda: w.state().get('songpop') is False and w.state().get('art') is True):
            check(False, f'the home at rest, its art in and the song pop-up gone ({w.state()})')
            return
        w.step('menu')
        for _ in range(8):
            if w.at('Games'):
                break
            w.step('r1', then=lambda: w.state().get('screen'))
        if not (w.at('Games') and w.to('down', 'Play Time', 'Games')):
            check(False, f'MENU\'s Games tab, the cursor on Play Time ({w.state()})')
            return

        # A still menu draws now and then (Zyper's breath, the heartbeat),
        # and each frame it draws asks for the full clock until the next
        # pass: A is read at the slow clock only when no frame came between.
        # So A until it is (desk's ram_slow_pressed), which decides it
        for i in range(12):
            if not dw.until(lambda: w.state().get('ram_slow') is True, dw.CEILING * 2):
                check(False, 'MENU still on Play Time asks for the memory\'s slow clock')
                return
            if not w.step('a', 'Play Time'):
                check(False, f'A opens Play Time ({w.state()})')
                return
            st = w.state()
            if st.get('ram_slow_pressed') is True:
                check(st.get('ram_slow') is False, f'A read at the slow clock (try {i + 1}) opens Play Time at the '
                                                   f'memory\'s full clock (ram_slow {st.get("ram_slow")})')
                break
            if not w.step('b', 'Games', 'Play Time'):
                check(False, f'B goes back to MENU on Play Time ({w.state()})')
                return
        else:
            check(False, 'A read at the memory\'s slow clock in 12 tries')
            return

        def reads():
            """The library's pages read so far, and the frames drawn"""
            st = dw.ask(sock, 'stats')
            return st.get('lib_reads', -1), st.get('frames', 0)

        # Fewer pages read than frames drawn: a lookup a frame reads several
        # pages every frame (main read 13 a frame with 3 rows), while the
        # launcher's own reads now and then (a setting, 3 pages) come by
        # the clock, and a busy runner's slow frames let one fall inside.
        # A frame is slow there (software drawing): the ceiling is for one
        # that never comes
        r0, f0 = reads()
        dw.ask(sock, 'wait-frames 20', timeout=dw.CEILING * 2)
        r1, f1 = reads()
        check(r0 >= 0 and r1 - r0 < f1 - f0, f'Play Time with nothing pressed reads fewer pages of the library '
                                             f'than it draws frames ({r1 - r0} in {f1 - f0})')

        def hold(key, cursor):
            """`key` held until the cursor is on row `cursor` (a held key
            stops at the list's end), a step a pass however slow the runner"""
            dw.ask(sock, f'press {key}')
            got = dw.until(lambda: w.state().get('cursor') == cursor, dw.CEILING * 4)
            dw.ask(sock, f'release {key}')
            return got and dw.until(lambda: w.state().get('cursor') == cursor and not w.state().get('held'))

        last = played - 1
        if not (hold('down', last) and hold('up', 0)):
            check(False, f'Down held goes to the list\'s last row and Up back to its first ({w.state()})')
            return
        r2, f2 = reads()
        if not (hold('down', last) and hold('up', 0)):
            check(False, f'and once more ({w.state()})')
            return
        r3, f3 = reads()
        check(r3 - r2 < f3 - f2, f'once each row has been on screen, Down and Up held over the {played} rows again '
                                 f'read fewer pages than frames ({r3 - r2} in {f3 - f2}; the first time over them '
                                 f'{r2 - r1})')
        drawn = w.drawn()
        for name, what in ((SCRAPED[2], 'its downloaded name'), (RENAMED[2], 'the name the player gave it'),
                           (BARE, 'its file\'s name less the brackets')):
            check(name in drawn, f'a game by {what}: "{name}"')
        dw.ask(sock, 'quit')
        proc.wait(timeout=dw.CEILING)
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(f'check-playtime-frames: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-playtime-'))
    try:
        base = tmp / 'card'
        played = card(desk, base, binary)
        print(f'MENU > Play Time, {played} games played, as the Pixel 2:')
        walk(binary, desk, tmp, base, played)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-playtime-frames: {len(fails)} failed (the launcher\'s log in {tmp})')
        return 1
    print('ok: Play Time opens at the memory\'s full clock, and its frames read no names from the library: '
          'each row\'s name made once')
    return 0


if __name__ == '__main__':
    sys.exit(main())
