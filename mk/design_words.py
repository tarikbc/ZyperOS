#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The design reference's translations have every text it shows.

    python3 mk/design_words.py

The site shows design/DESIGN.md in each of its languages, a paragraph at a
time, and its build stops at a paragraph that design/reference/i18n/ has no
translation of (mk/docsite/design.py). So a line changed in DESIGN.md changes
its row in the ten tables with it. This says each row that is missing, in
every language at once, without a build of the site: `make check-design`.
"""
import sys

import docs
from docsite import design, rules


def main():
    needed = design.written(rules.chapters(), rules.notes(), design.load(design.SOURCE / 'sections.json'),
                            design.guide(), design.payload(docs.ROOT / 'design/mock', 'tokens.js'))
    lacking = {}
    for lang in docs.i18n.site().LANGS:
        code = lang['code']
        if code == 'en':
            continue
        for table, texts in needed.items():
            have = design.load(design.SOURCE / 'i18n' / code / f'{table}.json')
            for text in sorted(texts - have.keys()):
                lacking.setdefault((table, text), []).append(code)
    for (table, text), codes in lacking.items():
        print(f'  FAIL {table}.json has no translation ({", ".join(codes)}): {text}')
    if lacking:
        print('design_words: the site does not build without them: in design/reference/i18n/CODE/ give each'
              ' text its row, the English as the key, and take out the row of the text it replaces', file=sys.stderr)
        return 1
    print('design_words: every text of DESIGN.md and design/library/README.md has its translation in each language')
    return 0


if __name__ == '__main__':
    sys.exit(main())
