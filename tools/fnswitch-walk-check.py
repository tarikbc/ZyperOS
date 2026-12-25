#!/usr/bin/env python3
"""check-fnswitch-walk: MENU > System's rows as drawn are the rows the keys
act on, with an FN switch and without one (DESIGN.md 11.82).

FN Switch is a row only where the handheld has the switch. Its flag once
went into the rows MENU draws and not into the rows its keys and its opening
count (src/sysmenu_screen.c, menu_dev), so on a handheld with no switch every
row under it was one off: the cursor drawn on Storage, A opened LED Lights.
This walks the real launcher (build-native/zyperos, make native) in desk
mode's dummy window on the README's demonstration card, as the Brick and the
Smart Pro (a switch) and as the Pixel 2 and the R36S (none):

  - System's rows, read off the cursor: FN Switch there with a switch, under
    Sticks or Hotkeys and over Power Button, and not there without one;
  - A on Storage opens Storage, and B comes back on it;
  - with a switch, A on FN Switch opens its list, headed FN Switch, and B
    comes back on the row.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py).

    python3 tools/fnswitch-walk-check.py          (make check-fnswitch-walk, after make native)
    python3 tools/fnswitch-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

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


def walk(binary, env, tmp, device, switch):
    sock = Path(tempfile.gettempdir()) / f'zyfn-{os.getpid()}-{device}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / f'{device}.log'
    # Desk mode in SDL's dummy window, as every desk mode check runs it: no
    # window or sound on the computer, desk mode on anyway (src/device/desk.c)
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', device], env=e,
                            stdout=open(log, 'w'), stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    try:
        print(f'as the {device}, {"with" if switch else "without"} an FN switch:')
        ok = w.up('systems') and w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') != '')
        for _ in range(8):
            if not ok or w.at('System'):
                break
            w.step('r1', None)
        check(ok and w.at('System'), 'MENU > System')
        rows = w.rows(most=24)
        has = 'FN Switch' in rows
        check(has == switch, f'FN Switch {"there" if switch else "not there"} ({", ".join(rows)})')
        if switch and has:
            k = rows.index('FN Switch')
            check(k > 0 and rows[k - 1] in ('Sticks', 'Hotkeys') and k + 1 < len(rows) and
                  rows[k + 1] == 'Power Button', 'under Sticks or Hotkeys, over Power Button')
        check(w.to('down', 'Storage', 'System', most=24) and w.step('a', 'Storage'),
              'A on Storage opens Storage')
        check(w.step('b', 'System', 'Storage'), 'B: back on Storage')
        if switch:
            check(w.to('up', 'FN Switch', 'System', most=24) and w.step('a', 'FN Switch'),
                  'A on FN Switch opens its list')
            check(w.step('b', 'System', 'FN Switch'), 'B: back on FN Switch')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-fnswitch-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zyperos-fnswitch-walk-'))
    card = tmp / 'card'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    # A system with no cardslot: the R36S's Storage one page, as the Pixel 2's
    system = tmp / 'system-without'
    system.write_text('has\n')
    env['ZYPEROS_SYSTEM_FILE'] = str(system)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    for device, switch in (('brick', True), ('smartpro', True), ('pixel2', False), ('r36s', False)):
        walk(binary, env, tmp, device, switch)
    if fails:
        print(f'check-fnswitch-walk: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: MENU > System\'s keys act on the rows drawn, with an FN switch and without one')
    return 0


if __name__ == '__main__':
    sys.exit(main())
