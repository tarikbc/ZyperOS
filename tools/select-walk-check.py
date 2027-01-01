#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-select-walk: SELECT is Quick Settings on the full pages too
(DESIGN.md 11.4, page_select in src/mp4_screen.c), its song's tile opens MP4
over them, and what runs on them goes on meanwhile.

The real launcher in desk mode's dummy window as the Pixel 2, on
readme-shots' demo card, which has music. On each page SELECT opens the
sheet, A on the song opens MP4's Library, and B there is back on the same
page; on Downloads B on the sheet is too:

  - MENU > Downloads, with a stand-in run on the art lane (ZYPEROS_DOWNLOADS_TEST's
    fake=N): the run ends while MP4 is up, and the page then has every arrival;
  - its Achievements page;
  - the Scraper's page (ZYPEROS_SCRAPER_TEST);
  - File Transfer over the cable (desk mode's stand-in gadget): it answers a
    browser while MP4 is up and while the handheld is locked over its page, and
    is not closed;
  - Player 2 over a paused game, with a stand-in Diatom: the game is told
    nothing;
  - the sheet alone over a paused game: X opens no page there, and a new Auto
    Off is told to the game;
  - Report a Bug's code, and its What It Sends, whose logs still go;
  - Private Network's devices.

In MP4 too, on its Library, its MENU and its Albums: SELECT opens the sheet
there, B is back on the same screen, and A on its song, with nothing playing,
is MP4 as it was, never a second one.

And on the home's own sheet: Right held on Brightness climbs to the top and
opens the boost past it, as the key does; Night Mode By Hours turned off, the
launcher started again, and turned on is By Hours again, not On.

And two cards of their own: with no music the sheet comes and has no song's
tile; with music and no games the MP4 shelf's sheet has it, and MP4 opens.

And Share Screen's tile, on the home and over a paused game: A opens its page
over the sheet, X does nothing there, and B is the sheet again.

And Share Games' tile: A opens its page as MENU's row does, B there is the
home, and Send is the shelf to pick on, whatever the sheet was over: MENU and
MP4 close for it, and MP4 opened after it stays. So do the pages with a loop of
their own: System Update, Splore's page, PortMaster's, a game's Achievements
and one of them, and Add Your Games' page, from its MENU too (a board test's
answers are check-board-test-walk's). Over a paused game there is no such
tile.

And Y in a game's details, on a system's shelf, Favorites, Recents and All
Games: it marks the game a favorite and takes the mark off, as A on the
Favorite row does, with the cursor on the row and the page still open.

Cover and Video is the exception: SELECT there stays on the page (its search
would stop). Sync's pairing pages need a second handheld, and are held by
check-buttonrule. Every wait is for an event (tools/deskwalk.py).

    python3 tools/select-walk-check.py        (make check-select-walk, after make native)
"""
import argparse
import http.client
import importlib.machinery
import importlib.util
import os
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time
import urllib.parse
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

LIBRARY = 'MP4 / Library'
ARRIVALS = 40       # 150 ms apart (DL_FAKE_MS): 6 s, so the run is still on when SELECT is pressed
CHEEVOS = '''#! zyperos-cheevos 2\tgame=1\tconsole=12\ttitle=A set
#:\t1\t5\tFirst\tThe first one.\tb1
1\t0xH0000=1
'''
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


class Run:
    """One launcher on a card of its own, with `env` over the desk's"""

    def __init__(self, c, name, env=None, card=None, device='pixel2', menu_button=None):
        self.dir = c.tmp / name
        self.dir.mkdir(exist_ok=True)
        self.card = card or c.card(name)
        # A socket's path is short on macOS, and the temporary folder's is not
        self.sock = Path(tempfile.gettempdir()) / f'zysw-{os.getpid()}-{name}.sock'
        self.sock.unlink(missing_ok=True)
        (self.dir / 'flags').mkdir(exist_ok=True)
        e = c.desk.card_env(self.card, None)
        e.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                 ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(self.dir / 'flags'),
                 ZYPEROS_CTL_DIR=str(self.dir / 'ctl'))
        e.pop('ZYPEROS_HEADLESS', None)
        subprocess.run([str(c.binary), '--set', 'tour.done=1'], env=e, check=True, stdout=subprocess.DEVNULL)
        e.update({k: str(v) for k, v in (env or {}).items()})
        log = self.dir / 'log'
        with open(log, 'w') as out:
            cmd = [str(c.binary), '--device', device]
            if menu_button:
                cmd.extend(['--menu-button', menu_button])
            self.proc = subprocess.Popen(cmd, env=e, stdout=out, stderr=subprocess.STDOUT)
        self.w = dw.Walk(self.sock, self.proc, log)

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)

    def said(self, text):
        """The launcher's log says `text`, or the launcher has gone"""
        dw.until(lambda: text in self.w.text() or self.proc.poll() is not None)
        return text in self.w.text()

    def there_and_back(self, name, under=None):
        """MP4 over the page up, by SELECT and the song's tile, `under` while
        it is, and B: the page again, by its heading"""
        w = self.w
        page = w.state().get('screen')
        if not check(bool(page) and page != LIBRARY and w.mp4(LIBRARY), f"{name}: SELECT, and A on the song's tile, open MP4"):
            return False
        if under:
            under()
        return check(w.step('b', page), f'{name}: B is back on it ("{page}", now "{w.state().get("screen")}")')

    def menu(self, tabs, row):
        """MENU, R1 through `tabs`, and A on `row`"""
        w = self.w
        w.step('menu', 'Games')
        for tab in tabs:
            w.step('r1', tab)
        ok = w.to('down', row, tabs[-1], most=24)
        w.press('a')
        return ok


def helper(card):
    """Share Screen's own helper on the card, which gives it its row and its
    tile; nothing here starts it"""
    p = card / 'ZyperOS/zystream'
    p.write_text('#!/bin/sh\nexit 1\n')
    p.chmod(0o755)


def recorder(card):
    """The two programs that record, for the row's sake: neither runs here"""
    for name in ('zycap', 'zyrec'):
        p = card / 'ZyperOS' / name
        p.write_text('#!/bin/sh\nexit 1\n')
        p.chmod(0o755)


