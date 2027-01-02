#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-menu-twice: MENU pressed twice is Quick Settings, however quickly the
second press follows the first, and a third closes both (DESIGN.md 11.4).

The real launcher in desk mode's dummy window as the Pixel 2, on the demo card
with music. MENU is the computer's own key here (desk's `key`), in the queue as
it comes and gone with a flush: a screen that empties the queue as it opens
loses the press made while it was on its way, which is what this is for. A
command's `press` is never thrown away and would show nothing.

  - On the home: MENU, let go, and MENU again 3 to 70 ms later: Quick Settings
    over the menu each time; MENU once more: the home.
  - With the menu up: MENU, and MENU again as quickly: the sheet and gone.
  - Multiplayer's tile at home opens the page that joins another handheld's
    game, and B there is the home.
  - The same in MP4, over its Library.
  - Over a paused game, a Diatom of the check's own on the resident's socket.
    A menu opens on the row it was left on, here Reset, where A loses play
    at once: an A pressed in the game must never be that A. Not when MENU closed
    a page of the menu or a question just before, not after a pause that says
    when its MENU was let go (up=), and MENU twice is still Quick Settings. Nor
    is it an A of Quick Settings', which opens there with no menu before it, nor
    is a SELECT of the game's the menu's.

And without a screen (tools/padq-check.c), the kernel's queue as the menu over
a game reads it. Every wait but the gap between two presses is for an event.

    python3 tools/menu-twice-check.py        (make check-menu-twice, after make native)
