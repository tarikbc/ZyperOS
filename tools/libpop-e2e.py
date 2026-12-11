#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-libpop's walk: Zyper's pop-up while a start reads the card again
(src/libpop.h, DESIGN.md 11.79), on the real launcher (build-native/zyperos,
make native) in desk mode's dummy window as the Pixel 2.

A start shows the saved library at once and reads the card again behind it
(src/savedlib.h, lib_read_step). Copy thousands of games on and that read
takes many seconds, and before this nothing on screen said it was going on:
the new games and systems appeared later with no sign of where they came
from. Four starts on a scratch card:

1. the first, 4 NES and 3 Game Boy games and no saved library: the card is
   read before the first frame, and the saved library written;
2. a slow card (tools/slowcard.c: each directory entry under its Roms waits
   1 ms, as a card that reads slowly), with 2996 NES games and 600 SNES games
   copied on since: the pop-up comes up a hold-scan (1 s) into the read and
   not before, and says "Updating the library"; while it is up its count of
   the games found rises, also inside a folder (a count no folder's read ends
   on: the count is said as a directory is read); a press on the home moves
   the cursor meanwhile; at the end it says "3596 new games" under "1 new
   system", and the home's row makes room, SNES coming into it; then it goes;
3. the same card at its own pace, nothing changed: nothing comes up;
4. one NES game more, at its own pace: nothing while it reads, and at its
   end "1 new game" under "On the shelves now";
5. MENU > Rescan Folder on the SNES shelf, the card reading slowly again,
   with 400 SNES and 200 Genesis games copied on while the launcher runs:
   the menu closes at once and no "Scanning..." panel is drawn; the pop-up
   comes up at once, the read being asked for, and counts; a press on the
   shelf moves its cursor meanwhile; at its end "600 new games" under "1 new
   system", the shelf there with its new games and the cursor where it was.

What the pop-up said and how far into the read, from the launcher's log
("library: said HEAD / BODY, N ms into the read"); its count, the cursor and
the row's arrival from desk's `state` (libpop, cursor, arrivals, came). Every
wait is for an event (tools/deskwalk.py), with a ceiling reached only when it
never comes. --binary runs another launcher, to show this check fails there.
"""
import argparse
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
NES_NEW, SNES_NEW, ENTRY_US = 2996, 600, 1000
HOLD_SCAN = None        # src/design.h's DS_MS_HOLD_SCAN, read below
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
desk = module('desk', ROOT / 'tools/desk')


def define(header, name):
    m = re.search(rf'#define {name} (\d+)', (ROOT / header).read_text())
    return int(m.group(1))


def shim(tmp):
    """tools/slowcard.c, built for this machine"""
    out = ROOT / 'build-native/slowcard.so'
    src = ROOT / 'tools/slowcard.c'
    if not out.exists() or out.stat().st_mtime < src.stat().st_mtime:
        out = tmp / 'slowcard.so'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-shared', '-fPIC', '-o', str(out),
                        str(src), '-ldl'], check=True)
    return out


def games(folder, n, ext, first=0):
    folder.mkdir(parents=True, exist_ok=True)
    for i in range(first, first + n):
        (folder / f'Game {i:04d}.{ext}').write_bytes(b'')


class Start:
    """One start of the launcher on the card, `slow` with each directory entry
    under its Roms waiting ENTRY_US"""

    def __init__(self, binary, card, tmp, name, slow=None):
        self.tmp, self.name = tmp, name
        short = Path(tempfile.gettempdir())
        self.sock = short / f'zylp-{os.getpid()}-{name}.sock'
        env = desk.card_env(card, None)
        flags = tmp / f'{name}-flags'
        flags.mkdir(exist_ok=True)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(tmp / f'{name}-ctl'))
        env.pop('ZYPEROS_HEADLESS', None)
        if slow:
            env.update(SLOWCARD_ROOT=str(card / 'Roms'), SLOWCARD_US=str(ENTRY_US))
            env['DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'] = str(slow)
        self.logp = tmp / f'{name}.log'
        self.out = open(self.logp, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, cwd=ROOT,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.w = dw.Walk(self.sock, self.proc, self.logp)

    def log(self):
        return self.logp.read_text(errors='replace')

    def said(self):
        """What the pop-up said, as drawn: (head, body, ms into the read)"""
        return [(m.group(1), m.group(2), int(m.group(3)))
                for m in re.finditer(r'^library: said (.*) / (.*), (\d+) ms into the read$', self.log(), re.M)]

    def checked(self):
        """The start's read of the card is over: its line"""
        return re.search(r'^saved library: (the card is as the shelves show it|\d+ new games?, )', self.log(), re.M)

    def end(self):
        try:
            dw.ask(self.sock, 'quit')
            self.proc.wait(timeout=dw.CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError):
            pass
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        if self.sock.exists():
            self.sock.unlink()


