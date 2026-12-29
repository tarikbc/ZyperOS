#!/usr/bin/env python3
"""Share Games' two ends on the host, each over a scratch card, on loopback.

build-native/share-serve is a handheld on its home that listens (src/share.h,
the receiving end, with File Transfer's server in its share mode);
build-native/share-send is one that sends (the sending end). Each runs the
engine the launcher runs: games first, then plain files and folders (Files'
Send to a Handheld), a forged list sent by a client of this file's own, and
answers no receiver gives from a server of its own (Liar).

    make check-share
"""
import hashlib
import http.server
import os
import queue
import re
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zlib
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parent.parent
SERVE = ROOT / 'build-native/share-serve'
SEND = ROOT / 'build-native/share-send'
PORTAL = ROOT / 'build-native/portal-serve'
# The most files one offer has
MOST = int(re.search(r'^#define SHARE_FILES\s+(\d+)', (ROOT / 'src/share.h').read_text(), re.M).group(1))
GBA, PS1 = 'Game Boy Advance', 'PlayStation'
fails = 0


def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails += 1


def put(path, size=0, data=None, seed=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    if data is None:
        data = (hashlib.sha256((seed or str(path)).encode()).digest() * (size // 32 + 1))[:size]
    path.write_bytes(data)


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def tree(card):
    return {str(p.relative_to(card)): sha(p) for p in sorted(card.rglob('*')) if p.is_file()}


def quiet(card):
    """A card's files but the server's own list of its part-files"""
    return {k: v for k, v in tree(card).items() if k != '.userdata/shared/transfer-parts.txt'}


def free_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
    s.close()
    return port


def card_a(card):
    """The sending handheld: a cartridge with its cover and video, one the
    other has the same, one the other has in another copy, a disc set in
    its folder, a big cartridge for the network's breaks, and the
    PlayStation's BIOS file"""
    g = card / 'Roms' / GBA
    put(g / 'Moss Knight.gba', 300_000)
    put(g / '.media/Moss Knight.png', 4_000)
    put(g / '.media/Moss Knight.mp4', 90_000)
    put(g / 'Lumen Drift.gba', 200_000, seed='lumen')
    put(g / 'Sky Tide.gba', 250_000, seed='sky-ours')
    put(g / 'Big Harbor.gba', 24 * 1024 * 1024 + 777)
    put(g / '100% Orange Juice + 50%25.gba', 20_000)
    for name in ('100%.gba', 'a%20b.gba', '50%25.gba'):
        put(g / name, 6_000)
    p = card / 'Roms' / PS1 / 'Ember Vale'
    sheet = 'FILE "Ember Vale.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n'
    put(p / 'Ember Vale.cue', data=sheet.encode())
    put(p / 'Ember Vale.bin', 500_000)
    put(card / 'Bios/scph5501.bin', 524_288)
    for folder in ('Saves', '.userdata/shared/.zyperos'):
        (card / folder).mkdir(parents=True, exist_ok=True)


def card_b(card):
    """The receiving handheld: Lumen Drift the same bytes, Sky Tide another
    copy, and a game of its own"""
    for line in (ROOT / 'config/systems.cfg').read_text().splitlines():
        if line.startswith('sys|'):
            (card / 'Roms' / line.split('|')[2]).mkdir(parents=True, exist_ok=True)
    for folder in ('Saves', 'Bios', '.userdata/shared/.zyperos'):
        (card / folder).mkdir(parents=True, exist_ok=True)
    put(card / 'Roms' / GBA / 'Lumen Drift.gba', 200_000, seed='lumen')
    put(card / 'Roms' / GBA / 'Sky Tide.gba', 250_000, seed='sky-theirs')
    put(card / 'Roms' / GBA / 'Coral Bay.gba', 100_000)


class Proc:
    """A tool's lines, read as they come"""

    def __init__(self, cmd, env):
        self.p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                  text=True, env=env)
        self.q, self.err, self.all = queue.Queue(), [], []
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        """Both of its streams, by one reader. What it said on stderr before a
        line of stdout is in the pipe when that line is, so stderr is emptied
        before the line goes on: a check that has the line has all that was
        said before it. Two readers gave no such order"""
        out, err = self.p.stdout.fileno(), self.p.stderr.fileno()
        left = {out: b'', err: b''}

        def take(fd):
            got = os.read(fd, 65536)
            *lines, rest = (left.get(fd, b'') + got).split(b'\n')
            if got:
                left[fd] = rest
            else:
                lines += [rest] if rest else []
                del left[fd]
            return [line.decode(errors='replace') for line in lines]

        while left:
            ready = select.select(list(left), [], [])[0]
            lines = take(out) if out in ready else []
            while err in left and select.select([err], [], [], 0)[0]:
                self.err += take(err)
            for line in lines:
                self.q.put(line)

    def until(self, test, secs=20):
        """Lines until `test(line, block)` holds on one: the block of lines
        since the last '--' goes with it"""
        end, block = time.time() + secs, []
        while time.time() < end:
            try:
                line = self.q.get(timeout=0.1)
            except queue.Empty:
                continue
            self.all.append(line)
            if line == '--':
                if test(None, block):
                    return block
                block = []
            else:
                block.append(line)
                if test(line, block):
                    return block
        return None

    def say(self, line):
        try:
            self.p.stdin.write(line + '\n')
            self.p.stdin.flush()
        except BrokenPipeError:
            pass

    def stop(self):
        try:
            self.p.stdin.close()
        except BrokenPipeError:
            pass
        try:
            self.p.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.p.kill()


def rows_of(block):
    return {l.split('\t')[4]: (l.split('\t')[1], l.split('\t')[2]) for l in block if l.startswith('row\t')}


def sent_rows(send):
    """The sender's rows as it last said them: state, done/bytes, title,
    kind, place"""
    return {l.split('\t')[3]: l.split('\t') for l in send.all if l.startswith('row\t')}


def items_of(block):
    """A plain item's row: its kind, the bytes that go and where it lands"""
    return {l.split('\t')[4]: (l.split('\t')[1], int(l.split('\t')[3]), l.split('\t')[5])
            for l in block if l.startswith('row\t')}


# A name in each language ZyperOS ships, Vietnamese with its stacked marks,
# and the characters a link spells another way
TEN = ['Road Trip (Live) [2024].mp3', '简体中文 - 夜曲.mp3', 'Canción del año, ¡sí!.mp3', 'Coração de São João.mp3',
       'Élève à l’école, été.mp3', 'Größe über Straße.mp3', '日本語のうた ゲーム.mp3', 'Città più bella, perché no.mp3',
       'Tiếng Việt - Đường về nhà, những kỷ niệm.mp3', '한국어 노래 - 밤.mp3',
       'a b %20 100% + plus #hash & and.txt', '50%+#&=;,@!$\'().txt', '%2e%2e%2f no escape, a name.txt',
       '100%.gba', 'a%20b.txt', '50%25.bin',
       # As long as a card keeps: 250 bytes, three times that in a link
       'あ' * 82 + '.mp3']
# A path no link to File Transfer's server can spell: over its 1023 bytes once written as one
DEEP = 'ながい' * 26 + '/' + 'なまえ' * 26 + '.txt'
TEN_FOLDER = 'R&B + Soul #1 100% (日本語, Tiếng Việt)'
BIG = 8 * 1024 * 1024 + 321


def stuff_a(card):
    """The sending card's plain files: in File Transfer's roots, in folders
    of the player's own at the card's top, and where Share never sends from"""
    g = card / 'Roms' / GBA
    put(g / 'Hacks/Pine Road.gba', 70_000)
    put(g / 'Homebrew/Tiny Cave.gba', 30_000)
    put(g / 'Homebrew/extras/Tiny Cave manual.txt', 2_000)
    m = card / 'Music'
    put(m / 'Night Drive/01 Dusk.flac', 50_000, seed='dusk')
    put(m / 'Night Drive/02 Dawn.flac', 50_000, seed='dawn-ours')
    put(m / 'Night Drive/03 Noon.flac', 40_000, seed='noon-ours')
    put(m / 'Night Drive/04 Rain.flac', 45_000)
    put(m / 'Loose Song.mp3', 60_000, seed='loose')
    t = card / 'Trip Photos'
    put(t / 'day 1/a.png', 11_000)
    put(t / 'day 1/b.png', 12_000)
    put(t / 'day 2/c.png', 13_000)
    put(t / 'empty.txt', 0)
    put(t / '.DS_Store', 100)
    put(t / '.thumbs/a.png', 100)
    os.symlink('/etc/hosts', t / 'hosts link')
    os.symlink('../ZyperOS', t / 'folder link')
    put(card / 'notes.txt', 900, seed='notes-ours')
    put(card / 'Shelf/list.txt', 500)
    put(card / 'Vault/big.bin', BIG)
    put(card / 'Vault/small.txt', 3_000)
    for name in TEN:
        put(m / TEN_FOLDER / name, 1_000 + len(name))
        put(card / 'Mine' / TEN_FOLDER / name, 2_000 + len(name))
    put(card / 'Deep' / DEEP, 700)
    for folder in ('ZyperOS', 'Apps/files', '.secret', 'Emulators', 'Developer', 'Save States',
                   '.userdata/shared/.zyperos/NES', 'Odd', 'Twice A', 'Twice B', 'Nothing/in it'):
        (card / folder).mkdir(parents=True, exist_ok=True)
    put(card / 'ZyperOS/zyperos.elf', 5_000)
    # The system's own by its name at the top: ZyperOS, a dash and more (the
    # logs Report a Bug saves there), a folder of that kind too; and a file
    # of the player's whose name only begins like it
    put(card / 'zyperos-logs.tar.gz', 700)
    put(card / 'ZyperOS-old/x.txt', 50)
    put(card / 'zyperos notes.txt', 60)
    put(card / 'Apps/files/app.bin', 5_000)
    put(card / '.secret/key.txt', 50)
    put(card / 'Emulators/drastic/drastic', 5_000)
    put(card / 'Developer/keys.txt', 50)
    put(card / 'Save States/NES/x.state', 50)
    put(card / '.userdata/shared/.zyperos/NES/Contra.zip.auto.state', 500)
    put(card / 'Odd/Game: Subtitle.txt', 50)
    put(card / 'Twice A/same name.txt', 50)
    put(card / 'Twice B/same name.txt', 60)
    os.symlink('/etc/hosts', card / 'a link')


def stuff_b(card):
    """The receiving card's own: a song the same, one in another copy at the
    same size and one at another size, a note of its own under the name
    the sender's would land on, and a file where a folder would go"""
    m = card / 'Music'
    put(m / 'Night Drive/01 Dusk.flac', 50_000, seed='dusk')
    put(m / 'Night Drive/02 Dawn.flac', 50_000, seed='dawn-theirs')
    put(m / 'Night Drive/03 Noon.flac', 41_000, seed='noon-theirs')
    put(m / 'Loose Song.mp3', 60_000, seed='loose')
    put(card / 'Received/notes.txt', 900, seed='notes-theirs')
    put(card / 'Received/Shelf', 77)


def put_port(card):
    """A port: its script, and a folder with a dot name, a save and more
    files than SHARE_FILES once was"""
    ports = card / 'Roms/Ports'
    ports.mkdir(parents=True, exist_ok=True)
    (ports / 'Paper Boats.sh').write_text('#!/bin/bash\nGAMEDIR="/$directory/ports/paperboats"\n')
    put(ports / 'paperboats/boats', 40_000)
    put(ports / 'paperboats/.config/options.ini', 200)
    put(ports / 'paperboats/saves/one.sav', 500)
    put(ports / 'paperboats/.DS_Store', 20)
    for i in range(1_500):
        put(ports / f'paperboats/data/{i // 100}/piece {i}.dat', 40 + i % 7)


GAMES = {
    'moss': f'{GBA}:GBA:Moss Knight.gba:Moss Knight',
    'lumen': f'{GBA}:GBA:Lumen Drift.gba:Lumen Drift',
    'sky': f'{GBA}:GBA:Sky Tide.gba:Sky Tide',
    'big': f'{GBA}:GBA:Big Harbor.gba:Big Harbor',
    'ember': f'{PS1}:PS1:Ember Vale/Ember Vale.cue:Ember Vale',
    'orange': f'{GBA}:GBA:100% Orange Juice + 50%25.gba:100% Orange Juice',
    'percent': f'{GBA}:GBA:100%.gba:100%',
    'escape': f'{GBA}:GBA:a%20b.gba:a%20b',
    'twice': f'{GBA}:GBA:50%25.gba:50%25',
    'port': 'Ports:PRT:Paper Boats.sh:Paper Boats',
}


def pair(base, name, games, extra=(), space=None, slow=0, fill=None, opts=(), send=True, gone=0, sums=0):
    """A fresh receiving card and its handheld, and the sender pointed at it:
    `fill(a, b)` puts more on the two cards first, `opts` are the receiver's,
    and `gone` is how long its engine waits for a sender that went, in ms,
    where a case waits for that; `sums` how long the sender takes over each
    64 KB it sums, in ms, as big games do"""
    a, b, web = base / f'{name}-a', base / f'{name}-b', base / 'web'
    card_a(a)
    card_b(b)
    if fill:
        fill(a, b)
    env = {**os.environ, 'ZYPEROS_SHARE_PORT': str(free_port())}
    serve = Proc([str(SERVE), str(b), str(web), 'Brick 0C11'] + ([f'space={space}'] if space else []) + list(opts),
                 {**env, 'ZYPEROS_SHARE_GONE_MS': str(gone)} if gone else env)
    serve.port = env['ZYPEROS_SHARE_PORT']
    serve.until(lambda l, b: l == 'ready')
    if not send:
        return a, b, serve, env
    env = {**env, **({'ZYPEROS_SHARE_CHUNK_MS': str(slow)} if slow else {}), **({'ZYPEROS_SHARE_SUM_MS': str(sums)} if sums else {})}
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1'] + [GAMES[g] for g in games] + list(extra), env)
    return a, b, serve, send


def plain(a, b):
    stuff_a(a)
    stuff_b(b)


def paths(*rel):
    return [f'path={r}' for r in rel]


def refused(env, a, *args):
    """What the sender says of paths it will not send: the word after
    "refused", or what it printed"""
    try:
        r = subprocess.run([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', *args], capture_output=True, text=True,
                           env=env, stdin=subprocess.DEVNULL, timeout=10)
    except subprocess.TimeoutExpired:
        return 'not refused: it was offered'
    word = [l.split('\t')[1] for l in r.stdout.splitlines() if l.startswith('refused\t')]
    return word[0] if word else r.stdout.strip()


class Forger:
    """A sender of this file's own, for lists the real one never makes: it
    names an offer as a handheld does and posts what it is told to"""

    def __init__(self, env, name='Forger'):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.settimeout(5)
        s.sendto(f'ZSHARE1\tOFFER\tfeedc0defeedc0de\t{name}\t1\t10'.encode(), ('127.0.0.1', int(env['ZYPEROS_SHARE_PORT'])))
        word = s.recvfrom(512)[0].decode().split('\t')
        s.close()
        self.origin = f'http://127.0.0.1:{word[3]}' if word[1] == 'OPEN' else None

    def post(self, lines):
        return self.post_to('/share/offer', 'ZSHARE1\tForger\n' + ''.join(l + '\n' for l in lines))

    def post_to(self, path, text):
        try:
            with urllib.request.urlopen(urllib.request.Request(f'{self.origin}{path}', data=text.encode(), method='POST'),
                                        timeout=10) as r:
                return r.status
        except urllib.error.HTTPError as e:
            return e.code
        except urllib.error.URLError as e:
            return str(e)

    def taken(self):
        """The answer once the player took the offer, "" when none came"""
        for _ in range(50):
            ans = self.answer()
            if ans.startswith('take'):
                return ans
            time.sleep(0.1)
        return ''

    def sign_in(self, ans, jar):
        """The share's session, by the token of its answer: a curl that has
        it, and says the status it got"""
        def curl(*args):
            return subprocess.run(['curl', '-sS', '-o', '/dev/null', '-w', '%{http_code}', '-b', str(jar), *args],
                                  capture_output=True, text=True).stdout

        token = next((l.split('\t')[1] for l in ans.splitlines() if l.startswith('token\t')), '')
        curl('-c', str(jar), '--data-binary', token, f'{self.origin}/api/auth')
        return curl

    def answer(self):
        try:
            with urllib.request.urlopen(f'{self.origin}/share/answer', timeout=10) as r:
                return r.read().decode()
        except urllib.error.URLError as e:
            return str(e)


class Liar:
    """A receiver of this file's own, for answers the real one never gives:
    it is found and opens for any offer, takes every request, and says to
    GET /share/answer what `answer(self)` returns: the text, or the text and
    how many bytes more its Content-Length names than it sends, as a
    connection that broke in the middle leaves it. `kept` is what it says it
    holds of a file (GET /api/upload), and `door` the port it says it opened,
    from the one it did; with `breaks` a file sent to it gets no answer, the
    connection ended; with `early` it is refused before its bytes are in, and
    they are read to the last all the same, as httpd.c does. `lists` is what
    it answers the offer's list. What the sender asked of it is in `asked`:
    the method, the path and the body of each request"""

    def __init__(self, port, answer, kept='{"have":0,"done":false}', door=lambda p: p, breaks=False,
                 refuses=0, called='Liar', lists=200, early=0):
        liar = self
        self.called = called
        self.answer, self.asked, self.asks, self.door = answer, [], 0, door

        class Handler(http.server.BaseHTTPRequestHandler):
            def reply(self, status, text, short=0):
                body = text.encode()
                self.send_response(status)
                self.send_header('Content-Length', str(len(body) + short))
                self.end_headers()
                self.wfile.write(body)

            def any(self):
                if early and self.command == 'PUT':
                    self.reply(early, 'not a file of this share\n')
                    self.connection.shutdown(socket.SHUT_WR)
                    self.close_connection = True
                body = self.rfile.read(int(self.headers.get('Content-Length') or 0))
                liar.asked.append((self.command, self.path, body))
                if early and self.command == 'PUT':
                    return              # answered already
                if self.path == '/share/answer':
                    liar.asks += 1
                    said = liar.answer(liar)
                    self.reply(200, *(said if isinstance(said, tuple) else (said,)))
                elif self.path == '/share/offer':
                    self.reply(lists, 'ok\n' if lists == 200 else 'not a list of games')
                elif self.path.startswith('/api/upload') and self.command == 'GET':
                    self.reply(refuses or 200, kept)
                elif self.command == 'PUT' and breaks:
                    pass
                else:
                    self.reply(200, 'ok\n')

            do_GET = do_POST = do_PUT = do_DELETE = any

            def log_message(self, *_):
                pass

        self.web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.web.daemon_threads = True
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp.bind(('127.0.0.1', port))
        self.udp.settimeout(0.2)
        self.on = True
        self.threads = [threading.Thread(target=self.web.serve_forever, daemon=True),
                        threading.Thread(target=self.found, daemon=True)]
        for t in self.threads:
            t.start()

    def found(self):
        while self.on:
            try:
                word, who = self.udp.recvfrom(512)
            except socket.timeout:
                continue
            f = word.decode().split('\t')
            if f[1] == 'WHO':
                self.udp.sendto(f'ZSHARE1\tHERE\t{self.called}'.encode(), who)
            elif f[1] == 'OFFER':
                self.udp.sendto(f'ZSHARE1\tOPEN\t{f[2]}\t{self.door(self.web.server_port)}'.encode(), who)

    def sums(self):
        """The lines of sums the sender gave, a request's at a time"""
        return [body.decode('latin-1') for method, path, body in self.asked if (method, path) == ('POST', '/share/sums')]

    def files(self):
        """The files the sender sent it something of"""
        return [path for method, path, _ in self.asked if method == 'PUT']

    def stop(self):
        self.on = False
        self.web.shutdown()
        self.web.server_close()
        self.threads[1].join()
        self.udp.close()


def lied_to(base, name, games, answer, secs=20, pause=0, slow=0, **lies):
    """A sender pointed at a Liar: its card, the Liar, the sender and the
    line it ended with, None where it never said one"""
    a, port = base / f'{name}-a', free_port()
    card_a(a)
    liar = Liar(port, answer, **lies)
    env = {**os.environ, 'ZYPEROS_SHARE_PORT': str(port)}
    if pause:
        env['ZYPEROS_SHARE_PAUSE_MS'] = str(pause)
    if slow:
        env['ZYPEROS_SHARE_CHUNK_MS'] = str(slow)
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1'] + [GAMES[g] for g in games], env)
    end = send.until(lambda l, b: l and l.startswith('end\t'), secs)
    if not end:
        send.p.kill()
    return a, liar, send, end and end[-1]


def moving(serve, send):
    """Files on their way: the receiver's player took them, and the sender
    has heard so (it asks twice a second) and begun"""
    return serve.until(lambda l, b: l is None and any('stage\tmoving' in x for x in b), 20) and \
        send.until(lambda l, b: l == 'stage\tmoving', 20)


def asked(serve):
    """The offer as the receiver's player sees it, once nothing is being checked"""
    return serve.until(lambda l, b: l is None and any(x.startswith('stage\tasking') for x in b)
                       and not any('\tchecking\t' in x for x in b), 30)


def plain_cases(base):
    """Plain files and folders: Files' Send to a Handheld"""
    parts = '.userdata/shared/transfer-parts.txt'

    print('plain files and folders, by their places:')
    sent_roots = [f'Roms/{GBA}/Hacks/Pine Road.gba', f'Roms/{GBA}/Homebrew', 'Music/Night Drive', 'Music/Loose Song.mp3']
    a, b, serve, send = pair(base, 'plain', [], paths(*sent_roots, 'Trip Photos', 'notes.txt', 'Shelf'), fill=plain)
    before = quiet(b)
    block = asked(serve)
    rows = items_of(block or [])
    check(rows.get('Pine Road.gba') == ('new', 70_000, f'roms/{GBA}/Hacks') and
          rows.get('Homebrew') == ('new', 32_000, f'roms/{GBA}'),
          f"a file and a folder under ROMs go to the same places: {rows.get('Pine Road.gba')}, {rows.get('Homebrew')}")
    check(rows.get('Night Drive') == ('new', 45_000, 'music'),
          f"a folder with one new song, one the same and two in another copy sends the new one: {rows.get('Night Drive')}")
    check(rows.get('Loose Song.mp3') == ('same', 0, 'music'), f"the same bytes are Already here: {rows.get('Loose Song.mp3')}")
    check(rows.get('Trip Photos') == ('new', 36_000, 'received'),
          f"a folder of the card's top goes to Received: {rows.get('Trip Photos')}")
    check(rows.get('notes.txt') == ('other', 0, 'received'),
          f"a loose file whose name is there with other bytes is Another copy here: {rows.get('notes.txt')}")
    check(rows.get('Shelf') == ('other', 0, 'received'),
          f"a folder whose name is a file there is left out, the file kept: {rows.get('Shelf')}")
    take = [l for l in (block or []) if l.startswith('take\t')]
    check(bool(take) and int(take[0].split('\t')[1]) == 70_000 + 32_000 + 45_000 + 36_000,
          f'it takes the bytes that go, no others: {take}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone', f'the sender says done: {end and end[-1]}')
    serve.until(lambda l, b: l is None and any('stage\tdone' in x for x in b), 10)
    after = tree(b)
    came = {f'Roms/{GBA}/Hacks/Pine Road.gba': None, f'Roms/{GBA}/Homebrew/Tiny Cave.gba': None,
            f'Roms/{GBA}/Homebrew/extras/Tiny Cave manual.txt': None, 'Music/Night Drive/04 Rain.flac': None,
            'Received/Trip Photos/day 1/a.png': 'Trip Photos/day 1/a.png',
            'Received/Trip Photos/day 1/b.png': 'Trip Photos/day 1/b.png',
            'Received/Trip Photos/day 2/c.png': 'Trip Photos/day 2/c.png',
            'Received/Trip Photos/empty.txt': 'Trip Photos/empty.txt'}
    check(all(after.get(k) == sha(a / (v or k)) for k, v in came.items()),
          f'every file that goes is there to the byte, an empty one too: {sorted(k for k in came if k not in after)}')
    rest = {k: v for k, v in after.items() if k not in came and k != parts}
    check(rest == before, f'nothing else changed there: the other copies as they were, no dot file, no link: '
                          f'{sorted(set(rest.items()) ^ set(before.items()))}')
    check(not [str(q) for q in b.rglob('*') if q.is_symlink() or q.name.endswith('.part')], 'no link and no .part there')
    lines = serve.all
    check(f'item\troms\troms/{GBA}/Hacks\tPine Road.gba' in lines and f'item\troms\troms/{GBA}\tHomebrew' in lines and
          'item\tmusic\tmusic\tNight Drive' in lines and 'item\treceived\treceived\tTrip Photos' in lines,
          f"each item is said as it lands: {[l for l in lines if l.startswith('item')]}")
    check(not any(l.startswith('landed\t') for l in lines), 'and none is said as a game')
    last = {l.split('\t')[3]: l.split('\t') for l in send.all if l.startswith('row\t')}
    check(last.get('Night Drive', [''] * 6)[1:3] == ['in', '45000/45000'] and last['Night Drive'][4:] == ['new', 'music'] and
          last.get('Loose Song.mp3', [''] * 6)[1] == 'skipped' and last['Loose Song.mp3'][4] == 'same' and
          last.get('notes.txt', [''] * 6)[4:] == ['other', 'received'] and
          last.get('Trip Photos', [''] * 6)[4:] == ['new', 'received'],
          f"the sender's rows say the same: {[last.get(k) for k in ('Night Drive', 'Loose Song.mp3', 'notes.txt', 'Trip Photos')]}")
    serve.stop()
    send.stop()

    print('no room for a plain item:')
    a, b, serve, send = pair(base, 'plainroom', [], paths('Music/Night Drive', 'Trip Photos', 'Shelf/list.txt'),
                             fill=lambda a, b: stuff_a(a), space=100_000_000 + 185_000 + 600)
    rows = items_of(asked(serve) or [])
    check(rows.get('Night Drive', ('',))[0] == 'new' and rows.get('Trip Photos', ('',))[0] == 'no-room' and
          rows.get('list.txt', ('',))[0] == 'new', f'what fits goes in the order sent, an item that does not is No room whole: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and (b / 'Received/list.txt').is_file() and
          (b / 'Music/Night Drive/04 Rain.flac').is_file(), f'the ones that fit came: {end and end[-1]}')
    check(sent_rows(send).get('Trip Photos', [''] * 6)[4] == 'no-room',
          f"and the sender's row says No room: {sent_rows(send).get('Trip Photos')}")
    check(not (b / 'Received/Trip Photos').exists(), 'and nothing of the one with no room was made')
    serve.stop()
    send.stop()

    print('a folder on the way that is a link there:')
    def linked(a, b):
        stuff_a(a)
        put(a / 'Music/Linked/sub/song.mp3', 4_000)
        (b / 'Private').mkdir(parents=True)
        (b / 'Music').mkdir(parents=True, exist_ok=True)
        os.symlink('../Private', b / 'Music/Linked')
    a, b, serve, send = pair(base, 'link', [], paths('Music/Linked', 'Shelf'), fill=linked)
    rows = items_of(asked(serve) or [])
    check(rows.get('Linked') == ('other', 0, 'music') and rows.get('Shelf', ('',))[0] == 'new',
          f'nothing is offered through it: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and (b / 'Received/Shelf/list.txt').is_file() and not list((b / 'Private').iterdir()),
          f'and nothing is made through it, the rest came: {end and end[-1]}, {[q.name for q in (b / "Private").iterdir()]}')
    serve.stop()
    send.stop()

    print('where Share never sends from:')
    a, b, serve, env = pair(base, 'never', [], fill=lambda a, b: stuff_a(a), send=False)
    before = tree(b)
    crowd = a / 'Crowd'
    for i in range(MOST + 1):
        put(crowd / f'{i:04d} of a great many files, each with a name long enough.txt', 10)
    for what, args in (
            ('the launcher', ['ZyperOS']), ('a file of the launcher', ['ZyperOS/zyperos.elf']),
            ('the launcher, in small letters', ['zyperos/zyperos.elf']), ("an app's own folder", ['Apps/files']),
            ("the system's saved logs", ['zyperos-logs.tar.gz']), ("a folder named as the system's, a dash and more", ['ZyperOS-old']),
            ('a file in such a folder', ['ZyperOS-old/x.txt']),
            ('a dot folder', ['.secret']), ('a dot folder in a folder', ['Trip Photos/.thumbs']),
            ('a dot file', ['Trip Photos/.DS_Store']), ('the user data', ['.userdata']),
            ("the states' folder", ['.userdata/shared/.zyperos/NES']), ('the emulators', ['Emulators/drastic']),
            ("the developer's folder", ['Developer/keys.txt']), ('Save States', ['Save States/NES']),
            ('".." out of Music', ['Music/../ZyperOS/zyperos.elf']), ('".." at the end', ['Music/Night Drive/..']),
            ('"." on the way', ['Music/./Night Drive']), ("the card's top", ['']), ('a file off the card', ['/etc/hosts']),
            ('a link', ['a link']), ('a link in a folder', ['Trip Photos/hosts link']),
            ('a folder through a link', ['Trip Photos/folder link/zyperos.elf']), ('a path that is not there', ['Music/Nope']),
            ('one bad path among good ones', ['notes.txt', 'ZyperOS/zyperos.elf', 'Shelf'])):
        got = refused(env, a, *paths(*args))
        check(got == 'place', f'{what} is no place it sends from: {got}')
    for name in ('TortOS', 'ZyperOS.next', 'ZyperOS.prev', 'ZyperOS.swap', 'zyperos.new', 'ZyperOS-backup'):
        put(a / name / 'x.txt', 10)
        got = refused(env, a, *paths(name))
        check(got == 'place', f"{name} at the card's top is the system's by its name, and is not sent: {got}")
    # The good one first, with a name in it that only reading it shows: a
    # walk of it before the bad one is judged says that name
    got = refused(env, a, *paths('Odd', 'ZyperOS'))
    check(got == 'place', f'every path is judged before a folder of any is read: {got}')
    got = refused(env, a, *paths('Odd'))
    check(got == 'name', f'a name the other card could not keep is refused: {got}')
    got = refused(env, a, *paths('Twice A/same name.txt', 'Twice B/same name.txt'))
    check(got == 'twice', f'two files that would land on one name are refused: {got}')
    got = refused(env, a, *paths('Nothing'))
    check(got == 'empty', f'a folder with no file in it is refused: {got}')
    got = refused(env, a, *paths('Crowd'))
    check(got == 'many', f'more than {MOST} files are refused before the offer: {got}')
    got = refused(env, a, *paths(*[f'Crowd/{i:04d} of a great many files, each with a name long enough.txt' for i in range(49)]))
    check(got == 'many', f'more than 48 items are refused before the offer: {got}')
    check(not any(l.startswith('stage\topening') for l in serve.all) and tree(b) == before,
          'and the other one never heard of any of them')

    # The player's, whose names only begin as the system's: on a receiver of
    # their own, which has the offer in hand from then on
    own = ('zyperos notes.txt', 'ZyperOS saves/x.txt', 'TortOS 2/x.txt', 'Emulators 2/x.txt')

    def named(a, b):
        for name in own:
            put(a / name, 10, seed=name)
    _, _, serve_own, send_own = pair(base, 'own', [], paths(own[0], *(n.split('/')[0] for n in own[1:])), fill=named)
    rows = items_of(asked(serve_own) or [])
    check(sorted(rows) == sorted(n.split('/')[0] for n in own) and all(v[0] == 'new' for v in rows.values()),
          f"a file and folders of the player's whose names only begin as the system's are sent: {rows}")
    serve_own.stop()
    send_own.stop()

    print('exactly as many files as an offer holds:')
    (crowd / '0000 of a great many files, each with a name long enough.txt').unlink()
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', 'path=Crowd'], env)
    rows = items_of(asked(serve) or [])
    check(rows.get('Crowd') == ('new', MOST * 10, 'received'), f'{MOST} files are one item: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 300)
    got = len(list((b / 'Received/Crowd').glob('*.txt'))) if (b / 'Received/Crowd').is_dir() else 0
    check(end and end[-1] == 'end\tdone' and got == MOST, f'and every one of them came: {end and end[-1]}, {got}')
    serve.stop()
    send.stop()

    print('what a file or a folder is open to:')
    # As user 0 with no capability and no group but 0 is asked: the owner's
    # bits where the owner is 0, else the group's where the group is 0, else
    # everybody's; a file to read, a folder to list and to go into
    for uid, gid, mode, kind, want in (
            (0, 5, 0o400, 'file', True), (0, 0, 0o044, 'file', False), (1000, 0, 0o040, 'file', True),
            (1000, 0, 0o604, 'file', False), (1000, 1000, 0o604, 'file', True), (1000, 1000, 0o600, 'file', False),
            (1000, 1000, 0o660, 'file', False), (0, 0, 0o500, 'folder', True), (0, 0, 0o400, 'folder', False),
            (1000, 0, 0o750, 'folder', True), (1000, 1000, 0o755, 'folder', True), (1000, 1000, 0o700, 'folder', False),
            (1000, 1000, 0o744, 'folder', False), (1000, 1000, 0o711, 'folder', False)):
        got = subprocess.run([str(SEND), 'open', str(uid), str(gid), f'{mode:o}', kind], capture_output=True, text=True).stdout.strip()
        check(got == ('open' if want else 'closed'),
              f"a {kind} of user {uid}, group {gid}, mode {mode:o} is {'open' if want else 'closed'}: {got}")
    if os.getuid() == 0:
        print('     (as root the check\'s own files are user 0\'s: a closed one on the card is not shown here)')
    else:
        # The check is another user than 0, so what is its own alone is closed
        def shut(a, b):
            put(a / 'Mixed/open.txt', 1_000)
            put(a / 'Mixed/secret.txt', 2_000)
            put(a / 'Mixed/inner/deep.txt', 4_000)
            for f, mode in (('Mixed', 0o755), ('Mixed/open.txt', 0o644), ('Mixed/secret.txt', 0o600), ('Mixed/inner', 0o700),
                            ('Mixed/inner/deep.txt', 0o644)):
                (a / f).chmod(mode)
        a, b, serve, send = pair(base, 'closed', [], paths('Mixed'), fill=shut)
        rows = items_of(asked(serve) or [])
        check(rows.get('Mixed') == ('new', 1_000, 'received'), f'a closed file and what is in a closed folder are left out: {rows}')
        serve.say('take')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
        got = sorted(str(q.relative_to(b / 'Received')) for q in (b / 'Received').rglob('*') if q.is_file())
        check(end and end[-1] == 'end\tdone' and got == ['Mixed/open.txt'], f'and the open one came alone: {got}')
        serve.stop()
        send.stop()
        a, b, serve, env = pair(base, 'closednamed', [], fill=shut, send=False)
        for rel in ('Mixed/secret.txt', 'Mixed/inner', 'Mixed/inner/deep.txt'):
            got = refused(env, a, *paths(rel))
            check(got == 'place', f'{rel} by its own path is no place it sends from: {got}')
        serve.stop()

    print('a name the card finds and its folder does not list:')
    # What FAT and exFAT open besides what they list: a short name, a dot or a
    # space at the end, other capitals. The step alone, on a made-up list
    lists = ('Emulators', 'Save States', '.hidden', 'Trip')
    for name in lists + ('EMULAT~1', 'SAVEST~1', 'HIDDEN~1', 'Emulators.', 'Trip ', 'emulators', 'Tri', ''):
        got = subprocess.run([str(SEND), 'listed', name, *lists], capture_output=True, text=True).stdout.strip()
        check(got == ('listed' if name in lists else 'not listed'),
              f"{name!r} in a folder of {', '.join(lists)} is {'' if name in lists else 'not '}listed: {got}")
    # A disk that ignores capitals, as a card does, opens "trip photos" as
    # Trip Photos; the names its rules go by are the ones it lists
    a, b, serve, env = pair(base, 'listed', [], fill=lambda a, b: stuff_a(a), send=False)
    if (a / 'trip photos').exists():
        for what, rel in (('the first name', 'trip photos'), ('a later one', 'Trip Photos/DAY 1'),
                          ('one on the way', 'Trip Photos/DAY 1/a.png'), ('a file', 'NOTES.txt'),
                          ("a root's", 'music/Night Drive'), ("an app's folder", 'apps/files'),
                          ('the emulators', 'emulators/drastic')):
            got = refused(env, a, *paths(rel))
            check(got == 'place', f'{what} in other capitals than the list has, {rel}, is not there: {got}')
        # What a card of FAT or exFAT does with a dot at a name's end; here
        # only a disk that does the same can show it
        put(a / 'Dotted/x.txt', 10)
        if (a / 'Dotted.').exists():
            got = refused(env, a, *paths('Dotted.'))
            check(got == 'place', f'a dot at its end that the list does not have: {got}')
    else:
        print('     (this disk tells capitals apart: not shown here)')
    serve.stop()

    print('a list no sender makes:')
    a, b, serve, env = pair(base, 'forged', [], fill=plain, send=False)
    before = quiet(b)
    forger = Forger(env)
    check(forger.origin is not None, f'the offer is named: {forger.origin}')
    f = lambda root, rel: f'file\t{root}\t{rel}\t10\t1'
    for what, lines in (
            ('a root that is the launcher', ['item\tzyperos\tx\tfolder', f('zyperos', 'x/zyperos.elf')]),
            ('the launcher by the card', ['item\tcard\tZyperOS\tfolder', f('card', 'ZyperOS/zyperos.elf')]),
            ('the launcher, in small letters', ['item\tcard\tzyperos\tfolder', f('card', 'zyperos/zyperos.elf')]),
            ("an app's folder", ['item\tcard\tApps/files\tfolder', f('card', 'Apps/files/app.bin')]),
            ('the emulators', ['item\tcard\tEmulators\tfolder', f('card', 'Emulators/x')]),
            ("the developer's folder", ['item\tcard\tDeveloper\tfolder', f('card', 'Developer/x')]),
            ('Save States', ['item\tcard\tSave States\tfolder', f('card', 'Save States/x')]),
            ('the launcher by the second card', ['item\tcard2\tZyperOS\tfolder', f('card2', 'ZyperOS/zyperos.elf')]),
            ("an app's folder on the second card", ['item\tcard2\tapps/files\tfolder', f('card2', 'apps/files/app.bin')]),
            ('the user data', ['item\tcard\t.userdata/shared\tfolder', f('card', '.userdata/shared/x')]),
            ("the states' root", ['item\tstates\tNES\tfolder', f('states', 'NES/x.state')]),
            ('Received named as a root', ['item\treceived\tx.txt\tfile', f('received', 'x.txt')]),
            ('".." in an item', ['item\troms\t../ZyperOS\tfolder', f('roms', '../ZyperOS/zyperos.elf')]),
            ('".." in a file', ['item\troms\tNES\tfolder', f('roms', 'NES/../../ZyperOS/zyperos.elf')]),
            ('"." in a file', ['item\troms\tNES\tfolder', f('roms', 'NES/./x.nes')]),
            ('a file outside its item', ['item\tmusic\tAlbum\tfolder', f('music', 'Other/x.mp3')]),
            ('a file beside its item', ['item\tmusic\tAlbum\tfolder', f('music', 'Album 2/x.mp3')]),
            ("a file of another root than its item's", ['item\tmusic\tAlbum\tfolder', f('bios', 'Album/x.bin')]),
            ('an absolute item', ['item\tcard\t/etc\tfolder', f('card', '/etc/hosts')]),
            ('an absolute file', ['item\tmusic\tAlbum\tfolder', f('music', '/etc/hosts')]),
            ('a dot folder', ['item\tmusic\t.hidden\tfolder', f('music', '.hidden/x.mp3')]),
            ('a dot file', ['item\tmusic\tAlbum\tfolder', f('music', 'Album/.x.mp3')]),
            ('a .media folder as a plain item', ['item\troms\tNES/.media\tfolder', f('roms', 'NES/.media/x.png')]),
            ('a backslash', ['item\tmusic\tAlbum\tfolder', f('music', 'Album\\..\\x.mp3')]),
            ('a name no card keeps', ['item\tmusic\tAlbum\tfolder', f('music', 'Album/a:b.mp3')]),
            ("the card's top", ['item\tcard\t\tfolder', f('card', 'x.txt')]),
            ('a file item of two files', ['item\tmusic\ta.mp3\tfile', f('music', 'a.mp3'), f('music', 'a.mp3')]),
            ('a file item with a file below it', ['item\tmusic\ta.mp3\tfile', f('music', 'a.mp3/b.mp3')]),
            ('a kind that is none', ['item\tmusic\tAlbum\tlink', f('music', 'Album/x.mp3')]),
            ('escapes that would spell the way out', ['item\tmusic\tAlbum\tfolder', f('music', 'Album%2f%2e%2e%2f%2e%2e%2fZyperOS%2fx')]),
            ('a size that is no number', ['item\tmusic\tAlbum\tfolder', 'file\tmusic\tAlbum/x.mp3\tten\t1']),
            ('a size under nothing', ['item\tmusic\tAlbum\tfolder', 'file\tmusic\tAlbum/x.mp3\t-1\t1']),
            ('a size past any number', ['item\tmusic\tAlbum\tfolder', 'file\tmusic\tAlbum/x.mp3\t18446744073709551616\t1']),
            ('a time that is no number', ['item\tmusic\tAlbum\tfolder', 'file\tmusic\tAlbum/x.mp3\t10\tnow']),
            ("a game's file of no size", ['game\tX\tNES\tNES\tx.nes', 'file\troms\tNES/x.nes\t\t1']),
            ('a BIOS file of a size with more behind it', ['bios\tscph5501.bin\t10x\t1\tPlayStation']),
            ('a folder longer than any system has', ['game\tX\t' + 'N' * 64 + '\tNES\tx.nes']),
            ('a file with no item or game', [f('music', 'Album/x.mp3')]),
            ('more items than an offer holds', [l for i in range(49) for l in (f'item\tmusic\t{i}.mp3\tfile', f('music', f'{i}.mp3'))]),
            ('more files than an offer holds', ['item\tmusic\tAlbum\tfolder'] + [f('music', f'Album/{i}.mp3') for i in range(MOST + 1)])):
        # What it says of this offer from here on, not of the one before
        serve.until(lambda l, b: l == 'stage\topening', 5)
        got = forger.post(lines)
        check(got == 400, f'{what} is refused, the list whole: {got}')
        if got == 200:
            serve.say('close')
        # A refused list ends its offer at once, well inside the ten seconds
        # one that names a list and never sends it is given: the handheld
        # answers who is there and takes the next offer
        at = time.time()
        there = serve.until(lambda l, b: l is None and any(x == 'stage\tlistening' for x in b), 5) is not None
        if got == 400 and what == 'a root that is the launcher':
            check(there, f'and that offer is over at once: {time.time() - at:.1f} s')
        if not there:
            serve.until(lambda l, b: l is None and any(x == 'stage\tlistening' for x in b), 10)
        forger = Forger(env)
    check(quiet(b) == before and not (b / 'ZyperOS').exists(), 'and nothing was made on the card for any of them')
    # One it takes, to know the door was open all along; then what it would
    # write is asked of the server itself
    got = forger.post(['item\tcard\tTrip Photos\tfolder', f('card', 'Trip Photos/day 1/a.png'),
                       'item\tmusic\tNight Drive\tfolder', f('music', 'Night Drive/09 New.flac'),
                       'item\tcard\tsub/Trip Photos\tfolder', f('card', 'sub/Trip Photos/day 1/a.png')])
    check(got == 200, f'a list as a sender makes them, right after one refused, is taken: {got}')
    asked(serve)
    serve.say('take')
    ans = ''
    for _ in range(50):
        ans = forger.answer()
        if ans.startswith('take'):
            break
        time.sleep(0.1)
    puts = sorted(l.split('\t')[2] for l in ans.splitlines() if l.startswith('put\t'))
    check(puts == ['music/Night Drive/09 New.flac', 'received/Trip Photos/day 1/a.png'],
          f'its places are the roots and Received, and a second file for one place is left out: {puts}')
    serve.stop()

    print('a break in the middle of a plain file:')
    a, b, serve, send = pair(base, 'plaincut', [], paths('Vault'), fill=lambda a, b: stuff_a(a), slow=20)
    asked(serve)
    serve.say('take')
    moving(serve, send)
    time.sleep(1.0)
    serve.say('cut')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
    check(end and end[-1] == 'end\tdone' and any('goes on from byte' in l for l in send.err),
          f'after the cut it goes on from the byte the other card kept: {end and end[-1]}')
    check((b / 'Received/Vault/big.bin').is_file() and sha(b / 'Received/Vault/big.bin') == sha(a / 'Vault/big.bin') and
          sha(b / 'Received/Vault/small.txt') == sha(a / 'Vault/small.txt'), 'and the files are there to the byte')
    serve.stop()
    send.stop()

    print('Stop After This and Cancel Now, for plain items:')
    a, b, serve, send = pair(base, 'plainstop', [], paths('Vault', 'notes.txt'), fill=lambda a, b: stuff_a(a), slow=20)
    asked(serve)
    serve.say('take')
    moving(serve, send)
    time.sleep(0.5)
    send.say('stop')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
    check(end and end[-1] == 'end\tstopped' and (b / 'Received/Vault/big.bin').is_file() and
          (b / 'Received/Vault/small.txt').is_file() and not (b / 'Received/notes.txt').exists(),
          f'the item on its way came whole, the next did not: {end and end[-1]}')
    serve.stop()
    send.stop()
    a, b, serve, send = pair(base, 'plaincancel', [], paths('Vault', 'notes.txt'), fill=lambda a, b: stuff_a(a), slow=20)
    asked(serve)
    serve.say('take')
    moving(serve, send)
    time.sleep(0.5)
    send.say('cancel')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    serve.until(lambda l, b: l is None and any('stage\tdone' in x for x in b), 10)
    time.sleep(0.3)
    left = [str(q) for q in b.rglob('*') if q.name.endswith('.part') or q.name in ('big.bin', 'notes.txt')]
    check(end and end[-1] == 'end\tstopped' and not left, f'Cancel Now stops at once and its part there is deleted: {left}')
    check(sorted(q.name for q in (b / 'Received').iterdir()) == ['Vault'],
          f"and no folder was made for an item that never started: {sorted(q.name for q in (b / 'Received').iterdir())}")
    serve.stop()
    send.stop()

    print('what a send stopped halfway into its second file counts as in:')

    def halves(a, b):
        put(a / 'Two/1 first.txt', 3_000)
        put(a / 'Two/2 big.bin', BIG)
    a, b, serve, send = pair(base, 'halfway', [], paths('Two'), fill=halves, slow=50)
    asked(serve)
    serve.say('take')
    moving(serve, send)
    part = b / 'Received/Two/2 big.bin.part'
    # Two of the sender's chunks there: the first is in its count by then
    end = time.time() + 30
    while time.time() < end and not (part.is_file() and part.stat().st_size >= 2 << 16):
        time.sleep(0.01)
    have = part.stat().st_size if part.is_file() else 0
    check(2 << 16 <= have < BIG, f'the second file is on its way, {have} bytes of it there')
    # Out of reach first: the sender says its end, then tells the other one,
    # which does not answer. The stand-in prints the count as it first sees the
    # end, so a part taken off only after that telling is still in it.
    serve.say('away')
    send.say('cancel')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
    check(end and end[-1] == 'end\tstopped', f'Cancel Now ends it stopped: {end and end[-1]}')
    row = sent_rows(send).get('Two', [''] * 3)
    check(row[1:3] == ['left', f'3000/{BIG + 3000}'],
          f"as it says its end, the first file's bytes alone are in: {row[1:3]}")
    check((b / 'Received/Two/1 first.txt').is_file() and
          sha(b / 'Received/Two/1 first.txt') == sha(a / 'Two/1 first.txt'), 'and that file is there to the byte')
    serve.say('back')
    serve.stop()
    send.stop()

    print('names in the ten languages, and the characters a link spells another way:')
    a, b, serve, send = pair(base, 'names', [], paths(f'Music/{TEN_FOLDER}', 'Mine', 'Deep'), fill=lambda a, b: stuff_a(a))
    rows = items_of(asked(serve) or [])
    check(rows.get(TEN_FOLDER, ('',))[0] == 'new' and rows.get('Mine', ('',))[0] == 'new', f'offered: {rows}')
    check(rows.get('Deep', ('',))[0] == 'refused',
          f"a path too long for a link to say is not taken here, said before anything is sent: {rows.get('Deep')}")
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    after = tree(b)
    missing = [n for n in TEN if after.get(f'Music/{TEN_FOLDER}/{n}') != sha(a / 'Music' / TEN_FOLDER / n) or
               after.get(f'Received/Mine/{TEN_FOLDER}/{n}') != sha(a / 'Mine' / TEN_FOLDER / n)]
    check(end and end[-1] == 'end\tdone' and not missing and not (b / 'Received/Deep').exists(),
          f'each came under its own name, in Music and in Received, the longest a card keeps too: {end and end[-1]}, {missing}')
    serve.stop()
    send.stop()

    print('the second card:')
    def two(a, b):
        put(a.parent / (a.name + '2') / 'roms/psx/Crash Site.chd', 80_000)
        put(a.parent / (a.name + '2') / 'photos/sea.png', 9_000)
        (b.parent / (b.name + '2') / 'roms').mkdir(parents=True, exist_ok=True)
        os.symlink(b / 'ZyperOS', b.parent / (b.name + '2') / 'photos')
    state = base / 'cardslot-state'
    state.write_text('seq 1\nstate mounted\nslot TF2\nfs ext4\n')
    os.environ['ZYPEROS_CARDSLOT_STATE'] = str(state)
    a2, b2 = base / 'both-a2', base / 'both-b2'
    a, b, serve, send = pair(base, 'both', [], [f'card2={a2}', f'path={a2}/roms/psx/Crash Site.chd', f'path={a2}/photos'],
                             fill=two, opts=[f'card2={b2}'])
    before = quiet(b)
    rows = items_of(asked(serve) or [])
    check(rows.get('Crash Site.chd') == ('new', 80_000, 'card2/roms/psx'),
          f"with a second card in both, its file goes to the same place on the other's: {rows.get('Crash Site.chd')}")
    check(rows.get('photos') == ('refused', 0, 'card2'),
          f"and a folder that is a link on the other's second card is not taken, never written through: {rows.get('photos')}")
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and (b2 / 'roms/psx/Crash Site.chd').is_file() and
          sha(b2 / 'roms/psx/Crash Site.chd') == sha(a2 / 'roms/psx/Crash Site.chd') and
          quiet(b) == before and not (b / 'ZyperOS').exists(),
          f'it is there to the byte, and the system card as it was: {end and end[-1]}')
    serve.stop()
    send.stop()

    print('the card in the slot changed between the question and the send:')
    a2 = base / 'swap-a2'
    a, b, serve, env = pair(base, 'swap', [], fill=lambda a, b: put(a2 / 'photos/sea.png', 9_000), send=False)
    first = 'seq 2\nstate mounted\nslot TF2\nfs vfat\nserial 1A2B-3C4D\n'
    other = first.replace('seq 2', 'seq 6').replace('1A2B', '9F00')
    for what, now in (('another card', other), ('no card', 'seq 7\nstate absent\nslot TF2\n'),
                      ('the same card, out and in again', first.replace('seq 2', 'seq 5'))):
        state.write_text(first)
        send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', f'card2={a2}', 'judge', f'path={a2}/photos'], env)
        check(send.until(lambda l, b: l == 'judged\tnone', 10) is not None, f'{what}: its paths judged with the first one in')
        state.write_text(now)
        send.say('go')
        if now != other and 'mounted' in now:
            rows = items_of(asked(serve) or [])
            check(rows.get('photos', ('',))[0] == 'new', f'{what}: the folder goes: {rows}')
            send.say('cancel')
            send.until(lambda l, b: l and l.startswith('end\t'), 20)
        else:
            got = send.until(lambda l, b: l and l.startswith(('refused\t', 'stage\tasking')), 10)
            check(got and got[-1] == 'refused\tplace', f'{what}: the same path is no place it sends from: {got and got[-1]}')
        send.stop()
    serve.stop()
    state.write_text(first)
    a, b, serve, send = pair(base, 'swapasked', [], [f'card2={a2}', f'path={a2}/photos'])
    asked(serve)
    state.write_text(other)
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] != 'end\tdone' and not list(b.rglob('sea.png')),
          f'changed while the other one is asked: nothing of the new card goes: {end and end[-1]}')
    serve.stop()
    send.stop()
    del os.environ['ZYPEROS_CARDSLOT_STATE']
    a2 = base / 'one-a2'
    a, b, serve, env = pair(base, 'one', [], fill=lambda a, b: put(a2 / 'roms/psx/Crash Site.chd', 80_000), send=False)
    got = refused(env, a, f'card2={a2}', f'path={a2}')
    check(got == 'place', f"the second card's top is no item: {got}")
    for what, rel in (
            ('the launcher', 'ZyperOS'), ('the launcher, in small letters', 'zyperos'),
            ('what an update keeps', 'ZyperOS.prev'), ('TortOS', 'TortOS'),
            ("an app's own folder", 'Apps/files/data'), ('the user data', '.userdata/shared'),
            ('the emulators', 'Emulators/drastic'), ("the developer's folder", 'Developer'),
            ('Save States', 'Save States/NES'), ("the system's saved logs", 'zyperos-logs.tar.gz')):
        put(a2 / rel / 'x.txt', 50)
        got = refused(env, a, f'card2={a2}', f'path={a2}/{rel}')
        check(got == 'place', f'{what} of a second card is no place it sends from either: {got}')
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', f'card2={a2}', f'path={a2}/roms/psx'], env)
    rows = items_of(asked(serve) or [])
    check(rows.get('psx') == ('new', 80_000, 'received'), f"with none in the other, it goes to Received: {rows}")
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and (b / 'Received/psx/Crash Site.chd').is_file(), f'and came: {end and end[-1]}')
    serve.stop()
    send.stop()

    print("a share that died, and File Transfer's page after it:")
    a, b, serve, send = pair(base, 'died', [], paths('Vault'), fill=lambda a, b: stuff_a(a), slow=20)
    asked(serve)
    serve.say('take')
    moving(serve, send)
    time.sleep(0.8)
    serve.p.kill()
    send.p.kill()
    serve.p.wait()
    send.p.wait()
    left = [str(q.relative_to(b)) for q in b.rglob('*.part')]
    check(left == ['Received/Vault/big.bin.part'], f'its part is in Received: {left}')
    page = subprocess.Popen([str(PORTAL), str(b), str(base / 'web'), 'usb', 'update=off'], stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE, text=True)
    pin, port = page.stdout.readline().split()
    origin, jar = f'http://127.0.0.1:{port}', base / 'jar-page'

    def curl(*args, body=False):
        r = subprocess.run(['curl', '-sS', *(() if body else ('-o', '/dev/null', '-w', '%{http_code}')), '-b', str(jar), *args],
                           capture_output=True, text=True)
        return r.stdout

    subprocess.run(['curl', '-sS', '-o', '/dev/null', '-c', str(jar), '--data-binary', pin, f'{origin}/api/auth'])
    check(not list(b.rglob('*.part')), 'the next open of File Transfer removes it, as a part in any root')
    roots = curl(f'{origin}/api/list', body=True)
    check('"path":"roms"' in roots and 'eceived' not in roots,
          f"Received is no place on the page: {[w for w in roots.split(chr(34)) if 'eceived' in w]}")
    check(curl(f'{origin}/api/list?p=received') == '403' and curl(f'{origin}/api/list?p=Received') == '403' and
          curl(f'{origin}/api/file?p=received/Vault/small.txt') == '403', 'nothing in it is listed or read from the page')
    check(curl('-T', str(a / 'notes.txt'), f'{origin}/api/file?p=received/notes.txt') == '403' and
          curl('-X', 'POST', f'{origin}/api/mkdir?p=received/x') == '403' and
          curl('-X', 'POST', f'{origin}/api/delete?p=received/Vault&all=1') == '403' and
          (b / 'Received/Vault').is_dir() and not (b / 'Received/notes.txt').exists(),
          'and nothing is written, made or deleted there from the page')
    page.stdin.close()
    page.wait(timeout=10)


