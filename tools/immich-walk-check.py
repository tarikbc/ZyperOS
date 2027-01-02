#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-immich-walk: Immich in the real launcher, by its keys (DESIGN.md
11.68).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the Pixel 2, with six screenshots on its card, and
tools/immich-fake.py for the player's server, on 127.0.0.1. Desk mode has no
network of its own: a file says there is one (ZYPEROS_DESK_IMMICH_NET), and
the search looks on this computer's loopback, at the stand-in's port. Then:

  - before anything is connected Album has two tabs, and the server is asked
    nothing;
  - MENU > Connections > Immich, Connect: the server is found by its greeting
    alone; the email and a wrong password: what went wrong, and nothing is
    changed; the right one: What to Show Here;
  - Not Now at Back Up Screenshots: connected, and nothing is sent;
  - Some Albums, one ticked, and Back Up: connected, and every screenshot goes
    up;
  - Album: the third tab has that album and no other, no All Photos and no
    Favorites; it opens, its pictures come; X and Y do nothing there; Save to
    Handheld puts a copy into Pictures/;
  - SELECT opens nothing while an account is being connected; on what a
    connected one shows it opens Quick Settings, and the albums ticked and not
    kept yet are there after it;
  - Album's menu, Immich, Photos Here, All Photos: the tab has them all;
  - a screenshot deleted on the card stays on the server;
  - with no network the pictures that were seen show, and the server is asked
    nothing;
  - Disconnect: the key is off the server, and the tab is gone;
  - on a second card, a list that changes under the viewer, its menu and the
    slideshow: shorter, then empty. No place is ever outside it;
  - on a card with no picture, and on one whose only picture is a recording
    being made whole: the server's photos in the viewer, and the focus stays;
  - a video of the server's: A plays it on MP4's player through its window
    (src/farwin.h), whose bytes are the server's; L2 and R2 jump 10 seconds,
    and Details has only what can be done with it; the player is held as what
    is there runs out, and goes on by itself; A before it is heard to go on
    holds it at its place; the player hears of the launcher while the server is
    asked who it is; a no in the middle lets go of what is here and is said, in
    the viewer; L1, R1 and B; one held before it is open, one the server does
    not give, and one of which nothing comes: Try Again is the same video from
    its place, and Back the viewer;
  - with no Wi-Fi adapter in and no other network, a connected account's
    settings open: the backup off and on, and Disconnect.

Every wait is for an event (tools/deskwalk.py), never a time, but for what must
not happen: half a second is given to it.

    python3 tools/immich-walk-check.py     (make check-immich-walk, after make native)
