#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Two linked Game Boys through ZyperNet's real program, one for each end, on
loopback. What the launcher is told, whose game each one plays, the cable that
each end gets, and how it ends. No game runs and no window opens. What needs a
network of its own (an address that goes, a radio that says nothing) is in a
namespace of this check's own, so that part is Linux's.

Usage: linked-check.py zypernet"""
import contextlib
import os
from pathlib import Path
import shutil
import signal
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import time

BIN = Path(sys.argv[-1]).resolve()
HERE = '127.0.0.1'
RED, BLUE = (bytes([n]) + bytes(range(1, 256)) * 129 for n in (1, 2))


def port():
    """Free for both of the host's sockets"""
    while True:
        with socket.socket() as tcp, socket.socket(type=socket.SOCK_DGRAM) as udp:
            tcp.bind((HERE, 0))
            number = tcp.getsockname()[1]
            with contextlib.suppress(OSError):
                udp.bind(('', number))
                return number


class End:
    """One handheld's launcher: what its program says, and the cable's end that it gets"""
    def __init__(self, folder, *args, space=()):
        self.dir = folder
        folder.mkdir(mode=0o700)
        self.s, theirs = socket.socketpair()
        self.p = subprocess.Popen([*space, BIN, *map(str, args), '--dir', folder], stdin=theirs, stdout=theirs)
        theirs.close()
        self.buf, self.fd, self.wire = b'', None, None
        self.says('WAIT')

    def line(self, seconds=10):
        self.s.settimeout(seconds)
        while b'\n' not in self.buf:
            data, fds, *_ = socket.recv_fds(self.s, 4096, 4)
            if not data:
                return None
            self.buf += data
            for fd in fds:
                assert self.wire is None, 'a second connection'
                self.wire = socket.socket(fileno=fd)
                self.wire.settimeout(10)
        one, self.buf = self.buf.split(b'\n', 1)
        return one.decode()

    def says(self, want, seconds=10):
        got = self.line(seconds)
        assert got == want, (want, got)

    def quiet(self, seconds=.3):
        """Nothing said: whatever it has is not for now"""
        try:
            got = self.line(seconds)
        except TimeoutError:
            return
        raise AssertionError(got)

    def up(self):
        self.s.sendall(b'UP\n')

    def over(self, seconds=2):
        """When the game's end of the cable says so"""
        self.wire.settimeout(seconds)
        try:
            assert self.wire.recv(8) == b''
        except ConnectionResetError:
            pass
        return time.monotonic()

    def end(self):
        if self.wire:
            self.wire.close()
        self.s.close()
        if self.p.poll() is None:
            self.p.terminate()
        self.p.wait(timeout=5)


@contextlib.contextmanager
def two(host_args=(), guest=None, rows=None, own=HERE, other=HERE, hosts='GB', space=(), rom=RED):
    """A host with its game, and a guest: with `guest` (its system and its game's name) over a game of
    its own, or with none, and then with the list that `rows` makes"""
    with tempfile.TemporaryDirectory(prefix='zn-') as tmp:
        root = Path(tmp).resolve()
        number = port()
        game = root / ('Red.' + hosts.lower())
        game.write_bytes(rom)
        for core in ('core.so', 'fceumm_libretro.so'):
            (root / core).write_bytes(b'core')
        ends = []
        try:
            ends.append(End(root / 'host', '--host', '--bind', own, '--port', number, '--name', 'Pixel 2 7F2A',
                            '--label', 'Red', '--system', hosts, '--rom', game, '--core', root / 'core.so', *host_args))
            args = ['--join', '--bind', other, '--peer', own, '--port', number, '--name', 'Brick 0C11', '--cores', root]
            if guest:
                mine = root / ('Blue.' + guest[0].lower())
                mine.write_bytes(BLUE)
                args += ['--system', guest[0], '--rom', mine, '--label', guest[1]]
            folder = root / 'guest'
            if rows:
                # Its list is there before the program is: End makes the folder
                text = rows(root)
                args += ['--library', folder / 'library']
                real = Path.mkdir

                def made(self, *a, **k):
                    real(self, *a, **k)
                    if self == folder:
                        (self / 'library').write_text(text)
                        (self / 'library').chmod(0o600)
                Path.mkdir = made
            try:
                ends.append(End(folder, *args, space=space))
            finally:
                if rows:
                    Path.mkdir = real
            yield (*ends, root)
            assert game.read_bytes() == rom and (not guest or mine.read_bytes() == BLUE)
        finally:
            for e in ends:
                e.end()
            for e in ends:
                assert [p.name for p in e.dir.iterdir()] in ([], ['library']), list(e.dir.iterdir())


