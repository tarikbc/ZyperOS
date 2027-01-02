#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-storage-walk: MENU > System > Storage with a tab for each card, in
the real launcher (DESIGN.md 11.32), as my picks in the second card lab
have it (2026-12-10).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, whose profile has two card slots, on the README's
demonstration card. cardslot is a state file of the walk's own
(ZYPEROS_CARDSLOT_STATE) and a FIFO the walk reads (ZYPEROS_CARDSLOT_CTL),
the mounted card a folder (ZYPEROS_CARD2) as ROCKNIX leaves one. Then:
  - the card's question at the start answered Add Its Games;
  - MENU > System's Storage row says both cards' room left ("... + ... free");
  - Storage opens on the System Card's tab; L1 there turns nothing; R1 the
    Second Card's, on Use for Games;
  - A on Use for Games: "Its games leave the library", its value Off; A
    again: "Its games join the library";
  - Eject: the FIFO is asked "eject", the page stands under "Ejecting..."
    and stays there until the state file answers; "ejected": "You can take
    the second card out", the tab's page for it;
  - the card read again, Eject, and "refused eject busy": "The card was
    not ejected. It is still in use.", and the card's page again on Eject; R1 there
    turns nothing;
  - a card whose check found errors: Repair, last; A asks first, on Cancel,
    and Cancel asks cardslot nothing; Repair: the FIFO is asked "repair" and
    the page stands under "Repairing..." through "repairing" until the card
    is mounted again and read; "refused repair busy": "The card was not
    repaired. It is still in use."; something left: "Not everything was
    repaired. Some of the card is still damaged."; nothing left: "Repaired. Every folder can be read." and
    no Repair row;
  - a card whose mount the kernel refused (cardslot's "failed", its exFAT
    known): "This card cannot be read", what it has, and A Repair at its
    foot; A asks first (Cancel asks nothing), then "repair" on the FIFO and
    "Repairing..." until the card is mounted and read, "Repaired. Every
    folder can be read."; its mount refused again after a repair: "The
    card could not be repaired. Check it on a computer." and its page; a card with no filesystem
    cardslot knows ("unreadable"): no Repair, A refused;
  - the card pulled out: "No card in TF2";
  - pulled out, and put in again, after a repair and before the page has
    read it (its walk held, ZYPEROS_STORAGE_HOLD): "Repairing..." ends and
    the tab says what is so, with no "Repaired";
  - as the Pixel 2, whose profile has one slot, the same card in the same
    state: MENU's row the system card's alone, and Storage's page with no
    tab, L1 and R1 turning nothing;
  - as the R36S again, on a system with no cardslot (an older system under
    a newer ZyperOS folder: no "cardslot" in /etc/zyperos/system's has line,
    ZYPEROS_SYSTEM_FILE here), the same card in: the same, nothing of a
    second card. Until then the system file says "has cardslot";
  - the card holds three apps from the start, with the store's own folders
    and the names that are no app beside them, and no image above starts
    apps: the Pixel 2's list has no Apps row. Then as the Pixel 2 on an
    image that does ("has cardslot apps"): Apps is a row of the card, "3
    apps" under the list; A opens its page, the apps largest first by what
    Remove App gives back and Other Files last (the shared runtime); X
    puts them in another order and the cursor goes with its app; A on an
    app asks Remove App's question on Cancel, and Cancel keeps the card
    as it was; Remove takes the app's folder and nothing else (the card
    folder it named, what a link in its saves points at, the link named as
    an app and the name of 200 letters stay), says what it gave back, and
    the page goes on without it, "2 apps", the cursor on the app after it;
    B is the card again, on Apps, and the shelf behind was read again.
Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the screen and the row desk's `state` says, a string
drawn, a line on the FIFO, a line of the launcher's log.

    python3 tools/storage-walk-check.py          (make check-storage-walk, after make native)
    python3 tools/storage-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import select
import shutil
import stat
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

ASK = 'A second card is in TF2'
SERIAL = '1A2B-3C4D'
REPAIRED = 'storage: repaired ('         # what the page's own log says of a repair and of a card,
CARD_IN = 'storage: second card in'      # a line each time
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


