#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Search page (src/search_page.c, DESIGN.md 11.89) on the host launcher.

    make check-searchpage

In desk mode's dummy window, over its control socket, with freed memory
scribbled over (MallocScribble on a Mac, MALLOC_PERTURB_ on Linux), since a
rename and a delete in a game's details, and a Rescan Folder in MP4 over the
page or over the details, move the games the page is drawn from. The two
searches beside it, MP4's Search and the one over a game's cheats, are walked
from their own row and key, for the keyboard they share with it
(keyboard_search). Every wait is for the screen it leads to
(tools/deskwalk.py)."""
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import fakediatom  # noqa: E402
from PIL import Image  # noqa: E402

BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
GAMES = {'SFC': ('SNES', ['Zebra Racer.sfc', 'Alpha Zone.sfc']),
         'GBA': ('Game Boy Advance', ['Zoo Story.gba', 'Metal.gba']),
         'NES': ('NES', ['Zap.nes'])}
# An album, for SELECT to open MP4 on
SONG = ['../Music/Singer/Album/01 Song.mp3', '../Music/Singer/Album/02 Song.mp3']


def card(base, settings, more=()):
    for d in ('root', 'Roms', 'userdata', 'shared', 'flags'):
        (base / d).mkdir(parents=True)
    rows = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
            if l.startswith('sys|') and l.split('|')[4] in GAMES]
    for folder, files in GAMES.values():
        (base / 'Roms' / folder).mkdir()
        for g in files:
            (base / 'Roms' / folder / g).write_bytes(b'\0' * 4096)
    for g in more:
        (base / 'Roms' / g).parent.mkdir(parents=True, exist_ok=True)
        (base / 'Roms' / g).write_bytes(b'\0' * 4096)
    (base / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    fakediatom.install(base / 'root')
    # Zebra Racer has a resume point
    state = base / 'shared/.zyperos/SNES'
    state.mkdir(parents=True)
    (state / 'Zebra Racer.auto.state').write_bytes(b'x' * 64)
    (state / 'Zebra Racer.sfc.auto.state').write_bytes(b'x' * 64)
    env = os.environ | {'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software',
                        'ZYPEROS_HEADLESS': '1', 'ZYPEROS_ROOT': str(base / 'root'), 'ZYPEROS_CARD': str(base),
                        'ZYPEROS_ROMS': str(base / 'Roms'), 'ZYPEROS_USERDATA': str(base / 'userdata'),
                        'ZYPEROS_SHARED': str(base / 'shared'), 'ZYPEROS_WEB': str(base),
                        'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'), 'MallocScribble': '1',
                        'MallocPreScribble': '1', 'MALLOC_PERTURB_': '85'}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    subprocess.run([str(BIN), '--set', 'tour.done=1'], env=env, cwd=ROOT, check=True, capture_output=True, timeout=60)
    with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev, dev:
        for k, v in settings.items():
            dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', (k, v))
    return env


def given(base):
    """The game Diatom was started on, and whether from its resume point"""
    args = base / 'root/diatom-args.txt'
    if not args.exists():
        return None
    for run in args.read_text().split('--\n'):
        a = run.splitlines()
        if '--rom' in a:
            return Path(a[a.index('--rom') + 1]).name, a
    return None


def say(ok, what):
    """Each step as it is known: a run stopped at its limit says where"""
    print(('ok   ' if ok else 'FAIL ') + what, flush=True)


def walk(name, settings, steps, more=(), left=None):
    """`steps(w, base, ck)` on a launcher of its own; its results. `left(base)`
    leaves a game running on the card, and the launcher is up on its menu"""
    res = []

    def ck(ok, what):
        res.append((bool(ok), f'{name}: {what}'))
        say(*res[-1])

    with tempfile.TemporaryDirectory(prefix='zy-search-') as tmp:
        base = Path(tmp) / 'card'
        env = card(base, settings, more)
        if left:
            left(base)
        sock = Path(tmp) / 'desk.sock'
        # The screen alone: with no GPU, the handheld drawn around it is most
        # of every frame (5 a second with it, 15 to 20 without)
        env |= {'ZYPEROS_DESK_FORCE': '1', 'ZYPEROS_DESK_FRAME': '0', 'ZYPEROS_DESK_SOCK': str(sock),
                'ZYPEROS_FLAG_DIR': str(base / 'flags'), 'ZYPEROS_CTL_DIR': str(base / 'ctl'),
                'ZYPEROS_DIATOM_SOCKET': str(Path(tmp) / 'd.sock'),
                'ZYPEROS_DIATOM_PIDFILE': str(Path(tmp) / 'd.pid')}
        env.pop('ZYPEROS_HEADLESS')
        log = Path(tmp) / 'log'
        with open(log, 'w') as f:
            proc = subprocess.Popen([str(BIN), '--device', 'pixel2'], env=env, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT)
        w = dw.Walk(sock, proc, log)
        try:
            if left:
                ck(w.up('Game'), f'the launcher is up in the game, its menu open ({brief(w)})')
            else:
                ck(w.up('systems'), 'the launcher is up on the home')
            steps(w, base, ck)
            ck(proc.poll() is None, 'the launcher still runs')
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
        if not all(ok for ok, _ in res):
            print(w.text()[-2000:])
    return res


def brief(w):
    s = w.state()
    return [s.get(k) for k in ('screen', 'cursor', 'focus')]


def key(w):
    """The keyboard's key under the focus, ten a row: q 10, z 30"""
    return w.state().get('cursor')


