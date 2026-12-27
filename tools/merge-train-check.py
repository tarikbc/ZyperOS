#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""tools/merge-train.py's merges, in a scratch repository of its own (no
GitHub, no network):

- two branches that each add a check to the Makefile's .PHONY and CHECKS
  lists and a row to docs/building.md's table, side by side as every such
  PR does, merge one after the other with both checks in both lists and
  both rows kept, each list's other names as they were
- a name added in the middle of a list, and one at a list's start
- a row added by one PR next to a row the other rewrote: both, the row as
  rewritten (the merge base says which side changed it)
- refused, the train stopped and the file named: a conflict in a rule's
  body made of plain words (not a list, though it looks like one), the same
  row written two ways, prose beside the rows, and a conflict in any other
  file
- after the merges, the table written again by tools/building-doc.py (a
  stand-in here that puts the rows in the names' order), in a commit of
  its own
- --merge's step on GitHub, played here: the second branch merged onto a
  main that has the first, as GitHub merges, would not land the train's
  tree; main merged into the branch with the train's tree does, and a
  difference outside the lists is refused
- the flake register: the checks a gate's logs say failed, each with its
  log's first FAIL line (a time limit's own words for one stopped there),
  from the preflight's, make check's and the Linux half's logs and the
  device compile; each put in the register with the train and the date;
  a check that failed before within 14 days said "SEEN BEFORE: root-fix
  required" with the earlier dates, one from longer ago or another check
  not
- a check slot waited for: who holds both said while waiting, and the train
  stopped at the wait's end, saying who held them; a free slot taken at once
- a failed train, PR by PR: the failed check run again on main alone and on
  main with each PR alone (a stand-in for the check here: a word in a file);
  the PR whose tree fails it named and left out; one main fails too, or one
  no PR fails alone, leaves out nothing; the language pictures asked in
  English alone when English's own are all that failed, whole otherwise
- main moved during the gate, the merges on GitHub played here (a bare
  repository for GitHub, a stand-in for gh): moved only in the files
  RECHECKED lists, their checks run on the PRs merged again on the new
  main, and the PRs merge, the Board's change kept; moved outside them, in
  both, or by a rename from one side to the other, refused as before with
  the file named and nothing merged; moved twice, before the first PR and
  between two, looked at each time; a listed check that fails on the new
  tree, or a gate that did not prove the list, refused; a kept gate on an
  older main found again the same way
- the list held to the gate: each path is in the repository and each check
  in mk/checks; the Linux half's look at who reads those files (their
  access times), played here: a check not listed that reads one is named,
  the listed ones are not, and access times that do not move are said
- another worktree's fetch holding the shared refs/remotes/origin/main: the
  train reads main from a ref of its own, merges, and leaves none behind
- a train that stopped between two of its merges: the PRs left go on from
  there, the gate kept, as they make the tree it passed; another tree, or
  one that failed since, has its gate run
- which kept gate counts: one without its Linux half for a run without one
  alone, none with these heads once a gate with them failed after it, and one
  git dropped objects of is passed over
- two runs of the same PRs started together: a name and refs each
- a failed check and its reason said by the train while the gate goes on
- every screen in English before the preflight: a failure ends the gate there
- the Linux half's jobs: the devices job first (four minutes that fail a
  gate, known before the checks' hour), both run
- a gate that goes on, once, from one of the same tree that stopped: the
  checks with no verdict there run, the rest is taken from its logs, the
  preflight not run again, RECHECKED's checks run again for the look at who
  reads their files; from a half that was killed, with its checks' logs in
  the tree and with none in a new container; refused: a gate that went on
  itself, a check or the devices job that failed there of itself, a
  release's gate, the first gate's own folder, a folder with no gate; a
  Linux half with no end to its look at the listed files made whole again;
  and the two logs held together: the log named by its sum, a taken check
  with its "ok" line there, no FAIL line there and no line here, on the
  list, none in neither log, the count of what was left
- the short second run of a gate that was red in a check's own test script
  (--second-run DIR --cause FILE): the repaired check runs in both halves,
  the others stand on the first gate's logs, the report names the repair and
  the file with the cause; refused: nothing repaired, a change in src/, the
  Makefile or mk/, a script two checks load, a new file, a repair in a check
  that was not red, changes not committed, a file that names the script
  unless the cause file says it only names it, a cause file that is empty,
  missing or does not name the red check, another red with no repair, a
  check with no line in the first gate, a red from a time limit, a first
  gate that went on, whose devices job failed, whose look at the listed
  files had no end or that does not say its tree, another head, another
  main, a release's gate; a red in it fails it, and there is no third run
- the language pictures shared between the two halves: the real list's two
  parts, asked of the tree before the gate; a gate played with stand-ins for
  make and Docker gives each half its own part, through make and the runner
  to the check, and says who shot what; without Docker's half this Mac's has
  no part; a half that skipped, or shot another list or the other part,
  fails the train, and a tree that cannot say its parts stops it before
- when time is measured, said to others' small jobs (tools/calm.py), played
  with a stand-in for Docker that runs the real runner on stand-in checks: a
  gate's two halves say "off" while they build and "on" for each one's timing
  checks, Ubuntu's too; "on" throughout for a tree whose runner cannot ask;
  and a train killed in Ubuntu's timing checks leaves a file whose process is
  gone, which counts for nothing
- each half held to the tree's own list of checks, a gate played with the real
  runner on stand-in checks and a stand-in for Docker: both whole, it passes
  and says how many; a half that ends early with 0, or whose runner says
  another count, fails it with the missing checks' names; CHECKS_SKIP and
  CHECK_SHARD in the train's environment taken out, and said; a check whose
  name begins another's is not taken for it

make check-mergetrain.
"""
import contextlib
import hashlib
import importlib.util
import io
import json
import multiprocessing
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent.parent
fails = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails.append(what)


# Never this user's own: a stand-in train would stop a real small job
CALM = None
if multiprocessing.parent_process() is None:
    CALM = tempfile.mkdtemp(prefix='zyperos-mergetrain-calm-')
    os.environ.update(CHECK_TIMING_DIR=CALM + '/timing', CHECK_LIGHT_LOCK=CALM + '/light.lock')
os.environ.pop('CHECK_TIMING_BOX', None)
os.environ.pop('SHOTS_ENGLISH', None)       # somebody's shell may have it: the stand-ins ask with it and without

spec = importlib.util.spec_from_file_location('merge_train', ROOT / 'tools' / 'merge-train.py')
mt = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mt)

MAKEFILE = """.PHONY: all clean check check-one check-two \\
        check-three check-four

# The lists are far apart in the real Makefile: so they are here, or git
# makes one hunk of both, which (holding a rule) is not joined
all: check

clean:
\t@true

CHECKS = check-one check-two \\
         check-three check-four

check-one:
\t@true
check-two:
\t@echo two
"""

DOC = """# Building

| | |
|---|---|
| `check-one` | the first |
| `check-two` | the second |
| `check-three` | the third |
| `check-four` | the fourth |

Prose after the table.
"""


# tools/building-doc.py's part here: the rows in the names' order
BUILDING_DOC = """import re
p = 'docs/building.md'
lines = open(p).read().split('\\n')
idx = [i for i, l in enumerate(lines) if l.startswith('| `')]
rows = sorted(lines[i] for i in idx)
for i, r in zip(idx, rows):
    lines[i] = r
open(p, 'w').write('\\n'.join(lines))
"""


def sh(cwd, *args):
    r = subprocess.run(args, cwd=cwd, text=True, capture_output=True)
    if r.returncode:
        raise SystemExit('%s: %s' % (' '.join(args), r.stderr))
    return r.stdout.strip()


def repo(tmp):
    d = tmp / 'repo'
    d.mkdir()
    sh(d, 'git', 'init', '-q', '-b', 'main')
    sh(d, 'git', 'config', 'user.name', 'train')
    sh(d, 'git', 'config', 'user.email', 'train@localhost')
    (d / 'docs').mkdir()
    (d / 'src').mkdir()
    (d / 'Makefile').write_text(MAKEFILE)
    (d / 'docs/building.md').write_text(DOC)
    (d / 'src/a.c').write_text('int a = 1;\n')
    (d / 'tools').mkdir()
    (d / 'tools/building-doc.py').write_text(BUILDING_DOC)
    sh(d, 'git', 'add', '-A')
    sh(d, 'git', 'commit', '-qm', 'base')
    return d


def branch(d, name, edits, base='main'):
    sh(d, 'git', 'checkout', '-q', '-b', name, base)
    for path, (old, new) in edits:
        p = d / path
        text = p.read_text()
        assert old in text, (path, old)
        p.write_text(text.replace(old, new, 1))
    sh(d, 'git', 'commit', '-qam', name)
    sh(d, 'git', 'checkout', '-q', 'main')
    return sh(d, 'git', 'rev-parse', name)


def adds(name, row, after):
    # Its rule beside another's, as a PR puts one: only the lists are side
    # by side (a rule at the same place in both is a hand's)
    return [
        ('Makefile', ('check-three check-four\n\n# The', 'check-three check-four %s\n\n# The' % name)),
        ('Makefile', ('         check-three check-four\n\n', '         check-three check-four %s\n\n' % name)),
        ('Makefile', (after, after + '%s:\n\t@true\n' % name)),
        ('docs/building.md', ('| `check-four` | the fourth |\n', '| `check-four` | the fourth |\n| `%s` | %s |\n'
                              % (name, row))),
    ]


def pr(n, ref):
    return {'number': n, 'title': 'pr %d' % n, 'headRefName': 'b%d' % n, 'headRefOid': ref,
            'headRepositoryOwner': {'login': 'me'}}


def train(d, tmp, refs, name):
    tree = tmp / name
    sh(d, 'git', 'worktree', 'add', '-q', '-b', name, str(tree), 'main')
    prs = [pr(k + 1, r) for k, r in enumerate(refs)]
    try:
        after, notes = mt.integrate(tree, prs, refs)
        return tree, after, None
    except mt.Stop as e:
        return tree, None, str(e)


def lists(text):
    return mt.make_lists(text)


LOG = """check-run: preflight: the 3 checks under 60 s; 1 left to make check: check-slow
ok   check-good              1.0 s
FAIL check-bad               0.4 s
FAIL check-hung            120.0 s  (waited 3 s for a slot)  (timed out after 120 s (usual 2 s))
FAIL check-quiet             0.1 s

=== check-bad (/tmp/t/build-native/check-logs/check-bad.log) ===
building...
ok   one part
FAIL: port/design.h is not src/design.h past its SPDX line and note:
FAIL: another

=== check-hung (/tmp/t/build-native/check-logs/check-hung.log) ===
the hang began

=== check-quiet (/tmp/t/build-native/check-logs/check-quiet.log) ===
make: *** [check-quiet] Error 2

