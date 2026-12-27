#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-port-follower: the kernel's log goes on past a port with the in-game
menu, and the menu still ends with portkeys.

launch.sh starts `zyperos.elf --kernel-follow` once for the whole session
(src/kfollow.h). run_port ended "an in-game menu still up" with
`killall -TERM zyperos.elf` after every port that has the menu, and the
follower has that name too, so from the session's first such port on the log
had no kernel lines: the logs testers send. The menu is portkeys's child, and
portkeys waits for it to its end, TERM or not, so nothing was left for that
killall but the follower, and a menu whose portkeys was killed first; that
one now gets the kernel's TERM as portkeys goes (PR_SET_PDEATHSIG in
menu_spawn), and no zyperos.elf is ended by its name.

  - launch.sh's run_port, on a copy with the card and /tmp in a scratch
    folder (as check-pico8-quit), a port with the menu's tag and one without:
    the follower started at the session's start is the same process, never
    TERMed, when the launcher comes back after each. killall's stand-in ends
    by name as busybox's does (every process whose comm is the name), so any
    such call reaches the follower;
  - tools/portkeys.c's own menu_spawn, compiled: its menu gets a TERM once
    the portkeys that started it is gone without waiting for it;
  - no script on the card (sd/) ends zyperos.elf by its name.
Linux only (/proc, prctl): elsewhere it says it skipped, and --docker runs it
in tools/p8fx-gl.Dockerfile's Ubuntu 24.04.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IMAGE = 'zyperos-p8fx-gl'
PORT_MENU_ARG = '--port-menu'   # src/portmenu.h
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def docker():
    if not shutil.which('docker'):
        print('skipped: no Docker for --docker')
        return 0
    if subprocess.run(['docker', 'image', 'inspect', IMAGE], capture_output=True).returncode:
        print(f'port-follower: building {IMAGE} (tools/p8fx-gl.Dockerfile, once)')
        if subprocess.run(['docker', 'build', '-q', '-t', IMAGE, '-f',
                           str(ROOT / 'tools/p8fx-gl.Dockerfile'), str(ROOT / 'tools')]).returncode:
            print(f'skipped: could not build the {IMAGE} image')
            return 0
    return subprocess.run(['docker', 'run', '--rm', '-v', f'{ROOT}:/z:ro', '-w', '/z', IMAGE,
                           'python3', 'tools/port-follower-check.py']).returncode


def put(path, text, run=True):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if run:
        path.chmod(0o755)


def alive(pid):
    try:
        os.kill(pid, 0)
    except OSError:
        return False
    # A zombie is gone too
    try:
        return Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()[0] != 'Z'
    except (OSError, IndexError):
        return False


