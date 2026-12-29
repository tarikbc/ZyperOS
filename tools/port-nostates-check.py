#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-port-nostates: a port that is not on portstates.txt plays as it did
before ports had save states, on an image that has everything they need.

The real launcher (build-native/zyperos) in desk mode's dummy window, with the
list this tree ships, a stand-in for the image's helper and one for CRIU:
  - A on a port writes the request, and no hand-over (src/portstates.h);
  - nothing is made on the card for states, and what is there stays, less one:
    an Auto state from when the port was on the list is marked as used, as
    what is played now is newer (src/port_saves.c);
  - the in-game menu over it has Continue and Quit, no Save or Load;
  - launch.sh's run_port, given that request, runs the script itself: the
    helper is never started, and its folder and flags are not made.
Then the same port with its name on the list, which shows that the walk would
see each of them: a hand-over, and the helper started with the script. The
launcher's half of that needs Linux's /proc, and is left out elsewhere.

The port brings an OpenAL that asks for a library nobody has, and the system
has an OpenAL: once the loading page is up, after A's sound, comes the list that
has launch.sh put the system's over it (src/portown.h), and for the port with
save states none, a list left from another port's start gone.

And that port where the shared output's worker does not let the output go
(src/mixbus.h; the check holds its socket and never answers): the port does
not start, and the hand-over, request, playing record and play time are taken
back. The same holds if the MP4 queue cannot be saved before the hand-over.

    python3 tools/port-nostates-check.py     (make check-port-nostates)
