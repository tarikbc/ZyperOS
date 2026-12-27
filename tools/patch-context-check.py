#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Can GNU patch find the place of every change in our patches?

    python3 tools/patch-context-check.py [PATCH...]    all of git's *.patch without a name

The builds call GNU patch, most of them with no fuzz (patch -F0, as Buildroot
does). A change with fewer unchanged lines below it than above it is the end
of the file to GNU patch: it looks for it there and nowhere else, and refuses
it ("Hunk #1 FAILED") where the file goes on. macOS's patch and git apply take
such a change, so it shows only when a kernel is built.

diff writes 3 lines above and below, and fewer below only at a real end of a
file, where nothing is wrong. So two things are said here:

- more than 3 lines above and fewer below: a patch made with git diff -W (whole
  functions) or by hand. Make it with -U and a number that gives each change as
  many lines below as above;
- fewer below than above, and a later change to the same file in the patch:
  that cannot be the file's end.

A patch that holds the whole file (diff -U 9999, and its head says so) ends at
the file's real end: its one change to the file, from line 1 on both sides, is
right with any number of lines below.

What this cannot see, as the file itself is not here: a patch cut by hand to 3
above and fewer below as its last change, in the middle of a file.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

HUNK = re.compile(r'@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@')
DIFF_LINES = 3
WHOLE = 'diff -U 9999'          # in the words above a patch that holds the whole file


def hunks(text):
    """(file, the @@ line's numbers, lines above, lines below) of each change"""
    out, name, lines = [], '?', text.split('\n')
    i = 0
    while i < len(lines):
        line = lines[i]
        i += 1
        if line.startswith('+++ '):
            name = line[4:].split('\t')[0]
        m = HUNK.match(line)
        if not m:
            continue
        old, new = (int(m[k]) if m[k] else 1 for k in (2, 4))
        kinds = []
        while i < len(lines) and (old > 0 or new > 0):
            kind = lines[i][:1] or ' '      # an empty line that lost its space
            i += 1
            if kind == '\\':                # "\ No newline at end of file"
                continue
            kinds.append(kind)
            old -= kind in ' -'
            new -= kind in ' +'
        changed = [k for k, kind in enumerate(kinds) if kind != ' ']
        if changed:
            out.append((name, m[0], changed[0], len(kinds) - 1 - changed[-1]))
    return out


def faults(text):
    """What GNU patch would look for at the end of a file, and is not there"""
    found = hunks(text)
    whole = WHOLE in text.split('\n--- ')[0]
    said = []
    for n, (name, at, above, below) in enumerate(found):
        if below >= above:
            continue
        later = any(f[0] == name for f in found[n + 1:])
        only = sum(f[0] == name for f in found) == 1
        if whole and only and re.match(r'@@ -1,\d+ \+1,\d+ @@', at):
            continue            # its last line is the file's
        if above > DIFF_LINES or later:
            said.append(f'{name} {at}: {above} lines above the change, {below} below'
                        + (', and a later change to the same file' if later else ''))
    return said


def made(above, below, at=20):
    """A made-up change, one line for another"""
    return (f'@@ -{at},{above + below + 1} +{at},{above + below + 1} @@ f()\n'
            + ' a\n' * above + '-old\n+new\n' + ' b\n' * below)


