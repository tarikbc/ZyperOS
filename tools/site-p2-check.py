#!/usr/bin/env python3
"""zyperos.com's Player 2 demo, played in headless Chrome.

    python3 tools/site-p2-check.py [--site DIR] [--shots DIR] [--only NAME...]

The landing page's Player 2 section has a phone whose page is the Player 2
page itself (res/web/play, laid out at /play-demo/ by mk/site_play.py) and a
game of its own, Fetch (site/player-two.js), on the phone and on the
handheld. This builds the site as Cloudflare Pages does (sh mk/site.sh), or
takes one built already (--site), serves it from this process and plays it:

- nothing of the demo loads before the section comes near
- the phone's page is the play page: it says Player 2, and its picture is
  the handheld's, pixel for pixel
- the pad plays: the keyboard on a laptop, touches on a phone, each through
  the play page's own code; a touch on the picture scrolls the site's page
- a mouse and a keyboard, the focus wherever a real click left it: after a
  click on the pad, on Start or on the picture the arrows steer Zyper and
  do not scroll the site's page; before the game runs they scroll it
- the whole game: a walk, a jump and two flights fetch four toys, Player 1
  fetches his four at the visitor's pace, and the end comes at eight
- START pauses, SELECT begins again, a section out of view pauses
- Reduce Motion: nothing moves until the visitor starts, and the game plays
- a dark page: the valley at night, on both screens
- each of the site's languages has its page for the phone
- from a small phone to a wide screen: no sideways scroll, the phone whole on
  the screen, every part of the play page inside it

--shots DIR keeps pictures of the section as it goes. Needs Google Chrome
(CHROME= names another), as tools/play-check.py.
"""
import argparse
import base64
import functools
import http.server
import importlib.util
import json
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('readme_shots', ROOT / 'tools/readme-shots.py')
rs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rs)

CHROME_FLAGS = ['--disable-renderer-backgrounding', '--disable-background-timer-throttling',
                '--disable-backgrounding-occluded-windows']
MOUSE = '--blink-settings=primaryPointerType=4,availablePointerTypes=4,primaryHoverType=2,availableHoverTypes=2'
KEYS = {
    'ArrowUp': ('ArrowUp', 'ArrowUp', 38), 'ArrowDown': ('ArrowDown', 'ArrowDown', 40),
    'ArrowLeft': ('ArrowLeft', 'ArrowLeft', 37), 'ArrowRight': ('ArrowRight', 'ArrowRight', 39),
    'z': ('z', 'KeyZ', 90), 'x': ('x', 'KeyX', 88), 'Shift': ('Shift', 'ShiftLeft', 16),
    'Enter': ('Enter', 'Enter', 13), 'Escape': ('Escape', 'Escape', 27),
}
GROUND = 188

failures = 0
shots = None


def check(ok, what):
    global failures
    print(('  ok: ' if ok else '  FAIL: ') + what, flush=True)
    if not ok:
        failures += 1
    return ok


def wait_for(pred, seconds, step=0.05):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        v = pred()
        if v:
            return v
        time.sleep(step)
    return pred()


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


def serve(folder):
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=str(folder)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


