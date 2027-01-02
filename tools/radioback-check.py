#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Wi-Fi a handheld was on is back after two handhelds' own network, however
that ended: Stop, a start that failed, and a launcher that died (a crash) at each
step, for the one that makes the network and for the one that joins it. And
nothing of it is in wpa_supplicant.conf at any step, so a power-off gives back
what was there.

And the host's network is there again by itself when its Wi-Fi adapter lost contact
for a moment in a match: the same name, password and address on the wlan0 that came,
each server once, and no supplicant on it meanwhile.

The launcher's own code (src/hotspot.c, hotend.c, ownnet.c, wifi.c, wifinow.c) in
tools/radioback.c, in a mount and a network namespace of this check's own with
stand-ins where the system has /etc/init.d/wpa_supplicant, wpa_supplicant,
wpa_cli, hostapd and udhcpd. The stand-in supplicant does with its networks and
its file what wpa_supplicant does: select_network puts every other one off,
save_config writes each as it is, and reconfigure reads the file again.

Usage: radioback-check.py PROGRAM [WPA]
WPA: a folder with a real wpa_supplicant and wpa_cli, built with CONFIG_DRIVER_WIRED,
which are taken instead of the stand-ins: a tap is its wlan0, and it hears no network."""
import fcntl
import os
from pathlib import Path
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))     # the stand-ins below run this file from /usr/sbin
import scratch  # noqa: E402

AP, LENT = Path('/run/ap'), Path('/tmp/zyperos-hotspot/wifi')
WLAN = Path('/sys/class/net/wlan0')
CONF, SOCK = Path('/run/wifi/wpa_supplicant.conf'), Path('/var/run/wpa_supplicant/wlan0')
HOME = '''ctrl_interface=/var/run/wpa_supplicant
update_config=1

network={
	ssid="home"
	psk="a long password"
}

network={
	ssid="work"
	psk="another password"
}
'''
OWN = 'ZyperOS-NES-1234'


# ---- the stand-ins ---------------------------------------------------------

def supplicant():
    """wpa_supplicant, as far as its control socket and its file go"""
    nets, count, hears = {}, 0, []
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    SOCK.parent.mkdir(parents=True, exist_ok=True)
    SOCK.unlink(missing_ok=True)
    sock.bind(str(SOCK))

    def say(what, to):
        try:
            sock.sendto(what, to)
        except OSError:         # it has gone meanwhile
            pass

    def read():
        nonlocal count
        nets.clear()
        for block in CONF.read_text().split('network={')[1:]:
            nets[count] = dict(l.strip().split('=', 1) for l in block.split('}')[0].splitlines() if '=' in l)
            count += 1

    def ssid(n):
        said = n.get('ssid', '')
        return said.strip('"') if said[:1] == '"' else bytes.fromhex(said).decode()

    def answer(words):
        nonlocal count
        verb, rest = words[0].upper(), words[1:]
        if verb == 'PING':
            return 'PONG\n'
        if verb == 'ADD_NETWORK':
            nets[count] = {'disabled': '1'}
            count += 1
            return f'{count - 1}\n'
        if verb == 'LIST_NETWORKS':
            return 'network id / ssid / bssid / flags\n' + ''.join(
                f'{i}\t{ssid(n)}\tany\t{"[DISABLED]" if n.get("disabled") == "1" else ""}\n'
                for i, n in nets.items())
        if verb == 'STATUS':
            return 'wpa_state=SCANNING\n'
        if verb == 'SCAN_RESULTS':
            return 'bssid / frequency / signal level / flags / ssid\n'
        if verb == 'SET_NETWORK':
            nets[int(rest[0])][rest[1]] = ' '.join(rest[2:])
        elif verb == 'SELECT_NETWORK':
            for i, n in nets.items():
                n['disabled'] = '0' if i == int(rest[0]) else '1'
        elif verb in ('ENABLE_NETWORK', 'REMOVE_NETWORK'):
            for i in list(nets) if rest[0] == 'all' else [int(rest[0])]:
                if verb[0] == 'E':
                    nets[i]['disabled'] = '0'
                else:
                    del nets[i]
        elif verb == 'SAVE_CONFIG':
            CONF.write_text('ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n' + ''.join(
                '\nnetwork={\n' + ''.join(f'\t{k}={v}\n' for k, v in n.items() if (k, v) != ('disabled', '0')) + '}\n'
                for n in nets.values()))
        elif verb == 'RECONFIGURE':
            read()
        return 'OK\n'

    read()
    while True:
        data, at = sock.recvfrom(4096)
        words = data.decode().split(' ')
        if words[0] == 'ATTACH':
            hears.append(at)
        elif words[0] == 'DETACH':
            hears = [h for h in hears if h != at]
        say(b'OK\n' if words[0] in ('ATTACH', 'DETACH', 'SCAN') else answer(words).encode(), at)
        if words[0] == 'SCAN':
            for h in hears:
                say(b'<3>CTRL-EVENT-SCAN-STARTED ', h)
                say(b'<3>CTRL-EVENT-SCAN-RESULTS ', h)


def cli(words):
    """wpa_cli -p FOLDER -i wlan0 WORDS"""
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as s:
        me = f'/run/cli-{os.getpid()}'
        s.bind(me)
        s.settimeout(5)
        try:
            s.connect(str(SOCK))
            s.send(' '.join(words[4:]).encode())
            sys.stdout.write(s.recv(8192).decode())
        except OSError as e:
            sys.exit(f'Failed to connect to non-global ctrl_ifname: wlan0  error: {e}')
        finally:
            os.unlink(me)


def adapter(there):
    """wlan0 is made, as a driver does for the adapter at each plug: with a number that none
    had before, and, this one, with a new address. Or it goes."""
    with open('/dev/net/tun', 'wb', 0) as tap:
        fcntl.ioctl(tap, 0x400454ca, struct.pack('16sH22x', b'wlan0', 0x1002))      # TUNSETIFF, a tap with no header
        fcntl.ioctl(tap, 0x400454cb, int(there))                                    # TUNSETPERSIST


def address():
    return (WLAN / 'address').read_text().strip()


def access_point(conf):
    """hostapd: its control socket says that the network is up, unless it is to fail. An adapter
    that goes ends it no more than the real one, which goes on to answer that all is well"""
    said = dict(l.split('=', 1) for l in Path(conf).read_text().splitlines())
    if Path('/run/no-ap').exists() or not WLAN.exists():
        sys.exit('nl80211: Failed to set interface wlan0 into AP mode')
    with AP.open('a') as f:
        print(said['ssid'], said['wpa_passphrase'], said.get('bssid', address()), (WLAN / 'ifindex').read_text().strip(), file=f)
    at = Path('/var/run/hostapd/wlan0')
    at.parent.mkdir(exist_ok=True)
    at.unlink(missing_ok=True)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit())
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as s:
        s.bind(str(at))
        while True:
            _, who = s.recvfrom(256)
            s.sendto(b'state=ENABLED\nnum_sta[0]=0\n', who)


SCRIPT = '''#!/bin/sh
# /etc/init.d/wpa_supplicant, one at a time as the system's
exec 8>> /var/run/wpa_supplicant.lock
flock 8
PID=/var/run/wpa_supplicant.pid
case $1 in
start) wpa_cli -p /var/run/wpa_supplicant -i wlan0 ping > /dev/null 2>&1 && exit 0
	/usr/sbin/wpa_supplicant 8>&- > /dev/null 2>&1 &
	echo $! > $PID
	while [ ! -S /var/run/wpa_supplicant/wlan0 ]; do sleep .05; done; echo up > /var/run/wpa_supplicant.lock; echo >> /run/started ;;
stop) if [ -f $PID ]; then
		kill $(cat $PID) 2> /dev/null
		while kill -0 $(cat $PID) 2> /dev/null; do sleep .05; done
		rm $PID
	fi
	rm -f /var/run/wpa_supplicant/wlan0; echo down > /var/run/wpa_supplicant.lock ;;
esac
'''


def set_up(system):
    """This namespace's own system: everything the launcher starts is where it is on a handheld"""
    def run(*a):
        subprocess.run(a, check=True)
    for d in ('/usr/sbin', '/etc/init.d', '/run'):
        run('mount', '-t', 'tmpfs', 'none', d)
    if os.path.realpath('/var/run') != '/run':
        run('mount', '--bind', '/run', '/var/run')
    CONF.parent.mkdir()
    # Each with its own name in /proc, as the launcher looks for it
    for name in ('wpa_supplicant', 'wpa_cli', 'hostapd', 'udhcpd'):
        Path('/usr/sbin', name).write_text(f'#!{sys.executable} -B\nimport runpy, sys\nsys.argv[:1] = ["", "--as", "{name}"]\n'
                                           f'runpy.run_path("{Path(__file__).resolve()}", run_name="__main__")\n')
    if system:
        for name, args in ('wpa_cli', '"$@"'), ('wpa_supplicant', f'-i wlan0 -D wired -c {CONF}'):
            Path('/usr/sbin', name).write_text(f'#!/bin/sh\nexec {system}/{name} {args}\n')
    Path('/etc/init.d/wpa_supplicant').write_text(SCRIPT)
    for p in [*Path('/usr/sbin').iterdir(), Path('/etc/init.d/wpa_supplicant')]:
        p.chmod(0o755)
    os.environ['PATH'] += ':/usr/sbin'
    # This network namespace's own, not the computer's
    run('mount', '-t', 'sysfs', 'none', '/sys')
    adapter(True)


