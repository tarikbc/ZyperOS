# SPDX-License-Identifier: GPL-3.0-only
"""The air between two devices, for a check on one Linux computer. Each has a
network namespace of its own, and a bridge between them that goes down is a
device out of range or without power: no interface of either one says so."""
import os
import shutil
import subprocess
import sys
import time


def alone():
    """Start this check again where it may make networks. False if it may not here."""
    if os.environ.get('ZN_AIR'): return True
    own = next((u for u in (['unshare', '--user', '--map-root-user', '--net'], ['sudo', '-n', 'unshare', '--net'])
                if shutil.which(u[0]) and not subprocess.run([*u, 'true'], capture_output=True).returncode), None) \
        if sys.platform == 'linux' and shutil.which('ip') else None
    if not own: return False
    sys.stdout.flush()
    sys.exit(subprocess.run([*own, 'env', 'ZN_AIR=1', sys.executable, '-B', *sys.argv]).returncode)


def ip(*args, space=()):
    subprocess.run([*space, 'ip', *args], check=True)


class Air:
    """`space[i]` goes before a command of device i, whose address is `own[i]`"""
    own = '10.42.9.1', '10.42.9.2'

    def __init__(self):
        self.other = subprocess.Popen(['unshare', '-n', 'sleep', '600'])
        self.space = (), ('nsenter', '-t', str(self.other.pid), '-n')
        end = time.monotonic() + 5
        while os.readlink(f'/proc/{self.other.pid}/ns/net') == os.readlink('/proc/self/ns/net'):
            assert time.monotonic() < end
            time.sleep(.01)
        ip('link', 'add', 'wlan0', 'type', 'veth', 'peer', 'name', 'far0')
        ip('link', 'add', 'air', 'type', 'bridge')
        ip('link', 'add', 'wlan1', 'type', 'veth', 'peer', 'name', 'far1', 'netns', str(self.other.pid))
        for name in 'far0', 'wlan1':
            ip('link', 'set', name, 'master', 'air')
        for name, own, space in ('wlan0', self.own[0], self.space[0]), ('far1', self.own[1], self.space[1]):
            ip('link', 'set', 'lo', 'up', space=space)
            ip('address', 'add', own + '/24', 'broadcast', '+', 'dev', name, space=space)
            ip('link', 'set', name, 'up', space=space)
        for name in 'far0', 'wlan1', 'air':
            ip('link', 'set', name, 'up')

    def cut(self):
        ip('link', 'set', 'air', 'down')
        return time.monotonic()

    def mend(self):
        ip('link', 'set', 'air', 'up')

    def loses(self, percent):
        """So many of a hundred packets, each way, picked by nobody"""
        for name in 'far0', 'wlan1':
            subprocess.run(['tc', 'qdisc', 'replace', 'dev', name, 'root', 'netem', 'loss', f'{percent}%'], check=True)

    def __enter__(self): return self

    def __exit__(self, *_):
        for name in 'wlan0', 'wlan1', 'air':
            ip('link', 'del', name)
        self.other.kill()
        self.other.wait()