4 checks in 120.4 s with 16 at a time; slowest: check-hung 120.0 s
3 preflight failures, each with its log:
"""


def flakes(tmp):
    log = tmp / 'preflight.log'
    log.write_text(LOG)
    got = mt.failures(log)
    check(list(got) == ['check-bad', 'check-hung', 'check-quiet'], f'failures: the failed checks in order ({list(got)})')
    check(got.get('check-bad') == 'FAIL: port/design.h is not src/design.h past its SPDX line and note:',
          'failures: its log\'s first FAIL line')
    check(got.get('check-hung') == 'timed out after 120 s (usual 2 s)', 'failures: a time limit\'s own words')
    check(got.get('check-quiet') == 'make: *** [check-quiet] Error 2', 'failures: no FAIL line, its last line')
    old = mt.KEPT, mt.FAILURES
    mt.KEPT, mt.FAILURES = tmp / 'kept', tmp / 'kept' / 'failures.tsv'
    try:
        linux = tmp / 'linux.log'
        linux.write_text('FAIL check-bad   2.0 s\n\n=== check-bad (x) ===\nFAIL: on Linux too\n\n'
                         'src/device/x.c:3:1: error: expected\n')
        parts = [('make preflight (macOS): 4 checks', False, 120.0, log),
                 ('check-linux in Ubuntu 24.04: make check', False, 9.0, linux),
                 ('devices in Ubuntu 24.04: make check-device-compile', False, 1.0, linux)]
        said = mt.register('train-1-2', parts, when='2026-12-01T10:00Z')
        rows = [l.split('\t') for l in mt.FAILURES.read_text().splitlines()]
        check(rows[0][0].startswith('#') and len(rows) == 6, f'register: a header and a row a failure ({len(rows)})')
        check(rows[1] == ['check-bad', '2026-12-01T10:00Z', 'train-1-2', 'macOS preflight',
                          'FAIL: port/design.h is not src/design.h past its SPDX line and note:'],
              f'register: check, date, train, where, its first FAIL line ({rows[1]})')
        check(['check-bad', 'Linux'] == [rows[4][0], rows[4][3]] and rows[5][0] == 'check-device-compile'
              and 'error: expected' in rows[5][4], 'register: the Linux half\'s and the device compile\'s too')
        check(said == [], f'register: a first failure is said as nothing more ({said})')
        said = mt.register('train-3', [('make check (macOS)', False, 1.0, log)], when='2026-12-10T08:00Z')
        bad = [l for l in said if ' check-bad ' in l]
        check(bad and bad[0].startswith('SEEN BEFORE: root-fix required') and '2026-12-01T10:00Z (train-1-2)' in bad[0],
              f'register: the second within 14 days SEEN BEFORE, with the first\'s date and train ({said[:1]})')
        said = mt.register('train-4', [('make check (macOS)', False, 1.0, log)], when='2026-12-20T08:00Z')
        hung = [l for l in said if ' check-hung ' in l]
        check(hung and '2026-12-10T08:00Z (train-3)' in hung[0] and '2026-12-01' not in hung[0],
              f'register: only the failures of the 14 days before count ({hung})')
        crowded = tmp / 'crowded.log'
        crowded.write_text('FAIL check-timed   2.0 s  (%spython3 look.py (pid 7))\nFAIL check-both   2.0 s  (%spython3 look.py (pid 7)%s)\n'
                           '\n=== check-timed (x) ===\nok: no FAIL here\n\n=== check-both (x) ===\nFAIL: 3 is not 4\n'
                           % (mt.calm.BESIDE, mt.calm.BESIDE, mt.calm.ALSO))
        parts, size = [('make check (macOS)', False, 1.0, crowded)], mt.FAILURES.stat().st_size
        said = mt.register('train-c', parts, when='2026-12-20T09:00Z')
        look = mt.culprits('b' * 40, [pr(1, 'a' * 40), pr(2, 'a' * 40)], 'train-c', tmp, parts)
        check(mt.FAILURES.stat().st_size == size and len(said) == 2 and
              said[0].endswith('python3 look.py (pid 7): look at that job, not at the check') and
              said[1].endswith('(pid 7); and it failed of itself: FAIL: 3 is not 4: look at that job first, then at the check') and
              look[1] == [] and 'nothing to look for' in look[0][0],
              f'register: a check a small job was measured beside is not in it, nor looked for ({said}, {look})')
        said = mt.register('train-5', [('make check (macOS)', False, 1.0, log)], when='2027-01-30T08:00Z')
        check(said == [], f'register: none of them within 14 days, nothing said ({said})')
    finally:
        mt.KEPT, mt.FAILURES = old


def slot_wait(tmp):
    import contextlib
    import io
    old = mt.SLOTS, mt.SLOT_WAIT, mt.SAY_EVERY, mt.POLL
    mt.SLOTS = [tmp / 'slot-1', tmp / 'slot-2']
    for k, slot in enumerate(mt.SLOTS):
        slot.mkdir()
        (slot / 'owner').write_text('a check that hangs %d\n' % k)
    mt.SLOT_WAIT, mt.SAY_EVERY, mt.POLL = 0.3, 0.1, 0.05
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            mt.take_slot('train-x', 'make check')
        check(False, 'a slot wait: the train stops at its end')
    except mt.Stop as e:
        check('a check that hangs 0' in str(e) and 'a check that hangs 1' in str(e),
              f'a slot wait: the train stops at its end, saying who holds both ({e})')
    finally:
        mt.SLOT_WAIT, mt.SAY_EVERY, mt.POLL = old[1:]
    check('waiting for a check slot' in out.getvalue() and 'a check that hangs 1' in out.getvalue(),
          'a slot wait: who holds them said while it waits')
    subprocess.call(['rm', '-rf', str(mt.SLOTS[1])])
    with contextlib.redirect_stdout(io.StringIO()):
        got = mt.take_slot('train-x', 'make check')
    check(got == mt.SLOTS[1], f'a slot wait: a free one taken at once ({got})')
    mt.give_slot(got)
    mt.SLOTS = old[0]


def at_once(tmp):
    """run_group says a check's failure while the run goes on: the stand-in
    ends well only once it was said"""
    d = tmp / 'at-once'
    d.mkdir()
    script = ('echo "ok   check-a  1.0 s"; echo "FAIL check-b   2.0 s"; echo "     check-b: FAIL the reason"; '
              'echo "FAIL tour.menu.now: another check\'s own line"; '
              'i=0; while [ ! -e %s ]; do i=$((i+1)); [ $i -gt 300 ] && exit 3; sleep 0.1; done; '
              'printf "FAIL check-c   3.0 s\\n     check-c: the last"' % (d / 'said'))

    class Out(io.StringIO):
        def write(self, text):
            if 'check-b: FAIL the reason' in text:
                (d / 'said').write_text('')
            return super().write(text)
    want = ['merge train:   FAIL check-b   2.0 s (x.log)', 'merge train:     check-b: FAIL the reason',
            'merge train:   FAIL check-c   3.0 s (x.log)', 'merge train:     check-c: the last']
    out = Out()
    with contextlib.redirect_stdout(out):
        rc = mt.run_group(['sh', '-c', script], d, d / 'x.log')
    check(rc == 0 and out.getvalue().splitlines() == want,
          f'a failed check and why said while the run goes on, the last ones too ({rc}, {out.getvalue()!r})')
    # The Linux half's log is one file for its jobs, open already
    (d / 'said').write_text('')
    out = Out()
    with contextlib.redirect_stdout(out), open(d / 'x.log', 'w') as f:
        rcs = [mt.run_group(['sh', '-c', script], d, f), mt.run_group(['sh', '-c', 'exit 4'], d, f)]
    check(rcs == [0, 4] and out.getvalue().splitlines() == want and
          (d / 'x.log').read_text().count('FAIL check-b') == 1, f'and from a log two jobs share, once ({rcs})')


def bisect(tmp):
    d = tmp / 'bisect'
    d.mkdir()
    d = repo(d)
    one = branch(d, 'one', [('src/a.c', ('int a = 1;', 'int a = 2;'))])
    two = branch(d, 'two', [('docs/building.md', ('Prose after the table.', 'Prose after the table. BAD'))])
    base = sh(d, 'git', 'rev-parse', 'main')
    prs = [pr(1, one), pr(2, two)]
    for n, ref in ((1, one), (2, two)):
        sh(d, 'git', 'update-ref', 'refs/train/t/%d' % n, ref)
    log = tmp / 'bisect.log'
    log.write_text('FAIL check-x               1.0 s\n\n=== check-x (x.log) ===\nFAIL: a word\n')
    parts = [('make check (macOS): 2 checks', False, 1.0, log)]
    old = mt.ROOT, mt.run_checks
    mt.ROOT = d
    try:
        # The check, stood in: it fails where the word is, and on main too
        # when main_fails
        main_fails = [False]
        mt.run_checks = lambda tree, tmp_, checks, where, english=False: (
            {c: main_fails[0] or 'BAD' in (tree / 'docs/building.md').read_text() for c in checks}, None)
        said, bad = mt.culprits(base, prs, 't', tmp, parts)
        check(bad == [2] and any('check-x (macOS) fails with #2 alone' in l for l in said),
              f'bisect: the PR whose tree fails the check named ({said})')
        check(not [w for w in sh(d, 'git', 'worktree', 'list').splitlines() if 'alone-' in w],
              'bisect: its trees gone after')
        main_fails[0] = True
        said, bad = mt.culprits(base, prs, 't', tmp, parts)
        check(bad == [] and any('fails on main alone too' in l for l in said),
              f'bisect: a check main fails too leaves out nothing ({said})')
        main_fails[0] = False
        mt.run_checks = lambda tree, tmp_, checks, where, english=False: ({c: False for c in checks}, None)
        said, bad = mt.culprits(base, prs, 't', tmp, parts)
        check(bad == [] and any('a flake, or two PRs together' in l for l in said),
              f'bisect: a check no PR fails alone leaves out nothing ({said})')

        # The language pictures: in English alone when English is all that
        # failed (each line one a train failed for), whole when not
        undrawn = ('FAIL tour.menu.now: drawn in no shot and not in tools/i18n-unshot.txt: add a shot to '
                   'tools/i18n-shots.py (a text of it must be drawn in each language), or list it there with the reason')
        english = 'FAIL smartpro:en/player2-same: cheevolist.heading: 1 px past its box (x 372..705): 2P'
        other = 'FAIL pixel2:fr/menu-strength: menu.strength: 4 px past its box (x 372..705): Force'
        note = 'note r36s:xx/menu-clock: tight: [[abc] 23, 10:08'
        for what, body, want in (('a string no shot draws', [note, undrawn], True), ('an English shot', [english], True),
                                 ('both', [undrawn, english, note], True), ('another language\'s shot', [other], False),
                                 ('English\'s and another\'s', [undrawn, other], False),
                                 ('no reason in its log', ['Traceback (most recent call last):'], False)):
            log.write_text('FAIL check-i18n-shots     9.0 s\nFAIL check-x               1.0 s\n\n'
                           '=== check-i18n-shots (i.log) ===\n%s\n\n=== check-x (x.log) ===\n%s\n\n'
                           '2 checks in 9.0 s with 2 at a time; slowest: check-i18n-shots 9.0 s\n' % (
                               '\n'.join(body), other))
            asked = []
            mt.run_checks = lambda tree, tmp_, checks, where, english=False: (
                asked.append(english) or {c: c == mt.SHOTS and 'int a = 2' in (tree / 'src/a.c').read_text()
                                          for c in checks}, None)
            said, bad = mt.culprits(base, prs, 't', tmp, parts)
            check(asked == [want] * 3 and bad == [1] and any('in English alone' in l for l in said) == want,
                  f'bisect: {what}: main and each PR asked {"in English alone" if want else "whole"} ({asked}, {bad})')
        # What it runs, a stand-in for the runner saying what it was given
        mt.run_checks = old[1]
        tree = tmp / 'english'
        (tree / 'tools').mkdir(parents=True)
        (tree / 'tools/check-run.py').write_text('import os, sys\n'
                                                 'print("given", os.environ.get("SHOTS_ENGLISH"), *sys.argv[1:])\n')
        got = [mt.run_checks(tree, tmp, ['check-i18n-shots'], 'macOS', prep=False, english=e)[1].read_text().strip()
               for e in (True, False)]
        check(got == ['given 1 check-i18n-shots', 'given None check-i18n-shots'], f'bisect: the runner told so ({got})')
    finally:
        mt.ROOT, mt.run_checks = old


# GitHub's part of gh pr merge N --merge --match-head-commit HEAD: the head
# merged onto the bare repository's main, in a clone of its own. A file
# moves/N, when there, is a branch someone merged just before (main moved)
GH = """#!/bin/sh
set -e
cd "$FAKE_GH/clone"
git fetch -q origin
git checkout -q -B main origin/main
git merge-tree --write-tree --merge-base="$(git merge-base main "$6")" main "$6" > /dev/null || {
  echo "GraphQL: Pull Request has merge conflicts (mergePullRequest)" >&2; exit 1; }
git merge -q --no-ff -m "Merge pull request #$3" "$6"
if [ -f "$FAKE_GH/race$3" ]; then git merge -q --no-ff -m "Merge a Board PR" "$(cat "$FAKE_GH/race$3")"; fi
git push -q origin main
echo "$3" >> "$FAKE_GH/merged"
"""


class Moved:
    """A repository with two PRs whose gate passed, and a main to move"""

    made = top = None

    def __init__(self, tmp, what):
        # Made once (moved), then copied: its remotes are named from beside it
        self.tmp = tmp / ('moved-' + what)
        shutil.copytree(tmp / 'moved', self.tmp, symlinks=True)
        self.d = self.tmp / 'repo'
        self.refs, self.base, self.after = Moved.made
        self.prs = [pr(1, self.refs[0]), pr(2, self.refs[1])]
        self.gated = sh(self.d, 'git', 'rev-parse', self.after[-1] + '^{tree}')
        self.ran, self.bad, self.theirs, self.unknown = [], (), (), []

    @staticmethod
    def make(top):
        top.mkdir()
        d = repo(top)
        (d / 'portal').mkdir()
        (d / 'portal/page.js').write_text('one\n' * 20)
        (d / 'portal/other.js').write_text('two\n' * 20)
        (d / 'src/b.c').write_text('int b = 1;\n' * 20)
        sh(d, 'git', 'add', '-A')
        sh(d, 'git', 'commit', '-qm', 'the Board')
        refs = [branch(d, 'b1', [('src/a.c', ('int a = 1;', 'int a = 5;'))]),
                branch(d, 'b2', [('docs/building.md', ('Prose after the table.', 'Prose, said better.'))])]
        sh(top, 'git', 'clone', '-q', '--bare', 'repo', 'origin.git')
        sh(d, 'git', 'remote', 'add', 'origin', '../origin.git')
        sh(top, 'git', 'clone', '-q', 'origin.git', 'clone')
        sh(top / 'clone', 'git', 'remote', 'set-url', 'origin', '../origin.git')
        for k in ('user.name', 'user.email'):
            sh(top / 'clone', 'git', 'config', k, 'someone@localhost')
        (top / 'gh').write_text(GH)
        (top / 'gh').chmod(0o755)
        for n, ref in enumerate(refs, 1):
            sh(d, 'git', 'update-ref', 'refs/train/t/%d' % n, ref)
        base = sh(d, 'git', 'rev-parse', 'main')
        tree, after, err = train(d, top, refs, 't')
        assert err is None, err
        sh(d, 'git', 'worktree', 'remove', '--force', str(tree))
        return refs, base, after

    def move(self, *cmd, n=0):
        """Someone's merge to main: cmd run in a clone and pushed; with n,
        a branch that lands with PR n's merge"""
        c = self.tmp / 'clone'
        sh(c, 'git', 'fetch', '-q', 'origin')
        sh(c, 'git', 'checkout', '-q', '-B', 'main', 'origin/main')
        sh(c, 'sh', '-ec', ' '.join(cmd))
        sh(c, 'git', 'add', '-A')
        sh(c, 'git', 'commit', '-qm', 'moved')
        if n:
            (self.tmp / ('race%d' % n)).write_text(sh(c, 'git', 'rev-parse', 'HEAD'))
        else:
            sh(c, 'git', 'push', '-q', 'origin', 'main')

    def github_says(self, n):
        """Its `mergeable`, as GitHub was seen to answer: the merge on one
        common ancestor, where git takes them all"""
        main, head = sh(self.d, 'git', 'ls-remote', 'origin', 'refs/heads/main').split()[0], self.refs[n - 1]
        sh(self.d, 'git', 'fetch', '-q', 'origin', main)
        one = sh(self.d, 'git', 'merge-base', main, head)
        return 'CONFLICTING' if subprocess.run(['git', 'merge-tree', '--write-tree', '--merge-base=' + one, main, head],
                                               cwd=self.d, capture_output=True).returncode else 'MERGEABLE'

    def merge(self, proved=True, between=None):
        """merge_on_github, played: its lines or what stopped it"""
        def gh_json(*args):
            if between and args[2] == '2':
                between.pop()()
            return {'state': 'OPEN', 'headRefOid': self.refs[int(args[2]) - 1], 'headRefName': 'b' + args[2],
                    'headRepository': {'name': 'repo'}}

        def run_checks(tree, tmp, checks, where, prep=True):
            self.ran.append((sorted(checks), (tree / 'portal/page.js').read_text().splitlines()[0]
                             if (tree / 'portal/page.js').exists() else None, (tree / 'src/a.c').read_text()))
            return {c: c in self.bad for c in checks}, tmp / 'x.log'
        old = mt.ROOT, mt.gh_json, mt.run_checks, dict(os.environ)
        mt.ROOT, mt.gh_json, mt.run_checks = self.d, gh_json, run_checks
        os.environ.update(FAKE_GH=str(self.tmp), PATH='%s:%s' % (self.tmp, os.environ['PATH']))
        try:
            return mt.merge_on_github(self.prs, self.after, sh(self.d, 'git', 'rev-parse', self.base + '^{tree}'),
                                      'me/repo', 't', self.tmp, proved), None
        except mt.Stop as e:
            return [], str(e)
        finally:
            mt.ROOT, mt.gh_json, mt.run_checks = old[:3]
            os.environ.clear()
            os.environ.update(old[3])

    def run(self, *args, gate=None):
        """merge-train.py itself with these arguments, GitHub and the gate
        stood in: its exit code and what it said"""
        def gh_json(*a):
            if a[0] == 'repo':
                return {'nameWithOwner': 'me/repo'}
            n = int(a[2])
            return {'number': n, 'title': 'PR %d' % n, 'state': 'OPEN', 'isDraft': False, 'baseRefName': 'main',
                    'headRefName': 'b%d' % n, 'headRefOid': self.refs[n - 1], 'headRepository': {'name': 'repo'},
                    'headRepositoryOwner': {'login': 'someone' if n in self.theirs else 'me'}, 'mergeable': self.unknown.pop() if self.unknown else self.github_says(n)}
        for n, ref in enumerate(self.refs, 1):
            sh(self.d, 'git', 'push', '-q', 'origin', '%s:refs/pull/%d/head' % (ref, n))
        names = 'ROOT', 'KEPT', 'gh_json', 'gate'
        old, env, argv, out = [getattr(mt, k) for k in names], dict(os.environ), sys.argv, io.StringIO()
        for k, v in zip(names, (self.d, self.tmp / 'kept', gh_json, gate)):
            setattr(mt, k, v)
        os.environ.update(FAKE_GH=str(self.tmp), PATH='%s:%s' % (self.tmp, os.environ['PATH']))
        sys.argv = ['merge-train.py', *args]
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
                return mt.main(), out.getvalue()
        finally:
            for k, v in zip(names, old):
                setattr(mt, k, v)
            sys.argv = argv
            os.environ.clear()
            os.environ.update(env)

    def refs_of(self, name):
        return sh(self.d, 'git', 'for-each-ref', '--format=%(refname)', 'refs/train/' + name).split()

    def merged(self):
        p = self.tmp / 'merged'
        return p.read_text().split() if p.exists() else []

    def main_has(self, path):
        return sh(self.tmp / 'origin.git', 'git', 'show', 'main:' + path)


