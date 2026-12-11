#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-stickcal-try: whatever Zyper does in Try It, the stick calibration
is what it was (DESIGN.md 11.74). Held 5 s past the run line he falls
asleep, or flies off in his cape and comes back; none of it may reach the
gains the calibration saved.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, on the README's demonstration card, twice from a fresh
card, the two walks alike up to Try It:
  - MENU, R1 to the System tab, down to Sticks, A: the measure. Both sticks
    let go for the rest; then each stick visits its eight ways one after
    another, each at a reach of its own as a real stick's sides are, three
    times round, and is let go: the hold, and the next. The calibration
    keeps the reaches and gives the gains, and Try It opens. (The card has
    Auto Off off: it counts buttons, and the walk moves only the sticks.)
  - In Try It, the first walk holds the left stick down past the run line
    until Zyper is asleep (desk's `state` says his mode as Try It's
    cursor), lets go, pushes it right until he has stretched and stands,
    holds it up until he has flown off and is away, and lets go until he is
    back on his feet; the second walk pushes the same ways for under the
    hold, so none of it happens. Both press Y twice (the gains of before, then the
    calibration's again) and A to leave.
  - Both then say the same: the gains the stand-in reader was given last
    (desk's `state`, "stick_gains", as a handheld's driver would hold
    them), and the reaches the card's database keeps (stick.x.neg ...
    stick.ry.pos), the ones the next start gives again.
Every wait is for an event (tools/deskwalk.py): a line the measure draws,
Zyper's mode as Try It says it, or the panel a key lands on.

    python3 tools/stickcal-try-check.py          (make check-stickcal-try, after make native)
    python3 tools/stickcal-try-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
fails = []

# Zyper's modes as Try It's cursor says them (src/stickhero.h's sh_mode)
PLAY, SLEEP, WAKE, CAPE, FLY, AWAY, BACK = range(7)
FULL = 1800
# Each stick's eight ways (right, then round), each at its own reach: a
# short side as the R36S's are
REACH = {'l': [1800, 1700, 1500, 1650, 1300, 1600, 1420, 1750],
         'r': [1240, 1650, 1580, 1700, 1800, 1500, 1630, 1690]}
WAYS = [(1, 0), (1, -1), (0, -1), (-1, -1), (-1, 0), (-1, 1), (0, 1), (1, 1)]


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


dw = module('deskwalk', ROOT / 'tools/deskwalk.py')


def reaches(db):
    """The stick keys the card's database keeps"""
    if not db.exists():
        return {}
    with closing(sqlite3.connect(db)) as c, c:
        rows = c.execute("SELECT key, value FROM settings WHERE key LIKE 'stick.%' ORDER BY key").fetchall()
    return dict(rows)


