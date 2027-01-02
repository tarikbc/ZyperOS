#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-whatsnew-walk: A on every row of MENU > Help > What's New shows
something (src/whatsnew.c), in the real launcher in desk mode's dummy window.

The card is one where nothing a row leads to is there yet: no app installed
and no list of the store's kept, no song and no video, no sign-in, no Wi-Fi.
That is a card right after an update, and where a page that has nothing to
show would open nothing. ZYPEROS_NEWS_ALL shows every row, whatever this
computer has. For each row, by the table in src/whatsnew.c:

  - it goes to a row of MENU: MENU stands on that row, by its name;
  - it opens something: another panel, or another picture than the page's, not
    of one color, and B leads back to MENU or the home. A message is another
    picture alone (the desk's `state` stays the page's), and it goes by itself;
  - it opens nothing (its line says NULL): the page stays as it is.

Every wait is for an event (tools/deskwalk.py).

    python3 tools/whatsnew-walk-check.py          (make check-whatsnew-walk, after make native)
"""
import importlib.machinery
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import i18n  # noqa: E402

BINARY = ROOT / 'build-native/zyperos'
ROW = "What's New"       # MENU > Help's row
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


def heading():
    """The page's heading as far as the version: "New in ", which the desk's
    `state` says and the row's name does not"""
    return next(i18n.get(s, 'en') for s in i18n.parse([]) if s.id == 'whatsnew.heading').split('%s')[0]


def table():
    """[(key, name, what A opens or None, the rows of MENU it goes to, whether it says something where MENU has none)]"""
    label = dict(re.findall(r'full\[(PM_\w+)\]\s*=\s*\(menu_row\)\{\s*T\((S_\w+)\)',
                            (ROOT / 'src/sys_menu.c').read_text()))
    source = (ROOT / 'src/whatsnew.c').read_text()
    english = {i18n.cname(s.id): i18n.get(s, 'en') for s in i18n.parse([])}
    page = re.search(r'static const news NEWS\[\] = \{(.*?)\n\};', source, re.S)[1]
    out = []
    for key, name, plain, opens in re.findall(
            r'\{ "(\w+)", (\w+), (NULL|"[^"]+"), .*?, \w+, (\w+), (?:MENU_SND_\w+|0) \},', page):
        own = re.search(rf'^static void {opens}\(app \*a\)\s*\{{(.*?)\}}$', source, re.S | re.M)
        out.append((key, plain.strip('"') if plain != 'NULL' else english[name],
                    None if opens == 'NULL' else opens,
                    [english[label[r]] for r in re.findall(r'\bPM_\w+', own[1])] if own else [],
                    bool(own and 'hometoast_' in own[1])))
    assert len(out) == page.count('{ "'), 'a row of NEWS reads another way than this check knows'
    return out


def apart(a, b):
    """How much of the screen differs between two pictures, 0 to 1"""
    from PIL import Image, ImageChops

    d = ImageChops.difference(Image.open(a).convert('RGB'), Image.open(b).convert('RGB'))
    h = d.convert('L').point(lambda v: 255 if v > 24 else 0).histogram()
    return h[255] / sum(h)


def plain(f):
    """Whether a picture is of one color"""
    from PIL import Image

    return all(hi - lo < 24 for lo, hi in Image.open(f).convert('RGB').getextrema())