LISTED = {'portal/': ('check-one', 'check-two'), 'tools/report.py': ('check-two',)}


PAGE = "sed -i.bak s/one/new/ portal/page.js && rm portal/page.js.bak"
CODE = "sed -i.bak 's/int b/int c/' src/b.c && rm src/b.c.bak"


def moved_as_it_was(tmp):
    m = Moved(tmp, 'not')
    said, err = m.merge()
    check(err is None and m.merged() == ['1', '2'] and m.ran == [], f'main as it was: merged, nothing run ({err})')


def moved_inside(tmp):
    m = Moved(tmp, 'inside')
    m.move(PAGE)
    said, err = m.merge()
    check(err is None and m.merged() == ['1', '2'], f'main moved only in listed files: both PRs merged ({err})')
    check(m.ran == [(['check-one', 'check-two'], 'new', 'int a = 5;\n')],
          f'their checks run once, on the new main with the PRs merged ({m.ran})')
    check(m.main_has('portal/page.js').startswith('new') and m.main_has('src/a.c') == 'int a = 5;'
          and 'said better' in m.main_has('docs/building.md'), 'main has the Board\'s change and both PRs\'')
    check(any('portal/page.js' in l and 'check-one' in l for l in said), f'and the report says so ({said})')


def moved_one_check(tmp):
    m = Moved(tmp, 'one-check')
    m.move("echo x > tools/report.py")
    said, err = m.merge()
    check(err is None and [r[0] for r in m.ran] == [['check-two']],
          f'only the checks that read the file that moved ({err}, {m.ran})')


def moved_stray(tmp):
    for what, cmd, named in (
            ('outside', CODE, 'src/b.c'),
            ('both', PAGE + ' && ' + CODE, 'src/b.c'),
            ('out', 'git mv portal/other.js src/other.js', 'src/other.js'),
            ('in', 'git mv src/b.c portal/b.c', 'src/b.c')):
        m = Moved(tmp, what)
        m.move(cmd)
        said, err = m.merge()
        check(err is not None and named in err and 'moved' in err and m.merged() == [] and m.ran == [],
              f'main moved ({what}): refused, {named} named, nothing merged ({err})')


def moved_twice(tmp):
    m = Moved(tmp, 'twice')
    m.move(PAGE)
    said, err = m.merge(between=[lambda: m.move("sed -i.bak s/two/2/ portal/other.js && rm portal/other.js.bak")])
    check(err is None and m.merged() == ['1', '2'] and len(m.ran) == 2
          and m.main_has('portal/other.js').startswith('2') and m.main_has('portal/page.js').startswith('new'),
          f'moved twice inside the list: looked at each time, both merged ({err}, {len(m.ran)} runs)')


def moved_then_out(tmp):
    m = Moved(tmp, 'then-out')
    m.move(PAGE)
    said, err = m.merge(between=[lambda: m.move(CODE)])
    check(err is not None and 'src/b.c' in err and m.merged() == ['1'],
          f'moved inside, then outside between two PRs: stopped at the second ({err})')


def moved_race(tmp):
    m = Moved(tmp, 'race-last')
    m.move(PAGE, n=2)
    said, err = m.merge()
    check(err is None and m.merged() == ['1', '2'] and len(m.ran) == 1,
          f'a Board merge beside the last PR\'s: the checks run on main ({err}, {m.ran})')
    m = Moved(tmp, 'race-out')
    m.move(CODE, n=2)
    said, err = m.merge()
    check(err is not None and 'src/b.c' in err, f'another merge beside it: said ({err})')


def moved_bad(tmp):
    m = Moved(tmp, 'bad')
    m.move(PAGE)
    m.bad = ('check-two',)
    said, err = m.merge()
    check(err is not None and 'check-two' in err and m.merged() == [],
          f'a listed check that fails there: refused, nothing merged ({err})')


def half(where, ok=True):
    """The parts of a gate's half that counted what it ran (ran_all)"""
    what = mt.Counted('every check on the list ran (%s)' % where)
    what.more = {'half': where, 'listed': 2, 'ran': 2, 'left_out': [], 'skipped': [], 'missing': []}
    return [('make check', ok, 1.0, None), (what, True, 0.0, None)]


def moved_unproved(tmp):
    m = Moved(tmp, 'unproved')
    m.move(PAGE)
    said, err = m.merge(proved=False)
    check(err is not None and 'moved' in err and m.merged() == [] and m.ran == [],
          f'a gate that did not prove the list: refused ({err})')


def moved_kept(tmp):
    # The gate run alone, main moved, then --merge: its record found
    m = Moved(tmp, 'kept')
    kept, root = mt.KEPT, mt.ROOT
    mt.KEPT, mt.ROOT = m.tmp / 'kept', m.d
    try:
        parts = half('macOS') + half('Ubuntu') + [mt.proof(True)]
        with contextlib.redirect_stdout(None):
            mt.keep(m.base, m.prs, 't', m.gated, [], parts, 'pass')
        m.move(PAGE)
        sh(m.d, 'git', 'fetch', '-q', 'origin')
        now = sh(m.d, 'git', 'rev-parse', 'origin/main')
        check(mt.passed_before(m.gated)['heads'] == {'1': m.refs[0], '2': m.refs[1]} and
              mt.passed_before(sh(m.d, 'git', 'rev-parse', now + '^{tree}')) is None,
              'a kept gate is its own tree\'s, not the new main\'s')
        rec = mt.passed_on_older(now, m.prs)
        check(rec is not None and rec['tree'] == m.gated, 'but found as one whose main moved in listed files only')
        m.move(CODE)
        sh(m.d, 'git', 'fetch', '-q', 'origin')
        check(mt.passed_on_older(sh(m.d, 'git', 'rev-parse', 'origin/main'), m.prs) is None,
              'and not once main moved outside them')
        p = mt.record_path(m.base, m.prs).with_suffix('.json')
        rec = json.loads(p.read_text())
        for what, parts in (('did not prove the list', [q for q in rec['parts'] if q['what'] != mt.PROOF]),
                            ('proved a shorter list than today\'s',
                             [dict(q, rechecked={}) if 'rechecked' in q else q for q in rec['parts']]),
                            ('did not count what ran in Ubuntu', [q for q in rec['parts'] if q.get('half') != 'Ubuntu'])):
            p.write_text(json.dumps(dict(rec, parts=parts)))
            check(mt.passed_on_older(now, m.prs) is None, 'nor one that ' + what)
        p.write_text(json.dumps(rec))
        check(mt.passed_on_older(now, m.prs) is not None, 'the record itself again: found')
    finally:
        mt.KEPT, mt.ROOT = kept, root


def moved_shared_ref(tmp):
    # Another worktree's fetch has refs/remotes/origin/main in hand
    m = Moved(tmp, 'shared-ref')
    was = sh(m.d, 'git', 'rev-parse', m.base + '~')
    sh(m.d, 'git', 'update-ref', 'refs/remotes/origin/main', was)
    lock = m.d / '.git/refs/remotes/origin/main.lock'
    lock.write_text('')
    r = subprocess.run(['git', 'fetch', '-q', 'origin', '+refs/heads/main:refs/mine'], cwd=m.d, capture_output=True,
                       text=True)
    check(r.returncode and "cannot lock ref 'refs/remotes/origin/main'" in r.stderr,
          f'the shared main held by another stops a fetch into any ref ({r.stderr.strip()[:80]})')
    sh(m.tmp / 'clone', 'git', 'push', '-q', 'origin', 'HEAD:refs/tags/v1')
    said, err = m.merge()
    check(err is None and m.merged() == ['1', '2'], f'the shared main held by another: both PRs merged ({err})')
    check(sh(m.d, 'git', 'rev-parse', mt.main_ref('t')) == sh(m.tmp / 'origin.git', 'git', 'rev-parse', 'main') and
          sh(m.d, 'git', 'rev-parse', 'origin/main') == was and not sh(m.d, 'git', 'tag', '-l'),
          'main read from the train\'s own ref, the shared one and the tags left alone')
    rc, out = m.run('--no-check', '--name', 'own', '2')
    check(rc == 0 and m.refs_of('own') == [], f'a whole run beside it too, its refs gone after ({rc}, {out[-300:]})')
    lock.unlink()


def moved_go_on(tmp):
    # The gate passed for both, the train stopped after the first one's merge
    m = Moved(tmp, 'go-on')
    ran, passes = [], [True]

    def gate(tree, tmp_, name, docker, before=None):
        ran.append(sh(tree, 'git', 'rev-parse', 'HEAD^{tree}'))
        return half('macOS', passes[0]) + half('Ubuntu') + [mt.proof(True)]
    rc, out = m.run('1', '2', gate=gate)
    check(rc == 0 and ran == [m.gated], f'the gate run for both ({rc}, {ran})')
    m.prs, m.after = m.prs[:1], m.after[:1]
    said, err = m.merge()
    check(err is None and m.merged() == ['1'], f'the first one merged alone ({err})')
    rc, out = m.run('--merge', '2', gate=gate)
    check(rc == 0 and m.merged() == ['1', '2'] and ran == [m.gated] and 'this very tree passed the gate' in out,
          f'the one left goes on from there, the gate not run again ({rc}, {out[-300:]})')
    m = Moved(tmp, 'go-on-moved')
    ran.clear()
    m.run('1', '2', gate=gate)
    m.move(CODE)
    rc, out = m.run('1', '2', gate=gate)
    check(rc == 0 and len(ran) == 2 and ran[1] != ran[0], f'another tree: the gate runs ({rc}, {len(ran)})')
    passes[0] = False
    m.run('--recheck', '--no-bisect', '1', '2', gate=gate)
    rc, out = m.run('--no-bisect', '1', '2', gate=gate)
    check(rc == 1 and len(ran) == 4, f'the tree failed since it passed: the gate runs ({rc}, {len(ran)})')


def moved_kept_counts(tmp):
    # Which kept gate counts. A gate without its Linux half stands for a run
    # without one alone
    m = Moved(tmp, 'kept-counts')
    ran, passes = [], [True]

    def gate(tree, tmp_, name, docker, before=None):
        ran.append(docker)
        # Failed, it stopped at the preflight, before its Linux half
        return half('macOS', passes[0]) + (half('Ubuntu') + [mt.proof(True)] if docker and passes[0] else [])

    def runs(*args):
        ran.clear()
        rc, out = m.run('--no-bisect', *args, '1', '2', gate=gate)
        return rc, list(ran)
    got = [runs('--no-docker'), runs('--no-docker'), runs(), runs(), runs('--no-docker')]
    check(got == [(0, [False]), (0, []), (0, [True]), (0, []), (0, [])],
          f'a gate without its Linux half is kept for a run without one, not for a whole one ({got})')
    alone, whole = [json.loads((m.tmp / 'kept' / (mt.record_path(m.base, m.prs, w).name + '.json')).read_text())
                   for w in (False, True)]
    check(not mt.proved(alone['parts']) and mt.proved(whole['parts']),
          'each in a file of its own, a whole one kept by a run without the half too')
    check((alone['kind'], whole['kind']) == ('no-docker', 'full') and
          [p['half'] for p in whole['parts'] if 'listed' in p] == ['macOS', 'Ubuntu'],
          'a run that rests on them leaves the kind and the count as the gate wrote them')
    got = [runs('--recheck', '--no-docker'), runs()]
    check(got == [(0, [False]), (0, [])], f'nor does it take the place of the whole one before it ({got})')

    # Passed on one main, then on the next, which moved in listed files
    # alone, whose checks pass: kept, until a whole gate there failed
    looked, marks, old = [], [], mt.run_checks
    mt.run_checks = lambda tree, tmp_, checks, where, prep=True: (
        looked.append(checks) or marks.append((tmp_ / mt.RESTS_ON).read_text()) or {c: False for c in checks}, tmp / 'x.log')
    try:
        m.move(PAGE)
        got = [runs()]
        check(got == [(0, [])] and len(looked) == 1, f'an older main\'s gate kept, the listed checks run ({got})')
        rec = [json.loads(p.read_text()) for p in (m.tmp / 'kept').glob('*.json')]
        rec = [r for r in rec if r['kind'] == 'kept']
        check(len(rec) == 1 and rec[0]['kept_from'] == mt.record_path(m.base, m.prs).name and
              not any('listed' in p for p in rec[0]['parts']) and mt.whole_gate(rec[0]) and
              marks == [rec[0]['kept_from'] + '\n'],
              f'its record, and its folder as it looks, say which gate it rests on, and no count of its own ({[r["kept_from"] for r in rec]})')
        got = [runs()]
        check(got == [(0, [])] and len(looked) == 1, f'and stands for that tree itself ({got})')
        passes[0] = False
        got = [runs('--recheck'), runs()]
        check(got == [(1, [True]), (1, [True])] and len(looked) == 1,
              f'a gate that failed since hides the older main\'s pass ({got}, {looked})')
        passes[0] = True
        got = [runs('--no-docker')]
        passes[0] = False
        got += [runs()]
        check(got == [(0, [False]), (1, [True])] and len(looked) == 1,
              f'a pass without the Linux half does not hide that it failed ({got}, {looked})')
        m.move("sed -i.bak s/new/newer/ portal/page.js && rm portal/page.js.bak")
        got = [runs()]
        check(got == [(1, [True])] and len(looked) == 1, f'on a third main too ({got}, {looked})')
    finally:
        mt.run_checks = old


