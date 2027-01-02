#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-mesh-walk: Private Network's pages under the buttons (src/mesh_screen.c),
in the real launcher in desk mode's dummy window, with a stand-in for the
network's program (tools/mesh-fake.py). Three walks.

The first has a sign-in to Meshnet already on the card. This computer has no
Wi-Fi of the launcher's, so no program starts and the devices page says what it
waits for:

  - MENU > Connections > Private Network is the devices page;
  - X, and A, on this handheld are its details: Address, Turn Off, Sign Out;
  - B puts them away, and the page is as it was before them, by itself: no
    press after it, no news from the network;
  - Turn Off is Turn On the next time, and on again;
  - Sign Out asks first, and B there keeps the sign-in; A signs out, and the
    sign-in is off the card.

The second begins signed out with both services in the image, on a network that
is a file (ZYPEROS_DESK_NET), whatever networks this computer has, and is
Tailscale's:

  - the two services, each with its first page, and B back to the choice; Y
    there is the page for a player with neither, and B back again;
  - this handheld's details name the account, and each of their rows still
    does what it says;
  - with no network the page for that, and with one the code;
  - a second network with addresses of a private network's range: the page
    waits and says so, and has a code again once that network is gone;
  - a server of the player's own, typed, that says no: the page says so in its
    name, its details have Sign Out, and A brings the link after all;
  - that server is asked no more once the player went back, to the first page
    or to the choice: the next sign-in is at Tailscale's own;
  - an auth key it does not accept is said in its name;
  - taken off the network on another device: signed out, with those words;
  - a sign-in that ran out: its page, a new sign-in stopped is that page
    again, and Sign Out from its details leaves nothing on the card.
The third is Immich's, whose search finds no server: the player's devices are
on its page, no phone among them, and A on one is the keyboard with its name.
Every wait is for an event (tools/deskwalk.py).

    python3 tools/mesh-walk-check.py          (make check-mesh-walk, after make native)
