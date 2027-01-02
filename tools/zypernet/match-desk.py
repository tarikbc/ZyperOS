#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A match between two launchers in desk mode, each with its own resident
Diatom, card and broker, over loopback. No display, no LAN, no game's file.

The host opens its page, the guest picks it by its name, and no other press is
made on either one. They meet on the host's own network, whatever Wi-Fi network
each of them is on, which here has an address that nobody can be met at. That
network is gone with B, and with the match. The guest's list follows the hosts
that come and go, and a network that does not start is said and can be tried again.
Then the panel shows the page that says Starting and the
game: never the home, on both sides, started from the shelf and
over a running game. Then MENU on one and what the other one shows, the level
keys on both, Resume and Quit; and a solo game's save and auto state, byte for
byte, after a match that closed it.

Run after make native, make build-native/zypernet and make -C diatom stub.
Usage: match-desk.py [PICTURES-FOLDER]"""
from concurrent.futures import ThreadPoolExecutor
import errno
from importlib.util import module_from_spec, spec_from_loader
import json
import os
from pathlib import Path
import runpy
import secrets
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace

helpers = runpy.run_path(str(Path(__file__).with_name('hint-desk.py')))
root, request = helpers['root'], helpers['request']
pictures = Path(sys.argv[1]).resolve() if sys.argv[1:] and __name__ == '__main__' else None
LOST, LEFT = '(message)|Link lost', '(message)|The other player left'
SHELVES = ('systems', 'games')
HOME = '192.168.7.7'        # on a Wi-Fi network that no match may use: nothing binds it here
ACCENT = (0xbe, 0xf2, 0x3c)     # design/mock/tokens.js
NEAR_MAX = 8                # src/zypernet/launcher/near.h
ROM = b'NES\x1a' + bytes(16380)


def port():
    """Free for the broker's TCP, on loopback, and for its discovery, which the
    broker opens on every address. So it is one below those that macOS and Linux
    give out (from 49152 and 32768): a connection of another program never has it
    on an address that is not asked here"""
    while True:
        number = secrets.choice(range(20000, 32768))
        with socket.socket() as tcp, socket.socket(type=socket.SOCK_DGRAM) as udp:
            try:
                tcp.bind(('127.0.0.1', number))
                udp.bind(('127.0.0.1', number))
            except OSError as e:
                if e.errno != errno.EADDRINUSE: raise
                continue
            return number


class Handheld:
    space = ()                  # before the launcher's command: a network namespace (reach-check.py)

    def __init__(self, tmp, device, name, number, wifi=True, seconds=60):
        self.seconds, self.device, self.name = seconds, device, name
        self.air = tmp / 'air'      # the handhelds' own networks: one file each, for both launchers
        self.air.mkdir(exist_ok=True)
        self.home = tmp / name
        self.home.mkdir()
        # Its own copy of tools/desk: the folders are the module's
        loader = helpers['desk'].__spec__.loader
        d = module_from_spec(spec_from_loader('desk', loader))
        loader.exec_module(d)
        d.DESK, d.CORES = self.home, self.home / 'cores'
        d.CORES.mkdir()
        self.card = card = self.home / device
        d.make_card(card, device, False, include_media=False)
        broker = card / 'ZyperOS/zypernet'
        broker.write_text(f'#!/bin/sh\nexec "{root}/build-native/zypernet" "$@" --port {number}\n')
        broker.chmod(0o700)
        flags = self.home / 'flags'
        flags.mkdir()
        self.sock, self.ctl = d.sock_path(device), d.ctl_dir(device)
        self.ctl.mkdir(mode=0o700, parents=True, exist_ok=True)
        self.shown, self.pads, self.log = self.home / 'shown', self.home / 'pads', self.home / 'launch.log'
        env = d.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software',
                   ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(self.ctl), ZYPEROS_DESK_SHOWN=str(self.shown), **self.games(d.CORES))
        env['ZYPEROS_DESK_AIR'] = str(self.air)
        env.pop('ZYPEROS_DESK_WIFI', None)
        if wifi:
            env['ZYPEROS_DESK_WIFI'] = HOME
        env.pop('ZYPEROS_HEADLESS', None)
        self.desk, self.env = d, env
        self.start()

    def start(self):
        """On, with what is on its card"""
        for s in (self.sock, self.ctl / 'ctl.sock'):    # of one that ended by no word of its own
            s.unlink(missing_ok=True)
        self.diatom = self.desk.start_diatom(SimpleNamespace(no_build=True, no_cores=True, device=self.device), self.card, self.env)
        assert self.diatom, 'Build desktop Diatom first'
        self.wired(self.env)
        with self.log.open('a') as log:
            self.launcher = subprocess.Popen([*self.space, root / 'build-native/zyperos', '--device', self.device], env=self.env, stdout=log,
                                             stderr=log)
        self.wait(lambda: self.sock.exists() and (self.ctl / 'ctl.sock').exists(), 'the launcher')
        self.wait(lambda: self.state()['screen'] == 'systems', 'the home')

    def wired(self, env):
        """Between the launcher and its Diatom: nothing"""

    def games(self, cores):
        """What it plays: a core in `cores`, the games on its card, and what the launcher and Diatom are told"""
        shutil.copyfile(root / 'diatom/build/desktop/stubcore.so', cores / 'fceumm_libretro.so')
        (self.card / 'Roms/NES/Duel.nes').write_bytes(ROM)
        (self.card / 'Roms/NES/Solo.nes').write_bytes(ROM[:-1] + b'S')
        return dict(STUBCORE_NAME='FCEUmm', STUBCORE_PORTS='2', STUBCORE_SAVE='64',
                    STUBCORE_SAVE_WRITE='5:77', STUBCORE_INPUT_LOG=str(self.pads))

    def wait(self, test, what):
        end = time.monotonic() + self.seconds
        while not (got := test()):
            assert self.launcher.poll() is None, f'{self.name}: the launcher ended, waiting for {what}'
            assert time.monotonic() < end, f'{self.name}: no {what}, at {self.state()["screen"]}|{self.state()["focus"]}'
            time.sleep(.03)
        return got

    def cmd(self, text):
        said = json.loads(request(self.sock, text))
        assert said['ok'], (self.name, text, said)
        return said

    def state(self):
        return self.cmd('state')

    def tap(self, key, screen=None, focus=None):
        """A press, and where it leads. The desk holds a button for 80 ms, and
        its answer comes at the press: one that is still down from the tap
        before would be no press at all"""
        self.wait(lambda: not {*key.split('+')} & {*self.state()['held']}, f'{key} up again')
        self.cmd('tap ' + key)
        if screen or focus:
            self.at(screen, focus)

    def at(self, screen=None, focus=None):
        def there():
            s = self.state()
            return not s['game'] and (not screen or s['screen'] == screen) and (not focus or s['focus'] == focus) and \
                (s['takes'] or screen in SHELVES)
        self.wait(there, f'{screen}|{focus}')

    def over(self, screen, focus):
        """A panel that comes over the running game, and none of before it with
        it: what this one's first frame shows is its own"""
        def there():
            s = self.state()
            if s['game'] or (s['screen'], s['focus']) != (screen, focus):
                return False
            assert s['front'] in ('', focus), f'{self.name}: {s["front"]} on the screen as {focus} opens'
            return s['front'] and s['takes']
        self.wait(there, f'{focus} over the game')

    def seek(self, focus, key='down', most=40):
        for _ in range(most):
            was = self.state()['focus']
            if was == focus:
                return
            self.tap(key)
            self.wait(lambda: self.state()['focus'] != was, f'row after {was}')
        raise AssertionError(f'{self.name}: no row {focus}, at {self.state()["focus"]}')

    def play(self, game):
        said = request(self.ctl / 'ctl.sock', f'open\tpath={self.card}/Roms/NES/{game}.nes\tfresh=1')
        assert said.startswith('ok'), said
        self.wait(lambda: self.state()['game'], 'the game')
        self.runs()

    def frames(self):
        return self.pads.read_text().count('\n') if self.pads.exists() else 0

    def runs(self, n=20):
        at = self.frames()
        self.wait(lambda: self.frames() > at + n, 'the game to run')

    def shot(self, name):
        if pictures:
            pictures.mkdir(parents=True, exist_ok=True)
            self.cmd(f'shot {pictures}/{name}-{self.device}.png')

    def close(self):
        for p in (self.launcher, self.diatom):
            if p.poll() is None:
                p.send_signal(signal.SIGCONT)
                p.terminate()
        for p in (self.launcher, self.diatom):
            try:
                p.wait(timeout=10)
            except subprocess.TimeoutExpired:
                p.kill()