def moved_kept_lost(tmp):
    # A kept record of a main some of whose objects git dropped
    m = Moved(tmp, 'kept-lost')
    kept, root = mt.KEPT, mt.ROOT
    mt.KEPT, mt.ROOT = m.tmp / 'kept', m.d
    try:
        lost = subprocess.run(['git', 'mktree', '--missing'], input='040000 tree %s\tsrc\n' % ('1' * 40), cwd=m.d,
                              text=True, capture_output=True, check=True).stdout.strip()
        parts = half('macOS') + half('Ubuntu') + [mt.proof(True)]
        mt.keep(lost, m.prs, 't', m.gated, [], parts, 'pass')
        try:
            rec = mt.passed_on_older(m.base, m.prs)
        except mt.Stop as e:
            rec = str(e)
        check(rec is None, f'a kept gate git dropped objects of is passed over ({str(rec)[:80]})')
    finally:
        mt.KEPT, mt.ROOT = kept, root


def moved_same_name(tmp):
    # Two runs of the same PRs started together, neither with a branch yet
    m = Moved(tmp, 'same-name')
    root = mt.ROOT
    mt.ROOT = m.d
    try:
        names = [mt.free_name('two'), mt.free_name('two')]
        sh(m.d, 'git', 'branch', 'three', 'main')
        names += [mt.free_name('three')]
        check(names == ['two', 'two-2', 'three-2'] and m.refs_of('three') == [],
              f'two runs started together have a name each, a branch\'s is not taken ({names})')
        p = subprocess.Popen(['sleep', '60'])
        for name, text in (('killed', '%d %s\n' % (p.pid, mt.calm.born(p.pid))), ('early', 'no pid\n')):
            blob = subprocess.run(['git', 'hash-object', '-w', '--stdin'], input=text, cwd=m.d, text=True,
                                  capture_output=True, check=True).stdout.strip()
            sh(m.d, 'git', 'update-ref', mt.claim(name), blob)
        names = [mt.free_name('killed')]
        p.kill()
        p.wait()
        names += [mt.free_name('killed'), mt.free_name('killed'), mt.free_name('early')]
        check(names == ['killed-2', 'killed', 'killed-3', 'early-2'],
              f'a name is held while its train runs, and free once that was killed ({names})')
    finally:
        mt.ROOT = root


def crossed(tmp, what):
    """Three PRs, the second with two common ancestors with main: main took its
    first commit, it took main's, and each went on in its own line. git joins
    it, on both ancestors; on either one alone it is a conflict (#1302,
    #1282, #1260 and #1265, 2026-12-25)"""
    m = Moved(tmp, what)
    d = m.d

    def edit(path, old, new):
        p = d / path
        p.write_text(p.read_text().replace(old, new, 1))
        sh(d, 'git', 'commit', '-qam', '%s: %s' % (path, new))
    sh(d, 'git', 'checkout', '-q', '-b', 'cross', 'main')
    edit('src/b.c', 'int b = 1;', 'int b = 2;')
    first = sh(d, 'git', 'rev-parse', 'HEAD')
    sh(d, 'git', 'checkout', '-q', 'main')
    edit('portal/other.js', 'two', '2')
    second = sh(d, 'git', 'rev-parse', 'HEAD')
    sh(d, 'git', 'merge', '-q', '--no-ff', '-m', 'Merge its first commit', first)
    edit('portal/other.js', '2', '3')
    m.base = sh(d, 'git', 'rev-parse', 'HEAD')
    sh(d, 'git', 'push', '-q', 'origin', 'main')
    sh(d, 'git', 'checkout', '-q', 'cross')
    sh(d, 'git', 'merge', '-q', '--no-ff', '-m', 'Merge main', second)
    edit('src/b.c', 'int b = 2;', 'int b = 3;')
    # The last PR of a train may get the generated files, and main with them:
    # this one is in the middle
    m.refs = [m.refs[0], sh(d, 'git', 'rev-parse', 'HEAD'), m.refs[1]]
    sh(d, 'git', 'checkout', '-q', 'main')
    m.prs = [pr(n, ref) for n, ref in enumerate(m.refs, 1)]
    sh(d, 'git', 'push', '-q', 'origin', 'cross')
    for n, ref in enumerate(m.refs, 1):
        sh(m.tmp / 'origin.git', 'git', 'update-ref', 'refs/heads/b%d' % n, ref)
    tree, m.after, err = train(d, m.tmp, m.refs, 'x')
    assert err is None, err
    sh(d, 'git', 'worktree', 'remove', '--force', str(tree))
    m.gated = sh(d, 'git', 'rev-parse', m.after[-1] + '^{tree}')
    assert len(sh(d, 'git', 'merge-base', '--all', m.base, m.refs[1]).split()) == 2
    assert [m.github_says(n) for n in (1, 2, 3)] == ['MERGEABLE', 'CONFLICTING', 'MERGEABLE']
    return m


def moved_crossed(tmp):
    m = crossed(tmp, 'crossed')
    said, err = m.merge()
    o = m.tmp / 'origin.git'
    check(err is None and m.merged() == ['1', '2', '3'] and sh(o, 'git', 'rev-parse', 'main^{tree}') == m.gated,
          f'GitHub finds a conflict where git finds none: main merged into the branch, all three merged ({err})')
    if err is None:
        b2 = sh(o, 'git', 'rev-parse', 'b2')
        check(sh(o, 'git', 'rev-parse', b2 + '^1') == m.refs[1] and
              sh(o, 'git', 'log', '-1', '--format=%s', b2 + '^2') == 'Merge pull request #1',
              'its branch went on from its own head, main as it was then merged in')
        check(any('#2' in l and 'GitHub' in l for l in said), f'and the report says so ({said})')


def moved_crossed_theirs(tmp):
    """Theirs has no push from here: said before the gate, nothing merged"""
    gates = []

    def gate(*a, **k):
        gates.append(a)
        return half('macOS')
    for what, mode in (('theirs', ['--merge']), ('theirs-look', [])):
        m = crossed(tmp, 'crossed-' + what)
        m.theirs, m.unknown = (2,), ['UNKNOWN'] if mode else []
        del gates[:]
        rc, out = m.run('1', '2', '3', *mode, '--no-docker', gate=gate)
        if mode:
            check(rc == 1 and '#2' in out and 'another repository' in out and not gates and m.merged() == [],
                  f'such a one of a contributor\'s, GitHub first with no answer yet: the train stops before its gate and merges nothing ({rc}, '
                  f'{len(gates)} gates, {m.merged()})')
        else:
            check(rc == 0 and len(gates) == 1, f'without --merge the gate runs all the same ({rc}, {out[-200:]!r})')


def moved_crossed_said(tmp):
    m = crossed(tmp, 'crossed-said')
    rc, out = m.run('1', '2', '3', '--merge', '--no-docker', gate=lambda *a, **k: half('macOS'))
    first = out.find('GitHub finds a conflict')
    check(rc == 0 and m.merged() == ['1', '2', '3'] and 0 <= first < out.find('merged on GitHub'),
          f'one of our own is said before the first merge, and the train merges it ({rc}, {out[-300:]!r})')


MOVED = [moved_crossed, moved_crossed_theirs, moved_crossed_said, moved_kept_counts, moved_kept_lost, moved_same_name, moved_shared_ref, moved_go_on, moved_as_it_was, moved_inside, moved_one_check, moved_stray,
         moved_twice, moved_then_out, moved_race, moved_bad,
         moved_unproved, moved_kept]


def moved_case(k):
    """One case in a process of its own: what it printed, what failed"""
    said = io.StringIO()
    del fails[:]
    with contextlib.redirect_stdout(said):
        MOVED[k](Moved.top)
    return said.getvalue(), fails


def moved(tmp):
    """main moved while the gate ran: each case has a repository of its own,
    so they run four at a time"""
    old = mt.RECHECKED
    mt.RECHECKED, Moved.top, Moved.made = LISTED, tmp, Moved.make(tmp / 'moved')
    sys.stdout.flush()
    try:
        with multiprocessing.get_context('fork').Pool(4) as pool:
            for said, bad in pool.imap(moved_case, range(len(MOVED)), chunksize=1):
                print(said, end='')
                fails.extend(bad)
    finally:
        mt.RECHECKED = old


def listed(tmp):
    """RECHECKED against the repository and the gate"""
    for path, checks in mt.RECHECKED.items():
        there = ROOT / path
        check(there.is_dir() if path.endswith('/') else there.is_file(), f'{path} is in the repository')
        for c in checks:
            mk = ROOT / 'mk/checks' / (c + '.mk')
            check(mk.is_file() and 'CHECKS += %s\n' % c in mk.read_text(), f'{c}, which reads {path}, is in the gate')

    check(mt.leave_out('make check', ['a', 'b']) == 'make check CHECKS_SKIP="a b"', 'checks left out of a make line')
    check(mt.leave_out('make check CHECKS_SKIP="x y"', ['a']) == 'make check CHECKS_SKIP="x y a"',
          'beside those it leaves out already')

    # The look at who reads the files, played: make and check-run stand-ins
    old = mt.RECHECKED
    mt.RECHECKED = LISTED
    try:
        for what, body, runs, want in (
                ('no other check reads them', 'true', 'cat portal/a.js portal/b.js', []),
                ('a check not listed reads one', 'cat portal/b.js > /dev/null', 'cat portal/a.js', ['portal/b.js']),
                ('no read is seen, the listed checks\' neither', 'true', 'true', None)):
            d = tmp / ('reads-%d' % len(list(tmp.glob('reads-*'))))
            (d / 'portal').mkdir(parents=True)
            (d / 'tools').mkdir()
            sh(d, 'git', 'init', '-q')
            (d / 'portal/a.js').write_text('a\n')
            (d / 'portal/b.js').write_text('b\n')
            (d / 'Makefile').write_text('check:\n\t@echo skip: $(CHECKS_SKIP)\n\t@%s\n' % body)
            (d / 'tools/check-run.py').write_text('import subprocess, sys\nprint("ran", *sys.argv[1:])\n'
                                                  'subprocess.run(%r, shell=True)\n' % (runs + ' > /dev/null'))
            r = subprocess.run(['sh', '-c', 'set -e; ' + mt.reads_script(d, 'make check')], cwd=d, text=True,
                               capture_output=True)
            log = d / 'log'
            log.write_text(r.stdout)
            got = mt.unlisted_reads(log)
            check(r.returncode == 0 and got == want, f'{what}: {got} (rc {r.returncode} {r.stderr.strip()})')
            check('skip: check-one check-two' in r.stdout and 'ran check-one check-two' in r.stdout,
                  'the listed checks left out of make check, then run')
        (d / 'Makefile').write_text('check:\n\t@false\n')
        r = subprocess.run(['sh', '-c', 'set -e; ' + mt.reads_script(d, 'make check')], cwd=d, text=True,
                           capture_output=True)
        check(r.returncode != 0 and 'ran check-one' in r.stdout, 'a failed make check fails it, the listed ones run too')
        log.write_text('make: *** died\n')
        check(mt.unlisted_reads(log) is None, 'a run that ended before the look proves nothing')
    finally:
        mt.RECHECKED = old


# A tree to gate whose make check runs check-i18n-shots as the real one does,
# by a runner that starts make again and empties the logs first; the check
# says the part it was given, or what its file "says" holds
SHARED = {
    'Makefile': 'SHOTS_PART ?=\nCHECKS_SKIP ?=\nCHECKS = check-i18n-shots check-one check-two\n'
                'preflight check-prep:\n\t@true\ncheck:\n\t@echo "given:$(SHOTS_PART):"; '
                'python3 tools/check-run.py $(filter-out $(CHECKS_SKIP),$(CHECKS))\n'
                'check-i18n-shots:\n\t@python3 tools/i18n-shots.py '
                '$(if $(SHOTS_ENGLISH),--english,$(addprefix --part ,$(SHOTS_PART)))\n'
                'check-one check-two:\n\t@cat portal/a.js > /dev/null\n',
    'tools/check-run.py': 'import pathlib, shutil, subprocess, sys\nlogs = pathlib.Path("build-native/check-logs")\n'
                          'shutil.rmtree(logs, ignore_errors=True)\nlogs.mkdir(parents=True)\n'
                          'rc = 0\nfor c in sys.argv[1:]:\n'
                          '    with open(logs / (c + ".log"), "w") as f:\n'
                          '        bad = subprocess.call(["make", "--no-print-directory", c], stdout=f)\n'
                          '    rc |= bad\n'
                          '    print("%s %s  1.0 s" % ("FAIL" if bad else "ok  ", c))\n'
                          '    if bad: print("\\n=== %s (x) ===" % c); print((logs / (c + ".log")).read_text())\n'
                          'print("ran: %d of %d checks" % ((len(sys.argv) - 1,) * 2))\nsys.exit(rc)\n',
    'tools/i18n-shots.py': 'import pathlib, sys\na = sys.argv[1:]\nline = "shots: part %s: the shots of %s, sum ab%s"\n'
                           'says = pathlib.Path("says")\n'
                           'if a[:1] == ["--parts"]:\n'
                           '    for i in (1, 2): print(line % ("%d/2" % i, i, i))\n'
                           'elif a[:1] == ["--english"]:\n'
                           '    if pathlib.Path("undrawn").exists(): sys.exit(print("FAIL title: drawn in no shot and not") or 1)\n'
                           'elif says.exists(): print(says.read_text())\n'
                           'elif a: print(line % (a[1], a[1][0], a[1][0]))\n',
    'portal/a.js': 'a\n',
}