"""
import importlib.machinery
import importlib.util
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

import scratch

BINARY = ROOT / 'build-native/zyperos'
LIST = ROOT / 'sd/zyperos/portstates.txt'
PORT = 'Star Farm.sh'
HAND, GAME = 'zyperos-port-states', 'zyperos-port-states-game'
OWN_LIBS = 'zyperos_port_libs'
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    m = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(m)
    return m


def put(path, text, run=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if run:
        path.chmod(0o755)


def tree(folder):
    return {str(p.relative_to(folder)): (p.stat().st_mtime_ns, p.read_bytes() if p.is_file() else None)
            for p in sorted(folder.rglob('*'))}


def library(*needs):
    """The smallest 64-bit ARM library that asks for `needs`: a segment that
    loads all of it, and its dynamic table"""
    names = b'\0' + b''.join(n.encode() + b'\0' for n in needs)
    dyn, at = 64 + 2 * 56, 1
    tags = b''
    for n in needs:
        tags += struct.pack('<QQ', 1, at)
        at += len(n) + 1
    stroff = dyn + len(tags) + 32
    tags += struct.pack('<QQQQ', 5, stroff, 0, 0)
    size = stroff + len(names)
    head = (b'\x7fELF\x02\x01\x01' + b'\0' * 9 +
            struct.pack('<HHIQQQIHHHHHH', 3, 183, 1, 0, 64, 0, 0, 64, 56, 2, 0, 0, 0))
    segment = lambda kind, off, n: struct.pack('<IIQQQQQQ', kind, 4, off, off, off, n, n, 8)
    return head + segment(1, 0, size) + segment(2, dyn, len(tags)) + tags + names


# ---- the launcher ----------------------------------------------------------

def launcher(tmp, desk, listed, old=False, stuck=False, shared=False, queue_failure=False):
    """A on the port: its request, and whether a hand-over came with it"""
    print(f'the launcher, the port {"on" if listed else "not on"} the list'
          f'{", with states from when it was" if old else ""}{", the output not let go" if stuck else ""}:')
    mode = 'shared' if shared else 'stuck' if stuck else 'listed' if listed else 'old' if old else 'plain'
    d = tmp / ('queue-failure' if queue_failure else mode)
    card, flags = d / 'card', d / 'flags'
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    rs.portdocs_card(card)
    desk.card_sounds(card)
    pm = card / 'Roms/Ports/PortMaster'
    pm.mkdir(parents=True, exist_ok=True)
    (pm / 'pugwash').touch()
    flags.mkdir()
    shutil.copy(LIST, card / 'ZyperOS/portstates.txt')
    if listed:
        # This port would offer Vulkan without save states. Even a choice
        # kept before it got them must not make the Graphics row live.
        elf = module('i18n_shots', ROOT / 'tools/i18n-shots.py').fna3d_elf()
        for folder in (d / 'system', card / 'Roms/Ports/starfarm/libs'):
            folder.mkdir(exist_ok=True)
            (folder / 'libFNA3D.so.0').write_bytes(elf)
        with open(card / 'ZyperOS/portstates.txt', 'a') as f:
            f.write(PORT + '\n')
    own, root = card / 'Roms/Ports/starfarm/libs/libopenal.so.1', d / 'root'
    for path, needs in ((own, ('libc.so.6', 'libnobody.so.7')), (root / 'usr/lib/libopenal.so.1', ('libc.so.6',)),
                        (root / 'lib/libc.so.6', ('ld-linux-aarch64.so.1',))):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(library(*needs))
    put(flags / OWN_LIBS, 'from another start\n')
    states = card / 'shared/.zyperos/Ports'    # beside it is the launcher's library.db
    auto, slot = (states / f'{PORT}.{x}.state' for x in ('auto', '1'))
    if listed or old:
        put(auto, 'an Auto state from another day')
        put(slot, 'a slot')
    for name in ('helper', 'criu'):
        put(d / name, '#!/bin/sh\nexit 0\n', True)
    sock = Path(tempfile.gettempdir()) / f'zypns-{os.getpid()}.sock'
    env = desk.card_env(card, None)
    env.update(ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_DESK_FORCE='1',
               ZYPEROS_PORTSTATE_HELPER=str(d / 'helper'), DIATOM_CRIU=str(d / 'criu'), ZYPEROS_LIBROOT=str(root),
               SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    env.pop('ZYPEROS_HEADLESS', None)
    if shared or queue_failure:
        env['ZYPEROS_MIX_PCM'] = '1'
    if stuck:
        env['ZYPEROS_MIX_V1'] = f'mix-nostates-{os.getpid()}'
        held = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        # The whole field is the name (src/mixbus.h's mix_socket)
        held.bind(('\0' + env['ZYPEROS_MIX_V1']).ljust(108, '\0'))
        held.listen(8)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    if listed:
        env['ZYPEROS_FNA3D'] = str(d / 'system')
        rs.set_settings(card, {f'graphics.PRT.{PORT}': 'vulkan'}, True)
    before = tree(states)      # {} for none

    def run(name, args):
        sock.unlink(missing_ok=True)
        with open(d / f'{name}.log', 'w') as log:
            p = subprocess.Popen([str(BINARY)] + args, env=env, stdout=log, stderr=subprocess.STDOUT)
        return dw.Walk(sock, p, d / f'{name}.log')

    request = flags / 'zyperos_port'
    w = run('launcher', ['--device', 'pixel2'])
    try:
        on = (w.up('systems') and w.to('right', 'PRT', 'systems', most=40) and w.step('a', 'games') and
              (w.at('games', 'Star Farm') or w.to('right', 'Star Farm', 'games', most=40)))
        check(on, 'on the port')
        if listed and on:
            w.afresh()
            check(w.step('x', 'Star Farm', 'Favorite') and
                  dw.until(lambda: {'Graphics', 'Default'} <= set(w.drawn_afresh())),
                  'save states: Graphics stays on Default with a previous Vulkan pick')
            check(w.step('b', 'games', 'Star Farm') and tree(states) == before,
                  'the details leave the saves alone')
        if queue_failure:
            # A directory cannot be replaced by the queue file. Fail its rename
            # before the output handoff, independently of the stalled worker.
            (flags / 'zyperos_mp4_queue').mkdir()
        w.press('a')
        # The hand-over is written before the request (src/launch_screen.c)
        if stuck or queue_failure:
            # A refused request can disappear before the next sample.
            log = d / 'launcher.log'
            check(on and dw.until(lambda: 'audio handover failed' in log.read_text(errors='replace'), 15),
                  'the launcher refused the handover')
            if queue_failure:
                check('could not hand over' in log.read_text(errors='replace'), 'the queue write failed')
        else:
            check(on and dw.until(request.exists, 15), 'A: the request is written')
            left = flags / OWN_LIBS
            # The request comes first, the list later: with the launcher gone
            # there is all that launch.sh finds
            check(dw.until(lambda: w.proc.poll() is not None, 15), 'and the launcher is gone')
            if listed:
                check(not left.exists(), 'with save states: no list of its own libraries, and none from another start')
            else:
                said = left.read_text() if left.exists() else ''
                check(said == f"{root}/usr/lib/libopenal.so.1\t{own}\tlibnobody.so.7\n",
                      f"beside it, its own library that cannot load, and the system's ({said!r})")
        if shared:
            check(dw.until(lambda: w.proc.poll() is not None, 15) and w.proc.returncode == 0,
                  'the launcher handed over the port')
            fields = request.read_text().rstrip('\n').split('\t')
            check(fields[4:5] == ['mp4'] and (flags / 'zyperos_mp4_queue').exists(),
                  'an ordinary port keeps MP4, including a queue with no song yet')
        if stuck or queue_failure:
            names = [HAND, GAME, 'zyperos_port_played', 'zyperos_port_return', 'zyperos_port']
            if not queue_failure:
                names.append('zyperos_mp4_queue')
            record = card / 'ZyperOS/.playing'
            # The refusal is logged before cleanup. Observe the entire rollback.
            check(dw.until(lambda: not record.exists() and not any((flags / name).exists() for name in names), 5),
                  'refusal cleared the playing record, handover and request')
            check(w.proc.poll() is None, 'the launcher stayed up')
            left = [name for name in names if (flags / name).exists()]
            check(not left, f'nothing of the hand-over is left ({left})')
            check(tree(states) == before, 'original save files and usage markers match')
            check(not record.exists(), 'failed handover clears playing record')
            return None
    finally:
        if w.proc.poll() is None:
            w.proc.kill()
        w.proc.wait()
    handed, kept = (flags / HAND).exists(), tree(states) == before
    if listed or old:
        check(handed == listed, 'a hand-over' if listed else 'no hand-over')
        now = {name: was[1] for name, was in tree(states).items()}
        check(now == {auto.name: auto.read_bytes(), slot.name: b'a slot', f'{auto.name}.used': b''},
              f'both states are as they were, the Auto one marked as used ({sorted(now)})')
        sock.unlink(missing_ok=True)
        return None
    check(not handed and not (flags / GAME).exists(), 'no hand-over')
    check(kept and not states.exists(), 'nothing made for states on the card')
    w = run('menu', ['--port-menu', 'PRT', f'{card}/Roms/Ports/{PORT}', '--device', 'pixel2'])
    try:
        rows = w.rows() if w.up('Game', 'Continue') else []
        check(rows == ['Continue', 'Quit'], f'the in-game menu: Continue and Quit ({rows})')
        w.ends('b')
    finally:
        if w.proc.poll() is None:
            w.proc.kill()
        w.proc.wait()
        sock.unlink(missing_ok=True)
    check(tree(states) == before and not (flags / HAND).exists() and not (flags / GAME).exists(),
          'and the menu leaves nothing behind')
    return request.read_text().rstrip('\n').split('\t') if request.exists() else None


# ---- launch.sh --------------------------------------------------------------

def launch_run(d, fields, hand, helper):
    """run_port with the Pixel 2's device.sh, its paths in the scratch folder
    `d`: the port of the launcher's request `fields`, with the hand-over's
    lines `hand` (None: no hand-over; {d} is the folder) and `helper`, what the
    stand-in for the image's helper does, in sh. A second start of the
    launcher finds the port ended; what is in tmp/ then goes to `d`/after"""
    card, bin_ = d / 'card', d / 'bin'
    zy, port = card / 'ZyperOS', card / 'Roms/Ports' / PORT

    def edit(src):
        text = src.read_text()
        if src.name == 'launch.sh':
            for pat in ('/usr/lib/zyperos/portstate', '/run/zyperos', '/tmp/', '/mnt/SDCARD'):
                check(pat in text, f'launch.sh has {pat}')
        for a, b in (('/tmp/', f'{d}/tmp/'), ('/mnt/SDCARD', str(card)), ('/proc/mounts', str(d / 'mounts')),
                     ('/usr/lib/zyperos/portstate', str(d / 'helper')), ('/run/zyperos', str(d / 'run')),
                     ('/usr/share/zyperos/card', str(d / 'seed')), ('/dev/kmsg', str(d / 'kmsg'))):
            text = text.replace(a, b)
        return text

    for p in (d / 'tmp', card / '.userdata/pixel2'):
        p.mkdir(parents=True)
    put(zy / 'launch.sh', edit(ROOT / 'sd/zyperos/launch.sh'))
    put(zy / 'device.sh', edit(ROOT / 'sd/pixel2/device.sh') + '\ndevice_radios() { :; }\n')
    put(d / 'mounts', '')
    for c in ('poweroff', 'reboot', 'sync', 'dmesg', 'killall'):
        put(bin_ / c, '#!/bin/sh\n:\n', True)
    put(bin_ / 'pidof', '#!/bin/sh\nexit 1\n', True)
    put(bin_ / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\n'
                         'os.execvp(sys.argv[1], sys.argv[1:])\n', True)
    put(zy / 'diatom', '#!/bin/sh\nexit 0\n', True)
    put(zy / 'portkeys', '#!/bin/sh\ntrap "exit 0" TERM\nwhile :; do sleep 0.05; done\n', True)
    put(d / 'helper', f'#!/bin/sh\necho "$*" > "{d}/helped"\n{helper}\n', True)
    put(port, f'#!/bin/bash\necho ran > "{d}/ran"\n')
    put(d / 'request', '\t'.join([str(port)] + fields[1:]) + '\n')
    if hand is not None:
        put(d / 'hand', ''.join(line.replace('{d}', str(d)) + '\n' for line in hand))
    hand = f'cp "{d}/hand" "{d}/tmp/{HAND}"' if hand is not None else ':'
    put(zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in -*) exit 0 ;; esac
n=$(cat "{d}/runs" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/runs"
if [ $n = 1 ]; then {hand}; cp "{d}/request" "{d}/tmp/zyperos_port"; else cp -R "{d}/tmp" "{d}/after"; : > "{d}/tmp/zyperos_poweroff"; fi
exit 0
''', True)
    env = dict(os.environ, PATH=f'{bin_}:{os.environ["PATH"]}')
    try:
        subprocess.run(['sh', str(zy / 'launch.sh')], env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
    except subprocess.TimeoutExpired:
        check(False, 'launch.sh ended (it ran 60 s)')
    return (d / 'helped').read_text().strip() if (d / 'helped').exists() else None


def launch_sh(tmp, fields, handed):
    print(f'launch.sh, {"a" if handed else "no"} hand-over:')
    d = tmp / ('sh-handed' if handed else 'sh')
    card, port = d / 'card', d / 'card/Roms/Ports' / PORT
    helped = launch_run(d, fields, ['{d}/card/states/' + PORT, '', ''] if handed else None, '')
    if handed:
        check(bool(helped) and helped.startswith('run ') and helped.endswith(str(port)),
              f'the helper starts the script ({helped})')
        return
    check((d / 'ran').exists(), 'the script runs')
    check(helped is None, f'the helper is never started ({helped})')
    check(not (d / 'run').exists() and not list((d / 'tmp').glob('zyperos-port-states*')) and
          not (card / 'states').exists(), 'and nothing of it is made')


def order():
    """The card is read for the port's own libraries where nobody waits on it
    with a still shelf: after A's sound, with the loading page drawn"""
    print('the launcher, the order of a start (src/launch_screen.c):')
    text = (ROOT / 'src/launch_screen.c').read_text()
    text = text[text.index('static void launch_port_core(app *a, const system_cfg *s, const char *file, const char *core,\n'
                           '                             const char *roms, const char *folder)\n{'):]
    steps = ['unlink(plat_flag(PORTOWN_LIST))', 'rename(plat_flag(PORT_REQUEST ".tmp"), plat_flag(PORT_REQUEST))',
             'uisound_play(DS_SOUND_ACCEPT);\n\talbmend_stop()', 'port_loading_screen(a, s);',
             'portown_write(plat_flag(PORTOWN_LIST)', 'a->running = false']
    at = [text.find(x) for x in steps]
    check(-1 not in at and at == sorted(at) and text.count('portown_write(') == 1,
          f"an old list gone, the request, A's sound, the loading page, then the libraries ({at})")


