#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game gets the same from the launcher whichever way it starts.

    make check-game-start

A game normally starts in the resident Diatom. When there was none - it had
crashed, or died as the game loaded - the launcher ran the game in a Diatom
of its own, from a second list of what a start hands over, and that list had
fallen behind the first: the player's button map, the d-pad as the stick, the
left stick, the hotkeys, the screenshots' folder, Rumble, the cheats and the
achievements were not on it, and nothing read what the game said back. Super
Mario 64 started that way and Mario stood still (GKD Pixel 2, 2026-12-23, and
the same in 1.1.2). Now a resident is started and the game goes to it as to
any other, so there is one list; this holds that.

The real host launcher, a card with a PSP, a DS, an N64 and a Game Boy game,
buttons, hotkeys and a display mode of the player's own, and a stand-in Diatom
(tools/fakediatom.py). Each game started by ZYPEROS_AUTOLAUNCH three ways:

- to a resident that is up;
- with none, and none coming up by itself;
- to one that dies as it loads the game, as a core's crash at its start does;

and every line the game is given, RUN's keys and the lines before and after
it, is the same each way. Then: a game that dies at every start is tried
twice and not again, and the shelf says it stopped; one that Diatom had a
word against another line for (a menu sound that is missing) starts; one that dies as it is
played ends at the shelf, which says so, and its next start goes on from the
state it had, while one asked to stop that dies on its way out is not spoken
of; a launcher with no Diatom to start comes back to the
shelf; a Diatom, or a game's core, that the card damaged is written again
from the system's copy (src/ownfile.h) and the game starts in the same press,
once: damaged again, it is left, and the shelf says so, and a game whose own
zip is damaged has neither looked at; a Neo Geo game its core refuses is
tried once more, as its zip may have the BIOS in it, and then told of a
neogeo.zip that is not in Bios; a Beehive pack its core refuses says which
firmware is not in Bios, or that it is damaged; and what the games' own lines were checked for before:

- the PSP game gets frameskip=late, and not screens=;
- the DS game screens=2 and frameskip=late;
- the Game Boy game no frameskip= at all;
- every one the X at the foot of its rewind (clipfoot=, src/clipcontrols.h);
- and every one its shelf's kinds of file (kinds=), which say what a zip's
  .bin is, and its display mode, shader and strength (mode=, filter=,
  strength=), which its first frame has, the same as in the SETDISPLAY behind.

A core that dies in its first Vulkan frame has the same press go on with OpenGL
ES, and so does the game's next start."""
import os
import re
import shutil
import signal
import sqlite3
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing, suppress
from pathlib import Path

import fakediatom

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
ALL = ROOT / 'build-native/game-start'
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
GAMES = {'PSP': ('PSP', 'Tekken 6 (USA).iso'),
         'NDS': ('Nintendo DS', 'Mario Kart DS (USA).nds'),
         'N64': ('Nintendo 64', 'Super Mario 64 (USA).z64'),
         'GB': ('Game Boy', 'Tetris (World).gb'),
         'NEOGEO': ('Neo Geo', 'mslug.zip')}
# A Beehive pack, which its core refuses here (refused_pack)
PACK = {'PCE': ('TurboGrafx-16', 'Gate of Thunder (USA).hive')}
SHELVES = GAMES | PACK
# The player's own, none of them what ZyperOS ships
PLAYER = {'map.PSP': '1;a:b,b:a,x:y,y:x', 'map.N64': '1;a:b,b:y', 'map.NDS': '1;a:b,b:a', 'map.GB': '1;a:b,b:a,x:a~3',
          'display.GB': 'square', 'shader.GB': 'shimmerless'}
ITSELF, BEFORE = 'The game stopped by itself.', 'The game closed before it could start.'
AGAIN, CARD = "written again from the system's copy", "ZyperOS's files on the card are damaged"
fails = []


def check(name, ok, got=None):
    print(('  ok   ' if ok else '  FAIL ') + name + ('' if ok else f'\n         got  {got}'))
    if not ok:
        fails.append(name)