def shared(tmp):
    """The language pictures, each shot in one of the two halves"""
    want = mt.shots_plan(ROOT)
    check(set(want) == {'Linux', 'macOS'} and want['Linux'].startswith('shots: part 1/2: ') and
          want['macOS'].startswith('shots: part 2/2: '), f'the real list\'s two parts: {want}')

    top = tmp / 'shared'
    bins = top / 'bin'
    bins.mkdir(parents=True)
    (bins / 'docker').write_text('#!/bin/sh\nexit 0\n')
    (bins / 'docker').chmod(0o755)

    def linux_half(tree, tmp, log, before=None):
        # The container's copy of the tree, its line run as the train has it
        box = tmp / 'box'
        subprocess.run(['cp', '-R', str(tree), str(box)], check=True)
        if (box / 'says-linux').exists():
            (box / 'says-linux').rename(box / 'says')
        line = 'make check ' + mt.shots_arg('Linux')
        r = subprocess.run(['sh', '-c', 'set -e; ' + mt.reads_script(box, line, mt.SHOTS_SAY)], cwd=box,
                           stdout=log, stderr=subprocess.STDOUT)
        return [('check-linux', 'make check', r.returncode, 0.0)]

    def gate(what, docker=True, **files):
        d = top / what
        (d / 'tmp').mkdir(parents=True)
        tree = d / 'tree'
        for path, text in SHARED.items():
            (tree / path).parent.mkdir(parents=True, exist_ok=True)
            (tree / path).write_text(text)
        for name, text in files.items():
            (tree / name.replace('_', '-')).write_text(text)
        sh(tree, 'git', 'init', '-q')
        with contextlib.redirect_stdout(io.StringIO()):
            parts = mt.gate(tree, d / 'tmp', 'train-shared', docker)
        log = d / 'tmp/make-check.log'
        given = [l for l in log.read_text().splitlines() if l.startswith('given:')] if log.exists() else None
        return parts, [p for p in parts if p[0].startswith(mt.SHOTS_PROOF)], given

    old = {k: getattr(mt, k) for k in ('take_slot', 'gblink_core', 'linux_half', 'ci_commands', 'RECHECKED')}
    path, make = os.environ['PATH'], {k: os.environ.pop(k) for k in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'SHOTS_PART')
                                      if k in os.environ}
    os.environ['PATH'] = '%s:%s' % (bins, path)
    mt.take_slot, mt.linux_half = lambda *a: None, linux_half
    mt.gblink_core = lambda tree, tmp: ('Gambatte', True, 0.0, None)
    mt.ci_commands = lambda tree: [('check-linux', 'make check')]
    mt.RECHECKED = {'portal/': ('check-one', 'check-two')}
    try:
        parts, shots, given = gate('both')
        check(all(ok for _, ok, _, _ in parts) and len(shots) == 1 and given == ['given:2/2:'] and
              'Linux part 1/2: the shots of 1; macOS part 2/2: the shots of 2; together the whole list' in shots[0][0],
              f'each half shoots its own part, and the report says which ({[p[:2] for p in parts]}, {given})')
        parts, shots, given = gate('english', undrawn='')
        check([p[1] for p in parts] == [True, False] and parts[-1][0].startswith('make check-i18n-shots') and
              given is None, f'a string no shot draws: English first fails, the preflight and make check not run ({[p[:2] for p in parts]})')
        kept, mt.KEPT, mt.FAILURES = (mt.KEPT, mt.FAILURES), top / 'kept', top / 'kept/failures.tsv'
        try:
            mt.register('train-shared', parts)
            row = (top / 'kept/failures.tsv').read_text().splitlines()[-1].split('\t')
        finally:
            mt.KEPT, mt.FAILURES = kept
        check(row[0] == mt.SHOTS and row[3:] == ['macOS English first', 'FAIL title: drawn in no shot and not'] and
              mt.shots_english(parts[-1][3]), f'put in the register, and its look asked in English alone ({row})')
        parts, shots, given = gate('alone', docker=False)
        check(all(ok for _, ok, _, _ in parts) and not shots and given == ['given::'],
              f'without the Linux half, this one shoots them all ({given})')
        for what, files, said in (
                ('this one skipped', {'says': 'skipped: no SDL2', 'says_linux': 'shots: part 1/2: the shots of 1, sum ab1'},
                 'macOS did not say what it shot'),
                ('the Linux half skipped', {'says_linux': 'skipped: no SDL2'}, 'Linux did not say what it shot'),
                ('the Linux half shot another list', {'says_linux': 'shots: part 1/2: the shots of 1, sum ab9'},
                 'Linux said "shots: part 1/2: the shots of 1, sum ab9"'),
                ('the Linux half shot this one\'s part', {'says_linux': 'shots: part 2/2: the shots of 2, sum ab2'},
                 'Linux said "shots: part 2/2')):
            parts, shots, _ = gate(what.replace(' ', '-').replace('\'', ''), **files)
            check(len(shots) == 1 and not shots[0][1] and said in shots[0][0] and
                  'whole list' not in shots[0][0], f'{what}: the train fails ({shots})')
        for what, tool in (('fails', 'print("FAIL pixel2:fr/home is in no part"); raise SystemExit(1)'),
                           ('has no such word', 'print("shots: part 1/2: x")')):
            tree = top / ('plan ' + what)
            (tree / 'tools').mkdir(parents=True)
            (tree / 'tools/i18n-shots.py').write_text(tool + '\n')
            try:
                mt.shots_plan(tree)
                err = None
            except mt.Stop as e:
                err = str(e)
            check(err and '--parts 2' in err, f'a tree whose list of the parts {what}: stopped before the gate ({err})')
    finally:
        os.environ['PATH'] = path
        os.environ.update(make)
        for k, v in old.items():
            setattr(mt, k, v)


# A container for the stand-in tree: the shared folders at their places on this
# computer, the line run in a copy of the tree
DOCKER = r'''#!/usr/bin/env python3
import os, subprocess, sys, tempfile
a = sys.argv[1:]
if a[0] != 'run':
    sys.exit(0)
env, at = dict(os.environ), {}
for k, v in zip(a, a[1:]):
    if k == '-e':
        env[v.partition('=')[0]] = v.partition('=')[2]
    if k == '-v':
        at[v.split(':')[1]] = v.split(':')[0]
env['CHECK_TIMING_DIR'] = env['HERE'] + '/inside'
if 'CHECK_TIMING_BOX' in env:
    env['CHECK_TIMING_BOX'] = at[env['CHECK_TIMING_BOX']]
env['CHECK_TIMES_FILE'] = env['CHECK_TIMES_FILE'].replace('/times', at['/times'], 1)
if 'CHECK_GO_ON' in env:
    env['CHECK_GO_ON'] = env['CHECK_GO_ON'].replace('/before', at['/before'], 1)
work = tempfile.mkdtemp(dir=env['HERE'])
line = a[-1].replace('/home/ci/work', work).replace('/in/', at['/in'] + '/')
sys.exit(subprocess.run(['bash', '-c', line], env=dict(env, WHERE='Linux')).returncode)
'''

# A stand-in check: what is said as it runs. The one that waits holds the lane
SAYS = '''import glob, os, sys, time
said = [open(f).read().splitlines()[1] for f in glob.glob(os.environ['HERE'] + '/timing/[0-9]*')]
with open(os.environ['HERE'] + '/seen', 'a') as f:
    f.write('%s %s %s\\n' % (os.environ.get('WHERE', 'macOS'), sys.argv[1], 'on' if 'on' in said else 'off'))
while sys.argv[1] == 'check-timed' and os.path.exists(os.environ['HERE'] + '/hold-' + os.environ.get('WHERE', 'macOS')):
    time.sleep(0.05)
'''

TRAIN = r'''
import importlib.util, sys
from pathlib import Path
spec = importlib.util.spec_from_file_location('merge_train', sys.argv[1])
mt = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mt)
here = Path(sys.argv[2])
mt.take_slot = lambda *a: None
mt.gblink_core = lambda tree, tmp: ('Gambatte', True, 0.0, None)
mt.ubuntu_image, mt.seccomp_profile = lambda tree: 'ubuntu', lambda tree, tmp: 'none'
mt.shots_plan = lambda tree: {'Linux': 'x', 'macOS': 'x'}
mt.ci_commands = lambda tree: [('check-linux', 'make check')]
mt.reads_script = lambda tree, line, after='': line
# Every screen in English, shot first (run_checks): this stand-in tree has no
# language pictures to shoot, and what is said is held here, not the pictures.
# Every other call is run_checks itself
run_checks = mt.run_checks
mt.run_checks = lambda tree, tmp, checks, where, prep=True, english=False: ({c: False for c in checks}, None) \
    if english else run_checks(tree, tmp, checks, where, prep)
mt.LINUX_TIMES = here / 'times'
mt.SAY.off()
try:
    mt.gate(here / 'tree', here / 'tmp', 'train-said', True)
finally:
    mt.SAY.end()
'''


def said(tmp):
    """When a gate measures time, said to others' small jobs, both halves"""
    here = tmp / 'said'
    tree, bins, timing = here / 'tree', here / 'bin', here / 'timing'
    for d in (tree / 'tools', tree / 'mk/checks', bins, here / 'tmp'):
        d.mkdir(parents=True)
    (bins / 'docker').write_text(DOCKER)
    (bins / 'docker').chmod(0o755)
    for f in ('check-run.py', 'calm.py'):
        shutil.copy(ROOT / 'tools' / f, tree / 'tools' / f)
    (tree / 'tools/says.py').write_text(SAYS)
    (tree / 'Makefile').write_text(
        'CHECKS = check-plain check-timed\ncheck preflight:\n\tpython3 tools/check-run.py check-plain check-timed\n'
        'check-plain check-timed:\n\t@python3 tools/says.py $@\n')
    (tree / 'mk/checks/check-plain.mk').write_text('#| plain\n')
    (tree / 'mk/checks/check-timed.mk').write_text('#@ quiet\n#| timed\n')
    sh(tree, 'git', 'init', '-q')
    sh(tree, 'git', 'add', '-A')
    sh(tree, 'git', '-c', 'user.name=train', '-c', 'user.email=train@localhost', 'commit', '-qm', 'one')
    env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'CI')}
    env.update(HERE=str(here), PATH='%s:%s' % (bins, env['PATH']), CHECK_TIMING_DIR=str(timing),
               CHECK_LIGHT_LOCK=str(here / 'light.lock'), CHECK_HEAVY_DIR=str(here / 'slots'),
               CHECK_TIMES_FILE=str(here / 'times.tsv'), TMPDIR=str(here))

    def train():
        (here / 'seen').write_text('')
        return subprocess.Popen([sys.executable, '-c', TRAIN, str(ROOT / 'tools/merge-train.py'), str(here)], env=env,
                                stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT, start_new_session=True)

    def seen(where):
        return [tuple(l.split()[1:]) for l in (here / 'seen').read_text().splitlines() if l.startswith(where)]

    def left():
        return {f.name: f.read_text().splitlines()[1] for f in timing.glob('[0-9]*')}

    lane = [('check-plain', 'off'), ('check-timed', 'on')]
    p = train()
    rc = p.wait(timeout=120)
    check(rc == 0 and seen('macOS') == lane * 2 and seen('Linux') == lane,
          f'said "off" while each half builds and "on" for its timing checks (macOS {seen("macOS")}, Ubuntu {seen("Linux")})')
    check(not left() and not (here / 'inside').exists(), f'nothing left as the gate ends ({left()})')

    (here / 'hold-Linux').touch()
    p = train()
    try:
        until = time.monotonic() + 120
        while ('check-timed', 'on') not in seen('Linux') and time.monotonic() < until and p.poll() is None:
            time.sleep(0.05)
        during = left()
        os.kill(p.pid, 9)
        p.wait()
        now = left()
        check(during.get(str(p.pid)) == 'on' and all(not mt.calm.lives(n) for n in now),
              f'a train killed in Ubuntu\'s timing checks: what it said names a process that is gone ({during}, {now})')
    finally:
        (here / 'hold-Linux').unlink()
        with contextlib.suppress(ProcessLookupError, PermissionError):
            os.killpg(p.pid, 15)

    # A tree of before: its runner cannot ask from the container
    (tree / 'tools/calm.py').unlink()
    old = (mt.calm.DIR, mt.SAY.what)
    mt.calm.DIR = timing
    try:
        with mt.SAY.in_box(tree) as args:
            during = left().get(str(os.getpid()))
        check(args == [] and during == 'on' and left().get(str(os.getpid())) == 'off',
              f'a tree whose runner cannot ask: "on" for all of its Ubuntu half ({during})')
    finally:
        mt.SAY.end()
        mt.calm.DIR, mt.SAY.what = old


# CUT: the half that ends early, with 0, without the lines CUTS matches
GATED = {
    'Makefile': 'CHECKS_SKIP ?=\nCHECK_SHARD ?=\nCHECKS = check-a check-ab check-c check-mac\npreflight:\n\t@true\n'
                'check:\n\t@python3 tools/check-run.py $(if $(CHECK_SHARD),--shard $(CHECK_SHARD)) '
                '$(filter-out $(CHECKS_SKIP),$(CHECKS)) > said; rc=$$?; '
                'if [ "$$CUT" = "$${WHERE:-macOS}" ]; then grep -v "$$CUTS" said; exit 0; fi; cat said; exit $$rc\n'
                'check-a check-ab:\n\t@cat portal/a.js > /dev/null\ncheck-c check-mac:\n\t@true\n',
    'mk/checks/check-a.mk': '#| a\n', 'mk/checks/check-ab.mk': '#| ab\n', 'mk/checks/check-c.mk': '#| c\n',
    'mk/checks/check-mac.mk': '#| mac\n', 'portal/a.js': 'a\n',
}


