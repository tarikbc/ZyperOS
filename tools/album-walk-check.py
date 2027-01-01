#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-album-walk: Album in the real launcher, by its keys (DESIGN.md 11.68).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the Pixel 2, on the README's demonstration card with six
screenshots as the hotkey names them and one file of the player's own in
Pictures/. The home starts on Album's group. Then:

  - A opens its page, on the Library, on the newest picture;
  - Right goes to the next picture, and A opens it in the viewer;
  - Right there steps to the picture after; MENU opens its sheet and B
    closes it;
  - X deletes the picture on the screen at once: its file is in
    .album/deleted under its own path, .album/deleted.txt has its line, and
    the viewer is on the picture that took its place;
  - B goes back to the Library, on that picture;
  - R1 turns to Albums, on Favorites; A on Recently Deleted (the last
    album) opens it on the deleted picture; Y there restores it: the file
    is back, and the album is empty;
  - B, then B again, and the home is back, Album right after MP4;
  - A again: L2 zooms the Library out to months, then years, where it ends,
    and R2 back in, the focus on the same picture all along;
  - A, R2 twice and the d-pad: the picture zoomed and moved, still that one;
    B is the whole of it; START is the slideshow, which goes on to the next
    in its time, and B the viewer on that one; L2 there is the page again;
  - Y opens Sort By: Oldest First, and the focus is on the oldest picture; Newest
    First again;
  - MENU, Shortcuts: Zoom Out put on START, which then zooms, and L2 does not;
  - MENU, Controls: its page on Album's tab, and B is Album.

Delete reads the card no second time: the page reads it once, as it opens.

Then a second card, with fifteen photos of 12 megapixels in Pictures/, slow
to read: A opens the page, SELECT opens MP4 over it and B closes that, and
MENU opens its menu, before they are in. The pictures in sight are all read
while the menu is up, as they are with none.

And a third, with a recording the newest of its pictures and a stand-in for
MP4's daemon: A on it in the viewer plays it, by its file, A again pauses it
and A goes on; the zoom's keys do nothing to it; at its end A plays it from
the start; Right stops it as it goes to the next picture, and so does B. One
that does not open is said once, and its picture is there again.

Then sixty such photos, and the viewer run through thirty of them and back
before the page's own are read: none of those in sight stays gray. And a card
with no room (tools/fullcard.c): Delete asks first, on Cancel, and deletes the
one picture alone.

And a game's two screenshots, each made its cover by Use as Cover, then a cover
of the player's own from Pictures, and one left beside the game gone there: the cover
there was is Before all along, also once the first was made smaller.

And a shelf's games in two folders of the card, one of the same name in each:
the pictures of both are in Album, and Use as Cover, Change Cover, Put Back and
Delete Game are of the one whose folder it is, never of the other.

And Select Several: two picked with A, and Delete puts both into Recently
Deleted; there START picks all, and Restore puts both back; B leaves it, and the page
stays. With a card that is full Delete asks once for all of them, on Cancel.

And the slideshow's music: with nothing playing the favorites play, R1 is the
next song, A holds the song and the pictures, and B ends both. Over a song of
MP4's that plays it goes on; another choice in Details plays in its place, and B
gives it back where it was, as what MP4 goes on with at the next start too.

And a PlayStation game with a cover and two screenshots: X on the shelf, Change
Cover, and each of the two made its cover; the one there was is Before all
along, and Put Back gives it again to the byte.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the screen and the focus desk's `state` says.

    python3 tools/album-walk-check.py          (make check-album-walk, after make native)
    python3 tools/album-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import socket
import sqlite3
import struct
import subprocess
import sys
import tempfile
import threading
import time
from contextlib import closing
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scratch  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent

fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def png(w, h):
    """A grey picture, as the hotkey writes a file: the viewer zooms only one that reads"""
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress((b'\0' + b'\x80' * w) * h)) + chunk(b'IEND', b''))


PNG = png(256, 224)

SHOTS = ['SNES/Super Metroid (USA) 2026-11-20 09.12.40.png',
         'SNES/Super Metroid (USA) 2026-11-20 09.10.00.png',
         'PlayStation/Metal Gear Solid (USA) 2026-11-19 12.44.09.png',
         'SNES/Super Metroid (USA) 2026-11-18 21.40.05.png',
         'PlayStation/Metal Gear Solid (USA) 2026-11-17 10.00.00.png',
         'SNES/A Game Since Deleted (USA) 2026-11-16 17.20.48.png']


def under_menu(binary, desk, rs, dw, tmp):
    """Photos slow to read, and the page's menu opened before they are in"""
    from PIL import Image

    card = tmp / 'card-photos'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    (card / 'Pictures').mkdir(exist_ok=True)
    photo = tmp / 'photo.jpg'
    Image.linear_gradient('L').resize((4000, 3000)).convert('RGB').save(photo, quality=85)
    for k in range(15):
        f = card / f'Pictures/Photo {k:02d}.jpg'
        f.write_bytes(photo.read_bytes())
        os.utime(f, (1790000000 + k * 60, 1790000000 + k * 60))
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    sock = Path(tempfile.gettempdir()) / f'zyalbum-menu-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2-photos.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    read = 'album: in sight read'
    try:
        check(w.up('systems'), 'photos: the home is up, on Album')
        check(w.step('a', 'Album Library', 'Pictures/Photo 14.jpg'), 'A opens its page, on the newest photo')
        # MP4 lets go of what the workers have, and the page asks again after
        check(w.mp4('MP4 / Library'), "SELECT, and A on the song's tile: MP4, before they are in")
        check(w.step('b', 'Album Library', 'Pictures/Photo 14.jpg'), 'B: the page again')
        if read in w.text():
            print('  note the photos were read before MENU was pressed: nothing to see under the menu')
        check(w.step('menu', 'Album'), 'MENU opens its menu')
        check(dw.until(lambda: proc.poll() is not None or read in w.text()) and read in w.text(),
              'the photos in sight are read with the menu up')
        check(w.step('b', 'Album Library', 'Pictures/Photo 14.jpg'), 'B closes the menu')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    return log


