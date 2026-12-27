"""The pad of a test start written down and given again (src/replay.c), end
to end against the stub core, in the build made with REPLAY=1:

  - A start whose pad a script moves (DIATOM_INPUT_SCRIPT: buttons held and
    tapped, the left stick) is written down (DIATOM_REPLAY_RECORD).
  - Two more starts with no script are given that file (DIATOM_REPLAY_PLAY).
    The core reads the same pad in every frame of all three, and the running
    sums of its pictures and its sound (DIATOM_REPLAY_SUM), a line every 60
    frames, are equal line for line in all three.
  - A start with no pad at all has other sums: the sums do see the pad.
  - The build that ships (no REPLAY=1) has nothing of it: none of its names
    in the program, and the same start there writes no file. And nothing in
    the tree but the Makefile's own switch asks for REPLAY=1.

On Diatom's test clock (DIATOM_TEST_CLOCK), so the seven seconds of game take
a fraction of that. Needs the two desktop builds (make all stub; make
REPLAY=1 all stub) and SKIPS a part without its build, as check-proto does.
SDL's dummy drivers: no window, no sound.

    python3 test/replay.py
"""
import os, re, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
REPLAY, PLAIN = f"{ROOT}/build/desktop-replay", f"{ROOT}/build/desktop"
TMP = scratch.folder("diatom-replay-")
FRAMES = 420   # of the game; the sums are compared to frame 360

fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok or got is None else f"\n         got  {got}"))
    if not ok: fails.append(name)

def lines(path):
    try:
        with open(path) as f: return f.read().splitlines()
    except OSError:
        return []

def start(build, name, env):
    """One Diatom and one game until the core has run FRAMES frames. The pad
    the core read in each frame (port 0), and the sum lines."""
    sock, pads, sums = f"{TMP}/{name}.sock", f"{TMP}/{name}.pads", f"{TMP}/{name}.sums"
    p = subprocess.Popen([f"{build}/diatom", "--socket", sock, "--save", TMP, "--system", TMP],
                         env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                                  SDL_AUDIODRIVER="dummy", DIATOM_TEST_CLOCK="0",
                                  STUBCORE_INPUT_LOG=pads, DIATOM_REPLAY_SUM=sums, **env),
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(600):
        if os.path.exists(sock): break
        time.sleep(0.05)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock)
    s.settimeout(0.05)
    buf, got = b"", []

    def pump(seconds, until=None):
        nonlocal buf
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
                got.append(l.decode().strip())

    pump(30, "READY")
    s.sendall(f"RUN\tcore={build}/stubcore.so\n".encode())
    end = time.time() + 120
    while len(lines(pads)) < FRAMES and time.time() < end:
        pump(0.2)
    s.sendall(b"STOP\n")
    pump(30, "EXIT")
    s.sendall(b"QUIT\n")
    try: p.wait(30)
    except subprocess.TimeoutExpired: p.kill()
    return [l.split()[1] for l in lines(pads)][:FRAMES], \
           [l for l in lines(sums) if int(l.split()[1]) <= 360]