def types_z(w, title, ck):
    """z on the empty keyboard called `title`: from q, two rows down"""
    w.step('down', title, '', lambda: key(w) == 20)
    w.step('down', title, '', lambda: key(w) == 30)
    ck(w.step('a', title, 'z'), 'z typed')


def search(w, ck):
    """MENU > Search Games, z typed"""
    ck(w.step('a', 'Search Games', '', lambda: key(w) == 10), f'A on Search Games opens the keyboard ({brief(w)})')
    types_z(w, 'Search Games', ck)
    ck(w.step('start', 'search'), f'START shows the page ({brief(w)})')


def details(w, base, ck):
    ck(w.step('menu', None, 'Search Games'), 'MENU opens on Search Games')
    search(w, ck)
    # Titles that start with z, A to Z, then the one with a word that does
    ck(w.rows() == ['Zap', 'Zebra Racer', 'Zoo Story', 'Alpha Zone'], 'the best first, A to Z')
    ck(w.to('down', 'Zebra Racer', 'search'), 'Down to Zebra Racer')
    ck(w.step('x', 'Zebra Racer'), f'X opens its details ({brief(w)})')
    ck(given(base) is None, 'and starts nothing')
    ck(w.step('b', 'search', 'Zebra Racer'), 'B comes back to the same game')
    # Rename: a q at the name's end
    w.step('x', 'Zebra Racer')
    ck(w.to('up', 'Rename', 'Zebra Racer'), 'Up to Rename')
    ck(w.step('a', None, 'Zebra Racer', lambda: key(w) == 10), 'A opens the keyboard on its name')
    w.step('a', None, 'Zebra Racerq')
    ck(w.step('start', 'Zebra Racerq'), f'the game renamed ({brief(w)})')
    ck(w.step('b', 'search', 'Zebra Racerq'), f'the page on it by its new name ({brief(w)})')
    # Delete Game: the cursor on the one that took its place
    w.step('x', 'Zebra Racerq')
    ck(w.to('up', 'Delete Game', 'Zebra Racerq'), 'Up to Delete Game')
    w.step('a', 'Delete Game', 'Cancel')
    w.step('right', 'Delete Game', 'Delete')
    ck(w.step('a', 'search', 'Zoo Story'), f'deleted, the page on the next game ({brief(w)})')
    ck(w.state().get('cursor') == 1, 'in the place it had')
    ck(w.step('b', 'Search Games', 'z'), 'B goes back to the keyboard, the query in it')
    # Nothing found: a q after the z
    w.step('a', 'Search Games', 'zq')
    ck(w.step('start', 'search', '') and w.state().get('cursor') == -1,
       f'no game found said on the page ({brief(w)})')
    ck('Try fewer letters, or one word of the name.' in w.drawn(), 'with what to try')
    ck(w.step('b', 'Search Games'), 'B, the keyboard again')


