#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A match whose link breaks and comes back, as its two players see it: two
launchers in desk mode's dummy window, each with its own Diatom, card and
ZyperNet (match-desk.py), on USB Cable and on Wireless.

The cable goes out and in again. A break that is over in a moment shows nothing:
the two stand still and go on. A longer one shows "Link lost" on both, with the
time that the match waits yet, and no game runs under it. It goes by itself as
the link is back, with no press, and both games run on. MENU on the page opens
that player's own menu, and a break under a pause shows on the other one and
goes again. X leaves the match at any moment. Nobody comes back: after two
minutes the match is over on both, which say "Link lost", and the saves are as
they were. On Wireless nothing of either one reaches the other, as out of range, and
then the guest's Wi-Fi drops the network and has no address until it is back. Last
the host's Wi-Fi adapter loses contact, and its network with it: the host makes the
same one again as the adapter is in, and the guest joins it.

Usage: holds-desk.py [CASE...]"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import runpy
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).parent))
from wire import Wire

desk = runpy.run_path(str(Path(__file__).with_name('match-desk.py')))
AWAY = 'Link lost'
PAUSED = 'The other player paused'
TAKES = .6                  # a page that came by itself takes a button half a second later (USBPOWER_TAKES_MS)


class Handheld(desk['Handheld']):
    def games(self, cores):
        out = super().games(cores)
        self.cable = self.home.parent / 'cable'
        return {**out, 'ZYPEROS_DESK_PEER': str(self.cable)}

    def lost(self):
        """The page comes over the game, and says for how long the match waits yet"""
        def there():
            s = self.state()
            if s['game'] or (s['screen'], s['focus']) != ('Multiplayer', AWAY):
                return False
            return s['takes'] and s['front']
        left = self.wait(there, f'{AWAY} over the game')
        assert re.fullmatch(AWAY + r' · [01]:\d\d', left), (self.name, left)

    def since(self, mark):
        """What the panel showed from there on"""
        return self.shown.read_text().splitlines()[mark:]

    def mark(self):
        return len(self.shown.read_text().splitlines())

    def stands(self, within=1.5):
        """Its game runs out of the other one's buttons, and is still"""
        end, at = time.monotonic() + within, -1
        while (now := self.frames()) != at:
            assert time.monotonic() < end, f'{self.name}: its game runs on'
            at = now
            time.sleep(.3)


class Cable:
    """A plug in both ports: one file for the two launchers"""
    name = 'USB Cable'

    def __init__(self):
        self.port = self.at = desk['port']()

    def plug(self, hs):
        self.file = hs[0].cable
        self.file.touch()

    def cut(self):
        self.file.unlink()

    def mend(self):
        self.file.touch()


class Air(Wire):
    """One of the two goes out of range: nothing of it is heard, it hears nothing, and no
    interface says so"""
    name = 'Wireless'

    def __init__(self):
        self.at = desk['port']()
        super().__init__(self.at)

    def plug(self, hs):
        pass


class Dropped:
    """The guest's Wi-Fi drops the host's network, as it does some seconds out of range: the
    system takes its address away, and gives it one when it has joined again"""
    name = 'Wireless'

    def __init__(self):
        self.port = self.at = desk['port']()

    def plug(self, hs):
        self.file = hs[1].air / '.dropped'

    def cut(self):
        self.file.touch()

    def mend(self):
        self.file.unlink()


class Unplugged(Dropped):
    """The host's Wi-Fi adapter loses contact: its network is gone for both, and the launcher
    makes it again once the adapter is in"""
    def plug(self, hs):
        self.file = hs[0].air / '.unplugged'


def meets(host, guest, way):
    for h in (host, guest):
        h.tap('a', 'games', 'Duel')
        h.tap('x', 'Duel')
        h.seek('Multiplayer')
        h.tap('a', 'Multiplayer', 'Two Handhelds')
        h.tap('a', 'Multiplayer', 'Host')
        if h is guest:
            h.tap('right', 'Multiplayer', 'Join')
        h.tap('a', 'Multiplayer', 'Wireless')
        if way.name != 'Wireless':
            h.seek(way.name)
        h.tap('a')
    if way.name == 'Wireless':
        guest.at('Wireless', 'Choose the handheld to join')
        guest.tap('a')
    for h in (host, guest):
        h.wait(lambda: h.state()['game'], 'the match')
        h.runs()


def both_run(hs):
    for h in hs:
        h.wait(lambda: h.state()['game'], 'the game again')
        h.runs()


