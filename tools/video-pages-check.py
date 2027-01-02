#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-video-pages: MP4's video pages walked on the real launcher (DESIGN.md
11.93): desk mode in SDL's dummy window, as check-music-pages runs it, on a
card of videos against check-pico8-mp4's stand-in daemon.

On a card with one show, Videos opens its poster. Up and Down open the
video library. Choosing Shows returns to the same browser, and B returns to
MP4 Home. Two seasons and Specials share one poster. A opens Season 1.
R1 turns to Season 2 and to Specials, L1 back. A on Season 1's last
episode plays it and opens the player, which says which episode it is by the
library's name, not the file's title tag; R1 there plays Season 2's first. B
is the show's page again, on Season 2, where the player got to. An episode
played into its last minute is watched, and the next one, started, is Continue
Watching's; Y marks it watched and X opens its Details. In an episode's last 20 seconds
a card names the next one: A plays it, B hides it and the video stops at its
end. A started video says where it goes on from, and X is its Details. Up is its
subtitles, of a file beside it and of a track in it, kept for the next video;
Down is the season's episodes, Y is Fit and Fill, and MENU is the video's.
Speed is the show's, and Search finds an episode by its title.

MENU on the Videos page has Repeat too.

Every wait is for an event, never a time: a string drawn (src/ui.c's "fit:
drawn: "), a screen's foot the same in two shots or the same as its earlier
shot, what the stand-in daemon was sent. build-native/zyperos must be built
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
FOOT = quit_check.FOOT


class Daemon(quit_check.Daemon):
    """The stand-in, which says what it plays is a video, and the sound it hears of it: the one PLAY asked for,
    or its first, stream 1, as the daemon does. It reads the words of its text track 3"""

    hears = 1

    def send(self, line):
        super().send(line.replace('\tvideo=0x0', f'\tvideo=640x360\tsound={self.hears}') if line.startswith('META') else line)

    def command(self, line):
        f = dict(kv.split('=', 1) for kv in line.split('\t')[1:] if '=' in kv)
        if line.startswith('PLAY\t'):
            self.hears = int(f['sound']) if int(f.get('sound', -1)) >= 0 else 1
        elif line.startswith('SOUND\t'):
            self.hears = int(f['stream'])
        super().command(line)
        if line == 'SUBS\tstream=3':
            with self.lock:
                self.send(f'SUB\tpath={self.file}\tstream=3\tat={self.at - 1:.3f}\tfor=60.000\ttext=Two lamps\x1fon the pier')


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zyvp-m-{os.getpid()}.sock'
    dsock = short / f'zyvp-d-{os.getpid()}.sock'
    cdir = short / f'zyvp-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    flags = tmp / 'flags'
    flags.mkdir(exist_ok=True)
    daemon = Daemon(str(msock), str(card / 'Videos/none.mp4'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'
    shots = {}

    def log():
        return logp.read_text(errors='replace')

    def drawn(text):
        """Said drawn, or slid through a room too short for it (a name)"""
        return text in walk.drawn_lines(log()) or f'slides data: {text}\n' in log()

    def shot(tag):
        path = tmp / f'{tag}.png'
        walk.ask(dsock, f'shot {path}')
        shots[tag] = path
        return path

    def on_screen(tag):
        seen = []

        def ok():
            seen.append(quit_check.rows(shot(tag), *FOOT))
            return any(seen[-1]) and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    def more_in_panel(tag):
        """The small triangle under a long menu's rows, between its last row and the panel's edge. A rule among
        the rows is not as high as a row: counted as one, it put the triangle under the panel"""
        bpp, img = quit_check.png.load(str(shot(tag)), 480)

        def at(x, y):
            return bytes(img[y][x * bpp:x * bpp + 3])
        # The panel's own color, in the pad left of its rows, and its edge below; a row's own focus fill ends 14 over it
        ground = at(42, 240)
        foot = next((y for y in range(241, 480) if at(42, y) != ground), 480)
        return foot < 480 and any(at(320, y) != ground for y in range(foot - 12, foot - 2))

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-30:]))
        return False

    def key(k):
        """One key, and the frame it makes: two that a busy computer's
        launcher reads in one pass are lost where a menu opens or closes on
        the first, which takes back what was pressed. Let go before the
        wait: held through a slow frame it would repeat"""
        walk.ask(dsock, f'press {k}')
        walk.ask(dsock, f'release {k}')
        walk.ask(dsock, 'wait-frames 1', timeout=CEILING)

    def seen(name):
        """A row of the handheld's database, as the launcher keeps it"""
        with closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True)) as db:
            row = db.execute('SELECT value FROM settings WHERE key=?', (name,)).fetchone()
        return row[0] if row else ''

    def moved(at):
        """The video goes to second `at`, once the daemon has done all it was told"""
        with daemon.lock:
            daemon.at = at

    def plays():
        """The videos the daemon was told to play, in order, by their files' names"""
        out = []
        for line in list(daemon.got):
            f = line.split('\t')
            if f[0] == 'PLAY':
                path = next((x[5:] for x in f[1:] if x.startswith('path=')), '')
                out.append(path.rsplit('/', 1)[-1])
        return out

    def keep(tag):
        """The screen as it is, kept as a picture where VIDEO_PAGES_SHOTS says (a look at the pages)"""
        if os.environ.get('VIDEO_PAGES_SHOTS'):
            walk.ask(dsock, f'shot {Path(os.environ["VIDEO_PAGES_SHOTS"]) / (tag + ".png")}')

    def played(n, name):
        return lambda: len(plays()) >= n and plays()[n - 1] == name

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
                ok = waited(lambda: view.at('MP4 / Videos', 'Continue Watching') and drawn('Nothing started'),
                            'Down: the video library with nothing started')
            check(ok, 'Quick Settings, MP4, then Videos: a video-only card with nothing started')
            keep('front')
            if ok:
                key('down')
                key('a')
                ok = waited(lambda: view.at('MP4 / Videos / Shows', 'Night Ferry') and drawn('6 episodes'),
                            'A on Shows: the one show')
            check(ok, 'Shows has the show once, its seasons on one poster')
            if ok:
                key('b')
                ok = waited(lambda: view.at('MP4 / Library', 'Videos'), 'B after choosing Shows: MP4 Home')
            if ok:
                key('a')
                ok = waited(lambda: view.at('MP4 / Videos / Shows', 'Night Ferry'), 'A on Videos: the poster again')
            if ok:
                key('a')
                ok = waited(lambda: view.at('MP4 / Videos / Night Ferry', 'Low Tide') and
                            drawn('Season 1') and drawn('Harbor Watch'), 'A on the show: Season 1')
            check(ok and not plays(), 'A on a show opens its page with its seasons, and plays nothing yet')
            check(drawn('Episode 2'), 'an episode with no title is Episode 2')
            if ok:
                ok = waited(lambda: drawn('日本語'), 'the episode shows its subtitle language before playback')
                check(ok and not plays(), 'subtitle information starts no playback')
            keep('show')
            if ok:
                key('r1')
                ok = waited(lambda: view.at('MP4 / Videos / Night Ferry', 'Back Ashore') and
                            drawn('Season 2') and drawn('Back Ashore'), 'R1: Season 2')
            if ok:
                key('r1')
                ok = waited(lambda: view.at('MP4 / Videos / Night Ferry', 'The Making of the Boat') and
                            drawn('Specials') and drawn('The Making of the Boat'), 'R1: Specials')
            check(ok, 'R1 turns to the next season, and to Specials last')
            if ok:
                key('l1')
                key('l1')
                key('up')              # round to the season's last
                key('a')
                ok = (waited(played(1, 'Night Ferry - S01E03 - Harbor Watch.mp4'), 'A on it: PLAY sent') and
                      waited(lambda: drawn('S1 E3 \u00b7 Harbor Watch'), 'the player says which episode it is'))
            check(ok, 'L1 turns back, and A plays the episode, named by the library')
            keep('playing')
            if ok:
                key('r1')
                ok = (waited(played(2, 'Night Ferry - S02E01 - Back Ashore.mp4'), 'R1: the next season\'s first') and
                      waited(lambda: drawn('S2 E1 \u00b7 Back Ashore'), 'the player says so'))
            check(ok, 'the next season follows a season\'s last episode')
            if ok:
                key('b')
                ok = waited(on_screen('back'), 'B: the show\'s page')
            if ok:
                # The cursor is where the player got to: A on it only opens the player
                key('a')
                ok = waited(on_screen('again'), 'A: the player again')
            check(ok and len(plays()) == 2, 'B is the show\'s page on the episode the player reached')
            keep('back')
            if ok:
                # Played into its last minute, Back Ashore is watched, and A New Bell comes next
                moved(daemon.len - 30)
                key('b')
                ok = waited(lambda: seen('videoseen.Videos/Night Ferry/Season 2/Night Ferry - S02E01 - Back Ashore.mp4')
                            .endswith(' 1'), 'played into its last minute: watched')
            check(ok, 'an episode played into its last minute is watched')
            if ok:
                daemon.end()
                ok = waited(played(3, 'Night Ferry - S02E02 - A New Bell.mp4'), 'its end: the next episode')
            if ok:
                moved(100.0)
                ok = waited(lambda: seen('video.Videos/Night Ferry/Season 2/Night Ferry - S02E02 - A New Bell.mp4')
                            .startswith('100'), 'the next one started: its place')
            if ok:
                ok = waited(on_screen('show-later'), 'the show\'s page')
            if ok:
                # Above the episode the player reached is the one that is watched
                key('up')
                ok = waited(lambda: drawn('Not Watched'), 'Up, on a watched one: Y is Not Watched')
                key('down')
            check(ok, 'the foot has the word for what Y will do')
            if ok:
                key('b')
                ok = waited(lambda: view.at('MP4 / Videos / Shows', 'Night Ferry'), 'B: the show poster')
            if ok:
                view.afresh()
                key('up')
                ok = waited(lambda: view.at('MP4 / Videos', 'Continue Watching') and
                            {'S2 E2', 'A New Bell', '1:40'} <= set(view.drawn_afresh()),
                            'Up: Continue Watching shows the episode, title and saved position')
            if ok:
                key('x')
                ok = waited(lambda: view.at('MP4 / Videos / Continue Watching', 'Night Ferry'),
                            'X on Continue Watching opens the full list')
            check(ok, 'Continue Watching has the show, with the episode that is started')
            keep('continue')
            if ok:
                key('y')
                ok = waited(lambda: seen('videoseen.Videos/Night Ferry/Season 2/Night Ferry - S02E02 - A New Bell.mp4')
                            .endswith(' 1') and drawn('Watched'), 'Y: watched')
            check(ok, 'Y marks it watched, and says so')
            if ok:
                key('x')
                ok = waited(lambda: drawn('Mark Season as Watched'), 'X: Details')
            check(ok, 'X opens Details on the next one')
            boat = 'video.Videos/Night Ferry/Specials/The Making of the Boat.mp4'
            if ok:
                key('x')
                key('a')
                ok = waited(played(4, 'The Making of the Boat.mp4'), 'A: the one that is next')
            if ok:
                moved(100.0)
                ok = waited(lambda: seen(boat).startswith('100'), 'its place')
            if ok:
                # Its page from the Videos page, and the season before it
                for k in ('b', 'b', 'down', 'a', 'a', 'l1'):
                    key(k)
                ok = waited(on_screen('season-2'), 'the show\'s page')
            if ok:
                key('a')
                ok = waited(lambda: len(plays()) == 5 and 'S02E' in plays()[-1], 'A: an episode of Season 2')
            if ok and 'S02E02' in plays()[-1]:
                key('l1')
                ok = waited(played(6, 'Night Ferry - S02E01 - Back Ashore.mp4'), 'L1: the one before')
            n = len(plays())
            if ok:
                moved(daemon.len - 12)
                ok = waited(lambda: drawn('Next in 12 s') and drawn('2 \u00b7 A New Bell'), '12 s before the end: the card')
            if ok:
                ok = waited(on_screen('card-still'), 'the card in its place')
            check(ok, 'a card names the next episode in the last 20 seconds')
            keep('card')
            if ok:
                key('a')
                ok = waited(played(n + 1, 'Night Ferry - S02E02 - A New Bell.mp4'), 'A: the next one now')
            check(ok, 'A on the card plays it at once')
            if ok:
                moved(daemon.len - 12)
                ok = waited(lambda: drawn('Specials \u00b7 The Making of the Boat'), 'the card again, another season\'s')
            if ok:
                key('b')
                ok = waited(lambda: 'mp4: next card hidden' in log(), 'B: hidden')
            if ok:
                moved(daemon.len - 3)
                daemon.end()
                ok = waited(lambda: drawn('Next: Specials \u00b7 The Making of the Boat'), 'hidden: it stops at its end')
            check(ok and len(plays()) == n + 1, 'B hides the card, and the video then stops at its end')
            keep('stopped')
            if ok:
                key('a')
                ok = (waited(played(n + 2, 'The Making of the Boat.mp4'), 'A: the episode that is next') and
                      waited(lambda: drawn('From 1:40') and drawn('Start Over'), 'it says where it goes on from'))
            check(ok, 'a started video goes on, and says from where')
            keep('from')
            if ok:
                key('x')
                ok = waited(lambda: drawn('Loop') and drawn('VHS Effect'), 'X: Details')
                for k in ('down', 'down', 'down', 'down', 'down', 'down', 'a', 'a', 'a', 'a'):
                    key(k)
                ok = ok and waited(lambda: drawn('End of Episode'), 'A turns the Sleep Timer')
            check(ok, 'X on a video is Details, its Sleep Timer to the end of the episode')
            if ok:
                # Up from the Sleep Timer, past VHS Effect: Picture, past Loop: Speed, and Audio, the file's second sound
                key('up')
                key('up')
                key('a')
                ok = waited(lambda: drawn('Fill') and seen('videofill') == '1', 'Picture: Fill')
                key('up')
                key('up')
                key('right')
                ok = ok and waited(lambda: 'SPEED\tx=1.25' in list(daemon.got) and drawn('1.25x'), 'Speed: 1.25x')
                check(ok, 'Picture and Speed turn in Details, Fill kept and the speed sent')
                keep('more')
                key('up')
                key('right')
                ok = waited(lambda: 'SOUND\tstream=2' in list(daemon.got) and drawn('\u65e5\u672c\u8a9e'), 'Audio: the second track')
            check(ok, 'Audio in Details plays the file\'s other sound')
            if ok:
                key('x')
                key('up')
                ok = waited(lambda: drawn('Beside the file') and drawn('In the file'), 'Up: Subtitles')
            check(ok, 'Up opens Subtitles: the file beside the video, and the track in it')
            keep('subtitles')
            if ok:
                key('down')
                key('a')
                ok = waited(lambda: drawn('The tide is out.'), 'A on English: what is said')
            check(ok, 'a file beside the video is drawn as it is said')
            if ok:
                key('down')
                key('a')
                ok = (waited(lambda: 'SUBS\tstream=3' in list(daemon.got), 'A on the track in the file: SUBS sent') and
                      waited(lambda: drawn('Two lamps') and drawn('on the pier'), 'the words the daemon read'))
            check(ok and seen('videosubs') == 'jpn/', 'a track in the file is asked of the daemon, drawn, and kept for the next video')
            if ok:
                key('down')
                key('down')
                key('right')
                ok = waited(lambda: drawn('+0.25 s') and seen('videodelay.Videos/Night Ferry/Specials/The Making of the Boat.mp4') == '1',
                            'Delay: a quarter of a second')
            check(ok, 'Delay is the video\'s own')
            if ok:
                key('b')
                key('l1')              # its start, and then the one before it
                key('l1')
                ok = waited(lambda: 'subs=3' in next((x for x in reversed(list(daemon.got)) if x.startswith('PLAY')), ''),
                            'L1: another episode, with the same subtitles')
            check(ok, 'the next video starts with the same subtitles and sound')
            keep('said')
            if ok:
                # Details' first row is the same list: Off and the track again, and B is Details on that row,
                # over Audio, which A turns to the file's first sound and back
                n = len(list(daemon.got))
                key('x')
                key('a')
                key('up')
                key('a')
                ok = waited(lambda: seen('videosubs') == '', 'Details, A on Subtitles: Off in the list')
                key('down')
                key('a')
                ok = ok and waited(lambda: seen('videosubs') == 'jpn/', 'and the track again')
                key('b')
                key('down')
                key('a')
                ok = ok and waited(lambda: 'SOUND\tstream=1' in list(daemon.got)[n:], 'B: Details, and A on Audio under it')
                key('a')
                ok = ok and waited(lambda: 'SOUND\tstream=2' in list(daemon.got)[n:], 'A on Audio: the second again')
                key('x')
            check(ok, 'Subtitles in Details opens their list, and B from it is Details on the same row')
            if ok:
                # Y is Fit again, and Down the season's episodes
                key('y')
                ok = waited(lambda: seen('videofill') == '0', 'Y: Fit')
                n = len(plays())
                key('down')
                ok = ok and waited(lambda: drawn('Playing') and drawn('1 \u00b7 Back Ashore'), 'Down: the episodes')
            check(ok, 'Y turns Fit and Fill, and Down opens the season\'s episodes')
            keep('episodes')
            if ok:
                key('up')
                key('a')
                ok = waited(lambda: len(plays()) == n + 1 and plays()[-1] == 'Night Ferry - S02E01 - Back Ashore.mp4', 'A on one: it plays')
                line = next((x for x in reversed(list(daemon.got)) if x.startswith('PLAY')), '')
                ok = ok and 'speed=1.25' in line and 'subs=3' in line
            check(ok, 'A plays the one under the cursor, at the show\'s speed and with its subtitles')
            if ok:
                key('menu')
                ok = waited(lambda: view.at('MP4', 'Repeat') and drawn('Equalizer'), 'MENU: the video\'s')
                check(ok and walk.until(lambda: more_in_panel('menu')),
                      'the mark that says there are more rows is under them, inside the panel')
                keep('menu')
                key('right')
                ok = ok and waited(lambda: seen('video.mode') == 'repeat one', 'Right on Repeat: One')
                # Down through its rows, the last of which is under the panel's edge until then
                rows = ['Repeat', 'Equalizer', 'Lock Screen', 'Rescan Folder', 'Controls', 'Quit']
                for row in rows[1:]:
                    if ok:
                        key('down')
                    ok = ok and waited(lambda: view.at('MP4', row), f'Down: {row}')
                keep('menu-end')
                ok = ok and waited(lambda: drawn('Quit'), 'Quit drawn')
            check(ok and not drawn('Sort By'), 'MENU on a video is Repeat, Equalizer, Lock Screen, Rescan Folder, Controls and Quit')
            if ok:
                # A file that came beside it since is there when it starts again, which Repeat One does at its end
                (card / 'Videos/Night Ferry/Season 2/Night Ferry - S02E01 - Back Ashore.fr.srt').write_text(
                    '1\n00:00:01,000 --> 00:00:03,000\nLa mar\u00e9e est basse.\n', encoding='utf-8')
                key('b')
                n = len(plays())
                daemon.end()
                ok = waited(lambda: len(plays()) == n + 1 and plays()[-1] == plays()[-2], 'Repeat One: the same video again')
                key('up')
                ok = ok and waited(lambda: drawn('Fran\u00e7ais'), 'Up: the file that came since')
                key('b')
            check(ok, 'a file put beside a video is found the next time it starts')
            if ok:
                key('b')
                key('b')
                ok = waited(lambda: view.at('MP4 / Videos / Shows', 'Night Ferry'), 'B twice: the show poster')
            if ok:
                key('down')
                key('down')
                # Left from Shows wraps to Search on the same row.
                key('left')
                ok = waited(lambda: view.at('MP4 / Videos', 'Search') and
                            drawn('Shows, films, episodes, clips and artists'), 'the video library ends with Search')
                # MENU here is the Videos pages': Repeat is its first row
                page = quit_check.rows(shot('front-last'), *FOOT)
                key('menu')
                ok = ok and waited(lambda: quit_check.rows(shot('front-menu'), *FOOT) != page, 'MENU over the Videos page')
                keep('front-menu')
                key('right')
                ok = ok and waited(lambda: seen('video.mode') == 'repeat all', 'Right on Repeat there: All')
                key('b')
                ok = ok and waited(lambda: quit_check.rows(shot('front-last'), *FOOT) == page, 'B: the page again')
                check(ok, 'MENU on the Videos page has Repeat, its first row')
                key('a')
                ok = ok and waited(lambda: 'fit: drawn: q\n' in log() or 'fit: drawn: Q\n' in log(), 'A: the keyboard')
                for k in ('right', 'a', 'start'):                 # W, beside the Q it opens on
                    key(k)
                ok = ok and waited(lambda: drawn('MP4 / Videos / Search') and drawn('Night Ferry \u00b7 S1 E3'), 'W: Harbor Watch')
            check(ok, 'Search is the Videos page\'s last row, and lists what it finds')
            keep('search')
            if ok:
                for k in ('b', 'a', 'start'):                     # the keyboard again, on Q, after the W
                    key(k)
                ok = waited(lambda: drawn('No videos found. Nothing matches "wq".'), 'WQ: none has it')
            check(ok, 'and says so when nothing matches')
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
        print('check-video-pages: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-videopages-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        # Videos alone: no music, no books, and the one show
        for d in ('Music', 'Audiobooks', 'Videos'):
            shutil.rmtree(card / d, ignore_errors=True)
        for f in ('Season 1/Night Ferry - S01E01 - Low Tide', 'Season 1/Night Ferry - S01E02',
                  'Season 1/Night Ferry - S01E03 - Harbor Watch', 'Season 2/Night Ferry - S02E01 - Back Ashore',
                  'Season 2/Night Ferry - S02E02 - A New Bell', 'Specials/The Making of the Boat'):
            path = card / 'Videos/Night Ferry' / (f + '.mp4')
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'stand-in')
        (card / 'Videos/Night Ferry/Specials/The Making of the Boat.en.srt').write_text(
            '1\n00:01:20,000 --> 00:03:10,000\nThe tide is <i>out</i>.\n')
        # What the daemon's index says of each: two sounds, and one text track
        media = card / 'Videos/.media'
        media.mkdir(exist_ok=True)
        files = sorted(str(f.relative_to(card)) for f in (card / 'Videos').rglob('*.mp4'))
        (media / 'index.tsv').write_text('ZyperOS video index 1\n' + ''.join('\t'.join((
            'video', f, '8', '1766400000', '200000', '640', '360', '24000', 'h264',
            '1\x1fp\x1feng\x1f\x1e2\x1fp\x1fjpn\x1f\x1e', '3\x1ft\x1fjpn\x1f\x1e')) + '\n' for f in files))
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-video-pages: {len(fails)} failed (logs and shots in {tmp})')
        return 1
    print('check-video-pages: the Videos page and its lists, a show\'s seasons on L1 and R1, what is watched and what '
          'comes next, the card that names it, played and hidden, and a started video going on')
    return 0


if __name__ == '__main__':
    sys.exit(main())
