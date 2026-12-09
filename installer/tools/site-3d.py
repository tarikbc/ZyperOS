#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Copies the site's 3D handhelds into the installer's page, or checks the
copy: site/pixel2.js (the renderer), site/devices.json (each handheld's
model, poster, frame and light), each model's .glb and poster from
site/models (the cards show the posters; the site's thumbnails are for its
own row), and the ZyperOS screen the site puts on each
model first (res/readme/<captures>/systems.png, as mk/site.sh copies it to
the site's img/), into ui/3d/ with the site's own layout. Only the handhelds
the installer knows (app.js's DEVICES) are copied.

    python3 tools/site-3d.py            copies them, and removes what the list no longer has
    python3 tools/site-3d.py --check    says what differs, and fails, when the copy is not the site's
    python3 tools/site-3d.py --three DIR
                                        copies three.js from DIR (an npm package's node_modules/three)
                                        into ui/vendor/three: the files site/pixel2.js imports

They are copies, as ui/fonts and the Zyper marks are (tools/check-design.sh),
because the page is built from ui/ alone (Tauri's frontendDist) on every
system, and tools/release.sh's Docker builds see only this folder. Git keeps
one copy of a file that is the same in two places. tools/check-design.sh
runs the check.

Python's standard library only.
"""
from pathlib import Path
import argparse
import filecmp
import json
import re
import shutil
import sys

INSTALLER = Path(__file__).resolve().parent.parent
REPO = INSTALLER.parent
SITE = REPO / 'site'
READMES = REPO / 'res' / 'readme'
OUT = INSTALLER / 'ui' / '3d'
THREE = INSTALLER / 'ui' / 'vendor' / 'three'
# The files site/pixel2.js needs from three.js, by their place in its package
# (r186 on ships no .min.js: the module and its core as they are)
THREE_FILES = ['LICENSE', 'package.json', 'build/three.module.js', 'build/three.core.js',
               'examples/jsm/loaders/GLTFLoader.js', 'examples/jsm/utils/BufferGeometryUtils.js',
               'examples/jsm/utils/SkeletonUtils.js', 'examples/jsm/environments/RoomEnvironment.js']


def fail(msg):
    print(f'site-3d: {msg}', file=sys.stderr)
    sys.exit(1)


def installer_devices():
    """app.js's DEVICES ids: the handhelds the installer knows"""
    js = (INSTALLER / 'ui' / 'app.js').read_text()
    m = re.search(r'/\* devices \*/(.*?)/\* /devices \*/', js, re.S)
    if not m:
        fail("ui/app.js has no /* devices */ list")
    return [d['id'] for d in json.loads(m.group(1))]


def files():
    """Each file of the copy: its place in ui/3d, and where it comes from"""
    want = {'pixel2.js': SITE / 'pixel2.js', 'devices.json': SITE / 'devices.json'}
    known = installer_devices()
    for d in json.loads((SITE / 'devices.json').read_text())['devices']:
        if d['id'] not in known:
            continue
        for key in ('glb', 'poster'):
            want[d['model'][key]] = SITE / d['model'][key]
        # The site's first screen on it (site/landing.js, shot()): its own
        # capture, or its swap for that screen, or the page's own
        name = d.get('swap', {}).get('systems', 'systems')
        sub = f"{d['captures']}/" if d.get('captures') else ''
        want[f'img/{sub}{name}.png'] = READMES / f'{sub}{name}.png'
    for src in want.values():
        if not src.is_file():
            fail(f'{src.relative_to(REPO)} is missing')
    return want


def have():
    return {p.relative_to(OUT).as_posix() for p in OUT.rglob('*') if p.is_file()} if OUT.is_dir() else set()


def check():
    want = files()
    bad = [f'ui/3d/{k} differs from {v.relative_to(REPO)}' for k, v in sorted(want.items())
           if not (OUT / k).is_file() or not filecmp.cmp(OUT / k, v, shallow=False)]
    bad += [f'ui/3d/{k} is not the site\'s any more' for k in sorted(have() - set(want))]
    for line in bad:
        print(f'site-3d: {line}', file=sys.stderr)
    if bad:
        fail("copy them over with 'python3 tools/site-3d.py' in installer/")
    print(f'site-3d: ui/3d is the site\'s ({len(want)} files)')


def copy():
    want = files()
    for k, v in want.items():
        (OUT / k).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(v, OUT / k)
    for k in have() - set(want):
        (OUT / k).unlink()
    for d in sorted((p for p in OUT.rglob('*') if p.is_dir()), reverse=True):
        if not any(d.iterdir()):
            d.rmdir()
    print(f'site-3d: copied {len(want)} files to ui/3d')


def three(src):
    src = Path(src)
    pkg = json.loads((src / 'package.json').read_text())
    if pkg.get('name') != 'three':
        fail(f'{src} is not three.js')
    # Every file there before the old copy goes, so a version that lacks
    # one leaves ui/vendor/three as it was
    for f in THREE_FILES:
        if not (src / f).is_file():
            fail(f'{src / f} is missing')
    if THREE.is_dir():
        shutil.rmtree(THREE)
    for f in THREE_FILES:
        (THREE / f).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src / f, THREE / f)
    print(f"site-3d: three.js {pkg['version']} copied to ui/vendor/three")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true', help='check the copy, change nothing')
    ap.add_argument('--three', metavar='DIR', help='copy three.js from DIR into ui/vendor/three')
    a = ap.parse_args()
    if a.three:
        three(a.three)
    elif a.check:
        check()
    else:
        copy()


if __name__ == '__main__':
    main()