"""
import contextlib
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
import scratch  # noqa: E402

sys.dont_write_bytecode = True
fails = []
KEYS = ['1234567890', 'qwertyuiop', 'asdfghjkl-', 'zxcvbnm_.@']


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def type_words(w, dw, words):
    """Words typed on the keyboard by the d-pad and A: each move waited for"""
    def go(row, col):
        for _ in range(24):
            at = w.state().get('cursor', 0)
            r, c = divmod(at, 10)
            if (r, c) == (row, col):
                return True
            key = 'down' if r < row else 'up' if r > row else 'right' if c < col else 'left'
            w.press(key)
            if not dw.until(lambda: w.state().get('cursor') != at):
                return False
        return False
    for ch in words:
        if ch == ' ':
            ok = go(3, 4) and go(4, 2)
        else:
            row = next(i for i, k in enumerate(KEYS) if ch in k)
            ok = go(row, KEYS[row].index(ch))
        if not ok:
            return False
        w.press('a')
    return True


def under_viewer(binary, desk, rs, dw, fake, tmp):
    """The server's list changed while a photo of it is on the whole screen:
    a next page shorter than the last, then a list shorter than the place of
    the photo, then an empty one, in the viewer, under its menu and in the
    slideshow. A place outside the list stops the launcher (album_at)."""
    fake.W.photos(40)
    W = fake.W
    sam = W.users[0]['id']
    key = {'id': '11111111-1111-4111-8111-111111111111', 'name': 'x', 'user': sam,
           'permissions': ['asset.read', 'asset.view', 'asset.upload', 'album.read', 'album.create', 'albumAsset.create', 'apiKey.delete']}
    W.keys['made-for-the-check'] = key
    al = next(a for a in W.albums.values() if a['name'] == 'Lisbon 2026')
    whole = list(al['assets'])
    card, net = tmp / 'card-viewer', tmp / 'net-viewer'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    for s in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', s], env=env, check=True, stdout=subprocess.DEVNULL)
    # Connected already, on the network the desk is on: the account as the
    # launcher keeps it
    with contextlib.closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        for k, v in (('url', f'http://127.0.0.1:{fake.PORT}'), ('key', 'made-for-the-check'), ('keyid', key['id']), ('user', sam), ('name', 'Sam'),
                     ('version', '4.0.1'), ('show', 'some'), ('albums', al['id']), ('backup', '0'), ('wifi', 'Desk')):
            db.execute('insert or replace into settings (key, value) values (?, ?)', (f'immich.{k}', v))
    sock = Path(tempfile.gettempdir()) / f'zyimmich-v-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2-viewer.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
             ZYPEROS_DESK_IMMICH_NET=str(net), ZYPEROS_DESK_IMMICH_PAGE='8')
    e.pop('ZYPEROS_HEADLESS', None)
    net.write_text('')
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    waits = lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and proc.poll() is None
    photo = lambda k: f'immich/{whole[k]}'
    seen = lambda: w.text().count('album: in sight read')

    def to_last(k, first):
        return all(w.step('right', 'Album Lisbon 2026', photo(i)) for i in range(first + 1, k + 1))
    try:
        W.hold = True
        W.fail = [{'on': 'POST /search/metadata', 'how': 'hold', 'after': 1, 'times': 1}]
        check(w.up('systems') and w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026') and w.step('a', 'Album Lisbon 2026', photo(0)), 'viewer: the album, its first page of eight')
        check(to_last(7, 0) and w.step('a', 'Album Viewer', photo(7)), 'its last photo in the viewer, the next page on its way')
        al['assets'] = whole[:11]
        W.hold = False
        check(waits(lambda: (w.press('right'), w.at('Album Viewer', photo(8)))[1]), 'the next page is shorter, and goes on from there')
        check(waits(lambda: (w.press('right'), w.at('Album Viewer', photo(10)))[1]), 'to its last')
        check(w.step('b', 'Album Lisbon 2026', photo(10)) and waits(lambda: seen() > 0), 'B: the album, its pictures seen')
        check(w.step('b', 'Album Immich') and w.step('b', 'systems'), 'the home')
        for left, how in ((3, 'viewer'), (0, 'viewer'), (3, 'menu'), (0, 'menu'), (3, 'slideshow'), (0, 'slideshow')):
            net.unlink()
            al['assets'] = whole[:11]
            ok = w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026') and w.step('a', 'Album Lisbon 2026', photo(0)) and to_last(9, 0) \
                and w.step('a', 'Album Viewer', photo(9))
            if how == 'menu':
                ok = ok and w.step('menu', 'Album Sheet')
            if how == 'slideshow':
                ok = ok and w.step('start', 'Album Slideshow')
            check(ok, f'{how}: with no network, on the tenth of those seen before')
            al['assets'] = whole[:left]
            n = len(W.asked)
            net.write_text('')
            if how == 'slideshow':
                # It looks at the list it was given; after it, the page's news
                check(waits(lambda: w.at('Album Slideshow')) and w.step('b', 'Album'), 'slideshow: it goes on, and ends on a press')
            waits(lambda: any(a['on'] == 'POST /search/metadata' for a in W.asked[n:]))
            if left:
                check(waits(lambda: w.state().get('focus') in [photo(i) for i in range(left)]) and w.at('Album Viewer'), f'{how}: the list is {left} now, and the viewer is on one of them')
                check(w.step('left', 'Album Viewer') and w.step('b', 'Album Lisbon 2026'), f'{how}: Left, B: the album')
            else:
                check(waits(lambda: w.at('Album Lisbon 2026', '')), f'{how}: the list is empty now, and so is the page')
            check(w.step('b', 'Album Immich') and w.step('b', 'systems'), f'{how}: the home')
            # What was seen is kept again for the next round
            al['assets'] = whole[:11]
            check(w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026') and w.step('a', 'Album Lisbon 2026', photo(0)) and to_last(10, 0)
                  and w.step('b', 'Album Immich') and w.step('b', 'systems'), f'{how}: all eleven again')
        check(proc.poll() is None, 'the launcher is up to the end')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    said = log.read_text(errors='replace')
    check('album: place' not in said, f'no place outside its list: {said[said.find("album: place"):][:60]}')
    return log


def server_video(binary, desk, rs, dw, aw, fake, tmp):
    """A on a video of the server's. The daemon is a stand-in that takes what
    it is sent; what the real one reads is looked at in the window itself."""
    fake.W.photos(40)
    W = fake.W
    W.video = bytes(range(256)) * (4 * 12 * 1024)       # 12 MB
    W.video_to = 3 << 20
    sam = W.users[0]['id']
    key = {'id': '11111111-1111-4111-8111-111111111111', 'name': 'x', 'user': sam,
           'permissions': ['asset.read', 'asset.view', 'asset.upload', 'album.read', 'album.create', 'albumAsset.create', 'apiKey.delete']}
    W.keys['made-for-the-check'] = key
    al = next(a for a in W.albums.values() if a['name'] == 'Lisbon 2026')
    photo = lambda k: f'immich/{al["assets"][k]}'
    card, net = tmp / 'card-play', tmp / 'net-play'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    for s in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', s], env=env, check=True, stdout=subprocess.DEVNULL)
    with contextlib.closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        for k, v in (('url', f'http://127.0.0.1:{fake.PORT}'), ('key', 'made-for-the-check'), ('keyid', key['id']), ('user', sam), ('name', 'Sam'),
                     ('version', '4.0.1'), ('show', 'some'), ('albums', al['id']), ('backup', '0'), ('wifi', 'Desk')):
            db.execute('insert or replace into settings (key, value) values (?, ?)', (f'immich.{k}', v))
    place = Path(tempfile.mkdtemp(prefix='zyi-', dir='/tmp'))
    d = aw.Daemon(place / 'mp4')
    log = tmp / 'pixel2-play.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
             ZYPEROS_DESK_IMMICH_NET=str(net), ZYPEROS_MP4_SOCKET=str(place / 'mp4'), ZYPEROS_FAR=str(place / 'far'))
    e.pop('ZYPEROS_HEADLESS', None)
    net.write_text('')
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    waits = lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and proc.poll() is None
    verbs = lambda: [g.split()[0] for g in d.got]
    # src/farwin.h: the head's fields, 128 blocks of 256 KB after 4096 bytes
    far, SLOTS, BLOCK = place / 'far', 128, 256 << 10
    TAG, READER = 32, 32 + SLOTS * 16

    def head(f):
        f.seek(0)
        h = f.read(4096)
        magic, _, no, state, _, _, size = struct.unpack_from('<6IQ', h)
        return no, state, size, struct.unpack_from(f'<{SLOTS}Q', h, TAG)

    def here(f):
        return sorted(t - 1 for t in head(f)[3] if t)

    def reads(f, at):
        """A reader of the daemon's, at `at`"""
        f.seek(READER)
        f.write(struct.pack('<4IQ', 2, os.getpid(), 0, 0, at))
        f.flush()
    try:
        check(w.up('systems') and w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026') and w.step('a', 'Album Lisbon 2026', photo(0))
              and all(w.step('right', 'Album Lisbon 2026', photo(k)) for k in (1, 2, 3)) and w.step('a', 'Album Viewer', photo(3)), "the server's video in the viewer")
        # The strip shows more of the server's than are kept at once (album_imm_item)
        def foot(word):
            # Again, for the page still drawn under it as it opens, with a foot of its own;
            # and not for long: Auto Off puts a launcher that nobody presses off
            for _ in range(5):
                w.afresh()
                if dw.until(lambda: word in w.drawn_afresh(), 3) and not {'Zoom', 'Hide Bars'} & set(w.drawn_afresh()):
                    return True
            return False
        check(foot('Play'), f"its foot has Play, and none of a photo's words: {w.drawn_afresh()}")
        check(not any('playback' in a['on'] for a in W.asked), 'and it is not asked for yet')
        check(proc.poll() is None, 'the launcher is up still, and not put off by Auto Off')
        w.press('a')
        check(waits(lambda: verbs() == ['PLAY']) and '/.far/' in d.got[0], f'A plays it: {d.got}')
        check(waits(lambda: w.at('Now Playing')), "on MP4's player")
        check(foot('Pause') and 'Seek' in w.drawn_afresh() and not {'Rewind', 'Subtitles'} & set(w.drawn_afresh()), f'whose foot has Pause, and L2 and R2 that jump, with no word of subtitles: {w.drawn_afresh()}')
        # No buffer of Python's: it would give the same few bytes again
        with open(far, 'r+b', buffering=0) as f:
            check(waits(lambda: head(f)[2] == len(W.video)) and str(head(f)[0]) == d.got[0].rsplit('/', 1)[1], 'its window has its size, and the number of the PLAY')
            check(oct(far.stat().st_mode & 0o777) == '0o600', 'and is this program\'s alone')
            check(waits(lambda: len(here(f)) >= 1), 'its first part comes')
            reads(f, 0)
            check(waits(lambda: here(f) == list(range(12))), f'and more of it, as far as the server gives: {here(f)}')
            tag = head(f)[3]
            ok = True
            for s, t in enumerate(tag):
                if t:
                    f.seek(4096 + s * BLOCK)
                    ok = ok and f.read(BLOCK) == W.video[(t - 1) * BLOCK: t * BLOCK]
            check(ok, 'each part is the file\'s')
            # Ten seconds a press, and nothing of the daemon's winding
            d.got.clear()
            for key, at in (('r2', 10), ('r2', 20), ('l2', 10)):
                w.press(key)
                check(waits(lambda: d.got and d.got[-1] == f'SEEK {at:.1f}'), f'{key}: to {at} s: {d.got}')
            check(len(d.got) == 3, f'a jump a press: {d.got}')
            # Details: what this one has, and no more
            rows = aw.details_rows(w, dw)
            check({'Speed', 'Loop', 'Picture', 'Sleep Timer'} <= set(rows) and not {'Save This Frame', 'Trim', 'Name', 'Subtitles', 'Audio'} & set(rows), f'with no row for what cannot be done with it: {rows}')
            check(w.at('Now Playing') and verbs() == ['SEEK'] * 3, 'B: the player, which played on')
            # It plays: near the end of what is here
            reads(f, (3 << 20) - 1000)
            check(waits(lambda: verbs()[-1] == 'PAUSE') and 'waits for the server' in w.text(), f'the player is held as it runs out: {verbs()}')
            n = len(verbs())
            W.video_to = None
            check(waits(lambda: verbs()[-1] == 'RESUME') and len(verbs()) == n + 1, f'and goes on by itself: {verbs()}')
            w.press('a')
            check(waits(lambda: verbs()[-1] == 'PAUSE'), 'A holds it')
            w.press('a')
            check(waits(lambda: verbs()[-1] == 'RESUME'), 'A goes on')
            w.press('a')
            check(waits(lambda: verbs()[-1] == 'PAUSE'), 'A holds it again')
            d.mute = ('RESUME',)
            n = len(verbs())
            w.press('a')
            check(waits(lambda: verbs()[-1] == 'RESUME'), 'A: it is asked to go on, and does not answer yet')
            w.press('a')
            w.state()
            w.state()
            check(len(verbs()) == n + 1 and w.at('Now Playing'), f'A before it answered: not off, nor from its start: {verbs()[n:]}')
            # ...with nothing here as it answers, and a PAUSE that takes its time
            W.video_to = 0
            f.seek(TAG)
            f.write(bytes(SLOTS * 8))
            f.flush()
            d.mute = ('PAUSE',)
            d.state('playing')
            check(waits(lambda: verbs()[n:] == ['RESUME', 'PAUSE']), f'and held as it answers: {verbs()[n:]}')
            for _ in range(5):
                w.state()
            d.mute = ()
            d.state('paused')
            W.video_to = None
            check(waits(lambda: here(f) == list(range(11, 48))), f'its parts come, from the reader on: {here(f)}')
            for _ in range(5):
                w.state()
            check(verbs()[n:] == ['RESUME', 'PAUSE'], f'told once, and it does not go on by itself: {verbs()[n:]}')
            # Another network: the server is asked who it is, for long
            beat = lambda: (f.seek(16), struct.unpack('<I', f.read(4))[0])[1]
            W.hold = True
            W.fail = [{'on': 'GET /server/version', 'how': 'hold'}]
            W.video_to = 3 << 20
            n = len(W.asked)
            away = w.text().count('farvid: no answer')
            net.unlink()
            reads(f, 11 << 20)
            f.seek(TAG)
            f.write(bytes(SLOTS * 8))                       # nothing is here any more
            f.flush()
            check(waits(lambda: w.text().count('farvid: no answer') > away), 'no network: nothing is asked')
            net.write_text('')
            check(waits(lambda: any(a['on'] == 'GET /server/version' for a in W.asked[n:])), 'another network: the server is asked who it is')
            was, seen = beat(), 0
            for _ in range(20):
                time.sleep(0.1)
                now = beat()
                seen, was = seen + (now != was), now
            check(seen >= 5, f'and the player hears of the launcher meanwhile: {seen} of 20 looks')
            W.hold, W.fail, W.video_to = False, [], None
            check(waits(lambda: len(here(f)) > 0), 'then its parts come again')
            # A no in the middle
            w.press('a')
            check(waits(lambda: verbs()[-1] == 'RESUME'), 'A goes on')
            W.video_to = 0
            f.seek(TAG)
            f.write(bytes(SLOTS * 8))
            reads(f, 1 << 20)
            check(waits(lambda: verbs()[-1] == 'PAUSE'), 'nothing is here: held')
            W.fail = [{'on': 'GET /assets/{id}/video/playback', 'how': 404}]
            W.video_cut = True
            check(waits(lambda: verbs()[-1] == 'RESUME'), 'the server says no: let go, for what is here')
            d.say('ERROR\twhy=could not be read to its end')
            d.state('stopped')
            check(waits(lambda: w.at('Album Viewer', photo(3))) and w.text().count('mp4: Cannot play .far/') == 1, 'the viewer again, and it is said that it cannot be played')
            W.fail, W.video_cut, W.video_to = [], False, None
        off = lambda: waits(lambda: verbs() and verbs()[-1] == 'STOP') and waits(lambda: not far.exists())
        check(off(), 'its window is gone')
        # The videos beside it, which are ten photos on
        d.got.clear()
        w.press('a')
        check(waits(lambda: verbs() == ['PLAY']) and waits(lambda: w.at('Now Playing')), 'A asks for it again')
        one = d.got[0]
        w.press('r1')
        check(waits(lambda: verbs() == ['PLAY', 'STOP', 'PLAY']) and d.got[-1] != one, f'R1: the next video: {d.got}')
        check(w.step('b', 'Album Viewer', photo(13)) and off(), 'B: the viewer, on that one')
        d.got.clear()
        w.press('a')
        check(waits(lambda: verbs() == ['PLAY']) and waits(lambda: w.at('Now Playing')), 'A plays it')
        w.press('l1')
        check(waits(lambda: verbs() == ['PLAY', 'STOP', 'PLAY']) and w.step('b', 'Album Viewer', photo(3)) and off(), f'L1: the one before: {d.got}')
        # Before it is open: the daemon says nothing yet
        d.mute = ('PLAY',)
        W.video_to = 0
        d.got.clear()
        w.press('a')
        check(waits(lambda: verbs() == ['PLAY']) and waits(lambda: w.at('Now Playing')), 'A, with a server that gives nothing yet')
        w.press('a')
        check(waits(lambda: verbs() == ['PLAY', 'PAUSE']), f'A again: it is to open held: {verbs()}')
        check(w.step('b', 'Album Viewer', photo(3)) and off(), 'B: the viewer, and its window is gone')
        d.mute = ()
        W.video_to = None
        W.fail = [{'on': 'GET /assets/{id}/video/playback', 'how': 404}]
        d.got.clear()
        w.press('a')
        check(waits(lambda: verbs() == ['PLAY']) and waits(lambda: w.text().count('net: answered HTTP 404') == 2), 'one the server does not have')
        d.say('ERROR\twhy=cannot open the file')
        d.state('stopped')
        check(waits(lambda: w.text().count('mp4: Cannot play .far/') == 2) and waits(lambda: w.at('Album Viewer', photo(3))) and off(), 'says so, in the viewer')
        # Nothing comes of it, for as long as the launcher waits (src/farvid.c, 21 s)
        W.fail, W.video_to = [], 0
        d.got.clear()
        w.press('a')
        check(waits(lambda: verbs() == ['PLAY']) and waits(lambda: w.at('Now Playing')), 'A, with a server that is silent')
        one, d.at = d.got[0], 12.0
        d.state('playing')
        check(waits(lambda: w.at(focus='Back') and 'Video stalled' in w.drawn()), f'after a while it is asked: {w.state()}')
        check(w.step('down', focus='Try Again'), 'with Try Again')
        d.at = 0.0
        d.got.clear()
        w.press('a')
        check(waits(lambda: 'PLAY' in verbs()) and d.got[-1] != one and abs(d.at - 12.0) < 0.2, f'which asks for it anew, from its place: {d.got} at {d.at}')
        check(waits(lambda: w.at(focus='Back')), 'silent still: asked again')
        check(w.step('a', 'Album Viewer', photo(3)) and off(), 'Back: the viewer, on the same video')
        W.video_to = None
        check(w.step('b', 'Album Lisbon 2026', photo(3)), 'B: the album')
        bad = [(a['on'], a['bad']) for a in W.asked if a.get('bad')]
        check(not bad, f'and nothing was asked that the server\'s schema does not have: {bad[:5]}')
        check('made-for-the-check' not in w.text(), 'nor is the key in the log')
        check(proc.poll() is None, 'the launcher is up to the end')
    finally:
        W.video_to = None
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def few_pictures(binary, desk, rs, dw, aw, fake, tmp, cut):
    """The server's photos on a card with none of its own, as on a player's
    first day; and with `cut` on one whose only picture is a recording being
    made whole, which gets its name under a photo of the server's: a place in
    the server's list is none in the card's (card_item stops the launcher)"""
    how = 'one recording' if cut else 'an empty card'
    W = fake.W
    W.photos(12)
    sam = W.users[0]['id']
    key = {'id': '33333333-3333-4333-8333-333333333333', 'name': 'x', 'user': sam,
           'permissions': ['asset.read', 'asset.view', 'asset.upload', 'album.read', 'album.create', 'albumAsset.create', 'apiKey.delete']}
    W.keys['made-for-the-few'] = key
    al = next(a for a in W.albums.values() if a['name'] == 'Lisbon 2026')
    photo = lambda k: f'immich/{al["assets"][k]}'
    card, net, go = tmp / f'card-few{cut:d}', tmp / f'net-few{cut:d}', tmp / f'few-go{cut:d}'
    begun = tmp / 'few-begun'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    check(not any((card / d).exists() for d in ('Screenshots', 'Pictures')), f'{how}: the card has no picture')
    whole = card / 'Screenshots/SNES/Super Metroid (USA) 2026-11-21 08.00.00.mp4'
    if cut:
        part = whole.with_name(f'.{whole.name}.part')
        part.parent.mkdir(parents=True)
        part.write_bytes(bytes(300000))
        part.with_suffix('.list').write_bytes(b'rows')
        (tmp / 'few.mp4').write_bytes(aw.mp4(34200, aw.PNG))
        zyrec = card / 'ZyperOS/zyrec'
        zyrec.unlink(missing_ok=True)
        zyrec.write_text(f'#!/bin/sh\ntouch "{begun}"\nwhile [ ! -e "{go}" ]; do sleep 0.1; done\ncat "{tmp / "few.mp4"}" > "$2"\n')
        zyrec.chmod(0o755)
    env = desk.card_env(card, None)
    for s in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', s], env=env, check=True, stdout=subprocess.DEVNULL)
    with contextlib.closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        for k, v in (('url', f'http://127.0.0.1:{fake.PORT}'), ('key', 'made-for-the-few'), ('keyid', key['id']), ('user', sam), ('name', 'Sam'),
                     ('version', '4.0.1'), ('show', 'some'), ('albums', al['id']), ('backup', '0'), ('wifi', 'Desk')):
            db.execute('insert or replace into settings (key, value) values (?, ?)', (f'immich.{k}', v))
    sock = Path(tempfile.gettempdir()) / f'zyimmich-f-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / f'pixel2-few{cut:d}.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_IMMICH_NET=str(net))
    e.pop('ZYPEROS_HEADLESS', None)
    net.write_text('')
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    waits = lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and proc.poll() is None
    try:
        check(w.up('systems') and w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'Lisbon 2026'), f'{how}: Album is on the home, and has the server\'s album')
        if cut:
            check(dw.until(lambda: proc.poll() is not None or begun.exists(), 40) and begun.exists(), f'{how}: which is being made whole')
        check(w.step('a', 'Album Lisbon 2026', photo(0)) and w.step('a', 'Album Viewer', photo(0)), f'{how}: its first photo in the viewer')
        check(all(w.step('right', 'Album Viewer', photo(k)) for k in (1, 2, 3, 4)), f'{how}: and four on from it')
        if cut:
            go.write_text('')
            check(dw.until(lambda: proc.poll() is not None or whole.exists(), 40) and whole.exists(), f'{how}: it gets its name under the photo')
            time.sleep(0.5)
            check(proc.poll() is None and w.at('Album Viewer', photo(4)), f'{how}: the photo stays: {w.state()}')
        check(w.step('b', 'Album Lisbon 2026', photo(4)), f'{how}: B: the album, on the photo')
        time.sleep(0.5)
        check(w.at('Album Lisbon 2026', photo(4)) and w.step('b', 'Album Immich'), f'{how}: and there it stays')
        if cut:
            check(w.step('r1', 'Album Library', str(whole.relative_to(card))), f'{how}: Library has it by its name')
        else:
            check(w.step('r1', 'Album Library', ''), f'{how}: Library has nothing')
        check(w.step('b', 'systems') and proc.poll() is None, f'{how}: the home, the launcher up to the end')
    finally:
        go.write_text('')
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    said = log.read_text(errors='replace')
    check('album: place' not in said, f'{how}: no place outside its list: {said[said.find("album: place"):][:60]}')
    return log


