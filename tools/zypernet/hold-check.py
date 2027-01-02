#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A match whose link breaks and comes back: two of ZyperNet's real programs on
loopback, each with a player that has no emulator (hold-play.c), and between
them a wire that this check cuts.

The wire goes at a frame that nobody chose, for 50 ms, 1 s, 6 s and 60 s, in each
kind of match: its bytes are lost, and nothing on it answers until it is back, as
with a plug out of its port. Or it only stands still, as a radio that fades. Or
it goes in the middle of a message. The match goes on by itself, once, when the
link is steady, no pad is lost or comes twice, and after another minute of play
the two have the same sum. One that is not the other player never gets its seat,
on either side, and the player who has it still comes back. Who quits with the
link there is heard at once; who quits without it ends nobody's wait, which has
an end of its own after two minutes.

With "air" before the cases, on Linux with iproute2: the same programs in two
network namespaces (air.py), the network between them out of range and back, and
one that loses packets, 1, 5 and 20 of a hundred.

Usage: hold-check.py zypernet hold-play [air] [CASE...]"""
from concurrent.futures import ThreadPoolExecutor
import contextlib
import os
from pathlib import Path
import random
import secrets
import select
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback

sys.path.insert(0, str(Path(__file__).parent))
import air
from wire import HERE, STARTS, Wire, port

BIN, PLAY = (Path(a).resolve() for a in sys.argv[1:3])
N64 = b'\x80\x37\x12\x40' + bytes(range(256)) * 128
GAMES = {
    'NES': ('fceumm_libretro.so', 'game.nes', b'NES\x1a' + bytes(range(256)) * 96),
    'SFC': ('snes9x2010_libretro.so', 'game.sfc', bytes(range(256)) * 512),
    'GBA': ('mgba_zypernet_libretro.so', 'game.gba', bytes(range(256)) * 4096),
    'N64': ('parallel_n64_libretro.so', 'game.z64', N64),
    'NDS': ('dsperate_zypernet_libretro.so', 'game.nds', bytes(range(256)) * 64),
    'GB': ('gambatte_libretro.so', 'game.gb', bytes(range(256)) * 128),
    'GB, USB Cable': ('gambatte_libretro.so', 'game.gb', bytes(range(256)) * 128),
}
# Its broker's own end at the game has no SOCK_SEQPACKET on macOS
KINDS = [k for k in GAMES if k != 'NDS' or sys.platform == 'linux']
MINUTE = 3600
WEAK_S = 20


class Program:
    """One of the two handhelds' ZyperNet, or a player of it: what it says, line by line"""
    def __init__(self, *args):
        with STARTS:
            self.s, theirs = socket.socketpair()
            self.p = subprocess.Popen([*map(str, args)], stdin=theirs, stdout=theirs)
            theirs.close()
        self.lines, self.more = [], threading.Condition()
        self.cable = self.game = self.launcher = None
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        buf = b''
        while True:
            data, fds = b'', ()
            with contextlib.suppress(OSError):
                data, fds, *_ = socket.recv_fds(self.s, 65536, 4)
            for fd in fds:
                self.linked(fd)
            *lines, buf = (buf + data).split(b'\n')
            with self.more:
                self.lines += [(time.monotonic(), line.decode()) for line in lines] + ([] if data else [(time.monotonic(), None)])
                self.more.notify_all()
            if not data:
                break
        if self.game:
            with contextlib.suppress(OSError):
                self.game.tell('OVER')
        if self.launcher:
            self.launcher.hang_up()

    def linked(self, fd=None):
        """A Game Boy's cable: each end of it goes to the game, and this one keeps the last, as a launcher does"""
        with self.more:
            if fd is not None:
                if self.cable is not None:
                    os.close(self.cable)
                self.cable = fd
            if self.game and self.cable is not None:
                with contextlib.suppress(OSError):
                    socket.send_fds(self.game.s, [b'END\n'], [self.cable])

    def says(self, want, seconds=20):
        """The next line that starts so, and when: what comes before it is not for the test"""
        end = time.monotonic() + seconds
        with self.more:
            while True:
                while self.lines:
                    at, line = self.lines.pop(0)
                    if line is None:
                        raise AssertionError(f'ended, and no {want}')
                    if line.startswith(want):
                        return line, at
                    assert line.startswith(('AT ', 'COPY', 'COPIED', 'AWAY', 'BACK', 'OWN', 'LINKED')), f'{line}, and not {want}'
                assert self.more.wait(end - time.monotonic()), f'no {want} in {seconds} s'

    def quiet(self, seconds, *but):
        """Nothing else said, and not ended"""
        time.sleep(seconds)
        with self.more:
            said = [line for _, line in self.lines if line is None or not line.startswith(but)]
        assert not said, said

    def tell(self, line):
        self.s.sendall(line.encode() + b'\n')

    def end(self):
        self.hang_up()
        with contextlib.suppress(subprocess.TimeoutExpired):
            self.p.wait(timeout=2)
        self.p.kill()
        self.p.wait()
        self.reader.join()
        self.s.close()
        if self.cable is not None:
            os.close(self.cable)

    def hang_up(self):
        """Its launcher is gone, or its player's own"""
        with contextlib.suppress(OSError):
            self.s.shutdown(socket.SHUT_WR)


