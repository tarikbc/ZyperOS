#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-accounts-redirect: a kind of download that needs an account sends
the player to the account (DESIGN.md 11.53). The two accounts are rows of
MENU > Connections: Link, Sign in, Linked as and the name, Sign in again;
ScreenScraper's is the account's page, RetroAchievements' opens one. A on
Videos or on Names and Details with no ScreenScraper account, and on the
Achievements page with no RetroAchievements account, closes the page and
opens MENU on Connections with the cursor on the account's row (my pick in
the accounts lab, 2026-12-09). Before, A there was a deny sound and nothing
else, and the accounts were in Downloads' START Settings, where nothing said
to look.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window, on the README's demonstration card, no account linked:
  - as the Brick and the Pixel 2 (whose Connections hold ScreenScraper at
    another place), MENU, the Games tab, Downloads: its page; Videos, A:
    Videos' page; A: MENU on Connections, the cursor on ScreenScraper; B:
    the shelf, as it was (the kind page is not kept);
  - as the Brick, the same from a console's own menu: A on NES, MENU,
    Downloads (NES's page), Videos, A, A: the ZyperOS menu on Connections
    at ScreenScraper, over the home; B: the systems row, NES under the
    cursor;
  - as the Brick, MENU, Downloads, Achievements: the Achievements page; A:
    Connections at RetroAchievements; A there: its page, on Account; B:
    back on the row; A, A: the sign-in's keyboard (RetroAchievements User);
    Done: the password next; MENU: nothing asked, back on Account. And a
    keyboard plugged into the handheld types there (tools/desk's `type`):
    refused before the keyboard opens and after it goes; "Zy per1" in the
    user name, "\u00e9!" adding the ! alone (a character of two bytes dropped
    whole), A's key after them, and "pw" in the password.
Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the panel a key lands on, as desk's `state` says it
(a menu's heading and the row under the cursor, Downloads' and the
Achievements page's headings), or a string the launcher drew.

    python3 tools/accounts-redirect-check.py        (make check-accounts-redirect, after make native)
    python3 tools/accounts-redirect-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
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


class Start:
    """One launcher on `card` as `device`, desk mode"""

    def __init__(self, binary, desk, tmp, card, name, device='brick'):
        self.sock = Path(tempfile.gettempdir()) / f'zyperos-accounts-{os.getpid()}-{name}.sock'
        if self.sock.exists():
            self.sock.unlink()
        flags = tmp / f'{name}-flags'
        flags.mkdir(exist_ok=True)
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(tmp / f'{name}-ctl'))
        env.pop('ZYPEROS_HEADLESS', None)
        self.log = tmp / f'{name}.log'
        self.out = open(self.log, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', device], env=env,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def drew(self, text):
        """The launcher drew `text` (src/ui.c's "fit: drawn: ")"""
        return dw.until(lambda: text in self.walk.drawn() or self.proc.poll() is not None) and \
            text in self.walk.drawn()

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        if self.sock.exists():
            self.sock.unlink()


def downloads_from_menu(w, name):
    """MENU on the home, the Games tab, down to Downloads, A: its page"""
    return check(w.step('menu', 'Games') and w.to('down', 'Downloads', 'Games') and
                 w.step('a', 'Downloads'), f'{name}: MENU, Games, Downloads: its page')


def menu_walk(binary, desk, tmp, base, device):
    """Videos from MENU > Downloads as `device`: Connections at
    ScreenScraper, wherever Connections has it (the Brick's fourth row, the
    Pixel 2's third: Downloads is Games' fourth)"""
    card = tmp / f'menu-{device}'
    shutil.copytree(base, card, symlinks=True)
    s = Start(binary, desk, tmp, card, f'menu-{device}', device)
    name = f'{device}, from MENU'
    try:
        w = s.walk
        if not check(w.up('systems'), f'{name}: the launcher up on the systems row'):
            return
        if not downloads_from_menu(w, name):
            return
        check(w.to('down', 'Videos', 'Downloads') and w.step('a', 'Videos'),
              f'{name}: Videos, A: Videos\' page')
        check(w.step('a', 'Connections', 'ScreenScraper'),
              f'{name}: A on Videos with no ScreenScraper account: MENU on Connections, the cursor on '
              f'ScreenScraper ({w.state().get("screen")}, {w.state().get("focus")})')
        check(w.step('b', 'systems', 'NES'),
              f'{name}: B closes MENU onto the shelf, the page not kept ({w.state().get("screen")})')
    finally:
        s.stop()


def console_walk(binary, desk, tmp, base):
    """Videos from a console's own menu: the ZyperOS menu over the home"""
    card = tmp / 'console'
    shutil.copytree(base, card, symlinks=True)
    s = Start(binary, desk, tmp, card, 'console')
    name = 'from a console\'s menu'
    try:
        w = s.walk
        if not check(w.up('systems', 'NES'), f'{name}: the launcher up, NES under the cursor'):
            return
        ok = w.step('a', 'games') and w.step('menu', 'NES') and w.to('up', 'Downloads', 'NES') and \
            w.step('a', 'NES', 'Download')
        if not check(ok, f'{name}: A on NES, MENU, Downloads: NES\'s page'):
            return
        check(w.to('down', 'Videos', 'NES') and w.step('a', 'Videos'), f'{name}: Videos, A: Videos\' page')
        check(w.step('a', 'Connections', 'ScreenScraper'),
              f'{name}: A with no ScreenScraper account: the ZyperOS menu on Connections, the cursor on '
              f'ScreenScraper ({w.state().get("screen")}, {w.state().get("focus")})')
        check(w.step('b', 'systems', 'NES'),
              f'{name}: B closes it onto the systems row, NES under the cursor ({w.state().get("screen")}, '
              f'{w.state().get("focus")})')
    finally:
        s.stop()


def achievements_walk(binary, desk, tmp, base):
    """The Achievements page: Connections at RetroAchievements, and its
    sign-in on one keyboard"""
    card = tmp / 'achievements'
    shutil.copytree(base, card, symlinks=True)
    s = Start(binary, desk, tmp, card, 'achievements')
    name = 'from the Achievements page'
    try:
        w = s.walk
        if not check(w.up('systems'), f'{name}: the launcher up on the systems row'):
            return
        if not downloads_from_menu(w, name):
            return
        check(w.to('down', 'Achievements', 'Downloads') and w.step('a', 'Achievements'),
              f'{name}: Achievements, A: its page')
        if not check(w.step('a', 'Connections', 'RetroAchievements'),
                     f'{name}: A with no account: MENU on Connections, the cursor on RetroAchievements '
                     f'({w.state().get("screen")}, {w.state().get("focus")})'):
            return
        if not check(w.step('a', 'RetroAchievements', 'Account'),
                     f'{name}: A on the row: its page, on Account'):
            return
        if not check(w.step('b', 'Connections', 'RetroAchievements') and
                     w.step('a', 'RetroAchievements', 'Account'),
                     f'{name}: B: back on the row, and A: the page again'):
            return
        check(not dw.ask(w.sock, 'type x').get('ok'),
              f'{name}: a keyboard\'s text with no on-screen keyboard open: refused')
        w.press('a')
        if not check(s.drew('RetroAchievements User'),
                     f'{name}: A on Account: the sign-in\'s keyboard, its user name first'):
            return
        # A keyboard plugged into the handheld types there (platform.h's
        # plat_text): tools/desk's `type` in desk mode, as the computer's
        # keys are the handheld's buttons. Printable ASCII alone, at the
        # cursor; the field says what is typed (`state`'s focus)
        got = dw.ask(w.sock, 'type Zy per1')
        check(got.get('ok') and got.get('typed') == 7 and dw.until(lambda: w.state().get('focus') == 'Zy per1'),
              f'{name}: "Zy per1" typed on a keyboard is in the field, space and all ({w.state().get("focus")})')
        got = dw.ask(w.sock, 'type \u00e9!')
        check(got.get('typed') == 1 and dw.until(lambda: w.state().get('focus') == 'Zy per1!'),
              f'{name}: "\u00e9!": the \u00e9 of two bytes dropped whole, the ! typed ({w.state().get("focus")})')
        w.press('a')            # a letter: the key under the cursor, after the typed ones
        check(dw.until(lambda: len(w.state().get('focus') or '') == 9),
              f'{name}: A types the key under the cursor after them ({w.state().get("focus")})')
        w.press('start')        # Done
        check(s.drew('Password'), f'{name}: Done: the password next')
        check(dw.ask(w.sock, 'type pw').get('typed') == 2 and dw.until(lambda: w.state().get('focus') == 'pw'),
              f'{name}: the password field takes a keyboard\'s text too ({w.state().get("focus")})')
        check(w.step('menu', 'RetroAchievements', 'Account'),
              f'{name}: MENU leaves the keyboard: back on Account')
        check(not dw.ask(w.sock, 'type y').get('ok'),
              f'{name}: the keyboard gone, a keyboard\'s text is refused again')
        check('Signing in...' not in w.drawn(), f'{name}: and nothing was asked of RetroAchievements')
    finally:
        s.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-accounts-redirect: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-accounts-'))
    try:
        base = tmp / 'base'
        rs.demo_card(base, None, {'artwork': {}})
        desk.card_sounds(base)
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=desk.card_env(base, None), check=True,
                       stdout=subprocess.DEVNULL)
        for device in ('brick', 'pixel2'):
            print(f'as the {device}, Videos from MENU > Downloads:')
            menu_walk(binary, desk, tmp, base, device)
        print('Videos from a console\'s Downloads:')
        console_walk(binary, desk, tmp, base)
        print('the Achievements page:')
        achievements_walk(binary, desk, tmp, base)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-accounts-redirect: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a kind that needs an account opens MENU on Connections at its row, from MENU\'s Downloads, a '
          'console\'s and the Achievements page; B closes onto the shelf; the sign-in is one keyboard')
    return 0


if __name__ == '__main__':
    sys.exit(main())
