#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-details-power: POWER in what SELECT opens over Game Details'
Achievements, and over one achievement's card, turns the handheld off
(src/ingame_screen.c): the launcher ends, as it does from every other page.
The real launcher in desk mode's dummy window, on the README's media card.

    python3 tools/details-power-check.py       (make check-details-power, after make native)
"""
import importlib.machinery
import importlib.util
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

BINARY = ROOT / 'build-native/zyperos'
GAME = 'Castlevania - Symphony of the Night'
SET = '''#! zyperos-cheevos 2\tgame=1\tconsole=12\ttitle=A set
#:\t1\t5\tFirst\tThe first one.\tb1
1\t0xH0000=1
#:\t2\t10\tSecond\tThe second one.\tb2
2\t0xH0001=1
'''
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


def walk(tmp, card, desk, page):
    """POWER in MP4, opened with SELECT from `page`"""
    run = tmp / page.replace(' ', '')
    (run / 'flags').mkdir(parents=True)
    sock, log = run / 's', run / 'log'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(run / 'flags'), ZYPEROS_CTL_DIR=str(run / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, p, log)
    try:
        ok = w.up('systems') and w.to('right', 'PS1', 'systems', 30) and w.step('a', 'games') \
            and w.at('games', GAME) and w.step('x', GAME)
        if not check(ok, f'{page}: Game Details of a game with achievements'):
            print(f'       {w.state()}')
            return
        if page != 'Game Details':
            w.to('down', 'Achievements', GAME, 30)
            w.press('a')
            w.state()
            w.state()
            if page == 'one achievement':
                w.press('a')
                w.state()
                w.state()
        w.press('select')
        dw.until(lambda: w.at('MP4') or w.at(dw.SHEET))
        if w.at(dw.SHEET):
            if not check(dw.song_tile(sock), f'{page}: the song in Quick Settings'):
                return
            w.step('a', 'MP4')
        up = w.state().get('screen')
        check(str(up).startswith('MP4'), f'{page}: MP4 is over it ("{up}")')
        w.press('power')
        gone = dw.until(lambda: p.poll() is not None, 20)
        check(gone, f'{page}: POWER in "{up}" over it ends the launcher'
              + ('' if gone else f' (still up: {w.state()})'))
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()


def main():
    if not BINARY.is_file():
        print(f'check-details-power: {BINARY} missing (make native)')
        return 1
    desk, rs = module('desk', ROOT / 'tools/desk'), module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zydp-'))
    rs.demo_card(tmp / 'card', None, {'artwork': {}})
    (tmp / f'card/Roms/PlayStation/.cheevos/{GAME} (USA).set').write_text(SET)
    for page in ('Game Details', 'Achievements', 'one achievement'):
        walk(tmp, tmp / 'card', desk, page)
    print(f'check-details-power: {"ok" if not fails else f"{len(fails)} FAIL"}')
    return bool(fails)


if __name__ == '__main__':
    sys.exit(main())
