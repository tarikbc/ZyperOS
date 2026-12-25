"""Diatom's first thread keeps its name when a core renames it.

/proc/<pid>/comm is the name of the process's first thread, and pidof, the
launcher and launch.sh find Diatom by it. A core runs on that thread, and some
name it (prctl(PR_SET_NAME), pthread_setname_np). The stub does, with
STUBCORE_RENAME, in retro_init, retro_load_game, every retro_run and
retro_reset; Diatom must have the name "diatom" back by the time it is next
asked, so this reads it after the start, in the middle of the game, and after
a reset.

SKIPS without Linux's /proc and without build/desktop.

    python3 test/thname.py
"""
import os, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BUILD = sys.argv[1] if len(sys.argv) > 1 else f"{ROOT}/build/desktop"
BIN, STUB = f"{BUILD}/diatom", f"{BUILD}/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)
if not sys.platform.startswith("linux"):
    print("skipped: not Linux (no /proc/<pid>/comm to lose)")
    sys.exit(0)

TMP = scratch.folder("diatom-thname-")
sock = f"{TMP}/d.sock"
p = subprocess.Popen([BIN, "--socket", sock, "--save", TMP, "--system", TMP],
                     env=dict(os.environ, SDL_VIDEODRIVER="dummy",
                              SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
                              STUBCORE_RENAME="core-thread"),
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
end = time.time() + 30
while not os.path.exists(sock) and time.time() < end:
    time.sleep(0.05)
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.connect(sock)
s.settimeout(0.05)
buf = b""

def pump(seconds, until=None):
    global buf
    end = time.time() + seconds
    while time.time() < end:
        try:
            d = s.recv(65536)
            if not d: return
            buf += d
        except socket.timeout:
            pass
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            if until and l.decode().startswith(until): return

def comm():
    with open(f"/proc/{p.pid}/comm") as f:
        return f.read().strip()

fails = []
def check(name, got):
    ok = got == "diatom"
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got!r}"))
    if not ok: fails.append(name)

pump(30, "READY")
check("before a game", comm())
s.sendall(f"RUN\tcore={STUB}\n".encode())
pump(30, "RUNNING")
check("after the core's start", comm())
pump(0.5)
check("after its frames", comm())
s.sendall(b"RESET\n")
pump(0.5)
check("after its reset", comm())
s.sendall(b"STOP\n")
pump(30, "EXIT")
check("after the game", comm())
s.sendall(b"QUIT\n")
try: p.wait(30)
except subprocess.TimeoutExpired: p.kill()
sys.exit(1 if fails else 0)