"""
import importlib.machinery
import importlib.util
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

BINARY = ROOT / 'build-native/zyperos'
PAGE = 'Meshnet'
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


class Lost(Exception):
    """A walk that is not where it should be: what follows would only wait"""


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


def apart(a, b):
    """How much of the screen differs between two pictures, 0 to 1"""
    from PIL import Image, ImageChops

    d = ImageChops.difference(Image.open(a).convert('RGB'), Image.open(b).convert('RGB'))
    h = d.convert('L').point(lambda v: 255 if v > 24 else 0).histogram()
    return h[255] / sum(h)


def launch(tmp, kept, **more):
    """The launcher on a card of its own, with the file `kept` (its path under
    the card, its text) for a sign-in: the walk, its process, its card"""
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    card, sock, log = tmp / 'card', tmp / 'd.sock', tmp / 'log'
    rs.demo_card(card, None, {'artwork': {}})
    if kept:
        (card / kept[0]).parent.mkdir(parents=True)
        (card / kept[0]).write_text(kept[1])
    (tmp / 'flags').mkdir()
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'),
               ZYPEROS_MESHNET=str(ROOT / 'tools/mesh-fake.py'), ZYPEROS_MESH_SOCKET=str(tmp / 'm.sock'),
               MESH_FAKE_LOG=str(tmp / 'fake.log'), **more)
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    return dw.Walk(sock, p, log), p, card


def to_page(w, *page):
    """MENU > Connections > Private Network"""
    check(w.up(), 'the launcher is up')
    w.step('menu', 'Games')
    for tab in ('Display', 'Sound', 'Connections'):
        w.step('r1', tab)
    check(w.to('down', 'Private Network', 'Connections'), 'MENU > Connections has Private Network')
    check(w.step('a', *page), f'A opens {" ".join(page)}')


def devices(tmp):
    w, p, card = launch(tmp, ('userdata/mesh/meshnet/state.json', 'a' * 64))
    kept = card / 'userdata/mesh/meshnet/state.json'

    def shot(name):
        f = tmp / f'{name}.png'
        dw.ask(w.sock, f'shot {f}')
        return f

    def page_back(before, what):
        """The page as `before` with nothing pressed for it"""
        check(w.at(PAGE) and dw.until(lambda: apart(before, shot('now')) < 0.01, 5), what)

    try:
        to_page(w, PAGE, 'home')
        # The panel it was opened from has left once two pictures are one
        last = [shot('page')]

        def still():
            last.append(shot(f'page{len(last)}'))
            return len(last) > 3 and apart(last[-1], last[-3]) == 0 and 'Needs Wi-Fi' in w.text()
        dw.until(still, 10)
        page = last[-1]
        for key in ('x', 'a'):
            check(w.step(key, None, 'Address'), f'{key.upper()} on this handheld opens its details')
            check(w.rows() == ['Address', 'Turn Off', 'Sign Out'], f'its rows: {w.rows()}')
            w.step('b', PAGE)
            page_back(page, 'B puts them away, and the page is as it was')
        w.step('x', None, 'Address')
        w.to('down', 'Turn Off')
        w.step('a', PAGE)
        w.step('x', None, 'Address')
        check(w.to('down', 'Turn On'), 'Turn Off chosen: the row is Turn On')
        w.step('a', PAGE)
        page_back(page, 'and on again, the page is as it was')
        w.step('x', None, 'Address')
        w.to('down', 'Sign Out')
        check(w.step('a', 'Sign Out', 'Cancel'), 'Sign Out asks first')
        w.step('b', PAGE)
        check(kept.is_file(), 'B there keeps the sign-in')
        w.step('x', None, 'Address')
        w.to('down', 'Sign Out')
        w.step('a', 'Sign Out', 'Cancel')
        check(w.to('right', 'Sign Out', 'Sign Out', 2), 'and Sign Out is beside Cancel')
        w.press('a')
        check(dw.until(lambda: not kept.exists(), 10), 'A there signs out: the sign-in is off the card')
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()


def sign_ins(tmp):
    net = tmp / 'net'
    net.touch()
    w, p, card = launch(tmp, None, ZYPEROS_TAILSCALE=str(ROOT / 'tools/mesh-fake.py'), ZYPEROS_DESK_NET=str(net))
    folder = card / 'userdata/mesh/tailscale'
    TS = 'Tailscale'

    def must(ok, what):
        check(ok, what)
        if not ok:
            raise Lost

    def asked():
        """The servers asked for a link so far, '' for Tailscale's own"""
        f = tmp / 'fake.log'
        lines = f.read_text().splitlines() if f.exists() else []
        return [x[5:] for x in lines if x.split(' ')[0] == 'link']

    def sign_in(server, what):
        """A, and the server that is then asked"""
        n = len(asked())
        must(w.step('a', TS, 'code'), f'{what}: A, the code')
        dw.until(lambda: len(asked()) > n)
        must(asked()[n:] == [server], f'{what}: {server or "Tailscale"} is asked ({asked()[n:]})')

    def keys(*names):
        """Presses on the keyboard, each acted on before the next: the second
        answer after it is from a later pass (deskwalk's rows)"""
        for k in names:
            w.press(k)
            w.state()
            w.state()

    def other(row, *names):
        """Y on the code, the way in at `row`, then the keyboard and Done"""
        must(w.step('y', TS, 'other'), 'Y on the code: the other ways')
        if row:
            must(w.step('right', TS, 'other', lambda: w.state().get('cursor') == row), 'Right: a server of their own')
        keys('a', *names, 'start')

    def own_server():
        """q.o on the keyboard, from q, where it opens: the full stop is two
        rows down and two to the left, round the edge"""
        n = len(asked())
        other(1, 'a', 'down', 'down', 'left', 'left', 'a', 'up', 'up', 'a')
        must(w.at(TS, 'failed') or dw.until(lambda: w.at(TS, 'failed')), 'their server says no: Could Not Connect')
        must(asked()[n:] == ['https://q.o'], f'it was the one asked ({asked()[n:]})')

    try:
        to_page(w, TS, 'pick')
        must(w.step('y', None, 'need'), 'Y: for a player with neither')
        must('zyperos.com/private-network' in w.text(), 'the guide\'s page is named there')
        must(w.step('b', None, 'pick'), 'B: the choice')
        must(w.step('right', None, 'pick', lambda: w.state().get('cursor') == 1), 'Right: the other service')
        must(w.step('a', PAGE, 'intro'), 'A: its first page')
        must(w.step('b', None, 'pick'), 'B: the choice again')
        must(w.step('left', None, 'pick', lambda: w.state().get('cursor') == 0) and w.step('a', TS, 'intro'),
              'Left, A: Tailscale\'s')

        net.unlink()
        must(w.step('a', TS, 'nonet'), 'A with no network: the page for that')
        must(w.step('b', TS, 'intro'), 'B there: the first page')
        net.touch()
        sign_in('', 'with a network')
        must(dw.until(lambda: 'Waiting for your phone' in w.text()), 'the code is there for a phone')
        must(w.step('y', TS, 'other') and w.step('b', TS, 'code'), 'Y, the other ways, and B, the code')

        n = len(asked())
        dw.write_whole(net, '100.100.1.1')
        must(dw.until(lambda: w.at(TS, 'wait')), 'a second network has such addresses: the page waits')
        must('cannot work on this Wi-Fi' in ' '.join(w.drawn()), 'and says why')
        dw.write_whole(net, '')
        must(dw.until(lambda: len(asked()) > n and w.at(TS, 'code')), 'that network is gone: a new code by itself')

        own_server()
        must('q.o had a problem' in w.text(), 'in its name')
        must(w.step('x', TS, 'Sign Out') and w.step('b', TS, 'failed'), 'X: its details, with Sign Out, and B')
        must(w.step('a', TS, 'code'), 'A tries again, and there is the link')
        must(w.step('b', TS, 'intro'), 'B stops it: the first page')
        sign_in('', 'after their own server')

        own_server()
        w.step('a', TS, 'code')
        other(0, 'down', 'down', 'right', 'right', 'right', 'right', *['a'] * 16)
        must(dw.until(lambda: w.at(TS, 'intro')), 'a key it does not accept: signed out')
        must('q.o did not accept this key' in w.text(), 'in its name')
        must(w.step('b', None, 'pick') and w.step('a', TS, 'intro'), 'B, the choice, and Tailscale again')
        sign_in('', 'after the choice')

        other(0, 'right', 'right', 'right', *['a'] * 16)
        must(dw.until(lambda: w.at(TS, 'done')), 'a key it accepts: on the network')
        must((folder / 'signed-in').is_file(), 'the sign-in is on the card')
        must(w.step('a', TS, 'home'), 'A: the devices')
        must(w.step('x', None, 'Address') and 'ana@example.com' in w.text(), 'X: its details name the account')
        w.to('down', 'Sign Out')
        must(w.step('a', 'Sign Out', 'Cancel') and w.step('b', TS, 'home'), 'Sign Out there asks, and B is the devices')
        must(w.step('b', 'Connections', 'Private Network'), 'B: the row')
        must(w.step('a', TS, 'intro'), 'opened again, and taken off the network elsewhere: signed out')
        must('This handheld was removed from' in w.text(), 'with those words')
        must(dw.until(lambda: not folder.exists()), 'and nothing of it is on the card')

        sign_in('', 'after that')
        other(0, *['a'] * 16)
        must(dw.until(lambda: w.at(TS, 'done')) and w.step('a', TS, 'home'), 'on the network again')
        must(w.step('b', 'Connections', 'Private Network') and w.step('a', TS, 'ended'), 'the sign-in ran out: its page')
        sign_in('', 'from there')
        must(w.step('b', TS, 'ended'), 'B stops the new one: that page again')
        must(w.step('x', TS, 'Sign Out') and w.step('a', 'Sign Out', 'Cancel'), 'X, Sign Out: it asks')
        must(w.to('right', 'Sign Out', 'Sign Out', 2), 'Sign Out beside Cancel')
        w.press('a')
        must(dw.until(lambda: 'Signed out' in w.drawn() and w.at(TS, 'intro')), 'signed out: the first page')
        must(dw.until(lambda: not folder.exists()), 'and nothing of it is on the card')
        must(not (card / 'userdata/mesh/tailscale.signed-out').exists(), 'the mark of the sign-out is gone too')
        must(w.step('b', None, 'pick') and w.step('b', 'Connections', 'Private Network'), 'B, B: the row')
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()