def place_cases(base):
    """The place of a file on the receiving card is another one by the time
    its bytes come"""
    state = base / 'cardslot-state-receiver'
    first = 'seq 2\nstate mounted\nslot TF2\nfs vfat\nserial 1A2B-3C4D\n'
    os.environ['ZYPEROS_CARDSLOT_STATE'] = str(state)
    print('the place on the receiving card changed while files move:')
    state.write_text(first)
    # The sender's own second card stays in: a state file of its own
    stays = base / 'cardslot-state-sender'
    stays.write_text(first)
    a2, b2 = base / 'landed-a2', base / 'landed-b2'
    b2.mkdir()
    a, b, serve, env = pair(base, 'landed', [], fill=lambda a, b: put(a2 / 'photos/big.bin', BIG), opts=[f'card2={b2}'], send=False)
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', f'card2={a2}', f'path={a2}/photos/big.bin'],
                {**env, 'ZYPEROS_CARDSLOT_STATE': str(stays), 'ZYPEROS_SHARE_CHUNK_MS': '20'})
    asked(serve)
    serve.say('take')
    check(moving(serve, send) is not None, 'a file on its way to the second card of the other one')
    state.write_text(first.replace('seq 2', 'seq 6').replace('1A2B', '9F00'))
    end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
    check(end and end[-1] != 'end\tdone' and not (b2 / 'photos/big.bin').exists(),
          f'another card in that slot: the file is not put on it: {end and end[-1]}')
    check(any('another second card is in' in l for l in serve.err), 'and the log of the one that gets it says why')
    serve.stop()
    send.stop()
    state.write_text(first)
    for what, at, way, fill in (('a plain file', 'Received/Vault/big.bin', dict(extra=paths('Vault')), lambda a, b: stuff_a(a)),
                                ('a game', f'Roms/{GBA}/Big Harbor.gba', dict(games=['big']), None)):
        name = 'came-' + what.split()[1]
        a, b, serve, send = pair(base, name, way.get('games', []), way.get('extra', ()), fill=fill, slow=20)
        asked(serve)
        serve.say('take')
        moving(serve, send)
        put(b / at, 500, seed='theirs')
        was = sha(b / at)
        end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
        title = 'Vault' if fill else 'Big Harbor'
        rows = rows_of(serve.until(lambda l, b: l is None and any('stage\tdone' in x for x in b), 20) or [])
        check(end and end[-1] != 'end\tdone' and sha(b / at) == was,
              f'{what} that came to its place some other way is not written over: {end and end[-1]}')
        check(rows.get(title, ('', ''))[1] == 'left', f'and its row says that it stayed: {rows}')
        serve.stop()
        send.stop()
    del os.environ['ZYPEROS_CARDSLOT_STATE']


