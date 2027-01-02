# SPDX-License-Identifier: GPL-3.0-only
"""The air between two devices, for a check on one Linux computer. Each has a
network namespace of its own, and a bridge between them that goes down is a
device out of range or without power: no interface of either one says so. An
adapter that is out takes its interface and its address with it, and comes as a
new one."""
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
        ip('link', 'add', 'air', 'type', 'bridge')
        ip('link', 'set', 'air', 'up')
        for i, space in enumerate(self.space):
            ip('link', 'set', 'lo', 'up', space=space)
            self.plug(i)

    def plug(self, i):
        here, there = ('far0', 'wlan0') if not i else ('wlan1', 'far1')
        ip('link', 'add', here, 'type', 'veth', 'peer', 'name', there, *(('netns', str(self.other.pid)) if i else ()))
        ip('link', 'set', here, 'master', 'air', 'up')
        ip('address', 'add', self.own[i] + '/24', 'broadcast', '+', 'dev', there, space=self.space[i])
        ip('link', 'set', there, 'up', space=self.space[i])

    def unplug(self, i):
        ip('link', 'del', 'wlan1' if i else 'wlan0')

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
