#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Same Buttons end to end (DESIGN.md 11.43): the in-game menu's Player 2 row
and its one page on a game of a system in Same Buttons' list, every handheld.

    make check-samebuttons        (after make native; builds Diatom and its stub)

The real launcher in desk mode's dummy window on tools/desk's sample card,
with Diatom's desktop build as the resident and Diatom's stub core standing
in for the SNES's (snes9x2010, snes9x), on every handheld in
config/handhelds that desk mode runs (the Smart Pro is the Brick's board;
its page is in check-i18n-shots). An SNES game runs, MENU opens the in-game
menu:

  - the Game tab has a Player 2 row (the SNES has no phone's Player 2: Same
    Buttons alone gives it one, on every handheld);
  - Right on it turns Same Buttons on at once (the launcher says it, Diatom
    puts port 1 on port 0), Left turns it off;
  - A opens the page, the cursor on the one in force (Off): Right moves to
    Same Buttons, Right again goes round to Off (two choices, no phone),
    Left back to Same Buttons; A takes it (Diatom says so); B goes back to
    the menu on the Player 2 row;
  - Continue: the pop-up over the game says "Player 2" over "Same Buttons";
  - MENU, Left on the row, Continue: the pop-up says "Player 2" over "Off";
  - MENU, Right (on again), Quit; the game again: the page opens on Off
    (this play only), and Diatom has it off.