class Checks:
    def __init__(self, binary, tmp):
        self.binary, self.tmp = binary, tmp
        self.desk = module('desk', ROOT / 'tools/desk')
        self.rs = module('readme_shots', ROOT / 'tools/readme-shots.py')

    def card(self, name):
        card = self.tmp / name / 'card'
        self.rs.demo_card(card, None, {'artwork': {}})
        return card

    def menuquick(self):
        with Run(self, 'menuquick') as r:
            w = r.w
            if not check(w.up('systems') and w.step('menu', 'Games') and w.to('down', 'Play Time'),
                         'MENU at Home, the cursor on Play Time'):
                return
            check('again for Quick Settings' in w.drawn(), 'the first menu names its second press')
            if not check(w.leaves('menu') and w.at(dw.SHEET), 'a second MENU opens Quick Settings'):
                return
            check('Close both' in w.drawn(), 'the sheet names its return path')
            check(w.step('b', 'Games', 'Play Time'), 'B returns to the same row')
            check(w.step('menu', dw.SHEET) and w.step('menu', 'systems'), 'MENU closes both layers')
            check(w.step('menu', 'Games') and w.step('select', dw.SHEET) and w.step('menu', 'systems'),
                  'MENU closes both after SELECT too')
            check(w.step('select', dw.SHEET) and w.step('menu', 'systems'), 'direct SELECT returns to Home')

        for stick in ('l3', 'r3'):
            with Run(self, stick, device='r36s', menu_button=stick) as r:
                w = r.w
                if not check(w.up('systems') and w.step(stick, 'Games'), f'{stick}: the selected key opens MENU'):
                    continue
                check(w.step(stick, dw.SHEET) and w.step('b', 'Games'), f'{stick} opens the sheet, B restores the menu')
                check(w.step('menu', dw.SHEET) and w.step(stick, 'systems'), f'FN still works, {stick} closes both')

    def downloads(self):
        print('MENU > Downloads:')
        go = self.tmp / 'go'
        end = self.tmp / 'end'
        for f in (go, end):
            f.write_text('')
        script = f'gone={go},fake={ARRIVALS},pics,list=back,gone={end}'
        with Run(self, 'downloads', {'ZYPEROS_DOWNLOADS_TEST': script}) as r:
            w = r.w
            if not check(w.up('Downloads'), 'the page is up'):
                return
            check(w.to('down', 'Achievements', 'Downloads') and w.step('a', 'Achievements', ''), 'its Achievements page')
            r.there_and_back('Achievements')
            w.step('b', 'Downloads')
            check(w.step('select', dw.SHEET) and w.step('b', 'Downloads'), 'SELECT opens Quick Settings, and B closes it')
            r.there_and_back('Downloads, nothing running')
            go.unlink()
            check(r.said('dlq: box art (a test\'s stand-in) started'), 'a run starts')

            def under():
                live = "stand-in) ended" not in w.text()
                check(live and r.said("stand-in) ended") and w.at(LIBRARY), 'the run goes on, and ends, under MP4')
            r.there_and_back('Downloads, a run on', under)
            r.said('downloads-test: came back')
            m = re.search(r'downloads-test: came back .*arrived=(\d+)', w.text())
            check(bool(m) and int(m.group(1)) == ARRIVALS, f'and the page has all {ARRIVALS} arrivals')

    def inmp4(self):
        print('in MP4:')
        with Run(self, 'inmp4') as r:
            w = r.w
            if not check(w.up('systems') and w.mp4(LIBRARY), 'MP4 is up'):
                return

            def sheet(name, page):
                check(w.step('select', dw.SHEET) and w.step('b', page), f'{name}: SELECT opens Quick Settings, and B closes it')
            sheet('its Library', LIBRARY)
            check(w.mp4(LIBRARY), 'its tile there, with nothing playing: the Library as it was')
            check(w.step('select', dw.SHEET) and dw.find_tile(w.sock, 'Night Mode') and w.step('b', LIBRARY) and w.step('select', dw.SHEET, 'Music'),
                  "closed on another tile, it opens on Music again")
            w.step('b', LIBRARY)
            w.press('menu')
            dw.until(lambda: w.state().get('screen') not in (LIBRARY, None))
            sheet("MP4's MENU", w.state().get('screen'))
            check(w.step('menu', dw.SHEET) and w.step('menu', LIBRARY),
                  "MENU again: the sheet, then back to MP4 without leaving the player")
            if not check(dw.mp4_category(w.sock, 'Music'), 'Music from MP4 Home'):
                return
            music = 'MP4 / Music'
            albums = music + ' / Albums'
            if check(w.to('down', 'Albums', music) and w.step('a', albums), 'its Albums'):
                sheet('Albums', albums)
                check(w.step('down', music), 'Down opens the music library again')
            # A song's Details, the menu under a page of MP4's (bottom_menu_run)
            if check(w.to('up', 'Songs', music) or w.to('down', 'Songs', music), 'its Songs'):
                w.press('a')
                dw.until(lambda: w.state().get('screen') not in (music, None))
                songs = w.state().get('screen')
                w.press('x')
                dw.until(lambda: w.state().get('screen') not in (songs, None))
                more = w.state().get('screen')
                if check(more not in (songs, music), f'X on a song: its Details ("{more}")'):
                    sheet("a song's Details", more)
                    # With a song playing it is Now Playing: check-music-pages, which has a player
                    check(w.mp4(songs), 'SELECT over them, A on the tile with nothing playing: they close, the page as it was')
                w.step('b', music)
            check(w.step('b', music + ' / Albums'), 'B returns to the album browser')
            check(w.step('b', LIBRARY, 'Music'), 'B returns to the Music tile')
            check(w.step('b', 'systems'), 'B: the home, with no second MP4 under it')

    def tiles(self):
        """The two tiles that are more than one press each, on the home's
        sheet: a level's, held past its top, and Night Mode's, By Hours"""
        print("Quick Settings' tiles on the home:")
        card = self.card('tiles')
        # inside the hours in every time zone but for one minute, which is not now
        gap = (int(time.time() // 60) + 7) % 15
        env = self.desk.card_env(card, None)
        subprocess.run([str(self.binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            db.executemany('INSERT OR REPLACE INTO settings (key, value) VALUES (?, ?)',
                           [('night.mode', 'hours'), ('night.from', str(gap + 1)), ('night.until', str(gap))])

        def mode(want):
            def is_it():
                with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db:
                    return db.execute('SELECT value FROM settings WHERE key = ?', ('night.mode',)).fetchone()[0] == want
            return dw.until(is_it)
        with Run(self, 'tiles', card=card) as r:
            w = r.w
            if not check(w.up('systems') and w.step('select', dw.SHEET), 'SELECT opens the sheet'):
                return
            if check(dw.find_tile(w.sock, 'Brightness'), 'the cursor on Brightness'):
                dw.ask(r.sock, 'press right')
                check(dw.until(lambda: 'levels: the brightness boost open' in w.text()),
                      'Right held there climbs to the top and opens the boost')
                dw.ask(r.sock, 'release right')
            if check(dw.find_tile(w.sock, 'Night Mode'), 'the cursor on Night Mode'):
                w.press('a')
                check(mode('off'), 'A turns By Hours off')
        with Run(self, 'tiles', card=card) as r:
            w = r.w
            if check(w.up('systems') and w.step('select', dw.SHEET), 'the launcher started again, and SELECT opens the sheet') \
                    and check(dw.find_tile(w.sock, 'Night Mode'), 'the cursor on Night Mode again'):
                w.press('a')
                check(mode('hours'), 'A turns it on by its hours, as it was')

    def sharepage(self, w, where):
        """Share Screen's page from its tile, and back to the sheet"""
        if not check(dw.find_tile(w.sock, 'Share Screen'), f'{where}: the cursor on Share Screen'):
            return
        # A new share opens the connection chooser. The desk card has no
        # connection, so it shows all three routes and the offline status.
        def page():
            return {'Share Screen', dw.CABLE, 'Wi-Fi', 'Hotspot', 'Not connected'}.issubset(w.drawn_afresh())

        w.afresh()
        w.press('a')
        check(dw.until(page), f'{where}: A opens the Share Screen connection chooser')
        w.press('x')
        w.state()
        w.state()
        w.afresh()
        check(dw.until(page), f'{where}: X leaves the connection chooser open')
        # R1 moves the sheet's cursor only after B closes the chooser.
        w.press('r1')
        w.state()
        check(w.at('Share Screen', 'USB Cable'), f'{where}: R1 is not the chooser\'s, its cursor where it was')
        check(w.step('b', dw.SHEET, 'Share Screen'), f'{where}: B is the sheet that waited under it, the cursor on the tile')

        def moves():
            w.press('r1')
            return w.at(dw.SHEET) and not w.at(dw.SHEET, 'Share Screen')
        check(dw.until(moves), f'{where}: R1 moves it again')

    def share(self):
        print("Share Screen's tile on the home:")
        card = self.card('share')
        helper(card)
        with Run(self, 'share', card=card) as r:
            if check(r.w.up('systems') and r.w.step('select', dw.SHEET), 'SELECT opens the sheet'):
                self.sharepage(r.w, 'the home')

    def sharegames(self):
        print("Share Games' tile:")
        net = {'ZYPEROS_DESK_SHARE': '127.0.0.1', 'ZYPEROS_HTTP_PORTS': '18931,18932'}
        with Run(self, 'sharegames', net) as r:
            w = r.w

            def page(where):
                ok = check(dw.find_tile(w.sock, 'Share Games'), f'{where}: the cursor on Share Games')
                return ok and check(w.step('a', 'Share Games', 'Send'), f'{where}: A opens its page')

            def picking(key):
                # The pill in the top bar, read once the page, which has the
                # same words, is gone; a step along the home draws it again
                w.afresh()
                w.press(key)
                w.state()
                w.state()
                return 'Pick games to send' in w.drawn_afresh()

            def send(where):
                check(w.step('a', 'systems') and dw.until(lambda: picking('right')),
                      f'{where}: Send is the home, to pick games from')
                check(w.step('b', 'systems') and not picking('left') and w.step('select', dw.SHEET)
                      and w.step('b', 'systems'), f'{where}: B ends it, and SELECT and B work as before')
            if not check(w.up('systems') and w.step('select', dw.SHEET), 'SELECT opens the sheet'):
                return
            if page('the home'):
                check(w.step('b', 'systems'), 'the home: B is the home again')
            w.step('select', dw.SHEET)
            if page('the home'):
                send('the home')
            w.step('menu', 'Games')
            check(w.step('select', dw.SHEET), 'SELECT in MENU opens the sheet')
            if page('MENU'):
                send('MENU')
            check(w.mp4(LIBRARY) and w.step('select', dw.SHEET), 'SELECT in MP4 opens the sheet')
            if page('MP4'):
                send('MP4')
            check(w.mp4(LIBRARY), 'MP4 opens after it')
            check(w.step('select', dw.SHEET) and w.step('b', LIBRARY), '...and stays: B on the sheet is MP4')

    def port(self, w):
        """The port File Transfer's page says, 80 when it says none"""
        m = re.search(r'\b\d+\.\d+\.\d+\.\d+:(\d+)|\bzyperos\w*\.local:(\d+)', '\n'.join(w.drawn()))
        return int(m.group(1) or m.group(2)) if m else 80

    def wrongpins(self, port):
        """Ten wrong PINs that count: after five the server takes none for
        half a minute. How many it took"""
        wrong, end = 0, time.monotonic() + 60
        while wrong < 10 and time.monotonic() < end:
            c = http.client.HTTPConnection('127.0.0.1', port, timeout=dw.CEILING)
            try:
                c.request('POST', '/api/auth', b'none')
                status = c.getresponse().status
            except OSError:
                break
            finally:
                c.close()
            wrong += status == 401
            if status == 429:
                time.sleep(1)
        return wrong

    def freecard(self, name):
        """A card with one free game alone, so its home ends in Add your games"""
        card = self.card(name)
        for f in sorted((card / 'Roms').rglob('*')):
            folder = f.relative_to(card / 'Roms')
            if f.is_file() and not any(p.startswith('.') for p in folder.parts):
                f.unlink()
        (card / 'Roms/NES/Free.nes').write_bytes(bytes(4096))
        (card / 'shared/starter.txt').write_text(
            f'game|NES|Free.nes|4096|{"0" * 64}|Somebody|MIT|https://example.com\n')
        return card

    def sendover(self):
        """Send over each page that is a loop of its own, or that keeps a menu
        under it: the shelf is wanted, so every page under the sheet closes"""
        print('Send, over the pages:')
        net = {'ZYPEROS_DESK_SHARE': '127.0.0.1', 'ZYPEROS_HTTP_PORTS': '18931,18932'}

        def over(name, where, way, card=None, home='systems', env=None, first=None):
            with Run(self, 'send-' + name, {**net, **(env or {})}, card) as r:
                w = r.w
                if not check(w.up('systems') and way(r, w), f'{where} is up'):
                    print(f'       {w.state()}')
                    return
                if not check(w.step('select', dw.SHEET) and dw.find_tile(w.sock, 'Share Games') and w.step('a', 'Share Games', 'Send'),
                             f'{where}: Share Games, on its sheet'):
                    return
                if first and not first(r):
                    return
                w.afresh()
                w.press('a')
                check(dw.until(lambda: w.at(home), 10) and dw.until(lambda: picking(w), 10),
                      f'{where}: Send is the shelf, to pick games from ({w.state().get("screen")})')

        def picking(w):
            w.afresh()
            w.press('right')
            w.state()
            w.state()
            return 'Pick games to send' in w.drawn_afresh()

        def on(w, tag):
            """The home's cursor on the system `tag`"""
            first = w.state().get('cursor')
            for _ in range(40):
                if w.at('systems', tag):
                    return True
                was = w.state().get('cursor')
                w.press('right')
                dw.until(lambda: w.state().get('cursor') != was, 10)
                if w.state().get('cursor') == first:
                    break
            return w.at('systems', tag)

        def update(r, w):
            w.step('menu', 'Games')
            if not w.tab('System') or not w.to('down', 'System Update', 'System', most=24):
                return False
            w.press('a')
            return dw.until(lambda: any('System and ZyperOS' in s for s in w.drawn()))
        card = self.card('send-update')
        program = card / 'ZyperOS/zyperos-update'
        program.write_text('#!/bin/sh\nexit 0\n')
        program.chmod(0o755)
        over('update', "System Update's page", update, card)

        def shelf(tag, game, says):
            def way(r, w):
                if not on(w, tag) or not w.step('a', 'games') or not w.to('right', game, 'games'):
                    return False
                w.press('a')
                return dw.until(lambda: says in ' '.join(w.drawn()))
            return way
        card = self.card('send-splore')
        (card / 'Roms/PICO-8').mkdir(exist_ok=True)
        (card / 'Roms/PICO-8/Celeste.p8').touch()
        (card / 'ZyperOS/pico8').mkdir(exist_ok=True)
        (card / 'ZyperOS/pico8/PICO-8.sh').write_text('#!/bin/sh\nexit 1\n')
        over('splore', "Splore's page", shelf('PICO8', 'Splore', 'Your own PICO-8 adds Splore'), card, 'games')
        card = self.card('send-ports')
        (card / 'Roms/Ports').mkdir(exist_ok=True)
        (card / 'ZyperOS/portmaster').mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / 'res/portmaster/pm-install.py', card / 'ZyperOS/portmaster/pm-install.py')
        over('ports', "PortMaster's page", shelf('PRT', 'PortMaster', 'Install PortMaster'), card, 'games')

        def achievements(row):
            def way(r, w):
                game = 'Castlevania - Symphony of the Night'
                if not on(w, 'PS1') or not w.step('a', 'games') or not w.to('right', game, 'games') or \
                        not w.step('x', game) or not w.to('down', 'Achievements', game, most=30):
                    return False
                w.press('a')
                ok = dw.until(lambda: w.at('A set'))
                if row:
                    w.press('a')
                    ok = ok and dw.until(lambda: 'The first one.' in w.drawn())
                return ok
            return way
        for name, where, row in (('set', "a game's Achievements", False), ('one', 'one achievement', True)):
            card = self.card('send-' + name)
            (card / 'Roms/PlayStation/.cheevos/Castlevania - Symphony of the Night (USA).set').write_text(CHEEVOS)
            over(name, where, achievements(row), card, 'games')

        def add(menu):
            def way(r, w):
                if not on(w, 'ADD') or not w.step('a', 'add'):
                    return False
                if menu:
                    # MENU there, MENU again for Quick Settings, a third that
                    # closes both, and MENU once more
                    return w.step('menu', 'Games') and w.step('menu', dw.SHEET) and w.step('menu', 'add') and \
                        w.step('menu', 'Games')
                return True
            return way
        for name, where, menu in (('add', "Add Your Games' page", False), ('addmenu', "MENU over Add Your Games' page", True)):
            card = self.freecard('send-' + name)
            over(name, where, add(menu), card)

        def addxfer(r, w):
            if not dw.cable_told(w) or not on(w, 'ADD') or not w.step('a', 'add'):
                return False
            w.press('a')
            up = dw.until(lambda: w.at(None, 'the way in'))
            at['port'] = self.port(w)
            return up

        def ended(r):
            # Send is refused while File Transfer runs. Under Share Games it
            # is behind the shelf, where a run of wrong PINs ends it
            self.wrongpins(at['port'])
            return check(r.said('xfer: closed behind the shelf'), 'File Transfer ends under Share Games')
        at = {}
        x = module('xferopen_check', ROOT / 'tools/xferopen-check.py')
        root = self.tmp / 'sendcable'
        x.cable(root, True, 'configured', True, True)
        over('addxfer', "File Transfer over Add Your Games' page", addxfer, self.freecard('send-addxfer'),
             env={'ZYPEROS_DESK_CABLE': root, 'ZYPEROS_DESK_CABLE_DELAY_MS': 0}, first=ended)

    def nomusic(self):
        print('a card with no music:')
        card = self.card('nomusic')
        for d in (card / 'Music', card / 'ZyperOS/res/bgm'):
            shutil.rmtree(d)
        with Run(self, 'nomusic', card=card) as r:
            w = r.w
            check(w.up('systems') and w.step('select', dw.SHEET), 'SELECT opens Quick Settings')
            check(w.at(dw.SHEET, dw.USB), f"opens on USB ({w.state().get('focus')})")
            check(w.step('l1', dw.SHEET, 'Share Games') and w.step('r1', dw.SHEET, 'Night Mode'),
                  'the last page wraps to the first and the first to the last')
            check(w.step('b', 'systems') and w.step('select', dw.SHEET, 'Night Mode'),
                  'remembers the first row without music')
            check(w.step('r1', dw.SHEET, 'Network') and w.step('right', dw.SHEET, 'Lock Screen')
                  and w.step('b', 'systems') and w.step('select', dw.SHEET, 'Lock Screen'),
                  'remembers the selected tile on page two')
            check(w.step('b', 'systems') and LIBRARY not in w.drawn(), 'B: the home, and MP4 was never there')

        # MP4 counts books and films as tracks too. They keep a library
        # shortcut on a later page without displacing Night Mode.
        (card / 'Videos').mkdir(exist_ok=True)
        (card / 'Videos/A Film.mp4').write_bytes(bytes(32))
        with Run(self, 'film', card=card) as r:
            w = r.w
            check(w.up('systems') and w.step('select', dw.SHEET, dw.USB)
                  and w.step('up', dw.SHEET, 'Volume') and w.step('up', dw.SHEET, 'Brightness')
                  and w.step('up', dw.SHEET, 'Night Mode'), 'a film alone keeps the original first page')
            check(dw.find_tile(w.sock, 'MP4') and w.state()['cursor'] >= 6 and w.step('a', LIBRARY),
                  'MP4 is still available on a later page')

    def music(self):
        print('Music on the sheet:')
        player = module('pico8_mp4', ROOT / 'tools/pico8-mp4-check.py')
        sock = Path(tempfile.gettempdir()) / f'zyplay-{os.getpid()}.sock'
        with closing(player.Daemon(str(sock), '')) as daemon:
            daemon.say('stopped')
            with Run(self, 'player', {'ZYPEROS_MP4_SOCKET': sock}) as r:
                w = r.w
                if not check(w.up('systems') and w.step('select', dw.SHEET, 'Music')
                             and w.step('right', dw.SHEET, 'Night Mode'), 'Music first, Night Mode beside it'):
                    return
                if not check(w.step('r1', dw.SHEET, then=lambda: w.state()['cursor'] == 6)
                             and w.step('y', dw.SHEET, then=lambda: bool(daemon.plays())),
                             'Y starts music on the second page'):
                    return
                check(w.step('l1', dw.SHEET, 'Music') and w.step('y', dw.SHEET, then=lambda: daemon.state == 'paused'),
                      'Y pauses the same song from Music')
                check(w.step('l1', dw.SHEET, then=lambda: w.state()['cursor'] == 12)
                      and w.step('y', dw.SHEET, then=lambda: daemon.state == 'playing')
                      and len(daemon.plays()) == 1, 'Y resumes on the last page without restarting')
                check(w.step('r1', dw.SHEET, 'Music'), 'R1 wraps to the song')

    def nogames(self):
        print('a card with music and no games:')
        card = self.tmp / 'nogames/card'
        self.rs.card_dirs(card)
        shutil.copytree(self.card('music') / 'Music/Demo Library', card / 'Music/Demo Library')
        with Run(self, 'nogames', card=card) as r:
            check(r.w.up('systems') and r.w.at('systems', 'MP4') and 'No games yet' not in r.w.drawn(),
                  'music alone shows the MP4 shelf')
            check(r.w.mp4(LIBRARY), "SELECT, and A on the song's tile, open MP4")

    def scraper(self):
        print("the Scraper's page:")
        with Run(self, 'scraper', {'ZYPEROS_SCRAPER_TEST': 'wait=120000'}) as r:
            if check(r.w.up() and dw.until(lambda: r.w.state().get('screen')), 'the page is up'):
                r.there_and_back('the Scraper')

    def media(self):
        print('Cover and Video:')
        with Run(self, 'media') as r:
            w = r.w
            w.up('systems')
            w.step('a', 'games')
            w.press('x')
            ok = dw.until(lambda: not w.at('games')) and w.to('down', 'Cover and Video')
            if check(ok and w.step('a', 'Cover and Video'), 'X on a game, and its Cover and Video'):
                w.press('select')
                # Two answers after the let-go: the pass that read it is over
                w.state()
                w.state()
                check(w.at('Cover and Video'), 'SELECT stays on it')

    def favorite(self):
        print("Y in a game's details:")
        card = self.card('favorite')
        library = card / 'shared/.zyperos/library.db'
        env = self.desk.card_env(card, None)
        subprocess.run([str(self.binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            db.execute("INSERT OR REPLACE INTO settings (key, value) VALUES ('home.all', 'on')")
        # A game played, for Recents
        rom = sorted(p for p in (card / 'Roms/NES').iterdir() if p.is_file())[0].name
        now = int(time.time()) - 3600
        with closing(sqlite3.connect(library)) as db, db:
            db.execute('INSERT INTO settings (key, value) VALUES (?, ?)', (f'sess.{now}.1.NES\t{rom}', '600\tquit'))

        def marked():
            with closing(sqlite3.connect(library)) as db:
                return [k for k, in db.execute("SELECT key FROM settings WHERE key LIKE 'fav.%' ORDER BY key")]
        with Run(self, 'favorite', card=card) as r:
            w = r.w
            if not check(w.up('systems') and not marked(), 'the home is up, with no favorite on the card'):
                return

            def details(shelf, tag):
                """The first game's details on the shelf of `tag`, from the home"""
                ok = w.to('left', tag, 'systems', most=40) and w.step('a', 'games')
                w.press('x')
                ok = ok and dw.until(lambda: w.state().get('screen') not in ('games', 'systems', '', None))
                page = w.state().get('screen')
                check(ok, f'{shelf}: X opens its details ("{page}")')
                return page if ok else None

            def turns(key, page, on, what):
                was = marked()
                w.press(key)
                ok = dw.until(lambda: len(marked()) == len(was) + (1 if on else -1), 5)
                return check(ok and w.at(page, 'Favorite'), f'{what} ({len(was)} favorites, then {len(marked())}; on "{w.state().get("focus")}")')

            page = details("a system's shelf", 'PS1')
            if not page or not check(w.to('up', 'Delete Game', page), 'the cursor on Delete Game, its last row') or \
                    not turns('y', page, True, 'Y marks it, the cursor on Favorite'):
                return
            turns('a', page, False, 'A on the row takes the mark off')
            turns('y', page, True, 'Y marks it again')
            check(w.step('b', 'games') and w.step('b', 'systems'), 'B, and B: the home')
            for shelf, tag in (('Recents', 'RECENT'), ('All Games', 'ALL')):
                page = details(shelf, tag)
                if page:
                    turns('y', page, True, 'Y marks it')
                    turns('y', page, False, 'and Y again takes the mark off')
                    check(w.step('b', 'games') and w.step('b', 'systems'), 'B, and B: the home')
            page = details('Favorites', 'FAV')
            if page:
                turns('y', page, False, 'Y takes the mark off')
                check(w.step('b', 'systems') and not marked(), 'B: the home, as Favorites has no game left')

    def transfer(self):
        print('File Transfer:')
        x = module('xferopen_check', ROOT / 'tools/xferopen-check.py')
        root = self.tmp / 'cable'
        x.cable(root, True, 'configured', True, True)
        with Run(self, 'transfer', {'ZYPEROS_DESK_CABLE': root, 'ZYPEROS_DESK_CABLE_DELAY_MS': 0}) as r:
            w = r.w
            if not check(w.up() and dw.cable_told(w), 'a computer is on the cable'):
                return
            check(r.said('desk: a toast stands: ' + dw.TOLD) and w.step('select', dw.SHEET, dw.USB)
                  and w.step('b', 'systems'), 'the visible Files hint takes SELECT directly to USB')
            # From MENU's row: SELECT opens nothing on a page the sheet opened.
            # No usbdrive in this image, so the row asks nothing
            ok = (w.leaves('menu') and w.tab('Connections') and
                  w.to('down', 'USB File Transfer', 'Connections', most=16))
            w.press('a')
            if not check(ok and r.said("xfer: the page's first frame"), 'its page is up'):
                return
            dw.until(lambda: w.at(None, 'the way in'))
            port = self.port(w)

            def answers(what, up):
                c = http.client.HTTPConnection('127.0.0.1', port, timeout=dw.CEILING)
                try:
                    c.request('GET', '/')
                    status = c.getresponse().status
                except OSError as e:
                    status = e
                finally:
                    c.close()
                check(isinstance(status, int) and up(), f'it answers a browser under {what} ({status})')
            r.there_and_back('File Transfer', lambda: answers('MP4', lambda: w.at(LIBRARY)))
            # MENU+L2 over the page: the lock's loop has the pad, and the
            # transfer is served from there
            dw.ask(r.sock, 'press menu')
            dw.until(lambda: 'menu' in w.state().get('held', []))
            w.press('l2')
            locked = r.said("lock: locked (MENU's chord)")
            dw.ask(r.sock, 'release menu')
            if check(locked, 'MENU+L2 locks over it'):
                answers('the lock', lambda: 'lock: unlocked' not in w.text())
                dw.ask(r.sock, 'press select+start')
                check(r.said('lock: unlocked'), 'SELECT and START held open it')
                dw.ask(r.sock, 'release select+start')
                check(dw.until(lambda: w.state().get('cursor') == -1) and LIBRARY != w.state().get('screen'),
                      'the page is there again')
            check('xfer: closed' not in w.text(), 'and it was not closed')

    def addtransfer(self):
        """File Transfer from Add your games' page, hidden with MENU: what is
        opened there next stays open"""
        print("File Transfer from Add your games' page:")
        x = module('xferopen_check', ROOT / 'tools/xferopen-check.py')
        root = self.tmp / 'addcable'
        x.cable(root, True, 'configured', True, True)
        with Run(self, 'addtransfer', {'ZYPEROS_DESK_CABLE': root, 'ZYPEROS_DESK_CABLE_DELAY_MS': 0},
                 self.freecard('addtransfer')) as r:
            w = r.w
            if not check(w.up('systems') and dw.cable_told(w), 'a computer is on the cable'):
                return
            for _ in range(10):
                if w.at('systems', 'ADD'):
                    break
                w.press('left')
                w.state()
                w.state()
            if not check(w.step('a', 'add'), 'its page is up'):
                return

            def stays(key, there):
                """`key` opens it, and it is there still after some more passes"""
                w.press(key)
                up = dw.until(there, 5)
                for _ in range(20):
                    w.state()
                return bool(up and there())

            def transfer():
                return w.state().get('screen') != 'add' and w.at(None, 'the way in')
            check(stays('a', transfer), 'A opens File Transfer')
            check(w.step('menu', 'add'), 'MENU hides it: the page')
            check(stays('menu', lambda: w.at('Games')), f"MENU there opens the home's menu ({w.state().get('screen')})")
            if w.at('Games'):
                w.step('b', 'add')
            w.press('a')
            check(dw.until(transfer) and w.step('menu', 'add'), 'A and MENU: opened and hidden once more')
            check(stays('a', transfer), f"A opens it again, and it stays ({w.state().get('screen')})")

    def tiletransfer(self):
        """File Transfer from the USB Cable tile, over a page: it is the page in sight,
        so a run of wrong PINs does not end it, which ends one behind the
        shelf, where nobody reads the PIN"""
        print("File Transfer from the sheet's tile:")
        x = module('xferopen_check', ROOT / 'tools/xferopen-check.py')
        root = self.tmp / 'tilecable'
        x.cable(root, True, 'configured', True, True)
        with Run(self, 'tiletransfer', {'ZYPEROS_DESK_CABLE': root, 'ZYPEROS_DESK_CABLE_DELAY_MS': 0}) as r:
            w = r.w
            if not check(w.up() and dw.cable_told(w), 'a computer is on the cable'):
                return
            w.step('menu', 'Games')
            page = w.state().get('screen')
            if not check(w.step('select', dw.SHEET) and dw.usb_tile(w), f'the USB tile, over MENU ("{page}")'):
                return
            if not check(w.step('a', dw.CABLE, 'Web Portal'), 'A: its list, on Web Portal'):
                return
            w.press('a')
            if not check(r.said("xfer: the page's first frame"), 'its page is up'):
                return
            dw.until(lambda: w.at(None, 'the way in'))
            port = self.port(w)
            wrong = self.wrongpins(port)
            time.sleep(1)
            check(wrong == 10 and 'closed behind the shelf' not in w.text() and not w.at(page),
                  f'{wrong} wrong PINs: its page is still there')

    def renamed(self):
        """A game renamed in the browser, by File Transfer over its Game
        Details: the shelf is in another order, and the page is not about
        whatever game stands in the old one's place (Delete Game is on it)"""
        print('Game Details, and its game renamed from the browser:')
        x = module('xferopen_check', ROOT / 'tools/xferopen-check.py')
        root = self.tmp / 'renamecable'
        x.cable(root, True, 'configured', True, True)
        with Run(self, 'renamed', {'ZYPEROS_DESK_CABLE': root, 'ZYPEROS_DESK_CABLE_DELAY_MS': 0}) as r:
            w = r.w
            if not check(w.up() and dw.cable_told(w), 'a computer is on the cable'):
                return
            w.step('a', 'games')
            w.press('x')
            dw.until(lambda: not w.at('games'))
            game = w.state().get('screen')
            if not check(bool(game) and w.step('select', dw.SHEET) and dw.usb_tile(w), f'the USB tile, over "{game}"'):
                return
            if not check(w.step('a', dw.CABLE, 'Web Portal'), 'A: its list, on Web Portal'):
                return
            w.press('a')
            if not check(r.said("xfer: the page's first frame"), 'its page is up'):
                return
            dw.until(lambda: w.at(None, 'the way in'))
            drawn = w.drawn()
            m = re.search(r'\b\d+\.\d+\.\d+\.\d+:(\d+)|\bzyperos\w*\.local:(\d+)', '\n'.join(drawn))
            port = int(m.group(1) or m.group(2)) if m else 80
            pin = dw.pin(w.sock)
            if not check(len(pin) == 4, 'File Transfer has a PIN'):
                return
            roms = [d for d in self.tmp.glob('renamed/card/*/*/*') if d.is_file() and d.stem.startswith(game.split(' (')[0])]
            if not check(bool(roms), f'the game on the card ({len(roms)})'):
                return

            def ask(way, path, body=b'', cookie=''):
                c = http.client.HTTPConnection('127.0.0.1', port, timeout=dw.CEILING)
                try:
                    c.request(way, path, body, {'Cookie': cookie} if cookie else {})
                    a = c.getresponse()
                    return a.status, (a.getheader('Set-Cookie') or '').split(';')[0], a.read()
                finally:
                    c.close()
            status, cookie, _ = ask('POST', '/api/auth', pin.encode())
            if not check(status == 200, f'the PIN signs a browser in ({status})'):
                return
            f = roms[0]
            q = urllib.parse.quote
            status, _, said = ask('POST', f'/api/rename?p={q(f"roms/{f.parent.name}/{f.name}", safe="")}&to={q("Zz Last" + f.suffix)}', b'', cookie)
            n = re.search(rb'\d+', said)
            done = status == 202 and n and dw.until(
                lambda: ask('GET', f'/api/renamed?n={int(n.group())}', b'', cookie)[2].startswith(b'done'))
            if not check(done, f'the game renamed ({status} {said[:80]})'):
                return
            w.press('b')
            dw.until(lambda: w.at('games') or w.at('Zz Last') or w.at(game))
            now = w.state().get('screen')
            check(now in ('games', 'Zz Last'), f'B: Game Details is on the renamed game, or closed ("{now}")')

    def cable(self):
        """A computer comes onto the cable while a full page is up: a toast says
        so over it and the page stays, and SELECT there opens Quick Settings,
        where USB is available, and closes back to the page"""
        print('A computer on the cable, over a page:')
        x = module('xferopen_check', ROOT / 'tools/xferopen-check.py')
        root = self.tmp / 'latecable'
        x.cable(root, True, 'not attached', False, False)
        (root / 'peer').write_text('none\n')
        with Run(self, 'cable', {'ZYPEROS_DESK_CABLE': root, 'ZYPEROS_DESK_CABLE_DELAY_MS': 0}) as r:
            w = r.w
            ok = w.up('systems') and w.leaves('menu') and w.tab('System') and w.to('down', 'Storage', 'System', most=24)
            if not check(ok and w.step('a', 'Storage'), f'a full page is up ("{w.state().get("screen")}")'):
                return
            x.cable(root, True, 'configured', True, True)
            check(dw.cable_told(w) and w.at('Storage'), f'told of, and the page stays ("{w.state().get("screen")}")')
            check(w.step('select', dw.SHEET) and dw.usb_tile(w), 'SELECT opens the sheet and USB is reachable')
            check(w.step('select', 'Storage') or w.step('b', 'Storage'), f'and back on the page ("{w.state().get("screen")}")')

    def player2(self):
        print('Player 2:')
        g = module('ingame_colors', ROOT / 'tools/ingame-colors-check.py')
        card = self.card('player2')
        folder, tag = 'NES', 'NES'
        rom = sorted(p for p in (card / 'Roms' / folder).iterdir() if p.is_file())[0].name
        g.GAME_TAG, g.GAME_FOLDER, g.GAME = tag, folder, rom
        g.game_left_running(card)
        dsock = Path(tempfile.gettempdir()) / f'zysw-{os.getpid()}-diatom.sock'
        dsock.unlink(missing_ok=True)
        diatom = g.Diatom(dsock)
        try:
            with Run(self, 'player2', {'ZYPEROS_DIATOM_SOCKET': dsock,
                                       'ZYPEROS_DIATOM_PIDFILE': self.tmp / 'player2/diatom.pid'}, card) as r:
                w = r.w
                ok = w.up() and dw.until(lambda: 'PAUSE' in diatom.words() and w.state().get('focus'))
                if not check(ok and w.to('down', 'Player 2') and w.step('a', 'Player 2'), "the in-game menu's Player 2"):
                    return
                told = diatom.words()
                r.there_and_back('Player 2')
                check(diatom.words() == told and r.proc.poll() is None, 'the paused game is told nothing')
                # The same page from Quick Settings' tile: X on it is Quit too
                w.press('b')
                if check(w.step('select', dw.SHEET) and dw.find_tile(w.sock, 'Player 2') and w.step('a', 'Player 2'), 'its tile opens the same page'):
                    w.press('x')
                    check(dw.until(lambda: 'STOP' in diatom.words()) and 'RESUME' not in diatom.words(),
                          'X there quits the game, which does not go on first')
                    check(w.up('systems') or w.at('games'), f'and the shelf is back ({w.state().get("screen")})')
        finally:
            diatom.close()
            dsock.unlink(missing_ok=True)

    def overgame(self):
        """The sheet over a paused game: its tiles work, X opens no page there
        (page_over_game, src/quick.h), and the game is told a new Auto Off"""
        print('Quick Settings over a paused game:')
        g = module('ingame_colors', ROOT / 'tools/ingame-colors-check.py')
        card = self.card('overgame')
        rom = sorted(p for p in (card / 'Roms/NES').iterdir() if p.is_file())[0].name
        g.GAME_TAG, g.GAME_FOLDER, g.GAME = 'NES', 'NES', rom
        g.game_left_running(card)
        helper(card)
        recorder(card)
        g.Diatom.ready = b'READY\tbegins=1\n'
        dsock = Path(tempfile.gettempdir()) / f'zysw-{os.getpid()}-d2.sock'
        dsock.unlink(missing_ok=True)
        diatom = g.Diatom(dsock)
        try:
            with Run(self, 'overgame', {'ZYPEROS_DIATOM_SOCKET': dsock,
                                        'ZYPEROS_DIATOM_PIDFILE': self.tmp / 'overgame/diatom.pid'}, card) as r:
                w = r.w
                ok = w.up() and dw.until(lambda: 'PAUSE' in diatom.words() and w.state().get('focus'))
                menu = w.state().get('screen')
                if not check(ok and w.step('menu', dw.SHEET) and w.step('b', menu) and 'RESUME' not in diatom.words(),
                             'MENU again and B leave the game paused on its menu'):
                    return
                if not check(ok and w.step('select', dw.SHEET), 'SELECT in the in-game menu opens it'):
                    return
                told = diatom.words()
                check(dw.find_tile(w.sock, 'Night Mode'), 'Down and Right to Night Mode')
                w.press('x')
                w.state()
                w.state()
                check(w.at(dw.SHEET, 'Night Mode') and diatom.words() == told, 'X there opens no page, and the game waits')
                self.sharepage(w, 'over the game')
                told = diatom.words()
                if check(dw.find_tile(w.sock, 'Auto Off'), 'the cursor on Auto Off'):
                    w.press('a')
                    check(dw.until(lambda: diatom.words()[len(told):] == ['SETIDLE']), 'Auto Off changed: the game is told')
                told = diatom.words()
                if check(dw.find_tile(w.sock, 'Player 2') and w.step('a', 'Player 2'), 'A on Player 2: its page, over the game'):
                    check(w.step('b', dw.SHEET, 'Player 2') and diatom.words() == told, 'B: the sheet again, on its tile')
                check(w.step('b', menu) and 'RESUME' not in diatom.words(), "B: the game's menu, the game still paused")
                if check(w.step('select', dw.SHEET) and dw.find_tile(w.sock, 'Record Screen'), 'the cursor on Record Screen'):
                    told = diatom.words()
                    w.press('a')
                    check(dw.until(lambda: 'RESUME' in diatom.words()), 'A: the sheet and the menu close, the game goes on')
                    new = diatom.lines[len(told):]
                    check('SETREC\tbegin=1' in new and new.index('SETREC\tbegin=1') < [l.split('\t')[0] for l in new].index('RESUME'),
                          'and records from its first frame, told before it goes on')
        finally:
            diatom.close()
            dsock.unlink(missing_ok=True)

    def report(self):
        print('Report a Bug:')
        # A freeze said at the start: X on the home opens it (src/lastboot.c)
        last = self.tmp / 'lastboot.txt'
        last.write_text('reason=panic\nstage=home\nkernel_time=1834.2\ntime=2026-12-22 10:00:05\n')
        # A handheld's start keeps the launcher's log on the card; with no log
        # at all there is nothing to pack
        card = self.card('report')
        (card / 'userdata/logs').mkdir(parents=True, exist_ok=True)
        (card / 'userdata/logs/zyperos.log').write_text('boot: a start before this one\n')
        with Run(self, 'report', {'ZYPEROS_LASTBOOT_RUN': last}, card) as r:
            w = r.w
            w.up('systems')
            r.said('lastboot: said')
            w.press('x')
            # Wi-Fi is off on the desk, so it asks first: B is Not Now, and
            # the logs go on the card
            dw.until(lambda: w.at(None, 'Turn On Wi-Fi'))
            w.press('b')
            if not check(r.said('report: no way out') and dw.until(lambda: w.at('Report a Bug')), 'its code is up'):
                return
            r.there_and_back('the code')
            if check(w.step('x', 'What It Sends'), 'X is What It Sends'):
                r.there_and_back('What It Sends')
            check(r.said('report: the logs are on the card'), 'and the logs went')

    def mesh(self):
        print('Private Network:')
        card = self.card('mesh')
        kept = card / 'userdata/mesh/meshnet/state.json'
        kept.parent.mkdir(parents=True)
        kept.write_text('a' * 64)
        msock = Path(tempfile.gettempdir()) / f'zysw-{os.getpid()}-mesh.sock'
        with Run(self, 'mesh', {'ZYPEROS_MESHNET': ROOT / 'tools/mesh-fake.py', 'ZYPEROS_MESH_SOCKET': msock,
                                'MESH_FAKE_LOG': self.tmp / 'mesh/fake.log'}, card) as r:
            ok = r.w.up('systems') and r.menu(('Display', 'Sound', 'Connections'), 'Private Network')
            if check(ok and dw.until(lambda: r.w.at('Meshnet')), 'MENU > Connections > Private Network'):
                r.there_and_back('Private Network')
                w = r.w
                w.press('b')

                def on():
                    with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db:
                        got = db.execute("SELECT value FROM settings WHERE key = 'mesh.on'").fetchone()
                    return got is None or got[0] == '1'
                if check(w.step('select', dw.SHEET) and dw.find_tile(w.sock, 'Private Network'), 'its tile, once signed in'):
                    w.press('a')
                    check(dw.until(lambda: not on()), 'A turns it off')
                    w.press('a')
                    check(dw.until(on), 'and on again, still signed in')
                    check(w.step('x', 'Meshnet') and w.step('b', dw.SHEET), 'X is its page, and B the sheet again')
        print("Private Network's sign-in, and File Transfer over it:")
        net = self.tmp / 'net'
        net.touch()
        with Run(self, 'meshcode', {'ZYPEROS_MESHNET': ROOT / 'tools/mesh-fake.py', 'ZYPEROS_MESH_SOCKET': msock,
                                    'MESH_FAKE_LOG': self.tmp / 'meshcode/fake.log', 'ZYPEROS_DESK_NET': net}) as r:
            w = r.w
            ok = w.up('systems') and r.menu(('Display', 'Sound', 'Connections'), 'Private Network')
            if not check(ok and dw.until(lambda: w.at('Meshnet', 'intro')) and w.step('a', 'Meshnet', 'code'), 'the code is up'):
                print(f'       {w.state()}')
                return
            if not check(w.step('select', dw.SHEET) and dw.usb_tile(w) and w.step('a', dw.USB, 'File Transfer')
                         and w.step('a', 'File Transfer', 'Wi-Fi File Transfer'), 'USB > File Transfer > Wi-Fi File Transfer'):
                return
            w.press('a')
            check(r.said("xfer: the page's first frame"), "File Transfer's page is up")
            w.press('b')
            check(dw.until(lambda: w.at('Meshnet', 'intro')), f'B: the sign-in, with no code nobody serves ({w.state().get("focus")})')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    ap.add_argument('--only', help='one page: menuquick, downloads, inmp4, nomusic, music, nogames, scraper, media, favorite, transfer, addtransfer, tiletransfer, renamed, cable, player2, tiles, share, sharegames, sendover, overgame, report, mesh')
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-select-walk: {binary} missing (make native)')
        return 1
    tmp = Path(scratch.folder('zysw-'))
    c = Checks(binary, tmp)
    for page in ('menuquick', 'downloads', 'inmp4', 'nomusic', 'music', 'nogames', 'scraper', 'media', 'favorite', 'transfer', 'addtransfer', 'tiletransfer', 'renamed', 'cable', 'player2', 'tiles', 'share', 'sharegames', 'sendover', 'overgame', 'report', 'mesh'):
        if not args.only or args.only == page:
            getattr(c, page)()
    print('check-select-walk: ' + (f'{len(fails)} FAILED' if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    # main() first: tools/scratch.py sees how a script ends by the sys.exit it
    # puts in place as it makes the folder
    end = main()
    sys.exit(end)