PAGE = 'Multiplayer|Starting'


def choose(h, host):
    h.tap('a', 'Multiplayer', 'Two Handhelds')
    h.tap('a', 'Multiplayer', 'Host')
    if not host:
        h.tap('right', 'Multiplayer', 'Join')
    h.tap('a', 'Multiplayer', 'Wireless')


def open_page(h, host, over):
    """To the page that waits for the other one, over a running game or from the shelf"""
    if over:
        h.play('Duel' if host else 'Solo')
        h.tap('menu', 'Game')
        h.seek('Multiplayer')
    elif host:
        h.tap('a', 'games', 'Duel')
        h.tap('x', 'Duel')
        h.seek('Multiplayer')
    else:
        # The menu opens at the tab where it was left
        tabs = ('Games', 'Display', 'Sound', 'Connections')
        h.tap('menu')
        h.wait(lambda: (s := h.state())['takes'] and s['screen'] in tabs, 'the menu')
        for tab in tabs[tabs.index(h.state()['screen']) + 1:]:
            h.tap('r1', tab)
        h.seek('Multiplayer')
    if over or host:
        choose(h, host)
    else:
        h.tap('a', 'Multiplayer', 'Wireless')
    h.tap('a')


WAITS, LOOKS = 'Waiting for the other ZyperOS handheld', 'Looking for ZyperOS handhelds'
LIST = 'Wireless', 'Choose the handheld to join'
NO_NETWORK = '(message)|Wireless did not start'
NES_MATCH = 'A temporary match.'
OWN_COPY = 'Your copy of the game uses its own save. For another edition, open that one first.'


