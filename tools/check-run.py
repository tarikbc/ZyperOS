#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check's runner: every check at once, a few at a time, each into a log.

    tools/check-run.py [-j N] [--shard I/N] [--preflight [S]] [--declared WHAT] CHECK...
    tools/check-run.py --times-from LOG...

The Makefile's `check` builds what more than one check needs first (the host
launcher, the ScreenScraper header: check-prep), then hands the list here.
Each check runs as `make --no-print-directory CHECK`, its output in
build-native/check-logs/CHECK.log; a line is printed as each one ends, the
whole log of each that failed at the end, the slowest few, and those that
wrote nothing to their log for the longest time. Exit status 1 when any
failed.

N is the number of cores unless -j or CHECK_JOBS says otherwise; -j 1 is the
old one-after-another run. The longest checks start first (their usual
times, below), so the wall time is the longest single check rather than the
last one to be reached; one no run has timed starts before them (a new one
may be slow).

--shard I/N (make check CHECK_SHARD=I/N) runs the I-th of N parts of the list,
as CI's Linux job does on ten runners at once: the checks dealt out by their
times in tools/check-times.tsv, the longest first, each to the part with the
least so far, so every part's own copy of this script deals the same hand
whatever its runner's last run took. A check in SPLIT runs in every part and
does its own I-th of N (CHECK_SHARD is in its environment): check-i18n-shots,
one launcher a screen, a language and a handheld, was 1546 of a 1941 s run on
CI's three cores (2026-11-21), longer than every other check together.
--times-from reads the "ok  check-x  12.3 s" lines of CI's job logs (gh run
view RUN --log, one log a part or all in one) into tools/check-times.tsv.

What a check says of itself is in its own file, mk/checks/NAME.mk, on lines
that start "#@", beside its CHECKS line and its row of docs/building.md:

    #@ slots: 1          it is heavy: it holds one of the heavy slots
    #@ slots: all        it holds every heavy slot (a pool of its own, a
                         process a core: nothing else heavy beside it)
    #@ slots: 1 if FLAG  heavy only when make's FLAG is set (Docker's)
    #@ limit: 900        its time limit, in seconds, over the one its
                         times give it
    #@ handhelds         it reads config/handhelds or goes over the
                         handhelds: make check-handhelds runs it
                         (tools/handheld-checks.py finds one that does and
                         says nothing)
    #@ headless: no      it needs a video driver of its own (below)
    #@ quiet             it measures real time: it runs in the quiet lane
                         (below), alone
    #@ skips: mac        it may say "skipped" (all of it or a part) in a
                         merge train's half on a Mac, linux in the one in
                         Ubuntu's container, "mac linux" in both; one that
                         skips where it does not say so fails the train
                         (tools/merge-train.py), nobody else's run

A word it does not know, or a value it cannot read, stops the run before
anything runs (exit 2): a slot asked as "#@ slot: 1" would otherwise be a
heavy check run as a light one, and nothing would say so.

A heavy check takes its slots first, the same slots for every make check of
this user on this computer, in any worktree, CHECK_HEAVY_SLOTS (2) of them:
five sessions' runs at once once put the load past 30 and desk mode's
presses were lost (2026-11-20). A slot is a lock on a file in the user's own
cache (~/Library/Caches/ZyperOS/heavy-slots on a Mac,
~/.cache/zyperos/heavy-slots elsewhere; CHECK_HEAVY_DIR), so a run that dies
lets go of it; the file says who holds it. The folder must be the user's
own and written by nobody else, and a slot is never a link: anything else is
refused. While the heavy ones wait, the rest go on. Not on CI (CI is set): a
runner is one run. CHECK_HEAVY_SLOTS=0 takes none. A check that holds more
than one takes them all in one go or none and waits, never one and then the
rest, so two runs that each want more than is free cannot hold a part each
and wait for the other. check-i18n-shots, a pool of processes one a core
(tools/i18n-shots.py), is as much load as every heavy check at once: it
says "slots: all", so none runs beside it; the light ones still do.

The quiet lane: a check that measures real time (a hold of half a second,
a frame counted after a cut, a caller that waited under 100 ms, the passes
of a game) says "#@ quiet". It runs after every other check of the run has
ended, one at a time, holding every heavy slot (so no heavy check of another
run starts beside it either), with nothing else of the run going on. On a
loaded Mac those checks failed one night in four ways that each passed alone
(check-sync, check-gblink, check-libpop, check-usbhang, 2026-12-13); their
causes are fixed in each check, and the lane keeps the rest of the suite's
load from being one more. The run says when its lane begins and ends, for the
small jobs of others that may run beside the rest of it (tools/calm.py): they
stop then, and the lane's first check starts once they have. One that keeps
its place all the same is named on that check's line: the check runs, and has
failed, as it was measured beside another job.

A run is green only when every check it was given has its own verdict, passed:
one that could not be started, or that no thread of the run got to, is a failed
one with the reason on its line, and the end says how many ran of how many
("ran: 473 of 473 checks").

Under the line of a check that failed: how full the computer was as it began and
as it ended (its free memory, what of it is compressed, the swap, the load), so
a check that was late for want of memory is told from one that is broken. Two
runs' check-badges failed within ten seconds of each other with 0.1 GB of 64
free (2026-12-25), and only the system's own report, found by hand, said so.

Every check has a time limit. It runs in a process group of its own (its
make leads it), and one that hangs is stopped with everything it started:
TERM to its group and every process under it, KILL GRACE s later to whatever
is left. It fails, "timed out ..." on its line and at the end of its log,
which keeps what it wrote until then, and the run goes on to the rest. A
hang is a check past its limit, LIMIT_TIMES times the longest of its times on
record (LIMIT_FLOOR s at least, NEW_LIMIT for a check no run has timed, "#@
limit" over these), that has written nothing to its log for QUIET s; or one
past HARD_TIMES its limit (HARD_FLOOR s at least) whatever it writes
(PYTHONUNBUFFERED is set for each check, so a Python check's lines reach its
log as it says them, not in one block at its end). A check that is only slow
goes on: one that calls the computer's sync, which flushes every disk the Mac
has mounted, the network ones too, took 56 s alone where it takes 3 s, its
steps still said one after another (2026-12-13). It has to say them, a line
for each case as that ends: one silent from its start to its end is a hang to
this rule at its limit, so the end of a run names the five with the longest
time without a line. A shot that waited forever for keys held check-i18n-shots for
95 minutes (2026-12-13); now a hang costs its limit and QUIET, and the run
still says every other check's verdict.

Its times on record: this worktree's last run (build-native/check-logs/
times.tsv), and this user's record of the last RECORD passing runs of each
check on this computer, in any worktree (check-times.tsv in the same cache
folder as the slots; CHECK_TIMES_FILE moves it); on CI, CI's table. A check's
usual time is the middle of its record, else its last run's, else CI's.
A check that says "#@ short: FLAG" does a part of its work with that make
variable set (check-i18n-shots with SHOTS_ENGLISH, a tenth of it). The other
checks of the run do not see that variable: it is not theirs, and a check that
tries the tool behind it (check-mergetrain) would fail of it. Such a run's time
is kept nowhere, or five of them would put the limit of a whole
run under what it takes. tools/merge-train.py gives its Docker half a record of its own, as a check
in Ubuntu on this Mac's Docker takes longer than here.