def moment(hs, way):
    """Less than a page needs to come: two seconds with no word of the other one, which a slow
    computer can take for the same break"""
    marks, t = [h.mark() for h in hs], time.monotonic()
    way.cut()
    time.sleep(.4)
    way.mend()
    both_run(hs)
    took = time.monotonic() - t
    for h, mark in zip(hs, marks):
        assert not h.since(mark) or took > 2, (h.name, took, h.since(mark))


def breaks(hs, way, seconds=6):
    marks = [h.mark() for h in hs]
    way.cut()
    for h in hs:
        h.lost()
        h.stands()
    for h in hs:
        h.shot('away-' + way.name.split()[-1].lower())
    time.sleep(seconds)
    way.mend()
    both_run(hs)
    for h, mark in zip(hs, marks):
        # Under the page that goes is the game's own last picture
        said = [s for s in h.since(mark) if s != '(picture)']
        assert said == [f'Multiplayer|{AWAY}', '(game)'], (h.name, said)


def menus(hs, way):
    """This player's own menu from the page, and a break under the other one's"""
    host, guest = hs
    way.cut()
    for h in hs:
        h.lost()
    time.sleep(TAKES)
    guest.tap('menu', 'Game', 'Continue')
    way.mend()
    host.at('Multiplayer', PAUSED)
    way.cut()
    host.at('Multiplayer', AWAY)
    guest.at('Game', 'Continue')
    way.mend()
    host.at('Multiplayer', PAUSED)
    guest.tap('a')
    both_run(hs)


def leaves(hs, way):
    """X is there all the while, and a button that the game had is no press of the page's"""
    host, guest = hs
    way.cut()
    for h in hs:
        h.lost()
    for h in hs:
        time.sleep(TAKES)
        h.tap('x')
        h.wait(lambda: not h.state()['game'] and not h.state()['message'] and h.state()['screen'] in desk['SHELVES'], 'the shelf')


def never(hs, way):
    """An end, with no press of anybody"""
    t = time.monotonic()
    way.cut()
    for h in hs:
        h.lost()
    for h in hs:
        h.seconds = 150
        h.wait(lambda: desk['LOST'] in h.since(0), 'the end of the wait')
        h.wait(lambda: not h.state()['message'], 'the shelf')
    took = time.monotonic() - t
    assert 118 < took < 130, took
    way.mend()


CASES = {
    'USB Cable': (('pixel2', 'r36s'), Cable, (moment, breaks, moment, menus, leaves)),
    'USB Cable, never back': (('r36s', 'brick'), Cable, (never,)),
    'Wireless': (('pixel2', 'brick'), Air, (moment, breaks, menus, leaves)),
    'Wireless, the guest drops it': (('brick', 'r36s'), Dropped, (breaks, menus, leaves)),
    "Wireless, the host's adapter": (('pixel2', 'r36s'), Unplugged, (moment, breaks, moment, menus, leaves)),
    "Wireless, the host's adapter never back": (('r36s', 'pixel2'), Unplugged, (never,)),
}


def one(name, devices, way, steps):
    hs, way = [], way()
    with tempfile.TemporaryDirectory(prefix='zo-') as tmp:
        try:
            for who, device, number in zip(('host', 'guest'), devices, (way.at, way.port)):
                hs.append(Handheld(Path(tmp), device, who, number, wifi=False))
            way.plug(hs)
            kept = [desk['saves'](h) for h in hs]
            meets(*hs, way)
            for step in steps:
                step(hs, way)
                print(f'match holds on the screen: {name}: {step.__name__}', flush=True)
            for h, was in zip(hs, kept):
                assert desk['saves'](h) == was, (h.name, 'a match changed a save')
        except BaseException:
            for h in hs:
                print(f'--- {h.name} ({h.device}), shown {h.shown.read_text().splitlines()[-12:] if h.shown.exists() else []}',
                      h.log.read_text(errors='replace')[-2500:], sep='\n', file=sys.stderr)
            raise
        finally:
            for h in hs:
                h.close()


def main():
    wanted = {c: v for c, v in CASES.items() if not sys.argv[1:] or c in sys.argv[1:]}
    failed = 0
    with ThreadPoolExecutor(3) as pool:
        jobs = {c: pool.submit(one, c, *v) for c, v in wanted.items()}
        for c, job in jobs.items():
            error = job.exception()
            print(f'match holds on the screen: {c}: {f"FAILED, {error!r}" if error else "passed"}', flush=True)
            failed += bool(error)
    sys.exit(failed > 0)


if __name__ == '__main__':
    main()
