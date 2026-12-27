#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""X is Quit on the in-game menu's own pages, as on its rows (DESIGN.md
11.28's "X is Quit"): Core Settings (11.65), Player 2 (11.43) and the Link
Cable (11.72). Cheats (11.62) does the same and is not walked here: the stub's
game has no cheats.

    make check-coreopts-x         (after make native; builds Diatom and its stub)
    tools/coreopts-x-check.py --device brick        (one handheld; more than once for more)

Each handheld is a process of its own, four beside each other (--jobs), what
it says printed whole as it ends, in config/handhelds' order. Every wait is for
what a key or a start does (tools/deskwalk.py), never for a time: the game's
first frames in Diatom's log, the cursor on another row, a row in the library,
the launcher's "exit: back in" once the shelf is up after a game. A step that
does not come ends that handheld's walk, as the steps after it stand on it.

The real launcher in desk mode's dummy window on tools/desk's sample card,
with Diatom's desktop build as the resident and Diatom's stub core standing
in for the NES's (FCEUmm), whose options fill Core Settings, and for the
Game Boy's Gambatte, the Link Cable's core. As every handheld in
config/handhelds, for each page: a game runs, MENU opens the in-game menu, Down to the page's
row and A opens the page; B there goes back to the menu, the game still
paused; A opens it again and X closes it and ends the game as Quit does,
back on the shelf. The NES is a Same Buttons system, whose Player 2 row every
handheld has whatever its profile's .player2 says (src/p2.c). The Link Cable as the Pixel 2 alone: desk mode is the
USB-C cable's joiner there (ZYPEROS_DESK_LINK_CABLE=1), and the Brick's
row is quiet with no Wi-Fi adapter, so it never opens. Each step reads the
screen and focus (desk state) and the launcher's and Diatom's logs. Skips
without SDL2 or a built launcher.

Then a system's own pick over an every-system default, and Reset Core
Settings (11.65), on the same game. The pick: with the stub declaring mGBA's
Super Game Boy options too (STUBCORE_MGBA), the NES's row of
mgba_sgb_borders (ON) goes to the core after every system's default (OFF),
so the core runs ON, and the page shows ON's words ("enabled"), not the
default's ("disabled"); Left back to OFF forgets the row. Reset: the page's last row is
quiet while no option has a pick of the player's, so the cursor never lands
on it; Right on the stub's Probe keeps a row in the library and makes it
live; A on it asks first (Cancel keeps the pick), and Reset forgets the
NES's row, sends the Probe back to its default to the running core at once,
and leaves the row quiet again.

