"""A game that starts paused (RUN paused=1, src/main.c's start_paused), end to
end against the stub core: the launcher's start straight back into a game it
was playing at a power-off, with its menu up, and its Link Cable page over a
game started again on Gambatte.

  - The launcher's lines with the game, as ZyperOS sends them (the levels,
    the mute, the display's mode, Auto Off), then its PAUSE: PAUSED, and
    before it the answer to every one of them (the mode's DISPLAY) and the
    PREVIEW the menu is drawn over.
  - Nothing of the game on the panel before PAUSED but the one frame it is
    paused at (the desk's frame file counts one), and nothing of its sound
    (no write of it with the stub's 440 Hz tone in it): before this, PAUSE
    was read a line a frame behind the others, and the game ran ten frames
    and more, seen and heard, then paused.
  - Paused, nothing more on the panel; RESUME, and the game goes on, its
    frames and its sound; and Auto Off, sent before the PAUSE, counts after
    it (IDLE with nothing pressed).
  - STOP before the PAUSE: the game ends with nothing shown or heard, and its
    state is written on the way out, as from the menu.
  - Without paused=1 a game runs at once, as ever, and a PAUSE then pauses it.

Needs build/desktop (diatom and stubcore.so) and SKIPS without them, as
test/loading.py does. SDL's dummy drivers; the frames go to a desk frame file
(DIATOM_DESKFB) and each write of the sound to DIATOM_AUDIO_LOG. Every wait
ends at its event, under a ceiling only a broken Diatom reaches.

    python3 test/startpaused.py [diatom stubcore.so]
"""
import os, socket, struct, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = sys.argv[1] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/diatom"
STUB = sys.argv[2] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-startpaused-")
W, H = 640, 480
ROM = f"{TMP}/A Game.stub"
with open(ROM, "wb") as f:
    f.write(b"STUB" + bytes(range(60)))
FB, SOUND, SOCK, ERR = f"{TMP}/d.fb", f"{TMP}/sound.log", f"{TMP}/d.sock", f"{TMP}/d.err"
fails = []

def check(name, ok, got=""):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

err = open(ERR, "w")
p = subprocess.Popen([BIN, "--socket", SOCK, "--save", TMP, "--system", TMP],
                     env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                              SDL_AUDIODRIVER="dummy", DIATOM_DESKFB=FB, DIATOM_SURFACE=f"{W}x{H}",
                              DIATOM_AUDIO_LOG=SOUND),
                     stdout=err, stderr=err)
end = time.time() + 30
while not os.path.exists(SOCK) and time.time() < end:
    time.sleep(0.02)
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.connect(SOCK)
buf = b""

def send(line):
    s.sendall((line + "\n").encode())

def lines(until, timeout=15):
    """The lines Diatom says until one starts with `until` (that one too)"""
    global buf
    out, end = [], time.time() + timeout
    s.settimeout(0.02)
    while time.time() < end:
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            out.append(l.decode(errors="replace").strip())
            if out[-1].startswith(until): return out
        try:
            d = s.recv(65536)
        except socket.timeout:
            continue
        if not d: break
        buf += d
    return out

def shown():
    """How many frames the panel has had (the desk frame file's count)"""
    try:
        with open(FB, "rb") as f:
            return struct.unpack_from("<I", f.read(64), 28)[0]
    except (OSError, struct.error):
        return 0

def heard(since=0):
    """The writes of sound from line `since` on with the game's tone in them,
    and the count of lines so far"""
    try:
        with open(SOUND) as f:
            rows = [l.split() for l in f if l.strip()]
    except OSError:
        rows = []
    return sum(1 for r in rows[since:] if len(r) == 2 and int(r[1]) > 0), len(rows)

