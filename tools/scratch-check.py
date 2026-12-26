#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The checks' scratch folders go when the checks pass (tools/scratch.py),
and no two checks share a Diatom's pid file.

    make check-scratch

First the helper itself, with small scripts in a temporary folder of this
check's own: a pass, and a stop by SIGTERM, a closed terminal or Ctrl-C, take
the folder; a failure (a status, a message, an exception, main()'s own
status in sys.exit(main())) keeps it and says its path; a killed run's goes
later, as do a prefix's fourth and one past its days; a folder that did not
come from the helper, and one whose script still runs, are left alone.

Then every Python file of the repository, read and not run: a folder from
tempfile.mkdtemp has to be one that its own function takes away in a finally
or at exit, or be inside another (dir=). Any other comes from
scratch.folder. And a script that uses scratch.folder never ends by raise
SystemExit or os._exit, which the helper cannot see.

Last, whatever in tools/ and diatom/test names a Diatom's socket
(ZYPEROS_DIATOM_SOCKET), or is a program built with the launcher's
src/resident.c, names a pid file of its own beside it
(ZYPEROS_DIATOM_PIDFILE). Without one it is /tmp/diatom.pid for all of them,
and the launcher ends the Diatom that file names before it starts another: on
Linux one check ended another's game.
"""
import ast
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def script(top, body, sig=None):
    """body run after it made a folder: its status, its output, the folder"""
    code = (f'import os, sys, time\nsys.path.insert(0, {str(ROOT / "tools")!r})\nimport scratch\n'
            f'd = scratch.folder("one-")\nopen(d + "/log", "w").close()\nprint(d, flush=True)\n{body}\n')
    p = subprocess.Popen([sys.executable, '-c', code], env=dict(os.environ, TMPDIR=str(top)), text=True,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    d = Path(p.stdout.readline().strip())
    if sig:
        p.send_signal(sig)
    # read() and not communicate(timeout=): that one reads past what readline
    # took into its buffer, so a quick script's last words were lost
    with p.stdout:
        out = p.stdout.read()
    return p.wait(timeout=30), out, d


def by_main(top, status):
    """The checks' own ending, sys.exit(main()), the folder made inside main()"""
    code = (f'import sys\nsys.path.insert(0, {str(ROOT / "tools")!r})\nimport scratch\n'
            f'def main():\n    print(scratch.folder("main-"), flush=True)\n    return {status}\nsys.exit(main())\n')
    p = subprocess.run([sys.executable, '-c', code], env=dict(os.environ, TMPDIR=str(top)), text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
    d = Path(p.stdout.split('\n')[0])
    return p.returncode, p.stdout, d


def helper(top):
    for body, what in (('', 'its last line'), ('sys.exit(0)', 'sys.exit(0)'), ('sys.exit()', 'sys.exit()')):
        rc, out, d = script(top, body)
        check(rc == 0 and not d.exists() and not out, f'a pass by {what}: the folder goes, nothing said')
    for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        rc, out, d = script(top, 'time.sleep(60)', sig)
        check(rc != 0 and not d.exists() and 'kept' not in out, f'stopped by {sig.name}: the folder goes')
    entries = top / 'zy-scratch-list'
    check(not list(entries.iterdir()), 'and none is left on the list')
    for body, what in (('sys.exit(1)', 'a status'), ('sys.exit("no")', 'a message'), ('1 / 0', 'an exception')):
        rc, out, d = script(top, body)
        check(rc == 1 and (d / 'log').exists() and f'scratch folder kept: {d}' in out,
              f'failed by {what}: the folder stays, its path said')
    rc, out, d = by_main(top, 1)
    check(rc == 1 and d.is_dir() and f'scratch folder kept: {d}' in out,
          'failed by sys.exit(main()): the folder stays, its path said')
    rc, out, d = by_main(top, 0)
    check(rc == 0 and not d.exists(), 'a pass by sys.exit(main()): the folder goes')
    kept = sorted(p.name for p in top.glob('one-*'))
    rc, out, d = script(top, 'os.kill(os.getpid(), 9)')
    check(rc == -9 and d.exists(), 'killed: nothing can take the folder then')
    script(top, '')
    left = sorted(p.name for p in top.glob('one-*'))
    check(len(kept) == 3 and len(left) == 3 and d.name in left, 'the next run leaves the newest three of the prefix')
    mine, other = top / 'one-notthehelpers', top / 'one-running'
    mine.mkdir()
    other.mkdir()
    (entries / other.name).write_text(f'{os.getpid()}\none-\n')
    long_ago = time.time() - 3 * 86400
    for e in entries.iterdir():
        os.utime(e, (long_ago, long_ago))
    script(top, '')
    check(not any((top / n).exists() for n in left), 'and takes those of three days ago')
    check(mine.exists() and other.exists(), 'never one that is not on the list, nor one whose script still runs')


def called(n, *names):
    return isinstance(n, ast.Call) and (getattr(n.func, 'attr', None) in names or getattr(n.func, 'id', None) in names)


def names(n):
    return {x.id for x in ast.walk(n) if isinstance(x, ast.Name)}


def problems(text):
    """What of the rule a Python file breaks: (line, what)"""
    tree = ast.parse(text)
    parent = {c: p for p in ast.walk(tree) for c in ast.iter_child_nodes(p)}

    def up(n, kinds):
        while n in parent and not isinstance(n, kinds):
            n = parent[n]
        return n

    def in_finally(n):
        while n in parent:
            if isinstance(parent[n], ast.Try) and n in parent[n].finalbody:
                return True
            n = parent[n]
        return False
    uses = False
    out = []
    for n in ast.walk(tree):
        uses = uses or isinstance(n, ast.Call) and ast.unparse(n.func) == 'scratch.folder'
        if not called(n, 'mkdtemp') or any(k.arg == 'dir' for k in n.keywords):
            continue
        a = up(n, ast.stmt)
        mine = names(a.targets[0]) if isinstance(a, ast.Assign) else set()
        scope = up(a, (ast.FunctionDef, ast.AsyncFunctionDef, ast.Module))
        if not any(called(c, 'rmtree') and c.args and names(c.args[0]) & mine and in_finally(c) or
                   called(c, 'register') and names(c) & mine for c in ast.walk(scope)):
            out.append((n.lineno, 'a folder of tempfile.mkdtemp that nothing takes away: '
                                  'scratch.folder (tools/scratch.py)'))
    if uses:
        for n in ast.walk(tree):
            if isinstance(n, ast.Raise) and n.exc and 'SystemExit' in names(n.exc) or \
                    isinstance(n, ast.Call) and ast.unparse(n.func) == 'os._exit':
                out.append((n.lineno, 'an end that tools/scratch.py cannot see: sys.exit'))
    return out


def rule():
    leak = 'import tempfile\ntmp = tempfile.mkdtemp(prefix="x-")\n'
    for text, n, what in (
            (leak, 1, 'a folder left is found'),
            (leak + 'shutil.rmtree(tmp)\n', 1, 'so is one that goes on a pass alone'),
            (leak + 'try:\n    pass\nfinally:\n    shutil.rmtree(tmp)\n', 0, 'one taken away in a finally is fine'),
            ('import scratch\nd = scratch.folder("x-")\nraise SystemExit(1)\n', 1, 'raise SystemExit is found')):
        check(len(problems(text)) == n, what)
    files = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-co', '--exclude-standard', '-z', '--', '*.py'],
                           stdout=subprocess.PIPE, check=True).stdout.decode().split('\0')
    seen, bad = 0, []
    for f in files:
        path = ROOT / f
        if not f or f == 'tools/scratch.py' or not path.is_file():
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        if 'mkdtemp' in text or 'scratch.folder' in text:
            seen += 1
            bad += [f'{f}:{line}: {what}' for line, what in problems(text)]
    for b in bad:
        print('       ' + b)
    check(seen > 50 and not bad, f'every scratch folder of {seen} Python files goes')