def rules_cases(base):
    """Where a share may write is the receiving handheld's to say, and a
    share that is over closes by itself"""
    def last_rows(send):
        return {l.split('\t')[3]: l.split('\t') for l in send.all if l.startswith('row\t')}

    def programs(a, b):
        stuff_a(a)
        put(a / 'Roms/Ports/Quest/run.sh', 300)
        put(a / 'Roms/Ports/Quest/data.bin', 9_000)

    print('a game for a folder this handheld does not take games into:')
    a, b, serve, send = pair(base, 'refgame', ['moss', 'ember'], ['bios=scph5501.bin:PlayStation'],
                             opts=[f'refuse=roms/{PS1}/'])
    before = quiet(b)
    block = asked(serve)
    rows = rows_of(block or [])
    check(rows.get('Ember Vale', ('',))[0] == 'refused' and rows.get('Moss Knight', ('',))[0] == 'new',
          f'it is not taken here, and said so; the other is new: {rows}')
    check('scph5501.bin' not in rows, f'and the BIOS file of a system whose game does not go is not offered: {sorted(rows)}')
    take = [l for l in (block or []) if l.startswith('take\t')]
    check(bool(take) and int(take[0].split('\t')[1]) == 394_000, f'it costs no room: {take}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    last = last_rows(send)
    check(end and end[-1] == 'end\tdone' and last.get('Ember Vale', [''] * 6)[1] == 'left' and last['Ember Vale'][4] == 'refused',
          f"the send ends done, its row left and refused on the sender too: {end and end[-1]}, {last.get('Ember Vale')}")
    after = quiet(b)
    came = {f'Roms/{GBA}/Moss Knight.gba', f'Roms/{GBA}/.media/Moss Knight.png', f'Roms/{GBA}/.media/Moss Knight.mp4'}
    check({k: v for k, v in after.items() if k not in came} == before and came <= set(after),
          f'nothing of it is written: {sorted(set(after) - set(before) - came)}')
    said = set(serve.err)
    check(f'place\tgame\troms/{GBA}/Moss Knight.gba' in said and f'place\tgame\troms/{GBA}/.media/Moss Knight.png' in said and
          f'place\tgame\troms/{PS1}/Ember Vale/Ember Vale.bin' in said and 'place\tplain\tbios/scph5501.bin' in said,
          f"every file's place is asked, a game's as a game's: {sorted(l for l in said if l.startswith('place'))[:8]}")
    serve.stop()
    send.stop()

    print('the say changed while the question was up:')
    a, b, serve, send = pair(base, 'changed', ['moss', 'ember'], opts=['places'])
    rows = rows_of(asked(serve) or [])
    check(rows.get('Ember Vale', ('',))[0] == 'new' and rows.get('Moss Knight', ('',))[0] == 'new', f'both are new: {rows}')
    serve.say(f'refuse roms/{PS1}/')
    serve.until(lambda l, b: l is None, 5)
    serve.say('take')
    took = serve.until(lambda l, b: l and l.startswith('took\t'), 10)
    rows = rows_of(asked(serve) or [])
    check(took and took[-1] == 'took\t0' and rows.get('Ember Vale', ('',))[0] == 'refused' and rows.get('Moss Knight', ('',))[0] == 'new',
          f'Take Them asks again, takes nothing yet and shows the offer as it is now: {took and took[-1]}, {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and (b / f'Roms/{GBA}/Moss Knight.gba').is_file() and
          not any(q.is_file() for q in (b / 'Roms' / PS1).rglob('*')), f'then what may still be taken comes alone: {end and end[-1]}')
    serve.stop()
    send.stop()

    print('a system this handheld has no folder for:')
    a, b, serve, send = pair(base, 'nodest', ['moss', 'ember'], opts=[f'nodest={PS1}'])
    before = quiet(b)
    rows = items_of(asked(serve) or [])
    check(rows.get('Ember Vale', ('',))[0] == 'refused' and rows.get('Ember Vale', ('', 0, 'x'))[2] == '' and
          rows.get('Moss Knight', ('',))[0] == 'new', f'its game is not taken here, where it was offered and never sent: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and not [k for k in quiet(b) if k not in before and 'Moss Knight' not in k],
          f'the rest comes, and nothing of it: {end and end[-1]}')
    serve.stop()
    send.stop()

    print('a BIOS file this handheld does not take:')
    a, b, serve, send = pair(base, 'refbios', ['ember'], ['bios=scph5501.bin:PlayStation'], opts=['refuse=bios/scph'])
    rows = rows_of(asked(serve) or [])
    check(rows.get('scph5501.bin', ('',))[0] == 'refused' and rows.get('Ember Vale', ('',))[0] == 'new',
          f'it is not taken here, and said so: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and (b / f'Roms/{PS1}/Ember Vale/Ember Vale.bin').is_file() and
          not (b / 'Bios/scph5501.bin').exists(), f'its game comes without it: {end and end[-1]}')
    serve.stop()
    send.stop()

    print('plain items and the places of programs:')
    a, b, serve, send = pair(base, 'plainbios', [], paths('Bios/scph5501.bin', 'Shelf'), fill=programs)
    rows = items_of(asked(serve) or [])
    check(rows.get('scph5501.bin') == ('refused', 0, 'bios') and rows.get('Shelf', ('',))[0] == 'new',
          f'with nobody to say, a plain item never goes under Bios: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and not (b / 'Bios/scph5501.bin').exists() and (b / 'Received/Shelf/list.txt').is_file(),
          f'and nothing is written there: {end and end[-1]}')
    serve.stop()
    send.stop()
    a, b, serve, send = pair(base, 'plainports', [], paths('Roms/Ports/Quest', 'Bios/scph5501.bin'), fill=programs,
                             opts=['refuse=roms/Ports/'])
    rows = items_of(asked(serve) or [])
    check(rows.get('Quest') == ('refused', 0, 'roms/Ports'), f"a folder into a system of programs is not taken here: {rows.get('Quest')}")
    check(rows.get('scph5501.bin') == ('new', 524_288, 'bios'), f"and a BIOS file goes as a plain item where the launcher says so: {rows.get('scph5501.bin')}")
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    last = last_rows(send)
    check(end and end[-1] == 'end\tdone' and not any((b / 'Roms/Ports').rglob('*')) and (b / 'Bios/scph5501.bin').is_file() and
          last.get('Quest', [''] * 6)[4] == 'refused',
          f"nothing is made there, and the sender's row says so: {end and end[-1]}, {last.get('Quest')}")
    check('place\tplain\troms/Ports/Quest/run.sh' in serve.err and 'place\tplain\tbios/scph5501.bin' in serve.err,
          "each plain file's place is asked, as no game's")
    serve.stop()
    send.stop()

    def port(a, b):
        put_port(a)

    def ports_of(card):
        root = card / 'Roms/Ports'
        return {str(p.relative_to(root)): sha(p) for p in sorted(root.rglob('*')) if p.is_file()}

    print('a port, of more files than any game has:')
    a, b, serve, send = pair(base, 'port', ['port'], fill=port)
    rows = rows_of(asked(serve) or [])
    check(rows.get('Paper Boats', ('',))[0] == 'new', f'it is offered: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 180)
    want = {k: v for k, v in ports_of(a).items() if not k.endswith('.DS_Store')}
    got = ports_of(b)
    check(end and end[-1] == 'end\tdone' and got == want and len(got) > 1500,
          f'all {len(want)} files of it are there byte for byte, and no other: {end and end[-1]}, {len(got)}')
    serve.stop()
    send.stop()

    def port_here(a, b):
        put_port(a)
        put_port(b)
        put(b / 'Roms/Ports/paperboats/saves/one.sav', 500, seed='a save of its own')

    print('a port that is there with a save of its own:')
    a, b, serve, send = pair(base, 'porthere', ['port', 'moss'], fill=port_here)
    before = ports_of(b)
    rows = {}
    for _ in range(3):
        rows = rows_of(asked(serve) or [])
        if rows.get('Paper Boats', ('',))[0] != 'checking':
            break
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
    last = last_rows(send)
    check(end and end[-1] == 'end\tdone' and last.get('Paper Boats', [''] * 6)[4] == 'other' and ports_of(b) == before,
          f"it stays as it is, its save too: {end and end[-1]}, {last.get('Paper Boats')}")
    serve.stop()
    send.stop()

    def saved(a, b):
        put_port(a)
        put_port(b)
        put(a / 'Roms/Ports/paperboats/saves/two.sav', 700, seed='a save the other one has not')

    print('a port that is there, and a save that only the sender has:')
    a, b, serve, send = pair(base, 'portsave', ['port', 'moss'], fill=saved)
    before = ports_of(b)
    rows = rows_of(asked(serve) or [])
    check(rows.get('Paper Boats', ('',))[0] == 'other', f'nothing of it is the rest of the port here: {rows}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
    check(end and end[-1] == 'end\tdone' and ports_of(b) == before, f'and the port stays as it is: {end and end[-1]}')
    serve.stop()
    send.stop()

    print("one more program for a port that is there, in a list no sender makes:")
    for name, more in (('portmore', 'paperboats/more.so'), ('portart', 'paperboats/.media/more.so')):
        a, b, serve, env = pair(base, name, [], send=False, fill=saved)
        before = ports_of(b)
        script = b / 'Roms/Ports/Paper Boats.sh'
        forger = Forger(env)
        got = forger.post(['game\tPaper Boats\tPorts\tPRT\tPaper Boats.sh', f'file\troms\tPorts/{more}\t10\t1',
                           f'file\troms\tPorts/Paper Boats.sh\t{script.stat().st_size}\t1'])
        rows = rows_of(asked(serve) or [])
        serve.say('take')
        time.sleep(0.5)
        check(got == 200 and rows.get('Paper Boats', ('',))[0] == 'other' and ports_of(b) == before,
              f'its own script with the same bytes opens nothing to {more}: {got}, {rows}')
        serve.stop()

    print('a row with one file allowed and one refused, in a list no sender makes:')
    a, b, serve, env = pair(base, 'mixed', [], send=False,
                            opts=['refuse=roms/Ports/', 'refuse=roms/NES/bad', 'refuse=roms/NES/gamelist.xml', 'refuse=roms/NES/run.sh',
                                  'refuse=roms/NES/%2ehidden'])
    before = quiet(b)
    forger = Forger(env)
    f = lambda root, rel: f'file\t{root}\t{rel}\t10\t1'
    got = forger.post(['item\troms\t\tfolder', f('roms', 'NES/ok.nes'), f('roms', 'Ports/run.sh'),
                       'game\tMixed\tNES\tNES\tgood.nes', f('roms', 'NES/good.nes'), f('roms', 'NES/bad.bin'),
                       'item\tcard\tFine.txt\tfile', f('card', 'Fine.txt'),
                       'item\troms\tNES/gamelist%2exml\tfile', f('roms', 'NES/gamelist%2exml'),
                       'item\troms\tNES/tools\tfolder', f('roms', 'NES/tools/a.txt'), f('roms', 'NES/tools/b.txt'),
                       'game\tEscaped\tNES\tNES\trun%2esh', f('roms', 'NES/run%2esh'),
                       'item\troms\tNES/%2ehidden\tfile', f('roms', 'NES/%2ehidden')])
    rows = rows_of(asked(serve) or [])
    check(got == 200 and rows.get('Roms', ('',))[0] == 'refused' and rows.get('Mixed', ('',))[0] == 'refused' and
          rows.get('Fine.txt', ('',))[0] == 'new', f'each such row is refused whole, an item and a game: {got}, {rows}')
    asks = [l for l in serve.err if l.startswith('place\t')]
    check(rows.get('gamelist%2exml', ('',))[0] == 'new' and rows.get('Escaped', ('',))[0] == 'new' and
          'place\tplain\troms/NES/gamelist%2exml' in asks and 'place\tgame\troms/NES/run%2esh' in asks and
          not any(l.split('\t')[2] in ('roms/NES/gamelist.xml', 'roms/NES/run.sh', 'roms/NES/.hidden') for l in asks),
          f"a name written like an escape is that name, never decoded, and asked as it is: {rows}, "
          f"{[l for l in asks if 'gamelist' in l or 'run' in l]}")
    check(rows.get('%2ehidden', ('',))[0] == 'refused', f"and refused as it is, where the launcher refuses that name: {rows.get('%2ehidden')}")
    serve.say('take')
    ans = ''
    for _ in range(50):
        ans = forger.answer()
        if ans.startswith('take'):
            break
        time.sleep(0.1)
    puts = [l.split('\t')[2] for l in ans.splitlines() if l.startswith('put\t')]
    kinds = [l.split('\t')[2] for l in ans.splitlines() if l.startswith('row\t')]
    check(puts == ['received/Fine.txt', 'roms/NES/gamelist%2exml', 'roms/NES/tools/a.txt', 'roms/NES/tools/b.txt', 'roms/NES/run%2esh'] and
          kinds == ['refused', 'refused', 'new', 'new', 'new', 'new', 'refused'],
          f'the sender is told so, and to send the rest alone: {puts}, {kinds}')
    token = next((l.split('\t')[1] for l in ans.splitlines() if l.startswith('token\t')), '')
    jar, ten = base / 'jar-mixed', base / 'ten'
    ten.write_bytes(b'0123456789')

    def curl(*args):
        r = subprocess.run(['curl', '-sS', '-o', '/dev/null', '-w', '%{http_code}', *args], capture_output=True, text=True)
        return r.stdout

    q = lambda p: urllib.parse.quote(p, safe='') + '&size=10&mod=1&from=0'
    check(curl('-c', str(jar), '--data-binary', token, f'{forger.origin}/api/auth') == '200', 'the token signs in')
    check(curl('-b', str(jar), '-T', str(ten), f"{forger.origin}/api/file?p={q('roms/NES/ok.nes')}") == '403' and
          curl('-b', str(jar), '-T', str(ten), f"{forger.origin}/api/file?p={q('roms/NES/good.nes')}") == '403' and
          curl('-b', str(jar), '-T', str(ten), f"{forger.origin}/api/file?p={q('roms/Ports/run.sh')}") == '403',
          'no file of a refused row is accepted, the allowed one neither')
    check(curl('-b', str(jar), '-T', str(ten), f"{forger.origin}/api/file?p=roms/NES/gamelist%2exml&size=10&mod=1&from=0") == '403',
          'a link that would decode to another name names no file of this share')
    check(curl('-b', str(jar), '-T', str(ten), f"{forger.origin}/api/file?p={q('received/Fine.txt')}") == '200' and
          curl('-b', str(jar), '-T', str(ten), f"{forger.origin}/api/file?p={q('roms/NES/gamelist%2exml')}") == '200' and
          {k for k in quiet(b) if k not in before} == {'Received/Fine.txt', 'Roms/NES/gamelist%2exml'},
          f'the rows that were taken are, the one under the very name it was sent by, and nothing else is on the card: '
          f'{sorted(k for k in quiet(b) if k not in before)}')
    serve.stop()

    print('Cancel Now on the receiving handheld, before the sender heard Take Them:')
    a, b, serve, send = pair(base, 'early', ['big', 'moss'], slow=20)
    asked(serve)
    serve.say('take')
    serve.until(lambda l, b: l and l.startswith('took\t'), 10)
    serve.say('close')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 20)
    last = sent_rows(send)
    check(end and end[-1] == 'end\tstopped' and last.get('Big Harbor', [''] * 6)[1] == 'left' and last.get('Moss Knight', [''] * 6)[1] == 'left',
          f"it ends stopped, not failed, its rows left: {end and end[-1]}, {[last.get(k, [''] * 3)[1] for k in ('Big Harbor', 'Moss Knight')]}")
    check(serve.until(lambda l, b: l is None and any(x == 'stage\tlistening' for x in b), 15) is not None and
          not [q for q in b.rglob('*') if q.name.endswith('.part') or q.name == 'Big Harbor.gba'], 'and the receiver listens again, nothing left there')
    serve.stop()
    send.stop()

    print('Cancel Now on the receiving handheld:')
    a, b, serve, send = pair(base, 'theirs', ['big', 'moss'], slow=20)
    asked(serve)
    serve.say('take')
    began = moving(serve, send)
    time.sleep(0.5)
    t0 = time.time()
    serve.say('close')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 20)
    took = time.time() - t0
    last = last_rows(send)
    told = bool(began) and bool(end) and end[-1] == 'end\tstopped' and took < 8
    check(told, f'the sender is told, and ends stopped at once: {end and end[-1]} after {took:.1f} s' +
                ('' if told else f', moving {bool(began)}, the sender said {send.err[-4:]}, the receiver {serve.err[-6:]}'))
    check(last.get('Big Harbor', [''] * 6)[1] == 'left' and last.get('Moss Knight', [''] * 6)[1] == 'left',
          f"its rows are left: {last.get('Big Harbor')}, {last.get('Moss Knight')}")
    check(serve.until(lambda l, b: l is None and any(x == 'stage\tlistening' for x in b), 15) is not None,
          'the receiver closes once the sender heard, and listens again')
    left = [str(q.relative_to(b)) for q in b.rglob('*') if q.name.endswith('.part') or q.name in ('Big Harbor.gba', 'Moss Knight.gba')]
    check(not left, f'and the part there is deleted: {left}')
    serve.stop()
    send.stop()

    print('Stop After This on the receiving handheld:')
    a, b, serve, send = pair(base, 'theirstop', [], paths('Vault', 'notes.txt', 'Shelf'), fill=lambda a, b: stuff_a(a), slow=20)
    asked(serve)
    serve.say('take')
    moving(serve, send)
    time.sleep(0.5)
    serve.say('stopafter')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
    last = sent_rows(send)
    check(end and end[-1] == 'end\tstopped' and last.get('Vault', [''] * 6)[1] == 'in' and
          last.get('notes.txt', [''] * 6)[1] == 'left' and last.get('Shelf', [''] * 6)[1] == 'left',
          f"the sender is told, and ends stopped with the item in hand in: {end and end[-1]}, {[last.get(k, [''] * 3)[1] for k in ('Vault', 'notes.txt', 'Shelf')]}")
    check(sha(b / 'Received/Vault/big.bin') == sha(a / 'Vault/big.bin') and (b / 'Received/Vault/small.txt').is_file() and
          not (b / 'Received/notes.txt').exists() and not (b / 'Received/Shelf').exists(),
          'the item in hand came whole, and no new one was started')
    done = serve.until(lambda l, b: l is None and any(x == 'stage\tdone' for x in b), 10)
    rows = rows_of(done or [])
    check(rows.get('Vault', ('', ''))[1] == 'in' and rows.get('notes.txt', ('', ''))[1] == 'left',
          f"and the receiver's rows say in and left: {rows}")
    serve.stop()
    send.stop()

    print('after Not Now, the same handheld cannot ask again at once:')
    a, b, serve, env = pair(base, 'quiet', [], send=False, gone=1500)
    listening = lambda l, b: l is None and any(x == 'stage\tlistening' for x in b)
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['moss']], env)
    asked(serve)
    serve.say('no')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 20)
    check(end and end[-1] == 'end\trefused' and serve.until(listening, 10) is not None, f'Not Now is said, and it listens: {end and end[-1]}')
    send.stop()
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['moss']], env)
    end = send.until(lambda l, b: l and l.startswith('end\t'), 8)
    check(end and end[-1] == 'end\tfailed' and
          serve.until(lambda l, b: l is not None and (l.startswith('stage\topening') or l.startswith('stage\tasking')), 0.5) is None,
          f'its next offer, at once, is not asked of the player: {end and end[-1]}')
    send.stop()
    time.sleep(1.6)
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['moss']], env)
    check(asked(serve) is not None, 'after the quiet time it is asked again')
    serve.stop()
    send.stop()

    print('sizes that would wrap a sum:')
    a, b, serve, env = pair(base, 'wrap', [], send=False)
    forger = Forger(env)
    big = 18446744073709551615
    got = forger.post(['item\tmusic\tHuge\tfolder', f'file\tmusic\tHuge/a.flac\t{big}\t1', 'file\tmusic\tHuge/b.flac\t10\t1',
                       'game\tWrap\tNES\tNES\tw.nes', f'file\troms\tNES/w.nes\t{big}\t1', 'file\troms\tNES/w.sav\t10\t1',
                       'item\tcard\tFine.txt\tfile', 'file\tcard\tFine.txt\t10\t1'])
    block = asked(serve) or []
    rows = items_of(block)
    take = [l for l in block if l.startswith('take\t')]
    check(got == 200 and rows.get('Huge', ('',))[:2] == ('no-room', big) and rows.get('Wrap', ('',))[:2] == ('no-room', big) and
          rows.get('Fine.txt', ('',))[0] == 'new' and bool(take) and int(take[0].split('\t')[1]) == 10,
          f"a row's bytes stop at the most there is, No room, and what it takes is the rest alone: {rows}, {take}")
    serve.stop()

    print('who is there, asked on every network this machine is on:')
    out = subprocess.run([str(SEND), 'broadcasts'], capture_output=True, text=True).stdout.splitlines()
    mine = [l.split('\t')[1] for l in out if l.startswith('bcast\t')]
    ifs = [l.split('\t') for l in out if l.startswith('if\t')]
    # The rule, applied here to the machine's own list: up, not loopback, a
    # broadcast address of its own
    want = sorted({f[6] for f in ifs if f[2] == '1' and f[3] == '0' and f[4] == '1' and f[6] != '-'})
    right = sorted(mine) == want and len(mine) == len(set(mine)) and '255.255.255.255' not in mine and \
        not any(m.startswith('127.') for m in mine)
    check(right, f"each network's own broadcast address once, no other: {len(mine)} of this machine's {len(ifs)} IPv4 addresses" +
                 ('' if right else f': {mine} of {[(f[1], f[2:5], f[6]) for f in ifs]}'))

    print('the sender at another address, as a cable put back the other way round gives it:')
    out = subprocess.run([str(SEND), 'broadcasts'], capture_output=True, text=True).stdout.splitlines()
    other = next((f[5] for f in (l.split('\t') for l in out if l.startswith('if\t')) if f[2] == '1' and f[3] == '0' and f[5] != '-'), None)
    if not other:
        print('     (this machine has no address but loopback: not shown here)')
    else:
        # Slow enough that the cut, seven requests later, is still on its way on a
        # busy computer: at 20 ms a chunk the whole send took ten seconds
        a, b, serve, send = pair(base, 'moved', ['big', 'moss'], slow=100)
        asked(serve)
        serve.say('take')
        moving(serve, send)
        check('addr\t127.0.0.1' in serve.all, 'the page can say where the offer came from')
        port = next((int(l.split('server on port ')[1]) for l in serve.err if 'server on port ' in l), 0)
        ans = subprocess.run(['curl', '-sS', f'http://127.0.0.1:{port}/share/answer'], capture_output=True, text=True).stdout
        token = next((l.split('\t')[1] for l in ans.splitlines() if l.startswith('token\t')), '')

        def code(*args):
            return subprocess.run(['curl', '-sS', '-o', '/dev/null', '-w', '%{http_code}', *args], capture_output=True, text=True).stdout

        check(code(f'http://{other}:{port}/share/answer') == '403', 'another address is not this share\'s')
        serve.say(f'peer {other}')
        check(serve.until(lambda l, b: l == f'addr\t{other}', 5) is not None, 'told of the new address, the page says that one')
        check(code(f'http://{other}:{port}/share/answer') == '403' and
              code('-H', 'X-Share-Token: ' + 'f' * 32, f'http://{other}:{port}/share/answer') == '403' and
              code(f'http://127.0.0.1:{port}/share/answer') == '403',
              'told of the new address, a request from it without the token is refused, and the old address is none any more')
        check(len(token) == 32 and code('-H', f'X-Share-Token: {token}', f'http://{other}:{port}/share/answer') == '200',
              'with the token it is the share\'s')
        send.say(f'addr {other}')
        time.sleep(0.2)
        serve.say('cut')
        end = time.time() + 15
        while time.time() < end and not any('goes on from byte' in l for l in send.err):
            time.sleep(0.1)
        check(any('goes on from byte' in l for l in send.err), 'the sender goes on there from the byte kept')
        t0 = time.time()
        serve.say('close')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 20)
        check(end and end[-1] == 'end\tstopped' and time.time() - t0 < 8,
              f"and hears the receiver's Cancel Now there: {end and end[-1]} after {time.time() - t0:.1f} s")
        serve.stop()
        send.stop()

    print('a share that is over closes by itself:')
    a, b, serve, env = pair(base, 'self', [], send=False, gone=1500)
    listening = lambda l, b: l is None and any(x == 'stage\tlistening' for x in b)
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['moss']], env)
    check(asked(serve) is not None, 'an offer is asked')
    send.p.kill()
    send.p.wait()
    check(serve.until(listening, 15) is not None, 'its sender went and nobody answered: it listens again')
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['moss']], env)
    check(asked(serve) is not None, 'and hears the next offer')
    send.say('cancel')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 20)
    check(end and end[-1] == 'end\tstopped' and serve.until(listening, 15) is not None,
          f'the sender took that one back before an answer, nobody closed it: it listens again: {end and end[-1]}')
    send.stop()
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['moss']], env)
    check(asked(serve) is not None, 'and hears the next offer')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    done = serve.until(lambda l, b: l is None and any(x == 'stage\tdone' for x in b), 10)
    check(end and end[-1] == 'end\tdone' and done is not None and serve.until(listening, 15) is not None and
          (b / f'Roms/{GBA}/Moss Knight.gba').is_file(),
          f'one that was taken ends, stays to be read, and with nobody closing it listens again: {end and end[-1]}')
    send.stop()
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['lumen']], env)
    rows = rows_of(asked(serve) or [])
    check(rows.get('Lumen Drift', ('',))[0] == 'same', f'and the next offer is judged: {rows}')
    serve.stop()
    send.stop()


