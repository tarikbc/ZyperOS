#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A private network's sign-in on a phone, driven in a browser: make check-mesh-page.

build-native/portal-serve serves the real page (res/web/mesh.html) and the
real routes (src/hare.c, hare_only_mesh), and headless Chrome runs it at a
phone's size, as tools/portal-check.py does for File Transfer's:

  - the code's link signs in by itself, its PIN out of the address at once;
    an address typed by hand asks for it, and a wrong one says so
  - a paste that is no token is answered in words; a good one is sent, leaves
    the field, and the page says Joined once the handheld has; one that Nord
    refuses can be replaced on the same page
  - the token is not in the page, its address or its storage after
  - the page of an older code says that it is out of date, in every language
  - every language: each word its own, nothing wider than the phone, the
    pictures light and dark in build-native/portal-shots/mesh-*

Chrome is needed; without it the check fails, as portal-check does.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('portal_check', ROOT / 'tools/portal-check.py')
pc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pc)
check = pc.check

TOKEN = '0123456789abcdef' * 4
KEY = 'Ab3_-xyzAb3_-xyzAb3_-0'   # the code's, which portal-serve opens the seal with
# every request of the page's, from its first
ASKED = "window.__asked = []; { const f = fetch; window.fetch = (u, o) => { __asked.push(u); return f(u, o); }; }"
SENT = """(() => { window.__sent = []; const f = window.fetch;
    window.fetch = (u, o) => { if (o && o.body) __sent.push(o.body); return f(u, o); }; })()"""
SHOWN = """(() => { const id = (x) => document.getElementById(x);
    return { gate: !id('gate').hidden, mesh: !id('mesh').hidden, how: !id('how').hidden,
             title: id('title').textContent, msg: id('msg').textContent, gatemsg: id('gatemsg').textContent,
             url: location.href, field: id('token').value,
             wide: document.documentElement.scrollWidth > innerWidth,
             cut: [...document.querySelectorAll('.panel *')].filter((e) => e.offsetParent && e.tagName !== 'INPUT' &&
                 e.scrollWidth > e.clientWidth + 1 && getComputedStyle(e).display !== 'inline').map((e) => e.id || e.className || e.tagName),
             hint: (() => { const f = id('token'), c = document.createElement('canvas').getContext('2d');
                 c.font = getComputedStyle(f).font; return !!f.offsetParent && c.measureText(f.placeholder).width > f.clientWidth - 28; })(),
             keys: [...document.querySelectorAll('.panel *')].flatMap((e) => [e.getAttribute('aria-label') || '',
                 e.getAttribute('placeholder') || '', e.children.length ? '' : e.textContent])
                 .filter((w) => /^[a-z_]+(\\.[a-z0-9_]+)+$/.test(w)) }; })()"""
READY = "document.readyState === 'complete' && (!document.getElementById('gate').hidden || !document.getElementById('mesh').hidden)"