SOCKET, PIDFILE = 'ZYPEROS_DIATOM_SOCKET', 'ZYPEROS_DIATOM_PIDFILE'
PID_WHAT = f'{SOCKET} with no {PIDFILE} of its own beside it: /tmp/diatom.pid, which every check shares'


def given(n):
    """The environment names a Python node gives a value, each with the value"""
    if isinstance(n, ast.Call):
        return {k.arg: k.value for k in n.keywords}
    if isinstance(n, ast.Dict):
        return {k.value: v for k, v in zip(n.keys, n.values) if isinstance(k, ast.Constant)}
    if isinstance(n, ast.Assign) and isinstance(n.targets[0], ast.Subscript) and \
            isinstance(n.targets[0].slice, ast.Constant):
        return {n.targets[0].slice.value: n.value}
    return {}


def shared_pid(name, text, resident=False):
    """The lines of a file that name a Diatom's socket and no pid file of
    their own with it. In Python in the same call or dict, for an assignment
    in the same file; in C and shell in the same file. `resident`: a program
    built with src/resident.c, which reads the pid file whatever it sets"""
    if name.endswith('.py') or text.startswith('#!/usr/bin/env python3'):
        sets = [(n, given(n)) for n in ast.walk(ast.parse(text))]
        own = {type(n) for n, g in sets if PIDFILE in g and not isinstance(g[PIDFILE], ast.Constant)}
        return [n.lineno for n, g in sets if SOCKET in g and
                (ast.Assign not in own if isinstance(n, ast.Assign) else
                 isinstance(g.get(PIDFILE, ast.Constant(None)), ast.Constant))]
    sets = r'setenv\("%s"' if name.endswith('.c') else r'(?m)^[^#\n]*\b%s='
    first = re.search(sets % SOCKET, text)
    if not (first or resident) or re.search(sets % PIDFILE, text):
        return []
    return [text.count('\n', 0, first.start()) + 1 if first else 1]