def half_cases(base):
    """Games this handheld has a part of: what a send that stopped left, and
    what is its player's own"""
    disc, bin_ = f'Roms/{PS1}/Ember Vale/Ember Vale.cue', f'Roms/{PS1}/Ember Vale/Ember Vale.bin'
    rom, cover, video = (f'Roms/{GBA}/{n}' for n in ('Moss Knight.gba', '.media/Moss Knight.png', '.media/Moss Knight.mp4'))

    def sent(serve, send):
        serve.say('take')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
        # The receiver says what landed in a moment of its own
        serve.until(lambda l, b: l is None and any('stage\tdone' in x for x in b), 10)
        return end and end[-1]

    print('a game of two files whose send stopped after the first:')
    a, b, serve, env = pair(base, 'half', [], send=False)
    forger = Forger(env)
    forger.post([f'game\tEmber Vale\t{PS1}\tPS1\tEmber Vale/Ember Vale.cue'] +
                [f'file\troms\t{f[5:]}\t{(a / f).stat().st_size}\t1' for f in (disc, bin_)])
    asked(serve)
    serve.say('take')
    curl = forger.sign_in(forger.taken(), base / 'jar-half')
    code = curl('-T', str(a / disc), f"{forger.origin}/api/file?p={urllib.parse.quote(f'roms/{disc[5:]}', safe='')}"
                                     f"&size={(a / disc).stat().st_size}&mod=1&from=0")
    forger.post_to('/share/end?how=cancel', '')
    serve.say('close')
    serve.until(lambda l, b: l is None and any(x == 'stage\tlistening' for x in b), 10)
    check(code == '200' and (b / disc).is_file() and not (b / bin_).exists(), f'its first file is there and the other is not: {code}')
    send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', GAMES['ember']], env)
    rows = items_of(asked(serve) or [])
    check(rows.get('Ember Vale') == ('new', 500_000, f'roms/{PS1}'), f'sent again, it is offered for what is not there: {rows}')
    end = sent(serve, send)
    check(end == 'end\tdone' and all((b / f).is_file() and sha(b / f) == sha(a / f) for f in (disc, bin_)) and
          any(l.startswith(f'landed\t{PS1}\t') for l in serve.all), f'and is whole, on its shelf: {end}')
    check(sent_rows(send).get('Ember Vale', [''] * 6)[2] == '500000/500000',
          f"the sender's row is of the bytes that went: {sent_rows(send).get('Ember Vale')}")
    serve.stop()
    send.stop()

    # A loose disc of two files, each less than a chunk, so the slow sender
    # rests before each: whichever comes first is alone for that long
    sheet, track = f'Roms/{PS1}/Glass Garden.cue', f'Roms/{PS1}/Glass Garden.bin'
    glass = f'{PS1}:PS1:Glass Garden.cue:Glass Garden'

    def loose(a, b):
        put(a / sheet, data=b'FILE "Glass Garden.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n')
        put(a / track, 40_000)

    def first_in(b, secs=20):
        end = time.time() + secs
        while time.time() < end and not any((b / f).is_file() for f in (sheet, track)):
            time.sleep(0.02)

    for name, what in (('glasscut', 'cut'), ('glasscancel', 'cancelled')):
        print(f'a loose disc, its send {what} after its first file:')
        a, b, serve, send = pair(base, name, [], [glass], fill=loose, slow=1500)
        asked(serve)
        serve.say('take')
        first_in(b)
        if what == 'cut':
            send.p.kill()
        else:
            send.say('cancel')
            end = send.until(lambda l, b: l and l.startswith('end\t'), 20)
            check(end and end[-1] == 'end\tstopped', f'it stops: {end and end[-1]}')
        send.p.wait()
        serve.say('close')
        serve.until(lambda l, b: l is None and any(x == 'stage\tlistening' for x in b), 20)
        check((b / track).is_file() and not (b / sheet).exists(),
              f'its track is there and the file it starts by is not: {[f for f in (sheet, track) if (b / f).exists()]}')
        send = Proc([str(SEND), str(a), 'Pixel 2 7F2A', '127.0.0.1', glass],
                    {**os.environ, 'ZYPEROS_SHARE_PORT': serve.port})
        rows = items_of(asked(serve) or [])
        check(rows.get('Glass Garden') == ('new', (a / sheet).stat().st_size, f'roms/{PS1}'),
              f'sent again, it is offered for the file it starts by: {rows}')
        end = sent(serve, send)
        check(end == 'end\tdone' and all((b / f).is_file() and sha(b / f) == sha(a / f) for f in (sheet, track)) and
              any(l.startswith(f'landed\t{PS1}\t') for l in serve.all), f'and is whole, on its shelf: {end}')
        serve.stop()
        send.stop()

    print('a game whose cover and video never came, or whose cover here is another one:')
    for n, (what, fill, want, kept) in enumerate((
            ('the game alone', lambda a, b: shutil.copy(a / rom, b / rom), 94_000, []),
            ('the game and a cover made smaller here',
             lambda a, b: (shutil.copy(a / rom, b / rom), put(b / cover, 2_500, seed='smaller')), 90_000, [cover]),
            ('a cover alone', lambda a, b: put(b / cover, 4_000, seed='mine'), 390_000, [cover]))):
        a, b, serve, send = pair(base, f'art{n}', ['moss'], fill=fill)
        mine = {f: sha(b / f) for f in kept}
        rows = items_of(asked(serve) or [])
        check(rows.get('Moss Knight') == ('new', want, f'roms/{GBA}'), f'{what} is here: the rest is offered: {rows}')
        end = sent(serve, send)
        check(end == 'end\tdone' and all((b / f).is_file() and sha(b / f) == mine.get(f, sha(a / f)) for f in (rom, cover, video)),
              f'and comes, a cover that was here as it was: {end}')
        serve.stop()
        send.stop()

    print("a part of another copy, the player's own:")
    a, b, serve, send = pair(base, 'otherhalf', ['ember', 'moss'], ['bios=scph5501.bin:PlayStation'], space=100_000_000 + 600_000,
                             fill=lambda a, b: put(b / disc, (a / disc).stat().st_size, seed='theirs'))
    before = quiet(b)
    block = asked(serve) or []
    rows = items_of(block)
    take = [l.split('\t')[1] for l in block if l.startswith('take\t')]
    check(rows.get('Ember Vale', ('',))[0] == 'other' and rows.get('Moss Knight', ('',))[0] == 'new' and
          'scph5501.bin' not in rows and take == ['394000'],
          f'it is another copy, nothing goes to it, and the room it was given is the next one\'s: {rows}, {take}')
    end = sent(serve, send)
    check(end == 'end\tdone' and {k: v for k, v in quiet(b).items() if 'Moss Knight' not in k} == before,
          f'it stays as it was: {end}')
    serve.stop()
    send.stop()
    a, b, serve, send = pair(base, 'otherwhole', ['ember'],
                             fill=lambda a, b: (put(b / disc, data=(a / disc).read_bytes()), put(b / bin_, 500_000, seed='theirs')))
    before = quiet(b)
    rows = items_of(asked(serve) or [])
    check(rows.get('Ember Vale', ('',))[0] == 'other' and quiet(b) == before, f'and a whole one of which one file is the same stays too: {rows}')
    serve.say('no')
    send.until(lambda l, b: l and l.startswith('end\t'), 20)
    serve.stop()
    send.stop()