Then the same Reset with no game running: the NES shelf's own menu (MENU on
the shelf) passes its Reset Core Settings by while nothing is picked, lands
on it after a pick made in the game, asks first (B keeps the pick), and Reset
forgets it. Last, a start that ends before its first frame: the stub's test
setting start-crash (STUBCORE_MGBA's stubcore_start) dies as the game loads;
the shelf asks, on Cancel; B keeps the pick and a second start that dies the
same way asks nothing (the shelf back without the line the launcher writes
before it asks); a pick more and it asks again, Reset forgets both, and
the game starts.

And beside them once more, as the Pixel 2 (the page is one on every
handheld), rows the core hides (STUBCORE_DISPLAY; `--device hidden-rows` is
that walk alone): an option with no row now is left out; the cursor stays on
the option that was changed as the rows over it come and go, from its list
too; a hidden option keeps its pick, the next start has it, and Reset forgets
it.
"""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import shutil
import signal
import socket
import sqlite3
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from handhelds import ids  # noqa: E402
import deskwalk as dw  # noqa: E402
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
BESIDE = 4      # handhelds beside each other

SETTINGS, RESET = 'Core Settings', 'Reset Core Settings'
BORDERS = 'Use Super Game Boy Borders (Restart)'
SHELF = ('games', 'systems')
PROBE, START = 'coreopt.NES.stubcore_probe', 'coreopt.NES.stubcore_start'
DIES, ASKED = 'dying as the game loads', 'ended before its first frame'
HIDDEN = 'hidden-rows'      # the walk of the rows a core hides, as the Pixel 2
WALKS = [*ids(), HIDDEN]


class Stopped(Exception):
    """A step the rest of the walk stands on did not come"""


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def gb_rom():
    spec = importlib.util.spec_from_file_location('gblink_rom', ROOT / 'tools/gblink-rom.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.rom()


class Handheld(dw.Walk):
    """The launcher as one handheld, its card and its Diatom's log"""

    def __init__(self, device, card, ctl, sock, proc, log, dlog):
        super().__init__(sock, proc, log)
        self.device, self.card, self.ctl, self.dlog = device, card, ctl, dlog
        self.fails = 0

    def check(self, ok, what):
        print(f'  {"ok  " if ok else "FAIL"} {self.device}: {what}', flush=True)
        self.fails += not ok
        return ok

    def must(self, ok, what):
        if not self.check(ok, what):
            raise Stopped

    def until(self, ok):
        """ok() before the ceiling, or False at once when the launcher ends"""
        return dw.until(lambda: ok() or self.proc.poll() is not None) and bool(ok())

    def said(self, text):
        """How many times the logs say `text`: the first Diatom's own, and the
        launcher's, where the Diatom it starts again after a death writes"""
        return sum(p.read_text(errors='replace').count(text) for p in (self.dlog, self.log) if p.exists())

    def more(self, text, n):
        return self.until(lambda: self.said(text) > n)

    def on(self):
        s = self.state()
        return f'(screen "{s.get("screen")}", on "{s.get("focus")}")'

    def is_at(self, screen, focus=None):
        """The panel's heading is `screen`, the whole of it, and the row
        under the cursor `focus` (None for any)"""
        s = self.state()
        return s.get('screen') == screen and (focus is None or s.get('focus') == focus)

    def rows_kept(self):
        """The library's rows of the player's for the NES's core options"""
        lib = self.card / 'shared/.zyperos/library.db'
        if not lib.exists():
            return {}
        con = sqlite3.connect(f'file:{lib}?mode=ro', uri=True)
        try:
            return dict(con.execute("SELECT key, value FROM settings WHERE key LIKE 'coreopt.NES.%'"))
        finally:
            con.close()

    def kept(self, key, value):
        return self.until(lambda: self.rows_kept().get(key) == value)

    def open(self, game, core):
        """px2-open's open (src/ctl.h) on the launcher's channel"""
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(20)
        s.connect(str(self.ctl / 'ctl.sock'))
        s.sendall(f'open\tpath={game}\tcore={core}\n'.encode())
        line = s.makefile().readline().strip()
        s.close()
        return line

    def runs(self, game, core, what):
        """The game opened, its first frames drawn (diatom/src/main.c's warmup
        line) and the keys its own: a MENU before that is no one's"""
        n = self.said('diatom: warmup ')
        said = self.open(game, core)
        self.must(self.more('diatom: warmup ', n) and self.until(lambda: self.state().get('game') is True),
                  f'{what} (px2-open: {said!r})')

    def menu(self):
        """MENU in the game: a tap, held until Diatom has read it, then the
        in-game menu drawn"""
        dw.ask(self.sock, 'tap menu')
        self.must(self.until(lambda: self.menu_up(self.state())), f'MENU opens the in-game menu {self.on()}')

    @staticmethod
    def menu_up(s):
        return s.get('game') is False and s.get('screen') not in SHELF and bool(s.get('focus'))

    def page(self, row):
        """From the in-game menu, Down to `row` and A: its page"""
        self.must(self.to('down', row, most=16), f'the in-game menu has {row} {self.on()}')
        self.press('a')
        self.must(self.until(lambda: self.is_at(row)), f'A opens the {row} page {self.on()}')

    def ends_game(self, key='x', line=None, what='X ends the game'):
        """`key` ends the game: `line` in the launcher's log, then the shelf"""
        n, m = self.said('exit: back in '), self.said(line) if line else 0
        self.press(key)
        if line:
            self.must(self.more(line, m), what)
        self.must(self.more('exit: back in ', n) and self.until(lambda: self.state().get('screen') in SHELF),
                  f'{what}: the game ends and the shelf is back {self.on()}')

    def asks(self, what):
        self.must(self.until(lambda: self.is_at(RESET, 'Cancel')), f'{what} {self.on()}')

    def resets(self, line, what):
        """The question up: Right to Reset, and A"""
        n = self.said(line)
        self.press('right')
        self.must(self.until(lambda: self.is_at(RESET, 'Reset')), f'Right goes to Reset {self.on()}')
        self.press('a')
        self.must(self.more(line, n), what)
        self.check(self.until(lambda: not self.rows_kept()), 'the library has no pick of the NES\'s options left')


def page_x(h, game, core, row, quit_line):
    """One page: the game runs, MENU, Down to `row`, A opens the page; B goes
    back to the menu with the game paused; A again, then X ends the game"""
    quits = h.said(quit_line)
    h.runs(game, core, f'{row}: the game runs on the stub core')
    h.menu()
    h.page(row)
    if row == SETTINGS:
        h.check(h.until(lambda: h.state().get('focus') not in (None, '', 'No options.')),
                f'the page has the stub\'s options {h.on()}')
    h.press('b')
    h.must(h.until(lambda: not h.is_at(row) and h.state().get('focus') == row) and h.said(quit_line) == quits and
           h.state().get('game') is False,
           f'B on the {row} page goes back to the menu, the game still paused {h.on()}')
    h.press('a')
    h.must(h.until(lambda: h.is_at(row)), f'A opens the {row} page again {h.on()}')
    h.ends_game('x', quit_line, f'X on the {row} page is Quit')


def pick_walk(h, game, core):
    """A system's own pick shows on the page over an every-system default
    (seed_pick's row): the page's words for it as this opening of it draws
    them. page_x opened it before, with the same words"""
    ran = h.said('borders=ON')
    h.runs(game, core, 'the game runs with the NES\'s own pick')
    h.check(h.more('borders=ON', ran), 'the core runs the NES\'s own pick, the borders ON, over every system\'s OFF')
    h.menu()
    h.afresh()
    h.page(SETTINGS)
    h.check(h.until(lambda: 'fit: value: enabled\n' in dw.fresh(h.text())),
            'the page shows the borders as the core runs them (enabled), not every system\'s default (disabled)')
    # Back to every system's OFF on the page: the NES's row is forgotten
    h.must(h.to('down', BORDERS), f'Down to the borders {h.on()}')
    h.press('left')
    h.check(h.until(lambda: not h.rows_kept()),
            f'Left to every system\'s OFF forgets the NES\'s pick ({h.rows_kept()})')
    h.ends_game()


def reset_walk(h, game, core):
    """Reset Core Settings on the stub's NES game (DESIGN.md 11.65)"""
    h.runs(game, core, f'{RESET}: the game runs')
    h.menu()
    h.page(SETTINGS)
    probe = h.state().get('focus', '')
    h.must(probe not in ('', RESET, 'No options.'), f'{SETTINGS} opens on the stub\'s option (on "{probe}")')
    h.check(not h.rows_kept(), 'no pick of the player\'s yet')
    first = h.state().get('cursor')
    h.press('up')
    h.until(lambda: h.state().get('cursor') != first)
    last = h.state().get('focus', '')
    h.must(last not in ('', RESET, probe),
           f'{RESET} is quiet with nothing picked: Up goes round to the last option, not to it (on "{last}")')
    h.press('down')
    h.must(h.until(lambda: h.is_at(SETTINGS, probe)), f'Down goes round to the first {h.on()}')

    # A pick: kept for the NES, and the row is live
    h.press('right')
    h.must(h.kept(PROBE, 'probe-other'), f'Right on the Probe keeps the pick for the NES ({h.rows_kept()})')
    h.press('up')
    h.must(h.until(lambda: h.is_at(SETTINGS, RESET)), f'with a pick, Up goes round to {RESET} {h.on()}')

    # A asks first, the cursor on Cancel; B keeps the pick
    h.press('a')
    h.asks(f'A on {RESET} asks first, on Cancel')
    h.press('b')
    h.must(h.until(lambda: h.is_at(SETTINGS, RESET)) and h.rows_kept().get(PROBE) == 'probe-other',
           f'B is Cancel: back on the page, the pick kept {h.on()}')

    # Reset: the row forgotten, the Probe sent back at once, the row quiet
    sent = h.said('coreopts: stubcore_probe back to probe-default')
    h.press('a')
    h.asks('A asks again')
    h.resets('coreopts: Reset Core Settings, 1 rows of NES forgotten', 'Reset forgets the NES\'s one row')
    h.check(h.more('coreopts: stubcore_probe back to probe-default', sent),
            'the running core is sent the Probe\'s default at once')
    h.must(h.until(lambda: h.is_at(SETTINGS, last)),
           f'back on the page, {RESET} quiet again, the cursor on the last option {h.on()}')
    h.ends_game('x', 'coreopts: X on the page, Quit')


def page_pick(h, game, core, option, key, value):
    """In the game, Core Settings' `option` stepped Right once, then X: a pick
    of the player's kept, the game ended"""
    h.runs(game, core, f'the game runs, for a pick of {option}')
    h.menu()
    h.page(SETTINGS)
    h.must(h.to('down', option), f'Down to {option} {h.on()}')
    h.press('right')
    h.must(h.kept(key, value), f'the pick made in the game is kept ({h.rows_kept()})')
    h.ends_game()


def shelf_menu(h):
    """MENU on the shelf: the system's menu, and the rows its cursor lands on"""
    h.press('menu')
    h.must(h.until(lambda: h.state().get('screen') not in SHELF and h.state().get('focus')),
           f'MENU on the NES shelf opens its menu {h.on()}')
    return h.rows(most=24)


def shelf_reset_walk(h, game, core):
    """A system's menu's Reset Core Settings, no game running (DESIGN.md 11.65)"""
    h.check(not h.rows_kept(), 'no pick of the player\'s for the NES yet')
    seen = shelf_menu(h)
    h.check('Core' in seen or 'Sort By' in seen, f'it is the system\'s menu ({seen})')
    h.check(RESET not in seen, f'the system menu\'s {RESET} is quiet with no pick: the cursor passes it')
    h.press('b')
    h.must(h.until(lambda: h.state().get('screen') in SHELF), f'B closes it {h.on()}')

    page_pick(h, game, core, 'Probe', PROBE, 'probe-other')
    seen = shelf_menu(h)
    h.must(RESET in seen, f'with a pick, the cursor lands on the system menu\'s {RESET} ({seen})')
    h.must(h.to('up', RESET, most=24), f'Up to it {h.on()}')
    h.press('a')
    h.asks('A on it asks first, on Cancel')
    h.press('b')
    h.must(h.until(lambda: not h.is_at(RESET) and h.state().get('focus') == RESET) and
           h.rows_kept().get(PROBE) == 'probe-other', f'B is Cancel, the pick kept {h.on()}')
    h.press('a')
    h.asks('A asks again')
    h.resets('coreopts: Reset Core Settings with no game, 1 rows of NES (fceumm) forgotten',
             'Reset from the menu forgets the NES\'s one pick, with no game running')
    h.must(h.until(lambda: not h.is_at(RESET) and h.state().get('focus') not in (None, '', RESET)),
           f'the row quiet again, the cursor off it {h.on()}')
    h.press('b')
    h.must(h.until(lambda: h.state().get('screen') in SHELF), f'B closes the menu {h.on()}')


def start_fail_walk(h, game, core):
    """The shelf's question after a start that ended before its first frame
    (DESIGN.md 11.65): asked with a pick, once for the same picks, again
    when they change; Reset forgets them and the game starts. The launcher
    says it asks before the question is up, and "exit: back in" once it is
    answered or was never asked"""
    back = 'exit: back in '
    page_pick(h, game, core, 'Start (Test)', START, 'start-crash')

    def dies(what):
        n = h.said(DIES)
        h.open(game, core)
        h.must(h.more(DIES, n), what)

    asked, n = h.said(ASKED), h.said(back)
    dies('the stub dies as the game loads')
    h.asks('the shelf asks, on Cancel')
    h.check(h.said(ASKED) == asked + 1, 'asked once')
    h.press('b')
    h.must(h.more(back, n), f'B closes the question {h.on()}')
    h.check(h.rows_kept().get(START) == 'start-crash', 'B is Cancel: kept')

    n = h.said(back)
    dies('a second start dies the same way')
    h.must(h.until(lambda: h.said(back) > n or h.said(ASKED) > asked + 1) and h.said(ASKED) == asked + 1,
           f'the same picks kept: not asked again {h.on()}')

    # A pick more, in the library as the launcher would keep it (it reads its
    # library again for what it asks)
    con = sqlite3.connect(h.card / 'shared/.zyperos/library.db')
    with con:
        con.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)',
                    ('coreopt.NES.mgba_gb_model', 'Game Boy'))
    con.close()
    n = h.said(back)
    dies('a third start, a pick more, dies')
    h.asks('the picks changed: asked again')
    h.resets('coreopts: Reset Core Settings with no game, 2 rows of NES (fceumm) forgotten',
             'Reset forgets both picks')
    h.must(h.more(back, n), f'the shelf is back {h.on()}')

    died = h.said(DIES)
    h.runs(game, core, 'with the defaults back, the game starts')
    h.check(h.said(DIES) == died, 'and nothing died')
    h.menu()
    h.ends_game()


