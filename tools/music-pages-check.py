#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-music-pages: MP4's music pages walked on the real launcher (DESIGN.md
11.92): desk mode in SDL's dummy window, as check-mp4quit runs it, on the
README's media card against check-pico8-mp4's stand-in daemon.

SELECT opens MP4 on its Library; Artists opens the artists, an artist its
page (All Songs, then its albums), an album its songs. All Songs has the
cover of the song under the cursor. A on a song plays the
album from it and opens Now Playing; Up there opens Lyrics, the song's words
from the .lrc file beside it, and Down goes back; B goes back to the album. X on another
song opens its details, and Play Next puts it after the song playing: SELECT
opens Now Playing from the page, R1 there plays the song put next, and R1
again the song that was next before. X there opens the song's details, whose
Sleep Timer A turns from Off to End of Song. Down on Now Playing opens Up Next;
SELECT there, and on Now Playing, closes that screen alone
(back to the album's page, not out of MP4). Search in the Library takes words on
the keyboard and lists the songs they find. MENU on a page is MP4's menu,
whatever system SELECT was pressed on. Y on a song makes it a favorite,
written to Music/Playlists/Favorites.m3u8 as a line a computer's player
reads, and Playlists lists the favorites with that song. B from page to page
leaves MP4 to the home. A favorite moved up in the favorites keeps its place
when the next favorite changes, and the record of what was played keeps what
another process counted. Playlists has Menu Music where the card's Menu Music
folder has songs, and A on it plays them. A song's details on a playlist's
page moves it up, with Move Down on its first song alone and Move Up on its
last, and X on one
of the card's own playlists deletes it after a question.

Every wait is for an event, never a time: a string drawn (src/ui.c's "fit:
drawn: "), the screen in front and its row (tools/desk's `state`), a screen's
foot the same in two shots or the same as its earlier shot, what the stand-in
daemon was sent. And no key is sent before what the key before it did is seen:
a page that opens or closes lets go of the presses that came meanwhile
(page_run, plat_input_flush), and two presses of one key read in one pass are
one, so keys sent one behind the other lost some on a busy computer.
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
FOOT = quit_check.FOOT
NAME_ASKED = 'Playlist Name'                          # mp4.pl_name, the keyboard's title
NAME_BAD = 'That name cannot be used. Try another.'   # res/strings/mp4.txt, mp4.pl_name_bad
LIBRARY = 'MP4 / Library'                             # the headings of MP4's pages, as `state` says them
NOW = 'Now Playing'
UP_NEXT = 'Now Playing / Up Next'
LISTS = 'Music / Playlists'
WHOLE = ['Go to Album']   # mp4.more_album: the last row of a song's Details on a page
# A song another process counted in the record of plays (src/mp4plays.h): one this walk never plays
OTHER_PLAY = 'Music/Demo Library/Night Drive/02 Open Road.mp3'
# The middle of the cover at an album page's left, in a shot's pixels (DESIGN.md's music-cover, 320 units
# under the shelf's line): columns and rows inside it, whatever its corners
COVER = (60, 190, 150, 280)


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zymp-m-{os.getpid()}.sock'
    dsock = short / f'zymp-d-{os.getpid()}.sock'
    cdir = short / f'zymp-c-{os.getpid()}'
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
    shots = {}

    def log():
        return logp.read_text(errors='replace')

    def drawn(text):
        return text in walk.drawn_lines(log())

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

    def foot_of(tag):
        want = quit_check.rows(shots[tag], *FOOT)
        return lambda: all(abs(a - b) <= quit_check.NEAR for a, b in zip(quit_check.rows(shot('now'), *FOOT), want))

    def cover():
        """The cover on the page now, None for the empty tile: one color"""
        x0, x1, y0, y1 = COVER
        bpp, img = quit_check.png.load(str(shot('cover')), y1)
        out = [bytes(img[y][x0 * bpp:x1 * bpp]) for y in range(y0, y1)]
        return out if len({row[i:i + bpp] for row in out for i in range(0, len(row), bpp)}) > 1 else None

    def same(a, b):
        return bool(a and b) and all(abs(x - y) <= quit_check.NEAR for r, q in zip(a, b) for x, y in zip(r, q))

    def cover_at(row, was=()):
        """The cover once the cursor is on `row` and the cover stands: in, the same in two shots, and none of
        `was`. None, a failure said, when it never does"""
        seen = [None]

        def ok():
            seen.append(cover())
            return (desk_walk.state().get('cursor') == row and same(seen[-1], seen[-2]) and
                    not any(same(seen[-1], w) for w in was))
        return seen[-1] if waited(ok, f'the cover of the song on row {row + 1}') else None

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-30:]))
        return False

    def key(k):
        walk.tap(dsock, k)

    def plays():
        """The songs the daemon was told to play, in order, by their files' names"""
        out = []
        for line in list(daemon.got):
            f = line.split('\t')
            if f[0] == 'PLAY':
                path = next((x[5:] for x in f[1:] if x.startswith('path=')), '')
                out.append(path.rsplit('/', 1)[-1])
        return out

    def keep(tag):
        """The screen as it is, kept as a picture where MUSIC_PAGES_SHOTS says (a look at the pages)"""
        if os.environ.get('MUSIC_PAGES_SHOTS'):
            walk.ask(dsock, f'shot {Path(os.environ["MUSIC_PAGES_SHOTS"]) / (tag + ".png")}')

    def played(n, name):
        return lambda: len(plays()) >= n and plays()[n - 1] == name

    fav = card / 'Music/Playlists/Favorites.m3u8'
    record = card / 'Music/.media/plays.tsv'

    def fav_songs():
        """The favorites' file: its songs' file names, in the file's order"""
        return [l.rsplit('/', 1)[-1] for l in fav.read_text().split('\n') if l and not l.startswith('#')]

    def recorded(name):
        return record.is_file() and name in record.read_text()

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        desk_walk = walk.Walk(dsock, p, logp)

        def details():
            """X on the song under the cursor: the rows of its Details, read off the cursor by the
            desk's `state`, which goes round them and back to the first. Not by what was drawn: the
            log has each string once a run, and an earlier part of this walk may have drawn it.
            A list read whole ends with Go to Album (WHOLE)"""
            return desk_walk.rows() if desk_walk.step('x', focus='Play Next') else []

        def cursor():
            return desk_walk.state().get('cursor')

        def front(screen, focus=None):
            """`screen` is in front, by its whole heading ("Now Playing" is not "Now Playing / Up
            Next"), the cursor on `focus` where one is given"""
            s = desk_walk.state()
            return s.get('screen') == screen and focus in (None, s.get('focus'))

        def to(k, what, screen, focus=None):
            """`k`, then `screen` in front as front() says"""
            key(k)
            return waited(lambda: front(screen, focus), what)

        def moved(k, what, times=1):
            """`k` so many times, each once the one before has moved the cursor"""
            for _ in range(times):
                was = cursor()
                key(k)
                if not waited(lambda: cursor() != was, what):
                    return False
            return True

        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn') and
                  waited(on_screen('home'), 'the home on the screen'))
            if ok:
                key('select')
                ok = waited(lambda: drawn('MP4 / Library'), 'SELECT: MP4 opens on its Library')
            check(ok, 'SELECT from the home opens the Library')
            if ok:
                # No song plays: the rows are Playlists, then Artists
                ok = to('down', 'Down: Artists', LIBRARY, 'Artists')
            if ok:
                key('a')
                ok = waited(lambda: drawn('Music / Artists'), 'A on Artists: the artists')
            if ok:
                key('a')
                ok = waited(lambda: drawn('All Songs'), 'A on an artist: its page, All Songs first')
            check(ok, 'Artists, then an artist: All Songs and its albums')
            if ok:
                # All Songs is three albums' songs, three each: the cover is the album of the song under the
                # cursor. The page had the first song's for the whole list
                key('a')
                ok = waited(lambda: desk_walk.at('Demo Library / All Songs', 'First Light'), 'A on All Songs: its page')
            if ok:
                first = cover_at(0)
                ok = bool(first)
            if ok:
                key('down')
                check(same(cover_at(1), first), 'All Songs: the next song of the album has the same cover')
                key('down')
                key('down')
                second = cover_at(3, was=[first])
                check(second, 'the first song of the next album has that album\'s cover')
                key('up')
                check(same(cover_at(2, was=[second] if second else ()), first), 'and Up again, the first album\'s')
                # Held to the end of the list: the last album's, once the cursor rests there
                walk.ask(dsock, 'press down')
                last = waited(lambda: desk_walk.state().get('cursor') == 8, 'Down held: the last song')
                walk.ask(dsock, 'release down')
                check(last and cover_at(8, was=[c for c in (first, second) if c]),
                      'Down held to the last song: the last album\'s cover once it rests')
                key('b')
                ok = waited(lambda: desk_walk.at('Artists / Demo Library', 'All Songs'), 'B: the artist\'s page again')
            if ok:
                ok = moved('down', 'Down: its first album')
            if ok:
                key('a')
                ok = waited(lambda: desk_walk.at('Demo Library / First Light', 'First Light'),
                            'A on its first album: the album\'s songs')
                album = desk_walk.state().get('screen')
            check(ok and not plays(), 'an album opens on its songs, and plays nothing yet')
            if ok:
                key('a')
                ok = (waited(played(1, '01 First Light.mp3'), 'A on the first song: PLAY sent for it') and
                      waited(lambda: drawn('Pause') and front(NOW), 'Now Playing drawn, playing'))
            check(ok, 'A on a song plays the album from it and opens Now Playing')
            if ok:
                # The record of what was played has the song. Another process then counts a
                # song of its own in the file, as MP4's follower does beside your PICO-8: the
                # next song this launcher counts must not write its older copy over that
                ok = waited(lambda: recorded('01 First Light.mp3'), 'the song that started is in the record of plays')
                if ok:
                    part = record.with_name('plays.tsv.other')
                    part.write_text(record.read_text() + f'play\t7\t1798000000\t{OTHER_PLAY}\n')
                    os.replace(part, record)
            if ok:
                # Up: the song's words, from the .lrc file beside it; Down goes back to the tape
                key('up')
                ok = waited(lambda: drawn('Kettle on, the street is still'), 'Up on Now Playing: the Lyrics page')
            check(ok, 'Up on Now Playing opens Lyrics, read from the song\'s .lrc file')
            keep('lyrics')
            if ok:
                ok = (to('down', 'Down on the Lyrics: Now Playing', NOW) and
                      to('b', 'B: the album\'s page again', album, 'First Light') and
                      waited(on_screen('album'), 'the album\'s page on the screen'))
            if ok:
                # The third song put next: it plays before the second
                ok = (to('down', 'Down: the second song', album, 'Open Road') and
                      to('down', 'Down: the third song', album, 'Home Again'))
            if ok:
                key('x')
                ok = waited(lambda: desk_walk.at(focus='Play Next'), 'X on a song: its details')
            if ok:
                key('a')
                ok = waited(lambda: drawn('Plays next'), 'Play Next: said in the pill')
            check(ok and len(plays()) == 1, 'X opens a song\'s details, and Play Next plays nothing by itself')
            keep('said-next')
            if ok:
                ok = waited(lambda: front(album, 'Home Again') and foot_of('album')(), 'the album\'s page under its details again')
            if ok:
                ok = to('select', 'SELECT: Now Playing over the page', NOW)
            check(ok, 'SELECT opens Now Playing from a page')
            if ok:
                key('r1')
                ok = waited(played(2, '03 Home Again.mp3'), 'R1: the song put next plays')
            check(ok, 'the song put next plays after the one playing')
            if ok:
                ok = waited(lambda: recorded('03 Home Again.mp3'), 'the next song that started is in the record too')
                check(ok and f'play\t7\t1798000000\t{OTHER_PLAY}' in record.read_text(),
                      'and the record keeps what another process counted meanwhile')
            if ok:
                key('r1')
                ok = waited(played(3, '02 Open Road.mp3'), 'R1 again: the song that was next before')
            check(ok, 'then the album goes on from where it was')
            if ok:
                # X on Now Playing: the song's details, the Sleep Timer its last row, which A turns
                key('x')
                ok = waited(lambda: drawn('Sleep Timer'), 'X on Now Playing: Details, with the Sleep Timer')
            if ok:
                key('up')              # round from the top to the last row
                ok = waited(lambda: desk_walk.at(focus='Sleep Timer'), 'Up: round to the Sleep Timer')
            for word in ('15 min', '30 min', '60 min', 'End of Song'):
                if ok:
                    key('a')
                    ok = waited(lambda: drawn(word), f'A on Sleep Timer: {word}')
            check(ok and drawn('30 min') and drawn('60 min'),
                  'the Sleep Timer in Now Playing\'s details turns from Off through 15, 30 and 60 minutes to End of Song')
            keep('sleep')
            if ok:
                key('a')               # Off again, a word drawn before: `state` answered twice, the
                desk_walk.state()      # press has been acted on by then (deskwalk.py, Walk.rows)
                desk_walk.state()
                ok = to('b', 'B: Now Playing again', NOW)
            if ok:
                ok = to('down', 'Down on Now Playing: Up Next', UP_NEXT)
            check(ok, 'Down on Now Playing opens Up Next')
            keep('up-next')
            if ok:
                # X on a song that waits: its details, Remove from Up Next its first row
                ok = moved('down', 'Down: the song that waits')
            if ok:
                key('x')
                ok = waited(lambda: desk_walk.at(focus='Remove from Up Next'), 'X on Up Next: the song\'s details')
            if ok:
                key('a')
                ok = waited(lambda: drawn('Removed from Up Next') and front(UP_NEXT), 'A on its first row: said so')
            check(ok, 'X on Up Next opens the song\'s details, and Remove from Up Next takes it out')
            if ok:
                ok = (to('select', 'SELECT on Up Next: Now Playing', NOW) and
                      to('select', 'SELECT on Now Playing: the album\'s page, MP4 still open', album) and
                      waited(foot_of('album'), 'the album\'s page as it was'))
            check(ok, 'SELECT on Up Next and on Now Playing closes that screen alone')
            if ok:
                # Y on the page's song (the third, where the cursor was left): a favorite,
                # kept as a playlist a computer reads
                key('x')
                ok = (waited(lambda: desk_walk.at(focus='Play Next'), 'X on the page\'s song: its Details') and
                      moved('down', 'Down to Favorite', 3))   # Play Next, Add to Up Next, Add to Playlist: Favorite
            if ok:
                key('a')
                ok = (waited(lambda: drawn('Added to Favorites'), 'Favorite in a song\'s details: said in the pill') and
                      waited(lambda: fav.is_file() and '../Demo Library/' in fav.read_text() and
                             '03 Home Again.mp3' in fav.read_text(), 'the favorite written to Favorites.m3u8'))
            check(ok, 'Favorite in a song\'s details makes it one, a line of Music/Playlists/Favorites.m3u8')
            if ok:
                # The album, the artist, the artists: the Library. A song plays: Now Playing,
                # Playlists, Artists (the cursor's row)
                ok = (waited(lambda: front(album), 'the album\'s page under the Details again') and
                      waited(lambda: desk_walk.step('b', 'Artists / '), 'B: the artist') and
                      to('b', 'B: the artists', 'Music / Artists') and
                      to('b', 'B: the Library', LIBRARY, 'Artists') and
                      to('up', 'Up: Playlists', LIBRARY, 'Playlists') and
                      to('a', 'A on Playlists: the playlists', LISTS))
            if ok:
                key('a')               # its first row, the favorites
                ok = (waited(lambda: drawn('Playlists / Favorites'), 'A on Favorites: its page') and
                      waited(lambda: drawn('3 songs'), 'the favorites: the card\'s two and the new one') and
                      waited(on_screen('favs'), 'the favorites on the screen'))
            check(ok and fav_songs() == ['01 First Light.mp3', '02 Open Road.mp3', '03 Home Again.mp3'],
                  'Playlists lists the favorites: the two the card had, then the new one')
            if ok:
                # The second favorite moved up by its details, then the third one taken out of
                # the favorites. The file keeps the order the move gave it: the favorites
                # held in memory had the order from before the move, and the next change
                # to the favorites wrote that order back over the file
                ok = (waited(lambda: desk_walk.step('down', 'Playlists / Favorites', 'Open Road'), 'Down: the second favorite') and
                      waited(lambda: desk_walk.step('x', focus='Play Next'), 'X on the second favorite: its Details'))
            if ok:
                # Play Next, Add to Up Next, Add to Playlist, Remove Favorite: Move Up
                ok = moved('down', 'Down to Move Up', 4) and waited(lambda: desk_walk.at(focus='Move Up'), 'on Move Up')
            if ok:
                key('a')
                ok = (waited(lambda: fav_songs()[:2] == ['02 Open Road.mp3', '01 First Light.mp3'],
                             'Move Up: the second favorite first in the file') and
                      waited(foot_of('favs'), 'the favorites\' page under the details again'))
            if ok:
                # The cursor went up with the song: the third favorite is two rows under it
                ok = (waited(lambda: desk_walk.step('down', 'Playlists / Favorites', 'First Light'), 'Down: the other one') and
                      waited(lambda: desk_walk.step('down', 'Playlists / Favorites', 'Home Again'), 'Down: the third favorite') and
                      waited(lambda: desk_walk.step('x', focus='Play Next'), 'X on the third favorite: its Details'))
            if ok:
                ok = moved('down', 'Down to Remove Favorite', 3)   # Play Next, Add to Up Next, Add to Playlist
            if ok:
                key('a')
                ok = (waited(lambda: '03 Home Again.mp3' not in fav_songs(), 'Remove Favorite: out of the file') and
                      waited(lambda: front('Playlists / Favorites'), 'the favorites\' page again'))
            check(ok and fav_songs() == ['02 Open Road.mp3', '01 First Light.mp3'],
                  f'a favorite taken out after a Move Up leaves the order the move gave ({fav_songs()})')
            if ok:
                # Menu Music, the row over New Playlist: Up from the favorites goes round to it.
                # A plays the Menu Music folder's songs, which are no songs of the library
                ok = (to('b', 'B: the playlists again', LISTS) and
                      waited(on_screen('lists'), 'the playlists on the screen'))
            if ok:
                # New Playlist, the last row: Up from the favorites goes round to it. A name a
                # file cannot have, here none at all, is said, and the name is asked for again:
                # MENU on that keyboard gives the playlist up. No list was read for such a
                # name, and what was not read must not be freed
                ok = (to('up', 'Up: round to New Playlist', LISTS, 'New Playlist') and
                      to('a', 'A on New Playlist: the keyboard', NAME_ASKED))
            if ok:
                # The message goes by itself after its hold (DS_MS_HOLD_LONG), and a shot on a
                # busy computer can come after that: no shot is asked to catch it. The log keeps
                # what it said. The keyboard that asks again is a new one, its cursor on the key
                # each keyboard opens on: this one's cursor is moved off that key first
                opens_on = cursor()
                key('right')
                ok = waited(lambda: desk_walk.at(NAME_ASKED) and cursor() != opens_on, 'Right on the keyboard: the next key')
            if ok:
                key('start')
                ok = waited(lambda: drawn(NAME_BAD), 'START with no name: said')
            check(ok, 'New Playlist says a name a file cannot have')
            if ok:
                ok = waited(lambda: desk_walk.at(NAME_ASKED) and cursor() == opens_on, 'after the message: the keyboard again')
            if ok:
                key('menu')
                ok = waited(lambda: desk_walk.at('Music / Playlists', 'New Playlist'), 'MENU on the keyboard: the playlists again')
            check(ok, 'and asks for the name again, until MENU gives the playlist up')
            if ok:
                ok = to('up', 'Up: Menu Music', LISTS, 'Menu Music')
            if ok:
                key('a')
                ok = waited(lambda: played(4, 'Tune A.mp3')() and front(NOW), 'A on Menu Music: PLAY sent for its first song')
                sent = [l for l in daemon.got if l.startswith('PLAY') and 'Tune A.mp3' in l]
                if ok:
                    key('r1')          # the folder's next song
                    ok = waited(played(5, 'Tune B.mp3'), 'R1: Menu Music\'s second song')
                check(ok and sent and '/Menu Music/Tune A.mp3' in sent[-1],
                      'Playlists has Menu Music, which plays the Menu Music folder\'s songs in the player (Board 18)')
            if ok:
                ok = (to('select', 'SELECT: Now Playing closes, the playlists', LISTS, 'Menu Music') and
                      waited(foot_of('lists'), 'the playlists as they were'))
            if ok:
                # Road Trip, one of the card's own, the row over Menu Music: its second song moved
                # up by its details, then the playlist deleted by X on its row, its songs untouched
                road = card / 'Music/Playlists/Road Trip.m3u8'
                ok = (to('up', 'Up: Road Trip', LISTS, 'Road Trip') and
                      to('a', 'A on Road Trip: its page', 'Playlists / Road Trip', 'First Light'))
            if ok:
                rows = details()
                check(rows[-1:] == WHOLE and 'Move Down' in rows and 'Move Up' not in rows,
                      f'a playlist\'s first song can move down, and not up ({rows})')
                ok = (waited(lambda: desk_walk.step('b', 'Playlists / Road Trip', 'First Light'), 'B: its page again') and
                      waited(lambda: desk_walk.step('down', 'Playlists / Road Trip', 'Open Road'), 'Down: its second song'))
            if ok:
                rows = details()
                check(rows[-1:] == WHOLE and 'Move Up' in rows and 'Move Down' not in rows,
                      f'a playlist\'s last song can move up, and not down ({rows})')
                ok = waited(lambda: desk_walk.at(focus='Play Next'), 'its Details, on the first row again')
            if ok:
                # Play Next, Add to Up Next, Add to Playlist, Favorite, Remove: Move Up
                ok = moved('down', 'Down to Move Up', 5) and waited(lambda: desk_walk.at(focus='Move Up'), 'on Move Up')
            if ok:
                key('a')
                ok = (waited(lambda: road.read_text().split('\n')[1].endswith('02 Open Road.mp3'),
                             'Move Up: the song first in the playlist\'s file') and
                      waited(lambda: front('Playlists / Road Trip'), 'its page again'))
            check(ok, 'Move Up in a song\'s details moves it a place up in its playlist')
            if ok:
                # Its foot has X Details here, the row being one of the card's own
                ok = (to('b', 'B: the playlists again', LISTS, 'Road Trip') and
                      waited(on_screen('lists-own'), 'the playlists on the screen'))
            if ok:
                key('x')
                ok = waited(lambda: drawn('Delete Playlist') and drawn('Rename Playlist'), 'X on Road Trip: Rename and Delete')
            if ok:
                ok = moved('down', 'Down: Delete Playlist')
            if ok:
                key('a')
                ok = waited(lambda: drawn('Delete Road Trip? Its songs stay on the card.'), 'Delete Playlist asks first')
            if ok:
                ok = moved('right', 'Right: from Cancel to Delete')
            if ok:
                key('a')
                ok = waited(lambda: not road.exists(), 'Delete: the playlist\'s file gone')
            check(ok and (card / 'Music/Demo Library/First Light/02 Open Road.mp3').exists(),
                  'X on a playlist of the card\'s own deletes it after a question, and never a song')
            if ok:
                ok = (waited(lambda: front(LISTS), 'the playlists again, without it') and
                      to('b', 'B: the Library', LIBRARY) and
                      waited(on_screen('library'), 'the Library on the screen'))
            if ok:
                # MENU on a page is MP4's menu, over the page: SELECT was pressed on a games
                # system, whose rows (its Core) are not these
                key('menu')
                ok = waited(lambda: drawn('Player Look'), 'MENU on the Library: MP4\'s rows')
                check(ok and not drawn('Core'),
                      'MENU on a page of the Library is MP4\'s menu, whatever system SELECT was pressed on')
                keep('menu')
                if ok:
                    ok = (to('b', 'B: the Library again', LIBRARY) and
                          waited(foot_of('library'), 'the Library as it was'))
            if ok:
                # Search, the row over Shuffle All: Up from Playlists goes round to it. The keyboard
                # opens on Q, and Q typed finds the songs of the album Quiet Hours
                ok = (moved('up', 'Up to Search', 3) and
                      waited(lambda: front(LIBRARY, 'Search'), 'Up from Playlists: round to Search') and
                      to('a', 'A on Search: the keyboard', 'Search'))
            if ok:
                key('a')
                ok = waited(lambda: desk_walk.state().get('focus', '').lower() == 'q', 'A on the keyboard: Q typed')
            if ok:
                key('start')
                ok = waited(lambda: drawn('Music / Search'), 'START: what it found')
            check(ok and drawn('q'), 'Search in the Library finds songs by what is typed, their album\'s name too')
            keep('search')
            if ok:
                ok = (to('b', 'B: the keyboard again, the words still in it', 'Search') and
                      to('menu', 'MENU on the keyboard: the Library again', LIBRARY) and
                      waited(foot_of('library'), 'the Library as it was'))
            if ok:
                key('b')
                ok = waited(foot_of('home'), 'B from the Library: the home')
            check(ok, 'B from page to page leaves MP4 to the home')
            check(not any(l.split('\t')[0] == 'STOP' for l in daemon.got), 'and the song plays on behind it')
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
        print('check-music-pages: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-musicpages-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        # The first song's words, as a computer's player keeps them: a line a time
        # A playlist of the card's own, as a computer's player writes one
        (card / 'Music/Playlists').mkdir(parents=True, exist_ok=True)
        (card / 'Music/Playlists/Road Trip.m3u8').write_text(
            '#EXTM3U\n../Demo Library/First Light/01 First Light.mp3\n../Demo Library/First Light/02 Open Road.mp3\n')
        # Two favorites the card has already, in the order a computer's player wrote them
        (card / 'Music/Playlists/Favorites.m3u8').write_text(
            '#EXTM3U\n../Demo Library/First Light/01 First Light.mp3\n../Demo Library/First Light/02 Open Road.mp3\n')
        # Two songs for the menus, in the folder of their own
        (card / 'Menu Music').mkdir(exist_ok=True)
        for tune in ('Tune A.mp3', 'Tune B.mp3'):
            shutil.copy(card / 'Music/Demo Library/First Light/01 First Light.mp3', card / 'Menu Music' / tune)
        (card / 'Music/Demo Library/First Light/01 First Light.lrc').write_text(
            '[ar:Demo Library]\n[00:08.00]Kettle on, the street is still\n[00:14.50]Blue behind the window sill\n')
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-music-pages: {len(fails)} failed (logs and shots in {tmp})')
        return 1
    print('check-music-pages: the Library, an artist, an album, a song played, Lyrics, Play Next, the Sleep Timer, '
          'Up Next, SELECT closing one screen, a favorite, the favorites\' order kept, the plays another process counted kept, Menu Music, MP4\'s menu on a page, Search, and B back to the home')
    return 0


if __name__ == '__main__':
    sys.exit(main())