def long_cases(base):
    """What takes long, or ends in the middle, on the sender"""
    print('sums that take longer than an offer waits for its sender:')
    a, b, serve, send = pair(base, 'longsums', ['lumen', 'moss'], gone=1500, sums=1000)
    rows = rows_of(asked(serve) or [])
    check(rows.get('Lumen Drift', ('',))[0] == 'same' and rows.get('Moss Knight', ('',))[0] == 'new' and
          'stage\tdone' not in serve.all and serve.all.count('stage\tlistening') == 1,
          f'the offer stays while the sender sums, and its rows are judged: {rows}, '
          f'{[l for l in serve.all if l.startswith("stage")][-3:]}')
    serve.say('take')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
    check(end and end[-1] == 'end\tdone' and (b / f'Roms/{GBA}/Moss Knight.gba').is_file(), f'and the rest comes: {end and end[-1]}')
    serve.stop()
    send.stop()

    print('B while the sender sums:')
    a, b, serve, send = pair(base, 'stopsums', ['big'], sums=1000,
                             fill=lambda a, b: put(b / f'Roms/{GBA}/Big Harbor.gba', 24 * 1024 * 1024 + 777, seed='theirs'))
    serve.until(lambda l, b: l is None and any('\tchecking\t' in x for x in b), 20)
    time.sleep(1.5)
    t0 = time.time()
    send.say('cancel')
    end = send.until(lambda l, b: l and l.startswith('end\t'), 15)
    check(end and end[-1] == 'end\tstopped' and time.time() - t0 < 6,
          f'it stops, whatever is left to sum: {end and end[-1]} after {time.time() - t0:.1f} s')
    if not end:
        send.p.kill()
    serve.stop()
    send.stop()

    print("a file that gets shorter on the sender's card while it goes, as one whose card is pulled:")
    a, b, serve, send = pair(base, 'short', ['big', 'moss'], slow=20)
    asked(serve)
    serve.say('take')
    moving(serve, send)
    time.sleep(0.5)
    os.truncate(a / f'Roms/{GBA}/Big Harbor.gba', 50_000)
    end = send.until(lambda l, b: l and l.startswith('end\t'), 15)
    last = sent_rows(send)
    why = [l for l in send.err if 'could not be read here' in l]
    check(end and end[-1] == 'end\tfailed' and len(why) == 1 and 'Big Harbor.gba' in why[0],
          f'it ends there with its reason said, and is not asked for again and again: {end and end[-1]}, {why}, {send.err[-2:]}')
    check(last.get('Big Harbor', [''] * 6)[1] == 'left' and last.get('Moss Knight', [''] * 6)[1] == 'left',
          f"its rows are left: {[last.get(k, [''] * 3)[1] for k in ('Big Harbor', 'Moss Knight')]}")
    done = serve.until(lambda l, b: l is None and any(x == 'stage\tdone' for x in b), 10)
    rows = rows_of(done or [])
    check(rows.get('Big Harbor', ('', ''))[1] == 'left', f'and the receiver is told: {rows}')
    if not end:
        send.p.kill()
    serve.say('close')
    serve.until(lambda l, b: l is None and any(x == 'stage\tlistening' for x in b), 10)
    left = [q.name for q in b.rglob('*') if q.name.startswith('Big Harbor')]
    check(not left, f'closed, nothing of it is left there: {left}')
    serve.stop()
    send.stop()