"""
import argparse
import importlib.machinery
import importlib.util
import os
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

GAPS = (3, 8, 15, 25, 40, 70)       # ms between a let-go and the next press
DOWN = 0.030                        # a quick finger's press
RESET = 'Reset'


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


sw = module('selectwalk', ROOT / 'tools/select-walk-check.py')
check = sw.check


def key(w, name='menu'):
    dw.ask(w.sock, f'key down {name}')
    time.sleep(DOWN)
    dw.ask(w.sock, f'key up {name}')


def twice(w, gap):
    key(w)
    time.sleep(gap / 1000)
    key(w)


def settled(w, screen, secs=5):
    """`screen` in front, and still there a moment later"""
    return dw.until(lambda: w.at(screen), secs) and not dw.until(lambda: not w.at(screen), 0.3)


def walk(w, home, name):
    lost, stay = [], []
    for gap in GAPS:
        twice(w, gap)
        if not settled(w, dw.SHEET, 2):
            lost.append(f'{gap} ms: "{w.state().get("screen")}"')
            w.step('b', home)
            continue
        key(w)
        if not settled(w, home):
            stay.append(f'{gap} ms: "{w.state().get("screen")}"')
            break
    check(not lost, f'{name}: MENU twice, {GAPS[0]} to {GAPS[-1]} ms apart, is Quick Settings' +
          (f' (not at {"; ".join(lost)})' if lost else ''))
    check(not stay, f'{name}: MENU once more is back' + (f' ({stay[0]})' if stay else ''))
    lost = []
    for gap in GAPS:
        key(w)
        if not dw.until(lambda: not w.at(home) and w.state().get('screen')):
            lost.append(f'{gap} ms: no menu')
            break
        time.sleep(0.4)         # the menu has arrived and is at rest
        twice(w, gap)
        if not settled(w, home, 2):
            lost.append(f'{gap} ms: "{w.state().get("screen")}"')
            if w.at(dw.SHEET):
                w.press('b')
                dw.until(lambda: not w.at(dw.SHEET))
            w.step('b', home)
    check(not lost, f'{name}: from its menu, MENU twice is the sheet and gone' +
          (f' (not at {"; ".join(lost)})' if lost else ''))


def joins(w):
    """Multiplayer's tile at home: the page that joins another handheld's game,
    with no game behind it, and B is the home again"""
    w.press('select')
    ok = dw.until(lambda: w.at(dw.SHEET), 5) and sw.find(w, 'Multiplayer')
    if not check(ok, 'the home: Quick Settings has Multiplayer'):
        return
    w.press('a')
    ok = dw.until(lambda: w.at('Multiplayer', 'Wireless'), 5)
    at = w.state()
    check(ok, 'the home: A on it is the way to another handheld' +
          ('' if ok else f' (at "{at.get("screen")}", "{at.get("focus")}")'))
    w.press('b')
    check(dw.until(lambda: w.at('systems'), 5), 'and B there is the home')


def over_a_game(c):
    g = module('ingame_colors', ROOT / 'tools/ingame-colors-check.py')

    class Paused(g.Diatom):
        """The stand-in, which can pause by itself, as MENU in a game does"""

        def __init__(self, path):
            self.conns = []
            super().__init__(path)

        def talk(self, conn):
            self.conns.append(conn)
            super().talk(conn)

        def pause(self, more=''):
            for conn in self.conns:
                try:
                    conn.sendall(f'PAUSED{more}\n'.encode())
                except OSError:
                    pass            # an earlier connection, gone

    card = c.card('game')
    rom = sorted(p for p in (card / 'Roms/NES').iterdir() if p.is_file())[0].name
    g.GAME_TAG, g.GAME_FOLDER, g.GAME = 'NES', 'NES', rom
    g.game_left_running(card)
    dsock = Path(tempfile.gettempdir()) / f'zymt-{os.getpid()}-d.sock'
    dsock.unlink(missing_ok=True)
    d = Paused(dsock)

    def goes_on(w, button):
        n = d.words().count('RESUME')
        w.press(button)
        return dw.until(lambda: d.words().count('RESUME') > n, 5)

    def closes(w):
        """B closes the menu and the game goes on: one still up takes the next
        pause as its own, and every row after it is about another menu"""
        check(goes_on(w, 'b'), 'B closes it')

    def let_go():
        t = time.clock_gettime(time.CLOCK_MONOTONIC)
        time.sleep(0.01)            # a computer's keys have milliseconds
        return f'\tup={int(t * 1e6)}'

    def kept(w, what, up=''):
        """A pause with an A of the game's in the queue: the menu, its cursor
        on Reset, and no reset"""
        n = d.words().count('RESET')
        d.pause(up)
        shown = dw.until(lambda: w.at(None, RESET) or d.words().count('RESET') > n, 5)
        at = w.state()
        w.state()                   # and its next two polls
        reset = d.words().count('RESET') > n
        check(shown and not reset, what + (' (it was: RESET)' if reset else '' if shown else
              f' (no menu on {RESET} in 5 s: "{at.get("screen")}", "{at.get("focus")}")'))

    def question(w):
        """MENU on a question over the game, which goes on"""
        d.pause('\tfor=reset')
        ok = dw.until(lambda: w.state().get('screen') and not w.at(None, RESET), 5)
        return check(ok and goes_on(w, 'menu'), 'MENU on a question over the game: it goes on')

    try:
        with sw.Run(c, 'game', {'ZYPEROS_DIATOM_SOCKET': dsock,
                                'ZYPEROS_DIATOM_PIDFILE': c.tmp / 'game/diatom.pid'}, card) as r:
            w = r.w
            up = w.up() and dw.until(lambda: 'PAUSE' in d.words() and w.state().get('focus'))
            if not check(up and w.to('down', RESET) and goes_on(w, 'b'), f'the menu over a game, left on {RESET}'):
                return
            key(w, 'a')
            kept(w, 'left with B: A in the game is not the menu\'s')
            closes(w)

            d.pause('\tfor=quick')
            ok = dw.until(lambda: w.at(dw.SHEET), 5) and sw.find(w, 'Multiplayer') and w.step('a', 'Multiplayer')
            if check(ok and goes_on(w, 'menu'), 'MENU on a page of Quick Settings: the game goes on'):
                key(w, 'a')
                kept(w, 'and A in the game after it is not the menu\'s')
                closes(w)

            if question(w):
                key(w, 'a')
                kept(w, 'and A in the game after it is not the menu\'s')
                closes(w)

            if question(w):
                key(w, 'select')
                d.pause()
                ok = dw.until(lambda: w.at(None, RESET), 5)
                for _ in range(5):          # five polls more: Quick Settings waits for a frame
                    w.state()
                ok = ok and w.at(None, RESET)
                check(ok, 'nor is SELECT' + ('' if ok else f' (at "{w.state().get("screen")}")'))
                if w.at(dw.SHEET):
                    w.step('b', None, RESET)
                closes(w)

            if question(w):
                key(w, 'a')
                d.pause('\tfor=quick')
                ok = settled(w, dw.SHEET)
                check(ok, 'and A in the game after it is not Quick Settings\'' +
                      ('' if ok else f' (at "{w.state().get("screen")}")'))
                closes(w)

            t = let_go()
            key(w, 'a')
            kept(w, 'A between MENU\'s let-go and the menu\'s first picture was for the game', t)
            closes(w)

            t = let_go()
            key(w)
            d.pause(t)
            check(dw.until(lambda: w.at(dw.SHEET), 3), 'a second MENU there is Quick Settings')
            w.step('b', None, RESET)
            w.press('a')
            check(dw.until(lambda: 'RESET' in d.words(), 3), f'and A on {RESET}, once it is seen, resets')
    finally:
        d.close()
        dsock.unlink(missing_ok=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-menu-twice: {binary} missing (make native)')
        return 1
    os.environ['SDL_RENDER_DRIVER'] = 'software'
    c = sw.Checks(binary, Path(scratch.folder('zymt-')))
    with sw.Run(c, 'twice') as r:
        w = r.w
        if check(w.up('systems'), 'the home is up'):
            walk(w, 'systems', 'the home')
            joins(w)
            if check(w.mp4(sw.LIBRARY), 'MP4 is up'):
                walk(w, sw.LIBRARY, 'MP4')
    over_a_game(c)
    print('check-menu-twice: ' + (f'{len(sw.fails)} FAILED' if sw.fails else 'ok'))
    return 1 if sw.fails else 0


if __name__ == '__main__':
    end = main()
    sys.exit(end)