def counted(tmp):
    """Each half of a gate held to the tree's own list of checks"""
    here = tmp / 'counted'
    tree, bins = here / 'tree', here / 'bin'
    for path, text in GATED.items():
        (tree / path).parent.mkdir(parents=True, exist_ok=True)
        (tree / path).write_text(text)
    bins.mkdir()
    (bins / 'docker').write_text(DOCKER)
    (bins / 'docker').chmod(0o755)
    (tree / 'tools').mkdir()
    for f in ('check-run.py', 'calm.py'):
        shutil.copy(ROOT / 'tools' / f, tree / 'tools' / f)
    sh(tree, 'git', 'init', '-q')
    sh(tree, 'git', 'add', '-A')
    # A gate's tree is minutes old when its Linux half unpacks it, and git archive gives each file its commit's
    # time. This one is as old: a file as new as git's index is read again by git status (the runner asks for the
    # tree as it starts), and the look at who reads RECHECKED's files would name that read
    sh(tree, 'env', 'GIT_AUTHOR_DATE=2026-01-01T00:00:00Z', 'GIT_COMMITTER_DATE=2026-01-01T00:00:00Z',
       'git', '-c', 'user.name=train', '-c', 'user.email=train@localhost', 'commit', '-qm', 'one')
    (here / 'tmp').mkdir()
    stand_ins = {'take_slot': lambda *a: None, 'gblink_core': lambda *a: ('Gambatte', True, 0.0, None),
                 'ubuntu_image': lambda *a: 'ubuntu', 'seccomp_profile': lambda *a: 'none',
                 'ci_commands': lambda tree: [('check-linux', 'make check CHECKS_SKIP="check-mac"'),
                                              ('devices', 'make preflight')],
                 'LINUX_TIMES': here / 'times', 'RECHECKED': {'portal/': ('check-a', 'check-ab')},
                 'shots_plan': lambda tree: {'Linux': 'x', 'macOS': 'x'}, 'shots_said': lambda log: 'x',
                 'SAY': mt.calm.Calm('a test', silent=True)}
    # The gate's look at every screen in English shoots nothing here: this
    # tree has no language pictures. Every other call is run_checks itself
    alone = mt.run_checks
    stand_ins['run_checks'] = lambda tree, tmp, checks, where, prep=True, english=False: (
        ({c: False for c in checks}, None) if english else alone(tree, tmp, checks, where, prep))
    old, env = {k: getattr(mt, k) for k in stand_ins}, dict(os.environ)
    for k, v in stand_ins.items():
        setattr(mt, k, v)
    for k in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'CI', 'CHECK_JOBS', 'CHECK_GO_ON', 'CHECK_GO_ON_LOGS', 'CHECK_RELEASE_GATE'):
        os.environ.pop(k, None)
    # CHECK_RUN_COMPUTER: this check runs in a container too (the preflight's Linux half), which is told no computer
    os.environ.update(HERE=str(here), PATH='%s:%s' % (bins, env['PATH']), CHECK_HEAVY_DIR=str(here / 'slots'),
                      CHECK_TIMES_FILE=str(here / 'times.tsv'), CHECK_RUN_COMPUTER='a test')

    no = []     # the last gate's parts that are not ok, for a case's words

    def gate(**more):
        os.environ.update(more)
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out):
                parts = mt.gate(tree, here / 'tmp', 'train-counted', True)
        finally:
            for k in more:
                os.environ.pop(k, None)
        no[:] = [str(p[0])[:200] for p in parts if not p[1]]
        return [p[:2] for p in parts if 'on the list ran' in p[0]], all(p[1] for p in parts), out.getvalue()

    try:
        got, ok, _ = gate()
        check(ok and got == [('every check on the list ran (macOS): 4 of 4', True),
                             ('every check on the list ran (Ubuntu): 3 of 3', True)],
              f'counted: both halves whole ({got}; not ok: {no})')
        prs = [pr(7, 'a' * 40)]
        kept, mt.KEPT = mt.KEPT, here / 'kept'
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                parts = mt.gate(tree, here / 'tmp', 'train-counted', True)
            mt.keep('b' * 40, prs, 'train-counted', 't', [], parts, 'pass')
            rec = mt.passed_before('t')
            sums = [p['ran'] + p['left_out_n'] + p['missing_n'] for p in (rec or {'parts': []})['parts'] if 'half' in p]
            check(sums == [4, 4], f'counted: ran, left out and missing are the list ({sums})')
            halves = [{k: p[k] for k in ('half', 'listed', 'ran', 'left_out', 'skipped', 'missing')}
                      for p in (rec or {'parts': []})['parts'] if 'half' in p]
            none = {'skipped': [], 'missing': []}
            check(rec and rec['kind'] == 'full' and halves == [
                {'half': 'macOS', 'listed': 4, 'ran': 4, 'left_out': [], **none},
                {'half': 'Ubuntu', 'listed': 4, 'ran': 3, 'left_out': ['check-mac'], **none}],
                f'counted: the record has both halves\' numbers ({halves})')
            mt.keep('b' * 40, prs, 'train-counted', 't', [], mt.kept_parts(rec), 'pass', ['#7 merged'], kept_from=rec['file'])
            check(mt.passed_before('t') == dict(rec, merged=['#7 merged']),
                  'counted: a merge that rests on it leaves the record as it is, but for what merged')
            mt.keep('b' * 40, prs, 'train-counted', 't', [], [('make check (macOS)', True, 1.0, None), mt.proof(True)], 'pass')
            check(mt.passed_before('t') is None and mt.passed_before('t', docker=False) is None,
                  'counted: a kept gate that did not count what ran is not believed')
        finally:
            mt.KEPT = kept
        for where, at, n in (('macOS', 'macOS', 4), ('Ubuntu', 'Linux', 3)):
            got, ok, _ = gate(CUT=at, CUTS='check-c \\|^ran:')
            bad = [w for w, fine in got if not fine]
            check(not ok and len(bad) == 1 and bad[0].endswith('; no line for check-c') and
                  bad[0].startswith('NOT every check on the list ran (%s): the list has %d, the run said ' % (where, n)),
                  f'counted: {where} ends early with 0: the gate fails, the check named ({bad})')
            got, ok, _ = gate(CUT=at, CUTS='.')
            check(not ok and [fine for _, fine in got].count(False) == 1, f'counted: {where} says nothing, with 0: it fails')
        got, ok, _ = gate(CUT='macOS', CUTS='check-a ')
        check(not ok and 'no line for check-a' in got[0][0], f'counted: check-ab\'s line is not check-a\'s ({got[0][0]})')
        got, ok, said = gate(CHECKS_SKIP="check-a", CHECK_SHARD="1/2", SHOTS_PART="1/2", CHECK_GO_ON=str(here / 'none.log'))
        check(ok and '4 of 4' in got[0][0] and '3 of 3' in got[1][0] and
              'CHECK_GO_ON=%s in the environment is not the gate\'s: taken out' % (here / 'none.log') in said and
              'CHECKS_SKIP=check-a in the environment is not the gate\'s: taken out' in said and
              'CHECK_SHARD=1/2 in the environment is not the gate\'s: taken out' in said and
              'SHOTS_PART=1/2 in the environment is not the gate\'s: taken out' in said,
              f'counted: what makes a gate smaller, left in the shell, taken out, and said ({got})')
        went_on(tree, here)
        log = here / 'short.log'
        log.write_text('ok   check-a  0.1 s\nok   check-ab  0.1 s\nran: 2 of 2 checks\n')
        with contextlib.redirect_stdout(io.StringIO()):
            short = [mt.ran_all(tree, 'macOS', want, log)[1] for want in (['check-a', 'check-ab', 'check-c'], ['check-a', 'check-ab'])]
        check(short == [False, True], f'counted: a run content with a shorter list than the tree\'s fails ({short})')
        # A check that skips, in a half its file names, in the other, in none
        log.write_text('ok   check-a  0.1 s\nran: 1 of 1 checks\n1 passed but said they skipped\nskip check-a  skipped: no SDL\n')
        got = []
        for line in ('', '#@ skips: mac\n', '#@ skips: linux\n', '#@ skips: mac linux\n'):
            (tree / 'mk/checks/check-a.mk').write_text('#| a\n' + line)
            with contextlib.redirect_stdout(io.StringIO()):
                got.append([mt.ran_all(tree, where, ['check-a'], log)[:2] for where in ('macOS', 'Ubuntu')])
        check([[ok for _, ok in g] for g in got] == [[False, False], [True, False], [False, True], [True, True]] and
              'says it may here: check-a' in got[0][0][0],
              f'counted: a check that skips fails a half its file does not name ({got[0][0][0]})')
        cmd = mt.run_group
        mt.run_group = lambda c, cwd, to: (to.write_text('ok   check-ab  0.1 s\n'), 1)[1]
        got = mt.run_checks(tree, here / 'tmp', ['check-a', 'check-ab'], 'macOS')[0]
        mt.run_group = cmd
        check(got == {'check-a': True, 'check-ab': True}, f'counted: checks run alone, a run that died among them ({got})')
        (tree / 'Makefile').write_text('check:\n\t@true\n')
        try:
            mt.to_run(tree)
            err = None
        except mt.Stop as e:
            err = str(e)
        check(err and 'it is empty' in err, f'counted: a tree with no list stops the train ({err})')
    finally:
        os.environ.clear()
        os.environ.update(env)
        for k, v in old.items():
            setattr(mt, k, v)


def went_on(tree, here):
    """A gate that goes on from one that stopped, with counted's stand-ins
    (the real runner, a stand-in for Docker): what it takes from the first,
    and each thing that refuses it"""
    def gate(tmp, before=None, **more):
        """Its counts, whether it passed, what it said, and why it stopped"""
        (here / tmp).mkdir(exist_ok=True)
        os.environ.update(more)
        out, parts, stop = io.StringIO(), [], None
        try:
            with contextlib.redirect_stdout(out):
                parts = mt.gate(tree, here / tmp, 'train-counted', True, before=before and here / before)
        except mt.Stop as e:
            stop = str(e)
        finally:
            for k in more:
                os.environ.pop(k, None)
        return ([p[0] for p in parts if 'on the list ran' in p[0]], bool(parts) and all(p[1] for p in parts),
                out.getvalue(), stop)

    def log_of(tmp, name='make-check.log'):
        return (here / tmp / name).read_text()

    def folder(name, **logs):
        (here / name).mkdir()
        for f, text in logs.items():
            (here / name / {'mac': 'make-check.log', 'linux': 'linux.log'}[f]).write_text(text)
        return name

    # The Mac half stopped with no verdict for one check; the Linux half was whole
    got, ok, _, _ = gate('one', CUT='macOS', CUTS='^ok   check-c ')
    check(not ok and 'merge train: devices ended with 0\n' in log_of('one', 'linux.log') and
          'merge train: check-linux ended with 0\n' in log_of('one', 'linux.log'),
          f'goes on: a gate that stopped fails, and its Linux log says how each job ended ({got})')
    got, ok, said, _ = gate('two', 'one')
    check(ok and got == ['every check on the list ran (macOS): 4 of 4; 3 of them in the gate this one goes on from, 1 now',
                         'every check on the list ran (Ubuntu): 3 of 3; 1 of them in the gate this one goes on from, 2 now']
          and 'make preflight passed there, not run again' in said
          and 'every screen in English passed there, not shot again' in said,
          f'goes on: the check with no verdict runs, the rest is taken from the first; the checks RECHECKED '
          f'lists run again, for the look at who reads their files ({got})')
    got, ok, _, _ = gate('three', 'two')
    check(not ok and 'went on once already' in log_of('three') and 'went on once already' in log_of('three', 'linux.log'),
          f'goes on: not from a gate that went on itself: both halves refused ({got})')
    got, ok, _, stop = gate('four', 'one')
    check(not ok and not got and stop and 'went on from the one in' in stop and 'already' in stop,
          f'goes on, refused: a second time from the same gate, whatever became of the first ({stop})')
    rec = {'parts': [{'what': 'x', 'ok': True, 'half': 'macOS', 'went_on': 3}]}
    check(mt.short_gate(rec) and not mt.short_gate({'parts': [{'what': 'x', 'half': 'macOS'}]}),
          'goes on: a kept gate that went on is known as one, for a release that rests on none')

    # Killed: no count at its end. Here its checks' logs are still in the tree; in a new container none is
    old = mt.ci_commands
    mt.ci_commands = lambda tree: [('check-linux', 'make check'), ('devices', 'make preflight')]
    try:
        gate('k1', CUT='macOS', CUTS='^ok   check-c \\|^ran:')
        got, ok, _, _ = gate('k2', 'k1')
        check(ok and got[0].endswith('(macOS): 4 of 4; 3 of them in the gate this one goes on from, 1 now'),
              f'goes on: from a half that was killed, its checks\' logs still there ({got})')
        gate('l1', CUT='Linux', CUTS='^ok   check-c ')
        got, ok, _, _ = gate('l2', 'l1')
        check(ok and got == ['every check on the list ran (macOS): 4 of 4; 4 of them in the gate this one goes on from, 0 now',
                             'every check on the list ran (Ubuntu): 4 of 4; 1 of them in the gate this one goes on from, 3 now'],
              f'goes on: the Linux half from one that came to its end, a Mac half that was whole not run again ({got})')
        gate('m1', CUT='Linux', CUTS='^ok   check-c \\|^ran:')
        got, ok, _, _ = gate('m2', 'm1')
        check(ok and got[1].endswith('(Ubuntu): 4 of 4; 0 of them in the gate this one goes on from, 4 now'),
              f'goes on: a Linux half that was killed leaves no log of a check in a new container: all of it runs ({got})')
    finally:
        mt.ci_commands = old

    # What refuses it before a check runs
    first = log_of('one')
    head = first.splitlines()[0]
    for what, word, kind, text in (
            ('a check that failed there of itself', 'check-c failed there of itself', 'mac',
             head + '\nFAIL check-c    0.1 s\n' + first.split('\n', 1)[1]),
            ('the devices job failed there', 'the devices job failed there of itself', 'linux',
             log_of('one', 'linux.log').replace('merge train: devices ended with 0', 'merge train: devices ended with 2'))):
        got, ok, _, stop = gate('r-' + kind, folder('red-' + kind, **{kind: text}))
        check(not ok and not got and stop and word in stop, f'goes on, refused: {what} ({stop})')
    got, ok, _, stop = gate('r-limit', folder('limit', mac=head + '\nok   check-a  0.1 s\nok   check-ab  0.1 s\n'
                                              'ok   check-mac  0.1 s\nFAIL check-c 3601.0 s  (timed out after 3601 s, nothing '
                                              'written for 3601 s past its limit (usual 2120 s))\n\n=== check-c (/x/check-c.log) '
                                              '===\nFAIL check-a    0.1 s\n\n4 checks in 3601.0 s with 2 at a time; slowest: '
                                              'check-c\nran: 4 of 4 checks\n'))
    check(ok and stop is None and '3 of them in the gate this one goes on from, 1 now' in got[0],
          f'goes on: a check stopped at its time limit runs now, and a line of its own log is no verdict ({got}, {stop})')
    (here / 'one' / mt.WENT_ON_MADE).unlink()
    got, ok, _, stop = gate('r-release', 'one', CHECK_RELEASE_GATE='1')
    check(not ok and stop and "a release's gate does not go on" in stop, f"goes on, refused: a release's gate ({stop})")
    script = (ROOT / 'tools/release.sh').read_text()
    line = 'export %s=1\n' % mt.RELEASE
    check(mt.release_sets(script), "a release's script sets %s for all it runs, before its first check" % mt.RELEASE)
    for what, text in (('without the line', script.replace(line, '')),
                       ('the line after its first check', script.replace(line, '').rstrip('\n') + '\n' + line),
                       ('the line inside a function or a condition', script.replace(line, '\t' + line)),
                       ('set to nothing', script.replace(line, 'export %s=\n' % mt.RELEASE))):
        check(script.count(line) == 1 and not mt.release_sets(text), f"a release's script, {what}: not taken as set")
    got, ok, _, stop = gate('one', 'one')
    check(not ok and stop and "this gate's own folder" in stop and log_of('one') == first,
          f'goes on, refused: the first gate\'s own folder, its logs left ({stop})')
    got, ok, _, stop = gate('r-none', folder('empty'))
    check(not ok and stop and 'no make-check.log or linux.log' in stop, f'goes on, refused: a folder with no gate ({stop})')
    # A Linux half whose look at who read the listed files has no end: made whole again
    got, ok, said, stop = gate('r-reads', folder('noreads', linux=''.join(
        l + '\n' for l in log_of('one', 'linux.log').splitlines() if l != mt.READS_END)))
    check(ok and 'the Linux half is made whole again' in said and got[1] == 'every check on the list ran (Ubuntu): 3 of 3',
          f'goes on: a Linux half with no end to its look at who reads the listed files is made whole again ({got}, {stop})')

    # The two logs held together
    one, two = here / 'j1.log', here / 'j2.log'
    one.write_text('ok   check-a  0.1 s\nFAIL check-c  9.0 s  (timed out after 9 s, nothing written)\n')
    sha = hashlib.sha256(one.read_bytes()).hexdigest()

    def judged(second, first='ok   check-a  0.1 s\nFAIL check-c  9.0 s  (timed out after 9 s, nothing written)\n'):
        one.write_text(first)
        two.write_text(second)
        with contextlib.redirect_stdout(io.StringIO()):
            what, ok, _, _ = mt.ran_all(tree, 'macOS', ['check-a', 'check-c'], two, before=one)
        return ok, str(what), what.more.get('went_on')

    went = 'check-run: going on from /x (sha256 %s): 1 of 2 checks passed there; 1 run now\n'
    took, ran = 'check-run: passed there, not run again: check-a\n', 'ok   check-c  0.1 s\nran: 1 of 1 checks\n'
    check(judged(went % sha + took + ran)[::2] == (True, 1), 'goes on, judged: each check passed in one of the two logs')
    for what, word, second, more in (
            ('the run names another log', 'went on from another log', went % ('0' * 64) + took + ran, {}),
            ('the run does not say what it went on from', 'does not say which run', took + ran, {}),
            ('a check taken as passed has no "ok" line there', 'with no "ok" line there: check-a', went % sha + took + ran,
             {'first': 'FAIL check-c  9.0 s  (timed out after 9 s)\n'}),
            ('a check taken as passed failed there', 'failed there: check-a', went % sha + took + ran,
             {'first': 'ok   check-a  0.1 s\nFAIL check-a  0.1 s\n'}),
            ('a check taken as passed ran here too', 'run here too: check-a',
             went % sha + took + 'ok   check-a  0.1 s\n' + ran, {}),
            ('a check taken as passed is not on the list', 'not on the list: check-x',
             went % sha + took.replace('check-a', 'check-a check-x') + ran, {}),
            ('a check in neither log', 'no line for check-c', went % sha + took + 'ran: 0 of 0 checks\n', {}),
            ('the count is not of what was left', 'the run said 2 of 2',
             went % sha + took + 'ok   check-c  0.1 s\nran: 2 of 2 checks\n', {})):
        if 'first' in more:
            second = second.replace(sha, hashlib.sha256(more['first'].encode()).hexdigest())
        ok, said, _ = judged(second, **more)
        check(not ok and word in said, f'goes on, judged red: {what} ({said})')