Each step reads the screen and focus (desk state) and the launcher's and
Diatom's logs. Skips without SDL2 or a built launcher. The phone's side (it
wins, the pop-up when it took player 2 from Same Buttons) is check-p2's, on
fakes, and Diatom's port 1 is check-diatom's (test/samebuttons.py).
"""
import importlib.machinery
import importlib.util
import json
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
fails = []
# Far beyond the slowest runner's answer: reached only when it never comes
CEILING = 30


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def ask(sock, line, timeout=30):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    s.shutdown(socket.SHUT_WR)
    out = b''
    while True:
        b = s.recv(65536)
        if not b:
            break
        out += b
    s.close()
    try:
        return json.loads(out.decode() or '{}')
    except ValueError:
        return {}


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def handhelds():
    """Every handheld in config/handhelds (tools/handhelds.py)"""
    sys.path.insert(0, str(ROOT / 'tools'))
    from handhelds import ids
    return ids()


def count(path, text):
    return path.read_text(errors='replace').count(text) if path.exists() else 0


def wait_count(path, text, n, timeout=CEILING):
    """Until `text` is in the log more than `n` times"""
    end = time.time() + timeout
    while time.time() < end:
        if count(path, text) > n:
            return True
        time.sleep(0.05)
    return False


def wait_state(sock, ok, timeout=CEILING):
    end = time.time() + timeout
    st = ask(sock, 'state')
    while not ok(st) and time.time() < end:
        time.sleep(0.05)
        st = ask(sock, 'state')
    return st


def tap(sock, key):
    """A press, and its let-go waited out: a press of a key still held is no
    press (desk's `state`, `held`)"""
    ask(sock, f'tap {key}')
    wait_state(sock, lambda s: not s.get('held'))


def open_game(ctl, path, core):
    """px2-open's open (src/ctl.h) on the launcher's channel: the game runs"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(20)
    s.connect(str(ctl / 'ctl.sock'))
    s.sendall(f'open\tpath={path}\tcore={core}\n'.encode())
    line = s.makefile().readline().strip()
    s.close()
    return line


def game_runs(ctl, dlog, game, core, device):
    """The game opened, until Diatom reads keys: from its first frames on,
    which it says, later than the display is the game's (`game` in desk's
    `state`)"""
    loads, warm = count(dlog, 'retro_load_game'), count(dlog, 'diatom: warmup ')
    open_game(ctl, game, core)
    ok = wait_count(dlog, 'retro_load_game', loads) and wait_count(dlog, 'diatom: warmup ', warm)
    check(ok, f'{device}: the SNES game runs on the stub core')
    return ok


def menu_to_row(sock, device, row='Player 2'):
    """MENU over the running game, then Down to `row`: true when the cursor
    is on it. The menu is open once the display is the launcher's again
    (desk state's game false) and the Game tab is drawn, so no press goes to
    the game instead; each Down is waited for on the row it goes to"""
    wait_state(sock, lambda s: s.get('game') is True)
    # The display is the game's before Diatom goes on, and as it goes on it
    # drops what was pressed until then: its frames say that it has
    ask(sock, 'wait-frames 2')
    tap(sock, 'menu')
    st = wait_state(sock, lambda s: s.get('game') is False and s.get('screen') == 'Game' and s.get('focus'))
    for _ in range(16):
        was = st.get('cursor')
        if st.get('focus') == row:
            break
        tap(sock, 'down')
        st = wait_state(sock, lambda s: s.get('cursor') != was)
    # Not the row of the menu before, still in `state` while the game has it
    return st.get('game') is False and st.get('screen') == 'Game' and st.get('focus') == row


def run(desk, tmp, device):
    card = tmp / device / 'card'
    desk.make_card(card, device, False)
    desk.card_sounds(card)
    game = card / 'Roms/SNES/Same Buttons Test.sfc'
    game.parent.mkdir(parents=True, exist_ok=True)
    game.write_bytes(bytes(range(256)) * 256)
    cores = tmp / device / 'cores'
    cores.mkdir()
    for core in ('snes9x2010', 'snes9x'):
        shutil.copy(STUB, cores / f'{core}_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL[device]
    fb, dsock = tmp / device / 'fb', Path(tempfile.gettempdir()) / f'zsb-{os.getpid()}-{device}.sock'
    sock = Path(tempfile.gettempdir()) / f'zyperos-samebuttons-{os.getpid()}-{device}.sock'
    ctl = Path(tempfile.gettempdir()) / f'zsb-{os.getpid()}-{device}-ctl'
    ctl.mkdir(mode=0o700)
    env = desk.card_env(card, None)
    # A pid file of its own: the launcher ends the Diatom that file names
    # before it starts another, and /tmp/diatom.pid may name another check's
    pidfile = tmp / device / 'diatom.pid'
    env.update(ZYPEROS_DIATOM_SOCKET=str(dsock), ZYPEROS_DIATOM_PIDFILE=str(pidfile),
               ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
               DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy')
    dlog_path, llog_path = tmp / device / 'diatom.log', tmp / device / 'launcher.log'
    dlog = open(dlog_path, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy'), stdout=dlog, stderr=subprocess.STDOUT)
    pidfile.write_text(f'{dp.pid}\n')      # as launch.sh notes it
    # Diatom is up before the launcher, as on a handheld: desk mode has no
    # /proc to see one still starting in, so an open that comes before it
    # listens has the launcher start its own, and this log says nothing
    check(wait_count(dlog_path, 'proto: listening on', 0, 30), f'{device}: Diatom is up')
    flags = tmp / device / 'flags'
    flags.mkdir()
    env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(ctl))
    env.pop('ZYPEROS_HEADLESS', None)
    llog = open(llog_path, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    on_l, off_l = 'player 2: same buttons on', 'player 2: same buttons off'
    on_d, off_d = 'diatom: same buttons on, port 1 is port 0', 'diatom: same buttons off'
    said_on = 'player 2: said over the game: Player 2 / Same Buttons'
    said_off = 'player 2: said over the game: Player 2 / Off'
    try:
        end = time.time() + CEILING
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        wait_state(sock, lambda s: s.get('screen'))
        if not game_runs(ctl, dlog_path, game, 'snes9x2010', device):
            return
        check(menu_to_row(sock, device), f'{device}: an SNES game\'s Game tab has the Player 2 row')

        # Right and Left on the row: Same Buttons on and off at once
        n_on, n_off, d_on, d_off = (count(llog_path, on_l), count(llog_path, off_l),
                                    count(dlog_path, on_d), count(dlog_path, off_d))
        tap(sock, 'right')
        check(wait_count(llog_path, on_l, n_on) and wait_count(dlog_path, on_d, d_on),
              f'{device}: Right on the row turns Same Buttons on, port 1 on port 0')
        tap(sock, 'left')
        check(wait_count(llog_path, off_l, n_off) and wait_count(dlog_path, off_d, d_off),
              f'{device}: Left turns it off')

        # The page: the choices at its top, the cursor on the one in force
        tap(sock, 'a')
        st = wait_state(sock, lambda s: s.get('screen') == 'Player 2' and s.get('focus'))
        check(st.get('screen') == 'Player 2' and st.get('focus') == 'Off',
              f'{device}: A opens the page on Off, the one in force (on "{st.get("focus")}")')
        walk = []
        for key in ('right', 'right', 'left'):
            was = ask(sock, 'state').get('cursor')
            tap(sock, key)
            walk.append(wait_state(sock, lambda s: s.get('cursor') != was).get('focus', ''))
        check(walk == ['Same Buttons', 'Off', 'Same Buttons'],
              f'{device}: Right, Right, Left: Same Buttons, round to Off (no phone here), Same Buttons '
              f'({walk})')
        n_on, d_on = count(llog_path, on_l), count(dlog_path, on_d)
        tap(sock, 'a')
        check(wait_count(llog_path, on_l, n_on) and wait_count(dlog_path, on_d, d_on),
              f'{device}: A takes Same Buttons, at once')
        tap(sock, 'b')
        st = wait_state(sock, lambda s: s.get('screen') != 'Player 2' and s.get('focus') == 'Player 2')
        check(st.get('focus') == 'Player 2', f'{device}: B goes back to the menu on the Player 2 row')

        # Continue: the pop-up
        n = count(llog_path, said_on)
        tap(sock, 'b')
        check(wait_count(llog_path, said_on, n),
              f'{device}: as the game goes on, the pop-up says Player 2 over Same Buttons')
        n_off, n = count(llog_path, off_l), count(llog_path, said_off)
        check(menu_to_row(sock, device), f'{device}: MENU, the Player 2 row again')
        tap(sock, 'left')
        check(wait_count(llog_path, off_l, n_off), f'{device}: Left turns it off')
        tap(sock, 'b')
        check(wait_count(llog_path, said_off, n),
              f'{device}: as the game goes on, the pop-up says Player 2 over Off')

        # This play only: on, Quit, the game again, off
        n_on = count(llog_path, on_l)
        check(menu_to_row(sock, device), f'{device}: MENU, the Player 2 row once more')
        tap(sock, 'right')
        check(wait_count(llog_path, on_l, n_on), f'{device}: Right turns it on before Quit')
        tap(sock, 'x')
        st = wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'))
        check(st.get('screen') in ('games', 'systems'), f'{device}: X quits the game')
        if not game_runs(ctl, dlog_path, game, 'snes9x2010', device):
            return
        check(menu_to_row(sock, device), f'{device}: the game again, its Player 2 row')
        tap(sock, 'a')
        st = wait_state(sock, lambda s: s.get('screen') == 'Player 2' and s.get('focus'))
        check(st.get('focus') == 'Off',
              f'{device}: the page opens on Off: Same Buttons was this play\'s alone (on "{st.get("focus")}")')
        tap(sock, 'b')
        wait_state(sock, lambda s: s.get('screen') != 'Player 2')
        tap(sock, 'x')
        wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'))
    finally:
        if p.poll() is None:
            ask(sock, 'quit')
            try:
                p.wait(timeout=30)
            except subprocess.TimeoutExpired:
                p.kill()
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
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-samebuttons: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-samebuttons-'))
    try:
        # Every handheld desk mode runs (tools/desk's PANEL); the Smart Pro
        # is the Brick's board, its page in check-i18n-shots
        for device in [d for d in handhelds() if d in desk.PANEL]:
            print(f'{device}:')
            run(desk, tmp, device)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'  logs kept in {tmp}')
    print('check-samebuttons:', f'FAIL {len(fails)}' if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