--preflight [S] (make preflight) runs only the checks whose usual time is
under S seconds (PREFLIGHT_UNDER, 60), every check no run has timed yet,
and with --touched BASE every check the changes since BASE touch however
long it takes (tools/checkdeps.py: what each reads, from make's database),
which make preflight then runs in Ubuntu too (tools/linux-run.py): 395 of the 412 of 2026-12-13, 33 minutes of one core's work, which is
a few minutes on every core, where the whole suite takes over half an hour.
Five of seven failures in one night's trains were checks that fail in under
three seconds, each found at the end of a 75-minute train; the train runs
this first (tools/merge-train.py) and stops at its failures, all of them said
at once. A pull request is ready for a train once make preflight passes on
main with it merged. The rest of the checks still run in the train's make
check: the preflight finds the quick failures early, it replaces nothing.

--declared WHAT runs only the checks that say "#@ WHAT": make check-handhelds
is --declared handhelds, for a pull request that adds a handheld or a row of
one.

Every check is headless: SDL_VIDEODRIVER=dummy is in its environment
(HEADLESS), so no launcher, Diatom or other SDL program a check starts opens
a window on the desktop of whoever is using the computer. That is all it
changes. ZYPEROS_HEADLESS, which also turns the launcher's desk mode and its
sounds off, stays each check's own to set, as each did before; so does
SDL_RENDER_DRIVER: named, SDL builds the renderer another way than desk
mode's own fall back to software in a window with no GPU, and
check-mp4quit's first shot of the home came out black (2026-12-13). Desk
mode's checks set ZYPEROS_DESK_FORCE (desk mode in the dummy window,
src/device/desk.c); a check that started the launcher with no driver at all
put desk mode's window on the Mac's desktop. One that says "#@ headless: no"
runs without it. The Makefile exports the same to a check run alone (make
check-NAME).

A run that goes on from one that stopped (CHECK_GO_ON=LOG in the environment,
or --go-on LOG; LOG is what the stopped run printed): the checks that passed
there are not run again, the ones with no verdict are. A run says what it is on
a line of its own as it starts ("check-run: this run: {...}": the tree, the
computer, the system and its compiler, this file's sum, the list it was given
and what make was told), and each check's verdict as that check ends, so a run
that was killed, or whose computer went off, left a true record up to its last
whole line. It goes on only when all of that is the same as now, to the letter:
another tree or one with changes not committed, another computer, another
image or compiler, another runner, refuse it (exit 2) before anything runs.
A check counts as passed there only by its own "ok" line in the run of this
very list; one that was stopped at its time limit, never started or has no
whole line runs now. One that FAILED there of itself refuses the whole thing:
its cause comes first, a second try is no repair. A run that went on once is
not gone on from again, and a release's gate (CHECK_RELEASE_GATE set) never
goes on: there the whole run is made again. The train holds the two logs
together to the tree's list (tools/merge-train.py).