# A tree for the short second run: check-own with a test script of its own
# (red as it is), check-a with one too, a script both name, a note that
# only names check-own's, and a file of the firmware
SECOND = {
    'Makefile': 'CHECKS_SKIP ?=\nCHECKS =\npreflight check-prep:\n\t@true\n'
                'check:\n\t@python3 tools/check-run.py $(filter-out $(CHECKS_SKIP),$(CHECKS))\n'
                'check-mac:\n\t@true\ninclude $(wildcard mk/checks/*.mk)\n',
    'mk/checks/check-a.mk': 'CHECKS += check-a\n#| a: tools/a-check.sh with tools/shared.sh\n'
                            'check-a:\n\t@cat portal/a.js > /dev/null && sh tools/a-check.sh\n',
    'mk/checks/check-own.mk': 'CHECKS += check-own\n#| own: tools/own-check.sh with tools/shared.sh and '
                              'tools/own_lib.py\n'
                              'check-own:\n\t@sh tools/own-check.sh\n',
    'tools/own_lib.py': 'X = 1\n', 'tools/other.py': 'import calm, own_lib\n',
    'mk/checks/check-mac.mk': 'CHECKS += check-mac\n#| mac\n',
    'mk/checks/check-ruled.mk': 'CHECKS += check-ruled\n#| ruled: tools/ruled-check.sh\n'
                                'check-ruled:\n\t@sh tools/ruled-check.sh\n',
    'tools/ruled-check.sh': 'exit 0\n', '.github/workflows/check.yml': '# tools/ruled-check.sh\n',
    'portal/a.js': 'a\n', 'src/a.c': 'int a;\n',
    'tools/a-check.sh': 'exit 0\n', 'tools/own-check.sh': 'exit 1\n', 'tools/shared.sh': 'true\n',
    'notes.txt': 'tools/own-check.sh is check-own\'s\n', '.gitignore': 'build-native/\n__pycache__/\n',
    'tools/named.py': '# tools/own-check.sh is run by make\n',
    'tools/handed.py': 'import os\nos.environ["LIB"] = "tools/handed-check.sh"\n',
    'mk/checks/check-handed.mk': 'CHECKS += check-handed\n#| handed: tools/handed-check.sh\n'
                                 'check-handed:\n\t@sh tools/handed-check.sh\n',
    'tools/handed-check.sh': 'exit 0\n',
}


def second(tmp):
    """The short second run of a gate that was red in a check's own test
    script, with a stand-in for Docker and the real runner: what it runs and
    what it stands on, and each of its conditions and nevers, planted"""
    here = tmp / 'second'
    tree, bins = here / 'tree', here / 'bin'
    for path, text in SECOND.items():
        (tree / path).parent.mkdir(parents=True, exist_ok=True)
        (tree / path).write_text(text)
    bins.mkdir()
    (bins / 'docker').write_text(DOCKER)
    (bins / 'docker').chmod(0o755)
    for f in ('check-run.py', 'calm.py', 'checkdeps.py'):
        shutil.copy(ROOT / 'tools' / f, tree / 'tools' / f)
    beside = mt.reading(ROOT, {'tools/merge-train-check.py': 'check-mergetrain'})
    try:
        mt.reading(ROOT, {'tools/no-such-file.py': 'check-mergetrain'})
        unseen = None
    except mt.Stop as e:
        unseen = str(e)
    check('check-mergetrain' in beside and set(mt.readers()) | set(mt.EVERY_SCRIPT) <= set(beside) and
          unseen and 'cannot be told' in unseen,
          f'second run: the checks that read a file, by what make says of each, with the ones that look at the whole '
          f'tree and at every script; make naming no reader of a repaired file is no answer ({beside}, {unseen})')
    git = ('git', '-c', 'user.name=train', '-c', 'user.email=train@localhost')

    def commit(what, files=None):
        for path, text in (files or {}).items():
            (tree / path).write_text(text)
        sh(tree, 'git', 'add', '-A')
        # As old as a gate's tree is when its Linux half unpacks it (counted has why)
        sh(tree, 'env', 'GIT_AUTHOR_DATE=2026-01-01T00:00:00Z', 'GIT_COMMITTER_DATE=2026-01-01T00:00:00Z',
           *git, 'commit', '-qm', what)
        return sh(tree, 'git', 'rev-parse', 'HEAD')

    sh(tree, 'git', 'init', '-q')
    red = commit('one')
    stand_ins = {'take_slot': lambda *a: None, 'give_slot': lambda *a: None,
                 'gblink_core': lambda *a: ('Gambatte', True, 0.0, None),
                 'ubuntu_image': lambda *a: 'ubuntu', 'seccomp_profile': lambda *a: 'none',
                 'ci_commands': lambda tree: [('check-linux', 'make check CHECKS_SKIP="check-mac"'),
                                              ('devices', 'make preflight')],
                 'LINUX_TIMES': here / 'times', 'RECHECKED': {'portal/': ('check-a',)},
                 'shots_plan': lambda tree: {'Linux': 'x', 'macOS': 'x'}, 'shots_said': lambda log: 'x',
                 'SAY': mt.calm.Calm('a test', silent=True),
                 # Every screen in English, shot first: this tree has no language pictures. Every other call is
                 # run_checks itself
                 'run_checks': lambda tree, tmp, checks, where, prep=True, english=False, real=mt.run_checks: (
                     ({c: False for c in checks}, None) if english else real(tree, tmp, checks, where, prep))}
    old, env = {k: getattr(mt, k) for k in stand_ins}, dict(os.environ)
    for k, v in stand_ins.items():
        setattr(mt, k, v)
    for k in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'CI', 'CHECK_JOBS', 'CHECK_GO_ON', 'CHECK_RELEASE_GATE'):
        os.environ.pop(k, None)
    os.environ.update(HERE=str(here), PATH='%s:%s' % (bins, env['PATH']), CHECK_HEAVY_DIR=str(here / 'slots'),
                      CHECK_TIMES_FILE=str(here / 'times.tsv'), CHECK_RUN_COMPUTER='a test')
    train = ('b' * 40, {'7': 'h' * 40})
    cause = here / 'cause.txt'
    cause.write_text('check-own: red with the wait taken out, green with it back\nonly names it: notes.txt\n'
                     'only names it: tools/other.py\nonly names it: .github/workflows/check.yml\n'
                     'only names it: tools/named.py\nonly names it: tools/handed.py\n')
    n, last = [0], []

    def first(edit=lambda name, text: text):
        """A copy of the first gate's folder, its logs changed by edit"""
        n[0] += 1
        d = here / ('first-%d' % n[0])
        d.mkdir()
        for f in ('make-check.log', 'linux.log', mt.SHOTS_KEPT, mt.TRAIN_SAID):
            (d / f).write_text(edit(f, (here / 'f' / f).read_text()))
        return d

    def run(of=None, why=None, same=train, docker=True, **more):
        """Its parts' words, whether it passed, and why it stopped"""
        n[0] += 1
        (here / ('s-%d' % n[0])).mkdir()
        os.environ.update(more)
        parts, stop = [], None
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                parts = mt.second_run(tree, here / ('s-%d' % n[0]), 'train-second', docker, of or first(),
                                      why or cause, same)
        except mt.Stop as e:
            stop = str(e)
        finally:
            for k in more:
                os.environ.pop(k, None)
        last[:] = parts
        return [str(p[0]) for p in parts], bool(parts) and all(p[1] for p in parts), stop

    def refused(what, word, *a, **kw):
        got, ok, stop = run(*a, **kw)
        check(not ok and not got and stop and word in stop, f'second run, refused: {what} ({stop})')

    try:
        (here / 'f').mkdir()
        with contextlib.redirect_stdout(io.StringIO()):
            parts = mt.gate(tree, here / 'f', 'train-second', True)
        (here / 'f' / mt.TRAIN_SAID).write_text(json.dumps({'base': train[0], 'heads': train[1]}))
        bad = [str(p[0]) for p in parts if not p[1]]
        check(len(bad) == 2 and bad[0].startswith('make check (macOS)') and bad[1].startswith('check-linux in Ubuntu'),
              f'second run: the first gate is red in check-own, in both halves, and whole in the rest ({bad})')
        refused('the gated tree itself, nothing repaired', 'nothing is repaired')
        good = commit('repair', {'tools/own-check.sh': 'exit 0\n'})
        one = first()
        got, ok, stop = run(one)
        kept2 = list(last)
        check(ok and stop is None and
              'every check on the list ran (macOS): 5 of 5; 2 of them in the second run, the others green in the '
              'first gate\'s log' in got and
              'every check on the list ran (Ubuntu): 4 of 4; 2 of them in the second run, the others green in the '
              'first gate\'s log' in got and any('tools/own-check.sh (check-own) repaired' in g and 'cause.txt (sha256 ' in g
                                                 for g in got) and
              'the second run (macOS): check-a check-own' in got and
              'the second run (Ubuntu): check-a check-own' in got,
              f'second run: the repaired check runs in both halves, with the one that looks at the whole tree '
              f'(RECHECKED), the others stand on the first gate\'s logs, and '
              f'the report names the repair and the file with the cause ({got}, {stop})')
        check(got and not mt.proved(kept2) and not any(str(w).startswith(mt.PROOF) for w, _, _, _ in kept2),
              'second run: it does not say RECHECKED held, so it is no kept gate and a main that moves stops the merges')
        refused('a second run was made from the gate already: no third', 'no other run rests on it', one)
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                mt.gate(tree, here / 'after', 'train-second', True, before=one)
                went = None
            except mt.Stop as e:
                went = str(e)
        check(went and 'short second run' in went, f'second run: no gate goes on from one a second run was made of ({went})')

        # Its conditions, each planted on the repaired tree and taken away again
        for what, word, files in (
                ('a change in src/ too', 'src/a.c is no test script of one check (a repair is under tools/', {'src/a.c': 'int b;\n'}),
                ('a change in the Makefile too', 'Makefile is no test script of one check',
                 {'Makefile': SECOND['Makefile'] + '\n'}),
                ('a change in the check\'s own file in mk/checks too', 'mk/checks/check-own.mk is no test script',
                 {'mk/checks/check-own.mk': SECOND['mk/checks/check-own.mk'].replace('#| own', '#| own, other words')}),
                ('a script two checks load', 'tools/shared.sh is named by check-a, check-own',
                 {'tools/shared.sh': 'true # more\n'}),
                ('a new file', 'tools/new.sh is new, not changed in place', {'tools/new.sh': 'true\n'}),
                ('a module another program imports, whatever the cause file says of it',
                 'tools/own_lib.py is loaded by tools/other.py', {'tools/own_lib.py': 'X = 2\n'}),
                ('a script that a file of the rules names, whatever the cause file says of it',
                 'tools/ruled-check.sh is named by .github/workflows/check.yml, which says how the checks are made',
                 {'tools/ruled-check.sh': 'exit 0 # more\n'}),
                ('a script a program names on a line that is no comment, whatever the cause file says of it',
                 'tools/handed-check.sh is loaded by tools/handed.py', {'tools/handed-check.sh': 'exit 0 # more\n'}),
                ('a repair in a check that was not red', "tools/a-check.sh is check-a's, which was not red",
                 {'tools/a-check.sh': 'exit 0 # more\n'})):
            commit(what, files)
            refused(what, word)
            sh(tree, 'git', 'reset', '-q', '--hard', good)
        sh(tree, 'git', 'reset', '-q', '--hard', red)
        os.chmod(tree / 'tools/own-check.sh', 0o755)
        commit('the red script, its mode changed')
        refused('a script with its mode changed and nothing else', 'its mode alone changed')
        sh(tree, 'git', 'reset', '-q', '--hard', good)
        (tree / 'tools/own-check.sh').write_text('exit 0 # not committed\n')
        refused('a tree with changes that are not committed', 'not committed')
        sh(tree, 'git', 'reset', '-q', '--hard', good)

        bare = here / 'bare.txt'
        bare.write_text('check-own: red with the wait taken out, green with it back\n')
        refused('a file that names the script, and the cause file does not say it only names it',
                'tools/own-check.sh is named by notes.txt, tools/named.py too', why=bare)
        bare.write_text('the test was wrong\nonly names it: notes.txt\n')
        refused('a cause file that does not name the red check', 'does not name check-own', why=bare)
        bare.write_text('\n')
        refused('an empty cause file', 'is empty', why=bare)
        refused('no cause file', "the file with the proof of each red's cause", why=here / 'none.txt')

        def lines(change):
            return lambda name, text: ''.join(change(l) + '\n' for l in text.splitlines()) if name.endswith('.log') else text

        both = here / 'both.txt'
        both.write_text(cause.read_text() + 'check-a: red with its file gone, green with it back\n')
        refused('another check red in the first gate, with no repair', 'nothing of its own is repaired in this tree: check-a',
                first(lines(lambda l: l.replace('ok   check-a ', 'FAIL check-a ') if l.startswith('ok   check-a ') else l)), why=both)
        refused('a check with no line in the first gate', 'A check without a line did not run',
                first(lambda name, text: ''.join(l + '\n' for l in text.splitlines() if not l.startswith('ok   check-mac '))
                      if name == 'make-check.log' else text))
        refused('a red from a time limit: a condition, not a cause', 'a condition and not a cause',
                first(lines(lambda l: 'FAIL check-own 9.0 s  (timed out after 9 s, nothing written for 9 s past its limit)'
                            if l.startswith('FAIL check-own ') else l)))
        refused('a first gate that went on from another', 'went on from another',
                first(lambda name, text: 'check-run: going on from /x (sha256 %s): 1 of 3 checks passed there; 2 run now\n'
                      % ('0' * 64) + text if name == 'make-check.log' else text))
        refused('a first gate whose devices job failed', 'the devices job failed in the first gate',
                first(lines(lambda l: l.replace('devices ended with 0', 'devices ended with 2'))))
        refused('a first gate that does not say its devices job ended', 'does not say that the devices job ended with 0',
                first(lines(lambda l: '' if 'devices ended with' in l else l)))
        gone_on = first()
        (gone_on / mt.WENT_ON_MADE).write_text('2026-12-26 07:00 /x\n')
        refused('a first gate that another went on from', 'a gate went on from this one', gone_on)
        refused('no Linux half, and the first gate had one', 'this run has none (--no-docker)', docker=False)
        refused('a first gate with no end to its look at who reads the listed files', 'RECHECKED lists was not whole',
                first(lambda name, text: text.replace(mt.READS_END + '\n', '') if name == 'linux.log' else text))
        refused('a first gate that does not say its tree', 'does not say which tree',
                first(lambda name, text: ''.join(l + '\n' for l in text.splitlines() if not l.startswith(mt.RUN_SAID))
                      if name == 'make-check.log' else text))
        # The run's line holds the computer's name as a sum, so the word is found by its key
        elsewhere = first(lambda name, text: re.sub(r'"computer": "[^"]*"', '"computer": "another"', text)
                          if name == 'make-check.log' else text)
        check(mt.run_said(elsewhere / 'make-check.log').get('computer') == 'another',
              'second run: the played first gate of another computer says so')
        got, ok, stop = run(elsewhere)
        check(not ok and stop is None and any("not the first gate's computer" in g for g in got),
              f'second run: a first gate made on another computer fails it ({got}, {stop}; the first gate says '
              f'{mt.run_said(elsewhere / "make-check.log").get("computer")!r}, this run '
              f'{[mt.run_said(p[3]).get("computer") for p in last if len(p) > 3 and p[3]]})')
        refused('a pull request at another head', "not at the first gate's head, or not in this train: #7",
                same=(train[0], {'7': 'i' * 40}))
        refused('another main', 'main is cccccccccccc', same=('c' * 40, train[1]))
        refused("a release's gate", "a release's gate has no short second run", CHECK_RELEASE_GATE='1')
        left = first()
        refused("a release's gate, nothing written", "a release's gate", left, CHECK_RELEASE_GATE='1')
        check(not (left / mt.SECOND_MADE).exists(), 'second run: a refused one leaves the first gate\'s folder as it was')

        # A repaired check that skips where its file does not say it may
        commit('skips', {'tools/own-check.sh': 'echo "skipped: no SDL"\n'})
        got, ok, stop = run()
        check(not ok and stop is None and any('skipped, and no "#@ skips"' in g and 'check-own' in g for g in got),
              f'second run: a repaired check that skips, its file not saying it may, fails it ({got}, {stop})')
        sh(tree, 'git', 'reset', '-q', '--hard', good)
        # A red in the second run: no third
        commit('no repair', {'tools/own-check.sh': 'exit 1 # still\n'})
        one = first()
        got, ok, stop = run(one)
        check(not ok and stop is None and any('failed in the second run: check-own' in g for g in got),
              f'second run: a red in it fails it ({got}, {stop})')
        kept, mt.FAILURES = mt.FAILURES, here / 'failures.tsv'
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                mt.register('train-second', last, when='2026-12-26T07:00Z')
            rows = [r.split('\t')[:4] for r in mt.FAILURES.read_text().splitlines() if r.startswith('check-own\t')]
        finally:
            mt.FAILURES = kept
        check(sorted(r[3] for r in rows) == ['Linux', 'macOS'],
              f'second run: a check red in it is in the register of failures, for each half ({rows})')
        refused('a third run, after a red second one', 'no other run rests on it', one)
    finally:
        os.environ.clear()
        os.environ.update(env)
        for k, v in old.items():
            setattr(mt, k, v)