def hidden_walk(h, game, core):
    """Rows a core hides (STUBCORE_DISPLAY): Under has a row while the Probe
    is at its default, Above while it is not, and Above is over the Probe, so
    the Probe's own row moves as its value does"""
    above, under = 'coreopt.NES.stubcore_above', 'coreopt.NES.stubcore_under'

    def opens(what, ran=None):
        n = h.said(ran) if ran else 0
        h.runs(game, core, what)
        if ran:
            h.check(h.more(ran, n), f'the core was started with {ran.split(": ")[1]}')
        h.menu()
        h.page(SETTINGS)
        h.must(h.until(lambda: h.state().get('focus') not in (None, '', 'No options.')), f'its options {h.on()}')

    def shown(want, what):
        got = h.rows()
        h.check(got == want, f'{what} ({got})')

    def moves(act, focus, what):
        """act(), the cursor on another row place, and still on `focus`"""
        was = h.state().get('cursor')
        act()
        h.must(h.until(lambda: h.is_at(SETTINGS, focus) and h.state().get('cursor') != was), f'{what} {h.on()}')

    opens(f'{SETTINGS} with rows the core hides: the game runs')
    shown(['Probe', 'Under'], 'the page leaves out the option the core hides')
    h.must(h.to('down', 'Under'), f'Down to Under {h.on()}')
    h.press('right')
    h.must(h.kept(under, 'on'), f'a pick of Under is kept ({h.rows_kept()})')
    h.must(h.to('up', 'Probe'), f'Up to the Probe {h.on()}')

    # From its list, two steps away: the first step already moves the rows
    place = h.state().get('cursor')
    h.press('a')
    h.must(h.until(lambda: h.is_at('Probe', 'probe-default')), f'A opens the Probe\'s list {h.on()}')
    h.must(h.to('down', 'probe-third'), f'Down to its third value {h.on()}')
    h.press('a')
    h.must(h.until(lambda: h.is_at(SETTINGS, 'Probe') and h.state().get('cursor') != place),
           f'a pick from the list leaves the cursor on the Probe, its row one lower {h.on()}')
    h.check(h.rows_kept() == {PROBE: 'probe-third', under: 'on'},
            f'both steps went to the Probe, and the hidden Under keeps its pick ({h.rows_kept()})')
    shown(['Probe', RESET, 'Above'], 'Above has come and Under gone')

    # Above, which has just come, given a value and hidden again below
    h.must(h.to('up', 'Above'), f'Up to Above {h.on()}')
    h.press('right')
    h.must(h.kept(above, 'on'), f'a pick of Above, just come, is kept ({h.rows_kept()})')
    h.must(h.to('down', 'Probe'), f'Down to the Probe {h.on()}')

    # Left and Right, there and back
    h.press('left')
    h.must(h.kept(PROBE, 'probe-other'), f'Left on the Probe ({h.rows_kept()})')
    moves(lambda: h.press('left'), 'Probe', 'Left to the default, the cursor still on the Probe')
    shown(['Probe', 'Under', RESET], 'Under is back and Above gone')
    h.ends_game()

    opens('the next start', 'stubcore: above=on')
    shown(['Probe', 'Under', RESET], 'the start had the pick of Above, which stays hidden')
    moves(lambda: h.press('right'), 'Probe', 'Right, the same')
    h.ends_game()

    # A hidden option's pick goes to the core at the next start
    opens('a start with Under hidden', 'stubcore: under=on')
    got = h.rows()
    h.check(sorted(got) == sorted(['Above', 'Probe', RESET]), f'the page opens with Above and no Under ({got})')

    # Reset takes the hidden pick too
    h.must(h.to('down', RESET), f'Down to {RESET} {h.on()}')
    back = h.said('coreopts: stubcore_under back to off')
    h.press('a')
    h.asks('A asks first, on Cancel')
    h.resets('coreopts: Reset Core Settings, 3 rows of NES forgotten', 'Reset forgets all three, the hidden one\'s too')
    h.check(h.more('coreopts: stubcore_under back to off', back), 'the running core has the hidden one\'s default')
    h.must(h.until(lambda: h.is_at(SETTINGS, 'Under')),
           f'{RESET} quiet again, the cursor on the last option, Under, which is back {h.on()}')
    h.ends_game()


