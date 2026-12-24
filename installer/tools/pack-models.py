#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Packs the 3D handhelds the installer shows, or checks the packing: each
model in design/handhelds/models that app.js's DEVICES names, packed by
gltfpack 1.3 into design/handhelds/packed, where tools/design-files.py takes
the installer's from.

gltfpack is meshoptimizer's (github.com/zeux/meshoptimizer/releases; GLTFPACK
names it where it isn't on the PATH). It quantizes the geometry
(KHR_mesh_quantization, which three.js reads itself) and merges repeated
vertices: about 30% smaller, the same to the eye (no point moves more than
0.003% of the handheld's size). Node names, materials and every vertex
attribute are kept; texture coordinates stay floats, as gltfpack undoes
quantized ones only through a material's texture, and the Screen mesh gets
its texture from site/pixel2.js. design/handhelds/packed/packed.json records
each packed model's SHA-256 and its source's, so the check needs no gltfpack.

    python3 tools/pack-models.py            packs them, and removes what the list no longer has
    python3 tools/pack-models.py --check    says which is stale or missing, and fails

Run it when a model in design/handhelds/models changes, and commit what it
writes. tools/design-files.py --check runs the check.

Python's standard library only.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys

INSTALLER = Path(__file__).resolve().parent.parent
REPO = INSTALLER.parent
MODELS = REPO / 'design' / 'handhelds' / 'models'
PACKED = REPO / 'design' / 'handhelds' / 'packed'
RECORD = PACKED / 'packed.json'
ARGS = ['-kn', '-km', '-kv', '-ke', '-vtf']


def fail(msg):
    print(f'pack-models: {msg}', file=sys.stderr)
    sys.exit(1)


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def models():
    """Each model the installer shows: its file name in models/ and packed/"""
    js = (INSTALLER / 'ui' / 'app.js').read_text()
    m = re.search(r'/\* devices \*/(.*?)/\* /devices \*/', js, re.S)
    if not m:
        fail("ui/app.js has no /* devices */ list")
    known = [d['id'] for d in json.loads(m.group(1))]
    site = json.loads((REPO / 'site' / 'devices.json').read_text())['devices']
    return sorted(Path(d['model']['glb']).name for d in site if d['id'] in known)


def stale():
    """What differs: a model not packed, packed from another source, or changed since"""
    rec = json.loads(RECORD.read_text()) if RECORD.is_file() else {}
    bad = []
    for name in models():
        src, out, r = MODELS / name, PACKED / name, rec.get(name, {})
        if not src.is_file():
            bad.append(f'design/handhelds/models/{name} is missing')
        elif not out.is_file():
            bad.append(f'design/handhelds/packed/{name} is missing')
        elif r.get('source') != sha(src):
            bad.append(f'design/handhelds/packed/{name} was packed from another design/handhelds/models/{name}')
        elif r.get('packed') != sha(out):
            bad.append(f'design/handhelds/packed/{name} is not the one packed')
    extra = sorted({p.name for p in PACKED.glob('*.glb')} - set(models())) if PACKED.is_dir() else []
    bad += [f'design/handhelds/packed/{n} is for no handheld the installer knows' for n in extra]
    return bad


def check():
    bad = stale()
    for line in bad:
        print(f'pack-models: {line}', file=sys.stderr)
    if bad:
        fail("pack them again with 'python3 tools/pack-models.py' in installer/, and commit design/handhelds/packed")
    print(f'pack-models: design/handhelds/packed has the {len(models())} models, packed from design/handhelds/models as they are')


def gltfpack():
    g = os.environ.get('GLTFPACK') or shutil.which('gltfpack')
    if not g:
        fail('gltfpack 1.3 is needed to pack the models: put it on the PATH or name it in GLTFPACK')
    v = subprocess.run([g, '-v'], capture_output=True, text=True)
    if not (v.stdout + v.stderr).startswith('gltfpack 1.3'):
        fail(f'{g} is not gltfpack 1.3')
    return g


def pack():
    g, rec = gltfpack(), {}
    PACKED.mkdir(parents=True, exist_ok=True)
    for name in models():
        src, out = MODELS / name, PACKED / name
        if not src.is_file():
            fail(f'design/handhelds/models/{name} is missing')
        subprocess.run([g, '-i', str(src), '-o', str(out), *ARGS], check=True, stdout=subprocess.DEVNULL)
        rec[name] = {'source': sha(src), 'packed': sha(out)}
    for p in PACKED.glob('*.glb'):
        if p.name not in rec:
            p.unlink()
    RECORD.write_text(json.dumps(rec, indent=1, sort_keys=True) + '\n')
    print(f'pack-models: {len(rec)} models packed into design/handhelds/packed')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true', help='check the packing, change nothing')
    check() if ap.parse_args().check else pack()


if __name__ == '__main__':
    main()
