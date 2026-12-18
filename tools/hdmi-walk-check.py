#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A display handover from the real launcher, without a DRM device.

Desk mode's display-change hook stands for the RG35XX SP's hotplug. Each
screen must return to launch.sh with the display flag, including a dark
lock and charging, without asking the handheld to power off.
"""
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import deskwalk as dw

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def to_menu_row(w, tab, row):
    if not w.step('menu', then=lambda: w.state().get('screen') not in ('', 'systems', 'games')):
        return False
    for _ in range(8):
        if w.at(tab):
            break
        was = w.state().get('screen')
        w.step('r1', then=lambda: w.state().get('screen') != was)
    return w.at(tab) and w.to('down', row, tab, most=24)


def main():
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    resume = module('mp4resume_start', ROOT / 'tools/mp4resume-start.py')
    xfer = module('xferopen', ROOT / 'tools/xferopen-check.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-hdmi-'))
    failures = []

    def run(name, setup=None, enter=None, repeat=False):
        card = tmp / name
        flags = tmp / (name + '-flags')
        flags.mkdir()
        rs.media_card(card)
        desk.card_sounds(card)
        sock = Path(tempfile.gettempdir()) / f'zy-hdmi-{os.getpid()}-{name}.sock'
        changed = tmp / (name + '-change')
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(tmp / (name + '-ctl')),
                   ZYPEROS_DIATOM_SOCKET=str(tmp / (name + '-diatom.sock')),
                   ZYPEROS_MP4_SOCKET=str(tmp / (name + '-mp4.sock')),
                   ZYPEROS_DESK_DISPLAY_CHANGE=str(changed))
        env.pop('ZYPEROS_HEADLESS', None)
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True,
                       stdout=subprocess.DEVNULL)
        if setup:
            setup(card, flags, env)
        for turn in range(2 if repeat else 1):
            log = tmp / f'{name}-{turn}.log'
            changed.unlink(missing_ok=True)
            (flags / 'zyperos_display').unlink(missing_ok=True)
            with log.open('w') as out:
                p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env,
                                     stdout=out, stderr=subprocess.STDOUT)
                w = dw.Walk(sock, p, log)
                try:
                    ready = w.up() and (enter(w) if enter else w.at('systems'))
                    if ready:
                        changed.touch()
                    ended = ready and dw.until(lambda: p.poll() is not None, 15)
                    ok = (ended and p.returncode == 0 and (flags / 'zyperos_display').exists()
                          and not (flags / 'zyperos_poweroff').exists())
                    if repeat:
                        ok = ok and (flags / 'zyperos_charge_display').exists()
                    print(f'  {"ok  " if ok else "FAIL"} {name}: handover from the screen' +
                          (' on restart' if turn else ''))
                    if not ok:
                        failures.append(name)
                        print(w.text()[-1800:])
                        break
                finally:
                    if p.poll() is None:
                        p.kill()
                    p.wait()
                    sock.unlink(missing_ok=True)

    def lock(w):
        if not w.at('systems'):
            return False
        dw.ask(w.sock, 'press menu')
        dw.ask(w.sock, 'tap l2 40')
        locked = dw.until(lambda: 'lock: locked' in w.text(), 10)
        dw.ask(w.sock, 'release menu')
        return locked

    def mp4(path):
        return lambda card, flags, env: resume.row(card, f'playing\talbum\t42.0\t{path}', True)

    def playing(w):
        return dw.until(lambda: 'Paused' in w.drawn(), 10)

    def charging(card, flags, env):
        (flags / 'zyperos_charge_boot').touch()

    def charge_view(w):
        return dw.until(lambda: 'charging: the charging screen' in w.text(), 5)

    def updater(card, flags, env):
        program = card / 'ZyperOS/zyperos-update'
        program.write_text('#!/bin/sh\nexit 0\n')
        program.chmod(0o755)

    def update_view(w):
        return to_menu_row(w, 'System', 'System Update') and w.press('a') and dw.until(
            lambda: any('look for updates' in s.lower() or 'without System Update' in s or
                        'Look for Updates' in s or 'Looking for updates' in s or
                        'System and ZyperOS' in s for s in w.drawn()), 10)

    def transfer(card, flags, env):
        root = card / 'cable'
        xfer.cable(root, True, 'configured', True, True)
        env['ZYPEROS_DESK_CABLE'] = str(root)

    def transfer_view(w):
        if not dw.until(lambda: w.at('Computer Connected'), 10):
            return False
        was = w.state().get('cursor')
        return (w.step('right', 'Computer Connected', then=lambda: w.state().get('cursor') != was) and
                w.press('a') and dw.until(lambda: "xfer: the page's first frame" in w.text(), 15))

    try:
        run('home')
        run('lock', enter=lock)
        run('now-playing', setup=mp4(resume.SONG), enter=playing)
        run('video', setup=mp4(resume.VIDEO), enter=playing)
        run('charging', setup=charging, enter=charge_view, repeat=True)
        run('update', setup=updater, enter=update_view)
        run('file-transfer', setup=transfer, enter=transfer_view)
    finally:
        if not failures:
            shutil.rmtree(tmp)
    if failures:
        print(f'check-hdmi-walk: {len(failures)} failed (logs in {tmp})')
        return 1
    print('ok: display handovers from home, lock, MP4, charging, update and File Transfer')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