class Start:
    """One launcher on `card` as the R36S, desk mode"""

    def __init__(self, binary, desk, tmp, card, name):
        self.sock = Path(tempfile.gettempdir()) / f'zyperos-sctry-{os.getpid()}-{name}.sock'
        if self.sock.exists():
            self.sock.unlink()
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(tmp / f'{name}-flags'),
                   ZYPEROS_CTL_DIR=str(tmp / f'{name}-ctl'),
                   ZYPEROS_DIATOM_SOCKET=str(tmp / f'{name}-d.sock'),
                   ZYPEROS_DIATOM_PIDFILE=str(tmp / f'{name}-diatom.pid'))
        (tmp / f'{name}-flags').mkdir(exist_ok=True)
        env.pop('ZYPEROS_HEADLESS', None)
        self.log = tmp / f'{name}.log'
        self.out = open(self.log, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', 'r36s'], env=env,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def stick(self, s, x, y):
        """Stick `s` (l or r) put at x, y, then the launcher's loop round
        twice: a pass has read it (tools/deskwalk.py's rows())"""
        dw.ask(self.sock, f'stick {s} {int(x)} {int(y)}')
        self.walk.state()
        self.walk.state()

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        if self.sock.exists():
            self.sock.unlink()


def drew(w, line):
    return dw.until(lambda: line in w.drawn() or w.proc.poll() is not None) and line in w.drawn()


def measure(s, name):
    """MENU > System > Sticks, and both sticks measured: Try It up"""
    w = s.walk
    ok = w.up() and w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') != '')
    for _ in range(8):
        if w.at('System'):
            break
        w.step('r1', None)
    ok = ok and w.at('System') and w.to('down', 'Sticks', 'System', most=24)
    check(ok, f'{name}: MENU > System > Sticks')
    if not ok:
        return False
    # A: the measure. Its rest and its last hold say their lines only while
    # they last, which a loaded runner may not draw before they end (both
    # sticks are let go here); a spin's line stays until the stick goes round
    w.press('a')
    for side, line in (('l', 'Spin the left stick all the way round.'),
                       ('r', 'Spin the right stick all the way round.')):
        if not drew(w, line):
            check(False, f'{name}: "{line}"')
            return False
        for _ in range(3):
            for (dx, dy), r in zip(WAYS, REACH[side]):
                k = r / (2 ** 0.5) if dx and dy else r
                s.stick(side, dx * k, dy * k)
        s.stick(side, 0, 0)
    check(dw.until(lambda: w.at('Try It') or w.proc.poll() is not None) and w.at('Try It'),
          f'{name}: both sticks measured and kept, Try It up')
    return w.at('Try It')


def mode_is(w, m, seen):
    """Zyper in mode `m` as Try It says it; every mode said on the way is
    kept in `seen`"""
    def at():
        c = w.state().get('cursor')
        seen.add(c)
        return c == m
    return dw.until(lambda: at() or w.proc.poll() is not None) and at()


def try_it(s, name, secret):
    """Try It's pushes, with Zyper's secret or with the same pushes too
    short for it; the modes Zyper was seen in"""
    w = s.walk
    seen = set()
    if secret:
        # The modes that last until the walk moves the stick are waited for:
        # asleep while it is let go, away while it is held up, and back on
        # his feet; the ones between pass by themselves and are only noted
        s.stick('l', 0, FULL)
        slept = mode_is(w, SLEEP, seen)
        s.stick('l', 0, 0)
        s.stick('l', FULL, 0)
        woke = slept and mode_is(w, PLAY, seen)
        s.stick('l', 0, 0)
        s.stick('l', 0, -FULL)
        away = mode_is(w, AWAY, seen)
        s.stick('l', 0, 0)
        back = away and mode_is(w, PLAY, seen)
        check(slept and woke, f'{name}: held down he slept, and a push woke him')
        check(away and back, f'{name}: held up he flew off, and let go he came back (modes seen {sorted(seen)})')
    else:
        for x, y in ((0, FULL), (0, 0), (FULL, 0), (0, 0), (0, -FULL), (0, 0)):
            s.stick('l', x, y)
            seen.add(w.state().get('cursor'))
        check(seen == {PLAY}, f'{name}: the same pushes, under the hold: nothing more ({sorted(seen)})')
    # Y: the gains of before; Y: the calibration's again; A leaves
    for _ in range(2):
        w.press('y')
        w.state()
        w.state()
    return w.step('a', 'System') and w.at('System')


def walk(binary, desk, tmp, base, secret):
    name = 'with his secret' if secret else 'without it'
    card = tmp / ('egg' if secret else 'plain')
    shutil.copytree(base, card, symlinks=True)
    s = Start(binary, desk, tmp, card, 'egg' if secret else 'plain')
    gains = None
    try:
        if measure(s, name):
            check(try_it(s, name, secret), f'{name}: A leaves Try It for MENU > System')
            gains = s.walk.state().get('stick_gains')
    except OSError as e:
        check(False, f'{name}: the launcher answered its socket ({e})')
    finally:
        s.stop()
    return gains, reaches(card / 'userdata/zyperos.db')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-stickcal-try: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-sctry-'))
    try:
        base = tmp / 'base'
        rs.demo_card(base, None, {'artwork': {}})
        desk.card_sounds(base)
        # Auto Off counts buttons, not the sticks, and the walk drives the
        # sticks alone for long stretches: off on this card
        for kv in ('tour.done=1', 'autooff=0'):
            subprocess.run([str(binary), '--set', kv], env=desk.card_env(base, None), check=True,
                           stdout=subprocess.DEVNULL)
        print('as the r36s, the calibration and Try It with Zyper\'s secret:')
        g1, k1 = walk(binary, desk, tmp, base, True)
        print('as the r36s, the same calibration and Try It without it:')
        g2, k2 = walk(binary, desk, tmp, base, False)
        print('the calibration:')
        check(len(k1) == 8 and k1 == k2, f'the database keeps the same reaches with it and without ({k1} / {k2})')
        check(g1 is not None and g1 == g2, f'the reader was given the same gains last with it and without ({g1} / {g2})')
        check(g1 is not None and any(g != 100 for g in g1), f'...the calibration\'s, not the measure\'s 100 ({g1})')
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-stickcal-try: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: Zyper asleep or flying off in Try It leaves the calibration as it was: the same reaches kept '
          'and the same gains given as without it')
    return 0


if __name__ == '__main__':
    sys.exit(main())
