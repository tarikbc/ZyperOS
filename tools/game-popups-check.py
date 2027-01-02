#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-game-popups: Pop-ups in This Game, the row over the list of the
in-game menu's Achievements tab (DESIGN.md 11.46, src/cheevos.h): All, Unlocks
Only or Off for one game with the game running, and no other game's.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window, started back into a game against check-lstick-tab's stand-in Diatom,
on the README's demonstration card with two Game Boy games and their sets. Its
sounds go to a file (SDL's disk output), and every one on the card but the
unlock's is silence, so anything heard is an unlock (src/uisound.h: the other
achievement notices have no sound over a game). Then, one start after another:
  - the first game: L1 to the tab, on its first achievement; Up, the row;
    Right goes All, Unlocks Only, Off and round to All, each kept in the
    library (cheevos.popups.GB.<file>, no key for what every game has), Left
    the other way; A opens the three on the one the row says, B leaves it as
    it was and A on Off puts it Off. The game goes on and two achievements
    unlock and one counts: no pop-up (OVERLAY), not the count of the set
    either, no sound, and both unlocks in the library, still owed to the
    account as any other;
  - the same game at the next start, after a power cut: still Off, an unlock
    the same. Unlocks Only, with no start between: a count moving has no
    pop-up, and the next unlock has its own and its sound;
  - the other game, the first one Off: its set as it starts, and its unlock
    with its sound;
  - both kinds Off for every game: All for this game alone, and a count
    moving and an unlock are said;
  - Progress Pop-ups Off for every game: the row says Unlocks Only, and All
    is this game's own;
  - Achievement Pop-ups Off for every game: the row says Progress, A
    opens the three on All, and Left goes to All;
  - a game with no set on the card: the tab's sentence and no row.
Every wait is for an event (tools/deskwalk.py), never a time.

    python3 tools/game-popups-check.py          (make check-game-popups, after make native)
    python3 tools/game-popups-check.py --binary PATH    another launcher's walk
"""
import argparse
import array
import importlib.machinery
import importlib.util
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import scratch  # noqa: E402

ROW = 'Pop-ups in This Game'
GAME, OTHER, BARE = 'Popups Test.gb', 'Another Test.gb', 'No Set Test.gb'
KEY = f'cheevos.popups.GB.{GAME}'
UNLOCKS, STEPS = 'cheevos.popups', 'cheevos.progress'   # the two rows for every game
# Each set: its game's number, and its achievements
SETS = {GAME: (2001, ['First Step', 'Second Step', 'Third Step', 'Fourth Step', 'Hundred Coins', 'The End']),
        OTHER: (2002, ['Another First', 'Another Second'])}
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    mod = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(mod)
    return mod


lt = module('lstick_tab_check', ROOT / 'tools/lstick-tab-check.py')
until, setting, put = lt.dw.until, lt.setting, lt.put


class Play:
    """A start back into `game`, its menu up, and what it says over it"""

    def __init__(self, at, card, game, name):
        self.sound = at.tmp / f'{name}.raw'
        self.name, self.game, self.lib = name, game, card / 'shared/.zyperos/library.db'
        lt.left_running(card, 'GB', 'Game Boy', game)
        self.s = lt.Start(at.binary, at.desk, at.tmp, card, 'pixel2', name,
                          env={'SDL_AUDIODRIVER': 'disk', 'SDL_DISKAUDIOFILE': str(self.sound)})
        self.w = self.s.walk

    def __enter__(self):
        check(self.s.paused(), f'{self.name}: the start goes back into the game, the menu up')
        return self

    def __exit__(self, kind, e, _):
        self.s.stop()
        if kind and issubclass(kind, OSError):
            check(False, f'{self.name}: the launcher answered its socket ({e})')
            return True

    def value(self, want, how):
        """What the library keeps for the first game"""
        check(until(lambda: setting(self.lib, KEY) == want, 10),
              f'{self.name}: {how} ({KEY} {setting(self.lib, KEY)})')

    def go_on(self):
        """B: the game goes on"""
        n = self.s.diatom.words().count('RESUME')
        self.since = len(self.s.diatom.lines)
        self.w.press('b')
        check(until(lambda: self.s.diatom.words().count('RESUME') > n, 10), f'{self.name}: B: the game goes on')

    def heard(self):
        pcm = array.array('h')
        if self.sound.exists():
            got = self.sound.read_bytes()
            pcm.frombytes(got[:len(got) // 2 * 2])
        return any(pcm)

    def said(self):
        """The pop-ups shown since the game went on"""
        return [x for x in self.s.diatom.lines[self.since:] if x.startswith('OVERLAY\tpath=')]

    def unlock(self, n):
        """The game's n-th achievement, kept in the library"""
        number = SETS[self.game][0]
        self.s.diatom.push(f'CHEEVO\tid={number * 10 + n}\tstate=unlocked')
        key = f'chv.{number}.{number * 10 + n}'
        check(until(lambda: (setting(self.lib, key) or '').startswith('p\t'), 10),
              f'{self.name}: achievement {n} is kept, owed to the account ({setting(self.lib, key)!r})')

    def count(self, n, value):
        number = SETS[self.game][0]
        self.s.diatom.push(f'CHEEVO\tid={number * 10 + n}\tstate=progress\tvalue={value}\ttarget=100\t'
                           f'text={value}/100')

    def shows(self, n, what, sound=False):
        check(until(lambda: len(self.said()) >= n, 20), f'{self.name}: {what}: its pop-up ({len(self.said())} of {n})')
        if sound:
            check(until(self.heard, 10), f'{self.name}: and its sound')

    def quiet(self, what):
        """The menu again, which the launcher opens after all it was sent"""
        heard = self.heard()
        self.s.diatom.push('PAUSED')
        up = until(lambda: self.w.at('Achievements'), 20)
        check(up, f'{self.name}: MENU: the menu again, on the tab it was left on')
        check(not self.said(), f'{self.name}: {what}: no pop-up ({self.said()})')
        check(not heard, f'{self.name}: and no sound')


