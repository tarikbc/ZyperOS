# SPDX-License-Identifier: GPL-3.0-only
"""A check's walk through the real launcher in desk mode's dummy window,
every wait a wait for an event, never for a time or a count of frames: on a
runner busy with other checks the walk is slower, and says the same
(tools/pico8-keys-check.py, pico8-display-check.py, p8fx-check.py).

- A key is a tap, its let-go the launcher's own (tap), then a wait for what
  it does: the panel it lands on (the desk's `state`: a menu panel's
  heading as `screen` and the row under the cursor as `focus`,
  src/menu_runner.c), a file or a setting, or the launcher's end.
- A string drawn is found wherever its line begins (drawn_lines): ALSA's
  complaints from the interface sounds' thread can come out in front of
  "fit: drawn: " on its line, on a runner with no sound card (as #415 found).
- A string that an earlier step may have drawn too is waited for with
  Walk.afresh() before the step and Walk.drawn_afresh() after it.
- The ceiling (CEILING) is far beyond the slowest runner's answer, and is
  reached only when the event never comes.
- Every program that the script starts is ended with it, however it ends
  (tools/scratch.py)."""
import json
import os
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(1, str(Path(__file__).resolve().parent))
import scratch                  # noqa: E402  (beside this file, wherever it is loaded from)

scratch.programs()
CEILING = 30


def until(ok, ceiling=None):
    """True as soon as ok() says so, looked at every 20 ms; False at the
    ceiling"""
    end = time.monotonic() + (ceiling or CEILING)
    while True:
        try:
            if ok():
                return True
        except (OSError, ValueError):
            pass
        if time.monotonic() > end:
            return False
        time.sleep(0.02)


def ask(sock, line, timeout=10):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    out = b''
    while True:
        b = s.recv(4096)
        if not b:
            break
        out += b
    return json.loads(out.decode() or '{}')


def hang_up(door, thread):
    """A stand-in's listening socket closed, and with it `thread`, which stands
    in its accept(). On a Mac close() ends both. On Linux the thread stays in
    the kernel, on a number that the next socket gets, and the kernel calls
    accept() again on that number after a signal (a child's end will do): the
    stand-in of the case before then had the next one's launcher, and told it
    of its own song (check-port-music, "initial adoption")"""
    try:
        door.shutdown(socket.SHUT_RDWR)     # ends accept() on Linux; a Mac refuses it
    except OSError:
        pass
    door.close()
    thread.join()


def tap(sock, key):
    """`key` (or a chord, "select+start") pressed, let go, and the let-go seen;
    False when the launcher has gone. The launcher lets go itself, 20 ms later:
    as two messages the let-go waited for this script, and on a busy computer
    it came so late that the key was a held one and the row stepped twice
    (check-p8fx, 2026-12-25). Back only once no part of it is down: a press of
    a key still down is none."""
    keys = set(key.split('+'))
    end = time.monotonic() + CEILING
    try:
        ask(sock, f'tap {key} 20')
        while keys & set(ask(sock, 'state').get('held') or []):
            if time.monotonic() > end:
                return False
            time.sleep(0.005)
        return True
    except (OSError, ValueError):
        return False


def drawn_lines(log):
    """Every string the launcher says it drew (src/ui.c's "fit: drawn: "),
    in order, wherever its line begins: on Linux with no sound card, ALSA's
    complaints from the interface sounds' thread come out on the same
    stderr in pieces, and one can land before it on its line ("ALSA lib
    confmisc.c:1342:(snd_func_refer) fit: drawn: Paused", check-mp4resume's
    CI run of #406). check-mp4resume and check-pico8-mp4 read with it too."""
    return [part.split('\n', 1)[0] for part in log.split('fit: drawn: ')[1:]]


def afresh(sock):
    """The launcher on `sock` says every string it draws from here on again
    (desk's `afresh`), and a line of its own first, which fresh() reads the
    log from. Before the step whose string is waited for: a string is said
    once a run otherwise, so one that an earlier screen drew too is in the
    log already, and a wait for it in the whole log waits for nothing."""
    ask(sock, 'afresh')


