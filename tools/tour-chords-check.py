#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-tour-chords: MENU's two chords in the tutorial (src/tour.c, src/
menukeys.h) as a player meets them, on every handheld, in desk mode (src/
device/desk.h) in SDL's dummy window, over its control socket.

Settings says "Press MENU for settings". MENU+L1, the screenshot, there is MENU pressed too: the screenshot is
saved on the card and the step lands, as MENU alone does (the Brick test of
1.1.1-rc.3: the shot was taken and the tutorial stayed on Settings, as a
chord leaves no MENU press of its own). MENU alone still lands it. Lock the
Screen's MENU+L2 is its press and locks only the stage, and SELECT+START
held opens it.

And Settings on a unit without the MENU key its handheld prints (an R36S clone
with no FN): left waiting five seconds, or at a wrong press before that, it
offers the stick's press, where the handheld has one, and SELECT held. Either lands it, is kept, and opens MENU in
the lessons after it; the key itself pressed later takes the fact back and
leaves the button chosen. Where the board's device tree says it has none (the
RX6H's overlay), R3 is MENU from the start and lands Settings at once. build-native/zyperos must be built (make native)."""
import json
import os
import re
import shutil
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
# Every handheld in config/handhelds (tools/handhelds.py)
sys.path.insert(0, str(ROOT / 'tools'))
from handhelds import ids  # noqa: E402
DEVICES = tuple(ids())
# Far beyond the slowest runner's answer: reached only when it never comes
CEILING = 30
# A step takes no press in its first moments (src/tour.c), so that the last
# step's is not this one's too. The step's line is written after they began,
# so this long after the line was read, on any computer, they are over.
DEAF = int(re.search(r'^#define DEAF_MS +(\d+)', (ROOT / 'src/tour.c').read_text(), re.M)[1]) / 1000 + 0.01


def send(sock, line, timeout=10):
    """`line` sent; the socket its answer comes on"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    return s


def answer(s):
    out = b''
    while True:
        b = s.recv(4096)
        if not b:
            break
        out += b
    s.close()
    return json.loads(out.decode() or '{}')


def ask(sock, line, timeout=10):
    return answer(send(sock, line, timeout))


def ask_all(sock, *lines):
    """`lines` sent one behind the other, and only then their answers read:
    the launcher takes them in this order, with no frame of it spent on an
    answer between two of them"""
    for s in [send(sock, line) for line in lines]:
        answer(s)


def until(get, ok, secs=CEILING):
    end = time.time() + secs
    got = get()
    while not ok(got) and time.time() < end:
        time.sleep(0.02)
        got = get()
    return got


def acted(sock):
    """No key is held any more and two frames are drawn since: the launcher
    has done what the last press asks"""
    until(lambda: ask(sock, 'state').get('held'), lambda h: not h)
    ask(sock, 'wait-frames 2', CEILING)


def tap(sock, key):
    ask(sock, f'tap {key} 40')
    acted(sock)


def leave_game(sock, *menu):
    """Leave a Game: MENU, then X. MENU counts as it is let go, and its menu
    closes by itself 3 s later (TOUR_QUIT_WAIT_MS), so X goes right behind the
    let-go. With questions between the two, each a frame of the launcher, a
    busy computer spent those 3 s, X was a wrong press and the lesson stayed.
    `menu` is what lets MENU go where another button is MENU."""
    ask_all(sock, *(menu or ('press menu', 'release menu')), 'tap x 40')
    acted(sock)


class Steps:
    """The tutorial's steps as the launcher's log says them: `text`() is the
    log, `ended`() says that the launcher has gone"""

    def __init__(self, text, ended):
        self.text, self.ended = text, ended

    def now(self):
        said = [l for l in self.text().splitlines() if l.startswith('tour: the ') and l.endswith(' step')]
        return said[-1][len('tour: the '):-len(' step')] if said else None

    def to(self, name=None):
        """Until step `name` is on (None for any) and takes a press; the step
        that is on"""
        until(self.now, lambda s: (s == name if name else s) or self.ended())
        time.sleep(DEAF)
        return self.now()


def card(base):
    for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web'):
        (base / d).mkdir(parents=True)
    sfc = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
           if l.startswith('sys|') and l.split('|')[4] == 'SFC']
    (base / 'ZyperOS/systems.cfg').write_text(sfc[0] + '\n')
    (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    folder = base / 'Roms' / sfc[0].split('|')[2]
    folder.mkdir(parents=True)
    (folder / 'Alpha.sfc').touch()
    return dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
                ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
                ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
                ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'))


def chord(sock, key):
    """MENU held, `key` tapped under it, MENU let go"""
    ask(sock, 'press menu')
    ask(sock, f'tap {key} 40')
    until(lambda: ask(sock, 'state').get('held'), lambda h: h == ['menu'])
    ask(sock, 'wait-frames 2', CEILING)
    ask(sock, 'release menu')
    acted(sock)


def kept(base, key):
    """`key` in the device's database, None for none"""
    got = [v for f in (base / 'userdata').rglob('*.db') for v in settings(f, key)]
    return got[0] if got else None