def new_card(binary, desk, rs, dw, aw, fake, tmp):
    """A card the backup has not seen, with pictures on it: Status says so, A
    asks with the cursor on Cancel, and nothing goes before the yes"""
    W = fake.W
    sam = W.users[0]['id']
    key = {'id': '22222222-2222-4222-8222-222222222222', 'name': 'x', 'user': sam,
           'permissions': ['asset.read', 'asset.view', 'asset.upload', 'album.read', 'album.create', 'albumAsset.create', 'apiKey.delete']}
    W.keys['made-for-the-card'] = key
    card, net = tmp / 'card-new', tmp / 'net-new'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for k, f in enumerate(aw.SHOTS):
        (card / 'Screenshots' / f).parent.mkdir(parents=True, exist_ok=True)
        (card / 'Screenshots' / f).write_bytes(aw.png(256, 224 - k))
    env = desk.card_env(card, None)
    for s in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', s], env=env, check=True, stdout=subprocess.DEVNULL)
    with contextlib.closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        for k, v in (('url', f'http://127.0.0.1:{fake.PORT}'), ('key', 'made-for-the-card'), ('keyid', key['id']), ('user', sam), ('name', 'Sam'),
                     ('version', '4.0.1'), ('show', 'none'), ('backup', '1'), ('wifi', 'Desk')):
            db.execute('insert or replace into settings (key, value) values (?, ?)', (f'immich.{k}', v))
    sock = Path(tempfile.gettempdir()) / f'zyimmich-n-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2-new-card.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_IMMICH_NET=str(net))
    e.pop('ZYPEROS_HEADLESS', None)
    net.write_text('')
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    sent = lambda: [a for a in W.assets.values() if not a.get('made')]
    ask = 'New card, not backed up'
    waits = lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and proc.poll() is None
    try:
        check(w.up('systems') and w.step('a', 'Album Library') and w.step('menu', 'Album') and w.to('down', 'Immich', 'Album') and w.step('a', 'Immich', 'Account'),
              'a new card: Album, its menu, Immich')
        check(w.to('down', 'Status', 'Immich') and not sent() and not W.asked, f'nothing of it went, and the server was asked nothing: {W.asked[:3]}')
        w.press('a')
        check(waits(lambda: w.at(ask)) and w.state().get('cursor') == 0, f'A on Status asks, on Cancel: {w.state()}')
        w.press('a')
        check(waits(lambda: w.at('Immich', 'Status')) and not sent() and not (card / '.album/backup.txt').exists(), 'Cancel: nothing goes, and nothing is written')
        check(w.to('down', 'Back Up Now', 'Immich') and w.step('a', ask), 'Back Up Now asks the same')
        check(w.press('right') and w.press('a') and waits(lambda: len(sent()) == len(aw.SHOTS)),
              f'Back Up: every one goes: {len(sent())}')
        check(proc.poll() is None, 'the launcher is up to the end')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    return log