def first(binary, card, tmp):
    print('the first start: the card read, the saved library written')
    s = Start(binary, card, tmp, '1-first')
    try:
        ok = s.w.up('systems') and dw.until(s.checked)
        check(ok and (card / 'userdata/saved-library').is_file(), 'the home up and the saved library written')
    finally:
        s.end()


def slow_start(binary, card, tmp, slow):
    print(f'{NES_NEW} NES and {SNES_NEW} SNES games copied on, a card that reads slowly')
    games(card / 'Roms/NES', NES_NEW, 'nes', first=100)
    games(card / 'Roms/SNES', SNES_NEW, 'sfc')
    total = 4 + 3 + NES_NEW + SNES_NEW
    s = Start(binary, card, tmp, '2-slow', slow)
    seen, moved, early = [], None, []
    try:
        if not s.w.up('systems'):
            check(False, 'the launcher up on the home')
            return
        # Every frame's state until the read is over and the pop-up has said
        # what changed and gone: its count while up, and a press meanwhile
        def watch():
            nonlocal moved
            st = s.w.state()
            lp = st.get('libpop') or {}
            if lp.get('up'):
                seen.append((lp.get('ms', 0), lp.get('head', ''), lp.get('body', '')))
                if lp.get('ms', 0) < HOLD_SCAN:
                    early.append(lp.get('ms'))
                if moved is None and lp.get('body') == 'Updating the library':
                    was = st.get('cursor')
                    s.w.press('right')
                    moved = dw.until(lambda: s.w.state().get('cursor') not in (None, was))
            done = s.checked() and any(b != 'Updating the library' for _, _, b in s.said())
            return done and not lp.get('up')
        dw.until(watch, ceiling=dw.CEILING * 2)
        said = s.said()
        up = [ms for h, b, ms in said if b == 'Updating the library']
        check(bool(up), f'the pop-up came up while the card was read ({said or "nothing said"})')
        if up:
            check(up[0] >= HOLD_SCAN, f'...a hold-scan into the read, not before ({up[0]} ms)')
        check(not early, f'never drawn before hold-scan ({early[:3]})')
        counts = []
        for _, head, body in seen:
            m = re.fullmatch(r'(\d+) games? found', head)
            if body == 'Updating the library' and m:
                counts.append(int(m.group(1)))
        distinct = sorted(set(counts))
        check(len(distinct) >= 3, f'its count rose while it was up ({len(distinct)} counts: {distinct[:4]}...)')
        check(counts == sorted(counts), 'never going back')
        # where a folder's read ends, in either order of NES and SNES after
        # the Game Boy's 3 (systems.cfg's order or A to Z)
        ends = {0, 3, 3 + 4 + NES_NEW, 3 + SNES_NEW, 4 + NES_NEW, SNES_NEW, 4 + NES_NEW + SNES_NEW, total}
        inside = [c for c in distinct if c not in ends]
        check(bool(inside), f'...also inside a folder, as its directory was read ({inside[:3]})')
        check(moved is True, 'a press on the home moved the cursor while it was up')
        added = NES_NEW + SNES_NEW
        check(any(h == '1 new system' and b == f'{added} new games' for h, b, _ in said),
              f'at the end: "{added} new games" under "1 new system" ({said[-1:]})')
        st = s.w.state()
        check(st.get('arrivals', 0) >= 1 and 'SFC' in (st.get('came') or '').split(','),
              f'the row made room and SNES came into it (arrivals {st.get("arrivals")}, came "{st.get("came")}")')
        check(st.get('libpop', {}).get('up') is False, 'and then it went')
    finally:
        s.end()


def fast_unchanged(binary, card, tmp):
    print('the same card at its own pace, nothing changed')
    s = Start(binary, card, tmp, '3-same')
    try:
        ok = s.w.up('systems') and dw.until(s.checked)
        check(ok and 'the card is as the shelves show it' in s.log(), 'the read found the card as the shelves show it')
        # a few passes more, for a frame that would draw it
        for _ in range(3):
            s.w.state()
        check(not s.said(), f'nothing came up ({s.said()})')
        check(s.w.state().get('arrivals') == 0, 'and the row did not move')
    finally:
        s.end()


