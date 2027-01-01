#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Walk the MP4 card and the Quick Settings shortcut on the dummy display.
The player's socket, the card, the two databases and every setting are temporary.
"""
import importlib.machinery
import importlib.util
import os
import sqlite3
import shutil
from contextlib import ExitStack, closing
from pathlib import Path
import subprocess
import tempfile

import deskwalk as dw

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / 'build-native/zyperos'
HOME = 'MP4 / Library'
VIDEOS = 'MP4 / Videos'
SHOW = 'Cloud Post'
MUSIC = 'MP4 / Music'
EP = 'Videos/Cloud Post/Season 2/S02E02 - The Blue Parcel.mp4'


def module(name, file):
    loader = importlib.machinery.SourceFileLoader(name, str(ROOT / 'tools' / file))
    spec = importlib.util.spec_from_loader(name, loader)
    obj = importlib.util.module_from_spec(spec)
    loader.exec_module(obj)
    return obj


video = module('video_walk', 'video-pages-check.py')
desk = module('desk', 'desk')
rs = module('rs', 'readme-shots.py')
resume = module('mp4resume', 'mp4resume-start.py')


class Player(video.Daemon):
    def command(self, line):
        if line.startswith('PLAY\t') and 'paused=1' in line.split('\t'):
            resume.Player.command(self, line)
        else:
            super().command(line)

    def send(self, line):
        if '/Videos/' in self.file:
            super().send(line)
        else:
            video.quit_check.Daemon.send(self, line)


def run(tmp, device, only=False, saved_song=False, case=None):
    entry = case and case.startswith('entry-')
    if entry:
        saved_song = case in ('entry-saved', 'entry-playing', 'entry-paused')
        only = case == 'entry-video'
    fault = case if case in ('locked', 'missing', 'absent', 'held') else None
    if fault:
        case = 'follow'
    card = tmp / 'card'
    rs.card_dirs(card)
    desk.card_sounds(card)
    paths = [EP, 'Videos/Cloud Post/Season 1/S01E01 - Wind Map.mp4',
             'Videos/Cloud Post/Season 2/S02E01 - First Light.mp4',
             'Videos/Music Videos/Mira Vale/01 Violet Exit.mp4',
             'Videos/Music Videos/Mira Vale/02 Static Bloom.mp4',
             'Videos/Tape Box/Ferry Ride.mp4']
    if not only:
        paths += ['Music/Mira Vale/Evening Mile/01 Violet Exit.mp3',
                  'Audiobooks/Eva Shaw/The Signal House/01 Signal.mp3']
    if case == 'artist-queue':
        paths.append('Music/Mira Vale/Sunrise/01 Glass Moon.mp3')
    if case in ('playlist', 'quick'):
        paths.append('Music/Other/Elsewhere/01 Road.mp3')
    media = paths[3:5] if case == 'clip' else paths[-1:] if case == 'entry-book' else paths
    if case == 'books':
        second_file = 'Audiobooks/Eva Shaw/The Signal House/02 Dawn.mp3'
        media = [paths[-1], second_file, 'Audiobooks/Tim Bay/North/01 North.mp3']
    for name in media:
        path = card / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(b'fixture')
    rs.set_settings(card, {'tour.done': '1', 'bgm.popup': 'off', 'video.' + EP: '81.0', 'videoseen.' + EP: '2',
                           'video.' + paths[3]: '76.0', 'video.' + paths[4]: '77.0',
                           'videoseen.' + paths[3]: '9', 'videoseen.' + paths[4]: '10',
                           'book.Audiobooks/Eva Shaw/The Signal House': '75.0\t01 Signal.mp3'}, True)
    if case == 'books':
        rs.set_settings(card, {'book.Audiobooks/Eva Shaw/The Signal House': '75.0\t02 Dawn.mp3',
                               'bookspeed.Audiobooks/Eva Shaw/The Signal House': '1.25'}, True)
    if case in ('film-restart', 'film-cancel'):
        (card / 'Videos/Zulu.mp4').touch()
        rs.set_settings(card, {'video.' + paths[5]: '120.0', 'videoseen.' + paths[5]: '4'}, True)
    if case in ('cinema', 'records'):
        art = ROOT / 'design/illustrations/mp4'
        shutil.copyfile(art / 'posters/cloud-post.jpg', card / 'Videos/Cloud Post/poster.jpg')
        (card / 'Videos/Cloud Post/description.txt').write_text('Ira delivers the mail above the clouds.')
        (card / 'Videos/Tape Box/Ferry Ride.txt').write_text('One last trip across the bay.')
        shutil.copyfile(art / 'albums/evening-mile.jpg', card / 'Music/Mira Vale/Evening Mile/cover.jpg')
        shutil.copyfile(art / 'clips/violet-exit.jpg', (card / paths[3]).with_suffix('.jpg'))
        rs.set_settings(card, {'mp4.look': 'cassette'}, True)
    if case == 'pt-BR':
        rs.set_settings(card, {'language': 'pt-BR'}, True)
    if saved_song:
        rs.set_settings(card, {'mp4.resume': 'paused\talbum\t67.0\t' + paths[-2]}, True)
    if case in ('playlist', 'quick'):
        track = paths[6]
        rs.set_settings(card, {'mp4.resume': f'paused\tlist\t0.0\t{track}'}, True)
        (card / 'Music/.media').mkdir(parents=True, exist_ok=True)
        (card / 'Music/.media/resume-queue').write_text(
            'ZMQ1\nid\t1.1.000000001\nstate\tpaused\nat\t0.0\nmode\t0\nseed\t1\nbook\t0\nvideos\t0\n'
            f'names\t1\nall\t0\nspeed\t1.00\nroot\t{card}\nartist\t\nalbum\t\nn\t2\npos\t0\norder\t0 1\n'
            f'track\t{track}\ntrack\t{paths[-1]}\n')
    if case == 'boot':
        rs.set_settings(card, {'mp4.resume': 'playing\talbum\t91.0\t' + paths[4]}, True)
    if case in ('position', 'follow', 'parent'):
        rs.set_settings(card, {'video.' + paths[5]: '300.0', 'videoseen.' + paths[5]: '4'}, True)

    def folder_rule(name, kind):
        library = card / 'shared/.zyperos/library.db'
        library.parent.mkdir(parents=True, exist_ok=True)
        with closing(sqlite3.connect(library)) as db, db:
            db.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)')
            db.execute('INSERT OR REPLACE INTO settings VALUES(?,?)', ('mp4.folder.Videos/' + name, str(kind)))

    if case == 'parent':
        season = card / 'Videos/Tape Box/Season 1'
        season.mkdir()
        (season / 'S01E01 - Morning.mp4').write_bytes(b'fixture')
        folder_rule('Tape Box/Season 1', 1)  # Music Videos
    sock, msock, flags, ctl = (tmp / f for f in ['d', 'm', 'flags', 'ctl'])
    flags.mkdir()
    ctl.mkdir()
    daemon = Player(str(msock), str(card / 'Videos/none.mp4'))
    daemon.len = 600.0
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software', SDL_AUDIODRIVER='dummy',
               ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_MP4_SOCKET=str(msock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(ctl), ZYPEROS_EQ_FILE=str(tmp/'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    log = tmp / 'launcher.log'
    # Make only the library unavailable. The separate position database
    # must remain writable throughout the handover.
    blocked = ExitStack()
    libfile = card / 'shared/.zyperos/library.db'
    if fault:
        folder_rule('Tape Box', 3)
        if fault in ('missing', 'absent'):
            saved = libfile.with_suffix('.saved')
            libfile.rename(saved)
            blocked.callback(saved.rename, libfile)
            if fault == 'missing':
                libfile.mkdir()
                blocked.callback(libfile.rmdir)
        else:
            owner = blocked.enter_context(closing(sqlite3.connect(libfile)))
            owner.execute('PRAGMA locking_mode=EXCLUSIVE')
            owner.execute('PRAGMA journal_mode=WAL')
            owner.execute('BEGIN EXCLUSIVE')
    with log.open('w') as out:
        args = ['--mp4-follow'] if case == 'follow' else ['--device', device]
        p = subprocess.Popen([str(BIN), *args], env=env, stdout=out, stderr=subprocess.STDOUT)
        w = dw.Walk(sock, p, log)

        def expect(screen, focus=None):
            def seen():
                state = w.state()
                return state.get('screen') == screen and (focus is None or state.get('focus') == focus)
            if not dw.until(lambda: p.poll() is not None or seen()) or p.poll() is not None:
                raise AssertionError((screen, focus, w.state(), log.read_text(errors='replace')[-1000:]))

        def step(key, screen, focus=None):
            assert w.press(key)
            expect(screen, focus)

        def plays():
            return [dict(pair.split('=', 1) for pair in row.split('\t')[1:] if '=' in pair)
                    for row in list(daemon.got) if row.startswith('PLAY\t')]

        def shot(name):
            if os.environ.get('MP4_HOME_SHOTS'):
                dest = Path(os.environ['MP4_HOME_SHOTS']) / (device + '-' + name + '.png')
                dw.ask(sock, f'shot {dest}')

        def setting(key):
            with closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True)) as db:
                row = db.execute("SELECT value FROM settings WHERE key=?", (key,)).fetchone()
                return row[0] if row else None

        def position():
            return float(setting('video.' + paths[5]))

        def video_tools():
            step('a', VIDEOS + ' / All')
            step('down', VIDEOS, 'Shuffle Clips')

        def folder(name):
            if not w.at(HOME, 'Videos'):
                step('down', HOME, 'Videos')
            video_tools()
            step('down', VIDEOS, 'Music Videos')
            assert w.to('right', 'Folders', VIDEOS)
            step('a', 'MP4 / Folders / Videos')
            assert w.to('down', name)

        def retype(folder, before, after):
            step('x', 'Folder Type', before)
            assert w.to('down', after, 'Folder Type')
            step('a', 'MP4 / Folders / Videos', folder)

        try:
            if case == 'follow':
                # The menu changes the type after the follower's initial scan.
                # Hand it the same file as a playing clip, as the menu does.
                assert dw.until(lambda: 'beside the program' in w.text()), w.text()
                if fault == 'absent':
                    assert not libfile.exists(), 'the follower created a replacement library'
                if fault != 'held':
                    blocked.close()

                def hand_over(kind, at):
                    if fault == 'held' and kind == 1:
                        # The new rule is committed, but the follower cannot
                        # read it until the exclusive owner lets go.
                        owner.execute("UPDATE settings SET value='1' WHERE key='mp4.folder.Videos/Tape Box'")
                        owner.commit()
                    else:
                        folder_rule('Tape Box', kind)
                        with closing(sqlite3.connect(libfile)) as check:
                            value, = check.execute("SELECT value FROM settings WHERE key='mp4.folder.Videos/Tape Box'").fetchone()
                            assert int(value) == kind
                    with daemon.lock:
                        connects = daemon.got.count('<connect>')
                        daemon.file, daemon.state, daemon.at = str(card / paths[5]), 'playing', at
                    tracks = [paths[5], paths[3]] if fault == 'held' and kind == 1 else [paths[5]]
                    order = ' '.join(str(i) for i in range(len(tracks)))
                    new = flags / 'new'
                    new.write_text(f'ZMQ1\nstate\tplaying\nat\t{at}\nmode\t0\nseed\t1\nbook\t0\nvideos\t1\n'
                                   f'each\t{int(kind == 3)}\nnames\t1\nall\t0\nspeed\t1.00\nroot\t{card}\n'
                                   f'artist\t\nalbum\t\nn\t{len(tracks)}\npos\t0\norder\t{order}\n'
                                   + ''.join(f'track\t{path}\n' for path in tracks))
                    new.replace(flags / 'zyperos_mp4_queue')
                    assert dw.until(lambda: daemon.got.count('<connect>') > connects and setting('mp4.resume')), w.text()

                hand_over(1, 90.0)  # Music Videos
                daemon.say('paused')
                assert dw.until(lambda: (setting('mp4.resume') or '').startswith('paused\t')), w.text()
                paused = setting('mp4.resume'), setting('video.' + paths[5])
                daemon.end()
                if fault == 'held':
                    assert dw.until(lambda: len(plays()) == 1), w.text()
                    assert plays()[0]['path'].endswith(paths[3]) and float(plays()[0]['at']) == 0, plays()
                    daemon.end()
                assert dw.until(lambda: setting('mp4.resume') is None), w.text()
                after = setting('video.' + paths[5]), setting('videoseen.' + paths[5])
                assert (paused, after) == (('paused\talbum\t0.0\t' + paths[5], '300.0'), ('300.0', '4')), (paused, after)
                blocked.close()
                hand_over(3, 320.0)  # Films again, in the same follower
                daemon.say('paused')
                assert dw.until(lambda: setting('video.' + paths[5]) == '320.0'), w.text()
                return
            if case == 'boot':
                assert w.up('Now Playing'), w.state()
                assert dw.until(lambda: len(plays()) == 1)
                first = plays()[0]
                assert first.get('paused') == '1' and first['path'].endswith(paths[4]), first
                assert float(first['at']) == 0, first
                assert w.press('r1') and dw.until(lambda: len(plays()) == 2)
                assert plays()[1]['path'].endswith(paths[3]) and float(plays()[1]['at']) == 0, plays()
                return
            assert w.up('systems'), (w.state(), w.text()[-500:])
            assert w.to('right', 'MP4', 'systems'), w.state()
            assert 'No games yet' not in w.drawn(), w.drawn()
            if case == 'books':
                books = 'MP4 / Audiobooks'
                chapters = 'Audiobooks / The Signal House'
                step('a', HOME, 'The Signal House')
                step('x', chapters, 'Dawn')
                step('b', HOME, 'The Signal House')
                step('down', HOME, 'Audiobooks')
                step('a', books, 'The Signal House')
                step('down', books, 'North')
                step('up', books, 'The Signal House')
                step('x', chapters, 'Dawn')
                step('b', books, 'The Signal House')
                assert not plays()
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1)
                assert plays()[0]['path'].endswith(second_file) and float(plays()[0]['at']) == 75
                assert float(plays()[0]['speed']) == 1.25
                step('b', chapters, 'Dawn')
                step('a', 'Now Playing')
                step('b', chapters, 'Dawn')
                assert len(plays()) == 1
                step('up', chapters, 'Signal')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2)
                assert plays()[1]['path'].endswith(paths[-1]) and float(plays()[1]['at']) == 0
                assert w.press('r1') and dw.until(lambda: len(plays()) == 3)
                step('b', chapters, 'Dawn')
                step('b', books, 'The Signal House')
                step('b', HOME, 'Audiobooks')
                step('b', 'systems', 'MP4')
                return
            if case in ('film-restart', 'film-cancel'):
                films = VIDEOS + ' / Films'
                step('a', HOME, 'Ferry Ride')
                step('down', HOME, 'Videos')
                video_tools()
                step('down', VIDEOS, 'Music Videos')
                step('right', VIDEOS, 'Shows')
                step('right', VIDEOS, 'Films')
                step('a', films, 'Ferry Ride')
                if case == 'film-cancel':
                    step('x', 'Now Playing')
                    step('b', films, 'Ferry Ride')
                    step('right', films, 'Zulu')
                    step('a', VIDEOS + ' / Zulu')
                    step('b', films, 'Zulu')
                    assert len(plays()) == 1
                else:
                    step('a', VIDEOS + ' / Ferry Ride')
                    assert w.press('x') and dw.until(lambda: w.at(focus='Play from Start')), w.state()
                    step('a', 'Now Playing')
                    assert dw.until(lambda: len(plays()) == 1) and float(plays()[0]['at']) == 0
                    assert w.press('r1') and dw.until(lambda: len(plays()) == 2), plays()
                    assert plays()[1]['path'].endswith('/Zulu.mp4')
                    step('b', films, 'Zulu')
                return
            if case == 'clip-ended':
                clips = VIDEOS + ' / Music Videos'
                step('a', HOME, SHOW)
                step('down', HOME, 'Videos')
                video_tools()
                step('down', VIDEOS, 'Music Videos')
                step('a', clips, 'Static Bloom')
                step('right', clips, 'Violet Exit')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1 and setting('mp4.resume'))
                step('b', clips, 'Violet Exit')
                step('x', 'Music Videos / Up Next', 'Violet Exit')
                daemon.end()
                assert dw.until(lambda: setting('mp4.resume') is None)
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2), plays()
                assert plays()[1]['path'].endswith(paths[3]) and float(plays()[1]['at']) == 0
                return
            if case == 'direct-resume':
                step('a', HOME, SHOW)
                step('down', HOME, 'Videos')
                step('a', VIDEOS + ' / All', SHOW)
                for key, tab, focus in [('r1', 'Shows', SHOW), ('r1', 'Films', 'Ferry Ride')]:
                    step(key, VIDEOS + ' / ' + tab, focus)
                    step('x', 'Now Playing')
                    assert dw.until(lambda: daemon.state == 'playing')
                    assert w.press('a') and dw.until(lambda: daemon.state == 'paused')
                    before = len(plays())
                    step('b', VIDEOS + ' / ' + tab, focus)
                    step('x', 'Now Playing')
                    assert dw.until(lambda: daemon.state == 'playing'), daemon.got
                    assert len(plays()) == before, daemon.got
                    step('b', VIDEOS + ' / ' + tab, focus)
                return
            if case == 'artist-queue':
                albums, artists = MUSIC + ' / Albums', MUSIC + ' / Artists'
                step('a', HOME, SHOW)
                step('down', HOME, 'Videos')
                step('left', HOME, 'Music')
                step('a', albums, 'Evening Mile')
                for tab, total in ((albums, 1), (artists, 2), (albums, 1)):
                    w.afresh()
                    step('x', 'Now Playing')
                    step('down', 'Now Playing / Up Next', 'Violet Exit')
                    assert dw.until(lambda: f'Up Next · 1 / {total}' in w.drawn_afresh()), (total, w.drawn_afresh())
                    if total == 2:
                        step('down', 'Now Playing / Up Next', 'Glass Moon')
                    step('b', 'Now Playing')
                    step('b', tab)
                    if total == 1:
                        step('r1', artists, 'Mira Vale')
                    else:
                        step('l1', albums, 'Evening Mile')
                return
            if case == 'records':
                albums = MUSIC + ' / Albums'
                artists = MUSIC + ' / Artists'
                clips = VIDEOS + ' / Music Videos'
                step('a', HOME, SHOW)
                step('down', HOME, 'Videos')
                step('left', HOME, 'Music')
                assert w.press('a') and dw.until(lambda: w.at(MUSIC))
                assert w.at(albums, 'Evening Mile'), w.state()
                step('r1', artists, 'Mira Vale')
                step('r1', clips, 'Static Bloom')
                step('right', clips, 'Violet Exit')
                assert not plays()
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1)
                assert plays()[0]['path'].endswith(paths[3]) and float(plays()[0]['at']) == 0
                step('b', clips, 'Violet Exit')
                step('left', clips, 'Static Bloom')
                step('x', 'Music Videos / Up Next', 'Violet Exit')
                step('b', clips, 'Static Bloom')
                step('x', 'Music Videos / Up Next', 'Violet Exit')
                step('up', 'Music Videos / Up Next', 'Static Bloom')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2)
                assert plays()[1]['path'].endswith(paths[4]) and float(plays()[1]['at']) == 0
                step('b', clips, 'Static Bloom')
                step('r1', albums, 'Evening Mile')
                step('a', 'Mira Vale / Evening Mile', 'Violet Exit')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 3)
                assert plays()[2]['path'].endswith(paths[6]) and setting('mp4.look') == 'cassette'
                assert w.press('start') and dw.until(lambda: setting('mp4.look') == 'vinyl')
                step('b', 'Mira Vale / Evening Mile', 'Violet Exit')
                step('b', albums, 'Evening Mile')
                step('x', 'Now Playing')
                assert setting('mp4.look') == 'vinyl' and len(plays()) == 3
                step('b', albums, 'Evening Mile')
                step('down', MUSIC)
                step('b', albums, 'Evening Mile')
                # Previewing clips does not replace the song queue until Y.
                step('l1', clips, 'Static Bloom')
                step('x', 'Music Videos / Up Next', 'Static Bloom')
                assert len(plays()) == 3
                step('y', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 4)
                assert '/Music Videos/' in plays()[-1]['path'] and float(plays()[-1]['at']) == 0
                step('b', clips)
                assert w.state()['focus'] in ('Static Bloom', 'Violet Exit')
                step('b', HOME, 'Music')
                return
            if case == 'cinema':
                step('a', HOME, SHOW)
                step('down', HOME, 'Videos')
                video_tools()
                step('down', VIDEOS, 'Music Videos')
                step('right', VIDEOS, 'Shows')
                step('a', VIDEOS + ' / Shows', SHOW)
                assert dw.until(lambda: any('Ira delivers' in x for x in w.drawn())), w.drawn()[-20:]
                step('a', VIDEOS + ' / ' + SHOW, 'The Blue Parcel')
                step('l1', VIDEOS + ' / ' + SHOW, 'Wind Map')
                step('b', VIDEOS + ' / Shows', SHOW)
                step('r1', VIDEOS + ' / Films', 'Ferry Ride')
                step('a', VIDEOS + ' / Ferry Ride')
                assert dw.until(lambda: any('One last trip' in x for x in w.drawn())), w.drawn()[-20:]
                assert not plays()
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1) and plays()[0]['path'].endswith(paths[5])
                step('b', VIDEOS + ' / Films', 'Ferry Ride')
                step('r1', VIDEOS + ' / All')
                step('r1', VIDEOS + ' / Shows', SHOW)
                step('x', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2)
                assert plays()[1]['path'].endswith(EP) and float(plays()[1]['at']) == 81
                step('b', VIDEOS + ' / Shows', SHOW)
                step('b', HOME, 'Videos')
                return
            if case == 'spacing':
                step('a', HOME, SHOW)
                step('down', HOME, 'Videos')
                video_tools()
                step('down', VIDEOS, 'Music Videos')
                for tile in ('Shows', 'Films', 'Folders', 'Recently Added', 'Search'):
                    step('right', VIDEOS, tile)
                issues = [line for line in w.text().splitlines() if 'fit: overflow:' in line]
                assert not issues, issues
                return
            if case == 'pt-BR':
                home, music, videos = 'MP4 / Biblioteca', 'MP4 / Música', 'MP4 / Vídeos'
                step('a', home, SHOW)
                step('down', home, 'Vídeos')
                step('a', videos + ' / Tudo', SHOW)
                step('down', videos, 'Clipes aleatórios')
                step('down', videos, 'Videoclipes')
                assert w.to('right', 'Recentes', videos), w.state()
                step('a', videos + ' / Recentes')
                step('b', videos, 'Recentes')
                step('b', videos + ' / Tudo', SHOW)
                step('b', home, 'Vídeos')
                step('left', home, 'Música')
                step('a', music + ' / Álbuns')
                step('down', music, 'Playlists')
                step('a', 'Música / Playlists')
                step('down', 'Música / Playlists', 'Recentes')
                return
            if entry:
                expected = 'Violet Exit' if saved_song else 'The Signal House' if case == 'entry-book' else SHOW
                direct = case in ('entry-playing', 'entry-paused', 'entry-episode', 'entry-clip')
                step('a', HOME, expected)
                if direct:
                    step('y' if case == 'entry-clip' else 'a', 'Now Playing')
                    assert dw.until(lambda: len(plays()) == 1)
                    if case == 'entry-paused':
                        assert w.press('a') and dw.until(lambda: daemon.state == 'paused')
                    if case == 'entry-clip':
                        expected = 'Violet Exit' if plays()[0]['path'].endswith(paths[3]) else 'Static Bloom'
                    step('b', HOME, expected)
                step('b', 'systems', 'MP4')
                # A fresh opening from the card must show the same item as
                # Back from the shortcut, without restarting or pausing it.
                step('a', HOME, expected)
                reference = w.state()
                step('b', 'systems', 'MP4')
                prior = daemon.state, len(plays()), daemon.got.count('STOP')
                step('select', dw.SHEET)
                assert dw.song_tile(w.sock)
                if direct:
                    step('a', 'Now Playing')
                    assert w.press('b')
                else:
                    assert w.press('a')
                assert dw.until(lambda: w.state().get('screen') not in ('', None, dw.SHEET, 'Now Playing'))
                actual = w.state()
                keys = ('screen', 'focus', 'cursor')
                assert all(reference.get(k) == actual.get(k) for k in keys), (case, reference, actual)
                assert (daemon.state, len(plays()), daemon.got.count('STOP')) == prior
                step('b', 'systems', 'MP4')
                return
            if case in ('quick', 'playlist'):
                step('a', HOME, 'Violet Exit')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1)
                assert plays()[0]['path'].endswith(track) and float(plays()[0]['at']) == 0, plays()
                if case == 'playlist':
                    assert w.press('r1')
                    assert dw.until(lambda: len(plays()) == 2)
                    assert plays()[1]['path'].endswith(paths[-1]), plays()
                else:
                    step('b', HOME, 'Violet Exit')
                    step('x', 'Now Playing / Up Next')
                    step('select', dw.SHEET)
                    assert dw.song_tile(w.sock)
                    step('a', 'Now Playing')
                    step('b', 'Now Playing / Up Next')
                    step('b', HOME, 'Violet Exit')
                return
            if case == 'clip':
                step('a', HOME, 'Shuffle Clips')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1)
                step('b', HOME)
                assert w.state()['focus'] in ('Static Bloom', 'Violet Exit'), w.state()
                step('a', 'Now Playing')
                assert len(plays()) == 1, plays()
                return
            if case == 'parent':
                step('a', HOME, 'Ferry Ride')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1)
                assert plays()[0]['path'].endswith(paths[5]) and float(plays()[0]['at']) == 300, plays()
                step('b', HOME, 'Ferry Ride')
                folder('Tape Box')
                parent = 'MP4 / Folders / Videos/Tape Box'
                step('a', parent, 'Season 1')
                step('x', 'Folder Type', 'Music Videos')
                step('up', 'Folder Type', 'Automatic')
                step('a', parent, 'Season 1')
                step('down', parent, 'Ferry Ride.mp4')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2), (plays(), daemon.got)
                assert plays()[1]['path'] == plays()[0]['path'] and float(plays()[1]['at']) == 300
                # L1 at 300 s seeks to zero. L1 at zero goes to the new season.
                assert w.press('l1') and dw.until(lambda: 'SEEK\tat=0.0' in daemon.got), daemon.got
                assert w.press('l1') and dw.until(lambda: len(plays()) == 3), plays()
                assert plays()[2]['path'].endswith('Season 1/S01E01 - Morning.mp4'), plays()
                return
            if case == 'position':
                step('a', HOME, 'Ferry Ride')
                folder('Tape Box')
                retype('Tape Box', 'Automatic', 'Music Videos')
                step('a', 'MP4 / Folders / Videos/Tape Box', 'Ferry Ride.mp4')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1)
                assert float(plays()[0]['at']) == 0
                with daemon.lock:
                    daemon.at = 90.0
                    daemon.send('POS\tat=90.0\tlen=600.0')
                assert dw.until(lambda: '1:30' in w.drawn())
                assert w.press('a')
                assert dw.until(lambda: (setting('mp4.resume') or '').startswith('paused\t')), daemon.got
                step('b', 'MP4 / Folders / Videos/Tape Box')
                step('b', 'MP4 / Folders / Videos', 'Tape Box')
                assert position() == 300.0
                assert setting('mp4.resume') == 'paused\talbum\t0.0\t' + paths[5], setting('mp4.resume')
                retype('Tape Box', 'Music Videos', 'Films')
                assert setting('mp4.resume') is None
                step('b', VIDEOS, 'Folders')
                step('b', HOME, 'Videos')
                step('y', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2)
                assert position() == 300.0, position()
                step('b', HOME, 'Videos')
                folder('Tape Box')
                step('a', 'MP4 / Folders / Videos/Tape Box', 'Ferry Ride.mp4')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 3)
                assert plays()[2]['path'].endswith(paths[5]) and float(plays()[2]['at']) == 300, plays()
                return
            if case == 'rules':
                step('a', HOME, SHOW)
                step('x', VIDEOS + ' / ' + SHOW, 'The Blue Parcel')
                step('l1', VIDEOS + ' / ' + SHOW, 'Wind Map')
                step('a', 'Now Playing')
                step('b', VIDEOS + ' / ' + SHOW)
                step('b', HOME, SHOW)
                folder(SHOW)
                retype(SHOW, 'Automatic', 'Films')
                step('a', 'MP4 / Folders / Videos/Cloud Post', 'Season 1')
                step('a', 'MP4 / Folders / Videos/Cloud Post/Season 1')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2), plays()
                assert plays()[1]['path'] == plays()[0]['path'], plays()
                daemon.end()
                assert dw.until(lambda: len(plays()) > 2 or w.at('MP4 / Folders / Videos/Cloud Post/Season 1'))
                assert len(plays()) == 2, plays()
                return
            if saved_song:
                step('a', HOME)
                assert w.state()['focus'] == 'Violet Exit', w.state()
                assert not plays()
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 1)
                assert plays()[0]['path'].endswith(paths[-2]) and float(plays()[0]['at']) == 67, plays()
                step('b', HOME, 'Violet Exit')
                step('x', 'Now Playing / Up Next')
                step('b', HOME, 'Violet Exit')
                step('right', HOME, 'The Signal House')
                step('a', 'Now Playing')
                assert dw.until(lambda: len(plays()) == 2)
                assert plays()[1]['path'].endswith(paths[-1]) and float(plays()[1]['at']) == 75, plays()
                step('b', HOME, 'The Signal House')
                print(device, 'paused song at 67 s, Up Next and audiobook at 75 s passed', flush=True)
                return
            step('a', HOME, SHOW)
            shot('home')
            if not only:
                assert w.press('left')
                assert dw.until(lambda: w.at(HOME) and w.state().get('focus') != SHOW)
                assert w.state()['focus'] == 'The Signal House', w.state()
                step('right', HOME, SHOW)
            assert not plays()
            step('x', VIDEOS + ' / ' + SHOW, 'The Blue Parcel')
            step('l1', VIDEOS + ' / ' + SHOW, 'Wind Map')
            step('r1', VIDEOS + ' / ' + SHOW, 'The Blue Parcel')
            step('b', HOME, SHOW)
            assert not plays()
            step('a', 'Now Playing')
            assert dw.until(lambda: len(plays()) == 1)
            assert plays()[0]['path'].endswith(EP) and float(plays()[0]['at']) == 81.0, plays()
            step('b', HOME, SHOW)
            step('down', HOME, 'Videos')
            video_tools()
            shot('videos')
            step('right', VIDEOS, 'Continue Watching')
            step('x', VIDEOS + ' / Continue Watching', SHOW)
            step('b', VIDEOS, 'Continue Watching')
            step('down', VIDEOS, 'Shows')
            step('a', VIDEOS + ' / Shows', SHOW)
            step('down', VIDEOS, 'Shuffle Clips')
            step('down', VIDEOS, 'Music Videos')
            step('a', VIDEOS + ' / Music Videos')
            assert w.state()['focus'] in ('Static Bloom', 'Violet Exit'), w.state()
            step('b', HOME, 'Videos')
            step('y', 'Now Playing')
            assert dw.until(lambda: len(plays()) == 2)
            assert '/Music Videos/' in plays()[-1]['path']
            assert float(plays()[-1]['at']) == 0, plays()[-1]
            assert w.press('r1') and dw.until(lambda: len(plays()) == 3)
            assert float(plays()[-1]['at']) == 0, plays()[-1]
            assert '/Music Videos/' in plays()[-1]['path'] and plays()[1]['path'] != plays()[2]['path']
            assert w.press('l1') and dw.until(lambda: len(plays()) == 4)
            assert plays()[1]['path'] == plays()[3]['path']
            step('b', HOME, 'Videos')
            print(device, 'episode at 81 s, Back, both shortcuts and clip queue passed', flush=True)
            video_tools()
            step('down', VIDEOS, 'Music Videos')
            assert w.to('right', 'Folders', VIDEOS), w.state()
            step('a', 'MP4 / Folders / Videos')
            assert w.to('down', 'Tape Box'), w.state()
            step('a', 'MP4 / Folders / Videos/Tape Box', 'Ferry Ride.mp4')
            step('b', 'MP4 / Folders / Videos', 'Tape Box')
            stops = daemon.got.count('STOP')
            step('x', 'Folder Type', 'Automatic')
            step('down', 'Folder Type', 'Music Videos')
            step('a', 'MP4 / Folders / Videos', 'Tape Box')
            step('x', 'Folder Type', 'Music Videos')
            step('up', 'Folder Type', 'Automatic')
            step('a', 'MP4 / Folders / Videos', 'Tape Box')
            assert daemon.got.count('STOP') == stops, daemon.got
            assert (card / paths[5]).read_bytes() == b'fixture'
            step('b', VIDEOS, 'Folders')
            # A folder change rebuilds the library. An explicit tab choice
            # still opens that tab without reusing the old browser's IDs.
            if only:
                step('left', VIDEOS, 'Films')
                step('a', VIDEOS + ' / Films', 'Ferry Ride')
                assert len(plays()) == 4
            step('b', HOME, 'Videos')
            if not only:
                step('left', HOME, 'Music')
                step('a', MUSIC + ' / Albums', 'Evening Mile')
                step('down', MUSIC, 'Playlists')
                assert w.to('down', 'Artists', MUSIC)
                step('a', MUSIC + ' / Artists', 'Mira Vale')
                step('l1', MUSIC + ' / Albums', 'Evening Mile')
                step('b', HOME, 'Music')
                step('left', HOME, 'Search')
                step('left', HOME, 'Audiobooks')
                step('a', 'MP4 / Audiobooks', 'The Signal House')
                step('b', HOME, 'Audiobooks')
            step('menu', 'MP4')
            step('b', HOME, 'Videos' if only else 'Audiobooks')
            step('b', 'systems', 'MP4')
            assert not any('fit: overflow:' in row and '|MP4 / Videos' in row for row in w.text().splitlines())
            print(device, 'folder override, undo, unchanged file, MENU and Back passed', flush=True)
        finally:
            if p.poll() is None:
                try:
                    if case == 'follow':
                        p.terminate()
                    else:
                        dw.ask(sock, 'quit')
                    p.wait(timeout=dw.CEILING)
                except (OSError, subprocess.TimeoutExpired):
                    p.kill()
                    p.wait()
            blocked.close()
            daemon.close()


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='mp4h-') as d:
        run(Path(d), 'r36s', case='books')
        print('PASS audiobook resume, file selection, speed and Back', flush=True)
    with tempfile.TemporaryDirectory(prefix='mp4h-') as d:
        run(Path(d), 'r46h', case='spacing')
        print('PASS video labels and counts on a tall panel', flush=True)
    for case in ['idle', 'saved', 'playing', 'paused', 'episode', 'clip', 'video', 'book']:
        with tempfile.TemporaryDirectory(prefix='mp4h-') as d:
            run(Path(d), 'r36s', case='entry-' + case)
            print('PASS entry', case, flush=True)
    for case in ['records', 'artist-queue', 'direct-resume', 'cinema', 'clip-ended', 'film-cancel', 'film-restart', 'pt-BR', 'follow', 'locked', 'missing', 'absent', 'held', 'parent', 'position', 'rules', 'playlist', 'quick', 'clip', 'boot']:
        with tempfile.TemporaryDirectory(prefix='mp4h-') as d:
            run(Path(d), 'pixel2', case=case)
            print('PASS', case, flush=True)
    for device in ['pixel2', 'brick']:
        with tempfile.TemporaryDirectory(prefix='mp4h-') as d:
            run(Path(d), device, device == 'brick')
    with tempfile.TemporaryDirectory(prefix='mp4h-') as d:
        run(Path(d), 'pixel2', saved_song=True)
