#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check's runner itself (tools/check-run.py), with stand-in checks:

- --shard I/N: the N parts together are the list, each check in one part
  but the SPLIT ones, in every part; the same parts from the list in any
  order; no part more than the longest check over another; a check the
  table has not met counted as NEW_CHECK
- check-i18n-shots' own parts (--part I/N): every shot in one part and no
  other, each part's shots in its English too, the first part's English with
  every shot, and the parts as long as each other within a shot in every
  language on every handheld; what the parts shoot together (--parts) every
  shot of every language on every handheld, a shot left out of them named,
  and each part's line another's never
- check-i18n-shots says that it goes on: each run's line a minute apart at
  most, sooner than the runner's silence for a hang, none read as a half's
  line of what it shot
- check-i18n-shots' passes kept for a gate (ZYPEROS_SHOTS_PASSES): the key
  another one with a font, a string, a fixture, the tool, SDL, an argument
  or the launcher changed; a kept pass read only green, whole and of that
  key; a failed part not kept; a release's gate reading and writing none
- the heavy slots: never more heavy checks at once than slots, in one run or
  across two; the rest go on while the heavy ones wait for one; a slot held
  by another process is waited for and taken once it ends, however it ends
  (a lock, not a folder left behind); and the time a check waited said on
  its line
- a check that takes every slot (ALL_SLOTS): no other heavy check beside it,
  the light ones beside it, the other heavy ones as many at once as before;
  every slot or none, so with one held elsewhere it holds none and waits,
  a plain heavy check taking the free one meanwhile
- the skips: a check that passed and said "skipped" named with its line
  ("check-x: skipped, no SDL2", "skipped: ...", a part "... skipped, ..."),
  one that failed, a test's "ok ... skipped ..." line or a recipe echoed
  into a log not
- the slots' folder: the user's own cache, not /tmp; one that another user
  could write (mode 777) refused, and the run with it; a slot that is a link
  refused, the file it points to left as it was
