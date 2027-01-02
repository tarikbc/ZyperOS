#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Two native brokers on loopback. No device, emulator, or external network."""
import contextlib
from pathlib import Path
import secrets
import select
import signal
import socket
import ssl
import stat
import subprocess
import sys
import tempfile
import zipfile

BIN = Path(sys.argv[1] if len(sys.argv) > 1 else 'build-native/zypernet').resolve()
SYSTEMS = {
    'N64': ('parallel_n64_libretro.so', 'game.z64', b'\x80\x37\x12\x40' + bytes(range(256)) * 128),
    'NES': ('fceumm_libretro.so', 'game.nes', b'NES\x1a' + bytes(range(256)) * 96),
    'SFC': ('snes9x2010_libretro.so', 'game.sfc', bytes(range(256)) * 512),
    'GBA': ('mgba_zypernet_libretro.so', 'game.gba', bytes(range(256)) * 4096),
    'GB': ('mgba_zypernet_libretro.so', 'game.gb', bytes(range(256)) * 128),
    'GBC': ('mgba_zypernet_libretro.so', 'game.gbc', bytes(range(256)) * 256),
}
HOST, GUEST = 'Pixel 2 7F2A', 'Brick 0C11'
TITLE = 'São 星 星_TITLE forged'
LINKED = ('GB', 'GBC')      # each plays its own game: the rest of it is linked-check.py's
ALIASES = {'N64': 'game.n64', 'SFC': 'game.smc', 'GBA': 'game.agb', 'GB': 'game.dmg', 'GBC': 'game.cgb'}

def line(p, prefix, seconds=10):
    assert select.select([p.stdout], [], [], seconds)[0], f'timeout waiting for {prefix}'
    text = p.stdout.readline().decode().rstrip('\n')
    assert text.startswith(prefix), (prefix, text)
    return text

def quiet(*ps, seconds=0.1):
    assert not select.select([p.stdout for p in ps], [], [], seconds)[0]


def copied(p, size):
    """The copy's own words: its size, then how far it is, and never back"""
    assert line(p, 'COPY ') == f'COPY {size}'
    at = 0
    while at < size:
        last, at = at, int(line(p, 'COPIED ')[7:])
        assert last < at <= size


def free_port():
    """The host needs both sockets. A free ephemeral TCP port can already
    belong to another UDP service on a busy builder."""
    for _ in range(64):
        number = 20000 + secrets.randbelow(20000)
        with socket.socket() as tcp, socket.socket(type=socket.SOCK_DGRAM) as udp:
            try:
                tcp.bind(('127.0.0.1', number))
                udp.bind(('', number))
            except OSError:
                continue
            return number
    raise RuntimeError('no free TCP and UDP test port')


