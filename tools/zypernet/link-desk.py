#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Two Game Boys in Two Handhelds, between two launchers in desk mode, each with
its own card, resident Diatom, Gambatte and game, over loopback. No display, no
LAN.

Each plays a game of its own with its own save (tools/gblink-rom.py, two saves of
two sizes), or has a copy of the other one's for the match alone. Each game
writes each byte that the link gives it to its cartridge, so its save says what
crossed, and tools/gblink-save.c, in front of the core, tells what the game has
on the cartridge after each frame. Over the air the guest comes through a wire of
this test, which can be cut with an answer of a transfer on its way, and the USB
cable is a file that both look for.

The link goes and comes back: for a moment, which shows nothing, and for longer,
with "Link lost" and the time that is left on both, from a game and from under a
menu. Both games stand and go on with no press. One whose player never comes back
is asked about after two minutes.

After each end (Quit in the menu, X while the other one's menu is open, POWER,
Diatom gone, the whole handheld gone, Keep Playing) each save on the
card is the game's own to the last byte: no shorter, no older, and what the other
game sent, each byte once. Then the game is opened from the home as ever: on its
own core, and from that save. What a match does to the games is read on the page
before the press that does it. MENU over a linked game holds the other one, which
says so, and the level keys work on each of those pages. A game that is in its
two-player mode while the other one is at its title waits for it, and its player
has the same pages and keys meanwhile.

Run after make native, make build-native/zypernet and make -C diatom.
GBLINK_CORE is Gambatte for this computer (tools/gblink-core.sh --path). It stands
in for mGBA too, so that only the launcher's own rules keep the two's states apart.
Usage: link-desk.py [PICTURES-FOLDER] [CASE...]"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
import importlib.util
import os
from pathlib import Path
import random
import re
import runpy
import select
import signal
import socket
import sqlite3
import struct
import subprocess
import sys
import tempfile
import threading
import time

match = runpy.run_path(str(Path(__file__).with_name('match-desk.py')))
root, Handheld, port, request, networks = (match[k] for k in ('root', 'Handheld', 'port', 'request', 'networks'))
WAITS, LOOKS = match['WAITS'], match['LOOKS']
spec = importlib.util.spec_from_file_location('gblink_rom', root / 'tools/gblink-rom.py')
rom = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rom)

ASKED, LEFT = 'Link lost', 'The other player left.'
STARTING = 'Multiplayer|Starting'
AHEAD, ROUND = 0x100, 4096      # the save: the count and the sum, then the bytes
MEETING = 0, 1, 3               # of the five to eight parts that it goes in
TURN = 32                       # transfers that one side clocks before the other one does


def words(name):
    """A line of the launcher's own English"""
    at = (root / 'res/strings' / (name.split('.')[0] + '.txt')).read_text().split(f'[{name}]')[1]
    return re.search(r'^en = (.*)$', at, re.M)[1]


