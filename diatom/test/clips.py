"""A clip, end to end against the stub core (rewindplay.py): X in a rewind
saves one, and it is shown frame for frame as it was played, stood at, looped,
trimmed, made a video of and played on from; the game's own save, state and
tape are as they were after all of it.

    python3 test/clips.py
"""
import glob, os, re, shutil, struct, subprocess, zlib

from rewindplay import NOW, OLD, ROOT, STUB, Play, TMP, check, ended, older

H = "select+l2"
def chunks(path):
    b, at, out = open(path, "rb").read(), 8, {}
    check(f"{os.path.basename(path)[-24:]} is a PNG", b[:8] == b"\x89PNG\r\n\x1a\n", b[:8])
    while at < len(b):
        n, kind = struct.unpack(">I4s", b[at:at + 8])
        body = b[at + 8:at + 8 + n]
        if zlib.crc32(kind + body) != struct.unpack(">I", b[at + 8 + n:at + 12 + n])[0]: check("each chunk is whole", False, kind)
        out[kind.decode()] = body
        at += 12 + n
    return out
def lines(c): return dict(l.split("=", 1) for l in c["zyMt"].decode().splitlines())
def files(folder, kind): return sorted(glob.glob(f"{TMP}/{folder}/shots/*.{kind}"))
def own(folder): return {e: open(f"{TMP}/{folder}/game.{e}", "rb").read() for e in ("srm", "auto.state", "auto.rew") if os.path.exists(f"{TMP}/{folder}/game.{e}")}

SHOTS = f"shots={TMP}/a/shots/Game"
older("a")
p = Play("a", 900, f"700:select;703:{H};715:{H}+x;718:{H};730:;", f"{SHOTS}\tclipof=GB/Game = 1.gb", save="850:77")
got = files("a", "clip")
check("X in a rewind saves one clip, and says so", len(got) == 1 and f"CLIP\tpath={got[0]}" in p.said, (got, p.said[-400:]))
check("and no video", not files("a", "mp4") and not files("a", "png"), os.listdir(f"{TMP}/a/shots"))
if len(got) != 1: ended("clips")
CLIP, c = got[0], chunks(got[0])
said = lines(c)
frames, end = int(said["frames"]), None
check("it says what it is of", said["rom"] == "GB/Game = 1.gb" and said["v"] == "1" and said["core"] and said["fps"], said)
check("up to where the rewind began, all there was", 690 <= frames <= 706, said)
MINE = own("a")
played = p.ran

def show(script, frames, words="", then=(), **k):
    return Play("a", frames, script, f"{SHOTS}\t{words}", clip=CLIP, then=then, most=12, **k)
def says(what): return lambda p, ran, out: what in p.heard

# Shown from its start to its end, once; then it stands
p = show("", -1, then=[(lambda p, ran, out: len(ran) >= frames, b"PAUSE\n"), (says(b"PAUSED"), b"STOP\n")])
check("it is shown from the first frame to the last", "clip_refused" not in p.said and p.given[-frames:] is not None and len(p.ran) >= frames, (len(p.ran), p.said[-300:], p.text[-500:]))
run = p.ran[-frames - 3:]
check("every one of them, in their order", [f for f in range(1, frames)] == sorted(set(p.ran) & set(range(1, frames))), run[:20])
check("nothing of the game's own is touched", own("a") == MINE and p.battery == [NOW], p.battery)

# B is back, L1 and R1 the ones beside it, where there is one
p = show("20:b;24:;", -1, then=[(says(b"EXIT"), b"")])
check("B ends it, and says back", "CLIP\tgo=back" in p.said and "EXIT" in p.said, p.said[-300:])
p = show("20:r1;24:;40:l1;44:;", -1, "clipnav=1", then=[(says(b"EXIT"), b"")])
check("R1 with none after it is nothing, and L1 is the one before", "go=prev" in p.said and "go=next" not in p.said, p.said[-300:])

# Some seconds in, L1 is the clip's own start, as a film's is; there again, the one before
p = show("240:l1;244:;300:l1;304:;", -1, "clipnav=1", then=[(says(b"EXIT"), b"")])
check("L1 after some seconds is the clip's start, and there it is the one before", p.said.count("go=prev") == 1 and p.ran.count(5) >= 2 and len(p.ran) >= 295, (len(p.ran), p.said[-300:]))

