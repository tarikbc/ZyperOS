"""A game's battery save in the folder RUN's saves= names, end to end against
the stub core. The launcher's Sync keeps each system's saves in a folder of
their own (Saves/<system>), shared as a Syncthing folder, so for such a game
it names that folder on RUN; the core's own save folder stays --save's.

  - with saves=, <rom>.srm and <rom>.rtc are written there and not in --save's;
  - the next run with saves= reads the clock back from there;
  - without it, they are written in --save's folder, as before;
  - on a disk that ignores case (the card's exFAT; this Mac's): a game's
    file the card spells in another case than the game's ("moss knight.rtc"
    for "Moss Knight.gb", a name Sync shares with a handheld that spells the
    game so) is read and written under the card's name, never renamed to
    the game's.

The stub reports 512 bytes of battery from frame 1 (STUBCORE_LATE_SRAM) and a
clock (STUBCORE_RTC). Needs build/desktop (diatom and stubcore.so) and SKIPS
without it, as check-proto does. SDL's dummy drivers: no window, no sound.

    python3 test/savesdir.py
"""
import os, socket, struct, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-savesdir-")
SAVE = f"{TMP}/Saves"
SYSTEM = f"{SAVE}/Game Boy"
ROMS = f"{TMP}/Roms"
for d in (SAVE, SYSTEM, ROMS):
    os.makedirs(d, exist_ok=True)
ROM = f"{ROMS}/Moss Knight.gb"
open(ROM, "wb").write(b"\0" * 32768)
fails = []


def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok:
        fails.append(name)


def session(keys, srm):
    """One Diatom and a game with RUN's extra keys, run until its battery is
    written at `srm` (at most 15 s: the battery is looked for every few
    frames, then written within a second), then stopped"""
    sock = f"{TMP}/d.sock"
    if os.path.exists(sock):
        os.unlink(sock)
    p = subprocess.Popen([BIN, "--socket", sock, "--save", SAVE, "--system", TMP],
                         env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                                  SDL_AUDIODRIVER="dummy", STUBCORE_RTC="1", STUBCORE_LATE_SRAM="1"),
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end = time.time() + 30
    while not os.path.exists(sock) and time.time() < end:
        time.sleep(0.05)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock)
    s.settimeout(0.05)
    buf = b""

    def until(word, seconds=30):
        nonlocal buf
        end = time.time() + seconds
        while time.time() < end:
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1)
                if l.decode().startswith(word):
                    return True
            try:
                d = s.recv(65536)
                if not d:
                    return False
                buf += d
            except socket.timeout:
                pass
        return False

    until("READY")
    s.sendall((f"RUN\tcore={STUB}\trom={ROM}" + keys + "\n").encode())
    until("RUNNING")
    end = time.time() + 15
    while not os.path.exists(srm) and time.time() < end:
        time.sleep(0.05)
    s.sendall(b"STOP\n")
    until("EXIT")
    s.sendall(b"QUIT\n")
    try:
        p.wait(30)
    except subprocess.TimeoutExpired:
        p.kill()


def clock(path):
    if not os.path.exists(path):
        return None
    data = open(path, "rb").read()
    return struct.unpack("<I", data[:4])[0] if len(data) == 16 else -len(data)


print("a game's battery save in RUN's saves= folder:")
session(f"\tsaves={SYSTEM}", f"{SYSTEM}/Moss Knight.srm")
check("with saves=, the .srm is written in that folder",
      os.path.exists(f"{SYSTEM}/Moss Knight.srm"), sorted(os.listdir(SYSTEM)))
check("and the .rtc beside it", clock(f"{SYSTEM}/Moss Knight.rtc") not in (None,), sorted(os.listdir(SYSTEM)))
check("and neither in --save's folder",
      not os.path.exists(f"{SAVE}/Moss Knight.srm") and not os.path.exists(f"{SAVE}/Moss Knight.rtc"),
      sorted(os.listdir(SAVE)))
first = clock(f"{SYSTEM}/Moss Knight.rtc")
session(f"\tsaves={SYSTEM}", f"{SYSTEM}/Moss Knight.srm")
second = clock(f"{SYSTEM}/Moss Knight.rtc")
check("the next run reads the clock back from there and goes on",
      first is not None and second is not None and second > first, (first, second))
session("", f"{SAVE}/Moss Knight.srm")
check("without saves=, they go in --save's folder, as before",
      os.path.exists(f"{SAVE}/Moss Knight.srm") and os.path.exists(f"{SAVE}/Moss Knight.rtc"),
      sorted(os.listdir(SAVE)))

open(f"{TMP}/Case", "w").close()
if os.path.exists(f"{TMP}/case"):
    # The game's clock, which Diatom writes as the game ends, kept by the
    # card under another case than the game's file: a clock of before,
    # copied in as "moss knight.rtc"
    print("\na game's file the card spells in another case than the game:")
    before = open(f"{SAVE}/Moss Knight.rtc", "rb").read()
    for n in os.listdir(SYSTEM):
        os.unlink(f"{SYSTEM}/{n}")
    open(f"{SYSTEM}/moss knight.rtc", "wb").write(before)
    was = clock(f"{SYSTEM}/moss knight.rtc")
    session(f"\tsaves={SYSTEM}", f"{SYSTEM}/Moss Knight.srm")
    names = sorted(n for n in os.listdir(SYSTEM) if n.lower() == "moss knight.rtc")
    check("written under the card's name, not renamed to the game's", names == ["moss knight.rtc"], names)
    now = clock(f"{SYSTEM}/moss knight.rtc")
    check("and it is the game's clock, read and written again", was is not None and now is not None and now > was,
          (was, now))
else:
    print("\n(a disk that tells case apart: a file in another case is another file, nothing to keep)")

print("\n" + ("ALL PASS" if not fails else f"{len(fails)} FAILED: {fails}"))
sys.exit(1 if fails else 0)
