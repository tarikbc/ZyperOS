#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Run the resident DS link with a local broker socket and headless display.
Optional real adapter and test cartridge replace the socket-checking test core."""
from pathlib import Path
import os
import socket
import subprocess
import sys
import tempfile
import time

binary, normal, adapter = [Path(arg).resolve() for arg in sys.argv[1:4]]
cartridge = Path(sys.argv[4]).resolve() if len(sys.argv) > 4 else None

with tempfile.TemporaryDirectory(prefix='d-radio-') as tmp:
    root = Path(tmp)
    rom, path, private, sock = (root / p for p in ('game.nds', 'resident.sock', 'empty', 'play.sock'))
    rom.write_bytes(cartridge.read_bytes() if cartridge else b'fixture')
    private.mkdir(mode=0o700)
    save = root / 'game.srm'
    save.write_bytes(b'keep')
    log = root / 'runtime.log'
    clocks = root / 'clocks'
    clocks.mkdir()

    def top(held):
        # The desktop port writes here what it asks of the CPU's clock
        until = time.monotonic() + 4
        while (now := (clocks / 'cpu_hold').read_text()) != held:
            assert time.monotonic() < until, f'the CPU held at its top: {now}, not {held}'
            time.sleep(.01)

    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software',
               DIATOM_RADIO_TEST_DIR=str(private), DIATOM_DESKFB=str(root / 'panel'), DIATOM_POWER_DIR=str(clocks))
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
                    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as broker:
                        broker.bind(str(sock))
                        broker.listen(1)
                        broker.settimeout(4)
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
                assert log.read_text().count('zypernet: DS: the match') == 3, 'the match is not in the log'
            assert save.read_bytes() == b'keep'
            print('Diatom DS radio: setup, seat, isolation, a hold, the clock of the CPU, stylus, stop and disconnect passed')
        except Exception:
            print(log.read_text()[-1800:], file=sys.stderr)
            raise
        finally:
            if p.poll() is None:
                p.kill()
            p.wait()