def card(tag, sock):
    """A card for `tag`'s starts alone: the systems run at once"""
    out = ALL / tag
    if out.exists():
        shutil.rmtree(out)
    for d in ('root', 'Roms', 'userdata', 'shared/.zyperos', 'flags'):
        (out / d).mkdir(parents=True)
    rows = []
    for line in (ROOT / 'config/systems.cfg').read_text().splitlines():
        f = line.split('|')
        if line.startswith('sys|') and f[4] in SHELVES:
            rows.append(line)
            folder, game = f[1], SHELVES[f[4]][1]
            (out / 'Roms' / folder).mkdir(parents=True, exist_ok=True)
            (out / 'Roms' / folder / game).write_bytes(b'\0' * 4096)
        elif not line.startswith('sys|') and len(f) >= 3 and f[1] in SHELVES:
            rows.append(line)        # the PSP's needs and frameskip lines, the DS's pace...
    (out / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (out / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    fakediatom.install(out / 'root')
    # The system's own copy of the card's ZyperOS folder: Diatom, and a core for
    # each game, of one version with the card's
    (out / 'system/cores').mkdir(parents=True)
    (out / 'root/cores').mkdir()
    fakediatom.install(out / 'system')
    for line in rows:
        if line.startswith('sys|'):
            for core in line.split('|')[3].split(','):
                for d in ('system', 'root'):
                    (out / d / f'cores/{core}_libretro.so').write_bytes(b'\177ELF' + bytes(range(1, 252)) * 1000)
    for d in ('system', 'root'):
        (out / d / 'VERSION').write_text('9.9.9\n')
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(out / 'root'),
                        'ZYPEROS_CARD': str(out), 'ZYPEROS_ROMS': str(out / 'Roms'),
                        'ZYPEROS_USERDATA': str(out / 'userdata'), 'ZYPEROS_SHARED': str(out / 'shared'),
                        'ZYPEROS_WEB': str(out), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'),
                        'ZYPEROS_FLAG_DIR': str(out / 'flags'), 'ZYPEROS_DIATOM_SOCKET': str(sock),
                        'ZYPEROS_DIATOM_PIDFILE': f'{sock}.pid', 'ZYPEROS_SYSTEM_COPY': str(out / 'system')}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    for db in ('userdata/zyperos.db', 'shared/.zyperos/library.db'):
        with closing(sqlite3.connect(out / db)) as d, d:
            d.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
            for k, v in PLAYER.items():
                d.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', (k, v))
    return env


def ended(root, sock):
    """No stand-in left over from the start before. By its number, and only
    while that is still a program of this card: one that ended has given its
    number back, and the system hands it out again.
    A Diatom that died with its game has the launcher start a new one as it
    leaves (respawn_resident, src/launch_screen.c). That one says START only
    once it runs, so on a busy computer it was missed here and took the next
    case's game. The launcher's own pid file names it from its start on"""
    f, new = root / 'diatom-lines.txt', Path(f'{sock}.pid')
    pids = [(pid, [root]) for pid in (re.findall(r'^START (\d+)$', f.read_text(), re.M) if f.exists() else [])]
    if new.exists():
        # Just forked, it still has the launcher's own words. Read once: later
        # its number may be another game's launcher
        pids.append((new.read_text().strip(), [root, BIN]))
        new.unlink()
    for pid, whose in pids:
        words = subprocess.run(['ps', '-ww', '-o', 'command=', '-p', pid], capture_output=True, text=True).stdout
        if any(str(w) in words for w in whose):
            with suppress(ProcessLookupError):
                os.kill(int(pid), signal.SIGKILL)


def start(env, tag, up=False, dies=0, ends='', refuses='', always=False, more=None):
    """ZYPEROS_AUTOLAUNCH on `tag`'s game: the lines the last Diatom was given
    for it, how many Diatoms were sent one, and the launcher's log. `refuses`
    is the answer to the first RUN alone; `always`: the core refuses each one"""
    root, sock = Path(env['ZYPEROS_ROOT']), Path(env['ZYPEROS_DIATOM_SOCKET'])
    ended(root, sock)
    for f in (root / 'diatom-lines.txt', root / 'diatom-args.txt', root / 'diatom-dies', root / 'diatom-ends',
              root / 'diatom-refuses', root / 'diatom-core-refuses', sock):
        f.unlink(missing_ok=True)
    if dies:
        (root / 'diatom-dies').write_text(str(dies))
    if ends:
        (root / 'diatom-ends').write_text(ends)
    if refuses:
        (root / 'diatom-refuses').write_text(refuses)
    if always:
        (root / 'diatom-core-refuses').touch()
    p = None
    if up:
        p = subprocess.Popen([str(root / 'diatom'), '--socket', str(sock)])
        while not sock.exists():
            time.sleep(0.02)
    r = subprocess.run([str(BIN)], env=env | {'ZYPEROS_AUTOLAUNCH': f'{tag}\t{SHELVES[tag][1]}'} | (more or {}),
                       cwd=ROOT, capture_output=True, text=True, timeout=60)
    ended(root, sock)
    if p:
        p.wait()
    f = root / 'diatom-lines.txt'
    lines = f.read_text().splitlines() if f.exists() else []
    runs = [i for i, ln in enumerate(lines) if ln.startswith('RUN\t')]
    if not runs:
        return [], 0, r.stderr
    # From the options before RUN to SETIDLE, the last line sent with a game
    first = max((i for i in range(runs[-1]) if lines[i].startswith(('START', 'RUN\t'))), default=-1) + 1
    last = next((i for i in range(runs[-1], len(lines)) if lines[i].startswith('SETIDLE')), len(lines) - 1)
    # One that is up is told quiet and the low battery as they are read too,
    # and again with the game's own lines, as a new one is: the last counts
    given = [ln for i, ln in enumerate(lines[first:last + 1], first)
             if ln.split('\t')[0] != 'PREMAP' and ln not in lines[i + 1:runs[-1]]]
    # The key of its rewind is in a file that is there, and that nobody reads after this
    for name in re.findall(r'\tclipfoot=(/tmp/zyperos-rewind-\d+\.dtcf)', '\n'.join(given)):
        check('the key of its rewind is written', os.path.exists(name), name)
        with suppress(FileNotFoundError):
            os.unlink(name)
    # The loading picture's file, and that one, have the launcher's own pid in their names
    return [re.sub(r'(zyperos-(?:loading|rewind)-)\d+', r'\1PID', ln) for ln in given], len(runs), r.stderr


def damaged(env, name):
    """A block of zeros in the card's file, its size kept; the system's copy of it"""
    f, whole = Path(env['ZYPEROS_ROOT']) / name, Path(env['ZYPEROS_SYSTEM_COPY']) / name
    b = whole.read_bytes()
    f.write_bytes(b[:1024] + bytes(1024) + b[2048:])
    return f, whole.read_bytes()


def damage(env, tag, usual_lines):
    """Diatom, then the game's core, damaged on the card: written again and
    the game started, once for each"""
    root = Path(env['ZYPEROS_ROOT'])
    check(f'{tag}: files that are whole are left alone', not list(root.rglob('*.damaged')))
    core = Path(run_keys(usual_lines)['core']).name
    # A damaged Diatom never listens; a damaged core takes the one that is up with it
    for name, how, tries in (('diatom', {}, 1), (f'cores/{core}', {'up': True, 'dies': 1}, 2)):
        f, whole = damaged(env, name)
        lost = f.read_bytes()
        got, n, log = start(env, tag, **how)
        kept = f.with_name(f.name + '.damaged')
        check(f'{tag}: a damaged {name}: written again, and the game starts with the same lines',
              n == tries and got == usual_lines and f.read_bytes() == whole and log.count(AGAIN) == 1,
              (n, differs(usual_lines, got) if got else '', log[-900:]))
        check('  the damaged one is kept', kept.exists() and kept.read_bytes() == lost)
        damaged(env, name)
        got, n, log = start(env, tag, **how)
        check('  damaged again: left as it is, not tried again, and the shelf says so',
              n == tries - 1 and f.read_bytes() == lost and AGAIN not in log and CARD in log
              and 'exit: back' in log and 'launch: said' not in log, (n, log[-900:]))
        f.write_bytes(whole)
        kept.unlink()
    # The core would not load, Diatom says, and stays up: the same repair
    f, whole = damaged(env, f'cores/{core}')
    got, n, log = start(env, tag, up=True, refuses=f'ERROR\tcode=core_load\tmsg=x\twhy=other\tcore=/x/{core}')
    check('  a damaged core that would not load: written again, and the game starts',
          n == 2 and got == usual_lines and f.read_bytes() == whole and AGAIN in log, (n, log[-900:]))
    f.with_name(f.name + '.damaged').unlink()
    # The game's own zip is the damaged one: the card's files are not looked at,
    # so no line of own_files (src/launch_screen.c) is in the log. By the line's
    # start: a checkout in a folder named ZyperOS has that name in its paths
    damaged(env, f'cores/{core}')
    lost = f.read_bytes()
    got, n, log = start(env, tag, up=True, refuses='ERROR\tcode=rom_unreadable\tmsg=the zip is damaged\twhy=damaged')
    check('  a damaged zip: said once, and no file of ZyperOS\'s is looked at',
          n == 1 and f'{GAMES[tag][1]} is damaged' in log and AGAIN not in log and CARD not in log
          and 'launch: ZyperOS/' not in log and f.read_bytes() == lost and not list(root.rglob('*.damaged')), (n, log[-900:]))
    f.write_bytes(whole)


def refused(env, tag):
    """A game its core refused: firmware it may need is looked for then"""
    says = 'refused the game, and there is no Bios/neogeo.zip'
    got, n, log = start(env, tag, up=True, always=True)
    check(f'{tag}: refused twice with no neogeo.zip: said',
          n == 2 and says in log and 'exit: back' in log and BEFORE not in log and AGAIN not in log, (n, log[-900:]))
    f = Path(env['ZYPEROS_CARD']) / 'Bios/neogeo.zip'
    f.parent.mkdir(exist_ok=True)
    f.write_bytes(b'PK')
    got, n, log = start(env, tag, up=True, always=True)
    check('  with one there: tried once more, as any start that failed, and nothing of firmware',
          n == 2 and 'refused the game' not in log and 'exit: back' in log, (n, log[-900:]))


def run_keys(lines):
    line = next((ln for ln in lines if ln.startswith('RUN\t')), '')
    return dict(kv.partition('=')[::2] for kv in line.split('\t')[1:])


def usual_state(lines):
    """The game's auto state, where Diatom is told to write it"""
    return run_keys(lines)['exit_state']


def differs(a, b):
    """The first keys or lines that are not the same, for the report"""
    ka, kb = run_keys(a), run_keys(b)
    keys = [f'{k}: {ka.get(k)!r}, {kb.get(k)!r}' for k in sorted(ka.keys() | kb.keys()) if ka.get(k) != kb.get(k)]
    other = [f'{w}: {ln!r}' for w, x, y in (('not given', a, b), ('given too', b, a))
             for ln in x if ln not in y and not ln.startswith('RUN\t')]
    return (keys + other)[:12] or f'the same lines in another order or number: {a}, {b}'


if not BIN.exists():
    print(f'check-game-start: no {BIN} (make native)')
    sys.exit(1)
tmp = tempfile.mkdtemp(prefix='zgs', dir='/tmp')     # a socket's path is 104 characters at most
usual = {}


def each_way(tag):
    """`tag`'s game started each way"""
    env = card(tag, Path(tmp) / f'{tag}.sock')
    if tag == 'NEOGEO':
        refused(env, tag)
        return
    usual[tag], n, log = start(env, tag, up=True)
    check(f'{tag}: the game went to the resident, once', n == 1, log[-600:])
    # On RUN, which its first frame has; and in the line behind it, for a
    # Diatom that does not read them there
    look = [ln for ln in usual[tag] if ln.startswith('SETDISPLAY\t')]
    on_run = [f'{k}={run_keys(usual[tag]).get(k)}' for k in ('mode', 'filter', 'strength')]
    check(f'{tag}: its display mode, shader and strength on RUN, and the same in SETDISPLAY',
          look == ['\t'.join(['SETDISPLAY', *on_run])], (on_run, look))
    check(f'{tag}: the key that saves a clip, for its rewind',
          run_keys(usual[tag]).get('clipfoot') == '/tmp/zyperos-rewind-PID.dtcf', run_keys(usual[tag]))
    check(f"{tag}: with the player's buttons",
          any(ln.startswith('SETMAP\t') and 'a:b' in ln for ln in usual[tag]), usual[tag])
    got, n, log = start(env, tag)
    check(f'{tag}: with no resident, the same lines', got and got == usual[tag],
          differs(usual[tag], got) if got else log[-600:])
    got, n, log = start(env, tag, up=True, dies=1)
    # It may have been the disc the game was left on (diatom/src/lastdisc.h)
    first = [ln.replace('\tfirstdisc=1', '') if ln.startswith('RUN\t') else ln for ln in got]
    check(f'{tag}: after one that died as it loaded the game, the same lines, and its first disc',
          n == 2 and run_keys(got).get('firstdisc') == '1' and first == usual[tag] and 'firstdisc' not in run_keys(usual[tag]),
          (n, run_keys(got).get('firstdisc'), differs(usual[tag], first)) if got else log[-600:])
    if tag == 'GB':
        damage(env, tag, usual[tag])
    if tag != 'PSP':
        return
    # A menu sound that is not there: Diatom says so before the game's RUNNING
    bad = ALL / tag / 'root/diatom-badpop'
    bad.touch()
    got, n, log = start(env, tag, up=True)
    check('a menu sound that is missing: said in the log, and the game starts, once',
          n == 1 and 'code=bad_pop' in log and got == usual[tag] and 'launch: said' not in log, (n, log[-600:]))
    bad.unlink()
    got, n, log = start(env, tag, up=True, dies=9)
    check('a game that dies at every start: tried twice, then the shelf, which says so',
          n == 2 and 'exit: back' in log and BEFORE in log and ITSELF not in log,
          (n, log[-600:]))
    # A game that dies as it is played: the shelf, once, with a word, and the
    # state it had last still there and given to the next start
    state = Path(usual_state(usual[tag]))
    state.parent.mkdir(parents=True, exist_ok=True)
    state.write_bytes(b'the last auto state')
    for ends in ('crash', 'gone'):
        got, n, log = start(env, tag, up=True, ends=ends)
        check(f'a game that dies as it is played ({ends}): the shelf, which says so',
              n == 1 and 'exit: back' in log and ITSELF in log, (n, log[-600:]))
        check('  its state is untouched', state.read_bytes() == b'the last auto state')
        got, n, log = start(env, tag)
        check('  and the next start is given it, and says nothing',
              n == 1 and run_keys(got).get('resume') == str(state) and 'launch: said' not in log,
              (n, run_keys(got).get('resume'), log[-600:]))
    got, n, log = start(env, tag, up=True, ends='quit', more={'ZYPEROS_AUTOSTOP_S': '1'})
    check('one asked to stop that dies on its way out: nothing said',
          n == 1 and 'exit: back' in log and 'reason=crash' in log and 'launch: said' not in log, (n, log[-600:]))
    # A damaged core that dies as it starts on Vulkan: written again, played on
    # OpenGL ES this once, and Vulkan again at the next start
    f, whole = damaged(env, f"cores/{Path(run_keys(usual[tag])['core']).name}")
    got, n, log = start(env, tag, up=True, ends='vulkan')
    check('a damaged core that dies as it starts on Vulkan: written again, and the game starts on OpenGL ES',
          n == 2 and run_keys(got).get('novulkan') == '1' and f.read_bytes() == whole and AGAIN in log,
          (n, run_keys(got).get('novulkan'), log[-900:]))
    f.with_name(f.name + '.damaged').unlink(missing_ok=True)
    got, n, log = start(env, tag, up=True)
    check('  and the next start is on Vulkan again', n == 1 and got == usual[tag], (n, log[-600:]))
    # The core dies in its first Vulkan frame, after RUNNING: the same press
    # goes on with OpenGL ES, and so does the next one
    got, n, log = start(env, tag, up=True, ends='vulkan')
    check('a core that dies as it starts on Vulkan: at once again, on OpenGL ES and the disc it was left on, and nothing said',
          n == 2 and run_keys(got).get('novulkan') == '1' and 'firstdisc' not in run_keys(got) and 'launch: said' not in log,
          (n, run_keys(got).get('novulkan'), log[-600:]))
    got, n, log = start(env, tag, up=True, ends='vulkan')
    check('  and the next start is on OpenGL ES', n == 1 and run_keys(got).get('novulkan') == '1',
          (n, run_keys(got).get('novulkan'), log[-600:]))
    # Vulkan chosen again in Core Settings, which takes this row out
    # (check-coreopts-vulkan), and it crashes again: as the first time
    gone = 0
    for f in (ALL / tag).rglob('*.db'):
        with closing(sqlite3.connect(f)) as d, d:
            gone += d.execute("DELETE FROM settings WHERE key LIKE 'novulkan.%'").rowcount
    got, n, log = start(env, tag, up=True, ends='vulkan')
    check('  Vulkan chosen again and it dies again: the same press still starts it, on OpenGL ES',
          gone == 1 and n == 2 and run_keys(got).get('novulkan') == '1' and 'launch: said' not in log,
          (gone, n, run_keys(got).get('novulkan'), log[-600:]))
    got, n, log = start(env, tag, up=True, ends='vulkan')
    check('  and it is kept again', n == 1 and run_keys(got).get('novulkan') == '1',
          (n, run_keys(got).get('novulkan'), log[-600:]))
    (ALL / tag / 'root/diatom-leaves').touch()
    got, n, log = start(env, tag, up=True)
    check('a Diatom that is gone before it takes the game, twice: the shelf, which says so',
          n == 0 and 'exit: back' in log and "It could not start" in log, (n, log[-600:]))
    (ALL / tag / 'root/diatom-leaves').unlink()
    (ALL / tag / 'root/diatom').unlink()
    got, n, log = start(env, tag)
    check('no Diatom to start: the shelf, which says so',
          n == 0 and 'exit: back' in log and "It could not start" in log, (n, log[-600:]))


def refused_pack(tag):
    """A pack its core refused, and gave no reason: the firmware that is not
    there is said, once, and nothing when it is there; a damaged one is"""
    env = card(tag, Path(tmp) / f'{tag}.sock')
    bios = ALL / tag / 'Bios/syscard3.pce'
    no = 'ERROR\tcode=rom_unreadable\tmsg=core refused the rom'
    got, n, log = start(env, tag, up=True, refuses=no)
    check(f'{tag}: a pack refused with no System Card: Needs it in Bios, asked once',
          n == 1 and 'Bios/syscard3.pce is not there' in log and AGAIN not in log and 'exit: back' in log,
          (n, log[-900:]))
    got, n, log = start(env, tag, up=True, refuses=no + '\twhy=damaged')
    check('  a damaged one: said so, not the System Card',
          n == 1 and f'{SHELVES[tag][1]} is damaged' in log and 'syscard3.pce' not in log, (n, log[-900:]))
    bios.parent.mkdir(exist_ok=True)
    bios.write_bytes(bytes(262144))
    got, n, log = start(env, tag, up=True, refuses=no)
    check('  with the System Card there: nothing said of it', n >= 1 and 'syscard3.pce' not in log, (n, log[-900:]))


def stopped(sig, _):
    """Stopped from outside: its launchers and stand-ins end with it, at
    once, rather than after every game still to start"""
    subprocess.run(['pkill', '-KILL', '-P', str(os.getpid())])
    for tag in SHELVES:
        ended(ALL / tag / 'root', Path(tmp) / f'{tag}.sock')
    shutil.rmtree(tmp, ignore_errors=True)
    os._exit(128 + sig)


signal.signal(signal.SIGTERM, stopped)

try:
    with ThreadPoolExecutor(len(SHELVES)) as pool:
        for done in [pool.submit(each_way if tag in GAMES else refused_pack, tag) for tag in SHELVES]:
            done.result()
    psp, nds, gb = (run_keys(usual[t]) for t in ('PSP', 'NDS', 'GB'))
    check('the PSP game: frameskip=late', psp.get('frameskip') == 'late', psp)
    check('and one screen (no screens=)', psp and 'screens' not in psp, psp)
    check('the DS game: screens=2 and frameskip=late',
          nds.get('screens') == '2' and nds.get('frameskip') == 'late', nds)
    check('the Game Boy game: no frameskip=', gb and 'frameskip' not in gb, gb)
    check('and its shelf\'s kinds of file', gb.get('kinds') == 'gb,dmg,zip', gb)
    check("and the player's display mode and shader", (gb.get('mode'), gb.get('filter')) == ('square', 'shimmerless'), gb)
finally:
    for tag in SHELVES:
        ended(ALL / tag / 'root', Path(tmp) / f'{tag}.sock')
    shutil.rmtree(tmp)
if fails:
    print(f'check-game-start: {len(fails)} FAILED')
    sys.exit(1)
print('check-game-start: ok')
