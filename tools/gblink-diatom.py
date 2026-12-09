#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Link Cable on two Diatoms: Diatom's desktop build and Gambatte, with
mk/patches/gambatte-link.patch, built for this computer, each Diatom told
its side as the launcher tells it (src/link.c's link_opt_lines: the port,
the server's twelve digits, the pause (both say "pause", so a menu on one
pauses both), the numbers (both say "numbers", so a transfer made again is
never taken twice) and the mode, as SETOPT over the paused game),
and tools/gblink-rom.py's test ROM in both. What crossed is read off each
game's own screen (SAVE's preview=, the frame as Diatom has it).

    python3 tools/gblink-diatom.py check [--core C] [--diatom D]
        both on this computer, over 127.0.0.1; exit 0 when:
          A  START on the server's side: both screens say PASS (16 good
             bytes on each clock, none bad) within 30 s
          B  each side's count on one clock is the other's on the other
             (the same transfers), and what one sent last is what the
             other got last, give or take the transfer in flight
          C  the menu open on the client for 3 s (PAUSE, as the launcher's
             in-game menu): the server's game is held (PAUSED for=link)
             within a second and stays held, says LINKBACK within a second
             of the client's RESUME and goes on at its own RESUME (this
             script the launcher), no byte goes bad, and the counts go on
          D  the cable pulled (the client's link runs through a stand-in
             cable on 127.0.0.1 that can be pulled): both games held for
             the link lost (PAUSED for=linklost) within a second; Link
             Again on both (the link's options again, as the link screen
             sends them, then RESUME): both go on where they were, no byte
             bad (none read as 0xFF, none made twice) and the counts go on
          E  the client's game ends (STOP): the server's held for the link
             lost within a second; Keep Playing (the mode off, as
             link_stop sends it, then RESUME): it runs alone, a save works,
             and it is never held again
        skips (exit 0, "skipped") with no core built for this computer:
        tools/gblink-core.sh builds it

    python3 tools/gblink-diatom.py join HOST [--core C] [--diatom D]
        this computer as the joiner of a Pixel 2 that hosts (Link Cable,
        Host): the launchers' hello on port 56399 (src/link.h), saying
        "pause numbers", Diatom the client of HOST's Gambatte once welcomed
        (the pause on if the welcome says "pause" too, the numbers if it
        says "numbers"), a beat every half
        second, bye at the end; a menu on the Pixel 2 holds the game here
        until it goes on (PAUSED for=link, LINKBACK, RESUME); the Pixel 2's
        game gone holds it too (PAUSED for=linklost), and it goes on alone
        (Keep Playing). In a window: Enter is START, arrows the d-pad, Z
        and X are B and A. Ctrl-C ends it.