# ---- the cases -------------------------------------------------------------

class Launcher:
    def __init__(self, *args):
        self.p = subprocess.Popen([sys.argv[2], *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.said = b''

    def says(self, *want):
        end = time.monotonic() + 30
        while b'\n' not in self.said:
            assert select.select([self.p.stdout], [], [], max(0, end - time.monotonic()))[0], ('it says nothing', want)
            more = os.read(self.p.stdout.fileno(), 256)
            assert more, ('it has ended', want)
            self.said += more
        got, _, self.said = self.said.partition(b'\n')
        assert got.decode() in want, (got, want)

    def go(self):
        self.p.stdin.write(b'\n')
        self.p.stdin.flush()

    def ends(self):
        self.p.wait(60)

    def dies(self):
        """A crash: none of its own code runs after it"""
        self.p.kill()
        self.p.wait()


def wifi():
    """The supplicant's networks that it may join, None with Wi-Fi off"""
    got = subprocess.run(['wpa_cli', '-p', str(SOCK.parent), '-i', 'wlan0', 'list_networks'], capture_output=True, text=True)
    if not SOCK.exists() or got.returncode:
        return None
    return sorted(l.split('\t')[1] for l in got.stdout.splitlines() if '\t' in l and '[DISABLED]' not in l)


def servers():
    names = {p.parent.name: p.read_text().strip() for p in Path('/proc').glob('[0-9]*/comm')}
    return sorted(n for n in names.values() if n in ('hostapd', 'udhcpd'))


def case(what, on, run):
    CONF.write_text(HOME)
    subprocess.run(['/etc/init.d/wpa_supplicant', 'stop'])
    if on:
        subprocess.run(['/etc/init.d/wpa_supplicant', 'start'], check=True)
    before = wifi()
    assert before == (['home', 'work'] if on else None), before
    try:
        run()
        wrong = ''
    except AssertionError as e:
        wrong = f', {e}'
    text = CONF.read_text()
    after = wifi()
    left = servers()
    good = after == before and text == HOME and not left and not wrong
    print(f'{"ok  " if good else "FAIL"} {what}, Wi-Fi {"on" if on else "off"} before'
          + ('' if good else f': Wi-Fi {after}, still running {left}, its file {"as it was" if text == HOME else text}{wrong}'), flush=True)
    return good


def unsaved():
    assert CONF.read_text() == HOME, 'a power-off here would start with\n' + CONF.read_text()


def guest(at, dies):
    """`at`: the step it comes to, a scan (0) or the join"""
    def run():
        l = Launcher('guest', OWN)
        l.says(*(['scanned', 'no scan'] if sys.argv[3:] else ['scanned']))
        if at:
            l.go()
            l.says('joins')
            l.says('not saved', 'saved')
            assert wifi() == [OWN], wifi()
        unsaved()
        leave(l, dies)
    return run


def host(fails, dies):
    def run():
        Path('/run/no-ap').unlink(missing_ok=True)
        if fails:
            Path('/run/no-ap').touch()
        l = Launcher('host', OWN)
        l.says('failed' if fails else 'up')
        assert wifi() is None, wifi()
        unsaved()
        leave(l, dies)
    return run


def adapter_moves(how, dies=False):
    """The host in a match, and its adapter's plug"""
    def until(want, *why):
        end = time.monotonic() + 5
        while not want():
            assert time.monotonic() < end, why
            time.sleep(.01)

    def run():
        for f in AP, Path('/run/no-ap'), Path('/run/started'):
            f.unlink(missing_ok=True)
        AP.touch()
        l, name, runs = Launcher('match', OWN), address(), 0

        def begins():
            """Once more, as the first time, and on the wlan0 that is there"""
            nonlocal runs
            runs += 1
            until(lambda: AP.read_text().count('\n') == runs, 'hostapd', runs)
            index = (WLAN / 'ifindex').read_text().strip()
            got = AP.read_text().splitlines()[-1]
            assert got == f'{OWN} zyperos-players {name} {index}', (got, name, index)

        def up():
            begins()
            l.says('up')
            until(lambda: servers() == ['hostapd', 'udhcpd'], 'not both servers, once')
            own = socket.inet_ntoa(fcntl.ioctl(s, 0x8915, struct.pack('16s240x', b'wlan0'))[20:24])     # SIOCGIFADDR
            assert own == '10.42.1.1', own

        def goes():
            """Said, and waited for, with the word that keeps launch.sh off the radio"""
            l.says('failed')
            l.says('starting')
            assert LENT.exists()

        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            l.says('starting')
            up()
            if how == 'never':
                adapter(False)
                goes()
            elif how == 'hostapd stops':
                subprocess.run(['pkill', '-KILL', '-x', 'hostapd'], check=True)
                l.says('failed')
            elif how == 'some seconds':
                adapter(False)
                goes()
                until(lambda: not servers(), 'a server of the one that went')
                time.sleep(2)               # nothing comes of its own while it is out
                assert not servers() and wifi() is None
                adapter(True)
                up()
            else:
                for _ in range(3):
                    adapter(False)
                    adapter(True)
                    goes()
                    if how == 'as it starts again':
                        begins()
                        adapter(False)
                        goes()
                        adapter(True)
                    up()
        assert not Path('/run/started').exists(), 'the supplicant came up beside it'
        leave(l, dies)
        assert not LENT.exists()
        if how == 'never':
            adapter(True)
    return run


def leave(l, dies):
    if dies:
        l.dies()
        l = Launcher('next')        # launch.sh starts it again
    else:
        l.go()
    l.ends()


def main():
    good = True
    for on in (True, False):
        good &= case('the guest stops', on, guest(1, False))
        good &= case("the guest's launcher dies as it looks for the host", on, guest(0, True))
        good &= case("the guest's launcher dies on the host's network", on, guest(1, True))
        good &= case('the host stops', on, host(False, False))
        good &= case("the host's network does not start", on, host(True, False))
        good &= case("the host's launcher dies with its network up", on, host(False, True))
        good &= case("the host's launcher dies with a network that did not start", on, host(True, True))
        for how in ('moments', 'some seconds', 'as it starts again', 'never', 'hostapd stops') if not sys.argv[3:] else ():
            good &= case(f"the host's adapter loses contact: {how}", on, adapter_moves(how))
        if not sys.argv[3:]:
            good &= case("the host's launcher dies with its adapter out", on, adapter_moves('never', True))
    sys.exit(not good)


if __name__ == '__main__':
    if sys.argv[1] == '--as':
        what, rest = sys.argv[2], sys.argv[3:]
        sys.exit(supplicant() if what == 'wpa_supplicant' else cli(rest) if what == 'wpa_cli' else
                 access_point(rest[-1]) if what == 'hostapd' else time.sleep(600))
    if sys.argv[1] == '--inside':
        scratch.programs()      # those it starts end with it
        set_up(sys.argv[3] if len(sys.argv) > 3 else None)
        main()
    own = next((u for u in (['unshare', '--user', '--map-root-user', '--mount', '--net'], ['sudo', '-n', 'unshare', '--mount', '--net'])
                if shutil.which(u[0]) and not subprocess.run([*u, 'true'], capture_output=True).returncode), None) \
        if sys.platform == 'linux' else None
    if not own:
        print("skipped: the Wi-Fi back after an own network, a namespace of Linux's required")
        sys.exit()
    sys.exit(subprocess.run([*own, sys.executable, '-B', __file__, '--inside', *(str(Path(a).resolve()) for a in sys.argv[1:])]).returncode)