def main():
    if not BINARY.is_file():
        print('check-port-nostates: build-native/zyperos missing (make native)')
        return 1
    if PORT in LIST.read_text().splitlines():
        print(f'check-port-nostates: {PORT}, a made-up port, is on {LIST.relative_to(ROOT)}')
        return 1
    tmp = Path(scratch.folder('zyperos-nostates-')).resolve()
    desk = module('desk', ROOT / 'tools/desk')
    order()
    try:
        fields = launcher(tmp, desk, False)
        if fields:
            launch_sh(tmp, fields, False)
            launch_sh(tmp, fields, True)
        launcher(tmp, desk, False, old=True)
        launcher(tmp, desk, False, shared=True)
        if Path('/proc/self/timers').exists():
            launcher(tmp, desk, True)
            launcher(tmp, desk, True, stuck=True)
            launcher(tmp, desk, True, queue_failure=True)
        else:
            print('  (no /proc/self/timers here: the launcher with the port on the list is left out)')
        if fails:
            for log in sorted(tmp.rglob('*.log')):
                print(f'--- {log.name}\n' + '\n'.join(log.read_text(errors='replace').splitlines()[-12:]))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-port-nostates: {len(fails)} failed')
        return 1
    print('ok port-nostates: an unlisted port has no save rows, helper or state file')
    return 0


if __name__ == '__main__':
    sys.exit(main())