# Paced as the game is: its sound all heard, also after a rewind, whose sound
# is not heard again; and a game too slow for the power it began with gets more
p = show("200:l2;320:;", -1, then=[(lambda p, ran, out: len(ran) >= frames + 100, b"STOP\n")])
check("none of its sound is refused, a rewind in it", "audio dropped 0 frame" in p.text, [l for l in p.text.splitlines() if "dropped" in l])
os.environ["STUBCORE_FRAME_US"] = "18000"
p = show("", -1, "power=medium", then=[(lambda p, ran, out: len(ran) >= 400, b"STOP\n")])
del os.environ["STUBCORE_FRAME_US"]
check("a clip that is late gets more power", "power up to full after a late frame" in p.text, p.text[-500:])

# A film's controls, from the launcher's parts: up as the clip starts, off some
# seconds after the last key, there again at the next, and none with VHS Effect
# on, whose controls are in the picture
PARTS, UP = f"{TMP}/a/parts.dtcf", "desktop: a clip's controls "
subprocess.run([f"{ROOT}/build/desktop/clipfoot-test", "--sample", PARTS, "1024", "768"], check=True)
over = lambda p: re.findall(re.escape(UP) + r"(\w+)", p.text)
p = show("300:a;304:;", -1, f"clipvhs=0\tclipfoot={PARTS}", then=[(lambda p, ran, out: open(out).read().count(UP) == 3, b"STOP\n"), (says(b"EXIT"), b"")])
check("a film's controls are up, go, and are back at a key", over(p)[:3] == ["on", "off", "on"], (over(p), p.text[-500:]))
p = show("", -1, f"clipvhs=1\tclipfoot={PARTS}", then=[(lambda p, ran, out: len(ran) >= 250, b"STOP\n"), (says(b"EXIT"), b"")])
check("none of them with VHS Effect on", not over(p), over(p))

# The key that saves a clip, at the foot of a rewind for as long as it is held:
# there where X saves one, and only there. The answer to X has its place
KEY = f"{TMP}/a/key.dtcf"
subprocess.run([f"{ROOT}/build/desktop/clipfoot-test", "--sample-key", KEY, "1024", "768"], check=True)
FOOT = f"shots={TMP}/foot/shots/Game\tclipfoot={KEY}"
OF = "\tclipof=GB/game.gb"
def key(script, words=FOOT + OF, **k): return Play("foot", 300, script, words, **k)
p = key(f"100:select;103:{H};200:;")
check("a rewind has the key that saves a clip, and the game has none", over(p) == ["on", "off"], over(p))
p = key(f"100:select;103:{H};106:;")
check("nor has a tap, which is slow motion's", not over(p), over(p))
p = key(f"100:select;103:{H};160:{H}+x;163:{H};400:;")
check("it goes while X is answered, and is back after that", over(p) == ["on", "off", "on", "off"] and len(files("foot", "clip")) == 1, (over(p), files("foot", "clip")))
p = key(f"100:select;103:{H};160:{H}+a;163:{H};400:;")
check("and stays beside another key's answer", over(p) == ["on", "off"], over(p))
p = key(f"100:select;103:{H};200:;", FOOT)
check("none where X saves nothing: a game with no name to save one of", not over(p), over(p))
p = key(f"100:select;103:{H};200:;", f"clipfoot={KEY}" + OF)
check("nor with no folder to save it in", not over(p), over(p))
open(f"{TMP}/foot.cheats", "w").write("01FF00C0\n")
p = key(f"100:select;103:{H};200:;", f"{FOOT}{OF}\tcheats={TMP}/foot.cheats")
check("nor with a cheat on", "cheats" in p.text and not over(p), (over(p), p.text[-600:]))
p = key("100:select;103:select+x;200:;", FOOT + OF + "\thotkeys=rewind:x")
check("nor where X is the key that is held", "rewind held" in p.text and not over(p), (over(p), p.text[-400:]))

