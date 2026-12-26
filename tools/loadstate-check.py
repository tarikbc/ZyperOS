#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game's loading picture, the launcher and Diatom together (DESIGN.md
11.73, src/loadstate.h, diatom/src/loading.h).

    make check-loadstate          (after make native; builds Diatom and its stub)

The real launcher in desk mode's dummy window on tools/desk's sample card,
with Diatom's desktop build as the resident and Diatom's stub core standing
in for the NES's (FCEUmm), its load and its reset going on until the check
ends them (STUBCORE_LOAD_UNTIL, STUBCORE_RESET_UNTIL). As every handheld in
config/handhelds:

  - a start past hold-load: Diatom asks as the load starts, the launcher
    draws the picture at the panel's size over its last frame and writes it,
    and the order is checked, each step at its event: no picture before the
    hold; the picture once its file is complete, the panel then the
    launcher's picture (not the shelf before it, not black); the load's end,
    then the game's first frame. How soon after the hold the picture comes
    is a handheld's to measure (tools/loading-hold.py,
    docs/device-test-loading.md), not a shared runner's;
  - Reset from the in-game menu past the hold (the stub's reset going on
    until the check has its shot): RESUMING, the resume's picture with
    Zyper, the panel dimmer than the paused game while it is up, and the
    game after;
  - a start inside the hold: A on a game, and it runs; the launcher, asked
    as the load starts, stops at the load's RUNNING and writes nothing, and
    nothing is shown.

Each step reads the launcher's and Diatom's own log lines and the panel's
pixels (`tools/desk shot`). Skips without SDL2 or a built launcher.
"""
import importlib.machinery
import importlib.util
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from handhelds import ids  # noqa: E402
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
fails = []


def src_define(path, name):
    return int(re.search(rf'#define\s+{name}\s+(\d+)', (ROOT / path).read_text()).group(1))


# The frames Diatom draws its picture's come-in over and one: its loading
# frames come at least LOADING_FRAME_US apart (diatom/src/loading.c), and the
# picture is whole once the launcher's DS_MS_LOAD_IN (src/design.h) is past
IN_FRAMES = -(-src_define('src/design.h', 'DS_MS_LOAD_IN') * 1000
              // src_define('diatom/src/loading.c', 'LOADING_FRAME_US')) + 1


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def ask(sock, line, timeout=30):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    out = b''
    while True:
        b = s.recv(65536)
        if not b:
            break
        out += b
    return json.loads(out.decode() or '{}')


def png_pixels(path):
    """An 8-bit RGB or RGBA PNG's size and rows of (r, g, b), no Pillow"""
    data = Path(path).read_bytes()
    w, h, depth, ctype = struct.unpack('>IIBB', data[16:26])
    at, idat = 8, b''
    while at < len(data):
        n = struct.unpack('>I', data[at:at + 4])[0]
        kind = data[at + 4:at + 8]
        if kind == b'IDAT':
            idat += data[at + 8:at + 8 + n]
        at += 12 + n
    raw = zlib.decompress(idat)
    bpp = 4 if ctype == 6 else 3
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return w, h, [[tuple(r[x * bpp:x * bpp + 3]) for x in range(w)] for r in rows]


def grid(pic):
    """Every 4th pixel of every 4th row, as (r, g, b): of a PNG, or a grid
    already"""
    if not isinstance(pic, (str, Path)):
        return pic
    _, _, px = png_pixels(pic)
    return [row[::4] for row in px[::4]]


def mean(pic):
    g = grid(pic)
    return sum(sum(p) for row in g for p in row) / (3 * len(g) * len(g[0]))


def differs(a, b, aside=()):
    """The part of two pictures that differs, the rectangles `aside` (x, y,
    w, h in pixels) left out"""
    ga, gb = grid(a), grid(b)
    n = m = 0
    for gy, (ra, rb) in enumerate(zip(ga, gb)):
        for gx, (x, y) in enumerate(zip(ra, rb)):
            if any(rx <= gx * 4 < rx + rw and ry <= gy * 4 < ry + rh for rx, ry, rw, rh in aside):
                continue
            m += 1
            n += sum(abs(i - j) for i, j in zip(x, y)) > 24
    return n / m if m else 1.0