- what a check says of itself (mk/checks/NAME.mk's "#@" lines): the heavy
  ones and how many slots each holds, "if FLAG" heavy only with its flag; a
  word it does not know, or a value it cannot read, stops the run before
  anything runs; every real check's lines read
- a slot count between one and all: held all at once, so never more heavy
  checks beside it than the slots left
- the time limits: a check that hangs (a stand-in that sleeps, with a child
  in its group and a grandchild that left it for a session of its own) is
  stopped at its limit, silent, with all three, fails "timed out after N s,
  nothing written ... (usual M s)", its log keeps what it wrote before, and
  the rest of the run goes on and passes; one past its limit that still
  writes, slow but going on, passes; one that writes for ever is stopped at
  its hard limit; a limit from the record (three times its longest), the floor,
  one for a check no run has timed; the record keeps passing runs only, the
  last five, the newest first
- the preflight: the checks under the line and the ones no run has timed,
  none over it; a fast failure planted among them found and named with its
  log, the slow ones never started
- the preflight's touched checks: a slow one the change touches in, the
  others left; what touches what, from make's database (tools/checkdeps.py)
- --declared: the checks that say "#@ handhelds", no other
- the quiet lane: the checks that say "#@ quiet" start once every other
  check of the run has ended, one at a time
- the quiet lane said to others' small jobs (tools/calm.py): "off" while the
  rest runs, "on" from before the lane's first check to its end, the first
  check started once the small job that held a place has gone; no pause
  without one; one that stays is waited for no longer than LEAD, then the check
  runs and fails, the job named; a folder that cannot be written, no process for
  ps and no folder to share are said, and every check runs; nothing left after the
  run, after one stopped, or that counts after one killed; and the same asked
  through the shared folder of a container
- every check it was given has a verdict, or the run is red: one that cannot
  be started (no process free), or whose log cannot be written, is a failed one
  with the reason, the rest go on, the quiet lane too; one whose thread died is
  named; and the end says how many ran of how many
- a check that failed: its memory and load, as it began and as it ended, on
  the line under its own, and none for one that passed; numbers that cannot be
  read are said and turn no check red
- a run that goes on from one that stopped (--go-on LOG, CHECK_GO_ON): only
  the checks with no verdict there run, the ones that passed named and
  their logs left; refused before anything runs for another tree or one with
  changes not committed, another computer or one not said, another image,
  another runner, a run that went on already, a log with no record or one that
  cannot be read, a check that failed there of itself, and in a release's
  gate; another list or another word to make takes nothing as passed; a last
  line cut in half, a check with no line, one stopped at its limit and a
  line of a failed check's own log are no verdict
- headless: every check's environment has SDL_VIDEODRIVER=dummy, whatever
  the run's own said, and ZYPEROS_HEADLESS and SDL_RENDER_DRIVER as the run
  had them (set or not: each check's own); one that says "#@ headless: no"
  has not the dummy driver; and run by make (make check-checkrun), this
  check's own environment has it, as the Makefile exports it to every check

make check-checkrun. No launcher: the stand-in check is this file.
"""
import contextlib
import fcntl
import importlib.util
import io
import os
from pathlib import Path
import random
import re
import signal
import subprocess
import sys
import time

import scratch

ROOT = Path(__file__).resolve().parent.parent
fails = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails.append(what)


def load():
    spec = importlib.util.spec_from_file_location('check_run', ROOT / 'tools' / 'check-run.py')
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    # Never this user's own: a stand-in lane would stop a real small job
    m.calm.DIR, m.calm.LIGHT = CALM / 'timing', str(CALM / 'light.lock')
    return m


CALM = Path(scratch.folder('zyperos-checkrun-calm-'))
os.environ.pop('CHECK_TIMING_BOX', None)


def shards(cr):
    rnd = random.Random(7)
    times = {f'check-{k}': rnd.choice([0.2, 1, 3, 8, 20, 45, 110, 570]) for k in range(240)}
    checks = list(times) + ['check-new-a', 'check-new-b', 'check-i18n-shots']
    times['check-i18n-shots'] = 1546
    for n in (1, 2, 3, 4, 7):
        parts = [cr.shard(checks, i, n, times) for i in range(1, n + 1)]
        seen = [c for p in parts for c in p if c not in cr.SPLIT]
        check(sorted(seen) == sorted(c for c in checks if c not in cr.SPLIT),
              f'{n} parts: every check in exactly one')
        check(all('check-i18n-shots' in p for p in parts), f'{n} parts: check-i18n-shots in each')
        check(all(p == [c for c in checks if c in p] for p in parts), f'{n} parts: each in the list\'s order')
        shuffled = checks[:]
        rnd.shuffle(shuffled)
        again = [sorted(cr.shard(shuffled, i, n, times)) for i in range(1, n + 1)]
        check(again == [sorted(p) for p in parts], f'{n} parts: the same parts from the list in another order')
        load = [sum(times.get(c, cr.NEW_CHECK) for c in p if c not in cr.SPLIT) for p in parts]
        longest = max(t for c, t in times.items() if c not in cr.SPLIT)
        check(max(load) - min(load) <= longest, f'{n} parts: within the longest check of each other '
              f'({min(load):.0f} to {max(load):.0f} s)')
    one = cr.shard(['check-a', 'check-b'], 1, 2, {})
    two = cr.shard(['check-a', 'check-b'], 2, 2, {})
    check(len(one) == 1 and len(two) == 1, 'two checks the table has not met: one a part')


# A stand-in check: "start NAME" in the trace, then held until what the run
# is to show has happened (CHECKRUN_HEAVY_WAIT for a heavy one,
# CHECKRUN_LIGHT_WAIT for the rest), then "end NAME". The trace's lines are
# in the order they were written (each a single append), so what ran beside
# what is read from their order, not from clocks: the stand-ins used to sleep
# 0.15 and 0.4 s and the check to read overlap from their times, which a
# loaded Mac running make check four at a time could stretch past it
# (2026-11-24). What is to be shown, waited for: "together:N", N checks
# running at once at some point; "heavies-together:N", N heavy ones;
# "lights-ended:N", N light ones ended. CHECKRUN_WAIT_<NAME> (its dashes
# as _) for one check alone. 30 s at most, then "gave-up NAME": what was
# to be shown never happened.
STAND_IN = r'''
import os, sys, time
name = sys.argv[1]
trace = os.environ['CHECKRUN_TRACE']


def say(kind):
    with open(trace, 'a') as f:
        f.write('%s %s\n' % (kind, name))


def most_at_once(ev, which):
    now = top = 0
    for kind, n in ev:
        if which(n) and kind in ('start', 'end'):
            now += 1 if kind == 'start' else -1
            top = max(top, now)
    return top


def shown(rule):
    if not rule:
        return True
    what, n = rule.split(':')
    with open(trace) as f:
        ev = [line.split() for line in f.read().splitlines()]
    if what == 'together':
        return most_at_once(ev, lambda c: True) >= int(n)
    if what == 'heavies-together':
        return most_at_once(ev, lambda c: c.startswith('heavy')) >= int(n)
    if what == 'lights-ended':
        return sum(1 for k, c in ev if k == 'end' and c.startswith('light')) >= int(n)
    raise SystemExit('stand-in: no such wait ' + rule)


say('start')
with open(trace + '.env', 'a') as f:
    f.write('%s %s %s %s %s\n' % (name, os.environ.get('ZYPEROS_HEADLESS', '-'),
                                   os.environ.get('SDL_VIDEODRIVER', '-'), os.environ.get('SDL_RENDER_DRIVER', '-'),
                                   os.environ.get('PYTHONUNBUFFERED', '-')))
if name.startswith('chat'):
    # Slow but going on: a line every 0.2 s, for 3 s (chatty) or for ever
    # (chatter, a hang that still writes)
    until = time.monotonic() + (3 if name.startswith('chatty') else 600)
    while time.monotonic() < until:
        print('a step done', flush=True)
        time.sleep(0.2)
    say('end')
    sys.exit(0)
if name.startswith('mute'):
    # Passing checks that write nothing for 4 s: one from its start to its
    # one line at the end, one between two lines, one after its last line
    said, still = {'mute-first': ('', 4), 'mute-middle': ('begun', 4), 'mute-last': ('done', 4)}[name]
    if said:
        print(said, flush=True)
    time.sleep(still)
    if name != 'mute-last':
        print('the rest, done', flush=True)
    say('end')
    sys.exit(0)
if name.startswith('hang'):
    # A child in its group and a grandchild in a session of its own, their
    # pids in the trace, then waiting forever, as the shot that waited for
    # keys did
    import subprocess
    kid = subprocess.Popen([sys.executable, '-c', 'import time; time.sleep(600)'])
    lost = subprocess.Popen([sys.executable, '-c', 'import time; time.sleep(600)'], start_new_session=True)
    with open(trace, 'a') as f:
        f.write('pids %d %d %d\n' % (os.getpid(), kid.pid, lost.pid))
    print('the hang began', flush=True)
    while True:
        time.sleep(1)
rule = os.environ.get('CHECKRUN_WAIT_' + name.replace('-', '_'),
                      os.environ.get('CHECKRUN_HEAVY_WAIT' if name.startswith('heavy') else 'CHECKRUN_LIGHT_WAIT', ''))
until = time.monotonic() + 30
while not shown(rule):
    if time.monotonic() > until:
        say('gave-up')
        break
    time.sleep(0.005)
say('end')
if name == 'fast-fails':
    print('FAIL the stand-in, on purpose')
sys.exit(1 if name in ('light-fails', 'fast-fails') else 0)
'''

HOLD = r'''
import fcntl, sys, time
f = open(sys.argv[1], 'a+')
fcntl.flock(f, fcntl.LOCK_EX)
f.seek(0); f.truncate(); f.write('the other run\n'); f.flush()
print('held', flush=True)
time.sleep(float(sys.argv[2]))
'''


def events(trace):
    """The trace's "kind name" lines (a hang's "pids ..." line aside)"""
    try:
        return [e for e in (line.split() for line in trace.read_text().splitlines()) if len(e) == 2]
    except FileNotFoundError:
        return []


def spans(trace):
    """Each check's start and end, as the places of its lines in the trace"""
    start, end = {}, {}
    for i, (kind, name) in enumerate(events(trace)):
        if kind in ('start', 'end'):
            (start if kind == 'start' else end)[name] = i
    return {n: (start[n], end.get(n, float('inf'))) for n in start}


def gave_up(trace):
    return [name for kind, name in events(trace) if kind == 'gave-up']


def at(trace, kind, name):
    return next((i for i, e in enumerate(events(trace)) if e == [kind, name]), None)


def most_at_once(sp, names):
    edges = sorted([(sp[n][0], 1) for n in names] + [(sp[n][1], -1) for n in names])
    now = top = 0
    for _, d in edges:
        now += d
        top = max(top, now)
    return top


def slots(cr):
    tmp = Path(scratch.folder('zyperos-checkrun-'))
    stand_in = tmp / 'stand-in.py'
    stand_in.write_text(STAND_IN)
    trace = tmp / 'trace'
    cr.LOGS, cr.TIMES = tmp / 'logs', tmp / 'logs' / 'times.tsv'
    cr.SLOTS_DIR = tmp / 'slots'
    cr.MAKE = [sys.executable, str(stand_in)]
    cr.RECORD_FILE = tmp / 'record.tsv'
    cr.DECL_DIR = tmp / 'mk'
    heavy = ['heavy-1', 'heavy-2', 'heavy-3', 'heavy-4']
    for name in heavy:
        declare(cr, name, 'slots: 1')
    os.environ.pop('CI', None)
    os.environ['CHECKRUN_TRACE'] = str(trace)
    light = ['light-1', 'light-2', 'light-3', 'light-4', 'light-5', 'light-6']

    # One slot, four at a time: one heavy one at once, the light ones beside.
    # The light ones held until three ran at once, the heavy ones until every
    # light one has ended: so the first heavy one holds the slot while all six
    # light ones go, or gives up
    os.environ['CHECK_HEAVY_SLOTS'] = '1'
    os.environ['CHECKRUN_LIGHT_WAIT'] = 'together:3'
    os.environ['CHECKRUN_HEAVY_WAIT'] = f'lights-ended:{len(light)}'
    rc = cr.main(['-j', '4'] + heavy + light)
    sp = spans(trace)
    check(rc == 0 and len(sp) == 10, f'one slot: every check ran and passed ({len(sp)} of 10)')
    check(most_at_once(sp, heavy) == 1, f'one slot: one heavy check at a time ({most_at_once(sp, heavy)})')
    check(most_at_once(sp, heavy + light) >= 3 and not gave_up(trace),
          f'one slot: the light ones run beside it (gave up: {gave_up(trace)})')
    check(max(sp[n][1] for n in light) < min(sp[n][1] for n in heavy),
          'one slot: the light ones done before the heavy ones, which waited')

    # Two slots: two at once, never three. The heavy ones held until two ran
    # at once
    trace.unlink()
    os.environ['CHECK_HEAVY_SLOTS'] = '2'
    os.environ['CHECKRUN_LIGHT_WAIT'] = ''
    os.environ['CHECKRUN_HEAVY_WAIT'] = 'heavies-together:2'
    rc = cr.main(['-j', '6'] + heavy + light)
    sp = spans(trace)
    check(rc == 0 and most_at_once(sp, heavy) == 2 and not gave_up(trace),
          f'two slots: two heavy checks at a time ({most_at_once(sp, heavy)}, gave up: {gave_up(trace)})')

    # Another run holds the only slot: the heavy ones wait for it, the light
    # ones do not, and the slot is taken once the other run is killed. Killed
    # once the light ones have all ended, and 1.5 s at least (the wait is said
    # on its line from 1 s), "kill other" in the trace as it is: the order of
    # the lines says the rest
    trace.unlink()
    trace.write_text('')
    os.environ['CHECK_HEAVY_SLOTS'] = '1'
    os.environ['CHECKRUN_LIGHT_WAIT'] = os.environ['CHECKRUN_HEAVY_WAIT'] = ''
    cr.SLOTS_DIR.mkdir(exist_ok=True)
    other = subprocess.Popen([sys.executable, '-c', HOLD, str(cr.SLOTS_DIR / 'slot-1'), '120'],
                             stdout=subprocess.PIPE, text=True)
    check(other.stdout.readline().strip() == 'held', 'the other run holds the slot')
    held = cr.Slots(1).take('mine')
    check(held is None, 'a slot another process holds is not taken')
    check(cr.Slots(1).holders() == ['the other run'], 'the slot says who holds it')

    def killer():
        soonest, until = time.monotonic() + 1.5, time.monotonic() + 30
        while time.monotonic() < until:
            ended = {n for k, n in events(trace) if k == 'end'}
            if {'light-1', 'light-2', 'light-fails'} <= ended and time.monotonic() >= soonest:
                break
            time.sleep(0.005)
        else:
            with open(trace, 'a') as f:
                f.write('gave-up killer\n')
        with open(trace, 'a') as f:
            f.write('kill other\n')
        other.kill()
    import threading
    threading.Thread(target=killer, daemon=True).start()
    import contextlib
    import io
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        rc = cr.main(['-j', '3', 'heavy-1', 'light-1', 'light-2', 'light-fails'])
    other.wait()
    said = [line for line in out.getvalue().splitlines() if ' heavy-1 ' in line]
    check(any('(waited ' in line for line in said), f'its line says how long it waited: {said}')
    check(any('waiting for a heavy slot' in line and 'the other run' in line for line in said),
          'and while it waits, for whom')
    sp = spans(trace)
    killed = at(trace, 'kill', 'other')
    check(rc == 1, 'a failing check still fails the run')
    check(killed is not None and sp['heavy-1'][0] > killed, 'the heavy one started after the other run ended')
    check(not gave_up(trace) and all(sp[n][1] < killed for n in ('light-1', 'light-2', 'light-fails')),
          f'the light ones did not wait for it (gave up: {gave_up(trace)})')
    times = cr.read_times(cr.TIMES)
    check({'heavy-1', 'light-6'} <= set(times), 'times.tsv keeps the checks a smaller run did not run')
    got = cr.Slots(1).take('mine')
    check(got not in (None, True), 'the slot is free again after the run')
    cr.Slots(1).give(got)
    check(cr.Slots(1).holders() == [], 'a slot let go says it is free')

    # A check that takes every slot ("#@ slots: all"), two slots: no other heavy check beside
    # it, the light ones beside it (it is held until all six have ended), the
    # other heavy ones two at once, as before. New to times.tsv, it is the
    # first to start
    trace.write_text('')
    os.environ['CHECK_HEAVY_SLOTS'] = '2'
    declare(cr, 'heavy-all', 'slots: all')
    os.environ['CHECKRUN_WAIT_heavy_all'] = f'lights-ended:{len(light)}'
    os.environ['CHECKRUN_HEAVY_WAIT'] = 'heavies-together:2'
    rc = cr.main(['-j', '6', 'heavy-all'] + heavy + light)
    sp = spans(trace)
    check(rc == 0 and len(sp) == 11 and not gave_up(trace),
          f'every slot: every check ran and passed ({len(sp)} of 11, gave up: {gave_up(trace)})')
    beside = [n for n in heavy if n in sp and sp[n][0] < sp['heavy-all'][1] and sp[n][1] > sp['heavy-all'][0]]
    check('heavy-all' in sp and not beside, f'every slot: no other heavy check beside it ({beside})')
    check('heavy-all' in sp and all(sp[n][1] < sp['heavy-all'][1] for n in light),
          'every slot: the light ones beside it')
    check(most_at_once(sp, heavy) == 2, f'every slot: the other heavy ones two at once ({most_at_once(sp, heavy)})')

    # Every slot or none: another run holds one of two. The check that takes
    # every slot holds neither while it waits, so a plain heavy one takes the
    # free one and runs (held until the light one has ended); the one that
    # takes every slot starts once the other run is killed
    trace.write_text('')
    os.environ['CHECKRUN_WAIT_heavy_all'] = ''
    os.environ['CHECKRUN_HEAVY_WAIT'] = 'lights-ended:1'
    other = subprocess.Popen([sys.executable, '-c', HOLD, str(cr.SLOTS_DIR / 'slot-1'), '120'],
                             stdout=subprocess.PIPE, text=True)
    check(other.stdout.readline().strip() == 'held', 'the other run holds one of the two slots')
    check(cr.Slots(2).take('mine', 2) is None, 'every slot: one held elsewhere, none taken')
    got = cr.Slots(2).take('mine')
    check(got not in (None, True), 'every slot: and the free one left free')
    cr.Slots(2).give(got)

    def killer2():
        until = time.monotonic() + 30
        while time.monotonic() < until and 'heavy-1' not in {n for k, n in events(trace) if k == 'end'}:
            time.sleep(0.005)
        with open(trace, 'a') as f:
            f.write('kill other\n')
        other.kill()
    threading.Thread(target=killer2, daemon=True).start()
    with contextlib.redirect_stdout(io.StringIO()):
        rc = cr.main(['-j', '3', 'heavy-all', 'heavy-1', 'light-1'])
    other.wait()
    sp = spans(trace)
    killed = at(trace, 'kill', 'other')
    check(rc == 0 and not gave_up(trace) and {'heavy-all', 'heavy-1', 'light-1'} <= set(sp),
          f'every slot or none: every check ran and passed (gave up: {gave_up(trace)})')
    check(killed is not None and 'heavy-all' in sp and sp['heavy-1'][1] < killed < sp['heavy-all'][0],
          'every slot or none: a plain heavy one ran in the free slot while it waited, and it started '
          'once the other run ended')
    os.environ.pop('CHECKRUN_WAIT_heavy_all', None)
    check(cr.Slots(2).holders() == [], 'every slot: let go, both say they are free')
    os.environ['CHECK_HEAVY_SLOTS'] = '1'

    # Planted: a folder anyone writes, a slot that is a link
    where = str(load().SLOTS_DIR)
    check(not where.startswith(('/tmp', '/private/tmp', '/var/tmp')),
          f'the slots are in the user\'s own cache, not a shared temp folder ({where})')
    open_dir = tmp / 'open'
    open_dir.mkdir()
    os.chmod(open_dir, 0o777)
    try:
        cr.Slots(1, open_dir).take('mine')
        check(False, 'a slots folder anyone writes is refused')
    except cr.Refused as e:
        check('mode' in str(e), f'a slots folder anyone writes is refused ({e})')
    cr.SLOTS_DIR = open_dir
    os.environ.pop('CHECKRUN_LIGHT_WAIT', None)
    os.environ.pop('CHECKRUN_HEAVY_WAIT', None)
    trace.write_text('')
    rc = cr.main(['-j', '2', 'heavy-1', 'light-1'])
    check(rc == 2 and spans(trace) == {}, f'and the run with it, nothing run ({rc})')
    linked = tmp / 'linked'
    linked.mkdir(mode=0o700)
    victim = tmp / 'victim.txt'
    victim.write_text('the user\'s own file\n')
    (linked / 'slot-1').symlink_to(victim)
    try:
        cr.Slots(1, linked).take('mine')
        check(False, 'a slot that is a link is refused')
    except cr.Refused as e:
        check(True, f'a slot that is a link is refused ({e})')
    check(victim.read_text() == 'the user\'s own file\n', 'the file the link points to is as it was')
    cr.SLOTS_DIR = linked
    trace.write_text('')
    rc = cr.main(['-j', '2', 'heavy-1', 'light-1'])
    sp = spans(trace)
    check(rc == 1 and 'heavy-1' not in sp and 'light-1' in sp,
          f'in a run, its check fails and is not run, the rest are ({rc}, {sorted(sp)})')
    check(victim.read_text() == 'the user\'s own file\n', 'and the file is still as it was')
    subprocess.call(['rm', '-rf', str(tmp)])


def declare(cr, name, *lines):
    """A stand-in check's own file, saying lines of itself"""
    cr.DECL_DIR.mkdir(parents=True, exist_ok=True)
    (cr.DECL_DIR / f'{name}.mk').write_text(f'CHECKS += {name}\n' + ''.join(f'#@ {l}\n' for l in lines))


def alive(pid):
    """A process that runs: not gone, and not one that ended and waits to be
    reaped (a zombie, which its new parent, init, reaps in its own time)"""
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    try:
        with open(f'/proc/{pid}/stat') as f:
            state = f.read().rsplit(')', 1)[1].split()[0]
    except OSError:
        r = subprocess.run(['ps', '-o', 'stat=', '-p', str(pid)], capture_output=True, text=True)
        state = r.stdout.strip()[:1]
    return state not in ('', 'Z', 'X')


def declarations(cr):
    """What a check says of itself, read and refused"""
    tmp = Path(scratch.folder('zyperos-checkrun-decl-'))
    old = cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE
    cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE = tmp / 'mk', tmp / 'logs', tmp / 'logs' / 'times.tsv', tmp / 'rec'
    try:
        declare(cr, 'heavy-a', 'slots: 2', 'limit: 30', 'handhelds')
        declare(cr, 'heavy-d', 'slots: 1 if CHECKRUN_TEST_FLAG')
        d = cr.declared('heavy-a')
        check(d == {'slots': '2', 'limit': '30', 'handhelds': True}, f'declarations: read ({d})')
        check(cr.slots_wanted(d, 3) == 2 and cr.slots_wanted(d, 1) == 1 and cr.slots_wanted({}, 3) == 0
              and cr.slots_wanted({'slots': 'all'}, 3) == 3, 'declarations: slots wanted, never more than there are')
        os.environ.pop('CHECKRUN_TEST_FLAG', None)
        check(cr.slots_wanted(cr.declared('heavy-d'), 2) == 0, 'declarations: "if FLAG" light without the flag')
        os.environ['CHECKRUN_TEST_FLAG'] = '1'
        check(cr.slots_wanted(cr.declared('heavy-d'), 2) == 1, 'declarations: and heavy with it')
        os.environ.pop('CHECKRUN_TEST_FLAG', None)
        for bad in ('slot: 1', 'slots: some', 'limit: soon', 'short', 'short: 3 s', 'handhelds: yes', 'headless: maybe',
                    'skips: windows', 'skips'):
            declare(cr, 'light-bad', bad)
            trace = tmp / 'trace'
            trace.write_text('')
            os.environ['CHECKRUN_TRACE'] = str(trace)
            cr.MAKE = [sys.executable, str(tmp / 'none.py')]
            import contextlib
            import io
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                rc = cr.main(['-j', '2', 'light-bad', 'light-1'])
            check(rc == 2 and 'light-bad.mk' in err.getvalue() and not (tmp / 'logs').exists(),
                  f'declarations: "#@ {bad}" stops the run before anything runs ({rc})')
        real = [f.stem for f in (ROOT / 'mk' / 'checks').glob('*.mk')]
        cr.DECL_DIR = ROOT / 'mk' / 'checks'
        wrong = [b for c in real for b in cr.declaration_problems(c, cr.declared(c))]
        check(not wrong and len(real) > 300, f'declarations: every real check\'s read ({len(real)}; {wrong[:3]})')
        heavy = {c for c in real if cr.slots_wanted(cr.declared(c), 2)}
        check({'check-i18n-shots', 'check-diatom', 'check-desk'} <= heavy
              and cr.slots_wanted(cr.declared('check-i18n-shots'), 2) == 2,
              f'declarations: the real heavy ones ({len(heavy)}), check-i18n-shots every slot')
    finally:
        cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE = old
        subprocess.call(['rm', '-rf', str(tmp)])


def limits_and_preflight(cr):
    """A hang stopped at its limit, with all it started; the limits; the
    record; the preflight; --declared; and every check headless"""
    import contextlib
    import io
    tmp = Path(scratch.folder('zyperos-checkrun-limit-'))
    stand_in = tmp / 'stand-in.py'
    stand_in.write_text(STAND_IN)
    trace = tmp / 'trace'
    old = (cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR, cr.GRACE, cr.QUIET,
           cr.HARD_FLOOR)
    cr.DECL_DIR, cr.LOGS, cr.TIMES = tmp / 'mk', tmp / 'logs', tmp / 'logs' / 'times.tsv'
    cr.RECORD_FILE, cr.SLOTS_DIR = tmp / 'record.tsv', tmp / 'slots'
    cr.MAKE = [sys.executable, str(stand_in)]
    cr.GRACE, cr.QUIET, cr.HARD_FLOOR = 1.0, 2.0, 6.0
    os.environ['CHECKRUN_TRACE'] = str(trace)
    os.environ.pop('CHECKRUN_LIGHT_WAIT', None)
    os.environ.pop('CHECKRUN_HEAVY_WAIT', None)
    try:
        # The hang: 2 s its limit. Its own pid, its child's and its
        # grandchild's (in a session of its own) are in the trace
        declare(cr, 'hang-1', 'limit: 2')
        trace.write_text('')
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = cr.main(['-j', '3', 'hang-1', 'light-1', 'light-2'])
        said = out.getvalue()
        line = [l for l in said.splitlines() if l.startswith('FAIL hang-1')]
        check(rc == 1 and line and re.search(r'timed out after \d+ s, nothing written for \d+ s past its limit', line[0])
              and '(usual none yet' in line[0],
              f'a hang: stopped at its limit, silent, and failed, said on its line ({line})')
        # As the runner called it a hang, not as the run ended: between the
        # two it calls ps, whose time is the computer's load
        after = int(re.search(r'timed out after (\d+) s', line[0]).group(1)) if line else 0
        check(2 + cr.QUIET - 1 <= after < 2 + cr.QUIET + cr.GRACE + 10,
              f'a hang: called one soon after its limit ({after} s)')
        pids = [l.split()[1:] for l in trace.read_text().splitlines() if l.startswith('pids ')]
        pids = [int(p) for p in pids[0]] if pids else []
        check(len(pids) == 3 and not any(alive(p) for p in pids),
              f'a hang: it, its child and its grandchild in a session of its own all ended ({pids})')
        log = (tmp / 'logs' / 'hang-1.log').read_text()
        check('the hang began' in log and 'hang-1 timed out after' in log and 'its limit is 2 s' in log,
              'a hang: its log keeps what it wrote, and says it was stopped and why')
        rows = log.split('check-run: what it was doing as it was stopped:')[-1]
        check(all(str(q) in rows for q in pids) and 'pid ppid stat wchan' in rows,
              'a hang: what each of its processes was doing written to its log before it was stopped')
        check('Fatal Python error: Aborted' in log and ('time.sleep' in log or 'in <module>' in log),
              'a hang: its Python process\'s stack written out (PYTHONFAULTHANDLER) as it was aborted')
        sp = spans(trace)
        check({'light-1', 'light-2'} <= {n for k, n in events(trace) if k == 'end'} and 'hang-1' in sp,
              'a hang: the rest of the run went on and passed')
        check('hang-1' in said.split('failures, each with its log:')[-1] and str(tmp / 'logs' / 'hang-1.log') in said,
              'a hang: named at the end with its log')
        times = cr.read_times(cr.TIMES)
        rec = cr.read_record(cr.RECORD_FILE)
        check('hang-1' not in times and 'hang-1' not in rec and {'light-1', 'light-2'} <= set(rec),
              'a hang: no time kept for it; the passing ones in the record')

        # Slow but going on: past its 1 s limit, a line every 0.2 s, done
        # at 3 s, passes; one that writes for ever is stopped at its hard
        # limit (6 s here)
        declare(cr, 'chatty-1', 'limit: 1')
        declare(cr, 'chatter-1', 'limit: 1')
        trace.write_text('')
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = cr.main(['-j', '2', 'chatty-1', 'chatter-1'])
        said = out.getvalue()
        check('ok   chatty-1' in said, 'slow but writing: past its limit and not stopped, it passes')
        line = [l for l in said.splitlines() if l.startswith('FAIL chatter-1')]
        check(rc == 1 and line and 'past its hard limit, 6 s' in line[0],
              f'writing for ever: stopped at its hard limit ({line})')

        # The longest silences, said at the end: a check that writes nothing
        # is one the time limits may take for a hang. Wherever the silence
        # is, its start and its end too; one that writes as it goes has none
        trace.write_text('')
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = cr.main(['-j', '6', 'mute-first', 'mute-middle', 'mute-last', 'chatty-1', 'light-1', 'light-2'])
        said = out.getvalue()
        line = [l for l in said.splitlines() if l.startswith('longest with nothing written: ')]
        still = {n: float(s) for n, s in re.findall(r'(\S+) ([\d.]+) s', line[0].split(': ', 1)[1])} if line else {}
        check(rc == 0 and len(line) == 1 and set(list(still)[:3]) == {'mute-first', 'mute-middle', 'mute-last'}
              and all(3 <= still[m] <= 8 for m in ('mute-first', 'mute-middle', 'mute-last')),
              f'silences: a check that writes nothing for 4 s, at its start, in its middle or at its end ({line})')
        check(len(still) == 5 and still.get('chatty-1', 0) < 3,
              f'silences: the five longest, one that writes as it goes far down ({still})')

        # The quiet lane: after every other check has ended, one at a time
        declare(cr, 'quiet-1', 'quiet')
        declare(cr, 'quiet-2', 'quiet')
        declare(cr, 'heavy-q', 'slots: 1')
        trace.write_text('')
        cr.SLOTS_DIR.mkdir(exist_ok=True)
        os.environ['CHECK_HEAVY_SLOTS'] = '2'
        with contextlib.redirect_stdout(io.StringIO()):
            rc = cr.main(['-j', '6', 'quiet-1', 'light-1', 'quiet-2', 'light-2', 'heavy-q', 'light-3'])
        sp = spans(trace)
        rest = ['light-1', 'light-2', 'light-3', 'heavy-q']
        check(rc == 0 and set(sp) == set(rest) | {'quiet-1', 'quiet-2'},
              f'the quiet lane: every check ran and passed ({sorted(sp)})')
        check(all(sp[q][0] > max(sp[r][1] for r in rest) for q in ('quiet-1', 'quiet-2')),
              'the quiet lane: its checks start once every other check has ended')
        check(most_at_once(sp, ['quiet-1', 'quiet-2']) == 1, 'the quiet lane: one at a time')

        # The limits
        t = cr.Times({'a': [10.0, 50.0, 30.0]}, {'b': 70.0}, {'c': 400.0, 'a': 999.0}, False)
        check(t.limit('a', {}) == 150.0 and t.usual('a') == 30.0, 'limits: three times the longest on record, '
              'the usual one its middle; CI\'s table not used off CI')
        check(t.limit('b', {}) == 210.0 and t.limit('z', {}) == cr.NEW_LIMIT and t.limit('a', {'limit': '7'}) == 7.0,
              'limits: from the last run, one for a check no run has timed, and its own "#@ limit"')
        check(cr.Times({'f': [1.0]}, {}, {}, False).limit('f', {}) == cr.LIMIT_FLOOR, 'limits: never under the floor')
        check(cr.Times({}, {}, {'c': 400.0}, True).limit('c', {}) == 1200.0, 'limits: on CI, CI\'s table')
        for k in range(7):
            cr.add_to_record(cr.RECORD_FILE, {'light-1': float(k)})
        check(cr.read_record(cr.RECORD_FILE)['light-1'] == [6.0, 5.0, 4.0, 3.0, 2.0],
              'the record: the last five, the newest first')

        # A run of a part of a check's work, its flag set, is no time of it
        cr.RECORD_FILE.write_text('light-1\t400\nlight-hh\t400\n')
        cr.TIMES.unlink(missing_ok=True)
        declare(cr, 'light-1', 'short: ONLY_A_PART')
        for flag in ('1', ''):
            os.environ['ONLY_A_PART'] = flag
            with contextlib.redirect_stdout(io.StringIO()):
                rc = cr.main(['light-1', 'light-hh'])
            got = {c: len(v) for c, v in cr.read_record(cr.RECORD_FILE).items()}
            last = set(cr.read_times(cr.TIMES))
            check(rc == 0 and got == ({'light-1': 1, 'light-hh': 2} if flag else {'light-1': 2, 'light-hh': 3})
                  and ('light-1' in last) == (not flag),
                  f'the record: {"a part of a check is not its time" if flag else "the whole of it is"} ({got}, {sorted(last)})')

        # The flag is that check's alone, from the environment and from make's
        # command line; make's other words stay
        make, cr.MAKE = cr.MAKE, [sys.executable, '-c', 'import os; print("flag", os.environ.get("ONLY_A_PART"), '
                                  '"make", os.environ.get("MAKEFLAGS"))']
        had = os.environ.get('MAKEFLAGS')
        os.environ.update(ONLY_A_PART='1', MAKEFLAGS='k -- X_ONLY_A_PART=3 ONLY_A_PART=a\\ b J=2')
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                rc = cr.main(['light-1', 'light-hh'])
        finally:
            cr.MAKE = make
            os.environ.pop('MAKEFLAGS')
            if had is not None:
                os.environ['MAKEFLAGS'] = had
        got = [(tmp / f'logs/{c}.log').read_text().strip() for c in ('light-1', 'light-hh')]
        check(rc == 0 and got == ['flag 1 make k -- X_ONLY_A_PART=3 ONLY_A_PART=a\\ b J=2',
                                  'flag None make k -- X_ONLY_A_PART=3 J=2'],
              f'"#@ short": its flag given to that check alone ({got})')
        os.environ.pop('ONLY_A_PART')
        (cr.DECL_DIR / 'light-1.mk').unlink()

        # The preflight: slow-1 usually 300 s, light-1 1 s, fast-fails 0.5 s,
        # new-1 never timed
        cr.RECORD_FILE.write_text('slow-1\t300\nlight-1\t1\nfast-fails\t0.5\n')
        trace.write_text('')
        out = io.StringIO()
        t0 = time.monotonic()
        with contextlib.redirect_stdout(out):
            rc = cr.main(['--preflight', '60', 'slow-1', 'light-1', 'fast-fails', 'new-1'])
        ran = {n for k, n in events(trace) if k == 'start'}
        check(ran == {'light-1', 'fast-fails', 'new-1'}, f'preflight: the quick ones and the new one, not the slow one ({sorted(ran)})')
        said = out.getvalue()
        check(rc == 1 and 'FAIL fast-fails' in said and str(tmp / 'logs' / 'fast-fails.log') in said
              and '1 preflight failures, each with its log:' in said,
              f'preflight: a planted fast failure found and named with its log, in {time.monotonic() - t0:.1f} s')
        lines = said.splitlines()
        at_ = next(i for i, l in enumerate(lines) if l.startswith('FAIL fast-fails'))
        check(lines[at_ + 1].startswith('     fast-fails: ') and lines[at_ + 1].split(': ', 1)[1] and
              not any(l.startswith('     light-1') for l in lines),
              f'a failure\'s reason under its line, as it comes ({lines[at_ + 1]!r})')
        for text, want in (('ok   a\nFAIL b: no\nFAIL c\nmake: *** [x] Error 1\n', 'FAIL b: no'),
                           ('x.c:3: error: y\nmake[1]: *** [x] Error 1\n', 'x.c:3: error: y'),
                           ('make: *** [x] Error 1\n', ''), (None, '')):
            log = cr.LOGS / 'said-1.log'
            log.unlink(missing_ok=True) if text is None else log.write_text(text)
            check(cr.first_said('said-1') == want, f'a failure\'s reason: {want!r} ({cr.first_said("said-1")!r})')
        check('left to make check: slow-1' in said, 'preflight: says what it leaves to make check')

        # The checks the change touches, however long: the slow one in when
        # the list (PREFLIGHT_CHECKS, as the Linux half gets the Mac half's)
        # names it, and written where --say-touched asks
        cr.RECORD_FILE.write_text('slow-1\t300\nslow-2\t300\nlight-1\t1\n')
        trace.write_text('')
        os.environ['PREFLIGHT_CHECKS'] = 'slow-2 not-in-the-list'
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                rc = cr.main(['--preflight', '60', '--say-touched', str(tmp / 'touched.txt'),
                              'slow-1', 'slow-2', 'light-1'])
        finally:
            os.environ.pop('PREFLIGHT_CHECKS', None)
        ran = {n for k, n in events(trace) if k == 'start'}
        check(rc == 0 and ran == {'light-1', 'slow-2'},
              f'preflight: a slow check the change touches is in, the others left ({sorted(ran)})')
        check((tmp / 'touched.txt').read_text().split() == ['slow-2'], 'preflight: the touched ones written out')

        # What the change touches, from make's own database: a check's tool,
        # a source its tool builds from its parts, a rule of the Makefile
        sys.path.insert(0, str(ROOT / 'tools'))
        import checkdeps
        db = checkdeps.rules()
        every = checkdeps.all_checks()
        got = checkdeps.touched(every, ['tools/' + 'usbhang-check.c'], db)   # in parts: not a file this check names
        check(got == ['check-usbhang'],
              f'touched: a check\'s own C file, that check alone ({got})')
        t = checkdeps.touched(every, ['src/' + 'flacdec.c'], db)
        check('check-flacdec' in t and 'check-i18n-shots' in t and 'check-checkrun' not in t,
              'touched: a source of the launcher, the checks that build it or run the launcher, not the others')
        check(checkdeps.touched(every, [], db, {'build-native/usbhang-check'}) == ['check-usbhang'],
              'touched: a changed rule, the check that goes through it')

        # --declared: only the checks that say it
        declare(cr, 'light-hh', 'handhelds')
        trace.write_text('')
        with contextlib.redirect_stdout(io.StringIO()):
            rc = cr.main(['--declared', 'handhelds', 'light-1', 'light-hh', 'hang-1'])
        ran = {n for k, n in events(trace) if k == 'start'}
        check(rc == 0 and ran == {'light-hh'}, f'--declared handhelds: that check alone ({sorted(ran)})')

        # Headless: whatever the run's own environment says, each check has
        # the dummy driver, but one that says it is not headless;
        # ZYPEROS_HEADLESS and SDL_RENDER_DRIVER as the run had them
        declare(cr, 'light-window', 'headless: no')
        envs = Path(str(trace) + '.env')
        saved = {k: os.environ.get(k) for k in ('SDL_VIDEODRIVER', 'SDL_RENDER_DRIVER', 'ZYPEROS_HEADLESS')}
        os.environ.update(SDL_VIDEODRIVER='cocoa')
        os.environ.pop('SDL_RENDER_DRIVER', None)
        os.environ.pop('ZYPEROS_HEADLESS', None)
        envs.write_text('')
        trace.write_text('')
        with contextlib.redirect_stdout(io.StringIO()):
            rc = cr.main(['light-1'])
        unset = {l.split()[0]: l.split()[1:] for l in envs.read_text().splitlines()}
        os.environ.update(ZYPEROS_HEADLESS='1', SDL_RENDER_DRIVER='software')
        envs.write_text('')
        trace.write_text('')
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                rc = cr.main(['light-1', 'light-2', 'light-window'])
        finally:
            for k, v in saved.items():
                if v is None:
                    os.environ.pop(k, None)
                else:
                    os.environ[k] = v
        got = {l.split()[0]: l.split()[1:] for l in envs.read_text().splitlines()}
        check(rc == 0 and got.get('light-1') == ['1', 'dummy', 'software', '1'] and got.get('light-2') == got.get('light-1'),
              f'headless: every check\'s environment has the dummy driver and Python unbuffered, the rest as the run had them '
              f'({got.get("light-1")})')
        check(unset.get('light-1') == ['-', 'dummy', '-', '1'],
              f'headless: ZYPEROS_HEADLESS and SDL_RENDER_DRIVER not set when the run had not ({unset.get("light-1")})')
        check(got.get('light-window') == ['1', '-', 'software', '1'],
              f'headless: but one that says it is not ({got.get("light-window")})')
    finally:
        (cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR, cr.GRACE, cr.QUIET,
         cr.HARD_FLOOR) = old
        subprocess.call(['rm', '-rf', str(tmp)])


# A small job as it is seen from outside: its place is a folder with its pid,
# and it goes once something says "on"; "small-gone" in the trace, as a check's
# line. A second word: it stays whatever is said.
SMALL = r'''
import glob, os, shutil, sys, time
place, timing, trace, stays = sys.argv[1], sys.argv[2], sys.argv[3], len(sys.argv) > 4
os.makedirs(place)
with open(place + '/what', 'w') as f:
    f.write('python3 look.py\n')
with open(place + '/pid', 'w') as f:
    f.write('%d\n' % os.getpid())
print('placed', flush=True)
until = time.monotonic() + 60
while time.monotonic() < until and (stays or not any(
        open(f).read().splitlines()[1] == 'on' for f in glob.glob(timing + '/[0-9]*'))):
    time.sleep(0.02)
time.sleep(0.5)
with open(trace, 'a') as f:
    f.write('end small-gone\n')
shutil.rmtree(place)
'''

# Another run's word written and taken back, and when it says a pid began
OTHER = '''
import sys
sys.path.insert(0, sys.argv[1])
import calm
said = calm.Calm('another run')
said.off()
said.end()
print(calm.born(int(sys.argv[2])))
'''

# A run of its own to stop or kill, or one in a stand-in container
RUN = r'''
import importlib.util, sys
from pathlib import Path
spec = importlib.util.spec_from_file_location('check_run', sys.argv[1])
cr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cr)
tmp = Path(sys.argv[2])
cr.DECL_DIR, cr.LOGS, cr.TIMES = tmp / 'mk', tmp / 'logs-run', tmp / 'logs-run' / 'times.tsv'
cr.RECORD_FILE, cr.SLOTS_DIR = tmp / 'record.tsv', tmp / 'slots'
cr.MAKE = [sys.executable, str(tmp / 'stand-in.py')]
sys.exit(cr.main(['-j', '3'] + sys.argv[3:]))
'''


# One of many that wait for a place: under the lock for as long as a look
# takes, and in its line again at once
LOOKS = '''
import fcntl, sys, time
while True:
    with open(sys.argv[1], 'a') as f:
        fcntl.flock(f, fcntl.LOCK_EX)
        f.write('a look' + chr(10))
        f.flush()
        time.sleep(0.05)
'''


# One that has the lock and has looked: "on" comes, and then it takes its place
TAKES = '''
import fcntl, glob, os, sys, time
place, timing = sys.argv[1:]
with open(place + '.guard', 'a') as f:
    fcntl.flock(f, fcntl.LOCK_EX)
    print('looked', flush=True)
    while not any(open(w).read().splitlines()[1:2] == ['on'] for w in glob.glob(timing + '/[0-9]*')):
        time.sleep(0.02)
    time.sleep(0.5)
    os.mkdir(place)
    for name, word in (('what', 'python3 late.py'), ('pid', str(os.getpid()))):
        with open(place + '/' + name, 'w') as g:
            g.write(word + chr(10))
time.sleep(60)
'''


def calm_said(cr):
    """When the lane runs, said to others' small jobs (tools/calm.py)"""
    calm = cr.calm
    tmp = Path(scratch.folder('zyperos-checkrun-said-'))
    (tmp / 'stand-in.py').write_text(STAND_IN)
    trace, timing, light = tmp / 'trace', tmp / 'timing', str(tmp / 'light.lock')
    old = (cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR, calm.DIR, calm.LIGHT, calm.LEAD)
    cr.DECL_DIR, cr.LOGS, cr.TIMES = tmp / 'mk', tmp / 'logs', tmp / 'logs' / 'times.tsv'
    cr.RECORD_FILE, cr.SLOTS_DIR = tmp / 'record.tsv', tmp / 'slots'
    cr.MAKE = [sys.executable, str(tmp / 'stand-in.py')]
    calm.DIR, calm.LIGHT, calm.LEAD = timing, light, 30.0
    env = dict(os.environ, CHECKRUN_TRACE=str(trace), CHECK_TIMING_DIR=str(timing), CHECK_LIGHT_LOCK=light)
    os.environ['CHECKRUN_TRACE'] = str(trace)
    for c in ('quiet-1', 'quiet-2', 'hang-quiet'):
        declare(cr, c, 'quiet')
    kids = []

    def small(*more):
        p = subprocess.Popen([sys.executable, '-c', SMALL, light, str(timing), str(trace), *more],
                             stdout=subprocess.PIPE, text=True)
        kids.append(p)
        p.stdout.readline()
        return p

    def said_now():
        """Each file's word, its pid alive or not"""
        return {f.name: f.read_text().splitlines()[1] for f in timing.glob('[0-9]*')} if timing.is_dir() else {}

    def ran(ok, seconds=30):
        end = time.monotonic() + seconds
        while not ok() and time.monotonic() < end:
            time.sleep(0.02)
        return ok()

    try:
        # What each check sees said, as it starts
        words = {}
        popen = subprocess.Popen

        def seen(cmd, *a, **kw):
            if cmd[:len(cr.MAKE)] == cr.MAKE:
                words[cmd[-1]] = list(said_now().values())
            return popen(cmd, *a, **kw)
        trace.write_text('')
        job = small()
        cr.subprocess.Popen = seen
        try:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                rc = cr.main(['-j', '4', 'quiet-1', 'light-1', 'quiet-2', 'light-2'])
        finally:
            cr.subprocess.Popen = popen
        job.wait(timeout=30)
        gone, sp = at(trace, 'end', 'small-gone'), spans(trace)
        check(rc == 0 and words == {'light-1': ['off'], 'light-2': ['off'], 'quiet-1': ['on'], 'quiet-2': ['on']},
              f'said: "off" while the rest runs, "on" as each check of the lane starts ({words})')
        check(gone is not None and all(sp[c][0] > gone for c in ('quiet-1', 'quiet-2')) and
              'all the same' not in out.getvalue(), f'the lane starts once the small job has gone ({events(trace)})')
        check(not said_now(), f'nothing said once the run has ended ({said_now()})')

        # Two runs that differ in time zone and language know each other
        said, tz = calm.Calm('a test'), {k: os.environ.get(k) for k in ('TZ', 'LANG', 'LC_ALL')}
        said.off()
        try:
            words = []
            for zone in ('UTC', 'Asia/Tokyo'):
                os.environ.update(TZ=zone, LANG='de_DE.UTF-8', LC_ALL='de_DE.UTF-8')
                r = popen([sys.executable, '-c', OTHER, str(ROOT / 'tools'), str(os.getpid())], env=dict(
                    os.environ, CHECK_TIMING_DIR=str(timing)), stdout=subprocess.PIPE, text=True)
                words.append((r.communicate()[0].strip(), list(said_now())))
        finally:
            for k, v in tz.items():
                os.environ.pop(k, None) if v is None else os.environ.update({k: v})
        check(words == [(calm.born(os.getpid()), [str(os.getpid())])] * 2,
              f'a run in another time zone and language: the same start for a pid, this one\'s file left ({words})')
        said.end()

        # No job: no pause at all. One that stays, or a place whose owner
        # died: not waited for longer than LEAD, or at all
        naps, sleep = [], calm.time.sleep
        said = calm.Calm('a test')
        calm.time.sleep = naps.append
        try:
            why = said.on()
            Path(light).mkdir()
            dead = popen([sys.executable, '-c', ''])
            dead.wait()
            (Path(light) / 'pid').write_text(f'{dead.pid}\n')
            said.off()
            why = why or said.on()
            (Path(light) / 'pid').write_text(f'{os.getpid()}\n')
            (Path(light) / 'born').write_text('Thu Jan  1 00:00:00 1970\n')
            said.off()
            why = why or said.on()
        finally:
            calm.time.sleep = sleep
            said.end()
        check(why == '' and not naps, f'no small job, a dead one, or its number given again: no pause ({naps}, {why!r})')
        subprocess.call(['rm', '-rf', light])

        # Many that wait for a place: the lock they look under goes from hand
        # to hand and is never free, and nobody has a place
        looks = [popen([sys.executable, '-c', LOOKS, light + '.guard']) for _ in range(4)]
        kids.extend(looks)
        there = ran(lambda: Path(light + '.guard').is_file() and Path(light + '.guard').stat().st_size > 40)
        free = 0
        for _ in range(20):
            with open(light + '.guard') as f, contextlib.suppress(BlockingIOError):
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                free += 1
            time.sleep(0.02)
        calm.LEAD = 3.0
        said = calm.Calm('a test')
        why = said.on()
        said.end()
        check(there and free < 10 and why == '',
              f'four that look for a place, none in one: its turn comes, nobody is named ({free} of 20 free, {why!r})')
        # With the same four there, a real job in a place: waited for until it
        # has gone, and named when it stays
        trace.write_text('')
        job = small()
        why = said.on()
        gone = at(trace, 'end', 'small-gone')
        said.end()
        job.wait(timeout=30)
        check(why == '' and gone is not None and not Path(light).exists(),
              f'the four and a job that goes: waited for ({gone}, {why!r})')
        job = small('stays')
        why = said.on()
        said.end()
        check(why == f'a small job kept its place beside it: python3 look.py (pid {job.pid})',
              f'the four and a job that stays: named ({why!r})')
        job.kill()
        job.wait()
        subprocess.call(['rm', '-rf', light])
        # One of them stops while it has the lock: no turn, and that is said
        turn, calm.TURN = calm.TURN, 0.5
        for p in looks:
            p.kill()
            p.wait()
        with open(light + '.guard') as f:
            fcntl.flock(f, fcntl.LOCK_EX)
            why = said.on()
            said.end()
        calm.TURN = turn
        check(why == f'a small job kept its place beside it: whoever holds {light}.guard',
              f'one that never lets go of that lock: said ({why!r})')
        # One that looked just before the "on" was said: it takes its place
        # under the lock after it, and is not missed
        calm.LEAD = 0.5
        job = popen([sys.executable, '-c', TAKES, light, str(timing)], stdout=subprocess.PIPE, text=True)
        kids.append(job)
        job.stdout.readline()
        why = said.on()
        said.end()
        check(why == f'a small job kept its place beside it: python3 late.py (pid {job.pid})',
              f'a job that takes its place just after the word: named ({why!r})')
        job.kill()
        job.wait()
        subprocess.call(['rm', '-rf', light])
        Path(light + '.guard').unlink()
        trace.write_text('')
        job = small('stays')
        def lane():
            trace.write_text('')
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                rc = cr.main(['-j', '2', 'quiet-1', 'light-1', 'quiet-2'])
            return rc, out.getvalue(), err.getvalue(), set(spans(trace)) == {'quiet-1', 'light-1', 'quiet-2'}
        rc, out, err, all_ran = lane()
        named = f'a small job kept its place beside it: python3 look.py (pid {job.pid})'
        bad = re.findall(r'^FAIL (\S+) .*\((a small job .*)\)$', out, re.M)
        check(rc == 1 and all_ran and bad in ([('quiet-1', named)], [('quiet-2', named)]) and
              '\nran: 3 of 3 checks\n' in out and named in (tmp / f'logs/{bad[0][0]}.log').read_text(),
              f'a small job that stays: the check runs beside it and fails, the job named ({rc}, {out[-400:]})')
        make, cr.MAKE = cr.MAKE, [sys.executable, '-c', 'raise SystemExit("FAIL: 3 is not 4")']
        try:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                cr.main(['-j', '1', 'quiet-1'])
        finally:
            cr.MAKE = make
        check(f'({named}; and it failed of itself)\n' in out.getvalue(),
              f'a small job that stays beside a check that fails: both said ({out.getvalue()[:200]!r})')
        job.kill()
        job.wait()
        subprocess.call(['rm', '-rf', light])

        # What the system refuses is said, and no check goes without its run
        def refused(what, *words):
            rc, out, err, all_ran = lane()
            check(rc == 0 and all_ran and '\nran: 3 of 3 checks\n' in out and all(w in err for w in words),
                  f'{what}: said, and every check runs ({rc}, {err[:200]!r})')
        timing.mkdir(exist_ok=True)
        timing.chmod(0o555)
        try:
            refused('a folder that cannot be written', 'Permission denied')
        finally:
            timing.chmod(0o755)
        calm.DIR = tmp / 'a-file'
        calm.DIR.write_text('')
        try:
            refused('a file where the folder should be', 'calm: passed over')
        finally:
            calm.DIR = timing

        def no_ps(*a, **kw):
            raise BlockingIOError(35, 'Resource temporarily unavailable')
        run, calm.subprocess = calm.subprocess, type('no_ps', (), {'run': no_ps, 'PIPE': -1, 'DEVNULL': -3})
        try:
            refused('no process for ps', 'temporarily unavailable')
        finally:
            calm.subprocess = run
        said = calm.Calm('a train')
        for what, of in (('mkdtemp', calm.tempfile), ('chmod', calm.Path)):
            was = getattr(of, what)
            setattr(of, what, no_ps)
            try:
                with contextlib.redirect_stderr(io.StringIO()), said.in_box(ROOT) as args:
                    during = said_now()
            finally:
                setattr(of, what, was)
            check(args == [] and during == {str(os.getpid()): 'on'} and said_now() == {str(os.getpid()): 'off'},
                  f'no folder to share with a container ({what}): "on" for all of it ({args}, {during})')
        said.end()

        # In a container, the job that stays is named through the folder
        job = small('stays')
        calm.LEAD = 5.0         # inside waits twice that: this one's looks take their time too
        with said.in_box(ROOT) as args:
            os.environ['CHECK_TIMING_BOX'] = args[args.index('-v') + 1].rpartition(':')[0]
            mine = tmp / 'not-the-boxs'
            mine.write_text('as it was')
            (Path(os.environ['CHECK_TIMING_BOX']) / 'answer').symlink_to(mine)
            try:
                why = calm.Calm('in the container').on()
            finally:
                del os.environ['CHECK_TIMING_BOX']
        with contextlib.redirect_stderr(io.StringIO()) as err, said.in_box(scratch.folder('zyperos-checkrun-bare-')):
            pass
        check(f'the container measures time, and {why}' in err.getvalue(),
              f'in a container whose runner cannot ask: that job is said ({err.getvalue()!r})')
        said.end()
        check(why == f'a small job kept its place beside it: python3 look.py (pid {job.pid})',
              f'in a container: the job that stays named there too ({why})')
        check(mine.read_text() == 'as it was', 'in a container: a link left in the box is not written through')
        job.kill()
        job.wait()
        subprocess.call(['rm', '-rf', light])
        calm.LEAD = 30.0

        # A run stopped, and one killed, in its lane
        for how, sig in (('stopped', signal.SIGTERM), ('killed', signal.SIGKILL)):
            trace.write_text('')
            p = popen([sys.executable, '-c', RUN, str(ROOT / 'tools/check-run.py'), str(tmp), 'light-1', 'hang-quiet'],
                      env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            kids.append(p)
            check(ran(lambda: any(l.startswith('pids ') and l.endswith('\n') for l in
                                  trace.read_text().splitlines(True))) and said_now() == {str(p.pid): 'on'},
                  f'a run to be {how}: in its lane, and said ({said_now()})')
            p.send_signal(sig)
            p.wait(timeout=30)
            if how == 'killed':
                for q in [l for l in trace.read_text().splitlines() if l.startswith('pids ')][0].split()[1:]:
                    with contextlib.suppress(ProcessLookupError):
                        os.kill(int(q), signal.SIGKILL)
                left = said_now()
                said = calm.Calm('the next run')
                said.off()
                check(list(left) == [str(p.pid)] and not alive(p.pid) and list(said_now()) == [str(os.getpid())],
                      f'a run killed: its file names a process that is gone, and the next run takes it away ({left})')
                said.end()
            else:
                check(not said_now(), f'a run stopped: nothing left ({said_now()})')

        # In a container: asked through the shared folder, said outside
        trace.write_text('')
        job = small()
        said = calm.Calm('a train')
        with said.in_box(ROOT) as args:
            box = args[args.index('-v') + 1].rpartition(':')[0]
            before = said_now()
            p = popen([sys.executable, '-c', RUN, str(ROOT / 'tools/check-run.py'), str(tmp), 'light-1', 'quiet-1'],
                      env=dict(env, CHECK_TIMING_BOX=box, CHECK_TIMING_DIR=str(tmp / 'inside')),
                      stdout=subprocess.DEVNULL)
            kids.append(p)
            rc = p.wait(timeout=60)
            after = ran(lambda: list(said_now().values()) == ['off'])
        said.end()
        gone, sp = at(trace, 'end', 'small-gone'), spans(trace)
        check(rc == 0 and before == {str(os.getpid()): 'off'} and gone is not None and sp['quiet-1'][0] > gone
              and after and not (tmp / 'inside').exists(),
              f'in a container: its lane said outside, waited for, and "off" again after it ({events(trace)})')
        check(not Path(box).exists() and not said_now(), 'in a container: the shared folder and the word gone')
    finally:
        for p in kids:
            if p.poll() is None:
                p.kill()
                p.wait()
        (cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR, calm.DIR, calm.LIGHT, calm.LEAD) = old
        subprocess.call(['rm', '-rf', str(tmp)])


def skips_said(cr):
    """A preflight tells whose check skips where its file does not say it may"""
    tmp = Path(scratch.folder('zyperos-checkrun-may-skip-'))
    old = cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR
    cr.DECL_DIR, cr.LOGS, cr.TIMES = tmp / 'mk', tmp / 'logs', tmp / 'logs' / 'times.tsv'
    cr.RECORD_FILE, cr.SLOTS_DIR, cr.MAKE = tmp / 'rec', tmp / 'slots', [sys.executable, '-c', 'print("skipped: no SDL2")']
    here, there = ('mac', 'linux') if sys.platform == 'darwin' else ('linux', 'mac')
    try:
        declare(cr, 'says-so', 'skips: ' + here)
        declare(cr, 'says-both', 'skips: mac linux')
        declare(cr, 'says-other', 'skips: ' + there)
        declare(cr, 'says-none', 'handhelds')
        for args, want in ((['--preflight', '60'], ['says-other', 'says-none']), ([], [])):
            with contextlib.redirect_stdout(io.StringIO()) as out:
                rc = cr.main(['-j', '2'] + args + ['says-so', 'says-both', 'says-other', 'says-none'])
            got = re.findall(r'^     (\S+): mk/checks/\S+ does not say "#@ skips: ' + here + '": a merge train will fail',
                             out.getvalue(), re.M)
            check(rc == 0 and got == want, f'skips: {"a preflight" if args else "a make check"} tells of {want} ({rc}, {got})')
    finally:
        cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR = old
        subprocess.call(['rm', '-rf', str(tmp)])


def verdicts(cr):
    """No check without a verdict: each way to lose one, planted"""
    import contextlib
    import io
    tmp = Path(scratch.folder('zyperos-checkrun-verdict-'))
    (tmp / 'stand-in.py').write_text(STAND_IN)
    trace = tmp / 'trace'
    old = (cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR)
    cr.DECL_DIR, cr.LOGS, cr.TIMES = tmp / 'mk', tmp / 'logs', tmp / 'logs' / 'times.tsv'
    cr.RECORD_FILE, cr.SLOTS_DIR = tmp / 'record.tsv', tmp / 'slots'
    cr.MAKE = [sys.executable, str(tmp / 'stand-in.py')]
    os.environ['CHECKRUN_TRACE'] = str(trace)
    for c in ('quiet-1', 'quiet-2'):
        declare(cr, c, 'quiet')
    popen, watch, take = cr.subprocess.Popen, cr.watch, cr.Slots.take

    def run(*checks):
        """Its exit status, what it said, and the checks that began"""
        trace.write_text('')
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            rc = cr.main(['-j', '2', *checks])
        return rc, out.getvalue(), {n for k, n in events(trace) if k == 'start'}

    lost = {'light-2'}

    def no_process(cmd, *a, **kw):
        if cmd[-1] in lost:
            raise BlockingIOError(35, 'Resource temporarily unavailable')
        return popen(cmd, *a, **kw)

    def no_thread(p, *a):
        if p.args[-1] == 'light-2':
            sys.exit()
        return watch(p, *a)

    def no_slot(self, check, n):
        if check == 'heavy-1':
            raise RuntimeError('planted')
        return take(self, check, n)

    try:
        rc, said, ran = run('light-1', 'quiet-1')
        check(rc == 0 and '\nran: 2 of 2 checks\n' in said, 'verdicts: a run says how many ran of how many')

        full = r'[\d.]+ of \d+ GB free(?:, [\d.]+ GB compressed)?, [\d.]+ of [\d.]+ GB of swap used, load \d+'
        kept = cr.watch
        cr.watch = lambda p, *a: (1, None, None) if kept(p, *a) and p.args[-1] == 'light-2' else (0, None, None)
        rc, said, ran = run('light-1', 'light-2')
        check(rc == 1 and re.search(r'^FAIL light-2 .*\n     light-2: the computer as it began: ' + full +
                                    '; as it ended: ' + full + '$', said, re.M) and 'light-1: the computer' not in said,
              f'verdicts: a failed check: how full the computer was under its line, none for one that passed '
              f'({[l for l in said.splitlines() if "the computer" in l]})')
        load_of = cr.os.getloadavg

        def no_load():
            raise OSError('planted')
        cr.os.getloadavg = no_load
        try:
            rc, said, ran = run('light-1', 'light-2')
        finally:
            cr.os.getloadavg, cr.watch = load_of, kept
        check(rc == 1 and 'as it began: not known (OSError: planted)' in said and 'ok   light-1' in said and
              '\nran: 2 of 2 checks\n' in said,
              f'verdicts: numbers that cannot be read: said, and no check red for them ({rc})')

        # Alone it was green; with a timing check still to come, the run hung
        cr.subprocess.Popen = no_process
        for rest in ((), ('quiet-1',)):
            rc, said, ran = run('light-1', 'light-2', *rest)
            check(rc == 1 and ran == {'light-1', *rest} and
                  re.search(r'^FAIL light-2 .*Resource temporarily unavailable', said, re.M) and
                  f'\nran: {1 + len(rest)} of {2 + len(rest)} checks\n' in said,
                  f'verdicts: no process free for one check, {len(rest)} timing checks to come: red ({rc}, {sorted(ran)})')
        lost.add('quiet-1')
        rc, said, ran = run('light-1', 'light-2', 'quiet-1', 'quiet-2')
        cr.subprocess.Popen = popen
        lines = [l for l in said.splitlines() if l.startswith('FAIL ')]
        check(rc == 1 and ran == {'light-1', 'quiet-2'} and len(lines) == 2 and
              all('Resource temporarily unavailable' in l for l in lines) and '\nran: 2 of 4 checks\n' in said and
              'every check passed' not in said,
              f'verdicts: no process free for two of four, one a timing check: both failed, said why, and the rest ran, '
              f'the lane too ({rc}, {sorted(ran)}, {lines})')

        cr.watch = no_thread
        rc, said, ran = run('light-1', 'light-2', 'quiet-1')
        cr.watch = watch
        check(rc == 1 and 'FAIL light-2' in said and 'ok   quiet-1' in said and '\nran: 2 of 3 checks\n' in said,
              f'verdicts: a thread of the run killed in a check: that check failed, the rest ran ({rc})')

        start, begun = cr.threading.Thread.start, []

        def no_room(t):
            begun.append(t)
            if len(begun) > room:
                raise RuntimeError("can't start new thread")
            start(t)
        for room, want in ((1, 'ok: every check passed'), (0, 'never ran')):
            del begun[:]
            cr.threading.Thread.start = no_room
            try:
                rc, said, ran = run('light-1', 'light-2', 'quiet-1')
            finally:
                cr.threading.Thread.start = start
            check(rc == (0 if room else 1) and len(ran) == 3 * room and f'check-run: {room} at a time, not 2' in said and
                  want in said and f'\nran: {3 * room} of 3 checks\n' in said,
                  f'verdicts: room for {room} of the run\'s two threads: {"it does all of it" if room else "red, each named"} '
                  f'({rc}, {sorted(ran)})')

        cr.Slots.take = no_slot
        declare(cr, 'heavy-1', 'slots: 1')
        rc, said, ran = run('heavy-1', 'light-1')
        cr.Slots.take = take
        check(rc == 1 and len(re.findall(r'FAIL (?:heavy|light)-1 .*never ran', said)) == 2 and
              '\nran: 0 of 2 checks\n' in said,
              f'verdicts: every thread of the run dead before its checks: each is named, and the run red ({rc})')

        if os.geteuid():
            subprocess.call(['rm', '-rf', str(tmp / 'logs')])
            (tmp / 'logs').mkdir()
            (tmp / 'logs').chmod(0o555)
            rc, said, ran = run('light-1', 'quiet-1')
            (tmp / 'logs').chmod(0o755)
            check(rc == 1 and not ran and said.count('Permission denied') >= 2 and '\nran: 0 of 2 checks\n' in said,
                  f'verdicts: a log folder that cannot be written: every check failed, said why ({rc}, {sorted(ran)})')
    finally:
        cr.subprocess.Popen, cr.watch, cr.Slots.take = popen, watch, take
        (cr.DECL_DIR, cr.LOGS, cr.TIMES, cr.RECORD_FILE, cr.MAKE, cr.SLOTS_DIR) = old
        subprocess.call(['rm', '-rf', str(tmp)])


def goes_on(cr):
    """A run that goes on from one that stopped: what it takes as passed, and
    each thing that must refuse it, planted"""
    tmp = Path(scratch.folder('zyperos-checkrun-goon-'))
    (tmp / 'stand-in.py').write_text(STAND_IN)
    trace = tmp / 'trace'
    names = ('DECL_DIR', 'LOGS', 'TIMES', 'RECORD_FILE', 'MAKE', 'SLOTS_DIR', 'tree_now', 'computer_now', 'image_now',
             'tool_now', 'ROOT')
    old, env = {k: getattr(cr, k) for k in names}, dict(os.environ)
    cr.DECL_DIR, cr.LOGS, cr.TIMES = tmp / 'mk', tmp / 'logs', tmp / 'logs' / 'times.tsv'
    cr.RECORD_FILE, cr.SLOTS_DIR = tmp / 'record.tsv', tmp / 'slots'
    cr.MAKE = [sys.executable, str(tmp / 'stand-in.py')]
    os.environ['CHECKRUN_TRACE'] = str(trace)
    for k in ('MAKEFLAGS', 'CHECK_SHARD', 'SHOTS_PART', 'SHOTS_ENGLISH', cr.GO_ON, cr.RELEASE, cr.COMPUTER, cr.IMAGE,
              'CHECKRUN_LIGHT_WAIT', 'CHECKRUN_HEAVY_WAIT'):
        os.environ.pop(k, None)
    popen = cr.subprocess.Popen
    now = {'tree': 'tree-1', 'computer': 'computer-1', 'image': 'image-1', 'tool': 'tool-1'}
    cr.tree_now, cr.computer_now = lambda: now['tree'], lambda: now['computer']
    cr.image_now, cr.tool_now = lambda: now['image'], lambda: now['tool']
    lost, envs = set(), []

    def planted(cmd, *a, **kw):
        envs.append(kw.get('env') or {})
        if cmd[-1] in lost:
            raise BlockingIOError(35, 'Resource temporarily unavailable')
        return popen(cmd, *a, **kw)

    def run(*args):
        """Its exit status, what it said, what it said on stderr, and the checks that began"""
        trace.write_text('')
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = cr.main(['-j', '2', *args])
        return rc, out.getvalue(), err.getvalue(), {n for k, n in events(trace) if k == 'start'}

    def kept(name, text):
        (tmp / name).write_text(text)
        return str(tmp / name)

    three = ('light-1', 'light-2', 'light-3')
    try:
        # A run that lost one check (no process for it): the other two passed
        cr.subprocess.Popen = planted
        lost.add('light-2')
        rc, first, _, ran = run(*three)
        lost.clear()
        head = [l for l in first.splitlines() if l.startswith(cr.THIS_RUN)]
        check(rc == 1 and ran == {'light-1', 'light-3'} and len(head) == 1 and first.startswith(cr.THIS_RUN) and
              all(v in head[0] for v in now.values()) and '"went_on": false' in head[0],
              f'goes on: a run says what it is, first, on one line: its tree, computer, image and runner ({head})')
        log = kept('one.log', first)
        logs = {f.name: f.read_bytes() for f in cr.LOGS.glob('*.log')}

        rc, said, err, ran = run('--go-on', log, *three)
        sha = cr.hashlib.sha256(Path(log).read_bytes()).hexdigest()
        check(rc == 0 and ran == {'light-2'} and f'(sha256 {sha}): 2 of 3 checks passed there; 1 run now' in said and
              f'\n{cr.TAKEN}light-1 light-3\n' in said and '\nran: 1 of 1 checks\n' in said and
              '"went_on": true' in said,
              f'goes on: only the check with no verdict runs, the two that passed are named and not run ({rc}, '
              f'{sorted(ran)}, {err.strip()[-200:]})')
        check(all((cr.LOGS / n).read_bytes() == logs[n] for n in ('light-1.log', 'light-3.log')),
              'goes on: the logs of the checks that passed there are left as they were')
        second = kept('two.log', said)

        # The same through the environment, as make check has it; and no check has it in its own
        os.environ[cr.GO_ON] = log
        del envs[:]
        rc, said, err, ran = run(*three)
        os.environ.pop(cr.GO_ON)
        check(rc == 0 and ran == {'light-2'} and envs and not any(cr.GO_ON in e for e in envs),
              f'goes on: asked through {cr.GO_ON} too, which no check finds in its own environment ({rc}, {sorted(ran)})')

        def refused(what, word, *args, log=log, **change):
            was = dict(now)
            now.update(change)
            try:
                rc, said, err, ran = run('--go-on', log, *(args or three))
            finally:
                now.clear()
                now.update(was)
            check(rc == 2 and not ran and word in err and cr.THIS_RUN not in said,
                  f'goes on, refused before anything runs: {what} ({rc}, {sorted(ran)}, {err.strip()[-160:]!r})')

        refused('another tree', 'the tree is another one', tree='tree-2')
        refused('a tree with changes that are not committed', 'changes that are not committed', tree='')
        refused('another computer', 'the computer is another one', computer='computer-2')
        refused('a container that was not told its computer', 'does not know which computer', computer='')
        refused('another image or compiler', 'compiler or its Python is another one', image='image-2')
        refused('another runner', 'tools/check-run.py is another one', tool='tool-2')
        refused('a run that went on once already', 'went on once already', log=second)
        refused('a log with no line that says what the run was', 'no line of it says what the run was',
                log=kept('old.log', ''.join(l + '\n' for l in first.splitlines() if not l.startswith(cr.THIS_RUN))))
        refused('a line that says what a run is, and cannot be read', 'cannot be read',
                log=kept('bad.log', first.replace(cr.THIS_RUN + '{', cr.THIS_RUN + '{{', 1)))
        refused('a log that is not there', 'it cannot be read', log=str(tmp / 'none.log'))
        refused('the same list run twice in the log', 'ran more than once', log=kept('twice.log', first + first))

        # A check that failed of itself: its cause first, no second try
        rc, red, _, _ = run('light-1', 'light-fails', 'light-3')
        refused('a check that failed there of itself, named', 'its cause comes first: light-fails',
                'light-1', 'light-fails', 'light-3', log=kept('red.log', red))

        # A release's gate never goes on
        os.environ[cr.RELEASE] = '1'
        refused("a release's gate", "a release's gate")
        os.environ.pop(cr.RELEASE)

        # Another list, or another word to make: no run of it is in the log, so nothing counts as passed
        rc, said, err, ran = run('--go-on', log, 'light-1', 'light-3')
        check(rc == 0 and ran == {'light-1', 'light-3'} and ': 0 of 2 checks passed there; 2 run now' in said,
              f'goes on: a list that is not the log\'s own takes nothing as passed, every check of it runs ({rc}, {sorted(ran)})')
        os.environ['MAKEFLAGS'] = 'w -- SHOTS_PART=1/2'
        rc, said, err, ran = run('--go-on', log, *three)
        os.environ.pop('MAKEFLAGS')
        check(rc == 0 and ran == set(three) and ': 0 of 3 checks passed there; 3 run now' in said,
              f'goes on: another part of the pictures asked of make is another run, every check runs ({rc}, {sorted(ran)})')
        # The merge train's English look is a run of the pictures in English alone: a run that goes on
        # from it shoots them all again
        os.environ['SHOTS_ENGLISH'] = '1'
        rc, said, err, ran = run('--go-on', log, *three)
        os.environ.pop('SHOTS_ENGLISH')
        check(rc == 0 and ran == set(three) and ': 0 of 3 checks passed there; 3 run now' in said,
              f'goes on: the pictures in English alone are another run, every check runs ({rc}, {sorted(ran)})')

        # The record as a killed run leaves it: its last line cut in half, or whole and with no end
        lines = first.splitlines()
        last = max(i for i, l in enumerate(lines) if l.startswith('ok   light-'))
        cut_name = lines[last].split()[1]
        whole = '\n'.join(lines[:last + 1])
        for what, text in (('cut in half', whole[:-4]), ('whole, with no end of line', whole)):
            rc, said, err, ran = run('--go-on', kept('cut.log', text), *three)
            check(rc == 0 and ran == {'light-2', cut_name} and ': 1 of 3 checks passed there; 2 run now' in said,
                  f'goes on: a last line {what} is no verdict, its check runs and the lines before it count '
                  f'({rc}, {sorted(ran)})')
        # A killed run whose checks' logs are not here (another folder, a new container): nobody could
        # say whether a passed check skipped, so every check runs; one that ended says its skips itself
        for f in cr.LOGS.glob('*.log'):
            f.unlink()
        rc, said, err, ran = run('--go-on', kept('cut.log', whole), *three)
        check(rc == 0 and ran == set(three) and ': 0 of 3 checks passed there; 3 run now' in said,
              f'goes on: a killed run with its checks\' logs gone takes nothing as passed ({rc}, {sorted(ran)})')
        for f in cr.LOGS.glob('*.log'):
            f.unlink()
        ended = (lines[0] + '\nok   light-1    0.1 s\nok   light-3    0.1 s\nFAIL light-2    0.0 s  (never ran, and '
                 'nothing said why)\n\n3 checks in 0.2 s with 2 at a time; slowest: light-1 0.1 s\nran: 2 of 3 checks\n'
                 '1 passed but said they skipped (all or a part), so checked less here:\nskip light-3  light-3: skipped, '
                 'no core\n')
        rc, said, err, ran = run('--go-on', kept('ended.log', ended), *three)
        check(rc == 0 and ran == {'light-2'} and re.search(r'^skip light-3 +light-3: skipped, no core$', said, re.M),
              f'goes on: a run that came to its end is gone on from without its logs, and a skip it said is said '
              f'again ({rc}, {sorted(ran)})')
        rc, first2, _, _ = run(*three)      # the logs here again, for the cases below
        # A check whose line is not in the record runs
        rc, said, err, ran = run('--go-on', kept('less.log', ''.join(
            l + '\n' for l in lines if not l.startswith('ok   light-1 '))), *three)
        check(rc == 0 and ran == {'light-1', 'light-2'},
              f'goes on: a check with no line in the record runs ({rc}, {sorted(ran)})')
        # One stopped at its time limit runs; and a line in a failed check's own log is no verdict
        limit = (lines[0] + '\nok   light-1    0.1 s\nFAIL light-2 3601.0 s  (timed out after 3601 s, nothing written for '
                 '3601 s past its limit (usual 2120 s))\nFAIL light-3    0.0 s  (never ran, and nothing said why)\n'
                 '\n=== light-2 (/x/light-2.log) ===\nok   light-3    0.1 s\n\n3 checks in 3601.0 s with 2 at a time; '
                 'slowest: light-1 0.1 s\nran: 1 of 3 checks\n')
        rc, said, err, ran = run('--go-on', kept('limit.log', limit), *three)
        check(rc == 0 and ran == {'light-2', 'light-3'} and f'\n{cr.TAKEN}light-1\n' in said,
              f'goes on: a check stopped at its time limit runs, and so does one whose only "ok" is a line of '
              f'another\'s log ({rc}, {sorted(ran)}, {err.strip()[-160:]!r})')
        # Nothing left to run
        rc, said, err, ran = run('--go-on', kept('all.log', lines[0] + '\n' + ''.join(
            'ok   %s    0.1 s\n' % c for c in three)), *three)
        check(rc == 0 and not ran and '\nran: 0 of 0 checks\n' in said,
              f'goes on: with every check passed there, none runs ({rc}, {sorted(ran)})')

        # What a run is, asked of the computer: the tree's name, none with a change not committed
        cr.subprocess.Popen = popen
        for k in ('tree_now', 'computer_now', 'image_now', 'tool_now'):
            setattr(cr, k, old[k])
        repo = tmp / 'repo'
        repo.mkdir()
        (repo / 'a').write_text('one\n')
        git = ['git', '-c', 'user.name=check', '-c', 'user.email=check@localhost']
        for cmd in (['init', '-q'], ['add', '-A'], ['commit', '-qm', 'one']):
            subprocess.run(git + cmd, cwd=repo, check=True, capture_output=True)
        cr.ROOT = repo
        name = subprocess.run(['git', 'rev-parse', 'HEAD^{tree}'], cwd=repo, capture_output=True, text=True).stdout.strip()
        clean = cr.tree_now()
        (repo / 'a').write_text('two\n')
        changed = cr.tree_now()
        cr.ROOT = tmp / 'logs'
        os.environ['GIT_CEILING_DIRECTORIES'] = str(tmp)
        nowhere = cr.tree_now()
        os.environ.pop('GIT_CEILING_DIRECTORIES')
        check(len(name) >= 40 and clean == name and changed == '' and nowhere == '',
              f'goes on: the tree is named by git, and has no name with a change not committed or outside a '
              f'repository ({clean!r}, {changed!r}, {nowhere!r})')
        os.environ[cr.COMPUTER] = 'one'
        one = cr.computer_now()
        os.environ[cr.COMPUTER] = 'two'
        two = cr.computer_now()
        os.environ.pop(cr.COMPUTER)
        os.environ[cr.IMAGE] = 'an-image:tag'
        image = cr.image_now()
        os.environ.pop(cr.IMAGE)
        check(re.fullmatch(r'[0-9a-f]{16}', one) and re.fullmatch(r'[0-9a-f]{16}', two) and one != two and
              image.startswith('an-image:tag | ') and 'Python ' in image and image != cr.image_now(),
              f'goes on: the computer is a sum of what its launcher says, the image its tag with the system, the '
              f'compiler and Python ({one}, {two}, {image!r})')
        os.environ['MAKEFLAGS'] = 'w --jobserver-auth=fifo:/tmp/x -- SHOTS_PART=2/2 CHECKS_SKIP=a\\ b'
        told = cr.make_said(os.environ)
        os.environ.pop('MAKEFLAGS')
        check(told == ['CHECKS_SKIP=a\\', 'SHOTS_PART=2/2'] and cr.make_said({}) == [],
              f'goes on: what make was told is read from its flags, not the job server\'s own words ({told})')
    finally:
        cr.subprocess.Popen = popen
        for k, v in old.items():
            setattr(cr, k, v)
        os.environ.clear()
        os.environ.update(env)
        subprocess.call(['rm', '-rf', str(tmp)])


def made_headless():
    """Run by make, this check's own environment is a check's: the
    Makefile exports the dummy driver to every check run alone"""
    if not os.environ.get('MAKELEVEL'):
        print('ok   headless from make: not run by make, nothing to see (make check-checkrun runs it)')
        return
    got = os.environ.get('SDL_VIDEODRIVER')
    check(got == 'dummy', f'headless from make: make check-checkrun\'s environment has the dummy driver ({got})')


def i18n_tool():
    spec = importlib.util.spec_from_file_location('i18n_shots', ROOT / 'tools' / 'i18n-shots.py')
    s = importlib.util.module_from_spec(spec)
    argv, sys.argv = sys.argv, ['i18n-shots']
    try:
        spec.loader.exec_module(s)
    finally:
        sys.argv = argv
    return s


def i18n_parts():
    s = i18n_tool()
    names = list(s.shot_list())
    english = len(s.DEVICES)
    runs = english * len(s.i18n.CODES + [s.i18n.PSEUDO])
    for n in (1, 2, 3, 4, 6, 8, 18):
        parts = [s.part_of(names, i, n, runs, english) for i in range(1, n + 1)]
        check(sorted(x for own, _ in parts for x in own) == sorted(names), f'i18n, {n} parts: every shot in one part, once')
        check(all(set(own) <= set(en) for own, en in parts), f'i18n, {n} parts: each with its shots\' English')
        check(parts[0][1] == names, f'i18n, {n} parts: the first with every shot in English')
        launches = [len(own) * (runs - english) + len(en) * english for own, en in parts]
        # The first part cannot be without its English, however many parts
        check(max(launches[1:] or launches) - min(launches) <= 2 * runs and
              launches[0] <= max(min(launches) + 2 * runs, len(names) * english),
              f'i18n, {n} parts: as long as each other ({min(launches)} to {max(launches)} launches)')
        check(parts == [s.part_of(names, i, n, runs, english) for i in range(1, n + 1)],
              f'i18n, {n} parts: the same deal again')
    # A merge train's halves: together the whole list, as the train asks it
    pairs = [(d, c) for d in s.DEVICES for c in s.i18n.CODES + [s.i18n.PSEUDO]]
    takes = [s.part_takes(names, i, 2, pairs) for i in (1, 2)]
    whole = {(d, c, x) for d, c in pairs for x in names}
    check(takes[0] | takes[1] == whole and not s.parts_problems(names, pairs, takes),
          f'i18n, halves: every shot of every language on every handheld ({len(whole)})')
    check({c for _, c, _ in takes[0] & takes[1]} == {'en'}, 'i18n, halves: English alone is shot in both')
    says = [s.part_says(i, 2, names, t) for i, t in enumerate(takes, 1)]
    one = min(t for t in takes[1] - takes[0])
    less = takes[1] - {one}
    check(s.parts_problems(names, pairs, [takes[0], less]) == ['%s:%s/%s is in no part' % one] and
          s.part_says(2, 2, names, less) != says[1], 'i18n, halves: one shot left out is named, and the line another')
    lone = min(t for t in takes[0] if t[1] == 'en')
    check('%s:%s/%s is not in the first part' % lone in s.parts_problems(names, pairs, [takes[0] - {lone}, whole]),
          'i18n, halves: English missing in the first part is named')

    # A run says that it goes on, so the runner's rule for a hang (past its
    # limit, and nothing written for QUIET s) does not take a slow run for one
    now, said = [0.0], io.StringIO()
    going = s.Going('pixel2/de', 841, clock=lambda: now[0], out=said)
    first = going.at(0)
    now[0] = s.GOING_EVERY - 1
    early = going.at(10)
    now[0] = s.GOING_EVERY
    due = going.at(300)
    again = going.at(301)
    now[0] = 2 * s.GOING_EVERY
    later = going.at(841)
    check((first, early, due, again, later) == (False, False, True, False, True) and
          said.getvalue() == 'shots: going: pixel2/de, 300 of 841\nshots: going: pixel2/de, 841 of 841\n',
          f'i18n, a run says that it goes on: a line every {s.GOING_EVERY:g} s, none sooner ({said.getvalue()!r})')
    cr = load()
    check(s.GOING_EVERY < cr.QUIET and not any(l.startswith('shots: part ') for l in said.getvalue().splitlines()),
          f'i18n, those lines come sooner than the runner calls silence a hang ({s.GOING_EVERY:g} s, {cr.QUIET:g} s), '
          'and none reads as a half\'s own line of what it shot')


def i18n_passes():
    """A gate's own passes (tools/i18n-shots.py, ZYPEROS_SHOTS_PASSES): the key
    in a played tree with every kind of input changed once, and main() with a
    stand-in for the run itself"""
    import json
    import shutil
    import tempfile
    s = i18n_tool()
    root, env0, argv0, check0 = s.ROOT, dict(os.environ), sys.argv, s.check
    signals = {n: signal.getsignal(n) for n in (signal.SIGTERM, signal.SIGHUP)}
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-checkrun-passes-'))
    # The played tree's files, each name written with spaces: tools/checkdeps.py reads this file for the paths it
    # names, and would take a played source or the played launcher for an input of check-checkrun itself
    def at(name):
        return name.replace(' ', '/')
    try:
        tree = tmp / 'tree'
        files = {at('res strings en.txt'): 'a string\n', at('design fonts one.ttf'): 'a font\n', at('tools fixtures game.rom'): 'a fixture\n',
                 at('tools i18n-shots.py'): 'the tool\n', at('tools readme-shots.py'): 'the cards\n', at('tools i18n.py'): 'the strings\n',
                 at('tools i18n-unshot.txt'): 'none\n', at('config systems.cfg'): 'systems\n', at('design brand mark.png'): 'a mark\n',
                 at('design illustrations one.png'): 'one\n', at('design systems gb.png'): 'gb\n', at('src main.c'): 'int main;\n',
                 at('docs a.md'): 'a document\n'}
        for name, text in files.items():
            (tree / name).parent.mkdir(parents=True, exist_ok=True)
            (tree / name).write_text(text)
        binary = tree / at('build-native zyperos')
        binary.parent.mkdir()
        binary.write_text('the launcher of int main;\n')
        (tree / '.gitignore').write_text('build-native/\n')
        git = ['git', '-c', 'user.name=check', '-c', 'user.email=check@localhost']
        for c in (['init', '-q'], ['add', '-A'], ['commit', '-qm', 'one']):
            subprocess.run(git + c, cwd=tree, check=True, stdout=subprocess.DEVNULL)
        tool = tmp / 'bin'
        tool.mkdir()
        (tool / 'pkg-config').write_text('#!/bin/sh\ncat "%s"\n' % (tmp / 'sdl'))
        (tool / 'pkg-config').chmod(0o755)
        (tmp / 'sdl').write_text('2.30.0\n2.8.2\n2.22.0\n')
        os.environ['PATH'] = '%s:%s' % (tool, env0['PATH'])
        os.environ.update(SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software')
        s.ROOT = tree
        argv = ['--part', '1/6', '--jobs', '6']
        first = s.verdict_key(binary, argv)
        check(bool(first) and first == s.verdict_key(binary, argv), 'i18n, passes: the same launcher and inputs, the same key')

        def changed(what, path, text=None, args=None, env=None):
            old = path.read_text() if path else None
            if path:
                path.write_text(text)
            if env:
                os.environ.update(env)
            key = s.verdict_key(binary, args or argv)
            if path:
                path.write_text(old)
            os.environ.update(SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software')
            check(bool(key) and key != first, f'i18n, passes: {what} changed, another key')

        changed('a font', tree / at('design fonts one.ttf'), 'another font\n')
        changed('a string', tree / at('res strings en.txt'), 'a longer string\n')
        changed('a fixture', tree / at('tools fixtures game.rom'), 'another fixture\n')
        changed('the tool', tree / at('tools i18n-shots.py'), 'the tool, changed\n')
        changed('the cards\' tool', tree / at('tools readme-shots.py'), 'the cards, changed\n')
        changed('the list of strings no shot draws', tree / at('tools i18n-unshot.txt'), 'one\n')
        changed('the systems', tree / at('config systems.cfg'), 'systems, one more\n')
        changed('a picture of the design', tree / at('design systems gb.png'), 'gb, drawn again\n')
        changed('SDL', tmp / 'sdl', '2.32.0\n2.8.2\n2.22.0\n')
        changed('the driver the pictures are drawn with', None, env={'SDL_RENDER_DRIVER': 'opengl'})
        changed('an argument (the part)', None, args=['--part', '2/6', '--jobs', '6'])
        changed('an argument (a language)', None, args=argv + ['--lang', 'de'])
        changed('a source file, so the launcher built from it', binary, 'the launcher of int main; int more;\n')
        (tree / at('res strings new.txt')).write_text('a new file\n')
        key = s.verdict_key(binary, argv)
        (tree / at('res strings new.txt')).unlink()
        check(key != first, 'i18n, passes: a new file among the inputs, not committed, another key')
        (tree / at('docs a.md')).write_text('a document, changed\n')
        check(s.verdict_key(binary, argv) == first, 'i18n, passes: a document changed, the same key')

        # main(), the run itself a stand-in that says what a part says
        ran = []

        def run(code=0):
            def stand_in():
                ran.append(1)
                print('shots: part 1/6: 158 of 1606 screens: 41418 shots, sum 90c6')
                return code
            return stand_in

        def main(code=0, **env):
            del ran[:]
            for k in (s.PASSES, s.RELEASE_GATE, 'ZYPEROS_SHOTS_GATE'):
                os.environ.pop(k, None)
            os.environ.update(ZYPEROS_SHOTS_CACHE='0', **env)
            s.check, sys.argv = run(code), ['i18n-shots'] + argv
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                rc = s.main()
            return rc, len(ran), out.getvalue()

        passes = tmp / 'passes'
        rc, n, said = main()
        check((rc, n) == (0, 1) and not passes.exists(), 'i18n, passes: no folder named, drawn and none kept')
        rc, n, said = main(1, **{s.PASSES: str(passes)})
        check((rc, n) == (1, 1) and not list(passes.glob('*.json')), 'i18n, passes: a part that failed is not kept')
        rc, n, said = main(**{s.PASSES: str(passes), 'ZYPEROS_SHOTS_GATE': 'train 9'})
        kept = list(passes.glob('*.json'))
        check((rc, n) == (0, 1) and [k.stem for k in kept] == [first] and 'none kept, so every picture is drawn' in said,
              f'i18n, passes: a part that passed is kept under its key ({[k.name for k in kept]})')
        rc, n, again = main(**{s.PASSES: str(passes)})
        check((rc, n) == (0, 0) and 'shots: part 1/6: 158 of 1606 screens: 41418 shots, sum 90c6\n' in again and
              f'shots: passed before: the same launcher and inputs, key {first}' in again and 'in train 9' in again,
              f'i18n, passes: the same again is not drawn, and says the part\'s own line and where it passed ({again!r})')
        stamp = kept[0].stat().st_mtime_ns
        rc, n, said = main(**{s.PASSES: str(passes), s.RELEASE_GATE: '1'})
        check((rc, n) == (0, 1) and "a release's gate draws every picture" in said and 'passed before' not in said,
              'i18n, passes: a release\'s gate draws anyway')
        check(kept[0].stat().st_mtime_ns == stamp and len(list(passes.glob('*'))) == 1, 'i18n, passes: and writes none')
        (tree / at('res strings en.txt')).write_text('a longer string\n')
        rc, n, said = main(**{s.PASSES: str(passes)})
        check((rc, n) == (0, 1) and len(list(passes.glob('*.json'))) == 2, 'i18n, passes: a string changed, drawn again')
        (tree / at('res strings en.txt')).write_text('a string\n')
        whole = json.loads(kept[0].read_text())
        for what, change in (('not green', {'green': False}), ('green said in a word', {'green': 'true'}),
                             ('another key\'s', {'key': 'f' * 64}), ('with a word changed', {'words': whole['words'] + 'ok\n'}),
                             ('with no words', {'words': '', 'sum': s.words_sum('')}), ('with no sum', {'sum': None})):
            kept[0].write_text(json.dumps(dict(whole, **change)))
            rc, n, said = main(**{s.PASSES: str(passes)})
            check((rc, n) == (0, 1) and 'passed before' not in said, f'i18n, passes: a kept pass {what} does not count: drawn')
        kept[0].write_text('{ not json')
        rc, n, said = main(**{s.PASSES: str(passes)})
        check((rc, n) == (0, 1) and 'not read' in said, 'i18n, passes: a kept pass that cannot be read does not count: drawn')
        rc, n, said = main(**{s.PASSES: str(passes)})
        check((rc, n) == (0, 0), 'i18n, passes: and the pass drawn then counts again')
        sys.argv = ['i18n-shots'] + argv + ['--keep', str(tmp / 'frames')]
        del ran[:]
        with contextlib.redirect_stdout(io.StringIO()):
            s.main()
        check(len(ran) == 1, 'i18n, passes: a run that keeps its frames is drawn')
    finally:
        s.ROOT, s.check, sys.argv = root, check0, argv0
        for n, was in signals.items():
            signal.signal(n, was)
        os.environ.clear()
        os.environ.update(env0)
        shutil.rmtree(tmp, ignore_errors=True)


def i18n_english_first():
    """tools/i18n-shots.py's run with stand-ins for the launcher and the
    pool: a shot run is one whose result was asked for"""
    import concurrent.futures
    import contextlib
    import io
    s = i18n_tool()
    shot = []

    class Later:
        def __init__(self, fn, *args):
            self.fn, self.args = fn, args

        def result(self):
            return self.fn(*self.args)

    class Pool:
        def __init__(self, **kw):
            pass

        def __enter__(self):
            return self

        def __exit__(self, *a):
            return False

        def submit(self, fn, *args):
            return Later(fn, *args)

        def shutdown(self, **kw):
            pass

    class Strings(dict):
        names = ['title', 'button']

        def ids(self, text):
            return {text}

        def label(self, text):
            return text

    def run(argv=(), undrawn=False, **bad):
        # bad: a language's (notes, failures) as the first handheld
        def pool_run(r):
            device, code, _, first = r
            shot.append((device, code))
            notes, failures = bad.get(code, ([], [])) if first else ([], [])
            return (device, code, list(notes), list(failures), {}, {'title'} | (set() if undrawn else {'button'}),
                    [], {}, {'home'})
        stand = {'pool_run': pool_run, 'make_cards': lambda top: None, 'strings_of': lambda code: Strings(),
                 'read_unshot': set}
        old = {k: getattr(s, k) for k in stand}
        pool, call, argv0 = concurrent.futures.ProcessPoolExecutor, s.subprocess.call, sys.argv
        for k, v in stand.items():
            setattr(s, k, v)
        concurrent.futures.ProcessPoolExecutor, s.subprocess.call = Pool, lambda *a, **k: 0
        sys.argv = ['i18n-shots', '--binary', __file__, *argv]
        shot.clear()
        s.STOP = None
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out):
                rc = s.check()
        finally:
            concurrent.futures.ProcessPoolExecutor, s.subprocess.call, sys.argv = pool, call, argv0
            for k, v in old.items():
                setattr(s, k, v)
        return rc, {c for _, c in shot}, len(shot), out.getvalue()
    langs = set(s.i18n.CODES + [s.i18n.PSEUDO])
    n = len(s.DEVICES)
    rc, codes, k, out = run()
    check(rc == 0 and codes == langs and k == n * len(langs), f'i18n, English first: it fits, so every language is shot ({rc}, {k})')
    cut = 'en/home: title: 4 px past its box'
    for what, args, said in (('a screen it does not fit', {'en': ([cut], [])}, 'FAIL %s:%s' % (s.DEVICES[0], cut)),
                             ('a shot that fails', {'en': ([], ['en/home: no frame'])}, 'en/home: no frame'),
                             ('a string no shot draws', {'undrawn': True}, 'FAIL button: drawn in no shot')):
        rc, codes, k, out = run(**args)
        check(rc == 1 and codes == {'en'} and k == n and said in out and 'the other languages were not shot' in out,
              f'i18n, English first: {what} stops the run after it, and is said ({rc}, {k})')
    rc, codes, k, out = run(fr=(['fr/home: title: cut'], []))
    check(rc == 1 and codes == langs and 'fr/home: title: cut' in out, f'i18n, English first: another language\'s failure is found after it ({rc}, {k})')
    rc, codes, k, out = run(['--part', '1/2'], undrawn=True)
    check(rc == 1 and codes == {'en'} and 'shots: part' not in out, 'i18n, English first: the first part stops too, and does not say it shot its part')
    rc, codes, k, out = run(['--part', '2/2'], undrawn=True)
    check(rc == 0 and codes == langs and 'shots: part 2/2' in out, 'i18n, English first: the second has not all of English, and looks for no string')
    rc, codes, k, out = run(['--lang', 'fr'], en=([cut], []))
    check(rc == 1 and codes == {'en', 'fr'}, 'i18n, English first: a language asked for is shot all the same')
    rc, codes, k, out = run(['--english'], undrawn=True)
    check(rc == 1 and codes == {'en'} and 'button: drawn in no shot' in out, 'i18n, --english: the strings no shot draws too')


def skips(cr):
    tmp = Path(scratch.folder('check-run-skips-'))
    old = cr.LOGS
    cr.LOGS = tmp
    try:
        logs = {
            'check-gone': 'building...\ncheck-gone: skipped, no Gambatte built for this computer (x.sh)\n',
            'check-bare': 'skipped: no SDL2 here to build the launcher with\n',
            'check-part': 'ok one\nshotfeel: PICO-8\'s shutter skipped, no ALSA on this computer\nok two\n',
            'check-ran': 'ok   a layout that skipped the parser\nPASS frames skipped none\ncheck-ran: ok\n',
            'check-echo': '\techo "check-y: skipped, no SDL2"; \\\ncheck-echo: ok\n',
            'check-failed': 'check-failed: skipped, but then FAIL\n',
        }
        for c, text in logs.items():
            (tmp / f'{c}.log').write_text(text)
        got = dict(cr.skipped(list(logs) + ['check-nolog'], ['check-failed']))
        check(got.get('check-gone') == 'check-gone: skipped, no Gambatte built for this computer (x.sh)',
              'skips: "check-x: skipped, ..." named with its line')
        check(got.get('check-bare', '').startswith('skipped: no SDL2'), 'skips: "skipped: ..." named')
        check('check-part' in got, 'skips: a part of a check skipped, named')
        check(not {'check-ran', 'check-echo', 'check-failed', 'check-nolog'} & set(got),
              'skips: not a test\'s ok line, an echoed recipe, a failed check or a missing log')
    finally:
        cr.LOGS = old


def main():
    cr = load()
    shards(cr)
    skips(cr)
    skips_said(cr)
    i18n_parts()
    i18n_english_first()
    i18n_passes()
    declarations(cr)
    slots(cr)
    limits_and_preflight(cr)
    calm_said(cr)
    verdicts(cr)
    goes_on(cr)
    made_headless()
    subprocess.call(['rm', '-rf', str(CALM)])
    print(f'check-checkrun: {"all passed" if not fails else f"{len(fails)} FAILED"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
