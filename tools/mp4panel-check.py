#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-mp4-panel: MENU inside a song's Details closes the Details alone,
and the next X opens them again (DESIGN.md 11.92). The real launcher in desk
mode's dummy window, as check-music-pages runs it, on the README's media card
against check-pico8-mp4's stand-in daemon.

MENU in a panel leaves the word that every screen is closing. A song's
Details, a playlist's and the Lock panel are panels of MP4's own over its
screens, and that word stood after them: every later panel of MP4 closed the
moment it opened, until MP4's menu or MP4's end took it back.

The walk opens an album's page, presses X on a song (the Details open),
MENU (they close, the page is in front again), and X again: the Details must
be open. Then B and MENU: MP4's menu must open too, on the page.

Every wait is for an event, never a time: what the desk's `state` says is in
front (the panel or the page by its heading, and the row under the cursor).
build-native/zyperos must be built (make native)."""
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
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


quit_check = module('mp4quit_check', ROOT / 'tools/mp4quit-check.py')
walk = quit_check.walk
CEILING = walk.CEILING


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zypn-m-{os.getpid()}.sock'
    dsock = short / f'zypn-d-{os.getpid()}.sock'
    cdir = short / f'zypn-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    flags = tmp / 'flags'
    flags.mkdir(exist_ok=True)
    daemon = quit_check.Daemon(str(msock), str(card / 'Music/none.mp3'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'

    def front():
        s = w.state()
        return s.get('screen', ''), s.get('focus', '')

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        print(f'    in front: {w.state()}')
        return False

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        w = walk.Walk(dsock, p, logp)
        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and dsock.exists() and
                  waited(lambda: 'Open games' in w.drawn(), 'the home drawn'))
            if ok:
                w.press('select')
                ok = waited(lambda: 'MP4 / Library' in w.drawn(), 'SELECT: MP4 opens on its Library')
            if ok:
                w.press('down')        # no song plays: Playlists, then Artists
                ok = waited(lambda: front()[1] == 'Artists', 'DOWN: Artists')
            if ok:
                w.press('a')
                ok = waited(lambda: 'Music / Artists' in w.drawn(), 'A on Artists: the artists')
            if ok:
                w.press('a')
                ok = waited(lambda: 'All Songs' in w.drawn(), 'A on an artist: its page, All Songs first')
            if ok:
                # All Songs, then its albums by name: First Light. The album's
                # first song has its name too, so the page is known by its
                # heading: read by the name alone, the artist's page was taken
                # for the album's when the launcher drew late
                w.press('down')
                ok = waited(lambda: front()[1] == 'First Light', 'DOWN: First Light')
            if ok:
                artist = front()[0]
                w.press('a')
                ok = waited(lambda: front()[0] not in ('', artist) and front()[1] == 'First Light', 'A on its first album: the album\'s page, on its first song')
            check(ok, 'an album\'s page is in front, the cursor on a song')
            page = front()

            def panel_open():
                # A panel of rows over the page: another heading or another row than the song
                return front() != page and front()[1] != ''

            if ok:
                w.press('x')
                ok = waited(panel_open, 'X on the song: its Details')
            details = front()
            check(ok, 'X on a song opens its Details')
            if ok:
                w.press('menu')
                ok = waited(lambda: front() == page, 'MENU in the Details: the page again')
            check(ok, 'MENU in the Details closes them, and the page under them is in front')
            if ok:
                w.press('x')
                ok = waited(lambda: front() == details, 'X again: the Details again')
            check(ok, 'X after that opens the Details again, and they stay open')
            if ok:
                w.press('b')
                ok = waited(lambda: front() == page, 'B: the page again')
            if ok:
                w.press('menu')
                ok = waited(lambda: front() != page and front() != details and front()[1] != '', 'MENU on the page: MP4\'s menu')
            check(ok, 'and MENU on the page opens MP4\'s menu')
            walk.ask(dsock, 'quit')
            p.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError) as e:
            check(False, f'the launcher answered its socket ({e})')
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            daemon.close()
            if dsock.exists():
                dsock.unlink()
            shutil.rmtree(cdir, ignore_errors=True)


def main():
    if not BINARY.is_file():
        print('check-mp4-panel: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-mp4panel-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-mp4-panel: {len(fails)} failed (the log in {tmp})')
        return 1
    print('check-mp4-panel: MENU in a song\'s Details closes them alone, and X opens them again')
    return 0


if __name__ == '__main__':
    sys.exit(main())
