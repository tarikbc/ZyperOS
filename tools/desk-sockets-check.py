#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-desk-sockets: tools/desk's sockets fit a Unix socket's path from any checkout.

A Unix socket's path holds 104 bytes on macOS, its ending 0 among them, and
the launcher binds desk mode's control socket as the path with ".new" added
(src/device/desk.c). From a checkout deep in the disk the socket in
build-native/desk did not fit: the launcher said "too long" among its own
lines, `tools/desk shot` said no window was running, and no picture came.

Here tools/desk is loaded with its checkout moved into a folder deeper than
that, and every socket it gives (each handheld's control socket, the
launcher's command channel, Diatom's) is bound for real, ".new" and all, and
let go. From a short checkout they stay in build-native/desk. Two deep
checkouts get names of their own. A temporary folder too deep for them too
stops `tools/desk` with words that say so. The path the old code gave from the
deep checkout is bound too, and must be refused, or this check proves nothing
on this computer."""
import contextlib
import importlib.machinery
import importlib.util
import io
import os
import socket
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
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


def binds(path):
    """Whether a socket binds at path + ".new", as the launcher binds it"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    staged = str(path) + '.new'
    try:
        s.bind(staged)
        return True
    except OSError:
        return False
    finally:
        s.close()
        with contextlib.suppress(OSError):
            os.unlink(staged)


def moved(desk, root):
    """tools/desk as if its checkout were at root"""
    desk.ROOT = root
    desk.DESK = root / 'build-native/desk'


def main():
    desk = desk_module()
    with tempfile.TemporaryDirectory(prefix='zds-', dir='/tmp') as t:
        tmp = Path(t)
        short_tmp = tmp / 't'
        short_tmp.mkdir()
        tempfile.tempdir = str(short_tmp)

        deep = tmp / ('a-checkout-folder-deep-in-the-disk-' * 4) / 'ZyperOS'
        moved(desk, deep)
        old = desk.DESK / f'{desk.DEVICES[0]}.sock'
        check(not binds(old), f'the old place from a deep checkout is refused here ({len(str(old)) + 4} bytes)')

        for device in desk.DEVICES:
            bad = []
            for what, path in (('control socket', desk.sock_path(device)),
                               ('command channel', desk.ctl_dir(device) / 'ctl.sock'),
                               ("Diatom's socket", desk.short_sock(f'{device}-diatom.sock'))):
                path.parent.mkdir(parents=True, exist_ok=True)
                if str(path).startswith(str(desk.DESK)) or not binds(path):
                    bad.append(f'{what} {path}')
            check(not bad, f'{device}: its control socket, command channel and Diatom\'s socket from a deep '
                           f'checkout bind' + (f': not {", ".join(bad)}' if bad else ''))

        first = desk.sock_path(desk.DEVICES[0])
        moved(desk, tmp / ('another-checkout-folder-deep-in-the-disk-' * 4) / 'ZyperOS')
        check(desk.sock_path(desk.DEVICES[0]) != first, 'two deep checkouts: a socket name of their own each')

        moved(desk, tmp / 'z')
        check(all(desk.sock_path(d).parent == desk.DESK for d in desk.DEVICES) and
              desk.ctl_dir(desk.DEVICES[0]).parent == desk.DESK,
              'a short checkout: its sockets stay in build-native/desk')

        long_tmp = tmp / ('a-temporary-folder-deep-in-the-disk-' * 4)
        long_tmp.mkdir()
        tempfile.tempdir = str(long_tmp)
        moved(desk, deep)
        said = io.StringIO()
        try:
            with contextlib.redirect_stderr(said):
                desk.sock_path(desk.DEVICES[0])
            stopped = False
        except SystemExit:
            stopped = True
        words = said.getvalue()
        check(stopped and 'no room for the socket' in words and 'TMPDIR' in words,
              f'no room in the temporary folder either: stopped, with the reason ({words.strip()[:60]}...)')
        tempfile.tempdir = None

    if fails:
        print(f'check-desk-sockets: {len(fails)} failed')
        return 1
    print('check-desk-sockets: every socket fits, from any checkout')
    return 0


if __name__ == '__main__':
    sys.exit(main())