def met(host, guest, mine=None, hosts='GB'):
    host.says(f'PEER Brick 0C11\t{mine[0] if mine else ""}\t{mine[1] if mine else ""}')
    guest.says(f'PEER Pixel 2 7F2A\t{hosts}\tRed')


def linked(host, guest, family, hosts='GB'):
    """Ready, and then the cable: only once both launchers are"""
    for e in (host, guest):
        e.says('READY ' + hosts)
    host.up()
    for e in (host, guest):
        e.quiet()
    guest.up()
    for e in (host, guest):
        e.says('LINKED')
        assert e.wire.family == family, e.wire
    plays(host, guest)


def plays(host, guest):
    for a, b, two_bytes in ((host, guest, b'\x01\x81'), (guest, host, b'\x02\x80'), (host, guest, b'\0H'), (guest, host, b'\0G')):
        a.wire.sendall(two_bytes)
        assert b.wire.recv(8) == two_bytes


WAYS = (((), socket.AF_UNIX), (('--direct', '1'), socket.AF_INET))


def editions():
    """Each goes on with its own game: no byte of either is sent, and none is in the session's folder"""
    for system in ('GB', 'GBC'):
        for args, family in WAYS:
            with two(args, (system, 'Blue é')) as (host, guest, _):
                met(host, guest, (system, 'Blue é'))
                guest.says('OWN 0')
                linked(host, guest, family)
                assert not list(host.dir.iterdir()) and not list(guest.dir.iterdir())
                for e in (host, guest):
                    e.quiet()


def same_game():
    """A guest with no game open plays its own copy of the host's, by its line in its own list"""
    def rows(root):
        (root / 'Other.gb').write_bytes(BLUE)
        (root / 'My Red.gb').write_bytes(RED)
        return f'GB\t{root}/Other.gb\nGBC\t{root}/My Red.gb\nGB\t{"x" * 9000}\nGB\t{root}/My Red.gb\n'
    with two(rows=rows) as (host, guest, _):
        met(host, guest)
        guest.says('OWN 4')
        linked(host, guest, socket.AF_UNIX)
        assert [p.name for p in guest.dir.iterdir()] == ['library'] and not list(host.dir.iterdir())


def no_game():
    """One with no copy gets the host's for this match, in its session's folder, and it goes with it"""
    with two(rows=lambda root: f'GB\t{root}/Gone.gb\n') as (host, guest, _):
        met(host, guest)
        for e in (host, guest):
            e.says(f'COPY {len(RED)}')
            while (at := e.line()) != f'COPIED {len(RED)}':
                assert at.startswith('COPIED ')
        linked(host, guest, socket.AF_UNIX)
        assert (guest.dir / 'game.gb').read_bytes() == RED
        assert not list(host.dir.iterdir())


def elsewhere():
    """A Game Boy's game that is open here has no part in another system's match"""
    rom = b'NES\x1a' + bytes(24592)
    with two(guest=('GB', 'Blue'), hosts='NES', rom=rom) as (host, guest, _):
        met(host, guest, hosts='NES')
        for e in (host, guest):
            e.says(f'COPY {len(rom)}')
            e.says(f'COPIED {len(rom)}')
            e.says('READY NES')


def ends():
    """However one of the two goes, the other one's game reads the end at once, and is not told a byte"""
    def quits(e):           # the launcher's own mp_end
        e.wire.shutdown(socket.SHUT_RDWR)
        e.p.terminate()

    def launcher_gone(e):
        e.s.close()

    def killed(e):
        e.p.kill()

    def game_lets_go(e):    # Keep Playing, or the game's own end
        e.wire.shutdown(socket.SHUT_RDWR)
    for args, family in WAYS:
        for leave in (quits, launcher_gone, killed, game_lets_go):
            for who in (0, 1):
                with two(args, ('GB', 'Blue')) as both:
                    met(*both[:2], ('GB', 'Blue'))
                    both[1].says('OWN 0')
                    linked(*both[:2], family)
                    goes, stays = both[who], both[1 - who]
                    t = time.monotonic()
                    leave(goes)
                    took = stays.over() - t
                    assert took < .5, (leave.__name__, family, took)
                    word = stays.line()     # a player who left, and one that is only gone
                    assert word in (('ERROR connection', None) if leave is killed else ('LEFT',)), (leave.__name__, family, word)
                    stays.p.wait(timeout=3)


