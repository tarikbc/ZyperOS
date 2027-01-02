#!/usr/bin/env python3
"""check-share-screens: Share Games' screens in the real launcher, both ends,
with no handheld (src/share_screen.h).

The launcher (build-native/zyperos, make native) runs in desk mode's dummy
window as the Pixel 2, and the other handheld is check-share's stand-in on
this computer's loopback: build-native/share-serve the one that receives,
build-native/share-send the one that sends, each over a scratch card
(tools/share-check.py). ZYPEROS_DESK_SHARE names the loopback as the
network the launcher is on; this computer's own Wi-Fi is never touched.

  - the launcher sends: on the Game Boy Advance's shelf, X on Moss Knight,
    Send to a Handheld, Send To with the other one listed by its name, A;
    the other one sees the game as new and takes it; the page ends on "Sent
    to Brick 0C11" and the game, its cover and its video are on the other
    card byte for byte;
  - the launcher receives: on its home, the other one's offer opens over it
    ("Games from Pixel 2 7F2A"), the cursor on Not Now; Right, A (Take
    Them); the page ends on "1 game is in", the files are on its card byte
    for byte, and the game is on its shelf;
  - what the offer and the page say of games of every kind: the way and what
    would come under the heading, a row for each that comes, a BIOS file by
    its system ("PlayStation BIOS") and never by its file's name, the ones
    already here counted in one line, the card's free room; how much is in of
    how much over the rows while they move, and how many came at the end;
  - the launcher sends a port: Send To says that its saves and a login go with
    it, as it looks for a handheld and under the list, and they do, byte for
    byte; of a game it says nothing of the kind;
  - a port with a game: the offer says "Paper Boats is a program." and, alone,
    "This is a program.", it lands with every file of it; PortMaster, by any
    name a card takes for it, and a file that is no port's are never taken;
    and a handheld that runs no ports says the port is not taken there;
  - the Share Games page: one line under its tiles, for the one in focus, and
    Send's pill over the shelf; picking, X is the game's details and a game
    deleted there is no pick any more, nothing of Album is picked, and
    B on the home asks while something is picked;
  - a game started while games come, Cancel and Play: B goes back to the
    shelf while the one that sends is still to hear of it, and it hears;
  - plain files and folders (the Files app's Send to a Handheld): the
    launcher sends a folder and a file of its card (--share-send), which
    land in the other card's Received byte for byte; and it receives the
    same from the other one ("Files from Pixel 2 7F2A", "2 items are in")
    into its own Received;
  - the same for an app (--share-send-app, as the Files app asks): Send To
    says who asks and what would go ("Sending from Files: Trip, notes.txt"), before
    anything moves; while they move, B's Keep Going stays on the page and
    MENU asks the same; the end is `sent` once all is there byte for byte,
    `none` after Not Now there and B here, and `refused`, with no page, for
    a path that is not absolute; one that may not go is refused before Send
    To opens and before a folder beside it is read;
  - X on Send To opens Details, a row for each game or item that goes with
    its size; B and X go back to the same handheld, which was asked nothing;
  - with nobody found for ten seconds Send To says which version the other
    one needs, and one that answers and refuses the list has another
    version, not no answer;
  - the size of what goes is counted while Send To is up, never before it.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py). The launcher's own server takes one of File Transfer's
ports (80, 8080, 8081), as check-xferopen's does.

    python3 tools/share-screens-check.py          (make check-share-screens)
    python3 tools/share-screens-check.py --binary PATH    another launcher's walk
    python3 tools/share-screens-check.py --shots DIR      a picture at each step
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

GBA = 'Game Boy Advance'
FILES = ('Moss Knight.gba', '.media/Moss Knight.png', '.media/Moss Knight.mp4')
PORT_GOES = 'A port goes with its saves and any login.'      # share.port_whole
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


def launcher_card(card, rs, desk):
    """A card the launcher starts on: its systems, its folders, File
    Transfer's page (the share's server is File Transfer's) and the sounds"""
    rs.card_dirs(card)
    shutil.copytree(ROOT / 'res/web', card / 'web')
    for folder in ('Saves', 'Bios', 'shared/.zyperos'):
        (card / folder).mkdir(parents=True, exist_ok=True)
    desk.card_sounds(card)


def start(binary, env, tmp, name, extra=()):
    sock = Path(tempfile.gettempdir()) / f'zyshare-{os.getpid()}-{name}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / f'{name}.log'
    # Desk mode in SDL's dummy window, as every desk mode check runs it: no
    # window or sound on the computer, desk mode on anyway (src/device/desk.c)
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=e, check=True, stdout=subprocess.DEVNULL)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2', *extra], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    return dw.Walk(sock, proc, log), sock


def stop(w, sock):
    if w.proc.poll() is None:
        w.proc.kill()
    w.proc.wait()
    sock.unlink(missing_ok=True)


def shot(w, shots, name):
    if shots:
        dw.ask(w.sock, f'shot {shots / (name + ".png")}')


def same(a, b, sc):
    """The game's three files on card `b` as on card `a`, byte for byte"""
    return all((b / 'Roms' / GBA / f).is_file() and
               sc.sha(a / 'Roms' / GBA / f) == sc.sha(b / 'Roms' / GBA / f) for f in FILES)


def details(w, serve, items):
    """X on Send To, over the handheld it is on: the list of what goes, each
    with its size, and B and X back to the same handheld, nobody asked"""
    names = [n for n, _ in items]
    check(w.step('x', 'Details', names[0]), f"X on Send To: Details ({w.state().get('screen')})")
    rows = w.rows()
    check(rows == names, f'a row for each thing that goes and no other: {rows}')
    for name, size in items:
        said(w, lambda d: d == size, f'{name} with its size, {size}')
    check(w.step('b', 'Send To', 'Brick 0C11'), 'B: Send To again, on the same handheld')
    check(w.step('x', 'Details', names[0]) and w.step('x', 'Send To', 'Brick 0C11'), 'and X closes it too')
    lines = serve.all + list(serve.q.queue)
    check('stage\tasking' not in lines and 'stage\topening' not in lines, 'the other handheld was asked nothing')