def loadpic(path):
    """The launcher's loading picture (diatom/src/loadpic.h), as differs()
    reads it: `to`, the picture; `from`, what the panel showed before it
    (None without); `aside`, what Diatom draws over it each frame (the bar,
    the sprite, the words), each rectangle 2 pixels wider all round"""
    data = Path(path).read_bytes() if Path(path).exists() else b''
    if len(data) < 44 or data[:4] != b'DTLD':
        return None
    w, h, _seq, flags = struct.unpack_from('<HHIH', data, 6)
    bx, by, bw, bh = struct.unpack_from('<4H', data, 16)
    sn, sx, sy, sw, sh, _fps = struct.unpack_from('<6H', data, 30)
    nwords = struct.unpack_from('<H', data, 42)[0]

    def pixels(at):     # 0xAARRGGBB little-endian: B, G, R, A
        return [[(data[o + 2], data[o + 1], data[o]) for o in range(at + y * w * 4, at + (y + 1) * w * 4, 16)]
                for y in range(0, h, 4)]
    at = 44
    to = pixels(at)
    at += w * h * 4
    frm = None
    if flags & 1:
        frm = pixels(at)
        at += w * h * 4
    at += sn * sw * sh * 4
    aside = [(bx, by, bw, bh)] if bw else []
    if sn:
        aside.append((sx, sy, sw, sh))
    for _ in range(nwords):
        _stage, x, y, ww, wh, _z = struct.unpack_from('<6H', data, at)
        aside.append((x, y, ww, wh))
        at += 12 + ww * wh * 4
    return {'w': w, 'h': h, 'to': to, 'from': frm, 'aside': [(x - 2, y - 2, ww + 4, wh + 4) for x, y, ww, wh in aside]}


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def fb_frames(fb):
    """The frames Diatom has copied into the desk frame file (diatom_deskfb.h)"""
    with open(fb, 'rb') as f:
        head = f.read(32)
    return struct.unpack_from('<I', head, 28)[0] if len(head) == 32 else 0


def frames_more(fb, n, timeout=15):
    """Waits for Diatom to copy n frames more than it has now"""
    want = fb_frames(fb) + n
    end = time.time() + timeout
    while fb_frames(fb) < want and time.time() < end:
        time.sleep(0.01)
    return fb_frames(fb) >= want


def state_until(sock, ok, timeout=15):
    """Waits for ok() of desk's `state` with no key held, a tap's let go
    come; the state it is at the end"""
    end = time.time() + timeout
    st = ask(sock, 'state')
    while not (ok(st) and not st.get('held')) and time.time() < end:
        time.sleep(0.02)
        st = ask(sock, 'state')
    return st


def focus_until(sock, ok, timeout=15):
    """Waits for ok() of the row under the menu's cursor (desk's `state`,
    src/menu_runner.c) with no key held; the row it is at the end"""
    return state_until(sock, lambda st: ok(st.get('focus')), timeout).get('focus')


def wait_log(path, text, timeout=15, count=1):
    end = time.time() + timeout
    while time.time() < end:
        if path.exists() and path.read_text(errors='replace').count(text) >= count:
            return True
        time.sleep(0.05)
    return False


