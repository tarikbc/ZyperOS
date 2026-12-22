#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-board-test-walk: MENU > Help > Tests and Fixes in the real launcher,
a signed test run by the real helper (DESIGN.md 11.88).

The launcher (build-native/zyperos) in desk mode's dummy window as the R36S,
on the README's demonstration card, with build-native/zyperos-tests beside it
as on the card; the tests signed with a key made for the run and thrown away.
What a test's script did is in a file of the walk's own. Every wait is for an
event, never a time (tools/deskwalk.py).

    python3 tools/board-test-walk-check.py      (make check-board-test-walk)
"""
import hashlib
import importlib.machinery
import importlib.util
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

BINARY = ROOT / 'build-native/zyperos'
HELPER = ROOT / 'build-native/zyperos-tests'
KEY_TOOL = ROOT / 'tools/update-key.sh'
PAGE, NAME = 'Tests and Fixes', 'Which Light Is Which'
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    m = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(m)
    return m


def have_openssl():
    try:
        v = subprocess.run([os.environ.get('OPENSSL', 'openssl'), 'version'], capture_output=True, text=True).stdout
        lib = subprocess.run(['pkg-config', '--atleast-version=3.0', 'libcrypto']).returncode == 0
    except FileNotFoundError:
        return False
    m = re.match(r'OpenSSL (\d+)', v)
    return lib and m and int(m.group(1)) >= 3


def sign(tmp, out, script, version, **header):
    """A test signed with the walk's key, at out"""
    lines = dict(kind='test', item='220', id='220-lights-1', name=NAME,
                 says='It turns 2 lights on, one at a time, and asks what you see.', handheld='r36s',
                 version=f'{version} {version}', ends='2099-01-20', limit='50')
    lines.update(header)
    body = script.encode()
    text = 'zyperos-script 1\n' + ''.join(f'{k} {v}\n' for k, v in lines.items())
    text += f'script {hashlib.sha256(body).hexdigest()} {len(body)}\n'
    text += f'end {text.count(chr(10))}\n'
    (tmp / 'list').write_text(text)
    subprocess.run(['sh', KEY_TOOL, 'sign', tmp / 'list', tmp / 'signed', tmp / 'key.pem'], check=True,
                   stdout=subprocess.DEVNULL, env=dict(os.environ, ZYPEROS_UPDATE_KEYS=str(tmp / 'keys')))
    out.write_bytes((tmp / 'signed').read_bytes() + body)


def children(pid, *like):
    return subprocess.run(['pgrep', '-P', str(pid), *like], capture_output=True, text=True).stdout.split()