def before():
    """One that goes before the cable is there: the other one is told, and gets none"""
    for who in (0, 1):
        with two(guest=('GB', 'Blue')) as both:
            met(*both[:2], ('GB', 'Blue'))
            both[1].says('OWN 0')
            for e in both[:2]:
                e.says('READY GB')
            stays, goes = both[1 - who], both[who]
            stays.up()
            goes.p.terminate()
            stays.says('ERROR connection')
            assert stays.wire is None


class Raw:
    """Another program that speaks the two handhelds' words, as the guest"""
    def __init__(self, number, system, title=b'Blue'):
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.check_hostname, context.verify_mode = False, ssl.CERT_NONE
        self.s = context.wrap_socket(socket.create_connection((HERE, number), timeout=10))
        assert self.get(93)[:4] == b'ZNB6'
        self.s.sendall(struct.pack('4sB24s64s', b'ZNB6', system, b'Brick 0C11', title))

    def get(self, n):
        b = b''
        while len(b) < n and (k := self.s.recv(n - len(b))):
            b += k
        return b

    def closed(self):
        try:
            return self.s.recv(1) == b''
        except (ConnectionResetError, ssl.SSLError):
            return True


def strangers(wire_ids):
    """Of the games that a guest may say it has, only one with a cable of its own is linked. And the games'
    own connection is for who was told its key, in the secured one."""
    with tempfile.TemporaryDirectory(prefix='zn-') as tmp:
        root = Path(tmp).resolve()
        game = root / 'Red.gb'
        game.write_bytes(RED)
        number = port()
        host = End(root / 'host', '--host', '--bind', HERE, '--port', number, '--name', 'Pixel 2 7F2A', '--label', 'Red',
                   '--system', 'GB', '--rom', game, '--core', root / 'core.so', '--direct', '1')
        try:
            for bad in ((wire_ids['NES'], b'Blue'), (99, b'Blue'), (wire_ids['GB'], b''), (0, b'Blue'), (wire_ids['GB'], b'a\nREADY')):
                assert Raw(number, *bad).closed(), bad
            r = Raw(number, wire_ids['GBC'])
            host.says('PEER Brick 0C11\tGBC\tBlue')
            assert r.get(1) == b'R'
            r.s.sendall(b'R')
            host.says('READY GB')
            host.up()
            r.s.sendall(b'\1')
            assert r.get(1) == b'\1'
            offer = r.get(18)
            door = (HERE, int.from_bytes(offer[:2], 'big'))
            for key in (b'GET / HTTP/1.1\r\n', offer[2:17] + bytes([offer[17] ^ 1]), b''):
                with socket.create_connection(door, timeout=5) as s:
                    s.sendall(key)
                    s.shutdown(socket.SHUT_WR)
                    with contextlib.suppress(ConnectionResetError):
                        assert s.recv(1) == b''
            host.quiet(.1)
            with socket.create_connection(door, timeout=5) as s:
                s.sendall(offer[2:])
                assert r.get(1) == b'\1'
                host.says('LINKED')
                s.sendall(b'\1\x81')
                assert host.wire.recv(8) == b'\1\x81'
                # Nothing is said in the secured one from here on but its end
                r.s.sendall(b'x')
                host.over()
                host.says('ERROR connection')
        finally:
            host.end()


def ip(*args, space=()):
    subprocess.run([*space, 'ip', *args], check=True)


def ready(host, guest, family):
    met(host, guest, ('GB', 'Blue'))
    guest.says('OWN 0')
    linked(host, guest, family)


def networks():
    """In a namespace of its own: this handheld's address, or the other one's network, gone while linked"""
    own, near = '10.42.1.1', '10.42.1.23'
    ip('link', 'set', 'lo', 'up')
    for a in (own + '/24', near + '/25'):       # each with a length of its own: one of the same network goes with the first
        ip('address', 'add', a, 'dev', 'lo')
    for args, family in WAYS:
        with two(args, ('GB', 'Blue'), own=own, other=near) as (host, guest, _):
            ready(host, guest, family)
            ip('address', 'add', own + '/30', 'dev', 'lo')
            ip('address', 'del', own + '/24', 'dev', 'lo')      # the host's network is smaller now, and near is outside it
            t = time.monotonic()
            assert host.over() - t < 2
        ip('address', 'add', own + '/24', 'dev', 'lo')
        ip('address', 'del', own + '/30', 'dev', 'lo')
        with two(args, ('GB', 'Blue'), own=own, other=near) as (host, guest, _):
            ready(host, guest, family)
            ip('address', 'del', near + '/25', 'dev', 'lo')
            t = time.monotonic()
            assert guest.over() - t < 2
        ip('address', 'add', near + '/25', 'dev', 'lo')


