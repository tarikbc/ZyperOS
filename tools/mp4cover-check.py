#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-mp4-cover-looks: MP4 looks on the card for an album's cover once,
not once a frame while the album's card waits for its picture
(src/mp4_screen.c's cover_file and g_found).

The shelf asks for a card's cover each frame until the card has its picture.
An album whose cover is a picture in its own folder had that folder listed
at each of those calls: card reads on the thread that draws, for every card
that waits, which is every card a held direction brings on.

The real launcher in desk mode's dummy window, as check-music-pages runs it,
on the README's media card against the stand-in daemon. Each of the three
albums gets a large cover.png in its folder, which takes many frames to
decode, and no cover in its songs (the stand-in says so). The walk opens the
shelf of albums from the Library and waits until every card has its picture.
The launcher counts its looks on the card for a cover and says the count to
the desk (`state`'s cover_looks): from before the shelf to all pictures in,
it is no more than three an album, however many frames went by; and it does
not grow while a direction is held over the shelf after that.

Every wait is for an event, never a time. build-native/zyperos must be built
(make native)."""
import importlib.machinery
import importlib.util
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
fails = []

ALBUMS = ('First Light', 'Night Drive', 'Quiet Hours')
SIDE = 3000                      # a cover's side: a decode of many frames
EACH = 3                         # the most looks an album may take: for a file MP4 keeps, for its size, and one to spare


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


def big_png(path, side, rgb):
    """A square PNG of one color, large and quick to write"""
    def chunk(kind, body):
        out = struct.pack('>I', len(body)) + kind + body
        return out + struct.pack('>I', zlib.crc32(kind + body) & 0xFFFFFFFF)
    raw = (b'\x00' + bytes(rgb) * side) * side
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', side, side, 8, 2, 0, 0, 0)) +
                     chunk(b'IDAT', zlib.compress(raw, 1)) + chunk(b'IEND', b''))


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zymc-m-{os.getpid()}.sock'
    dsock = short / f'zymc-d-{os.getpid()}.sock'
    cdir = short / f'zymc-c-{os.getpid()}'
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

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-20:]))
        return False

    def shot(tag):
        path = tmp / f'{tag}.png'
        walk.ask(dsock, f'shot {path}')
        shots[tag] = path
        return path

    def on_screen(tag, was=None):
        """A screen's foot the same in two shots, and not `was`: it stands"""
        seen = []

        def ok():
            seen.append(quit_check.rows(shot(tag), *FOOT))
            return any(seen[-1]) and seen[-1] != was and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        w = walk.Walk(dsock, p, logp)

        def looks():
            return int(w.state().get('cover_looks', -1))

        def settled():
            """Every picture asked for is on its card, and no look is on its way: twice the same"""
            a, b = w.state(), w.state()
            return a.get('art') is True and b.get('art') is True and a.get('cover_looks') == b.get('cover_looks')

        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn') and
                  # The home's pictures in before the Library opens: one that is ready later waits
                  # for a shelf to take it, the Library takes none, and `art` stays false over it
                  waited(settled, 'the home\'s pictures in'))
            if ok:
                w.press('select')
                ok = waited(lambda: drawn('MP4 / Library'), 'SELECT: MP4 opens on its Library') and \
                    waited(on_screen('library'), 'the Library on the screen')
            if ok:
                ok = w.to('down', 'Albums', 'MP4')
                check(ok, f'Down to Albums in the Library ({w.state().get("focus")})')
            if ok:
                ok = waited(settled, 'the Library still') and looks() >= 0
                check(ok, f'the launcher says its looks for a cover to the desk ({looks()})')
            if ok:
                before = looks()
                library = quit_check.rows(shots['library'], *FOOT)
                w.press('a')
                ok = (waited(on_screen('shelf', library), 'A on Albums: the shelf of albums') and
                      waited(settled, 'every album\'s picture on its card'))
            if ok:
                took = looks() - before
                check(took <= EACH * len(ALBUMS),
                      f'{len(ALBUMS)} albums with a cover in their folder: {took} looks on the card until their '
                      f'pictures were in (no more than {EACH} an album)')
                check(not [l for l in log().splitlines() if 'a cover too large to show' in l],
                      'and none of the three was turned away for its size')
                # A direction held over the shelf, its cards all in: not one look more
                at = looks()
                walk.ask(dsock, 'press right')
                ok = (waited(lambda: 'right' in w.state().get('held', []), 'Right held: the launcher has it down') and
                      waited(on_screen('held'), 'the shelf at rest under the held direction') and waited(settled, 'no picture asked for'))
                held = looks() - at
                walk.ask(dsock, 'release right')
                check(ok and held == 0, f'a direction held over the shelf: {held} looks on the card')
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
        print('check-mp4-cover-looks: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-mp4cover-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        for k, album in enumerate(ALBUMS):
            big_png(card / 'Music/Demo Library' / album / 'cover.png', SIDE, (40 + 60 * k, 90, 160 - 40 * k))
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-mp4-cover-looks: {len(fails)} failed (the log in {tmp})')
        return 1
    print('check-mp4-cover-looks: an album\'s cover is looked for on the card once, not once a frame while its card waits')
    return 0


if __name__ == '__main__':
    sys.exit(main())