def fresh(log):
    """`log` from the last afresh() on; all of it with none"""
    return log.split('fit: afresh\n')[-1]


def pin(sock):
    """File Transfer's PIN once its page shows one, '' before. Asked of the
    launcher, not read off its log: the page draws the figures one by one and
    the log says a string once, so a PIN with a figure twice can be one of
    seven there, and File Transfer takes five wrong ones and then none for half
    a minute (check-report-walk, 2026-12-30: 1, 3 and 7 drawn, and none of the
    first five was it)"""
    return ask(sock, 'pin').get('pin', '')


SHEET = 'Quick Settings'        # the sheet's name on the desk (src/quick.c)
USB = 'USB'                     # unified USB tile


def find_tile(sock, name):
    """Walk the two columns on each page once, leaving sliders alone."""
    names = name if isinstance(name, tuple) else (name,)
    passed = []

    def go(key):
        if not tap(sock, key):
            raise RuntimeError(f'launcher left Quick Settings on {key}')
        return ask(sock, 'state')

    state = ask(sock, 'state')
    if state.get('focus') in names:
        return True
    # R1 always lands on a page's first tile and wraps to tile zero.
    starts = set()
    while state.get('cursor') and state['cursor'] not in starts:
        starts.add(state['cursor'])
        state = go('r1')
    starts.clear()
    while state.get('screen') == SHEET and state.get('cursor') not in starts:
        starts.add(state.get('cursor'))
        while state.get('screen') == SHEET:
            left = state['cursor']
            passed.append(state.get('focus'))
            if passed[-1] in names:
                return True
            if passed[-1] not in ('Brightness', 'Volume', 'Game Volume'):
                right = go('right')
                if right.get('cursor') != left + 1:  # last slot wrapped
                    break
                passed.append(right.get('focus'))
                if passed[-1] in names:
                    return True
                if passed[-1] == 'Game Volume':
                    break
                go('left')
            state = go('down')
            if state.get('cursor') == left:
                break
        state = go('r1')
    print(f"       {names[0]} not found; on {state.get('screen')!r}, the cursor passed: {', '.join(map(str, passed))}")
    return False


def song_tile(sock):
    """Music opens first. A card with only videos or books keeps MP4 among the extras."""
    state = ask(sock, 'state')
    if state.get('focus') in ('Music', 'MP4'):
        return state['cursor'] == 0 or state['focus'] == 'MP4'
    return find_tile(sock, 'MP4')


def to_mp4(sock):
    """On a card with music, SELECT and A on the first tile. The
    one place that knows the way, for every walk that wants MP4 up; what MP4
    opens on (its Library, or Now Playing) is the walk's own to wait for.
    False when the sheet or the song never came"""
    ask(sock, 'press select')
    ask(sock, 'release select')
    if not until(lambda: ask(sock, 'state').get('screen') == SHEET) or not song_tile(sock):
        return False
    ask(sock, 'press a')
    ask(sock, 'release a')
    return True

def mp4_category(sock, name):
    """From the MP4 Home panel, Down selects the current kind. Visit the
    available categories once, waiting for each change of focus."""
    def state():
        return ask(sock, 'state')
    if not until(lambda: state().get('screen') == 'MP4 / Library'):
        return False
    if not tap(sock, 'down') or not until(lambda: state().get('cursor', 0) > 0):
        return False
    first = state().get('cursor')
    while state().get('focus') != name:
        was = state().get('cursor')
        if not tap(sock, 'right') or not until(lambda: state().get('cursor') != was):
            return False
        if state().get('cursor') == first:
            return False
    if not tap(sock, 'a'):
        return False
    if name == 'Videos':
        # A single type lands on its own tab. There is no menu before the artwork.
        return until(lambda: state().get('screen') in
                     ('MP4 / Videos / All', 'MP4 / Videos / Shows', 'MP4 / Videos / Films', 'MP4 / Videos / Music Videos'))
    if name == 'Music':
        # Music opens on the albums. The full library is one press below it.
        if not until(lambda: state().get('screen') == 'MP4 / Music / Albums') or not tap(sock, 'down'):
            return False
    return until(lambda: state().get('screen') == 'MP4 / ' + name)


