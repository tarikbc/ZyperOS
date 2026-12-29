#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pico8-display: the in-game menu's Display row over your PICO-8
(DESIGN.md 11.55, src/portmenu.h's port_menu_display), and the start again
it asks for, since PICO-8 draws its picture where it was told as it started.

1. launch.sh's run_port, on a copy with the card and /tmp in a scratch folder
   and stand-ins for the launcher, the program, portkeys and killall (as
   check-pico8-mp4 does): portkeys's stand-in writes the restart file and
   sends USR2 as the menu's start again does, and the program is ended and
   started again with that Display, portkeys and MP4's follower going on
   through it, once; a word in the file that is no mode's is a plain Quit; a
   file left from before the program started is no start again; POWER while
   a start again is under way starts nothing. And a port's own libraries that
   cannot load here (src/portown.h's list), the system's bound over them.
2. Its default: a PICO-8 shelf whose Display was never set plays your PICO-8
   at Original Shape (480 x 480, as before its Display modes), and only a
   pick of Full Screen stretches it; fake08 on it keeps Full Screen. The
   launcher's rows (--rows-report) and the request it writes as a cart opens
   (px2-open's channel): never set, Original Shape and "aspect"; core.PICO8
   on fake08, Full Screen; a "stretch" from before 1.1.0 (every row was
   written at any change then) let go of once, and a marker kept; a change of
   another shelf's Display writes that shelf's row alone; Full Screen picked
   on the shelf's own row, "stretch" in the request.
3. The real launcher in desk mode's dummy window (build-native/zyperos, make
   native), as portkeys starts it over the program (--port-menu PICO8 CART):
   a game's tabs, on Game's Continue, and R1 the Display tab on its Display
   row (the mode on, from display.PICO8), as over a game since 1.1.0-rc.8;
   Left and Right on Display step nothing; A opens the Display list,
   and a mode other than the one on asks "Start the cart again?" with the
   cursor on Cancel: A there is Cancel (the menu, nothing kept, no file), B
   Continue; the yes ends the menu with PORT_MENU_RESTART (14), display.PICO8
   kept and the restart file saying the mode; over OpenBOR no Display row;
   and --display (PORT_MENU_DISPLAY_ARG, the Next Display hotkey's) asks for
   the next mode with no menu, Cancel 10 and nothing kept, Start Again 14;
   and On-Screen Stats the Display tab's last row, Off, Right turning it On
   in the device's database (portkeys reads it as the menu closes); over
   OpenBOR no Display row and no On-Screen Stats.
Every wait in the walks is for an event, never a time or a count of frames
(tools/deskwalk.py): the panel a key lands on, as desk's `state` says it, a
setting, a file, the launcher's end. On a runner busy with other checks the
walk is slower, and says the same (GitHub's macOS runner, #406).
"""
import importlib.machinery
import importlib.util
import os
import shutil
import signal
import socket
import json
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

import scratch

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
RESTART = 14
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


# Every wait in a walk a wait for an event (tools/deskwalk.py)
dw = module('deskwalk', ROOT / 'tools/deskwalk.py')


# ---- 1. launch.sh ---------------------------------------------------------

def waiting_on(pid):
    """The processes under `pid`, each `pid ppid age state command`, from ps:
    which one a run that does not end waits on, and since when"""
    out = subprocess.run(['ps', '-A', '-o', 'pid=,ppid=,etime=,stat=,command='],
                         capture_output=True, text=True).stdout.splitlines()
    rows = {}
    for row in out:
        f = row.split(None, 4)
        if len(f) == 5 and f[0].isdigit() and f[1].isdigit():
            rows[int(f[0])] = (int(f[1]), row.strip())
    under, grew = {pid}, True
    while grew:
        grew = False
        for p, (pp, _) in rows.items():
            if pp in under and p not in under:
                under.add(p)
                grew = True
    return [rows[p][1][:200] for p in sorted(under) if p in rows and p != pid]


def launch_sh(tmp):
    d = tmp / 'sh'
    card, bin_ = d / 'card', d / 'bin'
    calls = d / 'calls'
    zy = card / 'ZyperOS'
    tab = '\t'

    def edit(src):
        text = src.read_text()
        for pat in ('/mnt/SDCARD', '/tmp/', 'exec setsid $root /bin/bash', 'PORT_RESTART_FILE=/tmp/zyperos_port_restart'):
            if src.name == 'launch.sh' and pat not in text:
                check(False, f'launch.sh has {pat!r}')
        # /tmp/ first: the scratch folder is itself under /tmp on Linux, and
        # the card's path put in first would be moved again
        return (text.replace('/tmp/', f'{d}/tmp/').replace('/mnt/SDCARD', str(card)).replace('/sys/', f'{d}/sys/')
                .replace('/usr/share/zyperos/card', str(d / 'seed')).replace('/dev/kmsg', str(d / 'kmsg'))
                .replace('/usr/lib/zyperos/portroot', str(d / 'sys/portroot'))
                .replace('/usr/lib/fna3d/libFNA3D.so.0', str(d / 'sys/libFNA3D.so.0'))
                .replace('/usr/lib/zyperos/portstate', str(d / 'sys/portstate')).replace('/run/zyperos', str(d / 'run')))

    def put(path, text, run=True):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        if run:
            path.chmod(0o755)

    def run(request, keys, stale=None, system=()):
        """launch.sh with `request`; `keys` is portkeys's stand-in's doing
        once the program has started (a shell snippet); `system` is what
        the image has of a port's own root ('portroot') and ZyperOS's
        FNA3D ('fna3d'), neither unless named"""
        shutil.rmtree(d, ignore_errors=True)
        if 'portroot' in system:
            put(d / 'sys/portroot', f'#!/bin/sh\necho portroot >> "{calls}"\nexec "$@"\n')
        if 'fna3d' in system:
            put(d / 'sys/libFNA3D.so.0', 'so', False)
        if 'theirs' in system:
            put(card / 'Roms/Ports/celeste/libs/libFNA3D.so.0', 'theirs', False)
        # a port with save states: its helper, which starts what follows "--"
        if 'helper' in system:
            put(d / 'sys/portstate', f'#!/bin/sh\necho "portstate $1" >> "{calls}"\n'
                                     'while [ "$1" != -- ]; do shift; done; shift; exec "$@"\n')
        # the launcher's note of the port's key, and a port that draws
        if 'note' in system:
            put(d / 'tmp/zyperos_port_vulkan', 'graphics.PRT.Celeste.sh\n', False)
        if 'draws' in system:
            put(d / 'draws', '', False)
        if 'crashes' in system:
            put(d / 'crashes', '', False)
        # ...one that Vulkan could not start for, drawn with its own driver
        # and left by the game's own Exit
        if 'own' in system:
            put(d / 'own', '', False)
        if 'exits' in system:
            put(d / 'exits', '', False)
        # the launcher's list of the port's own libraries that cannot load here
        if 'libs' in system:
            put(d / 'tmp/zyperos_port_libs', libs, False)
        for p in (zy, bin_, d / 'tmp', card / '.userdata/pixel2', card / 'Roms/PICO-8'):
            p.mkdir(parents=True, exist_ok=True)
        put(zy / 'launch.sh', edit(ROOT / 'sd/zyperos/launch.sh'), False)
        put(zy / 'device.sh', edit(ROOT / 'sd/pixel2/device.sh') + '\ndevice_radios() { :; }\n', False)
        # sync too: this computer's own flushes its every disk, network
        # shares included (14.7 s once, 2026-12-03); the cause of launch.sh
        # passing its limit here once (#592's note)
        for c in ('poweroff', 'reboot', 'sync'):
            put(bin_ / c, f'#!/bin/sh\necho {c} >> "{calls}"\n')
        put(bin_ / 'pidof', '#!/bin/sh\nexit 1\n')
        put(bin_ / 'mount', f'#!/bin/sh\necho "mount $*" >> "{calls}"\nexit {int("nomount" in system)}\n')
        put(bin_ / 'dmesg', '#!/bin/sh\n:\n')
        put(bin_ / 'killall', f'#!/bin/sh\necho "killall $*" >> "{calls}"\n')
        # setsid, as the device's: the program leads a group of its own,
        # which TERM to the group reaches
        put(bin_ / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\n'
                             'os.execvp(sys.argv[1], sys.argv[1:])\n')
        put(zy / 'diatom', '#!/bin/sh\nexit 0\n')
        put(zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in
--kernel-follow) exit 0 ;;
--mp4-follow)
	echo "follow start $$" >> "{calls}"
	trap 'echo "follow TERM" >> "{calls}"; exit 0' TERM
	while :; do sleep 0.05; done ;;
--port-menu) exit 10 ;;
--port-played) exit 0 ;;
esac
n=$(cat "{d}/runs" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/runs"
echo "launcher $n" >> "{calls}"
if [ $n = 1 ]; then
	printf '%s\\n' '{request}' > "{d}/tmp/zyperos_port"
	[ {int('helper' in system)} = 0 ] || printf '%s\\n\\n\\n' "{d}/states/Celeste.sh" > "{d}/tmp/zyperos-port-states"
else : > "{d}/tmp/zyperos_poweroff"; fi
exit 0
''')
        # portkeys: started once; after the program's first start, `keys`. Its
        # wait and the first program's life are 30 s, not 5: on a computer with
        # much to do, `keys` came before the program had started, or after it
        # had ended by itself, and a port that was quit looked like one that
        # ended on its own. launch.sh's own limit below is what ends a check
        put(zy / 'portkeys', f'''#!/bin/sh
echo "portkeys $*" >> "{calls}"
trap 'echo "portkeys TERM" >> "{calls}"; exit 0' TERM
i=0
while [ $i -lt 600 ] && ! grep -q '^program 1 ' "{calls}"; do sleep 0.05; i=$((i + 1)); done
{keys}
while :; do sleep 0.05; done
''')
        # The program: its start's number and its Display; the first one
        # runs until it is ended (TERM), the second ends by itself
        put(zy / 'pico8/PICO-8.sh', f'''#!/bin/bash
n=$(cat "{d}/pruns" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/pruns"
echo "graphics $n ${{FNA3D_SYSTEM_DRIVER:-none}} ${{PAN_I_WANT_A_BROKEN_VULKAN_DRIVER:-0}}" >> "{calls}"
# as ZyperOS's FNA3D does at its first frame with Vulkan, where the check says the port draws
if [ -n "${{FNA3D_SYSTEM_DRIVER_SHOWN:-}}" ] && [ -f "{d}/draws" ]; then : > "$FNA3D_SYSTEM_DRIVER_SHOWN"; fi
# ...and as it does where Vulkan cannot start and the port's own driver draws
if [ -n "${{FNA3D_SYSTEM_DRIVER_SHOWN:-}}" ] && [ -f "{d}/own" ]; then echo own > "$FNA3D_SYSTEM_DRIVER_SHOWN"; fi
trap 'echo "program $n TERM" >> "{calls}"; sleep 0.4; exit 0' TERM
echo "program $n display=$ZYPEROS_DISPLAY" >> "{calls}"
# a port that crashes as it starts with Vulkan, where the check says so: it ends by itself, at once
if [ -n "${{FNA3D_SYSTEM_DRIVER:-}}" ] && [ -f "{d}/crashes" ]; then exit 139; fi
# the game's own Exit: no key of the system's was pressed
if [ -f "{d}/exits" ]; then sleep 0.2; exit 0; fi
if [ $n = 1 ]; then i=0; while [ $i -lt 600 ]; do sleep 0.05; i=$((i + 1)); done; fi
sleep 0.2
exit 0
''')
        if stale:
            (d / 'tmp/zyperos_port_restart').write_text(stale + '\n')
        env = dict(os.environ, PATH=f'{bin_}:{os.environ["PATH"]}')
        sh = subprocess.Popen(['sh', str(zy / 'launch.sh')], env=env, stdin=subprocess.DEVNULL,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            sh.wait(timeout=40)
            stuck = None
        except subprocess.TimeoutExpired:
            check(False, 'launch.sh ended (it ran 40 s)')
            stuck = waiting_on(sh.pid)
            sh.kill()
            sh.wait()
        lines = calls.read_text().splitlines() if calls.exists() else []
        log = ''
        for f in (card / '.userdata/pixel2').glob('*.txt'):
            log += f.read_text(errors='replace')
        if stuck is not None:
            # What it was doing at the limit, for the cause: alone it runs
            # in about 1.5 s, and once in a merge train's gate it passed 40 s
            # with every step right (2026-12-01)
            print('    what launch.sh was running at 40 s (pid ppid age state command):')
            for row in stuck or ['(nothing: launch.sh itself)']:
                print(f'      {row}')
            print('    what the stand-ins said:', ', '.join(lines[-8:]))
            print('    the end of launch.sh\'s log:')
            for row in log.splitlines()[-8:]:
                print(f'      {row}')
        return lines, log, (d / 'tmp/zyperos_port_restart').exists()

    request = tab.join((f'{zy}/pico8/PICO-8.sh', f'{card}/Roms/PICO-8/celeste.p8', 'PICO8', 'stretch', 'mp4'))
    restart = f'echo native > "{d}/tmp/zyperos_port_restart"; kill -USR2 $PPID'

    theirs = card / 'Roms/Ports/celeste/libs/libFNA3D.so.0'
    ours = d / 'sys/libFNA3D.so.0'
    port = tab.join((f'{zy}/pico8/PICO-8.sh', '', 'PRT', 'stretch', '', '', '', str(theirs)))

    def vulkan(system, request=port, keys='kill -USR2 $PPID'):
        lines, log, left = run(request, keys, system=system)
        said = card / '.userdata/pixel2/logs/zyperos.log'
        log = said.read_text(errors='replace') if said.exists() else ''
        return (lines, log, [l for l in lines if l.startswith('graphics ')],
                [l for l in lines if l.startswith('mount ')])

    libs_rows = [(f'/usr/lib/{n}', f'{card}/Roms/Ports/Sand City/libs/{n}', a)
                 for n, a in (('libcurl.so.4', 'libnghttp2.so.14'), ('libopenal.so.1', 'libsndio.so.7'))]
    libs = ''.join(tab.join(row) + '\n' for row in libs_rows)

    # A start with Vulkan that showed no frame: the launcher's note is moved
    # for --port-played, which keeps OpenGL for the port (src/portgfx.h)
    note, failed, shown = (d / 'tmp' / n for n in ('zyperos_port_vulkan', 'zyperos_port_vulkan_failed',
                                                   'zyperos_port_vulkan_shown'))

    def by_itself():
        # One that ended by itself, a crash before its first picture:
        # started once more at once, with OpenGL, and only once
        lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs', 'note', 'crashes'), keys=':')
        check(gfx == ['graphics 1 Vulkan 1', 'graphics 2 none 0'] and 'again, with OpenGL' in log,
              f'one that crashed with no picture: a second start in the same press, with OpenGL ({gfx})')
        _, ended, second = log.partition('port: ended, 139\n')
        check(ended and f'port: {zy}/pico8/PICO-8.sh again, with OpenGL' in second.partition('port: ended, ')[0].splitlines(),
              'the launcher sees a new run after the failed Vulkan attempt')
        check(failed.exists() and failed.read_text() == 'graphics.PRT.Celeste.sh\n' and not note.exists(),
              'and its key left for the launcher all the same')
        check(sum(l.startswith('launcher ') for l in lines) == 2 and lines.index('launcher 2') > lines.index('graphics 2 none 0')
              and sum(l.startswith('portkeys --') for l in lines) == 1,
              'the second start ended, the launcher comes back: no third start, portkeys started once')
        # Vulkan could not start and the port was played all the same, drawn
        # with its own driver, by FNA3D's word or as its library could not be
        # covered: the game's own Exit goes to the shelf and not to the game again
        for what, how in (('own', "FNA3D drew it with the port's own driver"), ('nomount', 'its FNA3D could not be covered')):
            lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs', 'note', 'exits', what), keys=':')
            check(gfx == ['graphics 1 Vulkan 1'] and "drawn with the port's own driver" in log and 'again, with OpenGL' not in log,
                  f'{how}, and it was left by its own Exit: no second start ({gfx})')
            check(failed.exists() and failed.read_text() == 'graphics.PRT.Celeste.sh\n' and not note.exists() and not shown.exists(),
                  'its key left for the launcher, the mark gone')

    def own_libs():
        # The port's own libraries that cannot load here, for which the
        # system's stand in (src/portown.h), bound over them in the port's
        # own mounts before its script runs
        plain = tab.join((f'{zy}/pico8/PICO-8.sh', '', 'PRT', 'stretch'))
        binds = [f'mount --bind {o} {t}' for o, t, _ in libs_rows]
        left = d / 'tmp/zyperos_port_libs'

        def within(lines, mounts):
            # portroot, then every bind under it: before it a bind is in the
            # system's own mounts, over the port's file for good
            at = [i for i, l in enumerate(lines) if l == 'portroot']
            return len(at) == 1 and bool(mounts) and at[0] < lines.index(mounts[0])
        lines, log, gfx, mounts = vulkan(('portroot', 'exits', 'libs'), request=plain, keys=':')
        check(within(lines, mounts), "the port's own mounts are made first, then the binds")
        check(mounts == binds, f'each of the system\'s is bound over the port\'s ({mounts})')
        check('program 1 display=stretch' in lines and mounts and lines.index(mounts[-1]) < lines.index('program 1 display=stretch'),
              'and then the port starts')
        check(all(f'port: its own {t.rpartition("/")[2]} asks for {a}, which is not here: {o} instead' in log.splitlines()
                  for o, t, a in libs_rows), 'the log says which, and what the port\'s asks for')
        # src/portwhy.c takes "port: /" for a new start of a port
        check(sum(l.startswith('port: /') for l in log.splitlines()) == 1, 'and one start of a port is still one in the log')
        check(not left.exists(), 'the list is gone with the port')
        lines, log, gfx, mounts = vulkan(('portroot', 'exits', 'libs', 'nomount'), request=plain, keys=':')
        check('program 1 display=stretch' in lines and log.count('could not cover its own') == len(binds),
              'one that cannot be covered: the port starts as it is, and the log says so')
        lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs', 'exits', 'draws', 'libs'), keys=':')
        check(mounts == binds + [f'mount --bind {ours} {theirs}'] and gfx == ['graphics 1 Vulkan 1'],
              f'a port that starts with Vulkan too: both ({mounts})')
        check(within(lines, mounts), 'these in its own mounts as well')
        # port_unmount looks at the first card alone, so nothing is laid where
        # it would outlive the port
        lines, log, gfx, mounts = vulkan(('exits', 'libs'), request=plain, keys=':')
        check(not mounts and 'its own' not in log and 'program 1 display=stretch' in lines and not left.exists(),
              f'a system without mounts of a port\'s own: the port starts as it is ({mounts})')
        lines, log, gfx, mounts = vulkan(('portroot', 'exits'), request=plain, keys=':')
        check(not mounts and 'its own' not in log and 'program 1 display=stretch' in lines,
              f'no list: nothing is covered ({mounts})')

    print('launch.sh, a port whose own library cannot load here (the launcher\'s list):')
    own_libs()

    if not Path('/proc/self').exists():
        # port_ours looks at a program in /proc before it sends it a signal
        print('skipped: launch.sh ending a program (a start again, Quit, POWER), no /proc on this computer')
        print('launch.sh, a port that starts with Vulkan and ends by itself:')
        by_itself()
        return

    print('launch.sh, a start again from the in-game menu (the restart file, then USR2):')
    lines, log, left = run(request, restart)
    progs = [l for l in lines if l.startswith('program ') and 'display=' in l]
    check(progs == ['program 1 display=stretch', 'program 2 display=native'],
          f'the program ends and starts again with the Display the file says ({progs})')
    check('program 1 TERM' in lines and lines.index('program 1 TERM') < lines.index('program 2 display=native'),
          'TERM ends the first before the second starts')
    check(sum(l.startswith('portkeys --') for l in lines) == 1 and
          sum(l.startswith('follow start ') for l in lines) == 1 and 'follow TERM' in lines and
          lines.index('follow TERM') > lines.index('program 2 display=native'),
          'portkeys and the follower are started once and go on through it')
    check('killall -TERM mp4d' not in lines, 'MP4 is not stopped')
    check('launcher 2' in lines and lines.index('launcher 2') > lines.index('program 2 display=native'),
          'the launcher comes back after the second ends')
    check(not left, 'the file is gone')

    print('launch.sh, a word in the file that is no mode\'s:')
    lines, log, left = run(request, f'echo "x;y" > "{d}/tmp/zyperos_port_restart"; kill -USR2 $PPID')
    progs = [l for l in lines if l.startswith('program ') and 'display=' in l]
    check(progs == ['program 1 display=stretch'] and 'launcher 2' in lines, f'a plain Quit ({progs})')

    print('launch.sh, a file left from before, then Quit:')
    lines, log, left = run(request, 'kill -USR2 $PPID', stale='native')
    progs = [l for l in lines if l.startswith('program ') and 'display=' in l]
    check(progs == ['program 1 display=stretch'], f'no start again ({progs})')

    print('launch.sh, POWER while a start again is under way:')
    lines, log, left = run(request, restart + '; sleep 0.05; kill -USR1 $PPID')
    progs = [l for l in lines if l.startswith('program ') and 'display=' in l]
    check(progs == ['program 1 display=stretch'] and 'poweroff' in lines,
          f'nothing starts again, and the handheld powers off ({progs})')

    # The request's eighth field, for a port that starts with Vulkan
    # (src/portgfx.h): the port's own FNA3D, covered with ZyperOS's in the
    # port's own mounts, and the game told to draw with Vulkan
    print('launch.sh, a port that starts with Vulkan (the request\'s eighth field):')
    gfx = [l for l in lines if l.startswith('graphics ')]
    check(gfx == ['graphics 1 none 0'] and not any(l.startswith('mount ') for l in lines),
          f'a request of five fields: nothing covered, nothing told ({gfx})')
    lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs'))
    check(mounts == [f'mount --bind {ours} {theirs}'], f'ZyperOS\'s FNA3D is bound over the port\'s ({mounts})')
    check(gfx == ['graphics 1 Vulkan 1'], f'the game is told Vulkan, and PanVK to start ({gfx})')
    check('killall -TERM mp4d' in lines, 'its empty fifth field is not "mp4": MP4 is stopped')
    check(any(l.startswith('portkeys ') and 'PRT' in l for l in lines), 'the menu\'s tag is still the third')
    lines, log, gfx, mounts = vulkan(('fna3d', 'theirs'))
    check(mounts == [f'mount --bind {ours} {theirs}'] and gfx == ['graphics 1 Vulkan 1'],
          f'the same on an image without a root of its own for the port ({gfx})')
    for system, what in ((('portroot', 'theirs'), 'no FNA3D of ZyperOS\'s in the system'),
                         (('portroot', 'fna3d'), 'the port\'s library not on the card')):
        lines, log, gfx, mounts = vulkan(system)
        check(gfx == ['graphics 1 none 0'] and not mounts and 'Vulkan asked for' in log,
              f'{what}: nothing covered, OpenGL as the port sets it, and the log says so ({gfx})')
    lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs', 'note', 'draws'))
    check(gfx == ['graphics 1 Vulkan 1'] and not failed.exists() and not note.exists() and not shown.exists(),
          'a port that drew with Vulkan: nothing kept against it, the note and the mark gone')
    lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs', 'note'))
    check(failed.exists() and failed.read_text() == 'graphics.PRT.Celeste.sh\n' and not note.exists()
          and 'its next start is with OpenGL' in log and gfx == ['graphics 1 Vulkan 1'],
          f'one that drew nothing and that the player quit: its key left for the launcher, no second start ({gfx})')
    by_itself()
    # A port with save states, asked for with Vulkan all the same (the
    # launcher asks for none, port_graphics_lib): a state must come back, so
    # OpenGL each time
    lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs', 'note', 'helper'))
    check(gfx == ['graphics 1 none 0'] and not mounts and 'portstate run' in lines and 'so OpenGL and not Vulkan' in log
          and not failed.exists(),
          f'a port with save states: started by its helper, with OpenGL, and nothing kept against Vulkan ({gfx})')
    lines, log, gfx, mounts = vulkan(('portroot', 'theirs', 'note'))
    check(not failed.exists() and not note.exists(),
          'a start that was not with Vulkan (no library): nothing kept against it, the note gone')
    lines, log, gfx, mounts = vulkan(('portroot', 'fna3d', 'theirs'),
                                     tab.join((f'{zy}/pico8/PICO-8.sh', f'{card}/Roms/PICO-8/celeste.p8', 'PICO8',
                                               'stretch', 'mp4', '', '', str(theirs))))
    check(gfx == ['graphics 1 Vulkan 1'] and 'killall -TERM mp4d' not in lines,
          f'"mp4" fifth and an eighth: both read ({gfx})')


# ---- 2. the default -------------------------------------------------------

def defaults(tmp):
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    card, flags = tmp / 'dcard', tmp / 'dflags'
    flags.mkdir(parents=True)
    rs.media_card(card)
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    (card / 'Roms/PICO-8').mkdir(parents=True, exist_ok=True)
    (card / 'Roms/PICO-8/celeste.p8').write_text('pico-8 cartridge\n')
    (card / 'Bios/PICO-8').mkdir(parents=True, exist_ok=True)
    for f in ('pico8_64', 'pico8.dat'):
        (card / 'Bios/PICO-8' / f).write_bytes(b'stand-in')
    (card / 'ZyperOS/pico8').mkdir(parents=True, exist_ok=True)
    (card / 'ZyperOS/pico8/PICO-8.sh').write_text('#!/bin/sh\n')
    (card / 'Roms/NES').mkdir(parents=True, exist_ok=True)
    (card / 'Roms/NES/x.nes').write_bytes(b'')
    db = card / 'userdata/zyperos.db'
    short = Path(tempfile.gettempdir())
    dsock = short / f'zyp8df-{os.getpid()}.sock'
    cdir = short / f'zyp8dc-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir))
    env.pop('ZYPEROS_HEADLESS', None)
    request = flags / 'zyperos_port'

    def setting(key, value=None, delete=False):
        c = sqlite3.connect(str(db))
        if delete:
            c.execute('DELETE FROM settings WHERE key=?', (key,))
        elif value is not None:
            c.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', (key, value))
        r = c.execute('SELECT value FROM settings WHERE key=?', (key,)).fetchone()
        c.commit()
        c.close()
        return r[0] if r else None

    def shelf(tag, focus):
        (card / 'ZyperOS/.last').write_text(f'{tag}\n{focus}\n')

    def row(name):
        """the PICO-8 shelf's system menu row `name`'s value (--rows-report)"""
        shelf('PICO8', 'celeste.p8')
        out = subprocess.run([str(BINARY), '--shot', str(tmp / 'rows.png'), '--screen', 'games',
                              '--rows-report', '--device', 'pixel2'], env=env, text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=60).stdout
        for line in out.splitlines():
            f = line.split('\t')
            if len(f) > 2 and f[0] == 'rows: system' and f[1] == name:
                return f[2]
        return None

    def press(tag, focus, key):
        """--menu Display --press KEY on a shelf: its row stepped, as the
        player steps it (display_save)"""
        shelf(tag, focus)
        subprocess.run([str(BINARY), '--shot', str(tmp / 'press.png'), '--screen', 'games', '--menu', 'Display',
                        '--press', key, '--device', 'pixel2'], env=env, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, timeout=60)

    def opened():
        """a cart opened as px2-open opens it: the request's Display"""
        if dsock.exists():
            dsock.unlink()
        # ...and the channel's, which a launcher ended by the kill below
        # leaves: the wait for ctl.sock is then for this launcher's, which
        # is there only once it listens (src/ctl.c)
        (cdir / 'ctl.sock').unlink(missing_ok=True)
        request.unlink(missing_ok=True)
        shelf('PICO8', 'celeste.p8')
        log = open(tmp / 'open.log', 'w')
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            # up on its socket and its control channel: events, not times
            # (tools/deskwalk.py)
            if not (dw.until(lambda: dsock.exists() or p.poll() is not None) and dsock.exists() and
                    dw.until(lambda: (cdir / 'ctl.sock').exists() or p.poll() is not None)):
                return None
            sk = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sk.settimeout(dw.CEILING)
            sk.connect(str(cdir / 'ctl.sock'))
            sk.sendall(f'open\tpath={card}/Roms/PICO-8/celeste.p8\n'.encode())
            sk.makefile().readline()
            sk.close()
            p.wait(timeout=dw.CEILING)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
        f = request.read_text().rstrip('\n').split('\t') if request.exists() else []
        return f[3] if len(f) > 3 else None

    try:
        print('a PICO-8 shelf whose Display was never set:')
        check(row('Display') == 'Original Shape', f'its row says Original Shape ({row("Display")!r})')
        check(opened() == 'aspect', 'a cart opens at Original Shape, 480 x 480, as before')
        check(setting('display.PICO8') is None, 'and no row is written for it')
        setting('core.PICO8', 'fake08')
        check(row('Display') == 'Full Screen', 'on fake08 the same shelf says Full Screen, as before')
        setting('core.PICO8', delete=True)

        print('a "stretch" from before 1.1.0, when any change wrote every row:')
        setting('pico8.display_settled', delete=True)
        setting('display.PICO8', 'stretch')
        check(opened() == 'aspect', 'let go of once: Original Shape')
        check(setting('display.PICO8') is None and setting('pico8.display_settled') == '1',
              'the row gone, and the marker kept')

        print('another shelf\'s Display changed:')
        press('NES', 'x.nes', 'right')
        check(setting('display.NES') is not None and setting('display.PICO8') is None,
              f'writes that shelf\'s row alone (NES {setting("display.NES")!r}, PICO-8 {setting("display.PICO8")!r})')

        print('Full Screen picked on the PICO-8 shelf\'s own row:')
        press('PICO8', 'celeste.p8', 'left')
        check(setting('display.PICO8') == 'stretch', f'kept as a pick ({setting("display.PICO8")!r})')
        check(row('Display') == 'Full Screen' and opened() == 'stretch',
              'its row Full Screen, and a cart opens stretched, 640 x 480')
    finally:
        shutil.rmtree(cdir, ignore_errors=True)
        if dsock.exists():
            dsock.unlink()


# ---- 3. the in-game menu over it ------------------------------------------

def ask(sock, line, timeout=10):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    out = b''
    while True:
        b = s.recv(4096)
        if not b:
            break
        out += b
    return json.loads(out.decode() or '{}')


def launcher(tmp):
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    card, flags = tmp / 'card', tmp / 'flags'
    flags.mkdir(parents=True)
    rs.media_card(card)
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    (card / 'Roms/PICO-8').mkdir(parents=True, exist_ok=True)
    (card / 'Roms/PICO-8/celeste.p8').write_text('pico-8 cartridge\n')
    (card / 'Bios/PICO-8').mkdir(parents=True, exist_ok=True)
    for f in ('pico8_64', 'pico8.dat'):
        (card / 'Bios/PICO-8' / f).write_bytes(b'stand-in')
    (card / 'ZyperOS/pico8').mkdir(parents=True, exist_ok=True)
    (card / 'ZyperOS/pico8/PICO-8.sh').write_text('#!/bin/sh\n')
    (card / 'Roms/OpenBOR').mkdir(parents=True, exist_ok=True)
    (card / 'Roms/OpenBOR/x.pak').write_bytes(b'')
    # The device's database, which --set tour.done made: the shelf's own
    # Display row for PICO-8 on Sharp Pixels
    db = card / 'userdata/zyperos.db'
    c = sqlite3.connect(str(db))
    c.execute("INSERT OR REPLACE INTO settings(key, value) VALUES('display.PICO8', 'integer')")
    c.commit()
    c.close()
    restart = flags / 'zyperos_port_restart'
    short = Path(tempfile.gettempdir())
    dsock = short / f'zyp8dd-{os.getpid()}.sock'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags))
    env.pop('ZYPEROS_HEADLESS', None)
    procs = []

    def display():
        try:
            c = sqlite3.connect(str(db))
            r = c.execute("SELECT value FROM settings WHERE key='display.PICO8'").fetchone()
            c.close()
            return r[0] if r else None
        except sqlite3.Error as e:
            return f'<{e}>'

    def start(name, args):
        """The launcher on the desk's socket: its walk (tools/deskwalk.py),
        its menu opening on Game, on Continue, as a cart's first does (no
        memory of the last menu, src/portmenu.h's PORT_MENU_MEM)"""
        if dsock.exists():
            dsock.unlink()
        (flags / 'zyperos-port-menu-mem').unlink(missing_ok=True)
        log = open(tmp / f'{name}.log', 'w')
        p = subprocess.Popen([str(BINARY)] + args, env=env, stdout=log, stderr=subprocess.STDOUT)
        procs.append(p)
        return dw.Walk(dsock, p, tmp / f'{name}.log')

    cart = f'{card}/Roms/PICO-8/celeste.p8'
    ASK = 'Start Cart Again'
    try:
        print('the in-game menu over your PICO-8:')
        m = start('menu', ['--port-menu', 'PICO8', cart])
        check(m.up('Game', 'Continue') and dw.until(lambda: 'Quit' in m.drawn()), 'it is up, on the Game tab')
        check(m.step('r1', 'Display', 'Display') and dw.until(lambda: 'Sharp Pixels' in m.drawn()),
              'R1: the Display tab, on its Display row, its value the mode on (Sharp Pixels)')
        # Right and Left on Display, then Down and Up: the cursor's move says
        # the two before it were read
        m.press('right')
        m.press('left')
        m.to('down', 'Shader', 'Display')
        m.to('up', 'Display', 'Display')
        check(display() == 'integer' and not restart.exists(), 'Left and Right on Display step nothing')
        check(m.step('a', 'Display', 'Sharp Pixels') and
              dw.until(lambda: 'Full Screen' in m.drawn() and 'Original Shape' in m.drawn()),
              'A opens the Display list, on the mode on')
        m.to('down', 'Actual Size', 'Display')
        check(m.step('a', ASK, 'Cancel') and dw.until(lambda: any('starts again in Actual Size' in l for l in m.drawn())),
              'a mode other than the one on asks, naming it, the cursor on Cancel')
        check(m.step('a', 'Display', 'Display') and m.proc.poll() is None and display() == 'integer' and
              not restart.exists(), 'A on the question\'s first stop is Cancel: the menu, nothing kept, no file')
        m.step('a', 'Display', 'Sharp Pixels')
        check(m.step('a', 'Display', 'Display') and m.proc.poll() is None and not restart.exists(),
              'picking the mode on asks nothing: the menu again')
        m.step('a', 'Display', 'Sharp Pixels')
        m.to('down', 'Actual Size', 'Display')
        m.step('a', ASK, 'Cancel')
        m.step('right', ASK, 'Start Again')
        rc = m.ends('a')
        check(rc == RESTART, f'Start Again ends the menu with PORT_MENU_RESTART ({rc})')
        check(display() == 'native', f'display.PICO8 kept ({display()})')
        check(restart.exists() and restart.read_text() == 'native\n', 'the restart file says native')

        print('a menu that ends otherwise, a file left from before:')
        restart.write_text('fill\n')
        m = start('menu-b', ['--port-menu', 'PICO8', cart])
        m.up('Game', 'Continue')
        rc = m.ends('b')
        check(rc == 10 and not restart.exists(), f'B is Continue, and no restart file is left ({rc})')

        print('On-Screen Stats over your PICO-8:')
        def hud():
            with closing(sqlite3.connect(str(db))) as c:
                return (c.execute("SELECT value FROM settings WHERE key='hud'").fetchone() or [None])[0]
        m = start('menu-hud', ['--port-menu', 'PICO8', cart])
        ok = m.up('Game', 'Continue') and m.step('r1', 'Display', 'Display')
        tab = m.rows() if ok else []
        check(ok and tab[:1] == ['Display'] and tab[-1:] == ['On-Screen Stats'],
              f'the Display tab\'s last row, as over a game ({tab})')
        check(hud() in (None, '0'), 'Off')
        m.to('down', 'On-Screen Stats', 'Display')
        m.press('right')
        check(dw.until(lambda: hud() == '1'), f'Right turns it On, kept for portkeys ({hud()!r})')
        m.press('left')
        check(dw.until(lambda: hud() == '0'), 'Left turns it Off again')
        rc = m.ends('b')
        check(rc == 10, f'B is Continue ({rc})')

        print('X from the Display tab:')
        m = start('menu-x', ['--port-menu', 'PICO8', cart])
        m.up('Game', 'Continue')
        m.step('r1', 'Display', 'Display')
        rc = m.ends('x')
        check(rc == 11 and not restart.exists(), f'Quit, from any tab, as over a game ({rc})')

        print('over OpenBOR:')
        m = start('openbor', ['--port-menu', 'OPENBOR', f'{card}/Roms/OpenBOR/x.pak'])
        ok = m.up('Game', 'Continue') and dw.until(lambda: 'Quit' in m.drawn())
        m.step('r1', 'Display')
        seen = m.drawn()
        check(ok and 'Continue' in seen and 'Sharp Pixels' not in seen and 'On-Screen Stats' not in seen,
              'its Display tab has no Display row and no On-Screen Stats (its picture is its own)')
        m.ends('b')

        print('--display, the Next Display hotkey\'s question alone:')
        m = start('next', ['--port-menu', 'PICO8', cart, '--display'])
        ok = m.up(ASK, 'Cancel') and dw.until(lambda: any('starts again in Full Screen' in l for l in m.drawn()))
        check(ok and 'Continue' not in m.drawn(), 'the next mode after Actual Size, round: Full Screen, and no menu')
        rc = m.ends('a')
        check(rc == 10 and display() == 'native' and not restart.exists(),
              f'Cancel: 10, nothing kept, no file ({rc})')
        m = start('next-yes', ['--port-menu', 'PICO8', cart, '--display'])
        m.up(ASK, 'Cancel')
        m.step('right', ASK, 'Start Again')
        rc = m.ends('a')
        check(rc == RESTART and display() == 'stretch' and restart.exists() and restart.read_text() == 'stretch\n',
              f'Start Again: 14, Full Screen kept and in the file ({rc}, {display()})')
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()
                p.wait()
        if dsock.exists():
            dsock.unlink()


def main():
    tmp = Path(scratch.folder('zyperos-pico8-display-'))
    try:
        launch_sh(tmp)
        if BINARY.is_file():
            defaults(tmp)
            launcher(tmp)
        else:
            check(False, 'build-native/zyperos is there (make native)')
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-pico8-display: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: the Display row over your PICO-8, its question and its start again')
    return 0


if __name__ == '__main__':
    sys.exit(main())
