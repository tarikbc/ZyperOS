#!/usr/bin/env python3
"""The notices file of the card's beehive binary, from what
mk/beehive-licenses.sh gathered (see there).

    mk/beehive-licenses.py GATHERED PIN OUT

A text several of them share word for word is written once, under all their
names. One with no license found, or that names no copyright where its license
wants one, stops it.
"""
import re
import sys
from pathlib import Path

W, PIN, OUT = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
MIT = re.compile(r'MIT(?!-?0)')

groups = {}     # the text, its white space evened out: [text, [names]]


def add(name, text):
    text = '\n'.join(l.rstrip() for l in text.replace('\r', '').replace('\t', '    ').split('\n')).strip('\n')
    if not text.strip():
        raise SystemExit(f'!! {name}: an empty license')
    names = groups.setdefault(' '.join(text.split()), [text, []])[1]
    if name not in names:
        names.append(name)


def chosen(files, spdx):
    """The files of a crate's license: MIT's where it can be chosen"""
    mit = [f for f in files if MIT.search(f.name)]
    if mit and MIT.search(spdx):
        return mit
    if 'MIT-0' in spdx:         # MIT with no notice asked for
        return [f for f in files if 'MIT0' in f.name]
    return [f for f in files if 'THIRD-PARTY' not in f.name]


def crate(d, who, spdx):
    files = sorted(f for g in ('LICEN[CS]E*', 'license*', 'COPYING*', 'LICENSES/*') for f in d.glob(g) if f.is_file())
    files = list({f.name.lower(): f for f in files}.values())
    if not files:
        raise SystemExit(f'!! {who} has no license file: find it and add it here')
    for f in chosen(files, spdx):
        add(who, f.read_text())


def crates():
    # a crate's repository license, for the crates published without one
    kept = {'chd': 'chd', 'vorbis_rs': 'vorbis-rs', 'ogg_next_sys': 'vorbis-rs',
            'aotuv_lancer_vorbis_sys': 'vorbis-rs'}
    carried = {'ogg_next_sys': [('libogg (Xiph.Org)', 'ogg_vendor/COPYING')],
               'aotuv_lancer_vorbis_sys': [('libvorbis (Xiph.Org, with aoTuV and Lancer)', 'vorbis_vendor/COPYING')],
               'zstd-sys': [('zstd (Meta)', 'zstd/LICENSE')]}
    for line in (W / 'crates').read_text().splitlines():
        name, spdx = line.split('|')
        name, ver = name.split()[:2]
        ver = ver.lstrip('v')
        if name == 'beehive':
            add(f'beehive {ver}', next((W / f'beehive-{PIN}').glob('LICENSE')).read_text())
            continue
        d = W / 'registry' / f'{name}-{ver}'
        if not d.is_dir():
            raise SystemExit(f'!! no source of {name} {ver}')
        who = f'{name} {ver} ({spdx})'
        for lib, path in carried.get(name, []):
            add(lib, (d / path).read_text())
        if name in kept:
            add(who, (W / 'extra' / kept[name]).read_text())
            continue
        crate(d, who, spdx)


def rust():
    """Rust's standard library, and the crates it is built of"""
    libs = {n.replace('-', '_') for n in (W / 'std').read_text().split()}
    ver = (W / 'rustc').read_text().split()[1]
    seen = set()
    for d in sorted((W / 'std-crates').iterdir()):
        name, v = d.name.rsplit('-', 1)
        spdx = re.search(r'^license = "(.*)"', (d / 'Cargo.toml').read_text(), re.M).group(1)
        crate(d, f"{name} {v} ({spdx}), in Rust's standard library", spdx)
        seen.add(name.replace('-', '_'))
    own = {'alloc', 'core', 'std', 'std_detect', 'sysroot', 'test', 'proc_macro', 'panic_abort', 'panic_unwind',
           'unwind', 'profiler_builtins', 'compiler_builtins', 'rustc_std_workspace_alloc',
           'rustc_std_workspace_core', 'rustc_std_workspace_std'}
    if libs - own - seen:
        raise SystemExit(f"!! no source of these in Rust's standard library: {sorted(libs - own - seen)}")
    # the library's own is MIT or Apache-2.0: its copyright, with MIT's words
    mit = next(x for x, (_, names) in groups.items() if any(n.startswith('libc ') for n in names))
    words = groups[mit][0]
    add(f"Rust's standard library {ver} (MIT OR Apache-2.0)",
        'Copyright (c) The Rust Project Developers (see https://thanks.rust-lang.org)\n\n'
        + words[words.index('Permission is hereby granted'):])
    uni = next(iter(sorted((W / 'registry').glob('unicode-ident-*/LICENSE-UNICODE'))))
    add("Unicode's tables in Rust's standard library (Unicode-3.0)", uni.read_text())


crates()
rust()
add('musl (MIT), the C library it is linked with', (W / 'extra' / 'musl').read_text())

for text, names in groups.values():
    if not re.search(r'opyright|\(C\) \d{4}', text) and 'MIT-0' not in names[0]:
        raise SystemExit(f'!! {names}: no copyright notice in its license')
rule = '=' * 78
out = [f'''What is inside beehive, the packer for Beehive packs (ZyperOS/beehive)
https://github.com/moroboshi69/beehive at {PIN}

The binary is static: the parts below are in it, each under its own license,
with its own copyright notice. Where a part's authors offer a choice of
licenses that has MIT in it, it is here under MIT.

LLVM's libunwind and the parts of its compiler-rt in Rust's compiler_builtins
are in it too, under the Apache License 2.0 with the LLVM exception, which
asks for no notice in a program they are compiled into.

Written by mk/beehive-licenses.sh; not edited by hand.
''']
for text, names in groups.values():
    out.append('\n'.join([rule, *names, rule, '', text, '']))
OUT.write_text('\n'.join(out))
print(f'{OUT}: {sum(len(n) for _, n in groups.values())} parts, {len(groups)} texts')
