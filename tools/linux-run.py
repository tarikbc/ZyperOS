#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A command run in Ubuntu 24.04 as CI's Linux job has it, on this tree as it
is now, from a Mac (Docker).

    python3 tools/linux-run.py [--env NAME=VALUE]... COMMAND...
    python3 tools/linux-run.py make preflight PREFLIGHT_BASE= PREFLIGHT_LINUX=0

The image is tools/merge-train.py's own (zyperos-ubuntu-ci, ubuntu:24.04 with
tools/ubuntu-setup.sh, built once a version of that script), run the same
way: as a user that is not root, under Docker's default seccomp profile with
the one rule Chrome's sandbox needs, with --init. The tree goes in as a tar of
its files as they are in this worktree (committed or not, new ones too, not
the ignored ones) and is a git repository of its own in there, one commit,
for the checks that ask git. The checks' times there are the Docker half's
own record (tools/check-run.py's CHECK_TIMES_FILE), kept between runs.
CHECK_JOBS goes in as it is (8 unless it is set).

make preflight runs it for its Linux half: GCC with -Werror fails what
clang passes (a format-truncation a train found only in its Linux half,
2026-12-13). Exit status the command's; 2 when Docker is not running. The
command's words arrive as they are given (make check-linux-run).
"""
import importlib.util
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent


def merge_train():
    spec = importlib.util.spec_from_file_location('merge_train', ROOT / 'tools' / 'merge-train.py')
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def tree_tar(path):
    """This worktree's files as they are: tracked (as on disk) and new, not
    ignored, into a tar at path"""
    r = subprocess.run(['git', 'ls-files', '-z', '--cached', '--others', '--exclude-standard'], cwd=ROOT,
                       capture_output=True, check=True)
    names = [n for n in r.stdout.decode().split('\0') if n and (ROOT / n).is_file()]
    listing = path.with_suffix('.list')
    listing.write_bytes(b'\0'.join(n.encode() for n in names) + b'\0')
    subprocess.run(['tar', '-cf', str(path), '--null', '-T', str(listing)], cwd=ROOT, check=True,
                   env=dict(os.environ, COPYFILE_DISABLE='1'))
    listing.unlink()


def main(argv):
    env, cmd = [], []
    i = 0
    while i < len(argv):
        if argv[i] == '--env' and i + 1 < len(argv):
            env.append(argv[i + 1])
            i += 2
            continue
        cmd = argv[i:]
        break
    if not cmd:
        print(__doc__)
        return 2
    if not shutil.which('docker') or subprocess.run(['docker', 'info'], capture_output=True).returncode:
        print('linux-run: Docker is not running: the Linux half not run (start Docker, or '
              'PREFLIGHT_LINUX=0 to leave it out knowingly)', file=sys.stderr)
        return 2
    mt = merge_train()
    with tempfile.TemporaryDirectory(prefix='zyperos-linux-run-') as tmp:
        tmp = Path(tmp)
        tag = mt.ubuntu_image(ROOT)
        seccomp = mt.seccomp_profile(ROOT, tmp)
        (tmp / 'in').mkdir()
        tree_tar(tmp / 'in' / 'tree.tar')
        mt.LINUX_TIMES.mkdir(parents=True, exist_ok=True)
        # Each word quoted for the bash that reads it: a $ in it is the command's own
        line = shlex.join(cmd)
        script = ('set -e; mkdir -p /home/ci/work && cd /home/ci/work && tar -xf /in/tree.tar && '
                  'git init -q && git add -A && git -c user.name=tree -c user.email=tree@localhost '
                  'commit -qm tree && ' + line)
        args = ['docker', 'run', '--rm', '--init', '-u', 'ci',
                '-e', 'CHECK_JOBS=' + (os.environ.get('CHECK_JOBS') or '8'),
                '-e', 'CHECK_TIMES_FILE=/times/check-times.tsv',
                '--security-opt', 'seccomp=%s' % seccomp,
                '-v', '%s:/in:ro' % (tmp / 'in'), '-v', '%s:/times' % mt.LINUX_TIMES]
        for e in env:
            args += ['-e', e]
        print(f'linux-run: {line} in {tag}', flush=True)
        # Its runner measures time at its end; said here for it (tools/calm.py)
        try:
            mt.SAY.what = 'a preflight'
            with mt.SAY.in_box(ROOT) as said:
                return subprocess.run(args + said + [tag, 'bash', '-c', script]).returncode
        finally:
            mt.SAY.end()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