def immich(tmp):
    """No Immich server answers: the page has the player's devices, and the
    keyboard the one chosen, with the port to change"""
    (tmp / 'net').touch()
    # A port of this computer's own loopback that nothing listens at
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
    s.close()
    more = [{'name': n, 'addr': f'100.88.14.{i}', 'os': o, 'online': on, 'seen': 0}
            for i, (n, o, on) in enumerate((('attic', 'linux', False), ('phone', 'android', True), ('nas', 'linux', True), ('My Box', 'linux', True)), 4)]
    w, p, card = launch(tmp, ('userdata/mesh/meshnet/state.json', 'a' * 64), ZYPEROS_DESK_NET=str(tmp / 'net'), ZYPEROS_DESK_IMMICH_NET=str(tmp / 'net'),
                        ZYPEROS_DESK_IMMICH_PORT=str(port), MESH_FAKE_DEVICES=json.dumps(more), ZYPEROS_LATE_WORK_MS='0')
    try:
        check(w.up(), 'Immich: the launcher is up')
        w.step('menu', 'Games')
        for tab in ('Display', 'Sound', 'Connections'):
            w.step('r1', tab)
        # The page takes the devices as its search ends. On a handheld the search
        # waits for a network on its way up. Here it asks this computer's loopback
        # alone (finder in src/immichd.c), and is over before a busy computer has
        # started the network's stand-in: so the network is up first
        check(w.to('down', 'Private Network', 'Connections') and dw.until(lambda: 'Connected' in w.drawn()), 'the private network is up')
        check(w.to('down', 'Immich', 'Connections') and w.step('a', 'Immich'), 'its page')
        w.press('a')
        check(dw.until(lambda: w.at('Immich Find', 'den-pc'), 20), f'none found: the devices, on the first: {w.state()}')
        for name in ('nas', 'My Box', 'attic', 'another'):
            check(w.step('right', 'Immich Find', name), f'Right: {name}, the phone not among them')
        check(all(w.step('left', 'Immich Find', n) for n in ('attic', 'My Box', 'nas', 'den-pc')), 'and back to the first')
        check(w.step('a', 'Server Address'), 'A: the keyboard')
        check(w.step('start', 'Email'), 'whose address is taken as it stands: the device is known by its name')
        check(w.step('menu', 'Immich Find', 'den-pc'), 'MENU: the devices again')
        check(w.step('right', 'Immich Find', 'nas') and w.step('right', 'Immich Find', 'My Box') and w.step('a', 'Server Address') and w.step('start', 'Email'),
              'one whose name is no name in an address: by its number')
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()


def main():
    if not BINARY.is_file():
        print(f'check-mesh-walk: {BINARY} missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zymw-'))
    try:
        for name, walk in (('m', devices), ('t', sign_ins), ('i', immich)):
            (tmp / name).mkdir()
            try:
                walk(tmp / name)
            except Lost:
                pass
    finally:
        if not fails and sys.exc_info()[0] is None:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'check-mesh-walk: kept {tmp}')
    print('check-mesh-walk: ' + (f'{len(fails)} FAILED' if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
