#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise multiplayer choices while a solo GBA game remains in Diatom.
Run after make native and make -C diatom check-multiplayer. No display or LAN.
"""
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace

helpers = runpy.run_path(str(Path(__file__).with_name('hint-desk.py')))
desk, root = helpers['desk'], helpers['root']
request, wait = helpers['request'], helpers['wait']


def test(tmp):
    device = 'pixel2'
    desk.DESK, desk.CORES = tmp, tmp / 'cores'
    desk.CORES.mkdir()
    for name in ('mgba', 'mgba_zypernet'):
        shutil.copyfile(root / 'diatom/build/desktop/multiplayer-stub.so', desk.CORES / f'{name}_libretro.so')
    card = tmp / device
    desk.make_card(card, device, False)
    rom = card / 'Roms/GBA/Paused.gba'
    rom.parent.mkdir(exist_ok=True)
    rom.write_bytes(b'W')
    # Let resource checks succeed. Neither executable may actually start.
    marker = tmp / 'started'
    for name in ('zypernet',):
        exe = card / 'ZyperOS' / name
        exe.write_text('#!/bin/sh\necho started >> "$ZN_TEST_STARTED"\nexit 1\n')
        exe.chmod(0o700)
    page = card / 'web/play/index.html'
    page.parent.mkdir(parents=True, exist_ok=True)
    page.touch()
    flags = tmp / 'flags'
    flags.mkdir()
    sock, ctl = desk.sock_path(device), desk.ctl_dir(device)
    ctl.mkdir(mode=0o700)
    loaded, unloaded, frames = tmp / 'loads', tmp / 'unloaded', tmp / 'frames'
    env = desk.card_env(card, None)
    env.update(
        SDL_VIDEODRIVER='dummy',
        SDL_AUDIODRIVER='dummy',
        ZYPEROS_DESK_FORCE='1',
        ZYPEROS_DESK_SOCK=str(sock),
        ZYPEROS_FLAG_DIR=str(flags),
        ZYPEROS_CTL_DIR=str(ctl),
        STUBCORE_INPUT_LOG=str(frames),
        STUBCORE_INIT_LOG=str(loaded),
        STUBCORE_SAVE_OWN=str(unloaded),
        ZN_TEST_STARTED=str(marker),
    )
    env.pop('ZYPEROS_HEADLESS', None)
    diatom = desk.start_diatom(SimpleNamespace(no_build=True, no_cores=True, device=device), card, env)
    assert diatom, 'Build desktop Diatom first'

    def cmd(text):
        result = json.loads(request(sock, text))
        assert result['ok'], (text, result)
        return result

    def intact():
        assert diatom.poll() is None
        assert not marker.exists(), 'broker or phone server started during preflight'
        assert not unloaded.exists(), 'solo game stopped during preflight'
        assert loaded.read_text().splitlines() == ['loads=1']

    def at(focus, screen):
        state = cmd('state')
        return (not state['game'] and not state['message'] and
                state['screen'] == screen and state['focus'] == focus)

    def tap(key, focus, screen='Multiplayer'):
        cmd('tap ' + key)
        wait(lambda: at(focus, screen))
        # Allow the newly opened panel to accept input, as in hint-desk.
        time.sleep(0.35)
        intact()

    def denied(focus='Multiplayer', screen='Game'):
        before = cmd('state')['messages']
        cmd('tap a')
        wait(lambda: cmd('state')['message'])
        intact()
        assert cmd('state')['messages'] == before + 1
        wait(lambda: at(focus, screen))         # it goes by itself

    def frame():
        return int(frames.read_text().splitlines()[-1].split()[0])

    with open(tmp / 'launch.log', 'w') as log:
        launcher = subprocess.Popen([root / 'build-native/zyperos', '--device', device],
                                    env=env, stdout=log, stderr=log)
        try:
            wait(lambda: sock.exists() and (ctl / 'ctl.sock').exists())
            wait(lambda: cmd('state')['screen'] == 'systems')
            assert request(ctl / 'ctl.sock', f'open\tpath={rom}\tfresh=1').startswith('ok')
            wait(lambda: cmd('state').get('game'))
            wait(lambda: cmd('state')['multiplayer_hints'] == 1)
            tap('menu', 'Multiplayer', 'Game')
            paused = frame()
            tap('a', 'Two Handhelds')
            # The level keys are the paused game's on every page here. The
            # host's volume is at its top, so VOL+ held opens the boost.
            cmd('press volup')
            wait(lambda: 'levels: the volume boost open' in (tmp / 'launch.log').read_text(errors='replace'))
            cmd('release volup')
            intact()
            tap('a', 'Host')
            tap('right', 'Join')
            tap('a', 'Wireless')
            tap('b', 'Join')
            tap('left', 'Host')
            tap('a', 'Wireless')
            denied('Wireless', 'Multiplayer')
            tap('b', 'Host')
            tap('b', 'Multiplayer', 'Game')

            tap('a', 'Two Handhelds')
            tap('down', 'Phone or Computer')
            tap('a', 'Wi-Fi')
            tap('b', 'Multiplayer', 'Game')
            tap('a', 'Two Handhelds')
            tap('down', 'Phone or Computer')
            tap('a', 'Wi-Fi')
            denied('Wi-Fi', 'Multiplayer')
            tap('b', 'Multiplayer', 'Game')
            tap('a', 'Two Handhelds')
            tap('down', 'Phone or Computer')
            tap('down', 'USB Controller')
            denied()
            assert frame() == paused, 'solo game advanced during setup'

            cmd('tap b')
            wait(lambda: cmd('state')['game'] and frame() > paused + 4)
            intact()
            assert request(ctl / 'ctl.sock', 'quit').startswith('ok')
            wait(unloaded.exists)  # Positive control for STOP detection.
            wait(lambda: not cmd('state')['game'])
            assert not marker.exists()
            cmd('quit')
            assert launcher.wait(timeout=10) == 0
        except BaseException:
            print((tmp / 'launch.log').read_text(errors='replace')[-1200:], file=sys.stderr)
            print((tmp / f'{device}-diatom.log').read_text(errors='replace')[-1000:], file=sys.stderr)
            raise
        finally:
            for p in (launcher, diatom):
                if p.poll() is None:
                    p.terminate()
                p.wait(timeout=10)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='zn-pause-') as scratch:
        test(Path(scratch))
    print('Multiplayer desk: volume keys, role, cancellation, unavailable Wi-Fi and USB, same game resumed')