def peer_cases(base):
    """A sender that lies, past its list: what the receiving handheld's
    server takes of it"""
    print('a link that names more than the file that was taken:')
    a, b, serve, env = pair(base, 'longlink', [], send=False)
    forger = Forger(env)
    # Its page path written all in escapes is 1023 bytes, as long as a path
    # that is not: a link that is cut there names this file
    rel = 'Long/' + 'a' * 200 + '/' + 'b' * 126
    page = 'received/' + rel
    got = forger.post(['item\tcard\tLong\tfolder', f'file\tcard\t{rel}\t10\t1'])
    asked(serve)
    serve.say('take')
    ans = forger.taken()
    check(got == 200 and f'put\t0\t{page}' in ans.splitlines(), f'the file is taken: {got}')
    curl = forger.sign_in(ans, base / 'jar-longlink')
    ten = base / 'ten-longlink'
    ten.write_bytes(b'0123456789')
    escaped = lambda text: ''.join(f'%{c:02x}' for c in text.encode())
    url = lambda text: f'{forger.origin}/api/file?p={escaped(text)}&size=10&mod=1&from=0'
    code = curl('-T', str(ten), url(page + '.sh'))
    there = sorted(q.name[126:] for q in b.rglob('bbb*'))
    check(len(escaped(page)) == 1023 and code == '403' and not there,
          f'the same name with more behind it is no file of the share, and nothing is written: {code}, {there}')
    code = curl('-T', str(ten), url(page))
    check(code == '200' and (b / 'Received' / rel).is_file(), f'and the file itself is taken, by the same long link: {code}')
    time.sleep(0.2)
    code = curl(f'{forger.origin}/api/upload?p={escaped(page)}&size=10&mod=1')
    check(code == '200', f'and asked again, as by a sender that lost the answer, it is there to be said so: {code}')
    code = curl('-T', str(ten), url(page))
    check(code == '403', f'but not taken twice: {code}')
    serve.stop()

    print('a second list, begun before the first and sent after Take Them:')
    a, b, serve, env = pair(base, 'twolists', [], send=False)
    forger = Forger(env)
    late = 'ZSHARE1\tForger\nitem\tcard\tOther.txt\tfile\nfile\tcard\tOther.txt\t10\t1\n'.encode()
    second = socket.create_connection(('127.0.0.1', int(forger.origin.rsplit(':', 1)[1])), timeout=10)
    second.sendall(f'POST /share/offer HTTP/1.1\r\nHost: x\r\nConnection: close\r\nContent-Length: {len(late)}\r\n\r\n'.encode())
    time.sleep(0.5)
    got = forger.post(['item\tcard\tFine.txt\tfile', 'file\tcard\tFine.txt\t10\t1'])
    asked(serve)
    serve.say('take')
    first = forger.taken()
    second.sendall(late)
    said = b''
    while True:
        try:
            more = second.recv(4096)
        except OSError:
            break
        if not more:
            break
        said += more
    second.close()
    ans = forger.answer()
    check(got == 200 and 'put\t0\treceived/Fine.txt' in first and b' 409 ' in said.split(b'\r\n')[0] and ans == first,
          f"it is refused, and what the player took stays what it was: {said.split(chr(13).encode())[0]}, {ans.splitlines()[:1]}, "
          f"{[l for l in ans.splitlines() if l.startswith('put')]}")
    serve.stop()

    print('sums by an index that is none of the offer, and names longer than their room:')
    a, b, serve, env = pair(base, 'forgedsums', [], fill=plain, send=False)
    forger = Forger(env, 'あ' * 9)
    song = f"{zlib.crc32((b / 'Music/Loose Song.mp3').read_bytes()):08x}"
    got = forger.post(['item\tmusic\tLoose Song.mp3\tfile', 'file\tmusic\tLoose Song.mp3\t60000\t1',
                       f'game\t{"あ" * 40}\tNES\tNES\tx.nes', 'file\troms\tNES/x.nes\t10\t1'])
    said = [forger.post_to('/share/sums', f'{i}\t{c}\n') for i, c in
            (('4294967296', song), ('-0', song), ('', song), ('0', ''), ('0', song + '0'), ('0', 'g' * 8))]
    ans = forger.answer()
    check(got == 200 and set(said) == {200} and ans.startswith('checking') and 'want\t0' in ans.splitlines(),
          f'none of them is taken for the sum of the first file: {got}, {said}, {ans.splitlines()}')
    said = forger.post_to('/share/sums', f'0\t{song}\n')
    block = asked(serve) or []
    rows = rows_of(block)
    check(said == 200 and rows.get('Loose Song.mp3', ('',))[0] == 'same', f'and its sum, as a sender gives it, is: {said}, {rows}')
    check('あ' * 31 in rows and any(l.startswith('take\t') and l.endswith('\tfrom\t' + 'あ' * 7) for l in block),
          f"a game's name and a handheld's longer than their room are cut at a whole character: {sorted(rows)}, {block[-1:]}")
    serve.stop()


