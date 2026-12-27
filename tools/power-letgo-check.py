#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-power-letgo: POWER let go after a screen threw its input away, on the
real launcher in desk mode's dummy window (check-powerlock's launcher and
card). A screen that opens or a start flushes what the buttons queued, and the
engine every screen reads forgets what was held (src/inengine.h, ie_forget);
POWER's own state (src/platform.c, g_power) is shared with the watch over a
game and is not forgotten, so its let-go has to reach it all the same.

- A start a charger made, on Press: POWER held on the charging screen starts
  ZyperOS, the hand lets go on the home, and the next press turns the handheld
  off, to the charging screen again with the charger still in. On an R36S that press did nothing, and the one after it worked.
- Hold: POWER goes down, MENU opens under it, and POWER is let go before its
  second: nothing turns the handheld off (it did, a second after the press),
  and POWER held after that does. The hold's clock stands still from the press
  to the let-go (tools/desk power-clock), so the let-go is before its second
  on a busy computer too, and then goes on: a hold still under way would end.
- A power-off on a charger, on Press and on Hold: POWER goes on being held as
  the charging screen comes, for a hundred of its frames, over a second and a
  half: it stays (it started ZyperOS again a second later). Let go and held
  anew, it starts.

Every wait is for an event (a log line, a string drawn, the desk's state,
frames drawn), never a time. --binary runs another launcher, to show this check fails on one
from before the fix. build-native/zyperos must be built (make native)."""
import argparse
import importlib.machinery
import importlib.util
import shutil
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


pl = module('powerlock_check', ROOT / 'tools/powerlock-check.py')
check, OFF, PILL = pl.check, pl.OFF, pl.PILL
SHORT = 'power: let go before the hold was done'


def charger_start(binary, desk, tmp):
    print('Press, a start a charger made:')
    flags = tmp / 'charger-flags'
    flags.mkdir()
    (flags / 'zyperos_charge_boot').touch()
    (flags / 'zyperos_fake_charge').write_text('62 1480 4120 wall 1\n')
    L = pl.Launcher(binary, desk, tmp, 'charger', 'press')
    try:
        if not L.waited(lambda: L.at('charging: the charging screen') >= 0 and L.state(), 'the charging screen'):
            return
        L.ask('press power')
        if not L.waited(lambda: L.at('charging: POWER, starting') >= 0, 'POWER held: the start goes on'):
            return
        # the home is up with the key still down, as a hand is a moment late
        if not pl.home(L):
            return
        L.ask('release power')
        check(L.waited(lambda: not L.held('power'), 'POWER let go') and OFF not in L.log(),
              'POWER held on the charging screen starts ZyperOS, and letting it go turns nothing off')
        L.click()
        # the charger is still in, so off is the charging screen again
        check(L.waited(lambda: L.count('charging: the charging screen') > 1, 'the next press of POWER: off'),
              'the next press of POWER, on the home, turns the handheld off, to the charging screen')
    finally:
        L.end()


def off_on_a_charger(binary, desk, tmp, button):
    print(f'{button.capitalize()}, a power-off on a charger, POWER held on:')
    name = f'off-{button}'
    flags = tmp / f'{name}-flags'
    flags.mkdir()
    (flags / 'zyperos_fake_charge').write_text('62 1480 4120 wall 1\n')
    screen, start = 'charging: the charging screen', 'charging: POWER, starting'
    L = pl.Launcher(binary, desk, tmp, name, button)

    def frames(n):
        """n frames drawn; each one rests 16 ms, so it is never sooner. Asked
        for one at a time, each within the ceiling: a hundred in one wait took
        longer than that on a busy computer, and the check said that the key
        had started something. A slow one says how far it is, or the runner
        takes its silence for a hang"""
        said = time.monotonic()
        try:
            for k in range(n):
                if not pl.ask(L.sock, 'wait-frames 1', timeout=pl.CEILING).get('ok', False):
                    return False
                if time.monotonic() - said > 20:
                    said = time.monotonic()
                    print(f'  {k + 1} of {n} frames', flush=True)
            return True
        except (OSError, ValueError):
            return False
    try:
        if not pl.home(L):
            return
        L.ask('press power')
        if not L.waited(lambda: L.at(screen) >= 0, 'POWER held: off, to the charging screen'):
            return
        drawn = frames(100)
        check(start not in L.log(),
              'the hold that turned it off starts nothing, a second and a half into the screen')
        if L.gone() or start in L.log():
            return
        ran = drawn and L.waited(lambda: L.held('power'), 'POWER still down')
        check(ran, 'the screen drew for that long, POWER down')
        if not ran:
            return
        L.ask('release power')
        check(L.waited(lambda: not L.held('power'), 'POWER let go') and frames(5) and start not in L.log(),
              'let go: the charging screen stays')
        L.ask('press power')
        check(L.waited(lambda: start in L.log(), 'POWER held anew: the start'), 'POWER held anew starts ZyperOS')
    finally:
        L.end()


def let_go_under_menu(binary, desk, tmp):
    print('Hold, POWER let go under a screen that opened:')
    L = pl.Launcher(binary, desk, tmp, 'menu', 'hold')
    try:
        if not pl.home(L):
            return
        L.ask('power-clock 0')
        L.ask('press power')
        L.key('menu')
        if not L.waited(lambda: PILL in L.log() and L.state().get('screen') not in (None, 'systems'),
                        'POWER down, then MENU: its menu open'):
            return
        L.ask('release power')
        if not L.waited(lambda: L.state() and not L.held('power'), 'POWER let go under the menu'):
            return
        L.ask('power-clock 1')
        # The one or the other: let go in time, or taken for held to its end
        short = L.waited(lambda: SHORT in L.log() or OFF in L.log(), 'the hold over') and SHORT in L.log()
        check(short and OFF not in L.log(), 'let go before its second: the pill goes and nothing turns off')
        check(short and L.hold_off(), 'POWER held after it: the pill, then the power-off')
    finally:
        L.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', default=str(pl.BINARY), help='the launcher to walk (build-native/zyperos)')
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-power-letgo: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-powerletgo-'))
    try:
        for walk in (charger_start, let_go_under_menu):
            walk(binary, desk, tmp)
        for button in ('press', 'hold'):
            off_on_a_charger(binary, desk, tmp, button)
    finally:
        if pl.fails:
            print(f'check-power-letgo: the walks\' logs kept in {tmp}')
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    if pl.fails:
        print(f'check-power-letgo: {len(pl.fails)} failed')
        return 1
    print('check-power-letgo: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