def past_tiles(binary, desk, rs, dw, tmp):
    """Photos slow to read, and the viewer run through more of them than the
    workers' list holds before the page's own are in: back on the page, each
    of those in sight is read all the same"""
    from PIL import Image

    card = tmp / 'card-run'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    (card / 'Pictures').mkdir(exist_ok=True)
    photo = tmp / 'run.jpg'
    Image.linear_gradient('L').resize((4000, 3000)).convert('RGB').save(photo, quality=85)
    name = lambda k: f'Pictures/Photo {k:02d}.jpg'
    for k in range(60):
        (card / name(k)).write_bytes(photo.read_bytes())
        os.utime(card / name(k), (1790000000 + k * 60, 1790000000 + k * 60))
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zyr-', dir='/tmp'))
    log = tmp / 'pixel2-run.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    read = 'album: in sight read'
    try:
        check(w.up('systems') and w.step('a', 'Album Library', name(59)) and w.step('a', 'Album Viewer', name(59)),
              'sixty photos: the viewer, at once')
        if read in w.text():
            print('  note the page was read before the viewer opened: nothing for it to push out')
        ok = all(w.step('right', 'Album Viewer', name(k)) for k in range(58, 28, -1))
        ok = ok and all(w.step('left', 'Album Viewer', name(k)) for k in range(30, 60))
        check(ok, 'Right thirty times, and Left as many')
        check(w.step('b', 'Album Library', name(59)), 'B: the page, where it was')
        check(dw.until(lambda: proc.poll() is not None or read in w.text(), 30) and read in w.text(), 'and no tile of it stays gray')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def cut_recording(binary, desk, rs, dw, tmp):
    """A recording that a cut left, made whole while the page is open"""
    card = tmp / 'card-cut'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    names = ['Screenshots/' + f for f in SHOTS[:3]]
    for f in names:
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(PNG)
    whole = 'Screenshots/SNES/Super Metroid (USA) 2026-11-21 08.00.00.mp4'
    part = card / 'Screenshots/SNES/.Super Metroid (USA) 2026-11-21 08.00.00.mp4.part'
    part.parent.mkdir(parents=True, exist_ok=True)
    part.write_bytes(bytes(300000))
    part.with_suffix('.list').write_bytes(b'rows')
    recording = mp4(34200, PNG)
    (tmp / 'whole.mp4').write_bytes(recording)
    go, zyrec = tmp / 'cut-go', card / 'ZyperOS/zyrec'
    zyrec.unlink(missing_ok=True)
    zyrec.write_text(f'#!/bin/sh\nwhile [ ! -e "{go}" ]; do sleep 0.1; done\ncat "{tmp / "whole.mp4"}" > "$2"\n')
    zyrec.chmod(0o755)
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zyc-', dir='/tmp'))
    log = tmp / 'pixel2-cut.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    try:
        waiting = str(part.relative_to(card))
        check(w.up('systems') and part.exists(), 'a cut recording: the home is up before it is whole')
        check(w.step('a', 'Album Library', waiting), 'Album has it at once, at its place, the newest')
        w.press('x')
        time.sleep(0.4)
        check(w.at('Album Library', waiting), 'X says no there: Details with no row is no page')
        check(w.step('a', 'Album Viewer', waiting), 'A opens it: it is being repaired')
        w.press('x')
        time.sleep(0.4)
        check(w.at('Album Viewer', waiting) and w.step('b', 'Album Library', waiting), 'X has nothing for it yet, and B goes back')
        check(w.step('right', 'Album Library', names[0]) and w.step('right', 'Album Library', names[1]), 'and Album moves meanwhile')
        go.write_text('')
        # recname_give reserves an empty name before the rename. Album removes
        # the list after the rename, once the recording is on the card.
        def finished():
            return not part.exists() and not part.with_suffix('.list').exists() and (card / whole).read_bytes() == recording

        check(dw.until(lambda: proc.poll() is not None or finished(), 40) and proc.poll() is None,
              'it gets its name with the page open')
        check(w.state().get('focus') == names[1], 'the focus stays on the picture it was on')
        check(w.step('left', 'Album Library', names[0]) and w.step('left', 'Album Library', whole), 'and the recording is at its place, the newest')
        check(w.step('b', 'systems') and 'cut short, and made whole' in w.text(), 'the home says that it is in Album')
    finally:
        go.write_text('')
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def lost_recording(binary, desk, rs, dw, tmp):
    """A recording that could not be made whole: in Album as what it is, tried
    again from its details, and off the card only by the player's own answer"""
    card = tmp / 'card-lost'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    pic = 'Screenshots/' + SHOTS[0]
    (card / pic).parent.mkdir(parents=True, exist_ok=True)
    (card / pic).write_bytes(PNG)
    part = card / 'Screenshots/SNES/.Super Metroid (USA) 2026-11-21 08.00.00.mp4.part'
    lost, whole = str(part.relative_to(card)), 'Screenshots/SNES/Super Metroid (USA) 2026-11-21 08.00.00.mp4'
    beside = [part.with_suffix('.list'), part.with_suffix('.left')]
    part.parent.mkdir(parents=True, exist_ok=True)
    part.write_bytes(bytes(300000))
    beside[0].write_bytes(b'rows')
    beside[1].write_text('x')
    (tmp / 'lost.mp4').write_bytes(mp4(34200, PNG))
    able, zyrec = tmp / 'lost-able', card / 'ZyperOS/zyrec'
    zyrec.unlink(missing_ok=True)
    zyrec.write_text(f'#!/bin/sh\n[ -e "{able}" ] || exit 4\ncat "{tmp / "lost.mp4"}" > "$2"\n')
    zyrec.chmod(0o755)
    env = desk.card_env(card, None)
    for k in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', k], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zyl-', dir='/tmp'))
    log = tmp / 'pixel2-lost.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    waits = lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and ok()
    details = lambda row: w.step('x', 'Album Sheet', 'Try Again') and w.to('down', row, 'Album Sheet')
    try:
        check(w.up('systems') and w.step('a', 'Album Library', lost), 'a recording that could not be made whole is in Album, the newest')
        check(details('Delete') and w.step('down', 'Album Sheet', 'Try Again'), 'its details: Try Again and Delete, and nothing else')
        w.press('a')
        check(waits(lambda: beside[1].read_text() == 'x' and w.state().get('focus') is not None) and part.is_file(), 'Try Again, in vain: it is kept')
        time.sleep(0.5)
        if w.at('Album Viewer'):
            w.press('b')
        check(waits(lambda: w.at('Album Library', lost)), 'and at its place as before')
        check(details('Delete'), 'Delete in its details')
        w.press('a')
        time.sleep(0.5)
        w.press('b')
        time.sleep(0.5)
        check(part.is_file() and all(p.is_file() for p in beside), 'asked first, and B leaves all of it')
        w.press('b')
        able.write_text('')
        check(waits(lambda: w.at('Album Library', lost)) and w.step('a', 'Album Viewer', lost), 'A opens it')
        w.press('a')
        # It has its name first, and what stood beside it goes after that is on the card
        check(waits(lambda: (card / whole).is_file() and not part.exists() and not any(p.exists() for p in beside)), 'A there tries again: whole, with its name')
        check(proc.poll() is None, 'and the launcher runs')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def home_count(binary, desk, rs, dw, tmp):
    """The number under Album on the home: the last start's at once, no folder
    of pictures read for it, and the card's own once the home has stood. That
    count never moves the home: a group found empty stays until the next start,
    and a card that had none has its first picture there from the first frame"""
    card = tmp / 'card-count'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for i in range(300):
        f = card / f'Pictures/Trip {i // 100}/{i:03}.png'
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(PNG)
    env = desk.card_env(card, None)
    for k in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', k], env=env, check=True, stdout=subprocess.DEVNULL)
    log = None
    pictures = card / 'Pictures'
    for at, (said, counted) in enumerate((('to be counted', 300), ('300 pictures', 300), ('300 pictures', 320),
                                          ('320 pictures', 0), ('', 0), ('1 picture', 1))):
        place = Path(tempfile.mkdtemp(prefix='zyn-', dir='/tmp'))
        log = tmp / f'pixel2-count-{at}.log'
        e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1')
        e.pop('ZYPEROS_HEADLESS', None)
        if at == 2:
            # From a computer, since: more pictures than the last start knew
            for i in range(20):
                (pictures / f'new {i:02}.png').write_bytes(PNG)
        elif at == 3:
            shutil.rmtree(pictures)
        elif at == 5:
            pictures.mkdir()
            (pictures / 'first.png').write_bytes(PNG)
        proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                                stderr=subprocess.STDOUT)
        w = dw.Walk(place / 'desk', proc, log)
        has = lambda t: [x for x in w.text().splitlines() if x.startswith('scan: Album') and x.endswith(t)]
        try:
            check(w.up('systems') and (has(said) if said else 'scan: Album' not in w.text()),
                  f'start {at + 1}: the home is up with "{said or "no Album"}"')
            check('album: counted' not in w.text(), f'start {at + 1}: and no count was waited for')
            check(dw.until(lambda: f'album: counted, {counted} and 0 deleted' in w.text(), 40),
                  f'start {at + 1}: the card is counted once the home has stood')
            # The number is kept, and Album still opens, with nothing in it too
            check(not said or w.step('a', 'Album Library') and w.step('b', 'systems'), f'start {at + 1}: Album opens and closes')
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
            shutil.rmtree(place, ignore_errors=True)
    return log


def full_card(binary, desk, rs, dw, tmp):
    """Delete with no room on the card for a line in Recently Deleted's list"""
    card, flag = tmp / 'card-full', tmp / 'full'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    names = ['Screenshots/' + f for f in SHOTS[:3]]
    for f in names:
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(PNG)
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    lib = tmp / 'fullcard.so'
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-shared', '-fPIC', '-o', str(lib),
                    str(ROOT / 'tools/fullcard.c'), '-ldl'], check=True)
    place = Path(tempfile.mkdtemp(prefix='zyf-', dir='/tmp'))
    log = tmp / 'pixel2-full.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1', FULLCARD_ROOT=str(card / '.album'), FULLCARD_FLAG=str(flag))
    e['DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'] = str(lib)
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    ask = lambda: (w.step('x', 'Album Sheet') and w.to('down', 'Delete', 'Album Sheet') and (w.press('a') or True)
                   and dw.until(lambda: proc.poll() is not None or w.state().get('focus') == 'Cancel') and w.state().get('focus') == 'Cancel')
    try:
        check(w.up('systems') and w.step('a', 'Album Library', names[0]) and w.step('a', 'Album Viewer', names[0]),
              'a full card: the viewer, on the newest')
        flag.write_text('')
        check(ask() and (card / names[0]).is_file(), 'Delete asks first, on Cancel, and the picture is there')
        check(w.step('a', 'Album Sheet', 'Delete') and w.step('b', 'Album Viewer', names[0]) and (card / names[0]).is_file(), 'A on Cancel: nothing is deleted')
        check(ask() and w.step('b', 'Album Sheet', 'Delete') and w.step('b', 'Album Viewer', names[0]) and (card / names[0]).is_file(), 'nor by B')
        check(ask() and w.step('right', None, 'Delete') and w.step('a', 'Album Viewer', names[1]) and not (card / names[0]).exists(),
              'Delete, chosen: it is off the card, and the next in its place')
        check(not (card / '.album/deleted' / names[0]).exists() and all((card / f).is_file() for f in names[1:]), 'and nothing else is')
        flag.unlink()
        check(w.step('x', 'Album Sheet') and w.to('down', 'Delete', 'Album Sheet') and w.step('a', 'Album Viewer', names[2])
              and (card / '.album/deleted' / names[1]).is_file(), 'with room again Delete asks nothing, and it is in Recently Deleted')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def mp4(ms, still):
    """A recording as the launcher reads one (src/vidstill.h): a length, a shape and a still"""
    def box(name, *parts):
        body = b''.join(parts)
        return struct.pack('>I', 8 + len(body)) + name + body
    cover = box(b'udta', box(b'meta', bytes(4), box(b'ilst', box(b'covr', box(b'data', struct.pack('>II', 14, 0), still)))))
    return (box(b'ftyp', b'isom', bytes(4)) + box(b'moov', box(b'mvhd', bytes(12), struct.pack('>II', 1000, ms), bytes(80)),
            box(b'trak', box(b'tkhd', bytes(76), struct.pack('>II', 299 << 16, 224 << 16))), cover))