def run_ports(tmp, tag):
    """launch.sh with one port request (the menu's tag `tag`, '' for none),
    then the launcher back, then a power-off. The stand-ins' lines"""
    d = tmp / 'sh'
    card, bin_ = d / 'card', d / 'bin'
    calls = d / 'calls'
    zy = card / 'ZyperOS'
    tab = '\t'

    def edit(src):
        text = src.read_text()
        for pat in ('/mnt/SDCARD', '/tmp/', '--kernel-follow', 'run_port()'):
            if src.name == 'launch.sh' and pat not in text:
                check(False, f'launch.sh has {pat!r}')
        return (text.replace('/tmp/', f'{d}/tmp/').replace('/mnt/SDCARD', str(card))
                .replace('/usr/share/zyperos/card', str(d / 'seed')).replace('/dev/kmsg', str(d / 'kmsg'))
                .replace('/usr/lib/zyperos/portroot', str(d / 'portroot')))

    shutil.rmtree(d, ignore_errors=True)
    for p in (zy, bin_, d / 'tmp', card / '.userdata/pixel2', card / 'Roms/Ports'):
        p.mkdir(parents=True, exist_ok=True)
    put(zy / 'launch.sh', edit(ROOT / 'sd/zyperos/launch.sh'), False)
    put(zy / 'device.sh', edit(ROOT / 'sd/pixel2/device.sh') + '\ndevice_radios() { :; }\n', False)
    for c in ('poweroff', 'reboot', 'sync'):
        put(bin_ / c, f'#!/bin/sh\necho {c} >> "{calls}"\n')
    put(bin_ / 'pidof', '#!/bin/sh\nexit 1\n')
    put(bin_ / 'dmesg', '#!/bin/sh\n:\n')
    # busybox's killall: the signal to every process whose name (comm) is
    # one of the names, of those started here (bin_ is on their PATH): other
    # checks run beside this one, with stand-ins of the same names
    put(bin_ / 'killall', f'''#!/bin/sh
echo "killall $*" >> "{calls}"
sig=TERM
case $1 in -[A-Z0-9]*) sig=${{1#-}}; shift ;; esac
for n in "$@"; do
	for p in /proc/[0-9]*; do
		[ "$(cat "$p/comm" 2> /dev/null)" = "$n" ] && grep -qF "{bin_}:" "$p/environ" 2> /dev/null && kill -"$sig" "${{p#/proc/}}" 2> /dev/null
	done
done
exit 0
''')
    put(bin_ / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\n'
                         'os.execvp(sys.argv[1], sys.argv[1:])\n')
    put(zy / 'diatom', '#!/bin/sh\nexit 0\n')
    put(d / 'portroot', '#!/bin/sh\nexec "$@"\n')
    port = card / 'Roms/Ports/Short.sh'
    put(port, f'#!/bin/bash\necho "port runs" >> "{calls}"\nsleep 0.3\nexit 3\n')
    request = tab.join((str(port), '', tag, 'aspect', ''))
    # The follower runs until it is TERMed, and says so; the launcher's first
    # run asks for the port, its second looks at the follower, then powers off.
    # launch.sh starts the follower beside it and goes on, so the first run
    # looks once the follower has said its pid, or 5 s later: one that never
    # starts is still a FAIL
    put(zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in
--kernel-follow)
	echo $$ > "{d}/follower.pid"
	trap 'echo "follower TERM" >> "{calls}"; exit 0' TERM
	while :; do sleep 0.05; done ;;
