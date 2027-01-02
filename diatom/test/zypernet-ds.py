#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Two DS radios, two resident Diatoms and two brokers over loopback.
Usage: zypernet-ds.py ZN_PROBE BROKER DS_ADAPTER GENERATED_RADIO_NDS"""
from contextlib import ExitStack
import os
import re
from pathlib import Path
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'tools/zypernet'), str(ROOT / 'tools/zypernet/ds')]
import air      # noqa: E402
import rom      # noqa: E402

probe, broker, adapter, cartridge = [Path(arg).resolve(strict=True) for arg in sys.argv[1:]]


def line(p, prefix):
    if not select.select([p.stdout], [], [], 15)[0]:
        raise RuntimeError(f'no {prefix} from broker')
    text = p.stdout.readline().decode().strip()
    if not text.startswith(prefix):
        raise RuntimeError(f'expected {prefix} from broker')
    return text


def receive(stream, prefix):
    while True:
        text = stream.readline().decode().strip()
        if text.startswith(prefix):
            return text
        if not text or text.startswith(('ERROR', 'EXIT')):
            raise RuntimeError(f'expected {prefix}, got {text}')


def wait_for(test, message):
    end = time.monotonic() + 12
    while not test():
        if time.monotonic() > end:
            raise RuntimeError(message)
        time.sleep(.01)


def stop(p):
    if p.poll() is None:
        p.kill()
    p.wait()


def gone(network, panels, controls, streams, logs):
    """The network between the two goes away in a match. Each DS stands still
    for the other one, each player is told so after a second, and the brokers
    end the match by their own rule: 15 seconds with nothing heard."""
    for i, (client, seen) in enumerate(zip(controls, panels)):
        client.settimeout(25)
        wait_for(lambda: frames(seen) >= 300, f'seat {i} has no match')
    start = network.cut()
    for stream in streams:
        assert 'for=link' in receive(stream, 'PAUSED')
    told = time.monotonic() - start
    assert told < 4, told
    for stream in streams:
        receive(stream, 'EXIT\treason=linklost')
    end = time.monotonic() - start
    assert 10 < end < 17, end
    (_, answered, missed), (_, heard, acks) = [
        map(int, re.search(r'^PROBE (\d+) (\d+) (\d+)$', log.read_text(), re.M).groups()) for log in logs]
    counts = answered, missed, heard, acks
    assert answered > 200 and not missed and 0 <= heard - answered <= 1 and 0 <= answered - acks <= 1, counts
    print(f'DS: no network: both players told after {told:.1f} s, both matches over after {end:.1f} s')


def frames(path):
    with path.open('rb') as f:
        return struct.unpack_from('<I', f.read(32), 28)[0]


def check(root, stack, remote, missing, network=None):
    own, space = (network.own, network.space) if network else (('127.0.0.1',) * 2, ((), ()))
    sides = [root / 'host', root / 'join']
    brokers, games, controls, streams, panels, logs = [], [], [], [], [], []
    room = None
    if remote:
        script = ROOT / 'tools/zypernet/relay.py'
        relay = subprocess.Popen([sys.executable, '-B', script, '--port', '0'], stdout=subprocess.PIPE)
        stack.callback(stop, relay)
        endpoint = ['--relay', '127.0.0.1:' + line(relay, 'LISTENING ').split()[1]]
    else:
        with socket.socket() as reserve:
            reserve.bind(('127.0.0.1', 0))
            endpoint = ['--port', str(reserve.getsockname()[1])]
    for seat, side in enumerate(sides):
        side.mkdir(mode=0o700)
        (side / 'tmp').mkdir(mode=0o700)
        (side / 'net').mkdir(mode=0o700)
        game = side / 'radio.nds'
        if not (missing and seat):
            game.write_bytes(rom.match(1) if network else cartridge.read_bytes())
        args = ['--join', '--cores', adapter.parent] if seat else ['--host', '--core', adapter]
        if game.exists():
            args += ['--system', 'NDS', '--rom', game]
        process = subprocess.Popen([*space[seat], broker, *args, '--bind', own[seat],
                                    *endpoint, *(['--peer', own[0]] if seat and not remote else []),
                                    '--dir', side / 'net'], stdin=subprocess.PIPE,
                                   stdout=subprocess.PIPE, bufsize=0)
        stack.callback(stop, process)
        brokers.append(process)
        line(process, 'WAIT')
        if remote:
            if seat:
                process.stdin.write(room)
            else:
                room = (line(process, 'ROOM ')[5:] + '\n').encode()
                assert len(room) == 9 and room[:-1].isdigit()
    # Through a relay, which others run, both players compare a code. In the
    # same room nobody is asked anything.
    if remote:
        if line(brokers[0], 'PAIR ') != line(brokers[1], 'PAIR '):
            raise RuntimeError('pairing codes differ')
        for p in brokers:
            p.stdin.write(b'YES\n')
    for p in brokers:
        line(p, 'PEER ')
    if missing:
        for p in brokers:
            assert line(p, 'COPY ') == f'COPY {cartridge.stat().st_size}'
            while line(p, 'COPIED ') != f'COPIED {cartridge.stat().st_size}':
                pass
    else:
        # The guest's own game, which its save is for
        assert line(brokers[1], 'OWN ') == 'OWN 0'
    for p in brokers:
        line(p, 'READY NDS')
    for seat, side in enumerate(sides):
        control = side / 'control.sock'
        panel = side / 'panel'
        panels.append(panel)
        log = side / 'log'
        logs.append(log)
        # The match's cartridge asks for A in its fifth frame, and no game has
        # a button that was down as it came up, after three frames.
        script = '8:b' if seat else '5:a' if network else '8:a'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software', SDL_AUDIODRIVER='dummy',
                   DIATOM_DESKFB=str(panel), DIATOM_INPUT_SCRIPT=script, DIATOM_TEST_RADIO='1')
        out = stack.enter_context(log.open('w'))
        process = subprocess.Popen([probe, '--socket', control], cwd=side, env=env, stdout=out, stderr=out,
                                   stdin=subprocess.DEVNULL)
        games.append(process)
        stack.callback(stop, process)
        wait_for(control.exists, 'Diatom socket missing')
        client = stack.enter_context(socket.socket(socket.AF_UNIX))
        client.settimeout(12)
        client.connect(str(control))
        controls.append(client)
        stream = stack.enter_context(client.makefile('rb'))
        streams.append(stream)
        ready = receive(stream, 'READY')
        assert 'temporary=1' in ready and 'radio=1' in ready
    for seat, (client, side) in enumerate(zip(controls, sides)):
        client.sendall((f'RUN\tcore={adapter}\trom={side}/net/game.nds\tpaused={int(not network)}\ttemporary=1\tsaves={side}/tmp'
                        f'\tscreens=2\tradio={side}/net/play.sock\tseat={seat}\n').encode())
    for stream in streams:
        receive(stream, 'RUNNING')
    if network:
        return gone(network, panels, controls, streams, logs)
    for client in controls:
        client.sendall(b'PAUSE\n')
    for stream in streams:
        receive(stream, 'PAUSED')
    # Players choose independent views. The touch LCD is the large
    # one for the host and the lower one for the guest.
    for client, stream, mode in zip(controls, streams, ('focus\tswap=1', 'stacked\tswap=0')):
        client.sendall(f'SETSCREENS\tlayout={mode}\n'.encode())
        receive(stream, f'SCREENS\tlayout={mode}\tdual=1')
    for client in controls:
        client.sendall(b'RESUME\n')
    for stream in streams:
        receive(stream, 'RUNNING')

    wait_for(lambda: min(map(frames, panels)) >= 50, 'the DS pictures stopped')
    controls[0].sendall(b'STOP\n')
    receive(streams[0], 'EXIT\treason=user')
    receive(streams[1], 'EXIT\treason=linklost')
    for seat, (game, client, log, side) in enumerate(zip(games, controls, logs, sides)):
        client.sendall(b'QUIT\n')
        assert game.wait(timeout=8) == 0
        report = next(l for l in log.read_text().splitlines() if l.startswith('PROBE '))
        received, count, sent = map(int, report.split()[1:])
        assert received == 2 - seat and sent == 1 + seat and count > 0, report
        if missing and seat:
            assert not (side / 'radio.nds').exists()
        else:
            assert (side / 'radio.nds').read_bytes() == cartridge.read_bytes()
        assert not list((side / 'tmp').iterdir())
        print(f'DS seat {seat}: sent {sent}, received {received}, received packets {count}')
    for p in brokers:
        p.wait(timeout=8)
    for side in sides:
        assert not list((side / 'net').iterdir())


if __name__ == '__main__':
    for remote, missing in () if os.environ.get('ZN_AIR') else ((False, False), (True, False), (True, True)):
        print('Private relay' if remote else 'Direct discovery', 'with transfer' if missing else 'matching games', flush=True)
        with tempfile.TemporaryDirectory(prefix='ds-') as tmp, ExitStack() as stack:
            check(Path(tmp), stack, remote, missing)
    if not air.alone():
        print('skipped: a network that goes away, a Linux network namespace required')
        sys.exit()
    with tempfile.TemporaryDirectory(prefix='ds-') as tmp, air.Air() as network, ExitStack() as stack:
        check(Path(tmp), stack, False, False, network)
