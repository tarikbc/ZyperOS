#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-port-closed: back from a port that closed as it started, the launcher
says why over the Ports shelf (DESIGN.md 11.33, src/portclosed.h).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, on a card with made-up ports, started as launch.sh starts
it after a port: its record of the run, the flag that brings the shelf back,
and the run's part of the log.

  - a library ZyperOS does not have: the port's name and Close under the
    cursor; Right is Report a Bug, A opens it, and B is back on the shelf;
  - no memory left: Close alone; Right stays on it, and A closes it; the
    next start says nothing, the record gone;
  - B closes the first kind too;
  - nothing said of a port that was played, one with no sure cause in its
    log, one whose runtime is not on the card, PortMaster itself, and after
    MENU+START, which goes to the home.

No report leaves the computer: the Board's address is a port nothing listens
on. Every wait is for an event (tools/deskwalk.py), but for the half second in
which a question that comes by itself takes no press (src/usbpower.h).

    python3 tools/port-closed-check.py          (make check-port-closed, after make native)
"""
import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

PORTS = '/mnt/SDCARD/Roms/Ports/'
START = 'port: ' + PORTS + '%s (the in-game menu, PRT)\n'
LIBRARY = ('./starfarm: error while loading shared libraries: libFLAC.so.8: cannot open shared object file: '
           'No such file or directory\n')
MEMORY = ('<3>[  812.114203] Out of memory: Killed process 4120 (starfarm) total-vm:2913044kB, anon-rss:611232kB, '
          'file-rss:0kB, shmem-rss:0kB, UID:0 pgtables:1500kB oom_score_adj:0\n'
          + PORTS + 'Star Farm.sh: line 134:  4120 Killed                  ./starfarm\n')
RUNTIME = ('mount: mounting ' + PORTS + 'PortMaster/libs/dotnet-8.0.12.squashfs on /tmp/dotnet failed: '
           'No such file or directory\n')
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


def asked(w):
    """The question up, its cursor on Close, and taking presses"""
    ok = w.up('Star Farm', 'Close')
    time.sleep(0.7)
    return ok


class Start:
    """The launcher as it starts after `script` ran `seconds` and left `said`"""
    runs = 0

    def __init__(self, tmp, env, flags, said='', script='Star Farm.sh', seconds=3, home=False, record=True):
        Start.runs += 1
        logs = Path(env['ZYPEROS_USERDATA']) / 'logs'
        logs.mkdir(parents=True, exist_ok=True)
        (logs / 'zyperos.log').write_text(START % script + said + 'port: ended, 0\n')
        if record:
            (flags / 'zyperos_port_ran').write_text(f'{seconds} 0\n{PORTS}{script}\n')
        (flags / 'zyperos_port_return').touch()
        if home:
            (flags / 'zyperos_home').touch()
        Path(env['ZYPEROS_ROOT'], '.last').write_text(f'PRT\n{script}\n')
        self.flags = flags
        self.sock = Path(tempfile.gettempdir()) / f'zypc-{os.getpid()}-{Start.runs}.sock'
        self.sock.unlink(missing_ok=True)
        self.log = tmp / f'{Start.runs}.log'
        self.proc = subprocess.Popen([str(ROOT / 'build-native/zyperos'), '--device', 'r36s'],
                                     env=dict(env, ZYPEROS_DESK_SOCK=str(self.sock)),
                                     stdout=open(self.log, 'w'), stderr=subprocess.STDOUT)
        self.w = dw.Walk(self.sock, self.proc, self.log)

    def __enter__(self):
        return self.w

    def __exit__(self, *_):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)


def main():
    binary = ROOT / 'build-native/zyperos'
    if not binary.is_file():
        print(f'check-port-closed: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zyperos-port-closed-'))
    card, flags = tmp / 'card', tmp / 'flags'
    flags.mkdir()
    rs.portdocs_card(card)
    desk.card_sounds(card)
    env = dict(desk.card_env(card, None), ZYPEROS_FLAG_DIR=str(flags), SDL_VIDEODRIVER='dummy',
               SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_BOARD_URL='http://127.0.0.1:9')
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)

    print('a library ZyperOS does not have:')
    with Start(tmp, env, flags, LIBRARY) as w:
        check(asked(w), "the port's name, the cursor on Close")
        check('This port needs libFLAC.so.8, which ZyperOS does not have.' in ' '.join(w.drawn()),
              'and the library it needs')
        check(w.step('right', 'Star Farm', 'Report a Bug'), 'Right: Report a Bug')
        check(w.step('a', 'Report a Bug'), 'A opens it')
        check(w.step('b', 'games', 'Star Farm'), 'B: the shelf, on the port')
    print('B on it:')
    with Start(tmp, env, flags, LIBRARY) as w:
        check(asked(w) and w.step('b', 'games', 'Star Farm'), 'B closes it, on the shelf')
    print('no memory left, after an hour:')
    with Start(tmp, env, flags, MEMORY, seconds=3600) as w:
        check(asked(w), 'it is said, whatever the port had run')
        w.press('right')
        check(w.at('Star Farm', 'Close'), 'Close alone: Right stays on it')
        check(w.step('a', 'games', 'Star Farm'), 'A closes it, on the shelf')
        check('Report a Bug' not in w.drawn(), 'no Report a Bug was drawn')
    check(not (flags / 'zyperos_port_ran').exists(), "the run's record is gone")
    for what, kw in (
            ('the next start', dict(said=LIBRARY, record=False)),
            ('a port that was played', dict(said=LIBRARY, seconds=600)),
            ('one with no sure cause', dict(said='./starfarm: level 1\n')),
            ('one whose runtime is not on the card', dict(said=RUNTIME)),
            ('PortMaster itself', dict(said=LIBRARY, script='PortMaster.sh')),
            ('MENU+START, to the home', dict(said=LIBRARY, home=True))):
        with Start(tmp, env, flags, **kw) as w:
            where = 'systems' if kw.get('home') else 'games'
            check(w.up(where) and ': why-' not in w.text(), f'{what}: the {"home" if kw.get("home") else "shelf"} alone')
    if fails:
        print(f'check-port-closed: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a port that closed as it started says why, once, and only when it is sure')
    return 0


if __name__ == '__main__':
    sys.exit(main())