def unlock_alone(to):
    """The card's interface sounds, each but the unlock's as long as it is
    and silent"""
    shutil.copytree(ROOT / 'design/sounds', to)
    for wav in to.glob('*/*.wav'):
        if wav.name != 'achievement.wav':
            got = wav.read_bytes()
            at = got.index(b'data') + 8
            wav.write_bytes(got[:at] + bytes(len(got) - at))


class Bench:
    def __init__(self, binary, desk, tmp, base):
        self.binary, self.desk, self.tmp, self.base = binary, desk, tmp, base

    def card(self, name):
        card = self.tmp / name
        shutil.copytree(self.base, card, symlinks=True)
        sets = card / 'Roms/Game Boy/.cheevos'
        sets.mkdir(parents=True, exist_ok=True)
        for game, (number, titles) in SETS.items():
            (sets / (Path(game).stem + '.set')).write_text(
                f'#! zyperos-cheevos 2\tgame={number}\tconsole=4\ttitle={Path(game).stem}\n' + ''.join(
                    f'#:\t{number * 10 + i}\t5\t{title}\tDo it.\t\n{number * 10 + i}\t0xH00{i:02x}=1\n'
                    for i, title in enumerate(titles, 1)))
        return card


def to_row(p):
    """From the game's own tab to the row"""
    ok = p.w.step('l1', 'Achievements', 'First Step')
    check(ok, f'{p.name}: L1: the Achievements tab, on its first achievement ({p.w.state().get("focus")})')
    ok = p.w.step('up', 'Achievements', ROW)
    return check(ok, f'{p.name}: Up: {ROW} ({p.w.state().get("focus")})')


def pick(p, on, downs, key):
    """A on the row: its list, the cursor on `on`; Down to each of `downs`,
    and `key` closes it"""
    check(p.w.step('a', ROW, on), f'{p.name}: A: its list, on {on} ({p.w.state().get("focus")})')
    for focus in downs:
        check(p.w.step('down', ROW, focus), f'{p.name}: Down: {focus} ({p.w.state().get("focus")})')
    check(p.w.step(key, 'Achievements', ROW), f'{p.name}: {key}: the tab again, on the row')