def pid_rule():
    both = f"env.update({SOCKET}=str(s), {PIDFILE}=str(p))\n"
    for name, text, resident, n, what in (
            ('a.py', f'env.update({SOCKET}=str(s))\n', False, 1, 'a socket with no pid file is found'),
            ('a.py', f"env = {{'{SOCKET}': str(s)}}\n", False, 1, 'so is one in a dict'),
            ('a.py', f"env['{SOCKET}'] = str(s)\n", False, 1, 'and one assigned'),
            ('a.py', both + f'env.update({SOCKET}=str(s))\n', False, 1, 'and a second launcher\'s, the first\'s fine'),
            ('a.py', f"env.update({SOCKET}=str(s), {PIDFILE}='/tmp/diatom.pid')\n", False, 1,
             'and one with the same file for every run'),
            ('a.py', both, False, 0, 'one with its own is fine'),
            ('a.c', f'setenv("{SOCKET}", s, 1);\n', False, 1, 'a C program\'s is found'),
            ('a.c', 'int main(void) {}\n', True, 1, 'so is one built with src/resident.c that sets neither'),
            ('a.c', f'setenv("{SOCKET}", s, 1);\nsetenv("{PIDFILE}", p, 1);\n', True, 0, 'one with its own is fine'),
            ('a.sh', f'{SOCKET}=$D/d.sock ./zyperos\n', False, 1, 'a shell script\'s is found')):
        check(len(shared_pid(name, text, resident)) == n, what)
    make = ''.join(p.read_text(errors='replace') for p in (ROOT / 'Makefile', *(ROOT / 'mk').rglob('*.mk')))
    resident = {c for rule in re.findall(r'(?m)^build-native/[^\n:]*:(?:[^\n]*\\\n)*[^\n]*', make)
                if 'src/resident.c' in rule.split() for c in re.findall(r'tools/[\w-]+\.c\b', rule)}
    files = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-co', '--exclude-standard', '-z', '--',
                            'tools', 'diatom/test'], stdout=subprocess.PIPE, check=True).stdout.decode().split('\0')
    seen, bad = 0, []
    for f in files:
        path = ROOT / f
        if not f or f == 'tools/scratch-check.py' or not path.is_file():
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        if SOCKET in text or f in resident:
            seen += 1
            bad += [f'{f}:{line}: {PID_WHAT}' for line in shared_pid(f, text, f in resident)]
    for b in bad:
        print('       ' + b)
    check(seen > 20 and len(resident) > 1 and not bad,
          f'every Diatom of {seen} scripts and programs has a pid file of its own')


def main():
    with tempfile.TemporaryDirectory(prefix='zyperos-scratch-check-') as top:
        helper(Path(top).resolve())
    rule()
    pid_rule()
    print('check-scratch:', f'FAIL {len(fails)}' if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
