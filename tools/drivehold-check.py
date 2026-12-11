#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-drivehold: the second card left held by a usbdrive that did not
end is given back to cardslot at the launcher's start (src/usbdrive_screen.c,
usb_drive_start). usbdrive and the launcher never run at the same time, so a
card still held then has no holder left, and cardslot keeps it unmounted
until someone says "release".

The host launcher in desk mode's dummy window, on tools/desk's sample card,
with a stand-in for cardslot: its state file (ZYPEROS_CARDSLOT_STATE) and
its FIFO (ZYPEROS_CARDSLOT_CTL), read here while the launcher runs:

  - as the R36S (two card slots), the state "held": "release" is written
    once, before the home is up
  - as the R36S, every other state (mounted, ejected, unreadable, reading,
    absent) and no state file at all: nothing is written
  - as the Pixel 2 (one slot), "held": nothing is written

--binary runs another launcher (one from before, which writes nothing and
fails). build-native/zyperos must be built (make native)."""
import argparse
import errno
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
from deskwalk import Walk, ask  # noqa: E402

fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def state_text(word):
    return (f'seq 7\nstate {word}\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n'
            f'label GAMES\nserial 1A2B-3C4D\nsize 255869321216\n')


def drain(fd):
    """What waits on the FIFO's read end"""
    out = b''
    while True:
        try:
            b = os.read(fd, 4096)
        except OSError as e:
            if e.errno == errno.EAGAIN:
                break
            raise
        if not b:
            break
        out += b
    return out.decode(errors='replace')


def run(desk, binary, tmp, name, device, word, want):
    """One start as `device` with the stand-in state saying `word` (None: no
    state file); `want` what the FIFO must get"""
    card = tmp / f'card-{name}'
    desk.make_card(card, device, False)
    slot = tmp / f'cardslot-{name}'
    slot.mkdir()
    state, ctl = slot / 'state', slot / 'ctl'
    if word is not None:
        state.write_text(state_text(word))
    os.mkfifo(ctl)
    # cardslot's end of its FIFO, open before the launcher starts, as
    # cardslot holds it while it runs
    rd = os.open(ctl, os.O_RDONLY | os.O_NONBLOCK)
    sock = Path(tempfile.gettempdir()) / f'zyperos-drivehold-{os.getpid()}-{name}.sock'
    flags = tmp / f'flags-{name}'
    flags.mkdir()
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / f'ctl-{name}'),
               ZYPEROS_CARDSLOT_STATE=str(state), ZYPEROS_CARDSLOT_CTL=str(ctl),
               ZYPEROS_CARD2=str(tmp / f'mnt-{name}'))
    env.pop('ZYPEROS_HEADLESS', None)
    logf = tmp / f'{name}.log'
    with open(logf, 'w') as log:
        p = subprocess.Popen([str(binary), '--device', device], env=env, stdout=log, stderr=subprocess.STDOUT)
        walk = Walk(sock, p, logf)
        try:
            # The start's requests come before the home is drawn
            up = walk.up()
            check(up, f'{name}: the launcher is up as the {device}')
            got = drain(rd)
            check(got == want, f'{name}: cardslot got {got!r}' + ('' if got == want else f', not {want!r}'))
            try:
                ask(sock, 'quit')
                p.wait(timeout=30)
            except Exception:
                pass
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            os.close(rd)
            if sock.exists():
                sock.unlink()
    if fails:
        print('    the log:', logf)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', type=Path, default=ROOT / 'build-native/zyperos', help='the launcher to run')
    args = ap.parse_args()
    if not args.binary.is_file():
        print(f'check-drivehold: {args.binary} missing (make native)')
        return 1
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-drivehold-'))
    try:
        print('a card left held, as the R36S:')
        run(desk, args.binary, tmp, 'held', 'r36s', 'held', 'release\n')
        print('every other state, and none:')
        for word in ('mounted', 'ejected', 'unreadable', 'reading', 'absent'):
            run(desk, args.binary, tmp, word, 'r36s', word, '')
        run(desk, args.binary, tmp, 'none', 'r36s', None, '')
        print('one slot (the Pixel 2), "held" in the state file:')
        run(desk, args.binary, tmp, 'one-slot', 'pixel2', 'held', '')
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f'drivehold: {"all passed" if not fails else f"{len(fails)} failed (kept in {tmp})"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
