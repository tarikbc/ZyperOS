#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-card2-walk: a second card in the real launcher (DESIGN.md "A second
card", src/card2_shelf.h), as my picks in the second card lab have it
(2026-12-10): one library, the card's name in the details, grey when out,
asked once.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, whose profile has two card slots, on the README's
demonstration card. cardslot is a state file of the walk's own
(ZYPEROS_CARDSLOT_STATE) and the mounted card a folder (ZYPEROS_CARD2), as
ROCKNIX leaves one: roms/gba with two games of its own and one the system
card has too, and roms/gbc, a system the system card has no game for.
Then:
  - the card in at the start: the question over the home, "A second card is
    in TF2", the cursor on Add Its Games, nothing written on the card yet; A:
    "3 games joined from the second card", Spotlight's and fseventsd's marks
    at its top (src/macfiles.h), and the home has the Game Boy Color, the
    second card's alone; a Mac's files on it (._ twins, .DS_Store, its
    Spotlight index, a __MACOSX folder) none of its games;
  - on the GBA shelf, the second card's games, named as its gamelist.xml
    names them; X on one: the details' Card row says Second Card; the game
    on both cards is there once;
  - the state file says "absent": "Second card out", its games stay, grey:
    A on one is refused, "Put the second card back in TF2", A's word "Play
    (card out)", and the Card row "Second Card (out)";
  - the state file mounted again: "Second card back" over "Its games are in.",
    and under it "Next time, put it in with the handheld off.", which the
    card in at the start never got;
  - the state file "repairing" (the repair Storage asks for): its games
    grey, nothing said; mounted again: read again, nothing said;
  - the next start with the same card: the listing the last one kept on the
    system card (src/card2lib.h) on the shelves right after the first frame,
    the card read again behind it, and nothing written when it is the same;
  - no game on the system card, all of them on the second: "Checking" and
    "Reading the second card" with the games found, never "No games yet"
    before the card is read; the next start with its games on the first
    frame, on the shelf the last one left; a game deleted on a computer
    since: "It could not start", no save, no play time; a power-off's game
    gone back into; the card out, another card, a changed systems.cfg, and a
    system card that takes no file; Downloads opened meanwhile; and with
    cardslot gone, "No games yet";
  - a start with the card out: no Game Boy Color on the home, the GBA shelf
    without the second card's games, no question;
  - Play Time opened while the card is checked, and while its games are read:
    the top bar's mark of the card, gone once that is over with the page open;
  - a start with the card in: "Second card ready" over "3 games joined.", asked
    no more; with the place left on the Game Boy Color (the second card's own
    shelf, not on the home until its games join), the home goes there as
    they join, unless the player moved first;
  - a power-off in a game the second card alone has: the next start, its
    card read after the home, goes back into it once its games join; with
    no card in, nothing starts and the record stays for the next start; a
    game on neither card: its record cleared once the card's games join;
  - another card (a new serial), Not Now: "Not now" over "Storage can add
    its games later.", none of its games, and no question at the next start; nothing
    written on it, no mark at its top, its games not used;
  - a card with an OpenBOR game (run as a program: a port's request), and
    one with a PICO-8 cart, each joined, then the game a FIFO and the cart a
    link to the system card, as an ext4 card can have them: A on each is
    refused, "It could not start", before any way it starts;
  - a card with a port beside its folder (PortMaster's layout, its
    port.json there) and PortMaster's script another system left: the port
    joins the Ports shelf and the script does not; Delete Game on it asks,
    its folders found on its own card; A starts its script there;
  - as the Pixel 2, whose profile has one slot, with the same card in the
    same state: nothing of it at all;
  - as the R36S on a system older than its ZyperOS folder, whose "has" line
    names no cardslot (ZYPEROS_SYSTEM_FILE stands for /etc/zyperos/system,
    which names it in every walk above), a new card in: nothing of it at all
    either (card2_offered).
Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the panel a key lands on, as desk's `state` says it, a
string drawn, or a line of the launcher's log.

    python3 tools/card2-walk-check.py          (make check-card2-walk, after make native)
    python3 tools/card2-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import fakediatom  # noqa: E402

import scratch

ASK = 'A second card is in TF2'
# The line for a card put in while the handheld runs, its first line as the
# pill breaks it
PUT_IN = 'Next time, put it in'
SERIAL, OTHER = '1A2B-3C4D', '9F9F-0000'
MINE = ['Lumen Drift (USA).gba', 'Moss Garden (World).gba']
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


def mounted(serial):
    return (f'seq 1\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n'
            f'label GAMES\nserial {serial}\nsize 255870000000\n')


class Start:
    """One launcher on the card, as `device`, its walk and its log"""

    def __init__(self, binary, env, tmp, device, name):
        self.sock = Path(tempfile.gettempdir()) / f'zyc2-{os.getpid()}-{name}.sock'
        self.sock.unlink(missing_ok=True)
        # Desk mode in SDL's dummy window, as every desk mode check runs it:
        # no window or sound on the computer, desk mode on anyway (src/device/desk.c)
        e = dict(env, ZYPEROS_DESK_SOCK=str(self.sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1')
        e.pop('ZYPEROS_HEADLESS', None)
        self.log = tmp / f'{name}.log'
        self.proc = subprocess.Popen([str(binary), '--device', device], env=e, stdout=open(self.log, 'w'),
                                     stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)


def drawn(w, text):
    return dw.until(lambda: any(text in d for d in w.drawn()), 15)


def ready(w, n):
    """The toast of a card that was in at the start: its title, and its games"""
    return drawn(w, 'Second card ready') and drawn(w, f'{n} games joined.')


def came_back(w):
    """The toast of a card put in again"""
    return drawn(w, 'Second card back') and drawn(w, 'Its games are in.')


def home_has(w, tag):
    """`tag` among the home's systems: Right once round them all"""
    first = w.state().get('focus')
    for _ in range(40):
        if w.at('systems', tag):
            return True
        was = w.state().get('cursor')
        w.press('right')
        if not dw.until(lambda: w.state().get('cursor') != was, 10) or w.state().get('focus') == first:
            return w.at('systems', tag)
    return False


def shelf_games(w):
    """The games on the shelf stood on, Right once round them all (the cover
    row's step; Down jumps an initial)"""
    seen, first = [], w.state().get('focus')
    for _ in range(40):
        seen.append(w.state().get('focus'))
        was = w.state().get('cursor')
        w.press('right')
        if not dw.until(lambda: w.state().get('cursor') != was, 10) or w.state().get('focus') == first:
            break
    return seen


def marks_in(wide, high, rows):
    """The first column of the top bar's marks in a picture, the row at its right
    (src/topbar.h's TOPBAR_TOP, 30 units high on a canvas of 1024 by 768), or the
    picture's width with no mark up: a mark more moves it to the left. The row
    ends at STATUS_RIGHT. What else can stand at this height ends before it and is
    no mark: the menu's "again for Quick Settings" as it fades, a toast"""
    band = rows[49 * high // 768:79 * high // 768]
    at = None
    for x in range(960 * wide // 1024 + 2, wide // 2, -1):
        lit = [sum(row[x]) // 3 for row in band]
        if max(lit) - min(lit) > 12:
            at = x
        elif (at or 960 * wide // 1024) - x > 32 * wide // 1024:
            break
    return at or wide


def marks_at(w, shot, pixels):
    """marks_in the panel as it is now"""
    if not dw.ask(w.sock, f'shot {shot}').get('ok'):
        raise OSError('no picture of the panel')
    return marks_in(*pixels(shot))


def played(card):
    """The play sessions written for this card's games (src/stats.h)"""
    out = []
    for f in (card / 'shared').rglob('library.db'):
        db = sqlite3.connect(f)
        out += [k for k, in db.execute("select key from settings where key like 'sess.%'")]
        db.close()
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-card2-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    storage = module('storage_walk', ROOT / 'tools/storage-walk-check.py')
    tmp = Path(scratch.folder('zyperos-card2-'))
    starts, fifos = [], []

    def start(device, name, other=None):
        s = Start(binary, other or env, tmp, device, name)
        starts.append(s)
        return s

    try:
        card, c2, state = tmp / 'card', tmp / 'card2', tmp / 'cardslot-state'
        rs.demo_card(card, None, {'artwork': {}})
        desk.card_sounds(card)
        gba = sorted((card / 'Roms').glob('Game Boy Advance/*.gba'))
        both = gba[0].name if gba else 'none.gba'
        (c2 / 'roms/gba').mkdir(parents=True)
        (c2 / 'roms/gbc').mkdir()
        for g in MINE + [both]:
            (c2 / 'roms/gba' / g).write_bytes(b'\0' * 4096)
        (c2 / 'roms/gbc/Tidepool (USA).gbc').write_bytes(b'\0' * 4096)
        # A Mac had it: its twins, Finder's .DS_Store, Spotlight's index and
        # a zip's __MACOSX, none of them a game (src/macfiles.h)
        for g in MINE:
            (c2 / 'roms/gba' / ('._' + g)).write_bytes(b'\0' * 4096)
        (c2 / 'roms/gba/.DS_Store').write_bytes(b'\0' * 64)
        (c2 / 'roms/gba/__MACOSX').mkdir()
        (c2 / 'roms/gba/__MACOSX' / ('._' + MINE[0])).write_bytes(b'\0' * 4096)
        (c2 / 'roms/gba/__MACOSX/Extra (USA).gba').write_bytes(b'\0' * 4096)
        (c2 / '.Spotlight-V100/Store-V2').mkdir(parents=True)
        (c2 / '.Spotlight-V100/Store-V2/Game (USA).gba').write_bytes(b'\0' * 4096)
        marks = (c2 / '.metadata_never_index', c2 / '.fseventsd/no_log')
        # ROCKNIX's names for its games, in its gamelist.xml
        (c2 / 'roms/gba/gamelist.xml').write_text(
            '<?xml version="1.0"?>\n<gameList>\n  <game>\n    <path>./Moss Garden (World).gba</path>\n'
            '    <name>Moss Garden Deluxe</name>\n  </game>\n</gameList>\n')
        dw.write_whole(state, mounted(SERIAL))
        env = desk.card_env(card, None)
        (tmp / 'system').write_text('has cardslot\n')
        (tmp / 'system-old').write_text('has usbdrive hostapd\n')
        # The launcher's flags (a port's request, its way back) in the
        # walk's folder, never the computer's /tmp
        (tmp / 'flags').mkdir()
        env.update(ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_DIATOM_SOCKET=str(tmp / 'd.sock'),
                   ZYPEROS_DIATOM_PIDFILE=str(tmp / 'd.pid'))
        env.update(ZYPEROS_CARDSLOT_STATE=str(state), ZYPEROS_CARD2=str(c2),
                   ZYPEROS_SYSTEM_FILE=str(tmp / 'system'))
        env.pop('ZYPEROS_CARDSLOT_CTL', None)
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)

        print('as the r36s, the card in at the start:')
        s = start('r36s', 'first')
        w = s.walk
        check(w.up() and dw.until(lambda: w.at(ASK), 20), f'the question over the home: "{ASK}"')
        check(w.at(ASK, 'Add Its Games'), 'its cursor on Add Its Games')
        check(not any(m.exists() for m in marks), 'asked, not answered: nothing written on the card')
        w.press('a')
        check(drawn(w, '3 games joined from the second card'),
              '"3 games joined from the second card": two GBA games and the Game Boy Color\'s, '
              'none of a Mac\'s files')
        check(all(m.is_file() for m in marks),
              'its games joined: .metadata_never_index and .fseventsd/no_log at its top')
        check(not any(PUT_IN in d for d in w.drawn()), 'in at the start: no "Next time, put it in..."')
        check(dw.until(lambda: w.at('systems'), 10) and home_has(w, 'GBC'),
              'the home has the Game Boy Color, the second card\'s alone')
        check(home_has(w, 'GBA') and w.step('a', 'games'), 'the GBA shelf')
        games = shelf_games(w)
        check(all(any(g.split(' (')[0] in (x or '') for x in games) for g in MINE),
              f'its two games of the second card on the one shelf ({games})')
        check('Moss Garden Deluxe' in games, 'named as its gamelist.xml names it')
        title = both.split(' (')[0]
        check(sum(1 for x in games if (x or '').startswith(title)) == 1,
              f'the game on both cards there once ({title})')
        check(w.to('right', 'Lumen Drift', 'games', most=40), 'on the second card\'s game')
        check(w.step('x', 'Lumen Drift') and drawn(w, 'Second Card'), 'X: the Card row says Second Card')
        check(w.step('b', 'games'), 'B: the shelf')

        print('the card out, and back:')
        dw.write_whole(state, 'seq 2\nstate absent\nslot TF2\ndisk mmcblk1\n')
        check(drawn(w, 'Second card out'), '"Second card out"')
        check(w.at('games', 'Lumen Drift'), 'its game still where it was')
        check(drawn(w, 'Play (card out)'), 'A\'s word: "Play (card out)"')
        w.press('a')
        check(drawn(w, 'Put the second card back in TF2'), 'A on it: "Put the second card back in TF2"')
        check(w.at('games', 'Lumen Drift') and 'launch:' not in s.log.read_text(errors='replace'),
              'and nothing starts')
        check(w.step('x', 'Lumen Drift') and drawn(w, 'Second Card (out)'), 'X: "Second Card (out)"')
        check(w.step('b', 'games'), 'B: the shelf')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 3'))
        check(came_back(w), '"Second card back", "Its games are in."')
        check(drawn(w, PUT_IN), 'put in while it ran: "Next time, put it in with the handheld off." under it')

        print('the repair Storage asks for:')
        said = lambda text: sum(1 for d in w.drawn() if text in d)
        outs, backs = said('Second card out'), said('Second card back')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 4').replace('state mounted', 'state repairing'))
        check(dw.until(lambda: 'card2: the card\'s repair begun' in s.log.read_text(errors='replace'), 10) and
              said('Second card out') == outs, 'repairing: its games grey, and no "Second card out"')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 5'))
        check(dw.until(lambda: s.log.read_text(errors='replace').count('card2: read again,') >= 1, 10) and
              said('Second card back') == backs, 'mounted after it: read again, and no "Second card back"')
        s.stop()

        print('a start with the card out:')
        dw.write_whole(state, 'seq 1\nstate absent\nslot TF2\ndisk mmcblk1\n')
        s = start('r36s', 'out')
        w = s.walk
        check(w.up('systems') and not home_has(w, 'GBC'), 'no Game Boy Color on the home')
        check(home_has(w, 'GBA') and w.step('a', 'games'), 'the GBA shelf')
        games = shelf_games(w)
        check(not any('Lumen Drift' in (x or '') or 'Moss Garden' in (x or '') for x in games),
              f'none of the second card\'s games, nothing grey ({games})')
        check(not w.at(ASK) and ASK not in w.drawn(), 'no question')
        s.stop()

        print('a start with the card in:')
        dw.write_whole(state, mounted(SERIAL))
        s = start('r36s', 'ready')
        w = s.walk
        check(w.up() and ready(w, 3), '"Second card ready", "3 games joined."')
        check(ASK not in w.drawn(), 'asked once: no question')
        s.stop()

        print('the next start with the same card: the listing kept (src/card2lib.h):')
        # The file beside the saved library stands in the walk's own folder;
        # the state's seq is cardslot's count, from 1 again at each power-on
        keep = tmp / 'kept-listing'
        env['ZYPEROS_CARD2_KEEP'] = str(keep)
        kept_at = mounted(SERIAL).replace('seq 1', 'seq 7')
        dw.write_whole(state, kept_at)
        s = start('r36s', 'keep-first')
        w = s.walk
        check(w.up() and ready(w, 3) and dw.until(keep.exists, 10),
              'a start with nothing kept: the card read, and its listing kept')
        check('games kept from the last start' not in s.log.read_text(errors='replace'), 'nothing kept used')
        s.stop()
        written = keep.stat().st_mtime_ns
        s = start('r36s', 'keep-again')
        w = s.walk
        log = lambda: s.log.read_text(errors='replace')
        check(w.up() and dw.until(lambda: 'card2: 3 games kept from the last start' in log(), 10),
              'the next start, the same card: the kept games on the shelves at once')
        check(0 <= log().find('boot: first frame') < log().find('games kept from the last start'),
              'after the first frame, which the system card\'s own games are on')
        check(ready(w, 3) and ASK not in w.drawn(),
              '"Second card ready", "3 games joined." as a read says it, and no question')
        check(dw.until(lambda: 'card2: the kept listing checked, 3 games on the shelves' in log(), 10) and
              'kept listing differs' not in log(), 'the card read again behind them: the same, nothing moved')
        check(keep.stat().st_mtime_ns == written, 'and nothing written on the system card')
        check(home_has(w, 'GBC') and home_has(w, 'GBA') and w.step('a', 'games'), 'the GBA shelf')
        games = shelf_games(w)
        check(all(any(g.split(' (')[0] in (x or '') for x in games) for g in MINE) and
              sum(1 for x in games if (x or '').startswith(both.split(' (')[0])) == 1,
              f'its two games, the game on both cards there once ({games})')
        s.stop()
        away = tmp / 'away.gba'
        (c2 / 'roms/gba' / MINE[0]).rename(away)
        s = start('r36s', 'keep-moved')
        w = s.walk
        check(w.up() and dw.until(lambda: 'card2: 3 games kept from the last start' in log(), 10) and
              dw.until(lambda: 'kept listing differs' in log(), 10) and
              dw.until(lambda: 'card2: the kept listing checked, 2 games on the shelves' in log(), 10),
              'a game gone from the card meanwhile: the kept listing shown, then the card as it is')
        check(home_has(w, 'GBA') and w.step('a', 'games') and
              not any('Lumen Drift' in (x or '') for x in shelf_games(w)), 'the gone game not on the shelf')
        check(dw.until(lambda: keep.stat().st_mtime_ns != written, 10), 'the card as it is kept for the next start')
        s.stop()
        away.rename(c2 / 'roms/gba' / MINE[0])
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 8'))
        two_games = keep.stat().st_ino
        s = start('r36s', 'keep-power')
        w = s.walk
        check(w.up() and dw.until(lambda: 'card2: 2 games kept from the last start' in log(), 10) and
              dw.until(lambda: 'card2: the kept listing checked, 3 games on the shelves' in log(), 10),
              'after a power-off, another count of cardslot\'s: the same card, its listing used, '
              'and a game put on it meanwhile joined')
        # The shelves are ready before the writer replaces the file.
        # stop() kills the launcher, so first observe the atomic rename.
        check(dw.until(lambda: keep.stat().st_ino != two_games, 10), 'the three games kept for the next start')
        s.stop()
        print('the card out, back and mended, its games as they were: nothing written again:')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 9'))
        s = start('r36s', 'keep-equal')
        w = s.walk
        check(w.up() and dw.until(lambda: 'card2: the kept listing checked, 3 games' in log(), 10) and
              'card2: 3 games kept from the last start' in log(), 'the card ready with the three games kept')
        written = keep.stat().st_mtime_ns
        dw.write_whole(state, 'seq 10\nstate absent\nslot TF2\ndisk mmcblk1\n')
        check(drawn(w, 'Second card out') and keep.exists(), 'the card out: its listing stays for a start with it in')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 11'))
        check(came_back(w), 'the same games back')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 12').replace('state mounted', 'state repairing'))
        check(dw.until(lambda: 'repair begun' in log(), 10), 'the card being repaired')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 13'))
        check(dw.until(lambda: 'card2: read again,' in log(), 10) and keep.stat().st_mtime_ns == written,
              'the same games reread, and the file as it was')
        s.stop()

        print('Delete Game while the kept listing is being verified:')
        gate = tmp / 'read-gate'
        os.mkfifo(gate)
        env['ZYPEROS_CARD2_READ_GATE'] = str(gate)
        s = start('r36s', 'keep-delete')
        w = s.walk
        check(w.up() and dw.until(lambda: '3 games kept from the last start' in log() and
                                   'read waiting for the walk' in log(), 10),
              'the kept games shown, the old read held after it has seen the files')
        game = c2 / 'roms/gba' / MINE[0]
        check(home_has(w, 'GBA') and w.step('a', 'games') and w.to('right', 'Lumen Drift', 'games', most=40) and
              w.step('x', 'Lumen Drift') and w.to('down', 'Delete Game', most=24) and
              w.step('a', 'Delete Game', 'Cancel') and w.step('right', 'Delete Game', 'Delete') and
              w.press('a') and dw.until(lambda: not game.exists(), 10),
              'Delete Game changes the shelf while the old result is waiting')

        def release_read():
            with os.fdopen(os.open(gate, os.O_WRONLY | os.O_NONBLOCK), 'w') as release:
                release.write('x')
            return True

        check(dw.until(release_read, 10) and dw.until(lambda: 'shelf changed during the read' in log(), 10) and
              dw.until(lambda: 'card2: the kept listing checked, 2 games on the shelves' in log(), 10),
              'the old read discarded, the new read joined after the edit')
        check('card2: the kept listing checked, 3 games on the shelves' not in log(), 'the old read never joined')
        s.stop()
        env.pop('ZYPEROS_CARD2_READ_GATE', None)
        game.write_bytes(b'\0' * 4096)
        env.pop('ZYPEROS_CARD2_KEEP', None)

        print('the top bar\'s mark of the card, with Play Time open:')
        # The mark says what is done with the card now, on every page that has
        # the top bar: one opened while the card is checked, or its games read,
        # shows it, and without it once that is over. Play Time asks nothing
        # about the card itself; MENU does, for its Storage row
        env['ZYPEROS_CARD2_READ_GATE'] = str(gate)
        dw.write_whole(state, 'seq 1\nstate absent\nslot TF2\ndisk mmcblk1\n')
        s = start('r36s', 'mark')
        w = s.walk
        shot = tmp / 'mark.png'
        pixels = module('loadstate_check', ROOT / 'tools/loadstate-check.py').png_pixels
        page = lambda: (w.step('menu', 'Games') and w.to('down', 'Play Time', 'Games', most=24) and
                        w.step('a', 'Play Time'))
        home = lambda: w.step('b', 'Games') and w.step('b', 'systems')
        there = lambda: marks_at(w, shot, pixels) < rest - 8
        gone = lambda: abs(marks_at(w, shot, pixels) - rest) < 3
        check(w.up('systems') and page(), 'the home with no card in, MENU > Games > Play Time')
        rest = marks_at(w, shot, pixels)
        check(home(), 'B, B: the home')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 2').replace('state mounted', 'state checking'))
        check(dw.until(there, 10) and page() and dw.until(there, 10), 'the card being checked: its mark, on Play Time too')
        dw.write_whole(state, mounted(SERIAL).replace('seq 1', 'seq 3'))
        check(dw.until(gone, 10), 'checked and mounted: the mark goes, Play Time still open')
        check(home() and dw.until(lambda: 'read waiting for the walk' in log(), 10) and page() and
              dw.until(there, 10), 'the home, its games being read, Play Time: the mark')
        check(dw.until(release_read, 10) and dw.until(gone, 10) and 'games read in' not in log(),
              'read: the mark goes, Play Time still open')
        check(home() and dw.until(lambda: 'card2: 3 games read in' in log(), 10), 'B, B: its games come in')
        s.stop()
        env.pop('ZYPEROS_CARD2_READ_GATE', None)

        print('a start with the card in, the place left on its own shelf:')
        # The power-off left the home on the Game Boy Color, a shelf the
        # second card's games alone make, so it is not on the home until
        # they join, which on a handheld comes seconds after the home, once
        # cardslot has checked and mounted the card (here: "checking" at the
        # start, then mounted). The home goes there when they join, the
        # player not having moved; and stays where the player went if they did
        checking = mounted(SERIAL).replace('state mounted', 'state checking')
        again = mounted(SERIAL).replace('seq 1', 'seq 2')
        (card / 'ZyperOS/.last').write_text('GBC\nTidepool (USA).gbc\n\n')
        dw.write_whole(state, checking)
        s = start('r36s', 'place')
        w = s.walk
        check(w.up('systems') and not w.at('systems', 'GBC'), 'the home up before the card is read: not on its shelf yet')
        dw.write_whole(state, again)
        check(ready(w, 3) and dw.until(lambda: w.at('systems', 'GBC'), 10),
              'once its games joined, the home on the Game Boy Color, where the power-off left it')
        s.stop()
        (card / 'ZyperOS/.last').write_text('GBC\nTidepool (USA).gbc\n\n')
        dw.write_whole(state, checking)
        s = start('r36s', 'place-moved')
        w = s.walk
        check(w.up('systems'), 'the home up')
        was = w.state().get('focus')
        w.press('right')
        check(dw.until(lambda: w.state().get('focus') != was, 10), 'Right before the card is read: the next shelf')
        moved = w.state().get('focus')
        dw.write_whole(state, again)
        check(ready(w, 3) and w.at('systems', moved),
              f'its games joined: the home stays where the player went ({moved})')
        s.stop()

        print('a power-off in a game on the second card, then a start:')
        # Powered off in the Game Boy Color game, which the second card alone
        # has (.playing as a power-off leaves it, and its auto state): its
        # card is read seconds after the home on a handheld (cardslot's
        # "checking", then mounted), and the start goes back into it then
        diatom = card / 'ZyperOS/diatom'
        fakediatom.install(diatom.parent)
        args = card / 'ZyperOS/diatom-args.txt'
        playing = card / 'ZyperOS/.playing'
        auto = card / 'shared/.zyperos/gbc/Tidepool (USA).gbc.auto.state'
        auto.parent.mkdir(parents=True, exist_ok=True)
        auto.write_bytes(b'state')
        checking = mounted(SERIAL).replace('state mounted', 'state checking')
        again = mounted(SERIAL).replace('seq 1', 'seq 2')

        def roms():
            t = args.read_text().splitlines() if args.exists() else []
            return [t[i + 1] for i in range(len(t) - 1) if t[i] == '--rom']

        args.unlink(missing_ok=True)
        playing.write_text('GBC\nTidepool (USA).gbc\noff\n')
        dw.write_whole(state, checking)
        s = start('r36s', 'resume')
        w = s.walk
        check(w.up('systems') and not roms() and playing.exists(),
              'the home before the card is read: nothing started, the record kept')
        dw.write_whole(state, again)
        tidepool = str(c2 / 'roms/gbc/Tidepool (USA).gbc')
        check(dw.until(lambda: roms() == [tidepool], 20),
              f'its shelf read: back into Tidepool from the second card ({roms()})')
        check(ready(w, 3), 'after the game: the rest of its games joined')
        said = s.log.read_text(errors='replace')
        first, back, rest = (said.find(t) for t in ('card2: 1 games read', 'launch: ', 'card2: 3 games read'))
        check(0 <= first < back < rest,
              'the game started on its own shelf\'s read, the other shelves read after it')
        s.stop()

        # The second card not in at this start: the record is kept, for the
        # start that has it
        args.unlink(missing_ok=True)
        playing.write_text('GBC\nTidepool (USA).gbc\noff\n')
        dw.write_whole(state, 'seq 1\nstate absent\nslot TF2\ndisk mmcblk1\n')
        s = start('r36s', 'resume-nocard')
        w = s.walk
        check(w.up('systems') and dw.until(lambda: 'kept for the second card' in s.log.read_text(errors='replace'), 10)
              and not roms(), 'no second card: the home, nothing started')
        s.stop()
        check(playing.exists() and playing.read_text().startswith('GBC\nTidepool'),
              'and the record kept for the next start')

        # Its card read, the game not on it: the record cleared then
        args.unlink(missing_ok=True)
        playing.write_text('GBC\nGone Away (USA).gbc\noff\n')
        dw.write_whole(state, checking)
        s = start('r36s', 'resume-gone')
        w = s.walk
        check(w.up('systems') and playing.exists(), 'a game on no card: the record kept while the card is read')
        dw.write_whole(state, again)
        check(ready(w, 3) and dw.until(lambda: not playing.exists(), 10)
              and not roms(), 'its games joined without it: nothing started, the record cleared')
        s.stop()
        auto.unlink()
        diatom.unlink()
        dw.write_whole(state, mounted(SERIAL))

        print('no game on the system card, all of them on the second (its own system card, src/emptyhome.h):')
        bare, ctl = tmp / 'bare', tmp / 'cardslot-ctl'
        rs.card_dirs(bare)
        desk.card_sounds(bare)
        fakediatom.install(bare / 'ZyperOS')
        bare_keep = tmp / 'bare-kept'
        alone = dict(env, **{k: v for k, v in desk.card_env(bare, None).items() if k.startswith('ZYPEROS_')})
        alone.update(ZYPEROS_CARD2_KEEP=str(bare_keep), ZYPEROS_CARDSLOT_CTL=str(ctl),
                     ZYPEROS_CARD2_READ_GATE=str(gate), ZYPEROS_DIATOM_SOCKET=str(tmp / 'd2.sock'),
                     ZYPEROS_DIATOM_PIDFILE=str(tmp / 'd2.pid'))
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=alone, check=True, stdout=subprocess.DEVNULL)
        none_yet, reading, looking = 'No games yet', 'Reading the second card', 'Checking the second card'
        held = lambda: 'read waiting for the walk' in log()
        # cardslot there and listening: what it is doing with a card is under way
        slot = storage.Fifo(ctl)
        fifos.append(slot)

        dw.write_whole(state, checking)
        s = start('r36s', 'alone-first', alone)
        w = s.walk
        check(w.up() and drawn(w, looking), f'the card being checked: "{looking}"')
        for key in ('a', 'y'):
            w.press(key)
        dw.write_whole(state, again)
        check(drawn(w, reading) and dw.until(held, 10), f'mounted, its games being read: "{reading}"')
        check(drawn(w, '4 games found'), 'and how many it has found: "4 games found"')
        check(none_yet not in w.drawn(), f'"{none_yet}" never said, and A and Y did nothing')
        check(dw.until(release_read, 10) and dw.until(lambda: w.at(ASK), 20) and none_yet not in w.drawn(),
              'read: the question, the page behind it as it was')
        w.press('a')
        check(drawn(w, '4 games joined from the second card') and dw.until(bare_keep.exists, 10),
              'its four games joined, and kept for the next start')
        s.stop()

        written = bare_keep.stat().st_mtime_ns
        dw.write_whole(state, mounted(SERIAL))
        (bare / 'ZyperOS/.last').write_text('GBC\nTidepool (USA).gbc\n\n')
        s = start('r36s', 'alone-next', alone)
        w = s.walk
        check(w.up('systems') and dw.until(held, 10), 'the next start, the read of the card held')
        kept, frame = (log().find(t) for t in ('card2: 4 games kept from the last start', 'boot: first frame'))
        check(0 <= kept < frame, 'its games there before the first frame')
        check(w.at('systems', 'GBC'), 'on the shelf the last start left, though the home had none before they joined')
        check(home_has(w, 'GBC') and home_has(w, 'GBA'), 'both systems on the home')
        check(none_yet not in w.drawn() and reading not in w.drawn(), f'neither "{none_yet}" nor "{reading}" said')
        check(dw.until(release_read, 10) and
              dw.until(lambda: 'card2: the kept listing checked, 4 games on the shelves' in log(), 10) and
              bare_keep.stat().st_mtime_ns == written, 'the card read behind them: the same, nothing written')
        s.stop()

        # every handheld's card has the script that runs your PICO-8, so Splore's
        # entry is on its shelf, which is no game: the home is as empty
        script = bare / 'ZyperOS/pico8/PICO-8.sh'
        script.parent.mkdir()
        (bare / 'ZyperOS/.last').write_text('GBC\nTidepool (USA).gbc\n\n')
        shutil.copyfile(ROOT / 'sd/zyperos/PICO-8.sh', script)
        s = start('r36s', 'alone-splore', alone)
        w = s.walk
        check(w.up('systems') and dw.until(held, 10), 'the same with Splore\'s entry on the PICO-8 shelf')
        kept, frame = (log().find(t) for t in ('card2: 4 games kept from the last start', 'boot: first frame'))
        check(0 <= kept < frame and w.at('systems', 'GBC') and none_yet not in w.drawn(),
              'its games there before the first frame, on the shelf the last start left')
        check(dw.until(release_read, 10) and
              dw.until(lambda: 'card2: the kept listing checked, 4 games on the shelves' in log(), 10), 'and read behind them')
        s.stop()
        shutil.rmtree(script.parent)

        print('  a game deleted on a computer since, started before the card is read again:')
        tide = c2 / 'roms/gbc/Tidepool (USA).gbc'
        tide.rename(away)
        files = lambda: sorted(str(f.relative_to(bare)) for f in bare.rglob('*')
                               if f.is_file() and ('Saves' in f.parts or f.suffix in ('.srm', '.state')))
        before = files()
        s = start('r36s', 'alone-gone', alone)
        w = s.walk
        check(w.up('systems') and dw.until(held, 10) and home_has(w, 'GBC') and w.step('a', 'games', 'Tidepool'),
              'on its shelf from the kept listing')
        w.press('a')
        check(drawn(w, 'It could not start.'), 'A on it: "It could not start"')
        check(not fakediatom.games(bare / 'ZyperOS') and not (bare / 'ZyperOS/.playing').exists() and
              files() == before, 'nothing started, no save and no game left to go back into')
        check(dw.until(release_read, 10) and dw.until(lambda: 'card2: ' in log() and '3 games on the shelves' in log(), 10),
              'the card read: its three games')
        s.stop()
        rows = played(bare)
        check(not rows, f'and no play time written for it ({rows})')
        away.rename(tide)

        print('  a power-off in a game of the second card:')
        auto = bare / 'shared/.zyperos/gbc/Tidepool (USA).gbc.auto.state'
        auto.parent.mkdir(parents=True, exist_ok=True)
        auto.write_bytes(b'state')
        alone.pop('ZYPEROS_CARD2_READ_GATE')
        s = start('r36s', 'alone-whole', alone)
        check(s.walk.up('systems') and dw.until(lambda: 'kept listing checked, 4 games' in log(), 10),
              'the game back on the card: kept again')
        dw.until(lambda: b'Tidepool' in bare_keep.read_bytes(), 10)
        s.stop()
        (bare / 'ZyperOS/.playing').write_text('GBC\nTidepool (USA).gbc\noff\n')
        s = start('r36s', 'alone-resume', alone)
        w = s.walk
        check(dw.until(lambda: [g.get('--rom') for g in fakediatom.games(bare / 'ZyperOS')] == [str(tide)], 20),
              'the next start: back into it')
        kept, launch = (log().find(t) for t in ('games kept from the last start', 'launch: '))
        check(0 <= kept < launch and 'games read in' not in log()[:launch], 'from the kept listing, before any read of the card')
        check(dw.until(lambda: 'card2: the kept listing checked, 4 games' in log(), 20), 'the card read after the game')
        s.stop()
        # and with nothing kept, the card mounted after the home: the same
        bare_keep.unlink()
        (bare / 'ZyperOS/diatom-args.txt').unlink()
        (bare / 'ZyperOS/.playing').write_text('GBC\nTidepool (USA).gbc\noff\n')
        dw.write_whole(state, checking)
        s = start('r36s', 'alone-resume-read', alone)
        w = s.walk
        check(w.up() and drawn(w, looking) and not fakediatom.games(bare / 'ZyperOS'), 'nothing kept, the card being checked')
        dw.write_whole(state, again)
        check(dw.until(lambda: [g.get('--rom') for g in fakediatom.games(bare / 'ZyperOS')] == [str(tide)], 20),
              'mounted and read: back into it from the empty home')
        check(dw.until(lambda: 'card2: ready, 4 games' in log(), 20) and dw.until(bare_keep.exists, 10), 'and the rest after it')
        s.stop()
        auto.unlink()
        dw.write_whole(state, mounted(SERIAL))

        print('  what is kept is not this card\'s, or cannot be kept:')
        dw.write_whole(state, 'seq 1\nstate absent\nslot TF2\ndisk mmcblk1\n')
        s = start('r36s', 'alone-out', alone)
        w = s.walk
        def blank_home(w):
            return dw.until(lambda: w.at('systems'), 10) and home_has(w, 'MP4') and home_has(w, 'ADD')
        check(w.up() and blank_home(w), 'the card taken out while it was off: MP4 and Add your games')
        check('games kept' not in log() and reading not in w.drawn(), 'and none of its shelves')
        s.stop()
        dw.write_whole(state, mounted('6666-EEEE'))
        s = start('r36s', 'alone-other', alone)
        w = s.walk
        check(w.up() and dw.until(lambda: w.at(ASK), 20) and 'games kept' not in log() and none_yet not in w.drawn(),
              'another card: nothing kept of the last one used, the question')
        w.press('b')
        check(blank_home(w), 'B, Not Now: MP4 and Add your games')
        s.stop()
        dw.write_whole(state, mounted(SERIAL))
        with open(bare / 'ZyperOS/systems.cfg', 'a') as f:
            f.write('\n# changed\n')
        alone['ZYPEROS_CARD2_READ_GATE'] = str(gate)
        s = start('r36s', 'alone-systems', alone)
        w = s.walk
        check(w.up() and drawn(w, reading) and drawn(w, '4 games found') and 'games kept' not in log() and
              none_yet not in w.drawn(), 'a changed systems.cfg: the card read first, with the page that says so')
        check(dw.until(release_read, 10) and ready(w, 4), 'then its games')
        s.stop()
        (tmp / 'no-folder').write_text('')
        alone['ZYPEROS_CARD2_KEEP'] = str(tmp / 'no-folder/kept')
        alone.pop('ZYPEROS_CARD2_READ_GATE')
        s = start('r36s', 'alone-full', alone)
        w = s.walk
        check(w.up() and ready(w, 4) and
              dw.until(lambda: 'could not be kept for the next start' in log(), 10),
              'a system card that takes no file: its games as today, one line in the log')
        check(w.at('systems') and home_has(w, 'GBC'), 'and nothing said on the screen')
        s.stop()

        print('  MENU > Downloads while the card is read:')
        alone['ZYPEROS_CARD2_KEEP'] = ''
        dw.write_whole(state, checking)
        s = start('r36s', 'alone-downloads', alone)
        w = s.walk
        check(w.up() and drawn(w, looking) and w.step('menu', 'Games') and w.to('down', 'Downloads', 'Games') and
              w.step('a', 'Downloads'), 'its page, the card being checked')
        dw.write_whole(state, again)
        check(dw.until(lambda: 'card2: ready, 4 games on the shelves' in log(), 20) and w.at('Downloads'),
              'its games joined with the page up')
        check(w.to('down', 'Covers', 'Downloads'), 'and the page has its rows')
        check(none_yet not in w.drawn() and 'Add games to the card first.' not in w.drawn(),
              f'"{none_yet}" and "Add games to the card first." never said')
        s.stop()

        print('  cardslot not running:')
        slot.close()
        fifos.remove(slot)
        dw.write_whole(state, checking)
        s = start('r36s', 'alone-dead', alone)
        w = s.walk
        check(w.up() and blank_home(w) and looking not in w.drawn(), 'nothing is coming: MP4 and Add your games')
        s.stop()
        dw.write_whole(state, mounted(SERIAL))

        print('another card, Not Now:')
        for m in marks:
            m.unlink()
        (c2 / '.fseventsd').rmdir()
        dw.write_whole(state, mounted(OTHER))
        s = start('r36s', 'other')
        w = s.walk
        check(w.up() and dw.until(lambda: w.at(ASK), 20), 'the question for the new card')
        w.press('b')
        check(drawn(w, 'Not now') and drawn(w, 'Storage can add its games later.'),
              'B, Not Now: "Not now", "Storage can add its games later."')
        check(dw.until(lambda: w.at('systems'), 10) and not home_has(w, 'GBC'), 'none of its games')
        s.stop()
        s = start('r36s', 'other-again')
        w = s.walk
        check(w.up('systems') and dw.until(lambda: 'its games not used' in s.log.read_text(errors='replace')) and
              not w.at(ASK) and ASK not in w.drawn(), 'the next start: not asked again, its games not used')
        s.stop()
        check(not any(m.exists() for m in marks) and not (c2 / '.fseventsd').exists(),
              'its games not used: no mark written on it, as on any card kept for another system')

        print('a card joined, then its game a FIFO; another, then its cart a link:')
        cases = (('3333-CCCC', 'OpenBOR', 'OPENBOR', 'Brawl (World).pak', 'fifo'),
                 ('4444-DDDD', 'PICO-8', 'PICO8', 'Cart (World).p8', 'link'))
        for serial, folder, tag, name, kind in cases:
            game = c2 / 'roms' / folder / name
            game.parent.mkdir()
            game.write_bytes(b'\0' * 4096)
            dw.write_whole(state, mounted(serial))
            s = start('r36s', serial)
            w = s.walk
            check(w.up() and dw.until(lambda: w.at(ASK), 20), f'the question for the card with {name}')
            w.press('a')
            check(drawn(w, 'games joined from the second card'), 'its games joined')
            # as an ext4 card can have it once it is in: a FIFO under the
            # game's name, or a link to the system card's game
            game.unlink()
            if kind == 'fifo':
                os.mkfifo(game)
            else:
                game.symlink_to(gba[0] if gba else card / 'Roms')
            check(dw.until(lambda: w.at('systems'), 10) and home_has(w, tag) and w.step('a', 'games') and
                  w.to('right', name.split(' (')[0], 'games', most=40), f'on {name}')
            w.press('a')
            refused = f'refused: {name} is no plain file on the second card'
            check(dw.until(lambda: refused in s.log.read_text(errors='replace'), 10) and
                  drawn(w, 'It could not start.'), f'A on it ({kind}): "It could not start", nothing started')
            s.stop()
            game.unlink()
            game.parent.rmdir()

        print('a card with a port beside its folder, and PortMaster\'s script another system left:')
        ports = c2 / 'roms' / 'ports'
        ports.mkdir()
        shutil.copy(ROOT / 'tools/fixtures/ports/Star Farm.sh', ports)
        shutil.copytree(ROOT / 'tools/fixtures/ports/starfarm', ports / 'starfarm')
        (ports / 'PortMaster.sh').write_text('#!/bin/bash\n')
        dw.write_whole(state, mounted('8888-FFFF'))
        s = start('r36s', 'port')
        w = s.walk
        check(w.up() and dw.until(lambda: w.at(ASK), 20), 'the question for the card with a port')
        w.press('a')
        check(drawn(w, '4 games joined from the second card'),
              '"4 games joined": its three and its port, not PortMaster\'s script')
        check(dw.until(lambda: w.at('systems'), 10) and home_has(w, 'PRT') and w.step('a', 'games') and
              w.to('right', 'Star Farm', 'games', most=40), 'on the Ports shelf, its port Star Farm')
        check(w.step('x', 'Star Farm') and drawn(w, 'Second Card'), 'X: the Card row says Second Card')
        check(w.to('down', 'Delete Game', most=24) and w.step('a', 'Delete Game', 'Cancel'),
              'Delete Game asks: its folders found on the second card, by its port.json there')
        check(w.step('b', 'Star Farm') and w.step('b', 'games', 'Star Farm'), 'Cancel, and back on the shelf')
        w.press('a')
        want = f'port: {ports / "Star Farm.sh"}'
        check(dw.until(lambda: want in s.log.read_text(errors='replace'), 10),
              'A: the port starts from its script on the second card')
        s.stop()
        shutil.rmtree(ports)
        # The port never ran: no way back into its shelf for the next start
        for f in (tmp / 'flags').iterdir():
            f.unlink()
        (card / 'ZyperOS/.last').unlink(missing_ok=True)

        print('as the pixel2, one slot, the same card in:')
        dw.write_whole(state, mounted('5555-AAAA'))
        s = start('pixel2', 'pixel2')
        w = s.walk
        check(w.up('systems') and not home_has(w, 'GBC') and ASK not in w.drawn(), 'nothing of it')
        check('card2:' not in s.log.read_text(errors='replace'), 'not a word of it in the log')
        s.stop()

        print('as the r36s on a system with no cardslot, a new card in:')
        dw.write_whole(state, mounted('7777-BBBB'))
        env['ZYPEROS_SYSTEM_FILE'] = str(tmp / 'system-old')
        s = start('r36s', 'no-cardslot')
        w = s.walk
        check(w.up('systems') and not home_has(w, 'GBC') and ASK not in w.drawn(), 'nothing of it')
        check('card2:' not in s.log.read_text(errors='replace'), 'not a word of it in the log')
        s.stop()
    finally:
        for s in starts:
            s.stop()
        for f in fifos:
            f.close()
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-card2-walk: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a second card asked about once, its games joined as one library, its name in the '
          'details, grey and refused while it is out, back again, none after a start without it, '
          'a game that became a FIFO or a link never started, '
          'and nothing of it on a handheld with one slot or a system with no cardslot')
    return 0


if __name__ == '__main__':
    sys.exit(main())
