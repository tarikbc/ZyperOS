#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-board-test-walk: MENU > Help > Tests and Fixes in the real launcher,
a signed test run by the real helper (DESIGN.md 11.93).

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
# The launcher with a short bound on how long POWER waits for a test's end
SHORT = ROOT / 'build-native/zyperos-shortoff'
HELPER = ROOT / 'build-native/zyperos-tests'
KEY_TOOL = ROOT / 'tools/update-key.sh'
PAGE, NAME = 'Tests and Fixes', 'Which Light Is Which'
EARLY, BACK, RESTART = 'The Test Stopped Early', 'All is back as it was.', 'Restart the handheld to put all back as it was.'
CHANGED = 'The test has changed on the card. Open it again.'
SIX = ['Red', 'Blue', 'Green', 'White', 'Another Color', 'Nothing']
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
    for f in (BINARY, SHORT, HELPER):
        if not f.is_file():
            print(f'check-board-test-walk: {f} missing (make native build-native/zyperos-shortoff build-native/zyperos-tests)')
            return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-bt-walk-'))
    card, run, did = tmp / 'card', tmp / 'run', tmp / 'did'
    log = card / 'userdata/logs/board-tests.log'
    starts = []

    def start(name, binary=BINARY, **more):
        sock = Path(tempfile.gettempdir()) / f'zybt-{os.getpid()}-{name}.sock'
        sock.unlink(missing_ok=True)
        out = tmp / f'{name}.log'
        proc = subprocess.Popen([str(binary), '--device', 'r36s'], env=dict(env, ZYPEROS_DESK_SOCK=str(sock), **more),
                                stdout=open(out, 'w'), stderr=subprocess.STDOUT)
        w = dw.Walk(sock, proc, out)
        starts.append(w)
        return w

    def done():
        return did.read_text().split() if did.exists() else []

    def journal():
        return list((card / 'userdata/tests').glob('running')) if (card / 'userdata/tests').is_dir() else []

    def begin(w, question='Which color is lit?'):
        """Start Test, from its page, to its first question"""
        did.unlink(missing_ok=True)
        return w.step('a', question, 'Red')

    def said(w, *words):
        """This launcher has said each of them, whole or over its lines (it
        says a string the first time it draws it)"""
        return dw.until(lambda: all(x in ' '.join(w.drawn()) for x in words))

    def takes(w):
        """A question that came by itself takes no key for its first moment
        (src/usbpower.h): Left until the cursor goes, and back to Keep"""
        return dw.until(lambda: w.press('left') and dw.until(lambda: w.at(None, "Don't Keep"), 0.3)) and \
            w.step('right', None, 'Keep')

    def page(w, name=NAME):
        """From the home to a test's page"""
        ok = w.step('menu', None) and dw.until(lambda: w.state().get('screen', '') not in ('', 'systems'))
        for _ in range(8):
            if not ok or w.at('Help'):
                break
            w.step('r1', None)
        ok = ok and w.at('Help') and w.to('down', PAGE, 'Help') and w.step('a', PAGE, NAME)
        return ok and w.to('down', name, PAGE) and w.step('a', name, 'Start Test')

    def helper(w):
        """The one that runs a test, and what it started"""
        pids = children(w.proc.pid, '-f', 'zyperos-tests run')
        check(len(pids) == 1, f'one helper, the launcher\'s ({pids})')
        return pids

    def kill_helper(w):
        # Its script's shell with it, as on Linux (PR_SET_PDEATHSIG, boardtest/run.c)
        for p in [q for h in helper(w) for q in (h, *children(h))]:
            os.kill(int(p), signal.SIGKILL)

    def crash(w):
        w.proc.kill()
        w.proc.wait()

    def off(w):
        w.press('power')
        return dw.until(lambda: w.proc.poll() is not None)

    def kept():
        return log.read_text() if log.exists() else ''

    charger = tmp / 'flags/zyperos_fake_charge'
    reboot, relaunch = tmp / 'flags/zyperos_reboot', tmp / 'flags/zyperos_restart'

    def from_charging(w):
        """POWER: the charging screen; POWER held there: the launcher ends"""
        reboot.unlink(missing_ok=True)
        relaunch.unlink(missing_ok=True)
        w.press('power')
        if not said(w, 'to start'):
            return False
        dw.ask(w.sock, 'press power')
        return dw.until(lambda: w.proc.poll() is not None)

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
        sign(tmp, tests / 'c.zytest', f'''#!/bin/sh
case $1 in test) until ask color "Which color?" {' '.join(f'"{c}"' for c in SIX)}; do :; done ;; esac
''', version, id='219-colors-1', item='219', name='Six Colors')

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
        check(w.step('up', PAGE, 'Six Colors') and w.step('down', PAGE, NAME), 'and the cursor passes it')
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
        kill_helper(w)
        check(dw.until(lambda: w.at(EARLY, 'Keep')), 'asked at once')
        check(said(w, 'stopped at step 2', RESTART), 'its undo did not run, and only a restart puts all back')
        was = kept()
        crash(w)
        w = start('second')
        check(w.up(EARLY, 'Keep') and said(w, RESTART), 'the launcher gone under it: the next start asks, the same')
        crash(w)
        shutil.rmtree(run)                 # a restart empties the RAM
        w = start('restarted')
        check(w.up(EARLY, 'Keep') and said(w, BACK), 'after a restart: all is back')
        check(takes(w) and w.step('left', EARLY, "Don't Keep"), 'the other answer: Don\'t Keep')
        check(w.step('a', 'systems', None, lambda: not journal()) and kept() == was, 'and it is given up for good')
        check(off(w), 'off')
        w = start('not asked again')
        check(w.up('systems'), 'the next start asks nothing')

        print('every answer in sight:')
        check(page(w, 'Six Colors') and begin(w, 'Which color?'), 'a question with six answers')
        seen = dw.until(lambda: {*SIX, 'Not Sure'} <= set(w.drawn()))
        check(seen, f'all six and Not Sure are drawn, the cursor on the first (not {sorted({*SIX} - set(w.drawn()))})')
        check(w.to('down', 'Not Sure') and w.step('a', 'Your Answers'), 'Not Sure: Your Answers')

        print('POWER on Your Answers:')
        was = kept()
        check(off(w) and kept() == was and bool(journal()), 'off, nothing kept, the journal there')
        w = start('done')
        check(w.up('Your Answers', 'Keep') and said(w, 'The test is done. Keep the answers?'), 'the next start asks for them')
        check(takes(w) and w.step('a', 'Your Answers', None, lambda: not journal()) and '219-colors-1' in kept()[len(was):] and
              'done' in kept()[len(was):], 'Keep: kept, as a test that was done')
        check(w.step('a', 'systems'), 'A Done: the home')

        print('POWER in a test:')
        check(page(w) and begin(w), 'a test at its question')
        check(off(w) and done() == ['step1', 'undo'], f'put back, and then off ({done()})')
        w = start('stopped')
        check(w.up(EARLY, 'Keep') and said(w, 'stopped at step 1', BACK), 'the next start asks')
        check(off(w) and bool(journal()), 'POWER decides nothing')

        print('a question not answered yet, and Start Test:')
        w = start('left')
        check(w.up(EARLY, 'Keep') and takes(w) and w.step('menu', 'systems') and bool(journal()), 'MENU decides nothing')
        was = kept()
        did.unlink(missing_ok=True)
        check(page(w, 'Six Colors') and w.step('a', EARLY, 'Keep'), 'Start Test on another test asks first')
        check(w.step('a', 'Your Answers') and dw.until(lambda: not journal()) and
              '220-lights-1' in kept()[len(was):], 'Keep: the first test\'s answers')
        check(w.step('a', 'Six Colors', 'Start Test') and not done(), 'and nothing started: its page')
        check('0 min' not in w.drawn(), 'the page still says its own test')

        print('another signed test of the same id in its place:')
        program = card / 'ZyperOS/zyperos-tests'
        six, colors = tests / 'c.zytest', dict(id='219-colors-1', item='219')
        was = six.read_bytes()

        def refusals():
            return w.text().count('219-colors-1 is not the file that was listed')
        sign(tmp, six, script.replace('light-', 'other-'), version, name='Other Colors', **colors)
        w.press('a')
        check(said(w, CHANGED) and dw.until(lambda: w.at(PAGE)) and refusals() == 1,
              'Start Test: the test has changed, and its page closes')
        check(not done() and not journal(), 'nothing of either ran')
        check(dw.until(lambda: 'Other Colors' in w.drawn()) and w.to('down', 'Other Colors', PAGE),
              'the tests are listed anew')
        check(w.step('a', 'Other Colors', 'Start Test') and begin(w), 'opened again: it runs')
        check(w.step('b', 'Stop the Test') and w.step('right', None) and w.step('a', 'Your Answers') and
              w.step('b', 'Other Colors', 'Start Test') and w.step('b', PAGE, 'Other Colors'), 'stopped, back to the page')
        six.write_bytes(was)
        check(w.step('a', 'Other Colors', 'Start Test') and w.to('down', 'Read the Script'), 'changed before its page opens')
        w.press('a')
        check(dw.until(lambda: refusals() == 2 and w.at(PAGE)), 'Read the Script: no other test\'s script, the page closes')
        check(w.to('down', 'Six Colors', PAGE), 'and the tests are listed anew')

        print('a listing left from an earlier visit:')
        gate, listed = tmp / 'gate', tmp / 'listed'
        os.mkfifo(gate)
        program.unlink()
        program.write_text(f'''#!/bin/sh
'{HELPER}' "$@"
s=$?
if [ -p '{gate}' ]; then
	: > '{listed}'
	cat '{gate}' > /dev/null
fi
exit $s
''')
        program.chmod(0o755)
        check(w.step('b', 'Help', PAGE) and w.step('a', PAGE) and dw.until(listed.exists), 'the card is read, slowly')
        check(w.step('b', 'Help', PAGE), 'the page left meanwhile')
        sign(tmp, tests / 'd.zytest', script, version, id='120-late-1', item='120', name='Late Lights')
        check(w.step('a', PAGE), 'a test copied to the card, and the page opened again')
        # Taken once the listing waits there: with no reader the open fails
        fds = []
        check(dw.until(lambda: fds.append(os.open(gate, os.O_WRONLY | os.O_NONBLOCK)) or True), 'the first listing ends')
        gate.unlink()
        for fd in fds:
            os.close(fd)
        check(dw.until(lambda: 'Late Lights' in w.drawn()), 'it is there: the earlier listing is not taken for this one')
        check(w.to('down', 'Six Colors', PAGE) and w.step('a', 'Six Colors', 'Start Test'), 'the page of Six Colors')

        print('a helper that does not start:')
        text = 'file /a.zytest\nid 1-old-1\nitem 1\nname Old\nended stopped\n'
        program.unlink()
        program.write_text(f"#!/bin/sh\nprintf '{text}' > '{card}/userdata/tests/running'\nexit 127\n")
        program.chmod(0o755)
        w.press('a')
        check(said(w, 'The test did not start.') and w.at('Six Colors'), 'says so, and asks about no older test')
        shutil.copy2(HELPER, program)
        crash(w)

        print('a test build\'s first start:')
        w = start('testbuild', ZYPEROS_DESK_VERSION='1.1.2-rc.4')
        check(w.up('Test This Build') or w.at(), 'its own question first')
        at = len(w.drawn())
        w.press('menu')
        check(dw.until(lambda: w.at(EARLY)) and dw.until(lambda: BACK in ' '.join(w.drawn()[at:])),
              'closed with MENU: the next question comes, drawn')
        check(takes(w) and w.step('b', 'systems', None, lambda: not journal()), 'B: given up')

        print('on a charger:')
        crash(w)
        charger.write_text('50 500 3900 wall 1\n')
        shutil.rmtree(run)
        w = start('charger')
        check(w.up('systems') and from_charging(w), 'POWER: the charging screen; POWER held: the launcher ends')
        check(relaunch.exists() and not reboot.exists(), 'nothing to put back: ZyperOS starts again, no restart')
        run.mkdir(exist_ok=True)
        (run / 'restart').write_text('')
        w = start('charger, not all put back')
        check(w.up('systems') and from_charging(w), 'the same after a test that did not put all back')
        check(reboot.exists() and not relaunch.exists(), 'the handheld restarts')

        print('a done test that did not put all back:')
        shutil.rmtree(run)
        charger.unlink()
        w = start('done, needing a restart')
        check(w.up('systems') and page(w, 'Six Colors') and begin(w, 'Which color?') and
              w.to('down', 'Not Sure') and w.step('a', 'Your Answers'), 'a test done, its answers not kept yet')
        (run / 'restart').write_text('')
        crash(w)
        w = start('asked')
        check(w.up('Your Answers', 'Keep') and said(w, 'The test is done.', RESTART),
              'the next start asks, and says to restart')
        check(takes(w) and w.step('b', 'systems', None, lambda: not journal()), 'B: given up')
        shutil.rmtree(run)

        print('a helper that cannot end:')
        crash(w)
        w = start('stuck', SHORT)
        check(w.up('systems') and page(w) and begin(w), 'a test at its question')
        stuck = helper(w)
        stuck += [c for h in stuck for c in children(h)]
        os.kill(int(stuck[0]), signal.SIGSTOP)
        try:
            check(off(w), 'POWER: off, though it never ends')
            check('goes off without' in w.text(), 'and the log says it')
        finally:
            for p in stuck:
                try:
                    os.kill(int(p), signal.SIGKILL)
                except ProcessLookupError:
                    pass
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
    print('ok: signed tests run in the real launcher: their questions, Stop, POWER, a helper killed, and the answers')
    return 0


if __name__ == '__main__':
    sys.exit(main())
