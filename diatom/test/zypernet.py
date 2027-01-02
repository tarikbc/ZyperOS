#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Two resident Diatoms in one match, each with a launcher of its own, and a
stand-in for the two authenticated brokers that can be slow, silent or cut.

What a match is: the same pads in the same frame on both, from the first one
on. What it must keep from a game of one: MENU, the launcher's lines and the
levels answer at any moment, a pause of one is told to the other, and each way
to end it ends both and leaves two Diatoms that play on.

Usage: zypernet.py DIATOM STUB"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path
import mmap
import os
import re
import select
import socket
import struct
import subprocess as sp
import sys
import tempfile
import threading
import time
import traceback

binary, stub = (Path(p).resolve() for p in sys.argv[1:3])
names = {'nes': 'FCEUmm', 'snes': 'Snes9x 2010', 'gba': 'mGBA ZyperNet', 'n64': 'ParaLLEl N64'}
# The N64's buttons as the launcher sends them for a match (src/zypernet/n64.h)
N64_MAP = 'select:r2,r2:none,a:b,b:y,y:none,select+a:a,select+b:b,select+y:y,select+x:x'
BUTTONS = {n: 1 << i for i, n in enumerate(
    'up down left right a b x y l1 r1 l2 r2 select start menu l3 r3'.split())}


def until(test, what, seconds=12):
    end = time.monotonic() + seconds
    while not (got := test()):
        assert time.monotonic() < end, f'timeout: {what}'
        time.sleep(.002)
    return got


