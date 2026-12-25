#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-mesh-walk: Private Network's pages under the buttons (src/mesh_screen.c),
in the real launcher in desk mode's dummy window, with a stand-in for the
network's program (tools/mesh-fake.py) and a sign-in already on the card. This
computer has no Wi-Fi of the launcher's, so no program starts and the devices
page says what it waits for.

  - MENU > Connections > Private Network is the devices page;
  - X, and A, on this handheld are its details: Address, Turn Off, Sign Out;
  - B puts them away, and the page is as it was before them, by itself: no
    press after it, no news from the network;
  - Turn Off is Turn On the next time, and on again;
  - Sign Out asks first, and B there keeps the sign-in; A signs out, and the
    sign-in is off the card.
Every wait is for an event (tools/deskwalk.py).

    python3 tools/mesh-walk-check.py          (make check-mesh-walk, after make native)
"""
import importlib.machinery
import importlib.util
import os
import shutil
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


def main():
    if not BINARY.is_file():
        print(f'check-mesh-walk: {BINARY} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zymw-'))
    card, sock, log = tmp / 'card', tmp / 'd.sock', tmp / 'log'
    rs.demo_card(card, None, {'artwork': {}})
    kept = card / 'userdata/mesh/meshnet/state.json'
    kept.parent.mkdir(parents=True)
    kept.write_text('a' * 64)
    (tmp / 'flags').mkdir()
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'),
               ZYPEROS_MESHNET=str(ROOT / 'tools/mesh-fake.py'), ZYPEROS_MESH_SOCKET=str(tmp / 'm.sock'),
               MESH_FAKE_LOG=str(tmp / 'fake.log'))
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, p, log)

    def shot(name):
        f = tmp / f'{name}.png'
        dw.ask(sock, f'shot {f}')
        return f

    def page_back(before, what):
        """The page as `before` with nothing pressed for it"""
        check(w.at(PAGE) and dw.until(lambda: apart(before, shot('now')) < 0.01, 5), what)

    try:
        check(w.up(), 'the launcher is up')
        w.step('menu', 'Games')
        for tab in ('Display', 'Sound', 'Connections'):
            w.step('r1', tab)
        check(w.to('down', 'Private Network', 'Connections'), 'MENU > Connections has Private Network')
        check(w.step('a', PAGE), 'A opens the devices page')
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
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'check-mesh-walk: kept {tmp}')
    print('check-mesh-walk: ' + (f'{len(fails)} FAILED' if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