def main():
    try:
        import PIL  # noqa: F401
    except ImportError:
        print('skipped: the walk through What\'s New, no Pillow in this Python')
        return 0
    if not BINARY.is_file():
        print(f'check-whatsnew-walk: {BINARY} missing (make native)')
        return 1
    rows, PAGE = table(), heading()
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zywn-'))
    card, sock, log = tmp / 'card', tmp / 'd.sock', tmp / 'log'
    rs.demo_card(card, None, {'artwork': {}})
    for d in ('Music', 'Videos', 'Audiobooks', 'Apps'):
        shutil.rmtree(card / d, ignore_errors=True)
    (tmp / 'flags').mkdir()
    system = tmp / 'system'
    system.write_text('has apps store usbdrive hostapd\n')
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'),
               ZYPEROS_SYSTEM_FILE=str(system), ZYPEROS_NEWS_ALL='1',
               ZYPEROS_MESHNET=str(ROOT / 'tools/mesh-fake.py'), ZYPEROS_MESH_SOCKET=str(tmp / 'm.sock'),
               MESH_FAKE_LOG=str(tmp / 'fake.log'))
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, p, log)
    n = 0

    def shot():
        nonlocal n
        n += 1
        f = tmp / f'{n}.png'
        dw.ask(sock, f'shot {f}')
        return f

    def still(ceiling=None):
        """The picture of the screen at rest: its art in, no pop-up of the
        music's song, and two pictures of it, frames apart, the same. Two
        asked for one after the other can be one frame, of a panel that is
        still opening (tools/menukeys-check.py waits the same way). The last
        one at the ceiling, for a page that moves by itself"""
        last = []

        def same():
            s = w.state()
            if s.get('art') is not True or s.get('songpop') is not False:
                return False
            a = shot()
            dw.ask(sock, 'wait-frames 4', dw.CEILING)
            last[:] = [shot()]
            return apart(a, last[0]) == 0
        dw.until(same, ceiling)
        return last[0] if last else shot()

    def differs(a, b):
        print(f'       {apart(a, b):.4f} of the screen differs: {a.name} and {b.name}; the desk says {w.state()}')

    def again(key, ok, most=5, wait=6):
        """`key` until ok(): a press sent while a panel opens or closes is
        let go by, as a player's is"""
        for _ in range(most):
            if ok():
                return True
            w.press(key)
            if dw.until(lambda: p.poll() is not None or ok(), wait):
                return p.poll() is None
        return False

    def page():
        """The page up, from wherever a row led"""
        for _ in range(6):
            if w.at(PAGE) or w.at('systems'):
                break
            was = w.state().get('screen')
            w.press('b')
            dw.until(lambda: w.state().get('screen') != was, 3)
        if w.at(PAGE):
            return True
        if not again('menu', lambda: not w.at('systems')):
            return False
        for _ in range(12):
            if w.at('Help'):
                break
            was = w.state().get('screen')
            w.press('r1')
            dw.until(lambda: w.state().get('screen') != was, 3)
        return w.to('down', ROW, 'Help') and again('a', lambda: w.at(PAGE, rows[0][1]))

    try:
        check(w.up('systems'), 'the launcher is up')
        for key, name, opens, jumps, says in rows:
            if p.poll() is not None:
                check(False, f'{key}: the launcher ended before it')
                break
            if not check(page() and w.to('down', name, PAGE, len(rows) + 1), f'{key}: the page has "{name}"'):
                print(f'       the desk says {w.state()}')
                continue
            before = still()
            w.press('a')
            if not opens:
                w.state()
                w.state()
                check(w.at(PAGE, name) and apart(before, still()) < 0.01, f'{key}: nothing to open, and the page stays')
            elif jumps:
                there = dw.until(lambda: (not w.at(PAGE) and w.state().get('screen') != 'systems')
                                 or (says and apart(before, shot()) > 0.05), 10)
                focus = w.state().get('focus')
                check(there and (focus in jumps or (says and w.at(PAGE))), f'{key}: A stands on its row of MENU ({focus})')
            else:
                seen = [before]

                def other():
                    if not w.at(PAGE):
                        return True
                    seen.append(shot())
                    return apart(before, seen[-1]) > 0.05
                there = dw.until(other, 10)
                message = w.at(PAGE)
                after = seen[-1] if message else still(10)
                if not check(there and not plain(after) and apart(before, after) > 0.05 and p.poll() is None,
                             f'{key}: A shows something'):
                    differs(before, after)
                if message:
                    if not check(dw.until(lambda: apart(before, shot()) < 0.01, 20),
                                 f'{key}: the message goes, and the page is there'):
                        differs(before, shot())
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'check-whatsnew-walk: kept {tmp}')
    print('check-whatsnew-walk: ' + (f'{len(fails)} FAILED' if fails else f'{len(rows)} rows, ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