def give(page, text):
    page.js(f"document.getElementById('token').value = {json.dumps(text)}; document.getElementById('join').click()")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--chrome', default=pc.rs.CHROME)
    args = ap.parse_args()
    if not Path(args.chrome).is_file():
        print(f'FAIL: no browser at {args.chrome} (--chrome PATH)')
        return 1
    if not (ROOT / 'build-native/portal-serve').is_file():
        subprocess.run(['make', '-s', 'build-native/portal-serve'], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory(prefix='zyperos-mesh-page-') as temporary:
        base = Path(temporary)
        card, web = base / 'card', base / 'web'
        (card / 'Roms').mkdir(parents=True)
        (card / '.userdata/shared').mkdir(parents=True)
        pc.rs.web_dir(web)
        page = pc.Page(args.chrome, base)
        page.dt.call('Emulation.setDeviceMetricsOverride', width=390, height=844, deviceScaleFactor=2, mobile=True)
        page.dt.call('Page.enable')
        page.dt.call('Page.addScriptToEvaluateOnNewDocument', source=ASKED)
        try:
            print('the address typed by hand:')
            server = pc.Server(card, web, 'mesh')
            pc.fresh(page, f'{server.origin}/mesh')
            check(page.until(READY) and page.js(SHOWN)['gate'], 'the PIN is asked for')
            wrong = '1111' if server.pin != '1111' else '2222'
            page.js(f"sendPin('{wrong}')")
            check(page.until("document.getElementById('gatemsg').textContent !== ''") and
                  '4' in page.js(SHOWN)['gatemsg'], f"a wrong one says so: {page.js(SHOWN)['gatemsg']}")
            check(page.until('!checking') and page.js("digits()") == '', 'and clears the boxes for the next')
            page.js(f"sendPin('{server.pin}')")
            check(page.until("!document.getElementById('mesh').hidden"), 'the right one opens the page')
            check(not page.js("document.getElementById('plain').hidden"), 'and says that the token goes unencrypted')
            server.stop()

            print('the code\'s link:')
            server = pc.Server(card, web, 'mesh')
            pc.fresh(page, f'{server.origin}/mesh#{server.pin}{KEY}')
            check(page.until("document.readyState === 'complete' && !document.getElementById('mesh').hidden"), 'it signs in by itself')
            asked = page.js('__asked')
            check(asked[:2] == ['/api/mesh/token', '/api/auth'], f'the handheld hears of the scan before the PIN is sent: {asked}')
            check(page.js('location.href') == f'{server.origin}/mesh', 'and its PIN and key are out of the address')
            check(page.js("document.getElementById('plain').hidden"), 'nothing is said of an open way')
            check(page.until(f"""(async () => (await (await fetch('/api/mesh/token', {{ method: 'POST', body: '{TOKEN}' }})).text())
                .includes({json.dumps(pc.string('mesh.token_old', 'en'))}))()"""), 'from then on a token in the open is not taken')
            page.js(SENT)
            give(page, f'{TOKEN[:32]} {TOKEN[:20]}é')   # a space, and a letter no token has
            check(page.until(f"document.getElementById('msg').textContent === {json.dumps(pc.string('mesh.token_bad', 'en'))}"),
                  f"what is no token is said in words: {page.js(SHOWN)['msg']}")
            give(page, f'  {TOKEN}\n')
            check(page.until("document.getElementById('how').classList.contains('busy')"), 'a token is taken')
            check(page.js(SHOWN)['field'] == '', 'and leaves the field')
            sent = page.js('__sent')
            check(len(sent) == 2 and all(s.startswith('1.') and TOKEN[:16] not in s for s in sent), f'all that is pasted goes sealed, a token or not: {[s[:24] for s in sent]}')
            server.say('mesh refused')
            check(page.until("!document.getElementById('join').disabled") and
                  page.js(SHOWN)['msg'] == pc.string('web.mesh.refused', 'en'), 'refused, another can be pasted')
            give(page, TOKEN)
            page.until("document.getElementById('how').classList.contains('busy')")
            server.say('mesh up')
            check(page.until("document.getElementById('how').hidden") and
                  page.js(SHOWN)['title'] == pc.string('web.mesh.joined', 'en'), 'joined, and it says so')
            check(not page.js(f"(document.documentElement.outerHTML + location.href + JSON.stringify(localStorage) + "
                              f"JSON.stringify(sessionStorage) + document.cookie).includes('{TOKEN[:16]}')"),
                  'the token is kept nowhere on the page')
            server.stop()

            for lang in pc.LANGS:
                server = pc.Server(card, web, 'mesh', f'lang={lang}')
                pc.fresh(page, f'{server.origin}/mesh')
                ok = page.until(READY)
                pc.shot(page, f'mesh-{lang}-pin')
                gate = page.js(SHOWN)
                page.js(f"sendPin('{server.pin}')")
                ok = ok and page.until("!document.getElementById('mesh').hidden")
                bad = [gate] + [page.js(SHOWN)]
                pc.shot(page, f'mesh-{lang}')
                pc.shot(page, f'mesh-{lang}-dark', dark=True)
                give(page, 'x')
                page.until("!document.getElementById('join').disabled")
                bad.append(page.js(SHOWN))
                give(page, TOKEN)
                page.until("document.getElementById('how').classList.contains('busy')")
                bad.append(page.js(SHOWN))
                server.say('mesh refused')
                page.until("!document.getElementById('join').disabled")
                bad.append(page.js(SHOWN))
                pc.shot(page, f'mesh-{lang}-refused')
                give(page, TOKEN)
                page.until("document.getElementById('how').classList.contains('busy')")
                server.say('mesh up')
                ok = ok and page.until("document.getElementById('how').hidden")
                bad.append(page.js(SHOWN))
                pc.shot(page, f'mesh-{lang}-joined')
                over = [(b['cut'], b['keys'], b['wide'], b['hint']) for b in bad
                        if b['cut'] or b['keys'] or b['wide'] or b['hint']]
                check(ok and not over, f'{lang}: every page in its words, none cut: {over}')
                # a code scanned earlier, whose key is not this one's
                pc.fresh(page, f'{server.origin}/mesh#{server.pin}{KEY[:-1]}1')
                old = page.until(f"document.getElementById('gatemsg')?.textContent === {json.dumps(pc.string('mesh.token_old', lang))}")
                said = page.js(SHOWN)
                pc.shot(page, f'mesh-{lang}-old')
                check(old and not said['cut'] and not said['wide'], f"{lang}: an older code's page says so, not cut: {said['gatemsg']} {said['cut']}")
                server.stop()
        finally:
            page.close()
    if pc.failures:
        print(f'\n{pc.failures} check(s) failed')
        return 1
    print("\nok: a private network's token goes from a phone to the handheld, in every language")
    return 0


if __name__ == '__main__':
    sys.exit(main())