def no_network(binary, desk, rs, dw, tmp):
    """No radio and no other network, as with the Wi-Fi adapter out (the stand-in USB port says so,
    src/device/deskcable.h): a connected account's settings open all the same, as the backup is turned
    off and the account let go of there"""
    card = tmp / 'card-off'
    (tmp / 'port').mkdir()
    (tmp / 'port/radio').write_text('none')
    rs.demo_card(card, None, {'artwork': {}})
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    with contextlib.closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        for k, v in (('url', 'http://127.0.0.1:9'), ('key', 'made-for-no-network'), ('keyid', '33333333-3333-4333-8333-333333333333'),
                     ('user', '44444444-4444-4444-8444-444444444444'), ('name', 'Sam'), ('version', '4.0.1'), ('show', 'none'), ('backup', '1'), ('wifi', 'Desk')):
            db.execute('insert or replace into settings (key, value) values (?, ?)', (f'immich.{k}', v))

    def kept():
        with contextlib.closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True, timeout=5)) as db:
            return dict(db.execute("select key, value from settings where key like 'immich.%'"))
    sock = Path(tempfile.gettempdir()) / f'zyimmich-o-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2-no-network.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
             ZYPEROS_DESK_IMMICH_NET=str(tmp / 'no-such-network'), ZYPEROS_DESK_CABLE=str(tmp / 'port'))
    for k in ('ZYPEROS_HEADLESS', 'ZYPEROS_DESK_NET'):
        e.pop(k, None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    waits = lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and proc.poll() is None
    says = lambda text: waits(lambda: any(text in s for s in w.drawn_afresh()))
    try:
        check(w.up() and w.step('menu', 'Games'), 'no adapter in and no network: MENU')
        for tab in ('Display', 'Sound', 'Connections'):
            w.step('r1', tab)
        w.afresh()
        check(says('USB File Transfer'), 'no adapter is in: File Transfer is over the USB cable')
        check(w.to('down', 'Immich', 'Connections') and says('Needs Wi-Fi'), 'the row of a connected account says Needs Wi-Fi')
        if not check(w.step('a', 'Immich', 'Account'), 'and A opens its settings'):
            return log
        w.afresh()
        check(w.to('down', 'Back Up Screenshots', 'Immich') and w.press('a') and waits(lambda: kept().get('immich.backup') == '0'), 'the backup is turned off there')
        check(w.press('a') and waits(lambda: kept().get('immich.backup') == '1') and w.to('down', 'Back Up Now', 'Immich'), 'and on again')
        w.afresh()
        w.press('a')
        check(says('Not on Wi-Fi'), 'Back Up Now says what it needs')
        # The message goes by itself, and the rows are drawn again
        w.afresh()
        check(says('Photos Here') and w.to('down', 'Disconnect', 'Immich'), 'Disconnect is there')
        w.press('a')
        w.afresh()
        check(waits(lambda: w.at('Disconnect')) and w.press('right') and w.press('a') and waits(lambda: not kept().get('immich.key')), 'and lets go of the account')
        check(says('Immich still has'), 'and says that the server has its key still')
        # With no account the row is quiet again, and the cursor passes it by
        check(waits(lambda: w.at('Connections')) and not w.to('down', 'Immich', 'Connections'), 'then the row is quiet')
        check(proc.poll() is None, 'the launcher is up to the end')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    return log


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--viewer', action='store_true', help='the list that changes under the viewer alone')
    ap.add_argument('--video', action='store_true', help='a video of the server\'s alone')
    ap.add_argument('--few', action='store_true', help='the cards with no picture and with one recording alone')
    ap.add_argument('--no-network', action='store_true', help='a connected account with no adapter in alone')
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-immich-walk: {binary} missing (make native)')
        return 1
    # The stand-in server draws its pictures with it: none, and Album says that there is no answer
    try:
        import PIL.Image                                    # noqa: F401
    except ImportError:
        print(f'check-immich-walk: {sys.executable} has no Pillow: make check-immich-walk takes one that has')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    aw = module('album_walk', ROOT / 'tools/album-walk-check.py')
    fake = module('immich_fake', ROOT / 'tools/immich-fake.py')
    srv, port = fake.start()
    fake.PORT = port
    tmp = Path(scratch.folder('zyperos-immich-walk-'))
    if args.viewer:
        log = under_viewer(binary, desk, rs, dw, fake, tmp)
        print(f'check-immich-walk: {len(fails)} failed (log {log})')
        return bool(fails)
    if args.video:
        log = server_video(binary, desk, rs, dw, aw, fake, tmp)
        print(f'check-immich-walk: {len(fails)} failed (log {log})')
        return bool(fails)
    if args.no_network:
        log = no_network(binary, desk, rs, dw, tmp)
        print(f'check-immich-walk: {len(fails)} failed (log {log})')
        return bool(fails)
    if args.few:
        for cut in (False, True):
            fake.W = fake.World('4.0.1')
            few_pictures(binary, desk, rs, dw, aw, fake, tmp, cut)
        print(f'check-immich-walk: {len(fails)} failed (logs in {tmp})')
        return bool(fails)
    # An account of few letters, each a walk of the d-pad
    fake.W.users[0].update(email='s@x.io', password='dfgh')
    fake.W.photos(400)
    lisbon = next(a for a in fake.W.albums.values() if a['name'] == 'Lisbon 2026')

    card, net = tmp / 'card', tmp / 'net'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for k, f in enumerate(aw.SHOTS):
        (card / 'Screenshots' / f).parent.mkdir(parents=True, exist_ok=True)
        (card / 'Screenshots' / f).write_bytes(aw.png(256, 224 - k))
    env = desk.card_env(card, None)
    for s in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', s], env=env, check=True, stdout=subprocess.DEVNULL)
    sock = Path(tempfile.gettempdir()) / f'zyimmich-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
             ZYPEROS_DESK_IMMICH_NET=str(net), ZYPEROS_DESK_IMMICH_PORT=str(port))
    e.pop('ZYPEROS_HEADLESS', None)
    net.write_text('')
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    shot = ['Screenshots/' + f for f in aw.SHOTS]
    asked = lambda: [a['on'] for a in fake.W.asked]
    mine = lambda: [a for a in fake.W.assets.values() if not a.get('made')]
    ended = lambda: proc.poll() is not None
    waits = lambda ok: dw.until(lambda: ended() or ok()) and not ended()
    try:
        check(w.up('systems'), 'the home is up, on Album')
        check(w.step('a', 'Album Library', shot[0]) and w.step('r1', 'Album Albums') and w.step('r1', 'Album Library'),
              'before a connection Album has two tabs')
        check(w.step('b', 'systems') and not asked(), 'and the server was asked nothing')

        check(w.step('menu', 'Games'), 'MENU')
        for _ in range(6):
            if w.at('Connections'):
                break
            was = w.state().get('screen')
            w.press('r1')
            waits(lambda: w.state().get('screen') != was)
        check(w.at('Connections') and w.to('down', 'Immich', 'Connections'), 'Connections has Immich')
        check(w.step('a', 'Immich') and w.state().get('cursor') == 0 and not asked(), 'A opens its page, and nothing was asked yet')
        w.press('a')
        check(waits(lambda: w.at('Immich Find')) and w.at('Immich Find', f'127.0.0.1:{port}'), 'Connect finds the server')
        check(asked() == ['GET /server/ping'] and not fake.W.asked[0]['key'], f'by one greeting: {asked()}')
        check(w.step('a', 'Email') and type_words(w, dw, 's@x.io') and w.step('start', 'Password'), 'A: its keyboard, the email, then the password')
        check(type_words(w, dw, 'gg') and w.step('start', 'Immich Failed'), 'a wrong password: said on a page')
        check(not fake.W.keys and 'immich: sign-in: the email or the password' in w.text(), 'no key was made')
        check(w.step('a', 'Email') and w.step('start', 'Password'), 'A: again, the email kept')
        check(type_words(w, dw, 'dfgh') and w.step('start', 'Immich Show', 'all'), 'the right one: What to Show Here')
        check(len(fake.W.keys) == 1 and not fake.W.sessions, 'one key is made, and the session is closed')
        check(not any('/assets' in a and 'statistics' not in a for a in asked()), 'nothing is sent before the choice')
        # Left half way, by MENU, which closes every screen: the key goes
        def to_page(first=True):
            """MENU to What to Show Here, signed in"""
            ok = w.step('menu', 'Connections', 'Immich') and w.step('a', 'Immich') if first else True
            w.press('a')
            ok = ok and waits(lambda: w.at('Immich Find', f'127.0.0.1:{port}')) and w.step('a', 'Email')
            return ok and type_words(w, dw, 's@x.io') and w.step('start', 'Password') and \
                type_words(w, dw, 'dfgh') and w.step('start', 'Immich Show')
        check(w.step('menu', 'systems') and waits(lambda: not fake.W.keys), f'MENU at What to Show Here: its key is off the server: {len(fake.W.keys)}')
        # SELECT opens nothing here: with Quick Settings up, Right would be its own
        check(to_page() and w.press('select') and w.step('right', 'Immich Show', 'some') and w.step('a', 'Immich Pick', 'Lisbon 2026') and w.press('select')
              and w.to('down', 'Family', 'Immich Pick') and w.to('up', 'Lisbon 2026', 'Immich Pick'), 'SELECT opens nothing while an account is being connected')
        check(w.step('menu', 'systems')
              and waits(lambda: not fake.W.keys), f'MENU at Albums to Show: its key is off the server: {len(fake.W.keys)}')
        check(to_page() and w.step('b', 'Immich') and waits(lambda: not fake.W.keys), 'B at What to Show Here: its key is off the server')
        W = fake.W
        W.hold = True
        W.fail = [{'on': 'POST /api-keys', 'how': 'hold'}]
        w.press('a')
        # The email is there still: the page was not left
        check(waits(lambda: w.at('Immich Find', f'127.0.0.1:{port}')) and w.step('a', 'Email') and w.step('start', 'Password') and type_words(w, dw, 'dfgh')
              and w.step('start', 'Immich Signing In') and waits(lambda: asked()[-1] == 'POST /api-keys') and w.step('menu', 'systems'), 'MENU as the key is asked for')
        W.hold = False
        check(waits(lambda: asked()[-1] == 'POST /auth/logout') and not W.keys and not W.sessions, f'the one the server made is off it again: {len(W.keys)}')
        fake.W.fail = []
        # Not Now, then Disconnect: connected, with nothing of the card sent
        check(to_page() and w.step('a', 'Immich Back Up', 'back up') and w.step('menu', 'systems') and waits(lambda: not fake.W.keys),
              f'MENU at Back Up Screenshots: its key is off the server: {len(fake.W.keys)}')
        check(to_page() and w.step('a', 'Immich Back Up', 'back up') and w.step('right', 'Immich Back Up', 'not now') and w.step('a', 'Immich Connected'), 'Not Now: connected')
        check(w.step('a', 'Immich', 'Account') and w.to('down', 'Back Up Screenshots', 'Immich'), 'its settings')
        check(not mine() and not (card / '.album/backup.txt').exists() and not any(a.startswith('POST /assets') for a in asked()), 'and nothing was sent')
        check(w.to('down', 'Disconnect', 'Immich'), 'Disconnect')
        w.press('a')
        check(waits(lambda: w.at('Disconnect')) and w.press('right') and w.press('a') and waits(lambda: not fake.W.keys), 'off again')
        check(waits(lambda: w.at('Connections')) and w.step('b', 'systems'), 'B: the home')
        check(to_page(), 'signed in once more')
        check(w.step('right', 'Immich Show', 'some') and w.step('a', 'Immich Pick', 'Lisbon 2026'), 'Some Albums: the albums')
        w.press('a')
        check(w.step('start', 'Immich Back Up', 'back up') and not mine(), 'one ticked: Back Up Screenshots is asked, and nothing went yet')
        check(w.step('b', 'Immich Pick', 'Done') and w.step('a', 'Immich Back Up', 'back up'), 'B: the albums, as they were ticked')
        check(w.step('right', 'Immich Back Up', 'not now') and w.step('left', 'Immich Back Up', 'back up') and not mine(), 'Not Now beside it')
        check(w.step('a', 'Immich Connected'), 'Back Up: connected')
        check(waits(lambda: len(mine()) == 6), f'every screenshot goes up: {len(mine())}')
        zy = lambda: next((a for a in fake.W.albums.values() if a['name'] == 'ZyperOS'), {'assets': []})
        check(waits(lambda: len(zy()['assets']) == 6) and all(' \u00b7 ' in a['about'] for a in mine()), 'into the album ZyperOS, each with its game and system')
        lines = lambda: (card / '.album/backup.txt').read_text().splitlines()
        check(waits(lambda: len(lines()) == 7), 'and the card\'s list has them')
        check(w.step('a', 'Immich', 'Account'), 'A: its settings')
        check(w.step('b', 'Connections', 'Immich') and w.step('b', 'systems'), 'B, B: the home')

        check(w.step('a', 'Album Library', shot[0]) and w.step('r1', 'Album Albums') and w.step('r1', 'Album Immich', 'Lisbon 2026'), 'Album has the third tab, on the album chosen')
        w.press('right')
        w.state()
        w.state()
        check(w.at('Album Immich', 'Lisbon 2026') and w.state().get('cursor') == 0, 'there is no other: no All Photos, no Favorites')
        read = w.text().count('album: in sight read')
        first = f'immich/{lisbon["assets"][0]}'
        check(w.step('a', 'Album Lisbon 2026', first), 'A opens it, on its newest photo')
        check(waits(lambda: w.text().count('album: in sight read') > read), 'its pictures come')
        n = len(fake.W.assets)
        check(w.step('y', 'Sort By', 'Newest First') and w.step('down', 'Sort By', 'Oldest First') and w.step('b', 'Album Lisbon 2026', first), 'Y: Sort By, its two orders, and B leaves the one there is')
        check(w.step('x', 'Album Sheet', 'Save to Handheld') and w.step('b', 'Album Lisbon 2026', first), 'X opens its Details, with no Delete first, and B is the album again')
        check(w.step('right', 'Album Lisbon 2026', f'immich/{lisbon["assets"][1]}') and len(fake.W.assets) == n and not (card / '.album/deleted.txt').exists(), 'and nothing there has changed')
        check(w.step('a', 'Album Viewer', f'immich/{lisbon["assets"][1]}') and w.step('x', 'Album Sheet', 'Save to Handheld'), 'the viewer, and its More')
        w.press('a')
        saved = lambda: sorted(p.name for p in (card / 'Pictures').glob('Immich *.jpg'))
        check(waits(lambda: len(saved()) == 1) and saved() == ['Immich 2026-11-20 12.00.00.jpg'], f'Save to Handheld: {saved()}')
        check(waits(lambda: w.at('Album Viewer')) and w.step('menu', 'Album Sheet'), 'again')
        w.press('a')
        check(waits(lambda: len(saved()) == 2) and saved()[0].endswith('(2).jpg'), f'over nothing: {saved()}')
        # Select Several: two at once, each to a file of its own
        check(w.step('b', 'Album Lisbon 2026') and w.step('menu', 'Album') and w.to('down', 'Select Several', 'Album') and w.step('a', 'Album Lisbon 2026'), 'Select Several on its photos')
        w.press('a')
        check(w.step('right', 'Album Lisbon 2026', f'immich/{lisbon["assets"][2]}') and w.press('a') and w.step('x', '2 ', 'Save to Handheld') and w.step('a', 'Album Lisbon 2026'), 'two picked: Save to Handheld')
        check(waits(lambda: len(saved()) == 4) and len(set(saved())) == 4 and len(fake.W.assets) == n, f'both are in Pictures, and nothing there has changed: {saved()}')
        check(w.step('b', 'Album Immich', 'Lisbon 2026'), 'B: the tab')

        check(w.step('menu', 'Album') and w.to('down', 'Immich', 'Album') and w.step('a', 'Immich', 'Account'), 'Album\'s menu has Immich')
        check(w.to('down', 'Photos Here', 'Immich') and w.step('a', 'Immich Show', 'some'), 'Photos Here: What to Show Here, on what is on')
        kept = list(fake.W.keys)
        check(w.step('a', 'Immich Pick') and w.step('b', 'Immich Show', 'some'), 'its albums, and B')
        # Connected, SELECT opens here too, and the ticks not kept yet wait under it
        check(w.step('select', dw.SHEET) and w.step('b', 'Immich Show', 'some'), 'SELECT opens Quick Settings over it, and B closes it')
        check(w.step('a', 'Immich Pick') and w.to('down', 'Lisbon 2026', 'Immich Pick') and w.press('a') and w.to('down', 'Family', 'Immich Pick') and w.press('a')
              and w.step('select', dw.SHEET) and w.step('b', 'Immich Pick', 'Family'), 'another album ticked for the one that was, SELECT, and B: the albums, on the same one')
        check(w.step('start', 'Immich', 'Photos Here') and w.step('b', 'Album') and w.step('b', 'Album Immich', 'Family'), 'the ticks are as they were: the tab has that album')
        check(w.step('menu', 'Album') and w.to('down', 'Immich', 'Album') and w.step('a', 'Immich', 'Account') and w.to('down', 'Photos Here', 'Immich')
              and w.step('a', 'Immich Show', 'some'), 'Photos Here again')
        check(w.step('left', 'Immich Show', 'all') and w.step('a', 'Immich', 'Photos Here'), 'All Photos')
        check(list(fake.W.keys) == kept, 'and the account\'s own key is as it was')
        check(w.step('b', 'Album') and w.step('b', 'Album Immich', 'All Photos'), 'the tab has All Photos')
        newest = max((a for a in fake.W.assets.values()), key=lambda a: a['at'])
        check(w.step('a', 'Album All Photos') and waits(lambda: w.state().get('focus', '').startswith('immich/')), f'A opens it: {newest["name"]}')
        top = w.state().get('focus')
        read = w.text().count('album: in sight read')
        check(waits(lambda: w.text().count('album: in sight read') > read or read > 1), 'its pictures come')
        check(w.step('b', 'Album Immich') and w.step('r1', 'Album Library'), 'B, R1: the Library')
        first = w.state().get('focus')
        check(w.step('x', 'Album Sheet') and w.to('down', 'Delete', 'Album Sheet'), 'More has Delete there')
        w.press('a')
        check(waits(lambda: (card / '.album/deleted').exists() and w.state().get('focus') != first), 'and it deletes on the card')
        check(len(mine()) == 6 and not any('DELETE /assets' in a for a in asked()), 'and never on the server')
        check(w.step('b', 'systems'), 'B: the home')

        net.unlink()
        n = len(asked())
        check(w.step('a', 'Album Library') and w.step('l1', 'Album Immich', 'All Photos') and w.step('a', 'Album All Photos', top),
              'with no network the photos that were seen show')
        check(len(asked()) == n, 'and the server is asked nothing')
        check(w.step('b', 'Album Immich'), 'B: the tab')
        net.write_text('')

        check(w.step('menu', 'Album') and w.to('down', 'Immich', 'Album') and w.step('a', 'Immich', 'Account') and w.to('up', 'Disconnect', 'Immich'), 'its settings again, Disconnect')
        w.press('a')
        check(waits(lambda: w.at('Disconnect')) and w.press('right') and w.press('a'), 'asked first')
        check(waits(lambda: not fake.W.keys), 'the key is off the server')
        check(waits(lambda: w.at('Album')) and w.step('b', 'Album Library'), 'and Album is on its Library, its two tabs')
        check(w.step('l1', 'Album Albums') and w.step('l1', 'Album Library'), 'L1: Albums, and round again')
        check(not (card / 'userdata/album/immich').exists() and len(mine()) == 6, 'its pictures are off the handheld, and every one stays in Immich')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    said = log.read_text(errors='replace')
    check('dfgh' not in said and not any(k in said for k in [*fake.W.keys]), 'the log has no password')
    bad = [(a['on'], a['bad']) for a in fake.W.asked if a.get('bad') and 'login' not in a['on']
           # held for longer than the launcher waits, on a busy computer: its session is over by then
           and (a['on'], a['bad']) != ('POST /api-keys', 'Invalid user token')]
    check(not bad, f'no request the server\'s schema does not have, nor one with a key it does not know: {bad[:5]}')
    fake.W = fake.World('4.0.1')
    log2 = under_viewer(binary, desk, rs, dw, fake, tmp)
    fake.W = fake.World('4.0.1')
    new_card(binary, desk, rs, dw, aw, fake, tmp)
    no_network(binary, desk, rs, dw, tmp)
    fake.W = fake.World('4.0.1')
    server_video(binary, desk, rs, dw, aw, fake, tmp)
    for cut in (False, True):
        fake.W = fake.World('4.0.1')
        few_pictures(binary, desk, rs, dw, aw, fake, tmp, cut)
    if fails:
        print(f'check-immich-walk: {len(fails)} failed (logs {log}, {log2})')
        return 1
    print('ok: Immich by its keys: found, signed in, backed up, looked at, and disconnected')
    return 0


if __name__ == '__main__':
    sys.exit(main())
