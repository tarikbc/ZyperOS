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
connection. Then the index is written with a title the file's name does not
have, and the stand-in says the end of the launcher's own run. The album's
page shows that title.

Every wait is for an event, never a time: a string drawn (src/ui.c's "fit:
drawn: "), what the stand-in daemon was sent. build-native/zyperos must be
built (make native)."""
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

SONG = 'Music/Demo Library/First Light/02 Open Road.mp3'
TITLE = 'Tagged Road'            # what the song's tags say; its file says "Open Road"
OTHER_RUN = 1                    # no number the launcher makes (its process id is in each)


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


class Daemon(quit_check.Daemon):
    """The stand-in mp4d, which answers the first INDEX as the daemon answers
    a new connection: with the end of the run before, another launcher's"""

    def command(self, line):
        if line.split('\t')[0] != 'INDEX':
            super().command(line)
            return
        with self.lock:
            first = not self.asked()
            self.got.append(line)
            if first:
                self.send(f'INDEX\tdone=3\tn=3\tsongs=9\tend=1\tchanged=1\trun={OTHER_RUN}')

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
        walk.ask(dsock, f'press {k}')
        walk.ask(dsock, f'release {k}')

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn'))
            if ok:
                key('select')
                ok = waited(lambda: drawn('MP4 / Library'), 'SELECT: MP4 opens on its Library')
            if ok:
                ok = waited(lambda: daemon.asked(), 'the Library asks for the tags\' run')
            asked = daemon.asked()
            check(ok and len(asked) == 1 and asked[0] not in (0, OTHER_RUN),
                  f'the launcher asks for the run with a number of its own ({asked})')
            if ok:
                # The stand-in has said the other run's end by now, before
                # anything of this one. The tags are read (the index written),
                # and this run ends.
                (card / 'Music/.media').mkdir(parents=True, exist_ok=True)
                (card / 'Music/.media/index.tsv').write_text(index_text(card))
                daemon.run_end(asked[0])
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
            check(len(daemon.asked()) == 1, f'and the run is asked for once ({daemon.asked()})')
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