def closes(w, base, ck):
    """B with nothing left to delete closes a search's keyboard, the words
    deleted there not back in it; a name's keyboard stays"""
    w.step('menu', None, 'Search Games')
    search(w, ck)
    ck(w.step('b', 'Search Games', 'z'), 'B on the page: the keyboard, z in it')
    ck(w.step('b', 'Search Games', ''), 'B deletes the z')
    shut = w.step('b', None, 'Search Games')
    ck(shut, f'B with nothing left closes the search ({brief(w)})')
    if not shut:
        return          # each step after it would wait out its ceiling, and the check its limit, with nothing said
    ck(w.step('a', 'Search Games', ''), f'A opens it again, empty ({brief(w)})')
    ck(w.step('b', None, 'Search Games'), f'and B closes it at once ({brief(w)})')
    search(w, ck)
    ck(w.at('search', 'Zap'), f'on Zap ({brief(w)})')
    w.step('x', 'Zap')
    ck(w.to('up', 'Rename', 'Zap'), 'Up to Rename')
    ck(w.step('a', None, 'Zap', lambda: key(w) == 10), 'A opens the keyboard on its name')
    for left in ('Za', 'Z', ''):
        w.step('b', None, left)
    # One more, then a letter: typed only if the keyboard is still there
    w.press('b')
    ck(w.step('a', None, 'q'), f'B on an empty name leaves its keyboard up ({brief(w)})')
    ck(w.step('menu', 'Zap', 'Rename'), f'MENU gives the name up ({brief(w)})')


def mp4_closes(w, base, ck):
    """MP4's Search, a row of its Library: what it finds, and B with nothing
    left to delete back on the Library, the words not in it the next time"""
    ck(w.step('select', 'MP4 / Library'), f'SELECT opens MP4 on its Library ({brief(w)})')
    ck(w.to('down', 'Search', 'MP4 / Library'), f'Down to Search ({brief(w)})')
    ck(w.step('a', 'Search', '', lambda: key(w) == 10), f'A opens the keyboard ({brief(w)})')
    types_z(w, 'Search', ck)
    ck(w.step('start', 'Music / Search') and 'Zulu' in w.state().get('focus', ''),
       f'START shows the song found ({brief(w)})')
    ck(w.step('b', 'Search', 'z'), f'B on it: the keyboard, z in it ({brief(w)})')
    ck(w.step('b', 'Search', ''), 'B deletes the z')
    shut = w.step('b', 'MP4 / Library', 'Search')
    ck(shut, f'B with nothing left closes the search, on the Library ({brief(w)})')
    if not shut:
        return
    ck(w.step('a', 'Search', ''), f'A opens it again, empty ({brief(w)})')
    ck(w.step('b', 'MP4 / Library', 'Search'), f'and B closes it at once ({brief(w)})')
    ck(w.step('b', 'systems'), f'B on the Library: the home ({brief(w)})')


CHEATS = ['Max Cash', 'Zoom Out', 'All Levels Open']


def left_running(base):
    """Zebra Racer as POWER in it leaves it, so the start goes back into it
    with its menu up, and three cheats for it. The stand-in Diatom holds the
    game until it is told to stop"""
    (base / 'root/.playing').write_text('SFC\nZebra Racer.sfc\noff\n')
    (base / 'root/diatom-ends').write_text('held')
    cht = base / 'Cheats/SNES/Zebra Racer.cht'
    cht.parent.mkdir(parents=True)
    cht.write_text(f'cheats = {len(CHEATS)}\n\n' + ''.join(
        f'cheat{i}_desc = "{c}"\ncheat{i}_code = "7E0DBF:0{i}"\ncheat{i}_enable = false\n\n'
        for i, c in enumerate(CHEATS)))


