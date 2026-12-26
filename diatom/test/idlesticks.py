"""Auto Off in a game, played with the sticks alone, end to end against the
stub core: a stick pushed off its dead middle is somebody there, whatever the
core does with it, and Diatom says IDLE only once the sticks rest.

A game of analog sticks (the Atari 5200's, the PSP's, a twin-stick shooter)
is played with no button down at all, and the d-pad sees only the left stick,
and only where RUN lstick=dpad gives it. Diatom's IDLE counted buttons alone,
so such a player was "nobody there" and the launcher powered the handheld off
at Auto Off's time. Here the script (DIATOM_INPUT_SCRIPT) pushes one stick at
a time, for several times SETIDLE's wait each: the left, the right, and a
small push, with no button at all and no RUN lstick=, so the d-pad is not
involved. No IDLE may come while one is pushed, and IDLE must come once they
rest, after the wait and not long after it.

The desktop port's script sticks have no dead middle of their own (a 0 is
at rest); the middle itself, the launcher's, is judged by tools/lstick-check.c
(make check-lstick) against src/stickpad.c, the port's arithmetic held to it.

On Diatom's test clock (port/desktop.c, DIATOM_TEST_CLOCK): a frame is a
frame's time, so the wait is the same number of frames on any machine.
Needs build/desktop (diatom and stubcore.so) and SKIPS without it.

    python3 test/idlesticks.py
"""
import os, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-idlesticks-")
SOCK, LOG = f"{TMP}/d.sock", f"{TMP}/input.log"

WAIT_MS = 300           # SETIDLE's wait: 18 frames at 60 Hz
REST = 240              # the poll the sticks rest from
# One stick at a time, each far longer than the wait; the last a small push
# (short of anything a d-pad would take), the one a worn thumb makes
SCRIPT = ";".join([
    "4:lx=30000", "60:ry=-30000", "120:rx=20000", "180:ly=200", f"{REST}:",
])

fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

p = subprocess.Popen([BIN, "--socket", SOCK, "--save", TMP, "--system", TMP],
                     env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                              SDL_AUDIODRIVER="dummy", DIATOM_TEST_CLOCK="0", DIATOM_INPUT_SCRIPT=SCRIPT,
                              STUBCORE_INPUT_LOG=LOG),
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
end = time.time() + 30
while not os.path.exists(SOCK) and time.time() < end:
    time.sleep(0.05)
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.connect(SOCK)
s.settimeout(0.05)
buf, got = b"", []
idle_at = []         # the frame the core had read when each IDLE came

def frames_logged():
    try:
        with open(LOG) as f: return sum(1 for _ in f)
    except OSError: return 0

def pump(seconds, until=None):
    global buf
    end = time.time() + seconds
    while time.time() < end and not (until and any(l.startswith(until) for l in got)):
        try:
            d = s.recv(65536)
            if not d: return
            buf += d
        except socket.timeout:
            pass
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            l = l.decode().strip()
            got.append(l)
            if l == "IDLE": idle_at.append(frames_logged())
            elif l == "PAUSED" or l.startswith("PAUSED\t"): s.sendall(b"RESUME\n")

pump(30, "READY")
s.sendall(f"RUN\tcore={STUB}\n".encode())
s.sendall(f"SETIDLE\tms={WAIT_MS}\n".encode())
# Until the core has read every poll of the script and a good deal more,
# or an IDLE and a second's frames past it
end = time.time() + 90
while frames_logged() < REST + 120 and time.time() < end:
    pump(0.2)
s.sendall(b"STOP\n")
pump(30, "EXIT")
s.sendall(b"QUIT\n")
try: p.wait(30)
except subprocess.TimeoutExpired: p.kill()

check("the game ran", frames_logged() >= REST + 60, frames_logged())
check("the sticks pushed on their own for 240 frames, the left, the right and a small push: "
      "IDLE said once, and not before they rest", len(idle_at) == 1 and idle_at[0] >= REST, idle_at)
if idle_at:
    wait_frames = WAIT_MS * 60 // 1000
    check("and it comes after the wait and no long after it (the wait is 18 frames)",
          REST + wait_frames - 2 <= idle_at[0] <= REST + wait_frames + 8, idle_at)

print("FAIL" if fails else "pass")
sys.exit(1 if fails else 0)