def silence():
    """A radio that is out of range says nothing: 6 s of that is a lost link, with and without bytes on
    their way, and 3 s of it is not. Two games that say nothing for long are no lost link."""
    other = subprocess.Popen(['unshare', '-n', 'sleep', '240'])
    space = ['nsenter', '-t', str(other.pid), '-n']
    try:
        end = time.monotonic() + 5
        while os.readlink(f'/proc/{other.pid}/ns/net') == os.readlink('/proc/self/ns/net'):
            assert time.monotonic() < end
            time.sleep(.01)
        ip('link', 'add', 'wlan0', 'type', 'veth', 'peer', 'name', 'far0')
        ip('link', 'add', 'air', 'type', 'bridge')
        ip('link', 'add', 'wlan1', 'type', 'veth', 'peer', 'name', 'far1', 'netns', str(other.pid))
        # wlan0 - far0 = air = wlan1 - far1: `air` down is out of range, and no
        # interface of either handheld says so
        ip('address', 'add', '10.42.9.1/24', 'dev', 'wlan0')
        for port_ in ('far0', 'wlan1'):
            ip('link', 'set', port_, 'master', 'air')
        for name in ('wlan0', 'far0', 'wlan1', 'air'):
            ip('link', 'set', name, 'up')
        ip('link', 'set', 'lo', 'up', space=space)
        ip('address', 'add', '10.42.9.2/24', 'dev', 'far1', space=space)
        ip('link', 'set', 'far1', 'up', space=space)
        for args, family in WAYS:
            for bytes_too in (False, True):
                with two(args, ('GB', 'Blue'), own='10.42.9.1', other='10.42.9.2', space=space) as (host, guest, _):
                    ready(host, guest, family)
                    time.sleep(7.5)         # nothing but the kernels' own word
                    for e in (host, guest):
                        e.quiet(.01)
                    ip('link', 'set', 'air', 'down')
                    if bytes_too:
                        host.wire.sendall(b'\1\x81')
                    time.sleep(3)
                    for e in (host, guest):
                        e.quiet(.01)
                    ip('link', 'set', 'air', 'up')
                    if bytes_too:
                        assert guest.wire.recv(8) == b'\1\x81'
                    time.sleep(2)
                    plays(host, guest)
                    ip('link', 'set', 'air', 'down')
                    t = time.monotonic()
                    if bytes_too:
                        host.wire.sendall(b'\1\x81')
                    for e in (host, guest):
                        took = e.over(10) - t
                        assert 4.5 < took < 7.5, (family, bytes_too, took)
                    ip('link', 'set', 'air', 'up')
    finally:
        other.kill()
        other.wait()


def ids():
    """The systems' numbers, from the one list of them"""
    text = (Path(__file__).resolve().parent.parent.parent / 'src/zypernet/zypernet.h').read_text()
    names = text[text.index('enum zn_system'):].split('{')[1].split('}')[0]
    return {n.split('=')[0].strip()[3:]: int(n.split('=')[1]) for n in names.split(',') if '=' in n}


if __name__ == '__main__':
    if sys.argv[1] == '--inside':
        networks()
        silence()
        sys.exit()
    for case in (editions, same_game, no_game, elsewhere, ends, before):
        case()
    strangers(ids())
    print('two linked Game Boys: whose game each one plays, the cable between them and how it ends: passed')
    own = next((u for u in (['unshare', '--user', '--map-root-user', '--net'], ['sudo', '-n', 'unshare', '--net'])
                if shutil.which(u[0]) and not subprocess.run([*u, 'true'], capture_output=True).returncode), None) \
        if sys.platform == 'linux' and shutil.which('ip') else None
    if not own:
        print('skipped: linked Game Boys on changing networks, a Linux network namespace required')
        sys.exit()
    sys.exit(subprocess.run([*own, sys.executable, '-B', __file__, '--inside', BIN]).returncode)
