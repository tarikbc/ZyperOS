#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The menu over a match, row by row, on real launchers in desk mode, each with
its own Diatom (tools/zypernet/match-desk.py starts them). Every line that a
launcher sends to its Diatom goes through this test, which keeps it.

The menu is the in-game menu with every tab. Down goes round the rows that a
match can use and past the others, and no line of a match saves, loads or
resets the game with another handheld, nor sets its core. The look, the stats
and a button send their line, and the same game started alone has them. A page
over the match closes when the other one ends it: the sheet of Quick Settings,
a list, a question, each on a launcher that gets no key for it. One of the two
handhelds has no game of the system, so no shelf of it.

Run after make native, make build-native/zypernet and make -C diatom stub.
Usage: match-menu-desk.py"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path
import runpy
import socket
import sys
import tempfile
import threading
import time

desk = runpy.run_path(str(Path(__file__).with_name('match-desk.py')))
LEFT, HELD = desk['LEFT'], 'The other player paused'
WIFI_BACK = '(message)|Bringing the Wi-Fi back...'
# What a launcher says to Diatom in a match with another handheld. Not here: SAVE,
# LOAD, RESET, CHEATS, SETOPT and all else that is the game's own or the core's
MATCH = {'PAUSE', 'RESUMING', 'RESUME', 'SETMAP', 'SETLEVEL', 'SETMUTE', 'SETSPEAKERQUIET', 'SETDISPLAY', 'SETHUD',
         'DISC'}


class Wired(desk['Handheld']):
    """A handheld whose lines to Diatom are kept in `sent`, in their order"""

    def wired(self, env):
        self.sent, self.read = [], 0
        path = Path(env['ZYPEROS_DIATOM_SOCKET'])
        inner = path.with_name(path.name + 'd')
        while not path.exists():
            assert self.diatom.poll() is None, f'{self.name}: Diatom ended'
            time.sleep(.02)
        path.rename(inner)
        door = socket.socket(socket.AF_UNIX)
        door.bind(str(path))
        door.listen()

        def one_way(a, b, keep):
            """Until either end is gone: a handheld is closed in any order"""
            part = b''
            try:
                while data := a.recv(65536):
                    if keep:
                        *lines, part = (part + data).split(b'\n')
                        self.sent += [line.decode() for line in lines]
                    b.sendall(data)
                b.shutdown(socket.SHUT_WR)
            except (BrokenPipeError, ConnectionResetError, OSError):
                a.close()

        def doorman():
            while True:
                launcher, _ = door.accept()
                diatom = socket.socket(socket.AF_UNIX)
                diatom.connect(str(inner))
                for ends in ((launcher, diatom, True), (diatom, launcher, False)):
                    threading.Thread(target=one_way, args=ends, daemon=True).start()
        threading.Thread(target=doorman, daemon=True).start()

    def said(self):
        """The lines since the last look"""
        now = len(self.sent)
        lines, self.read = self.sent[self.read:now], now
        return lines

    def says(self, line):
        """A line of this kind comes next: the last press has sent it, and nothing else"""
        self.wait(lambda: len(self.sent) > self.read, line)
        lines = self.said()
        assert len(lines) == 1 and lines[0].startswith(line), (self.name, line, lines)
        return lines[0]

    def round(self, most=40):
        """The rows that Down stops at, once round from the one under the cursor"""
        rows = [self.state()['focus']]
        for _ in range(most):
            self.tap('down')
            self.wait(lambda: self.state()['focus'] != rows[-1], f'row after {rows[-1]}')
            if (at := self.state()['focus']) == rows[0]:
                return rows
            rows.append(at)
        raise AssertionError((self.name, rows))

    def denied(self, where):
        """A does nothing here"""
        self.tap('a')
        self.at(*where)
        assert not self.said(), (self.name, where)


class Bare(Wired):
    """One with no game of the system on its card, so no shelf of it"""

    def games(self, cores):
        told = super().games(cores)
        for game in (self.card / 'Roms/NES').iterdir():
            if game.is_file():
                game.unlink()
        return told


@contextmanager
def handhelds(tmp, *kinds):
    """One of each kind, by the name it has in a failure's words"""
    number, hs = desk['port'](), []
    try:
        for kind, device, name in kinds:
            hs.append(kind(tmp, device, name, number))
        yield hs
    except BaseException:
        for h in hs:
            print(f'--- {h.name} ({h.device}), shown {h.shown.read_text().splitlines()[-12:]}, sent {h.sent[-6:]}',
                  h.log.read_text(errors='replace')[-1500:], sep='\n', file=sys.stderr)
        raise
    finally:
        for h in hs:
            h.close()


def match(host, guest):
    """From the shelf of both to the running match"""
    if host.state()['screen'] == 'games':
        host.tap('b', 'systems')
    desk['open_page'](host, True, False)
    desk['open_page'](guest, False, False)
    desk['meet'](host, guest, False)
    for h in (host, guest):
        h.runs()
        h.began = len(h.sent)


def menu(h, other, tab='Game', row='Continue'):
    h.tap('menu', tab, row)
    other.at('Multiplayer', HELD)
    h.said()


def rows(h):
    """The Game tab: what a match has not is passed, and only leaving is left"""
    assert h.round() == ['Continue', 'Quit'], h.name
    h.tap('r1', 'Display')
    assert h.round() == ['Display', 'Shader', 'Screen Colors', 'On-Screen Stats'], h.name
    asked = h.said()        # the menu asks which disc is in, as over any game
    assert set(asked) <= {'DISC'}, (h.name, asked)