def seed_pick(card):
    """The NES's own pick of the borders, ON, in the card's library before
    the launcher starts, as a pick made in an earlier session is"""
    lib = card / 'shared/.zyperos/library.db'
    lib.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(lib)
    with con:
        con.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
        con.execute("INSERT OR REPLACE INTO settings(key, value) VALUES('coreopt.NES.mgba_sgb_borders', 'ON')")
    con.close()


def walk(h, nes, gb, hidden):
    h.must(h.up() and h.until(lambda: h.state().get('screen') in SHELF), f'the launcher up, on its shelf {h.on()}')
    if hidden:
        hidden_walk(h, nes, 'fceumm')
        return
    page_x(h, nes, 'fceumm', SETTINGS, 'coreopts: X on the page, Quit')
    page_x(h, nes, 'fceumm', 'Player 2', 'player 2: X on the page, Quit')
    pick_walk(h, nes, 'fceumm')
    reset_walk(h, nes, 'fceumm')
    shelf_reset_walk(h, nes, 'fceumm')
    if h.device == 'pixel2':
        page_x(h, gb, 'gambatte', 'Link Cable', 'link: X on the page, Quit')
    # Last: the stub dies in it, and the launcher starts Diatom again
    start_fail_walk(h, nes, 'fceumm')


def end_programs(folder):
    """End every program this walk started, whoever its parent is by now: a
    Diatom the launcher starts, again after a death or for one game when the
    resident one does not answer, outlives a launcher that was killed. Each
    has a path in the walk's own folder on its command line."""
    def left():
        out = subprocess.run(['ps', '-Ao', 'pid=,command='], capture_output=True, text=True).stdout
        return [int(line.split(None, 1)[0]) for line in out.splitlines() if f'{folder}/' in line]
    for sig in (signal.SIGTERM, signal.SIGKILL):
        for pid in left():
            try:
                os.kill(pid, sig)
            except ProcessLookupError:
                pass
        if dw.until(lambda: not left(), 5):
            return