def settings(path, key):
    try:
        with closing(sqlite3.connect(f'file:{path}?mode=ro', uri=True, timeout=5)) as c:
            return [str(v) for (v,) in c.execute('SELECT value FROM settings WHERE key=?', (key,))]
    except sqlite3.Error:
        return []


def no_menu_key(check, sock, said, now, to, base, stick):
    """Settings waiting, and answered with R3 (`stick`) or SELECT held"""
    offer = 'tour: another button offered for MENU'
    # Left waiting with the stick, and by a wrong press with SELECT
    if not stick:
        tap(sock, 'a')
    if not check(until(lambda: said(offer), bool),
                 f'{"left waiting" if stick else "at a wrong press"}, Settings offers another button'):
        return
    # Said as the frame begins: two on, the other button is MENU
    ask(sock, 'wait-frames 2', CEILING)

    button = 'r3' if stick else 'select'

    def hold():
        ask(sock, f'press {button}')
        if not stick:
            # Held until the pill says it is MENU, as a player does
            until(lambda: ask(sock, 'state').get('osd_done'), bool)

    if not stick:
        # A tap, however long a busy computer takes to read its let-go: the
        # hold's clock stands still meanwhile (a frame of a second made it MENU)
        ask(sock, 'menu-clock 0')
        tap(sock, 'select')
        ask(sock, 'menu-clock 1')
        # Landed, the button would be kept in the same frame, long before
        # the next step comes on
        check(now() == 'menu' and kept(base, 'menubutton') is None and
              said('menu: SELECT held as MENU, its pill up'),
              'SELECT let go too soon: its pill, and Settings still waiting')
    hold()
    ask(sock, f'release {button}')
    acted(sock)
    how = 'R3' if stick else 'SELECT held'
    if not check(to('quit') == 'quit', f'{how} lands Settings'):
        return
    check(until(lambda: kept(base, 'menubutton'), lambda v: v == button) == button and
          kept(base, 'menubutton.nokey') == '1', f'and is kept as the MENU Button of a unit with no MENU key '
          f'({kept(base, "menubutton")}, {kept(base, "menubutton.nokey")})')
    hold()
    leave_game(sock, f'release {button}')
    if not check(to('shot') == 'shot', f'Leave a Game: {how}, then X'):
        return
    tap(sock, 'menu')
    check(until(lambda: kept(base, 'menubutton.nokey'), lambda v: v is None) is None and
          kept(base, 'menubutton') == button, f'its MENU key pressed after all: the fact goes, {how} stays')