# With VHS Effect on it is on the tape's picture, in the recorder's letters,
# and nothing is over that: the picture of a rewind held to its start
def foot(words):
    fb, seen = f"{TMP}/foot.fb", []
    def held(p, ran, out):
        try: b = open(fb, "rb").read()
        except OSError: return False
        if len(b) < 64: return False
        w, h, seq = struct.unpack_from("<III", b, 8)
        if struct.unpack_from("<I", b, 28)[0] < 700 or seq & 1: return False
        rows = range(h * 190 // 224, h * 204 // 224)
        seen[:] = [sum(b[64 + 4 * (y * w + x) + 1] > 150 for y in rows for x in range(w * 110 // 256, w))]
        return True
    os.environ.update(DIATOM_DESKFB=fb, DIATOM_SURFACE="640x480")
    p = Play("foot", -1, f"100:select;103:{H};", words, most=12, then=[(held, b"STOP\n"), (says(b"EXIT"), b"")])
    del os.environ["DIATOM_DESKFB"], os.environ["DIATOM_SURFACE"]
    os.remove(fb)
    return seen[0] if seen else -1, over(p)
(lit, up), (dark, none) = foot(f"vhs=1\t{FOOT}{OF}"), foot(f"vhs=1\t{FOOT}")
check("with VHS Effect on it is in the picture", lit > dark + 1000 and dark >= 0 and not up and not none, (lit, dark, up, none))
src = {f: open(f).read() for f in glob.glob(f"{ROOT}/src/*.c")}
check("one file alone puts them up", [os.path.basename(f) for f, s in src.items() if "diatom_port_controls(" in s] == ["clipfoot.c"], list(src)[:3])

# The menu, and what it asks for
def menu(first, *rest, script="100:x;104:;", frames=-1, words="", **k):
    """X pressed; `first` said to it, then each of `rest`, (when, line)"""
    return show(script, frames, words, then=[(says(b"PAUSED\tfor=clip"), first + b"RESUME\n"), *rest], **k)
was = len(files("a", "png"))
p = menu(b"SETCLIP\tdo=frame\n", (says(b"key=shot\tpath="), b"STOP\n"), (says(b"EXIT"), b""))
new = files("a", "png")
check("Save This Frame is a screenshot", len(new) == was + 1 and "zyRw" not in chunks(new[-1]), (new, p.said[-300:]))
check("and the menu had the clip's picture", "PREVIEW" in p.said, p.said[-300:])

# Trim: a start, an end
p = menu(b"SETCLIP\tdo=trim\n", (lambda p, ran, out: p.heard.count(b"CLIP\tpath=") == 1, b"STOP\n"), (says(b"EXIT"), b""),
         script="100:x;104:;140:a;144:;150:r2;200:;210:a;214:;")
new = [f for f in files("a", "clip") if f != CLIP]
check("Trim saves another clip, and leaves the one it is of", len(new) == 1 and open(CLIP, "rb").read(), (new, p.said[-300:], p.text[-600:]))
if new:
    t = lines(chunks(new[0]))
    check("of the part, of the same game", 60 <= int(t["frames"]) < frames and t["rom"] == said["rom"], t)
    q = Play("a", -1, "20:b;24:;", SHOTS, clip=new[0], most=12, then=[(says(b"EXIT"), b"")])
    check("and it is one that is shown", "clip_refused" not in q.said and "go=back" in q.said, q.said[-300:])
p = menu(b"SETCLIP\tdo=trim\n", (lambda p, ran, out: "too short" in open(out).read().lower() or len(ran) > 220, b"STOP\n"), (says(b"EXIT"), b""),
         script="100:x;104:;140:a;144:;150:a;154:;160:b;164:;")
check("a part of nothing is not saved", len(files("a", "clip")) == 2, files("a", "clip"))

# A loop of all of it
p = menu(b"SETCLIP\tdo=loop\tloop=1\n", (lambda p, ran, out: len(ran) > 2 * frames, b"STOP\n"), (says(b"EXIT"), b""))
check("Loop goes round", len(p.ran) > 2 * frames, len(p.ran))

# Played on from: the game takes the pad, and saves to a folder of its own
p = menu(b"SETCLIP\tdo=here\n", (lambda p, ran, out: max(ran or [0]) > frames + 200, b"STOP\n"), (says(b"EXIT"), b""), save="800:99")
check("Play from Here goes on past its end", max(p.ran) > frames + 150, max(p.ran))
check("and none of that is the game's", own("a") == MINE and p.battery == [NOW], p.battery)

# MENU there is a menu of its own, and the clip again when that is asked for.
# A state asked for there is not written: nothing of a practice run is kept
kept = f"{TMP}/a/game.3.state"
twice = lambda p, ran, out: p.heard.count(b"PAUSED\tfor=played") == 2
p = menu(b"SETCLIP\tdo=here\n", (says(b"PAUSED\tfor=played"), f"SAVE\tpath={kept}\tpreview={kept[:-6]}.bmp\nRESUME\n".encode()),
         (twice, b"SETCLIP\tdo=back\nRESUME\n"), (says(b"CLIP\tgo=back"), b""), (says(b"EXIT"), b""),
         script="100:x;104:;300:menu;304:;500:menu;504:;620:b;624:;")
check("MENU in it asks for its own menu", p.said.count("PAUSED\tfor=played") == 2, p.said[-400:])
check("no state is written there, and that is said", f"ERROR\tcode=save_failed\tmsg={kept}" in p.said and "SAVED\t" not in p.said and not glob.glob(f"{TMP}/a/game.3.*"), p.said[-400:])
check("the clip is back, and B leaves it", "CLIP\tgo=back" in p.said, p.said[-300:])
check("the resume point and the save are the game's still", own("a") == MINE)

# A video of it, only when asked for
enc = f"{ROOT}/build/desktop/fakerec"
if os.path.exists(enc):
    p = menu(b"SETCLIP\tdo=video\n", (says(b".mp4"), b"STOP\n"), (says(b"EXIT"), b""), words=f"clipenc={enc}")
    check("Export as Video makes one, and the clip stays", len(files("a", "mp4")) == 1 and os.path.exists(CLIP), (p.said[-300:], p.text[-900:]))

# Not to be shown: another core's, one that is spoilt, and with no folder for its saves
p = Play("a", -1, "", SHOTS, clip=CLIP, own="Handy", most=12, then=[(says(b"clip_refused"), b"")])
check("a clip another core made says so", "why=version" in p.said or "why=saves" in p.said, p.said[-300:])
bad = f"{TMP}/a/spoilt.clip"
open(bad, "wb").write(open(CLIP, "rb").read()[:-3000])
p = Play("a", -1, "", SHOTS, clip=bad, most=12, then=[(says(b"clip_refused"), b"")])
check("and one cut short", "why=broken" in p.said, p.said[-300:])
check("the game's own save, state and tape are as they were", own("a") == MINE)

# A core whose clips do not play as the game was played, or that nobody
# measured, has none: its file's sum says which it is (src/clipcores.h), as the
# card's index has it. The stub has each name below, and the sum beside it
rows = re.findall(r'\{ "(\w+)", +"([0-9a-f]{64})", (true|false) +\}', open(f"{ROOT}/src/clipcores.h").read())
plays, not_so = (next((r for r in rows if r[2] == k), ("none", "", k)) for k in ("true", "false"))
check("there are cores of both kinds", plays[1] and not_so[1], rows)
for name, sum_, want, what in ((plays[0], plays[1], 1, "a core that was measured has clips"), (not_so[0], not_so[1], 0, "one that plays them otherwise has none, and says so"),
                               (plays[0], "0" * 64, 0, "nor has another build of the first"), ("added", None, 0, "nor one that was added by hand")):
    z = f"{TMP}/b{want}{sum_ and sum_[:4]}/ZyperOS"
    os.makedirs(f"{z}/cores", exist_ok=True)
    so = shutil.copy(STUB, f"{z}/cores/{name}_libretro.so")
    with open(f"{z}/.files", "w") as f:
        f.write(f"{'1' * 64} 456 res/web/index.html\n" + (f"{sum_} {os.path.getsize(so)} cores/{name}_libretro.so\n" if sum_ else ""))
    folder = os.path.relpath(os.path.dirname(z), TMP)
    p = Play(folder, 400, f"200:select;203:{H};235:{H}+x;238:{H};250:;", f"shots={TMP}/{folder}/shots/Game\tclipof=GB/game.gb\tclipfoot={KEY}", core=so)
    got = files(folder, "clip")
    check(what, len(got) == want and ("no clip: this core" in p.text) == (not want) and (f"CLIP\tpath=" in p.said) == bool(want), (name, got, p.text[-400:]))
    check("and its rewind has the key for it" if want else "and no key for it in its rewind", over(p)[:1] == ["on"] * want, over(p))

# The game resumed after all that, as if nothing had been
p = Play("a", 60, words=f"resume={TMP}/a/game.auto.state")
check("the game goes on from where it was", min(p.ran[5:] or [0]) >= played[-1] - 5 and p.battery == [NOW], (p.ran[:8], played[-1], p.battery))

ended("clips")