def first_game(at):
    """The row turned with the game running, kept, and turned again"""
    card = at.card('one')
    with Play(at, card, GAME, 'off') as p:
        if to_row(p):
            for key, want in (('right', 'unlocks'), ('right', 'off'), ('right', None),
                              ('left', 'off'), ('left', 'unlocks')):
                p.w.press(key)
                p.value(want, f'{key}: {want or "what every game has, and the key goes"}')
            pick(p, 'Unlocks Only', ['Off'], 'b')
            p.value('unlocks', 'B in the list leaves it')
            pick(p, 'Unlocks Only', ['Off', 'All'], 'a')
            p.value(None, 'A on All')
            pick(p, 'All', ['Unlocks Only', 'Off'], 'a')
            p.value('off', 'A on Off')
        p.go_on()
        p.unlock(1)
        p.count(5, 74)
        p.unlock(2)
        p.quiet('Off, two unlocks, a count and the set')
    with Play(at, card, GAME, 'again') as p:
        p.value('off', 'after a power cut, still Off')
        check(p.w.step('l1', 'Achievements', 'First Step'), f'{p.name}: the tab')
        p.go_on()
        p.unlock(3)
        p.quiet('Off from the start')
        # The tab keeps its place, as every tab does while the game runs
        if not check(p.w.to('up', ROW, 'Achievements'), f'{p.name}: up to {ROW}'):
            return
        p.w.press('left')
        p.value('unlocks', 'Left: Unlocks Only')
        p.go_on()
        p.count(5, 75)
        p.quiet('Unlocks Only, a count moving')
        p.go_on()
        p.unlock(4)
        p.shows(1, 'Unlocks Only, with no start between: an unlock', sound=True)


def other_game(at):
    card = at.card('two')
    lib = card / 'shared/.zyperos/library.db'
    put(lib, KEY, 'off')
    with Play(at, card, OTHER, 'other') as p:
        p.go_on()
        p.shows(1, 'another game, its set as it starts')
        p.unlock(1)
        p.shows(2, 'and its unlock', sound=True)


def every_game(at, name, off, says, on, key, then=None):
    """A start with the kinds `off` Off for every game: what the row says
    with nothing chosen, the choice its list opens on, and `key` from there
    to All"""
    card = at.card(name)
    for k in off:
        put(card / 'userdata/zyperos.db', k, 'off')
    with Play(at, card, GAME, name) as p:
        if to_row(p):
            check(until(lambda: says in p.w.drawn(), 10), f'{p.name}: the row says {says}')
            pick(p, on, [], 'b')
            check(setting(p.lib, KEY) is None, f'{p.name}: and keeps nothing')
            p.w.press(key)
            p.value('all', f'{key}: All, for this one alone')
        if then:
            then(p)
        check(all(setting(card / 'userdata/zyperos.db', k) == 'off' for k in off),
              f'{p.name}: every game stays as it was')


def every_games(at):
    def both_said(p):
        p.go_on()
        p.count(5, 74)
        p.unlock(1)
        # The set as it starts is not here: every game was Off at the start
        p.shows(2, 'a count moving and an unlock', sound=True)

    every_game(at, 'all-off', (UNLOCKS, STEPS), 'Off', 'Off', 'right', both_said)
    every_game(at, 'steps-off', (STEPS,), 'Unlocks Only', 'Unlocks Only', 'left')
    every_game(at, 'unlocks-off', (UNLOCKS,), 'Progress', 'All', 'left')


def no_set(at):
    with Play(at, at.card('four'), BARE, 'no-set') as p:
        ok = p.w.step('l1', 'Achievements')
        rows = p.w.rows() if ok else []
        check(ok and len(rows) == 1 and ROW not in rows, f'{p.name}: the tab\'s sentence, and no row ({rows})')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-game-popups: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zyperos-gamepopups-'))
    try:
        base = tmp / 'base'
        rs.demo_card(base, None, {'artwork': {}})
        unlock_alone(base / 'ZyperOS/res/sounds')
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=desk.card_env(base, None), check=True,
                       stdout=subprocess.DEVNULL)
        at = Bench(binary, desk, tmp, base)
        for walk in (first_game, other_game, every_games, no_set):
            walk(at)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-game-popups: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a game\'s pop-ups chosen in its own menu: Off, nothing said and nothing heard over it, its '
          'unlocks kept and owed, still Off at the next start; Unlocks Only, no count moving and the unlock '
          'with its sound, at once; no other game changed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