def run(device, tmp, how):
    """The tutorial on `device` from its start to Select, its results as
    (ok, what) pairs. A lesson that does not come ends it: every one after it
    would wait out CEILING too, and four of those, two minutes, hid which was
    the first behind the check's time limit. `how` Settings is landed:
    'chord', its screenshot's; 'menu', MENU alone; 'stick' or 'select', as on
    a unit with no MENU key; 'known', on one whose device tree says it has
    none."""
    res = []

    def check(ok, what):
        res.append((bool(ok), f'{device}: {what}'))
        return bool(ok)

    base = tmp / f'{device}-{how}'
    env = card(base)
    subprocess.run([str(BINARY), '--set', 'tour.done=0'], env=env, check=True, stdout=subprocess.DEVNULL)
    # The whole id: two handhelds share a start (r36s, r36splus), and their
    # runs go at once
    sock = Path(tempfile.gettempdir()) / f'zyperos-tchk-{os.getpid()}-{device}{how[:2]}.sock'
    if sock.exists():
        sock.unlink()
    (tmp / f'{base.name}-flags').mkdir()
    if how == 'known':
        (tmp / f'{base.name}-flags' / 'zyperos,no-menu-key').touch()
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(tmp / f'{base.name}-flags'),
               ZYPEROS_CTL_DIR=str(tmp / f'{base.name}-ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    logfile = tmp / f'{base.name}.log'
    log = open(logfile, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=log, stderr=subprocess.STDOUT)
    shots = base / 'Screenshots/ZyperOS'

    steps = Steps(logfile.read_text, lambda: p.poll() is not None)
    step, to = steps.now, steps.to

    try:
        until(lambda: sock.exists() or p.poll() is not None, bool)
        check(sock.exists(), 'the tutorial\'s control socket is up')
        if not sock.exists():
            return res, logfile.read_text()
        to()
        for key, then in (('a', 'welcome'), ('a', 'move'), ('right', None), ('left', 'a'), ('a', 'b'),
                          ('b', 'x'), ('x', 'fav'), ('a', 'menu')):
            tap(sock, key)
            if then and to(then) != then:
                break
        if not check(step() == 'menu', f'pressed through to Settings ({step()})'):
            return res, logfile.read_text()
        if how in ('stick', 'select'):
            no_menu_key(check, sock, lambda w: w in logfile.read_text(), step, to, base, how == 'stick')
            return res, logfile.read_text()
        if how == 'known':
            check(kept(base, 'menubutton') == 'r3' and kept(base, 'menubutton.nokey') == '1',
                  'its device tree says no MENU key: R3 is MENU, kept')
            ask(sock, 'tap r3 40')
            check(to('quit') == 'quit', f'R3 lands Settings at once ({step()})')
            time.sleep(0.4)
            ask(sock, 'tap menu 40')
            check(until(lambda: kept(base, 'menubutton.nokey'), lambda v: v == '0') == '0',
                  'its MENU key pressed after all: the tree is not believed again')
            return res, logfile.read_text()
        if how == 'menu':
            tap(sock, 'menu')
            check(to('quit') == 'quit', f'MENU alone lands Settings ({step()})')
            check(not shots.is_dir() or not list(shots.glob('*.png')), 'and takes no screenshot')
            return res, logfile.read_text()
        chord(sock, 'l1')
        got = until(lambda: sorted(shots.glob('ZyperOS *.png')) if shots.is_dir() else [], lambda l: l)
        check(len(got) == 1, f'MENU+L1 in Settings saves the screenshot ({[g.name for g in got]})')
        if not check(to('quit') == 'quit', f'and lands Settings, as MENU is pressed with it ({step()})'):
            return res, logfile.read_text()
        leave_game(sock)
        if not check(to('shot') == 'shot', f'Leave a Game, MENU and X, then Take a Screenshot ({step()})'):
            return res, logfile.read_text()
        chord(sock, 'l1')
        if not check(to('lock') == 'lock', f'MENU+L1 is its press, then Lock the Screen ({step()})'):
            return res, logfile.read_text()
        got = until(lambda: sorted(shots.glob('ZyperOS *.png')), lambda l: len(l) == 2)
        check(len(got) == 2, f'and it saves a second screenshot ({[g.name for g in got]})')
        chord(sock, 'l2')
        if not check(to('unlock') == 'unlock', f'MENU+L2 is Lock the Screen\'s press ({step()})'):
            return res, logfile.read_text()
        check(not any(l.startswith('lock: ') for l in logfile.read_text().splitlines()),
              'and locks only the stage: the launcher\'s lock never comes')
        # Held until Select comes, then let go, as a player watching the bar
        # does: the launcher times the hold by its own frames, as the lock
        # screen's bar fills. Held a fixed 2.4 s, a launcher whose frames came
        # 470 ms apart saw 1958 ms of it, then the let-go in the same late
        # frame, and it stayed shut.
        ask(sock, 'press select+start')
        got = to('select')
        ask(sock, 'release select+start')
        check(got == 'select', f'SELECT+START held opens it, Select comes ({got})')
        return res, logfile.read_text()
    finally:
        try:
            ask(sock, 'quit')
            p.wait(timeout=10)
        except Exception:
            pass
        if p.poll() is None:
            p.kill()
            p.wait()
        log.close()
        if sock.exists():
            sock.unlink()


def main():
    if not BINARY.is_file():
        print('check-tour-chords: build-native/zyperos missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-tchk-'))
    # A handheld with a stick to press and one with none, for a unit with no
    # MENU key: the rule is src/menubutton.h's, on every one in its own check
    runs = [(d, 'chord') for d in DEVICES] + [('brick', 'menu'), ('r36s', 'stick'), ('r36s', 'select'),
                                              ('r36s', 'known'),
                                              ('pixel2', 'select')]
    fails = 0
    try:
        with ThreadPoolExecutor(max_workers=len(runs)) as ex:
            # Each said as it ends, so a check that is stopped has said them
            for f in as_completed([ex.submit(run, d, tmp, how) for d, how in runs]):
                res, log = f.result()
                bad = [w for ok, w in res if not ok]
                for ok, what in res:
                    print(f'  {"ok  " if ok else "FAIL"} {what}')
                if bad:
                    fails += len(bad)
                    print(log[-2000:])
                sys.stdout.flush()
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'tour-chords: {"all passed" if not fails else f"{fails} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
