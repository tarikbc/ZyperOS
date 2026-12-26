#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Text is added to a buffer with text_addf (src/textadd.h): no `at += snprintf`
in src/ or diatom/src/.

snprintf returns the length the text would have had. Added to a position, it
can pass the buffer's size, and the next `size - at` is then no small number.
text_addf keeps the position under the size and says when it cut.

    python3 tools/textadd-check.py        (make check-textadd runs it)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FOLDERS = ('src', 'diatom/src')
SKIP = 'third_party'          # other people's code, kept as it came

# `x += snprintf(`, with any casts and brackets before the call, and the same
# written out as `x = x + snprintf(`
CAST = r'(?:\(\s*(?:unsigned\s+)?[a-z_0-9]+\s*\)\s*|\(\s*)*'
BARE = re.compile(r'(?:\+=|([A-Za-z_][\w.\->\[\]]*)\s*=\s*\1\s*\+)\s*' + CAST + r'v?sn?printf\s*\(')
CODE = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)


def code_of(text):
    """The C with its comments and strings emptied, every line where it was"""
    return CODE.sub(lambda m: '\n' * m.group(0).count('\n') if m.group(0)[0] == '/' else '""', text)


def bare_lines(text):
    code = code_of(text)
    return [code.count('\n', 0, m.start()) + 1 for m in BARE.finditer(code)]


# The rule's own proof: what it must see, and what it must leave alone
CAUGHT = ('at += snprintf(b + at, n - at, "x");',
          'at += (size_t)snprintf(b + at, n - at, "x");',
          'k->at += (int)vsnprintf(b, n, f, ap);',
          'at +=\n\t(size_t)(snprintf(b, n, "x"));',
          'o += sprintf(o, "x");',
          'at = at + snprintf(b + at, n - at, "x");')
LEFT = ('at = (size_t)snprintf(b, n, "x");',
        'text_addf(b, n, &at, "x");',
        '/* at += snprintf(b, n, "x"); */',
        'puts("at += snprintf(");',
        'int w = snprintf(b + at, n - at, "x");')


def main():
    for s in CAUGHT:
        if not bare_lines(s):
            sys.exit(f'textadd-check: the rule misses {s!r}')
    for s in LEFT:
        if bare_lines(s):
            sys.exit(f'textadd-check: the rule takes {s!r}')
    found = []
    for folder in FOLDERS:
        for f in sorted((ROOT / folder).rglob('*.[ch]')):
            if SKIP not in f.parts:
                found += [f'{f.relative_to(ROOT)}:{n}' for n in bare_lines(f.read_text(errors="replace"))]
    for where in found:
        print(f'{where}: text added with += snprintf(): use text_addf() (src/textadd.h)')
    if found:
        sys.exit(f'textadd-check: {len(found)} bare')
    print('textadd-check: every text added with a bound')


if __name__ == '__main__':
    main()