def liar_cases(base):
    """A receiver that lies: what a sender does with an answer no ZyperOS
    gives"""
    def crc(path):
        return f'{zlib.crc32(path.read_bytes()):08x}'

    # Until its sums came, at most ten seconds; then Not Now, so the send ends
    until_summed = lambda text: lambda liar: text if not liar.sums() and liar.asks < 20 else 'no\n'

    print('a receiver that asks for more sums than it was offered files:')
    a, liar, send, end = lied_to(base, 'liarmany', ['lumen'], until_summed('checking\n' + 'want\t0\n' * 120))
    right = f"0\t{crc(a / 'Roms' / GBA / 'Lumen Drift.gba')}\n"
    check(end == 'end\trefused' and liar.sums() == [right],
          f'one file asked for 120 times is summed and said once, and the sender goes on: {end}, '
          f'{[(len(x), x[:40]) for x in liar.sums()]}')
    send.stop()
    liar.stop()
    for n, (what, want) in enumerate((('past its last file', '1'), ('under its first', '-1'), ('past any offer', '1024'),
                                      ('that comes round to its first in 32 bits', '4294967296'), ('that is no number', 'x'),
                                      ('that is none', ''), ('with more behind it', '0x0'))):
        a, liar, send, end = lied_to(base, f'liarindex{n}', ['lumen'],
                                     lambda liar, w=want: f'checking\nwant\t{w}\n' if liar.asks < 3 else 'no\n')
        check(end == 'end\trefused' and not liar.sums(), f'a file {what} is none of the offer, and gets no sum: {end}, {liar.sums()}')
        send.stop()
        liar.stop()
    a, liar, send, end = lied_to(base, 'liarcut', ['lumen', 'sky'],
                                 lambda liar: ('checking\nwant\t0\nwant\t1', 3) if liar.asks < 3 else 'no\n')
    check(end == 'end\trefused' and not any(l.startswith('1\t') for x in liar.sums() for l in x.splitlines()),
          f'an answer cut in the middle of a line names no file by half a number: {end}, {liar.sums()}')
    send.stop()
    liar.stop()

    print('a receiver whose Take Them is no answer:')
    token, there = 'token\t' + 'a1' * 16 + '\n', f'roms/{GBA}/Lumen Drift.gba'
    row = f'row\t0\tnew\t200000\troms/{GBA}\n'
    a, liar, send, end = lied_to(base, 'liarwell', ['lumen'], lambda liar: f'take\n{token}{row}put\t0\t{there}\n')
    check(end == 'end\tdone' and len(liar.files()) == 1, f'one as a ZyperOS gives it is one: {end}, {liar.files()}')
    send.stop()
    liar.stop()
    for n, (what, text) in enumerate((
            ('a file that comes round to its first in 32 bits', f'{token}{row}put\t4294967296\t{there}\n'),
            ('a file by no number', f'{token}{row}put\tx\t{there}\n'),
            ('a file past its last', f'{token}{row}put\t1\t{there}\n'),
            ('a file with no place', f'{token}{row}put\t0\t\n'),
            ('a place longer than any', f'{token}{row}put\t0\troms/{"a" * 3000}\n'),
            ('a place too long to ask it for', f'{token}{row}put\t0\troms/{"a " * 200}\n'),
            ('a place with a control character', f'{token}{row}put\t0\troms/a\x01b\n'),
            ('a row by no number', f'{token}row\t-1\tnew\t200000\troms\nput\t0\t{there}\n'),
            ('a row of more bytes than it was offered', f'{token}row\t0\tnew\t200001\troms\nput\t0\t{there}\n'),
            ('a row of a size that is no number', f'{token}row\t0\tnew\t-1\troms\nput\t0\t{there}\n'),
            ('a token that is none', f'token\tshort\n{row}put\t0\t{there}\n'),
            ('a line with no end', f'{token}{row}put\t0\t{there}'))):
        a, liar, send, end = lied_to(base, f'liartake{n}', ['lumen'], lambda liar, t=text: 'take\n' + t)
        check(end == 'end\tfailed' and not liar.files(), f'one that names {what} is none, and nothing is sent on it: {end}, {liar.files()}')
        send.stop()
        liar.stop()
    a, liar, send, end = lied_to(base, 'liartakecut', ['lumen', 'sky'],
                                 lambda liar: (f'take\n{token}{row}put\t0\t{there}\n', 40) if liar.asks < 3 else 'no\n')
    check(end == 'end\trefused' and not liar.files(),
          f'one the network cut short is asked for again, never taken for the whole of it: {end}, {liar.files()}')
    send.stop()
    liar.stop()

    print('a receiver whose Cancel Now came just before a file did, the file refused as it begins:')
    big, size = f'roms/{GBA}/Big Harbor.gba', 25_166_601
    over = lambda liar: 'over\n' if liar.files() or liar.asks > 1 else \
        f'take\n{token}row\t0\tnew\t{size}\troms/{GBA}\nput\t0\t{big}\n'
    a, liar, send, end = lied_to(base, 'liarearly', ['big'], over, secs=30, slow=20, early=403)
    time.sleep(0.5)
    sent = [len(body) for method, _, body in liar.asked if method == 'PUT']
    check(end == 'end\tstopped' and len(sent) == 1 and sent[0] < size // 4,
          f'the sender reads the answer at once, sends no more of the file, and hears "over": {end}, {sent} of {size} bytes')
    send.stop()
    liar.stop()

    print('a receiver that holds what no file has:')
    for n, (what, kept) in enumerate((('less than nothing', '{"have":-5,"done":false}'),
                                      ('more than the file', '{"have":200001,"done":false}'),
                                      ('more than any number', '{"have":99999999999999999999,"done":false}'),
                                      ('no number', '{"have":x}'), ('nothing it says', '{}'))):
        a, liar, send, end = lied_to(base, f'liarkept{n}', ['lumen'], lambda liar: f'take\n{token}{row}put\t0\t{there}\n', kept=kept)
        check(end == 'end\tfailed' and not liar.files(), f'{what}: the send ends, and is not said to be in: {end}, {liar.files()}')
        send.stop()
        liar.stop()

    print('a receiver that says what it holds and never takes more, or refuses to say:')
    well = lambda liar: f'take\n{token}{row}put\t0\t{there}\n'
    a, liar, send, end = lied_to(base, 'liarbreaks', ['lumen'], well, pause=3000, breaks=True)
    check(end == 'end\tfailed' and len(liar.files()) >= 2,
          f'with nothing more held each time, the time a send waits runs out: {end}, sent {len(liar.files())} times')
    send.stop()
    liar.stop()
    t0 = time.time()
    a, liar, send, end = lied_to(base, 'liarrefuses', ['lumen'], well, refuses=403)
    check(end == 'end\tfailed' and not liar.files() and any('refused: 403' in l for l in send.err),
          f'a refusal is an answer, not a network that went: {end} after {time.time() - t0:.1f} s')
    send.stop()
    liar.stop()

    print('a receiver of another version, which refuses the list:')
    a, liar, send, end = lied_to(base, 'liarlist', ['lumen'], lambda liar: 'no\n', lists=400)
    why = [l for l in send.all if l.startswith('why\t')]
    check(end == 'end\tfailed' and why == ['why\trefused'] and not liar.asks,
          f'the send ends refused, which is not no answer: {end}, {why}')
    send.stop()
    liar.stop()

    print('a receiver of a name longer than its room, whose answer is no word of it:')
    a, liar, send, end = lied_to(base, 'liarname', ['lumen'], lambda liar: 'maybe\n', called='あ' * 9)
    check('near\t' + 'あ' * 7 + '\t127.0.0.1' in send.all, f"its name is cut at a whole character: {[l for l in send.all if l.startswith('near')]}")
    why = [l for l in send.all if l.startswith('why\t')]
    check(end == 'end\tfailed' and why == ['why\trefused'] and not liar.files(),
          f'and the send ends, nothing sent, by the versions and not by no answer: {end}, {why}')
    send.stop()
    liar.stop()

    print('a receiver whose door is no port:')
    a, liar, send, end = lied_to(base, 'liardoor', ['lumen'], lambda liar: 'no\n', door=lambda p: p + 65536)
    why = [l for l in send.all if l.startswith('why\t')]
    check(end == 'end\tfailed' and why == ['why\tno-answer'] and not liar.asked,
          f'it is not opened at another one, and that is no answer: {end}, {why}, {len(liar.asked)} requests')
    send.stop()
    liar.stop()


