#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-mp4-fail: what MP4 keeps when a file will not open and when its
daemon dies (src/mp4c.c's mp4c_named and g_lost).

The real launcher in desk mode's dummy window, as check-music-pages runs it,
on the README's media card against the stand-in daemon, which here refuses
one song of the album and can die.

A file that will not open: the queue moves on from it at once, before any
answer comes, so for a moment it is "the song that plays". It was counted in
the record of what was played then, and a book's place was written at the
start of each such file. The walk plays the album's first song, lets it end,
has the second refused, and reads the record after the third started: the
first and the third are in it, the second is not.

A song that runs out while the daemon has let its client go (one that did
not read): no END reaches anybody, and the next connection is told that the
daemon stopped on that file. The queue stood stopped at the end of that song.
The walk has the first song end so, and the album goes on.

The daemon dies: the launcher connects to the one started anew, which plays
nothing and names no file. The queue stood stopped with no word before, and
A began the file at 0:00. The walk has the stand-in die while the third song
plays, 42 seconds in, and waits for the PLAY of that song again from that
second and not from 0. It dies again on that song at once: the song is not
asked for a third time, and the launcher's log says that it stays stopped.

Every wait is for an event, never a time: a string drawn (src/ui.c's "fit:
drawn: "), what the stand-in daemon was sent, a line in a file.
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

ALBUM = 'Music/Demo Library/First Light'
REFUSED = '02 Open Road.mp3'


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
    """The stand-in mp4d, which will not open one song (src/mp4d/mp4d.c's
    fail: ERROR, then "stopped"), and can die: its client let go, and the
    next one told what a daemon started anew says, that it plays nothing"""

    def command(self, line):
        if line.split('\t')[0] == 'PLAY' and REFUSED in line:
            with self.lock:
                self.got.append(line)
                path = line.split('\tpath=')[1].split('\t')[0]
                self.send('ERROR\twhy=the file would not open')
                self.send(f'STATE\tstate=stopped\tpath={path}')
            return
        super().command(line)

    def die(self, at):
        """Its last word the second the song is at, `at`: the launcher reads
        what a socket was sent before it reads that the socket closed, so
        that second is the one the song was heard at"""
        with self.lock:
            self.got.append('<died>')
            self.send(f'POS\tat={at:.1f}\tlen={self.len:.1f}')
            self.state, self.file, self.at = 'stopped', '', 0.0
            if self.cfd:
                try:
                    self.cfd.shutdown(2)
                except OSError:
                    pass
                self.cfd.close()
                self.cfd = None

    def let_go(self):
        """The song ran out while its client did not read: the same daemon
        lets the client go, and tells the next one that it stopped on that
        file (src/mp4d/mp4d.c's client_let_go; no END reaches anybody)"""
        with self.lock:
            self.got.append('<let go>')
            self.state = 'stopped'
            if self.cfd:
                try:
                    self.cfd.shutdown(2)
                except OSError:
                    pass
                self.cfd.close()
                self.cfd = None

    def plays_with_at(self):
        """(file name, second) of each PLAY, in order"""
        out = []
        for line in list(self.got):
            f = dict(kv.split('=', 1) for kv in line.split('\t')[1:] if '=' in kv)
            if line.split('\t')[0] == 'PLAY':
                out.append((f.get('path', '').rsplit('/', 1)[-1], float(f.get('at', 0))))
        return out


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zymf-m-{os.getpid()}.sock'
    dsock = short / f'zymf-d-{os.getpid()}.sock'
    cdir = short / f'zymf-c-{os.getpid()}'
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
    record = card / 'Music/.media/plays.tsv'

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

    def names():
        return [n for n, _ in daemon.plays_with_at()]

    def recorded(name):
        return record.is_file() and f'{ALBUM}/{name}' in record.read_text()

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn'))
            if ok:
                key('select')
                ok = waited(lambda: drawn('MP4 / Library'), 'SELECT: MP4 opens on its Library')
            if ok:
                # Playlists, then Artists; the artist; All Songs, then its first album; its first song
                key('down')
                key('a')
                ok = waited(lambda: drawn('Music / Artists'), 'A on Artists: the artists')
            if ok:
                key('a')
                ok = waited(lambda: drawn('All Songs'), 'A on the artist: its page')
            if ok:
                key('down')
                key('a')
                ok = waited(lambda: drawn('Open Road'), 'A on its first album: the album\'s songs')
            if ok:
                key('a')
                ok = (waited(lambda: names() == ['01 First Light.mp3'], 'A on the first song: PLAY sent for it') and
                      waited(lambda: recorded('01 First Light.mp3'), 'the first song in the record of plays'))
            check(ok, 'the album plays from its first song, which is counted as played')
            if ok:
                # The song runs out while the daemon has let its client go: the next
                # connection is told "stopped" on that file, which is its END. The second
                # will not open, and the third plays
                daemon.let_go()
                ok = (waited(lambda: names() == ['01 First Light.mp3', REFUSED, '03 Home Again.mp3'],
                             'the second song refused: the third asked for') and
                      waited(lambda: recorded('03 Home Again.mp3'), 'the third song in the record of plays'))
            check(ok and not recorded(REFUSED),
                  'a song that would not open is not counted as played, and the one after it is')
            if ok:
                # The daemon dies while the third song plays, 42 seconds in: the one started
                # anew is told to play it again from there
                n = len(daemon.plays_with_at())
                daemon.die(42.0)
                ok = waited(lambda: len(daemon.plays_with_at()) > n, 'the daemon died: the launcher asks the new one to play')
                again = daemon.plays_with_at()[n:] if ok else []
            check(ok and len(again) == 1 and again[0][0] == '03 Home Again.mp3' and 42.0 <= again[0][1] <= 44.0,
                  f'a daemon started anew plays the song that played, from where it was heard and not from 0 ({again if ok else ""})')
            check(ok and '<connect>' in daemon.got[daemon.got.index('<died>'):], 'over a connection of its own to the new daemon')
            if ok:
                # It dies on the same song again at once: a file that takes the daemon with
                # it is not started a third time, and the queue stands stopped
                n = len(daemon.plays_with_at())
                daemon.die(43.0)
                ok = waited(lambda: 'the daemon died again on' in log(), 'the daemon died again: the launcher says the song stays stopped')
            check(ok and len(daemon.plays_with_at()) == n,
                  'a daemon that dies again on the same song within a minute is not asked to play it a third time')
            walk.ask(dsock, 'quit')
            p.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError) as e:
            check(False, f'the launcher answered its socket ({e})')
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            daemon.close()
            shutil.rmtree(cdir, ignore_errors=True)
            if dsock.exists():
                dsock.unlink()


def main():
    if not BINARY.is_file():
        print('check-mp4-fail: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-mp4fail-'))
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
        print(f'check-mp4-fail: {len(fails)} failed (the log in {tmp})')
        return 1
    print('check-mp4-fail: a song that will not open is not counted as played, and a daemon started anew plays on from '
          'where the song was heard')
    return 0


if __name__ == '__main__':
    sys.exit(main())
