"""The cores mapped ahead are the ones PREMAP names, end to end against the
stub core (core.c's diatom_core_premap, main.c's premap thread).

Until 2026-12-03 the premap mapped every core in the cores folder, so a
handheld held every system's core in memory, those it never plays too
(moroboshi69 on the Discord). Now the launcher names the cores of the
systems on its home (ZyperOS's src/premap.h) and Diatom maps those alone.
The stub is copied into a cores folder under five cores' names, and:

  - PREMAP cores=fceumm maps fceumm and nothing else of the folder;
  - a game on a core it did not name still starts: its RUN opens the core,
    as a RUN always could;
  - a later PREMAP maps what its list adds, in the same Diatom (no restart),
    and leaves what is open as it is: one dlopen a core;
  - the list's order is the order of the mapping;
  - a name that is no core's file stem ("../x", "a/b", ".x") opens nothing,
    a file beside the folder included, and a core not in the folder is
    counted as not there;
  - a PREMAP with no list maps nothing.

Needs build/desktop (diatom and stubcore.so) and SKIPS without it, as
check-proto does. SDL's dummy drivers: no window, no sound.

    python3 test/premap.py
"""
import os, re, shutil, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-premap-")
CORES = f"{TMP}/ZyperOS/cores"
NAMES = ["fceumm", "mgba", "gambatte", "genesis_plus_gx", "snes9x"]
os.makedirs(CORES)
for n in NAMES:
    shutil.copy(STUB, f"{CORES}/{n}_libretro.so")
# Beside the folder, where only a name with a path in it could reach
shutil.copy(STUB, f"{TMP}/ZyperOS/x_libretro.so")
shutil.copy(STUB, f"{CORES}/.x_libretro.so")

fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

SOCK = f"{TMP}/d.sock"
ERR = f"{TMP}/d.err"
p = subprocess.Popen([BIN, "--socket", SOCK, "--cores", CORES, "--save", TMP, "--system", TMP],
                     env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                              SDL_AUDIODRIVER="dummy"),
                     stdout=subprocess.DEVNULL, stderr=open(ERR, "w"))
# The waits are the wall clock's, and only waits: each ends as soon as what
# it waits for is there
end = time.time() + 30
while not os.path.exists(SOCK) and time.time() < end:
    time.sleep(0.05)
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.connect(SOCK)
s.settimeout(0.05)
buf, got = b"", []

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
            got.append(l.decode().strip())
            if until and got[-1].startswith(until): return

def send(line):
    s.sendall((line + "\n").encode())

def log():
    return open(ERR, errors="replace").read()

def premap(line):
    """PREMAP sent, and its summary line once the thread has said it"""
    before = log().count("diatom: premapped")
    send(line)
    end = time.time() + 30
    while log().count("diatom: premapped") <= before and time.time() < end:
        pump(0.05)
    lines = [l for l in log().splitlines() if l.startswith("diatom: premapped")]
    return lines[before] if len(lines) > before else ""

def opened():
    """The cores dlopen'd so far, in order, by file name"""
    return [m.group(1) for m in re.finditer(r"^diatom: dlopen +(\S+) +[0-9.]+ ms$", log(), re.M)]

pump(30, "READY")
said = premap("PREMAP\tcores=fceumm")
check("PREMAP cores=fceumm maps fceumm", opened() == ["fceumm_libretro.so"], opened())
check("...and nothing else of the folder's five cores",
      "premapped 1 of 1 core(s) named" in said and "(0 open already, 0 not there)" in said, said)

# A game on a core the premap was not given: its RUN opens it
send(f"RUN\tcore={CORES}/mgba_libretro.so")
pump(30, "RUNNING")
check("a game on a core PREMAP did not name still starts (RUN opens it)",
      "RUNNING" in got and opened() == ["fceumm_libretro.so", "mgba_libretro.so"], (got[-3:], opened()))
pump(0.3)
send("STOP")
pump(30, "EXIT")

# More games on the card: the launcher's next list adds a core, same Diatom
pid = p.pid
said = premap("PREMAP\tcores=mgba,fceumm,gambatte")
check("a later PREMAP maps the core its list adds, gambatte",
      opened() == ["fceumm_libretro.so", "mgba_libretro.so", "gambatte_libretro.so"], opened())
check("...and leaves the two open as they are, in the same Diatom",
      "premapped 1 of 3 core(s) named" in said and "(2 open already, 0 not there)" in said
      and p.poll() is None and p.pid == pid, said)

said = premap("PREMAP\tcores=snes9x,genesis_plus_gx")
check("the list's order is the mapping's",
      opened()[-2:] == ["snes9x_libretro.so", "genesis_plus_gx_libretro.so"], opened())

said = premap("PREMAP\tcores=../x,ZyperOS/x,.x,nothere,,fceumm,")
check("names with a path, or hidden, open nothing, the file beside the folder included",
      "x_libretro.so" not in opened() and ".x_libretro.so" not in opened() and len(opened()) == 5,
      opened())
check("...each said in the log", log().count("diatom: premap: not a core's name") == 3,
      [l for l in log().splitlines() if "not a core's name" in l])
check("...and a core not in the folder is counted as not there",
      "premapped 0 of 5 core(s) named" in said and "(1 open already, 1 not there)" in said, said)

said = premap("PREMAP")
check("a PREMAP with no list maps nothing", "premapped 0 of 0 core(s) named" in said, said)
check("no core was opened twice", len(opened()) == len(set(opened())) == 5, opened())

send("QUIT")
try: p.wait(30)
except subprocess.TimeoutExpired: p.kill()

if fails:
    print(f"premap: {len(fails)} FAILED (log in {ERR})")
    sys.exit(1)
print("ok: the premap maps the cores PREMAP names, and only those")