def main():
    for tool in (SERVE, SEND, PORTAL):
        if not tool.is_file():
            subprocess.run(['make', '-s', str(tool.relative_to(ROOT))], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory(prefix='zyperos-share-check-') as tmp:
        base = Path(tmp)
        shutil.copytree(ROOT / 'res/web', base / 'web')

        print('found, offered, judged and taken:')
        a, b, serve, send = pair(base, 'one', ['lumen', 'moss', 'sky', 'ember'], ['bios=scph5501.bin:PlayStation'])
        before = tree(b)
        near = send.until(lambda l, b: l and l.startswith('near\t'))
        check(bool(near) and near[-1] == 'near\tBrick 0C11\t127.0.0.1', f'the sender found the other one: {near and near[-1]}')
        block = asked(serve)
        rows = rows_of(block or [])
        check(rows.get('Lumen Drift', ('',))[0] == 'same', f"the same bytes there are Already here: {rows.get('Lumen Drift')}")
        check(rows.get('Sky Tide', ('',))[0] == 'other', f"another copy there stays as it is: {rows.get('Sky Tide')}")
        check(rows.get('Moss Knight', ('',))[0] == 'new' and rows.get('Ember Vale', ('',))[0] == 'new',
              f"the others are new: {rows.get('Moss Knight')}, {rows.get('Ember Vale')}")
        check(rows.get('scph5501.bin', ('',))[0] == 'bios', f"the BIOS file it lacks is offered: {rows.get('scph5501.bin')}")
        take = [l for l in (block or []) if l.startswith('take\t')]
        want = 300_000 + 4_000 + 90_000 + 500_000 + len('FILE "Ember Vale.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n') + 524_288
        check(bool(take) and int(take[0].split('\t')[1]) == want, f'it takes the new games, their art and the BIOS file: {take}')
        serve.say('take')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
        check(end and end[-1] == 'end\tdone', f'the sender says done: {end and end[-1]}')
        mine = {k: (v[1], v[4], v[5]) for k, v in sent_rows(send).items()}
        check(mine.get('Lumen Drift') == ('skipped', 'same', f'roms/{GBA}') and mine.get('Sky Tide') == ('skipped', 'other', f'roms/{GBA}') and
              mine.get('Moss Knight') == ('in', 'new', f'roms/{GBA}') and mine.get('scph5501.bin') == ('in', 'bios', 'bios'),
              f"and its own rows say what the other one decided, Already here and Another copy here too: {mine}")
        landed = serve.until(lambda l, b: l is None and any('stage\tdone' in x for x in b), 10)
        lines = serve.all
        check(any(l.startswith(f'landed\t{GBA}\troms/{GBA}\tMoss Knight.gba') for l in lines) and
              any(l.startswith(f'landed\t{PS1}\troms/{PS1}\tEmber Vale/Ember Vale.cue') for l in lines),
              'each game is said as it lands, for its shelf')
        after = tree(b)
        sent = {f'Roms/{GBA}/Moss Knight.gba', f'Roms/{GBA}/.media/Moss Knight.png', f'Roms/{GBA}/.media/Moss Knight.mp4',
                f'Roms/{PS1}/Ember Vale/Ember Vale.cue', f'Roms/{PS1}/Ember Vale/Ember Vale.bin', 'Bios/scph5501.bin'}
        check(all(after.get(k) == sha(a / k) for k in sent), 'every file it took is there to the byte')
        parts = '.userdata/shared/transfer-parts.txt'
        rest = {k: v for k, v in after.items() if k not in sent and k != parts}
        check(rest == before, f'nothing else changed there, Sky Tide and Lumen Drift as they were: '
                              f'{sorted(set(rest.items()) ^ set(before.items()))}')
        check(not [k for k in after if k.endswith('.part')], 'no .part left')
        serve.stop()
        send.stop()

        print('Not Now:')
        a, b, serve, send = pair(base, 'no', ['moss'])
        before = tree(b)
        asked(serve)
        serve.say('no')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 20)
        check(end and end[-1] == 'end\trefused', f'the sender hears Not Now: {end and end[-1]}')
        parts = '.userdata/shared/transfer-parts.txt'
        check({k: v for k, v in tree(b).items() if k != parts} == before, 'and nothing came')
        serve.stop()
        send.stop()

        print('no room:')
        a, b, serve, send = pair(base, 'room', ['moss', 'ember'], space=100_000_000 + 450_000)
        rows = rows_of(asked(serve) or [])
        check(rows.get('Moss Knight', ('',))[0] == 'new' and rows.get('Ember Vale', ('',))[0] == 'no-room',
              f"what fits goes, in the order sent; the rest has no room: {rows}")
        serve.say('no')
        send.until(lambda l, b: l and l.startswith('end\t'), 20)
        serve.stop()
        send.stop()

        print('nothing it did not take, while files move:')
        a, b, serve, send = pair(base, 'gate', ['big', 'moss'], slow=20)
        asked(serve)
        serve.say('take')
        serve.until(lambda l, b: l is None and any('stage\tmoving' in x for x in b), 20)
        # The share's server: its port from the receiver's log
        port = next((int(l.split('server on port ')[1]) for l in serve.err if 'server on port ' in l), None)
        check(port is not None, f'the share is served: port {port}')
        if port:
            origin = f'http://127.0.0.1:{port}'

            def curl(*args):
                r = subprocess.run(['curl', '-sS', '-o', '/dev/null', '-w', '%{http_code}', *args],
                                   capture_output=True, text=True)
                return r.stdout

            ans = subprocess.run(['curl', '-sS', f'{origin}/share/answer'], capture_output=True, text=True).stdout
            token = next((l.split('\t')[1] for l in ans.splitlines() if l.startswith('token\t')), '')
            jar = base / 'jar'
            check(curl('-c', str(jar), '--data-binary', 'f' * 32, f'{origin}/api/auth') == '401', 'a wrong token is refused')
            check(curl('-c', str(jar), '--data-binary', token, f'{origin}/api/auth') == '200', 'the token signs in')
            q = lambda p, s: urllib.parse.quote(p, safe='') + f'&size={s}&mod=1'
            check(curl('-b', str(jar), '-T', str(a / f'Roms/{GBA}/Sky Tide.gba'),
                       f"{origin}/api/file?p={q(f'roms/{GBA}/Sky Tide.gba', 250_000)}&from=0") == '403',
                  'a file it did not take is refused')
            check(curl('-b', str(jar), '-T', str(a / f'Roms/{GBA}/Sky Tide.gba'),
                       f"{origin}/api/file?p={q(f'roms/{GBA}/Moss Knight.gba', 250_000)}&from=0") == '403',
                  'a file it took, at another size, is refused')
            check(curl('-b', str(jar), f"{origin}/api/list?p=roms") == '403', 'no listing')
            check(curl('-b', str(jar), f"{origin}/api/file?p={urllib.parse.quote(f'roms/{GBA}/Coral Bay.gba', safe='')}") == '403',
                  'no download')
            check(curl('-b', str(jar), '-X', 'POST', f"{origin}/api/delete?p=roms") == '403', 'no delete')
            check(curl(f'{origin}/') in ('401', '403') and curl('-b', str(jar), f'{origin}/') == '403',
                  "no File Transfer page")
            check(curl('-X', 'POST', '--data-binary', 'x', f'{origin}/share/offer') in ('409', '403'),
                  'no second offer on it')
            # A break in the middle of the big file: it goes on from the byte kept
            time.sleep(1.0)
            serve.say('cut')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
        check(end and end[-1] == 'end\tdone', f'after the cut it goes on to the end: {end and end[-1]}')
        check(any('goes on from byte' in l for l in send.err), 'and went on from the byte the other card kept')
        check(sha(b / f'Roms/{GBA}/Big Harbor.gba') == sha(a / f'Roms/{GBA}/Big Harbor.gba'), 'the big file is there to the byte')
        serve.stop()
        send.stop()

        print('Stop After This Game, and Cancel Now:')
        a, b, serve, send = pair(base, 'stop', ['big', 'moss'], slow=20)
        asked(serve)
        serve.say('take')
        serve.until(lambda l, b: l is None and any('stage\tmoving' in x for x in b), 20)
        time.sleep(0.5)
        send.say('stop')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 60)
        check(end and end[-1] == 'end\tstopped', f'the sender stops after this game: {end and end[-1]}')
        check((b / f'Roms/{GBA}/Big Harbor.gba').is_file() and not (b / f'Roms/{GBA}/Moss Knight.gba').exists(),
              'the game on its way came, the next did not')
        serve.stop()
        send.stop()
        a, b, serve, send = pair(base, 'cancel', ['big', 'moss'], slow=20)
        asked(serve)
        serve.say('take')
        serve.until(lambda l, b: l is None and any('stage\tmoving' in x for x in b), 20)
        time.sleep(0.5)
        send.say('cancel')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
        serve.until(lambda l, b: l is None and any('stage\tdone' in x for x in b), 10)
        check(end and end[-1] == 'end\tstopped', f'Cancel Now stops the sender at once: {end and end[-1]}')
        time.sleep(0.3)
        left = [p for p in b.rglob('*') if p.name.endswith('.part') or p.name == 'Big Harbor.gba']
        check(not left, f'and the part there is deleted: {left}')
        serve.stop()
        send.stop()

        print('the Card row changed while a game is Already here, and a percent sign in a name:')
        a, b, serve, send = pair(base, 'again', ['lumen', 'moss', 'orange', 'percent', 'escape', 'twice'])
        rows = rows_of(asked(serve) or [])
        check(rows.get('Lumen Drift', ('',))[0] == 'same', f'judged once: {rows}')
        serve.say('card 1')
        rows = rows_of(asked(serve) or [])
        check(rows.get('Lumen Drift', ('',))[0] == 'same' and rows.get('Moss Knight', ('',))[0] == 'new',
              f'and judged again for the other card, with the sums the sender gave: {rows}')
        serve.say('card 0')
        rows = rows_of(asked(serve) or [])
        check(rows.get('Lumen Drift', ('',))[0] == 'same' and rows.get('Moss Knight', ('',))[0] == 'new',
              f'and again for the first one: no row stays checking: {rows}')
        serve.say('take')
        end = send.until(lambda l, b: l and l.startswith('end\t'), 30)
        names = ['100% Orange Juice + 50%25.gba', '100%.gba', 'a%20b.gba', '50%25.gba']
        there = sorted(q.name for q in (b / 'Roms' / GBA).iterdir() if '%' in q.name)
        check(end and end[-1] == 'end\tdone' and there == sorted(names) and
              all(sha(b / 'Roms' / GBA / n) == sha(a / 'Roms' / GBA / n) for n in names),
              f'games with a percent sign in their names land under exactly those names: {end and end[-1]}, {there}')
        serve.stop()
        send.stop()
        plain_cases(base)
        place_cases(base)
        rules_cases(base)
        half_cases(base)
        long_cases(base)
        peer_cases(base)
        liar_cases(base)
    print('check-share: ' + ('passed' if not fails else f'{fails} failed'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
