#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Two DS in Two Handhelds, and what is on each card after it: two launchers in
desk mode, each with its own card, resident Diatom and ZyperNet program, over
loopback. No display, no LAN.

A core of Diatom's tests stands in for the DS. Its game adds 5 to each byte of
its save on its fifth frame, and its states hold that save, as DSperate's do. So
the save on a card says how often the game went on from it, and a state from
before a match that came back after it would take the match out of the save.

Each player with the game plays it from their own save, whatever its file is
called: over that game, or found on the card. A player without it has a copy for
the match, and nothing of it is on their card after. After each end (Quit in the
menu, POWER, the other handheld gone) each save is whole and has the match in it,
and the game opened from the home goes on from it.

Run after make native, make build-native/zypernet and make -C diatom all stub
radio-stub. Linux: the DS's radio is a packet socket.
Usage: ds-desk.py [PICTURES-FOLDER] [CASE...]"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import runpy
import shutil
import sys
import tempfile
import time

link = runpy.run_path(str(Path(__file__).with_name('link-desk.py')))
root, End, words, port, pick, networks, Handheld = (
    link[k] for k in ('root', 'End', 'words', 'port', 'pick', 'networks', 'Handheld'))
LEFT, told = (link['match'][k] for k in ('LEFT', 'told'))
ADDS, SIZE = 5, 64


class DS(End):
    tag, folder = 'NDS', 'Nintendo DS'

    def games(self, cores):
        built = root / 'diatom/build/desktop'
        for made, core in (('stubcore.so', 'dsperate'), ('radio/dsperate_zypernet_libretro.so', 'dsperate_zypernet')):
            shutil.copyfile(built / made, cores / f'{core}_libretro.so')
        self.rom = self.card / f'Roms/{self.folder}/{self.name} v1.1.nds'
        self.rom.parent.mkdir(exist_ok=True)
        self.save = self.card / f'Saves/{self.folder}/{self.name} v1.1.srm'
        self.save.parent.mkdir(parents=True, exist_ok=True)
        self.value = 16 if self.host else 96
        if self.game:
            self.rom.write_bytes(self.game)
            self.save.write_bytes(bytes([self.value]) * SIZE)
        # Another game of this player's, with its save
        self.rom.with_name('Other.nds').write_bytes(b'other' + bytes(8187))
        self.save.with_name('Other.srm').write_bytes(b'mine' * 16)
        self.stands = self.home / 'stands'
        return dict(STUBCORE_NAME='DSperate', STUBCORE_SAVE=str(SIZE), STUBCORE_SAVE_WRITE=f'5:+{ADDS}',
                    STUBCORE_INPUT_LOG=str(self.pads), STUBCORE_RADIO_STANDS=str(self.stands), DIATOM_CORE_LOG='1')

    def frames(self):
        return Handheld.frames(self)

    def went_on(self, what):
        """Its game went on from the save on the card, and that is on the card with the game still there"""
        self.value += ADDS
        self.wait(lambda: self.save.read_bytes() == bytes([self.value]) * SIZE,
                  f'{what} in the save: {self.value}, not {self.save.read_bytes()[:1]}')

    def whole(self, when):
        got = self.save.read_bytes()
        assert got == bytes([self.value]) * SIZE, (self.name, when, self.value, len(got), set(got))

    def open(self, *how):
        super().open(*how)
        self.went_on('a game alone')


def quit_menu(host, guest):
    """Quit in the menu"""
    host.quit()
    host.shelf()
    told(guest, LEFT)
    guest.shelf()


def power(host, guest):
    """POWER in the match"""
    host.tap('power')
    assert host.launcher.wait(timeout=host.seconds) is not None
    host.diatom.terminate()
    host.diatom.wait()
    told(guest, LEFT)
    guest.shelf()


def crash(host, guest):
    """the other handheld gone"""
    guest.crash()
    host.stands.touch()     # as a DS does that hears nothing of the other one
    host.at('Multiplayer', 'Link lost')     # the match waits for it, until its player leaves
    time.sleep(.6)
    host.tap('x')
    host.shelf()
    guest.start()