A check that leaves something out, all of itself or a part, says so on a line
of its own: "skipped: WHAT, WHY" ("skipped: two joins at once, no flock on
this computer"). A check that passed and said so is named at the end, one
"skip" line each, with every part it left out in those same words: a skip is
a pass that checked less, never a silent one. The older forms are read too
("check-gblink: skipped, no Gambatte built for this computer", "skip: no
flac"), an "ok" line's own words aside, and said in the one form.
tools/check-run-check.py (check-checkrun) holds the checks to it: one that
looks for a tool, a system or root and has no such line fails there.

Two checks never share a file: each writes its own build-native/ folder or a
temp path with its process id in it (Makefile, check-* rules), and Hare's
listen on ports the kernel picks. A check that needs the network or a device
is not in the list.
"""
import argparse
import contextlib
import ctypes
import fcntl
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import signal
import stat
import statistics
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import calm  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
LOGS = ROOT / 'build-native' / 'check-logs'
TIMES = LOGS / 'times.tsv'
# CI's own times, for the parts: a runner has no last run
CI_TIMES = ROOT / 'tools' / 'check-times.tsv'
# A check the table has not met yet: as long as a middling one
NEW_CHECK = 15.0

# In every part, each doing its own share (CHECK_SHARD=I/N)
SPLIT = {'check-i18n-shots'}

# What each check says of itself: mk/checks/NAME.mk's "#@ word: value" lines
DECL_DIR = ROOT / 'mk' / 'checks'
DECL = re.compile(r'^#@\s*([a-z-]+)\s*(?::\s*(.*?))?\s*$')
SLOTS_RE = re.compile(r'(all|[1-9]\d*)(?:\s+if\s+([A-Z][A-Z0-9_]*))?')

CACHE = (Path.home() / 'Library/Caches/ZyperOS' if sys.platform == 'darwin' else
         Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache') / 'zyperos')
SLOTS_DIR = Path(os.environ.get('CHECK_HEAVY_DIR') or CACHE / 'heavy-slots')

# The time limits: LIMIT_TIMES its longest time on record, LIMIT_FLOOR s at
# least, NEW_LIMIT with none; past it, QUIET s with nothing written is a
# hang, and HARD_TIMES the limit (HARD_FLOOR s at least) is one whatever is
# written; GRACE s between TERM and KILL
LIMIT_TIMES = 3.0
LIMIT_FLOOR = 120.0
NEW_LIMIT = 3600.0
QUIET = 120.0
HARD_TIMES = 3.0
HARD_FLOOR = 3600.0
GRACE = 5.0
# This user's record: the last RECORD passing times of each check
RECORD_FILE = Path(os.environ.get('CHECK_TIMES_FILE') or CACHE / 'check-times.tsv')
RECORD = 5
PREFLIGHT_UNDER = 60.0

# No window on anyone's desktop: every check's environment, unless it says
# "#@ headless: no"
HEADLESS = {'SDL_VIDEODRIVER': 'dummy'}
# A Python check's lines in its log as it says them, not in one block at its
# end: a check still writing is not a hang (watch); and a Python process's
# stacks written out when it is aborted, as a hang is before it is stopped
# (snapshot)
SAID = {'PYTHONUNBUFFERED': '1', 'PYTHONFAULTHANDLER': '1'}
# The processes of a hang sampled for their stacks (a Mac's sample), at most
SAMPLES = 4

# A line saying a check (or a part of it) skipped: not a test's own "ok ..."
# line, nor a recipe echoed into the log, nor a count of none ("0 skipped")
SKIPPED = re.compile(r'^(?!\s*(?:ok|PASS|FAIL|pass|fail)\b)(?!.*\becho\b)(?!.*\b0 skipped\b)'
                     r'(?:.*\bskipped\b|\s*\(?(?:[\w./-]+: )?skip\b(?!\s+check-)).*$', re.M)
# Its parts: whose line it is, what was left out where that is said before the
# word, and what comes after it
SKIP_PARTS = re.compile(r'^(?:([\w./-]+): )?(.*?)\s*\bskip(?:ped)?\b[\s:,-]*(.*)$')
# How a check is run (tools/check-run-check.py runs a stand-in)
MAKE = ['make', '--no-print-directory']


# ---- a run that goes on from one that stopped -----------------------------------------
# The line a run says of itself as it starts, and what must be the same, to
# the letter, for another run to go on from it
THIS_RUN = 'check-run: this run: '
SAME = (('tree', 'the tree'), ('computer', 'the computer'), ('image', 'the system, its compiler or its Python'),
        ('tool', 'tools/check-run.py'))
# The log to go on from, and what a release's gate sets: there no run goes on
GO_ON = 'CHECK_GO_ON'
# Where that run's checks' logs are, when not in this folder (a gate that
# goes on in a worktree of its own)
GO_ON_LOGS = 'CHECK_GO_ON_LOGS'
RELEASE = 'CHECK_RELEASE_GATE'
# What a launcher of a container says of the computer and the image it runs
# in: the container's own name is another one every run
COMPUTER = 'CHECK_RUN_COMPUTER'
IMAGE = 'CHECK_RUN_IMAGE'
# A check's verdict as the run says it, a whole line
VERDICT = re.compile(r'^(ok  |FAIL) (\S+) +[\d.]+ s(?:  \(waited [^)]*\))?(?:  \((.*)\))?$')
# A failed check's line that says it has no verdict of its own: it runs again
NO_VERDICT = ('timed out after ', 'never ran', 'not run to its end', 'its heavy slot')
# Where a run's verdicts end: its failed checks' logs come next, whose own
# lines may look like a verdict (check-checkrun's stand-ins)
VERDICTS_END = re.compile(r'^=== \S+ \(.*\) ===$|^\d+ checks in [\d.]+ s with ')
RAN_SAID = re.compile(r'^ran: \d+ of \d+ checks$')
SKIP_SAID = re.compile(r'^skip (\S+)\s+(.*)$')
WENT_ON = 'check-run: going on from '
TAKEN = 'check-run: passed there, not run again: '


def tree_now():
    """The tree's name in git, and '' when it has changes that are not
    committed or is no repository: such a tree has no name to hold a run to.
    git status reads a file again when it is as new as git's own index (it
    cannot trust the times then), so in a tree made and committed this
    second the run's start reads files; a gate's tree is minutes old"""
    def git(*args):
        try:
            r = subprocess.run(['git', *args], cwd=ROOT, capture_output=True, text=True, timeout=120)
        except (OSError, subprocess.TimeoutExpired):
            return None
        return r.stdout.strip() if r.returncode == 0 else None
    tree, changed = git('rev-parse', 'HEAD^{tree}'), git('--no-optional-locks', 'status', '--porcelain', '--untracked-files=no')
    return tree if tree and changed == '' else ''


def computer_now():
    """This computer, as a sum of its name, system and processor (its name
    is nobody's to read in a log); '' in a container whose launcher did not
    say which computer it is on"""
    name = os.environ.get(COMPUTER) or ('' if os.path.exists('/.dockerenv') else platform.node())
    if not name:
        return ''
    return hashlib.sha256('\n'.join((name, platform.system(), platform.machine())).encode()).hexdigest()[:16]


def image_now():
    """The system the checks run on: its version, the compiler's and
    Python's own first words, and the image's tag where a launcher gave it"""
    def first(*cmd):
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
            return (r.stdout or r.stderr).strip().splitlines()[0].strip()
        except (OSError, subprocess.TimeoutExpired, IndexError):
            return 'none'
    if sys.platform == 'darwin':
        system = 'macOS ' + platform.mac_ver()[0]
    else:
        try:
            system = re.search(r'^PRETTY_NAME="?([^"\n]*)', Path('/etc/os-release').read_text(), re.M).group(1)
        except (OSError, AttributeError):
            system = platform.system() + ' ' + platform.release()
    return ' | '.join(filter(None, (os.environ.get(IMAGE, ''), system, first('cc', '--version'),
                                    'Python ' + platform.python_version())))


def tool_now():
    """This file, by its sum"""
    return hashlib.sha256(Path(__file__).read_bytes()).hexdigest()[:16]


def make_said(env):
    """What make was told on its command line (SHOTS_PART=2/2), from
    MAKEFLAGS, in order of name: a run with another part of the pictures, or
    another flag, is another run"""
    # An older make gives the variables alone, with no "--" before them
    words = re.split(r'(?:^|\s)--(?:\s|$)', env.get('MAKEFLAGS') or '', maxsplit=1)
    return sorted(w for w in words[-1].split() if re.match(r'[A-Za-z_][A-Za-z0-9_]*=', w))


def this_run(checks, env):
    """What a run is, for the line it says as it starts"""
    return {'v': 1, 'tree': tree_now(), 'computer': computer_now(), 'image': image_now(),
            'tool': tool_now(),
            'list': hashlib.sha256('\n'.join(checks).encode()).hexdigest()[:16], 'n': len(checks),
            'flags': make_said(env) + sorted(f'{k}={env[k]}' for k in ('CHECK_SHARD', 'SHOTS_PART', 'SHOTS_ENGLISH')
                                             if env.get(k)),
            'went_on': False}


def read_run(path, mine, checks):
    """A stopped run's log, read for a run that goes on from it: (passed,
    why, ended, skips). passed: the checks of this run's list with their own
    "ok" line in that log's run of this list. why: '' or the reason nothing
    may go on from it, said before anything runs. ended: that run came to
    its own end (its count is there), so what it said after it is whole.
    skips: the checks it said skipped, each with what it said.

    Only whole lines count: one cut in half (the run was killed as it wrote,
    the computer went off) is no line, so its check has no verdict and runs
    now. Verdicts are read up to where the run's failed checks' logs begin."""
    try:
        data = Path(path).read_bytes()
    except OSError as e:
        return set(), f'it cannot be read ({e})', False, {}
    text = data.decode(errors='replace')
    lines = text.split('\n')[:-1]    # what follows the last newline is no whole line
    for key, what in SAME:
        if not mine.get(key):
            return set(), {'tree': 'this tree has changes that are not committed, or is no git repository',
                           'computer': f'this run does not know which computer it is on ({COMPUTER} is not set '
                                       'in its container)'}.get(key, f'this run cannot say {what}'), False, {}
    heads, ours, passed, failed, cur, at = 0, 0, set(), [], None, ''
    ended, skips = False, {}
    names = set(checks)
    for line in lines:
        if line.startswith(THIS_RUN):
            try:
                cur = json.loads(line[len(THIS_RUN):])
                if not isinstance(cur, dict):
                    raise ValueError('not a record')
            except ValueError:
                return set(), 'a line of it that says what a run is cannot be read', False, {}
            heads += 1
            for key, what in SAME:
                if cur.get(key) != mine[key]:
                    return set(), f'{what} is another one: there {cur.get(key) or "none"!r}, here {mine[key]!r}', False, {}
            at = 'verdicts' if cur.get('list') == mine['list'] and cur.get('flags') == mine['flags'] else ''
            if at:
                if cur.get('went_on'):
                    return set(), 'that run went on once already: the whole run is made again', False, {}
                ours += 1
            continue
        if not at:
            continue
        end = VERDICTS_END.match(line)
        if end:
            at = 'logs' if line.startswith('===') else 'end'
            continue
        if at == 'end':
            # What the run said once its checks were over: its count, then
            # the checks that skipped
            m = SKIP_SAID.match(line)
            if RAN_SAID.match(line):
                ended = True
            elif m and m.group(1) in names:
                skips[m.group(1)] = m.group(2)
        if at != 'verdicts':
            continue
        m = VERDICT.match(line)
        if not m or m.group(2) not in names:
            continue
        if m.group(1) == 'ok  ':
            passed.add(m.group(2))
        elif not (m.group(3) or '').startswith(NO_VERDICT):
            failed.append(m.group(2))
    if not heads:
        return set(), 'no line of it says what the run was (a run of an older tools/check-run.py)', False, {}
    if ours > 1:
        return set(), 'this list ran more than once in it', False, {}
    if failed:
        return set(), 'failed there of itself, its cause comes first: ' + ' '.join(dict.fromkeys(failed)), False, {}
    return passed - set(failed), '', ended, skips


def read_times(path):
    try:
        rows = (line.split('\t') for line in path.read_text().splitlines())
        return {r[0]: float(r[1]) for r in rows if len(r) == 2}
    except (OSError, ValueError):
        return {}


def read_record(path):
    """This user's record: each check's last passing times, the newest first"""
    got = {}
    try:
        for line in path.read_text().splitlines():
            name, _, said = line.partition('\t')
            try:
                got[name] = [float(t) for t in said.split()][:RECORD]
            except ValueError:
                continue
    except OSError:
        pass
    return {c: t for c, t in got.items() if t}


def add_to_record(path, took):
    """took's times put first in the record, under a lock: other runs, in
    other worktrees, write it too"""
    if not took:
        return
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        with open(path.with_name(path.name + '.lock'), 'a') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            rec = read_record(path)
            for c, t in took.items():
                rec[c] = ([round(t, 2)] + rec.get(c, []))[:RECORD]
            fd, tmp = tempfile.mkstemp(prefix='.check-times-', dir=path.parent)
            with os.fdopen(fd, 'w') as f:
                f.write(''.join(f'{c}\t{" ".join("%g" % t for t in rec[c])}\n' for c in sorted(rec)))
            os.replace(tmp, path)
    except OSError as e:
        print(f'check-run: could not keep the times in {path}: {e}', file=sys.stderr)


class Times:
    """A check's times on record: this user's record of passing runs, this
    worktree's last run, CI's table"""

    def __init__(self, record, last, ci, on_ci):
        self.record, self.last, self.ci, self.on_ci = record, last, ci, on_ci

    def usual(self, check):
        if self.record.get(check):
            return statistics.median(self.record[check])
        if check in self.last:
            return self.last[check]
        return self.ci.get(check)

    def limit(self, check, decl):
        if 'limit' in decl:
            return float(decl['limit'])
        seen = list(self.record.get(check, []))
        if check in self.last:
            seen.append(self.last[check])
        if self.on_ci and check in self.ci:
            seen.append(self.ci[check])
        return max(LIMIT_FLOOR, LIMIT_TIMES * max(seen)) if seen else NEW_LIMIT


def flag_set(name):
    """A make variable given on the command line or in the environment"""
    if os.environ.get(name):
        return True
    return bool(re.search(r'(^|\s)%s=\S' % name, os.environ.get('MAKEFLAGS', '')))


def without(env, flag):
    """The environment with that make variable in neither place flag_set looks"""
    env = {k: v for k, v in env.items() if k != flag}
    if 'MAKEFLAGS' in env:
        env['MAKEFLAGS'] = re.sub(r'(^|\s)%s=(\\.|\S)*' % flag, '', env['MAKEFLAGS'])
    return env


def declared(check):
    """What mk/checks/CHECK.mk says of CHECK: {word: value}, a word with no
    value True"""
    try:
        text = (DECL_DIR / f'{check}.mk').read_text()
    except OSError:
        return {}
    got = {}
    for line in text.splitlines():
        m = DECL.match(line)
        if m:
            got[m.group(1)] = True if m.group(2) is None else m.group(2)
    return got


def declaration_problems(check, decl):
    """What is wrong with what CHECK says of itself, a line each"""
    bad = []
    where = f'mk/checks/{check}.mk'
    for word, value in decl.items():
        if word == 'slots':
            if value is True or not SLOTS_RE.fullmatch(value):
                bad.append(f'{where}: "#@ slots: {value}" is not a number of slots or "all" '
                           f'(and "if FLAG")')
        elif word == 'limit':
            try:
                if value is True or float(value) <= 0:
                    raise ValueError
            except ValueError:
                bad.append(f'{where}: "#@ limit: {value}" is not a number of seconds')
        elif word == 'short':
            if value is True or not re.fullmatch(r'[A-Z][A-Z0-9_]*', value):
                bad.append(f'{where}: "#@ short: {value}" is not a make variable')
        elif word == 'handhelds':
            if value is not True:
                bad.append(f'{where}: "#@ handhelds" takes no value')
        elif word == 'headless':
            if value != 'no':
                bad.append(f'{where}: "#@ headless" is only ever "#@ headless: no"')
        elif word == 'quiet':
            if value is not True:
                bad.append(f'{where}: "#@ quiet" takes no value')
        elif word == 'skips':
            if value is True or not set(value.split()) <= {'mac', 'linux'}:
                bad.append(f'{where}: "#@ skips: {value}" is not "mac", "linux" or "mac linux"')
        else:
            bad.append(f'{where}: "#@ {word}" is not something a check says of itself '
                       f'(slots, limit, short, handhelds, headless, quiet, skips)')
    return bad


def slots_wanted(decl, count):
    """How many of count slots a check holds: 0, one, or more, by its
    "#@ slots" (its FLAG set, for one with "if FLAG")"""
    m = SLOTS_RE.fullmatch(decl.get('slots') or '') if decl.get('slots') is not True else None
    if not m or count <= 0:
        return 0
    n, flag = m.groups()
    if flag and not flag_set(flag):
        return 0
    return count if n == 'all' else min(int(n), count)


def check_env(base, decl):
    """A check's environment: headless, unless it says it is not, and its
    Python's lines unbuffered"""
    env = dict(base, **SAID)
    if decl.get('headless') == 'no':
        for k in HEADLESS:
            env.pop(k, None)
    else:
        env.update(HEADLESS)
    return env


def parse_shard(s):
    m = re.fullmatch(r'(\d+)/(\d+)', s or '')
    if not m or not 1 <= int(m.group(1)) <= int(m.group(2)):
        raise argparse.ArgumentTypeError(f'a shard is I/N with 1 <= I <= N, not {s!r}')
    return int(m.group(1)), int(m.group(2))


def shard(checks, i, n, times):
    """The I-th of N parts of checks, in their own order: the SPLIT ones and
    those dealt to it, longest first, each to the part with the least time so
    far (the lowest part on a tie). Depends on nothing but the list and the
    table, so every part deals the same."""
    rest = sorted((c for c in checks if c not in SPLIT), key=lambda c: (-times.get(c, NEW_CHECK), c))
    loads = [0.0] * n
    mine = {c for c in checks if c in SPLIT}
    for c in rest:
        k = min(range(n), key=lambda k: (loads[k], k))
        loads[k] += times.get(c, NEW_CHECK)
        if k == i - 1:
            mine.add(c)
    return [c for c in checks if c in mine]


class Refused(Exception):
    pass


class Slots:
    """CHECK_HEAVY_SLOTS locks in SLOTS_DIR, one heavy check each, shared by
    every run of this user on the computer. flock: let go when the holder
    ends, however. The folder is made 0700 and must be the user's own and
    written by nobody else, a slot a plain file of the user's opened with
    O_NOFOLLOW: a folder or link another user planted is refused (Refused),
    never written through."""

    def __init__(self, count, where=None):
        self.count, self.where = count, Path(where or SLOTS_DIR)

    def folder(self):
        self.where.mkdir(mode=0o700, parents=True, exist_ok=True)
        st = os.lstat(self.where)
        if not stat.S_ISDIR(st.st_mode) or st.st_uid != os.getuid() or st.st_mode & 0o022:
            raise Refused(f'{self.where} is not a folder of this user\'s that only it writes '
                          f'(owner {st.st_uid}, mode {stat.filemode(st.st_mode)}): remove it, or set '
                          f'CHECK_HEAVY_DIR')
        return self.where

    def open_slot(self, k):
        path = self.folder() / f'slot-{k}'
        try:
            fd = os.open(path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
        except OSError as e:
            raise Refused(f'{path}: {e.strerror} (a link, or not this user\'s)') from e
        st = os.fstat(fd)
        if not stat.S_ISREG(st.st_mode) or st.st_uid != os.getuid():
            os.close(fd)
            raise Refused(f'{path} is not a plain file of this user\'s')
        return os.fdopen(fd, 'r+')

    def take(self, check, n=1):
        """n slots held, all at once: an open file for one, a list of them
        for more; or None while fewer than n are free, and then none held"""
        if self.count <= 0:
            return True
        n = max(1, min(n, self.count))
        held = []
        try:
            for k in range(1, self.count + 1):
                if len(held) == n:
                    break
                f = self.open_slot(k)
                try:
                    fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except OSError:
                    f.close()
                    continue
                held.append(f)
        except BaseException:
            self.let_go(held)
            raise
        if len(held) < n:
            self.let_go(held)
            return None
        for f in held:
            f.seek(0)
            f.truncate()
            f.write(f'{check} pid {os.getpid()} in {ROOT} since {time.strftime("%H:%M:%S")}\n')
            f.flush()
        return held if n > 1 else held[0]

    def let_go(self, held):
        """Slots locked a moment ago and never written: as they were"""
        for f in held:
            fcntl.flock(f, fcntl.LOCK_UN)
            f.close()

    def give(self, f):
        if f is True or f is None:
            return
        for one in f if isinstance(f, list) else [f]:
            one.seek(0)
            one.truncate()
            one.write('free\n')
            one.flush()
            fcntl.flock(one, fcntl.LOCK_UN)
            one.close()

    def holders(self):
        said = []
        for k in range(1, self.count + 1):
            try:
                with self.open_slot(k) as f:
                    said.append(f.read().strip())
            except (OSError, Refused):
                pass
        return [s for s in said if s and s != 'free']


class Swap(ctypes.Structure):
    """macOS's struct xsw_usage (sys/sysctl.h)"""
    _fields_ = [('total', ctypes.c_uint64), ('avail', ctypes.c_uint64), ('used', ctypes.c_uint64),
                ('pagesize', ctypes.c_uint32), ('encrypted', ctypes.c_bool)]


def sysctl(name, kind=ctypes.c_uint64):
    """macOS's own number of that name, with no program started for it: on the
    computer it is asked about, starting one can take seconds"""
    got = kind()
    size = ctypes.c_size_t(ctypes.sizeof(got))
    if ctypes.CDLL(None, use_errno=True).sysctlbyname(name.encode(), ctypes.byref(got), ctypes.byref(size), None, 0):
        raise OSError(ctypes.get_errno(), name)
    return got


def fullness():
    """The computer's memory and load now, in words. What cannot be read is
    said and fails nothing"""
    GIB = 2 ** 30
    try:
        if sys.platform == 'darwin':
            swap = sysctl('vm.swapusage', Swap)
            total, free = sysctl('hw.memsize').value, sysctl('vm.page_free_count').value * sysctl('hw.pagesize').value
            packed = f', {sysctl("vm.compressor_bytes_used").value / GIB:.1f} GB compressed'
            swap_total, swap_used = swap.total, swap.used
        else:
            info = {l.split(':')[0]: int(l.split()[1]) * 1024 for l in Path('/proc/meminfo').read_text().splitlines()}
            total, free, packed = info['MemTotal'], info['MemAvailable'], ''
            swap_total, swap_used = info['SwapTotal'], info['SwapTotal'] - info['SwapFree']
        return (f'{free / GIB:.1f} of {total / GIB:.0f} GB free{packed}, '
                f'{swap_used / GIB:.1f} of {swap_total / GIB:.1f} GB of swap used, load {os.getloadavg()[0]:.0f}')
    except (OSError, AttributeError, KeyError, ValueError, IndexError) as e:
        return f'not known ({type(e).__name__}: {e})'


def under(pid):
    """pid and every process under it, its children's children too, from
    their parents' ids (/proc on Linux, ps elsewhere)"""
    kids = {}
    if os.path.isdir('/proc/self'):
        for d in os.listdir('/proc'):
            if d.isdigit():
                try:
                    with open(f'/proc/{d}/stat') as f:
                        ppid = int(f.read().rsplit(')', 1)[1].split()[1])
                except (OSError, IndexError, ValueError):
                    continue
                kids.setdefault(ppid, []).append(int(d))
    else:
        r = subprocess.run(['ps', '-A', '-o', 'pid=', '-o', 'ppid='], capture_output=True, text=True)
        for line in r.stdout.splitlines():
            p = line.split()
            if len(p) == 2 and p[0].isdigit() and p[1].isdigit():
                kids.setdefault(int(p[1]), []).append(int(p[0]))
    got, todo = [], [pid]
    while todo:
        p = todo.pop()
        got.append(p)
        todo += kids.get(p, [])
    return got


def snapshot(p, log):
    """What a hung check was doing, written to its log before it is
    stopped: each process under its make (its parent, state, what it waits
    in, how long it has run, its command); a Mac's sample of the stacks of
    the ones at the ends of the tree (SAMPLES at most; one of Apple's or a
    hardened program says why it cannot); on Linux each one's wchan and
    syscall. Then each Python process is aborted, and with
    PYTHONFAULTHANDLER (check_env) it writes every thread's stack to its
    stderr, this log for the most of them. A hang of check-flacdec, which
    writes nothing until its end, said nothing of where it waited
    (2026-12-13)"""
    pids = under(p.pid)
    say = ['', 'check-run: what it was doing as it was stopped:']
    try:
        r = subprocess.run(['ps', '-o', 'pid=,ppid=,stat=,wchan=,etime=,command=', '-p', ','.join(map(str, pids))],
                           capture_output=True, text=True, timeout=15)
        rows = [l for l in r.stdout.splitlines() if l.strip()]
    except (OSError, subprocess.TimeoutExpired) as e:
        rows = []
        say.append(f'  (ps: {e})')
    say += ['  pid ppid stat wchan elapsed command'] + ['  ' + l.strip() for l in rows]
    cmd = {int(l.split()[0]): l.split(None, 5)[5] if len(l.split(None, 5)) > 5 else '' for l in rows}
    parents = {int(l.split()[1]) for l in rows}
    python = [q for q in pids if 'python' in os.path.basename(cmd.get(q, '').split(' ')[0]).lower()]
    ends = [q for q in pids if q not in parents and q not in python and q in cmd]
    if sys.platform == 'darwin':
        for q in ends[:SAMPLES]:
            with tempfile.NamedTemporaryFile(prefix='check-run-sample-', suffix='.txt') as f:
                try:
                    r = subprocess.run(['sample', str(q), '1', '-mayDie', '-file', f.name],
                                       capture_output=True, text=True, timeout=30)
                    text = Path(f.name).read_text(errors='replace')
                except (OSError, subprocess.TimeoutExpired) as e:
                    r, text = None, str(e)
            graph = text.split('Call graph:', 1)
            say.append(f'  -- {q} ({cmd.get(q, "")[:80]}): its stacks for a second (sample)')
            if len(graph) == 2:
                say += ['  ' + l for l in graph[1].split('Binary Images:', 1)[0].splitlines()[:80]]
            else:
                say.append('  ' + ((r.stdout + r.stderr).strip().splitlines() or ['no sample'])[0] if r else '  ' + text)
    elif os.path.isdir('/proc/self'):
        for q in ends[:SAMPLES * 4]:
            got = []
            for f in ('wchan', 'syscall', 'stack'):
                try:
                    got.append(f'{f}: ' + Path(f'/proc/{q}/{f}').read_text(errors='replace').strip().replace('\n', ' | '))
                except OSError:
                    pass
            say.append(f'  -- {q} ({cmd.get(q, "")[:80]}): ' + '; '.join(got))
    if python:
        say.append(f'  -- the Python ones aborted for their stacks (below, from their own stderr): '
                   + ' '.join(map(str, python)))
    log.write(('\n'.join(say) + '\n').encode(errors='replace'))
    log.flush()
    for q in python:
        try:
            os.kill(q, signal.SIGABRT)
        except OSError:
            pass
    end = time.monotonic() + 3
    while python and time.monotonic() < end and any(alive(q) for q in python):
        time.sleep(0.05)


def alive(q):
    try:
        os.kill(q, 0)
        return True
    except OSError:
        return False


def stop_tree(p):
    """A check's make, its process group and every process under it ended:
    TERM, then KILL to what is left GRACE s later. A process that left the
    group (a session of its own) is still under make, so found by its
    parents' ids before anything is signalled"""
    pids = under(p.pid)

    def send(sig):
        try:
            os.killpg(p.pid, sig)
        except OSError:
            pass
        for q in pids:
            try:
                os.kill(q, sig)
            except OSError:
                pass
    send(signal.SIGTERM)
    try:
        p.wait(timeout=GRACE)
    except subprocess.TimeoutExpired:
        pass
    pids = list(dict.fromkeys(pids + (under(p.pid) if p.poll() is None else [])))
    send(signal.SIGKILL)
    p.wait()


def watch(p, log, t0, limit, silent=None):
    """p's exit status, None and None; or, for a hang, p stopped (stop_tree),
    what made it one (past its limit with nothing written to its log for
    QUIET s, or past HARD_TIMES its limit) and how long it had run by then:
    its snapshot and its stop come after, and call ps, which took 4.5 s a
    call on a Mac at a load of 97 (0.1 s at 20). The longest time it wrote
    nothing, to the second, goes into the list silent: from t0 to its first
    line and from its last to its end too"""
    hard = max(HARD_FLOOR, HARD_TIMES * limit)
    size, wrote, still = 0, t0, 0.0
    while True:
        try:
            rc = p.wait(timeout=1.0)
            if silent is not None:
                silent.append(max(still, time.monotonic() - wrote))
            return rc, None, None
        except subprocess.TimeoutExpired:
            pass
        now = time.monotonic()
        grown = os.fstat(log.fileno()).st_size
        if grown != size:
            still = max(still, now - wrote)
            size, wrote = grown, now
        if now - t0 >= hard:
            why = f'past its hard limit, {hard:.0f} s'
        elif now - t0 >= limit and now - wrote >= QUIET:
            why = f'nothing written for {now - wrote:.0f} s past its limit'
        else:
            continue
        snapshot(p, log)
        stop_tree(p)
        return p.returncode, why, now - t0


def skip_words(log):
    """What a check's log says it left out: every part, once each, in one form
    ("skipped: WHAT, WHY; WHAT, WHY"), or '' for a check that ran whole"""
    parts = []
    for m in SKIPPED.finditer(log):
        line = m.group(0).strip()
        if line.startswith('(') and line.endswith(')'):
            line = line[1:-1]
        what, why = SKIP_PARTS.match(line).groups()[1:]
        if why.startswith('(') and why.endswith(')'):
            why = why[1:-1]
        said = ', '.join(w for w in (what.rstrip(' :,;'), why.strip()) if w) or 'it does not say what'
        if said not in parts:
            parts.append(said)
    return 'skipped: ' + '; '.join(parts) if parts else ''


def skipped(checks, failed):
    """Each check that passed and said it skipped, with all that it left out"""
    got = []
    for c in checks:
        if c in failed:
            continue
        try:
            said = skip_words((LOGS / f'{c}.log').read_text(errors='replace'))
        except OSError:
            continue
        if said:
            got.append((c, said))
    return got


def first_said(check):
    """Why a check failed, a line: its log's first with FAIL in it, else its
    last that is not make's own"""
    try:
        lines = [l.strip() for l in (LOGS / f'{check}.log').read_text(errors='replace').splitlines() if l.strip()]
    except OSError:
        return ''
    line = next((l for l in lines if 'FAIL' in l), None) or \
        next((l for l in reversed(lines) if not re.match(r'make(\[\d+\])?: ', l)), '')
    return line[:300]


def times_from(logs):
    """CI's per-check times from its job logs into tools/check-times.tsv; a
    check in more than one log (a SPLIT one) at its longest"""
    got = {}
    for name in logs:
        text = sys.stdin.read() if name == '-' else Path(name).read_text(errors='replace')
        for m in re.finditer(r'(?:ok  |FAIL) (\S+)\s+([\d.]+) s(?:  \(waited .*\))?\s*$', text, re.M):
            got[m.group(1)] = max(got.get(m.group(1), 0.0), float(m.group(2)))
    if not got:
        print('check-run: no "ok  check-x  12.3 s" lines in ' + ', '.join(logs), file=sys.stderr)
        return 1
    CI_TIMES.write_text(''.join(f'{c}\t{got[c]:.1f}\n' for c in sorted(got)))
    print(f'check-run: wrote {CI_TIMES.relative_to(ROOT)}: {len(got)} checks, '
          f'{sum(got.values()):.0f} s in all')
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('-j', type=int, default=int(os.environ.get('CHECK_JOBS') or 0) or os.cpu_count() or 4)
    ap.add_argument('--shard', type=parse_shard, help='I/N: the I-th of N parts (CI)')
    ap.add_argument('--preflight', type=float, nargs='?', const=PREFLIGHT_UNDER, metavar='S',
                    help='only the checks whose usual time is under S seconds (60), and the new ones')
    ap.add_argument('--say-touched', metavar='FILE', help=argparse.SUPPRESS)
    ap.add_argument('--touched', metavar='BASE',
                    help='with --preflight: and every check the changes since BASE touch, however long')
    ap.add_argument('--declared', metavar='WHAT', help='only the checks that say "#@ WHAT"')
    ap.add_argument('--times-from', nargs='+', metavar='LOG', help="write tools/check-times.tsv from CI's logs")
    ap.add_argument('--go-on', metavar='LOG',
                    help=f'go on from the run that printed LOG and stopped: its passed checks are not run again ({GO_ON})')
    ap.add_argument('checks', nargs='*')
    a = ap.parse_args(argv)
    if a.times_from:
        return times_from(a.times_from)
    if not a.checks:
        ap.error('no checks')

    decl = {c: declared(c) for c in a.checks}
    bad = [b for c in a.checks for b in declaration_problems(c, decl[c])]
    if bad:
        for b in bad:
            print(f'check-run: {b}', file=sys.stderr)
        return 2
    on_ci = bool(os.environ.get('CI'))
    known = Times(read_record(RECORD_FILE), read_times(TIMES), read_times(CI_TIMES), on_ci)

    checks = a.checks
    env = dict(os.environ)
    env.pop(calm.BOX, None)     # this run's own, not a stand-in run's in a check
    # This run's own too: a check that runs the runner itself goes on from nothing
    go_on = a.go_on or env.pop(GO_ON, None) or None
    env.pop(GO_ON, None)
    env.pop(GO_ON_LOGS, None)
    if a.declared:
        checks = [c for c in checks if decl[c].get(a.declared) is True]
        print(f'check-run: the {len(checks)} checks that say "#@ {a.declared}"', flush=True)
        if not checks:
            return 0
    if a.preflight is not None:
        # And the checks the change touches, whatever they take (the
        # Linux half gets the Mac half's list: PREFLIGHT_CHECKS)
        extra = set(os.environ.get('PREFLIGHT_CHECKS', '').split()) & set(checks)
        if a.touched:
            sys.path.insert(0, str(ROOT / 'tools'))
            import checkdeps
            files = checkdeps.changed(a.touched)
            if files is None:
                print(f'check-run: preflight: no common commit with {a.touched}: the quick checks alone',
                      flush=True)
            else:
                extra |= set(checkdeps.touched(checks, files, targets_changed=checkdeps.makefile_targets(a.touched)))
        if a.say_touched:
            Path(a.say_touched).parent.mkdir(parents=True, exist_ok=True)
            Path(a.say_touched).write_text(' '.join(sorted(extra)) + '\n')
        left = [c for c in checks if (known.usual(c) or 0.0) >= a.preflight and c not in extra]
        if extra:
            print(f'check-run: preflight: {len(extra)} checks the change touches, however long: '
                  + ' '.join(sorted(extra)), flush=True)
        checks = [c for c in checks if c not in left]
        new = [c for c in checks if known.usual(c) is None]
        print(f'check-run: preflight: the {len(checks)} checks under {a.preflight:g} s'
              + (f' (with {len(new)} no run has timed: {" ".join(new)})' if new else '')
              + f'; {len(left)} left to make check: {" ".join(left)}', flush=True)
    if a.shard:
        i, n = a.shard
        whole = checks
        checks = shard(whole, i, n, read_times(CI_TIMES))
        split = [c for c in checks if c in SPLIT]
        env['CHECK_SHARD'] = f'{i}/{n}'
        print(f'check-run: part {i} of {n}: {len(checks)} of {len(whole)} checks'
              + (f' ({", ".join(split)} its own part {i}/{n})' if split else ''), flush=True)

    # A "#@ short" flag is for the check that says it, not for those beside it
    own_env = {c: env for c in checks}
    for flag in {decl[c]['short'] for c in checks if 'short' in decl[c]}:
        for c in checks:
            if decl[c].get('short') != flag:
                own_env[c] = without(own_env[c], flag)

    # What this run is, said first; and the run it goes on from, held to it
    mine, whole, before_ok, before_skips = this_run(checks, env), list(checks), set(), {}
    if go_on:
        if os.environ.get(RELEASE):
            print(f"check-run: not going on from {go_on}: this is a release's gate ({RELEASE} is set), "
                  'where the whole run is made again', file=sys.stderr)
            return 2
        before_ok, why, ended, before_skips = read_run(go_on, mine, checks)
        if why:
            print(f'check-run: not going on from {go_on}: {why}', file=sys.stderr)
            return 2
        # What a check that passed there said of a skip: in its own log, if
        # that is still here, or in what that run said at its end. With
        # neither (the run was killed, and its logs are not here: another
        # folder, a new container) nobody could say whether it skipped, so
        # it runs now
        # A log counts as that run's own only when it is no newer than
        # what the run printed: another run wrote it since otherwise
        if ended:
            before_skips = {c: said for c, said in before_skips.items() if c in before_ok}
        else:
            there, at = Path(os.environ.get(GO_ON_LOGS) or LOGS), Path(go_on).stat().st_mtime
            own = {}
            for c in before_ok:
                with contextlib.suppress(OSError):
                    if (there / f'{c}.log').stat().st_mtime <= at:
                        own[c] = skip_words((there / f'{c}.log').read_text(errors='replace'))
            before_ok = set(own)
            before_skips = {c: said for c, said in own.items() if said}
        mine['went_on'] = True
    print(THIS_RUN + json.dumps(mine, sort_keys=True), flush=True)
    if go_on:
        checks = [c for c in whole if c not in before_ok]
        sha = hashlib.sha256(Path(go_on).read_bytes()).hexdigest()
        print(f'{WENT_ON}{go_on} (sha256 {sha}): {len(before_ok)} of {len(whole)} checks passed there; '
              f'{len(checks)} run now', flush=True)
        print(TAKEN + ' '.join(c for c in whole if c in before_ok), flush=True)
        if not checks:
            print('\n0 checks in 0.0 s: every check of the list passed there')
            print('ran: 0 of 0 checks')
            for c, said_it in sorted(before_skips.items(), key=lambda s: whole.index(s[0])):
                print(f'skip {c}  {said_it}')
            print('ok: every check passed')
            return 0

    LOGS.mkdir(parents=True, exist_ok=True)
    # The logs of the checks that passed there stay: what they said is read
    # at the end (the skips), and by whoever looks
    for old in LOGS.glob('*.log'):
        if old.stem not in before_ok:
            old.unlink()
    before = read_times(TIMES)
    # Unknown checks first (a new one may be slow), then the slowest usually
    pending = sorted(checks, key=lambda c: -(known.usual(c) if known.usual(c) is not None else float('inf')))
    slots = Slots(0 if on_ci else int(os.environ.get('CHECK_HEAVY_SLOTS') or 2))
    want = {c: slots_wanted(decl[c], slots.count) for c in checks}
    if any(want.values()):
        try:
            slots.folder()
        except (OSError, Refused) as e:
            print(f'check-run: the heavy checks\' slots: {e}', file=sys.stderr)
            return 2
    quiet = {c for c in checks if decl[c].get('quiet') is True}
    if quiet:
        if slots.count > 0:
            for c in quiet:
                want[c] = slots.count
        print(f'check-run: the quiet lane, one at a time once the rest have ended: {" ".join(sorted(quiet))}',
              flush=True)
    limits = {c: known.limit(c, decl[c]) for c in checks}
    lock = threading.Condition()
    took, still, failed, waited, said, timed_out = {}, {}, [], {}, [-60.0], {}
    running, stopping, active, why_not, crowded = {}, [False], [0], {}, {}
    width = max(len(c) for c in checks)
    start = time.monotonic()

    def next_check():
        """The first pending check that can start: any but a heavy one, which
        needs its slots; None when none are left"""
        with lock:
            while pending and not stopping[0]:
                refused = blocked = False
                # The quiet lane's turn: nothing else of the run left or going
                lane = active[0] == 0 and all(p in quiet for p in pending)
                for c in pending:
                    if c in quiet and not lane:
                        continue
                    if not want[c]:
                        pending.remove(c)
                        active[0] += 1
                        return c, None
                    try:
                        held = slots.take(c, want[c])
                    except (OSError, Refused) as e:
                        # Never run past a planted slot: the check fails, said why
                        pending.remove(c)
                        (LOGS / f'{c}.log').write_text(f'check-run: its heavy slot: {e}\n')
                        took[c] = 0.0
                        failed.append(c)
                        print(f'FAIL {c:<{width}}    0.0 s  (its heavy slot: {e})', flush=True)
                        refused = True
                        break
                    if held:
                        pending.remove(c)
                        active[0] += 1
                        return c, held
                    blocked = True
                if refused:
                    continue
                # Only heavy ones (or the quiet lane's) left, their slots
                # taken, or the lane waiting for the rest to end
                t = time.monotonic()
                if blocked and t - said[0] >= 60:
                    said[0] = t
                    print(f'check-run: {", ".join(pending)} waiting for a heavy slot ({slots.where}: '
                          + ('; '.join(slots.holders()) or 'taken') + ')', flush=True)
                for c in pending:
                    if blocked and (c not in quiet or lane):
                        waited.setdefault(c, t)
                lock.wait(2)
            return None, None

    def run(check, held):
        late, beside = False, ''
        try:
            if check in quiet:
                beside = say.on(lambda: stopping[0])
                if stopping[0]:
                    return
            began = fullness()
            t0 = time.monotonic()
            with open(LOGS / f'{check}.log', 'wb') as log:
                p = subprocess.Popen(MAKE + [check], cwd=ROOT, env=check_env(own_env[check], decl[check]),
                                     stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                     start_new_session=True)
                with lock:
                    running[check] = p
                silent = []
                rc, late, ran = watch(p, log, t0, limits[check], silent)
                with lock:
                    running.pop(check, None)
                    if silent:
                        still[check] = silent[0]
            dt = time.monotonic() - t0
            if late:
                usual = known.usual(check)
                timed_out[check] = (f'timed out after {ran:.0f} s, {late} (usual '
                                    + (f'{usual:.0f} s)' if usual is not None else 'none yet: no run has timed it)'))
                with open(LOGS / f'{check}.log', 'a') as log:
                    log.write(f'\ncheck-run: {check} {timed_out[check]}: its limit is {limits[check]:.0f} s; '
                              f'stopped with every process it started (its process group and those under it)\n')
            if beside:
                beside += calm.ALSO if rc else ''
                with open(LOGS / f'{check}.log', 'a') as log:
                    log.write(f'\ncheck-run: {check} measured time, and {beside}\n')
        finally:
            slots.give(held)
        with lock:
            if not late:
                took[check] = dt
            if rc or late or beside:
                failed.append(check)
            if beside:
                crowded[check] = beside
            wait = t0 - waited.get(check, t0)
            wait = f'  (waited {wait:.0f} s for a slot)' if wait >= 1 else ''
            why = f'  ({timed_out[check]})' if late else f'  ({beside})' if beside else ''
            if not stopping[0]:
                # A failure with its reason as it comes, not at the run's end
                # alone; the train says both on (tools/merge-train.py)
                reason = first_said(check) if rc and not late else ''
                print(f'{"FAIL" if rc or late or beside else "ok  "} {check:<{width}} {dt:6.1f} s{wait}{why}'
                      + (f'\n     {check}: {reason}' if reason else ''), flush=True)
                if rc or late or beside:
                    print(f'     {check}: the computer as it began: {began}; as it ended: {fullness()}', flush=True)

    def not_run(check, why):
        """A check that could not be run is a failed one, whatever stopped it:
        said on its line and in its log"""
        with lock:
            p = running.pop(check, None)
            failed.append(check)
            why_not[check] = why
            print(f'FAIL {check:<{width}}    0.0 s  ({why})', flush=True)
        if p is not None:
            stop_tree(p)
        with contextlib.suppress(OSError), open(LOGS / f'{check}.log', 'a') as log:
            log.write(f'\ncheck-run: {check}: {why}\n')

    def worker():
        while True:
            check, held = next_check()
            if check is None:
                return
            try:
                run(check, held)
            except BaseException as e:
                if check not in failed and check not in took:
                    not_run(check, f'not run to its end: {type(e).__name__}: {e}')
            finally:
                with lock:
                    active[0] -= 1
                    lock.notify_all()

    def interrupted(signum, frame):
        raise KeyboardInterrupt
    old = {s: signal.getsignal(s) for s in (signal.SIGTERM, signal.SIGHUP)} \
        if threading.current_thread() is threading.main_thread() else {}
    for s in old:
        signal.signal(s, interrupted)
    threads = [threading.Thread(target=worker, daemon=True) for _ in range(max(1, min(a.j, len(checks))))]
    say = calm.Calm(f'{"a preflight" if a.preflight is not None else "make check"} in {ROOT}', silent=on_ci)
    say.off()
    try:
        for n, t in enumerate(threads):
            try:
                t.start()
            except RuntimeError as e:
                # No room for another thread: those that started run it all
                # (with none, each check is said never to have run, below)
                print(f'check-run: {n} at a time, not {len(threads)}: {e}', flush=True)
                del threads[n:]
                break
        for t in threads:
            while t.is_alive():
                t.join(0.5)
    except KeyboardInterrupt:
        # Stopped (^C, or TERM from a train being stopped): no check is
        # left running, each being in a group of its own
        with lock:
            stopping[0] = True
            pending.clear()
            now = dict(running)
        for p in now.values():
            stop_tree(p)
        print(f'check-run: stopped; {len(now)} running checks stopped with them: {" ".join(now)}',
              file=sys.stderr, flush=True)
        return 130
    finally:
        say.end()
        for s, h in old.items():
            signal.signal(s, h)
    wall = time.monotonic() - start
    # What ran, held to what had to: a check with no verdict is a failed one
    for c in checks:
        if c not in took and c not in failed:
            not_run(c, 'never ran, and nothing said why')

    # This run's times over the last ones: a run of a few checks keeps the
    # rest's. A timed-out check's last time stays: its limit is no time of
    # its own. The record keeps only passing runs
    # and a run of a part of a check's work ("#@ short") is no time of it
    kept = {c: t for c, t in took.items() if not (decl[c].get('short') and flag_set(decl[c]['short']))}
    before.update(kept)
    try:
        TIMES.write_text(''.join(f'{c}\t{before[c]:.2f}\n' for c in sorted(before)))
        add_to_record(RECORD_FILE, {c: t for c, t in kept.items() if c not in failed})
    except OSError as e:
        print(f'check-run: the times of this run not kept: {e}', flush=True)
    for check in sorted(failed, key=checks.index):
        print(f'\n=== {check} ({LOGS / (check + ".log")}) ===')
        try:
            sys.stdout.write((LOGS / f'{check}.log').read_text(errors='replace'))
        except OSError as e:
            print(f'its log cannot be read: {e}')
    slow = sorted(took, key=took.get, reverse=True)[:5]
    print(f'\n{len(checks)} checks in {wall:.1f} s with {a.j} at a time; '
          f'slowest: ' + ', '.join(f'{c} {took[c]:.1f} s' for c in slow))
    mute = sorted(still, key=still.get, reverse=True)[:5]
    if mute:
        print('longest with nothing written: ' + ', '.join(f'{c} {still[c]:.0f} s' for c in mute))
    # Read by the merge train, which holds both numbers to its own list
    print(f'ran: {sum(1 for c in checks if c not in why_not)} of {len(checks)} checks')
    # Of the whole list: a check that passed in the run this one goes on
    # from said its skip there, in a log that is still here
    skips = sorted(skipped(checks, failed) + list(before_skips.items()), key=lambda s: whole.index(s[0]))
    if skips:
        print(f'{len(skips)} passed but said they skipped (all or a part), so checked less here:')
        for c, said_it in skips:
            print(f'skip {c:<{width}}  {said_it}')
            half = 'mac' if sys.platform == 'darwin' else 'linux'
            if a.preflight is not None and half not in str(decl[c].get('skips', '')).split():
                print(f'     {c}: mk/checks/{c}.mk does not say "#@ skips: {half}": a merge train will fail for it')
    if failed:
        what = 'preflight' if a.preflight is not None else 'check'
        print(f'{len(failed)} {what} failures, each with its log:')
        reasons = {**crowded, **why_not, **timed_out}
        for c in sorted(failed, key=checks.index):
            print(f'  {c:<{width}}  {LOGS / (c + ".log")}' + (f'  ({reasons[c]})' if c in reasons else ''))
        print(f'some checks FAILED: {" ".join(sorted(failed, key=checks.index))}', file=sys.stderr)
        return 1
    print('ok: every check passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