def sends(binary, tmp, rs, desk, sc, shots):
    print('the launcher sends a game to another handheld:')
    a, b = tmp / 'send-here', tmp / 'send-there'
    launcher_card(a, rs, desk)
    sc.put(a / 'Roms' / GBA / FILES[0], 300_000)
    sc.put(a / 'Roms' / GBA / FILES[1], 4_000)
    sc.put(a / 'Roms' / GBA / FILES[2], 90_000)
    sc.card_b(b)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    serve = sc.Proc([str(sc.SERVE), str(b), str(a / 'web'), 'Brick 0C11'], dict(os.environ, **net))
    check(bool(serve.until(lambda l, blk: l == 'ready')), 'the other one is on its home')
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'sends')
    try:
        ok = w.up('systems') and w.to('right', 'GBA', 'systems', most=24) and w.step('a', 'games', 'Moss Knight')
        check(ok, "the Game Boy Advance's shelf, on Moss Knight")
        check(w.step('x', 'Moss Knight') and w.to('down', 'Send to a Handheld', 'Moss Knight', most=16),
              "X: its details have Send to a Handheld")
        rows = w.rows(most=20)
        at = rows.index('Send to a Handheld') if 'Send to a Handheld' in rows else -1
        check(at >= 0 and rows[(at + 1) % len(rows)] == 'Delete Game', f'before Delete Game ({", ".join(rows)})')
        check(w.to('down', 'Send to a Handheld', 'Moss Knight', most=16) and
              w.step('a', 'Send To', 'Brick 0C11'), 'A: Send To lists the other one by its name')
        shot(w, shots, 'send-to')
        dw.ask(w.sock, 'wait-frames 2')
        check(PORT_GOES not in w.drawn(), 'and says nothing of saves: none of a game goes')
        details(w, serve, [('Moss Knight', '394 KB')])
        w.press('a')
        block = serve.until(lambda l, blk: l is None and any(x.startswith('stage\tasking') for x in blk), 30)
        rows = sc.rows_of(block or [])
        check(rows.get('Moss Knight', ('',))[0] == 'new', f"A: the other one is asked, the game new to it: {rows}")
        shot(w, shots, 'asking')
        serve.say('take')
        check(dw.until(lambda: w.at('Sent to Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"its Take Them: the page ends on Sent to Brick 0C11 ({w.state().get('screen')})")
        shot(w, shots, 'sent')
        check(same(a, b, sc), 'the game, its cover and its video are on the other card byte for byte')
        landed = serve.until(lambda l, blk: bool(l) and l.startswith('landed\t'), 10)
        check(bool(landed) and landed[-1].split('\t')[1:] == [GBA, f'roms/{GBA}', FILES[0]],
              f'and on its shelf there: {landed and landed[-1]}')
        check(w.step('b', 'Moss Knight', 'Send to a Handheld'), 'B: back on the details, on the row')
    finally:
        stop(w, sock)
        serve.stop()


def sends_port(binary, tmp, rs, desk, sc, shots):
    """Most ports keep their saves, and some a login, in their own folder,
    which goes whole: Send To says so before anything is asked"""
    print('the launcher sends a port to another handheld:')
    a, b = tmp / 'send-port-here', tmp / 'send-port-there'
    launcher_card(a, rs, desk)
    sc.put(a / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    ports, there = a / 'Roms/Ports', b / 'Roms/Ports'
    own = ('Paper Boats.sh', 'paperboats/boats', 'paperboats/saves/one.sav', 'paperboats/.config/login.ini')
    for f in own[1:]:
        sc.put(ports / f, 5_000)
    (ports / own[0]).write_text('#!/bin/bash\nGAMEDIR="/$directory/ports/paperboats"\n')
    sc.card_b(b)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'sends-port')
    serve = None

    def send_to(tag, title):
        """A game's or a port's details, and Send to a Handheld in them"""
        return w.to('right', tag, 'systems', most=40) and w.step('a', 'games') and \
            w.to('right', title, 'games', most=6) and w.step('x', title) and \
            w.to('down', 'Send to a Handheld', title, most=16) and w.step('a', 'Send To')

    try:
        check(w.up('systems') and send_to('GBA', 'Coral Bay'), 'Send To for a game, with nobody near')
        said(w, lambda d: d == 'Looking for a handheld', 'it looks')
        dw.ask(sock, 'wait-frames 2')
        check(PORT_GOES not in w.drawn(), 'and says nothing of saves')
        check(w.step('b', 'Coral Bay') and w.step('b', 'games') and w.step('b', 'systems') and send_to('PRT', 'Paper Boats'),
              'B to the home, and Send To for a port')
        said(w, lambda d: d == PORT_GOES, f'as it looks: {PORT_GOES}')
        shot(w, shots, 'looking-port')
        serve = sc.Proc([str(sc.SERVE), str(b), str(a / 'web'), 'Brick 0C11'], dict(os.environ, **net))
        check(dw.until(lambda: w.at('Send To', 'Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              'the other one comes: it is on the list')
        # From here on, or the looking page's own line is the one found
        w.afresh()
        dw.ask(sock, 'wait-frames 2')
        there_now = w.drawn_afresh()
        check('Looking for a handheld' not in there_now and 'Looking for more' in there_now and PORT_GOES in there_now,
              'and the same line is under the list')
        shot(w, shots, 'send-to-port')
        w.press('a')
        block = serve.until(lambda l, blk: l is None and any(x.startswith('stage\tasking') for x in blk), 30)
        check('Paper Boats' in sc.rows_of(block or []), 'A: the other one is asked')
        serve.say('take')
        check(dw.until(lambda: w.at('Sent to Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"its Take Them: the page ends on Sent to Brick 0C11 ({w.state().get('screen')})")
        gone = [f for f in own if not (there / f).is_file() or sc.sha(ports / f) != sc.sha(there / f)]
        check(not gone, f'the port is there with its save and its login, byte for byte ({gone or "all of it"})')
    finally:
        stop(w, sock)
        if serve:
            serve.stop()


def comes_in(w, card, title, still=60):
    """Until the page says `title`. A port is 1,500 files, each on the card
    before the next, so how long is the computer's: it goes on as long as
    more comes in, and ends `still` seconds after the last file"""
    seen, at, t0 = -1, time.monotonic(), time.monotonic()
    while w.proc.poll() is None and not w.at(title):
        n = sum(len(files) for _, _, files in os.walk(card))
        if n != seen:
            seen, at = n, time.monotonic()
        elif time.monotonic() - at > still:
            print(f'     nothing came in for {still} s, {seen} files on the card')
            return False
        time.sleep(0.25)
    print(f'     {seen} files on the card after {time.monotonic() - t0:.0f} s')
    return w.at(title)


def receives(binary, tmp, rs, desk, sc, shots):
    print('the launcher receives a game from another handheld:')
    a, b = tmp / 'recv-there', tmp / 'recv-here'
    sc.card_a(a)
    launcher_card(b, rs, desk)
    # A game of its own, so the shelf the new one lands on is on its home
    sc.put(b / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(b, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'receives')
    send = None
    try:
        check(w.up('systems'), 'its home')
        send = sc.Proc([str(sc.SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', sc.GAMES['moss']],
                       dict(os.environ, **net))
        near = send.until(lambda l, blk: bool(l) and l.startswith('near\t'))
        check(bool(near) and near[-1].split('\t')[1].startswith('Pixel 2 '),
              f'the other one finds it by its name: {near and near[-1]}')
        check(dw.until(lambda: w.at('Games from Pixel 2 7F2A') or w.proc.poll() is not None) and
              w.at('Games from Pixel 2 7F2A', 'Not Now'),
              f"the offer opens over the home, the cursor on Not Now ({w.state().get('screen')}, "
              f"{w.state().get('focus')})")
        shot(w, shots, 'offer')
        check(w.step('right', 'Games from Pixel 2 7F2A', 'Take Them'), 'Right: Take Them')
        w.press('a')
        check(dw.until(lambda: w.at('1 game is in') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"A: the page ends on 1 game is in ({w.state().get('screen')})")
        shot(w, shots, 'received')
        check(same(a, b, sc), 'the game, its cover and its video are on its card byte for byte')
        end = send.until(lambda l, blk: bool(l) and l.startswith('end\t'), 20)
        check(bool(end) and end[-1] == 'end\tdone', f'the other one sent it all: {end and end[-1]}')
        check(w.step('b', 'systems'), 'B: the home again')

        def on_shelf():
            return w.to('right', 'GBA', 'systems', most=24) and w.step('a', 'games') and \
                (w.to('right', 'Moss Knight', 'games', most=3) or (w.step('b', 'systems') and False))
        check(dw.until(on_shelf), "the game is on the Game Boy Advance's shelf")
    finally:
        stop(w, sock)
        if send:
            send.stop()


def said(w, test, what):
    """A string drawn that `test` holds for: waited for, once a run each"""
    ok = dw.until(lambda: any(test(d) for d in w.drawn()) or w.proc.poll() is not None)
    check(ok and any(test(d) for d in w.drawn()), what)


def size_text(n):
    """A size as the launcher writes it in English (sys_menu_bytes)"""
    return f'{(n + 999) // 1000} KB' if n < 1_000_000 else f'{(n + 500_000) // 1_000_000} MB'


def stops_receiving(binary, tmp, rs, desk, sc, shots):
    """A game started while games come: Cancel and Play tells the one that
    sends, which is out of reach, and B goes back to the shelf meanwhile"""
    print('B while the launcher stops what comes, for a game to start:')
    a, b = tmp / 'stop-there', tmp / 'stop-here'
    sc.card_a(a)
    launcher_card(b, rs, desk)
    sc.put(b / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(b, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'stops')
    send = None
    try:
        check(w.up('systems'), 'its home')
        # The big game, slowly: it is on its way for as long as the walk is
        send = sc.Proc([str(sc.SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', sc.GAMES['big']],
                       dict(os.environ, ZYPEROS_SHARE_CHUNK_MS='200', **net))
        check(dw.until(lambda: w.at('Games from Pixel 2 7F2A', 'Not Now') or w.proc.poll() is not None) and
              w.step('right', 'Games from Pixel 2 7F2A', 'Take Them') and w.step('a', 'From Pixel 2 7F2A'), 'taken')
        check(send.until(lambda l, blk: l == 'stage\tmoving', 20) is not None, 'and on its way')
        check(w.step('b', 'Games are still moving', 'KeepGoing') and w.step('a', 'systems'), 'Keep Going: behind the shelf')
        check(w.to('right', 'GBA', 'systems', most=24) and w.step('a', 'games', 'Coral Bay'), 'a game of its own')
        check(w.step('a', 'Games are still moving', 'NotNow') and w.step('left', 'Games are still moving', 'Canceland Play'),
              'A on it asks: Cancel and Play')
        send.p.send_signal(signal.SIGSTOP)
        check(w.step('a', 'Games are still moving', 'Stopping'), 'it stops, and waits for the other one to hear of it')
        said(w, lambda d: d == 'Back to the Shelf', "with B's word")
        shot(w, shots, 'stopping')
        check(w.step('b', 'games', 'Coral Bay') and 'launch: ' not in w.text(), 'B: the shelf, and no game started')
        send.p.send_signal(signal.SIGCONT)
        end = send.until(lambda l, blk: bool(l) and l.startswith('end\t'), 30)
        check(bool(end) and end[-1] == 'end\tstopped', f'the one that sends hears of the stop all the same: {end and end[-1]}')
        check(not list((b / 'Roms').rglob('Big Harbor*')), 'and nothing of the game is here')
    finally:
        stop(w, sock)
        if send:
            send.p.send_signal(signal.SIGCONT)
            send.stop()


def receives_many(binary, tmp, rs, desk, sc, shots):
    """Three games that come and their BIOS file, one that is here already
    and one that is here in another copy: a row only for what moves"""
    print('the launcher is offered games of every kind:')
    a, b = tmp / 'many-there', tmp / 'many-here'
    sc.card_a(a)
    launcher_card(b, rs, desk)
    here = b / 'Roms' / GBA
    sc.put(here / 'Coral Bay.gba', 100_000)
    sc.put(here / 'Lumen Drift.gba', 200_000, seed='lumen')
    sc.put(here / 'Sky Tide.gba', 250_000, seed='sky-theirs')
    disc = a / 'Roms/PlayStation/Ember Vale'
    comes = [a / 'Roms' / GBA / f for f in FILES] + [a / 'Roms' / GBA / 'Big Harbor.gba',
                                                     disc / 'Ember Vale.cue', disc / 'Ember Vale.bin',
                                                     a / 'Bios/scph5501.bin']
    total = size_text(sum(f.stat().st_size for f in comes))
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(b, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'receives-many')
    send = None
    try:
        check(w.up('systems'), 'its home')
        send = sc.Proc([str(sc.SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1'] +
                       [sc.GAMES[g] for g in ('lumen', 'moss', 'ember', 'sky', 'big')] +
                       ['bios=scph5501.bin:PlayStation'], dict(os.environ, **net))
        check(dw.until(lambda: w.at('Games from Pixel 2 7F2A', 'Not Now') or w.proc.poll() is not None) and
              w.proc.poll() is None, 'the offer opens, the cursor on Not Now')
        # The two that are here are compared first: then they are counted
        said(w, lambda d: d == '2 others are already here', 'the two that are here are one line, counted')
        said(w, lambda d: d == f'Wi-Fi \u00b7 {total}', f'under the heading the way and what would come: Wi-Fi, {total}')
        said(w, lambda d: d == 'PlayStation BIOS', "the BIOS file's row has its system's name")
        said(w, lambda d: d.endswith(' free here'), "the card's free room is there")
        drawn = w.drawn()
        check(all(t in drawn for t in ('Moss Knight', 'Ember Vale', 'Big Harbor')), 'a row for each game that comes')
        shot(w, shots, 'offer-many')
        check(w.step('left', 'Games from Pixel 2 7F2A', 'Not Now') and
              w.step('right', 'Games from Pixel 2 7F2A', 'Take Them'), 'Left stays on Not Now, Right is Take Them')
        w.press('a')
        check(dw.until(lambda: w.at('3 games are in') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"A: the page ends on 3 games are in ({w.state().get('screen')})")
        said(w, lambda d: d.endswith(f'B of {total}'), f'while they moved the first row said how much of {total} was in')
        said(w, lambda d: d == f'3 games \u00b7 {total}', 'at the end, how many came and their size')
        shot(w, shots, 'received-many')
        check(not any('scph5501' in d for d in w.drawn()), "the BIOS file's own name is on no screen")
        check(w.step('b', 'systems'), 'B: the home again')
    finally:
        stop(w, sock)
        if send:
            send.stop()


def ports_card(card):
    """What a handheld that runs ports has: PortMaster's installer"""
    installer = card / 'ZyperOS/portmaster/pm-install.py'
    installer.parent.mkdir(parents=True, exist_ok=True)
    installer.write_text('')


def receives_port(binary, tmp, rs, desk, sc, shots):
    """A port among games: the offer names it as a program, it lands whole;
    PortMaster itself and what is no port's file never do, whoever sends
    them; and a handheld that runs no ports takes none"""
    print('the launcher is offered a port with a game:')
    a, b, c = tmp / 'port-there', tmp / 'port-here', tmp / 'port-none'
    sc.card_a(a)
    sc.put_port(a)
    for card in (b, c):
        launcher_card(card, rs, desk)
        sc.put(card / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    ports_card(b)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    args = [str(sc.SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1']
    head = 'Games from Pixel 2 7F2A'
    w, sock = start(binary, dict(desk.card_env(b, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'receives-port')
    send = None

    def offered(title=head):
        return dw.until(lambda: w.at(title, 'Not Now') or w.proc.poll() is not None) and w.proc.poll() is None

    try:
        check(w.up('systems'), 'its home')
        send = sc.Proc(args + [sc.GAMES['moss'], sc.GAMES['port']], dict(os.environ, **net))
        check(offered(), 'the offer opens, the cursor on Not Now')
        said(w, lambda d: d == 'Paper Boats is a program.', 'it says which of them is a program')
        said(w, lambda d: d == 'Take it only from somebody you know.', 'and whom to take one from')
        shot(w, shots, 'offer-port-game')
        check(w.step('b', 'systems'), 'B: not now')
        send.until(lambda l, blk: bool(l) and l.startswith('end\t'), 20)
        send.stop()
        check(not (b / 'Roms/Ports/Paper Boats.sh').exists() and not (b / 'Roms/Ports/paperboats').exists(), 'and nothing of it is there')
        # After Not Now the same handheld is not asked again for half a minute:
        # the launcher starts anew
        stop(w, sock)
        w, sock = start(binary, dict(desk.card_env(b, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'receives-port-alone')
        check(w.up('systems'), 'its home again')
        send = sc.Proc(args + [sc.GAMES['port']], dict(os.environ, **net))
        check(offered(), 'the port alone is offered')
        said(w, lambda d: d == 'This is a program.', 'and is "This"')
        shot(w, shots, 'offer-port')
        check(w.step('right', head, 'Take Them'), 'Right: Take Them')
        w.press('a')
        check(comes_in(w, b, '1 game is in') and w.proc.poll() is None,
              f"A: the page ends on 1 game is in ({w.state().get('screen')})")
        there, here = a / 'Roms/Ports', b / 'Roms/Ports'
        want = [p.relative_to(there) for p in there.rglob('*') if p.is_file() and p.name != '.DS_Store']
        check(len(want) > 1_500 and all((here / p).is_file() and sc.sha(there / p) == sc.sha(here / p) for p in want),
              f'all {len(want)} files of it are there byte for byte')
        check(w.step('b', 'systems'), 'B: the home again')
        send.stop()

        # A list no sender makes: what would replace or feed PortMaster, by
        # any name a card takes for it, or belongs to another port, or is no
        # port's file; and one new port as it should be
        (here / 'Coral.sh').write_text('#!/bin/bash\nGAMEDIR="/$directory/ports/coral"\n')
        sc.put(here / 'coral/run.bin', 100)
        # A port that says another's folder is its own, and what is left of
        # one that was cut
        (here / 'greedy').mkdir()
        (here / 'greedy/port.json').write_text('{"items": ["Evil.sh", "greedy/", "coral/"]}')
        # and one that says another's script is its own, to hide where it runs
        (here / 'mask').mkdir()
        (here / 'mask/port.json').write_text('{"items": ["Coral.sh", "mask/"]}')
        (here / 'taken').mkdir()
        (here / 'taken/port.json').write_text('{"items": ["Taken.sh", "taken/", "reef/"]}')
        sc.put(here / 'reef/one.bin', 100)
        sc.put(here / 'half/one.bin', 100)
        before = {p for p in here.rglob('*')}
        forger = sc.Forger(dict(os.environ, **net), 'Pixel 2 7F2A')
        bad = {'Its folder': 'PortMaster/control.txt', 'By case': 'portmaster/control.txt', 'By a dot': 'PortMaster./control.txt',
               'Short name': 'PORTMA~1/control.txt', 'Offline': 'PortMaster-offline/PortMaster.zip', 'No script': 'notes.txt',
               'Hidden': '.hidden/x', 'Art': '.media/x.sh', 'Art of another': '.media/Coral.png', 'Script of another': 'Coral Two.sh',
               'Folder of another': 'coral/new.so', 'By its case': 'CORAL/new.so',
               'Of one not there': 'taken/new.so', 'Claimed': 'reef/new.so', 'Long s': 'PortMa\u017fter/control.txt'}
        lines = ['game\tMoss Knight\tGame Boy Advance\tGBA\tMoss Two.gba', 'file\troms\tGame Boy Advance/Moss Two.gba\t10\t1']
        for title, rel in bad.items():
            lines += [f'game\t{title}\tPorts\tPRT\tEvil.sh', f'file\troms\tPorts/{rel}\t10\t1']
        lines += ['game\tIts script\tPorts\tPRT\tPortMaster.sh', 'file\troms\tPorts/PortMaster.sh\t10\t1',
                  'game\tFine\tPorts\tPRT\tFine.sh', 'file\troms\tPorts/fine/data\t10\t1', 'file\troms\tPorts/Fine.sh\t10\t1',
                  'game\tHalf\tPorts\tPRT\tHalf.sh', 'file\troms\tPorts/half/two.bin\t10\t1']
        check(forger.post(lines) == 200 and offered(), 'an offer with files that are no port of its own')
        check(w.step('right', head, 'Take Them'), 'Right: Take Them')
        w.press('a')
        ans = forger.taken()
        puts = [l.split('\t')[2] for l in ans.splitlines() if l.startswith('put\t')]
        kinds = [l.split('\t')[2] for l in ans.splitlines() if l.startswith('row\t')]
        check(puts == ['roms/Game Boy Advance/Moss Two.gba', 'roms/Ports/fine/data', 'roms/Ports/Fine.sh',
                       'roms/Ports/half/two.bin'] and
              kinds == ['new'] + ['refused'] * (len(bad) + 1) + ['new', 'new'],
              f'takes the game, the new port, the rest of one that was cut and none of them: {puts}, {dict(zip(["game", *bad, "Its script", "Fine", "Half"], kinds))}')
        check({p for p in here.rglob('*')} == before, 'and nothing is made on the Ports shelf')
    finally:
        stop(w, sock)
        if send:
            send.stop()

    print('a handheld that runs no ports is offered one:')
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(c, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'no-ports')
    send = None
    try:
        check(w.up('systems'), 'its home')
        send = sc.Proc(args + [sc.GAMES['moss'], sc.GAMES['port']], dict(os.environ, **net))
        check(offered(), 'the offer opens')
        said(w, lambda d: d == 'Not taken here', "the port's row says it is not taken here")
        check('Paper Boats is a program.' not in w.drawn(), 'and no line says what it is, since it does not come')
    finally:
        stop(w, sock)
        if send:
            send.stop()


def page(binary, tmp, rs, desk, sc, shots):
    print('the Share Games page, and the shelf in pick mode:')
    a = tmp / 'page'
    launcher_card(a, rs, desk)
    sc.put(a / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    sc.put(a / 'Roms' / GBA / 'Moss Knight.gba', 300_000)
    # A picture of the launcher's own repository under a shot's name: Album is
    # on the home, whose pictures are no games
    picture = a / 'Screenshots' / GBA / 'Coral Bay 2026-11-18 21.40.05.png'
    picture.parent.mkdir(parents=True)
    shutil.copy(ROOT / 'site/pixel/icons/pad.png', picture)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'page')
    try:
        ok = w.up('systems') and w.press('menu')
        check(ok and dw.until(lambda: w.state().get('screen', 'systems') != 'systems' or w.proc.poll() is not None),
              'its home, and MENU')
        for _ in range(6):
            if w.at('Connections'):
                break
            was = w.state().get('screen')
            w.press('r1')
            dw.until(lambda: w.state().get('screen') != was or w.proc.poll() is not None)
        check(w.to('down', 'Share Games', 'Connections', most=16) and w.step('a', 'Share Games', 'Send'),
              'Connections, Share Games: the cursor on Send')
        said(w, lambda d: d == 'Pick games to send', 'one line under the tiles, what Send does')
        check('Wait for the other handheld' not in w.drawn(), "and not Receive's")
        check(w.step('right', 'Share Games', 'Receive'), 'Right: Receive')
        said(w, lambda d: d == 'Wait for the other handheld', "the line is Receive's")
        shot(w, shots, 'page-receive')
        check(w.step('left', 'Share Games', 'Send') and w.step('a', 'systems'), 'A on Send: the shelves, to pick on')
        check(w.to('right', 'GBA', 'systems', most=24) and w.step('a', 'games', 'Coral Bay'), "the game's shelf")
        said(w, lambda d: d == 'Send', 'the hints of picking')
        said(w, lambda d: d == 'Pick', 'on a game A is said to pick')
        w.press('y')
        said(w, lambda d: d == '1 picked \u00b7 100 KB', 'Y picks it: the pill counts it')
        said(w, lambda d: d == 'Unpick', "A's word beside its name is Unpick")
        shot(w, shots, 'pick')
        check(w.to('right', 'Moss Knight', 'games', most=3), 'the next game')
        w.press('a')
        said(w, lambda d: d == '2 picked \u00b7 400 KB', 'A picks it')
        # X is the game's Details, as on every shelf; a pick follows its game
        check(w.to('right', 'Coral Bay', 'games', most=3) and w.step('x', 'Coral Bay'), "X: the game's details")
        rows = w.rows(most=20)
        check('Send to a Handheld' in rows and 'Delete Game' in rows, f'all of them: {", ".join(rows)}')
        check(w.step('x', 'games', 'Coral Bay'), 'X closes them, on the same game')
        check(w.step('x', 'Coral Bay') and w.to('down', 'Delete Game', 'Coral Bay', most=20) and
              w.step('a', 'Delete Game', 'Cancel') and w.step('right', 'Delete Game', 'Delete'), 'Delete Game asks')
        w.press('a')
        said(w, lambda d: d == '1 picked \u00b7 300 KB', 'a picked game deleted there is no pick any more')
        check(dw.until(lambda: w.at('games', 'Moss Knight') or w.proc.poll() is not None) and w.at('games', 'Moss Knight'),
              'and the shelf has the other one')
        # B on the home asks while something is picked
        # Album's card comes to the home once its pictures are counted, with
        # a shelf up
        check(dw.until(lambda: 'album: counted' in w.text() or w.proc.poll() is not None), "Album's pictures are counted")
        for _ in range(3):
            w.state()
        check(w.step('b', 'systems'), 'B: the home, the pick kept')
        check(w.to('right', 'SHOT', 'systems', most=24), "Album's card")
        w.press('a')
        for _ in range(3):
            w.state()
        check(w.at('systems', 'SHOT'), 'A on it opens nothing: nothing of Album is sent')
        check(w.step('b', 'Stop Picking', 'Keep Picking'), 'B there asks, on Keep Picking')
        said(w, lambda d: d == 'Nothing is sent. Only the ticks go, your games stay.', 'and says that only the ticks go')
        shot(w, shots, 'stop-picking')
        check(w.step('b', 'systems') and w.step('start', 'Send To'), 'B keeps the pick: START still sends it')
        check(w.step('b', 'systems'), 'B: the home again')
        check(w.step('b', 'Stop Picking', 'Keep Picking') and w.step('right', 'Stop Picking', 'Stop') and
              w.step('a', 'systems'), 'Stop: the home')
        w.press('b')
        for _ in range(3):
            w.state()
        check(w.at('systems'), 'with nothing picked B asks nothing')
    finally:
        stop(w, sock)


ITEMS = ('Trip/a.png', 'Trip/Day 2/b.png', 'notes.txt')


def items_card(card, sc):
    """A folder of the player's own at the card's top, with a folder in it,
    and a file beside it: no place among File Transfer's roots, so they land
    in the other card's Received"""
    sc.put(card / ITEMS[0], 40_000)
    sc.put(card / ITEMS[1], 25_000)
    sc.put(card / ITEMS[2], 3_000)


def items_same(a, b, sc):
    return all((b / 'Received' / f).is_file() and sc.sha(a / f) == sc.sha(b / 'Received' / f) for f in ITEMS)


def sends_files(binary, tmp, rs, desk, sc, shots):
    print('the launcher sends a folder and a file to another handheld:')
    a, b = tmp / 'files-here', tmp / 'files-there'
    launcher_card(a, rs, desk)
    # A game, so the home is a home of shelves
    sc.put(a / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    items_card(a, sc)
    sc.card_b(b)
    paths = tmp / 'send.txt'
    paths.write_text(f"{a / 'Trip'}\n{a / 'notes.txt'}\n")
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    serve = sc.Proc([str(sc.SERVE), str(b), str(a / 'web'), 'Brick 0C11'], dict(os.environ, **net))
    check(bool(serve.until(lambda l, blk: l == 'ready')), 'the other one is on its home')
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'sends-files',
                    ['--share-send', str(paths)])
    try:
        check(dw.until(lambda: w.at('Send To', 'Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"Send To opens over the home and lists the other one ({w.state().get('screen')})")
        said(w, lambda d: d == SIZE, f'and says what would go: {SIZE}')
        check(counted(w), 'the size counted with the page up, not before it')
        w.press('a')
        block = serve.until(lambda l, blk: l is None and any(x.startswith('stage\tasking') for x in blk), 30)
        rows = sc.items_of(block or [])
        check(rows.get('Trip', ('',))[0] == 'new' and rows.get('Trip', ('', 0, ''))[2] == 'received' and
              rows.get('notes.txt', ('',))[0] == 'new', f'A: the other one is asked, two items for its Received: {rows}')
        shot(w, shots, 'asking-items')
        serve.say('take')
        check(dw.until(lambda: w.at('Sent to Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"its Take Them: the page ends on Sent to Brick 0C11 ({w.state().get('screen')})")
        shot(w, shots, 'sent-items')
        check(items_same(a, b, sc), "the folder, the folder in it and the file are in the other card's Received "
              'byte for byte')
        check(w.step('b', 'systems'), 'B: the home again')
    finally:
        stop(w, sock)
        serve.stop()


SIZE = '2 items \u00b7 68 KB'      # of ITEMS


def counted(w):
    """The size of what goes was counted with a page already up: the launcher
    says it in its log as it has it"""
    text = w.text()
    page, size = text.find('fit: drawn: Send To'), text.find('share: what goes is 68000 bytes')
    return 0 <= page < size


def app_ends(w, end):
    """The flow for an app is over, and said how"""
    line = f'share: --share-send-app: {end}'
    return dw.until(lambda: line in w.text() or w.proc.poll() is not None) and line in w.text()


def sends_from_app(binary, tmp, rs, desk, sc, shots):
    print('the launcher sends a folder and a file for an app:')
    a, b = tmp / 'app-here', tmp / 'app-there'
    launcher_card(a, rs, desk)
    sc.put(a / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    items_card(a, sc)
    sc.card_b(b)
    # As the keeper of the app writes it: the paths, a zero byte between them
    paths = tmp / 'app.paths'
    paths.write_bytes(f"{a / 'Trip'}\0{a / 'notes.txt'}".encode())
    sends = 'Sending from Files: Trip, notes.txt'

    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    serve = sc.Proc([str(sc.SERVE), str(b), str(a / 'web'), 'Brick 0C11'], dict(os.environ, **net))
    check(bool(serve.until(lambda l, blk: l == 'ready')), 'the other one is on its home')
    # Slow, so there is time to take the other one out of reach on the way
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', ZYPEROS_SHARE_CHUNK_MS='2000',
                                 **net), tmp, 'app-sent', ['--share-send-app', 'Files', str(paths)])
    try:
        check(dw.until(lambda: w.at('Send To', 'Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"Send To lists the other one ({w.state().get('screen')})")
        said(w, lambda d: d == sends, f'and says who asks and what would go: {sends}')
        said(w, lambda d: d == SIZE, f'and how many they are, with their size: {SIZE}')
        check(counted(w), 'counted with the page up, not before it')
        check(not (b / 'Received').exists(), 'nothing has moved')
        shot(w, shots, 'send-to-app')
        details(w, serve, [('Trip', '65 KB'), ('notes.txt', '3 KB')])
        w.press('a')
        block = serve.until(lambda l, blk: l is None and any(x.startswith('stage\tasking') for x in blk), 30)
        check(set(sc.items_of(block or [])) == {'Trip', 'notes.txt'}, 'A: the other one is asked')
        serve.say('take')
        check(dw.until(lambda: w.at('Sending to Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"its Take Them: the page while they move ({w.state().get('screen')})")
        # Out of reach, they wait where they are for as long as the walk asks
        serve.say('away')
        check(w.step('b', 'Files are still moving', 'KeepGoing'), 'B asks, on Keep Going')
        said(w, lambda d: d == 'This page stays while they move.', 'which says that the page stays')
        shot(w, shots, 'still-app')
        check(w.step('a', 'Sending to Brick 0C11'), 'Keep Going: the page, still up')
        check(w.step('menu', 'Files are still moving', 'KeepGoing'), 'MENU asks the same')
        check(w.step('b', 'Sending to Brick 0C11'), 'and B goes back to the page')
        check('They move behind the shelf.' not in w.drawn(), 'nothing says that they move behind the shelf')
        serve.say('back')
        check(dw.until(lambda: w.at('Sent to Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"back in reach, it ends on Sent to Brick 0C11 ({w.state().get('screen')})")
        check('share: --share-send-app: ' not in w.text(), 'the flow is not over while its page is up')
        w.press('b')
        check(app_ends(w, 'sent'), 'B: the end is sent')
        check(VERSION not in w.drawn(), 'and with a handheld found nothing said of versions')
        check(items_same(a, b, sc), "they are in the other card's Received byte for byte")
        check(dw.until(lambda: w.at('systems') or w.proc.poll() is not None) and w.at('systems'), 'the home again')
    finally:
        stop(w, sock)
        serve.stop()

    shutil.rmtree(b / 'Received', ignore_errors=True)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    serve = sc.Proc([str(sc.SERVE), str(b), str(a / 'web'), 'Brick 0C11'], dict(os.environ, **net))
    check(bool(serve.until(lambda l, blk: l == 'ready')), 'again, the other one on its home')
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'app-none',
                    ['--share-send-app', 'Files', str(paths)])
    try:
        check(dw.until(lambda: w.at('Send To', 'Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              'Send To lists it')
        w.press('a')
        serve.until(lambda l, blk: l is None and any(x.startswith('stage\tasking') for x in blk), 30)
        check(dw.until(lambda: w.at('Send To', 'asking') or w.proc.poll() is not None) and w.proc.poll() is None,
              'A: it is asked')
        serve.say('no')
        said(w, lambda d: d == 'It said Not Now.', 'its Not Now is said')
        check(dw.until(lambda: w.at('Send To', 'Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              'then the list again')
        w.press('b')
        check(app_ends(w, 'none'), 'B: the end is none')
        check(not (b / 'Received').exists(), 'and nothing is on the other card')
    finally:
        stop(w, sock)
        serve.stop()

    paths.write_bytes(f"{a / 'Trip'}\0notes.txt".encode())
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'app-refused',
                    ['--share-send-app', 'Files', str(paths)])
    try:
        check(app_ends(w, 'refused'), 'a path that is not absolute: the end is refused')
        check('Send To' not in w.drawn(), 'with no Send To page')
    finally:
        stop(w, sock)

    # A folder that may go, with a name in it that no card keeps, then one
    # that may not go: read first, that name is what the launcher would say.
    # No other handheld is there, so a Send To that opened would look for one
    # until the walk gave up.
    odd = a / 'Odd'
    sc.put(odd / 'Game: Subtitle.txt', 10)
    paths.write_bytes(f"{odd}\0{a / 'ZyperOS'}".encode())
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'app-judged',
                    ['--share-send-app', 'Files', str(paths)])
    try:
        check(app_ends(w, 'refused'), "ZyperOS's own folder after a good one: the end is refused")
        drawn = w.drawn()
        check('One of these cannot be sent' in drawn, 'the player reads why')
        check('Looking for a handheld' not in drawn and not any(d.startswith('Sending from Files: ') for d in drawn),
              'with no Send To page')
        check(not any(d.startswith('One name here') for d in drawn) and 'share: what goes is ' not in w.text(),
              'and the good one was not read')
    finally:
        stop(w, sock)


VERSION = 'The other handheld needs ZyperOS 1.1.3 or newer.'


def finds_nobody(binary, tmp, rs, desk, sc, shots):
    """A handheld with no Share Games never answers, and one of another
    version answers and refuses the list"""
    print('Send To with nobody to find, then one of another version:')
    a = tmp / 'nobody'
    launcher_card(a, rs, desk)
    sc.put(a / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    items_card(a, sc)
    paths = tmp / 'nobody.txt'
    paths.write_text(f"{a / 'notes.txt'}\n")
    port = sc.free_port()
    w, sock = start(binary, dict(desk.card_env(a, None), ZYPEROS_DESK_SHARE='127.0.0.1', ZYPEROS_SHARE_PORT=str(port)),
                    tmp, 'nobody', ['--share-send', str(paths)])
    liar = None
    try:
        # Ten seconds alone is check-share-to's to hold; here the page says
        # so in the end and not from its first frame
        said(w, lambda d: d == 'Looking for a handheld', 'it looks')
        check(VERSION not in w.drawn(), 'with no word of versions as it begins')
        said(w, lambda d: d == VERSION, f'after ten seconds with nobody: {VERSION}')
        shot(w, shots, 'looking-version')
        liar = sc.Liar(port, lambda liar: 'no\n', called='Brick 0C11', lists=400)
        check(dw.until(lambda: w.at('Send To', 'Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              'one comes: it is on the list')
        w.press('a')
        said(w, lambda d: d.startswith('It has another ZyperOS version'), 'A: it refuses the list, and the page says that its version is another')
        shot(w, shots, 'refused-version')
        check(not any(d.startswith('No answer') for d in w.drawn()), 'never that it did not answer')
        check(dw.until(lambda: w.at('Send To', 'Brick 0C11') or w.proc.poll() is not None) and w.proc.poll() is None,
              'then the list again')
    finally:
        stop(w, sock)
        if liar:
            liar.stop()


def receives_files(binary, tmp, rs, desk, sc, shots):
    print('the launcher receives a folder and a file from another handheld:')
    a, b = tmp / 'files-from', tmp / 'files-to'
    sc.card_a(a)
    items_card(a, sc)
    launcher_card(b, rs, desk)
    sc.put(b / 'Roms' / GBA / 'Coral Bay.gba', 100_000)
    net = {'ZYPEROS_SHARE_PORT': str(sc.free_port())}
    w, sock = start(binary, dict(desk.card_env(b, None), ZYPEROS_DESK_SHARE='127.0.0.1', **net), tmp, 'receives-files')
    send = None
    try:
        check(w.up('systems'), 'its home')
        send = sc.Proc([str(sc.SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', 'path=Trip', 'path=notes.txt'],
                       dict(os.environ, **net))
        check(dw.until(lambda: w.at('Files from Pixel 2 7F2A') or w.proc.poll() is not None) and
              w.at('Files from Pixel 2 7F2A', 'Not Now'),
              f"the offer says Files from, the cursor on Not Now ({w.state().get('screen')}, "
              f"{w.state().get('focus')})")
        shot(w, shots, 'offer-files')
        check(w.step('right', 'Files from Pixel 2 7F2A', 'Take Them'), 'Right: Take Them')
        w.press('a')
        check(dw.until(lambda: w.at('2 items are in') or w.proc.poll() is not None) and w.proc.poll() is None,
              f"A: the page ends on 2 items are in ({w.state().get('screen')})")
        shot(w, shots, 'received-items')
        check(items_same(a, b, sc), 'they are in its Received byte for byte')
        end = send.until(lambda l, blk: bool(l) and l.startswith('end\t'), 20)
        check(bool(end) and end[-1] == 'end\tdone', f'the other one sent it all: {end and end[-1]}')
        check(w.step('b', 'systems'), 'B: the home again')
    finally:
        stop(w, sock)
        if send:
            send.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    ap.add_argument('--shots', type=Path, help='a folder for a picture of the panel at each step')
    args = ap.parse_args()
    binary = Path(args.binary)
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    sc = module('share_check', ROOT / 'tools/share-check.py')
    for tool in (binary, sc.SERVE, sc.SEND):
        if not tool.is_file():
            print(f'check-share-screens: {tool} missing (make native, make check-share)')
            return 1
    shots = args.shots.resolve() if args.shots else None
    if shots:
        shots.mkdir(parents=True, exist_ok=True)
    tmp = Path(scratch.folder('zyperos-share-screens-'))
    sends(binary, tmp, rs, desk, sc, shots)
    sends_port(binary, tmp, rs, desk, sc, shots)
    receives(binary, tmp, rs, desk, sc, shots)
    receives_many(binary, tmp, rs, desk, sc, shots)
    receives_port(binary, tmp, rs, desk, sc, shots)
    stops_receiving(binary, tmp, rs, desk, sc, shots)
    page(binary, tmp, rs, desk, sc, shots)
    sends_files(binary, tmp, rs, desk, sc, shots)
    sends_from_app(binary, tmp, rs, desk, sc, shots)
    finds_nobody(binary, tmp, rs, desk, sc, shots)
    receives_files(binary, tmp, rs, desk, sc, shots)
    if fails:
        print(f'check-share-screens: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: Share Games in the real launcher sends and receives a game, and a folder and a file, byte for byte')
    return 0


if __name__ == '__main__':
    sys.exit(main())
