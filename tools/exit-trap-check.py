#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A script of tools/ or mk/ that stops halfway never ends 0.

    python3 tools/exit-trap-check.py        (make check-exit-trap)

The Mac's /bin/bash and /bin/sh are bash 3.2. When a script with set -e
and an EXIT trap stops on an expansion error (an unset name under set -u,
an unset ${A[1]}, a missing $1 in a function, a ${X:?}), bash 3.2 runs
the trap with $? 0 and the script ends 0: a release, a build or a check
that stopped halfway reads as a whole run. A trap that ends with
`exit $rc` ends 0 too. bash 5 ends these 1; a plain failing command ends
1 in both.

So such a script says DONE=1 as its last line (before its last exit, if
it ends with one, and before each exit 0 after the trap), and its EXIT
trap, a function (shellcheck reads a function, not a quoted trap), ends with

    [ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { ...; exit_rc=1; }; exit "$exit_rc"

where exit_rc is the trap's $?, taken first: a code that is not 0 stays,
a 0 without DONE=1 is 1.

It fails, naming each, on a script in tools/ or mk/ with set -e and an
EXIT trap that has no such guard, or whose last line is not DONE=1.

Then it runs each such script's trap, in the shell its first line names
(/bin/sh is bash 3.2 on the Mac and dash on Linux), under the script's
own set line, with what the trap does besides the guard left out: a stop
on an unset name, on a ${X:?} and on a failing command ends with a code
that is not 0, an exit 3 ends 3, and DONE=1 ends 0. And it runs
tools/release.sh's own cleanup and trap, as the file has them, under set
-euo pipefail with an unset name after the trap: that ends 1, and with
DONE=1 after the trap 0, in /bin/bash where there is one, the shell the
release runs in on the Mac.
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
ERREXIT = re.compile(r'^\s*set\s+(-[A-Za-z]*e[A-Za-z]*\b|.*-o\s+errexit\b)')
EXIT_TRAP = re.compile(r'(^\s*|[;&|{(]\s*)trap\s+(?!-\s)(?!\'\'\s)(?!""\s).*\s(EXIT|0)(\s|;|$)')
GUARD = re.compile(r'\[ "\$exit_rc" != 0 \] \|\| \[ "\$\{DONE-\}" = 1 \] \|\|')


def code(text):
    """The lines that are not comments or blank, as (number, line)"""
    return [(n, l) for n, l in enumerate(text.split('\n'), 1) if l.strip() and not l.lstrip().startswith('#')]


def shell(path, text):
    first = text.split('\n', 1)[0]
    return path.suffix == '.sh' or (first.startswith('#!') and re.search(r'\b(ba)?sh\b', first))


def problems(path, text):
    lines = code(text)
    if not any(ERREXIT.search(l) for _, l in lines) or not any(EXIT_TRAP.search(l) for _, l in lines):
        return None
    said = []
    if not GUARD.search(text):
        said.append('its EXIT trap does not end 1 without DONE=1')
    last = [l.strip() for _, l in lines]
    if not (last[-1] == 'DONE=1' or (re.match(r'exit\b', last[-1]) and len(last) > 1 and last[-2] == 'DONE=1')):
        said.append(f'its last line is not DONE=1 but: {last[-1][:80]}')
    return said


CASES = (('an unset name', ': "$EXIT_TRAP_CHECK_NOT_SET"', 'an error'),
         ('a ${X:?}', ': "${EXIT_TRAP_CHECK_NOT_SET:?a stop}"', 'an error'),
         ('a failing command', 'false', 'an error'),
         ('exit 3', 'exit 3', 3),
         ('DONE=1', 'DONE=1', 0))


def interpreter(text):
    first = text.split('\n', 1)[0]
    m = re.match(r'#!\s*(\S+)(?:\s+(\S+))?', first)
    if not m:
        return '/bin/sh'
    prog = m.group(2) if m.group(1).endswith('/env') else m.group(1)
    if prog and os.access(prog, os.X_OK):
        return prog
    return 'bash' if prog and prog.endswith('bash') else '/bin/sh'


def trap_runs(path, text, t):
    """The script's EXIT trap, its own lines but the guard's made no-ops, run after each stop of CASES"""
    rel = path.relative_to(ROOT)
    lines = text.split('\n')
    traps = [i for i, l in enumerate(lines) if re.match(r'\s*trap (\w+) EXIT\s*$', l)]
    if len(traps) != 1:
        return [f'{rel}: no single line "trap FUNCTION EXIT" whose trap can be run']
    fn = re.match(r'\s*trap (\w+) EXIT', lines[traps[0]]).group(1)
    starts = [i for i, l in enumerate(lines) if re.match(rf'\s*{fn}\(\) {{\s*$', l)]
    if not starts:
        return [f'{rel}: no "{fn}() {{" for its EXIT trap']
    a = starts[-1]
    indent = re.match(r'\s*', lines[a]).group(0)
    z = next((i for i in range(a + 1, len(lines)) if lines[i] == indent + '}'), None)
    if z is None:
        return [f'{rel}: its {fn}() has no "}}" at its own indent']
    body = [l for l in lines[a + 1:z] if l.strip() and not l.lstrip().startswith('#')]
    if not body or body[0].strip() != 'exit_rc=$?' or body[-1].strip() != 'exit "$exit_rc"' or not GUARD.search(body[-2]):
        return [f'{rel}: its {fn}() does not take exit_rc=$? first and end with the guard and exit "$exit_rc"']
    keep = []
    for l in lines[a:z + 1]:
        s = l.strip()
        keep.append(l if (l in (lines[a], lines[z]) or s in ('exit_rc=$?', 'exit "$exit_rc"') or GUARD.search(l)
                          or s.startswith('#') or not s) else indent + '\t:')
    setline = next(l.strip() for l in lines if ERREXIT.search(l))
    sh = interpreter(text)
    env = {k: v for k, v in os.environ.items() if k != 'EXIT_TRAP_CHECK_NOT_SET'}
    said = []
    for what, after, want in CASES:
        script = Path(t) / 'trap.sh'
        script.write_text('\n'.join([setline] + keep + [lines[traps[0]].strip(), after, '']))
        r = subprocess.run([sh, str(script)], cwd=t, env=env, capture_output=True, text=True)
        if (want == 0 and r.returncode != 0) or (want == 'an error' and r.returncode == 0) or \
                (isinstance(want, int) and want and r.returncode != want):
            said.append(f'{rel}: its trap, after {what}, ends {r.returncode} in {sh}, not {want}')
    return said


def release_trap():
    """tools/release.sh's cleanup and trap, run with an unset name after it, and with DONE=1"""
    text = (ROOT / 'tools' / 'release.sh').read_text()
    m = re.search(r'^SRC=\$\(mktemp -d\)/zyperos\n.*?^trap cleanup EXIT\n', text, re.M | re.S)
    if not m:
        return ['tools/release.sh: no "SRC=$(mktemp -d)/zyperos" to "trap cleanup EXIT" to run']
    bash = '/bin/bash' if os.access('/bin/bash', os.X_OK) else 'bash'
    said = []
    with tempfile.TemporaryDirectory() as t:
        for what, after, want in (('an unset name after the trap', ': "$EXIT_TRAP_CHECK_NOT_SET"', 'an error'),
                                  ('DONE=1 after the trap', 'DONE=1', 0)):
            script = Path(t) / 'release-trap.sh'
            script.write_text('set -euo pipefail\n' + m.group(0) + after + '\n')
            env = {k: v for k, v in os.environ.items() if k != 'EXIT_TRAP_CHECK_NOT_SET'}
            env['TMPDIR'] = t
            r = subprocess.run([bash, str(script)], cwd=t, env=env, capture_output=True, text=True)
            if (r.returncode == 0) != (want == 0):
                said.append(f'tools/release.sh: its cleanup and trap, with {what}, end {r.returncode} in {bash}, not {want}')
            elif want != 0 and 'stopped before its end' not in r.stderr and r.returncode == 1:
                said.append(f'tools/release.sh: with {what} its trap ends 1 without saying why')
    return said


def main():
    bad = []
    n = 0
    t = tempfile.mkdtemp()
    for top in ('tools', 'mk'):
        for dirpath, dirnames, filenames in os.walk(ROOT / top):
            dirnames[:] = sorted(d for d in dirnames if d not in ('__pycache__', 'node_modules'))
            for name in sorted(filenames):
                path = Path(dirpath) / name
                try:
                    text = path.read_text()
                except (UnicodeDecodeError, OSError):
                    continue
                if not shell(path, text):
                    continue
                said = problems(path, text)
                if said is None:
                    continue
                n += 1
                bad += [f'{path.relative_to(ROOT)}: {s}' for s in said]
                bad += trap_runs(path, text, t)
    shutil.rmtree(t)
    bad += release_trap()
    for b in bad:
        print('check-exit-trap: FAIL ' + b)
    if bad:
        print(f'check-exit-trap: {len(bad)} failed (set -e, an EXIT trap: the guard and DONE=1, tools/exit-trap-check.py)')
        return 1
    print(f'ok: the {n} scripts of tools/ and mk/ with set -e and an EXIT trap end 1 when they stop halfway, '
          f'each trap run in its own shell (/bin/sh is {os.path.realpath("/bin/sh")}), tools/release.sh\'s too')
    return 0


if __name__ == '__main__':
    sys.exit(main())