AGAIN, EITHER, FIRST = 'multiplayer.own_again', 'multiplayer.either', 'multiplayer.closes_first'
# The two handhelds, where each comes from, whether the guest has the host's
# game, and how it ends; the line on the host's page, on the guest's and on its list
CASES = dict(
    found=(('pixel2', 'r36s'), ('its game', 'Connections'), True, quit_menu, (AGAIN, EITHER, EITHER)),
    copy=(('r36s', 'pixel2'), ('the shelf', 'Connections'), False, quit_menu, (AGAIN, EITHER, EITHER)),
    crash=(('pixel2', 'brick'), ('its game', 'its game'), True, crash, (AGAIN, AGAIN, AGAIN)),
    power=(('r36s', 'pixel2'), ('the shelf', 'its game'), True, power, (AGAIN, AGAIN, AGAIN)))


def one_match(tmp, devices, places, same, end, lines):
    number, hs = port(), []
    lines = [words(l) for l in lines]
    game = f'DS {number} '.encode().ljust(8192, b'\x5a')
    (tmp / 'cable').touch()
    try:
        for i, name in enumerate(('Host', 'Guest')):
            hs.append(DS(tmp, devices[i], name, number, None, game if same or not i else None, SIZE, wifi=False))
        host, guest = hs
        players = [h for h in hs if h.game]
        for h in players:
            h.earlier_day()
        host.page('Wireless', lines[0], places[0])
        guest.page('Wireless', lines[1], places[1])
        kept = guest.card_has()
        pick(guest, lines[2])
        for h in hs:
            h.wait(lambda: h.state()['game'], 'the match')
            h.runs()
        # Won in the match, and on the card of each player who has the game
        for h in players:
            h.went_on('the match')
        host.menu()
        host.shot('ds-menu')
        host.tap('a')
        for h in hs:
            h.runs()
        end(host, guest)
        for h in players:
            h.whole('after the match')
        if not same:
            now = guest.card_has()
            assert now == kept, [p for p in now.keys() | kept.keys() if now.get(p) != kept.get(p)]
            assert not guest.save.exists()
        for h in hs:
            other = h.save.with_name('Other.srm').read_bytes()
            assert other == b'mine' * 16, (h.name, 'another game has lost its save')
            assert not [p for p in h.card.rglob('*.tmp')], h.name
        # The next day: from the save of the match, and never from the state of before it
        for h in players:
            if h.launcher.poll() is None:
                h.open()
                h.quit()
                h.shelf()
                h.whole('the next day')
    except BaseException:
        for h in hs:
            said = [l for l in h.said().splitlines() if re.match('link|zypernet|multiplayer|launch|corestate|resumesave|ctl|sync', l)]
            print(f'--- {h.name} ({h.device}), shown {h.shown.read_text().splitlines()[-12:] if h.shown.exists() else []}',
                  *said[-25:], *[l for l in h.emulator().splitlines() if re.search('radio|save|error|battery', l)][-25:],
                  sep='\n', file=sys.stderr)
        raise
    finally:
        for h in hs:
            h.close()


def main():
    args = sys.argv[1:]
    if args and args[0] not in CASES:
        Handheld.shot.__globals__['pictures'] = Path(args.pop(0)).resolve()
    wanted = args or list(CASES)
    failed = 0
    with ThreadPoolExecutor(2) as pool, tempfile.TemporaryDirectory(prefix='zd-') as scratch:
        jobs = []
        for i, name in enumerate(wanted):
            tmp = Path(scratch).resolve() / str(i)
            tmp.mkdir()
            jobs.append((CASES[name], pool.submit(one_match, tmp, *CASES[name])))
        for (devices, places, same, end, _), job in jobs:
            error = job.exception()
            what = ' and '.join(f'{d} from {p}' for d, p in zip(devices, places))
            print(f'ds desk: {what}, {"each with the game" if same else "the guest with a copy"}, {end.__doc__}: '
                  f'{"FAILED, " + repr(error) if error else "passed"}', flush=True)
            failed += bool(error)
    sys.exit(failed > 0)


if __name__ == '__main__':
    main()