def look(h):
    """The Display tab's rows do what they do in any game; the lines they send"""
    lines = []
    for row, line in (('Display', 'SETDISPLAY\tmode='), ('Shader', 'SETDISPLAY\tfilter='),
                      ('On-Screen Stats', 'SETHUD\ton=1')):
        h.seek(row)
        h.tap('right')
        lines.append(h.says(line))
    return lines


def button(h):
    """A button's other press, from its list"""
    h.tap('r1', 'Controls')
    at = h.round()
    assert at[:3] == ['Applies To', 'A', 'B'] and at[-1] == 'SELECT', (h.name, at)     # not its Hotkeys
    h.seek('X')
    h.tap('a', 'X: NES')
    h.tap('down')
    h.tap('a', 'Controls', 'X')
    return h.says('SETMAP\t')


def no_set(h):
    """The Achievements tab says why it is empty"""
    h.tap('r1', 'Achievements', 'Match progress is temporary.')
    h.denied(('Achievements', 'Match progress is temporary.'))
    h.tap('l1', 'Controls')


def sheet(h):
    """Quick Settings over the menu: Volume moves, which the game has as it goes
    on, and Multiplayer only says the state"""
    h.tap('select', 'Quick Settings')
    for tile in ('Brightness', 'Volume'):
        h.tap('down', 'Quick Settings', tile)
    h.tap('left')
    h.tap('down', 'Quick Settings', 'Multiplayer')
    h.denied(('Quick Settings', 'Multiplayer'))
    h.tap('b', 'Controls')
    h.tap('b')
    h.runs()
    lines = h.said()
    assert 'RESUME' in lines and any(line.startswith('SETLEVEL\tkind=volume\tindex=7') for line in lines), lines


def shaders(h):
    h.tap('r1', 'Display')
    h.seek('Shader')
    h.tap('a', 'Shader')


def question(h):
    for tab in ('Display', 'Controls'):
        h.tap('r1', tab)
    h.seek('Reset Buttons', 'up')
    h.tap('a')
    h.wait(lambda: h.state()['focus'] != 'Reset Buttons', 'the question')


def ends(h, other, shelf):
    """The other one quits: what is over the match here closes, with no key, and
    the word of it is the next thing on the panel, on the guest after the one of
    its own Wi-Fi. What both sent until then is what a match may send"""
    at = len(h.shown.read_text().splitlines())
    for one in (h, other):
        said = {line.split('\t')[0] for line in one.sent[one.began:]}
        assert said <= MATCH, (one.name, said - MATCH)
    assert other.state()['focus'] == HELD
    time.sleep(.6)              # the page came by itself: a button counts half a second later (USBPOWER_TAKES_MS)
    other.tap('x')
    after = lambda: [line for line in h.shown.read_text().splitlines()[at:] if line != '-']
    h.wait(lambda: LEFT in after(), 'word of the end')
    h.wait(lambda: h.state()['screen'] == shelf and not h.state()['message'], 'the shelf')
    said = after()
    if said[0] == WIFI_BACK: said = [line for line in said[1:] if not line.startswith(shelf)] + [said[-1]]
    assert said[0] == LEFT and said[1].startswith(shelf), (h.name, after())


def another(tmp):
    with handhelds(tmp, (Wired, 'pixel2', 'host'), (Bare, 'brick', 'guest')) as (host, guest):
        # Every row, and the sheet with the other one's end under it
        match(host, guest)
        menu(host, guest)
        rows(host)
        lines = look(host)
        lines.append(button(host))
        no_set(host)
        sheet(host)
        menu(host, guest, 'Controls', 'X')       # where it was left, as over any game
        host.tap('select', 'Quick Settings')
        ends(host, guest, 'games')
        # The same on the one with no such shelf, and a list
        match(host, guest)
        menu(guest, host)
        rows(guest)
        look(guest)
        guest.tap('l1', 'Game')
        shaders(guest)
        ends(guest, host, 'systems')
        # A question
        match(host, guest)
        menu(host, guest)
        question(host)
        ends(host, guest, 'games')
        # What was set is the game's own look and buttons
        host.said()
        host.play('Duel')
        solo = host.said()
        for line in lines:
            part = line.split('\t')[1]
            assert any(line.split('\t')[0] == s.split('\t')[0] and part in s.split('\t') for s in solo), (line, solo)


def turns(tmp):
    """Take Turns is a match on one handheld, so its disc and its Reset are its own"""
    with handhelds(tmp, (Wired, 'r36s', 'turns')) as (h,):
        h.tap('a', 'games', 'Duel')
        h.tap('x', 'Duel')
        h.seek('Multiplayer')
        h.tap('a', 'Multiplayer', 'Two Handhelds')
        h.seek('Take Turns')
        h.tap('a', 'Multiplayer', 'Start a new game?')
        h.tap('a')
        h.wait(lambda: h.state()['game'], 'the match')
        h.runs()
        h.tap('menu')
        h.over('Game', 'Continue')
        h.said()
        assert h.round() == ['Continue', 'Disc', 'Reset', 'Quit']
        assert set(h.said()) <= {'DISC'}
        h.seek('Reset')
        h.tap('a')
        h.wait(lambda: 'RESUME' in h.sent[h.read:], 'the game to go on')
        assert 'RESET' in h.said()


def main():
    failed = 0
    with ThreadPoolExecutor(2) as pool, tempfile.TemporaryDirectory(prefix='zm-') as scratch:
        jobs = []
        for what, case in (('with another handheld', another), ('Take Turns', turns)):
            tmp = Path(scratch) / case.__name__
            tmp.mkdir()
            jobs.append((what, pool.submit(case, tmp)))
        for what, job in jobs:
            error = job.exception()
            print(f'match menu: {what}: {"FAILED, " + str(error) if error else "passed"}')
            failed += bool(error)
    sys.exit(failed > 0)


if __name__ == '__main__':
    main()
