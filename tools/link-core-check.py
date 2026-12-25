#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-link-core: the Link Cable on a Game Boy game running on mGBA, and a
game's own core (my decision of 2026-11-27, DESIGN.md 11.72), in desk
mode's launcher on a card of its own, driven as a person would:

  - A game on the Game Boy shelf, which runs on mgba (the shelf's choice),
    has the Link Cable row; A on it asks Restart on Gambatte, Cancel first
    and B the same: nothing changes.
  - Restart: the game stops and starts again on gambatte, and the Link
    Cable page opens over it at once; the database holds gambatte for that
    game alone (core.GB.<file>), the shelf's core is still mgba.
  - On that page, Join and then B: the join stops ("link: off") and the
    tiles come back, the page still open (DESIGN.md 11.72, "B stops");
    B on the tiles closes it and the game goes on.
  - Another Game Boy game still starts on mgba.
  - The first game starts on gambatte again, on its own core.
  - Its details page (X) says gambatte on its Core row; Right steps it to
    the shelf's ("mgba (Shelf's)"), the key gone, and it starts on mgba.
  - After each quit px2-open's status goes from the game to the shelf with
    no screen between: the shelf's first frame after a game is not a screen
    over the shelf, so an open sent as a game ends is never refused as busy.

The cores here are Gambatte built for this computer (tools/gblink-core.sh)
under both names: the launcher's choice is what is checked (its "launch:"
line, and Diatom's dlopen), not mGBA itself. Skips without that core or
SDL2.
"""
import importlib.util, json, os, shutil, socket, sqlite3, subprocess, sys, tempfile, time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
_sp = importlib.util.spec_from_file_location("gblink_desk", ROOT / "tools/gblink-desk.py")
gk = importlib.util.module_from_spec(_sp)
_sp.loader.exec_module(gk)
desk, gbrom = gk.desk, gk.gbrom

fails = []


def ck(ok, what, got=None):
    print(("  ok    " if ok else "  FAIL  ") + what + ("" if ok or got is None else f"  ({got})"))
    if not ok:
        fails.append(what)


def main():
    # GBLINK_CORE, or build-native/gblink's, or the one in this user's cache
    core = os.environ.get("GBLINK_CORE") or subprocess.run(
        ["sh", str(ROOT / "tools/gblink-core.sh"), "--path"], stdout=subprocess.PIPE, text=True).stdout.strip()
    core = Path(core) if core and Path(core).exists() else None
    if not core:
        print("check-link-core: skipped, no Gambatte built for this computer (tools/gblink-core.sh)")
        return 0
    diatom = Path(os.environ.get("GBLINK_DIATOM") or ROOT / "diatom/build/linkcore/diatom")
    if not (ROOT / "build-native/zyperos").exists() or not diatom.exists():
        print(f"check-link-core: skipped, no build-native/zyperos or {diatom} (make check-link-core builds it)")
        return 0
    os.environ["GBLINK_DIATOM"] = str(diatom)
    tmp = Path(tempfile.mkdtemp(prefix="link-core-"))
    (tmp / "cores").mkdir()
    for name in ("gambatte", "mgba"):
        shutil.copyfile(core, tmp / f"cores/{name}_libretro.so")
    card = tmp / "pixel2"
    desk.make_card(card, "pixel2", False)
    gb = card / "Roms/Game Boy"
    gb.mkdir(parents=True, exist_ok=True)
    for f in ("Link One.gb", "Link Two.gb"):
        (gb / f).write_bytes(gbrom.rom())
    env = desk.card_env(card, None)
    env.update(ZYPEROS_DESK_FORCE="1", ZYPEROS_DESK_LINK_CABLE="1", SDL_VIDEODRIVER="dummy",
               SDL_AUDIODRIVER="dummy")
    # A host nobody answers on: nothing in this check says hello
    env.update(ZYPEROS_DESK_LINK_HOST="127.0.0.1", ZYPEROS_DESK_LINK_PORT="56397")
    dp = gk.start_diatom(card, env, tmp)
    sock = Path(tempfile.gettempdir()) / f"link-core-{os.getpid()}.sock"
    ctl = Path(tempfile.gettempdir()) / f"link-core-{os.getpid()}-ctl"
    ctl.mkdir(mode=0o700)
    (tmp / "flags").mkdir()
    env.update(ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(tmp / "flags"), ZYPEROS_CTL_DIR=str(ctl))
    env.pop("ZYPEROS_HEADLESS", None)
    logp = tmp / "launcher.log"
    log = open(logp, "w")
    lp = subprocess.Popen([str(ROOT / "build-native/zyperos"), "--device", "pixel2"], env=env,
                          stdout=log, stderr=subprocess.STDOUT)
    mark = [0]

    def text():
        log.flush()
        return logp.read_text(errors="replace")

    def since():
        return text()[mark[0]:]

    def here():
        mark[0] = len(text())

    def ask(line):
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(20)
        s.connect(str(sock))
        s.sendall((line + "\n").encode())
        out = b""
        while True:
            b = s.recv(4096)
            if not b:
                break
            out += b
        return out.decode()

    def ctlcmd(line):
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(20)
        s.connect(str(ctl / "ctl.sock"))
        s.sendall((line + "\n").encode())
        return s.makefile().readline().strip()

    def tap(key):
        """A press and its let-go. What it does is waited for by `shows`:
        a next key sent by the clock went to the game when the launcher was
        late with the menu, and the check then pressed A one row up"""
        ask(f"tap {key} 100")
        end = time.time() + gk.CEILING
        while time.time() < end and desk_state().get("held"):
            time.sleep(0.02)

    def wait_for(needle, secs):
        end = time.time() + secs
        while time.time() < end:
            if needle in since():
                return True
            time.sleep(0.1)
        return False

    def status():
        return ctlcmd("status")

    def desk_state():
        """desk's `state`: the screen last drawn ("screen", a page's
        heading) and whether the keys go to the game ("game")"""
        return json.loads(ask("state") or "{}")

    def shows(screen, row=None, secs=gk.CEILING):
        """The panel shows `screen`, the cursor on `row`, and the keys are
        its own; False once `secs` are over"""
        end = time.time() + secs
        while time.time() < end:
            st = desk_state()
            if st.get("screen") == screen and row in (None, st.get("focus")) and not st.get("game"):
                return True
            time.sleep(0.02)
        return False

    def drawn():
        st = desk_state()
        return f"{st.get('screen')!r}, on {st.get('focus')!r}, the keys the game's: {st.get('game')}"

    def until_game(secs=gk.CEILING):
        end = time.time() + secs
        while time.time() < end:
            if desk_state().get("game") is True:
                return True
            time.sleep(0.02)
        return False

    def ran():
        """How many games the resident Diatom has started: its first frames'
        line, from which on it reads the keys"""
        return (tmp / "diatom.log").read_text(errors="replace").count("diatom: warmup ")

    def plays(n, secs=gk.CEILING):
        """A game after the first `n` runs and has the keys: a press that
        comes sooner is no one's"""
        end = time.time() + secs
        while time.time() < end:
            if ran() > n:
                return until_game(end - time.time())
            time.sleep(0.02)
        return False

    def until_shelf(secs=10):
        """The states px2-open's status says, one after another, until the
        shelf's. One status is always waiting, so the first moment the
        launcher asks for commands answers it, the game's end included"""
        seen = []
        end = time.time() + secs
        while time.time() < end:
            st = next((f[6:] for f in status().split("\t") if f.startswith("state=")), "?")
            if not seen or seen[-1] != st:
                seen.append(st)
            if st == "shelf":
                break
        return seen

    def quit_to_shelf(what):
        ctlcmd("quit")
        seen = until_shelf()
        ck(seen[-1:] == ["shelf"] and "screen" not in seen,
           f"{what} quit: back to the shelf, no screen on the way", " > ".join(seen))

    def db_core(key):
        with closing(sqlite3.connect(card / "userdata/zyperos.db")) as d, d:
            r = d.execute("SELECT value FROM settings WHERE key=?", (key,)).fetchone()
        return r[0] if r else None

    one, two = f"{gb}/Link One.gb", f"{gb}/Link Two.gb"
    try:
        for _ in range(200):
            if sock.exists() and (ctl / "ctl.sock").exists():
                break
            time.sleep(0.05)
        ck(until_shelf()[-1:] == ["shelf"], "the launcher is on its shelf")
        here()
        n = ran()
        ck(ctlcmd(f"open\tpath={one}").startswith("ok"), "Link One opens")
        ck(wait_for("launch: Game Boy/Link One.gb on mgba", 8), "it starts on mgba, the shelf's choice",
           since()[-300:])
        ck(plays(n), "the game has the keys", drawn())
        # MENU, Link Cable (after Quick Slot), A: the question
        tap("menu")
        ck(shows("Game", gk.FIRST_ROW), "MENU opens its menu", drawn())
        for row in ("Save", "Load", "Quick Slot", gk.LINK_ROW):
            tap("down")
            ck(shows("Game", row), f"Down: {row}", drawn())
        here()
        tap("a")
        ck(shows("Restart on Gambatte", "Cancel") and "now runs on" not in since(),
           "A asks first, Cancel under the cursor: nothing restarted yet", drawn())
        ask(f"shot {tmp}/ask.png")
        tap("b")   # B: Cancel
        ck(shows("Game", gk.LINK_ROW) and "now runs on" not in since() and db_core("core.GB.Link One.gb") is None,
           "B on the question: Cancel, nothing kept, no restart", drawn())
        tap("a")             # the question again, from the row
        ck(shows("Restart on Gambatte", "Cancel"), "A asks again", drawn())
        tap("right")
        ck(shows("Restart on Gambatte", "Restart"), "Right: Restart", drawn())
        here()
        tap("a")             # Restart
        ck(wait_for("link: Link One.gb now runs on gambatte", 6), "Restart: Gambatte this game's own")
        ck(wait_for("launch: Game Boy/Link One.gb on gambatte", 12), "it starts again on gambatte",
           since()[-400:])
        ck(wait_for("On the USB-C cable", 10), "and the Link Cable page opens over it at once",
           since()[-400:])
        ck(db_core("core.GB.Link One.gb") == "gambatte", "the database: core.GB.Link One.gb is gambatte",
           db_core("core.GB.Link One.gb"))
        ck(db_core("core.GB") in (None, "mgba"), "the shelf's core untouched", db_core("core.GB"))
        # B while it waits stops what it started and the tiles come back,
        # the page still open over the paused game (DESIGN.md 11.72, "B
        # stops"); B on the tiles closes the page. B used to close the page
        # at once with the join still going, and only the game's end stopped
        # it ("Bringing the Wi-Fi back" over a game the player had left)
        ck(shows("Link Cable"), "the page has the keys", drawn())
        here()
        tap("a")             # Join: this end of the cable gives the power
        ck(wait_for("link: joining on the cable", 3), "A on Join: it joins and waits", since()[-300:])
        here()
        tap("b")
        off = wait_for("link: off", 3)
        st = desk_state()
        ck(off and st.get("screen") == "Link Cable" and st.get("game") is not True,
           "B while it waits: the join stops, the page stays open on the tiles",
           f"screen {st.get('screen')!r}, game {st.get('game')}, log: {since()[-300:]!r}")
        here()
        tap("b")             # the page closes, the game goes on
        ck(until_game() and "link: off" not in since(), "B on the tiles: the page closes, the game goes on",
           since()[-300:])
        quit_to_shelf("Link One's")
        here()
        n = ran()
        ck(ctlcmd(f"open\tpath={two}").startswith("ok"), "Link Two opens")
        ck(wait_for("launch: Game Boy/Link Two.gb on mgba", 8), "another Game Boy game still starts on mgba",
           since()[-300:])
        ck(plays(n), "the game has the keys", drawn())
        quit_to_shelf("Link Two's")
        here()
        n = ran()
        ctlcmd(f"open\tpath={one}")
        ck(wait_for("launch: Game Boy/Link One.gb on gambatte", 8), "Link One starts on its own gambatte",
           since()[-300:])
        ck(plays(n), "the game has the keys", drawn())
        quit_to_shelf("Link One's own gambatte")
        ck(shows("games", "Link One"), "the shelf has the keys, on Link One", drawn())
        here()
        # Its details page: X on it on the shelf, the Core row first (no scrape)
        tap("x")
        ck(shows("Link One", "Core"), "X: its details, on the Core row", drawn())
        ask(f"shot {tmp}/details-own.png")
        tap("right")
        ck(wait_for("core: Game Boy/Link One.gb goes by its shelf", 3), "Right on its Core row: the shelf's",
           since()[-300:])
        ask(f"shot {tmp}/details-shelf.png")
        ck(db_core("core.GB.Link One.gb") is None, "the key is gone")
        tap("x")
        ck(shows("games", "Link One"), "X again: back on the shelf", drawn())
        here()
        n = ran()
        ctlcmd(f"open\tpath={one}")
        ck(wait_for("launch: Game Boy/Link One.gb on mgba", 8), "and it starts on the shelf's mgba again",
           since()[-300:])
        ck(plays(n), "the game has the keys", drawn())
        ctlcmd("quit")
        keep = os.environ.get("LINK_CORE_KEEP")
        if keep:
            os.makedirs(keep, exist_ok=True)
            for f in ("ask.png", "details-own.png", "details-shelf.png", "launcher.log"):
                if (tmp / f).exists():
                    shutil.copy(tmp / f, keep)
    finally:
        for p in (lp, dp):
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(5)
                except subprocess.TimeoutExpired:
                    p.kill()
        shutil.rmtree(ctl, ignore_errors=True)
        if fails:
            print(f"check-link-core: the launcher's log in {logp}")
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f"check-link-core: {len(fails)} failed")
        return 1
    print("check-link-core: the Link Cable on mGBA asks, restarts the game on Gambatte for it alone and "
          "opens its page, where B stops a join and keeps the page open; the game's Core row takes it "
          "back to the shelf's")
    return 0


if __name__ == "__main__":
    sys.exit(main())
