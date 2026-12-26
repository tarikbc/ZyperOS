# SPDX-License-Identifier: GPL-3.0-only
"""A check's scratch folder, which goes when the check passes.

    import scratch
    tmp = scratch.folder('zyperos-something-')      # a path, as mkdtemp's

What happens to it is decided once, at the end, by how the script ends:

  - it passes (sys.exit(0), or its last line): the folder goes
  - it is stopped (SIGTERM, a closed terminal, Ctrl-C): the folder goes
  - it fails (any other sys.exit, an exception nobody caught): the folder
    stays, for its logs, and its path is printed

One that stays does not stay for ever. Of each prefix the newest KEEP stay,
none longer than DAYS days; the next check that asks for a folder, whichever
it is, takes the others away, and with them those of a run that was killed
(SIGKILL ends Python before anything here can run). It knows them by a list
of its own, a small file each in zy-scratch-list beside them, so a folder
that did not come from here is never touched, nor one whose script still runs.

A script that uses this ends by sys.exit or its last line, never by raise
SystemExit or os._exit, which Python tells nobody about. make check-scratch
holds that, and that no check makes a folder any other way and leaves it.
"""
import atexit
import os
import shutil
import signal
import stat
import sys
import tempfile
import threading
import time

KEEP = 3
DAYS = 2
_made = {}                      # each folder of this process: its list entry
_end = {'failed': False, 'stopped': False}
_real_exit, _real_hook = sys.exit, sys.excepthook


def _exit(code=None):
    _end['failed'] = code is not None and code != 0
    _real_exit(code)


def _hook(kind, value, trace):
    _end['stopped' if issubclass(kind, KeyboardInterrupt) else 'failed'] = True
    _real_hook(kind, value, trace)


# In place from the import on, not from the first folder: in sys.exit(main())
# Python takes sys.exit before main() runs and makes one, and a failure ended
# by the real one took the folder with its logs. Without a folder they only
# note how the script ends
sys.exit, sys.excepthook = _exit, _hook


def _stop(sig, _frame):
    """SIGTERM and SIGHUP end Python past every finally: an exit instead. A
    second one does not cut the cleaning short"""
    for s in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(s, signal.SIG_IGN)
    _end['stopped'] = True
    _real_exit(128 + sig)


def _list():
    """The folder of the list, this user's own, or None"""
    d = os.path.join(tempfile.gettempdir(), 'zy-scratch-list')
    try:
        os.mkdir(d, 0o700)
    except FileExistsError:
        pass
    except OSError:
        return None
    s = os.lstat(d)
    return d if stat.S_ISDIR(s.st_mode) and s.st_uid == os.getuid() else None


def _runs(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except OSError:
        pass
    return True


def _drop(path, entry):
    shutil.rmtree(path, ignore_errors=True)
    if entry and not os.path.lexists(path):
        try:
            os.unlink(entry)
        except OSError:
            pass


def _sweep(d):
    """The folders that stayed: past KEEP of their prefix, or DAYS old, go"""
    old = {}
    for name in os.listdir(d):
        entry, path = os.path.join(d, name), os.path.join(os.path.dirname(d), name)
        try:
            with open(entry) as f:
                pid, prefix = f.read().split('\n')[:2]
            made = os.stat(entry).st_mtime
            if _runs(int(pid)):
                continue
        except (OSError, ValueError):
            continue            # another check took it away, or writes it now
        old.setdefault(prefix, []).append((made, path, entry))
    for of_one in old.values():
        for i, (made, path, entry) in enumerate(sorted(of_one, reverse=True)):
            if i >= KEEP or time.time() - made > DAYS * 86400 or not os.path.lexists(path):
                _drop(path, entry)


def _finish(pid):
    if os.getpid() != pid:      # a fork of the script: not its folders
        return
    for path, entry in _made.items():
        if _end['failed'] and not _end['stopped'] and os.path.isdir(path):
            print(f'  scratch folder kept: {path}', flush=True)
        else:
            _drop(path, entry)


def folder(prefix):
    """A new scratch folder's path"""
    d = _list()
    if d:
        _sweep(d)
    if not _made:
        _end['failed'] = False      # an exit that something caught before this
        atexit.register(_finish, os.getpid())
        if threading.current_thread() is threading.main_thread():
            for s in (signal.SIGTERM, signal.SIGHUP):
                if signal.getsignal(s) == signal.SIG_DFL:
                    signal.signal(s, _stop)
    path = tempfile.mkdtemp(prefix=prefix)
    entry = os.path.join(d, os.path.basename(path)) if d else None
    if entry:
        with open(entry, 'w') as f:
            f.write(f'{os.getpid()}\n{prefix}\n')
    _made[path] = entry
    return path