class Match:
    """On loopback with a Wire between the two, or each in its own space of `air`"""
    def __init__(self, kind, tmp, air=None):
        root, system = Path(tmp).resolve(), kind.split(',')[0]
        # Two Game Boys on a cable have a connection of their own, past the wire
        self.past = kind.endswith('USB Cable') and not air
        core, game, raw = GAMES[kind]
        rom = root / game
        rom.write_bytes(raw)
        (root / core).write_bytes(b'core')
        self.at, self.dirs = port(), [root / 'h', root / 'g']
        self.wire, self.ends, self.players = None if air else Wire(self.at), [], []
        space, own = (air.space, air.own) if air else (((), ()), (HERE, HERE))
        for seat, (d, args) in enumerate(zip(self.dirs, (
                ('--host', '--port', self.at, '--name', 'Pixel 2 7F2A', '--core', root / core,
                 *(('--direct', 1) if kind.endswith('USB Cable') else ())),
                ('--join', '--port', self.at if air else self.wire.port, '--name', 'Brick 0C11', '--peer', own[0], '--cores', root)))):
            d.mkdir(mode=0o700)
            self.ends.append(Program(*space[seat], BIN, *args, '--bind', own[seat], '--dir', d, '--system', system, '--rom', rom,
                                     *(('--label', 'Red') if system == 'GB' else ())))
            self.ends[-1].says('WAIT')
        for e in self.ends:
            e.says('PEER')
        for e in self.ends:
            e.says('READY')
        for seat, d in enumerate(self.dirs):
            self.players.append(Program(PLAY, '-' if system == 'GB' else d / 'play.sock', system, seat,
                                        *([] if system in ('NDS', 'GB') else [d / game])))
        for e, p in zip(self.ends, self.players) if system == 'GB' else ():
            e.game, p.launcher = p, e
            e.linked()
            e.tell('UP')
        for e in self.ends:
            e.says('BACK')          # it began
        self.frame(random.randrange(60, 600))

    def frame(self, n):
        """Both past that frame: one that they say from here on"""
        for p in self.players:
            with p.more:
                p.lines = [(at, line) for at, line in p.lines if not line or not line.startswith('AT ')]
        for p in self.players:
            line = p.says('AT')[0]
            while int(line[3:]) < n:
                line = p.says('AT')[0]
        return int(line[3:])

    def holds(self):
        """No frame runs without the other one's pad"""
        if self.past:
            return
        time.sleep(.3)
        for p in self.players:
            with p.more:
                p.lines.clear()
        for p in self.players:
            p.quiet(.2)

    def said(self, who):
        """What that one's launcher heard of the link since it was asked last"""
        e = self.ends[who]
        with e.more:
            lines = [line for _, line in e.lines if line != 'LINKED']
            e.lines.clear()
        return lines

    def minute(self, times=None):
        """Another minute of play, then the same console on both, which stood still `times` times"""
        for e in self.ends if self.past else ():
            with e.more:        # these games' frames do not say that the link is back
                assert e.more.wait_for(lambda: [line for _, line in e.lines if line != 'LINKED'][-1:] != ['AWAY 120'], 20), \
                    'it did not come back'
        now = self.frame(0)
        for who in 0, 1:
            said = self.said(who)
            assert said[::-1] == (['BACK', 'AWAY 120'] * len(said))[:len(said)], said
            assert times is None or said.count('BACK') == times, said
        for p in self.players:
            p.tell(f'STOP {now + MINUTE + 600}')
        sums = [p.says('SUM')[0] for p in self.players]
        assert sums[0] == sums[1], sums

    def close(self):
        for p in (*self.players, *self.ends):
            p.end()
        if self.wire:
            self.wire.still.set()
            if self.wire.up:
                self.wire.cut()


