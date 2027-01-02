#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Run the resident DS link with a local broker socket and headless display.
Optional real adapter and test cartridge replace the socket-checking test core.
The player's own save in a match: read, written as a game alone has it, and
whole however the match ends."""
from contextlib import contextmanager
from pathlib import Path
import os
import socket
import subprocess
import sys
import tempfile
import time

binary, normal, adapter = [Path(arg).resolve() for arg in sys.argv[1:4]]
cartridge = Path(sys.argv[4]).resolve() if len(sys.argv) > 4 else None


@contextmanager
def resident(root, core_dir, **more):
    """A Diatom whose card is `root`, and the launcher's end of its line. The
    test core takes no folder but `core_dir` for its own files."""
    path, log = root / 'resident.sock', root / 'runtime.log'
    path.unlink(missing_ok=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software',
               DIATOM_RADIO_TEST_DIR=str(core_dir), DIATOM_DESKFB=str(root / 'panel'), **more)
    with log.open('w') as output:
        p = subprocess.Popen([binary, '--socket', path, '--save', root, '--system', root], env=env, cwd=root,
                             stdin=subprocess.DEVNULL, stdout=output, stderr=output)
        try:
            with socket.socket(socket.AF_UNIX) as launcher:
                deadline = time.monotonic() + 8
                while not path.exists() and time.monotonic() < deadline:
                    time.sleep(.01)
                launcher.settimeout(6)
                launcher.connect(str(path))
                with launcher.makefile('rb') as pipe:
                    def ask(line, expected):
                        if line:
                            launcher.sendall((line + '\n').encode())
                        while True:
                            reply = pipe.readline().decode().strip()
                            assert reply, (line, expected)
                            if reply.startswith(expected):
                                return reply
                            assert not reply.startswith(('ERROR', 'EXIT')), (line, reply)
                    yield p, ask, launcher
        except Exception:
            print(log.read_text()[-1800:], file=sys.stderr)
            raise
        finally:
            if p.poll() is None:
                p.kill()
            p.wait()


def room(sock):
    """Where the broker listens for the game"""
    sock.unlink(missing_ok=True)
    broker = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    broker.bind(str(sock))
    broker.listen(1)
    broker.settimeout(4)
    sock.chmod(0o600)
    return broker


with tempfile.TemporaryDirectory(prefix='d-radio-') as tmp:
    root = Path(tmp)
    rom, private, sock = (root / p for p in ('game.nds', 'empty', 'play.sock'))
    rom.write_bytes(cartridge.read_bytes() if cartridge else b'fixture')
    private.mkdir(mode=0o700)
    save = root / 'game.srm'
    save.write_bytes(b'keep')
    clocks = root / 'clocks'
    clocks.mkdir()

    def top(held):
        # The desktop port writes here what it asks of the CPU's clock
        until = time.monotonic() + 4
        while (now := (clocks / 'cpu_hold').read_text()) != held:
            assert time.monotonic() < until, f'the CPU held at its top: {now}, not {held}'
            time.sleep(.01)

    with resident(root, private, DIATOM_POWER_DIR=str(clocks)) as (p, ask, launcher):
        assert '\tradio=1' in ask('', 'READY')
        run = f'RUN\tcore={adapter}\trom={rom}\tscreens=2\ttemporary=1\tsaves={private}'
        launch = run + f'\tradio={sock}'
        for bad in (run, launch, launch + '\tseat=2', launch + '\tseat=0\tseat=1',
                    launch.replace('temporary=1', 'temporary=0') + '\tseat=0',
                    launch.replace('screens=2', 'screens=1') + '\tseat=1',
                    launch.replace('.nds', '.zip') + '\tseat=1',
                    launch.replace(str(adapter), str(normal)) + '\tseat=0',
                    launch + '\tseat=0'):
            ask(bad, 'ERROR\tcode=radio')
        with room(sock) as broker:
            sock.chmod(0o666)
            ask(launch + '\tseat=0', 'ERROR\tcode=radio')
            sock.chmod(0o600)
            for seat, action in ((0, 'stop'), (1, 'drop'), (0, 'paused')):
                ask(launch + f'\tseat={seat}', 'RUNNING')
                with broker.accept()[0] as client:
                    client.settimeout(3)
                    if not cartridge:
                        assert client.recv(16) == bytes([seat])
                        # The other player paused: said here, and over by itself
                        client.send(b'\1')
                        assert 'for=link' in ask('', 'PAUSED')
                        client.send(b'\0')
                        ask('', 'LINKBACK')
                        ask('RESUME', 'RUNNING')
                    top('1')
                    ask('PAUSE', 'PAUSED')
                    top('0')
                    assert 'dual=1' in ask('SCREENS', 'SCREENS')
                    for mode in ('single', 'stacked', 'focus'):
                        for swap in (0, 1):
                            fields = f'layout={mode}\tswap={swap}'
                            ask('SETSCREENS\t' + fields, 'SCREENS\t' + fields + '\tdual=1')
                    ask('SETSTYLUS\ton=1', 'STYLUS\ton=1')
                    ask('SETSTYLUS\ton=0', 'STYLUS\ton=0')
                    for command in ('SAVE', 'LOAD', 'SETCHEATS', 'SETCHEEVOS'):
                        ask(f'{command}\tpath={save}', 'ERROR\tcode=temporary')
                    ask('RESET', 'ERROR\tcode=radio')
                    if action != 'paused':
                        ask('RESUME', 'RUNNING')
                    if action == 'stop':
                        ask('STOP', 'EXIT\treason=user')
                        if not cartridge:
                            assert client.recv(16) == b''
                    else:
                        client.close()
                        ask('', 'EXIT\treason=linklost')
        ask(f'RUN\tcore={normal}', 'RUNNING')
        ask('STOP', 'EXIT\treason=user')
        launcher.sendall(b'QUIT\n')
        assert p.wait(timeout=5) == 0
    if not cartridge:
        # What a core says of a match as it ends, once for each of the three
        assert (root / 'runtime.log').read_text().count('zypernet: DS: the match') == 3, 'the match is not in the log'
    assert save.read_bytes() == b'keep'
    print('Diatom DS radio: setup, seat, isolation, a hold, the clock of the CPU, stylus, stop and disconnect passed')


def own_saves(root):
    """A match from the player's own save. The test core's game adds 5 to each
    byte of its save on its fifth frame, so a save says how often it was read
    and written since, and by whom."""
    folder, match, sock = root / 'Saves/NDS', root / 'match', root / 'play.sock'
    folder.mkdir(parents=True)
    match.mkdir(mode=0o700)
    (root / 'game.nds').write_bytes(b'fixture')
    rom = match / 'Kart v1.1.nds'
    rom.symlink_to(root / 'game.nds')
    mine = folder / 'Kart v1.1.srm'
    mine.write_bytes(bytes([16]) * 64)
    game = dict(STUBCORE_SAVE='64', STUBCORE_SAVE_WRITE='5:+5')
    copy = f'RUN\tcore={adapter}\trom={rom}\tscreens=2\ttemporary=1\tsaves={match}\tradio={sock}\tseat='
    launch = copy.replace('\tseat=', f'\tbattery={folder}\tseat=')

    def grown(was):
        """On the card with the game still there, as in a game alone"""
        end = time.monotonic() + 5
        while mine.read_bytes() != bytes([was + 5]) * 64:
            assert mine.stat().st_size == 64 and time.monotonic() < end, mine.read_bytes()
            time.sleep(.02)

    # Alone, and so with its own save too, the core has the card's folders
    with resident(root, root, **game) as (p, ask, launcher), room(sock) as broker:
        assert '\tbattery=1' in ask('', 'READY')
        alone = launch.replace(f'\tradio={sock}', '')
        for bad, code in ((launch + f'0\tbattery={folder}', 'radio'), (launch.replace(str(folder), 'Saves/NDS') + '0', 'radio'),
                          (alone.replace('\tseat=', ''), 'radio'), (alone + f'0\tmatch={sock}\tsystem=Nintendo DS', 'match')):
            ask(bad, 'ERROR\tcode=' + code)
        assert mine.read_bytes() == bytes([16]) * 64
        for seat, end in ((0, 'stop'), (1, 'linklost'), (0, 'paused')):
            was = mine.read_bytes()[0]
            ask(launch + str(seat), 'RUNNING')
            with broker.accept()[0] as client:
                grown(was)
                if end == 'paused':
                    ask('PAUSE', 'PAUSED')
                for command in ('SAVE', 'LOAD', 'SETCHEATS', 'SETCHEEVOS'):
                    ask(f'{command}\tpath={mine}', 'ERROR\tcode=temporary')
                if end == 'stop':
                    ask('STOP', 'EXIT\treason=user')
                else:
                    client.close()
                    ask('', 'EXIT\treason=linklost')
            assert mine.read_bytes() == bytes([was + 5]) * 64, end
        # POWER and an empty battery stop Diatom in the game
        was = mine.read_bytes()[0]
        ask(launch + '0', 'RUNNING')
        with broker.accept()[0]:
            grown(was)
            p.terminate()
            p.wait(timeout=5)
        assert mine.read_bytes() == bytes([was + 5]) * 64, 'SIGTERM'
    # A Diatom that is gone at any moment of it: the save before or after, whole
    for ms in (0, 60, 90, 130, 400):
        was = mine.read_bytes()[0]
        with resident(root, root, **game) as (p, ask, launcher), room(sock) as broker:
            ask('', 'READY')
            ask(launch + '1', 'RUNNING')
            with broker.accept()[0]:
                time.sleep(ms / 1000)
                p.kill()
                p.wait()
        assert mine.read_bytes() in (bytes([was]) * 64, bytes([was + 5]) * 64), (ms, mine.read_bytes())
    # A copy of the other player's game has no save here: none is read, and
    # none is written, though a game of that name has one on this card
    mine.write_bytes(bytes([16]) * 64)
    with resident(root, match, STUBCORE_INPUT_LOG=str(root / 'frames'), **game) as (p, ask, launcher), room(sock) as broker:
        ask('', 'READY')
        ask(copy + '1', 'RUNNING')
        with broker.accept()[0]:
            end = time.monotonic() + 5
            while not (root / 'frames').exists() or (root / 'frames').read_text().count('\n') < 120:
                assert time.monotonic() < end, 'no frames'
                time.sleep(.02)
            ask('STOP', 'EXIT\treason=user')
    assert mine.read_bytes() == bytes([16]) * 64
    assert sorted(f.name for f in root.rglob('*') if f.suffix in ('.srm', '.tmp', '.state')) == [mine.name]
    print("Diatom DS radio: a match from the player's own save, each end of it, and a copy with none passed")


if not cartridge:
    with tempfile.TemporaryDirectory(prefix='d-radio-') as tmp:
        own_saves(Path(tmp))