The core is GBLINK_CORE, or build-native/gblink/gambatte_libretro.{dylib,so},
or the one tools/gblink-core.sh built into this user's cache. Diatom is diatom/build/gblink/diatom (make
check-gblink builds it there).
"""
import argparse, os, random, select, shutil, signal, socket, struct, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import importlib.util
_spec = importlib.util.spec_from_file_location("gblink_rom", os.path.join(ROOT, "tools", "gblink-rom.py"))
gbrom = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gbrom)

GAME_PORT, BEAT_PORT = "56400", 56399          # src/link.h
MODE = {"off": "Not Connected", "server": "Network Server", "client": "Network Client"}


def free_port(but=None):
    """A game port free on 127.0.0.1 now, for a core's server of this run's:
    one of the 21 Gambatte offers (56400 to 56420, its option's values,
    which Diatom holds a SETOPT to), tried in a random order. Gambatte's
    server listens on the port it is given and says none back, so the port
    is found first. Two runs at once (two worktrees' gates) then do not
    share one: with 56400 for both, one run's client met the other's server
    and its own server could not bind"""
    ports = [p for p in range(56400, 56421) if p != but]
    random.shuffle(ports)
    for port in ports:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        try:
            s.bind(("127.0.0.1", port))
            return port
        except OSError:
            continue
        finally:
            s.close()
    raise SystemExit("gblink: no game port free in 56400 to 56420")


def opt_lines(role, addr, port=GAME_PORT, pause=True, numbers=True):
    """src/link.c's link_opt_lines: the port, the address's twelve digits,
    the pause (HOLD and GO, when both launchers say "pause"), the numbers
    (numbered transfers, when both say "numbers") and the mode last; off is
    the mode alone"""
    out = []
    if role != "off":
        octs = [int(x) for x in addr.split(".")]
        assert len(octs) == 4 and all(0 <= o <= 255 for o in octs), addr
        digits = "".join(f"{o:03d}" for o in octs)
        out.append(f"SETOPT\tkey=gambatte_gb_link_network_port\tvalue={port}")
        out += [f"SETOPT\tkey=gambatte_gb_link_network_server_ip_{k + 1}\tvalue={d}"
                for k, d in enumerate(digits)]
        out.append(f"SETOPT\tkey=gambatte_gb_link_pause\tvalue={'enabled' if pause else 'disabled'}")
        out.append(f"SETOPT\tkey=gambatte_gb_link_numbers\tvalue={'enabled' if numbers else 'disabled'}")
    out.append(f"SETOPT\tkey=gambatte_gb_link_mode\tvalue={MODE[role]}")
    return out


def default_core():
    """GBLINK_CORE, or build-native/gblink's, or the one in this user's cache
    (tools/gblink-core.sh --path)"""
    if os.environ.get("GBLINK_CORE"): return os.environ["GBLINK_CORE"]
    r = subprocess.run(["sh", os.path.join(ROOT, "tools", "gblink-core.sh"), "--path"],
                       stdout=subprocess.PIPE, text=True)
    return r.stdout.strip() or None


def read_bmp(path):
    """A 24-bit BMP as Diatom writes it (bmp_encode): w, h, luminance(x, y)"""
    with open(path, "rb") as f: b = f.read()
    if b[:2] != b"BM": return None
    off = struct.unpack_from("<I", b, 10)[0]
    w, h = struct.unpack_from("<ii", b, 18)
    bpp = struct.unpack_from("<H", b, 28)[0]
    if bpp != 24: return None
    flip, h = h > 0, abs(h)
    row = (w * 3 + 3) & ~3

    def lum(x, y):
        yy = h - 1 - y if flip else y
        o = off + yy * row + x * 3
        return b[o] * 0.11 + b[o + 1] * 0.59 + b[o + 2] * 0.30
    return w, h, lum


def screen(path):
    """The test ROM's screen as {label: value}, and its rows"""
    got = read_bmp(path)
    if not got: return None, None
    rows = gbrom.screen_rows(got[2], got[0], got[1])
    if not rows: return None, None
    v = {}
    for r in (r.strip() for r in rows):
        for label in ("INT TX", "INT OK", "EXT TX", "EXT OK", "BAD", "LAST RX", "LAST TX"):
            if r.startswith(label):
                try: v[label] = int(r[len(label):].strip(), 16)
                except ValueError: v[label] = None
    v["ROLE"] = rows[3][7:].strip() if len(rows) > 3 else ""
    v["STATUS"] = rows[16].strip() if len(rows) > 16 else ""
    return v, rows


class Diatom:
    """One Diatom on its own socket, a game in it"""
    def __init__(self, name, binary, tmp, env_extra=None, visible=False):
        self.name, self.tmp = name, os.path.join(tmp, name)
        os.makedirs(self.tmp, exist_ok=True)
        # Short: a Unix socket's path is capped near 104 bytes
        self.sock_path = f"/tmp/gblink-{os.getpid()}-{name}.sock"
        if os.path.exists(self.sock_path): os.unlink(self.sock_path)
        env = dict(os.environ)
        if not visible:
            env.update(SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy")
        env.update(env_extra or {})
        self.log = open(os.path.join(self.tmp, "diatom.log"), "w")
        self.p = subprocess.Popen([binary, "--socket", self.sock_path, "--save", self.tmp,
                                   "--system", self.tmp], env=env,
                                  stdout=self.log, stderr=subprocess.STDOUT)
        for _ in range(200):
            if os.path.exists(self.sock_path): break
            time.sleep(0.05)
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(self.sock_path)
        self.buf = b""
        self.shots = 0
        self.exited = False         # its game stopped already

    def send(self, line):
        self.s.sendall((line + "\n").encode())

    def wait(self, prefix, timeout):
        end = time.time() + timeout
        self.s.settimeout(0.1)
        while time.time() < end:
            while b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1)
                l = l.decode(errors="replace")
                if l.startswith(prefix): return l
            try:
                d = self.s.recv(65536)
            except socket.timeout:
                continue
            if not d: return None
            self.buf += d
        return None

    def run(self, core, rom):
        self.send(f"RUN\tcore={core}\trom={rom}\tpreview={self.tmp}/pause.bmp")
        return self.wait("RUNNING", 10) is not None

    def lines(self):
        """The lines Diatom said so far, without waiting"""
        self.s.settimeout(0)
        try:
            while True:
                d = self.s.recv(65536)
                if not d: break
                self.buf += d
        except (BlockingIOError, socket.timeout):
            pass
        out = []
        while b"\n" in self.buf:
            l, self.buf = self.buf.split(b"\n", 1)
            out.append(l.decode(errors="replace"))
        return out

    def link(self, role, addr, port=GAME_PORT, pause=True, numbers=True):
        """As the launcher does it: over the paused game"""
        self.send("PAUSE")
        if not self.wait("PAUSED", 5): return False
        ok = True
        for l in opt_lines(role, addr, port, pause, numbers):
            self.send(l)
            ok = ok and (self.wait("OPTSET", 3) or "").endswith(l.split("\t")[1][4:])
        self.send("RESUME")
        return ok

    def look(self):
        """The game's screen now, read off a quick save's preview"""
        self.shots += 1
        st, pic = f"{self.tmp}/look{self.shots}.state", f"{self.tmp}/look{self.shots}.bmp"
        self.send(f"SAVE\tpath={st}\tpreview={pic}")
        if not self.wait("SAVED", 10) or not os.path.exists(pic): return None, None
        return screen(pic)

    def end(self):
        try:
            if not self.exited:
                self.send("STOP"); self.wait("EXIT", 5)
            self.send("QUIT")
            self.p.wait(5)
        except Exception:
            pass
        if self.p.poll() is None:
            self.p.kill(); self.p.wait()
        try: os.unlink(self.sock_path)
        except OSError: pass


class Cable:
    """A cable between the client's core and the server's, that can be
    pulled: on 127.0.0.1:port, each connection passed to the server's core
    on to_port, the link's two-byte units both ways. A pull passes no new
    transfer (a unit whose second byte is not 128, the slave's answer) and
    lets an answer still on its way through, then closes both ends: each
    core reads the end of its link, as it does once its launcher cuts its
    socket for the cable out. An answer lost on its way is the one case
    the hold cannot mend (the transfer is made again, twice for the slave's
    game); this cable never loses one."""
    def __init__(self, port, to_port):
        self.ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.ls.bind(("127.0.0.1", port))
        self.ls.listen(4)
        self.to, self.pairs, self.bufs = to_port, [], {}
        self.pulling, self.pull_at, self.done = False, None, False
        self.pulled = threading.Event()
        self.t = threading.Thread(target=self.loop, daemon=True)
        self.t.start()

    def close_pair(self, pair):
        for x in pair:
            self.bufs.pop(x, None)
            try: x.close()
            except OSError: pass
        if pair in self.pairs: self.pairs.remove(pair)

    def loop(self):
        while not self.done:
            socks = [self.ls] + [x for pair in self.pairs for x in pair]
            try: r, _, _ = select.select(socks, [], [], 0.02)
            except (OSError, ValueError): r = []
            for x in r:
                if x is self.ls:
                    c, _ = self.ls.accept()
                    try: srv = socket.create_connection(("127.0.0.1", self.to), 2)
                    except OSError:
                        c.close()
                        continue
                    for y in (c, srv):
                        y.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                        self.bufs[y] = b""
                    self.pairs.append((c, srv))
                    continue
                pair = next((pr for pr in self.pairs if x in pr), None)
                if not pair: continue
                other = pair[1] if x is pair[0] else pair[0]
                try: d = x.recv(4096)
                except OSError: d = b""
                if not d:
                    self.close_pair(pair)
                    continue
                self.bufs[x] += d
                while len(self.bufs[x]) >= 2:
                    u, self.bufs[x] = self.bufs[x][:2], self.bufs[x][2:]
                    if self.pulling and u[1] != 128: continue
                    try: other.sendall(u)
                    except OSError: pass
            if self.pull_at and time.time() >= self.pull_at:
                for pair in list(self.pairs): self.close_pair(pair)
                self.pulling, self.pull_at = False, None
                self.pulled.set()

    def pull(self):
        """The cable out: no new transfer, the answers on their way through
        in the next 100 ms, then both ends closed"""
        self.pulled.clear()
        self.pulling, self.pull_at = True, time.time() + 0.1
        return self.pulled.wait(2)

    def end(self):
        self.done = True
        self.t.join(1)
        for pair in list(self.pairs): self.close_pair(pair)
        self.ls.close()


fails = []
def ck(ok, what, got=None):
    print(("  ok    " if ok else "  FAIL  ") + what + ("" if ok or got is None else f"  ({got})"))
    if not ok: fails.append(what)


def passed(v): return v and v.get("STATUS") == "PASS"


def check(args):
    core = args.core or default_core()
    if not core or not os.path.exists(core):
        print("check-gblink: skipped, no Gambatte built for this computer (tools/gblink-core.sh)")
        return 0
    binary = args.diatom
    if not os.path.exists(binary):
        print(f"check-gblink: skipped, no {binary} (make -C diatom BUILD=build/gblink)")
        return 0
    tmp = tempfile.mkdtemp(prefix="gblink-")
    rom = os.path.join(tmp, "linktest.gb")
    with open(rom, "wb") as f: f.write(gbrom.rom())
    print(f"gblink: two Diatoms, {os.path.basename(core)}, the test ROM, over 127.0.0.1")
    # START on the server's side once the link is surely up: the client
    # connects within a second of its options (the patch's retry)
    srv = Diatom("server", binary, tmp, {"DIATOM_INPUT_SCRIPT": "180:start;186:"})
    cli = Diatom("client", binary, tmp)
    sides = (srv, cli)
    cable = None
    try:
        for d in sides: d.wait("READY", 5)
        ck(all(d.run(core, rom) for d in sides), "both games run")
        # The client's link through a cable that can be pulled (D)
        port = free_port()
        cport = free_port(but=port)
        cable = Cable(cport, port)
        ck(srv.link("server", "127.0.0.1", port), f"the server's 16 options taken (Network Server, 127.0.0.1:{port})")
        ck(cli.link("client", "127.0.0.1", cport),
           f"the client's 16 options taken (Network Client, 127.0.0.1:{cport}, the cable to {port})")

        # A
        end, vs, vc = time.time() + 30, None, None
        while time.time() < end:
            time.sleep(1)
            vs, rs = srv.look()
            vc, rc = cli.look()
            if passed(vs) and passed(vc): break
        for d, v, rows in ((srv, vs, rs), (cli, vc, rc)):
            print(f"  {d.name}'s screen:")
            for r in rows or []: print(f"      |{r}")
        ck(passed(vs) and passed(vc), "A  both screens say PASS: bytes cross both ways on both clocks",
           (vs, vc))

        # B: the client's counts, read between two of the server's, lie
        # between them. The games run on between the looks, and a look
        # waits for the last one's save: read one after the other and taken
        # for the same moment, the client had gone 4 transfers on by its
        # look on a loaded Mac (its INT TX 31, the server's EXT TX 27). A
        # game held for the link cannot be read (its frame is half run).
        vs2, _ = srv.look()
        if all(v and None not in v.values() for v in (vs, vc, vs2)):
            ck(vs["INT TX"] - 3 <= vc["EXT TX"] <= vs2["INT TX"] + 3
               and vs["EXT TX"] - 3 <= vc["INT TX"] <= vs2["EXT TX"] + 3,
               "B  the server's INT TX is the client's EXT TX and back (the same transfers)",
               ((vs["INT TX"], vc["EXT TX"], vs2["INT TX"]), (vs["EXT TX"], vc["INT TX"], vs2["EXT TX"])))
            ck(vs["BAD"] == 0 and vc["BAD"] == 0 and vs2["BAD"] == 0, "B  no byte out of sequence on either side")
        else:
            ck(False, "B  the screens read", (vs, vc, vs2))

        # C: the client's menu holds the server's game; this script is the
        # server's launcher (src/launch_screen.c's PAUSED for=link)
        before_s, _ = srv.look()
        cli.send("PAUSE"); cli.wait("PAUSED", 5)
        t = time.time()
        held = srv.wait("PAUSED\tfor=link", 3)
        ck(held is not None and time.time() - t <= 1.0,
           "C  the client's menu holds the server's game too (PAUSED for=link within a second)",
           round(time.time() - t, 2))
        early = srv.wait("LINKBACK", 3)
        ck(early is None, "C  and it stays held while the client's menu is open (no LINKBACK)")
        cli.send("RESUME")
        t = time.time()
        back = srv.wait("LINKBACK", 3)
        ck(back is not None and time.time() - t <= 1.0,
           "C  the server's game is let go as the client's goes on (LINKBACK within a second)",
           round(time.time() - t, 2))
        srv.send("RESUME")
        ck(srv.wait("RUNNING", 3) is not None, "C  and it runs again at its launcher's RESUME")
        time.sleep(3)
        after_s, rs = srv.look()
        after_c, rc = cli.look()
        ck(after_s and after_c and after_s["BAD"] == 0 and after_c["BAD"] == 0,
           "C  the client's menu open 3 s, both held: no byte went bad on either side",
           (after_s, after_c))
        ck(after_s and before_s and (after_s["INT TX"] + after_s["EXT TX"])
           > (before_s["INT TX"] + before_s["EXT TX"]) + 20,
           "C  and the transfers go on after RESUME", (before_s, after_s))

        # D: the cable pulled. Each game held for the link lost, never a
        # 0xFF from the other one gone; Link Again on both, as the link
        # screen does it (the link's options again over the held game,
        # then RESUME), the client first as its core connects to the
        # server's, which waits a second for it
        before_s, _ = srv.look()
        before_c, _ = cli.look()
        ck(cable.pull(), "D  the cable pulled")
        t = time.time()
        lost = [d.wait("PAUSED\tfor=linklost", 3) for d in sides]
        took = round(time.time() - t, 2)
        ck(all(lost) and took <= 1.0,
           "D  both games held for the link lost (PAUSED for=linklost within a second)", (lost, took))
        for d, role, p in ((cli, "client", cport), (srv, "server", port)):
            ok = True
            for l in opt_lines(role, "127.0.0.1", p):
                d.send(l)
                ok = ok and (d.wait("OPTSET", 3) or "").endswith(l.split("\t")[1][4:])
            d.send("RESUME")
            ck(ok and d.wait("RUNNING", 3) is not None,
               f"D  Link Again on the {role}: its 16 options again, and it goes on")
        time.sleep(3)
        again = [d.wait("PAUSED", 0.1) for d in sides]
        ck(not any(again), "D  neither is held again", again)
        after_s, rs = srv.look()
        after_c, rc = cli.look()
        ck(after_s and after_c and after_s["BAD"] == 0 and after_c["BAD"] == 0,
           "D  no byte bad on either side: none read as 0xFF, none made twice", (after_s, after_c))
        ck(after_s and before_s and after_c and before_c and
           (after_s["INT TX"] + after_s["EXT TX"]) > (before_s["INT TX"] + before_s["EXT TX"]) + 20 and
           (after_c["INT TX"] + after_c["EXT TX"]) > (before_c["INT TX"] + before_c["EXT TX"]) + 20,
           "D  and the transfers go on where they were", (before_s, after_s, before_c, after_c))

        # E: the client's game ends; the server's is held, and Keep
        # Playing lets it go on alone (the mode off, as link_stop sends it)
        cli.send("STOP")
        t = time.time()
        lost = srv.wait("PAUSED\tfor=linklost", 3)
        took = round(time.time() - t, 2)
        ck(lost is not None and took <= 1.0,
           "E  the client's game ended: the server's held for the link lost within a second", took)
        cli.exited = cli.wait("EXIT", 3) is not None
        off = opt_lines("off", None)[0]
        srv.send(off)
        ok = (srv.wait("OPTSET", 3) or "").endswith("gambatte_gb_link_mode")
        srv.send("RESUME")
        ck(ok and srv.wait("RUNNING", 3) is not None, "E  Keep Playing: the link off, and it goes on")
        time.sleep(3)
        alone, _ = srv.look()
        ck(alone is not None, "E  it runs alone: a save works")
        ck(srv.wait("PAUSED", 0.1) is None, "E  and it is never held again")
        if args.keep:
            os.makedirs(args.keep, exist_ok=True)
            for d in sides:
                shutil.copy(os.path.join(d.tmp, f"look{d.shots}.bmp"),
                            os.path.join(args.keep, f"{d.name}.bmp"))
                shutil.copy(os.path.join(d.tmp, "diatom.log"),
                            os.path.join(args.keep, f"{d.name}.log"))
    finally:
        for d in sides: d.end()
        if cable: cable.end()
        shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f"gblink: {len(fails)} failed")
        return 1
    print("gblink: two Diatoms linked: bytes cross both ways on both clocks, a menu on one pauses both, "
          "a link lost holds both until Link Again or Keep Playing")
    return 0


