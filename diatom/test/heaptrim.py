"""A game's freed memory goes back to the system when the game ends.

A core's buffers are many small blocks, and the process heap keeps the pages
of what is freed: the next game, a port, or the launcher has that much less
free RAM. On glibc the heap shrinks only past its top, and the frontend's own
blocks made later sit there, so Diatom hands the rest back itself at the end
of a game (malloc_trim, src/heap.h).

The stub (STUBCORE_HEAP_MB) takes 96 MB in small blocks at a game's start,
frees them at its end and keeps one small block after them. This reads the
resident set (/proc/<pid>/status, VmRSS) of a resident Diatom before the game,
during it, and after it: the game must show, and after it the resident set must
be back near where it began.

SKIPS without Linux's /proc (the fix is glibc's) and without build/desktop.

    python3 test/heaptrim.py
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
if not os.path.exists("/proc/self/status"):
    print("skipped: no /proc (the heap's pages are glibc's, on Linux)")
    sys.exit(0)

MB = 96
TMP = scratch.folder("diatom-heaptrim-")

def rss_mb(pid):
    with open(f"/proc/{pid}/status") as f:
        for l in f:
            if l.startswith("VmRSS:"):
                return int(l.split()[1]) / 1024
    sys.exit("no VmRSS")

sock = f"{TMP}/d.sock"
p = subprocess.Popen([BIN, "--socket", sock, "--save", TMP, "--system", TMP],
                     env=dict(os.environ, SDL_VIDEODRIVER="dummy",
                              SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
                              STUBCORE_HEAP_MB=str(MB)),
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

pump(30, "READY")
before = rss_mb(p.pid)
s.sendall(f"RUN\tcore={STUB}\n".encode())
pump(30, "RUNNING")
pump(0.3)
during = rss_mb(p.pid)
s.sendall(b"STOP\n")
pump(30, "EXIT")
pump(0.3)
after = rss_mb(p.pid)
s.sendall(b"QUIT\n")
try: p.wait(30)
except subprocess.TimeoutExpired: p.kill()

print(f"  resident set: {before:.1f} MB before, {during:.1f} MB in the game, {after:.1f} MB after")
fails = []
def check(name, ok):
    print(("  ok   " if ok else "  FAIL ") + name)
    if not ok: fails.append(name)

check("the game's memory shows in the resident set", during - before > MB * 0.8)
check("after the game, less than a tenth of it is still held", after - before < MB * 0.1)
sys.exit(1 if fails else 0)