def cheats_closes(w, base, ck):
    """The search over a game's cheats, Y on their list: what it finds, and B
    with nothing left to delete back on the list, every cheat in it again"""
    ck(w.to('down', 'Cheats', 'Game'), f'Down to Cheats ({brief(w)})')
    ck(w.step('a', 'Cheats', CHEATS[0]), f'A opens the list ({brief(w)})')
    ck(w.rows() == CHEATS, 'every cheat in it')
    ck(w.step('y', 'Search', '', lambda: key(w) == 10), f'Y opens the keyboard ({brief(w)})')
    types_z(w, 'Search', ck)
    ck(w.step('start', 'Cheats', 'Zoom Out'), f'START shows the cheat found ({brief(w)})')
    ck(w.rows() == ['Zoom Out'], 'and no other')
    ck(w.step('y', 'Search', 'z'), f'Y again: the keyboard, z in it ({brief(w)})')
    ck(w.step('b', 'Search', ''), 'B deletes the z')
    shut = w.step('b', 'Cheats', CHEATS[0])
    ck(shut, f'B with nothing left closes the search, on the list ({brief(w)})')
    if not shut:
        return
    ck(w.state().get('screen') == 'Cheats' and w.rows() == CHEATS, 'every cheat in it again')
    ck(w.step('y', 'Search', ''), f'Y opens it again, empty ({brief(w)})')
    ck(w.step('b', 'Cheats', CHEATS[0]), f'and B closes it at once ({brief(w)})')
    ck(w.step('b', 'Game', 'Cheats'), f'B on the list: the menu, on Cheats ({brief(w)})')


def starts(key):
    def steps(w, base, ck):
        w.step('menu', None, 'Search Games')
        search(w, ck)
        w.to('down', 'Zebra Racer', 'search')
        w.press(key)
        ck(dw.until(lambda: given(base) is not None), f'{key.upper()} starts a game')
        rom, args = given(base) or ('', [])
        ck(rom == 'Zebra Racer.sfc', f'...Zebra Racer ({rom})')
        ck(dw.until(lambda: w.at('games', 'Zebra Racer')), f'and its shelf is under it ({brief(w)})')
        steps.args = args
    return steps


def lands(w, base, ck):
    w.to('left', 'ALL', 'systems')
    w.step('a', 'games')
    w.step('menu', 'All Games')
    w.to('down', 'Search Games', 'All Games')
    search(w, ck)
    ck(w.to('down', 'Zebra Racer', 'search'), 'Down to Zebra Racer')
    ck(w.step('a', 'games', 'Zebra Racer'), f'A lands on it on All Games ({brief(w)})')
    ck(given(base) is None, 'and starts nothing')


def hidden(w, base, ck):
    """A game of a system turned off the home, from All Games' search: renamed
    past its neighbor, then deleted, and the neighbor's file still there"""
    roms = base / 'Roms/SNES'
    w.to('left', 'ALL', 'systems')
    w.step('a', 'games')
    w.step('menu', 'All Games')
    w.to('down', 'Search Games', 'All Games')
    search(w, ck)
    ck(w.to('down', 'Zebra Racer', 'search'), 'Down to Zebra Racer')
    ck(w.step('x', 'Zebra Racer'), f'X opens its details ({brief(w)})')
    w.to('up', 'Rename', 'Zebra Racer')
    w.step('a', None, 'Zebra Racer', lambda: key(w) == 10)
    w.step('a', None, 'Zebra Racerq')
    ck(w.step('start', 'Zebra Racerq'), f'renamed, its page still on it ({brief(w)})')
    ck((roms / 'Zebra Racerq.sfc').exists(), 'its file renamed')
    ck(w.to('up', 'Delete Game', 'Zebra Racerq'), 'Up to Delete Game')
    w.step('a', 'Delete Game', 'Cancel')
    w.step('right', 'Delete Game', 'Delete')
    ck(w.step('a', 'search'), f'deleted, the page again ({brief(w)})')
    left = sorted(f.name for f in roms.glob('*.sfc'))
    ck(left == ['Alpha Zone.sfc', 'Zebra Racerb.sfc'], f'its file gone and no other ({left})')


