#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-confirm-lists: the two confirm checks fail when they should, and need
no edit when a question is added (tools/confirm-check.c, tools/confirm-fit-check.py).

    python3 tools/confirm-lists-check.py        (make check-confirm-lists)

The two checks held the number of questions as a number written in them. Two
changes that each added a question each raised it by one from the same
number; joined, the two agreed on a number that was one short, with no
conflict, and each change was green alone. The numbers are gone: the questions
are held by name. This holds that what the numbers guarded is still guarded,
with each fault planted and seen to fail:

  - a name in the list of questions that lose something (LOSES) that no
    question has, one that is there twice, and one of a question that loses
    nothing; the same for the list where B gives no answer (B_NONE);
  - a question the launcher does not lay out, and one it lays out that the
    table does not have, each named by the fit check; and a table with no
    name in it, which fails the fit check before anything is laid out;
  - and two questions added to the table, as two changes would add one each:
    the check passes with no edit of its own, and counts two more.

It builds tools/confirm-check.c as `make check-confirm` does, with a name
planted (CONFIRM_PLANT_LOSES, CONFIRM_PLANT_B_NONE), and asks the fit check's
own functions; no launcher runs."""
import contextlib
import importlib.util
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = os.environ.get('CC', 'cc')
FLAGS = ['-std=gnu11', '-Wall', '-Wextra', '-D_GNU_SOURCE', '-O1', '-g']
SAID = re.compile(r'^check-confirm: (\d+) questions, (\d+) marked as losing something', re.M)
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def built(tmp, name, tree=ROOT, plant=()):
    """tools/confirm-check.c of `tree`, built with `plant` and run: its exit code and what it said"""
    out = Path(tmp) / name
    r = subprocess.run([CC, *FLAGS, *plant, '-o', str(out), 'tools/confirm-check.c', 'src/confirmq.c',
                        'src/i18n.c', 'src/i18n_tables.c'], cwd=tree, text=True, errors='replace',
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode:
        return None, r.stdout
    r = subprocess.run([str(out)], cwd=tree, text=True, errors='replace', stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=120)
    return r.returncode, r.stdout


def with_two_more(tmp):
    """A copy of the tree's src/ and of the check, the table with two questions more, as two
    changes would add one each: two names in the list of questions, two rows in the table. The
    check itself is the tree's, not edited."""
    tree = Path(tmp) / 'two-more'
    (tree / 'src').mkdir(parents=True)
    (tree / 'tools').mkdir()
    for f in (ROOT / 'src').iterdir():
        if f.is_file() and f.name not in ('confirmq.c', 'confirmq.h'):
            os.symlink(f, tree / 'src' / f.name)
    shutil.copy(ROOT / 'tools/confirm-check.c', tree / 'tools/confirm-check.c')
    head = (ROOT / 'src/confirmq.h').read_text()
    body = (ROOT / 'src/confirmq.c').read_text()
    count = re.search(r'^\tCQ_COUNT\b', head, re.M)
    table = body.index('static const cq_def CQ[CQ_COUNT] = {')
    end = body.index('\n};', table)
    like = re.search(r'\[CQ_SYNC_STOP\] = \{ "sync-stop", ([^}]*)\}', body)
    if not count or not like:
        return None
    (tree / 'src/confirmq.h').write_text(head[:count.start()] + '\tCQ_PLANTED_ONE,\n\tCQ_PLANTED_TWO,\n' + head[count.start():])
    rows = ''.join('\n\t[CQ_PLANTED_%s] = { "planted-%s", %s},' % (n.upper(), n, like.group(1)) for n in ('one', 'two'))
    (tree / 'src/confirmq.c').write_text(body[:end] + rows + body[end:])
    return tree