@contextlib.contextmanager
def match(kind, air=None):
    with tempfile.TemporaryDirectory(prefix='zh-') as tmp:
        m = Match(kind, tmp, air)
        try:
            yield m
        finally:
            m.close()


def gone(kind, seconds):
    """The plug out, and in again"""
    with match(kind) as m:
        m.wire.cut()
        if seconds > .5:
            m.holds()
        time.sleep(seconds)
        m.wire.mend()
        m.minute()


def twice(kind):
    """And out again at once, as with a plug that moves"""
    with match(kind) as m:
        for _ in range(4):
            m.wire.cut()
            time.sleep(random.random())
            m.wire.mend()
            time.sleep(random.random() * 2)
        m.minute()


def touches(kind):
    """A plug that only touches, for less than four answers each time: the two stand still
    all the while, and go on once as it is in"""
    with match(kind) as m:
        m.wire.cut()
        m.holds()
        before = m.wire.made
        for _ in range(8):
            m.wire.mend()
            time.sleep(.05 + random.random() * .6)
            m.wire.cut()
            time.sleep(random.random() * .3)
        assert m.wire.made > before, 'it never touched'
        for p in m.players:
            p.quiet(0)
        m.holds()
        m.wire.mend()
        m.minute(1)


def never(kind):
    """Nobody comes back: both end, after as long as the launcher was told, and say that no player left"""
    with match(kind) as m:
        t = time.monotonic()
        m.wire.cut()
        for e, p in zip(m.ends, m.players):
            line, at = e.says('AWAY', 3)
            _, over = e.says('ERROR connection', 130)
            assert abs(over - at - int(line.split()[1])) < 1.5, (line, over - at)
            p.says('GONE', 3)
            e.p.wait(timeout=3)
        assert time.monotonic() - t > 119


def range_(kind, seconds, air):
    """Out of range, with no interface that says so, and back"""
    with match(kind, air) as m:
        air.cut()
        if seconds > 1:
            m.holds()
        time.sleep(seconds)
        air.mend()
        m.minute()


def adapter(kind, who, seconds, air):
    """One's Wi-Fi adapter out and in again. Its interface and its address go and come new, and with the
    host's the network for the other one too: each launcher says what it has"""
    with match(kind, air) as m:
        air.unplug(who)
        for e in m.ends:
            e.tell('WAY')
        m.holds()
        time.sleep(seconds)
        air.plug(who)
        m.ends[0].tell(f'WAY {air.own[0]} -')
        m.ends[1].tell(f'WAY {air.own[1]} {air.own[0]}')
        m.minute(1)


def weak(kind, percent, air):
    """A radio at its edge loses packets and never goes. The match is as slow as
    that makes it, held when nothing comes for a while, and never over; then a
    minute of play has the same sum"""
    with match(kind, air) as m:
        m.said(0), m.said(1)
        before = m.frame(0)
        air.loses(percent)
        try:
            time.sleep(WEAK_S)
            said = m.said(0), m.said(1)
        finally:
            air.loses(0)
        print(f'match holds: {kind}, {percent} of 100 packets lost for {WEAK_S} s: {m.frame(0) - before} frames, '
              f'held {said[0].count("AWAY 120")} and {said[1].count("AWAY 120")} times', flush=True)
        assert {*said[0], *said[1]} <= {'AWAY 120', 'BACK'}, said
        m.minute()