def to_mp4_category(sock, name):
    """Open MP4 through Quick Settings with no player loaded, then choose a category."""
    return to_mp4(sock) and mp4_category(sock, name)



CABLE = 'USB Cable'      # the tile, and its list (src/usbcable_screen.c)
TOLD = 'Computer Connected'


def cable_told(w, after=0, most=None):
    """A computer plugged in was told of on a toast (usb_computer_say)"""
    say = lambda: 'usb: told of a computer: ' in w.text()[after:]
    return until(say) if most is None else until(say, most)


def usb_tile(w):
    """From Music past the original levels, or directly from the Files hint."""
    return w.at(SHEET, USB) or (w.at(SHEET, 'Music') and w.step('down', SHEET, 'Brightness')
                                and w.step('down', SHEET, 'Volume') and w.step('down', SHEET, USB))


def cable_choose(w, choice='Web Portal'):
    """From the home, or a page: SELECT, the USB Cable tile, and `choice` in
    its list pressed"""
    if not w.step('select', SHEET):
        return False
    if not usb_tile(w):
        sheet_tiles(w, CABLE)
    if w.state().get('focus') not in (CABLE, USB) or not w.step('a', CABLE, 'Web Portal'):
        return False
    if choice != 'Web Portal' and not w.to('down', choice, CABLE, most=4):
        return False
    w.press('a')
    return True


def sheet_tiles(w, name=None):
    """Quick Settings' tiles, in the order the cursor met them, `w` (a Walk)
    with the sheet up: every direction tried from every tile, by the ways it
    has found; stopped on `name`, when one is given"""
    keys = ('down', 'right', 'up', 'left')

    def here():
        s = w.state()
        return s.get('cursor'), s.get('focus')

    def press(key):
        was = here()
        w.press(key)
        until(lambda: here()[0] != was[0], 0.4)
        until(lambda: here()[1] != was[1], 0.4) if here()[0] != was[0] else None
        return here()
    at, ways, seen = here(), {}, []
    while at[1] != name:
        if at[1] not in seen:
            seen.append(at[1])
        # the nearest tile with a direction not tried, by the ways known
        paths, found = [(at, [])], None
        been = {at}
        while paths and found is None:
            t, path = paths.pop(0)
            new = [k for k in keys if (t, k) not in ways]
            if new:
                found = path + new[:1]
                break
            for k in keys:
                to = ways[(t, k)]
                if to not in been:
                    been.add(to)
                    paths.append((to, path + [k]))
        if found is None:
            return seen
        for k in found:
            was, at = at, press(k)
            ways[(was, k)] = at
            if at[1] == name:
                break
    return seen + [name]


