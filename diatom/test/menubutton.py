"""The player's MENU Button in a game (RUN menu=, ZyperOS's src/menubutton.h),
end to end, against the stub core at 10 fps (a poll a tenth of a second on
Diatom's test clock), the pad by script (DIATOM_INPUT_SCRIPT, `~` a button
that went down and up between two polls) and what the core read by the stub
(STUBCORE_INPUT_LOG):

  - menu=r3: R3 tapped or held opens the menu (PAUSED), the core never reads
    R3, and R3 held with L1 under it is MENU's screenshot (menukeys=shot:l1),
    no menu; L3 is still the game's.
  - No menu=: R3 is the game's, as ever, and opens nothing.
  - menu=select: SELECT held a second alone opens the menu as it is let go,
    the core never reading that SELECT; a short SELECT is the game's, given as
    it is let go, and no menu; SELECT held with R1 under it inside the second
    is the save hotkey, no menu.

Needs a desktop build (diatom and stubcore.so) and SKIPS without it, as
check-menu-tap does. SDL's dummy drivers: no window, no sound.

    python3 test/menubutton.py [BUILD]
"""
import os, socket, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else f"{ROOT}/build/desktop"
BIN, STUB = f"{BUILD}/diatom", f"{BUILD}/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print(f"skipped: no {BUILD}/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = tempfile.mkdtemp(prefix="diatom-menubutton-")

# The stub reads RETRO_DEVICE_ID_JOYPAD_*: SELECT 2, R 11, R2 13
SEL, R1, R2 = 1 << 2, 1 << 11, 1 << 13

fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

def frames_logged(path):
    try:
        with open(path) as f: return sum(1 for _ in f)
    except OSError: return 0

def session(name, script, polls, run_extra="", lines_out="", stub_env=None):
    """One Diatom and one game, the pad by `script`, until the core has read
    it `polls` times; the launcher's side as it is: each PAUSED (MENU let go)
    answered RESUME at once. The lines Diatom said, and port 0 of each frame
    the core read."""
    sock, log = f"{TMP}/{name}.sock", f"{TMP}/{name}.log"
    p = subprocess.Popen([BIN, "--socket", sock, "--save", TMP, "--system", TMP],
                         env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                                  SDL_AUDIODRIVER="dummy", DIATOM_TEST_CLOCK="0",
                                  DIATOM_INPUT_SCRIPT=script,
                                  STUBCORE_INPUT_LOG=log, **(stub_env or {})),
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
                l = l.decode().strip()
                got.append(l)
                if l == "PAUSED" or l.startswith("PAUSED\t"):
                    s.sendall(b"RESUME\n")

    pump(30, "READY")
    s.sendall(f"RUN\tcore={STUB}{run_extra}\n{lines_out}".encode())
    # However slowly this machine runs it: the script counts polls, one a
    # frame, and a fixed wait ended before the script did on a CI runner
    end = time.time() + 120
    while frames_logged(log) < polls and time.time() < end:
        pump(0.2)
    # Every line said before the STOP's EXIT, however late this script
    # reads them
    s.sendall(b"STOP\n")
    pump(30, "EXIT")
    s.sendall(b"QUIT\n")
    try: p.wait(30)
    except subprocess.TimeoutExpired: p.kill()
    pads = []
    try:
        for line in open(log):
            pads.append(int(line.split()[1]))
    except OSError:
        pass
    return got, pads

def paused(got):
    return sum(1 for l in got if l == "PAUSED" or l.startswith("PAUSED\t"))

# The stub reads RETRO_DEVICE_ID_JOYPAD_*: SELECT 2, R 11, L3 14, R3 15
SEL, L3, R3 = 1 << 2, 1 << 14, 1 << 15
SLOW = {"STUBCORE_FRAME_US": "100000"}

# R3 as MENU: a tap, a hold, R3+L1 the screenshot, L3 the game's
R3RUN = ";".join([
    "10:~r3", "11:",                     # R3 tapped: the menu
    "20:r3", "26:",                      # R3 held 0.6 s: the menu
    "34:r3", "36:r3+l1", "38:r3", "40:", # R3+L1: MENU's screenshot, no menu
    "50:l3", "54:",                      # L3: the game's
])
got, pads = session("r3", R3RUN, 70, f"\tmenu=r3\tmenukeys=shot:l1\tshots={TMP}/shot", "", SLOW)
check("menu=r3: the core read the pad", len(pads) >= 65, len(pads))
check("menu=r3: R3 tapped, then held, opens the menu twice", paused(got) == 2,
      [l for l in got if l.startswith("PAUSED")])
check("menu=r3: R3+L1 is MENU's screenshot", "HOTKEY\tkey=shot" in got,
      [l for l in got if l.startswith("HOTKEY")])
check("menu=r3: the core never reads R3", not any(b & R3 for b in pads),
      [(i, b) for i, b in enumerate(pads) if b & R3][:6])
check("menu=r3: L3 is still the game's", any(b & L3 for b in pads), None)
L3_AT = [i for i, b in enumerate(pads) if b & L3]

# No menu=: R3 the game's, as ever
got, pads = session("plain", ";".join(["10:r3", "16:"]), 30, "", "", SLOW)
check("no menu=: R3 reaches the game", any(b & R3 for b in pads), None)
check("no menu=: and opens nothing", paused(got) == 0, [l for l in got if l.startswith("PAUSED")])

# SELECT held as MENU
SELRUN = ";".join([
    "10:select", "24:",                     # held 1.4 s: the menu as it is let go
    "34:select", "36:",                     # 0.2 s: the game's SELECT, no menu
    "46:select", "47:select+~r1", "48:select", "49:",   # SELECT, R1 tapped: save
])
got, pads = session("select", SELRUN, 70, "\tmenu=select", "", SLOW)
check("menu=select: SELECT held a second opens the menu once", paused(got) == 1,
      [l for l in got if l.startswith("PAUSED")])
check("menu=select: SELECT+R1 inside the second still saves", got.count("HOTKEY\tkey=save") == 1,
      [l for l in got if l.startswith("HOTKEY")])
held_sel = [i for i, b in enumerate(pads) if b & SEL]
# The log's frames run as far behind the script's polls as L3's showed: the
# poll its press went down at is the first frame it was read
lag = L3_AT[0] - 50 if L3_AT else 0
check("menu=select: the core reads the short SELECT, and only after it was let go",
      bool(held_sel) and all(i - lag >= 36 for i in held_sel), (lag, held_sel[:8]))
check("menu=select: the core never reads the held one",
      not any(10 <= i - lag <= 26 for i in held_sel), (lag, held_sel[:8]))

if fails:
    print(f"menubutton: {len(fails)} FAILED")
    sys.exit(1)
print("menubutton: all passed")
