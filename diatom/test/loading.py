"""A game's loading picture end to end (src/loading.h), against the stub core.

  - A load longer than the hold: Diatom asks for the picture (LOADING path=
    w= h= seq= stage=) as the load starts, so the launcher has the hold to
    draw it; a stand-in launcher writes it at once, and nothing reaches the
    panel before the hold: then its frames, first what the panel showed,
    then the picture, as Diatom's log counts them and the panel ends on.
    The load is held open until the panel shows the picture, then let go:
    RUNNING follows it, and the game's frames replace the picture.
  - A load inside the hold is asked for too, LOADING always before its
    RUNNING (the launcher stops its drawing at the RUNNING), and costs
    nothing past the request: the stand-in writes a picture for each, as the
    launcher may, and Diatom's picture thread says nothing, which it always
    does once past the hold (no frame made, no panel or file read, nothing
    shown, the end not waiting for it). Counted from the log, not timed.
  - A resume: RESUMING over the paused game, its LOADING at once, the
    picture shown at the hold while the menu has not said RESUME, then
    RESUME.
  - A picture written for the last request is not shown for this one.

Needs build/desktop (diatom and stubcore.so) and SKIPS without them, as
test/resident.py does. SDL's dummy drivers; the frames go to a desk frame
file (DIATOM_DESKFB), which is how the launcher's desk mode sees them.

    python3 test/loading.py [diatom stubcore.so]
"""
import os, re, socket, struct, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = sys.argv[1] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/diatom"
STUB = sys.argv[2] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-loading-")
W, H = 640, 480
TO, FROM = 0x203040, 0xD0C0B0
fails = []

def check(name, ok, got=""):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

def picture(path, seq, w, h, with_from=True):
    """A picture as the launcher writes it: `to` and `from` flat, no bar,
    sprite or words (test/loadpic_test.c holds those)"""
    head = b"DTLD" + struct.pack("<HHHIH", 1, w, h, seq, 1 if with_from else 0)
    head += struct.pack("<HHHHIH", 0, 0, 0, 0, 0, 1200)
    head += struct.pack("<HHHHHH", 0, 0, 0, 0, 0, 0) + struct.pack("<H", 0)
    assert len(head) == 44
    body = struct.pack("<I", 0xFF000000 | TO) * (w * h)
    if with_from: body += struct.pack("<I", 0xFF000000 | FROM) * (w * h)
    with open(path + ".tmp", "wb") as f:
        f.write(head + body)
    os.rename(path + ".tmp", path)