def fast_changed(binary, card, tmp):
    print('one NES game more, at its own pace')
    (card / 'Roms/NES/One More.nes').write_bytes(b'')
    s = Start(binary, card, tmp, '4-one')
    try:
        ok = s.w.up('systems') and dw.until(lambda: any(b == '1 new game' for _, b, _ in s.said()))
        said = s.said()
        check(ok, f'at its end: "1 new game" ({said or "nothing said"})')
        check(any(h == 'On the shelves now' and b == '1 new game' for h, b, _ in said),
              '...under "On the shelves now"')
        check(not any(b == 'Updating the library' for _, b, _ in said),
              'nothing came up while it read')
    finally:
        s.end()


def rescan(binary, card, tmp, slow):
    print('MENU > Rescan Folder on the SNES shelf, games copied on while it runs, a card that reads slowly')
    s = Start(binary, card, tmp, '5-rescan', slow)
    seen, moved = [], None
    try:
        # the start's own read over first (slow too, nothing changed)
        if not (s.w.up('systems') and dw.until(lambda: s.checked() and s.w.state().get('libpop', {}).get('up') is False,
                                               ceiling=dw.CEILING * 2)):
            check(False, 'the launcher up and the start\'s read over')
            return
        games(card / 'Roms/SNES', 400, 'sfc', first=1000)
        games(card / 'Roms/Genesis', 200, 'md')
        ok = s.w.to('right', 'SFC', screen='systems') and s.w.step('a', screen='games') and \
            s.w.step('menu', screen='SNES') and s.w.to('down', 'Rescan Folder', screen='SNES')
        check(ok, 'the SNES shelf\'s menu on Rescan Folder')
        if not ok:
            return
        said = len(s.said())
        s.w.press('a')
        closed = dw.until(lambda: s.w.at('games'))
        check(closed, 'A: the menu closes, back on the shelf')
        def watch():
            nonlocal moved
            st = s.w.state()
            lp = st.get('libpop') or {}
            if lp.get('up'):
                seen.append((lp.get('head', ''), lp.get('body', '')))
                if moved is None and lp.get('body') == 'Updating the library':
                    was = st.get('cursor')
                    s.w.press('right')
                    moved = dw.until(lambda: s.w.state().get('cursor') not in (None, was))
            return any(b != 'Updating the library' for _, b, _ in s.said()[said:]) and not lp.get('up')
        dw.until(watch, ceiling=dw.CEILING * 2)
        after = s.said()[said:]
        up = [ms for h, b, ms in after if b == 'Updating the library']
        check(bool(up) and up[0] < HOLD_SCAN, f'the pop-up up at once, asked for ({after[:1] or "nothing said"})')
        check('Scanning...' not in s.w.drawn(), 'no "Scanning..." panel')
        counts = sorted({int(m.group(1)) for h, b in seen if b == 'Updating the library'
                         for m in [re.fullmatch(r'(\d+) games? found', h)] if m})
        check(len(counts) >= 3, f'its count rose while it read ({len(counts)} counts)')
        check(moved is True, 'a press on the shelf moved its cursor while it read')
        check(any(h == '1 new system' and b == '600 new games' for h, b, _ in after),
              f'at its end: "600 new games" under "1 new system" ({after[-1:]})')
        check(s.w.at('games') and 'Rescan Folder' not in (s.w.state().get('focus') or ''),
              'and the shelf is still there')
    finally:
        s.end()


def main():
    global HOLD_SCAN
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    ap.add_argument('--keep', help='keep the card and logs in this folder')
    args = ap.parse_args()
    if subprocess.run(['pkg-config', '--exists', 'sdl2', 'SDL2_image', 'SDL2_ttf']).returncode != 0:
        print('skipped: no SDL2 here to build the launcher with')
        return 0
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(f'FAIL no {binary}: make native first')
        return 1
    HOLD_SCAN = define('src/design.h', 'DS_MS_HOLD_SCAN')
    tmp = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix='libpop-e2e-'))
    tmp.mkdir(parents=True, exist_ok=True)
    card = tmp / 'card'
    shutil.rmtree(card, ignore_errors=True)
    for d in ('ZyperOS', 'userdata', 'shared', 'web'):
        (card / d).mkdir(parents=True)
    shutil.copy(ROOT / 'config/systems.cfg', card / 'ZyperOS/systems.cfg')
    games(card / 'Roms/NES', 4, 'nes')
    games(card / 'Roms/Game Boy', 3, 'gb')
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        first(binary, card, tmp)
        slow_start(binary, card, tmp, shim(tmp))
        fast_unchanged(binary, card, tmp)
        fast_changed(binary, card, tmp)
        rescan(binary, card, tmp, shim(tmp))
    finally:
        if not args.keep and not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'\n{len(fails)} FAILED (the launcher\'s logs: {tmp})')
        return 1
    print('\nok: a long read of the card says so, counts, says what changed and makes room; a short one says '
          'only what changed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