def main():
    with tempfile.TemporaryDirectory(prefix='zyperos-confirm-lists-') as tmp:
        print('the check as it is:')
        rc, said = built(tmp, 'plain')
        now = SAID.search(said or '')
        check(rc == 0 and now is not None, f'it passes, and says how many questions there are ({(said or "").strip()[-160:]!r})')
        if rc != 0 or not now:
            print(said)
            return 1
        questions, loses = int(now.group(1)), int(now.group(2))

        print('a name planted in a list:')
        for flag, name, want, why in (
            ('CONFIRM_PLANT_LOSES', 'no-such-question', 'FAIL LOSES names a question that is in the table: no-such-question',
             'a name in LOSES that no question has'),
            ('CONFIRM_PLANT_LOSES', 'game-delete', 'FAIL LOSES names a question once: game-delete', 'a name in LOSES twice'),
            ('CONFIRM_PLANT_LOSES', 'sync-stop', 'FAIL sync-stop marked as losing something', 'a question in LOSES that loses nothing'),
            ('CONFIRM_PLANT_B_NONE', 'no-such-question', 'FAIL B_NONE names a question that is in the table: no-such-question',
             'a name in B_NONE that no question has'),
            ('CONFIRM_PLANT_B_NONE', 'usb-offer', 'FAIL B_NONE names a question once: usb-offer', 'a name in B_NONE twice'),
            ('CONFIRM_PLANT_B_NONE', 'game-delete', 'FAIL game-delete: B', 'a question in B_NONE where B gives the left answer'),
        ):
            rc, said = built(tmp, 'planted', plant=[f'-D{flag}="{name}"'])
            check(rc == 1 and want in (said or ''), f'{why}: the check fails and names it ({(said or "").strip().splitlines()[:1]})')

        print('two questions more in the table, the check not edited:')
        tree = with_two_more(tmp)
        check(tree is not None, 'the table and its list of questions are where this reads them')
        if tree:
            rc, said = built(tmp, 'check-two-more', tree=tree)
            then = SAID.search(said or '')
            check(rc == 0 and then is not None and int(then.group(1)) == questions + 2 and int(then.group(2)) == loses,
                  f'it passes and counts two more, {questions + 2} ({(said or "").strip()[-200:]!r})')

        print('the fit check, by its own functions:')
        spec = importlib.util.spec_from_file_location('confirm_fit', ROOT / 'tools/confirm-fit-check.py')
        fit = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(fit)
        table = fit.table_names()
        check(len(table) == questions and 'game-delete' in table,
              f'it reads every question of the table by name: {len(table)} of the {questions} the table has')
        check(fit.unlike('pixel2 en', set(table), table) == [], 'the table\'s own questions laid out: nothing to say')
        gone = fit.unlike('pixel2 en', set(table) - {'game-delete'}, table)
        check(len(gone) == 1 and 'not laid out: game-delete' in gone[0] and gone[0].startswith('pixel2 en: '),
              f'a question the launcher leaves out is named ({gone})')
        more = fit.unlike('brick', set(table) | {'no-such-question'}, table)
        check(len(more) == 1 and more[0].endswith('no question of src/confirmq.c: no-such-question'),
              f'a question laid out that the table does not have is named ({more})')
        if tree:
            check(fit.table_names(tree / 'src/confirmq.c') == table | {'planted-one', 'planted-two'},
                  'two questions more in the table are two names more, with no edit')
        empty = Path(tmp) / 'empty.c'
        empty.write_text('static const cq_def CQ[CQ_COUNT] = {\n};\n')
        check(fit.table_names(empty) == set(), 'a table with no row has no name')
        real, said = fit.table_names, io.StringIO()
        fit.table_names = lambda source=None: set()
        try:
            with contextlib.redirect_stdout(said):
                rc = fit.main()
        finally:
            fit.table_names = real
        check(rc == 1 and said.getvalue().startswith('FAIL no question'),
              f'and with no name read, the fit check fails before anything is laid out ({said.getvalue().strip()!r})')
    if fails:
        print(f'check-confirm-lists: {len(fails)} failed')
        return 1
    print(f'check-confirm-lists: the lists held by name ({questions} questions, {loses} that lose something), each planted '
          'fault seen, two questions more with no edit')
    return 0


if __name__ == '__main__':
    sys.exit(main())