def mounted(seq, mount, extra=''):
    return (f'seq {seq}\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n'
            f'label GAMES\nserial {SERIAL}\nsize 255870000000\nmount {mount}\n{extra}')


class Fifo:
    """cardslot's FIFO as the walk's own: held open for reading, so a
    request finds a reader, and every line written to it kept"""

    def __init__(self, path):
        self.path = path
        os.mkfifo(path)
        self.fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
        self.lines, self.stop = [], False
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        buf = b''
        while not self.stop:
            r, _, _ = select.select([self.fd], [], [], 0.2)
            if not r:
                continue
            try:
                got = os.read(self.fd, 4096)
            except BlockingIOError:
                continue
            buf += got
            while b'\n' in buf:
                line, buf = buf.split(b'\n', 1)
                self.lines.append(line.decode(errors='replace'))

    def close(self):
        # The reader out of its select first, then the descriptor closed: a
        # number closed under a running select is free for the next walk's
        # FIFO, and this reader would then take that walk's lines as its own
        self.stop = True
        self.reader.join()
        os.close(self.fd)


class Start:
    """One launcher on the card, as `device`, its walk and its log"""

    def __init__(self, binary, env, tmp, device, name):
        self.sock = Path(tempfile.gettempdir()) / f'zyst-{os.getpid()}-{name}.sock'
        self.sock.unlink(missing_ok=True)
        # Desk mode in SDL's dummy window, as every desk mode check runs it:
        # no window or sound on the computer, desk mode on anyway (src/device/desk.c)
        e = dict(env, ZYPEROS_DESK_SOCK=str(self.sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1')
        e.pop('ZYPEROS_HEADLESS', None)
        self.log = tmp / f'{name}.log'
        self.proc = subprocess.Popen([str(binary), '--device', device], env=e, stdout=open(self.log, 'w'),
                                     stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)


def drawn(w, text):
    return dw.until(lambda: any(text in d for d in w.drawn()), 15)


def tree(base):
    """Everything of the card that is an app's or the player's own"""
    return sorted(str(p.relative_to(base)) for d in ('Apps', 'Books', 'Music') for p in (base / d).rglob('*'))


def card_apps(card, shelf):
    """Three apps on the card, made as check-apps-shelf makes them
    (tools/apps-shelf-check.py), each with saves of a size of its own; the
    store's folders, a shared runtime of 2 MB, and names that are no app"""
    for aid, kb in (('page-turner', 300), ('block-drop', 100), ('dice-tray', 20)):
        data = shelf.app(card, aid) / 'data'
        data.mkdir()
        (data / 'save.bin').write_bytes(b'x' * (kb * 1024))
    apps = card / 'Apps'
    (card / 'Books').mkdir()
    (card / 'Books/novel.txt').write_text('the player\'s own')
    (apps / 'block-drop/data/last-book').symlink_to('../../../Books/novel.txt')
    (apps / 'block-drop/data/shelf').symlink_to('../../../Books', target_is_directory=True)
    (apps / '.store').mkdir()
    (apps / '.store/list.txt').write_bytes(b'l' * 4096)
    (apps / '.runtimes/lua').mkdir(parents=True)
    (apps / '.runtimes/lua/liblua.so').write_bytes(b'r' * (2 * 1024 * 1024))
    (apps / ('a' * 200)).mkdir()
    (apps / ('a' * 200) / 'app.zyper').touch()
    (apps / 'link-app').symlink_to('dice-tray', target_is_directory=True)


def answered(w, state, was):
    """The launcher's log saying a repair's answer once more than the `was`
    before it, with the statuses of cardslot's `state`: a line each time. A
    string drawn is said once a run (drawn_lines), so the words of a second
    repair that ends as one before it did are in the log before they are
    drawn. True at once for a state that is no repaired card's (refused, or
    its mount refused again): its words are drawn once in this walk."""
    got = re.search(r'^repaired (\d+)\nleft (\d+)$', state, re.M)
    if not got or '\nstate mounted\n' not in state:
        return True
    return dw.until(lambda: w.text().count(REPAIRED) > was) and \
        w.text().split(REPAIRED)[-1].startswith(f'status {got[1]}, left {got[2]})')


def read_only_here():
    """A folder of a filesystem mounted read-only on this computer that its own
    mode leaves open to this check, as tools/card2-check.c finds one: / on a
    Mac, one of the kernel's own mounts on Linux; None for none"""
    if sys.platform == 'darwin':
        return '/' if os.statvfs('/').f_flag & os.ST_RDONLY else None
    for line in Path('/proc/self/mounts').read_text().splitlines():
        at = line.split()[1]
        try:
            st = os.stat(at)
            if stat.S_ISDIR(st.st_mode) and os.statvfs(at).f_flag & os.ST_RDONLY and \
               st.st_mode & (stat.S_IWUSR if st.st_uid == os.geteuid() else stat.S_IWOTH):
                return at
        except OSError:
            pass
    return None


def storage_row(w):
    """MENU > System from the home, on its Storage row; True when there"""
    return w.leaves('menu') and w.tab('System') and w.to('down', 'Storage', 'System', most=24)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-storage-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-storage-walk-'))
    starts, fifo = [], None

    def start(device, name):
        s = Start(binary, env, tmp, device, name)
        starts.append(s)
        return s

    try:
        card, c2, state = tmp / 'card', tmp / 'card2', tmp / 'cardslot-state'
        hold = tmp / 'hold-the-walk'
        rs.demo_card(card, None, {'artwork': {}})
        desk.card_sounds(card)
        card_apps(card, module('apps_shelf', ROOT / 'tools/apps-shelf-check.py'))
        (c2 / 'roms/gba').mkdir(parents=True)
        for g in ('Lumen Drift (USA).gba', 'Moss Garden (World).gba'):
            (c2 / 'roms/gba' / g).write_bytes(b'\0' * 65536)
        dw.write_whole(state, mounted(1, c2))
        fifo = Fifo(tmp / 'cardslot-ctl')
        env = desk.card_env(card, None)
        system = tmp / 'system-cardslot'
        system.write_text('has cardslot\n')
        # No zyapp is asked for an app's files: each app has them
        env.update(ZYPEROS_CARDSLOT_STATE=str(state), ZYPEROS_CARDSLOT_CTL=str(fifo.path), ZYPEROS_CARD2=str(c2),
                   ZYPEROS_SYSTEM_FILE=str(system), ZYPEROS_ZYAPP=str(tmp / 'no-zyapp'), ZYPEROS_STORAGE_HOLD=str(hold))
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)

        print('as the r36s, a second card in:')
        s = start('r36s', 'r36s')
        w = s.walk
        check(w.up() and dw.until(lambda: w.at(ASK), 20) and w.step('a', 'systems'),
              'its question at the start, answered Add Its Games')
        check(storage_row(w), 'MENU > System, on Storage')
        free = [d for d in w.drawn() if d.endswith(' free')]
        check(bool(free) and re.fullmatch(r'[0-9.]+ \+ [0-9.]+ GB free', free[-1]) is not None,
              f'its value both cards\' room left ({free[-1:] or "none"})')
        check(w.step('a', 'System Card'), 'A: Storage on the System Card\'s tab')
        w.press('l1')
        check(w.at('System Card'), 'L1 on the first tab: nothing turns')
        check(w.step('r1', 'Second Card', 'Use for Games'), 'R1: the Second Card\'s tab, on Use for Games')
        check(w.step('a', 'Second Card', 'Use for Games', lambda: 'Its games leave the library' in w.drawn()),
              'A: "Its games leave the library"')
        check(w.step('a', 'Second Card', 'Use for Games', lambda: 'Its games join the library' in w.drawn()),
              'A again: "Its games join the library"')

        print('Eject, answered "ejected":')
        check(w.to('down', 'Eject', 'Second Card'), 'down to Eject')
        asked = len(fifo.lines)
        w.press('a')
        check(dw.until(lambda: fifo.lines[asked:] == ['eject'], 10), f'cardslot asked "eject" ({fifo.lines[asked:]})')
        check(dw.until(lambda: w.at('Second Card', 'Ejecting...')) and drawn(w, 'Ejecting...'),
              '"Ejecting..." over the page')
        check(w.at('Second Card', 'Ejecting...'), 'and it waits for cardslot\'s answer, not for a time')
        dw.write_whole(state, 'seq 2\nstate ejected\nslot TF2\ndisk mmcblk1\n')
        check(dw.until(lambda: w.at('Second Card', 'You can take the second card out')) and
              drawn(w, 'To read it again, pull it out and put it back.'),
              '"ejected": "You can take the second card out", the tab\'s page for it')

        print('read again, Eject, answered "refused eject busy":')
        dw.write_whole(state, mounted(3, c2))
        check(dw.until(lambda: w.at('Second Card', 'Use for Games'), 20), 'the card\'s page again')
        check(w.to('down', 'Eject', 'Second Card'), 'down to Eject')
        asked = len(fifo.lines)
        w.press('a')
        check(dw.until(lambda: fifo.lines[asked:] == ['eject'], 10) and
              dw.until(lambda: w.at('Second Card', 'Ejecting...')), 'asked, and "Ejecting..."')
        dw.write_whole(state, mounted(4, c2, 'refused eject busy\n'))
        check(drawn(w, 'The card was not ejected. It is still in use.'), '"The card was not ejected. It is still in use."')
        check(dw.until(lambda: w.at('Second Card', 'Eject')), 'and, the message gone, the card\'s page again, on Eject')
        w.press('r1')
        check(w.at('Second Card'), 'R1 on the last tab: nothing turns')

        print('a card whose check found errors: Repair, asked first:')
        dw.write_whole(state, mounted(5, c2, 'checked 1\nstatus 1\n'))
        check(dw.until(lambda: w.to('down', 'Repair', 'Second Card'), 20), 'down to Repair')
        asked = len(fifo.lines)
        check(w.step('a', 'Repair the Second Card', 'Cancel'), 'A: its question, on Cancel')
        check(w.step('a', 'Second Card', 'Repair') and fifo.lines[asked:] == [], 'Cancel: nothing asked of cardslot')

        def repair(seq_after, answer, said):
            asked = len(fifo.lines)
            ok = (w.step('a', 'Repair the Second Card', 'Cancel') and
                  w.step('right', 'Repair the Second Card', 'Repair'))
            w.press('a')
            check(ok and dw.until(lambda: fifo.lines[asked:] == ['repair'], 10),
                  f'A, Repair, A: cardslot asked "repair" ({fifo.lines[asked:]})')
            check(dw.until(lambda: w.at('Second Card', 'Repairing...')), '"Repairing..." over the page')
            dw.write_whole(state, f'seq {seq_after}\nstate repairing\nslot TF2\ndisk mmcblk1\n')
            check(w.at('Second Card', 'Repairing...'), '"repairing": it waits for cardslot, not for a time')
            was = w.text().count(REPAIRED)
            answer = mounted(seq_after + 1, c2, answer)
            dw.write_whole(state, answer)
            check(answered(w, answer, was) and drawn(w, said), f'"{said}"')

        print('refused, a file open on it:')
        repair(6, 'checked 1\nstatus 1\nrefused repair busy\n', 'The card was not repaired. It is still in use.')
        check(dw.until(lambda: w.at('Second Card', 'Repair')), 'the message gone, the page again, on Repair')
        print('repaired, something left:')
        repair(8, 'checked 1\nstatus 1\nrepaired 1\nleft 2\n', 'Not everything was repaired. Some of the card is still damaged.')
        check(dw.until(lambda: w.at('Second Card', 'Repair')), 'the message gone, Repair still there')
        print('repaired, nothing left:')
        repair(10, 'checked 1\nstatus 1\nrepaired 1\nleft 0\n', 'Repaired. Every folder can be read.')
        check(dw.until(lambda: w.at('Second Card') and w.state().get('focus') not in ('Repair', 'Repairing...')),
              'the message gone')
        check(not w.to('down', 'Repair', 'Second Card', most=12), 'and no Repair row: the card is sound')

        # Only the state file's mount is the read-only one: the card's files
        # stay the walk's own
        closed = read_only_here()
        if closed:
            print('a card that read well, made read-only by the kernel since: Repair again:')
            dw.write_whole(state, mounted(112, closed))
            check(dw.until(lambda: 'storage: the second card is read-only' in w.text(), 20), 'the log says so')
            check(dw.until(lambda: w.to('down', 'Repair', 'Second Card'), 20), 'down to Repair')
            dw.write_whole(state, mounted(113, c2))
            check(dw.until(lambda: not w.to('down', 'Repair', 'Second Card', most=12), 20), 'written again: no Repair row')
        else:
            print('skipped: a card the kernel made read-only, no filesystem of this computer is read-only')

        print('a card whose mount the kernel refused, its exFAT known: Repair at its foot:')

        def failed(seq, extra=''):
            return (f'seq {seq}\nstate failed\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n'
                    f'label GAMES\nserial {SERIAL}\nsize 255870000000\nrefused mount Input/output error\n{extra}')
        dw.write_whole(state, failed(12))
        check(dw.until(lambda: w.at('Second Card', 'This card cannot be read')), '"This card cannot be read"')
        check(drawn(w, 'Repair can fix them') and drawn(w, 'Its exFAT has errors'),
              'what it has, and that Repair can fix it')
        # Its foot's words, Repair and Back, are in the log from the pages
        # before it, so what A does says that Repair is there
        asked = len(fifo.lines)
        check(w.step('a', 'Repair the Second Card', 'Cancel'), 'A at its foot: Repair\'s question, on Cancel')
        check(w.step('a', 'Second Card', 'This card cannot be read') and fifo.lines[asked:] == [],
              'Cancel: nothing asked of cardslot, its page again')

        def failed_repair(seq_after, answer, said):
            asked = len(fifo.lines)
            ok = (w.step('a', 'Repair the Second Card', 'Cancel') and
                  w.step('right', 'Repair the Second Card', 'Repair'))
            w.press('a')
            check(ok and dw.until(lambda: fifo.lines[asked:] == ['repair'], 10),
                  f'A, Repair, A: cardslot asked "repair" ({fifo.lines[asked:]})')
            check(dw.until(lambda: w.at('Second Card', 'Repairing...')), '"Repairing..." over its page')
            dw.write_whole(state, f'seq {seq_after}\nstate repairing\nslot TF2\ndisk mmcblk1\nfs exfat\nkind exFAT\n')
            check(w.at('Second Card', 'Repairing...'), '"repairing": it waits for cardslot, not for a time')
            was = w.text().count(REPAIRED)
            dw.write_whole(state, answer)
            check(answered(w, answer, was) and drawn(w, said), f'"{said}"')

        print('repaired, mounted again still refused:')
        failed_repair(14, failed(15, 'repaired 4\nleft 4\n'), 'The card could not be repaired. Check it on a computer.')
        check(dw.until(lambda: w.at('Second Card', 'This card cannot be read')), 'the message gone, its page again')
        print('repaired, mounted and read:')
        failed_repair(16, mounted(17, c2, 'repaired 1\nleft 0\n'), 'Repaired. Every folder can be read.')
        check(dw.until(lambda: w.at('Second Card', 'Use for Games')), 'the message gone, the card\'s page')

        print('a card with no filesystem cardslot knows: no Repair:')
        dw.write_whole(state, 'seq 18\nstate unreadable\nslot TF2\ndisk mmcblk1\ndev \nlabel \nsize 255870000000\n')
        check(dw.until(lambda: w.at('Second Card', 'This card cannot be read')), '"This card cannot be read"')
        check(drawn(w, 'ZyperOS reads cards formatted as exFAT'), 'the formats it reads')
        asked = len(fifo.lines)
        w.press('a')
        check(w.at('Second Card', 'This card cannot be read') and fifo.lines[asked:] == [],
              'A: no question, nothing asked of cardslot')

        print('the card pulled out:')
        dw.write_whole(state, 'seq 20\nstate absent\nslot TF2\ndisk mmcblk1\n')
        check(dw.until(lambda: w.at('Second Card', 'No card in TF2')), '"No card in TF2"')
        check(w.step('l1', 'System Card'), 'L1: the System Card\'s tab')

        def repaired_unread(seq):
            """Repair, the card mounted again after it and its walk held: True
            with "Repairing..." over the page still"""
            dw.write_whole(state, mounted(seq, c2, 'checked 1\nstatus 1\n'))
            ok = dw.until(lambda: w.to('down', 'Repair', 'Second Card'), 20)
            asked = len(fifo.lines)
            ok = (ok and w.step('a', 'Repair the Second Card', 'Cancel') and
                  w.step('right', 'Repair the Second Card', 'Repair'))
            w.press('a')
            ok = (ok and dw.until(lambda: fifo.lines[asked:] == ['repair'], 10) and
                  dw.until(lambda: w.at('Second Card', 'Repairing...')))
            hold.touch()
            was = w.text().count(CARD_IN)
            dw.write_whole(state, mounted(seq + 1, c2, 'repaired 1\nleft 0\n'))
            return ok and dw.until(lambda: w.text().count(CARD_IN) > was) and w.at('Second Card', 'Repairing...')

        print('repaired, and pulled out while the page reads it:')
        check(w.step('r1', 'Second Card'), 'R1: the Second Card\'s tab')
        was = w.text().count(REPAIRED)
        check(repaired_unread(21), 'mounted again, "Repairing..." until it is read')
        dw.write_whole(state, 'seq 23\nstate absent\nslot TF2\ndisk mmcblk1\n')
        check(dw.until(lambda: w.at('Second Card', 'No card in TF2')), '"No card in TF2"')
        check(w.step('l1', 'System Card') and w.step('r1', 'Second Card', 'No card in TF2'), 'L1 and R1 turn the tabs')
        hold.unlink()
        print('repaired, and put in again while the page reads it:')
        check(repaired_unread(24), 'mounted again, "Repairing..." until it is read')
        dw.write_whole(state, mounted(26, c2))
        check(dw.until(lambda: w.state().get('focus') != 'Repairing...'), 'the wait is over')
        hold.unlink()
        check(dw.until(lambda: w.at('Second Card') and
                       w.state().get('focus') not in ('Repair', 'Repairing...')), 'the card\'s page, with no Repair row')
        check(w.text().count(REPAIRED) == was, 'and neither said "Repaired"')
        s.stop()

        print('as the pixel2, one slot, the same card in:')
        dw.write_whole(state, mounted(1, c2))
        s = start('pixel2', 'pixel2')
        w = s.walk
        check(w.up('systems') and storage_row(w), 'MENU > System, on Storage')
        free = [d for d in w.drawn() if d.endswith(' free')]
        check(bool(free) and re.fullmatch(r'[0-9.]+ GB free', free[-1]) is not None,
              f'its value the system card\'s room alone ({free[-1:] or "none"})')
        check(w.step('a', 'Storage'), 'A: Storage, its heading')
        w.press('r1')
        w.press('l1')
        check(w.at('Storage'), 'L1 and R1 turn nothing: no tab')
        check('System Card' not in w.drawn() and 'Second Card' not in w.drawn(), 'and no card\'s name')
        check(dw.until(lambda: w.state().get('focus'), 60), 'the card measured, its rows there')
        rows = w.rows(40)
        check('Apps' not in rows and 'scan: Apps' not in w.text(),
              f'an image that starts no apps: no Apps row, whatever the card holds ({rows})')
        s.stop()

        print('as the r36s on a system with no cardslot, the same card in:')
        older = tmp / 'system-without'
        older.write_text('has usbdrive hostapd\n')
        env['ZYPEROS_SYSTEM_FILE'] = str(older)
        s = start('r36s', 'r36s-older')
        w = s.walk
        check(w.up('systems') and storage_row(w), 'no question at the start; MENU > System, on Storage')
        free = [d for d in w.drawn() if d.endswith(' free')]
        check(bool(free) and re.fullmatch(r'[0-9.]+ GB free', free[-1]) is not None,
              f'its value the system card\'s room alone ({free[-1:] or "none"})')
        check(w.step('a', 'Storage'), 'A: Storage, its heading')
        w.press('r1')
        w.press('l1')
        check(w.at('Storage'), 'L1 and R1 turn nothing: no tab')
        check('System Card' not in w.drawn() and 'Second Card' not in w.drawn() and
              not any('TF2' in d for d in w.drawn()), 'and no card\'s name, no "No card in TF2"')
        s.stop()

        print('as the pixel2 on an image that starts apps, three apps on the card:')
        with_apps = tmp / 'system-apps'
        with_apps.write_text('has cardslot apps\n')
        env['ZYPEROS_SYSTEM_FILE'] = str(with_apps)
        s = start('pixel2', 'pixel2-apps')
        w = s.walk
        check(w.up('systems') and storage_row(w) and w.step('a', 'Storage'), 'MENU > System > Storage')
        check(dw.until(lambda: w.state().get('focus'), 60), 'the card measured, its rows there')
        check(w.to('down', 'Apps', 'Storage', most=40), 'down to Apps, a row of the card')
        check(drawn(w, '3 apps'), 'under the list, "3 apps"')
        check(w.step('a', 'Apps', 'Page Turner'), 'A: its page, on its largest app')
        rows = w.rows()
        check(rows == ['Page Turner', 'Block Drop', 'Dice Tray', 'Other Files'],
              f'the apps largest first, then Other Files: never the link, the long name, a dot folder ({rows})')
        check(w.to('down', 'Dice Tray', 'Apps') and w.state().get('cursor') == 2, 'down to the third app, Dice Tray')
        check(w.step('y', 'Apps', 'Dice Tray', lambda: w.state().get('cursor') == 1),
              f'Y, A to Z: the cursor goes with its app ({w.state().get("cursor")}, {w.state().get("focus")})')
        w.press('y')            # Last Played, and two answers so the loop has acted on it (Walk.rows)
        w.state()
        w.state()
        check(w.step('y', 'Apps', 'Dice Tray', lambda: w.state().get('cursor') == 2),
              f'Y twice, by size again: still on it ({w.state().get("cursor")}, {w.state().get("focus")})')
        check(w.to('up', 'Block Drop', 'Apps'), 'up to Block Drop')
        before = tree(card)
        check(w.step('a', 'Remove App', 'Cancel'), 'A: Remove App\'s question, on Cancel')
        check(w.step('a', 'Apps', 'Block Drop') and tree(card) == before, 'Cancel: the card is as it was')
        ok = w.step('a', 'Remove App', 'Cancel') and w.step('right', 'Remove App', 'Remove')
        w.press('a')
        check(ok and dw.until(lambda: not (card / 'Apps/block-drop').exists()),
              'A, Remove, A: the app\'s folder is gone, its saves with it')
        lost = [p for p in before if p not in tree(card) and not p.startswith('Apps/block-drop')]
        check(not lost and (card / 'Books/novel.txt').read_text() == 'the player\'s own' and
              (card / 'Apps/link-app').is_symlink() and (card / 'Apps' / ('a' * 200) / 'app.zyper').exists(),
              f'and nothing else: the card folder, what its saves linked to, the link and the long name stay ({lost[:4]})')
        gave = re.search(r'apps: removed block-drop, (\d+) bytes', w.text())
        check(gave is not None and int(gave.group(1)) >= 100 * 1024, 'the log says what it gave back')
        check(dw.until(lambda: any(d.startswith('Removed.') for d in w.drawn()), 15), 'the message says so')
        check(dw.until(lambda: w.at('Apps', 'Dice Tray')), 'the message gone, the page again, on the app after it')
        check(drawn(w, '2 apps'), 'and its count "2 apps"')
        rows = w.rows()
        check(sorted(rows) == ['Dice Tray', 'Other Files', 'Page Turner'], f'the list goes on without it ({rows})')
        scans = re.findall(r'scan: Apps\s+(\d+) app', w.text())
        check(scans[-1:] == ['2'], f'the Apps shelf behind was read again ({scans})')
        check(w.step('b', 'Storage', 'Apps'), 'B: the card again, on Apps')
        s.stop()
    finally:
        for s in starts:
            s.stop()
        if fifo:
            fifo.close()
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-storage-walk: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a tab for each card on the R36S, Use for Games turned both ways, Eject waiting for '
          'cardslot\'s answer (ejected, and refused busy), Repair asked first and waiting for cardslot and the '
          'card read again (refused busy, something left, nothing left), the card out, no tab on a handheld '
          'with one slot or on a system with no cardslot, and Apps a row with its page and Remove App only '
          'where the image starts apps')
    return 0


if __name__ == '__main__':
    sys.exit(main())