class Daemon:
    """A stand-in mp4d (src/mp4d/mp4d.c's protocol): what it is asked, in order"""
    def __init__(self, path):
        self.got, self.file, self.conn, self.at = [], '', None, 0.0
        self.mute = ()               # hears these, and says nothing: a file still opening
        self.broken = False          # a file it is to play does not open
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.bind(str(path))
        self.sock.listen(2)
        threading.Thread(target=self.serve, daemon=True).start()

    def say(self, *lines):
        try:
            self.conn.sendall(''.join(l + '\n' for l in lines).encode())
        except OSError:
            pass

    def state(self, word):
        self.say(f'STATE\tstate={word}\tpath={self.file}', f'POS\tat={self.at:.1f}\tlen=34.2')

    def end(self):
        self.say(f'END\tpath={self.file}')
        self.state('stopped')

    def heard(self):
        """What the launcher says until it is gone. It may go with our last
        words unread, which Linux gives the reader as a reset; the next
        launcher connects all the same"""
        try:
            yield from self.conn.makefile()
        except ConnectionError:
            pass

    def serve(self):
        while True:
            try:
                self.conn, _ = self.sock.accept()
            except OSError:
                return
            self.say('READY\tproto=12')
            self.state('stopped')
            self.say('SINK\tdevice=default')
            for line in self.heard():
                verb, *rest = line.rstrip('\n').split('\t')
                arg = dict(x.split('=', 1) for x in rest if '=' in x)
                if verb == 'PLAY':
                    self.file, self.at = arg['path'], float(arg.get('at', 0))
                    if not self.broken: self.say('META\ttitle=x\tartist=\talbum=\tlen=34.2\tchapters=0\tvideo=299x224')
                if verb == 'SEEK':
                    self.at = float(arg['at'])
                    self.got.append(f'SEEK {self.at:.1f}')
                    self.say(f'POS\tat={self.at:.1f}\tlen=34.2')
                if verb == 'PLAY' and self.broken:
                    self.say(f'ERROR\twhy=it would not open\tpath={self.file}')
                elif verb in ('PLAY', 'PAUSE', 'RESUME', 'STOP'):
                    if verb not in self.mute:
                        self.state('paused' if arg.get('paused') == '1' else {'PLAY': 'playing', 'PAUSE': 'paused', 'RESUME': 'playing', 'STOP': 'stopped'}[verb])
                if verb in ('PLAY', 'PAUSE', 'RESUME', 'STOP'):
                    self.got.append(verb if verb != 'PLAY' else 'PLAY ' + arg['path'] + (' held' if arg.get('paused') == '1' else ''))


def to_deleted(w, dw):
    """From the first of the albums to the last, Recently Deleted"""
    for _ in range(12):
        if w.at('Album Albums', 'Recently Deleted'):
            break
        was = w.state().get('cursor')
        w.press('right')
        if not dw.until(lambda: w.proc.poll() is not None or w.state().get('cursor') != was):
            return False
    return w.at('Album Albums', 'Recently Deleted')


def details_rows(w, dw):
    """X on the player, and each row's words; B is the player again"""
    w.press('x')
    rows = []
    dw.until(lambda: w.state().get('focus') == 'Speed')
    while w.state().get('focus') not in rows and len(rows) < 12:
        rows.append(w.state().get('focus'))
        was = w.state().get('cursor')
        w.press('down')
        dw.until(lambda: w.state().get('cursor') != was)
    w.step('b', 'Now Playing')
    return rows