def still(kind, seconds):
    """Nothing lost, and nothing came for so long"""
    with match(kind) as m:
        m.wire.still.clear()
        time.sleep(seconds)
        m.wire.still.set()
        m.minute()


def torn(kind):
    """In the middle of a message: half of it came"""
    with match(kind) as m:
        m.wire.half = True
        end = time.monotonic() + 5
        while m.wire.up:
            assert time.monotonic() < end, 'no message to cut'
            time.sleep(.001)
        time.sleep(1)
        m.wire.mend()
        m.minute()


def told(kind):
    """The launcher says it: the way is gone, and here it is again. Before the two would miss a word"""
    with match(kind) as m:
        for e in m.ends:
            e.tell('WAY')
        for e in m.ends:
            e.says('AWAY', .5)
        m.holds()
        for e in m.ends:
            e.tell(f'WAY {HERE} {HERE}')
        for e in m.ends:
            e.says('BACK', 3)
        m.minute()


def tls(s, server=False):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER if server else ssl.PROTOCOL_TLS_CLIENT)
    if server:
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1', '-subj', '/CN=ZyperNet',
                            '-out', f'{tmp}/c', '-keyout', f'{tmp}/k'], check=True, capture_output=True)
            c.load_cert_chain(f'{tmp}/c', f'{tmp}/k')
    else:
        c.check_hostname, c.verify_mode = False, ssl.CERT_NONE
    return c.wrap_socket(s, server_side=server)


def comes(at, word=None):
    """A connection of somebody else's. A host with a full door turns one away, who knocks again."""
    end = time.monotonic() + 8
    while True:
        try:
            s = socket.create_connection((HERE, at))
            if word is not None:
                s = tls(s)
                s.settimeout(8)
                s.sendall(word)
            return s
        except OSError:
            assert time.monotonic() < end, 'the host hears nobody'
            time.sleep(.02)


def stranger(kind):
    """While the guest is away others come to the host: they say nothing, a
    word of another protocol, one of a guest that is new, or a wrong proof. Each
    is let go, all at once take no turn from the guest, and none is its seat's."""
    with match(kind) as m:
        m.wire.cut()
        m.ends[0].says('AWAY', 5)
        others = [comes(m.at) for _ in range(6)]
        others += [comes(m.at, word) for word in (b'ZNB5' + bytes(89), bytes(36), secrets.token_bytes(36), b'')]
        with tempfile.TemporaryDirectory(prefix='zh-') as tmp:
            new = Program(BIN, '--join', '--bind', HERE, '--peer', HERE, '--port', m.at, '--dir', Path(tmp).resolve(),
                          '--name', 'Third', '--cores', tmp)
            try:
                new.says('WAIT')
                new.quiet(2)
                m.holds()
            finally:
                new.end()
        m.wire.mend()
        m.minute()
        for s in others:
            s.close()


def impostor(kind):
    """And at the guest's end: one that answers as the host does, by its question's own bytes, and
    takes its connection. It has the host's name and no more, and gets not one byte of the match."""
    with match(kind) as m:
        m.wire.cut()
        m.ends[1].says('AWAY', 5)
        heard = []
        with socket.socket(type=socket.SOCK_DGRAM) as asks, socket.create_server((HERE, m.wire.port)) as door:
            asks.bind((HERE, m.wire.port))
            end = time.monotonic() + 4
            while time.monotonic() < end:
                for s in select.select([asks, door], [], [], .2)[0]:
                    if s is asks:
                        data, at = asks.recvfrom(2048)
                        for head in (data[:4], b'ZNH' + data[3:4], b'ZNS' + data[3:4]):
                            asks.sendto(head + data[4:], at)
                        continue
                    s, _ = door.accept()
                    s.settimeout(2)
                    with contextlib.suppress(OSError):
                        s = tls(s, True)
                        s.sendall(secrets.token_bytes(32))
                        heard.append(s.recv(100))
                    s.close()
        assert not any(heard), heard
        m.holds()
        m.wire.mend()
        m.minute()


