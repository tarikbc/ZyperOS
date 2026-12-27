#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-index-run's walk: the launcher takes the end of the music index's
run it asked for, and no other (src/mp4c.c's run_new, src/mp4d/index.h).

The daemon says the last word of its last run to each new connection. After
the launcher started again with the daemon still up, that word is the end of
a run the launcher before it asked for. The launcher took it for the end of
its own run: it loaded the index as it was then and let its own run's end go
by, so the tags that run read were not shown until the next start.

The real launcher in desk mode's dummy window, as check-music-pages runs it,
on the README's media card against the stand-in daemon. The stand-in answers
the launcher's INDEX with the end of another run, as the daemon does to a new
connection. The card is read again while the launcher's run goes (Rescan
Folder), so one more run is due after it: asked for by itself at the first
run's end, with a number of its own, and never while the first goes. Then the
index is written with a title the file's name does not have, and the stand-in
says the end of that run. The album's page shows that title.

A run is asked for once on a connection, however slow either end is: the
stand-in says READY only after it was asked, as a player that has just
started can, and the launcher then stands still for longer than it waits
before it asks again, with every answer there to read.

Every wait but that one is for an event, never a time: a string drawn
(src/ui.c's "fit: drawn: "), what the stand-in daemon was sent.
build-native/zyperos must be built (make native)."""
import importlib.machinery
import importlib.util
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
fails = []

SONG = 'Music/Demo Library/First Light/02 Open Road.mp3'
TITLE = 'Tagged Road'            # what the song's tags say; its file says "Open Road"
OTHER_RUN = 1                    # no number the launcher makes (its process id is in each)
ASK_AGAIN = 5.0                  # src/mp4c.c's INDEX_ASK_AGAIN_MS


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
    """The stand-in mp4d, which answers the first INDEX as the daemon answers
    a new connection: with the end of the run before, another launcher's. Each
    INDEX then gets where its own run stands, as the daemon says it (mp4d.c's
    index_say). READY waits for the first INDEX, and what is said then for a
    launcher that stood still meanwhile (slow_answer)"""

    def __init__(self, path, playing):
        self.launcher, self.ready, self.answered = None, [], threading.Event()
        super().__init__(path, playing)

    def send(self, line):
        if line.startswith('READY') and not self.answered.is_set():
            self.ready = [line]
            return
        super().send(line)

    def command(self, line):
        if line.split('\t')[0] != 'INDEX':
            super().command(line)
            return
        with self.lock:
            first = not self.asked()
            self.got.append(line)
            if not first:
                self.stands(self.asked()[-1])
        if first:
            self.slow_answer(self.asked()[-1])

    def stands(self, run):
        self.send(f'INDEX\tdone=0\tn=1\tsongs=0\tend=0\tchanged=0\trun={run}')

    def slow_answer(self, run):
        """The first INDEX answered while the launcher stands still, for
        longer than it waits before it asks the same again. It reads all of
        it when it goes on, and has nothing to ask"""
        os.kill(self.launcher.pid, signal.SIGSTOP)
        try:
            with self.lock:
                for ready in self.ready:
                    super().send(ready)
                self.send(f'INDEX\tdone=3\tn=3\tsongs=9\tend=1\tchanged=1\trun={OTHER_RUN}')
                self.stands(run)
            time.sleep(ASK_AGAIN + 0.5)
        finally:
            os.kill(self.launcher.pid, signal.SIGCONT)
            self.answered.set()

    def asked(self):
        """The runs the launcher asked for, by their numbers"""
        out = []
        for line in list(self.got):
            f = dict(kv.split('=', 1) for kv in line.split('\t')[1:] if '=' in kv)
            if line.split('\t')[0] == 'INDEX' and 'card' in f:
                out.append(int(f.get('run', 0)))
        return out

    def run_end(self, run):
        with self.lock:
            self.send(f'INDEX\tdone=1\tn=1\tsongs=1\tend=1\tchanged=1\trun={run}')


def index_text(card):
    """The index as the daemon writes it (src/mp4index.c's mi_write): the one
    song, with a title of its tags"""
    st = (card / SONG).stat()
    return ('ZyperOS music index 1\n'
            f'song\t{SONG}\t{st.st_size}\t{int(st.st_mtime)}\t200000\t2\t1\t2021\t0\t{TITLE}\tDemo Library\t\tFirst Light\t\n')


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zyir-m-{os.getpid()}.sock'
    dsock = short / f'zyir-d-{os.getpid()}.sock'
    cdir = short / f'zyir-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    flags = tmp / 'flags'
    flags.mkdir(exist_ok=True)
    daemon = Daemon(str(msock), str(card / 'Music/none.mp3'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'

    def log():
        return logp.read_text(errors='replace')

    def drawn(text):
        return text in walk.drawn_lines(log())

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-30:]))
        return False

    def key(k):
        # SELECT's answer can wait for the launcher to go on (slow_answer)
        walk.ask(dsock, f'press {k}', timeout=CEILING)
        walk.ask(dsock, f'release {k}', timeout=CEILING)

    shots = {}

    def shot(tag):
        path = tmp / f'{tag}.png'
        walk.ask(dsock, f'shot {path}')
        shots[tag] = path
        return path

    def on_screen(tag):
        """A screen's foot the same in two shots: it stands"""
        seen = []

        def ok():
            seen.append(quit_check.rows(shot(tag), *FOOT))
            return any(seen[-1]) and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    def foot_of(tag):
        want = quit_check.rows(shots[tag], *FOOT)
        return lambda: all(abs(a - b) <= quit_check.NEAR for a, b in zip(quit_check.rows(shot('now'), *FOOT), want))

    def scans():
        return log().count('scan: MP4 ')

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        daemon.launcher = p
        try:
            w = walk.Walk(dsock, p, logp)
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn') and
                  waited(on_screen('home'), 'the home on the screen'))
            if ok:
                key('select')
                ok = waited(lambda: drawn('MP4 / Library'), 'SELECT: MP4 opens on its Library')
            if ok:
                ok = (waited(lambda: daemon.asked(), 'the Library asks for the tags\' run') and
                      waited(daemon.answered.is_set, 'the launcher goes on'))
            asked = daemon.asked()
            check(ok and len(asked) == 1 and asked[0] not in (0, OTHER_RUN),
                  f'the launcher asks for the run with a number of its own ({asked})')
            if ok:
                # The card is read again while that run goes (songs copied on):
                # MENU's Rescan Folder, then out of MP4 and in again, so the
                # Library has asked for the tags of the card as it is now. The
                # run under way listed the card before, so one more is due.
                was = scans()
                ok = w.step('menu', 'MP4') and w.to('down', 'Rescan Folder', 'MP4')
                if ok:
                    w.press('a')
                    ok = waited(lambda: scans() > was, 'A on Rescan Folder: the card read again')
                for _ in range(4):      # whatever page is up after it: B until the home
                    if not ok or foot_of('home')():
                        break
                    key('b')
                    walk.until(on_screen('after-b'))
                ok = ok and waited(foot_of('home'), 'B: the home again')
            if ok:
                key('select')
                ok = waited(lambda: not foot_of('home')(), 'SELECT: the Library again, of the card read again')
            check(ok and daemon.asked() == asked[:1], f'no second run is asked for while the first goes ({daemon.asked()})')
            if ok:
                # The stand-in has said the other run's end by now, before
                # anything of this one. This run ends: the one more follows
                # by itself, with a number of its own.
                daemon.run_end(asked[0])
                ok = waited(lambda: daemon.asked()[-1] != asked[0], 'the run asked for while the first went follows its end')
                asked = daemon.asked()
            check(ok and len(asked) == 2 and asked[1] not in (0, OTHER_RUN, asked[0]),
                  f'a card read again while a run goes gets one more run, with a number of its own ({asked})')
            if ok:
                # The tags are read (the index written), and that run ends
                (card / 'Music/.media').mkdir(parents=True, exist_ok=True)
                (card / 'Music/.media/index.tsv').write_text(index_text(card))
                daemon.run_end(asked[-1])
                # Playlists, then Artists; the artist; All Songs, then its album
                key('down')
                key('a')
                ok = waited(lambda: drawn('Music / Artists'), 'A on Artists: the artists')
            if ok:
                key('a')
                ok = waited(lambda: drawn('All Songs'), 'A on the artist: its page')
            if ok:
                key('down')
                key('a')
                ok = waited(lambda: drawn(TITLE), f'the album\'s page with the title of the song\'s tags, {TITLE!r}')
            check(ok, 'the end of the launcher\'s own run is taken: the tags it read are shown')
            check(len(daemon.asked()) == 2, f'and no run more is asked for ({daemon.asked()})')
        finally:
            if p.poll() is None:
                try:
                    walk.ask(dsock, 'quit')
                    p.wait(timeout=CEILING)
                except Exception:
                    p.kill()
                    p.wait()
            daemon.close()
            shutil.rmtree(cdir, ignore_errors=True)
            if dsock.exists():
                dsock.unlink()


def main():
    if not BINARY.is_file():
        print('check-index-run: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-indexrun-'))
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
        print(f'check-index-run: {len(fails)} failed (the log in {tmp})')
        return 1
    print('check-index-run: the launcher takes the end of the tags\' run it asked for, not the end of the run before')
    return 0


if __name__ == '__main__':
    sys.exit(main())
