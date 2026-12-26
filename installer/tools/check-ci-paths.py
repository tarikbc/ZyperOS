#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Whether CI runs the installer's Rust tests for every file they read.

.github/workflows/installer.yml starts for the paths it lists. The tests hold
the installer to files all over the repository (boot scripts, card layouts,
profiles), and a change to one that is not on the list turns them red with
nobody told: the R36S's boot-slots.cmd did (#1293).

Read from the sources: a "../../../FILE" or CARGO_MANIFEST_DIR's
"/../../FILE", a repo.join("FILE"), a board("ID").join("FILE") (a {} in one is
any name), each flavor's defconfig and fragments, and what
installer/tools/design-files.py copies. A path put together in another way is
not seen: write it as one of these.

    python3 installer/tools/check-ci-paths.py
"""
from pathlib import Path
import importlib.util
import re
import sys

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent.parent
WORKFLOW = '.github/workflows/installer.yml'
BUILDROOT = 'plastron/buildroot/'


def rule(glob):
    """GitHub's path glob as a pattern: * stays in one folder, ** does not"""
    return re.compile(''.join({'**': '.*', '*': '[^/]*'}.get(p, re.escape(p)) for p in re.split(r'(\*\*|\*)', glob)))


def listed():
    text = (REPO / WORKFLOW).read_text()
    block = re.search(r'^    paths:\n((?:      .*\n)+)', text, re.M).group(1)
    return [rule(g) for g in re.findall(r'^      - (\S+)$', block, re.M)]


def reads():
    """Each path the tests read, with * for what a test fills in, and who reads it"""
    out = {}
    for f in sorted((TOOLS.parent / 'src-tauri' / 'src').glob('*.rs')):
        text = f.read_text()
        for pattern, before in ((r'"\.\./\.\./\.\./([^"]+)"', ''), (r'"/\.\./\.\./([^"]+)"', ''),
                                (r'\brepo\.join\((?:format!\()?"([^"]+)"', ''),
                                (r'\b(?:board\([^()]*(?:\(\))?\))\.join\("([\w.-]+\.(?:cmd|cfg|txt))"', BUILDROOT + 'board/*/')):
            for path in re.findall(pattern, text):
                out[before + re.sub(r'\{[^}]*\}', '*', path)] = f.name
    for f in (REPO / BUILDROOT / 'board').glob('*/*.flavor'):
        for key, value in re.findall(r'^(DEFCONFIG|FRAGMENTS)=(.*)$', f.read_text(), re.M):
            for name in value.strip('"').split():
                out[BUILDROOT + ('configs/' if key == 'DEFCONFIG' else 'board/') + name] = f.name
    out[BUILDROOT + 'package/*/*.mk'] = 'cards.rs'
    spec = importlib.util.spec_from_file_location('design_files', TOOLS / 'design-files.py')
    design = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(design)
    for src in design.files().values():
        out[str(src.relative_to(REPO))] = 'design-files.py'
    return out


def main():
    rules, bad, n = listed(), 0, 0
    for path, reader in sorted(reads().items()):
        if (REPO / path).is_dir():
            continue
        found = sorted(str(f.relative_to(REPO)) for f in REPO.glob(path))
        n += len(found)
        if not found:
            print(f'check-ci-paths: {reader} reads {path}, which is not in the repository', file=sys.stderr)
            bad = 1
        for k in found:
            if not any(r.fullmatch(k) for r in rules):
                print(f'check-ci-paths: {reader} reads {k}, and {WORKFLOW} does not start for it', file=sys.stderr)
                bad = 1
    if not bad:
        print(f"check-ci-paths: CI runs the installer's tests for each of the {n} files they read")
    return bad


if __name__ == '__main__':
    sys.exit(main())
