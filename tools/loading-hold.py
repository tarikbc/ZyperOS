#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""loading-hold: whether each game's loading picture was ready at the hold,
read from a handheld's own log (DESIGN.md 11.73, docs/device-test-loading.md).

    tools/loading-hold.py --px2 [--real-card]
                                             the Pixel 2 on this computer's cable
                                             (tools/px2 log: its lock, its card;
                                             --real-card on a card not the test one)
    tools/loading-hold.py FILE...            zyperos.log, its older .1 to .9, or
                                             File Transfer's Download logs .tar.gz
    tools/loading-hold.py -                  a log on standard input
    ... --json                               one JSON object a load instead

A load still going at the hold (DS_MS_HOLD_LOAD, 500 ms) gets its picture:
Diatom asks for it as the load starts, the launcher draws it and writes its
file, and from the hold Diatom looks for the file once a frame (33 ms).
The target is the file complete at the hold, so the picture is up at the
first look. Diatom says so at each such load (diatom/src/loading.c, show):

    diatom: loading: the hold, 500 ms, at 503 ms in: its picture's file complete
    diatom: loading: its picture at look 1 (one each 33 ms from the hold), 503 ms in

and the launcher how long the picture took it (src/loadstate.c):

    loading: the start's picture, 640x480 over the panel's frame, 3 lines, written in 212 ms

One line a load that reached the hold, oldest first, then the count. A load
that ended inside the hold has no picture and is not one of them. A log
from a Diatom before these lines is read from its "still loading N ms in;
its picture shown" line: at the hold if N is within one look of it.

Exit status: 0 every picture ready at the hold; 1 one or more late, or never
shown though the load went on past the hold; 2 no load past the hold in the
log (nothing measured); 64 a wrong command line.

Only reads: the log, and over SSH through tools/px2. Runs nowhere else.
"""
import io
import json
import re
import subprocess
import sys
import tarfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
LOOK_MS = 33        # LOADING_FRAME_US (diatom/src/loading.c), in whole ms

LAUNCH = re.compile(r'^launch: (.+) on (\S+)$')
WRITTEN = re.compile(r"^loading: the (start|resume)'s picture, (\d+)x(\d+).*?, (written|NOT written) in (\d+) ms")
HOLD = re.compile(r"diatom: loading: the hold, (\d+) ms, at (\d+) ms in: its picture's file (complete|not there yet)")
LOOK = re.compile(r'diatom: loading: its picture at look (\d+) \(.*?\), (\d+) ms in')
SHOWN = re.compile(r'diatom: loading: still loading (\d+) ms in; its picture shown (\d+) ms after')
UP = re.compile(r'diatom: loading: its picture up (\d+) ms, (\d+) frames')
NEVER = re.compile(r'diatom: loading: the load ended (\d+) ms after the picture was asked for, before it came'
                   r'(?: \((\d+) looks\))?')


def logs_of(arg):
    """The text of a log argument: a file, a Download logs .tar.gz (each
    zyperos.log in it, oldest first), or - for standard input"""
    if arg == '-':
        return [('stdin', sys.stdin.read())]
    p = Path(arg)
    if tarfile.is_tarfile(p):
        out = []
        with tarfile.open(p) as t:
            members = [m for m in t.getmembers() if m.isfile() and re.search(r'(^|/)zyperos\.log(\.\d+)?$', m.name)]
            # zyperos.log.9 is the oldest, zyperos.log this boot's
            members.sort(key=lambda m: -int(m.name.rsplit('.', 1)[1]) if m.name[-1].isdigit() else 0)
            for m in members:
                out.append((f'{p.name}:{m.name}', t.extractfile(m).read().decode(errors='replace')))
        return out
    return [(str(p), p.read_text(errors='replace'))]


def px2_log(real_card):
    r = subprocess.run([str(HERE / 'px2')] + (['--real-card'] if real_card else []) + ['log'],
                       capture_output=True, text=True, errors='replace')
    if r.returncode != 0:
        sys.stderr.write(r.stderr)
        sys.exit(f'loading-hold: tools/px2 log failed ({r.returncode})')
    return [('px2', r.stdout)]


def loads(text, source):
    """Each load that reached the hold, in the log's order"""
    out, game, fresh, written, cur = [], None, False, None, None

    def opened(**k):
        nonlocal fresh, written
        c = {'source': source, 'game': game, 'kind': written['kind'] if written else 'start' if fresh else 'resume',
             'hold_ms': None, 'hold_at_ms': None, 'file_at_hold': None, 'look': None, 'shown_at_ms': None,
             'up_ms': None, 'launcher': written}
        c.update(k)
        fresh, written = False, None
        out.append(c)
        return c

    for line in text.splitlines():
        line = line.rstrip()
        # A start: the launcher's launch, Diatom's RUN read. A picture the
        # launcher wrote for a load that ended inside the hold is not this one's
        m = LAUNCH.match(line)
        if m:
            game, fresh, written = m[1], True, None
            continue
        if line.startswith('diatom: time zone '):
            fresh, written = True, None
            continue
        # The game's first frames: a start that got here without a hold's
        # line ended inside it, and what comes next is not a start
        if line.startswith('diatom: warmup '):
            fresh, written = False, None
            continue
        m = WRITTEN.match(line)
        if m:
            w = {'kind': m[1], 'size': f'{m[2]}x{m[3]}', 'written': m[4] == 'written', 'draw_ms': int(m[5])}
            # written after the hold (a late picture) or before it
            if cur and cur['launcher'] is None:
                cur['launcher'] = w
            else:
                written = w
            continue
        m = HOLD.search(line)
        if m:
            cur = opened(hold_ms=int(m[1]), hold_at_ms=int(m[2]), file_at_hold=m[3] == 'complete')
            continue
        m = LOOK.search(line)
        if m and cur:
            cur['look'], cur['shown_at_ms'] = int(m[1]), int(m[2])
            continue
        m = SHOWN.search(line)
        if m and cur is None:
            # a Diatom from before the hold's line says this one alone
            cur = opened(shown_at_ms=int(m[1]), older=True)
            continue
        m = UP.search(line)
        if m and cur:
            cur['up_ms'], cur = int(m[1]), None
            continue
        m = NEVER.search(line)
        if m and cur:
            cur['never'] = True
            if m[2]:
                cur['look'] = int(m[2])
            cur = None
    for c in out:
        c['ready'] = verdict(c)
    return out