def quits(kind, who, away):
    """By the player, with the link there or not. The other one is told at once, or it waits on:
    how long is its player's to say"""
    with match(kind) as m:
        if away:
            m.wire.cut()
            m.holds()
        t = time.monotonic()
        m.players[who].tell('QUIT')
        m.ends[who].p.wait(timeout=3)
        other = m.players[1 - who]
        if not away:
            took = other.says('GONE', 3)[1] - t
            assert took < .5, took
            return
        m.wire.mend()
        other.quiet(8)
        m.ends[1 - who].quiet(0, 'AWAY', 'BACK')
        other.tell('QUIT')
        m.ends[1 - who].p.wait(timeout=3)


def leaves(kind, how):
    """The launcher ends the session, its player's game still there: said to the other one as a quit is"""
    with match(kind) as m:
        t = time.monotonic()
        m.ends[0].hang_up() if how == 'the line' else m.ends[0].p.terminate()
        assert m.players[1].says('GONE', 3)[1] - t < .5
        m.ends[0].p.wait(timeout=1)


CASES = {}
for k in KINDS:
    for s in (.05, 1, 6, 60):
        CASES[f'{k}, gone for {s} s'] = gone, k, s
    CASES[f'{k}, gone in the middle of a message'] = torn, k
for s in (.05, 1, 6, 20):
    CASES[f'NES, still for {s} s'] = still, 'NES', s
CASES['GBA, a plug that moves'] = twice, 'GBA'
CASES['GBA, a plug that only touches'] = touches, 'GBA'
CASES['GBA, never back'] = never, 'GBA'
CASES['GBA, said by the launcher'] = told, 'GBA'
for k in 'GB', 'GB, USB Cable':
    CASES[f'{k}, a plug that moves'] = twice, k
CASES['GB, never back'] = never, 'GB'
for k in [k for k in KINDS if k not in ('SFC', 'GBA', 'N64')]:
    CASES[f'{k}, others at the host'] = stranger, k
    CASES[f'{k}, another one as the host'] = impostor, k
    for n, who in enumerate(('host', 'guest')):
        CASES[f'{k}, the {who} quits'] = quits, k, n, False
        CASES[f'{k}, the {who} quits with the link away'] = quits, k, n, True
for how in ('the line', 'a signal'):
    CASES[f'GBA, the host leaves by {how}'] = leaves, 'GBA', how


def in_air(names):
    """One after the other: there is one air"""
    if not air.alone():
        print('skipped: a match out of range, with an adapter out and on a weak radio, needs Linux network namespaces')
        return
    cases = {f'{k}, out of range for 6 s': (range_, k, 6) for k in KINDS}
    cases |= {f'{k}, the adapter of the {w} out for {n} s': (adapter, k, i, n)
              for k in KINDS if 'USB' not in k for i, (w, n) in enumerate((('host', .4), ('guest', 6)))}
    cases |= {f'{k}, {n} of 100 packets lost': (weak, k, n) for k in ('NES', 'GBA', 'NDS', 'GB') for n in (1, 5, 20)}
    failed = 0
    with air.Air() as way:
        for c, (job, *args) in cases.items():
            if names and not any(a in c for a in names):
                continue
            error = None
            try:
                job(*args, way)
            except Exception as e:
                error = e
                traceback.print_exception(e)
                way.mend()
            print(f'match holds: {c}: {f"FAILED, {error!r}" if error else "passed"}', flush=True)
            failed += bool(error)
    sys.exit(failed > 0)


def main():
    if sys.argv[3:4] == ['air']:
        return in_air(sys.argv[4:])
    wanted = [c for c in CASES if not sys.argv[3:] or any(a in c for a in sys.argv[3:])]
    failed = 0
    with ThreadPoolExecutor(8) as pool:
        # The long ones first, or the last of them would begin as all else is done
        jobs = {c: pool.submit(CASES[c][0], *CASES[c][1:]) for c in sorted(wanted, key=lambda c: ' 60 ' not in c and 'never' not in c)}
        for c in wanted:
            error = jobs[c].exception()
            print(f'match holds: {c}: {f"FAILED, {error!r}" if error else "passed"}', flush=True)
            if error:
                traceback.print_exception(error)
            failed += bool(error)
    if 'NDS' not in KINDS:
        print('skipped: a DS match whose link breaks, needs Linux packet sockets')
    sys.exit(failed > 0)


if __name__ == '__main__':
    main()
