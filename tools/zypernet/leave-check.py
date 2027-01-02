#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A player who leaves a match, and a link that breaks: the other handheld can
tell one from the other. Two of ZyperNet's real programs, in each kind of match:
two pads, a DS's radio, and two Game Boys over the air and on the cable.

Between the two is a wire on which each word takes a while, and which goes away
as the program of the one who leaves is over, as the launcher then stops its
network or lets the cable go. The word is there before that, whatever ends the
match: the game, the launcher's signal or the launcher's own end. One that dies,
or a wire that goes first, says nothing, and nobody is told that a player left.

Usage: leave-check.py zypernet"""
from concurrent.futures import ThreadPoolExecutor
import contextlib
from pathlib import Path
import queue
import random
import runpy
import select
import socket
import sys
import tempfile
import threading
import time
import traceback

linked = runpy.run_path(str(Path(__file__).with_name('linked-check.py')))
End, HERE, RED, BLUE = (linked[k] for k in ('End', 'HERE', 'RED', 'BLUE'))
LATE = .1           # a word's time on the wire, each way
GAMES = {
    'NES': ('fceumm_libretro.so', 'game.nes', b'NES\x1a' + bytes(range(256)) * 96),
    'N64': ('parallel_n64_libretro.so', 'game.z64', b'\x80\x37\x12\x40' + bytes(range(256)) * 128),
    'NDS': ('dsperate_zypernet_libretro.so', 'game.nds', bytes(range(256)) * 64),
    'GB': ('gambatte_libretro.so', 'game.gb', RED),
}


PORTS = iter(random.sample(range(20000, 32000), 12000))
STARTS = threading.Lock()       # a program that starts has each socket of this one until its exec


def port():
    """Free for a program's two sockets, below those that a system gives out, and no other case's"""
    for number in PORTS:
        with STARTS, socket.socket() as tcp, socket.socket(type=socket.SOCK_DGRAM) as udp, contextlib.suppress(OSError):
            tcp.bind((HERE, number))
            udp.bind((HERE, number))
            return number


class Wire:
    def __init__(self, to):
        self.to, self.gone, self.ends, self.port = to, threading.Event(), [], port()
        self.door = socket.create_server((HERE, self.port))
        threading.Thread(target=self.connects, daemon=True).start()
        # The guest's question, before there is a connection
        self.asks, self.out = (socket.socket(type=socket.SOCK_DGRAM) for _ in range(2))
        self.asks.bind((HERE, self.port))
        self.out.bind((HERE, 0))
        threading.Thread(target=self.answers, daemon=True).start()

    def connects(self):
        with contextlib.suppress(OSError):
            while True:
                guest = self.door.accept()[0]
                host = socket.create_connection((HERE, self.to))
                self.ends += guest, host
                for a, b in ((guest, host), (host, guest)):
                    a.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                    way = queue.SimpleQueue()
                    threading.Thread(target=self.takes, args=(a, way), daemon=True).start()
                    threading.Thread(target=self.brings, args=(way, b), daemon=True).start()

    def takes(self, a, way):
        data = b'-'
        while data:
            try:
                data = a.recv(65536)
            except OSError:
                data = b''
            way.put((time.monotonic() + LATE, data))

    def brings(self, way, b):
        while True:
            at, data = way.get()
            time.sleep(max(0, at - time.monotonic()))
            if self.gone.is_set():
                return              # open and silent: nobody is told that the way is gone
            try:
                b.sendall(data) if data else b.shutdown(socket.SHUT_WR)
            except OSError:
                return
            if not data:
                return

    def answers(self):
        guest = None
        with contextlib.suppress(OSError, ValueError):
            while True:
                for s in select.select([self.asks, self.out], [], [])[0]:
                    data, at = s.recvfrom(2048)
                    if s is self.asks:
                        guest = at
                        self.out.sendto(data, (HERE, self.to))
                    elif guest:
                        self.asks.sendto(data, guest)

    def close(self):
        self.gone.set()
        for s in (self.door, self.asks, self.out, *self.ends):
            with contextlib.suppress(OSError):
                s.shutdown(socket.SHUT_RDWR)
            s.close()


class Game:
    """What a game says to the other one, again and again. `over` when its end of it is"""
    def __init__(self, end, kind, seat):
        self.end, self.seat, self.stop, self.over = end, seat, threading.Event(), None
        if kind == 'GB':
            self.s, self.word = end.wire, b'\x01\x81'
        else:
            self.s = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET if kind == 'NDS' else socket.SOCK_STREAM)
            self.s.connect(str(end.dir / 'play.sock'))
            self.word = b'DS' + bytes([3, 1, seat, 255, 37, 0]) + bytes(8 + 40) if kind == 'NDS' else bytes(24)
        self.s.settimeout(.01)
        self.heard = 0
        self.job = threading.Thread(target=self.plays, daemon=True)
        self.job.start()

    def plays(self):
        while not self.stop.is_set():
            try:
                self.s.sendall(self.word)
                data = self.s.recv(4096)
                if not data:
                    break
                self.heard += len(data)
            except TimeoutError:
                pass
            except OSError:
                break
            time.sleep(.004)
        self.over = time.monotonic()

    def lets_go(self):
        self.stop.set()
        self.job.join()
        with contextlib.suppress(OSError):
            self.s.shutdown(socket.SHUT_RDWR)
        self.s.close()


@contextlib.contextmanager
def match(kind, direct):
    with tempfile.TemporaryDirectory(prefix='zv-') as tmp:
        root, number = Path(tmp).resolve(), port()
        core, name, raw = GAMES[kind]
        rom = root / name
        rom.write_bytes(raw)
        (root / core).write_bytes(b'core')
        mine = root / 'mine.gb'
        mine.write_bytes(BLUE)
        wire, ends, games = Wire(number), [], []

        def begin(*args):
            with STARTS:
                ends.append(End(*args))
        try:
            begin(root / 'host', '--host', '--bind', HERE, '--port', number, '--name', 'Pixel 2 7F2A', '--label', 'Red',
                  '--system', kind, '--rom', rom, '--core', root / core, *(('--direct', 1) if direct else ()))
            begin(root / 'guest', '--join', '--bind', HERE, '--peer', HERE, '--port', wire.port, '--name', 'Brick 0C11',
                  '--cores', root, '--system', kind, '--rom', mine if kind == 'GB' else rom, '--label', 'Blue')
            for e in ends:
                while not (line := e.line()).startswith('READY '):
                    assert line.startswith(('PEER ', 'OWN ', 'COPY ', 'COPIED ')), line
            for e in ends if kind == 'GB' else ():
                e.up()
            for e in ends if kind == 'GB' else ():
                e.says('LINKED')
            games += [Game(e, kind, seat) for seat, e in enumerate(ends)]
            until = time.monotonic() + 10
            while not all(g.heard > 100 for g in games):
                assert time.monotonic() < until and not any(g.over for g in games), 'the match did not begin'
                time.sleep(.01)
            yield wire, ends, games
        finally:
            for g in games:
                g.lets_go()
            wire.close()
            for e in ends:
                e.end()


def said(e, seconds):
    """Its launcher's next line, '' for none in that time and None for the program's end"""
    try:
        line = e.line(seconds)
        return e.line(seconds) if line == 'BACK' else line      # the match began
    except TimeoutError:
        return ''


def quits(e, g):
    """The game is over first, as with Quit, and its launcher ends ZyperNet once it is"""
    g.lets_go()
    e.p.terminate()


def signal(e, g):
    """The launcher ends ZyperNet, its game still there"""
    e.p.terminate()


def launcher(e, g):
    """The launcher itself is gone"""
    e.s.close()


def leaves(kind, direct, who, how):
    with match(kind, direct) as (wire, ends, games):
        goes, stays = ends[who], ends[1 - who]
        t = time.monotonic()
        how(goes, games[who])
        goes.p.wait(timeout=.9)         # the launcher kills it after a second
        wire.gone.set()
        word = said(stays, 3)
        if kind in HOLDS and word == 'AWAY 120':    # this computer was busy for longer than the wire's own delay
            word = said(stays, 3)
        assert word == 'LEFT', f'no word that the player left: {word!r}'
        took = time.monotonic() - t
        assert took < .9, took
        if how is not launcher and not direct:
            words = []
            while (word := said(goes, 1)) is not None:
                words.append(word)
            assert 'LEFT' not in words, 'the one that left says that of the other one'
        stays.p.wait(timeout=3)
        games[1 - who].job.join(1)
        assert games[1 - who].over, 'its game goes on'


def dies(kind, direct, who):
    """No word of a player: the program is killed, the connection ends under it. That is a link that
    broke, and a match that holds for one waits"""
    with match(kind, direct) as (_, ends, games):
        ends[who].p.kill()
        word, other = said(ends[1 - who], 3), games[1 - who]
        other.job.join(1)
        if kind in HOLDS:
            assert word == 'AWAY 120' and not other.over, word
        else:
            assert word in ('ERROR connection', None) and other.over, word


def breaks(kind, direct, who):
    """And none through a wire that went first: who leaves then is not waited for, and the other one is not told"""
    with match(kind, direct) as (wire, ends, games):
        wire.gone.set()
        quits(ends[who], games[who])
        ends[who].p.wait(timeout=.9)
        words = [said(ends[1 - who], 2) for _ in range(2)]
        assert 'LEFT' not in words, 'a word that nobody said'
        assert kind not in HOLDS or words == ['AWAY 120', ''], words


HOLDS = {'NES', 'N64', 'NDS'}
CASES = {}
for kind, direct, name in (('NES', False, 'NES'), ('N64', False, 'N64'), ('NDS', False, 'DS'), ('GB', False, 'two Game Boys, Wireless'),
                           ('GB', True, 'two Game Boys, USB Cable')):
    if kind == 'NDS' and sys.platform != 'linux':
        continue                # its broker's own end at the game has no SOCK_SEQPACKET on macOS
    for n, who in enumerate(('host', 'guest')):
        for how, words in ((quits, 'quits'), (signal, 'is told to go'), (launcher, 'is left alone')):
            CASES[f'{name}, the {who} {words}'] = leaves, kind, direct, n, how
        CASES[f'{name}, the {who} dies'] = dies, kind, direct, n
        CASES[f'{name}, the {who} quits with the link away'] = breaks, kind, direct, n


def main():
    failed = 0
    with ThreadPoolExecutor(8) as pool:
        jobs = {c: pool.submit(*CASES[c]) for c in CASES}
        for c, job in jobs.items():
            if error := job.exception():
                failed += 1
                print(f'who leaves: {c}: FAILED, {error!r}', flush=True)
                if not isinstance(error, AssertionError):
                    traceback.print_exception(error)
    print(f'who leaves a match, and a link that breaks: {len(CASES) - failed} of {len(CASES)} passed'
          + ('' if sys.platform == 'linux' else '; skipped: a DS match, needs Linux packet sockets'))
    sys.exit(failed > 0)


if __name__ == '__main__':
    main()
