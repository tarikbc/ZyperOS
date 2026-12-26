#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-cli: what the launcher does with a command line typed over SSH.

    python3 tools/cli-check.py build-native/zyperos

An option that asks one thing (--dump, --set...) answers and exits. It ends no
SSH session: it is typed over one, beside a launcher that runs. An option this
build does not have, or one with its value missing, starts nothing and exits
with 2, where it used to start a second launcher over the one running.

The SSH half needs Linux, where the launcher has an SSH: a stand-in for a
session, a process in a mount namespace of its own with a shadow of ours bound
over /etc/shadow and that namespace's name in the file src/sshlink.c keeps it
in, is alive after each option and gone after a launcher really starts. One
with the same name in that file and no shadow of ours is a port, whose
namespace got the number of a session's that had ended: it goes on. The file is
this check's own (ZYPEROS_DESK_SSH_NS), so no launcher of another check ends
either.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIN = Path(sys.argv[1]).resolve()
OWN_NS = ['unshare', '--user', '--map-root-user', '--mount', '--propagation', 'unchanged']
failed = 0


def check(ok, what):
    global failed
    print(('  ok   ' if ok else '  FAIL ') + what)
    failed += not ok


def card(base):
    root = base / 'root'
    root.mkdir()
    shutil.copy(ROOT / 'config/systems.cfg',
                root / 'systems.cfg')
    for d in ('Roms', 'flags', 'userdata', 'shared'):
        (base / d).mkdir()
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(root), 'ZYPEROS_CARD': str(base),
                        'ZYPEROS_ROMS': str(base / 'Roms'), 'ZYPEROS_USERDATA': str(base / 'userdata'),
                        'ZYPEROS_SHARED': str(base / 'shared'), 'ZYPEROS_WEB': str(base),
                        'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'),
                        'ZYPEROS_FLAG_DIR': str(base / 'flags'), 'ZYPEROS_CTL_DIR': str(base / 'ctl'),
                        'ZYPEROS_DESK_SSH_NS': str(base / 'ssh.ns')}
    for k in ('ZYPEROS_AUTOLAUNCH', 'ZYPEROS_DESK_SOCK', 'ZYPEROS_DESK_FORCE'):
        env.pop(k, None)
    return env


def run(env, *args):
    """The exit code (None: still running after 20 s, so a launcher) and stderr"""
    try:
        r = subprocess.run([str(BIN), *args], env=env, cwd=ROOT, capture_output=True, text=True,
                           stdin=subprocess.DEVNULL, timeout=20)
    except subprocess.TimeoutExpired:
        return None, ''
    return r.returncode, r.stderr


def options(env):
    print('an option this build does not have:')
    for args in (['--no-such-option'], ['--no-such-option', 'PSP'], ['--shot', '/dev/null', '--no-such-option'],
                 ['--jump'], ['--set'], ['--coreopts']):
        rc, err = run(env, *args)
        name = next(a for a in reversed(args) if a.startswith('--'))
        check(rc == 2 and name in err, '%s: says so and exits with 2 (%s)' % (' '.join(args), rc))


def asleep(at, *first):
    """A process asleep in a mount namespace of its own, whose name is left where sshlink.c leaves one"""
    p = subprocess.Popen(OWN_NS + ['sh', '-c', first[0] + ' && exec sleep 300' if first else 'exec sleep 300',
                                   'sh', *first[1:]])
    for _ in range(100):
        if Path('/proc/%d/comm' % p.pid).read_text() == 'sleep\n':
            break
        time.sleep(0.05)
    else:
        p.kill()
        raise AssertionError('the stand-in did not come up')
    at.write_text(os.readlink('/proc/%d/ns/mnt' % p.pid))
    return p


def session(at):
    """A stand-in for a session: the PIN's shadow is bound in its namespace, as src/sshlink.c's spawn binds it"""
    shadow = at.parent / 'zyperos-ssh/shadow'
    shadow.parent.mkdir(exist_ok=True)
    shadow.write_text('root:*:0:0:99999:7:::\n')
    return asleep(at, 'mount --bind "$1" /etc/shadow', str(shadow))


def ssh(base, env):
    print('an option typed over SSH, a session open:')
    meta = base / 'none.tsv'
    meta.write_text('')
    at = base / 'ssh.ns'
    p = session(at)
    for args in (['--dump'], ['--set', 'tour.done=1'], ['--meta', str(meta)], ['--titles', str(meta)],
                 ['--game-rows', 'GB', 'x.gb'], ['--coreopts', 'PSP'], ['--no-such-option']):
        run(env, *args)
        alive = p.poll() is None and at.exists()
        check(alive, '%s: the session goes on' % ' '.join(a.replace(str(base), '') for a in args))
        if not alive:
            p.kill()
            p.wait()
            p = session(at)
    print('a launcher that starts, a session left by one before it:')
    gone, forgot = started(env, at, p)
    check(gone, 'it ends that session')
    check(forgot, 'and forgets it')
    print("a launcher that starts, a port in the namespace with an ended session's number:")
    gone, forgot = started(env, at, asleep(at))
    check(forgot, 'it looks, and forgets the number')
    check(not gone, 'the port goes on')


def started(env, at, p):
    """A launcher starts beside `p`: whether `p` was ended, and the name in `at` with it"""
    q = subprocess.Popen([str(BIN)], env=env, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL)
    # The file goes after the session does, so what it is to end is ended by then
    for _ in range(400):
        if not at.exists():
            break
        time.sleep(0.05)
    forgot = not at.exists()
    try:
        p.wait(0.5)
        gone = True
    except subprocess.TimeoutExpired:
        gone = False
    for x in (q, p):
        if x.poll() is None:
            x.kill()
        x.wait()
    return gone, forgot


def main():
    with tempfile.TemporaryDirectory(prefix='zycli-') as d:
        env = card(Path(d))
        options(env)
        if not sys.platform.startswith('linux'):
            print('skipped: the SSH half (the launcher has an SSH on Linux alone)')
        elif not shutil.which('unshare') or subprocess.run(OWN_NS + ['true'], capture_output=True).returncode:
            print('skipped: the SSH half (no namespaces for an ordinary user here)')
        else:
            ssh(Path(d), env)
    return bool(failed)


if __name__ == '__main__':
    sys.exit(main())
