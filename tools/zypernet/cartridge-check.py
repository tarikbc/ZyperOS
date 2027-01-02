#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""DS cartridge transfer and matching on synthetic local content."""
import contextlib
import os
from pathlib import Path
import select
import socket
import subprocess
import sys
import tempfile
import zipfile

BIN = Path(sys.argv[1]).resolve()
RAW = bytes(range(256)) * 1024 + b'end'


def expect(proc, wanted):
    assert select.select([proc.stdout], [], [], 10)[0], wanted
    got = proc.stdout.readline().decode().strip()
    assert got == wanted, (got, wanted)


def answer(proc, value=b'Y'):
    proc.stdin.write(value)
    proc.stdin.flush()


@contextlib.contextmanager
def pair(mode, source, guest, directory, manifest):
    procs = []
    try:
        with contextlib.ExitStack() as stack:
            channels = socket.socketpair()
            for ch in channels:
                stack.enter_context(ch)
            for i, role in enumerate(('host', 'join')):
                ch = channels[i]
                # The guest can present a different core. The host can
                # simulate a damaged block after the offer.
                fault = mode if (i == 1 and mode == 'other') or (i == 0 and mode == 'corrupt') else '-'
                cmd = [BIN, role, str(ch.fileno()), directory[i], (source, guest)[i],
                       manifest if i else '-', fault]
                procs.append(subprocess.Popen(cmd, pass_fds=(ch.fileno(),), stdin=subprocess.PIPE,
                                              stdout=subprocess.PIPE, bufsize=0))
        yield procs
    finally:
        for p in procs:
            p.stdin.close()
            if p.poll() is None:
                p.terminate()
            p.wait(timeout=5)
            p.stdout.close()


def run(mode):
    with tempfile.TemporaryDirectory(prefix='zn-cart-') as tmp:
        d = Path(tmp).resolve()
        dirs = (d / 'host', d / 'join')
        for f in dirs:
            f.mkdir(mode=0o700)
        source, local, manifest = d / 'Example.nds', d / 'Renamed.nds', dirs[1] / 'library'
        source.write_bytes(RAW)
        local.write_bytes(RAW if mode in ('same', 'find', 'found-other', 'untrusted', 'other', 'replace') else RAW[:-1] + b'X')
        if mode in ('zip-host', 'zip-guest', 'stored', 'bad-zip', 'zip-random'):
            z = d / 'Copy.zip'
            with zipfile.ZipFile(z, 'w', zipfile.ZIP_STORED if mode == 'stored' else zipfile.ZIP_DEFLATED) as arc:
                arc.comment = b'cartridge'
                arc.writestr('readme', b'one')
                arc.writestr('folder/test.nds', os.urandom(1024 * 1024) if mode == 'zip-random' else RAW)
            if mode == 'zip-random':
                with zipfile.ZipFile(z) as arc:
                    source.write_bytes(arc.read('folder/test.nds'))
            if mode == 'bad-zip':
                z.write_bytes(z.read_bytes()[:-30])
            if mode in ('zip-host', 'bad-zip'):
                source = z
            else:
                local = z
        if mode == 'short':
            source.write_bytes(RAW[:4095])
        if mode == 'large':
            with source.open('wb') as f:
                f.truncate(512 * 1024 * 1024 + 1)
        if mode == 'existing':
            (dirs[0] / 'game.nds').write_bytes(b'keep me')
        before = (source.read_bytes() if mode != 'large' else None, local.read_bytes())
        if mode in ('find', 'zip-guest', 'zip-random', 'untrusted'):
            manifest.write_text(f'GBA\t{source}\nNDS\t{dirs[0]}/../Example.nds\nNDS\t{local}\n')
            manifest.chmod(0o644 if mode == 'untrusted' else 0o600)
            guest = '-'
        else:
            guest, manifest = local, '-'
        # The guest's own game is another one, and the host's is in its list
        if mode == 'found-other':
            guest, manifest = d / 'Other.nds', dirs[1] / 'library'
            guest.write_bytes(RAW[:-1] + b'Y')
            manifest.write_text(f'NDS\t{guest}\nNDS\t{local}\n')
            manifest.chmod(0o600)
        if mode in ('missing', 'zip-host'): guest = '-'
        with pair(mode, source, guest, dirs, manifest) as (a, b):
            error = {'other': 'incompatible', 'large': 'rom', 'short': 'rom', 'bad-zip': 'rom', 'existing': 'storage',
                     'corrupt': 'rom', 'send-no': 'declined', 'take-no': 'declined'}.get(mode)
            if mode in ('different', 'missing', 'corrupt', 'send-no', 'take-no', 'zip-host', 'untrusted'):
                expect(a, f'SEND {len(RAW)}')
                assert not (dirs[1] / 'game.nds').exists()
                answer(a, b'N' if mode == 'send-no' else b'Y')
                if mode != 'send-no':
                    expect(b, f'TAKE {len(RAW)}')
                    assert not (dirs[1] / 'game.nds').exists()
                    answer(b, b'N' if mode == 'take-no' else b'Y')
            # Whose game the guest plays: its save is that one's, and a copy
            # of the host's has none. Its own, a line of its list, or the copy
            own = {'same': 0, 'replace': 0, 'stored': 0, 'zip-guest': 3, 'zip-random': 3, 'find': 3, 'found-other': 2}.get(mode, -1)
            for p, whose in ((a, 0), (b, own)):
                expect(p, 'ERROR ' + error if error else f'READY {whose}')
            if not error:
                target = source.read_bytes() if mode == 'zip-random' else RAW
                for path in dirs:
                    assert (path / 'game.nds').read_bytes() == target
                if mode == 'same':
                    if sys.platform == 'linux':
                        assert all((path / 'game.nds').is_symlink() for path in dirs)
                    else:
                        print('skipped: DS cartridge descriptor symlinks, need Linux /proc')
                if mode == 'replace':
                    replacement = d / 'replacement'
                    replacement.write_bytes(b'keep me')
                    replacement.replace(dirs[0] / 'game.nds')
                for p in (a, b): answer(p)
            for p in (a, b):
                assert p.wait(timeout=5) == int(bool(error))
        for path in dirs:
            f = path / 'game.nds'
            if path == dirs[0] and mode in ('existing', 'replace'):
                assert f.read_bytes() == b'keep me'
            else:
                assert not os.path.lexists(f)
        if mode != 'large':
            assert source.read_bytes() == before[0]
        assert local.read_bytes() == before[1]


for test in ('same', 'different', 'missing', 'find', 'found-other', 'untrusted', 'other', 'large', 'short', 'stored', 'zip-host',
             'zip-guest', 'zip-random', 'bad-zip', 'corrupt', 'send-no', 'take-no', 'existing', 'replace'):
    run(test)
print('zypernet cartridge: ok')