class Walk:
    """One launcher on the desk socket `sock`, its process `proc` and its
    log at `log`"""

    def __init__(self, sock, proc, log):
        self.sock, self.proc, self.log = Path(sock), proc, Path(log)

    def text(self):
        return self.log.read_text(errors='replace') if self.log.exists() else ''

    def drawn(self):
        return drawn_lines(self.text())

    def afresh(self):
        """See afresh(); False when the launcher has gone"""
        try:
            afresh(self.sock)
            return True
        except (OSError, ValueError):
            return False

    def drawn_afresh(self):
        """The strings drawn since the last afresh()"""
        return drawn_lines(fresh(self.text()))

    def state(self):
        try:
            return ask(self.sock, 'state')
        except (OSError, ValueError):
            return {}

    def at(self, screen=None, focus=None):
        """The panel drawn last: its heading begins with `screen` (None for
        any) and the row under the cursor says `focus` (None for any)"""
        s = self.state()
        if not s.get('ok'):
            return False
        if screen is not None and not (s.get('screen', '') == screen if screen == '' else
                                       s.get('screen', '').startswith(screen)):
            return False
        return focus is None or s.get('focus') == focus

    def up(self, screen=None, focus=None):
        """The launcher up on its socket, and its first panel drawn as said"""
        return until(lambda: self.sock.exists() or self.proc.poll() is not None) and self.sock.exists() and \
            until(lambda: self.at(screen, focus) or self.proc.poll() is not None) and self.proc.poll() is None

    def press(self, key):
        """A press and a let-go; False when the launcher has gone"""
        return tap(self.sock, key)

    def mp4(self, screen=None):
        """to_mp4, and the page of MP4's it opened"""
        try:
            return to_mp4(self.sock) and until(lambda: self.proc.poll() is not None or self.at(screen))
        except (OSError, ValueError):
            return False

    def step(self, key, screen=None, focus=None, then=None):
        """`key`, then a wait until the panel is as said and then() (when
        given) says so, or the launcher has ended: True when it is as said"""
        self.press(key)
        return until(lambda: self.proc.poll() is not None or
                     (self.at(screen, focus) and (then is None or then())))

    def leaves(self, key):
        """`key`, then a wait until another panel than the one up is in
        front (its name not known beforehand, MENU's first tab): True when
        one is. A press sent while a panel opens or closes is let go by, as
        a player's is, so the next one waits for this"""
        was = self.state().get('screen')
        self.press(key)
        return until(lambda: self.proc.poll() is not None or
                     self.state().get('screen', was) not in ('', was)) and self.proc.poll() is None

    def tab(self, name, most=8):
        """R1, each press waited for, until the tab `name` is up"""
        for _ in range(most):
            if self.at(name):
                return True
            if not self.leaves('r1'):
                return False
        return self.at(name)

    def to(self, key, focus, screen=None, most=12):
        """`key` until the row under the cursor says `focus`, each press
        waited for (the cursor on another row); True when it does"""
        for _ in range(most):
            if self.at(screen, focus):
                return True
            was = self.state().get('cursor')
            self.press(key)
            if not until(lambda: self.proc.poll() is not None or self.state().get('cursor') != was):
                return False
        return self.at(screen, focus)

    def rows(self, most=16):
        """The stops of the panel up, in order from the row under the
        cursor: Down, each press waited for, until the cursor is back where
        it began (a list goes round on a fresh press, DESIGN.md 11.3). A
        string drawn is said once a run (drawn_lines), so a tab's rows, whose
        names the tab row may have drawn already, are read off the cursor.
        A press is waited for by the launcher's loop going round twice after
        its let-go: `state` is answered as the loop reads its events, and
        the pass that read the let-go may be the one that acts on the press,
        so the second answer after it says where the cursor went, or that it
        stayed (a tab of one row)"""
        first = self.state().get('focus')
        out = [first]
        for _ in range(most):
            was = self.state().get('cursor')
            if not self.press('down'):
                break
            self.state()
            s = self.state()
            if self.proc.poll() is not None or s.get('cursor') == was:
                break
            focus = s.get('focus')
            if focus == first:
                break
            out.append(focus)
        return out

    def ends(self, key=None):
        """`key` (when given), then the launcher's end: its exit status, or
        None if it never ends"""
        if key:
            self.press(key)
        try:
            return self.proc.wait(timeout=CEILING)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
            return None


def write_whole(path, text):
    """A stand-in daemon's state file written as the daemon writes its own
    (cardslot: NAME.new, then a rename over it): a reader sees the old file
    whole or the new one whole. Written in place, the launcher, which reads
    it whenever its time changes, could read it cut short between its
    truncation and its write, an empty state: a repair asked of the second
    card then read as the card gone, and its answer never said
    (check-storage-walk on a loaded Mac, 2026-12-13)"""
    tmp = Path(str(path) + '.new')
    tmp.write_text(text)
    os.replace(tmp, path)