if os.path.exists(f"{REPLAY}/diatom") and os.path.exists(f"{REPLAY}/stubcore.so"):
    # Buttons held and tapped, both at once, the left stick pushed and let go
    SCRIPT = ";".join(["30:right", "70:right+a", "110:up", "150:up+~b", "151:up", "190:",
                       "230:lx=30000", "260:lx=30000+ly=-30000+a", "300:", "330:~start", "331:"])
    rec = f"{TMP}/pad.rec"
    pads_a, sums_a = start(REPLAY, "record", {"DIATOM_INPUT_SCRIPT": SCRIPT, "DIATOM_REPLAY_RECORD": rec})
    pads_b, sums_b = start(REPLAY, "play1", {"DIATOM_REPLAY_PLAY": rec})
    pads_c, sums_c = start(REPLAY, "play2", {"DIATOM_REPLAY_PLAY": rec})
    pads_n, sums_n = start(REPLAY, "nopad", {})
    rows = lines(rec)
    check("the start with the script wrote the pad down: rows, far fewer than frames",
          5 <= len(rows) < 120, len(rows))
    check(f"the core ran {FRAMES} frames in each start, with a sum line every 60",
          all(len(p) == FRAMES for p in (pads_a, pads_b, pads_c, pads_n)) and
          all(len(x) == 6 for x in (sums_a, sums_b, sums_c, sums_n)),
          [len(pads_a), len(pads_b), len(pads_c), len(pads_n), len(sums_a), len(sums_b), len(sums_c), len(sums_n)])
    check("the script did move the pad in the game", len(set(pads_a)) >= 5, sorted(set(pads_a)))
    diff = next((i for i, (x, y) in enumerate(zip(pads_a, pads_b)) if x != y), None)
    check("first replay: the core read the recorded pad in every frame", pads_a == pads_b,
          None if diff is None else f"frame {diff + 1}: {pads_a[diff]} recorded, {pads_b[diff]} replayed")
    check("second replay: the same again", pads_b == pads_c)
    check("the sums of pictures and sound: the two replays equal, line for line", sums_b == sums_c and len(sums_b) == 6,
          [x for x in zip(sums_b, sums_c) if x[0] != x[1]][:1])
    check("and equal to the recorded start's", sums_a == sums_b,
          [x for x in zip(sums_a, sums_b) if x[0] != x[1]][:1])
    check("the pictures are the CPU's, so their sum is a real one",
          bool(sums_a) and int(sums_a[-1].split()[3]) > 0, sums_a[-1:] )
    check("a start with no pad has other sums", sums_n != sums_a and len(sums_n) == 6)
else:
    print(f"skipped the replay: no {REPLAY}/diatom and stubcore.so (make REPLAY=1 all stub)")

if os.path.exists(f"{PLAIN}/diatom") and os.path.exists(f"{PLAIN}/stubcore.so"):
    blob = open(f"{PLAIN}/diatom", "rb").read()
    found = [w for w in (b"DIATOM_REPLAY", b"diatom_replay", b"replay:") if w in blob]
    check("the build that ships has none of its names", not found, found)
    rec = f"{TMP}/plain.rec"
    start(PLAIN, "plain", {"DIATOM_INPUT_SCRIPT": "30:right;90:", "DIATOM_REPLAY_RECORD": rec})
    check("and writes no pad and no sums when asked",
          not os.path.exists(rec) and not os.path.exists(f"{TMP}/plain.sums"))
else:
    print(f"skipped the build that ships: no {PLAIN}/diatom and stubcore.so (make all stub)")

# Only the Makefile's switch may ask for it, and only replay.h's guard and
# env.c may read DIATOM_REPLAY: so no script builds it into an image
asks, reads = [], []
top = os.path.dirname(ROOT) if os.path.exists(f"{os.path.dirname(ROOT)}/mk") else ROOT
for d, dirs, files in os.walk(top):
    dirs[:] = [x for x in dirs if x not in (".git", "build", "build-native", "vendor", "node_modules", "work", "output")]
    for f in files:
        if not f.endswith((".mk", ".sh", ".py", ".c", ".h", ".yml", ".in", ".cfg")) and f not in ("Makefile", "Config.in"):
            continue
        p = os.path.join(d, f)
        rel = os.path.relpath(p, ROOT)
        try: text = open(p, errors="replace").read()
        except OSError: continue
        if re.search(r"REPLAY=1", text) and rel not in ("Makefile", "test/replay.py", "src/replay.c", "src/replay.h", "src/env.c"):
            asks.append(rel)
        if "DIATOM_REPLAY" in text.replace("DIATOM_REPLAY_", "") and rel not in ("Makefile", "test/replay.py", "src/replay.c", "src/replay.h", "src/env.c"):
            reads.append(rel)
check("nothing but the Makefile's switch asks for REPLAY=1", not asks, asks)
check("DIATOM_REPLAY is read in replay.h and env.c alone", not reads, reads)

if fails:
    print(f"check-replay: {len(fails)} failed")
    sys.exit(1)
print("check-replay: ok")
