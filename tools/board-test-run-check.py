#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Running a signed test (boardtest/run.c, make check-board-test), with keys
made for the run and thrown away. Each case signs a small script, starts
`zyperos-tests run` on it in a folder of its own and plays the launcher:
it reads `status` and writes a line to `say` when a question is there. The
cases run at the same time.

The two programs are the same code; the second gives an undo 1 second, for
the cases where it never ends. Both are built to take /sys from ZT_SYS: the
lights and lines are a tree of files in the case's folder.

The cards are plain folders, and ZT_NO_JAIL=1 leaves out the mounts, but in
the cases marked @case(MOUNTS): these mount cards of their own, on Linux as
root, in a mount namespace made for the check (unshare). This file runs
itself again for them, through sudo -n where it may, and says it skipped them
elsewhere. @case(LINUX) is for the ones about processes, which need no root.
In @case(TRACE), on Linux alone, and @case(KILLED) a run ends what a killed
one left, which it waits for with ptrace: Yama lets only root do that to a
process that is not its child, so there these go with the ones for root.

Needs OpenSSL 3 or newer, as signing does; skips without."""
from concurrent.futures import ThreadPoolExecutor
import ctypes
import fcntl
import hashlib
import os
from pathlib import Path
import re
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent.parent
PROGRAM = ROOT / 'build-native' / 'zyperos-tests'
SHORT_UNDO = ROOT / 'build-native' / 'zyperos-tests-undo1'
MODEL = ROOT / 'build-native' / 'boardtest-model-check'   # the launcher's side
KEY_TOOL = ROOT / 'tools' / 'update-key.sh'
# Only ends a check that would hang
HANG = 60
UNDO = 'undo) echo undo >> "$out" ;;'


def have_openssl():
    try:
        v = subprocess.run([os.environ.get('OPENSSL', 'openssl'), 'version'], capture_output=True, text=True).stdout
        lib = subprocess.run(['pkg-config', '--atleast-version=3.0', 'libcrypto']).returncode == 0
    except FileNotFoundError:
        return False
    m = re.match(r'OpenSSL (\d+)', v)
    return lib and m and int(m.group(1)) >= 3


def new_key(name):
    key, keys = TMP / (name + '.pem'), TMP / name
    subprocess.run(['sh', KEY_TOOL, 'new', key], check=True, stdout=subprocess.DEVNULL,
                   env=dict(os.environ, ZYPEROS_UPDATE_KEYS=str(keys)))
    return key, keys


def sign(folder, head, body, key='keys'):
    """A signed test file in folder, of a header's lines from kind to limit and
    a script"""
    body = body.encode()
    text = 'zyperos-script 1\n' + head + f'script {hashlib.sha256(body).hexdigest()} {len(body)}\n'
    text += f'end {text.count(chr(10))}\n'
    (folder / 'list').write_text(text)
    subprocess.run(['sh', KEY_TOOL, 'sign', folder / 'list', folder / 'signed', TMP / (key + '.pem')], check=True,
                   stdout=subprocess.DEVNULL, env=dict(os.environ, ZYPEROS_UPDATE_KEYS=str(TMP / key)))
    out = folder / 'a.zytest'
    out.write_bytes((folder / 'signed').read_bytes() + body)
    return out


def signed(folder, script, key='keys', **header):
    """A signed test file in folder, its header's lines changed by header"""
    lines = dict(kind='test', item='220', id='220-lights-1', name='Which Light Is Which',
                 says='It asks what you see.', handheld='r36s', board='R36S clone',
                 version='1.1.3 1.2.0', ends='2027-01-20', limit='50')
    lines.update(header)
    return sign(folder, ''.join(f'{k} {v}\n' for k, v in lines.items()), script, key)


