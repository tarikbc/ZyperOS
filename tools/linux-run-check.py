#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A command given to tools/linux-run.py runs in the container word for word,
and its exit status comes back.

    make check-linux-run

The tool writes the command into a line for the container's bash. Written with
double quotes, that bash filled in what the command meant for its own shell:
"exit $?" ended with the status of the line before, so a script that failed
was green, and a variable of its own was empty (2026-12-25). Docker is a
stand-in here that runs that line's last command, so this needs none.
"""
import contextlib
import importlib.util
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
fails = []

# The stand-in: what follows the tree's own commit in the line, run here
DOCKER = r'''#!/bin/bash
[ "$1" = run ] || exit 0
exec bash -c "true && ${@: -1:1}" 2>&1
'''
TREE = 'commit -qm tree && '


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails.append(what)


class Train:
    """tools/merge-train.py's part of it: an image, a profile, a folder"""
    def __init__(self, tmp):
        self.LINUX_TIMES, self.SAY = tmp / 'times', self

    def ubuntu_image(self, *_):
        return 'ubuntu'

    def seccomp_profile(self, *_):
        return 'none'

    @contextlib.contextmanager
    def in_box(self, *_):
        yield []

    def end(self):
        pass


def load():
    spec = importlib.util.spec_from_file_location('linux_run', ROOT / 'tools' / 'linux-run.py')
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def main():
    lr, run = load(), subprocess.run
    with tempfile.TemporaryDirectory(prefix='zyperos-linux-run-check-') as tmp:
        tmp = Path(tmp)
        (tmp / 'docker').write_text(DOCKER)
        (tmp / 'docker').chmod(0o755)
        os.environ['PATH'] = f'{tmp}:{os.environ["PATH"]}'
        os.environ.pop('a', None)
        lr.merge_train, lr.tree_tar = lambda: Train(tmp), lambda path: None

        def ran(*cmd):
            """Its exit status and what it said"""
            said = []

            def seen(args, *a, **kw):
                if args[:2] != ['docker', 'run']:
                    return run(args, *a, **kw)
                assert TREE in args[-1], args[-1]
                r = run(args[:-1] + [args[-1].split(TREE, 1)[1]], capture_output=True, text=True)
                said.append(r.stdout)
                return r
            lr.subprocess.run = seen
            try:
                with contextlib.redirect_stdout(io.StringIO()):
                    rc = lr.main(list(cmd))
            finally:
                lr.subprocess.run = run
            return rc, ''.join(said)

        got = ran('bash', '-c', 'false; exit $?')
        check(got[0] == 1, f'a script that ends with the status of a failed command: red {got}')
        got = ran('bash', '-c', 'a=3; echo "it is $a"; exit $a')
        check(got == (3, 'it is 3\n'), f'a variable of the script\'s own: its value, there and as the status {got}')
        words = ['$HOME', 'a "word"', '`echo no`', "it's", 'back\\slash', 'two  spaces', '', '*', '$(echo no)', 'a;b', '!x']
        got = ran('printf', '[%s]\\n', *words)
        check(got == (0, ''.join(f'[{w}]\n' for w in words)), f'each word arrives as it was given {got}')
        got = ran('WHERE=there', 'sh', '-c', 'echo $WHERE')
        check(got == (0, 'there\n'), f'a variable set before the command is still that {got}')
        got = ran('sh', '-c', 'echo ZmFsc2U7IGV4aXQgJD8K | base64 -d | sh')
        check(got[0] == 1, f'a script sent encoded, as before {got}')
        got = ran('make', '--version')
        check(got[0] == 0 and 'Make' in got[1], f'make and its words, as make preflight gives them ({got[0]})')
    print(f'check-linux-run: {"all passed" if not fails else f"{len(fails)} FAILED"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