def main():
    if not have_openssl():
        print('check-board-test-walk: skipped (needs OpenSSL 3)')
        return 0
    for f in (BINARY, HELPER):
        if not f.is_file():
            print(f'check-board-test-walk: {f} missing (make native build-native/zyperos-tests)')
            return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-bt-walk-'))
    card, run, did = tmp / 'card', tmp / 'run', tmp / 'did'
    log = card / 'userdata/logs/board-tests.log'
    starts = []

    def start(name):
        sock = Path(tempfile.gettempdir()) / f'zybt-{os.getpid()}-{name}.sock'
        sock.unlink(missing_ok=True)
        out = tmp / f'{name}.log'
        proc = subprocess.Popen([str(BINARY), '--device', 'r36s'], env=dict(env, ZYPEROS_DESK_SOCK=str(sock)),
                                stdout=open(out, 'w'), stderr=subprocess.STDOUT)
        w = dw.Walk(sock, proc, out)
        starts.append(w)
        return w

    def done():
        return did.read_text().split() if did.exists() else []

    def journal():
        return list((card / 'userdata/tests').glob('running')) if (card / 'userdata/tests').is_dir() else []

    def begin(w):
        """Start Test, from its page, to its first question"""
        did.unlink(missing_ok=True)
        return w.step('a', 'Which color is lit?', 'Red')

    try:
        subprocess.run(['sh', KEY_TOOL, 'new', tmp / 'key.pem'], check=True, stdout=subprocess.DEVNULL,
                       env=dict(os.environ, ZYPEROS_UPDATE_KEYS=str(tmp / 'keys')))
        rs.demo_card(card, None, {'artwork': {}})
        desk.card_sounds(card)
        (card / 'ZyperOS').mkdir(exist_ok=True)
        log.parent.mkdir(parents=True)     # as launch.sh makes it
        shutil.copy2(HELPER, card / 'ZyperOS/zyperos-tests')
        (tmp / 'flags').mkdir()
        env = desk.card_env(card, None)
        env.pop('ZYPEROS_HEADLESS', None)
        env.pop('ZYPEROS_DESK_VERSION', None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZT_NO_JAIL='1',
                   ZYPEROS_UPDATE_KEYS=str(tmp / 'keys'), ZYPEROS_TESTS_RUN=str(run), ZYPEROS_FLAG_DIR=str(tmp / 'flags'))
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        version = re.search(r'^VERSION *[:?]?= *(\S+)', (ROOT / 'Makefile').read_text(), re.M).group(1)
        script = f'''#!/bin/sh
did={did}
case $1 in
test)
	step 1 2 "Look at the light."
	echo step1 >> "$did"
	until ask light-1 "Which color is lit?" Red Blue; do echo again1 >> "$did"; done
	step 2 2 "Look at the light."
	echo step2 >> "$did"
	n=2
	until ask light-$n "Which color is lit?" Red Blue; do echo again2 >> "$did"; done ;;
undo) echo undo >> "$did" ;;
esac
'''
        tests = card / 'Tests'
        tests.mkdir()
        sign(tmp, tests / 'a.zytest', script, version)
        sign(tmp, tests / 'b.zytest', script, version, id='221-lights-1', item='221', handheld='brick',
             name='Brick Lights')

        print('the page, and a test\'s:')
        w = start('first')
        check(w.up('systems'), 'the home')
        ok = w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') not in ('', 'systems'))
        for _ in range(8):
            if not ok or w.at('Help'):
                break
            w.step('r1', None)
        check(ok and w.at('Help') and w.to('down', PAGE, 'Help'), 'MENU > Help, on Tests and Fixes')
        check(w.step('a', PAGE, NAME), 'A: the page, on the test that fits here')
        check(dw.until(lambda: {'Brick Lights', 'Other handheld'} <= set(w.drawn())), 'the Brick\'s says Other handheld')
        w.press('down')
        check(w.at(PAGE, NAME), 'and the cursor passes it')
        check(w.step('a', NAME, 'Start Test'), 'A: its page, on Start Test')
        check(w.to('down', 'Read the Script') and w.step('a', 'The Script'), 'Read the Script')
        check(w.step('b', NAME, 'Read the Script') and w.to('down', 'What It Sends') and
              w.step('a', 'What It Sends') and w.step('b', NAME, 'What It Sends'), 'What It Sends, and back')
        check(w.to('up', 'Start Test'), 'and up to Start Test')

        print('a whole run:')
        check(begin(w) and done() == ['step1'], 'Start Test: its first question')
        check(bool(journal()), 'its journal on the card')
        w.press('x')
        check(dw.until(lambda: done() == ['step1', 'again1']), 'X: the step again')
        check(dw.until(lambda: w.at('Which color is lit?', 'Red')), 'and its question')
        check(w.step('menu', 'Stop the Test'), 'MENU: asked to stop')
        check(w.step('a', 'Which color is lit?', 'Red') and 'undo' not in done(), 'Go On: the question again')
        check(w.step('down', None, 'Blue'), 'down to Blue')
        check(w.step('a', 'Which color is lit?', 'Red', lambda: 'step2' in done()), 'A: the next step\'s question')
        check(w.to('down', 'Not Sure') and w.step('a', 'Your Answers'), 'Not Sure: Your Answers')
        check(done()[-1] == 'undo', 'everything put back first')
        check(not log.exists(), 'nothing kept yet')
        check(w.step('a', 'Your Answers', None, lambda: 'Kept on the card.' in w.drawn()), 'A Keep: "Kept on the card."')
        text = log.read_text() if log.exists() else ''
        check('light-1' in text and 'Blue' in text and 'light-2' in text and 'Not Sure' in text,
              'the answers are in board-tests.log')
        check(not journal(), 'and the journal is gone')
        check(w.step('a', NAME, 'Start Test'), 'A Done: the test\'s page')

        print('B, Stop, and not kept:')
        was = log.read_text() if log.exists() else ''
        check(begin(w) and w.step('b', 'Stop the Test') and w.step('right', None) and w.step('a', 'Your Answers'),
              'B, Stop: Your Answers')
        check(done() == ['step1', 'undo'], 'put back')
        check(dw.until(lambda: 'Not run' in w.drawn()), 'a question not answered says Not run')
        w.press('menu')
        check(w.at('Your Answers'), 'MENU leaves nothing undecided')
        check(w.step('b', NAME, 'Start Test') and log.read_text() == was and not journal(), 'B: nothing kept')

        print('its helper killed:')
        check(begin(w) and w.step('a', 'Which color is lit?', 'Red', lambda: 'step2' in done()), 'one answer given')
        pids = children(w.proc.pid, '-f', 'zyperos-tests run')
        check(len(pids) == 1, f'one helper, the launcher\'s ({pids})')
        # Its script's shell with it, as on Linux (PR_SET_PDEATHSIG, boardtest/run.c)
        for p in [q for h in pids for q in (h, *children(h))]:
            os.kill(int(p), signal.SIGKILL)
        check(dw.until(lambda: w.at('The Test Stopped Early')), 'asked at once')
        check(w.step('b', NAME, 'Start Test') and bool(journal()), 'Not Now: its page, the journal kept')
        w.proc.kill()
        w.proc.wait()
        w = start('second')
        check(w.up('The Test Stopped Early'), 'the next start asks, on the shelf')
        check(w.step('a', 'Your Answers') and dw.until(lambda: not journal()) and log.read_text() != was,
              'Keep: kept, the journal gone')
        check(w.step('a', 'systems'), 'A Done: the home')

        print('POWER in a test:')
        ok = w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') not in ('', 'systems'))
        for _ in range(8):
            if not ok or w.at('Help'):
                break
            w.step('r1', None)
        check(ok and w.to('down', PAGE, 'Help') and w.step('a', PAGE, NAME) and w.step('a', NAME, 'Start Test') and
              begin(w), 'a test at its question')
        w.press('power')
        check(dw.until(lambda: w.proc.poll() is not None) and done() == ['step1', 'undo'],
              f'put back, and then off ({done()})')
    finally:
        for w in starts:
            if w.proc.poll() is None:
                w.proc.kill()
            w.proc.wait()
            w.sock.unlink(missing_ok=True)
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-board-test-walk: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a signed test run in the real launcher: its questions, Stop, POWER, a helper killed, and its answers')
    return 0


if __name__ == '__main__':
    sys.exit(main())