def recording(binary, desk, rs, dw, tmp):
    """A recording in the viewer, played by MP4's daemon"""
    card = tmp / 'card-video'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    names = ['Screenshots/SNES/Super Metroid (USA) 2026-11-21 08.00.00.mp4'] + ['Screenshots/' + f for f in SHOTS[:2]]
    for f in names:
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(mp4(34200, PNG) if f.endswith('.mp4') else PNG)
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
        db.execute("INSERT OR REPLACE INTO settings(key,value) VALUES('video.mode','repeat one')")
    place = Path(tempfile.mkdtemp(prefix='zyv-', dir='/tmp'))
    d = Daemon(place / 'mp4')
    # zyrec's --trim, written down and answered with a short one
    trims, zyrec = tmp / 'trims', card / 'ZyperOS/zyrec'
    (tmp / 'part.mp4').write_bytes(mp4(3000, PNG))
    zyrec.parent.mkdir(exist_ok=True)
    zyrec.unlink(missing_ok=True)
    zyrec.write_text(f'#!/bin/sh\n[ "$1" = --trim ] || exit 4\ncp "{tmp / "part.mp4"}" "$8"\n'
                     f'printf \'%s\\n\' "$2" "$4" "$6" "$8" > "{trims}.new" && mv "{trims}.new" "{trims}"\n')
    zyrec.chmod(0o755)
    log = tmp / 'pixel2-video.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1', ZYPEROS_MP4_SOCKET=str(place / 'mp4'))
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    asked = lambda want: dw.until(lambda: proc.poll() is not None or d.got == want) and d.got == want
    play = 'PLAY ' + str(card / names[0])
    try:
        check(w.up('systems'), 'a recording: the home is up, on Album')
        check(w.step('a', 'Album Library', names[0]), 'A opens its page, on the recording')
        check(w.step('a', 'Album Viewer', names[0]) and not d.got, 'A opens it in the viewer, and it waits')
        w.press('a')
        check(asked([play]), 'A plays it')
        check(dw.until(lambda: w.at('Now Playing')), 'on the player films have')
        w.press('a')
        check(asked([play, 'PAUSE']), 'A pauses it')
        w.press('a')
        check(asked([play, 'PAUSE', 'RESUME']), 'A goes on')
        d.got.clear()
        d.at = 34.2
        d.end()
        check(asked([play + ' held']), 'it plays to its end, and stands there')
        d.got.clear()
        w.press('a')
        check(asked(['SEEK 0.0', 'RESUME']), 'A: from the start')
        w.press('r1')
        check(w.at('Now Playing') and asked(['SEEK 0.0', 'RESUME']), 'R1: no clip after it')
        # Details, and the picture that is out as a screenshot beside it
        w.press('x')
        check(dw.until(lambda: w.state().get('focus') == 'Speed'), 'X: Details, a clip\'s')
        check(w.to('down', 'Save This Frame', w.state().get('screen')), 'with Save This Frame')
        w.press('a')
        shots = lambda: [p for p in (card / 'Screenshots/SNES').glob('Super Metroid (USA) *.png') if p.stat().st_size and str(p.relative_to(card)) not in names]
        check(dw.until(lambda: len(shots()) == 1) and struct.unpack('>II', shots()[0].read_bytes()[16:24]) == (299, 224),
              'which is a screenshot of its game, at its own size')
        # Loop is a clip's own: MP4's Repeat One is not it, and it is not MP4's
        w.press('x')
        check(dw.until(lambda: w.state().get('focus') == 'Speed') and w.to('down', 'Loop', w.state().get('screen')), 'Loop in Details')
        w.press('right')
        w.press('b')
        check(dw.until(lambda: w.at('Now Playing')), 'Right: the whole of it, from Off, and B')
        d.got.clear()
        d.at = 34.2
        d.end()
        check(asked([play]), 'it goes round')
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db:
            check(db.execute("SELECT value FROM settings WHERE key='video.mode'").fetchone() == ('repeat one',), "and MP4's Repeat is as it was")
        # Trim: a start and an end, too near each other first
        w.press('x')
        check(dw.until(lambda: w.state().get('focus') == 'Speed') and w.to('down', 'Trim', w.state().get('screen')), 'Trim in Details')
        w.press('a')
        check(dw.until(lambda: d.got and d.got[-1] == 'PAUSE'), 'it waits, for the start of the new clip')
        w.press('a')
        w.press('a')
        check(dw.until(lambda: 'The new clip must be at least 1 second long.' in w.text()) and not trims.exists(), 'an end on its start: said, and none is made')
        for _ in range(3):
            n = len(d.got)
            w.press('right')
            check(dw.until(lambda: len(d.got) > n), 'Right: a second on')
        w.press('a')
        check(dw.until(trims.exists), 'A: the new clip is made')
        ask = trims.read_text().split('\n')
        check(ask[0] == str(card / names[0]) and int(ask[2]) - int(ask[1]) == 3000 and
              ask[3].startswith(str(card / 'Screenshots/SNES/Super Metroid (USA) ')) and ask[3].endswith('.mp4'), 'of its three seconds, under its game')
        check(dw.until(lambda: 'Clip saved' in w.text()), 'and said, once it is there')
        # Name: typed, and said in the file
        w.press('x')
        check(dw.until(lambda: w.state().get('focus') == 'Speed') and w.to('down', 'Name', w.state().get('screen')), 'Name in Details')
        w.press('a')
        check(dw.until(lambda: not w.at('Now Playing')), 'A: the keyboard')
        w.press('a')
        w.press('start')
        check(dw.until(lambda: b'\xa9nam' in (card / names[0]).read_bytes()), 'a letter, and START: the file says it')
        check(dw.until(lambda: w.at('Now Playing')), 'and the player again')
        d.got.clear()
        w.press('b')
        check(dw.until(lambda: w.at('Album Viewer', names[0])) and asked(['STOP']), 'B: its picture, and it stops')
        # One that does not open, as a file cut short: said once, and its picture again
        d.broken, n = True, len(d.got)
        w.press('a')
        check(dw.until(lambda: 'Cannot play ' in w.text()), 'one that does not open: said')
        check(dw.until(lambda: w.at('Album Viewer', names[0])), 'and its picture again')
        w.state(), w.state()
        check(d.got[n:].count(play) == 1 and not [x for x in d.got[n:] if x.endswith(' held')] and w.text().count('mp4: Cannot play ') == 1,
              f'asked for once, and said once ({d.got[n:][:6]}, {w.text().count("mp4: Cannot play ")})')
        d.broken = False
        check(w.step('b', 'Album Library', names[0]), 'B: the page, on it')
        # Deleted, it is only looked at
        check(w.step('a', 'Album Viewer', names[0]) and w.step('x', 'Album Sheet') and w.to('down', 'Delete', 'Album Sheet') and w.step('a', 'Album Viewer'),
              'Delete in its Details')
        check(w.step('b', 'Album Library') and w.step('r1', 'Album Albums', 'Favorites') and to_deleted(w, dw) and
              w.step('a', 'Album Recently Deleted', names[0]) and w.step('a', 'Album Viewer', names[0]), 'it is in Recently Deleted')
        d.got.clear()
        w.press('a')
        check(asked(['PLAY ' + str(card / '.album/deleted' / names[0])]) and dw.until(lambda: w.at('Now Playing')), 'where A plays it too')
        rows = details_rows(w, dw)
        check({'Speed', 'Loop'} <= set(rows) and not {'Save This Frame', 'Trim', 'Name', 'Picture'} & set(rows), f'with nothing in Details that would make a file or change one: {rows}')
        check(w.step('b', 'Album Viewer', names[0]) and w.step('b', 'Album Recently Deleted', names[0]) and w.step('b', 'Album Albums') and w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def album_cover(binary, desk, rs, dw, tmp):
    """Album's Use as Cover on two of a game's screenshots, one after the
    other: the cover there was is Before all along"""
    card = tmp / 'card-album-cover'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    roms = card / 'Roms/PlayStation'
    game = sorted(p.stem for p in roms.iterdir() if p.is_file() and p.suffix in ('.chd', '.cue', '.pbp', '.m3u'))[0]
    names = [f'Screenshots/PlayStation/{game} {t}.png' for t in ('2026-11-20 09.12.40', '2026-11-19 12.44.09')]
    # As large as a handheld's screen: the cover is made smaller once it is in
    # its place (src/artshrink.h), and has another size from then on
    for f, wh in zip(names, ((1280, 720), (640, 480))):
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(png(*wh))
    cover, before = roms / f'.media/{game}.png', roms / f'.media/.before/{game}.png'
    cover.parent.mkdir(exist_ok=True)
    cover.write_bytes(png(200, 200))
    was = cover.read_bytes()
    # Two more of the player's own: one in Pictures, one still beside the game
    covers = 'Pictures/Covers/PlayStation'
    kept, left = card / covers / f'{game}.png', roms / f'.media/{game}.png.kept'
    kept.parent.mkdir(parents=True)
    kept.write_bytes(png(300, 200))
    left.write_bytes(png(90, 90))
    own, beside = kept.read_bytes(), left.read_bytes()
    t = time.mktime((2026, 11, 1, 12, 0, 0, 0, 0, -1))
    os.utime(kept, (t, t))
    size = lambda p: struct.unpack('>II', p.read_bytes()[16:24])
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zya-', dir='/tmp'))
    log = tmp / 'pixel2-album-cover.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    use = lambda: w.step('x', 'Album Sheet') and w.to('down', 'Use as Cover', 'Album Sheet') and (w.press('a') or True)
    now = lambda wh: dw.until(lambda: proc.poll() is not None or size(cover) == wh) and size(cover) == wh
    try:
        check(w.up('systems') and w.step('a', 'Album Library', names[0]) and w.step('a', 'Album Viewer', names[0]),
              'covers: the viewer, on the newest screenshot')
        check(use() and now((512, 288)), 'X, Use as Cover: it is the cover, made smaller')
        check(before.read_bytes() == was, 'and the one there was is Before')
        check(dw.until(lambda: w.at('Album Viewer')) and w.step('right', 'Album Viewer', names[1]) and use() and now((512, 384)),
              'Right, X, Use as Cover: the older one is')
        check(before.read_bytes() == was, 'and Before is the cover from before both')
        check(not left.exists() and (card / covers / f'{game} (2).png').read_bytes() == beside,
              'the one left beside the game is in Pictures, under a name of its own')
        check(dw.until(lambda: w.at('Album Viewer')) and w.step('right', 'Album Viewer', f'{covers}/{game}.png') and use() and now((300, 200)),
              'Right, the one in Pictures, X, Use as Cover: it is the cover again')
        check(cover.read_bytes() == own == kept.read_bytes() and before.read_bytes() == was, 'to the byte, there still, and Before as it was')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def own_cover(binary, desk, rs, dw, tmp):
    """Change Cover in a game's details: two of its screenshots tried, and the
    cover from before them put back"""
    card = tmp / 'card-cover'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    roms = card / 'Roms/PlayStation'
    game = sorted(p.stem for p in roms.iterdir() if p.is_file() and p.suffix in ('.chd', '.cue', '.pbp', '.m3u'))[0]
    shots, sizes = [(1280, 720), (640, 480)], [(512, 288), (512, 384)]     # the newest first, and each made smaller
    for (w, h), t in zip(shots, ('2026-11-20 09.12.40', '2026-11-19 12.44.09')):
        f = card / f'Screenshots/PlayStation/{game} {t}.png'
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(png(w, h))
    cover = roms / f'.media/{game}.png'
    cover.parent.mkdir(exist_ok=True)
    cover.write_bytes(png(200, 200))
    was = cover.read_bytes()
    left = roms / f'.media/{game}.png.kept'      # one of the player's own, with no place left
    left.write_bytes(png(90, 90))
    beside = left.read_bytes()
    size = lambda p: struct.unpack('>II', p.read_bytes()[16:24])
    now = lambda wh: dw.until(lambda: proc.poll() is not None or size(cover) == wh) and size(cover) == wh
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=PlayStation'], env=env, check=True, stdout=subprocess.DEVNULL)
    place = Path(tempfile.mkdtemp(prefix='zyc-', dir='/tmp'))
    log = tmp / 'pixel2-cover.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    page = 'Change Cover'
    before = roms / f'.media/.before/{game}.png'
    try:
        check(w.up('systems'), 'a cover: the home is up, on the PlayStation')
        check(w.step('a', 'games'), 'A opens its shelf')
        w.press('x')
        check(dw.until(lambda: proc.poll() is not None or not w.at('games')) and w.to('down', page, most=16), 'X, Details: Change Cover is in it')
        check(w.step('a', page, 'Use as Cover') and w.state().get('cursor') == 0, 'A opens the newest screenshot')
        check(dw.until(lambda: proc.poll() is not None or 'Your other cover is in Album' in w.text()) and not left.exists()
              and (card / f'Pictures/Covers/PlayStation/{game}.png').read_bytes() == beside, 'and one left beside the game goes to Album, and it says so')
        check(w.step('a', page, 'Put Back') and w.state().get('cursor') == 1 and now(sizes[0]),
              'A: it is the cover, and A there is Put Back now')
        check(before.read_bytes() == was, 'the cover there was is Before')
        check(w.step('right', page, 'Use as Cover') and w.step('a', page, 'Put Back') and now(sizes[1]), 'Right and A: the older one is')
        check(before.read_bytes() == was, 'and Before is the cover from before both')
        check(w.step('a', page, 'Use as Cover') and cover.read_bytes() == was, 'A on the one in use: the cover there was, to the byte')
        w.press('b')
        check(dw.until(lambda: proc.poll() is not None or w.at(None, page)) and not w.at(page), 'B: the details, on the row')
        check(len(list((card / 'Screenshots/PlayStation').iterdir())) == 2, 'both screenshots where they were')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def kept_ways(binary, desk, rs, dw, tmp):
    """A cover of the player's own that is in Pictures/Covers, come to by each
    way there is in Album, with All Games on: that shelf has every game and a
    list of none (src/app.h's ref), and each group has its systems' again"""
    card = tmp / 'card-kept'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    roms = card / 'Roms/PlayStation'
    game = sorted(p.stem for p in roms.iterdir() if p.is_file() and p.suffix in ('.chd', '.cue', '.pbp', '.m3u'))[0]
    kept, shot = f'Pictures/Covers/PlayStation/{game}.png', f'Screenshots/PlayStation/{game} 2026-11-20 09.12.40.png'
    for name, wh in ((kept, (120, 120)), (shot, (640, 480))):
        (card / name).parent.mkdir(parents=True, exist_ok=True)
        (card / name).write_bytes(png(*wh))
    os.utime(card / kept, (1796000000, 1796000000))   # 2026-11-30: the newest
    cover = roms / f'.media/{game}.png'
    cover.unlink(missing_ok=True)
    env = desk.card_env(card, None)
    for k in ('tour.done=1', 'startup_system=Album'):
        subprocess.run([str(binary), '--set', k], env=env, check=True, stdout=subprocess.DEVNULL)
    # --set changes what a card has, and a new one has no All Games yet
    with closing(sqlite3.connect(env['ZYPEROS_USERDATA'] + '/zyperos.db')) as dev, dev:
        dev.execute('INSERT OR REPLACE INTO settings VALUES(?,?)', ('home.all', 'on'))
    place = Path(tempfile.mkdtemp(prefix='zyk-', dir='/tmp'))
    log = tmp / 'pixel2-kept.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(place / 'desk', proc, log)
    sheet = lambda back: w.step('x', 'Album Sheet') and w.to('down', 'Use as Cover', 'Album Sheet') and w.step('b', back, kept)
    try:
        check(w.up('systems'), 'a kept cover, All Games on: the home is up')
        check(w.step('a', 'Album Library', kept) and sheet('Album Library'), 'the Library, and its Details there: Use as Cover is in them')
        check(w.step('a', 'Album Viewer', kept) and sheet('Album Viewer'), 'the viewer, and its Details there')
        check(w.step('right', 'Album Viewer', shot) and w.step('left', 'Album Viewer', kept), 'from the picture beside it')
        check(w.step('start', 'Album Slideshow', kept) and w.step('b', 'Album Viewer', kept), 'the slideshow on it')
        check(w.step('b', 'Album Library', kept) and w.step('r1', 'Album Albums', 'Favorites') and w.to('right', 'Pictures', 'Album Albums'),
              'Albums, on Pictures')
        w.press('a')
        check(dw.until(lambda: proc.poll() is not None or w.state().get('focus') == kept) and w.state().get('focus') == kept, 'the album Pictures has it')
        at = w.state().get('screen')
        check(sheet(at) and w.step('a', 'Album Viewer', kept) and w.step('x', 'Album Sheet') and w.to('down', 'Use as Cover', 'Album Sheet'),
              'its Details and the viewer from there')
        w.press('a')
        check(dw.until(lambda: proc.poll() is not None or cover.is_file()) and cover.is_file(), 'Use as Cover: the game has it')
        check(proc.poll() is None, 'and the launcher runs')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        shutil.rmtree(place, ignore_errors=True)
    return log


def two_folders(binary, desk, rs, dw, tmp):
    """A shelf with its games in several folders of the card (src/library.h,
    "The folders of one shelf"), one of the same name in two of them: a picture
    is of the game in its own folder, in Album and in Change Cover, and that
    game's cover, Before and all, is the only one that changes or goes"""
    card = tmp / 'card-two-folders'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    # Both are EmulationStation's names of the Genesis (config/systems.cfg)
    files = {'megadrive': 'Two Folders (USA).bin', 'md': 'Two Folders (USA).md'}
    game = 'Two Folders (USA)'
    for folder, g in files.items():
        (card / 'Roms' / folder / '.media').mkdir(parents=True, exist_ok=True)
        (card / 'Roms' / folder / g).write_bytes(b'cart')
    cover = {f: card / f'Roms/{f}/.media/{game}.png' for f in files}
    before = {f: card / f'Roms/{f}/.media/.before/{game}.png' for f in files}
    for f, side in (('megadrive', 90), ('md', 200)):
        cover[f].write_bytes(png(side, side))
    was = {f: p.read_bytes() for f, p in cover.items()}
    names = [f'Screenshots/md/{game} 2026-11-21 10.00.00.png', f'Screenshots/megadrive/{game} 2026-11-20 10.00.00.png',
             f'Screenshots/md/{game} 2026-11-19 10.00.00.png']
    for n, wh in zip(names, ((640, 480), (640, 360), (640, 400))):
        (card / n).parent.mkdir(parents=True, exist_ok=True)
        (card / n).write_bytes(png(*wh))
    size = lambda p: struct.unpack('>II', p.read_bytes()[16:24]) if p.is_file() else None
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)

    def walk(shelf, log, body):
        subprocess.run([str(binary), '--set', f'startup_system={shelf}'], env=env, check=True, stdout=subprocess.DEVNULL)
        place = Path(tempfile.mkdtemp(prefix='zyf-', dir='/tmp'))
        e = dict(env, ZYPEROS_DESK_SOCK=str(place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1')
        e.pop('ZYPEROS_HEADLESS', None)
        proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                                stderr=subprocess.STDOUT)
        try:
            body(dw.Walk(place / 'desk', proc, log),
                 lambda ok: dw.until(lambda: proc.poll() is not None or ok()) and ok())
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
            shutil.rmtree(place, ignore_errors=True)

    def album(w, waits):
        use = lambda: w.step('x', 'Album Sheet') and w.to('down', 'Use as Cover', 'Album Sheet') and (w.press('a') or True)
        check(w.up('systems') and all(f'Roms/{f}' in w.text() for f in files), 'two folders: the home is up, both on the one shelf')
        check(w.step('a', 'Album Library', names[0]) and w.step('right', 'Album Library', names[1])
              and w.step('right', 'Album Library', names[2]), 'Album has the pictures of both, by their time')
        check(w.step('left', 'Album Library', names[1]) and w.step('left', 'Album Library', names[0]) and w.step('a', 'Album Viewer', names[0])
              and use() and waits(lambda: size(cover['md']) == (512, 384)), 'Use as Cover on the newest: its own game has it')
        check(before['md'].read_bytes() == was['md'] and cover['megadrive'].read_bytes() == was['megadrive']
              and not before['megadrive'].exists(), 'Before is in its folder, and the other of its name is as it was')
        check(waits(lambda: w.at('Album Viewer')) and w.step('right', 'Album Viewer', names[1]) and use()
              and waits(lambda: size(cover['megadrive']) == (512, 288)) and size(cover['md']) == (512, 384),
              "Right, and the same on the other's: that one has it, and the first keeps its own")
        check(before['megadrive'].read_bytes() == was['megadrive'] and before['md'].read_bytes() == was['md'], 'each with its own Before')

    def change(w, waits):
        page = 'Change Cover'
        check(w.up('systems') and w.step('a', 'games'), "the shelf, on the second folder's game")
        w.press('x')
        check(waits(lambda: not w.at('games')) and w.to('down', page, most=16) and w.step('a', page), 'X, Change Cover')
        # Its two screenshots and Before, and none of the other's
        seen = []
        for _ in range(6):
            at = w.state().get('cursor')
            if at in seen:
                break
            seen.append(at)
            w.press('right')
            if not dw.until(lambda: w.state().get('cursor') != at, 3):
                break
        check(len(seen) <= 3, f'its own screenshots alone ({len(seen)} place(s))')
        check(w.to('left', 'Put Back', page) and w.step('a', page, 'Use as Cover') and waits(lambda: cover['md'].read_bytes() == was['md']),
              'Put Back: the cover it had at first, to the byte')
        check(size(cover['megadrive']) == (512, 288), "and the other's is as it was")

    last = card / 'ZyperOS/.last'
    last.parent.mkdir(exist_ok=True)
    walk('Album', tmp / 'pixel2-two-folders.log', album)
    last.write_text(f"MD\n{files['md']}\n")
    walk('Genesis', tmp / 'pixel2-two-folders-cover.log', change)
    last.write_text(f"MD\n{files['md']}\n")
    r = subprocess.run([str(binary), '--shot', str(tmp / 'two-folders.png'), '--screen', 'games', '--delete-now'],
                       env=env, cwd=ROOT, capture_output=True, text=True)
    (tmp / 'two-folders-delete.log').write_text(r.stderr)
    check('delete: deleted.' in r.stderr and not (card / 'Roms/md' / files['md']).exists() and not cover['md'].exists()
          and not before['md'].exists(), 'Delete Game on it: its file, its cover and its Before go')
    check((card / 'Roms/megadrive' / files['megadrive']).is_file() and size(cover['megadrive']) == (512, 288)
          and before['megadrive'].read_bytes() == was['megadrive'], "the other's stay")
    check(all((card / n).is_file() for n in names), "and every screenshot, which are the player's")
    return tmp / 'pixel2-two-folders.log'


class Launcher:
    """The launcher on `card`, its home on Album; `more` is put in its environment"""
    def __init__(self, binary, desk, dw, tmp, card, name, **more):
        self.env = desk.card_env(card, None)
        for row in ('tour.done=1', 'startup_system=Album'):
            subprocess.run([str(binary), '--set', row], env=self.env, check=True, stdout=subprocess.DEVNULL)
        self.place = Path(tempfile.mkdtemp(prefix='zys-', dir='/tmp'))
        self.log = tmp / f'pixel2-{name}.log'
        self.binary, self.dw, self.more = binary, dw, more

    def __enter__(self):
        e = dict(self.env, ZYPEROS_DESK_SOCK=str(self.place / 'desk'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1', **{k: v(self.place) if callable(v) else v for k, v in self.more.items()})
        e.pop('ZYPEROS_HEADLESS', None)
        self.proc = subprocess.Popen([str(self.binary), '--device', 'pixel2'], env=e, stdout=open(self.log, 'w'),
                                     stderr=subprocess.STDOUT)
        return self.dw.Walk(self.place / 'desk', self.proc, self.log)

    def __exit__(self, *_):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        shutil.rmtree(self.place, ignore_errors=True)


def favorites(card):
    """The pictures marked on the card, by their paths"""
    try:
        with closing(sqlite3.connect(f'file:{card / "shared/.zyperos/library.db"}?mode=ro', uri=True, timeout=5)) as db, db:
            return sorted(k[len('album.fav:'):] for k, in db.execute("SELECT key FROM settings WHERE key LIKE 'album.fav:%'"))
    except sqlite3.Error:
        return None


def several(binary, desk, rs, dw, tmp):
    """Select Several: Delete and Restore of two, all of them, and a card with no room"""
    card, flag = tmp / 'card-several', tmp / 'several-full'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    names = ['Screenshots/' + f for f in SHOTS]
    for k, f in enumerate(names):
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(PNG + bytes([k]))        # each its own, to the byte
    bins = [card / '.album/deleted' / f for f in names]
    whole = lambda p, k: p.is_file() and p.read_bytes() == PNG + bytes([k])
    lib = tmp / 'several-full.so'
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-shared', '-fPIC', '-o', str(lib),
                    str(ROOT / 'tools/fullcard.c'), '-ldl'], check=True)
    with Launcher(binary, desk, dw, tmp, card, 'several', FULLCARD_ROOT=str(card / '.album'), FULLCARD_FLAG=str(flag),
                  **{'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(lib)}) as w:
        pick = lambda: w.step('menu', 'Album') and w.to('down', 'Select Several', 'Album') and w.step('a', 'Album ')
        picked = lambda n: w.step('x', f'{n} ') and w.step('b', 'Album ')
        check(w.up('systems') and w.step('a', 'Album Library', names[0]) and pick() and w.at('Album Library', names[0]), 'several: MENU, Select Several')
        w.press('x')
        w.press('a')
        check(w.step('right', 'Album Library', names[1]), 'X with none picked does nothing; A picks the first, and Right is the next')
        w.press('a')
        check(picked(2), 'A picks it too: X has what two can be done')
        w.press('a')
        check(picked(1), 'A again lets it go')
        w.press('a')
        check(w.step('x', '2 ', 'Add to Favorites') and w.step('a', 'Album Library', names[1]) and
              dw.until(lambda: w.proc.poll() is not None or favorites(card) == sorted(names[:2])), 'Add to Favorites: both')
        check(w.step('left', 'Album Library', names[0]) and pick(), 'Select Several again')
        w.press('a')
        check(w.step('right', 'Album Library', names[1]), 'the first')
        w.press('a')
        check(w.step('x', '2 ', 'Remove from Favorites') and w.step('down', '2 ', 'Delete') and w.step('a', 'Album Library', names[2]), 'and the second: Delete, and the next has the focus')
        check(all(whole(bins[k], k) and not (card / names[k]).exists() for k in (0, 1)), 'both are in .album/deleted, each under its own path')
        lst = (card / '.album/deleted.txt').read_text().splitlines()
        check([l.split('\t')[-1] for l in lst] == names[1::-1] and all((card / f).is_file() for f in names[2:]), 'the list has their lines, and no other is gone')
        check(favorites(card) == [], 'and a deleted picture is no favorite')
        check(w.text().count('album: read the card') == 1, 'the card is read no second time')
        ok = w.step('r1', 'Album Albums')
        for _ in range(12):
            if not ok or w.at('Album Albums', 'Recently Deleted'):
                break
            was = w.state().get('cursor')
            w.press('right')
            ok = dw.until(lambda: w.proc.poll() is not None or w.state().get('cursor') != was)
        check(ok and w.step('a', 'Album Recently Deleted', names[0]) and pick(), 'Recently Deleted, Select Several')
        w.press('start')
        check(picked(2), 'START picks all')
        w.press('start')
        w.press('a')
        check(picked(1), 'again: none; and A the one')
        w.press('start')
        check(w.step('x', '2 ', 'Restore') and w.step('a', 'Album Recently Deleted', ''), 'Restore: the album is empty')
        check(all(whole(card / names[k], k) and not bins[k].exists() for k in (0, 1)), 'and both are back where they were')
        check(w.step('b', 'Album Albums') and w.step('l1', 'Album Library') and pick(), 'the page, and Select Several')
        w.press('a')
        check(picked(1), 'one picked')
        at = w.state().get('focus')
        w.press('b')
        w.press('x')
        check(dw.until(lambda: w.at('Album Sheet')) and w.step('b', 'Album Library', at), 'B leaves it: X is the picture\'s Details again')
        # No room for a line in Recently Deleted's list: asked once, for both
        flag.write_text('')
        while w.state().get('focus') != names[0] and w.step('left', 'Album Library'):
            pass
        check(w.at('Album Library', names[0]) and pick(), 'a full card: Select Several')
        w.press('a')
        check(w.step('right', 'Album Library', names[1]), 'the first')
        w.press('a')
        ask = lambda: w.step('x', '2 ') and w.to('down', 'Delete', '2 ') and w.press('a') is not None and dw.until(lambda: w.proc.poll() is not None or w.state().get('focus') == 'Cancel')
        check(ask() and all((card / f).is_file() for f in names), 'and the second: Delete asks, on Cancel, and all are there')
        check(w.step('a', 'Album Library', names[1]) and all(whole(card / f, k) for k, f in enumerate(names)), 'Cancel: nothing is deleted')
        check(ask() and w.step('right', None, 'Delete') and w.step('a', 'Album Library', names[2]) and not any((card / f).exists() for f in names[:2]), 'Delete, chosen: both are off the card')
        check(all(whole(card / f, k) for k, f in enumerate(names) if k > 1) and not any(b.exists() for b in bins), 'and nothing else is')
        flag.unlink()
    return tmp / 'pixel2-several.log'


def show_music(binary, desk, rs, dw, tmp):
    """The slideshow's music beside MP4's queue, and its place in that after it"""
    card = tmp / 'card-music'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    names = ['Screenshots/' + f for f in SHOTS[:3]]
    for f in names:
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(PNG)
    song = lambda album, k: card / 'Music/Demo Library' / album / ['01 First Light.mp3', '02 Open Road.mp3', '03 Home Again.mp3'][k]
    fav = [song('Night Drive', 2), song('Quiet Hours', 1)]
    (card / 'Music/Playlists').mkdir(exist_ok=True)
    (card / 'Music/Playlists/Favorites.m3u8').write_text('#EXTM3U\n' + ''.join(f'../{f.relative_to(card / "Music")}\n' for f in fav))
    made = {}

    def socket_for(place):
        made['d'] = Daemon(place / 'mp4')
        return str(place / 'mp4')

    def kept():
        try:
            with closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True, timeout=5)) as db, db:
                r = db.execute("SELECT value FROM settings WHERE key='mp4.resume'").fetchone()
        except sqlite3.Error:
            return ''
        return r[0] if r else ''

    with Launcher(binary, desk, dw, tmp, card, 'music', ZYPEROS_MP4_SOCKET=socket_for) as w:
        check(w.up('systems'), 'the slideshow\'s music: the home is up')
        d = made['d']
        asked = lambda want: dw.until(lambda: w.proc.poll() is not None or d.got == want) and d.got == want
        check(w.step('a', 'Album Library', names[0]) and w.step('a', 'Album Viewer', names[0]) and w.step('start', 'Album Slideshow', names[0]),
              'START on a picture: the slideshow')
        check(asked([f'PLAY {fav[0]}']), 'the favorites play')
        w.press('r1')
        check(asked([f'PLAY {fav[0]}', f'PLAY {fav[1]}']), 'R1: the next song')
        d.got.clear()
        w.press('a')
        check(asked(['PAUSE']), 'A holds the song')
        check(w.step('right', 'Album Slideshow', names[1]), 'Right: the next picture, held too')
        w.press('a')
        check(asked(['PAUSE', 'RESUME']), 'A: both go on')
        check(w.step('b', 'Album Viewer', names[1]) and asked(['PAUSE', 'RESUME', 'STOP']), 'B: the picture that was on, and the song stops')
        check(not kept(), 'MP4 has nothing to go on with, as before')
        # A song of MP4's own
        check(w.step('b', 'Album Library', names[1]) and w.step('b', 'systems') and dw.to_mp4_category(w.sock, 'Music') and w.at('MP4 / Music', 'Playlists') and w.step('down', 'MP4 / Music', 'Artists') and
              w.step('a', 'MP4 / Music / Artists', 'Demo Library') and w.step('a', 'Artists / Demo Library', 'All Songs') and
              w.step('down', 'Artists / Demo Library', 'First Light') and w.step('a', 'Demo Library / First Light') and w.step('down', 'Demo Library / First Light', 'Open Road') and
              w.step('a', 'Now Playing'), 'a song plays in MP4')
        own = song('First Light', 1)
        check(dw.until(lambda: d.got and d.got[-1] == f'PLAY {own}'), 'the album\'s second')
        for _ in range(8):
            if w.at('systems') or not w.leaves('b'):
                break
        d.at = 12.0                 # of the song's 34.2 seconds
        d.state('playing')
        d.got.clear()
        check(w.at('systems') and w.step('a', 'Album Library') and w.step('menu', 'Album') and w.to('down', 'Play Slideshow', 'Album') and
              w.step('a', 'Album Slideshow'), 'the home, Album, and Play Slideshow in its menu')
        check(w.step('x', 'Slideshow', 'Music') and not d.got, 'it goes on with the song that plays; X is its Details')
        check(w.step('a', 'Music', 'Now Playing') and w.to('down', 'Shuffle All', 'Music') and w.step('a', 'Slideshow', 'Music') and
              dw.until(lambda: len(d.got) == 1) and d.got[0].startswith('PLAY '), 'Shuffle All in its place')
        place = kept().split('\t')
        check(place[:2] == ['playing', 'album'] and 12 <= float(place[2]) < 34 and place[3] == str(own.relative_to(card)), 'MP4\'s own place is kept')
        check(w.step('b', 'Album Slideshow') and w.press('r1') and dw.until(lambda: len(d.got) > 1), 'B and R1: another of them')
        d.at = 7.0
        d.got.clear()
        check(w.step('b', 'Album Library') and asked([f'PLAY {own}']) and 12 <= d.at < 34, 'B: the song there was is back, where it was')
        check(kept().endswith(str(own.relative_to(card))), 'and MP4 goes on with it at the next start')
        d.got.clear()
        d.end()
        check(asked([f'PLAY {song("First Light", 2)}']), 'then with the album\'s next')
    return tmp / 'pixel2-music.log'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    ap.add_argument('--cover', action='store_true', help='the four of covers alone')
    ap.add_argument('--several', action='store_true', help="Select Several and the slideshow's music alone")
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-album-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    tmp = Path(scratch.folder('zyperos-album-walk-'))
    if args.cover:
        print(f'logs {own_cover(binary, desk, rs, dw, tmp)}, {album_cover(binary, desk, rs, dw, tmp)}, '
              f'{two_folders(binary, desk, rs, dw, tmp)}, {kept_ways(binary, desk, rs, dw, tmp)}')
        return 1 if fails else 0
    if args.several:
        print(f'logs {several(binary, desk, rs, dw, tmp)}, {show_music(binary, desk, rs, dw, tmp)}')
        return 1 if fails else 0
    card = tmp / 'card'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for f in SHOTS:
        (card / 'Screenshots' / f).parent.mkdir(parents=True, exist_ok=True)
        (card / 'Screenshots' / f).write_bytes(PNG)
    (card / 'Pictures').mkdir(exist_ok=True)
    (card / 'Pictures/World Map.png').write_bytes(PNG)
    os.utime(card / 'Pictures/World Map.png', (1700000000, 1700000000))   # 2023: the oldest of all
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)

    sock = Path(tempfile.gettempdir()) / f'zyalbum-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    shot = ['Screenshots/' + f for f in SHOTS]
    gone = card / '.album/deleted' / shot[2]
    try:
        check(w.up('systems'), 'the home is up, on Album')
        check(w.step('a', 'Album Library', shot[0]), 'A opens its page, on the newest picture')
        check(w.step('right', 'Album Library', shot[1]), 'Right: the next picture')
        check(w.step('a', 'Album Viewer', shot[1]), 'A opens it in the viewer')
        check(w.step('right', 'Album Viewer', shot[2]), 'Right there: the picture after')
        w.press('y')
        check(w.step('x', 'Album Sheet', 'Play Game'), 'Y does nothing, and X opens its Details')
        check(w.step('b', 'Album Viewer', shot[2]), 'B closes it')
        check(w.step('x', 'Album Sheet') and w.to('down', 'Delete', 'Album Sheet') and (card / shot[2]).is_file() and w.step('a', 'Album Viewer', shot[3]),
              'Delete in Details: gone at once, and the next takes its place')
        check(w.text().count('album: read the card') == 1, 'and the card is read no second time for it')
        check(gone.is_file() and not (card / shot[2]).exists(), 'its file is in .album/deleted, under its own path')
        lst = card / '.album/deleted.txt'
        check(lst.is_file() and lst.read_text().rstrip('\n').endswith('\t' + shot[2]), 'and the list has its line')
        check(w.step('b', 'Album Library', shot[3]), 'B: the Library, on that picture')
        check(w.step('r1', 'Album Albums', 'Favorites'), 'R1: Albums, on Favorites')
        check(to_deleted(w, dw), 'Recently Deleted is the last album')
        check(w.step('a', 'Album Recently Deleted', shot[2]), 'A opens it, on the deleted picture')
        check(w.step('x', 'Album Sheet', 'Restore') and w.step('a', 'Album Recently Deleted', ''), 'X, Restore: back, and the album is empty')
        check((card / shot[2]).is_file() and not gone.exists(), 'its file is back where it was')
        check(w.text().count('album: read the card') == 1, 'and the card is read no second time for that either')
        check(w.step('b', 'Album Albums'), 'B: the albums')
        check(w.step('b', 'systems'), 'B: the home')
        # by their places: the home goes round, so its first shelf is beside its last too
        mp4 = w.state().get('cursor') if w.step('left', 'systems', 'MP4') else None
        check(mp4 is not None and w.step('right', 'systems', 'SHOT') and w.state().get('cursor') == mp4 + 1,
              'Album is right after MP4 there')
        said = lambda what, n: dw.until(lambda: proc.poll() is not None or w.text().count(what) >= n) and w.text().count(what) == n

        def zoom(to):
            """R2, until the picture is at `to` times. It zooms only once the photo itself is there, and a busy computer
            still loads it: then the press is the edge's. Two answers after a press, its pass is over and its line in the log"""
            line = f'album: picture at {to}x'
            n = w.text().count(line)
            return dw.until(lambda: proc.poll() is not None or (w.press('r2') and w.state() and w.state() and w.text().count(line) > n))

        check(w.step('a', 'Album Library', shot[0]) and w.step('right', 'Album Library', shot[1]), 'A: the page again, one to the right')
        check(w.step('x', 'Album Sheet', 'Play Game') and w.step('b', 'Album Library', shot[1]), 'on the page X opens Details, and B is the page again')
        check(w.step('y', 'Sort By', 'Newest First') and w.step('b', 'Album Library', shot[1]), 'Y: Sort By, on the order there is, and B is the page as it was')
        check(w.step('y', 'Sort By') and w.step('down', 'Sort By', 'Oldest First') and w.step('a', 'Album Library', 'Pictures/World Map.png'), 'Oldest First: on the oldest picture')
        check(w.step('right', 'Album Library', shot[5]), 'and the next oldest beside it')
        check(w.step('y', 'Sort By', 'Oldest First') and w.step('up', 'Sort By', 'Newest First') and w.step('a', 'Album Library', shot[0]) and w.step('right', 'Album Library', shot[1]),
              'Newest First again')
        check(w.step('x', 'Album Sheet') and w.to('down', 'Add to Favorites', 'Album Sheet') and w.step('a', 'Album Library', shot[1])
              and w.step('x', 'Album Sheet') and w.to('down', 'Remove from Favorites', 'Album Sheet') and w.step('x', 'Album Library', shot[1]),
              'Add to Favorites in it: the page, with the picture a favorite; X closes it too')
        w.press('l2')
        check(said('album: zoom 2', 1) and w.at('Album Library', shot[1]), 'L2: the months, on the same picture')
        w.press('l2')
        check(said('album: zoom 3', 1) and w.at('Album Library', shot[1]), 'L2: the years, on the same picture')
        w.press('l2')
        w.press('r2')
        check(said('album: zoom 2', 2) and w.text().count('album: zoom 3') == 1, 'L2 at the end does nothing, and R2 zooms in')
        w.press('r2')
        check(said('album: zoom 1', 1) and w.at('Album Library', shot[1]), 'R2: as it ships')
        check(w.step('a', 'Album Viewer', shot[1]), 'A: the viewer')
        check(zoom(2) and said('album: picture at 2x', 1), 'R2: the picture at twice its size')
        zoom(3)
        w.press('right')
        check(said('album: picture at 3x', 1) and w.at('Album Viewer', shot[1]), 'R2 and Right: three times, moved, the same picture')
        w.press('b')
        check(said('album: picture at 1x', 1) and w.at('Album Viewer', shot[1]), 'B: the whole of it')
        # A hides the card and the strip, and nothing but A brings them back
        bars = lambda word, n: dw.until(lambda: w.text().count('album: bars ' + word) >= n) and w.text().count('album: bars ' + word) == n
        check(bars('hidden', 1) and bars('back', 1), 'the bars: hidden for the picture at twice its size, back with the whole of it')
        w.press('a')
        check(bars('hidden', 2), 'A hides them')
        check(w.step('right', 'Album Viewer', shot[2]) and w.step('left', 'Album Viewer', shot[1]) and w.step('x', 'Album Sheet') and w.step('b', 'Album Viewer', shot[1]), 'Right, Left, X and B')
        w.press('y')
        zoom(2)
        w.press('b')
        check(said('album: picture at 1x', 2) and bars('back', 1), 'and Y, R2 and B: hidden through all of it')
        w.press('a')
        check(bars('back', 2), 'A: back')
        zoom(2)
        w.press('a')
        w.press('b')
        check(said('album: picture at 1x', 3) and bars('back', 3) and bars('hidden', 3), 'back by A in a picture at twice its size: the whole of it has them too')
        w.press('a')
        check(bars('hidden', 4) and w.step('b', 'Album Library', shot[1]) and w.step('a', 'Album Viewer', shot[1]), 'hidden, B, and the picture opened again')
        w.press('a')
        check(bars('hidden', 5) and bars('back', 3), 'it had them: A hides them')
        w.press('a')
        check(bars('back', 4), 'and A again')
        check(w.step('start', 'Album Slideshow', shot[1]), 'START: the slideshow, from this picture')
        check(dw.until(lambda: w.at('Album Slideshow', shot[2]), 12), 'and in its time the next one is on')
        check(w.step('b', 'Album Viewer', shot[2]), 'B: the viewer, on the picture it was on')
        check(w.step('left', 'Album Viewer', shot[1]), 'Left: the one before')
        check(w.step('l2', 'Album Library', shot[1]), 'L2 there: the page')
        check(w.step('menu', 'Album', 'Play Slideshow') and w.step('a', 'Album Slideshow', shot[1]), 'Play Slideshow in the menu')
        check(w.step('b', 'Album Library', shot[1]), 'B: the page')
        check(w.step('menu', 'Album') and w.to('down', 'Controls', 'Album') and w.step('a', 'Controls', 'In Album'), 'MENU: Controls, on Album\'s page')
        check(w.step('r1', 'Controls', 'In a clip') and w.step('b', 'Album') and w.step('b', 'Album Library', shot[1]), 'R1: a clip\'s beside it; B, B: Album')
        check(w.step('menu', 'Album') and w.to('down', 'Shortcuts', 'Album') and w.step('a', 'Shortcuts', 'Zoom Out'), 'MENU: Shortcuts')
        w.press('a')
        check(dw.until(lambda: 'Press a button' in w.text()) and True, 'A on Zoom Out waits for a button')
        w.press('start')
        check(said('album: shortcuts START R2 L1 R1', 1), 'START is Zoom Out')
        check(w.step('b', 'Album') and w.step('b', 'Album Library', shot[1]), 'B, B: the page')
        w.press('l2')
        w.press('start')
        check(said('album: zoom 2', 3), 'START zooms out, and L2 does nothing')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    log2 = under_menu(binary, desk, rs, dw, tmp)
    log3 = recording(binary, desk, rs, dw, tmp)
    log4 = album_cover(binary, desk, rs, dw, tmp)
    log5 = past_tiles(binary, desk, rs, dw, tmp)
    log6 = full_card(binary, desk, rs, dw, tmp)
    log9 = cut_recording(binary, desk, rs, dw, tmp)
    log7 = own_cover(binary, desk, rs, dw, tmp)
    log8 = two_folders(binary, desk, rs, dw, tmp)
    log10 = kept_ways(binary, desk, rs, dw, tmp)
    log11 = lost_recording(binary, desk, rs, dw, tmp)
    log12 = home_count(binary, desk, rs, dw, tmp)
    log13 = several(binary, desk, rs, dw, tmp)
    log14 = show_music(binary, desk, rs, dw, tmp)
    if fails:
        print(f'check-album-walk: {len(fails)} failed (logs {log}, {log2}, {log3}, {log4}, {log5}, {log6}, {log7}, {log8}, {log9}, {log10}, {log11}, {log12}, {log13}, {log14})')
        return 1
    print('ok: Album by its keys: the Library, the viewer and its sheet, Delete into Recently Deleted, and Restore; '
          'photos read under its menu; a recording played, paused and stopped; several at once, and the slideshow\'s music')
    return 0


if __name__ == '__main__':
    sys.exit(main())