def until(cond, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        if cond(): return True
        time.sleep(0.005)
    return cond()

def kinds(got):
    return [l.split("\t")[0] for l in got]

lines("READY")
RUN = f"RUN\tcore={STUB}\trom={ROM}"
# The lines the launcher sends with a game, after its RUN (src/resident.c's
# plat_resident_send, src/launch_screen.c), then its PAUSE
AFTER = ["SETLEVEL\tkind=volume\tindex=6\tcount=11\tboost=0",
         "SETLEVEL\tkind=brightness\tindex=8\tcount=12\tboost=0",
         "SETMUTE\ton=0",
         "SETDISPLAY\tmode=stretch\tfilter=nearest\tstrength=100",
         "SETIDLE\tms=700"]

# ---- the state a power-off leaves ------------------------------------------
STATE = f"{TMP}/A Game.auto"
send(f"{RUN}\texit_state={STATE}")
lines("RUNNING")
until(lambda: shown() >= 30)
send("STOP")
lines("EXIT")
check("a game left at a power-off: its state written", os.path.exists(STATE))

# ---- started paused: nothing seen or heard before PAUSED but its frame -----
PREVIEW = f"{TMP}/paused.bmp"
f0, (_, a0) = shown(), heard()
send(f"{RUN}\tresume={STATE}\texit_state={STATE}\tpreview={PREVIEW}\tpaused=1")
for l in AFTER:
    send(l)
send("PAUSE")
got = lines("PAUSED")
k = kinds(got)
check("PAUSED, after RUNNING", "RUNNING" in k and "PAUSED" in k and k.index("RUNNING") < k.index("PAUSED"), got)
check("...one frame on the panel by then, the one it is paused at",
      shown() - f0 == 1, f"{shown() - f0} frames shown")
tone, a1 = heard(a0)
check("...and none of its sound", tone == 0, f"{tone} writes of the game's tone")
# stretch: not the mode any game here started in, so its DISPLAY is this
# SETDISPLAY's answer
disp = [l for l in got if l.startswith("DISPLAY\t") and "mode=stretch" in l]
check("...every line sent with the game taken first (its display mode's DISPLAY before PAUSED)",
      bool(disp) and got.index(disp[-1]) < k.index("PAUSED"), got)
check("...and the PREVIEW the menu is drawn over, before PAUSED",
      "PREVIEW" in k and k.index("PREVIEW") < k.index("PAUSED") and os.path.exists(PREVIEW), got)
at = shown()
send("RESUMING")
send("RESUME")
got = lines("RUNNING")
check("paused, nothing more shown until RESUME", at == f0 + 1, f"{at - f0} frames")
check("RESUME: the game goes on", "RUNNING" in kinds(got) and until(lambda: shown() > at + 10),
      f"{shown() - at} frames after RESUME")
check("...its sound too", until(lambda: heard(a1)[0] > 0), heard(a1))
got = lines("IDLE", 15)
check("Auto Off sent before the PAUSE counts after it (IDLE, nothing pressed)", "IDLE" in kinds(got), got)
send("STOP")
lines("EXIT")

# ---- STOP before the PAUSE -------------------------------------------------
STATE2 = f"{TMP}/stopped.auto"
f0, (_, a0) = shown(), heard()
send(f"{RUN}\tresume={STATE}\texit_state={STATE2}\tpaused=1")
for l in AFTER:
    send(l)
send("STOP")
got = lines("EXIT")
check("STOP before the PAUSE: the game ends", "EXIT" in kinds(got), got)
check("...nothing of it shown or heard", shown() == f0 and heard(a0)[0] == 0,
      f"{shown() - f0} frames, {heard(a0)[0]} writes of its tone")
check("...and its state written on the way out", os.path.exists(STATE2))

# ---- no paused=: at once, as ever -------------------------------------------
f0 = shown()
send(f"{RUN}\tresume={STATE}")
got = lines("RUNNING")
check("without paused=1 the game runs at once", until(lambda: shown() > f0 + 10), shown() - f0)
send("PAUSE")
got = lines("PAUSED")
check("...and a PAUSE then pauses it", "PAUSED" in kinds(got), got)
send("STOP")
lines("EXIT")

send("QUIT")
try:
    p.wait(30)
except subprocess.TimeoutExpired:
    p.kill()
err.close()
log = open(ERR, errors="replace").read()
check("Diatom says the game started paused", "the game starts paused" in log,
      [l for l in log.splitlines() if "paused" in l][:3])

print("startpaused: " + (f"{len(fails)} failed" if fails else "all passed"))
sys.exit(1 if fails else 0)
