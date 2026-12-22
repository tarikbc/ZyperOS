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

Needs OpenSSL 3 or newer, as signing does; skips without."""
from concurrent.futures import ThreadPoolExecutor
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


def signed(folder, script, key='keys', **header):
    """A signed test file in folder, its header's lines changed by header"""
    lines = dict(kind='test', item='220', id='220-lights-1', name='Which Light Is Which',
                 says='It asks what you see.', handheld='r36s', board='R36S clone',
                 version='1.1.3 1.2.0', ends='2027-01-20', limit='50')
    lines.update(header)
    body = script.encode()
    text = 'zyperos-script 1\n' + ''.join(f'{k} {v}\n' for k, v in lines.items())
    text += f'script {hashlib.sha256(body).hexdigest()} {len(body)}\n'
    text += f'end {text.count(chr(10))}\n'
    (folder / 'list').write_text(text)
    subprocess.run(['sh', KEY_TOOL, 'sign', folder / 'list', folder / 'signed', TMP / (key + '.pem')], check=True,
                   stdout=subprocess.DEVNULL, env=dict(os.environ, ZYPEROS_UPDATE_KEYS=str(TMP / key)))
    out = folder / 'a.zytest'
    out.write_bytes((folder / 'signed').read_bytes() + body)
    return out


class Run:
    """One run of the helper. drive(run, status) is called on each new status
    and may call say()"""

    def __init__(self, script, drive=None, program=PROGRAM, version='1.1.3', change=None, folder=None, pass_fds=(), start=(), tree=None, **header):
        self.top = Path(folder or tempfile.mkdtemp(dir=TMP))
        self.dir, self.out = self.top / 'run', self.top / 'out'
        card = self.top / 'card'
        card.mkdir(exist_ok=True)
        script = f'#!/bin/sh\nout={self.out}\ntop={self.top}\ncase $1 in\n{script}\nesac\n'
        self.file = signed(self.top, script, **header)
        if change:
            change(self.file)
        self.script = script
        self.sys = self.top / 'sys'
        if tree:
            tree(self.sys)
        self.args = [program, 'run', self.file, '--keys', TMP / 'keys', '--run', self.dir, '--handheld', 'r36s',
                     '--board', 'R36S clone: R36 Ultra', '--version', version, '--today', '20261222',
                     '--state', self.top / 'state', '--card', card]
        self.drive = drive
        self.seen = []
        self.at = time.monotonic()
        self.p = subprocess.Popen([*start, *self.args], pass_fds=pass_fds, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                  stderr=subprocess.PIPE, env=dict(os.environ, FROM_LAUNCHER='yes', ZT_SYS=str(self.sys)))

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

    def writes(self):
        """What the helper wrote under /sys, in its order, the LED's
        each-second rewrites with it"""
        f = self.sys / 'writes'
        return f.read_text().splitlines() if f.exists() else []

    def light(self, name='red:status'):
        return (self.sys / 'class' / 'leds' / name / 'brightness').read_text().strip()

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


def case(f):
    CASES.append(f)
    return f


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
        ('a file far too long', dict(change=lambda f: f.write_bytes(f.read_bytes() + bytes(400 << 10))), 'too long'),
        ('no file', dict(change=lambda f: f.unlink()), 'No such file'),
        ('a folder', dict(change=lambda f: (f.unlink(), f.mkdir())), 'not a file'),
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
    yield from expect('and nothing more is written to it', r.writes(),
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
    r = Run(f'''test) line_on {LED}; line_off {LED}; echo 7 > "$top/sys/{LED_FILE}"; sleep 2; {NOW} ;;
''' + UNDO, tree=tree).finish()
    yield from expect('one that is off is not', r.scratch.split(), ['7', 'undo'])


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
        yield from expect(f'{what}: only the brightness is written', (r.scratch, r.writes()),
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
    # The LED is let go first, the line after it
    r = Run(f'''test) line_on GPIO:2:1; line_on {LED}; f="$top/sys/{TRIGGER_FILE}"; rm "$f"; mkdir "$f" ;;
''' + UNDO, tree=triggered(TRIGGERS)).finish()
    yield from ended('a trigger that cannot be put back', r, 'done', 0)
    yield from expect('the brightness is back and the other line is let go', (r.light(), r.writes()[-3:]),
                      ('3', let_go(65)))
    yield from expect('and the log says it', f'{LED}: its trigger was not put back' in r.read('log'), True)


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


def main():
    fails = 0

    def one(f):
        got = []
        try:
            for x in f():
                got.append(x)
        except Exception as e:  # said as a failure of its case, below
            got.append((False, f.__name__, f'{type(e).__name__}: {e}'))
        return got
    with ThreadPoolExecutor(len(CASES)) as pool:
        for got in pool.map(one, CASES):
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
    # Short: a Unix socket's path has 104 bytes at most on macOS
    TMP = Path(tempfile.mkdtemp(prefix='zt', dir='/tmp')).resolve()
    try:
        new_key('keys')
        new_key('other')
        status = main()
    finally:
        shutil.rmtree(TMP)
    sys.exit(status)
