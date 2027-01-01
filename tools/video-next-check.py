#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-video-next: where the next episode begins, and a video that does not
play (DESIGN.md 11.93), on the real launcher in desk mode's dummy window
against check-pico8-mp4's stand-in daemon, as check-video-pages runs it.

A show of four episodes: the second was left at 1:40, the third has a place
past its end (a longer file had its name), and the fourth does not open. A on
the fourth says so and is the show's page again, its place kept and nothing
marked watched. With the first playing and its controls gone, the volume and
brightness keys bring their bar alone, and Left brings the controls. At the
first's end the second comes by itself, from 1:40, and says so. MENU in its
Episodes closes them alone, and Down opens them again. R1 to the third, whose
place is no last minute, marks nothing. R1 to the fourth stops there and says
so: no other episode is started in its place.

Every wait is for an event, never a time. build-native/zyperos must be built
(make native)."""
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from contextlib import closing
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
SHOW = 'Videos/Night Ferry/'
ONE, TWO, THREE, FOUR = (SHOW + f'Night Ferry - S01E0{n}.mp4' for n in (
    '1 - Low Tide', '2 - The Rope Locker', '3 - Harbor Watch', '4 - The Lamp Room'))
fails = []
# On the Pixel 2's 640x480, with the controls away and nothing else up: the
# level bar's rows, over the picture, and the controls' own, under it
BAR, KEYS = (14, 54), (440, 480)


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
FOOT = quit_check.FOOT


class Daemon(quit_check.Daemon):
    """The stand-in, whose files are videos, but the fourth, which does not
    open: the daemon's word for that is ERROR, and then that it is stopped"""

    def send(self, line):
        super().send(line.replace('\tvideo=0x0', '\tvideo=640x360\tsound=1') if line.startswith('META') else line)

    def command(self, line):
        if line.startswith('PLAY\t') and FOUR in line:
            with self.lock:
                self.got.append(line)
                self.state = 'stopped'
                self.send('ERROR\twhy=Invalid data found when processing input')
                self.send(f'STATE\tstate=stopped\tpath={line.split("path=")[1].split(chr(9))[0]}')
            return
        super().command(line)


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zyvn-m-{os.getpid()}.sock'
    dsock = short / f'zyvn-d-{os.getpid()}.sock'
    cdir = short / f'zyvn-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    (tmp / 'flags').mkdir(exist_ok=True)
    daemon = Daemon(str(msock), str(card / 'Videos/none.mp4'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'

    def log():
        return logp.read_text(errors='replace')

    def drawn(text):
        return text in walk.drawn_lines(log()) or f'slides data: {text}\n' in log()

    def on_screen(tag):
        seen = []

        def ok():
            path = tmp / f'{tag}.png'
            walk.ask(dsock, f'shot {path}')
            seen.append(quit_check.rows(path, *FOOT))
            return any(seen[-1]) and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-30:] + [l for l in list(daemon.got) if l.startswith('PLAY')]))
        return False

    def key(k):
        """One key, and the frame it makes: two that a busy computer's
        launcher reads in one pass are lost where a menu opens or closes on
        the first, which takes back what was pressed. Let go before the
        wait: held through a slow frame it would repeat"""
        walk.ask(dsock, f'press {k}')
        walk.ask(dsock, f'release {k}')
        walk.ask(dsock, 'wait-frames 1', timeout=CEILING)

    def taken():
        """what the daemon has said so far is read: the launcher answers its
        socket once a pass of its loop, which polls MP4"""
        for _ in range(3):
            walk.ask(dsock, 'state')

    def row(name):
        with closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True, timeout=5)) as db:
            r = db.execute('SELECT value FROM settings WHERE key=?', (name,)).fetchone()
        return r[0] if r else ''

    def watched(name):
        return row(f'videoseen.{name}').endswith(' 1')

    def goes_to(second):
        with daemon.lock:
            daemon.at = second
            daemon.send(f'POS\tat={second:.1f}\tlen={daemon.len:.1f}')
        taken()

    def last():
        """The last PLAY sent: its file on the card, and where it was to begin"""
        line = next((x for x in reversed(list(daemon.got)) if x.startswith('PLAY\t')), '')
        f = dict(kv.split('=', 1) for kv in line.split('\t')[1:] if '=' in kv)
        return f.get('path', '').replace(f'{card}/', ''), f.get('at', '')

    def sent(n, name):
        return lambda: len(daemon.plays()) >= n and last()[0] == name

    def refused():
        return log().count('mp4: Cannot play ')

    def said(name):
        return any(t.startswith('Cannot play ') and name in t for t in walk.drawn_lines(log()))

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        view = walk.Walk(dsock, p, logp)
        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn') and
                  waited(on_screen('home'), 'the home on the screen'))
            if ok:
                ok = (walk.to_mp4_category(dsock, 'Videos') and
                      waited(lambda: view.at('MP4 / Videos / Shows', 'Night Ferry'), 'A on Videos: Shows'))
            if ok:
                key('down')
                ok = (waited(lambda: view.at('MP4 / Videos', 'Continue Watching'), 'Down: the video library') and
                      waited(on_screen('front'), 'it stands'))
            if ok:
                key('down')
                key('a')
                ok = waited(lambda: view.at('MP4 / Videos / Shows', 'Night Ferry'), 'A on Shows: the poster again')
            if ok:
                key('a')
                ok = waited(lambda: view.at('MP4 / Videos / Night Ferry', 'The Lamp Room') and
                            drawn('Low Tide') and drawn('The Lamp Room'), 'A on the show: its episodes')
                ok = ok and waited(on_screen('show'), 'its page stands')

            # The fourth, the last one started, is under the cursor
            if ok:
                key('a')
                ok = waited(sent(1, FOUR), 'A on the fourth: PLAY sent')
                ok = ok and waited(lambda: refused() == 1 and said('The Lamp Room'), 'it does not open: said, and drawn')
            check(ok, 'a video that does not open says so, by its name')
            if ok:
                ok = waited(on_screen('after'), 'the show\'s page again')
                taken()
            check(ok and len(daemon.plays()) == 1 and row(f'video.{FOUR}') == '150.0' and not watched(FOUR),
                  f'nothing else is started, its place stays and it is not watched ({daemon.plays()}, {row(f"video.{FOUR}")!r})')

            # The first, by three rows up
            if ok:
                for _ in range(3):
                    key('up')
                key('a')
                ok = waited(sent(2, ONE), 'A on the first')
            check(ok and last()[1] == '0.0', f'the first has no place, and plays from its start ({last()})')
            shows = [l for l in list(daemon.got) if l.startswith(('VIDEO\t', 'PLAY\t'))]
            shows = shows[:max(i for i, l in enumerate(shows) if l.startswith('PLAY\t'))]
            check(shows[-1] == 'VIDEO\tshow=1', f'its picture is asked for before it plays: the sound waits for it ({shows[-3:]})')

            # The level keys bring their bar alone, over the picture as it
            # is: no controls while it is up, which would outlast it. Any
            # other key brings them
            def overlays():
                """Read both bands from one frame. The bar can fade away
                while we decode the rows down to the controls."""
                path = tmp / 'level.png'
                if not walk.ask(dsock, f'shot {path}').get('ok'):
                    raise RuntimeError('could not capture video overlays')
                bpp, img = quit_check.png.load(str(path), KEYS[1])

                def lit(rows):
                    return any(any(img[y][x:x + 3]) for y in range(*rows) for x in range(0, len(img[y]), bpp))
                return lit(BAR), lit(KEYS)

            if ok:
                ok = waited(lambda: overlays() == (False, False), 'the controls gone: the picture alone')
            for k in ('volup', 'brightdown'):
                if ok:
                    samples = []
                    key(k)

                    def shown_and_gone(samples=samples):
                        bar, controls = overlays()
                        samples.append((bar, controls))
                        return not bar and any(shown for shown, _ in samples)
                    ok = waited(shown_and_gone, f'{k}: its bar, and gone again')
                    check(ok and not any(controls for _, controls in samples), f'{k}: the bar alone, the controls stay away')
            if ok:
                key('left')
                ok = waited(lambda: overlays()[1], 'Left: the controls')
                check(ok, 'another key brings the controls')
            if ok:
                goes_to(daemon.len - 12)
                ok = waited(lambda: drawn('Next in 12 s'), 'the card with the second')
            if ok:
                daemon.end()
                ok = waited(sent(3, TWO), 'its end: the second by itself')
            check(ok and last()[1] == '100.0', f'the next episode goes on from where it was left ({last()})')
            if ok:
                ok = waited(lambda: drawn('From 1:40') and drawn('Start Over'), 'and says from where')
                taken()
            check(ok and row(f'video.{TWO}') == '100.0', f'its place stays ({row(f"video.{TWO}")!r})')

            # The season's episodes, opened on the second, which plays. The
            # panel is where the cursor is said, so a step in it tells one
            # that is open from one that closed as it came
            def at(cursor):
                return lambda: walk.ask(dsock, 'state').get('cursor') == cursor

            if ok:
                key('down')
                ok = waited(lambda: walk.ask(dsock, 'state').get('focus', '').endswith('The Rope Locker'), 'Down: its episodes')
            if ok:
                key('menu')
                taken()
                key('down')
                taken()
                key('down')
                ok = waited(at(2), 'MENU, Down, and Down again: one row on')
            check(ok, 'MENU in the episodes closes them alone, and Down opens them again')
            if ok:
                key('b')
                taken()

            # The third: a place that is another, longer file's
            if ok:
                key('r1')
                ok = waited(sent(4, THREE), 'R1: the third')
                taken()
            check(ok and last()[1] == '5000.0' and not watched(THREE),
                  f'a place past the end is no last minute: not watched ({last()})')
            if ok:
                # The daemon starts it from its beginning (check-mp4dplace), and it is played on
                for second in (0.0, 30.0, 70.0):
                    goes_to(second)
                ok = waited(lambda: row(f'video.{THREE}') == '70.0', 'played from its start: a place of its own')
            check(ok and not watched(THREE), 'and it takes its own place')

            if ok:
                key('r1')
                ok = waited(sent(5, FOUR), 'R1: the fourth') and waited(lambda: refused() == 2, 'it does not open: said again')
            if ok:
                ok = waited(on_screen('end'), 'the show\'s page')
                taken()
            check(ok and len(daemon.plays()) == 5 and row(f'video.{THREE}') == '70.0',
                  f'the queue stops there, and the third keeps its place ({len(daemon.plays())} started)')
            walk.ask(dsock, 'quit')
            p.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError, RuntimeError) as e:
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
        print('check-video-next: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-videonext-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        for d in ('Music', 'Audiobooks', 'Videos'):
            shutil.rmtree(card / d, ignore_errors=True)
        (card / SHOW).mkdir(parents=True)
        for f in (ONE, TWO, THREE, FOUR):
            (card / f).write_bytes(b'stand-in')
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            for key, value in ((f'video.{TWO}', '100.0'), (f'video.{THREE}', '5000.0'), (f'video.{FOUR}', '150.0')):
                db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)', (key, value))
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-video-next: {len(fails)} failed (logs and shots in {tmp})')
        return 1
    print('check-video-next: the next episode goes on from its place and says so, a place past the end marks nothing, '
          'and a video that does not play stops the queue and says which')
    return 0


if __name__ == '__main__':
    sys.exit(main())