class Browser:
    def __init__(self, chrome, profile):
        self.p = subprocess.Popen(
            [chrome, '--headless=new', '--remote-debugging-port=0', f'--user-data-dir={profile}',
             '--no-first-run', '--no-default-browser-check', '--hide-scrollbars',
             '--disable-background-networking', '--disable-component-update', '--disable-sync',
             '--no-pings', MOUSE] + CHROME_FLAGS + ['about:blank'],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        port = profile / 'DevToolsActivePort'
        if not wait_for(lambda: (port.is_file() and port.read_text().strip()) or self.p.poll() is not None, 30, 0.1) \
                or not port.is_file():
            self.close()
            raise RuntimeError('Chrome did not come up')
        self.port = port.read_text().split()[0]

    def tab(self, width, height, scale, phone):
        req = urllib.request.Request(f'http://127.0.0.1:{self.port}/json/new?about:blank', method='PUT')
        return Tab(self, json.load(urllib.request.urlopen(req, timeout=30)), width, height, scale, phone)

    def close(self):
        if self.p.poll() is None:
            self.p.terminate()
            try:
                self.p.wait(timeout=10)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait()


class Tab:
    def __init__(self, browser, target, width, height, scale, phone):
        self.browser, self.id, self.size = browser, target['id'], (width, height, scale)
        self.dt = rs.DevTools(target['webSocketDebuggerUrl'])
        self.dt.call('Page.enable')
        self.dt.call('Runtime.enable')
        self.dt.call('Emulation.setDeviceMetricsOverride', width=width, height=height,
                     deviceScaleFactor=scale, mobile=phone)
        if phone:
            self.dt.call('Emulation.setTouchEmulationEnabled', enabled=True, maxTouchPoints=5)
        self.dt.call('Emulation.setFocusEmulationEnabled', enabled=True)
        # Every error a page's script throws, for the check's last line
        self.dt.call('Page.addScriptToEvaluateOnNewDocument', source="""
            window.__errors = (window.top === window ? [] : window.top.__errors);
            window.addEventListener('error', e => window.top.__errors.push(String(e.message)));
            window.addEventListener('unhandledrejection', e => window.top.__errors.push(String(e.reason)));""")

    def media(self, scheme='light', still=False):
        self.dt.call('Emulation.setEmulatedMedia', features=[
            {'name': 'prefers-color-scheme', 'value': scheme},
            {'name': 'prefers-reduced-motion', 'value': 'reduce' if still else 'no-preference'}])

    def js(self, expr):
        return self.dt.js(expr)

    def until(self, expr, seconds=30):
        return self.dt.until(expr, seconds, 0.05)

    def open(self, url):
        self.dt.call('Page.navigate', url=url)
        return self.until("document.readyState === 'complete'")

    def key(self, name, down):
        k, code, vk = KEYS[name]
        self.dt.call('Input.dispatchKeyEvent', type='keyDown' if down else 'keyUp', key=k, code=code,
                     windowsVirtualKeyCode=vk, nativeVirtualKeyCode=vk)

    def click(self, x, y):
        """A real click of the mouse, so the focus goes where a visitor's would"""
        self.dt.call('Input.dispatchMouseEvent', type='mouseMoved', x=x, y=y)
        for kind in ('mousePressed', 'mouseReleased'):
            self.dt.call('Input.dispatchMouseEvent', type=kind, x=x, y=y, button='left', buttons=1, clickCount=1)

    def touch(self, kind, points):
        self.dt.call('Input.dispatchTouchEvent', type=kind,
                     touchPoints=[{'x': x, 'y': y, 'id': i} for i, (x, y) in points.items()])

    def shot(self, name, clip=None):
        if not shots:
            return
        more = {'clip': dict(clip, scale=1), 'captureBeyondViewport': True} if clip else {}
        data = self.dt.call('Page.captureScreenshot', format='png', **more)['data']
        (shots / f'{name}.png').write_bytes(base64.b64decode(data))

    def close(self):
        try:
            urllib.request.urlopen(f'http://127.0.0.1:{self.browser.port}/json/close/{self.id}', timeout=10)
        except OSError:
            pass


# ---- what the checks read ---------------------------------------------------

SECTION = "document.querySelector('.player-two')"
PAGE = "document.querySelector('[data-p2-page]')"
INSIDE = f"{PAGE}.contentWindow"


def game(tab):
    return tab.js('window.p2fetch ? window.p2fetch.state : null')


def to_section(tab):
    """The section in view, the demo loaded and the phone's page playing. The
    page above it grows as its pictures come (they load as the scroll passes
    them), so the phone is brought to the middle until it stays there: at
    once, not by the site's smooth scroll, which goes on for some frames after
    the call and moved the page under the next test on a slow machine; and it
    stays there once two frames are drawn with it in one place, however long
    those take."""
    middle = f"{SECTION}.querySelector('.p2-phone').scrollIntoView({{ block: 'center', behavior: 'instant' }})"
    tab.js(middle)
    ok = tab.until(f"{SECTION}.dataset.p2Demo === 'ready' && window.p2fetch && {INSIDE}.P2DEMO.open"
                   f" && {INSIDE}.p2.frame > 0", 30)
    top = None
    for _ in range(40):
        tab.js(middle)
        now = tab.js(f"""new Promise(done => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(() =>
            done(Math.round({SECTION}.querySelector('.p2-phone').getBoundingClientRect().top)), 50))))""")
        if now == top:
            break
        top = now
    return ok and tab.until('window.p2fetch.state.visible', 5)


def pace(tab):
    """Said, not held: how fast this machine draws the page, and what the
    handheld is drawn as, for whoever reads a red run"""
    fps = tab.js("""new Promise(done => { let n = 0; const from = performance.now();
        const next = now => { n++; if (now - from < 1000) requestAnimationFrame(next); else done(n * 1000 / (now - from)); }; requestAnimationFrame(next); })""")
    model = tab.js(f"{SECTION}.querySelector('.p2-handheld').dataset.p2Model")
    print(f"  {fps:.1f} frames a second here, the handheld's model: {model}", flush=True)


def said(tab):
    """For a red row: what the game was at then, in its own words"""
    s = game(tab) or {}
    text = tab.js(f"{SECTION}.querySelector('[data-p2-status]').textContent")
    return f"running {s.get('running')}, visible {s.get('visible')}, score {s.get('score')}, pad {s.get('pad')}, at {s.get('elapsed', 0):.1f} s: {text}"


def clip_of(tab, selector, pad=0):
    r = tab.js(f"""(() => {{ const r = document.querySelector({json.dumps(selector)}).getBoundingClientRect();
        return {{ x: r.left + scrollX - {pad}, y: r.top + scrollY - {pad}, width: r.width + {2 * pad}, height: r.height + {2 * pad} }}; }})()""")
    return r


def in_phone(tab, selector):
    """The middle of a part of the phone's page, in the site's page's own px"""
    return tab.js(f"""(() => {{ const f = {PAGE}.getBoundingClientRect();
        const r = {INSIDE}.document.querySelector({json.dumps(selector)}).getBoundingClientRect();
        return [f.left + r.left + r.width / 2, f.top + r.top + r.height / 2, r.width, r.height]; }})()""")


def same_picture(tab):
    """The phone's picture is the handheld's, pixel for pixel, once the phone
    has drawn the frame the game showed last"""
    return tab.until(f"""(() => {{
        const a = {SECTION}.querySelector('[data-p2-screen="handheld"]'), b = {INSIDE}.document.getElementById('screen');
        if (a.width !== b.width || a.height !== b.height) return false;
        const x = a.getContext('2d').getImageData(0, 0, a.width, a.height).data;
        const y = b.getContext('2d').getImageData(0, 0, b.width, b.height).data;
        for (let i = 0; i < x.length; i++) if (x[i] !== y[i]) return false;
        return true; }})()""", 5)


def hold(tab, keys):
    """Exactly these keys held, of the ones the game uses"""
    for k in ('ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', 'x', 'z'):
        want = k in keys
        if want != (k in tab.held):
            tab.key(k, want)
    tab.held = set(keys)


def fetch_next(tab, seconds=25):
    """Player 2 to his bubble by the keyboard, as a visitor would: a walk
    under it, a jump at it, or a flight to it. True once his count is up."""
    start = game(tab)['players'][1]['count']
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        s = game(tab)
        you, b = s['players'][1], s['bubbles'][1]
        if you['count'] > start:
            hold(tab, ())
            return True
        if not b or not s['running']:
            hold(tab, ())
            time.sleep(0.03)
            continue
        dx, dy = b['x'] - you['x'], b['y'] - (you['y'] - 17)
        height = GROUND - b['y']
        keys = set()
        if height < 26:
            keys.add('ArrowRight' if b['x'] > you['x'] else 'ArrowLeft')
        elif height < 58:
            if abs(b['x'] - you['x']) > 8:
                keys.add('ArrowRight' if b['x'] > you['x'] else 'ArrowLeft')
            elif you['mode'] == 'ground':
                keys.add('x')
        else:
            keys.add('x')
            if abs(dx) > 5:
                keys.add('ArrowRight' if dx > 0 else 'ArrowLeft')
            if you['mode'] != 'ground' and abs(dy) > 5:
                keys.add('ArrowDown' if dy > 0 else 'ArrowUp')
        if you['mode'] == 'ground' and 'x' in tab.held:
            # Only a new press leaves the ground: let go, then press again. At
            # any height: A pressed as he comes down from the last toy is
            # still held when he lands, and he stood there until the time was up
            keys.discard('x')
        hold(tab, keys)
        time.sleep(0.02)
    hold(tab, ())
    return False


# ---- the checks ---------------------------------------------------------------

def lazy(tab, base):
    print('lazy: nothing of the demo before the section comes near', flush=True)
    tab.open(base + '/index.html')
    time.sleep(0.5)
    check(tab.js(f"!{PAGE}.getAttribute('src') && !window.P2FETCH && !window.p2fetch"),
          'at the top of the page the phone has no page and the game has no art')
    check(tab.js("!performance.getEntriesByType('resource').some(r => /play-demo|player-two-art/.test(r.name))"),
          'and no file of either was asked for')
    check(to_section(tab), 'in view, the art and the phone\'s page load and the page plays')


def page_is_real(tab, base):
    print('page: the phone shows the Player 2 page itself', flush=True)
    tab.open(base + '/index.html')
    to_section(tab)
    for name in ('play.js', 'pad.js', 'art.js', 'frame.js', 'play.css'):
        served = urllib.request.urlopen(f'{base}/play-demo/{name}', timeout=10).read()
        check(served == (ROOT / 'res/web/play' / name).read_bytes(), f'/play-demo/{name} is res/web/play\'s, byte for byte')
    check(tab.js(f"{INSIDE}.document.getElementById('state').textContent") == 'Player 2', 'it says Player 2')
    check(tab.js(f"{INSIDE}.document.getElementById('game').dataset.state") == 'playing', 'and is playing')
    size = tab.js(f"(() => {{ const c = {INSIDE}.document.getElementById('screen'); return [c.width, c.height]; }})()")
    check(size == [288, 216], f'its picture is the game\'s 288 by 216 ({size})')
    check(same_picture(tab), 'and is the handheld\'s picture, pixel for pixel')
    shown = tab.js(f"""(() => {{ const c = {INSIDE}.document.getElementById('screen').getBoundingClientRect();
        return c.width * devicePixelRatio / 288; }})()""")
    check(abs(shown - round(shown)) < 0.01, f'a game pixel is a whole number of the screen\'s ({shown:.3f})')
    tab.shot('ready', clip_of(tab, '.p2-stage', 10))


def keyboard(tab, base):
    print('keyboard: the whole game, as a visitor at a laptop plays it', flush=True)
    tab.open(base + '/index.html')
    to_section(tab)
    tab.held = set()
    tab.js(f"{SECTION}.querySelector('.p2-phone').focus()")
    check(game(tab)['running'] is False, 'the game waits')
    pace(tab)
    tab.key('ArrowRight', True)
    check(tab.until('window.p2fetch.state.running', 5), 'the first key starts it')
    check(tab.until('(window.p2fetch.state.pad & 128) !== 0', 5), 'the key came through the play page, as Right on its pad')
    x0 = game(tab)['players'][1]['x']
    check(tab.until(f'window.p2fetch.state.players[1].x > {x0 + 6}', 5), 'Right walks Player 2 to the right')
    tab.held = {'ArrowRight'}
    for n, how in enumerate(('a walk', 'a jump', 'a flight', 'a longer flight')):
        check(fetch_next(tab), f'toy {n + 1}: {how} fetches it')
        if n == 1:
            tab.shot('playing', clip_of(tab, '.p2-stage', 10))
    check(tab.until('window.p2fetch.state.score === 8', 40), 'Player 1 fetches his four: eight toys')
    check(tab.js(f"{SECTION}.querySelector('[data-p2-progress]').textContent").startswith('8 / 8'), 'the page says 8 / 8')
    check(game(tab)['party'], 'the end begins')
    time.sleep(1.2)
    tab.shot('party', clip_of(tab, '.p2-stage', 10))
    # A phone turned round, or its address bar: the page has another size for a
    # moment, with the demo out of it, and the end goes on; out of view for
    # longer it waits, and goes on by itself when it is back
    w, h, scale = tab.size
    tab.dt.call('Emulation.setDeviceMetricsOverride', width=w, height=120, deviceScaleFactor=scale, mobile=False)
    tab.js('scrollBy({ top: -1500, behavior: "instant" })')
    time.sleep(0.1)
    tab.dt.call('Emulation.setDeviceMetricsOverride', width=w, height=h, deviceScaleFactor=scale, mobile=False)
    to_section(tab)
    check(tab.until('window.p2fetch.state.running', 5), 'the end goes on after another size for a moment')
    tab.js('scrollTo({ top: 0, behavior: "instant" })')
    check(tab.until('!window.p2fetch.state.running && !window.p2fetch.state.complete', 5), 'out of view, the end waits')
    to_section(tab)
    done = tab.until('window.p2fetch.state.complete', 15)
    check(done, 'and the game is complete' + ('' if done else f' ({said(tab)})'))
    check(tab.js(f"{SECTION}.dataset.p2State") == 'complete', 'the section says so')
    tab.key('x', True)
    tab.key('x', False)
    check(tab.until('window.p2fetch.state.running && window.p2fetch.state.score === 0', 5), 'a button plays again, from nothing')


def clicks(tab, base):
    """The focus is never given by script here: it is wherever a real click
    left it. A click on the pad does not move it (the pad keeps a press from
    doing that), so the keys must reach the game from the site's own page."""
    print('clicks: a mouse and a keyboard, the focus where the click left it', flush=True)
    tab.open(base + '/index.html')
    to_section(tab)
    tab.held = set()
    scrolled = lambda: tab.js('Math.round(scrollY)')
    walks = lambda key, sign, why: (tab.key(key, True),
                                    check(tab.until(f"window.p2fetch.state.players[1].x * {sign} > {game(tab)['players'][1]['x'] * sign + 6}", 5), why),
                                    tab.key(key, False))
    # Before the game runs, the keys are the page's own
    top = scrolled()
    tab.key('ArrowDown', True)
    tab.key('ArrowDown', False)
    check(tab.until(f'Math.round(scrollY) > {top}', 3), 'before the game runs, Down scrolls the page')
    to_section(tab)
    # A click on A, in the phone's page
    x, y, _, _ = in_phone(tab, '#a')
    tab.click(x, y)
    check(tab.until('window.p2fetch.state.running', 5), 'a click on A in the phone starts the game')
    top = scrolled()
    walks('ArrowLeft', -1, 'then Left walks Player 2, with no click on the frame first')
    for key in ('ArrowDown', 'ArrowUp', 'ArrowDown'):
        tab.key(key, True)
        time.sleep(0.15)
        tab.key(key, False)
    time.sleep(0.3)
    check(scrolled() == top, f'and the arrows do not scroll the page: {top}, now {scrolled()}')
    check(tab.until('window.p2fetch.state.pad === 0', 5), 'with every key let go, nothing is held')
    # A click on the Start button, and on the picture in the phone
    for part, find in (('the Start button', lambda: tab.js(f"""(() => {{ const r = {SECTION}.querySelector('[data-p2-play]').getBoundingClientRect();
            return [r.left + r.width / 2, r.top + r.height / 2]; }})()""")), ('the picture in the phone', lambda: in_phone(tab, '#view')[:2])):
        tab.open(base + '/index.html')
        to_section(tab)
        x, y = find()
        tab.click(x, y)
        if part == 'the picture in the phone':
            check(game(tab)['running'] is False, 'a click on the picture gives the phone the keys, and the game waits')
        top = scrolled()
        walks('ArrowRight', 1, f'after a click on {part}, Right walks Player 2')
        tab.key('ArrowDown', True)
        time.sleep(0.15)
        tab.key('ArrowDown', False)
        time.sleep(0.3)
        check(scrolled() == top, f'and Down does not scroll the page: {top}, now {scrolled()}')


def pause(tab, base):
    print('pause: START, SELECT, out of view', flush=True)
    tab.open(base + '/index.html')
    to_section(tab)
    tab.js(f"{SECTION}.querySelector('.p2-phone').focus()")
    if not game(tab)['running']:
        tab.key('ArrowLeft', True)
        tab.key('ArrowLeft', False)
        tab.until('window.p2fetch.state.running', 5)
    # Down as long as a thumb is: the play page says it again meanwhile
    tab.key('Enter', True)
    time.sleep(0.35)
    tab.key('Enter', False)
    check(tab.until('!window.p2fetch.state.running && window.p2fetch.state.started', 5), 'START pauses')
    time.sleep(0.25)
    check(game(tab)['running'] is False, 'and it stays paused')
    check(tab.js(f"{SECTION}.dataset.p2State") == 'paused', 'the section says paused')
    tab.key('Enter', True)
    tab.key('Enter', False)
    check(tab.until('window.p2fetch.state.running', 5), 'START again goes on')
    tab.js('scrollTo(0, 0)')
    check(tab.until('!window.p2fetch.state.running', 5), 'out of view, it pauses')
    to_section(tab)
    tab.js(f"{SECTION}.querySelector('.p2-phone').focus()")
    tab.key('Shift', True)
    tab.key('Shift', False)
    check(tab.until('!window.p2fetch.state.started && window.p2fetch.state.score === 0', 5), 'SELECT begins again')


def touches(tab, base):
    print('touch: a phone\'s thumbs on the pad, and a thumb on the picture', flush=True)
    tab.open(base + '/index.html')
    check(to_section(tab), 'the demo loads on a phone')
    pace(tab)
    tab.shot('phone', clip_of(tab, '.p2-phone', 8))
    x, y, w, h = in_phone(tab, '#dpad')
    right = (x + w * 0.33, y)
    x0 = game(tab)['players'][1]['x']
    tab.touch('touchStart', {1: right})
    check(tab.until('window.p2fetch.state.running', 5), 'a thumb on the d-pad starts the game')
    check(tab.until(f'window.p2fetch.state.players[1].x > {x0 + 6}', 5), 'its right arm walks Player 2 to the right')
    ax, ay, _, _ = in_phone(tab, '[data-id="a"]') if tab.js(f"!!{INSIDE}.document.querySelector('[data-id=\"a\"]')") else (None, None, 0, 0)
    if ax is None:
        box = tab.js(f"""(() => {{ const f = {PAGE}.getBoundingClientRect(), d = {INSIDE}.document;
            const r = d.getElementById('dpad').getBoundingClientRect(); return [f.left + d.documentElement.clientWidth - r.left - r.width / 4, f.top + r.top + r.height / 4]; }})()""")
        ax, ay = box
    tab.touch('touchStart', {1: right, 2: (ax, ay)})
    check(tab.until("window.p2fetch.state.players[1].mode !== 'ground'", 5), 'a second thumb on A jumps while the first walks')
    tab.shot('phone-held', clip_of(tab, '.p2-phone', 8))
    tab.touch('touchEnd', {})
    check(tab.until('window.p2fetch.state.pad === 0', 5), 'both lifted, nothing is held')
    # A thumb on the picture scrolls the site's page
    px, py, _, _ = in_phone(tab, '#view')
    top = tab.js('scrollY')
    # By the touches themselves: Chromium's own scroll gesture moves nothing in its Linux build
    tab.touch('touchStart', {1: (px, py)})
    for i in range(1, 17):
        tab.touch('touchMove', {1: (px, py - i * 10)})
        time.sleep(0.016)
    tab.touch('touchEnd', {})
    check(tab.until(f'Math.abs(scrollY - {top}) > 100', 5), 'a drag on the picture scrolls the page')
    check(game(tab)['pad'] == 0, 'and presses nothing')


def still(tab, base):
    print('still: Reduce Motion', flush=True)
    tab.media(still=True)
    tab.open(base + '/index.html')
    check(to_section(tab), 'the demo loads')
    a = game(tab)['elapsed']
    time.sleep(0.6)
    check(game(tab)['elapsed'] == a, 'nothing moves while it waits')
    tab.js(f"{SECTION}.querySelector('[data-p2-play]').click()")
    check(tab.until('window.p2fetch.state.running', 5), 'Start demo starts the game')
    tab.held = set()
    check(fetch_next(tab), 'and it plays: the first toy')
    tab.media()


def dark(tab, base):
    print('dark: the valley at night', flush=True)
    tab.media('dark')
    tab.open(base + '/index.html')
    check(to_section(tab), 'the demo loads')
    pace(tab)
    sky = tab.js(f"""(() => {{ const c = {SECTION}.querySelector('[data-p2-screen="handheld"]');
        return [...c.getContext('2d').getImageData(150, 3, 1, 1).data]; }})()""")
    check(sky[2] < 100, f'the handheld\'s sky is the night\'s ({sky[:3]})')
    check(same_picture(tab), 'and the phone\'s picture is the same night')
    check(tab.js(f"getComputedStyle({INSIDE}.document.documentElement).backgroundColor") != 'rgb(230, 228, 218)',
          'the phone\'s page is the dark one')
    tab.shot('dark', clip_of(tab, '.p2-stage', 10))
    tab.media('light')
    check(tab.until(f"""(() => {{ const c = {SECTION}.querySelector('[data-p2-screen="handheld"]');
        return c.getContext('2d').getImageData(150, 3, 1, 1).data[2] > 200; }})()""", 5), 'a light page turns it to day at once')
    check(same_picture(tab), 'on the phone too')
    tab.media()


def languages(tab, base):
    print('languages: each has its page for the phone', flush=True)
    codes = [(l['code'], l['dir']) for l in json.loads((ROOT / 'site/i18n/languages.json').read_text())['languages']]
    for code, folder in codes:
        tab.open(f'{base}/{folder + "/" if folder else ""}index.html')
        ok = to_section(tab)
        lang = tab.js(f"{INSIDE}.document.documentElement.lang") if ok else None
        said = tab.js(f"{INSIDE}.document.getElementById('state').textContent") if ok else None
        check(ok and lang == code and said, f'{code}: the phone\'s page is in {code} ("{said}")')


def sizes(tab, base):
    print('sizes: phones, a tablet and computers', flush=True)
    for name, w, h, scale, phone in (('a small phone', 320, 568, 2, True), ('a phone', 360, 740, 3, True), ('a large phone', 430, 932, 3, True),
                                     ('a tablet', 768, 1024, 2, True), ('a small laptop', 1024, 700, 1, False), ('a wide screen', 1680, 1000, 1, False)):
        tab.dt.call('Emulation.setDeviceMetricsOverride', width=w, height=h, deviceScaleFactor=scale, mobile=phone)
        tab.open(base + '/index.html')
        ok = to_section(tab)
        m = tab.js(f"""(() => {{ const d = {INSIDE}.document, f = {PAGE}.getBoundingClientRect(), s = {SECTION}.getBoundingClientRect();
            const parts = [...d.querySelectorAll('#pad > *, #view, .bar')].filter(e => e.getBoundingClientRect().width)
                .map(e => e.getBoundingClientRect());
            const c = d.getElementById('screen').getBoundingClientRect();
            return {{ wide: document.documentElement.scrollWidth, view: innerWidth, left: f.left, right: f.right, fw: f.width, fh: f.height,
                out: parts.filter(r => r.left < -0.5 || r.top < -0.5 || r.right > d.documentElement.clientWidth + 0.5 || r.bottom > d.documentElement.clientHeight + 0.5).length,
                pixel: c.width * devicePixelRatio / 288, room: c.width / d.documentElement.clientWidth,
                pad: d.getElementById('dpad').getBoundingClientRect().width }}; }})()""") if ok else None
        if not check(bool(m), f'{name} ({w} wide): the demo loads'):
            continue
        check(m['wide'] <= m['view'], f'{name}: the page has no sideways scroll ({m["wide"]} of {m["view"]})')
        check(m['left'] >= 0 and m['right'] <= m['view'], f'{name}: the phone is whole on the screen')
        check(m['out'] == 0, f'{name}: every part of the play page is inside the phone ({m["fw"]:.0f} by {m["fh"]:.0f})')
        whole = abs(m['pixel'] - round(m['pixel'])) < 0.01
        check(whole or m['room'] > 0.9, f'{name}: a game pixel is whole, or the picture has the phone\'s width ({m["pixel"]:.2f})')
        check(m['pad'] >= 96, f'{name}: the d-pad is a thumb\'s size ({m["pad"]:.0f} px)')
        tab.shot('size-' + name.replace(' ', '-'), clip_of(tab, '.p2-stage', 8))


CASES = [('lazy', lazy, 'laptop'), ('page', page_is_real, 'laptop'), ('keyboard', keyboard, 'laptop'), ('clicks', clicks, 'laptop'), ('pause', pause, 'laptop'),
         ('touch', touches, 'phone'), ('still', still, 'laptop'), ('dark', dark, 'laptop'), ('languages', languages, 'laptop'), ('sizes', sizes, 'phone')]


def main():
    global shots
    ap = argparse.ArgumentParser()
    ap.add_argument('--site', help='a site built already (sh mk/site.sh DIR)')
    ap.add_argument('--shots', help='keep pictures of the section here')
    ap.add_argument('--only', nargs='*', help='only these cases: ' + ' '.join(n for n, _, _ in CASES))
    ap.add_argument('--chrome', default=rs.CHROME)
    a = ap.parse_args()
    if a.shots:
        shots = Path(a.shots)
        shots.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='zyperos-site-p2-') as tmp:
        tmp = Path(tmp)
        site = Path(a.site) if a.site else tmp / 'site'
        if not a.site:
            subprocess.run(['sh', str(ROOT / 'mk/site.sh'), str(site)], check=True, stdout=subprocess.DEVNULL)
        server = serve(site)
        base = f'http://127.0.0.1:{server.server_address[1]}'
        browser = Browser(a.chrome, tmp / 'chrome')
        try:
            laptop = browser.tab(1280, 900, 2, False)
            phone = browser.tab(390, 844, 3, True)
            for tab in (laptop, phone):
                tab.media()
            for name, case, where in CASES:
                if a.only and name not in a.only:
                    continue
                tab = laptop if where == 'laptop' else phone
                # A tab behind another one is drawn once or twice a second in
                # Chromium on Linux, and at 60 in front, as a visitor's is
                tab.dt.call('Page.bringToFront')
                case(tab, base)
                errors = tab.js('window.__errors || []')
                check(not errors, f'{name}: no script error' + (f' ({errors[:3]})' if errors else ''))
        finally:
            browser.close()
            server.shutdown()
    if failures:
        print(f'site-p2: {failures} FAILED')
        sys.exit(1)
    print('site-p2: ok')


if __name__ == '__main__':
    main()
