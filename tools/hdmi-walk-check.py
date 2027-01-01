#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A display handover from the real launcher, without a DRM device.

Desk mode's display-change hook stands for the RG35XX SP's hotplug. Each
screen must return to launch.sh with the display flag, including a dark
lock and charging, without asking the handheld to power off (names as
arguments run those alone). A TV plugged
in while File Transfer takes a file waits for the file; one that goes does not.
"""
import importlib.machinery
import http.client
import importlib.util
import os
import socket
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import deskwalk as dw

import scratch

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos-transfer'
LYRIC = 'Handover line'
HALF = b'z' * 65536
# The newest first, as Album's Library shows them
ALBUM = ['Screenshots/SNES/Super Metroid (USA) 2026-11-20 09.12.40.png',
         'Screenshots/SNES/Super Metroid (USA) 2026-11-20 09.10.00.png']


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


class TransferWalk(dw.Walk):
    """Use the scratch launcher's real session. The drawing log lists each
    string only once, so it cannot tell us which PIN digits repeat."""
    def __init__(self, sock, log, env):
        self.channel, child = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        with child, log.open('w') as out:
            fd = child.fileno()
            proc = subprocess.Popen([str(BINARY), '--device', 'pixel2'], pass_fds=(fd,),
                                    env=dict(env, ZYPEROS_DESK_SOCK=str(sock), TRANSFER_WALK_FD=str(fd)),
                                    stdout=out, stderr=subprocess.STDOUT)
        super().__init__(sock, proc, log)

    def close(self):
        self.channel.close()
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)

    def sign_in(self):
        self.channel.settimeout(dw.CEILING)
        pin, port = self.channel.recv(64).split()
        h = http.client.HTTPConnection('127.0.0.1', int(port), timeout=dw.CEILING)
        try:
            h.request('POST', '/api/auth', pin)
            r = h.getresponse()
            r.read()
            if r.status != 200:
                raise RuntimeError(f'File Transfer sign-in returned HTTP {r.status}')
            return int(port), r.getheader('Set-Cookie').split(';')[0]
        finally:
            h.close()


def upload(w):
    """Half a file sent to File Transfer, with the connection still open."""
    port, cookie = w.sign_in()
    h = http.client.HTTPConnection('127.0.0.1', port, timeout=dw.CEILING)
    h.putrequest('PUT', '/api/file?p=roms/NES/hdmi-wait.nes')
    h.putheader('Cookie', cookie)
    h.putheader('Content-Length', str(2 * len(HALF)))
    h.endheaders()
    h.send(HALF)
    return h


def main():
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    resume = module('mp4resume_start', ROOT / 'tools/mp4resume-start.py')
    xfer = module('xferopen', ROOT / 'tools/xferopen-check.py')
    album = module('album_walk', ROOT / 'tools/album-walk-check.py')
    tmp = Path(scratch.folder('zyperos-hdmi-'))
    failures = []

    def run(name, setup=None, enter=None, repeat=False, sending=None):
        if sys.argv[1:] and name not in sys.argv[1:]:
            return
        card = tmp / name
        flags = tmp / (name + '-flags')
        flags.mkdir()
        rs.media_card(card)
        desk.card_sounds(card)
        sock = Path(tempfile.gettempdir()) / f'zy-hdmi-{os.getpid()}-{name}.sock'
        changed = tmp / (name + '-change')
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(tmp / (name + '-ctl')),
                   ZYPEROS_DIATOM_SOCKET=str(tmp / (name + '-diatom.sock')),
                   ZYPEROS_DIATOM_PIDFILE=str(tmp / (name + '-diatom.pid')),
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
            w = TransferWalk(sock, log, env)
            p = w.proc
            up = None
            try:
                ready = w.up() and (enter(w) if enter else w.at('systems'))
                if repeat and turn:
                    # A restart consumed the old marker before charging drew again,
                    # even when the boot's charging flag has been taken.
                    ready = ready and not (flags / 'zyperos_charge_display').exists()
                if ready and sending:
                    up = upload(w)
                    ready = dw.until(lambda: list(card.rglob('*hdmi-wait.nes*')), 10)
                if ready and sending == 'came':
                    changed.write_text('a TV')
                    time.sleep(2)
                    ready = p.poll() is None
                    if ready:
                        up.send(HALF)
                        ready = up.getresponse().status in (200, 201)
                elif ready:
                    changed.touch()
                ended = ready and dw.until(lambda: p.poll() is not None, 15)
                ok = (ended and p.returncode == 0 and (flags / 'zyperos_display').exists()
                      and not (flags / 'zyperos_poweroff').exists())
                if sending == 'came':
                    ok = ok and any(f.stat().st_size == 2 * len(HALF)
                                    for f in card.rglob('hdmi-wait.nes'))
                if repeat:
                    ok = ok and (flags / 'zyperos_charge_display').exists()
                print(f'  {"ok  " if ok else "FAIL"} {name}: handover from the screen' +
                      (' on restart' if turn else ''))
                if not ok:
                    failures.append(name)
                    print(w.text()[-1800:])
                    break
            finally:
                if up is not None:
                    up.close()
                w.close()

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

    def film(w):
        # A film's foot has no word for it: A's is Play while it stands
        return dw.until(lambda: {'Play', 'Rewind'} <= set(w.drawn()), 10)

    def library(w):
        # B from Now Playing goes back to MP4's Library, under it
        return playing(w) and w.press('b') and dw.until(lambda: w.at('MP4 / Library'), 10)

    def lyrics(w):
        # Up on the tape: the song's lyrics, its words beside it on the card
        return playing(w) and w.press('up') and dw.until(lambda: LYRIC in w.drawn(), 10)

    def words(card, flags, env):
        (card / resume.SONG).with_suffix('.lrc').write_text(f'[00:00.00]{LYRIC}\n[09:00.00]end\n')
        mp4(resume.SONG)(card, flags, env)

    def charging(card, flags, env):
        (flags / 'zyperos_charge_boot').touch()
        (flags / 'zyperos_charge_taken').touch()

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
        return (dw.cable_told(w, most=10) and dw.cable_choose(w) and
                dw.until(lambda: "xfer: the page's first frame" in w.text(), 15))

    def pictures(card, flags, env):
        for f in ALBUM:
            (card / f).parent.mkdir(parents=True, exist_ok=True)
            (card / f).write_bytes(album.PNG)
        subprocess.run([str(BINARY), '--set', 'startup_system=Album'], env=env, check=True,
                       stdout=subprocess.DEVNULL)

    def album_page(w):
        return w.at('systems') and w.step('a', 'Album Library', ALBUM[0])

    def album_picture(w):
        return album_page(w) and w.step('a', 'Album Viewer', ALBUM[0])

    def album_slides(w):
        return album_picture(w) and w.step('start', 'Album Slideshow', ALBUM[0])

    def album_button(w):
        # MENU, Shortcuts, A on a row: the page that waits for the button
        if not (album_page(w) and w.step('menu', 'Album') and w.to('down', 'Shortcuts', 'Album') and
                w.step('a', 'Shortcuts')):
            return False
        w.press('a')
        return dw.until(lambda: 'Press a button' in w.text(), 10)

    def immich(w):
        return to_menu_row(w, 'Connections', 'Immich') and w.step('a', 'Immich')

    try:
        run('home')
        run('lock', enter=lock)
        run('now-playing', setup=mp4(resume.SONG), enter=playing)
        run('mp4-library', setup=mp4(resume.SONG), enter=library)
        run('lyrics', setup=words, enter=lyrics)
        run('video', setup=mp4(resume.VIDEO), enter=film)
        run('album', setup=pictures, enter=album_page)
        run('album-picture', setup=pictures, enter=album_picture)
        run('album-slideshow', setup=pictures, enter=album_slides)
        run('album-shortcut', setup=pictures, enter=album_button)
        run('immich', setup=pictures, enter=immich)
        run('charging', setup=charging, enter=charge_view, repeat=True)
        run('update', setup=updater, enter=update_view)
        run('file-transfer', setup=transfer, enter=transfer_view)
        run('file-transfer-tv-came', setup=transfer, enter=transfer_view, sending='came')
        run('file-transfer-tv-went', setup=transfer, enter=transfer_view, sending='went')
    finally:
        if not failures:
            shutil.rmtree(tmp)
    if failures:
        print(f'check-hdmi-walk: {len(failures)} failed (logs in {tmp})')
        return 1
    print('ok: display handovers from home, lock, MP4, Album, charging, update and File Transfer')
    return 0


if __name__ == '__main__':
    sys.exit(main())