def jobs_order():
    """The Linux half's jobs: the devices job first, both whichever the workflow names first"""
    old = mt.ci_commands
    try:
        for named in ([('check-linux', 'make check'), ('devices', 'make check-device-compile')],
                      [('devices', 'make check-device-compile'), ('check-linux', 'make check')]):
            mt.ci_commands = lambda tree, named=named: list(named)
            got = mt.linux_jobs(None)
            check([j for j, _ in got] == ['devices', 'check-linux'] and sorted(got) == sorted(named),
                  f'the Linux half: the devices job first, then the checks, each with its own line ({got})')
    finally:
        mt.ci_commands = old


def draws():
    """A gate takes no kept pass of the language pictures: the train says so
    to its own checks and to each container it starts"""
    text = Path(mt.__file__).read_text()
    runs = text.count('"docker", "run"')
    check(mt.SHOTS_KEPT_OFF == 'ZYPEROS_SHOTS_CACHE=0' and runs and text.count('"-e", SHOTS_KEPT_OFF') == runs,
          f'kept pictures: every container a gate starts is told to draw ({runs} docker runs)')
    check('os.environ.update([SHOTS_KEPT_OFF.split("=")])' in text.split('\ndef main():\n')[1][:400],
          'kept pictures: the train tells its own checks to draw, before anything else')
    release = (ROOT / 'tools' / 'release.sh').read_text()
    check('\nexport ZYPEROS_SHOTS_CACHE=0\n' in release, "kept pictures: a release's script says it too")


def main():
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-mergetrain-'))
    try:
        draws()
        jobs_order()
        said(tmp)
        counted(tmp)
        second(tmp)
        flakes(tmp)
        listed(tmp)
        shared(tmp)
        moved(tmp)
        slot_wait(tmp)
        bisect(tmp)
        at_once(tmp)
        d = repo(tmp)
        a = branch(d, 'alpha', adds('check-alpha', 'alpha\'s row', 'check-one:\n\t@true\n'))
        b = branch(d, 'beta', adds('check-beta', 'beta\'s row', 'check-two:\n\t@echo two\n'))
        tree, after, err = train(d, tmp, [a, b], 'train-ab')
        check(err is None, f'two PRs that each add a check merge: {err}')
        if err is None:
            mk = (tree / 'Makefile').read_text()
            got = lists(mk)
            want = {'check-one', 'check-two', 'check-three', 'check-four', 'check-alpha', 'check-beta'}
            check(got['checks'] == want, f'CHECKS has both, and the rest: {sorted(got["checks"])}')
            check(got['phony'] == want | {'all', 'clean', 'check'}, f'.PHONY has both, and the rest')
            check('check-alpha:\n' in mk and 'check-beta:\n' in mk, 'both rules are there')
            check('<<<<<<<' not in mk and '>>>>>>>' not in mk, 'no conflict marker left in the Makefile')
            doc = (tree / 'docs/building.md').read_text()
            check('| `check-alpha` | alpha\'s row |' in doc and '| `check-beta` | beta\'s row |' in doc,
                  'docs/building.md keeps both rows')
            check(doc.count('| `check-four` |') == 1 and 'Prose after the table.' in doc and '<<<<<<<' not in doc,
                  'and every other line once')
            names = re.findall(r'^\| `([\w-]+)`', doc, re.M)
            check(names == sorted(names), f'and the rows in the names\' order after the merges ({names})')
            log = sh(tree, 'git', 'log', '--format=%s', '-3').splitlines()
            check(log[0].startswith('Write the generated files again') and log[1].startswith('Merge pull request #2')
                  and log[2].startswith('Merge pull request #1'),
                  f'each PR a merge commit of its own, the table written again in one after them ({log})')

            # GitHub's half of --merge: main with alpha merged, then beta
            sh(d, 'git', 'checkout', '-q', 'main')
            sh(d, 'git', 'merge', '-q', '--no-ff', '-m', 'Merge pull request #1', a)
            main1 = sh(d, 'git', 'rev-parse', 'main')
            t1 = sh(d, 'git', 'rev-parse', after[0] + '^{tree}')
            check(sh(d, 'git', 'rev-parse', 'main^{tree}') == t1, 'the first PR merged on main is the train\'s tree')
            target = sh(d, 'git', 'rev-parse', after[1] + '^{tree}')
            differ = mt.plan_update(main1, b, target, cwd=d)
            check(differ == ['Makefile', 'docs/building.md'],
                  f'the second, merged as it is, would not land the train\'s tree: {differ}')
            u = mt.update_commit(main1, b, target, 'beta', differ, cwd=d)
            check(sh(d, 'git', 'rev-parse', u + '^1') == b and sh(d, 'git', 'rev-parse', u + '^2') == main1,
                  'main merged into the branch: its head first, then main')
            check(mt.plan_update(main1, u, target, cwd=d) is None,
                  'with main merged into it, it lands the train\'s tree')
            stray = branch(d, 'stray', [('src/a.c', ('int a = 1;', 'int a = 2;'))])
            try:
                mt.plan_update(main1, stray, target, cwd=d)
                check(False, 'a difference outside the lists is refused')
            except mt.Stop as e:
                check('src/a.c' in str(e), f'a difference outside the lists is refused ({e})')

        # The rest from the first commit again
        sh(d, 'git', 'checkout', '-q', 'main')
        sh(d, 'git', 'reset', '-q', '--hard', sh(d, 'git', 'rev-list', '--max-parents=0', 'main'))

        # A name in the middle and one at the start of a list
        mid = branch(d, 'mid', [('Makefile', ('CHECKS = check-one check-two', 'CHECKS = check-one check-mid check-two'))],
                     base=sh(d, 'git', 'rev-list', '--max-parents=0', 'main'))
        first = branch(d, 'first', [('Makefile', ('CHECKS = check-one', 'CHECKS = check-first check-one'))],
                       base=sh(d, 'git', 'rev-list', '--max-parents=0', 'main'))
        tree, _, err = train(d, tmp, [mid, first], 'train-mf')
        got = lists((tree / 'Makefile').read_text())['checks'] if err is None else set()
        check(err is None and got == {'check-mid', 'check-first', 'check-one', 'check-two', 'check-three', 'check-four'},
              f'a name in the middle and one at the start: both kept ({err or sorted(got)})')

        # A row added beside one the other PR rewrote (#426 and #430,
        # 2026-11-21: check-pico8-quit's row before check-pico8-mp4's, whose
        # words #430 changed)
        root = sh(d, 'git', 'rev-list', '--max-parents=0', 'main')
        added = branch(d, 'added', [('docs/building.md', ('| `check-two` |', '| `check-new` | a new one |\n| `check-two` |'))],
                       base=root)
        edited = branch(d, 'edited', [('docs/building.md', ('the second |', 'the second, said better |'))], base=root)
        tree, _, err = train(d, tmp, [added, edited], 'train-ae')
        doc = (tree / 'docs/building.md').read_text() if err is None else ''
        check(err is None and '| `check-new` | a new one |' in doc and '| `check-two` | the second, said better |' in doc
              and 'the second |' not in doc,
              f'a row added beside one the other rewrote: both, the row as rewritten ({err})')

        # Refused
        cases = [
            ('a rule\'s body of plain words', 'Makefile',
             [('Makefile', ('\t@true\ncheck-two', '\ttrue one\ncheck-two'))],
             [('Makefile', ('\t@true\ncheck-two', '\ttrue two\ncheck-two'))]),
            ('the same row written two ways', 'docs/building.md',
             [('docs/building.md', ('the second |', 'the second, one way |'))],
             [('docs/building.md', ('the second |', 'the second, another |'))]),
            ('prose beside the rows', 'docs/building.md',
             [('docs/building.md', ('Prose after the table.', 'Prose, one way.'))],
             [('docs/building.md', ('Prose after the table.', 'Prose, another.'))]),
            ('any other file', 'src/a.c',
             [('src/a.c', ('int a = 1;', 'int a = 3;'))],
             [('src/a.c', ('int a = 1;', 'int a = 4;'))]),
        ]
        for k, (what, path, one, two) in enumerate(cases):
            x = branch(d, 'x%d' % k, one, base=root)
            y = branch(d, 'y%d' % k, two, base=root)
            tree, _, err = train(d, tmp, [x, y], 'train-x%d' % k)
            check(err is not None and path in err and '#2' in err,
                  f'refused: {what}, the train stopped at the second PR, {path} named ({err})')
            status = sh(tree, 'git', 'status', '--porcelain')
            check(status == '', f'and the train left as it was before that PR ({status!r})')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
        shutil.rmtree(CALM, ignore_errors=True)
    print(f'check-mergetrain: {"all passed" if not fails else f"{len(fails)} FAILED"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