def rescan(w, base, ck, gone):
    """SELECT over what is up, and MP4's MENU, Rescan, with `gone` off the
    card since; then B out of MP4, back to what was under it. MP4's shelf says
    nothing to the desk: a press there is waited for as Walk.rows waits, and
    the card read by its line in the log."""
    def reads():
        return w.text().count('scan: MP4 ')

    for g in gone:
        (base / 'Roms' / g).unlink(missing_ok=True)
    was = reads()
    w.press('select')
    w.state()
    w.state()
    ck(w.step('menu', 'MP4'), f"SELECT opens MP4, and MENU its menu ({brief(w)})")
    ck(w.to('down', 'Rescan Folder', 'MP4'), f'Down to Rescan Folder ({brief(w)})')
    w.press('a')
    ck(dw.until(lambda: reads() > was or w.proc.poll() is not None) and reads() > was, 'A reads the card again')
    w.state()
    w.state()
    w.press('b')


GONE = ['NES/Zap.nes', 'SNES/Alpha Zone.sfc']


def under(w, base, ck):
    """The card read again under the page, a system before the game's gone
    and a game before it on its own shelf"""
    w.step('menu', None, 'Search Games')
    search(w, ck)
    ck(w.to('down', 'Zebra Racer', 'search'), 'Down to Zebra Racer')
    rescan(w, base, ck, GONE)
    ck(dw.until(lambda: w.at('search', 'Zebra Racer') and w.state().get('cursor') == 0),
       f'the page searched again, on the same game ({brief(w)})')
    ck(w.rows() == ['Zebra Racer', 'Zoo Story'], 'with the games there are')
    # and with the game under the cursor gone: its place
    rescan(w, base, ck, ['SNES/Zebra Racer.sfc'])
    ck(dw.until(lambda: w.at('search', 'Zoo Story')), f'its game gone, the page on the next ({brief(w)})')
    ck(w.step('b', 'Search Games', 'z'), 'B, the keyboard')
    ck(w.step('start', 'search', 'Zoo Story'), 'and the same query again')
    w.press('a')
    ck(dw.until(lambda: given(base) is not None), 'A starts a game')
    ck((given(base) or ('',))[0] == 'Zoo Story.gba', f'...Zoo Story ({given(base)})')


def under_none(w, base, ck):
    """...under a page that found nothing"""
    w.step('menu', None, 'Search Games')
    search(w, ck)
    w.step('b', 'Search Games', 'z')
    w.step('a', 'Search Games', 'zq')
    ck(w.step('start', 'search', ''), 'no game found')
    rescan(w, base, ck, GONE)
    ck(dw.until(lambda: w.at('search', '')), f'the page still says so ({brief(w)})')
    ck(w.step('b', 'Search Games', 'zq'), 'B, the keyboard')


def under_details(w, base, ck):
    """...under a game's details: the page is the same game's, or closes"""
    w.step('menu', None, 'Search Games')
    search(w, ck)
    w.to('down', 'Zebra Racer', 'search')
    w.step('x', 'Zebra Racer')
    rescan(w, base, ck, GONE)
    ck(dw.until(lambda: w.at('Zebra Racer')), f'still its details ({brief(w)})')
    ck(w.to('up', 'Rename', 'Zebra Racer'), 'Up to Rename')
    w.step('a', None, 'Zebra Racer', lambda: key(w) == 10)
    w.step('a', None, 'Zebra Racerq')
    ck(w.step('start', 'Zebra Racerq'), f'renamed ({brief(w)})')
    ck((base / 'Roms/SNES/Zebra Racerq.sfc').exists(), 'its own file')
    rescan(w, base, ck, ['SNES/Zebra Racerq.sfc'])
    ck(dw.until(lambda: w.at('search', 'Zoo Story')), f'gone from the card, its details close ({brief(w)})')