def test():
    head = '--- a/f.c\n+++ b/f.c\n'
    other = '--- a/g.c\n+++ b/g.c\n'
    says = f'The diff is the whole file ({WHOLE}).\n\n'
    for want, what, text in (
            (0, 'three lines above and below', head + made(3, 3)),
            (0, "the file's end, as diff writes it", head + made(3, 0)),
            (0, "the file's start", head + made(0, 3, 1)),
            (0, 'a hundred above and below', head + made(100, 100)),
            (0, 'more below than above', head + made(5, 9)),
            (0, 'the end of one file, then another file', head + made(3, 1) + other + made(3, 3)),
            (0, 'a last line with no line end', head + made(3, 0) + '\\ No newline at end of file\n'),
            (0, 'the whole file, and the patch says so', says + head + made(81, 5, 1)),
            (1, 'the whole file, not said', head + made(81, 5, 1)),
            (1, 'said, and not from line 1', says + head + made(81, 5)),
            (2, 'said, and two changes to the file', says + head + made(81, 5, 1) + made(48, 42, 300)),
            (1, 'whole functions, 48 above and 42 below', head + made(48, 42)),
            (1, 'one line fewer below', head + made(4, 3)),
            (1, 'fewer below, then a later change to the file', head + made(3, 1) + made(3, 3, 90)),
            (2, 'whole functions, twice', head + made(48, 42) + made(88, 21, 300))):
        got = len(faults(text))
        if got != want:
            sys.exit(f'patch-context-check: its own test: {what}: {got} said, {want} wanted')


def gnu(lines, text):
    """How patch ends with this patch on a file of these lines"""
    with tempfile.TemporaryDirectory() as d:
        pathlib.Path(d, 'f').write_text(''.join(lines))
        return subprocess.run(['patch', '-F0', '-p1', '-s', '--batch', '-d', d], input=text,
                              capture_output=True, text=True).returncode


def tried():
    """The rule on GNU patch itself, where patch is that one: a file of 60
    lines and a change to line 30 with 8 lines above it"""
    said = subprocess.run(['patch', '--version'], capture_output=True, text=True).stdout
    if not said.startswith('GNU patch'):
        print('  skipped: the rule tried on GNU patch, patch here is another one')
        return 'the rule not tried'
    lines = [f'line {n}\n' for n in range(1, 61)]
    for below, last, goes in ((8, 60, True), (9, 60, True), (7, 60, False), (0, 60, False), (7, 37, True)):
        part = lines[21:30 + below]
        text = ('--- a/f\n+++ b/f\n' + f'@@ -22,{len(part)} +22,{len(part)} @@\n'
                + ''.join('-' + x + '+new\n' if x == lines[29] else ' ' + x for x in part))
        ended = gnu(lines[:last], text)
        if (ended == 0) != goes or len(faults(text)) != (below < 8):
            sys.exit(f'patch-context-check: 8 lines above and {below} below, a file of {last} lines: '
                     f'GNU patch ends with {ended}, the rule here says otherwise')
    # A patch that holds the whole file, 49 lines above its change and 10 below: right on that
    # file, refused on one with a line more, so a changed file cannot take it unseen
    text = (f'The whole file ({WHOLE}).\n\n--- a/f\n+++ b/f\n@@ -1,60 +1,60 @@\n'
            + ''.join('-' + x + '+new\n' if x == lines[49] else ' ' + x for x in lines))
    for more, goes in (([], True), (['one more\n'], False)):
        if (gnu(lines + more, text) == 0) != goes or faults(text):
            sys.exit(f'patch-context-check: a patch with the whole file, on a file with {len(more)} '
                     'lines more: GNU patch does not do what the rule here says')
    return 'the rule tried on ' + said.split('\n')[0]


def main():
    test()
    names = sys.argv[1:] or subprocess.run(
        ['git', 'ls-files', '-z', '*.patch'], check=True, capture_output=True,
        text=True).stdout.split('\0')[:-1]
    if not names:
        sys.exit('patch-context-check: no patch to read')
    changes = bad = 0
    for path in names:
        with open(path, encoding='utf-8', errors='replace', newline='') as f:
            text = f.read()
        changes += len(hunks(text))
        for line in faults(text):
            bad += 1
            print(f'{path}: {line}', file=sys.stderr)
    if bad:
        sys.exit(f'patch-context-check: GNU patch looks for {bad} of {changes} changes only at the '
                 'end of the file. Make the patch with as many lines below each change as above it')
    print(f'patch-context-check: ok ({len(names)} patches, {changes} changes; {tried()})')


if __name__ == '__main__':
    main()