class Wire:
    """The way from the guest to the host, its question by UDP and then each
    connection. What crosses is in TLS, so an answer is told from a request by
    whose turn it is to clock (`turn`, from the count that the two games keep)."""
    def __init__(self, to, number):
        self.to, self.port = to, number
        self.door = socket.create_server(('127.0.0.1', number))
        self.asks = socket.socket(type=socket.SOCK_DGRAM)
        self.asks.bind(('127.0.0.1', number))
        self.turn = self.left = None    # the parts that still go through, and the cut after them
        self.away = False               # nothing of one reaches the other
        self.lost = threading.Event()
        for job in (self.run, self.ask):
            threading.Thread(target=job, daemon=True).start()

    def ask(self):
        with socket.socket(type=socket.SOCK_DGRAM) as out:
            out.bind(('127.0.0.1', 0))
            guest = None
            while True:
                for s in select.select([self.asks, out], [], [])[0]:
                    data, at = s.recvfrom(2048)
                    if self.away:
                        continue
                    if s is self.asks:
                        guest = at
                        out.sendto(data, ('127.0.0.1', self.to))
                    elif guest:
                        self.asks.sendto(data, guest)

    def run(self):
        while True:
            guest, _ = self.door.accept()
            if self.away:
                guest.close()
                continue
            try:
                host = socket.create_connection(('127.0.0.1', self.to))
            except OSError:
                guest.close()
                continue
            with guest, host:
                for s in (guest, host):
                    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                self.carry(guest, host)

    def carry(self, guest, host):
        """Until one end goes, or the cut"""
        while not self.away:
            for s in select.select([guest, host], [], [], .05)[0]:
                try:
                    b = s.recv(65536)
                except ConnectionError:
                    return
                if not b:
                    return
                # The cable comes out as it goes: its game took the transfer, and the other one never knows
                clocks = self.turn and self.turn()
                if clocks and s is (guest if clocks == 'host' else host):
                    self.turn = None
                    self.lost.set()
                    return
                if self.left == 0:
                    self.left = None
                    self.lost.set()
                    return
                if self.left:
                    self.left -= 1
                (host if s is guest else guest).sendall(b)

    def cut(self, host, guest):
        """The cable out in the next transfer, its answer on its way"""
        def turn():
            n = host.took()     # and not where the two change over
            return ('host', 'guest')[n // TURN % 2] if n == guest.took() and 4 <= n % TURN < TURN - 8 else None
        self.lost.clear()
        self.turn = turn
        assert self.lost.wait(20), 'no transfer to cut'

    def out(self, h):
        self.away = True

    def back(self, h):
        self.away = False


class Plug:
    """The USB cable, one file that both launchers look for"""
    def out(self, h):
        (h.home.parent / 'cable').unlink()

    def back(self, h):
        (h.home.parent / 'cable').touch()


def choose(h, host, way, line):
    """Host or Join, then the way. What the match does to the games is on the page before the press"""
    if host is not None:
        h.tap('a', 'Multiplayer', 'Two Handhelds')
        h.tap('a', 'Multiplayer', 'Host')
        if not host:
            h.tap('right', 'Multiplayer', 'Join')
        h.tap('a', 'Multiplayer', 'Wireless')
    assert h.state()['line'] == line, (h.name, h.state()['line'])
    if way == 'USB Cable':
        h.tap('down', 'Multiplayer', way)
    h.tap('a')


class End(Handheld):
    """One of the two handhelds. `core`: the one that its Game Boy games run on
    here. `game`: on its card, with a save of it from an earlier day."""
    tag = 'GB'

    def __init__(self, tmp, device, name, number, core, game, size, **rest):
        self.size, self.host, self.core, self.game = size, name == 'Host', core, game
        self.blank = False      # it has a copy of the other one's game
        self.title = False      # its game stays at its title, off the link, until SELECT
        random.seed(name)
        self.before = bytearray(random.randbytes(size))
        self.before[:3] = bytes(3)
        super().__init__(tmp, device, name, number, **rest)

    def games(self, cores):
        for core in ('gambatte', 'mgba'):
            (cores / f'{core}_libretro.so').write_bytes((root / 'build-native/gblink-save.so').read_bytes())
        if self.core == 'gambatte':
            systems = self.card / 'ZyperOS/systems.cfg'
            text = systems.read_text()
            assert '|mgba,gambatte|GB|' in text
            systems.write_text(text.replace('|mgba,gambatte|GB|', '|gambatte,mgba|GB|'))
        self.told = self.home / 'told'
        self.rom = self.card / f'Roms/GB/{self.name}.gb'
        self.rom.parent.mkdir(exist_ok=True)
        self.save = self.card / f'Saves/GB/{self.name}.srm'
        self.save.parent.mkdir(parents=True)
        if self.game:
            self.rom.write_bytes(self.game)
            self.save.write_bytes(self.before)
        return dict(GBLINK_TOLD=str(self.told), DIATOM_CORE_LOG='1')

    def wired(self, env):
        env['ZYPEROS_DESK_PEER'] = str(self.home.parent / 'cable')

    def open(self, *how):
        """As A on it at the home"""
        said = request(self.ctl / 'ctl.sock', '\t'.join((f'open\tpath={self.rom}', *how)))
        assert said.startswith('ok'), said
        self.wait(lambda: self.state()['game'], 'the game')
        self.runs()

    def for_two(self, yes):
        """Whether the library says that two can play its game"""
        with closing(sqlite3.connect(self.card / 'shared/.zyperos/library.db', timeout=10)) as db, db:
            db.execute("delete from games where folder='GB'")
            if yes:
                db.execute("insert into games(folder, file, players) values('GB', ?, '2')", (self.rom.name,))

    def frames(self):
        return struct.unpack_from('<I', self.told.read_bytes(), 4)[0] if self.told.exists() else 0

    def took(self):
        """The bytes that the link gave its game, so far. A copy's cartridge is new, all 0xFF"""
        if not self.told.exists():
            return 0
        return (struct.unpack_from('<H', self.told.read_bytes(), 8)[0] + self.blank) & 0xFFFF

    def has(self):
        """What its game has on the cartridge"""
        told = self.told.read_bytes()
        return told[8:8 + struct.unpack_from('<I', told)[0]]

    def links(self, n=40):
        """Transfers go on, and not one of them is bad"""
        at = self.took()
        self.wait(lambda: self.took() > at + n, 'transfers')

    def emulator(self):
        """What Diatom and its core said"""
        return next(self.home.glob('*-diatom.log')).read_text(errors='replace')

    def said(self):
        return self.log.read_text(errors='replace')

    def says(self, line, times=1):
        self.wait(lambda: self.said().count(line) >= times, line)

    def page(self, way, line, over):
        """To the page that waits for the other one: over its running game, from
        its game's own page, or with no game, from Connections"""
        if over == 'its game':
            self.open('fresh=1')
            self.tap('menu', 'Game')
            self.seek('Multiplayer')
        elif over == 'the shelf':
            self.seek(self.tag, 'right')
            self.tap('a', 'games')
            self.seek(self.rom.stem)
            self.tap('x', self.rom.stem)
            self.seek('Multiplayer')
        else:
            self.tap('menu')
            self.wait(lambda: self.state()['takes'] and self.state()['screen'] == 'Games', 'the menu')
            for tab in ('Display', 'Sound', 'Connections'):
                self.tap('r1', tab)
            self.seek('Multiplayer')
            self.tap('a', 'Multiplayer', 'Wireless')
        choose(self, None if over == 'Connections' else self.host, way, line)

    def started(self):
        """Its game started on this page: Starting stays until the game's own picture, and nothing is between them.
        A game that starts paused puts its first frame on the panel and then says PAUSED (diatom's start_paused), and
        the launcher draws that same frame. The window looks for both, so it can have the frame before the word of it"""
        def since():
            shown = self.shown.read_text().splitlines()
            return shown[len(shown) - 1 - shown[::-1].index(STARTING):]
        self.wait(lambda: since()[-1] == '(game)', "the game's picture")
        assert [s for s in since() if s != '(game)'] == [STARTING, *([] if self.blank else ['(picture)'])], (self.name, since())

    def asked(self, why=LEFT):
        """The other one's game went: this one is held, and the answer is the
        player's. It came by itself, so a button counts half a second later
        (USBPOWER_TAKES_MS). A player who leaves is no lost link"""
        self.at(why, 'Link Again')
        time.sleep(.6)

    def lost(self):
        """The link is broken: its page comes over the game, with the time that is left, and the game stands"""
        def there():
            s = self.state()
            return s['takes'] and not s['game'] and (s['screen'], s['focus']) == ('Multiplayer', ASKED) and s['front']
        left = self.wait(there, 'the lost link')
        assert re.fullmatch(ASKED + r' · [01]:\d\d', left), (self.name, left)
        at = self.frames()
        time.sleep(.3)
        assert self.frames() == at, (self.name, 'its game runs')

    def ends_waiting(self, since):
        """Two minutes after the break, with no press of anybody"""
        seconds, self.seconds = self.seconds, 150
        self.asked(ASKED)
        self.seconds = seconds
        assert 118 < time.monotonic() - since < 130, time.monotonic() - since

    def answer(self, row, why=LEFT):
        self.asked(why)
        self.seek(row)
        self.tap('a')

    def leave(self):
        """X, the question's Quit, from the row it starts on"""
        self.asked()
        self.tap('x')

    def menu(self):
        """MENU, on Continue: it opens on the row it was left at"""
        self.tap('menu', 'Game')
        self.seek('Continue', 'up')

    def quit(self):
        """MENU, and X, its Quit"""
        self.menu()
        self.tap('x')

    def shelf(self):
        self.wait(lambda: not self.state()['game'] and not self.state()['message'] and
                  self.state()['screen'] in ('systems', 'games'), 'the shelf')

    def message(self, what=''):
        """A message, which goes by itself, also while this test waits for the other one"""
        self.wait(lambda: any(l.startswith('(message)|' + what) for l in self.shown.read_text().splitlines()), f'word of it: {what}')

    def level(self):
        """A level key on a page over the game moves the level. The bar says it"""
        was = self.state()['osd']
        self.tap('voldown')
        self.wait(lambda: self.state()['osd'][0] and self.state()['osd'] != was, 'the level bar')
        return self.state()['osd'][1]

    def crossed(self, save, alone=False):
        """What the save says: how many bytes came, and that each is the one
        after the last, so none was lost, made up or taken twice. A game that
        went on with no cable reads 0xFF for each after those."""
        n, total = struct.unpack_from('<HB', save)
        came = save[AHEAD:AHEAD + n]
        assert n < ROUND, 'a run too long for the save to have all of it'
        good = next((i for i, b in enumerate(came) if b != i & 255), n)
        assert all(b == 255 for b in came[good:]) and (alone or good == n), (self.name, n, good, came[max(good - 4, 0):good + 8])
        want = bytearray(self.before)
        want[:3] = struct.pack('<HB', n, sum(came) & 255)
        want[AHEAD:AHEAD + n] = came
        assert save == want, (self.name, 'bytes that its game never wrote')
        return good

    def kept(self, alone=False):
        """The save on the card once the game ended: the game's own, whole"""
        has, save = self.has(), self.save.read_bytes()
        assert self.size == len(has) == len(save), (self.name, len(has), len(save))
        assert save == has, (self.name, 'not what its game has on the cartridge')
        return self.crossed(save, alone)

    def next_day(self):
        """Its game from the home, as ever: on its own core, from the save that
        is on the card, and what is saved then is there after it"""
        save, launched = self.save.read_bytes(), self.said().count(f'launch: GB/{self.name}.gb on ')
        self.open()
        last = self.said().split(f'launch: GB/{self.name}.gb on ')
        assert len(last) == launched + 2 and last[-1].split('\n')[0] == self.core, (self.name, 'on', last[-1][:20])
        n = struct.unpack_from('<H', save)[0]
        has = self.has()
        assert has[AHEAD:AHEAD + n] == save[AHEAD:AHEAD + n] and has[AHEAD + ROUND:] == save[AHEAD + ROUND:] and \
            self.took() >= n, (self.name, 'not from the save on its card', n, self.took())
        at = self.took()
        if self.title:
            self.tap('select')
            self.runs()
        self.tap('a')                   # it saves (tools/gblink-rom.py)
        self.wait(lambda: self.took() > at, 'the game to save')
        self.quit()
        self.shelf()
        self.kept(alone=True)
        assert struct.unpack_from('<H', self.save.read_bytes())[0] > at

    def earlier_day(self):
        """Its game played once and left: an auto state, older than all that the match writes"""
        self.open()
        self.runs()
        self.quit()
        self.shelf()
        assert [p for p in self.card.rglob(f'*{self.rom.name}*') if p not in (self.rom, self.save)], 'no state'
        self.tap('b')
        self.wait(lambda: self.state()['screen'] == 'systems', 'the home')

    def crash(self):
        """The handheld is gone: nothing of it says goodbye or writes any more"""
        broker = [int(p) for p in subprocess.run(['pgrep', '-P', str(self.launcher.pid), 'zypernet'],
                                                 capture_output=True, text=True).stdout.split()]
        gone = *broker, self.launcher.pid, self.diatom.pid
        for sig in (signal.SIGSTOP, signal.SIGKILL):
            for p in gone:
                os.kill(p, sig)
        for p in (self.launcher, self.diatom):
            p.wait()

    def card_has(self):
        return {str(p.relative_to(self.card)): p.read_bytes() for d in ('Roms', 'Saves') for p in (self.card / d).rglob('*')
                if p.is_file()}


def linked(hs, times=1):
    for h in hs:
        h.says('linked: with', times)
        h.wait(lambda: h.state()['game'], 'the game again')


def pick(guest, line):
    """The host by its name: the last press on either side"""
    guest.at('Wireless', 'Choose the handheld to join')
    assert guest.state()['line'] == line, guest.state()['line']
    guest.shot('link-list')
    guest.tap('a')


def met_in_parts(host, guest, wire, lines):
    """The connection cut in the meeting, at its start, after the guest's first
    word and before its last: the guest is told, and the host waits on"""
    for wire.left in MEETING:
        wire.lost.clear()
        pick(guest, lines[2])
        assert wire.lost.wait(20), 'a meeting of less'
        guest.at('Multiplayer', words('multiplayer.failed'))
        assert guest.state()['line'] == words('multiplayer.temporary')
        guest.tap('b', 'Game', 'Multiplayer')
        host.at('Multiplayer', WAITS)
        choose(guest, False, 'Wireless', lines[1])


def same(good):
    """Each game had what the other one sent: as many bytes, but for the last
    transfer, which one of them may not have had yet"""
    assert abs(good[0] - good[1]) <= 1 and min(good) > 60, good


def quit_menu(host, guest, wire):
    """MENU on each holds the other one. Quit in the menu, and Keep Playing on the other one"""
    for a, b in ((host, guest), (guest, host)):
        b.links()
        a.menu()
        b.at('Multiplayer', words('link.held_line'))
        at = [h.frames() for h in (a, b)]
        a.shot('link-menu')
        b.shot('link-held')
        assert a.level() == b.level() == 7 - (a is guest), 'a level key that was not heard'
        assert [h.frames() for h in (a, b)] == at, 'a game ran under a menu'
        a.tap('a')
        for h in (a, b):
            h.runs()
            h.links()
    host.quit()
    host.shelf()
    guest.asked()
    guest.shot('link-asked')
    guest.level()
    good = [host.kept(), None]
    guest.answer('Keep Playing')
    guest.runs(200)
    guest.quit()
    guest.shelf()
    good[1] = guest.kept(alone=True)
    same(good)


def waiting(host, guest):
    """The host's game has clocked a transfer, and the guest's is at its title"""
    host.at('Multiplayer', words('multiplayer.link_wait'))
    at = host.frames()
    guest.runs()
    assert host.frames() == at, 'a frame of a game that waits'


def title(host, guest, wire):
    """The other one's game at its title: this one waits with its keys heard, and goes on as that one listens"""
    waiting(host, guest)
    host.shot('link-waits')
    assert host.level() == 7, 'a level key that was not heard'
    host.menu()
    host.tap('a')
    waiting(host, guest)
    assert host.took() == guest.took() == 0, 'a byte of nobody'
    guest.tap('select')
    for h in (host, guest):
        h.links()
    host.quit()
    host.shelf()
    guest.leave()
    guest.shelf()
    same([host.kept(), guest.kept()])


def title_left(host, guest, wire):
    """And its player has enough of it: X, and the other one is asked"""
    waiting(host, guest)
    host.tap('x')
    host.shelf()
    guest.leave()
    guest.shelf()
    assert host.kept() == guest.kept() == 0


def goes_on(hs):
    """By itself, each from where it was"""
    for h in hs:
        h.wait(lambda: h.state()['game'], 'the game again')
        h.links()


def cable_out(host, guest, wire):
    """The link gone and back with no press, for a moment in a transfer, for longer, and under a menu. X on the one that is held"""
    hs, plug = (host, guest), wire if guest.way == 'Wireless' else Plug()
    for _ in range(2):
        shown, t = [len(h.shown.read_text().splitlines()) for h in hs], time.monotonic()
        if plug is wire:
            wire.cut(host, guest)
        else:
            plug.out(host)
            time.sleep(.4)
            plug.back(host)
        goes_on(hs)
        for h, n in zip(hs, shown):     # a slow computer can take it for a longer one
            assert not h.shown.read_text().splitlines()[n:] or time.monotonic() - t > 2, (h.name, 'a page for a moment')
    plug.out(host)
    for h in hs:
        h.lost()
    host.shot('link-lost')
    assert host.level() == 7, 'a level key that was not heard'
    time.sleep(4)
    plug.back(host)
    goes_on(hs)
    # The guest's menu is open all the while: no page comes over it, and the host hears of it again
    guest.menu()
    host.at('Multiplayer', words('link.held_line'))
    plug.out(host)
    host.lost()
    guest.at('Game', 'Continue')
    plug.back(host)
    host.at('Multiplayer', words('link.held_line'))
    guest.tap('a')
    goes_on(hs)
    guest.menu()
    host.at('Multiplayer', words('link.held_line'))
    time.sleep(.6)
    host.tap('x')
    host.shelf()
    good = [host.kept(), None]
    guest.tap('a')
    guest.leave()
    guest.shelf()
    good[1] = guest.kept()
    same(good)


def never(host, guest, wire):
    """Out of range for more than two minutes, and then back: each player is asked, and Link Again on both links them"""
    hs = host, guest
    t = time.monotonic()
    wire.out(host)
    for h in hs:
        h.lost()
    for h in hs:
        h.ends_waiting(t)
    wire.back(host)
    for h in hs:
        h.answer('Link Again', ASKED)
    linked(hs, 2)
    for h in hs:
        h.links()
    host.quit()
    host.shelf()
    guest.leave()
    guest.shelf()
    same([host.kept(), guest.kept()])


def crash(host, guest, wire):
    """The other handheld is gone in the middle of it, and does not come back: its card has a save that its game had"""
    host.links(200)
    t = time.monotonic()
    guest.crash()
    at = guest.took()
    host.lost()
    host.ends_waiting(t)
    host.answer('Keep Playing', ASKED)
    host.runs(200)
    host.quit()
    host.shelf()
    host.kept(alone=True)
    was = guest.crossed(guest.save.read_bytes())
    print(f'    the crashed one: its card has {was} of the {at} bytes its game had')
    assert was > 60, 'the match was not in its save'
    guest.start()


def copy_goes(host, guest, wire):
    """Quit while the guest plays a copy: nothing of it stays, and nothing of its own is another"""
    game = host.rom.read_bytes()

    def copies():
        return [p for p in Path('/tmp').glob('zypernet*/*') if p.is_file() and p.read_bytes() == game]
    assert len(copies()) == 1, copies()
    guest.links(100)
    host.quit()
    host.shelf()
    # The copy is for the match, which is over: no question
    guest.message(LEFT.rstrip('.'))       # a toast's title, with no full stop
    guest.shelf()
    same([host.kept(), host.took()])
    assert not copies(), copies()


def emulator_gone(host, guest, wire):
    """Diatom ends by itself on one: its launcher ends the link, and the other game is held"""
    host.diatom.kill()
    guest.leave()
    guest.shelf()
    guest.kept()
    host.message()
    host.shelf()
    host.crossed(host.save.read_bytes())
    host.crash()                    # the launcher starts another one on a handheld; here it is this test's
    host.start()


def power(host, guest, wire):
    """POWER in a linked game: off, as from any game"""
    host.tap('power')
    assert host.launcher.wait(timeout=host.seconds) is not None
    host.diatom.terminate()
    host.diatom.wait()
    guest.leave()
    guest.shelf()
    same([host.kept(), guest.kept()])


OWN, AGAIN, EITHER, COPY = (f'multiplayer.{k}' for k in ('own_saves', 'own_again', 'either', 'own_copy'))
# The two handhelds, each one's own core, where each comes from, whose game the
# guest has, the way, and how it ends; the line on the host's page, on the
# guest's and on its list
CASES = dict(
    quits=(('pixel2', 'r36s'), ('gambatte', 'gambatte'), ('its game', 'its game'), 'own', 'Wireless', quit_menu, (OWN, OWN, OWN)),
    waits=(('pixel2', 'r36s'), ('gambatte', 'gambatte'), ('its game', 'its game'), 'title', 'Wireless', title, (OWN, OWN, OWN)),
    left=(('r36s', 'pixel2'), ('gambatte', 'gambatte'), ('the shelf', 'its game'), 'title', 'USB Cable', title_left, (OWN, OWN, None)),
    cut=(('r36s', 'pixel2'), ('mgba', 'mgba'), ('its game', 'the shelf'), 'own', 'Wireless', cable_out, (AGAIN, AGAIN, AGAIN)),
    cable=(('brick', 'pixel2'), ('gambatte', 'mgba'), ('its game', 'the shelf'), 'own', 'USB Cable', cable_out, (OWN, AGAIN, None)),
    never=(('pixel2', 'r36s'), ('mgba', 'gambatte'), ('its game', 'the shelf'), 'own', 'Wireless', never, (AGAIN, OWN, OWN)),
    crash=(('pixel2', 'brick'), ('mgba', 'gambatte'), ('the shelf', 'Connections'), 'same', 'USB Cable', crash, (AGAIN, EITHER, None)),
    copy=(('r36s', 'r36s'), ('gambatte', 'mgba'), ('its game', 'Connections'), 'other', 'Wireless', copy_goes, (OWN, EITHER, COPY)),
    power=(('r36s', 'pixel2'), ('gambatte', 'mgba'), ('the shelf', 'its game'), 'own', 'USB Cable', power, (OWN, AGAIN, None)),
    emulator=(('brick', 'pixel2'), ('gambatte', 'gambatte'), ('the shelf', 'its game'), 'own', 'USB Cable', emulator_gone, (OWN, OWN, None)))


def one_link(tmp, devices, cores, places, has, way, end, lines):
    number, other = port(), port()
    sizes = (0x2000, 0x8000) if has != 'same' else (0x8000, 0x8000)
    wire = Wire(number, other)
    (tmp / 'cable').touch()
    lines = [words(l) if l else None for l in lines]
    hs = []
    # An edition of its own for each case: a copy of it is told from every other one
    games = [rom.rom(f'{name}{number}'.encode(), size) for name, size in zip(('HOST', 'GUEST'), sizes)]
    if has == 'same':
        games[1] = games[0]
    if has == 'title':
        games[1] = rom.rom(f'GUEST{number}'.encode(), sizes[1], title_screen=True)
    try:
        for i, name in enumerate(('Host', 'Guest')):
            hs.append(End(tmp, devices[i], name, (number, other)[i], cores[i], games[i], sizes[i], wifi=False))
        host, guest = hs
        host.way = guest.way = way
        guest.title = has == 'title'
        for h in hs:
            if h.game:
                h.earlier_day()
        mine = guest.card_has()
        host.page(way, lines[0], places[0])
        guest.page(way, lines[1], places[1])
        if end is quit_menu:
            met_in_parts(host, guest, wire, lines)
        # Two can play each game, and a linked one does not say so (A friend can play)
        for h in hs:
            h.for_two(True)
        hints = [h.state()['multiplayer_hints'] for h in hs]
        if lines[2]:
            pick(guest, lines[2])
        guest.blank = has == 'other'
        linked(hs)
        for h in hs:
            assert h.took() == 0 and h.save.read_bytes() == h.before, 'the meeting changed a save'
        for h, core, place in zip(hs, cores, places):
            if core == 'mgba' or place != 'its game':
                h.started()
            else:       # as it was, with what the player did in it since its last save
                assert h.said().count(f'launch: GB/{h.name}.gb on ') == 2, (h.name, 'started again')
        host.tap('start')
        for h in hs if not guest.title else ():
            h.links()
        assert hints == [h.state()['multiplayer_hints'] for h in hs], 'a linked game suggests Multiplayer'
        for h in hs:
            h.for_two(False)
        end(*hs, wire)
        for h in hs:
            if h.launcher.poll() is None:
                assert not networks(h), (h.name, 'still on', networks(h))
        if has == 'other':
            now = guest.card_has()
            assert now == mine, [p for p in now.keys() | mine.keys() if now.get(p) != mine.get(p)]
        for h in hs:
            if h.launcher.poll() is None and h.diatom.poll() is None:
                h.next_day()
    except BaseException:
        for h in hs:
            lines = [l for l in h.said().splitlines() if re.match('link|zypernet|multiplayer|launch|corestate|resumesave|ctl', l)]
            print(f'--- {h.name} ({h.device}), shown {h.shown.read_text().splitlines()[-12:] if h.shown.exists() else []}',
                  *lines[-25:], *[l for l in h.emulator().splitlines() if re.search('[Ll]ink|save|error', l)][-25:],
                  sep='\n', file=sys.stderr)
        raise
    finally:
        for h in hs:
            h.close()


def main():
    args = sys.argv[1:]
    if args and args[0] not in CASES:
        Handheld.shot.__globals__['pictures'] = Path(args.pop(0)).resolve()
    wanted = args or list(CASES)
    failed = 0
    with ThreadPoolExecutor(2) as pool, tempfile.TemporaryDirectory(prefix='zl-') as scratch:
        jobs = []
        for i, name in enumerate(wanted):
            tmp = Path(scratch).resolve() / str(i)     # the program takes a game by its real path
            tmp.mkdir()
            jobs.append((CASES[name], pool.submit(one_link, tmp, *CASES[name])))
        for (devices, cores, places, has, way, end, _), job in jobs:
            error = job.exception()
            what = ' and '.join(f'{d} from {p} on {c}' for d, c, p in zip(devices, cores, places))
            print(f'link desk: {what}, {way}, {end.__doc__.replace(":", ".").split(".")[0]}: '
                  f'{"FAILED, " + repr(error) if error else "passed"}', flush=True)
            failed += bool(error)
    sys.exit(failed > 0)


if __name__ == '__main__':
    assert os.environ.get('GBLINK_CORE'), __doc__
    main()