@contextlib.contextmanager
def pair(system='NES', guest='same', different_core=False, short=False, library=None, between=None, size=None):
    with tempfile.TemporaryDirectory(prefix='zn-') as tmp:
        root = Path(tmp).resolve()
        a, b = root / 'host', root / 'guest'
        a.mkdir(mode=0o700)
        b.mkdir(mode=0o700)
        so, game, raw = SYSTEMS[system]
        raw = raw * (size // len(raw)) if size else raw
        (root / so).write_bytes(b'core')
        host_core = root / 'host.so'
        host_core.write_bytes(b'other' if different_core else b'core')
        archive = root / 'São 星 星\nTITLE forged.zip'
        source = raw
        if system == 'N64':
            source = b''.join(raw[i:i+4][::-1] for i in range(0, len(raw), 4))
        with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as f:
            f.writestr('other.txt', b'not a game')
            f.writestr('folder/' + ALIASES.get(system, game), source[:0x14f] if short else source)
        rom = root / game
        rom.write_bytes(raw if guest == 'same' else raw[:-1] + b'X')
        common = ['--bind', '127.0.0.1', '--port', str(free_port())]
        procs = []

        def launch(args):
            p = subprocess.Popen([BIN, *args, *common], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
            procs.append(p)
            line(p, 'WAIT')
            return p

        try:
            host = launch(['--host', '--dir', a, '--name', HOST, '--system', system, '--rom', archive, '--core', host_core])
            local = [] if guest == 'none' else ['--system', 'SFC' if guest == 'other' else system, '--rom', rom]
            if library:
                library(root, b, system)
                local += ['--library', b / 'library']
            if between:
                between(host, int(common[3]))
            join = launch(['--join', '--peer', '127.0.0.1', '--dir', b, '--name', GUEST, '--cores', root, *local])
            yield host, join, a, b
            assert rom.read_bytes() == (raw if guest == 'same' else raw[:-1] + b'X')
        finally:
            for p in procs:
                p.stdin.close()
                if p.poll() is None:
                    p.terminate()
                p.wait(timeout=5)
                p.stdout.close()

def met(a, b, system='NES'):
    """Each has the other one's name, and the guest the game's system and title,
    before the first byte of it. Nobody was asked anything."""
    assert line(a, 'PEER ') == f'PEER {GUEST}\t\t'
    assert line(b, 'PEER ') == f'PEER {HOST}\t{system}\t{TITLE}'


def success(system, guest):
    with pair(system, guest) as (a, b, host, join):
        _, game, raw = SYSTEMS[system]
        met(a, b, system)
        for p, d in ((a, host), (b, join)):
            if guest != 'same':
                copied(p, len(raw))
            assert line(p, 'READY ') == 'READY ' + system
            assert (d / game).read_bytes() == raw
            assert stat.S_IMODE((d / game).stat().st_mode) == 0o600
            assert stat.S_IMODE((d / 'play.sock').stat().st_mode) == 0o600
        with socket.socket(socket.AF_UNIX) as x, socket.socket(socket.AF_UNIX) as y:
            for s, d in ((x, host), (y, join)):
                s.settimeout(5)
                s.connect(str(d / 'play.sock'))
            for s, other, data in ((x, y, b'first'), (y, x, b'second'), (x, y, bytes(range(256)) * 256)):
                s.sendall(data)
                got = bytearray()
                while len(got) < len(data):
                    block = other.recv(1000)
                    assert block
                    got.extend(block)
                assert got == data
            x.shutdown(socket.SHUT_WR)
            assert y.recv(1) == b''
        assert a.wait(timeout=5) == 0 and b.wait(timeout=5) == 0
        assert not list(host.iterdir()) and not list(join.iterdir())


def cut_copy(leaves):
    """A player presses B, or a handheld goes dark, in the middle of a copy:
    the other one says so and keeps nothing of the game."""
    raw = SYSTEMS['N64'][2]
    size = (60 << 20) // len(raw) * len(raw)      # its copy and its sums are not over before the signal comes
    with pair('N64', guest='none', size=size) as (a, b, host, join):
        met(a, b, 'N64')
        stays, goes = (b, a) if leaves == 'host' else (a, b)
        for p in (stays, goes):
            assert line(p, 'COPY ') == f'COPY {size}'
        goes.send_signal(signal.SIGSTOP)        # it reads and sends no more
        if leaves == 'dark':
            goes.kill()
        else:
            goes.terminate()
            goes.send_signal(signal.SIGCONT)
        goes.wait(timeout=3)
        assert stays.wait(timeout=5) != 0
        said = stays.stdout.read().decode().splitlines()
        assert said[-1] == 'ERROR connection' and all(x.startswith('COPIED ') for x in said[:-1]), said
        assert not list((join if stays is b else host).iterdir())
        assert leaves == 'dark' or not list((host if stays is b else join).iterdir())


def let_go(s):
    """Closed, or reset with what it had sent unread"""
    try:
        while s.recv(200): pass
    except (ConnectionResetError, ssl.SSLError):
        pass


def strangers(host, number):
    """One that speaks no TLS, one that speaks TLS and no ZyperNet, one of
    another version and one that says nothing: none of them has the seat."""
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname, context.verify_mode = False, ssl.CERT_NONE

    def stranger():
        return socket.create_connection(('127.0.0.1', number), timeout=10)
    with stranger() as s:
        s.sendall(b'GET / HTTP/1.1\r\n\r\n')
        let_go(s)
    for word in (b'JUNK' + bytes(89), b'ZNB7' + bytes(89), b'ZNB7\0' + b'x' * 88, b'ZNB7\1' + b'Name' + bytes(84),
                 b'ZNB8' + bytes(200)):
        with context.wrap_socket(stranger()) as s:
            assert s.recv(200)[:5] == b'ZNB7\1'
            s.sendall(word)
            let_go(s)
    assert line(host, 'VERSION ') == 'VERSION 1'
    with stranger() as s:
        let_go(s)                       # silent, for 5 s
    assert line(host, 'VERSION ') == 'VERSION 0'


def library_lookup(system, kind):
    """Only files from the local launcher's private list can match."""
    _, game, raw = SYSTEMS[system]
    originals = {}

    def prepare(root, join, tag):
        candidate = root / ('Renamed ' + game)
        candidate.write_bytes(raw)
        link = root / ('Alias ' + game)
        link.symlink_to(candidate)
        wrong_tag = 'GB' if tag != 'GB' else 'GBA'
        # Each entry except the last optional one is unusable. Include
        # a correct ROM via another system, a symlink and traversal.
        rows = [f'{wrong_tag}\t{candidate}', f'{tag}\t{link}', f'{tag}\t{join}/../{candidate.name}',
                f'{tag}\t{candidate.name}', f'{tag}\t{root / game}', 'not a row']
        wrong = root / 'irrelevant.zip'
        with zipfile.ZipFile(wrong, 'w', zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(game, raw[:-1] + b'X')
        rows += [f'{tag}\t{wrong}'] * (2000 if kind == 'zip' else 1)
        corrupt = root / 'corrupt.zip'
        corrupt.write_bytes(b'broken')
        rows.append(f'{tag}\t{corrupt}')
        if kind == 'zip':
            candidate = root / 'Renamed.zip'
            with zipfile.ZipFile(candidate, 'w', zipfile.ZIP_DEFLATED) as archive:
                archive.comment = b'nonempty archive comment'
                archive.writestr('readme.txt', b'small')
                archive.writestr('dir/' + ALIASES.get(tag, game), raw)
        if kind == 'swap':
            candidate = root / 'Swapped.zip'
            with zipfile.ZipFile(candidate, 'w', zipfile.ZIP_DEFLATED) as archive:
                archive.writestr('dir/Other.V64', b''.join(raw[i:i+2][::-1] for i in range(0, len(raw), 2)))
        if kind == 'title':
            candidate = root / ('São 星 星_TITLE forged.' + game.rsplit('.', 1)[1])
            candidate.write_bytes(raw)
        if kind != 'absent':
            rows.append(f'{tag}\t{candidate}')
        manifest = join / 'library'
        manifest.write_text('\n'.join(rows) + '\n', encoding='utf-8')
        manifest.chmod(0o644 if kind == 'public' else 0o600)
        for path in (candidate, wrong, corrupt, manifest):
            originals[path] = path.read_bytes()

    with pair(system, guest='none', library=prepare) as (a, b, host, join):
        met(a, b, system)
        if system in LINKED:
            line(b, 'OWN ')
        for p in (a, b):
            if kind in ('public', 'absent'):
                copied(p, len(raw))
            line(p, 'READY ' + system)
        assert system in LINKED and not (join / game).exists() or (join / game).read_bytes() == raw
        assert all(path.read_bytes() == data for path, data in originals.items())


@contextlib.contextmanager
def searching(directory, port, *args):
    p = subprocess.Popen([BIN, *args, '--bind', '127.0.0.1', '--port', str(port), '--dir', directory],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
    try:
        line(p, 'WAIT')
        yield p
    finally:
        p.terminate()
        p.wait(timeout=5)
        p.stdin.close()
        p.stdout.close()


def words(system=0, title=b'', name=GUEST.encode()):
    """What a handheld says of itself once the two have met"""
    return b'ZNB7' + bytes([system]) + name.ljust(24, b'\0') + title.ljust(64, b'\0')


def no_certificate():
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname, context.verify_mode = False, ssl.CERT_NONE
    return context


def guest_asks():
    """A guest asks the one address that it has, and no other one, without a
    word of who it is, and goes in after that one's own answer alone"""
    with tempfile.TemporaryDirectory(prefix='zn-label-') as tmp, socket.socket(type=socket.SOCK_DGRAM) as sock, \
         socket.socket(type=socket.SOCK_DGRAM) as another, socket.socket() as door:
        root = Path(tmp).resolve()
        sock.settimeout(3)
        sock.bind(('127.0.0.1', 0))
        another.bind(('127.0.0.1', 0))
        port = sock.getsockname()[1]
        door.bind(('127.0.0.1', port))
        door.listen()
        for args in ([], ['--nearby', '1'], ['--peer', '8.8.8.8']):      # no address, and one that is not near
            assert subprocess.run([BIN, '--join', *args, '--bind', '127.0.0.1', '--port', str(port), '--dir', root, '--cores', root],
                                  stdin=subprocess.DEVNULL, capture_output=True, timeout=5).returncode
        with searching(root, port, '--join', '--peer', '127.0.0.1', '--name', GUEST, '--cores', root) as guest:
            request, addr = sock.recvfrom(256)
            assert len(request) == 16 and request[:4] == b'ZND7'
            right = b'ZNH7' + request[4:]
            for bad in (b'', right[:15], right + b'x', b'ZNH7' + bytes(12), b'ZND7' + request[4:], b'XNH5' + request[4:],
                        b'ZNH8' + secrets.token_bytes(12)):
                sock.sendto(bad, addr)
            another.sendto(right, addr)                 # not from where it asked
            assert not select.select([door, guest.stdout], [], [], 0.3)[0]
            sock.sendto(b'ZNH8' + request[4:], addr)
            assert line(guest, 'VERSION ') == 'VERSION 1'
            assert line(guest, 'VERSION ') == 'VERSION 0'           # that one said no more
            assert sock.recv(256) == request            # and it still asks, with the same words
            assert not select.select([door], [], [], 0)[0]
            sock.sendto(right, addr)
            assert select.select([door], [], [], 3)[0]
            door.accept()[0].close()
            assert not list(root.iterdir())


def host_answers():
    """A host's answer is what it was asked with and nothing of its own. Its
    name and its game are said in TLS, and cannot act as a command."""
    with tempfile.TemporaryDirectory(prefix='zn-label-') as tmp, socket.socket(type=socket.SOCK_DGRAM) as sock:
        root = Path(tmp).resolve()
        sock.settimeout(3)
        sock.bind(('127.0.0.1', 0))
        # No ROM or core file exists. The search and the greeting open neither.
        probe = secrets.token_bytes(12)
        for stem, label, expected in (
            ('hidden\\São 星\nTITLE forged', '', 'São 星_TITLE forged'),
            ('x' * 61 + '星', '', 'x' * 61),
            ('file', 'My Game v1.2 星', 'My Game v1.2 星'),
            ('file', 'bad\nREADY NES', 'file'),
            ('file', '/private/path/name', 'file'),
        ):
            for name, seen in ((HOST, HOST), ('bad\nname', 'ZyperOS'), ('x' * 24, 'ZyperOS'), ('', 'ZyperOS')):
                number = free_port()
                args = ['--host', '--label', label, '--name', name, '--system', 'NES',
                        '--rom', root / 'private' / (stem + '.zip'), '--core', root / 'not-a-core']
                with searching(root, number, *args) as waits:
                    to = ('127.0.0.1', number)
                    for bad in (b'ZND7', b'ZND7' + probe + b'x', b'ZNH7' + probe, b'XXXX' + probe):
                        sock.sendto(bad, to)
                    sock.sendto(b'ZND7' + probe, to)
                    assert sock.recv(256) == b'ZNH7' + probe        # the first answer there is, and all of it
                    assert not list(root.iterdir())
                    if seen == HOST and stem == 'file' and label.startswith('My'):
                        sock.sendto(b'ZND8' + probe, to)
                        assert sock.recv(256) == b'ZNH7' + probe
                        assert line(waits, 'VERSION ') == 'VERSION 1'
                        assert line(waits, 'VERSION ') == 'VERSION 0'
                    quiet(waits)
                    with no_certificate().wrap_socket(socket.create_connection(to, timeout=5)) as s:
                        assert s.recv(200) == words(1, expected.encode(), seen.encode())
                        s.sendall(words())
                        assert line(waits, 'PEER ') == f'PEER {GUEST}\t\t'


def other_words():
    """A name or a title that is not one is no session, and no line"""
    for bad in (words(name=b''), words(name=b'x' * 24), words(name=b'a\tb'), words(name=b'a/b'), words(name=b'a\nREADY NES'),
                words(name='\u202e'.encode()), words(name=b'\xc0\x80'), words(8), words(1, b'Game'), words(title=b'Game')):
        with tempfile.TemporaryDirectory(prefix='zn-label-') as tmp:
            root, number = Path(tmp).resolve(), free_port()
            args = ['--host', '--name', HOST, '--system', 'NES', '--rom', root / 'a.nes', '--core', root / 'core']
            with searching(root, number, *args) as waits, \
                 no_certificate().wrap_socket(socket.create_connection(('127.0.0.1', number), timeout=5)) as s:
                s.recv(200)
                s.sendall(bad)
                let_go(s)
                said = waits.stdout.read(200) if select.select([waits.stdout], [], [], 0.1)[0] else b''
                assert b'PEER' not in said and b'READY' not in said, (bad, said)


def main():
    guest_asks()
    host_answers()
    other_words()
    library_lookup('N64', 'swap')
    for system in SYSTEMS:
        library_lookup(system, 'raw')
    for kind in ('title', 'zip', 'absent', 'public'):
        library_lookup('SFC', kind)
    for leaves in ('host', 'guest', 'dark'):
        cut_copy(leaves)
    success('NES', 'same')
    success('SFC', 'different')
    success('NES', 'other')
    success('GBA', 'none')
    for local in ('same', 'different', 'none'):
        success('N64', local)
    for system in (*LINKED, 'N64'):
        with pair(system, guest='none', short=True) as (a, b, host, join):
            met(a, b, system)
            line(a, 'ERROR rom')
            line(b, 'ERROR connection')
            assert not list(host.iterdir()) and not list(join.iterdir())
    with pair(between=strangers) as (a, b, host, join):
        met(a, b)
        for p in (a, b): line(p, 'READY ')
    with pair(different_core=True) as (a, b, host, join):
        met(a, b)
        for p in (a, b):
            line(p, 'ERROR incompatible')
            assert p.wait(timeout=5) != 0
        assert not list(host.iterdir()) and not list(join.iterdir())
    with pair() as (a, b, host, join):
        met(a, b)
        for p in (a, b): line(p, 'READY ')
        for p in (a, b):
            p.stdin.close()
            p.wait(timeout=5)
        assert not list(host.iterdir()) and not list(join.iterdir())
    # The peer may leave between READY and the local Diatom attaching.
    # Missing this close would keep an abandoned listener for two minutes.
    with pair() as (a, b, host, join):
        met(a, b)
        for p in (a, b): line(p, 'READY ')
        b.terminate()
        b.wait(timeout=3)
        assert a.wait(timeout=3) != 0
        assert not list(host.iterdir()) and not list(join.iterdir())
    # A local cancel must never wait for a phone, peer or game.
    with pair(guest='none') as (a, b, host, join):
        for p in (a, b):
            line(p, 'PEER ')
            while not line(p, '').startswith('READY '): pass
        for p in (a, b): p.terminate()
        for p in (a, b): p.wait(timeout=3)
        assert not list(host.iterdir()) and not list(join.iterdir())
    print('zypernet broker: ok')

if __name__ == '__main__':
    main()