def under_shelf(w, base, ck):
    """...under the details X opens on a system's own shelf"""
    w.to('left', 'SFC', 'systems')
    w.step('a', 'games')
    ck(w.to('right', 'Zebra Racer', 'games'), f'on Zebra Racer on its shelf ({brief(w)})')
    ck(w.step('x', 'Zebra Racer'), f'X opens its details ({brief(w)})')
    rescan(w, base, ck, ['SNES/Alpha Zone.sfc'])
    ck(dw.until(lambda: w.at('Zebra Racer')), f'still its details ({brief(w)})')
    rescan(w, base, ck, ['SNES/Zebra Racer.sfc'])
    ck(dw.until(lambda: w.at('games', 'Zulu')), f'gone from the card, its details close ({brief(w)})')


MANY = [f'NES/Zed {i:03}.nes' for i in range(240)]


def held(w, base, ck):
    """Down held on a long page of games with covers: every cover is made a
    row's tile by the art workers, none on the frame's thread, which would
    miss a refresh for each (14 ms of the Pixel 2's 16.7)"""
    def tiles():
        return w.state().get('tiles') or [None, None]

    art = base / 'Roms/NES/.media'
    art.mkdir()
    cover = Image.effect_noise((420, 580), 90).convert('RGB')
    cover.save(art / 'Zed 000.png')
    for g in MANY[1:]:
        shutil.copy(art / 'Zed 000.png', art / f'{Path(g).stem}.png')
    w.step('menu', None, 'Search Games')
    search(w, ck)
    ck(dw.until(lambda: (tiles()[1] or 0) >= 4), f'the covers in sight are in ({tiles()})')
    was = tiles()
    dw.ask(w.sock, 'press down')
    ck(dw.until(lambda: (w.state().get('cursor') or 0) > 150),
       f"Down held goes far down ({brief(w)}, {w.state().get('fps')} frames a second)")
    now = tiles()
    dw.ask(w.sock, 'release down')
    ck(now[1] > was[1] + 20, f'covers land while it is held ({was}, then {now})')
    ck(dw.until(lambda: w.state().get('art')), 'and the rest once it is let go')
    ck(tiles()[0] == 0, f"none of them scaled on the frame's thread ({tiles()})")


A, Y = starts('a'), starts('y')
runs = [('details', {}, details), ('B on an empty search', {}, closes),
        ("MP4's Search", {}, mp4_closes, ['../Music/Singer/Album/01 Zulu.mp3', '../Music/Singer/Album/02 Song.mp3']),
        ("A game's cheats", {}, cheats_closes, (), left_running), ('A', {}, A), ('Y', {}, Y), ('All Games', {'home.all': 'on'}, lands),
        ('A hidden system', {'home.all': 'on', 'home.hidden': 'SFC'}, hidden, ['SNES/Zebra Racerb.sfc']),
        ('A rescan under it', {}, under, SONG), ('A rescan under no games', {}, under_none, SONG),
        ('A rescan under details', {}, under_details, SONG),
        ("A rescan under a shelf's details", {}, under_shelf, SONG + ['SNES/Zulu.sfc']),
        ('Down held', {}, held, MANY)]
with ThreadPoolExecutor(len(runs)) as pool:
    res = [r for rs in pool.map(lambda r: walk(*r), runs) for r in rs]


def resumes(steps):
    """Whether RUN had a state to go on from"""
    a = getattr(steps, 'args', [])
    return '--resume' in a and bool(a[a.index('--resume') + 1])


# From its resume point with A, from its beginning with Y
res.append((resumes(A) and not resumes(Y), 'A resumes the game and Y starts it from its beginning'))
say(*res[-1])
bad = [what for ok, what in res if not ok]
# Once more, together, under the launchers' own logs
for what in bad:
    say(False, what)
print(f'{len(bad)} failed' if bad else 'the Search page: ok')
sys.exit(bool(bad))