def wait_match(path, pattern, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        if re.search(pattern, path.read_text(errors='replace')):
            return True
        time.sleep(0.05)
    return False


def wait_first(path, texts, timeout=15):
    """Waits for any of `texts` in the log: the one that comes first in it,
    or None"""
    end = time.time() + timeout
    while time.time() < end:
        log = path.read_text(errors='replace') if path.exists() else ''
        at = sorted((log.find(t), t) for t in texts if t in log)
        if at:
            return at[0][1]
        time.sleep(0.05)
    return None


# Diatom's lines at a loading picture (diatom/src/loading.c, show)
HOLD_LINE = re.compile(r"diatom: loading: the hold, (\d+) ms, at (\d+) ms in: its picture's file "
                       r"(complete|not there yet)")
LOOK_LINE = re.compile(r'diatom: loading: its picture at look (\d+) \(.*?\), (\d+) ms in')
GAME_LINE = 'diatom: warmup '       # the game's first frames (diatom/src/main.c)


def run(desk, tmp, device):
    card = tmp / device / 'card'
    desk.make_card(card, device, False)
    desk.card_sounds(card)
    # The demonstration card's games are names alone: bytes for the stub
    for f in (card / 'Roms/NES').glob('*.nes'):
        if f.stat().st_size == 0:
            f.write_bytes(b'NES\x1a' + bytes(range(256)) * 64)
    cores = tmp / device / 'cores'
    cores.mkdir()
    shutil.copy(STUB, cores / 'fceumm_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL[device]
    fb, dsock = tmp / device / 'fb', Path(tempfile.gettempdir()) / f'zls-{os.getpid()}-{device}.sock'
    go = tmp / device / 'reset-go'      # the reset's load ends once it is there
    load_go = tmp / device / 'load-go'  # and the start's
    sock = Path(tempfile.gettempdir()) / f'zyperos-loadstate-{os.getpid()}-{device}.sock'
    env = desk.card_env(card, None)
    # A pid file of its own: the launcher ends the Diatom that file names
    # before it starts another, and /tmp/diatom.pid may name another check's
    pidfile = tmp / device / 'diatom.pid'
    env.update(ZYPEROS_DIATOM_SOCKET=str(dsock), ZYPEROS_DIATOM_PIDFILE=str(pidfile),
               ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
               DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy', STUBCORE_RESET_UNTIL=str(go))
    dlog_path, llog_path = tmp / device / 'diatom.log', tmp / device / 'launcher.log'
    dlog = open(dlog_path, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy', STUBCORE_LOAD_UNTIL=str(load_go)),
                          stdout=dlog, stderr=subprocess.STDOUT)
    pidfile.write_text(f'{dp.pid}\n')      # as launch.sh notes it
    flags = tmp / device / 'flags'
    flags.mkdir()
    env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / device / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    llog = open(llog_path, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    shot = lambda name: (ask(sock, f'shot {tmp / device / name}'), tmp / device / name)[1]
    hold = src_define('src/design.h', 'DS_MS_HOLD_LOAD')
    try:
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        st = ask(sock, 'state')
        while not st.get('screen') and time.time() < end:
            time.sleep(0.05)
            st = ask(sock, 'state')
        # The NES's shelf, its first game, once it is drawn with it
        ask(sock, 'tap a')
        st = state_until(sock, lambda st: st.get('screen') == 'games' and st.get('focus'))
        check(st.get('screen') == 'games', f'{device}: A opens the NES\'s shelf ({st.get("screen")})')

        # A start past the hold, its load going on until the check ends it
        # (STUBCORE_LOAD_UNTIL), each step taken at its event: on a loaded
        # runner (GitHub, the Brick) the picture came 949 ms in, and the shot
        # at a fixed 1.2 s from the press caught the panel as the picture
        # began to come in over the shelf: the shelf still. When it comes is
        # a handheld's to measure (tools/loading-hold.py); here, the order.
        ask(sock, 'tap a')
        first = wait_first(dlog_path, ('diatom: loading: its picture at look', GAME_LINE))
        dl = dlog_path.read_text(errors='replace')
        held, look = HOLD_LINE.search(dl), LOOK_LINE.search(dl)
        check(first and first != GAME_LINE and held and look,
              f'{device}: a load past the hold asks for its picture, and it comes before the game\'s frames '
              f'({"the game first" if first == GAME_LINE else "no picture" if not first else "the picture first"})')
        if held and look:
            check(int(held[1]) == hold and int(held[2]) >= hold and int(look[2]) >= int(held[2]),
                  f'{device}: no picture before the hold (its {held[1]} ms of {hold} ended {held[2]} ms in, '
                  f'the file {held[3]} then; the picture at look {look[1]}, {look[2]} ms in)')
        # The launcher puts the file in place, then says it: Diatom's line can
        # come before its own
        check(wait_match(llog_path, r"loading: the start's picture, \d+x\d+ over the panel's frame, .* written in"),
              f'{device}: the launcher draws the start\'s picture over the panel\'s frame and writes it')
        # The panel once the picture has come in whole: the launcher's
        # picture, the bar and the words Diatom draws over it aside; not
        # what the panel showed before (the shelf, which the come-in starts
        # from), and not black
        check(frames_more(fb, IN_FRAMES), f'{device}: the picture comes in, {IN_FRAMES} frames')
        picture = grid(shot('picture.png'))
        pic = loadpic(f'/tmp/zyperos-loading-{p.pid}.dtld')     # src/loadstate.c, loadstate_path
        if pic and pic['from']:
            on, off = differs(picture, pic['to'], pic['aside']), differs(picture, pic['from'])
            check(on <= 0.01 and off > 0.2 and mean(picture) > 20,
                  f'{device}: while it loads the panel is the picture (not the shelf, not black: {on:.2f} of '
                  f'it off the launcher\'s picture, {off:.2f} changed from the shelf, mean {mean(picture):.0f})')
        else:
            check(False, f'{device}: the launcher\'s picture, over the shelf, read back from its file')

        # The load's end, then the game's first frame
        load_go.touch()
        check(wait_log(dlog_path, 'its picture up'), f'{device}: the load ends, its picture down')
        check(frames_more(fb, 1), f'{device}: a frame after it')
        game = grid(shot('game.png'))
        check(pic and differs(game, pic['to']) > 0.2, f'{device}: the game\'s frame replaces the picture')
        check(wait_log(dlog_path, GAME_LINE), f'{device}: the game\'s first frames')
        dl = dlog_path.read_text(errors='replace')
        order = [dl.find(t) for t in ('diatom: loading: the hold,', 'diatom: loading: its picture at look',
                                      'its picture up', GAME_LINE)]
        check(min(order) >= 0 and order == sorted(order),
              f'{device}: in Diatom\'s log the hold, the picture, its end, then the game\'s first frames '
              f'({[l for l in dl.splitlines() if "picture up" in l][:1]})')

        # Reset past the hold: Up twice from Continue, round to Reset, each
        # key once the menu has drawn the last and let it go (a tap while
        # the last is still down is no press), not at fixed times, which a
        # slow menu can come after
        ask(sock, 'tap menu')
        at = focus_until(sock, lambda f: f == 'Continue')
        for _ in range(2):
            was = at
            ask(sock, 'tap up')
            at = focus_until(sock, lambda f: f != was)
        check(at == 'Reset', f'{device}: the in-game menu, Up twice to Reset ({at})')
        paused = shot('menu.png')
        ask(sock, 'tap a')
        check(wait_log(dlog_path, 'picture shown', 5, count=2),
              f'{device}: a slow reset asks for its picture, and it comes')
        check(wait_log(llog_path, 'loading: the resume\'s picture', 5) and
              'and Zyper' in llog_path.read_text(errors='replace'),
              f'{device}: the launcher draws the resume\'s picture, with Zyper')
        # Shot once the picture has come in whole, the reset going on until
        # then (STUBCORE_RESET_UNTIL); and once the reset has ended, the
        # picture down, at a frame after it. Shot at fixed times into a 1.5 s
        # reset, a loaded runner had the menu still up at the first shot
        # (mean 52) or the picture still up at the second (mean 28).
        check(frames_more(fb, IN_FRAMES), f'{device}: the picture comes in, {IN_FRAMES} frames')
        dim = shot('reset.png')
        go.touch()
        check(wait_log(dlog_path, 'its picture up', 10, count=2), f'{device}: the reset ends, its picture down')
        check(frames_more(fb, 1), f'{device}: the game\'s frame after it')
        after = shot('after.png')
        check(mean(dim) < mean(after) - 5, f'{device}: the paused game dims under it '
              f'(mean {mean(dim):.0f}, the game after {mean(after):.0f})')

        # The handheld's reading of the same lines (tools/loading-hold.py,
        # docs/device-test-loading.md): both loads, each at the look Diatom
        # said. Late or not is a handheld's to say, not this runner's.
        r = subprocess.run([sys.executable, str(ROOT / 'tools/loading-hold.py'), '--json', str(dlog_path)],
                           capture_output=True, text=True)
        got = [json.loads(l) for l in r.stdout.splitlines() if l.startswith('{')]
        looks = [int(m[1]) for m in LOOK_LINE.finditer(dlog_path.read_text(errors='replace'))]
        check(r.returncode in (0, 1) and [g['kind'] for g in got] == ['start', 'resume'] and
              [g['look'] for g in got] == looks,
              f'{device}: tools/loading-hold.py reads the start and the resume from Diatom\'s log '
              f'({[(g["kind"], g["look"]) for g in got]}, Diatom\'s looks {looks})')
    finally:
        if p.poll() is None:
            ask(sock, 'quit')
            try:
                p.wait(timeout=30)
            except subprocess.TimeoutExpired:
                p.kill()
        if dp.poll() is None:
            dp.terminate()
            try:
                dp.wait(timeout=10)
            except subprocess.TimeoutExpired:
                dp.kill()
        llog.close()
        dlog.close()
        for f in (sock, dsock):
            if f.exists():
                f.unlink()

    # A fast start: a Diatom of its own with no slow load
    dlog_path2 = tmp / device / 'diatom-fast.log'
    dlog = open(dlog_path2, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy'), stdout=dlog, stderr=subprocess.STDOUT)
    pidfile.write_text(f'{dp.pid}\n')
    llog_path2 = tmp / device / 'launcher-fast.log'
    llog = open(llog_path2, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    try:
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        st = ask(sock, 'state')
        while not st.get('screen') and time.time() < end:
            time.sleep(0.05)
            st = ask(sock, 'state')
        ask(sock, 'tap a')
        state_until(sock, lambda st: st.get('screen') == 'games' and st.get('focus'))
        ask(sock, 'tap a')
        check(wait_log(llog_path2, 'launch:') and wait_log(dlog_path2, GAME_LINE),
              f'{device}: a fast start runs')
        # The in-game menu comes from Diatom's PAUSED, a line after its
        # RUNNING and any LOADING before that: up, the launcher has read and
        # answered them all
        ask(sock, 'tap menu')
        at = focus_until(sock, lambda f: f == 'Continue')
        dl, ll = dlog_path2.read_text(errors='replace'), llog_path2.read_text(errors='replace')
        check(at == 'Continue', f'{device}: the in-game menu after it ({at})')
        check('diatom: loading:' not in dl, f'{device}: the fast load ends inside the hold, by Diatom\'s '
              f'clock ({[l for l in dl.splitlines() if "diatom: loading:" in l][:1]})')
        # asked for and stopped at its RUNNING, or not asked at all (a load
        # that ends before Diatom's thread wakes)
        check('picture shown' not in dl and 'written in' not in ll,
              f'{device}: a start inside the hold shows nothing, and the launcher stops at its '
              f'RUNNING and writes nothing ({[l for l in ll.splitlines() if l.startswith("loading:")][:1]})')
    finally:
        if p.poll() is None:
            ask(sock, 'quit')
            try:
                p.wait(timeout=30)
            except subprocess.TimeoutExpired:
                p.kill()
        if dp.poll() is None:
            dp.terminate()
            try:
                dp.wait(timeout=10)
            except subprocess.TimeoutExpired:
                dp.kill()
        llog.close()
        dlog.close()
        for f in (sock, dsock):
            if f.exists():
                f.unlink()


def main():
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-loadstate: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-loadstate-'))
    try:
        for device in ids():   # every handheld in config/handhelds
            (tmp / device).mkdir()
            run(desk, tmp, device)
    finally:
        if fails:
            print(f'  (logs and shots kept in {tmp})')
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f'loadstate: {"all passed" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