def verdict(c):
    """True: the picture up at the hold's first look; False: late, or never
    shown"""
    if c.get('never'):
        return False
    if c.get('older'):
        # the hold as the launcher sends it (src/design.h, DS_MS_HOLD_LOAD)
        return c['shown_at_ms'] is not None and c['shown_at_ms'] < 500 + LOOK_MS
    return c['file_at_hold'] and c['look'] == 1


def say(c):
    who = f"{c['kind']:<6} {c['game'] or '(a game before this log)'}"
    drew = ''
    if c.get('launcher'):
        l = c['launcher']
        drew = f"the launcher's picture {'written' if l['written'] else 'NOT written'} in {l['draw_ms']} ms; "
    if c.get('older'):
        at = f"shown {c['shown_at_ms']} ms in (an older Diatom: from its time)"
    elif c.get('never'):
        at = (f"at the hold ({c['hold_at_ms']} ms in) its file {'complete' if c['file_at_hold'] else 'not there yet'}; "
              f"the load ended before the picture came ({c['look'] or '?'} looks)")
    else:
        at = (f"at the hold ({c['hold_at_ms']} ms in) its file {'complete' if c['file_at_hold'] else 'not there yet'}; "
              f"shown at look {c['look']}, {c['shown_at_ms']} ms in")
        if c['look'] and c['look'] > 1 and c['hold_ms']:
            at += f" ({c['shown_at_ms'] - c['hold_ms']} ms past the hold)"
    return f"  {'ok  ' if c['ready'] else 'LATE'} {who}\n         {drew}{at}"


def main(argv):
    as_json, real_card = '--json' in argv, '--real-card' in argv
    args = [a for a in argv if a not in ('--json', '--real-card')]
    if not args or any(a.startswith('-') and a not in ('-', '--px2') for a in args) or \
            real_card and '--px2' not in args:
        print(__doc__.split('\n\n')[1], file=sys.stderr)
        return 64
    texts = []
    for a in args:
        texts += px2_log(real_card) if a == '--px2' else logs_of(a)
    found = []
    for source, text in texts:
        found += loads(text, source)
    if as_json:
        for c in found:
            print(json.dumps(c))
    else:
        for c in found:
            print(say(c))
    late = [c for c in found if not c['ready']]
    if not as_json:
        if not found:
            print('loading-hold: no load went on past the hold in this log: nothing measured')
        else:
            print(f'loading-hold: {len(found) - len(late)} of {len(found)} loads past the hold had their '
                  f'picture ready at it{"" if not late else f"; {len(late)} late"}')
    return 2 if not found else 1 if late else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