def run(desk, tmp, name):
    hidden = name == HIDDEN
    device = 'pixel2' if hidden else name
    stub = {'STUBCORE_DISPLAY': '1'} if hidden else {'STUBCORE_MGBA': '1'}
    card = tmp / device / 'card'
    desk.make_card(card, device, False)
    desk.card_sounds(card)
    # The demonstration card's games are names alone: bytes for the stub
    for f in (card / 'Roms/NES').glob('*.nes'):
        if f.stat().st_size == 0:
            f.write_bytes(b'NES\x1a' + bytes(range(256)) * 64)
    nes = sorted((card / 'Roms/NES').glob('*.nes'))[0]
    gb = card / 'Roms/Game Boy/ZyperOS Link Test.gb'
    gb.parent.mkdir(parents=True, exist_ok=True)
    gb.write_bytes(gb_rom())
    cores = tmp / device / 'cores'
    cores.mkdir()
    shutil.copy(STUB, cores / 'fceumm_libretro.so')
    shutil.copy(STUB, cores / 'gambatte_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL[device]
    fb, dsock = tmp / device / 'fb', Path(tempfile.gettempdir()) / f'zcx-{os.getpid()}-{device}.sock'
    sock = Path(tempfile.gettempdir()) / f'zyperos-coreoptsx-{os.getpid()}-{device}.sock'
    ctl = Path(tempfile.gettempdir()) / f'zcx-{os.getpid()}-{device}-ctl'
    ctl.mkdir(mode=0o700)
    env = desk.card_env(card, None)
    # Its Diatom's pid in a file of its own, as its socket is: the launcher
    # ends the Diatom that file names before it starts another, and in the
    # one file all share, /tmp/diatom.pid, that was another handheld's
    pidfile = tmp / device / 'diatom.pid'
    env.update(ZYPEROS_DIATOM_SOCKET=str(dsock), ZYPEROS_DIATOM_PIDFILE=str(pidfile),
               ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
               DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy')
    # The Pixel 2 as the USB-C cable's joiner: its Link Cable row is live
    if device == 'pixel2':
        env.update(ZYPEROS_DESK_LINK_CABLE='1')
    dlog_path, llog_path = tmp / device / 'diatom.log', tmp / device / 'launcher.log'
    dlog = open(dlog_path, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy', **stub), stdout=dlog,
                          stderr=subprocess.STDOUT)
    pidfile.write_text(f'{dp.pid}\n')      # as launch.sh notes it
    flags = tmp / device / 'flags'
    flags.mkdir()
    # The Diatom the launcher starts again after a crash declares the same
    env.update(stub)
    env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(ctl))
    env.pop('ZYPEROS_HEADLESS', None)
    if not hidden:
        seed_pick(card)
    llog = open(llog_path, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    h = Handheld(name, card, ctl, sock, p, llog_path, dlog_path)
    try:
        walk(h, nes, gb, hidden)
    except Stopped:
        print(f'  {name}: the steps after it not walked', flush=True)
    finally:
        try:
            if p.poll() is None:
                dw.ask(sock, 'quit')
                p.wait(timeout=30)
        except (OSError, ValueError, subprocess.TimeoutExpired):
            p.kill()   # it does not answer: a game it waits for, or it hangs
        p.wait()
        end_programs(tmp)
        dp.wait()
        llog.close()
        dlog.close()
        # Each program removes its own socket as it ends, and the Diatom just
        # told to end may do it at any moment here
        for f in (sock, dsock):
            f.unlink(missing_ok=True)
        shutil.rmtree(ctl, ignore_errors=True)
    return h.fails


def one(device):
    """One handheld's walk in this process: 1 when a step failed"""
    tmp = Path(tempfile.mkdtemp(prefix=f'zyperos-coreoptsx-{device}-'))
    print(f'{device}:', flush=True)
    failed = 1
    try:
        failed = run(desk_module(), tmp, device)
    finally:
        if failed:
            print(f'  logs kept in {tmp}', flush=True)
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    return 1 if failed else 0


def beside(devices, jobs):
    """Each handheld's walk in a process of its own, `jobs` at once, what each
    says printed whole in the order given: those that failed. A stop from
    outside is handed on to the walks, and each ends its own programs"""
    walks, over = [], threading.Event()

    def walked(device):
        with lock:
            if over.is_set():
                return '', 1
            walks.append(subprocess.Popen([sys.executable, __file__, '--one', device], stdout=subprocess.PIPE,
                                          stderr=subprocess.STDOUT, text=True, errors='replace'))
            w = walks[-1]
        return w.communicate()[0], w.returncode
    lock, failed = threading.Lock(), []
    with ThreadPoolExecutor(jobs) as pool:
        try:
            for device, (said, rc) in zip(devices, pool.map(walked, devices)):
                print(said, end='', flush=True)
                if rc:
                    failed.append(device)
                    if '  FAIL ' not in said:
                        print(f'  FAIL {device}: its walk ended with {rc}', flush=True)
        except BaseException:
            with lock:
                over.set()
                for w in walks:
                    if w.poll() is None:
                        w.terminate()
            raise
    return failed


def main():
    ap = argparse.ArgumentParser(description='X is Quit on the in-game menu\'s own pages, and Reset Core Settings')
    ap.add_argument('--device', action='append', choices=WALKS,
                    help=f'this handheld, or {HIDDEN} (more than once; default all)')
    ap.add_argument('--jobs', type=int, default=BESIDE, help=f'handhelds beside each other ({BESIDE})')
    ap.add_argument('--one', choices=WALKS, help=argparse.SUPPRESS)
    a = ap.parse_args()
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-coreopts-x: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    # Stopped from outside (timeout, a closed terminal): each walk's end still runs
    for sig in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, lambda n, _: sys.exit(128 + n))
    if a.one:
        return one(a.one)
    failed = beside(a.device or WALKS, max(1, a.jobs))
    print('check-coreopts-x:', f'FAIL on {", ".join(failed)}' if failed else 'ok')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