--mp4-follow) trap 'exit 0' TERM; while :; do sleep 0.05; done ;;
--port-played|--alsa-try) exit 0 ;;
--port-menu) exit 10 ;;
esac
n=$(cat "{d}/runs" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/runs"
i=0; while [ $n = 1 ] && [ ! -s "{d}/follower.pid" ] && [ $i -lt 100 ]; do sleep 0.05; i=$((i + 1)); done
f=$(cat "{d}/follower.pid" 2> /dev/null)
if [ -n "$f" ] && kill -0 "$f" 2> /dev/null; then echo "launcher $n: follower $f alive" >> "{calls}"
else echo "launcher $n: follower gone" >> "{calls}"; fi
if [ $n = 1 ]; then printf '%s\\n' '{request}' > "{d}/tmp/zyperos_port"; else : > "{d}/tmp/zyperos_poweroff"; fi
exit 0
''')
    put(zy / 'portkeys', '#!/bin/bash\ntrap \'exit 0\' TERM\nwhile :; do sleep 0.05; done\n')
    env = dict(os.environ, PATH=f'{bin_}:{os.environ["PATH"]}')
    try:
        subprocess.run(['bash', str(zy / 'launch.sh')], env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=40)
    except subprocess.TimeoutExpired:
        check(False, 'launch.sh ended (it ran 40 s)')
    lines = calls.read_text().splitlines() if calls.exists() else []
    # The follower outlives launch.sh, as on the handheld until the power-off
    try:
        os.kill(int((d / 'follower.pid').read_text()), 9)
    except (OSError, ValueError):
        pass
    return lines


MENU_TEST = r'''
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/types.h>
#include <unistd.h>
#include "portmenu.h"
static const char *menu_elf, *menu_tag = "PORTS", *menu_game = "game";
@MENU_SPAWN@
/* portkeys: the menu started, its pid said, and once the menu is up (argv[2]
 * names a file it writes then), gone without waiting for it */
int main(int argc, char **argv)
{
	pid_t m;
	int i;

	if (argc < 3) return 2;
	menu_elf = argv[1];
	m = menu_spawn(NULL);
	printf("%d\n", (int)m);
	fflush(stdout);
	for (i = 0; i < 500 && access(argv[2], F_OK) != 0; i++) usleep(10000);
	_exit(0);
}
'''


def menu_ends(tmp):
    """tools/portkeys.c's menu_spawn, compiled; its process (a stand-in
    menu) once the portkeys that started it is gone. True when it got a TERM"""
    src = (ROOT / 'tools/portkeys.c').read_text()
    start = src.index('static pid_t menu_spawn(const char *arg)\n{')
    end = src.index('\n}\n', start) + 3
    c = tmp / 'menu.c'
    c.write_text(MENU_TEST.replace('@MENU_SPAWN@', src[start:end]))
    exe, said = tmp / 'menu-test', tmp / 'menu-said'
    if subprocess.run(['cc', '-std=gnu11', '-Wall', '-Werror', '-I', str(ROOT / 'src'), '-o', str(exe), str(c)]
                      ).returncode:
        check(False, 'menu_spawn compiles alone')
        return None
    menu = tmp / 'menu'
    put(menu, f'#!/bin/sh\ntrap \'echo TERM >> "{said}"; exit 0\' TERM\necho "up $*" >> "{said}"\n'
              'i=0\nwhile [ $i -lt 100 ]; do sleep 0.05; i=$((i + 1)); done\necho "never ended" >> "' +
              str(said) + '"\n')
    # A parent of its own, as launch.sh is portkeys's, so the menu is not
    # handed to this one when portkeys goes
    out = subprocess.run(['sh', '-c', f'"{exe}" "{menu}" "{said}" & wait'], capture_output=True, text=True,
                         timeout=20)
    t0 = time.time()
    while time.time() - t0 < 6 and not (said.exists() and ('TERM' in said.read_text() or
                                                          'never ended' in said.read_text())):
        time.sleep(0.05)
    text = said.read_text() if said.exists() else ''
    check(f'up {PORT_MENU_ARG} PORTS game' in text, 'the menu started as the launcher for the menu')
    try:
        os.kill(int(out.stdout.strip()), 9)
    except (OSError, ValueError):
        pass
    return 'TERM' in text



def main():
    if '--docker' in sys.argv[1:]:
        return docker()
    # Read by name on every computer: no script on the card ends zyperos.elf
    print('the card\'s scripts (sd/):')
    by_name = re.compile(r'(killall|pkill)\b[^\n]*\bzyperos\.elf|kill\b[^\n]*\$\(pidof[^)]*zyperos\.elf')
    found = [f'{p.relative_to(ROOT)}:{i}' for p in sorted((ROOT / 'sd').rglob('*.sh'))
             for i, l in enumerate(p.read_text(errors='replace').splitlines(), 1)
             if by_name.search(l) and not l.lstrip().startswith('#')]
    check(not found, 'none ends zyperos.elf by its name' + (f' ({", ".join(found)})' if found else ''))
    if not sys.platform.startswith('linux'):
        print('skipped: launch.sh and the menu need Linux (/proc, prctl); --docker runs them')
        return 1 if fails else 0
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        for tag, what in (('PORTS', 'a port with the in-game menu'), ('', 'a port without the menu')):
            print(f'launch.sh, {what}:')
            lines = run_ports(tmp, tag)
            first = [l for l in lines if l.startswith('launcher 1: ')]
            second = [l for l in lines if l.startswith('launcher 2: ')]
            check('port runs' in lines, 'the port ran')
            check(bool(first) and 'alive' in first[0], 'the follower runs as the session starts')
            check(bool(second) and bool(first) and second[0].split(': ', 1)[1] == first[0].split(': ', 1)[1],
                  'the same follower runs when the launcher is back after the port'
                  f' ({second[0] if second else "no second launcher"})')
            check('follower TERM' not in lines, 'the follower got no TERM')
            ran = tmp / 'sh/tmp/zyperos_port_ran'
            check(ran.exists() and re.fullmatch(r'[0-3] 3\n/\S+/Roms/Ports/Short\.sh\n', ran.read_text()) is not None,
                  'its record is left for the launcher: how long, how it ended, which (src/portclosed.h)')
            check(not any(l.startswith('killall') and 'zyperos.elf' in l for l in lines),
                  'nothing called killall zyperos.elf')
        print('portkeys\'s menu_spawn:')
        got = menu_ends(tmp)
        check(got is True, 'the menu gets a TERM once its portkeys is gone without waiting for it')
    print('check-port-follower:', 'FAIL ' + str(len(fails)) if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