def file_sum(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


class Run:
    """One run of the helper. drive(run, status) is called on each new status
    and may call say()"""

    def __init__(self, script, drive=None, program=PROGRAM, version='1.1.3', change=None, folder=None, pass_fds=(), start=(), tree=None, cards=None, state=None, board='R36S clone: R36 Ultra', stale=False, **header):
        self.top = Path(folder or tempfile.mkdtemp(dir=TMP))
        self.dir, self.out = self.top / 'run', self.top / 'out'
        self.state = Path(state or self.top / 'state')
        self.state.mkdir(exist_ok=True)
        # cards: mounts, for a run with all its protection
        jail = cards is not None
        if not jail:
            cards = [self.top / 'card']
            cards[0].mkdir(exist_ok=True)
        script = f'#!/bin/sh\nout={self.out}\ntop={self.top}\ncase $1 in\n{script}\nesac\n'
        self.file = signed(self.top, script, **header)
        # What the launcher read; stale: before the change
        self.sum = file_sum(self.file)
        if change:
            change(self.file)
            if not stale:
                self.sum = file_sum(self.file)
        self.script = script
        self.sys = self.top / 'sys'
        if tree:
            tree(self.sys)
        self.args = [program, 'run', self.file, '--sum', self.sum, '--keys', TMP / 'keys', '--run', self.dir, '--handheld', 'r36s',
                     '--board', board, '--version', version, '--today', '20261222',
                     '--state', self.state, *(a for c in cards for a in ('--card', c))]
        self.drive = drive
        self.seen = []
        self.at = time.monotonic()
        env = dict(os.environ, FROM_LAUNCHER='yes', ZT_SYS=str(self.sys), ZT_NO_JAIL='0' if jail else '1')
        self.p = subprocess.Popen([*start, *self.args], pass_fds=pass_fds, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                  stderr=subprocess.PIPE, env=env)

    def look(self):
        try:
            text = (self.dir / 'status').read_text()
        except FileNotFoundError:
            return None
        s = dict(answers=[])
        for line in text.splitlines():
            k, _, v = line.partition(' ')
            if k == 'answer':
                s['answers'].append(v)
            elif k in s:
                raise AssertionError(f'a second {k} line in {text!r}')
            else:
                s[k] = v
        assert text.endswith('\n') and 'seq' in s and 'state' in s, f'not a whole status: {text!r}'
        s['seq'] = int(s['seq'])
        return s

    def say(self, *lines):
        fd = os.open(self.dir / 'say', os.O_WRONLY | os.O_NONBLOCK)
        os.write(fd, ''.join(line + '\n' for line in lines).encode())
        os.close(fd)

    def step(self):
        """Take a new status, if there is one"""
        s = self.look()
        if s and (not self.seen or s['seq'] != self.seen[-1]['seq']):
            self.seen.append(s)
            if self.drive:
                self.drive(self, s)
            return s
        return None

    def until(self, state):
        end = time.monotonic() + HANG
        while time.monotonic() < end:
            s = self.step()
            if s and s['state'] == state:
                return s
            assert self.p.poll() is None, f'it ended before {state}: {self.look()} {self.p.stderr.read()}'
            time.sleep(0.005)
        raise AssertionError(f'no {state} in time: {self.look()}')

    def finish(self):
        end = time.monotonic() + HANG
        while self.p.poll() is None:
            if time.monotonic() > end:
                self.p.kill()
                raise AssertionError(f'it does not end: {self.look()}')
            self.step()
            time.sleep(0.005)
        self.took = time.monotonic() - self.at
        self.code = self.p.returncode
        self.stderr = self.p.stderr.read().decode()
        self.p.stderr.close()
        self.end = self.look() or dict(state=None)
        return self

    def read(self, name):
        f = self.dir / name
        return f.read_bytes().decode('utf-8', 'replace') if f.exists() else None

    def journal(self):
        f = self.state / 'tests' / 'running'
        return f.read_text() if f.exists() else None

    def kill(self):
        """The helper killed outright, and its last status taken away, as the
        launcher does before a run"""
        self.p.kill()
        self.p.wait()
        self.p.stderr.close()
        (self.dir / 'status').unlink(missing_ok=True)

    def writes(self):
        """What the helper wrote under /sys, in its order, the LED's
        each-second rewrites with it"""
        f = self.sys / 'writes'
        return f.read_text().splitlines() if f.exists() else []

    def changes(self):
        """The same without a write that is the one before it again: a script
        that a loaded machine holds for a second has an LED's there"""
        w = self.writes()
        return [x for i, x in enumerate(w) if not i or x != w[i - 1]]

    def light(self, name='red:status'):
        return (self.sys / 'class' / 'leds' / name / 'brightness').read_text().strip()

    def restart(self):
        """Whether the run's folder says that only a restart puts all back"""
        return (self.dir / 'restart').exists()

    @property
    def scratch(self):
        return self.out.read_text() if self.out.exists() else ''


def answers(*replies):
    """Answers each question with the next of replies: a number, or a word"""
    left = list(replies)

    def drive(run, s):
        if s['state'] == 'ask':
            r = left.pop(0)
            run.say(f'answer {s["seq"]} {r}' if isinstance(r, int) else f'{r} {s["seq"]}' if r == 'again' else r)
    return drive


CASES = []
ANYWHERE, LINUX, KILLED, TRACE, MOUNTS = 'anywhere', 'linux', 'killed', 'trace', 'mounts'


def case(where):
    """@case, or @case(where) with what it needs"""
    def add(f):
        CASES.append((f, where))
        return f
    if callable(where):
        f, where = where, ANYWHERE
        return add(f)
    return add


def expect(what, got, wanted):
    yield (got == wanted, what, '' if got == wanted else f'got {got!r}, wanted {wanted!r}')


def ended(what, r, state, code):
    good = (r.end['state'], r.code) == (state, code)
    yield good, what, '' if good else f'got {r.end} exit {r.code}, wanted {state} {code}; {r.stderr}; log {r.read("log")!r}'


def undone(what, r):
    yield from expect(f'{what}: the undo ran once', r.scratch.splitlines().count('undo'), 1)


@case
def questions():
    r = Run('''test)
	step 1 2 "The first light"
	a=$(ask color "Which color is lit?" Red Blue); echo "color $a $?" >> "$out"
	a=$(ask shape "Which shape is it?" Round Square); echo "shape $a $?" >> "$out"
	step 2 2 "The second light"
	note "the second light is on"
	a=$(ask color "And now?" Red "Pale Blue"); echo "color $a $?" >> "$out"
	a=$(ask last "And the last?" Red); echo "last $a $?" >> "$out"
	env > "$top/env"
	;;
''' + UNDO, answers(0, 'again', 1, 1)).finish()
    yield from ended('a script runs to its end', r, 'done', 0)
    yield from expect('ask prints the answer, and nothing with 3 for Again', r.scratch,
                      'color Red 0\nshape  3\ncolor Pale Blue 0\nlast Not Sure 0\nundo\n')
    yield from expect('the answers file, the later answer after the first', r.read('answers'),
                      'color\tRed\ncolor\tPale Blue\nlast\tNot Sure\n')
    asked = [s for s in r.seen if s['state'] == 'ask']
    yield from expect('the question in the status, Not Sure added',
                      [asked[0].get(k) for k in ('step', 'words', 'key', 'answers')],
                      ['1 2', 'Which color is lit?', 'color', ['Red', 'Blue', 'Not Sure']])
    yield from expect('each status has a higher seq', all(a['seq'] < b['seq'] for a, b in zip(r.seen, r.seen[1:])), True)
    yield from expect('a note is a line in the log', 'the second light is on' in r.read('log'), True)
    env = {line.split('=')[0] for line in (r.top / 'env').read_text().splitlines()}
    # PWD, SHLVL, OLDPWD and _ are the shell's own
    yield from expect('a clean environment', env - {'PWD', 'OLDPWD', 'SHLVL', '_', '__CF_USER_TEXT_ENCODING'},
                      {'PATH', 'HOME', 'ZT_SOCK'})
    modes = [oct(stat.S_IMODE((r.dir / f).stat().st_mode)) for f in ('.', 'script')]
    yield from expect('the RAM folder and the script are root\'s alone', modes, ['0o700', '0o700'])


@case
def old_answers():
    def drive(run, s):
        if s['state'] == 'ask':
            n = s['seq']
            run.say(f'answer {n - 1} 0', f'again {n - 1}', f'answer {n} 3', f'answer {n} -1', f'answer {n}', 'hello',
                    'x' * 500, f'answer {n} 1', f'answer {n} 0')
    r = Run('test) ask color "Which?" Red Blue ;;\n' + UNDO, drive).finish()
    yield from ended('lines with an old seq, or that mean nothing, are dropped', r, 'done', 0)
    yield from expect('and the right one counts, once', r.read('answers'), 'color\tBlue\n')


@case
def bad_words():
    cases = [
        ('7 answers', 'ask color "Which?" 1 2 3 4 5 6 7', '6 is the most'),
        ('no answers', 'ask color "Which?"', 'no answer'),
        ('a newline in a question', 'ask color "Which?\nstate done" Red', 'the question has a control character'),
        ('a newline in an answer', 'ask color "Which?" "Red\nstate done"', 'an answer has a control character'),
        ('a newline in a step', 'step 1 2 "One\nstate done"', 'the step has a control character'),
        ('a newline in a note', 'note "One\nstate done"', 'the note has a control character'),
        ('a question that is not UTF-8', 'ask color "$(printf \'a\\377\')" Red', 'not UTF-8'),
        ('a key with a space', 'ask "my color" "Which?" Red', 'key'),
        ('a key with a tab', 'ask "$(printf \'a\\tb\')" "Which?" Red', 'key'),
        ('an empty key', 'ask "" "Which?" Red', 'key'),
        ('a key of 33', f'ask {"k" * 33} "Which?" Red', 'key'),
        ('an empty question', 'ask color "" Red', 'the question is empty'),
        ('a question of 201 bytes', f'ask color {"q" * 201} Red', 'the question is over 200 bytes'),
        ('a question of 9000 bytes', f'ask color {"q" * 9000} Red', 'too long'),
        ('an answer of 49 bytes', f'ask color "Which?" {"a" * 49}', 'an answer is over 48 bytes'),
        ('an empty answer', 'ask color "Which?" Red ""', 'an answer is empty'),
        ('Not Sure of the script\'s own', 'ask color "Which?" Red "Not Sure"', 'Not Sure is added'),
        ('a step past the last', 'step 3 2 "Three"', 'step'),
        ('a step that is no number', 'step 1x 2 "One"', 'step'),
        ('a step with no words', 'step 1 2', 'step'),
    ]

    def one(c):
        # What comes after the bad line must not run on as if it had passed
        return c, Run(f'test) {c[1]}; sleep 40 ;;\n' + UNDO).finish()
    with ThreadPoolExecutor(6) as pool:
        for (what, _, words), r in pool.map(one, cases):
            yield from ended(f'{what} ends the script as failed', r, 'failed', 12)
            yield from expect(f'{what}: the error says which', words in r.end.get('error', ''), True)
            yield from undone(what, r)
            yield from expect(f'{what}: never shown as a question or done',
                              [s for s in r.seen if s['state'] in ('ask', 'done')], [])


@case
def longest_words():
    r = Run(f'test) step 999 999 {"s" * 200}; ask {"k" * 32} {"q" * 200} 1 2 3 4 5 {"é" * 24} ;;\n' + UNDO,
            answers(5)).finish()
    yield from ended('the longest words pass', r, 'done', 0)
    yield from expect('whole', r.read('answers'), 'k' * 32 + '\t' + 'é' * 24 + '\n')


@case
def stop_in_question():
    r = Run('test) ask color "Which?" Red; echo on >> "$out" ;;\n' + UNDO, answers('stop')).finish()
    yield from ended('stop in a question', r, 'stopped', 10)
    yield from expect('the script did not go on, the undo ran once', r.scratch, 'undo\n')
    yield from expect('no answer is kept', r.read('answers'), '')


@case
def stop_in_step():
    r = Run('test) step 1 1 "Wait"; sleep 40 ;;\n' + UNDO,
            lambda run, s: s['state'] == 'step' and run.say('stop')).finish()
    yield from ended('stop with no question', r, 'stopped', 10)
    yield from undone('stop with no question', r)
    yield from expect('the step it was at stays in the status', r.end.get('step'), '1 1')


@case
def helper_told_to_end():
    r = Run('test) ask color "Which?" Red ;;\n' + UNDO,
            lambda run, s: s['state'] == 'ask' and run.p.send_signal(signal.SIGTERM)).finish()
    yield from ended('SIGTERM, the launcher gone, is a stop', r, 'stopped', 10)
    yield from undone('SIGTERM', r)


@case
def helper_told_to_end_in_undo():
    def drive(run, s):
        if s['state'] == 'undo':
            # Opens when the undo reads, and the signal is sent then
            with open(run.top / 'go', 'w') as f:
                run.p.send_signal(signal.SIGTERM)
                f.write('go\n')
    top = Path(tempfile.mkdtemp(dir=TMP))
    os.mkfifo(top / 'go')
    r = Run('test) : ;;\nundo) echo undo >> "$out"; read -r x < "$top/go"; echo back >> "$out" ;;', drive, folder=top).finish()
    yield from ended('SIGTERM in the undo', r, 'done', 0)
    yield from expect('the undo ran once, to its end', r.scratch, 'undo\nback\n')


@case
def helper_told_to_end_before_the_script():
    # Blocked and sent before the helper is: it is waiting when the helper
    # unblocks it, which is before the script is started
    start = [sys.executable, '-c', 'import os, signal, sys\n'
             'signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGTERM})\n'
             'os.kill(os.getpid(), signal.SIGTERM)\n'
             'os.execv(sys.argv[1], sys.argv[1:])']
    r = Run('test) sleep 40; echo on >> "$out" ;;\n' + UNDO, start=start).finish()
    yield from ended('SIGTERM before the script\'s first line', r, 'stopped', 10)
    yield from expect('the script did not go on, the undo ran once', r.scratch, 'undo\n')


@case
def words_after_term():
    r = Run('''test) trap 'step 1 1 "Back"; echo "step $?" >> "$out"; exit 0' TERM
	ask color "Which?" Red; while :; do sleep 1; done ;;
''' + UNDO, answers('stop')).finish()
    yield from ended('a step in the test\'s TERM trap', r, 'stopped', 10)
    yield from expect('is refused', r.scratch, 'step 2\nundo\n')
    yield from expect('with words that fit it and an undo', 'step and ask are not for a test that is ending\n' in r.read('log'), True)


@case
def no_open_files():
    # A pipe the starter left open, high up: the shell takes low numbers
    ends = os.pipe()
    fds = [fcntl.fcntl(fd, fcntl.F_DUPFD, 100) for fd in ends]
    try:
        r = Run(f'test) for n in 0 1 2 {fds[0]} {fds[1]}; do [ -e /dev/fd/$n ] && echo $n >> "$out"; done; : ;;\n' + UNDO,
                pass_fds=fds)
    finally:
        for fd in (*ends, *fds):
            os.close(fd)
    r.finish()
    yield from ended('a helper started with a pipe left open', r, 'done', 0)
    yield from expect('the script has its own three and not the pipe', r.scratch, '0\n1\n2\nundo\n')


@case
def time_limit():
    r = Run('test) sleep 40 ;;\n' + UNDO, limit='1').finish()
    yield from ended('past its limit', r, 'timeout', 11)
    yield from undone('past its limit', r)


@case
def time_limit_in_question():
    r = Run('test) ask color "Which?" Red ;;\n' + UNDO, limit='1').finish()
    yield from ended('past its limit in a question', r, 'timeout', 11)
    yield from undone('past its limit in a question', r)


@case
def ignores_term():
    told = []

    def drive(run, s):
        if s['state'] == 'ask':
            told.append(time.monotonic())
            run.say('stop')
    r = Run('''test) trap '' TERM; echo $$ > "$top/pid"; ask color "Which?" Red; while :; do sleep 1; done ;;
''' + UNDO, drive).finish()
    took = time.monotonic() - told[0]
    yield from ended('a script that ignores TERM', r, 'stopped', 10)
    yield from undone('a script that ignores TERM', r)
    # 3 seconds of grace, then the undo; the rest is a loaded machine's
    yield 3 <= took < 8, 'it is ended 3 seconds after', '' if 3 <= took < 8 else f'{took:.1f} s'


@case
def ends_by_term():
    r = Run('''test) trap 'echo let go >> "$out"; exit 0' TERM; ask color "Which?" Red; while :; do sleep 1; done ;;
''' + UNDO, answers('stop')).finish()
    yield from ended('a script with a TERM trap', r, 'stopped', 10)
    yield from expect('its trap ran, then the undo', r.scratch, 'let go\nundo\n')


@case
def undo_never_ends():
    r = Run('test) : ;;\nundo) echo undo >> "$out"; trap "" TERM; while :; do sleep 1; done ;;', program=SHORT_UNDO).finish()
    yield from ended('an undo that never ends is not a good end', r, 'failed', 12)
    yield from expect('and the error says so', r.end.get('error'), 'the undo did not end in 1 seconds')
    r = Run('test) ask color "Which?" Red ;;\nundo) while :; do sleep 1; done ;;', answers('stop'), program=SHORT_UNDO).finish()
    yield from ended('after a stop it is still a stop', r, 'stopped', 10)
    yield from expect('with the undo\'s error', r.end.get('error'), 'the undo did not end in 1 seconds')


@case
def script_fails():
    r = Run('test) echo oops >&2; exit 4 ;;\n' + UNDO).finish()
    yield from ended('a script that ends with 4', r, 'failed', 12)
    yield from expect('the error says it', r.end.get('error'), 'the script ended with 4')
    yield from undone('a script that ends with 4', r)
    yield from expect('what it printed is in the log', 'oops\n' in r.read('log'), True)
    r = Run('test) : ;;\nundo) exit 5 ;;').finish()
    yield from ended('an undo that fails', r, 'failed', 12)
    yield from expect('the error says it is the undo', r.end.get('error'), 'the undo ended with 5')


@case
def words_in_undo():
    r = Run('''test) : ;;
undo) step 1 1 "Back"; echo "step $?" >> "$out"
	ask color "Which?" Red; echo "ask $?" >> "$out"
	note "back as it was"; echo "note $?" >> "$out" ;;''').finish()
    yield from ended('step and ask in an undo do not hold it', r, 'done', 0)
    yield from expect('they are refused, note is not', r.scratch, 'step 2\nask 2\nnote 0\n')
    yield from expect('and are never shown', [s for s in r.seen if s['state'] in ('step', 'ask')], [])
    yield from expect('the note is in the log', 'back as it was' in r.read('log'), True)


@case
def file_changed():
    def drive(run, s):
        if s['state'] == 'ask':
            old = run.file.read_bytes()
            run.file.write_bytes(old.replace(b'echo old', b'echo new'))
            run.say(f'answer {s["seq"]} 0')
    r = Run('test) ask color "Which?" Red; echo old >> "$out" ;;\nundo) echo old undo >> "$out" ;;', drive).finish()
    yield from ended('the file changed on the card while it runs', r, 'done', 0)
    yield from expect('the script and its undo are the ones checked', r.scratch, 'old\nold undo\n')
    yield from expect('and the file did change', b'echo new' in r.file.read_bytes(), True)


@case
def refused():
    def change(old, new):
        return lambda f: f.write_bytes(f.read_bytes().replace(old, new))
    cases = [
        ('another key', dict(key='other'), 'which this system does not have'),
        ('a changed script', dict(change=change(b'echo ran', b'echo run')), 'the script is not the one'),
        ('a changed header', dict(change=change(b'item 220', b'item 221')), 'signature'),
        ('a byte added', dict(change=lambda f: f.write_bytes(f.read_bytes() + b'\n')), 'the script is not the one'),
        ('another handheld', dict(handheld='brick'), 'another handheld'),
        ('an older ZyperOS', dict(version='1.1.2'), 'newer ZyperOS'),
        ('a newer ZyperOS', dict(version='1.3.0'), 'older ZyperOS'),
        ('a test that ended', dict(ends='2026-12-21'), 'ended'),
        ('a fix', dict(kind='fix'), 'This needs a newer ZyperOS.'),
    ]
    for what, how, words in cases:
        # version is the handheld's here, not the header's
        r = Run('test) echo ran >> "$out" ;;\n' + UNDO, **how).finish()
        yield from ended(f'{what} is refused', r, 'refused', 13)
        yield from expect(f'{what}: the error says why', words in r.end.get('error', ''), True)
        yield from expect(f'{what}: nothing ran, not the undo either', (r.scratch, r.read('script')), ('', None))


@case
def not_the_one_read():
    """The run is of the bytes the launcher read, not of whatever is at that
    path now: the exit status says so, and nothing of the last run is touched"""
    first = Run('test) ask color "Which?" Red; echo one >> "$out" ;;\n' + UNDO, answers(0)).finish()
    yield from ended('a test is done', first, 'done', 0)
    kept = {n: first.read(n) for n in ('answers', 'log', 'script')}
    journal = first.journal()
    other = 'test) echo other >> "$out" ;;\nundo) echo other >> "$out" ;;'

    def another(f):
        # Signed with the same key, with the same id
        signed(f.parent, f'#!/bin/sh\nout={f.parent}/out\ncase $1 in\n{other}\nesac\n')
    cases = [
        ('another signed test of the same id', another, 'not the one that was read'),
        ('a byte added', lambda f: f.write_bytes(f.read_bytes() + b'\n'), 'not the one that was read'),
        ('a file far too long', lambda f: f.write_bytes(f.read_bytes() + bytes(400 << 10)), 'too long'),
        ('no file', lambda f: f.unlink(), 'No such file'),
        ('a folder', lambda f: (f.unlink(), f.mkdir()), 'not a file'),
    ]
    for what, change, words in cases:
        r = Run('test) echo ran >> "$out" ;;\n' + UNDO, folder=first.top, change=change, stale=True).finish()
        yield from ended(f'{what} where the one read was', r, 'refused', 14)
        yield from expect(f'{what}: the error says why', words in r.end.get('error', ''), True)
        yield from expect(f'{what}: nothing ran', r.scratch, 'one\nundo\n')
        yield from expect(f'{what}: the last run\'s files and journal are as they were',
                          ({n: r.read(n) for n in kept}, r.journal()), (kept, journal))
        if r.file.is_dir():
            r.file.rmdir()
    r = Run('test) echo ran >> "$out" ;;\n' + UNDO).finish()
    at = r.args.index('--sum')
    for what, args in (('no sum', []), ('a sum cut short', ['--sum', r.sum[:-1]]), ('a sum in capitals', ['--sum', 'A' * 64])):
        got = subprocess.run([*r.args[:at], *args, *r.args[at + 2:]], capture_output=True, timeout=HANG)
        yield from expect(f'{what} is used wrongly', got.returncode, 2)


@case
def asked_while_starting():
    """The launcher may ask whether a test runs at any moment: no helper that
    starts meanwhile is refused for it"""
    top = Path(tempfile.mkdtemp(dir=TMP))
    asker = subprocess.Popen([MODEL, 'asks', top / 'run'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    ends = []
    try:
        for n in range(20):
            r = Run('test) : ;;\n' + UNDO, folder=top).finish()
            ends.append((r.code, 'error busy' in r.stderr.splitlines()))
            assert asker.poll() is None, f'{MODEL.name} asks ended with {asker.returncode}, at helper {n + 1} of 20'
        try:
            said = asker.communicate(timeout=HANG)[0]
        except subprocess.TimeoutExpired:
            raise AssertionError(f'{MODEL.name} asks did not end {HANG} s after its input did') from None
        assert asker.returncode == 0, f'{MODEL.name} asks ended with {asker.returncode}'
    finally:
        asker.kill()
        asker.wait()
    asked, ran = map(int, said.split())
    yield from expect('20 helpers start and end while asked, none refused as busy', ends, [(0, False)] * 20)
    yield from expect('(asked 200 times or more, some while one ran)', (asked >= 200, ran > 0), (True, True))


@case
def lock_of_a_killed_helper():
    def running(r):
        return subprocess.run([MODEL, 'running', r.dir], timeout=HANG).returncode == 0
    r = Run('test) ask color "Which?" Red ;;\n' + UNDO)
    r.until('ask')
    yield from expect('a helper that runs holds the lock', running(r), True)
    r.kill()
    yield from expect('after kill -9 of it the lock reads as free', running(r), False)


@case
def one_at_a_time():
    r = Run('test) echo first; ask color "Which?" Red ;;\n' + UNDO)
    s = r.until('ask')
    two = subprocess.run(r.args, capture_output=True, text=True, timeout=HANG)
    yield from expect('a second run is refused', (two.returncode, 'error busy' in two.stderr.splitlines()), (13, True))
    yield from expect('the first one\'s status is as it was', r.look(), s)
    r.say(f'answer {s["seq"]} 0')
    r.finish()
    yield from ended('and it goes on', r, 'done', 0)
    yield from expect('its answers', r.read('answers'), 'color\tRed\n')
    # The next run in the same folder, with what a script may have left there
    (r.dir / 'bin' / 'sleep').write_text('#!/bin/sh\n')
    r = Run('test) echo second ;;\n' + UNDO, folder=r.top)
    r.finish()
    yield from ended('the next run in the same folder', r, 'done', 0)
    yield from expect('starts fresh', (r.read('answers'), 'first' in r.read('log'), (r.dir / 'bin' / 'sleep').exists()),
                      ('', False, False))
    r = Run('test) : ;;\n' + UNDO, folder=r.top, key='other').finish()
    yield from ended('a refused one after it', r, 'refused', 13)
    yield from expect('keeps nothing of it', (r.read('answers'), r.read('log'), r.read('script')), (None, None, None))
    # A link a script left in the place of a folder is not followed
    (r.top / 'bystander').mkdir()
    (r.top / 'bystander' / 'file').touch()
    (r.dir / 'bin').symlink_to(r.top / 'bystander')
    r = Run('test) : ;;\n' + UNDO, folder=r.top).finish()
    yield from ended('a link in the place of bin/', r, 'refused', 13)
    yield from expect('what it names is untouched', (r.top / 'bystander' / 'file').exists(), True)


@case
def asker_gone():
    # The script says when to end its own ask by reading a FIFO of the check's
    def drive(run, s):
        if s['state'] == 'ask' and s['key'] == 'first':
            with open(run.top / 'go', 'w') as f:
                f.write('go\n')
        elif s['state'] == 'ask':
            run.say(f'answer {s["seq"] - 1} 0', f'answer {s["seq"]} 1')
    top = Path(tempfile.mkdtemp(dir=TMP))
    os.mkfifo(top / 'go')
    r = Run('''test) ask first "Which?" Red Blue & p=$!
	read -r x < "$top/go"; kill $p; wait $p
	ask second "Which?" Red Blue ;;
''' + UNDO, drive, folder=top).finish()
    yield from ended('a question whose ask was ended is taken back', r, 'done', 0)
    yield from expect('only the next one has an answer', r.read('answers'), 'second\tBlue\n')


@case
def two_questions():
    r = Run('''test) ask one "One?" Red & ask two "Two?" Red & wait ;;
''' + UNDO, answers(0, 1)).finish()
    yield from ended('two questions at once', r, 'done', 0)
    yield from expect('are asked one after the other', sorted(s['key'] for s in r.seen if s['state'] == 'ask'),
                      ['one', 'two'])
    yield from expect('and both answered', len(r.read('answers').splitlines()), 2)


@case
def long_log():
    r = Run('''test) i=0; while [ $i -lt 3000 ]; do echo "line $i ........................................"; i=$((i + 1)); done ;;
''' + UNDO).finish()
    yield from ended('a script that prints 140 KB is not held up', r, 'done', 0)
    log = r.read('log')
    yield from expect('the log is its first 64 KB', (len(log), log.startswith('line 0 ')), (64 << 10, True))


@case
def left_behind():
    r = Run('test) sleep 1000 & echo $! > "$top/pid" ;;\n' + UNDO).finish()
    yield from ended('a script that leaves a program in its group', r, 'done', 0)
    pid = int((r.top / 'pid').read_text())
    # Killed; init reaps it, so it may be a zombie for a moment
    state = subprocess.run(['ps', '-o', 'stat=', '-p', str(pid)], capture_output=True, text=True).stdout.strip()
    yield from expect('the program is ended', state == '' or state.startswith('Z'), True)


@case
def not_in_a_test():
    link = Path(tempfile.mkdtemp(dir=TMP)) / 'ask'
    link.symlink_to(PROGRAM)
    env = {k: v for k, v in os.environ.items() if k != 'ZT_SOCK'}
    p = subprocess.run([link, 'color', 'Which?', 'Red'], capture_output=True, text=True, timeout=HANG, env=env)
    yield from expect('ask outside a test ends with 2', (p.returncode, p.stdout), (2, ''))


NONSTRICT = 'Format: pin (name): mux_owner gpio_owner hog?'
STRICT = 'Format: pin (name): mux_owner|gpio_owner (strict) hog?'
UNOWNED = '(MUX UNCLAIMED) (GPIO UNCLAIMED)'


def pinctrl(sys, name='pinctrl', header=NONSTRICT, ranges=None, pins=None):
    """A controller as debugfs shows it (drivers/pinctrl/core.c and
    pinmux.c): 4.9 names its folder by the device alone. pins: what follows
    each pin's name; a free one when not given"""
    d = sys / 'kernel' / 'debug' / 'pinctrl' / name
    d.mkdir(parents=True, exist_ok=True)
    if ranges is None:
        ranges = ['0: gpio0 GPIOS [0 - 31] PINS [0 - 31]', '2: gpio2 GPIOS [64 - 95] PINS [64 - 95]']
    (d / 'gpio-ranges').write_text('\n'.join(['GPIO ranges handled:', *ranges]) + '\n')
    if pins is None:
        pins = {n: UNOWNED for n in (*range(32), *range(64, 96))}
    (d / 'pinmux-pins').write_text('\n'.join(['Pinmux settings per pin', header,
                                              *(f'pin {n} (gpio{n}): {w}' for n, w in pins.items())]) + '\n')
    (d.parent / 'pinctrl-devices').write_text('name [pinmux] [pinconf]\n')
    return d


# The R36S clone's red LED, lit at 3 before the test, and two banks of lines
def tree(sys):
    led = sys / 'class' / 'leds' / 'red:status'
    led.mkdir(parents=True)
    (led / 'brightness').write_text('3\n')
    gpio = sys / 'class' / 'gpio'
    gpio.mkdir()
    (gpio / 'export').touch()
    (gpio / 'unexport').touch()
    for label, base in (('gpio0', 0), ('gpio2', 64)):
        chip = gpio / f'gpiochip{base}'
        chip.mkdir()
        (chip / 'label').write_text(label + '\n')
        (chip / 'base').write_text(f'{base}\n')
        (chip / 'ngpio').write_text('32\n')
    pinctrl(sys)


LED = 'LED:red:status'
LED_FILE = 'class/leds/red:status/brightness'
# In a script: what the LED's file and a line's say now
NOW = 'cat "$top/sys/class/leds/red:status/brightness" >> "$out"; echo >> "$out"'


def taken(n, *values):
    d = f'class/gpio/gpio{n}/direction'
    return [f'class/gpio/export {n}', *(f'{d} {v}' for v in values)]


def let_go(n):
    d = f'class/gpio/gpio{n}/direction'
    return [f'{d} low', f'{d} in', f'class/gpio/unexport {n}']


@case
def led():
    r = Run(f'''test) line_on {LED}; echo "on $?" >> "$out"; {NOW}
	line_off {LED}; echo "off $?" >> "$out"; {NOW}
	line_on {LED}; lines_release; echo "release $?" >> "$out"; {NOW} ;;
''' + UNDO, tree=tree).finish()
    yield from ended('a script with an LED', r, 'done', 0)
    yield from expect('on is 1, off is 0, let go it is what it was', r.scratch.split(),
                      'on 0 1 off 0 0 release 0 3 undo'.split())
    yield from expect('and nothing more is written to it', r.changes(),
                      [f'{LED_FILE} {v}' for v in (1, 0, 1, 3)])


@case
def gpio():
    r = Run('''test) line_off GPIO:0:0; echo "off $?" >> "$out"
	line_on GPIO:2:1; echo "on $?" >> "$out"
	line_off GPIO:2:1; line_on GPIO:2:1; lines_release
	line_on GPIO:2:1; echo "again $?" >> "$out" ;;
''' + UNDO, tree=tree).finish()
    yield from ended('a script with two lines', r, 'done', 0)
    yield from expect('each word ends with 0', r.scratch, 'off 0\non 0\nagain 0\nundo\n')
    yield from expect('taken by the bank\'s label, let go the last first, then taken anew', r.writes(),
                      [*taken(0, 'low'), *taken(65, 'high', 'low', 'high'), *let_go(65), *let_go(0),
                       *taken(65, 'high'), *let_go(65)])


@case
def not_free():
    def busy(sys):
        tree(sys)
        (sys / 'class' / 'gpio' / 'gpio65').mkdir()

    def held_by_a_driver(sys):
        tree(sys)
        # The kernel refuses the write to export
        (sys / 'class' / 'gpio' / 'export').unlink()
        (sys / 'class' / 'gpio' / 'export').mkdir()
    script = 'test) line_on GPIO:2:1; echo "on $?" >> "$out"; line_off GPIO:2:1; echo "off $?" >> "$out" ;;\n' + UNDO
    for what, how in (('a line another program has', busy), ('a line a driver holds', held_by_a_driver)):
        r = Run(script, tree=how).finish()
        yield from ended(f'{what}: the script goes on', r, 'done', 0)
        yield from expect(f'{what}: refused with 4', r.scratch, 'on 4\noff 4\nundo\n')
        yield from expect(f'{what}: nothing is written, nothing unexported', r.writes(), [])
        yield from expect(f'{what}: what was there stays', (r.sys / 'class' / 'gpio' / 'gpio65').exists(), how is busy)


@case
def not_there():
    def decoys(sys):
        tree(sys)
        # Where the names with dots and slashes would lead
        for d in (sys / 'class' / 'x', sys / 'class', sys / 'class' / 'leds'):
            d.mkdir(exist_ok=True)
            (d / 'brightness').write_text('7\n')
    names = ['LED:../x', 'LED:..', 'LED:.', 'LED:', 'LED:none', 'LED:red:status/../../x', 'GPIO:2:32', 'GPIO:9:0',
             'GPIO:2:01', 'GPIO:2:', 'GPIO::1', 'GPIO:2', 'GPIO:2:1:0', 'GPIO:2:-1', 'GPIO:2:1/..', 'red:status', '']
    words = ' '.join(f"'{n}'" for n in names)
    r = Run(f'''test) for n in {words}; do line_on "$n"; echo "$? $n" >> "$out"; line_off "$n" || :; done
	line_on "$(printf 'LED:a\\nb')"; echo "$?" >> "$out" ;;
''' + UNDO, tree=decoys).finish()
    yield from ended('names that are no line\'s', r, 'done', 0)
    yield from expect('are each refused with 4', r.scratch, ''.join(f'4 {n}\n' for n in names) + '4\nundo\n')
    yield from expect('and nothing is written', r.writes(), [])


@case
def let_go_in_every_end():
    on = f'line_on {LED}; line_on GPIO:2:1'
    # The undo still finds them on
    undo = f'undo) echo undo >> "$out"; {NOW}; cat "$top/sys/class/gpio/gpio65/direction" >> "$out" ;;'
    cases = [
        ('done', 0, f'test) {on} ;;', {}),
        ('failed', 12, f'test) {on}; exit 1 ;;', {}),
        ('timeout', 11, f'test) {on}; sleep 40 ;;', dict(limit='2')),
        ('stopped', 10, f'test) {on}; ask color "Which?" Red ;;', dict(drive=answers('stop'))),
    ]
    for state, code, test, how in cases:
        r = Run(f'{test}\n{undo}', tree=tree, **how).finish()
        yield from ended(f'lines held at the end, {state}', r, state, code)
        yield from expect(f'{state}: on through the undo', r.scratch.split(), ['undo', '1', 'high'])
        yield from expect(f'{state}: then let go', (r.light(), r.writes()[-4:]), ('3', [*let_go(65), f'{LED_FILE} 3']))
        yield from expect(f'{state}: the line\'s folder is gone', (r.sys / 'class' / 'gpio' / 'gpio65').exists(), False)
    r = Run(f'test) {on}; ask color "Which?" Red ;;\n' + UNDO,
            lambda run, s: s['state'] == 'ask' and run.p.send_signal(signal.SIGTERM), tree=tree).finish()
    yield from ended('SIGTERM with lines held', r, 'stopped', 10)
    yield from expect('and they are let go', (r.light(), r.writes()[-4:]), ('3', [*let_go(65), f'{LED_FILE} 3']))


@case
def lines_in_undo():
    r = Run(f'''test) line_on {LED} ;;
undo) line_off {LED}; echo "off $?" >> "$out"; line_on GPIO:2:1; echo "on $?" >> "$out"
	lines_release; echo "release $?" >> "$out"; {NOW} ;;''', tree=tree).finish()
    yield from ended('an undo has the words for lines', r, 'done', 0)
    yield from expect('and they work', r.scratch.split(), 'off 0 on 0 release 0 3'.split())


@case
def held_led():
    # The battery's program writes the red LED meanwhile
    meanwhile = f'echo 0 > "$top/sys/{LED_FILE}"'
    again = f'until [ "$(cat "$top/sys/{LED_FILE}")" = 1 ]; do sleep 0.1; done; echo "$part back" >> "$out"'
    r = Run(f'''test) part=test; line_on {LED}; {meanwhile}; {again}; {meanwhile}; {again} ;;
undo) part=undo; {meanwhile}; {again} ;;''', tree=tree, limit='10').finish()
    yield from ended('an LED held while another program writes it', r, 'done', 0)
    yield from expect('is written again each time, in the undo too', r.scratch,
                      'test back\ntest back\nundo back\n')
    r = Run(f'''test) line_off {LED}; echo 7 > "$top/sys/{LED_FILE}"
	until [ "$(cat "$top/sys/{LED_FILE}")" = 0 ]; do sleep 0.1; done; echo off >> "$out" ;;
''' + UNDO, tree=tree, limit='10').finish()
    yield from ended('one held off, written by another program', r, 'done', 0)
    yield from expect('is written off again', r.scratch.split(), ['off', 'undo'])


TRIGGER_FILE = 'class/leds/red:status/trigger'


def triggered(listed):
    def make(sys):
        tree(sys)
        (sys / TRIGGER_FILE).write_text(listed)
    return make


# Longer than a page, as some kernels' lists are, the active one past it
TRIGGERS = 'none rc-feedback ' + 'cpu ' * 1500 + '[mmc0] timer\n'


@case
def led_trigger():
    on = f'line_on {LED}; cat "$top/sys/{TRIGGER_FILE}" >> "$out"; echo >> "$out"'
    cases = [
        ('done', 0, f'test) {on} ;;', {}),
        ('failed', 12, f'test) {on}; exit 1 ;;', {}),
        ('stopped', 10, f'test) {on}; ask color "Which?" Red ;;', dict(drive=answers('stop'))),
    ]
    for state, code, test, how in cases:
        r = Run(f'{test}\n' + UNDO, tree=triggered(TRIGGERS), **how).finish()
        yield from ended(f'an LED with a trigger, {state}', r, state, code)
        yield from expect(f'{state}: no trigger while it is held', r.scratch.split(), ['[none]', 'undo'])
        writes = r.writes()
        yield from expect(f'{state}: taken from its trigger first', writes[:2],
                          [f'{TRIGGER_FILE} none', f'{LED_FILE} 1'])
        yield from expect(f'{state}: given back after its brightness', writes[-2:],
                          [f'{LED_FILE} 3', f'{TRIGGER_FILE} mmc0'])
        yield from expect(f'{state}: and it is mmc0 again', (r.sys / TRIGGER_FILE).read_text(), '[mmc0]\n')


@case
def led_no_trigger():
    script = f'test) line_on {LED}; echo "on $?" >> "$out" ;;\n' + UNDO
    for what, how in (('[none]', triggered('[none] mmc0 timer\n')), ('no trigger file', tree)):
        r = Run(script, tree=how).finish()
        yield from ended(f'{what}: it works', r, 'done', 0)
        yield from expect(f'{what}: only the brightness is written', (r.scratch, r.changes()),
                          ('on 0\nundo\n', [f'{LED_FILE} 1', f'{LED_FILE} 3']))
        yield from expect(f'{what}: and nothing is said of a trigger', 'trigger' in r.read('log'), False)


@case
def led_trigger_fails():
    def unreadable(sys):
        tree(sys)
        (sys / TRIGGER_FILE).mkdir()
    for what, how, words in (('cannot be read', unreadable, 'its trigger cannot be read'),
                             ('names none', triggered('none mmc0 timer\n'), 'its trigger cannot be read'),
                             ('is empty', triggered(''), 'its trigger cannot be read'),
                             ('cannot be taken off', refusing(triggered(TRIGGERS), f'{TRIGGER_FILE} none'),
                              'its trigger was not taken off')):
        r = Run(f'test) line_on {LED}; echo "on $?" >> "$out" ;;\n' + UNDO, tree=how).finish()
        yield from ended(f'a trigger that {what}: the script goes on', r, 'done', 0)
        yield from expect(f'a trigger that {what}: refused, nothing written', (r.scratch, r.writes(), r.light()),
                          ('on 4\nundo\n', [], '3'))
        yield from expect(f'a trigger that {what}: the log says it', f'{LED}: {words}' in r.read('log'), True)
        yield from expect(f'a trigger that {what}: nothing was changed, no restart', r.restart(), False)
    # The LED is let go first, the line after it
    r = Run(f'''test) line_on GPIO:2:1; line_on {LED}; f="$top/sys/{TRIGGER_FILE}"; rm "$f"; mkdir "$f" ;;
''' + UNDO, tree=triggered(TRIGGERS)).finish()
    yield from ended('a trigger that cannot be put back', r, 'done', 0)
    yield from expect('the brightness is back and the other line is let go', (r.light(), r.writes()[-3:]),
                      ('3', let_go(65)))
    yield from expect('and the log says it', f'{LED}: its trigger was not put back' in r.read('log'), True)
    yield from expect('and only a restart puts it back', r.restart(), True)
    # The script lets it go itself, and goes on to a good end
    r = Run(f'test) line_on {LED}; lines_release ;;\n' + UNDO,
            tree=refusing(triggered(TRIGGERS), f'{TRIGGER_FILE} mmc0')).finish()
    yield from ended('a trigger the script\'s own lines_release cannot put back', r, 'done', 0)
    yield from expect('asks for a restart too', r.restart(), True)


def refusing(how, *writes):
    """The tree of how, where the kernel refuses these writes"""
    def make(sys):
        how(sys)
        (sys / 'refuse').write_text(''.join(w + '\n' for w in writes))
    return make


HIGH = 'class/gpio/gpio65/direction high'


@case
def first_write_refused():
    cases = [
        ('a line', 'GPIO:2:1', tree, HIGH, ['class/gpio/export 65', 'class/gpio/unexport 65']),
        ('an LED', LED, tree, f'{LED_FILE} 1', []),
        ('an LED with a trigger', LED, triggered(TRIGGERS), f'{LED_FILE} 1',
         [f'{TRIGGER_FILE} none', f'{LED_FILE} 3', f'{TRIGGER_FILE} mmc0']),
    ]
    for what, name, how, refused, writes in cases:
        r = Run(f'test) line_on {name}; echo "on $?" >> "$out"; lines_release ;;\n' + UNDO,
                tree=refusing(how, refused)).finish()
        yield from ended(f'{what} that refuses its first write: the script goes on', r, 'done', 0)
        yield from expect(f'{what} that refuses its first write: 4, all as before', (r.scratch, r.writes(), r.light()),
                          ('on 4\nundo\n', writes, '3'))
        yield from expect(f'{what} that refuses its first write: no line is left',
                          (r.sys / 'class' / 'gpio' / 'gpio65').exists(), False)
        yield from expect(f'{what} that refuses its first write: no restart', r.restart(), False)
    for what, name, how, refused in (
            ('a line that stays exported', 'GPIO:2:1', tree, (HIGH, 'class/gpio/unexport 65')),
            ('a trigger that stays off', LED, triggered(TRIGGERS), (f'{LED_FILE} 1', f'{TRIGGER_FILE} mmc0'))):
        r = Run(f'test) line_on {name} || : ;;\n' + UNDO, tree=refusing(how, *refused)).finish()
        yield from expect(f'{what} after a refused first write: a restart', r.restart(), True)


@case
def not_put_back():
    cases = [
        ('a line that cannot be unexported', 'GPIO:2:1', tree, (HIGH, 'class/gpio/unexport 65')),
        ('a brightness that cannot be put back', LED, triggered(TRIGGERS), (f'{LED_FILE} 1', f'{LED_FILE} 3')),
        ('a trigger that cannot be put back', LED, triggered(TRIGGERS), (f'{LED_FILE} 1', f'{TRIGGER_FILE} mmc0')),
    ]
    for what, name, how, refused in cases:
        r = Run(f'test) line_on {name}; sleep 40 ;;\n' + UNDO, tree=refusing(how, *refused)).finish()
        yield from ended(f'after a refused write, {what} fails the run', r, 'failed', 12)
        yield from expect(f'{what}: the error names the line', name in r.end.get('error', ''), True)
        yield from expect(f'{what}: and a restart is asked for', r.restart(), True)


@case
def held_write_fails():
    r = Run(f'''test) line_on {LED}; f="$top/sys/{LED_FILE}"; rm "$f"; mkdir "$f"; sleep 40 ;;
''' + UNDO, tree=tree).finish()
    yield from ended('a held LED that cannot be written again', r, 'failed', 12)
    yield from expect('ends the script at once', r.took < 10, True)
    yield from undone('a held LED that cannot be written again', r)


@case
def pin_free():
    def strict(sys):
        tree(sys)
        shutil.rmtree(sys / 'kernel' / 'debug' / 'pinctrl' / 'pinctrl')
        # 6.x names the folder by the device and the controller, and a range
        # may list its pins
        pinctrl(sys, 'pinctrl-rockchip-pinctrl', STRICT, ['2: gpio2 GPIOS [64 - 66] PINS {10, 11, 12}'],
                {10: 'device ff0000.serial function uart group uart-xfer', 11: 'UNCLAIMED', 12: 'GPIO gpio2:66'})
    script = 'test) line_on GPIO:2:1; echo "on $?" >> "$out" ;;\n' + UNDO
    for what, how in (('not strict', tree), ('strict', strict)):
        r = Run(script, tree=how).finish()
        yield from expect(f'a free pin, {what}, is taken', (r.scratch, r.writes()[:1]),
                          ('on 0\nundo\n', ['class/gpio/export 65']))


@case
def pin_owned():
    def pins(header, words):
        def make(sys):
            tree(sys)
            pinctrl(sys, header=header, pins={65: words})
        return make

    def second(sys):
        tree(sys)
        pinctrl(sys, 'other', ranges=['0: x GPIOS [65 - 65] PINS [3 - 3]'], pins={3: 'i2c0 (GPIO UNCLAIMED)'})
    cases = [
        ('a mux owner', pins(NONSTRICT, 'ff370000.mmc (GPIO UNCLAIMED) function sdmmc group sdmmc-bus4'),
         'ff370000.mmc'),
        ('a hog', pins(NONSTRICT, 'pinctrl (GPIO UNCLAIMED) (HOG) function hog group hog'), 'pinctrl'),
        ('a GPIO owner', pins(NONSTRICT, '(MUX UNCLAIMED) gpio2:65'), 'gpio2:65'),
        ('both', pins(NONSTRICT, 'ff160000.i2c gpio2:65 function i2c group i2c-xfer'), 'ff160000.i2c'),
        ('a device, strict', pins(STRICT, 'device ff0000.serial function uart group uart-xfer'), 'ff0000.serial'),
        ('a GPIO, strict', pins(STRICT, 'GPIO gpio2:65'), 'gpio2:65'),
        ('a second controller\'s owner', second, 'i2c0'),
    ]
    for what, how, who in cases:
        r = Run('test) line_on GPIO:2:1; echo "on $?" >> "$out" ;;\n' + UNDO, tree=how).finish()
        yield from expect(f'a pin with {what}: refused, nothing written', (r.scratch, r.writes()), ('on 4\nundo\n', []))
        said = [line for line in r.read('log').splitlines() if line.startswith('GPIO:2:1: pin 65 ' if how is not second
                                                                             else 'GPIO:2:1: pin 3 ')]
        yield from expect(f'a pin with {what}: the log says who', len(said) == 1 and who in said[0], True)


@case
def no_answer():
    def without(path):
        def make(sys):
            tree(sys)
            f = sys / 'kernel' / 'debug' / path
            shutil.rmtree(f) if f.is_dir() else f.unlink()
        return make

    def with_(**how):
        def make(sys):
            tree(sys)
            pinctrl(sys, **how)
        return make
    cases = [
        ('no debugfs', without('pinctrl'), 'no pin controller'),
        ('no range with the number', with_(ranges=['0: gpio0 GPIOS [0 - 31] PINS [0 - 31]']), 'no pin controller'),
        ('no gpio-ranges', without('pinctrl/pinctrl/gpio-ranges'), 'no pin controller'),
        ('no pinmux-pins', without('pinctrl/pinctrl/pinmux-pins'), 'pinmux-pins'),
        ('a pin not listed', with_(pins={64: UNOWNED}), 'does not list'),
        ('an unknown header', with_(header='Format: pin (name): owner'), 'form not known'),
        ('an unknown pin line', with_(pins={65: 'free'}), 'form not known'),
        ('more after a free pin', with_(pins={65: UNOWNED + ' claimed'}), 'form not known'),
        ('an unknown range line', with_(ranges=['2: gpio2 LINES [64 - 95]']), 'form not known'),
        ('a short pin list', with_(ranges=['2: gpio2 GPIOS [64 - 95] PINS {64}']), 'form not known'),
    ]
    for what, how, words in cases:
        r = Run('test) line_on GPIO:2:1; echo "on $?" >> "$out" ;;\n' + UNDO, tree=how).finish()
        yield from expect(f'{what}: refused, nothing written', (r.scratch, r.writes()), ('on 4\nundo\n', []))
        yield from expect(f'{what}: the log says it',
                          any(line.startswith('GPIO:2:1: ') and words in line for line in r.read('log').splitlines()),
                          True)


@case
def past_the_bank():
    def small(sys):
        tree(sys)
        (sys / 'class' / 'gpio' / 'gpiochip64' / 'ngpio').write_text('8\n')
    r = Run('''test) line_on GPIO:2:8; echo "8 $?" >> "$out"; line_on GPIO:2:7; echo "7 $?" >> "$out" ;;
''' + UNDO, tree=small).finish()
    yield from expect('a line past the bank\'s ngpio is refused', r.scratch, '8 4\n7 0\nundo\n')
    yield from expect('and only the other is taken', r.writes()[0], 'class/gpio/export 71')


@case
def not_let_go():
    r = Run(f'''test) line_on {LED}; f="$top/sys/{LED_FILE}"; rm "$f"; mkdir "$f" ;;
''' + UNDO, tree=tree).finish()
    yield from ended('an LED that cannot be let go', r, 'failed', 12)
    yield from expect('the error says which', LED in r.end.get('error', ''), True)


@case
def line_words():
    for what, script, words in (('line_on with no name', 'line_on', 'line_on wants'),
                                ('line_off with two', f'line_off {LED} GPIO:2:1', 'line_off wants'),
                                ('lines_release with a name', f'lines_release {LED}', 'lines_release wants')):
        r = Run(f'test) {script}; sleep 40 ;;\n' + UNDO, tree=tree).finish()
        yield from ended(f'{what} ends the script as failed', r, 'failed', 12)
        yield from expect(f'{what}: the error says it', words in r.end.get('error', ''), True)


# The test in the tree, on the scratch tree: board-tests/which-light
WHICH = ROOT / 'board-tests' / 'which-light'
MODEL_PATH = '/proc/device-tree/model'


BLUE_PATH = '/sys/class/leds/blue:status'


# The clone's blue light as a LED of its own, which newer kernels make of
# gpio0 PA0
def blue_led(sys):
    tree(sys)
    led = sys / 'class' / 'leds' / 'blue:status'
    led.mkdir()
    (led / 'brightness').write_text('1\n')


def which_light(board, drive, tree=tree):
    """A run of it on a board of this name. What is signed differs from the
    tree's file in two paths: where the model is read, and where the blue LED
    is looked for"""
    head_, body = (WHICH / 'head').read_text(), (WHICH / 'test.sh').read_text()
    assert body.count(MODEL_PATH) == 1 and body.count(BLUE_PATH) == 1
    top = Path(tempfile.mkdtemp(dir=TMP))
    (top / 'model').write_bytes(board.encode() + b'\0')
    body = body.replace(MODEL_PATH, str(top / 'model')).replace(BLUE_PATH, str(top / 'sys' / BLUE_PATH[5:]))
    return Run(': ;;', drive, folder=top, tree=tree, board=board, change=lambda f: sign(f.parent, head_, body))


def high(run, n):
    """Whether line n's last word was high"""
    words = [w for w in run.writes() if w.startswith(f'class/gpio/gpio{n}/direction ')]
    return bool(words) and words[-1].endswith(' high')


@case
def which_light_test():
    ultra = 'R36S clone: R36 Ultra 2024'
    for blue, make in (('GPIO:0:0', tree), ('LED:blue:status', blue_led)):
        lit, dark = [], []
        led = blue.startswith('LED')

        def drive(run, s):
            if s['state'] == 'ask':
                if not lit:
                    w = run.writes()
                    dark.extend(x for x in (f'class/gpio/gpio{n}/direction low' for n in (64, 65, 66)) if x in w)
                    dark.append(f'class/leds/blue:status/brightness 0' in w if led else
                                'class/gpio/gpio0/direction low' in w)
                # What is lit while the question is up
                lit.append((s['step'], s['key'], run.light(), run.light('blue:status') if led else high(run, 0),
                            [n for n in (64, 65, 66) if high(run, n)]))
            replies(run, s)
        replies = answers(0, 'again', 1, 2, 3, 4)
        r = which_light(ultra, drive, make).finish()
        on, off = ('1', '0') if led else (True, False)
        yield from ended(f'which light: the R36 Ultra, the blue one {blue}', r, 'done', 0)
        yield from expect('five lights, the second asked again', [(x[0], x[1]) for x in lit],
                          [('1 5', 'light-1'), ('2 5', 'light-2'), ('2 5', 'light-2'), ('3 5', 'light-3'),
                           ('4 5', 'light-4'), ('5 5', 'light-5')])
        yield from expect('dark before the first question', len(dark) == 4 and dark[-1], True)
        yield from expect('one lit at each question, and only that one', [x[2:] for x in lit],
                          [('1', off, []), ('0', on, []), ('0', on, []), ('0', off, [66]), ('0', off, [65]),
                           ('0', off, [64])])
        asked = [s for s in r.seen if s['state'] == 'ask']
        yield from expect('the answers to choose from', asked[0]['answers'],
                          ['Red', 'Blue', 'Green', 'Another Color', 'Nothing', 'Not Sure'])
        yield from expect('five answers', r.read('answers').splitlines(),
                          ['light-1\tRed', 'light-2\tBlue', 'light-3\tGreen', 'light-4\tAnother Color',
                           'light-5\tNothing'])
        log = r.read('log')
        yield from expect('the log says which light each was', [f'light-{i} is {n}\n' in log for i, n in enumerate(
            ('LED:red:status', blue, 'GPIO:2:2', 'GPIO:2:1', 'GPIO:2:0'), 1)], [True] * 5)
        yield from expect('all let go', (r.light(), r.light('blue:status') if led else '1', r.read('held'), r.restart(),
                                         sorted(p.name for p in (r.sys / 'class' / 'gpio').glob('gpio[0-9]*'))),
                          ('3', '1', None, False, []))
    keys = subprocess.run([MODEL, 'keys', r.file, r.sum], capture_output=True, text=True, timeout=HANG).stdout.split()
    yield from expect('the launcher reads all five questions in the script', keys,
                      [f'light-{i}' for i in range(1, 6)])

    r = which_light('R36S clone: K36 Panel 1', answers(0, 1)).finish()
    yield from ended('which light: another of its boards', r, 'done', 0)
    yield from expect('has two lights', (r.read('answers'), [w for w in r.writes() if 'export' in w]),
                      ('light-1\tRed\nlight-2\tBlue\n', ['class/gpio/export 0', 'class/gpio/unexport 0']))

    def busy(sys):
        tree(sys)
        (sys / 'class' / 'gpio' / 'gpio66').mkdir()
    r = which_light(ultra, answers(0, 1, 3, 4), busy).finish()
    yield from ended('which light: a line that is not free', r, 'done', 0)
    yield from expect('is noted and passed over', (r.read('answers').split()[0:6:2], 'light-3, GPIO:2:2: not free' in r.read('log')),
                      (['light-1', 'light-2', 'light-4'], True))

    # The red light refuses to go off once it has been asked about
    def stays(run, s):
        if s['state'] == 'ask':
            (run.sys / 'refuse').write_text(f'{LED_FILE} 0\n')
            run.say(f'answer {s["seq"]} 0')
    r = which_light(ultra, stays).finish()
    yield from ended('which light: a light that does not go off', r, 'failed', 12)
    yield from expect('is noted, and no more is asked',
                      (len([x for x in r.seen if x['state'] == 'ask']),
                       'light-1, LED:red:status: still lit, so the answers after it do not count' in r.read('log')),
                      (1, True))

    r = which_light('R36S', answers()).finish()
    yield from expect('which light: the genuine R36S is another handheld', (r.end['state'], r.writes()),
                      ('refused', []))


def head(r, item='220', name='Which Light Is Which'):
    """What the journal says of r's test, before its steps and answers"""
    return f'file {r.file}\nid 220-lights-1\nitem {item}\nname {name}\n'


@case
def journal():
    r = Run("""test) j="$top/state/tests/running"; cat "$j" > "$top/j1"
	step 1 2 "One"; cat "$j" > "$top/j2"
	ask color "Which?" Red Blue; ask shape "And?" Round; cat "$j" > "$top/j3"
	ask color "Again?" Red Blue; step 2 2 "Two"; cat "$j" > "$top/j4"; ls "$top/state/tests" > "$top/files" ;;
undo) echo undo >> "$out"; cat "$top/state/tests/running" > "$top/j5" ;;""", answers(0, 1, 2)).finish()
    yield from ended('a run with a journal', r, 'done', 0)
    was = [(r.top / f'j{i}').read_text() for i in range(1, 6)]
    first = 'answer color\tRed\nanswer shape\tNot Sure\n'
    yield from expect('it is on the card before the script\'s first line', was[0], head(r))
    yield from expect('with the step', was[1], head(r) + 'step 1 2\n')
    yield from expect('with each answer once given', was[2], head(r) + 'step 1 2\n' + first)
    yield from expect('the last step, a later answer after the first', was[3], head(r) + 'step 2 2\n' + first + 'answer color\tNot Sure\n')
    yield from expect('and it is there in the undo', was[4], was[3])
    yield from expect('nothing else is beside it', (r.top / 'files').read_text(), 'running\n')
    yield from expect('after the end it stays, with how it ended', r.journal(), was[3] + 'ended done\n')
    for state, code, test, how in (('stopped', 10, 'ask color "Which?" Red', dict(drive=answers('stop'))),
                                   ('timeout', 11, 'sleep 40', dict(limit='1')), ('failed', 12, 'exit 1', {})):
        r = Run(f'test) cp "$top/state/tests/running" "$top/j1"; {test} ;;\n' + UNDO, **how).finish()
        yield from ended(f'a journal and {state}', r, state, code)
        yield from expect(f'{state}: it was there, and says so', ((r.top / 'j1').read_text(), r.journal()),
                          (head(r), head(r) + f'ended {state}\n'))
        yield from expect(f'{state}: with the undo well done, no restart is asked for', r.restart(), False)


@case
def journal_stays():
    def term(run, s):
        if s['state'] == 'ask' and s['key'] == 'color':
            run.say(f'answer {s["seq"]} 0')
        elif s['state'] == 'ask':
            run.p.send_signal(signal.SIGTERM)
    r = Run('test) step 3 5 "Three"; ask color "Which?" Red; ask shape "And?" Round ;;\n' + UNDO, term).finish()
    yield from ended('the launcher gone, in a question', r, 'stopped', 10)
    yield from undone('the launcher gone', r)
    left = head(r) + 'step 3 5\nanswer color\tRed\nended stopped\n'
    yield from expect('the journal stays, with the answers', r.journal(), left)
    bad = Run('test) : ;;\n' + UNDO, folder=r.top, key='other').finish()
    yield from ended('a refused file after it', bad, 'refused', 13)
    yield from expect('does not lose it', bad.journal(), left)
    good = Run('test) cat "$top/state/tests/running" > "$top/j1" ;;\n' + UNDO, folder=r.top, name='Another').finish()
    yield from ended('the next test', good, 'done', 0)
    yield from expect('has its own in its place, and then its end', ((r.top / 'j1').read_text(), good.journal()),
                      (head(r, name='Another'), head(r, name='Another') + 'ended done\n'))

    def in_undo(run, s):
        if s['state'] == 'undo':
            with open(run.top / 'go', 'w') as f:
                run.p.send_signal(signal.SIGTERM)
                f.write('go\n')
    top = Path(tempfile.mkdtemp(dir=TMP))
    os.mkfifo(top / 'go')
    r = Run('test) : ;;\nundo) read -r x < "$top/go" ;;', in_undo, folder=top).finish()
    yield from expect('the launcher gone in the undo: the test was done', r.journal(), head(r) + 'ended done\n')


@case
def journal_fails():
    top = Path(tempfile.mkdtemp(dir=TMP))
    (top / 'state').mkdir()
    (top / 'state' / 'tests').write_text('a file\n')
    r = Run('test) echo ran >> "$out" ;;\n' + UNDO, folder=top).finish()
    yield from ended('a card that does not take the journal', r, 'refused', 13)
    yield from expect('nothing ran, and the error says it', (r.scratch, 'the journal on the card' in r.end.get('error', '')), ('', True))

    def lose(run, s):
        if s['state'] == 'ask':
            shutil.rmtree(run.state / 'tests')
            (run.state / 'tests').write_text('a file\n')
            run.say(f'answer {s["seq"]} 0')
    r = Run('test) ask color "Which?" Red; sleep 40 ;;\n' + UNDO, lose).finish()
    yield from ended('one that stops to take it', r, 'failed', 12)
    yield from expect('the error says it', 'the journal on the card' in r.end.get('error', ''), True)
    yield from undone('one that stops to take it', r)


@case
def undo_not_well():
    """What the launcher tells the player to restart for: a fact of the boot"""
    r = Run('test) : ;;\nundo) exit 3 ;;').finish()
    yield from ended('an undo that fails', r, 'failed', 12)
    yield from expect('a restart puts the rest back', r.restart(), True)
    yield from expect('and the journal is there', r.journal(), head(r) + 'ended failed\n')
    good = Run('test) : ;;\n' + UNDO, folder=r.top).finish()
    yield from ended('the next test', good, 'done', 0)
    yield from expect('does not take that back', good.restart(), True)
    bad = Run('test) : ;;\n' + UNDO, folder=r.top, key='other').finish()
    yield from expect('nor does a refused one', (bad.end['state'], bad.restart()), ('refused', True))
    r = Run('test) ask color "Which?" Red ;;\nundo) sleep 40 ;;', answers('stop'), program=SHORT_UNDO).finish()
    yield from ended('a stop whose undo does not end', r, 'stopped', 10)
    yield from expect('asks for one too', r.restart(), True)
    r = Run('test) exit 1 ;;\n' + UNDO).finish()
    yield from expect('a script that fails with its undo done does not', r.restart(), False)
    yield from expect('and no status has a restart line', 'restart' in r.end, False)


@case(KILLED)
def run_after_a_killed_one():
    """The launcher removes a status before a run: only the helper can say
    then that the one before was killed"""
    r = Run('test) ask color "Which?" Red ;;\n' + UNDO)
    r.until('ask')
    r.kill()
    two = Run('test) : ;;\n' + UNDO, folder=r.top).finish()
    yield from ended('the run after a killed one', two, 'done', 0)
    yield from expect('asks for a restart, as the killed one\'s undo never ran', two.restart(), True)
    three = Run('test) : ;;\n' + UNDO, folder=r.top).finish()
    yield from expect('and the one after it still does', (three.end['state'], three.restart()), ('done', True))
    r = Run('test) ask color "Which?" Red ;;\n' + UNDO)
    r.until('ask')
    r.kill()
    bad = Run('test) : ;;\n' + UNDO, folder=r.top, key='other').finish()
    yield from expect('a refused run finds a killed one too', (bad.end['state'], bad.restart()), ('refused', True))
    r = Run('test) : ;;\n' + UNDO).finish()
    two = Run('test) : ;;\n' + UNDO, folder=r.top).finish()
    yield from expect('a run after a good one asks for nothing', two.restart(), False)


def alive(pids):
    """Which of pids there are, one that has ended and is not waited for yet left out"""
    out = []
    for pid in pids:
        state = subprocess.run(['ps', '-o', 'stat=', '-p', str(pid)], capture_output=True, text=True).stdout.strip()
        if state and not state.startswith('Z'):
            out.append(pid)
    return out


# A program in a session of its own with a child, and one with no environment
# of the script's either; their numbers are in pids
AWAY = """setsid sh -c 'trap "" TERM; echo $$ >> "$1"; sleep 1000 & echo $! >> "$1"; wait' x "$top/pids" &
	env -i setsid sh -c 'echo $$ >> "$1"; exec sleep 1000' x "$top/pids" &
	until [ "$(wc -l < "$top/pids")" -ge $n ]; do sleep 0.05; done"""


@case(LINUX)
def left_the_group():
    cases = [('done', 0, ':', {}), ('failed', 12, 'exit 1', {}), ('timeout', 11, 'sleep 40', dict(limit='4')),
             ('stopped', 10, 'ask color "Which?" Red', dict(drive=answers('stop')))]
    for state, code, test, how in cases:
        top = Path(tempfile.mkdtemp(dir=TMP))
        (top / 'pids').touch()
        r = Run(f"""test) n=3; {AWAY}
	{test} ;;
undo) echo undo >> "$out"; for p in $(cat "$top/pids"); do kill -0 $p 2> "$top/none" && echo "$p lives" >> "$out"; done
	n=6; {AWAY} ;;""", folder=top, **how).finish()
        yield from ended(f'programs that left the group, {state}', r, state, code)
        yield from expect(f'{state}: the test\'s are gone before the undo, which ran once', r.scratch, 'undo\n')
        pids = [int(p) for p in (top / 'pids').read_text().split()]
        yield from expect(f'{state}: and none is left after it', (len(pids), alive(pids)), (6, []))


# Starts what follows as the launcher does: SIGTERM to it when this ends
LAUNCHER = """import ctypes, os, sys
pid = os.fork()
if not pid:
    ctypes.CDLL(None).prctl(1, 15, 0, 0, 0)
    os.execv(sys.argv[1], sys.argv[1:])
os.waitpid(pid, 0)
"""


@case(LINUX)
def launcher_killed():
    r = Run(f'test) line_on {LED}; line_on GPIO:2:1; step 2 5 "Two"; ask color "Which?" Red ;;\n' + UNDO, tree=tree,
            start=[sys.executable, '-c', LAUNCHER])
    r.until('ask')
    r.p.kill()
    r.p.wait()
    # The lock is the helper's until it has ended
    with open(r.dir / 'lock', 'r+') as f:
        fcntl.lockf(f, fcntl.LOCK_EX)
    yield from expect('the launcher killed in a question: a stop', r.look()['state'], 'stopped')
    yield from undone('the launcher killed', r)
    yield from expect('the lines are let go', (r.light(), r.writes()[-4:]), ('3', [*let_go(65), f'{LED_FILE} 3']))
    yield from expect('and the journal stays', r.journal(), head(r) + 'step 2 5\nended stopped\n')


@case(TRACE)
def helper_killed():
    """What it leaves goes on asking through the same socket's name"""
    top = Path(tempfile.mkdtemp(dir=TMP))
    (top / 'pids').touch()
    r = Run("""test) echo $$ >> "$top/pids"
	setsid sh -c 'trap "" TERM; echo $$ >> "$1"; while :; do ask old "Old?" Yes; step 1 1 Old; sleep 0.01; done' x "$top/pids" &
	until [ "$(wc -l < "$top/pids")" -ge 2 ]; do sleep 0.05; done
	ask first "First?" Red; ask old "Old?" Yes ;;
""" + UNDO, folder=top)
    r.until('ask')
    r.kill()
    pids = [int(p) for p in (top / 'pids').read_text().split()]
    two = Run('test) sleep 1; ask new "New?" Red; sleep 1; ask new "New?" Blue ;;\n' + UNDO, answers(0, 0), folder=top).finish()
    yield from ended('the run after a helper that was killed', two, 'done', 0)
    yield from expect('both of the old one\'s programs are gone', (len(pids), alive(pids)), (2, []))
    yield from expect('nothing of it is in the status',
                      {(s.get('key'), s.get('words')) for s in two.seen if s['state'] in ('step', 'ask')}, {('new', 'New?')})
    yield from expect('or in the answers', two.read('answers'), 'new\tRed\nnew\tBlue\n')


@case(TRACE)
def leftover_stays():
    # Another program traces it, so its end is not the helper's to wait for
    top = Path(tempfile.mkdtemp(dir=TMP))
    r = Run("""test) setsid sleep 1000 & echo $! > "$top/pid"; ask first "First?" Red ;;\n""" + UNDO, folder=top)
    r.until('ask')
    r.kill()
    pid = int((top / 'pid').read_text())
    libc = ctypes.CDLL(None, use_errno=True)
    libc.ptrace.argtypes = [ctypes.c_long, ctypes.c_long, ctypes.c_void_p, ctypes.c_void_p]
    yield from expect('(a leftover is traced)', libc.ptrace(0x4206, pid, None, None), 0)
    two = Run('test) echo ran >> "$out" ;;\n' + UNDO, folder=top).finish()
    # The run did that; else this would wait without end
    os.kill(pid, signal.SIGKILL)
    os.waitpid(pid, 0x40000000)
    yield from ended('a leftover that cannot be waited for', two, 'refused', 13)
    yield from expect('nothing ran, and the error says it',
                      (two.scratch, 'a program of the last test' in two.end.get('error', '')), ('', True))


def held_by_a_killed_run(trigger):
    r = Run(f'test) line_on GPIO:2:1; line_on {LED}; ask color "Which?" Red || exit 3 ;;\n' + UNDO, tree=trigger)
    r.until('ask')
    r.kill()
    return r


@case(KILLED)
def lines_of_a_killed_helper():
    for what, how, name, last in (('', tree, '', [f'{LED_FILE} 3']),
                                  (' with a trigger', triggered(TRIGGERS), 'mmc0', [f'{LED_FILE} 3', f'{TRIGGER_FILE} mmc0'])):
        r = held_by_a_killed_run(how)
        yield from expect(f'a helper killed with lines held{what}: they are noted', r.read('held'),
                          f'GPIO:2:1\t65\n{LED}\t3\t{name}\n')
        n = len(r.writes())
        two = Run(f'test) {NOW}; [ -e "$top/sys/class/gpio/gpio65" ]; echo $? >> "$out" ;;\n' + UNDO, folder=r.top).finish()
        yield from ended(f'the run after it{what}', two, 'done', 0)
        yield from expect(f'has them as they were before{what}', two.scratch.split(), ['3', '1', 'undo'])
        yield from expect(f'let go the last first{what}', two.writes()[n:], [*last, *let_go(65)])
        yield from expect(f'and they are noted no more{what}', two.read('held'), None)
    # Refused after it: they are let go all the same
    r = held_by_a_killed_run(tree)
    two = Run('test) : ;;\n' + UNDO, folder=r.top, key='other').finish()
    yield from ended('a refused run after a killed one', two, 'refused', 13)
    yield from expect('lets them go too', (two.light(), two.writes()[-3:], two.read('held')), ('3', let_go(65), None))
    # One that cannot be let go: tried once by each run, and only a test that
    # wants it is told no
    want = f'test) line_on {LED}; echo "led $?" >> "$out"; line_on GPIO:2:1; echo "line $?" >> "$out" ;;\n' + UNDO

    def after(what, r, killed):
        n = len(r.writes())
        yield from expect(f'{what}: it is noted still', LED in (r.read('held') or ''), True)
        r.out.unlink(missing_ok=True)
        two = Run(want, folder=r.top).finish()
        yield from ended(f'{what}: the next run goes on', two, 'done', 0)
        yield from expect(f'{what}: only that line is refused', two.scratch, 'led 4\nline 0\nundo\n')
        yield from expect(f'{what}: the log says it', f'{LED}: ' in two.read('log'), True)
        yield from expect(f'{what}: tried once, the others let go', two.writes()[n:],
                          [*(let_go(65) if killed else []), *taken(65, 'high'), *let_go(65)])
        yield from expect(f'{what}: and it alone is noted', two.read('held'), f'{LED}\t3\t\n')
        (r.sys / 'refuse').unlink()
        n = len(r.writes())
        three = Run('test) : ;;\n' + UNDO, folder=r.top).finish()
        yield from ended(f'{what}: the run after that', three, 'done', 0)
        yield from expect(f'{what}: lets it go', (three.writes()[n:], three.light(), three.read('held')),
                          ([f'{LED_FILE} 3'], '3', None))
    r = held_by_a_killed_run(tree)
    (r.sys / 'refuse').write_text(f'{LED_FILE} 3\n')
    yield from after('a killed run\'s light that stays on', r, True)
    r = Run(f'test) line_on GPIO:2:1; line_on {LED} ;;\n' + UNDO, tree=refusing(tree, f'{LED_FILE} 3')).finish()
    yield from ended('a light that stays on at a normal end', r, 'failed', 12)
    yield from after('a light that stays on at a normal end', r, False)
    r = Run(f'test) line_on {LED} ;;\n' + UNDO, tree=refusing(tree, f'{LED_FILE} 1', f'{TRIGGER_FILE} mmc0')).finish()
    yield from expect('a light that was not changed is not noted', r.read('held'), None)
    r = Run(f'test) line_on {LED} ;;\n' + UNDO,
            tree=refusing(triggered(TRIGGERS), f'{LED_FILE} 1', f'{TRIGGER_FILE} mmc0')).finish()
    yield from expect('one whose trigger is not back after a refused first write is', r.read('held'), f'{LED}\t3\tmmc0\n')

@case
def held_file():
    r = Run(f"""test) line_on {LED}; cat "$top/run/held" > "$top/h1"; line_off GPIO:2:1; line_on GPIO:9:9
	cat "$top/run/held" > "$top/h2"; lines_release; [ -e "$top/run/held" ]; echo $? >> "$out" ;;
""" + UNDO, tree=tree).finish()
    yield from ended('the note of what is held', r, 'done', 0)
    yield from expect('has each line, and goes with them', ((r.top / 'h1').read_text(), (r.top / 'h2').read_text(), r.scratch),
                      (f'{LED}\t3\t\n', f'{LED}\t3\t\nGPIO:2:1\t65\n', '1\nundo\n'))

    def first(run_dir, text):
        run_dir.mkdir(mode=0o700)
        (run_dir / 'held').write_text(text)
    bad = ['LED:../x\t7\t', 'LED:..\t7\t', f'{LED}\t7 7\t', f'{LED}\t\t', f'{LED}\t7', f'{LED}\t7\ta b', f'{LED}\t7\ta\tb',
           f'{LED}\t7\t{"t" * 70}', 'GPIO:2:1\t66', 'GPIO:2:1\t065', 'GPIO:2:1', 'GPIO:9:1\t65', '65', '', 'x' * 9000]
    for what, text, writes in (('lines that are none of the helper\'s', '\n'.join(bad) + '\n', []),
                               ('a line not taken yet', 'GPIO:2:2\t66\n', []),
                               ('a good one after them', '\n'.join(bad) + f'\n{LED}\t5\t\n', [f'{LED_FILE} 5'])):
        top = Path(tempfile.mkdtemp(dir=TMP))
        first(top / 'run', text)

        def make(sys):
            tree(sys)
            (sys / 'class' / 'x').mkdir()
            (sys / 'class' / 'x' / 'brightness').write_text('1\n')
            (sys / 'class' / 'leds' / 'brightness').write_text('1\n')
            (sys / 'class' / 'gpio' / 'gpio65').mkdir()
            (sys / 'class' / 'gpio' / 'gpio65' / 'direction').write_text('out\n')
        r = Run('test) : ;;\n' + UNDO, folder=top, tree=make).finish()
        yield from ended(f'a held file with {what}', r, 'done', 0)
        yield from expect(f'{what}: only a good one is written', (r.writes(), r.read('held')), (writes, None))


@case
def shipped_build():
    """What a handheld gets has none of the check's own ways"""
    folder = Path(tempfile.mkdtemp(dir=TMP))
    cc = os.environ.get('CC', 'cc').split()
    flags = subprocess.run(['pkg-config', '--cflags', 'libcrypto'], capture_output=True, text=True).stdout.split()
    built = b''
    for f in sorted((ROOT / 'boardtest').glob('*.c')):
        o = folder / (f.stem + '.o')
        subprocess.run([*cc, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-O2', '-D_GNU_SOURCE', *flags, '-c', f, '-o', o], check=True)
        built += o.read_bytes()
    yield from expect('a build for a handheld has no way past the protection',
                      [w for w in (b'ZT_NO_JAIL', b'ZT_SYS') if w in built], [])
    yield from expect('(and the check\'s own has it)', b'ZT_NO_JAIL' in PROGRAM.read_bytes(), True)


def left_check(*args):
    """tools/board-test-left-check.c's lines"""
    folder = Path(tempfile.mkdtemp(dir=TMP))
    program = folder / 'left'
    subprocess.run([*os.environ.get('CC', 'cc').split(), '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-O1', '-D_GNU_SOURCE',
                    '-pthread', '-o', program, ROOT / 'tools' / 'board-test-left-check.c'], check=True)
    for a in args:
        p = subprocess.run([program, *a, *([folder] if a == ['journal'] else [])], capture_output=True, text=True, timeout=HANG)
        lines = p.stdout.splitlines()
        yield p.returncode in (0, 1) and bool(lines), f'({a[0]}: it ran)', f'{p.returncode} {p.stderr}'
        for line in lines:
            verdict, what = line.split(' ', 1)
            yield verdict == 'ok', what, ''


@case
def journal_not_flushed():
    yield from left_check(['journal'])


@case(TRACE)
def sweep():
    # Enough that one look at each process misses some almost surely
    yield from left_check(['again', '200'], ['loop', '300'], ['thread'], ['born'], ['reused'])


def mount(*args):
    subprocess.run(['mount', *map(str, args)], check=True)


def mounts(file='/proc/self/mountinfo'):
    """Mount point: its type and options, the one on top for each"""
    out = {}
    for line in Path(file).read_text().splitlines():
        left, right = line.split(' - ')
        f = left.split()
        out[f[4].replace('\\040', ' ')] = (right.split()[0], set(f[5].split(',')))
    return out


def a_card(folder, options):
    folder.mkdir()
    mount('-t', 'tmpfs', '-o', options, 'none', folder)
    return folder


DEBUGFS = '/sys/kernel/debug'


@case(MOUNTS)
def read_only_card():
    top = Path(tempfile.mkdtemp(dir=TMP))
    one, two = a_card(top / 'one', 'nodev,nosuid,noatime'), a_card(top / 'two', 'noexec')
    # What is mounted under a card, one of them under another mount, and a
    # folder of the card that is mounted elsewhere too
    (one / 'a game' / 'deep').mkdir(parents=True)
    a_card(one / 'a game' / 'data', 'nodev')
    a_card(one / 'a game' / 'deep' / 'under', 'nodev')
    mount('-t', 'tmpfs', 'none', one / 'a game' / 'deep')
    (one / 'saves').mkdir()
    (top / 'home').mkdir()
    mount('--bind', one / 'saves', top / 'home')
    (one / 'state').mkdir()
    places = [one, one / 'a game', one / 'a game' / 'data', one / 'a game' / 'deep', two, top / 'home']
    (top / 'places').write_text(''.join(f'{p}\n' for p in places))
    write = """while IFS= read -r p; do
		(echo script > "$p/w") 2>> "$top/said" && echo "wrote in $p" >> "$out"; done < "$top/places"; cat /proc/self/mountinfo > "$top/$1"
	echo ram > "$top/ram" """
    seen = {}

    def outside():
        """Every mount but the other cases', which come and go meanwhile"""
        return {p: m for p, m in mounts().items() if p.startswith(f'{top}/') or not p.startswith(f'{TMP}/')}

    def drive(run, s):
        if s['state'] == 'ask':
            for p in places:
                (p / 'w').write_text('outside')
            seen.update(helper=mounts(f'/proc/{run.p.pid}/mountinfo'), journal=run.journal(), outside=outside())
            run.say(f'answer {s["seq"]} 0')

    for what in ('', ', with debugfs in the image'):
        if what:
            mount('-t', 'debugfs', 'none', DEBUGFS)
        before = outside()
        for f in (top / 'said', top / 'out'):
            f.unlink(missing_ok=True)
        r = Run(f'test) {write}\n	ask color "Which?" Red ;;\nundo) echo undo >> "$out"; {write} ;;', drive, folder=top,
                cards=[one, two], state=one / 'state').finish()
        yield from ended(f'a script and two cards{what}', r, 'done', 0)
        yield from expect(f'no write to a card, from the test or the undo{what}', r.scratch, 'undo\n')
        said = (top / 'said').read_text().splitlines()
        yield from expect(f'each fails as read-only{what}', (len(said), all('Read-only file system' in x for x in said)),
                          (2 * len(places), True))
        yield from expect(f'outside, each took one meanwhile{what}', [(p / 'w').read_text() for p in places], ['outside'] * len(places))
        yield from expect(f'and the helper wrote its journal{what}', seen['journal'], head(r))
        for part in ('test', 'undo'):
            now = mounts(top / part)
            yield from expect(f'{part}: each mount keeps its other options{what}',
                              [now[str(p)][1] for p in places if str(p) in before],
                              [before[str(p)][1] - {'rw'} | {'ro'} for p in places if str(p) in before])
            yield from expect(f'{part}: no debugfs in there{what}', [p for p, m in now.items() if m[0] == 'debugfs'], [])
        fs, options = seen['helper'].get(DEBUGFS, ('none', set()))
        yield from expect(f'the helper has it, read-only{what}', (fs, 'ro' in options), ('debugfs', True))
        yield from expect(f'and nothing has changed outside{what}', (seen['outside'], outside()), (before, before))
    subprocess.run(['umount', DEBUGFS], check=True)


@case(MOUNTS)
def not_a_card():
    top = Path(tempfile.mkdtemp(dir=TMP))
    card = a_card(top / 'one', 'nodev')
    (card / 'folder').mkdir()
    (card / 'state' / 'tests').mkdir(parents=True)
    (card / 'state' / 'tests' / 'running').write_text('file earlier\n')
    for what, other in (('a folder of a card', card / 'folder'), ('no folder', top / 'none')):
        r = Run('test) echo ran >> "$out" ;;\n' + UNDO, folder=top, cards=[card, other], state=card / 'state').finish()
        yield from ended(f'{what} as the card', r, 'refused', 13)
        yield from expect(f'{what}: the error says it', str(other) in r.end.get('error', ''), True)
        yield from expect(f'{what}: nothing ran, the earlier journal stays', (r.scratch, r.journal()), ('', 'file earlier\n'))


@case(MOUNTS)
def killed_with_cards():
    top = Path(tempfile.mkdtemp(dir=TMP))
    card = a_card(top / 'one', 'nodev')
    r = Run('test) setsid sleep 1000 & echo $! > "$top/pid"; ask color "Which?" Red ;;\n' + UNDO, folder=top, cards=[card],
            state=card)
    r.until('ask')
    r.kill()
    pid = int((top / 'pid').read_text())
    yield from expect('a helper killed outright leaves the journal', r.journal(), head(r))
    two = Run('test) : ;;\n' + UNDO, folder=top, cards=[card], state=card).finish()
    yield from ended('the run after it, with a card', two, 'done', 0)
    yield from expect('and nothing of the killed one', (alive([pid]), two.journal()), ([], head(two) + 'ended done\n'))


def can_trace():
    """Whether this user may trace a process that is not its child"""
    f = Path('/proc/sys/kernel/yama/ptrace_scope')
    return os.geteuid() == 0 or not f.exists() or f.read_text().strip() == '0'


def as_root():
    """The command that runs this file's cases for root in mounts of their
    own; None and why when there is none"""
    if not sys.platform.startswith('linux'):
        return None, 'mount namespaces are Linux\'s'
    sudo = [] if os.geteuid() == 0 else ['sudo', '-n']
    if sudo and (not shutil.which('sudo') or subprocess.run(['sudo', '-n', 'true'], capture_output=True).returncode):
        return None, 'not root, and no sudo -n'
    unshare = [*sudo, 'unshare', '--mount', '--propagation', 'private']
    if subprocess.run([*unshare, 'mount', '-t', 'tmpfs', 'none', '/mnt'], capture_output=True).returncode:
        return None, 'no right to mount'
    return [*unshare, sys.executable, __file__], ''


def main(where):
    fails = 0
    cases = [f for f, w in CASES if w in where]

    def one(f):
        got = []
        try:
            for x in f():
                got.append(x)
        except Exception as e:  # said as a failure of its case, below
            got.append((False, f.__name__, f'{type(e).__name__}: {e}'))
        return got
    with ThreadPoolExecutor(len(cases)) as pool:
        for got in pool.map(one, cases):
            for good, what, why in got:
                print(f'  ok   {what}' if good else f'  FAIL {what}: {why}')
                fails += not good
    if fails:
        print(f'check-board-test: {fails} failed')
    return 1 if fails else 0


if __name__ == '__main__':
    if not have_openssl():
        print('check-board-test: running a test skipped (needs OpenSSL 3)')
        sys.exit(0)
    linux = sys.platform.startswith('linux')
    here, root = set(sys.argv[1:]), set()
    if not here:
        here, root = {ANYWHERE, LINUX, KILLED, TRACE} if linux else {ANYWHERE, KILLED}, {MOUNTS}
        if linux and not can_trace():
            root |= {KILLED, TRACE}
            here -= root
    # Short: a Unix socket's path has 104 bytes at most on macOS
    TMP = Path(tempfile.mkdtemp(prefix='zt', dir='/tmp')).resolve()
    try:
        new_key('keys')
        new_key('other')
        status = main(here)
    finally:
        if MOUNTS in here:
            # The one on top takes what is under it along
            while left := sorted(p for p in mounts() if p.startswith(f'{TMP}/')):
                subprocess.run(['umount', '-l', left[0]], check=True)
        shutil.rmtree(TMP)
    if root:
        command, why = as_root()
        if command:
            status |= subprocess.run([*command, *sorted(root)]).returncode
        else:
            print(f'  skipped: a script and the mounts of a real card: {why}')
    sys.exit(status)