def wire(kind, name, game, words=None):
    """src/link.c's link_wire: a fifth field, the words (LINK_FEATURES), on
    hello and welcome"""
    flat = lambda s: s.replace("\t", " ").replace("\n", " ").replace("\r", " ")
    tail = f"\t{flat(words)}" if words is not None else ""
    return f"ZLINK1\t{kind}\t{flat(name)}\t{flat(game)}{tail}".encode()


def wire_read(b):
    f = b.decode(errors="replace").split("\t")
    return (f[1], f[2]) if len(f) >= 3 and f[0] == "ZLINK1" else (None, None)


def wire_words(b):
    """The words of a hello or welcome, a list; none from an older ZyperOS"""
    f = b.decode(errors="replace").split("\t")
    return f[4].split() if len(f) >= 5 and f[0] == "ZLINK1" else []


def join(args):
    """This computer as a joiner: src/link.c's hello, welcome and beat"""
    core = args.core or default_core()
    if not core or not os.path.exists(core):
        sys.exit("no Gambatte built for this computer: tools/gblink-core.sh")
    host, name = args.host, args.name
    # The address this computer has toward the host, for the beat's socket:
    # the host answers to the hello's address on port 56399 (link.c's say)
    me = args.me
    if not me:
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.connect((host, BEAT_PORT))
        me = probe.getsockname()[0]
        probe.close()
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((me, BEAT_PORT))
    print(f"gblink: this computer is {me}, saying hello to {host}:{BEAT_PORT} as {name}")
    rom = args.rom
    tmp = tempfile.mkdtemp(prefix="gblink-join-")
    if not rom:
        rom = os.path.join(tmp, "linktest.gb")
        with open(rom, "wb") as f: f.write(gbrom.rom())
    d = Diatom("joiner", args.diatom, tmp, visible=not args.headless)
    stop = []
    signal.signal(signal.SIGINT, lambda *_: stop.append(1))
    try:
        d.wait("READY", 5)
        if not d.run(core, rom): sys.exit("Diatom did not run the game")
        game = os.path.basename(rom)
        peer, linked, sent, heard = None, False, 0.0, time.time()
        t0 = time.time()
        while not stop:
            now = time.time()
            if not linked and now - sent >= 0.5:
                s.sendto(wire("hello", name, game, "pause numbers"), (host, BEAT_PORT)); sent = now
                if now - t0 > 30: print("gblink: the host did not answer in 30 s"); break
            if linked and now - sent >= 0.5:
                s.sendto(wire("beat", name, game), (host, BEAT_PORT)); sent = now
            r, _, _ = select.select([s], [], [], 0.1)
            if r:
                b, frm = s.recvfrom(512)
                kind, who = wire_read(b)
                if frm[0] != host or not kind: continue
                if not linked and kind == "busy":
                    print(f"gblink: {who} is linked with another"); break
                if not linked and kind == "welcome":
                    peer, linked, heard = who, True, now
                    pause = "pause" in wire_words(b)
                    numbers = "numbers" in wire_words(b)
                    ok = d.link("client", host, pause=pause, numbers=numbers)
                    print(f"gblink: {who} welcomes us; Diatom the client of {host}:{GAME_PORT}: "
                          f"{'options taken' if ok else 'OPTIONS REFUSED'}"
                          f"{'' if pause else '; an older ZyperOS: a menu there pauses nothing here'}")
                elif linked and kind == "bye":
                    print(f"gblink: {peer} left the link"); break
                elif linked:
                    heard = now
            # The launcher's part in the hold: the game held while the
            # Pixel 2's is paused, and on again when Diatom says LINKBACK
            for l in d.lines() if linked else []:
                if l.startswith("PAUSED\tfor=linklost"):
                    # The launcher's question; here always Keep Playing
                    d.send(opt_lines("off", None)[0]); d.send("RESUME")
                    print(f"gblink: {peer}'s game went: this one goes on alone (Keep Playing)")
                elif l.startswith("PAUSED\tfor=link"): print(f"gblink: {peer} paused its game: this one is held")
                elif l == "LINKBACK": d.send("RESUME"); print("gblink: it goes on")
            if linked and now - heard > 6:
                print(f"gblink: link lost (no beat from {peer} for 6 s)"); break
            if d.p.poll() is not None: break
    finally:
        if linked:
            for _ in range(2): s.sendto(wire("bye", name, ""), (host, BEAT_PORT))
        d.end()
        print(f"gblink: Diatom's log in {d.tmp}/diatom.log")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for n in ("check", "join"):
        p = sub.add_parser(n)
        p.add_argument("--core")
        p.add_argument("--diatom", default=os.path.join(ROOT, "diatom", "build", "gblink", "diatom"))
        if n == "check":
            p.add_argument("--keep", help="a folder for each side's last screen and log")
        else:
            p.add_argument("host", help="the Pixel 2 that hosts: its own address on the cable (its File Transfer "
                                        "page, tools/cable-host), 10.42.1.1 on its Wi-Fi")
            p.add_argument("--name", default="Mac 0001", help="how the Pixel 2 names this computer")
            p.add_argument("--rom", help="the game (default: tools/gblink-rom.py's test ROM)")
            p.add_argument("--me", help="this computer's address toward the host (default: the route's)")
            p.add_argument("--headless", action="store_true", help="no window, no sound")
    a = ap.parse_args()
    return check(a) if a.cmd == "check" else join(a)


if __name__ == "__main__":
    sys.exit(main())