class Side:
    """One handheld: its Diatom, its launcher's pipe and its broker's socket"""

    def __init__(self, home, seat, system='nes', rom=None, program=binary, **env):
        self.home, self.seat, self.system = home / f'p{seat + 1}', seat, system
        self.home.mkdir(mode=0o700)
        self.solo, self.saves, self.cards = (self.home / n for n in ('solo', 'match', 'card'))
        for p in (self.solo, self.saves, self.cards):
            p.mkdir(mode=0o700)
        n64 = system == 'n64'
        self.rom = self.home / ('game.z64' if n64 else 'game.nes')
        self.rom.write_bytes(rom or (bytes.fromhex('80 37 12 40') + bytes(4092) if n64 else b'netplay fixture'))
        self.sock, self.link, self.pad, self.fb = (self.home / n for n in ('d.sock', 'play.sock', 'pad.log', 'd.fb'))
        self.log = self.home / 'log'
        full = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software', SDL_AUDIODRIVER='dummy',
                    DIATOM_DESKFB=str(self.fb), DIATOM_SURFACE='640x480', DIATOM_GUEST_SHARE=str(self.home / 'guest'),
                    STUBCORE_NAME=names.get(system, ''), STUBCORE_INPUT_LOG=str(self.pad), STUBCORE_PORTS='2',
                    STUBCORE_SAVE='128', STUBCORE_SAVE_WRITE='8:42', STUBCORE_INIT_LOG=str(self.home / 'inits'))
        if n64:
            full['STUBCORE_INPUT_ANALOG'] = '1'
        full.update((k, v[seat] if isinstance(v, tuple) else v) for k, v in env.items())
        self.broker = socket.socket(socket.AF_UNIX)
        self.broker.bind(str(self.link))
        self.link.chmod(0o600)
        self.broker.listen(1)
        self.broker.settimeout(12)
        with self.log.open('w') as out:
            self.proc = sp.Popen([program, '--socket', self.sock, '--save', self.cards, '--system', self.cards],
                                 env=full, cwd=self.home, stdin=sp.DEVNULL, stdout=out, stderr=out)
        until(self.sock.exists, 'the resident socket')
        self.pipe = socket.socket(socket.AF_UNIX)
        self.pipe.connect(str(self.sock))
        self.buf, self.said = b'', []
        assert '\tmatch=1' in self.hear('READY')

    def say(self, line):
        self.pipe.sendall((line + '\n').encode())

    def hear(self, *starts, seconds=12, never=()):
        """The next line that starts with one of them. ERROR and EXIT are never skipped"""
        end = time.monotonic() + seconds
        while True:
            while b'\n' in self.buf:
                line, self.buf = self.buf.split(b'\n', 1)
                line = line.decode(errors='replace').strip()
                self.said.append(line)
                if line.startswith(starts):
                    return line
                assert not line.startswith(('ERROR', 'EXIT', *never)), (self.seat, starts, line)
            left = end - time.monotonic()
            assert left > 0 and select.select([self.pipe], [], [], left)[0], \
                f'p{self.seat + 1}: no {starts} in {seconds} s, after {self.said[-4:]}'
            data = self.pipe.recv(65536)
            assert data, (self.seat, starts, 'the resident is gone')
            self.buf += data

    def ask(self, line, *starts, **more):
        self.say(line)
        return self.hear(*starts, **more)

    def run(self, **keys):
        fields = dict(core=stub, rom=self.rom, temporary=1, paused=1, saves=self.saves,
                      stick='dpad' if self.system == 'n64' else None,
                      match=self.link, system=self.system, seat=self.seat)
        fields.update(keys)
        return 'RUN' + ''.join(f'\t{k}={v}' for k, v in fields.items() if v is not None)

    def begin(self):
        """As the launcher starts one: its lines, PAUSE for their end, and on"""
        self.hear('RUNNING')
        if self.system == 'n64':
            self.say('SETMAP\tmap=' + N64_MAP)
        assert self.ask('PAUSE', 'PAUSED') == 'PAUSED'
        self.ask('RESUME', 'RUNNING')

    def said_since(self, start):
        """Whether such a line waits to be heard: it is left for hear()"""
        while select.select([self.pipe], [], [], 0)[0]:
            data = self.pipe.recv(65536)
            if not data:
                break
            self.buf += data
        return any(line.startswith(start.encode()) for line in self.buf.split(b'\n')[:-1])

    def hold(self, *buttons):
        with self.fb.open('r+b') as f, mmap.mmap(f.fileno(), 64) as m:
            struct.pack_into('<I', m, 20, sum(BUTTONS[b] for b in buttons))

    def tap(self, button):
        """Down until the port has read it (diatom_deskfb.h's `read`), and up"""
        self.hold(button)
        with self.fb.open('rb') as f, mmap.mmap(f.fileno(), 64, access=mmap.ACCESS_READ) as m:
            until(lambda: struct.unpack_from('<I', m, 32)[0] & BUTTONS[button], f'{button} read on p{self.seat + 1}')
        self.hold()

    def rows(self):
        """The pads of each frame so far, from a game that runs on meanwhile:
        each call reads again"""
        rows = {}
        for line in self.pad.read_text().splitlines(True) if self.pad.exists() else ():
            if line.endswith('\n'):
                tick, *row = map(int, line.split())
                rows[tick] = row
        return rows

    def last(self):
        """The pads of the newest frame"""
        rows = self.rows()
        return rows[max(rows)] if rows else None

    def ran(self, n=20):
        """The game goes on by n frames"""
        at = len(self.rows())
        until(lambda: len(self.rows()) >= at + n, f'p{self.seat + 1} runs')

    def stands(self):
        """Once the frames in hand are run, a quarter of a second with none,
        by a Diatom that answers"""
        def quiet():
            at = len(self.rows())
            time.sleep(.25)
            self.ask('SETMUTE\ton=0', 'MUTE')
            return len(self.rows()) == at
        until(quiet, f'p{self.seat + 1} stands')

    def quit(self):
        self.say('QUIT')
        assert self.proc.wait(timeout=8) == 0, self.proc.returncode

    def close(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.pipe.close()
        self.broker.close()


class Wire:
    """The bytes between the two, in order. `late` holds them for that long,
    `silent` for good, and cut() ends both ways at once"""

    def __init__(self, *sides):
        self.ends = [s.broker.accept()[0] for s in sides]
        self.late, self.silent, self.over = [0, 0], [False, False], False
        self.threads = [threading.Thread(target=self.pump, args=(i,), daemon=True) for i in (0, 1)]
        for t in self.threads:
            t.start()

    def pump(self, i):
        src, dst = self.ends[i], self.ends[1 - i]
        held = []
        try:
            while not self.over:
                wait = .002 if held else .05
                if select.select([src], [], [], wait)[0]:
                    data = src.recv(4096)
                    if not data:
                        break
                    held.append((time.monotonic() + self.late[i], data))
                while held and not self.silent[i] and held[0][0] <= time.monotonic():
                    dst.sendall(held.pop(0)[1])
        except OSError:
            pass
        self.cut()

    def cut(self):
        self.over = True
        for end in self.ends:
            try:
                end.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass

    def close(self):
        self.cut()
        for t in self.threads:
            t.join(timeout=3)
        for end in self.ends:
            end.close()


@contextmanager
def handhelds(system='nes', other=None, **env):
    with tempfile.TemporaryDirectory(prefix='dnet-') as tmp:
        sides = []
        try:
            for seat in (0, 1):
                sides.append(Side(Path(tmp), seat, system, other if seat else None, **env))
            yield sides
        except BaseException:
            for s in sides:
                print(f'--- p{s.seat + 1}, said {s.said[-12:]}\n' + s.log.read_text(errors='replace')[-1500:], file=sys.stderr)
            raise
        finally:
            for s in sides:
                s.close()


@contextmanager
def match(system='nes', **env):
    with handhelds(system, **env) as sides:
        for s in sides:
            s.say(s.run())
        wire = Wire(*sides)
        try:
            for s in sides:
                s.begin()
            yield *sides, wire
        finally:
            wire.close()


def alike(a, b):
    """Every frame that both ran had the same pads, and the warmup none. No
    frame was left out on either, and none was run twice"""
    for s in (a, b):
        ticks = [int(line.split()[0]) for line in s.pad.read_text().splitlines()]
        assert ticks == list(range(ticks[0], ticks[0] + len(ticks))), f'p{s.seat + 1}: {ticks}'
    one, two = a.rows(), b.rows()
    both = one.keys() & two.keys()
    assert len(both) > 20 and abs(len(one) - len(two)) <= 4, (len(one), len(two))
    wrong = [(t, one[t], two[t]) for t in sorted(both) if one[t] != two[t]]
    assert not wrong, wrong[:4]
    assert not any(any(row) for t, row in sorted(one.items())[:3])


def ends(a, b, line='STOP'):
    """`a`'s player leaves: clean there, and the link's end for the other"""
    assert a.ask(line, 'EXIT') == 'EXIT\treason=user'
    assert b.hear('EXIT') == 'EXIT\treason=linklost'


def untouched(*sides):
    for s in sides:
        assert not any(s.cards.iterdir()) and not any(s.saves.iterdir()) and not (s.home / 'p2').exists()


def plays(system, ours, theirs, expected):
    with match(system) as (a, b, _):
        a.ran()
        a.hold(*ours)
        b.hold(*theirs)
        until(lambda: a.last() == expected, f'{expected} in {system}')
        b.ran()
        # Nothing here alone may touch the game, and what is refused is said
        for line in ('RESET', 'SETGUEST\tid=0123456789abcdef\ton=1\tbuttons=0x01FD\tplayers=2', 'SETUSB2\ton=1', 'SETSAME\ton=1'):
            assert a.ask(line, 'ERROR') == 'ERROR\tcode=match', line
        for line in (f'SAVE\tpath={a.cards}/s', f'LOAD\tpath={a.cards}/s', 'SETOPT\tkey=stubcore_probe\tvalue=no'):
            assert a.ask(line, 'ERROR') == 'ERROR\tcode=temporary', line
        # What is this handheld's own answers as in any game
        a.ask('SETDISPLAY\tmode=integer\tfilter=nearest', 'DISPLAY\tmode=integer')
        a.ask('SETMUTE\ton=1', 'MUTE\ton=1')
        b.ran()
        ends(a, b)
        alike(a, b)
        untouched(a, b)
        for s in (a, b):
            s.quit()


def n64():
    """P1: A, Z and the d-pad as the stick. P2: C-Up, the real d-pad left
    and a stick part of the way"""
    script = '6:a+l2+right', '6:select;10:select+left;14:select+x+left+lx=-18300'
    with match('n64', DIATOM_INPUT_SCRIPT=script) as (a, b, _):
        end = [0x1001, 0x2240, 0, 0, 32767, -18300]
        until(lambda: a.last() == end, f'{end}')
        b.ran()
        ends(a, b)
        alike(a, b)
        untouched(a, b)


def solo(s, load=None, **keys):
    """A game of this handheld alone, with its own save, to its end. `load` is
    a state it takes while it runs, as Load in its menu does"""
    s.hold()
    run = dict(temporary=None, paused=None, match=None, system=None, seat=None, saves=s.solo)
    run.update(keys)
    s.say(s.run(**run))
    s.hear('RUNNING')
    s.ran()
    if load:
        s.ask(f'LOAD\tpath={load}', 'LOADED')
        s.ran()
    assert s.ask('STOP', 'EXIT') == 'EXIT\treason=user'


def between():
    """The same game alone, in a match, and alone again: the save and the
    state are byte for byte what they were, and the core starts anew for both,
    where the game alone opened the same file by another name too"""
    with handhelds() as (a, b):
        for s in (a, b):
            (s.home / 'cores').symlink_to(stub.parent)
            s.other = s.home / 'cores' / stub.name
            solo(s, core=s.other, exit_state=s.solo / 'auto.state')
        b_rows = len(b.rows())
        kept = {p: p.read_bytes() for s in (a, b) for p in s.solo.iterdir()}
        assert len(kept) == 4 and all(kept.values()), list(kept)
        for s in (a, b):
            s.pad.write_text('')
            s.say(s.run())
        wire = Wire(a, b)
        for s in (a, b):
            s.begin()
        a.ran()
        ends(a, b)
        wire.close()
        assert {p: p.read_bytes() for s in (a, b) for p in s.solo.iterdir()} == kept, 'a match wrote to a solo game'
        untouched(a, b)
        # loads=1 again and again: no library served two of the three
        solo(a, core=a.other, resume=a.solo / 'auto.state')
        assert (a.home / 'inits').read_text().split() == ['loads=1'] * 3, (a.home / 'inits').read_text()
        assert f'no usable state' not in a.log.read_text(errors='replace'), b_rows
        for s in (a, b):
            s.quit()


def pauses():
    with match() as (a, b, wire):
        a.ran()
        # MENU on one: its menu there, and why on the other
        a.tap('menu')
        assert a.hear('PAUSED') == 'PAUSED'
        assert b.hear('PAUSED') == 'PAUSED\tfor=link'
        for s in (a, b):
            s.stands()
            s.ask('SETDISPLAY\tmode=integer\tfilter=nearest', 'DISPLAY')
            s.ask('SETMUTE\ton=0', 'MUTE')
        a.ask('RESUME', 'RUNNING')
        b.hear('LINKBACK')
        b.ask('RESUME', 'RUNNING')
        for s in (a, b):
            s.ran()
        # The one that waits has a menu of its own: it is paused by its own
        # player from there, whatever the other one does
        b.ask('PAUSE', 'PAUSED')
        assert a.hear('PAUSED') == 'PAUSED\tfor=link'
        a.say('PAUSE')
        a.ask('SETMUTE\ton=0', 'MUTE')    # that line is read, and says nothing
        b.ask('RESUME', 'RUNNING')
        assert b.hear('PAUSED') == 'PAUSED\tfor=link'
        a.stands()
        a.ask('RESUME', 'RUNNING', never=('LINKBACK',))
        b.hear('LINKBACK')
        b.ask('RESUME', 'RUNNING')
        for s in (a, b):
            s.ran()
        # Both at once, each one's word still on its way: neither pause is
        # the other one's
        wire.silent = [True, True]
        for s in (a, b):
            assert s.ask('PAUSE', 'PAUSED') == 'PAUSED'
        wire.silent = [False, False]
        b.ask('RESUME', 'RUNNING')
        assert b.hear('PAUSED') == 'PAUSED\tfor=link'
        a.ask('RESUME', 'RUNNING')
        b.hear('LINKBACK')
        b.ask('RESUME', 'RUNNING')
        for s in (a, b):
            s.ran()
        # A long one, and then Quit on the one that waits
        a.ask('PAUSE', 'PAUSED')
        b.hear('PAUSED')
        time.sleep(6)
        assert b.ask('STOP', 'EXIT') == 'EXIT\treason=user'
        assert a.hear('EXIT') == 'EXIT\treason=linklost'
        alike(a, b)
        for s in (a, b):
            s.quit()


def keys_while_late():
    """The other one's pad is late: this one's keys and lines are not. All of
    them are answered while no byte of the other one comes"""
    with match() as (a, b, wire):
        a.ran()
        wire.silent[0] = True
        b.stands()
        for line, said in (('SETDISPLAY\tmode=integer\tfilter=nearest', 'DISPLAY'), ('SETMUTE\ton=1', 'MUTE')):
            b.ask(line, said)
        b.tap('menu')
        assert b.hear('PAUSED') == 'PAUSED'
        b.ask('RESUME', 'RUNNING')
        at = len(a.rows())
        wire.silent[0] = False
        # It was told of that pause and of its end: one look at both is no
        # pause, and with one between them its launcher is told of each
        until(lambda: a.said_since('PAUSED\tfor=link') or len(a.rows()) >= at + 20, 'p1 held or running')
        if a.said_since('PAUSED\tfor=link'):
            a.hear('PAUSED\tfor=link')
            a.hear('LINKBACK')
            a.ask('RESUME', 'RUNNING')
        for s in (a, b):
            s.ran()
        # Every pad 45 ms late is a slower match, and the same one
        wire.late = [.045, .045]
        for s in (a, b):
            s.hold('a')
            s.ran(40)
        ends(a, b)
        alike(a, b)


def parted(at):
    """A byte of one console that is another one: the match ends on both, and
    at the next look at it, which comes once in 60 frames and travels for 60
    more at most. Wherever in the memory it is, and in the save"""
    with match('snes', STUBCORE_RAM='8388608', STUBCORE_DRIFT=('', f'70:{at}')) as (a, b, _):
        said = {s.hear('EXIT') for s in (a, b)}
        assert 'EXIT\treason=differs' in said and said <= {'EXIT\treason=differs', 'EXIT\treason=linklost'}, said
        for s in (a, b):
            assert 70 < len(s.rows()) <= 70 + 2 * 60 + 8, len(s.rows())
            s.quit()
        assert any('Game states differ' in s.log.read_text(errors='replace') for s in (a, b))


def cost(system):
    """The line at the end of a match: how long the other one was waited for,
    with a late link and without, and none of a pause in it"""
    line = re.compile(r'ZyperNet match: (\d+) frames; (\d+) waited for the other handheld, (\d+) ms in all, ([\d.]+) at most; '
                      r'this console ([\d.]+) ms a frame, ([\d.]+) at most; comparing ([\d.]+), ([\d.]+) at most')
    for late in (0, .06):
        with match(system) as (a, b, wire):
            wire.late = [late, late]
            a.ran(40)
            a.ask('PAUSE', 'PAUSED')
            b.hear('PAUSED')
            time.sleep(.6)
            a.ask('RESUME', 'RUNNING')
            b.hear('LINKBACK')
            b.ask('RESUME', 'RUNNING')
            b.ran(40)
            ends(a, b)
            for s in (a, b):
                s.quit()
                got = line.findall(s.log.read_text(errors='replace'))
                assert len(got) == 1, got
                frames, waited, wait, longest = (float(n) for n in got[0][:4])
                # The frames of the warmup are before the match
                assert 0 <= len(s.rows()) - frames <= 3, (len(s.rows()), frames)
                assert longest < 600, got
                if late:
                    assert waited > frames / 4 and wait > 300 and longest > 20, got


def home():
    """MENU and START go home; the START of it is not the game's"""
    with match() as (a, b, _):
        a.hold('menu')
        a.ran()
        a.hold('menu', 'start')
        a.ran(40)
        a.hold()
        ends(a, b)
        assert not any(row[0] for row in a.rows().values()), a.rows()
        assert 'PAUSED' not in a.said[a.said.index('PAUSED') + 1:]


def silent():
    """A link with no word on it holds both, for as long as that lasts: when a
    match is over is the brokers' to say. Each goes on with every pad that was
    on its way"""
    with match() as (a, b, wire):
        a.hold('a')
        a.ran()
        wire.silent = [True, True]
        for s in (a, b):
            assert s.hear('PAUSED') == 'PAUSED\tfor=link'
        time.sleep(6)
        for s in (a, b):
            s.stands()
            assert not [line for line in s.said if line.startswith(('LINKMENU', 'LINKBACK', 'EXIT'))], s.said
        a.hold()
        wire.silent = [False, False]
        for s in (a, b):
            s.hear('LINKBACK')
            s.ask('RESUME', 'RUNNING')
        for s in (a, b):
            s.ran()
        ends(a, b)
        alike(a, b)


def lost(paused):
    with match() as (a, b, wire):
        a.ran()
        if paused:
            a.ask('PAUSE', 'PAUSED')
            b.hear('PAUSED')
        wire.cut()
        for s in (a, b):
            assert s.hear('EXIT', seconds=4) == 'EXIT\treason=linklost'     # the cut, not the silence
        solo(a)
        a.quit()


def launcher_gone():
    with match() as (a, b, _):
        a.ran()
        a.pipe.close()
        assert b.hear('EXIT') == 'EXIT\treason=linklost'
        # It is there for the next launcher
        a.pipe = socket.socket(socket.AF_UNIX)
        a.pipe.connect(str(a.sock))
        a.buf = b''
        assert 'state=idle' in a.hear('READY')
        a.quit()


def refused():
    with handhelds(other=b'netplay fixture, another one') as (a, b):
        for bad in (dict(temporary=None), dict(temporary=0), dict(seat=None), dict(seat=2), dict(system='nds'),
                    dict(system=None), dict(screens=2), dict(usbpad=2), dict(radio='/tmp/x'), dict(rom=None)):
            assert a.ask(a.run(**bad), 'ERROR') == 'ERROR\tcode=match', bad
        assert a.ask(a.run(saves=None), 'ERROR') == 'ERROR\tcode=temporary'
        a.link.chmod(0o666)
        assert a.ask(a.run(), 'ERROR') == 'ERROR\tcode=linklost'
        a.link.chmod(0o600)
        # Another game there: known before either is loaded
        for s in (a, b):
            s.say(s.run())
        wire = Wire(a, b)
        said = {s.hear('ERROR') for s in (a, b)}
        assert 'ERROR\tcode=differs' in said and said <= {'ERROR\tcode=differs', 'ERROR\tcode=linklost'}, said
        wire.close()
        assert not a.rows() and not b.rows()
        # The other one went before it was there; the player went
        a.say(a.run())
        a.broker.accept()[0].close()
        assert a.hear('ERROR') == 'ERROR\tcode=linklost'
        a.say(a.run())
        with a.broker.accept()[0]:
            assert a.ask('STOP', 'ERROR') == 'ERROR\tcode=left'
        untouched(a, b)
        solo(a)
        # And a termination while it waits
        b.say(b.run())
        with b.broker.accept()[0]:
            time.sleep(.1)
            b.proc.terminate()
            assert b.proc.wait(timeout=12) == 0
        a.quit()


CASES = {
    'NES': lambda: plays('nes', ['a', 'x', 'l2'], ['b', 'y', 'r2'], [0x100, 1, 0, 0]),
    'SNES': lambda: plays('snes', ['a', 'x', 'l2'], ['b', 'y', 'r2'], [0x300, 3, 0, 0]),
    'GBA': lambda: plays('gba', ['a', 'x', 'l2'], ['b', 'y', 'r2'], [0x100, 1, 0, 0]),
    'N64': n64,
    'a solo game before and after': between,
    'pauses': pauses,
    'keys while the other one is late': keys_while_late,
    'a console that parted, first byte': lambda: parted(4),
    'a console that parted, in the middle': lambda: parted(5000001),
    'a console that parted, last byte': lambda: parted(8388607),
    'what a match cost, SNES': lambda: cost('snes'),
    'what a match cost, N64': lambda: cost('n64'),
    'the way home': home,
    'a silent link': silent,
    'a lost link': lambda: lost(False),
    'a lost link in a pause': lambda: lost(True),
    'the launcher gone': launcher_gone,
    'refusals': refused,
}


def main(cases, wanted, threads):
    failed = []
    with ThreadPoolExecutor(threads) as pool:
        jobs = {name: pool.submit(cases[name]) for name in wanted or cases}
    for name, job in jobs.items():
        error = job.exception()
        print('diatom match:', name, 'FAILED' if error else 'passed')
        if error:
            failed.append((name, error))
    for name, error in failed:
        at = traceback.extract_tb(error.__traceback__)[-1]
        print(f'{name}: {type(error).__name__}: {error} ({Path(at.filename).name}:{at.lineno}: {at.line})', file=sys.stderr)
    sys.exit(bool(failed))


if __name__ == '__main__':
    main(CASES, sys.argv[3:], 6)
