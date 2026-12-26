#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Link Cable's Join asks for the host's code on the number pad
(DESIGN.md 11.5, 11.72): four digits, so a phone's keys, not the whole
keyboard.

    make check-link-code          (after make native; builds Diatom and its stub)
    python3 tools/link-code-check.py --device brick --shots DIR
        as those handhelds alone, and the panel saved in DIR/<device>.png
        as the code's entry opens over the paused game

The real launcher in desk mode's dummy window on tools/desk's sample card,
with Diatom's desktop build as the resident and its stub core standing in
for Gambatte, as check-coreopts-x runs it, and desk mode's stand-in for the
Wi-Fi's joiner (ZYPEROS_DESK_LINK_WIFI, src/link_screen.c): its scan finds a
host, Pixel 2 0C11, and its join says the network and the password in the
log and waits. As the Pixel 2, the Smart Pro (a wide canvas) and the R36S
Plus (a square one): a Game Boy game runs, MENU, Link Cable, Join, the host
found; A on it opens the number pad, titled with the host's name, on 1
(tools/desk's `state`: the pad's title and the key under the focus);
  - its moves: Right 2, Right 3, Right round to 1, Left round to 3, Down 6,
    9, OK, Down round to 3, Up round to OK, Left 0, Left Delete, Left
    round to OK, Down round to 3;
  - MENU leaves it with nothing joined, back on the page; A opens it again,
    on 1 and empty;
  - the entry: 4, 8 and 9 typed with A, B deletes the 9, 2 typed; START with
    three digits joins nothing and the pad stays; X, Y, L1 and R1 do
    nothing (X is no Quit here, as on the page); 1 typed, A on a fifth digit
    takes nothing, START joins the host's network with the password made of
    the four digits typed, zyperlink4821, and the page is back;
and the whole keyboard is never drawn (its Cursor line). Every wait is for
an event (tools/deskwalk.py). Skips without SDL2 or a built launcher.
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
HOST = 'Pixel 2 0C11'
SSID = 'ZyperOS-Link-' + HOST
TITLE = 'Code shown on ' + HOST
ROW = 'Link Cable'
DEVICES = ('pixel2', 'smartpro', 'r36splus')
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


dw = module('deskwalk', ROOT / 'tools/deskwalk.py')


def gb_rom():
    return module('gblink_rom', ROOT / 'tools/gblink-rom.py').rom()