def networks(h):
    return sorted(p.name for p in h.air.iterdir())


def chosen(h):
    """The row in the accent colour once it has glided there: its top and its height"""
    was, row = None, accent(h)
    while row != was:
        was, row = row, accent(h)
    return row


def accent(h):
    """Its top and its height, in the one column of the picture that no name reaches"""
    picture = h.home / 'list.bmp'
    h.cmd(f'shot {picture}')
    h.wait(picture.exists, 'its picture')
    bmp = picture.read_bytes()
    picture.unlink()
    at, wide, tall, size = (int.from_bytes(bmp[i:i + n], 'little') for i, n in ((10, 4), (18, 4), (22, 4), (28, 2)))
    size //= 8
    line = -(-wide * size // 4) * 4         # a row ends on a fourth byte, and the last row is first
    column = [bmp[i:i + 3] for i in range(at + wide * 7 // 8 * size, at + tall * line, line)][::-1]
    assert len(column) == tall and size in (3, 4), (h.name, 'not the picture asked for', wide, tall, size)
    rows = [y for y, pixel in enumerate(column) if pixel == bytes(ACCENT[::-1])]
    assert rows and rows == list(range(rows[0], rows[0] + len(rows))), (h.name, 'no whole row under the cursor', rows)
    return rows[0], len(rows)


def crowd(guest, line):
    """More handhelds wait than the list takes, each with the longest name: the
    row under the cursor is always on the page, whole, and a press past the last
    one is the first"""
    more = [guest.air / f'ZyperOS-GBC-R36H Pro Max {i:04X}' for i in range(NEAR_MAX + 1)]
    for p in more:
        p.touch()
    row = lambda: guest.state()['cursor']
    guest.wait(lambda: row() == NEAR_MAX - 1 or guest.tap('up'), 'the last of a full list')
    guest.tap('down')
    guest.wait(lambda: row() == 0, 'the first one')
    first = top, height = chosen(guest)
    for i in range(1, NEAR_MAX):
        guest.tap('down')
        guest.wait(lambda: row() == i, f'row {i + 1} of {NEAR_MAX}')
        was, (top, tall) = top, chosen(guest)
        assert tall == height and top >= was, (guest.name, 'row', i, 'at', top, tall, 'after', was, height)
    assert top > first[0], (guest.name, 'the cursor stayed on one row', top)
    guest.shot('crowd')
    guest.tap('down')
    guest.wait(lambda: row() == 0, 'the first one again')
    for p in more:
        p.unlink()
    guest.wait(lambda: line().startswith(NES_MATCH), 'the host')


def meet(host, guest, over):
    """The guest picks the host by its name, and that is the last press on either side"""
    def own():
        return [n for n in networks(host) if n.startswith('ZyperOS-NES-')]

    def again():
        if over:
            choose(host, True)
        host.tap('a')
    host.at('Multiplayer', WAITS)
    guest.at(*LIST)
    assert len(own()) == 1, networks(host)
    host.shot('waits')
    # B on that page: the network goes with it, and the guest looks on
    host.tap('b', *(('Game', 'Multiplayer') if over else ('Multiplayer', 'Wireless')))
    assert not own(), own()
    guest.at('Multiplayer', LOOKS)
    guest.shot('looks')
    # No network, no wait: it is said, and the next try is as the first one
    host.air.rename(host.air.with_name('no-air'))
    again()
    host.wait(lambda: any(said.startswith(NO_NETWORK) for said in host.shown.read_text().splitlines()[-3:]), 'word of it')
    host.shot('no-network')
    host.air.with_name('no-air').rename(host.air)
    assert not own(), own()
    host.wait(lambda: not host.state()['message'], 'its end')       # it goes by itself
    host.at(*(('Game', 'Multiplayer') if over else ('Multiplayer', 'Wireless')))
    again()
    host.at('Multiplayer', WAITS)
    guest.at(*LIST)
    assert len(own()) == 1, networks(host)
    # Another one waits near, with a Game Boy game: each row says what its match is
    other = host.air / 'ZyperOS-GB-Brick 0C11'
    other.touch()
    line = lambda: guest.state()['line']
    guest.wait(lambda: line().startswith(NES_MATCH), 'the host')
    guest.wait(lambda: line() == OWN_COPY or guest.tap('down'), 'the other one')
    guest.tap('up')
    guest.wait(lambda: line().startswith(NES_MATCH), 'the host')
    guest.shot('list')
    crowd(guest, line)
    guest.tap('a')
    for h in (host, guest):
        h.wait(lambda: h.state()['game'], 'the match')
    other.unlink()


def saves(h):
    """Each game's own files, the cartridge among them: a game copied for the
    match is on no card after it"""
    return {p: p.read_bytes() for p in h.card.rglob('*') if p.is_file() and p.name.startswith(('Solo', 'Duel'))}


def started(h, over):
    """Starting, and then the match: nothing between them"""
    def since():
        shown = h.shown.read_text().splitlines()
        return shown[shown.index(PAGE):]
    h.wait(lambda: since()[-1] == '(game)', "the match's first frame")
    after = since()
    assert after == [PAGE, '(game)'], (h.name, 'over a game' if over else 'from the shelf', after)


def levels(h):
    """A level key on this page moves the level, and the bar shows it"""
    before = h.state()['osd']
    h.tap('voldown')
    h.wait(lambda: h.state()['osd'][0] and h.state()['osd'] != before, 'the level bar')


def told(h, why=LEFT):
    """The one that did not end the match is told why it is over: that player
    left, which is no lost link. The message goes by itself, also while this
    test waits for the other one, so it is read from what the panel showed"""
    def since():
        shown = h.shown.read_text().splitlines()
        return shown[len(shown) - shown[::-1].index('(game)'):]
    h.wait(lambda: LOST in since() or LEFT in since(), 'word of the end')
    assert why in since(), (h.name, since())


def quit_menu(host, guest):
    """Quit in the menu"""
    host.tap('menu', 'Game', 'Continue')
    guest.at('Multiplayer', 'The other player paused')
    host.tap('down', 'Game', 'Quit')
    host.tap('a')
    told(guest)


def quit_held(host, guest):
    """Quit on the one that waits for the other one's menu"""
    host.tap('menu', 'Game', 'Continue')
    guest.at('Multiplayer', 'The other player paused')
    time.sleep(.6)              # the page came by itself: a button counts half a second later (USBPOWER_TAKES_MS)
    guest.tap('x')
    told(host)


def power(host, guest):
    """POWER in the match: off, as from any game"""
    host.tap('power')
    assert host.launcher.wait(timeout=host.seconds) is not None
    told(guest)


def crash(host, guest):
    """The other one's ZyperNet is gone, with no word: that one's match is over, and
    this one waits for it until its player leaves (holds-desk.py has the rest)"""
    subprocess.run(['pkill', '-KILL', '-P', str(guest.launcher.pid), 'zypernet'], check=True)
    told(guest, LOST)
    host.at('Multiplayer', 'Link lost')
    time.sleep(.6)
    host.tap('x')


ENDS = {'Quit': quit_menu, 'Quit where it waits': quit_held, 'POWER': power, 'the other one gone': crash}


def one_match(tmp, devices, host_over, guest_over, end, wifi):
    def reached(what):
        """Said as it happens: a match takes a minute, more on a slow computer,
        and check-run.py takes a check that says nothing for one that hangs"""
        print(f"match desk: {' and '.join(devices)}, {end}: {what}", flush=True)
    number = port()
    hs = []
    try:
        for name, device in zip(('host', 'guest'), devices):
            hs.append(Handheld(tmp, device, name, number, name in wifi))
        host, guest = hs
        if devices[1] == 'brick':
            (guest.card / 'Roms/NES/Duel.nes').unlink()     # copied for the match, and only for it
        open_page(host, True, host_over)
        open_page(guest, False, guest_over)
        meet(host, guest, host_over)
        reached('met')
        for h, over in ((host, host_over), (guest, guest_over)):
            h.runs()
            started(h, over)
        kept = [saves(h) for h in hs]
        for (h, over), own in zip(((host, host_over), (guest, guest_over)), kept):
            assert over == any(p.name.endswith('.auto.state') for p in own), (h.name, list(own))
        reached('plays')
        # MENU on one: its menu, and why on the other one; each has its levels
        host.tap('menu')
        host.over('Game', 'Continue')
        guest.over('Multiplayer', 'The other player paused')
        at = [h.frames() for h in hs]
        for h, name in ((host, 'menu'), (guest, 'held')):
            h.shot(name)
            levels(h)
            h.shot(name + '-level')
        assert [h.frames() for h in hs] == at, 'a game ran under a menu'
        host.tap('a')
        for h in hs:
            h.runs()
        reached('one menu')
        # The other way, and both menus at once: each player says when to go on
        guest.tap('menu')
        guest.over('Game', 'Continue')
        host.over('Multiplayer', 'The other player paused')
        guest.shot('menu')
        host.shot('held')
        host.tap('menu', 'Game', 'Continue')
        guest.tap('a')
        guest.at('Multiplayer', 'The other player paused')
        host.tap('a')
        for h in hs:
            h.runs()
        reached('both menus')
        ENDS[end](host, guest)
        reached('ended')
        for h, was in zip(hs, kept):
            if h.launcher.poll() is None:
                h.wait(lambda: not h.state()['game'] and not h.state()['message'], 'the shelf')
            assert saves(h) == was, (h.name, 'a match changed a save')
            if h.launcher.poll() is None:
                assert not networks(h), (h.name, 'still on', networks(h))
                h.play('Solo')
    except BaseException:
        for h in hs:
            print(f'--- {h.name} ({h.device}), shown {h.shown.read_text().splitlines()[-12:] if h.shown.exists() else []}',
                  h.log.read_text(errors='replace')[-1500:], sep='\n', file=sys.stderr)
        raise
    finally:
        for h in hs:
            h.close()


CASES = [(('pixel2', 'r36s'), False, False, 'Quit where it waits', ()), (('pixel2', 'r36s'), True, True, 'Quit', ('host',)),
         (('pixel2', 'brick'), False, True, 'the other one gone', ('host', 'guest')), (('brick', 'pixel2'), True, False, 'POWER', ('guest',))]


def main():
    failed = 0
    with ThreadPoolExecutor(2) as pool, tempfile.TemporaryDirectory(prefix='zm-') as scratch:
        jobs = []
        for i, case in enumerate(CASES):
            tmp = Path(scratch) / str(i)
            tmp.mkdir()
            jobs.append((case, pool.submit(one_match, tmp, *case)))
        for (devices, host_over, guest_over, end, wifi), job in jobs:
            what = ', '.join(f'{d} {"over a game" if over else "from the shelf"}'
                             for d, over in zip(devices, (host_over, guest_over)))
            error = job.exception()
            print(f'match desk: {what}, {' and '.join(wifi) or 'neither'} on Wi-Fi, ended by {end}: {"FAILED, " + str(error) if error else "passed"}', flush=True)
            failed += bool(error)
    sys.exit(failed > 0)


if __name__ == '__main__':
    main()