class Diatom:
    def __init__(self, tag, **env):
        self.sock, self.fb = f"{TMP}/{tag}.sock", f"{TMP}/{tag}.fb"
        self.err_path = f"{TMP}/{tag}.err"
        self.err = open(self.err_path, "w")
        self.p = subprocess.Popen(
            [BIN, "--socket", self.sock, "--save", TMP, "--system", TMP],
            env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                     SDL_AUDIODRIVER="dummy", DIATOM_DESKFB=self.fb,
                     DIATOM_SURFACE=f"{W}x{H}", **env),
            stdout=subprocess.DEVNULL, stderr=self.err)
        end = time.time() + 30
        while not os.path.exists(self.sock) and time.time() < end:
            time.sleep(0.02)
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(self.sock)
        self.buf = b""
        self.lines("READY", 30)

    def send(self, m):
        self.s.sendall((m + "\n").encode())

    def lines(self, until, timeout):
        """Lines, with the time each came, until one starts with `until`"""
        out, end = [], time.time() + timeout
        self.s.settimeout(0.01)
        while time.time() < end:
            while b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1)
                out.append((time.monotonic(), l.decode().strip()))
                if out[-1][1].startswith(until): return out
            try:
                d = self.s.recv(65536)
            except socket.timeout:
                continue
            if not d: break
            self.buf += d
        return out

    def lines_any(self, kinds, timeout):
        """Lines until one starts with any of `kinds`"""
        out, end = [], time.time() + timeout
        self.s.settimeout(0.01)
        while time.time() < end:
            while b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1)
                out.append((time.monotonic(), l.decode().strip()))
                if out[-1][1].startswith(kinds): return out
            try:
                d = self.s.recv(65536)
            except socket.timeout:
                continue
            if not d: break
            self.buf += d
        return out

    def pixel(self, x=W // 2, y=H // 2):
        """The desk frame's pixel and its frame count"""
        with open(self.fb, "rb") as f:
            head = f.read(64)
            frames = struct.unpack_from("<I", head, 28)[0]
            f.seek(64 + (y * W + x) * 4)
            return struct.unpack("<I", f.read(4))[0] & 0xFFFFFF, frames

    def close(self):
        self.send("QUIT")
        try: self.p.wait(30)
        except subprocess.TimeoutExpired: self.p.kill()
        self.err.close()
        return open(self.err_path, errors="replace").read()

def fields(line):
    return dict(f.split("=", 1) for f in line.split("\t")[1:] if "=" in f)

PIC = f"{TMP}/loading.dtld"
RUN = f"RUN\tcore={STUB}"
LOAD = f"\tloading={PIC}\tloadhold=300\tloadin=100"

# ---- a slow start ----------------------------------------------------------
# The load held open until this side lets it go (STUBCORE_LOAD_UNTIL), once
# the panel has shown the picture: a fixed 1.5 s load ended before the
# picture was whole on a machine that ran Diatom late, and the frames this
# side looked for were gone
GO = f"{TMP}/slow.go"
d = Diatom("slow", STUBCORE_LOAD_UNTIL=GO)
first = None
t0 = time.monotonic()
d.send(RUN + LOAD)
got = d.lines("LOADING", 10)
asked = [l for l in got if l[1].startswith("LOADING")]
check("a load past the hold asks for its picture", bool(asked), got)
if asked:
    t, line = asked[0]
    f = fields(line)
    check("...as the load starts, not at the hold", t - t0 < 0.15, f"{(t - t0) * 1000:.0f} ms")
    check("...at the surface's size, for its file",
          f.get("w") == str(W) and f.get("h") == str(H) and f.get("path") == PIC, f)
    check("...and says the load's stage", f.get("stage") == "load", f)
    picture(PIC, int(f["seq"]), W, H)
    before = d.pixel()[1]
    # the first frame, then the panel on the picture: waited for, under a
    # ceiling only a machine that never shows them reaches. Which frames of
    # the load-in pass this side's look is the machine's; Diatom's log says
    # what it drew and handed to the panel (below)
    first, end = None, time.time() + 10
    while time.time() < end:
        c, n = d.pixel()
        if n != before:
            if first is None: first = time.monotonic() - t0
            if c == TO: break
        time.sleep(0.005)
    check("...and the panel ends on the picture, the load still going", d.pixel()[0] == TO, hex(d.pixel()[0]))
    open(GO, "w").close()
    got = d.lines("RUNNING", 10)
    check("RUNNING follows the load", any(l[1].startswith("RUNNING") for l in got), got)
    end = time.time() + 10
    while time.time() < end and d.pixel()[0] == TO:
        time.sleep(0.005)
    check("the game's frames replace the picture", d.pixel()[0] != TO, hex(d.pixel()[0]))
d.send("STOP")
d.lines("EXIT", 10)
log = d.close()
# The first frame at the hold, the picture ready for it: by Diatom's own
# clock and count, as its log says them (src/loading.c, show). Its first look
# after the hold found the launcher's file complete and drew it, so the
# picture was not waited for past the hold; and never before the hold, by
# Diatom's clock or by this side's (which began before Diatom's). How late
# after the hold the thread woke is the machine's: with Diatom off the CPU
# 400 ms around the hold this side saw the first frame at 510 ms, as a train's
# check-linux did at a load of 70, while Diatom drew it at its first look.
hold = re.search(r"loading: the hold, (\d+) ms, at (\d+) ms in: its picture's file (complete|not there yet)", log)
look = re.search(r"loading: its picture at look (\d+) ", log)
# Nothing before the hold: the picture thread's first look, the first thing
# it does past the request and before any frame, came at the hold or after by
# Diatom's own clock. This side's look at its own 270 ms said so only when
# this side was on time: a test taken off the CPU across the hold saw the
# frames that came after it and read them as early.
check("nothing is shown before the hold (Diatom's first look at or past it)",
      hold is not None and int(hold.group(2)) >= int(hold.group(1)) == 300,
      hold.group(0) if hold else [l for l in log.splitlines() if "loading" in l])
check("its first frame at the hold, the picture ready (the hold's first look found it and drew it)",
      first is not None and first >= 0.29 and hold is not None and look is not None
      and int(hold.group(2)) >= int(hold.group(1)) == 300 and hold.group(3) == "complete"
      and look.group(1) == "1",
      f"{(first or 0) * 1000:.0f} ms here; Diatom: {hold.group(0) if hold else None}, "
      f"{look.group(0) if look else None}")
# The load-in as Diatom drew it and handed it to the panel (src/loading.c,
# show): over the launcher's picture of what the panel showed, its first
# frame all of that (0/256 of the picture), and a later frame the picture
# whole. Read from its log, not caught as the frames pass: a busy machine's
# look here missed the load-in's 100 ms, or the whole picture before the
# load ended
loadin = re.search(r"loading: its load-in, (\d+) ms, over (.+?): frame 1 at (\d+)/256 of the picture; "
                   r"the picture whole at frame (\d+), (\d+) ms after it came", log)
check("its frames reach the panel: from what it showed to the picture",
      first is not None and loadin is not None and loadin.group(1) == "100"
      and loadin.group(2) == "the launcher's picture of what the panel showed"
      and loadin.group(3) == "0" and int(loadin.group(4)) >= 2 and int(loadin.group(5)) >= 100,
      loadin.group(0) if loadin else [l for l in log.splitlines() if "loading" in l])
check("Diatom says the picture came and what it cost",
      "its picture shown" in log and "of CPU" in log,
      [l for l in log.splitlines() if "loading" in l])

# ---- a fast start: no picture work ------------------------------------------
# What a load inside the hold must not pay for its picture: the thread's work
# past the hold, which is all of it but the request (a frame buffer, the
# panel read back, the launcher's file read, a frame drawn each turn), and the
# end waiting for the thread (L.showing, set only past the hold). A thread
# past the hold always says so as it stops: "its picture up" or "the load
# ended ... before it came" (src/loading.c, show). So no "diatom: loading:"
# line at all proves none of that work was done, counted, not timed: a 2 ms
# margin on the time from RUN to RUNNING failed at a load average of 250 and
# passed alone. Diatom's own start line in the same log shows the log was
# read. The hold is long here so that each of these loads is inside it
# whatever else the machine runs; where the hold is, is the slow start's.
LOAD_FAST = f"\tloading={PIC}\tloadhold=10000\tloadin=100"

def start(d, extra):
    d.send(RUN + extra)
    got = d.lines_any(("LOADING", "RUNNING"), 10)
    if got and got[-1][1].startswith("LOADING"):
        # as the launcher may: the picture written, so the file is there to
        # read if anything read it; and the load goes on to its RUNNING
        picture(PIC, int(fields(got[-1][1])["seq"]), W, H)
        got += d.lines("RUNNING", 10)
    d.send("STOP")
    # and what came after RUNNING, to the game's end
    got += d.lines("EXIT", 10)
    return got

d = Diatom("fast")
start(d, "")                         # the core opened once
before_running = True
asked_n = ran_n = 0
for i in range(20):
    got = start(d, LOAD_FAST)
    kinds = [l.split("\t")[0] for _, l in got]
    ran_n += "RUNNING" in kinds
    before_running &= "LOADING" not in kinds[kinds.index("RUNNING") + 1:] if "RUNNING" in kinds else False
    asked_n += "LOADING" in kinds
log = d.close()
print(f"         a load inside the hold asked for its picture in {asked_n} of 20 starts (one that "
      "ends before Diatom's thread wakes is not)")
check("20 loads inside the hold, each to its RUNNING", ran_n == 20, ran_n)
check("a load inside the hold: LOADING, when it is sent, before RUNNING, never after", before_running)
check("...and its picture's thread stops at the request: no frame made, no panel or file read, "
      "nothing shown, the end not waiting for it",
      "proto: listening" in log and "diatom: loading:" not in log,
      [l for l in log.splitlines() if "diatom: loading:" in l][:3] or log[-300:])

# ---- a resume ---------------------------------------------------------------
d = Diatom("resume")
d.send(RUN)
d.lines("RUNNING", 10)
time.sleep(0.2)
d.send("PAUSE")
d.lines("PAUSED", 10)
t0 = time.monotonic()
d.send("RESUMING" + LOAD)
got = d.lines("LOADING", 5)
asked = [l for l in got if l[1].startswith("LOADING")]
check("a resume asks for its picture", bool(asked), got)
if asked:
    t, line = asked[0]
    f = fields(line)
    check("...as it starts", t - t0 < 0.15, f"{(t - t0) * 1000:.0f} ms")
    check("...and says it is a resume", f.get("stage") == "resume", f)
    # first a picture for the request before, which is not shown
    picture(PIC, int(f["seq"]) - 1, W, H)
    time.sleep(0.2)
    check("a picture for another request is not shown", d.pixel()[0] != TO, hex(d.pixel()[0]))
    picture(PIC, int(f["seq"]), W, H)
    # waited for under a ceiling only a Diatom that never shows it reaches: a
    # fixed second ran out on a busy machine before Diatom's next look
    end = time.time() + 10
    while time.time() < end and d.pixel()[0] != TO:
        time.sleep(0.01)
    check("...this one's is", d.pixel()[0] == TO, hex(d.pixel()[0]))
d.send("RESUME")
got = d.lines("RUNNING", 5)
check("RESUME ends it, and the game goes on", any(l[1].startswith("RUNNING") for l in got), got)
time.sleep(0.3)
check("the game's frames replace the picture", d.pixel()[0] != TO, hex(d.pixel()[0]))
d.send("STOP")
d.lines("EXIT", 10)
d.close()

print("loading: " + (f"{len(fails)} failed" if fails else "all passed"))
sys.exit(1 if fails else 0)