def open_game(ctl, path, core):
    """px2-open's open (src/ctl.h) on the launcher's channel: the game runs"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(20)
    s.connect(str(ctl / 'ctl.sock'))
    s.sendall(f'open\tpath={path}\tcore={core}\n'.encode())
    line = s.makefile().readline().strip()
    s.close()
    return line


def pad_at(w, focus):
    """The number pad up, the focus on `focus`"""
    return w.at(TITLE, focus)


def walk(w, logp, device, shots):
    """The page, Join, the pad: its moves, MENU, its entry"""
    def log():
        return logp.read_text(errors='replace')

    if not check(dw.until(lambda: w.at(None, ROW)), f'{device}: the in-game menu, on its Link Cable row'):
        return
    if not check(w.step('a', ROW), f'{device}: A opens the Link Cable page'):
        return
    # Host and Join, the cursor on one of them: Join
    if w.state().get('cursor') == 0:
        w.press('right')
        dw.until(lambda: w.state().get('cursor') == 1)
    w.press('a')
    if not check(dw.until(lambda: HOST in w.drawn()), f'{device}: Join finds {HOST} (desk mode\'s stand-in)'):
        return
    w.press('a')
    opened = dw.until(lambda: TITLE in w.drawn())
    if shots and opened:
        dw.until(lambda: pad_at(w, '1'), 5)
        time.sleep(0.4)   # the panel's opening motion done: a still frame
        shots.mkdir(parents=True, exist_ok=True)
        dw.ask(w.sock, f'shot {shots / (device + ".png")}')
    if not check(pad_at(w, '1') or dw.until(lambda: pad_at(w, '1')),
                 f'{device}: A on the host opens the number pad, "{TITLE}", on 1 '
                 f'(state {w.state().get("screen")!r} on {w.state().get("focus")!r})'):
        return

    for key, want in (('right', '2'), ('right', '3'), ('right', '1'), ('left', '3'), ('down', '6'),
                      ('down', '9'), ('down', 'OK'), ('down', '3'), ('up', 'OK'), ('left', '0'),
                      ('left', 'Delete'), ('left', 'OK'), ('down', '3')):
        was = w.state().get('focus')
        check(w.step(key, TITLE, want), f'{device}: {key} from {was} is {want} (on {w.state().get("focus")!r})')

    check(w.step('menu', ROW, then=lambda: w.state().get('screen') == ROW),
          f'{device}: MENU leaves the pad, back on the page')
    check(SSID not in log(), f'{device}: ...with nothing joined')
    w.press('a')
    check(dw.until(lambda: pad_at(w, '1')), f'{device}: A opens it again, on 1')

    def settle():
        """The pad's loop round twice: the press before is acted on
        (tools/deskwalk.py's rows)"""
        w.state()
        w.state()

    def moves(*steps):
        """Each (key, the key the focus lands on), each waited for"""
        return all(w.step(k, TITLE, want) for k, want in steps)

    def typed(*steps):
        ok = moves(*steps)
        w.press('a')
        settle()
        return ok

    check(typed(('down', '4')) and typed(('down', '7'), ('right', '8')) and typed(('right', '9')),
          f'{device}: 4, 8 and 9 typed with A')
    w.press('b')
    settle()
    check(typed(('up', '6'), ('up', '3'), ('left', '2')), f'{device}: B, then 2 typed')
    w.press('start')
    settle()
    for k in ('x', 'y', 'l1', 'r1'):
        w.press(k)
        settle()
    check(moves(('left', '1')), f'{device}: the pad still up after START on three digits and X, Y, L1, R1')
    check('desk mode joins' not in log() and 'X on the page, Quit' not in log(),
          f'{device}: ...nothing joined, and X no Quit')
    w.press('a')                     # 1: the fourth
    settle()
    w.press('a')                     # a fifth: no room
    settle()
    w.press('start')
    want = f'link: desk mode joins {SSID} with the password zyperlink4821'
    check(dw.until(lambda: want in log()), f'{device}: START joins {SSID} with zyperlink4821 '
          f'(the digits typed, the fifth not)')
    check(dw.until(lambda: w.at(ROW)), f'{device}: the pad closes onto the page')
    check(not any(x == 'Cursor' for x in w.drawn()), f'{device}: the whole keyboard never drawn')


def run(desk, tmp, device, shots):
    card = tmp / device / 'card'
    desk.make_card(card, device, False)
    desk.card_sounds(card)
    gb = card / 'Roms/Game Boy/ZyperOS Link Test.gb'
    gb.parent.mkdir(parents=True, exist_ok=True)
    gb.write_bytes(gb_rom())
    cores = tmp / device / 'cores'
    cores.mkdir()
    shutil.copy(STUB, cores / 'gambatte_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL[device]
    fb = tmp / device / 'fb'
    dsock = Path(tempfile.gettempdir()) / f'zlc-{os.getpid()}-{device}.sock'
    sock = Path(tempfile.gettempdir()) / f'zyperos-linkcode-{os.getpid()}-{device}.sock'
    ctl = Path(tempfile.gettempdir()) / f'zlc-{os.getpid()}-{device}-ctl'
    ctl.mkdir(mode=0o700)
    env = desk.card_env(card, None)
    # A pid file of its own: the launcher ends the Diatom that file names
    # before it starts another, and /tmp/diatom.pid may name another check's
    pidfile = tmp / device / 'diatom.pid'
    env.update(ZYPEROS_DIATOM_SOCKET=str(dsock), ZYPEROS_DIATOM_PIDFILE=str(pidfile),
               ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
               DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy')
    env.pop('ZYPEROS_DESK_LINK_CABLE', None)
    dlog_path, llog_path = tmp / device / 'diatom.log', tmp / device / 'launcher.log'
    dlog = open(dlog_path, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy'), stdout=dlog, stderr=subprocess.STDOUT)
    pidfile.write_text(f'{dp.pid}\n')      # as launch.sh notes it
    flags = tmp / device / 'flags'
    flags.mkdir()
    env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(ctl), ZYPEROS_DESK_LINK_WIFI=HOST)
    env.pop('ZYPEROS_HEADLESS', None)
    llog = open(llog_path, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    wk = dw.Walk(sock, p, llog_path)
    try:
        if not check(wk.up(), f'{device}: the launcher up'):
            return
        open_game(ctl, gb, 'gambatte')
        # The game's first frames (diatom/src/main.c's warmup line) and the
        # keys the game's, as check-loadstate and gblink-desk wait: a MENU
        # pressed before the launcher watches the game is no one's (on CI's
        # runner it was, and the menu never opened)
        check(dw.until(lambda: 'diatom: warmup ' in dlog_path.read_text(errors='replace') and
                       wk.state().get('game') is True),
              f'{device}: the Game Boy game runs on the stub core')
        dw.ask(sock, 'tap menu')
        check(dw.until(lambda: wk.state().get('focus') == 'Continue'),
              f'{device}: MENU opens the in-game menu (on {wk.state().get("focus")!r})')
        if not wk.to('down', ROW, most=16):
            check(False, f'{device}: the in-game menu has {ROW} (on {wk.state().get("focus")!r})')
            return
        walk(wk, llog_path, device, shots)
    finally:
        if p.poll() is None:
            try:
                dw.ask(sock, 'quit')
                p.wait(timeout=30)
            except (OSError, ValueError, subprocess.TimeoutExpired):
                p.kill()
                p.wait()
        if dp.poll() is None:
            dp.terminate()
            try:
                dp.wait(timeout=10)
            except subprocess.TimeoutExpired:
                dp.kill()
        llog.close()
        dlog.close()
        for f in (sock, dsock):
            if f.exists():
                f.unlink()
        shutil.rmtree(ctl, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--device', action='append', help=f'this handheld (more than once; default {", ".join(DEVICES)})')
    ap.add_argument('--shots', type=Path, help='save the panel in DIR/<device>.png as the code\'s entry opens')
    ap.add_argument('--binary', type=Path, help='this launcher, not build-native/zyperos')
    a = ap.parse_args()
    global BINARY
    if a.binary:
        BINARY = a.binary.resolve()
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-link-code: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    desk = module('desk', ROOT / 'tools/desk')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-linkcode-'))
    try:
        for device in a.device or DEVICES:
            print(f'{device}:')
            run(desk, tmp, device, a.shots.resolve() if a.shots else None)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'  logs kept in {tmp}')
    print('check-link-code:', f'FAIL {len(fails)}' if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
