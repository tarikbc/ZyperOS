#!/usr/bin/env python3
"""The developer docs, zyperos.com/docs/: the pages docs/nav.txt lists, made
from the Markdown files it names, with python3's standard library alone.

    python3 mk/docs.py --out OUT             the pages into OUT/docs/
    python3 mk/docs.py --check               what `make check-docs` holds

mk/site.sh runs it before the shared header is put in (mk/site_header.py),
so a page here has the site's own header, with its Developers entry as the
current one, and after mk/blog.py, whose sitemap.xml it adds its pages to. A
book that docs/nav.txt calls unannounced is built and opens by its address,
but its pages ask search engines not to list them (noindex) and stay out of
the sitemap: pages for something no release has yet.

Each page is text too, at its address with .md at its end: the file, or the
part of it, with whole addresses for its links. The site's llms.txt gets a
line for every announced page, from docs/nav.txt and the page's own title and
lead, so a page is never missing there.

Each page is built in every language of the site too, /<language>/docs/...,
from the tables of site/i18n/docs/ (mk/site_docs_i18n.py): a text with a
translation is put in its place, and one with none shows in English.

One text, one place. A page is a Markdown file of the repository, the same
file GitHub shows: its first heading is its title and its first paragraph
its lead. docs/nav.txt has the books, the order and each page's kind; a
page's facts row is there too, so a Markdown file carries nothing GitHub
would show as clutter. A link between pages is written as a link between
the files, and becomes the page's address here.

A long file can be several pages. docs/nav.txt names it once for each, with
the headings a page begins at (`from`), and the file stays whole: a link to a
part of it leads to the page that has the part, and a heading no page names
stays on the page of the heading before it. A page that begins at one heading
is that part: the heading's text becomes the page's, its first paragraph the
lead, and the headings under it move up one level.

What Markdown is read: headings, paragraphs, lists (an item can have
paragraphs and a list of its own), tables, fenced code with a language and an
optional title="...", commands written four spaces in, pictures (two with no
empty line between them stand side by side, one over the other on a phone), notes
(a quote that starts with [!NOTE], [!IMPORTANT] or [!WARNING], as GitHub
has them), and HTML as it is. A button's name in bold (**A**, **MENU**) is
drawn as the launcher draws a key. Three comments mean something here and
nothing on GitHub: <!-- time: About 2 minutes --> under a numbered heading,
<!-- wide --> where a numbered part's long code begins, and
<!-- checks-table -->, <!-- tokens-table -->, <!-- facts-table --> and the three of
mk/docs_events.py (<!-- events-table -->, <!-- text-roles-table -->, <!-- environment-table -->) where a
table that is made from the code goes.

The look is site/docs.css. Its colors are the site's, value for value:
--check fails when a token there is not site/blog.css's, or, for the three
blog.css does not have, not design/tools/designdef.py's.
"""
import argparse
import contextlib
import datetime
import hashlib
import html
import json
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import textwrap
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'mk'))
import site_share  # noqa: E402 (which share picture each page has)
import site_docs_i18n as i18n  # noqa: E402 (beside this file; each page in each language)
SITE = 'https://zyperos.com'
SOURCE = 'https://github.com/tarikbc/ZyperOS/blob/main/'
NAV = ROOT / 'docs/nav.txt'
esc = html.escape
NBHY = '\u2011'    # a hyphen a line does not break at: "power-on" stays whole in a title

KINDS = {'tutorial': 'Tutorial', 'guide': 'Guide', 'reference': 'Reference', 'system': 'How it works', 'home': 'Docs'}
ROUND = {'A', 'B', 'X', 'Y'}
PILL = {'L1', 'R1', 'L2', 'R2', 'L3', 'R3', 'MENU', 'START', 'SELECT', 'POWER', 'FN', 'HOME'}


# Presentation only. The Markdown reader ignores widgets. The rich layout
# mounts the named views; prose and commands stay in the page's own file.
WIDGETS = {'lantern-run', 'example-gallery', 'device-links', 'design-link', 'multiplayer-modes'}

REF = None          # the app SDK's reference (mk/docs_sdk.py), where docs/nav.txt has an `sdk` line
MADE = {}           # the reference's pages: the page's file in this program, and what it is made of
SWITCHES = {}       # docs/nav.txt's `switch` names: True where the site has that part
EVERY = False       # with it each part is there, whatever its switch says (every_part)
CLOSED = set()      # docs/nav.txt's `closed` addresses: nothing on the site links to one
OUTSIDE = set()     # docs/nav.txt's `outside` names: files of another repository that a page names


class Fault(Exception):
    """Something a page's writer has to see: the build stops on it."""


# ------------------------------------------------------------------- the list

def is_shown(name):
    if name not in SWITCHES:
        raise Fault(f'docs/nav.txt has no line "switch {name} shown" or "switch {name} hidden"')
    return EVERY or SWITCHES[name]


def shown_text(file, text):
    """A page's file as the site has it: without what is between
    <!-- if NAME --> and <!-- end --> while that switch is hidden, or with the
    text of its <!-- else ... --> comment there"""
    def part(m):
        name, body, other = m.groups()
        return body if is_shown(name) else other or ''
    text = re.sub(r'^<!-- if (\w+) -->\n(.*?)(?:^<!-- else\n(.*?)^-->\n)?^<!-- end -->\n', part, text, flags=re.S | re.M)
    if re.search(r'^<!-- (?:if \w+ -->|else$|end -->)', text, re.M):
        raise Fault(f'{file}: an <!-- if --> with no <!-- end -->, or an <!-- else or <!-- end --> with no <!-- if -->')
    return text


@contextlib.contextmanager
def every_part():
    """The docs with each part there, as they are once every switch is shown"""
    global EVERY
    was, EVERY = EVERY, True
    try:
        yield
    finally:
        EVERY = was


def read_nav():
    """docs/nav.txt as books of groups of pages. A page is a dict: slug, kind,
    file (a path in the repository), facts, its book's id, and its key: the
    file, or for a file of several pages the file and the slug. title, lead and
    from are there when docs/nav.txt says them."""
    books, book, group, page = [], None, None, None
    home = None
    out = {'book': False, 'group': False}    # inside a book, a group that is hidden
    OUTSIDE.clear()
    CLOSED.clear()
    SWITCHES.clear()
    for n, raw in enumerate(NAV.read_text(encoding='utf-8').split('\n'), 1):
        line = raw.split('#', 1)[0].strip() if raw.lstrip().startswith('#') else raw.strip()
        if not line:
            continue
        try:
            word, *rest = shlex.split(line)
        except ValueError as e:
            raise Fault(f'docs/nav.txt:{n}: {e}')
        if word in out:
            out['group'] = False
            if word == 'book':
                out['book'] = False
            if rest[-2:-1] == ['if']:
                out[word] = not is_shown(rest[-1])
                rest = rest[:-2]
        if word == 'switch' and len(rest) == 2 and rest[1] in ('hidden', 'shown') and rest[0] not in SWITCHES:
            SWITCHES[rest[0]] = rest[1] == 'shown'
        elif (out['book'] or out['group']) and word not in ('home', 'outside', 'closed'):
            if word not in ('book', 'group', 'page', 'title', 'lead', 'from', 'sdk', 'fact', 'widget'):
                raise Fault(f'docs/nav.txt:{n}: not a line of this file: {line}')
        elif word == 'home' and len(rest) == 1:
            home = {'slug': '', 'kind': 'home', 'file': rest[0], 'facts': [], 'book': None}
            page = home
        elif word == 'book' and (len(rest) == 3 or rest[3:] == ['unannounced']):
            book = {'id': rest[0], 'tab': rest[1], 'title': rest[2], 'groups': [], 'announced': len(rest) == 3}
            books.append(book)
        elif word == 'group' and len(rest) == 1 and book:
            group = (rest[0], [])
            book['groups'].append(group)
        elif word == 'page' and len(rest) == 3 and group:
            if rest[1] not in KINDS:
                raise Fault(f'docs/nav.txt:{n}: "{rest[1]}" is no kind of page: ' + ', '.join(k for k in KINDS if k != 'home'))
            page = {'slug': rest[0], 'kind': rest[1], 'file': rest[2], 'facts': [], 'book': book['id'], 'from': []}
            group[1].append(page)
        elif word in ('title', 'lead') and len(rest) == 1 and page is not None and page is not home and word not in page:
            page[word] = rest[0]
        elif word == 'from' and len(rest) == 1 and page is not None and page is not home:
            page['from'].append(rest[0])
        elif word == 'sdk' and len(rest) == 1 and group:
            group[1].append({'sdk': rest[0], 'book': book['id']})
        elif word == 'outside' and rest:
            OUTSIDE.update(rest)
        elif word == 'closed' and rest:
            CLOSED.update(rest)
        elif word == 'widget' and page is not None and len(rest) == 1:
            widget = rest[0]
            selected = page.setdefault('widgets', [])
            if widget not in WIDGETS or widget in selected:
                raise Fault(f'docs/nav.txt:{n}: unknown or repeated widget {widget}')
            selected.append(widget)
        elif word == 'fact' and page is not None and '=' in line:
            key, _, value = line[len('fact'):].partition('=')
            page['facts'].append((key.strip(), value.strip()))
        else:
            raise Fault(f'docs/nav.txt:{n}: not a line of this file: {line}')
    if not home:
        raise Fault('docs/nav.txt: no "home FILE" line')
    reference(books)
    entries = [home] + pages_of(books)
    files = [e['file'] for e in entries]
    for e in entries:
        e['key'] = e['file'] if files.count(e['file']) == 1 else f'{e["file"]} ({e["slug"]})'
    return home, books


def reference(books):
    """Each `sdk` line of docs/nav.txt as the pages the header gives
    (mk/docs_sdk.py), in the line's place"""
    global REF
    REF = None
    MADE.clear()
    for b in books:
        for _, pages in b['groups']:
            for k, e in enumerate(list(pages)):
                if 'sdk' not in e:
                    continue
                sys.path.insert(0, str(ROOT / 'mk'))
                import docs_sdk
                header = ROOT / e['sdk']
                if not header.is_file():
                    raise Fault(f'docs/nav.txt names {e["sdk"]}, and there is no such file')
                try:
                    REF = docs_sdk.Reference(header, ROOT / 'sdk/abi', ROOT / 'sdk/examples', f'/docs/{b["id"]}/', SOURCE + e['sdk'])
                    ref_pages = list(REF.pages())
                except ValueError as err:
                    raise Fault(str(err))
                at = pages.index(e)
                pages[at:at + 1] = [{'slug': p['slug'], 'kind': 'reference', 'file': f'{e["sdk"]}#{p["slug"]}', 'facts': p['facts'], 'book': b['id']}
                                    for p in ref_pages]
                MADE.update({f'{e["sdk"]}#{p["slug"]}': (p, e['sdk']) for p in ref_pages})


def pages_of(books):
    return [p for b in books for _, pages in b['groups'] for p in pages]


def address(page):
    """A page's address on the site, with its last slash."""
    if page['kind'] == 'home':
        return '/docs/'
    return f'/docs/{page["book"]}/{page["slug"]}/'


def text_copy(page):
    """The address of a page's own text: the page's address with .md at its
    end, /docs.md for the first page. build() writes the file there, and a
    page's links to it are made from this too."""
    return address(page).rstrip('/') + '.md'


# --------------------------------------------------------------- highlighting

C_WORDS = set('''if else while for return switch case break default const static struct enum typedef sizeof void int
char float bool unsigned size_t true false NULL long continue do define include'''.split())


def hl_c(src):
    out, i = [], 0
    token = re.compile(r'''(/\*.*?\*/|//[^\n]*)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(\#\s*\w+)|(\b\d[\w.]*\b)|(\b[A-Za-z_]\w*\b)''', re.S)
    for m in token.finditer(src):
        out.append(esc(src[i:m.start()]))
        i = m.end()
        text = esc(m.group(0))
        if m.group(1):
            out.append(f'<span class="t-com">{text}</span>')
        elif m.group(2):
            out.append(f'<span class="t-str">{text}</span>')
        elif m.group(3) or (m.group(5) and m.group(5) in C_WORDS):
            out.append(f'<span class="t-key">{text}</span>')
        elif m.group(4):
            out.append(f'<span class="t-num">{text}</span>')
        else:
            out.append(text)
    out.append(esc(src[i:]))
    return ''.join(out)


def hl_sh(src):
    lines, goes_on = [], False
    for line in src.split('\n'):
        m = re.match(r'^(.*?)(\s+#\s.*|^#.*)$', line)
        body, com = (m.group(1), m.group(2)) if m else (line, '')
        first = not goes_on
        goes_on = body.rstrip().endswith('\\')
        body = esc(body, quote=False)
        body = re.sub(r'("[^"]*")', r'<span class="t-str">\1</span>', body)
        body = re.sub(r'(?<![\w-])(--?[a-z][\w-]*)', r'<span class="t-num">\1</span>', body)
        if first:
            body = re.sub(r'^(\s*)([\w./-]+)', r'\1<span class="t-key">\2</span>', body, count=1)
        lines.append(body + (f'<span class="t-com">{esc(com)}</span>' if com else ''))
    return '\n'.join(lines)


def hl_keys(src):
    """A file of `key value` or `key=value` lines: the key marked."""
    lines = []
    for line in src.split('\n'):
        m = re.match(r'^([\w.-]+)([ =].*)?$', line)
        lines.append(f'<span class="t-key">{esc(m.group(1))}</span>{esc(m.group(2) or "")}' if m else esc(line))
    return '\n'.join(lines)


def code_block(lang, title, src):
    src = src.rstrip('\n')
    body = {'c': REF.hl if REF else hl_c, 'sh': hl_sh, 'keys': hl_keys}.get(lang, esc)(src)
    if lang == 'out':
        return (f'<div class="code out"><div class="code-head"><span>{esc(title or "It prints")}</span></div>'
                f'<pre><code>{body}</code></pre></div>')
    label = title or {'sh': 'Terminal', 'c': 'C'}.get(lang, '')
    kind = 'term' if lang == 'sh' else 'file'
    head = (f'<div class="code-head"><span>{esc(label)}</span><button type="button" class="copy" data-copy>Copy</button></div>'
            if label else '')
    return f'<div class="code {kind}">{head}<pre><code>{body}</code></pre></div>'


# ------------------------------------------------------------------- Markdown

def slug(text):
    """A heading's anchor, made as GitHub makes it, so a link to a part of a
    file leads to the same part here: letters, digits, hyphens and
    underscores stay, a space is a hyphen, the rest goes."""
    text = html.unescape(re.sub(r'<[^>]+>', '', text)).lower()
    return re.sub(r'[^\w\- ]', '', text).replace(' ', '-')


def headings(text):
    """A Markdown text's headings, those in fenced code left out: (where its
    line begins, where it ends, its level, its words)"""
    out, at, fenced = [], 0, False
    for line in text.splitlines(keepends=True):
        if line.startswith('```'):
            fenced = not fenced
        m = None if fenced else re.match(r'^(#{2,4}) (.+)$', line.rstrip('\n'))
        if m:
            out.append((at, at + len(line), len(m.group(1)), m.group(2).strip()))
        at += len(line)
    return out


def anchor(heading):
    return slug(re.sub(r'[`*]', '', heading))


def split(file, entries):
    """A file of several pages, cut at the headings docs/nav.txt says each
    begins at. Each entry gets its `text`, a Markdown page of its own, and its
    `top`, the anchor of the one heading that became the page. Returns
    {anchor: the entry whose page has it}."""
    path = ROOT / file
    if not path.is_file():
        raise Fault(f'docs/nav.txt names {file}, and there is no such file')
    source = shown_text(file, path.read_text(encoding='utf-8'))
    m = re.match(r'# (.+)\n', source)
    if not m:
        raise Fault(f'{file}: its first line is not its title ("# Title")')
    parts = [h for h in headings(source) if h[2] == 2]
    names = [h[3] for h in parts]
    begins = {}
    for e in entries:
        for name in e['from']:
            if names.count(name) != 1:
                raise Fault(f'docs/nav.txt: {file} has no one heading "{name}" for the page {e["slug"]} to begin at')
            if name in begins:
                raise Fault(f'docs/nav.txt: two pages begin at "{name}" of {file}')
            begins[name] = e
    whole = [e for e in entries if not e['from'] or e is entries[0]]
    if len(whole) != 1:
        raise Fault(f'docs/nav.txt: {file} is several pages, so each after the first says where it begins (from "Heading")')
    here, cuts = entries[0], [(entries[0], None, source[m.end():parts[0][0]] if parts else source[m.end():])]
    for k, (at, _, _, name) in enumerate(parts):
        here = begins.get(name, here)
        cuts.append((here, name, source[at:parts[k + 1][0] if k + 1 < len(parts) else len(source)]))
    held = {}
    for e in entries:
        mine = [(name, text) for owner, name, text in cuts if owner is e]
        for _, text in mine:
            for h in headings(text):
                held[anchor(h[3])] = e
        first = e is entries[0]
        title = e.get('title') or (m.group(1).strip() if first else None)
        if not title:
            raise Fault(f'docs/nav.txt: the page {e["slug"]} of {file} has no title')
        if not first and len(e['from']) == 1:
            # the part is the page: its heading goes, the ones under it go up
            name, text = mine[0]
            e['top'] = anchor(name)
            for at, _, level, _ in reversed(headings(text)):
                text = text[:at] + text[at + 1:] if level > 2 else text
            mine[0] = (name, text.split('\n', 1)[1])
        body = ''.join(text for _, text in mine).strip('\n')
        e['text'] = f'# {title}\n\n' + (e['lead'] + '\n\n' if 'lead' in e else '') + body + '\n'
    return held


class Page:
    """One Markdown file as a page, or a part of one: its title, its lead, its body as HTML,
    its h2 headings, and what it links to and names (for --check)."""

    def __init__(self, entry, by_file, parts):
        self.entry = entry
        self.file = entry['file']
        self.by_file, self.parts = by_file, parts
        self.top = entry.get('top')
        self.links, self.named = [], []
        path = ROOT / self.file
        if not path.is_file():
            raise Fault(f'docs/nav.txt names {self.file}, and there is no such file')
        self.source = entry.get('text') or shown_text(self.file, path.read_text(encoding='utf-8'))
        text = re.sub(r'\A(\s*<!--.*?-->\s*)+', '', self.source, flags=re.S)
        m = re.match(r'# (.+)\n', text)
        if not m:
            raise Fault(f'{self.file}: its first line is not its title ("# Title")')
        self.title = m.group(1).strip()
        rest = text[m.end():].lstrip('\n')
        first, _, more = rest.partition('\n\n')
        if 'lead' in entry and 'text' not in entry:
            self.lead_md = entry['lead']
        elif entry['kind'] != 'home' and not first.startswith(('#', '|', '```', '<', '-', '>')):
            self.lead_md, rest = ' '.join(first.split('\n')), more
        else:
            self.lead_md = ''
        self.toc = []
        self.lead = self.inline(self.lead_md)
        if self.file == 'docs/index.md':
            import site_docs_home
            try:
                self.body = site_docs_home.render(self, rest)
            except ValueError as err:
                raise Fault(f'{self.file}: {err}') from err
        else:
            self.body = self.blocks(rest)

    # a link as written between files, as the site has it
    def href(self, target):
        if re.match(r'(https?:|mailto:|/)', target) or target.startswith('#') and self.file not in self.parts:
            return target
        path, _, frag = target.partition('#')
        path = path or Path(self.file).name
        here = (ROOT / self.file).parent
        full = (here / path).resolve()
        try:
            rel = full.relative_to(ROOT).as_posix()
        except ValueError:
            raise Fault(f'{self.file}: the link {target} leaves the repository')
        self.links.append((rel, frag))
        if rel in self.by_file:
            return address(self.parts.get(rel, {}).get(frag, self.by_file[rel])) + (f'#{frag}' if frag else '')
        return SOURCE + rel + (f'#{frag}' if frag else '')

    def text(self):
        """The page's own text, for its .md address: the file's, with whole
        addresses for links. A link between files leads nowhere from there,
        and a link to a page leads to that page's text."""
        def whole(target):
            got = self.href(target)
            if got.startswith('/docs/'):
                page, mark, frag = got.partition('#')
                got = page.rstrip('/') + '.md' + mark + frag
            return SITE + got if got.startswith('/') else got

        def link(m):
            if m.group(1):
                return f'{m.group(1)}({whole(m.group(2))})'
            if m.group(3):
                return m.group(3) + esc(whole(html.unescape(m.group(4)))) + '"'
            return m.group(0)
        return re.sub(r'^```.*?^```|(\[(?:[^\]`]|`[^`]*`)+\])\(([^)\s]+)\)|`[^`]+`|(<a [^>]*?href=")([^"]+)"', link, self.source, flags=re.S | re.M)

    def inline(self, text):
        held = []

        def link(m):
            held.append(f'<a href="{esc(self.href(m.group(2)))}">{self.inline(m.group(1))}</a>')
            return f'\x00{len(held) - 1}\x00'
        text = re.sub(r'\[((?:[^\]`]|`[^`]*`)+)\]\(([^)\s]+)\)', link, text)

        # code is held as a link is, so that bold words around it are found
        # in the whole line (a line cut at its code had no bold across it)
        def code(m):
            self.named.append(m.group(1))
            keep = ' class="nb"' if len(m.group(0)) <= 30 else ''
            word = m.group(1)
            code = f'<code{keep}>{esc(word)}</code>'
            held.append(f'<a class="codelink" href="{REF.api[word]}">{code}</a>' if REF and word in REF.api else code)
            return f'\x00{len(held) - 1}\x00'
        text = re.sub(r'`([^`]+)`', code, text)
        s = esc(text, quote=False)
        s = re.sub(r'&lt;(/?kbd)&gt;', r'<\1>', s)

        def bold(m):
            word = m.group(1)
            if word in ROUND:
                return f'<kbd class="key round">{word}</kbd>'
            if word in PILL:
                return f'<kbd class="key">{word}</kbd>'
            return f'<strong>{word}</strong>'
        s = re.sub(r'\*\*([^*]+)\*\*', bold, s)
        s = re.sub(r'(?<![\w*])\*([^*\s][^*]*)\*(?!\w)', r'<em>\1</em>', s)
        return re.sub(r'\x00(\d+)\x00', lambda m: held[int(m.group(1))], s)

    def item(self, lines):
        """A list item: its words, and after them what else it has, a list or
        more paragraphs"""
        cut = next((k for k, x in enumerate(lines) if k and (not x or re.match(r'\s+([-*]|\d+\.) ', x))), len(lines))
        words = self.inline(' '.join(x.strip() for x in lines[:cut]))
        rest = textwrap.dedent('\n'.join(lines[cut:])).strip('\n')
        # in a paragraph beside other blocks: one text to a translator, not
        # the loose runs between its codes
        return f'<p>{words}</p>\n{self.blocks(rest)}' if rest else words

    def blocks(self, src):
        lines = src.split('\n')
        out, para, i = [], [], 0

        def flush():
            if para:
                out.append('<p>' + self.inline(' '.join(para)) + '</p>')
                para.clear()

        while i < len(lines):
            line = lines[i]
            m = re.match(r'^<!-- (time|wide|checks-table|tokens-table|facts-table|events-table|text-roles-table|environment-table)(?:: (.+?))? -->$', line.strip())
            if m:
                flush()
                if m.group(1) == 'time':
                    out.append(f'<p class="step-time">{esc(m.group(2) or "")}</p>')
                elif m.group(1) == 'wide':
                    out.append('<!--wide-->')
                elif m.group(1) == 'tokens-table':
                    out.append(tokens_table(self))
                elif m.group(1) == 'facts-table':
                    out.append(facts_table(self))
                elif m.group(1) in EVENTS_TABLES:
                    out.append(events_table(self, m.group(1)))
                else:
                    out.append(checks_table(self))
                i += 1
                continue
            m = re.match(r'^```(\w*)\s*(?:title="([^"]*)")?\s*$', line)
            if m:
                flush()
                j = i + 1
                while j < len(lines) and not lines[j].startswith('```'):
                    j += 1
                if j == len(lines):
                    raise Fault(f'{self.file}: a code block that begins and never ends')
                out.append(code_block(m.group(1), m.group(2), '\n'.join(lines[i + 1:j])))
                i = j + 1
                continue
            m = re.match(r'^(#{2,4}) (.+)$', line)
            if m:
                flush()
                level, text = len(m.group(1)), m.group(2).strip()
                step = re.match(r'^(\d+)\. (.+)$', text) if level == 2 and self.entry['kind'] == 'tutorial' else None
                body = self.inline(step.group(2) if step else text)
                ident = slug(re.sub(r'[`*]', '', text))
                if level == 2:
                    self.toc.append((ident, re.sub(r'<[^>]+>', '', body)))
                if step:
                    out.append(f'<h2 id="{ident}" class="step-head" data-step="{step.group(1)}">{body}</h2>')
                else:
                    out.append(f'<h{level} id="{ident}">{body}</h{level}>')
                i += 1
                continue
            if line.startswith('>'):
                flush()
                block = []
                while i < len(lines) and lines[i].startswith('>'):
                    block.append(lines[i][1:].strip())
                    i += 1
                kind = 'note'
                m = re.match(r'^\[!(NOTE|IMPORTANT|WARNING|TIP|CAUTION)\]$', block[0])
                if m:
                    kind, block = m.group(1).lower(), block[1:]
                out.append(f'<div class="note {kind}">' + self.inline(' '.join(block)) + '</div>')
                continue
            if line.startswith('|') and i + 1 < len(lines) and re.match(r'^\|[\s:|-]+\|\s*$', lines[i + 1]):
                flush()
                head = [c.strip() for c in line.strip().strip('|').split('|')]
                rows = []
                i += 2
                while i < len(lines) and lines[i].startswith('|'):
                    rows.append([c.strip().replace('\\|', '|') for c in re.split(r'(?<!\\)\|', lines[i].strip().strip('|'))])
                    i += 1
                # a table with no head (every cell of it empty) gets no head row: an empty strip
                top = '<thead><tr>' + ''.join(f'<th>{self.inline(c)}</th>' for c in head) + '</tr></thead>' if any(head) else ''
                t = [f'<div class="table-wrap"><table>{top}<tbody>']
                for row in rows:
                    t.append('<tr>' + ''.join((f'<th scope="row">{self.inline(c)}</th>' if k == 0 else f'<td>{self.inline(c)}</td>')
                                              for k, c in enumerate(row)) + '</tr>')
                out.append(''.join(t) + '</tbody></table></div>')
                continue
            m = re.match(r'^([-*]|\d+\.) (.+)$', line)
            if m:
                flush()
                ordered = m.group(1)[0].isdigit()
                items = []
                while i < len(lines):
                    m = re.match(r'^([-*]|\d+\.) (.+)$', lines[i])
                    if m:
                        items.append([m.group(2)])
                    elif lines[i].startswith('  ') and lines[i].strip() and items:
                        items[-1].append(lines[i])
                    elif not lines[i].strip() and i + 1 < len(lines) and re.match(r'  +\S', lines[i + 1]):
                        items[-1].append('')
                    else:
                        break
                    i += 1
                tag = 'ol' if ordered else 'ul'
                out.append(f'<{tag}>' + ''.join('<li>' + self.item(it) + '</li>' for it in items) + f'</{tag}>')
                continue
            if line.startswith('    ') and not para:
                j = i
                while j < len(lines) and (lines[j].startswith('    ') or not lines[j].strip()):
                    j += 1
                out.append(code_block('sh', None, '\n'.join(x[4:] for x in lines[i:j]).rstrip('\n')))
                i = j
                continue
            if PICTURE.match(line):
                flush()
                figures = []
                while i < len(lines) and (m := PICTURE.match(lines[i].rstrip())):
                    alt, src_, cap = m.groups()
                    rel = ((ROOT / self.file).parent / src_).resolve().relative_to(ROOT).as_posix()
                    self.links.append((rel, ''))
                    fig = f'<figure class="screen"><img src="/docs/img/{esc(picture_name(rel))}" alt="{esc(alt)}" loading="lazy">'
                    self.pictures = getattr(self, 'pictures', []) + [rel]
                    figures.append(fig + (f'<figcaption>{self.inline(cap)}</figcaption>' if cap else '') + '</figure>')
                    i += 1
                out.append('<div class="pair">' + ''.join(figures) + '</div>' if len(figures) == 2 else '\n'.join(figures))
                continue
            if line.startswith('<') and not line.startswith('<!--') and not para:
                flush()
                block = []
                while i < len(lines) and lines[i].strip():
                    block.append(lines[i])
                    i += 1
                out.append(re.sub(r'href="([^"]+)"', lambda m: 'href="%s"' % esc(self.href(html.unescape(m.group(1)))),
                                  '\n'.join(block)))
                continue
            if line.startswith('<!--'):
                while i < len(lines) and '-->' not in lines[i]:
                    i += 1
                i += 1
                continue
            if not line.strip():
                flush()
            else:
                para.append(line.strip())
            i += 1
        flush()
        body = '\n'.join(out)
        return wrap_steps(body) if self.entry['kind'] == 'tutorial' else body


class Made:
    """A page that no file is: a part of the app SDK's reference, as
    mk/docs_sdk.py made it from the header."""

    def __init__(self, entry, part, header):
        self.entry, self.file, self.made_from = entry, entry['file'], header
        self.title, self.lead, self.body, self.toc = part['title'], part['lead'], part['body'], part['toc']
        self.source, self.checks = part['md'], part['rows']
        self.links, self.named, self.top = [], [], None

    def text(self):
        return self.source

    def inline(self, text):
        return re.sub(r'`([^`]+)`', r'<code>\1</code>', esc(text, quote=False))


# A picture alone on its line: its words, its file and its caption
PICTURE = re.compile(r'^!\[([^\]]*)\]\((\S+)(?: "([^"]*)")?\)$')


def picture_name(rel):
    """A picture's name under /docs/img/: its path in the repository with
    its folders in the name, so two files named 1.png stay two."""
    return re.sub(r'[^A-Za-z0-9.]+', '-', rel)


EVENTS_TABLES = {'events-table': ('Event', 'What happened'),
                 'text-roles-table': ('Role', 'Its size in units, and what it is for'),
                 'environment-table': ('Name', 'What it says, and what not set means')}


def events_table(page, which):
    """One of the three tables of "Events and settings", made from the app
    SDK's header and the SDK's README (mk/docs_events.py): the events zy_poll
    gives, the roles text is written in, the names the library reads from the
    environment. The words are the header's own, so they read the same in
    every language, as the table of checks does."""
    import docs_events
    header = (ROOT / 'sdk/include/zyper/zyper.h').read_text(encoding='utf-8')
    try:
        if which == 'events-table':
            rows = [r for r in docs_events.enum_rows(header, 'zy_event_type') if r[0] != 'ZY_EV_NONE']
        elif which == 'text-roles-table':
            rows = docs_events.enum_rows(header, 'zy_text_role')
        else:
            rows = docs_events.environment_rows(header, (ROOT / 'sdk/README.md').read_text(encoding='utf-8'))
    except docs_events.Fault as e:
        raise Fault(f'{page.file}: its {which}: {e}')
    for name, words in rows:
        if not words:
            raise Fault(f'{page.file}: its {which}: {name} has no words in zyper.h')
    a, b = EVENTS_TABLES[which]
    return (f'<div class="table-wrap"><table><thead><tr><th>{a}</th><th>{b}</th></tr></thead><tbody translate="no">'
            + ''.join(f'<tr><th scope="row"><code>{esc(name)}</code></th><td>{page.inline(words)}</td></tr>' for name, words in rows)
            + '</tbody></table></div>')


def tokens_table(page):
    """sdk/include/zyper/tokens.h (design/tools/designdef.py writes it) as
    tables: a part for each `---- Name ----` comment, a row for each
    constant, with the comment over a group of constants as the group's
    note."""
    text = (ROOT / 'sdk/include/zyper/tokens.h').read_text(encoding='utf-8')
    out, rows, note = [], [], ''

    def flush():
        if rows:
            out.append('<div class="table-wrap tokens"><table><thead><tr><th>Name</th><th>Value</th><th></th></tr></thead><tbody>'
                       + ''.join(rows) + '</tbody></table></div>')
            rows.clear()

    for m in re.finditer(r'/\*(.*?)\*/|^#define (ZY_\w+)\s+(\S+)', text, re.S | re.M):
        if m.group(2):
            value = m.group(3)
            swatch = (f'<span class="swatch" style="background:#{value[2:]}"></span>' if re.fullmatch(r'0x[0-9a-fA-F]{6}', value) else '')
            rows.append(f'<tr id="{m.group(2)}"><th scope="row"><code>{m.group(2)}</code></th><td>{swatch}<code>{esc(value)}</code></td><td>{esc(note)}</td></tr>')
            note = ''
            continue
        words = re.sub(r'\n \* ?', '\n', m.group(1)).strip()
        head = re.match(r'---- (.+?) ----\s*(.*)', words, re.S)
        if head:
            flush()
            ident = slug(head.group(1))
            page.toc.append((ident, head.group(1)))
            out.append(f'<h2 id="{ident}">{esc(head.group(1))}</h2>')
            for para in re.split(r'\n\s*\n', head.group(2)):
                if para.strip():
                    out.append('<p>' + page.inline(' '.join(para.split())) + '</p>')
            note = ''
        elif 'SPDX' not in words and 'zyper/tokens.h' not in words:
            note = ' '.join(words.split())
    flush()
    return '\n'.join(out)


def facts_table(page):
    """sdk/facts/*.txt (tools/sdkfacts.c writes them from each handheld's
    profile) as one table: what an app is told of each handheld."""
    rows = []
    for f in sorted((ROOT / 'sdk/facts').glob('*.txt')):
        d, sticks = {}, []
        for line in f.read_text(encoding='utf-8').split('\n'):
            word, _, rest = line.partition(' ')
            if word == 'stick':
                sticks.append(rest.split()[0])
            elif word in ('id', 'name', 'screen', 'units', 'aspect', 'screen-mm', 'rumble', 'lights'):
                d[word] = rest
        if 'id' not in d:
            raise Fault(f'sdk/facts/{f.name}: no id line')
        w, h = d.get('screen', '? ?').split()
        mm = ' x '.join(d['screen-mm'].split()) + ' mm' if 'screen-mm' in d else ''
        rows.append(f'<tr id="{d["id"]}"><th scope="row">{esc(d.get("name", d["id"]))}</th><td><code>{d["id"]}</code></td>'
                    f'<td>{w} x {h}</td><td>{":".join(d.get("aspect", "").split())}</td><td>{mm}</td>'
                    f'<td>{", ".join(sticks) or "none"}</td><td>{esc(d.get("rumble", ""))}</td><td>{"yes" if d.get("lights", "none") != "none" else "no"}</td></tr>')
    if not rows:
        raise Fault('sdk/facts has no handheld')
    return ('<div class="table-wrap wide"><table><thead><tr><th>Handheld</th><th><code>--as</code></th><th>Screen</th><th>Shape</th><th>Lit area</th>'
            '<th>Sticks</th><th>Motor</th><th>LEDs</th></tr></thead><tbody>' + ''.join(rows) + '</tbody></table></div>')


def wrap_steps(body):
    """A tutorial's numbered parts, each a section. A part's picture stands
    beside its first words on a wide screen; what comes after <!-- wide -->
    (long code) takes the whole width."""
    cut = re.split(r'(?=<h2 id="[^"]+" class="step-head")', body)
    out = [cut[0]]
    for part in cut[1:]:
        fig = ''
        m = re.search(r'<figure class="screen">.*?</figure>', part, re.S)
        if m:
            fig, part = m.group(0), part[:m.start()] + part[m.end():]
        top, _, rest = part.partition('<!--wide-->')
        out.append(f'<section class="{"step" if fig else "step no-screen"}">\n<div class="step-top"><div class="step-words">\n{top}\n</div>{fig}</div>\n'
                   + (f'<div class="step-rest">\n{rest}\n</div>\n' if rest.strip() else '') + '</section>')
    return '\n'.join(out)


def checks_table(page):
    """docs/building.md's table of the checks (tools/building-doc.py writes it
    from mk/checks/*.mk), as this page's own table: nothing is copied into a
    second file."""
    text = (ROOT / 'docs/building.md').read_text(encoding='utf-8')
    m = re.search(r'<!-- The checks:.*?-->\n(.*?)<!-- The end of the checks -->', text, re.S)
    if not m:
        raise Fault('docs/building.md: the table of the checks has lost its two marks')
    rows = []
    for line in m.group(1).split('\n'):
        cells = [c.strip() for c in re.split(r'(?<!\\)\|', line.strip().strip('|'))]
        if len(cells) >= 2 and cells[0].startswith('`'):
            rows.append((cells[0].strip('`'), ' '.join(cells[1:]).replace('\\|', '|')))
    if not rows:
        raise Fault('docs/building.md: the table of the checks has no row')
    page.checks = rows
    out = ['<p class="filter"><input type="search" placeholder="Filter the checks" aria-label="Filter the checks" data-filter>'
           f'<span data-filter-count translate="no">{len(rows)} checks</span></p>',
           '<div class="table-wrap checks"><table><thead><tr><th>Check</th><th>What it holds</th></tr></thead><tbody data-filter-rows translate="no">']
    plain = Page.__new__(Page)
    plain.file, plain.by_file, plain.parts, plain.links, plain.named = 'docs/building.md', page.by_file, page.parts, [], []
    for name, what in rows:
        out.append(f'<tr id="{name}"><th scope="row"><code>{esc(name)}</code></th><td>{plain.inline(what)}</td></tr>')
    return '\n'.join(out) + '</tbody></table></div>'


# --------------------------------------------------------------------- layout

DESC_MAX = 155  # as mk/blog.py holds every page of the site to
HOME_DESC = 'The developer documentation of ZyperOS: how the system works, contributing, porting, and the reference.'


def describe(lead):
    """A page's description for a search engine and a shared link: the whole
    sentences of its lead that fit in DESC_MAX characters"""
    text = html.unescape(lead).strip()
    if len(text) <= DESC_MAX:
        return text
    kept = ''
    for sentence in re.split(r'(?<=[.!?])\s+', text):
        if len(kept) + len(sentence) + (1 if kept else 0) > DESC_MAX:
            break
        kept += (' ' if kept else '') + sentence
    if not kept:
        kept = text[:DESC_MAX - 3].rsplit(' ', 1)[0] + '...'
    return kept


TITLE_MAX = 60  # as mk/blog.py holds every page of the site to


def tab_title(title):
    """A page's title for a tab and a search engine: with the docs' name after
    it where both fit in TITLE_MAX characters, a shorter name where they do not"""
    for after in (' | ZyperOS Docs', ' | ZyperOS', ''):
        if len(title + after) <= TITLE_MAX:
            return title + after
    raise Fault(f'the title "{title}" is over {TITLE_MAX} characters')


def head(page, title, lead, live, assets):
    """live: the page may be listed by search engines"""
    url = SITE + address(page.entry)
    robots = '' if live else '<meta name="robots" content="noindex">\n'
    share = site_share.page_row(address(page.entry))
    desc = describe(re.sub(r'<[^>]+>', '', lead)) or HOME_DESC
    ld = {"@context": "https://schema.org", "@type": "TechArticle", "headline": title, "description": desc,
          "url": url, "inLanguage": "en", "isPartOf": {"@type": "WebSite", "name": "ZyperOS", "url": SITE + "/"}}
    return f'''<!doctype html>
<!-- Written by mk/docs.py from {page.file}: change that file, docs/nav.txt, or the script. -->
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>{esc(tab_title(title))}</title>
<meta name="description" content="{esc(desc)}">
{robots}<link rel="canonical" href="{url}">
{i18n.alternates(i18n.table_name(page.entry), address(page.entry))}
<link rel="alternate" type="text/markdown" href="{SITE}{text_copy(page.entry)}">
<meta property="og:title" content="{esc(title)}">
<meta property="og:description" content="{esc(desc)}">
<meta property="og:url" content="{url}">
<meta property="og:type" content="article">
<meta property="og:site_name" content="ZyperOS">
<meta property="og:image" content="{SITE}/og/en/{share.name if share else "home"}.jpg">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="{esc(site_share.plain(share.headline) if share else "ZyperOS")}">
<meta name="twitter:card" content="summary_large_image">
<meta name="color-scheme" content="light dark">
<meta name="theme-color" content="#e6e4da" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#111310" media="(prefers-color-scheme: dark)">
<link rel="icon" href="/favicon.ico" sizes="48x48">
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="manifest" href="/site.webmanifest">
<script type="application/ld+json">
{json.dumps(ld, indent=1, ensure_ascii=False)}
</script>
<link rel="preload" href="/fonts/lexend-v26-latin.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="/docs.css?v={assets["css"]}">
<script src="/docs.js?v={assets["js"]}" defer></script>
</head>
<body>
<a class="skip" href="#content">Skip to the page</a>
<!-- site-header active="Developers" current="{'page' if page.entry['kind'] == 'home' else 'true'}" -->
'''


def docs_bar(books, current, first):
    tabs = ''.join(f'<a href="{first[b["id"]]}"{" aria-current=\"true\"" if b["id"] == current else ""}>{esc(b["tab"])}</a>'
                   for b in books if b['id'] in first)
    name = next((b['tab'] for b in books if b['id'] == current), 'All docs')
    return f'''<div class="docsbar">
  <div class="docsbar-in">
    <a class="docsbar-home" href="/docs/">Docs</a>
    <button class="docsbar-menu" type="button" data-nav-open aria-expanded="false"><span class="docsbar-menu-icon" aria-hidden="true"></span><span>{esc(name)}</span></button>
    <nav class="docsbar-tabs" aria-label="The books">{tabs}</nav>
    <button class="search-open" type="button" data-search-open><span class="search-icon" aria-hidden="true"></span><span class="search-word">Search the docs</span><kbd>/</kbd></button>
  </div>
</div>
'''


def side_nav(book, built, current):
    out = [f'<nav class="side" aria-label="{esc(book["title"])}" data-nav><p class="side-book">{esc(book["title"])}</p>']
    for group, pages in book['groups']:
        rows = [p for p in pages if p['key'] in built]
        if not rows:
            continue
        out.append(f'<p class="side-group">{esc(group)}</p><ul>')
        for p in rows:
            cur = ' aria-current="page"' if p is current else ''
            out.append(f'<li><a href="{address(p)}"{cur}>{esc(built[p["key"]].title)}</a></li>')
        out.append('</ul>')
    return '\n'.join(out) + '</nav>'


SEARCH = '''<dialog class="search" data-search aria-label="Search the docs">
  <form method="dialog" class="search-box">
    <span class="search-icon" aria-hidden="true"></span>
    <input type="search" name="q" placeholder="Search the docs" autocomplete="off" spellcheck="false" aria-label="Search the docs" data-search-input>
    <button type="submit" class="search-close">Close</button>
  </form>
  <div class="search-filters" data-search-filters></div>
  <div class="search-results" data-search-results></div>
  <div class="search-legend"><span><kbd>&uarr;</kbd><kbd>&darr;</kbd>Move</span><span><kbd>Enter</kbd>Open</span><span><kbd>Esc</kbd>Close</span><span class="search-count" data-search-count></span></div>
</dialog>
'''
FOOT = ('<footer class="foot"><div class="foot-in"><p>Every page here is a file of the ZyperOS repository.</p>'
        '<p><a href="https://github.com/tarikbc/ZyperOS">GitHub</a><a href="/board">The Board</a>'
        '<a href="https://discord.gg/Ust8sE22Tm">Discord</a></p></div></footer>\n')


def render(page, books, built, order, live, assets):
    e = page.entry
    first = {b['id']: address(next(p for p in pages_of([b]) if p['key'] in built))
             for b in books if any(p['key'] in built for p in pages_of([b]))}
    top = head(page, page.title, page.lead, live, assets) + docs_bar(books, e['book'], first)
    if e['kind'] == 'home':
        return top + f'<div id="content"><main class="home">\n{page.body}\n</main></div>\n' + FOOT + SEARCH + '</body>\n</html>\n'
    book = next(b for b in books if b['id'] == e['book'])
    crumbs = f'<li><a href="/docs/">Docs</a></li><li><a href="{first[book["id"]]}">{esc(book["title"])}</a></li><li aria-current="page">{esc(page.title)}</li>'
    facts = ''
    if e['facts']:
        facts = '<dl class="facts">' + ''.join(f'<div><dt>{esc(k)}</dt><dd>{page.inline(v)}</dd></div>' for k, v in e['facts']) + '</dl>'
    items = ''.join(f'<li><a href="#{i}">{esc(html.unescape(t))}</a></li>' for i, t in page.toc)
    toc = f'<aside class="toc" aria-label="On this page"><b>On this page</b><ol>{items}</ol></aside>' if len(page.toc) > 1 else ''
    toc_in = f'<details class="toc-inline"><summary>On this page</summary><ol>{items}</ol></details>' if len(page.toc) > 1 else ''
    k = order.index(e)
    prev = order[k - 1] if k > 0 and order[k - 1]['book'] == e['book'] else None
    nxt = order[k + 1] if k + 1 < len(order) and order[k + 1]['book'] == e['book'] else None
    a = (f'<a class="legend-prev" href="{address(prev)}" rel="prev" data-prev><kbd class="key round">&larr;</kbd><span><small>Previous</small><span>{esc(built[prev["key"]].title)}</span></span></a>'
         if prev else '<span></span>')
    b = (f'<a class="legend-next" href="{address(nxt)}" rel="next" data-next><span><small>Next</small><span>{esc(built[nxt["key"]].title)}</span></span><kbd class="key round">&rarr;</kbd></a>'
         if nxt else '<span></span>')
    lead = f'<p class="lead">{page.lead}</p>' if page.lead else ''
    twin = text_copy(e)
    return top + f'''<div id="content">
<div class="shell kind-{e["kind"]}">
{side_nav(book, built, e)}
<main>
<article>
<nav class="crumbs" aria-label="Where you are"><ol>{crumbs}</ol></nav>
<header class="page-head">
<p class="kinds"><span class="chip kind">{KINDS[e["kind"]]}</span>{'<span class="chip gen">Made from the code</span>' if hasattr(page, 'made_from') else ''}</p>
<h1{f' id="{page.top}"' if page.top else ''}>{esc(page.title).replace('-', NBHY)}</h1>
{lead}
{facts}
</header>
{toc_in}
<div class="prose">
{page.body}
</div>
{source_line(page, twin)}
<nav class="legend" aria-label="Pages">{a}{b}</nav>
</article>
</main>
{toc}
</div>
</div>
''' + FOOT + SEARCH + '</body>\n</html>\n'


def source_line(page, twin):
    made = getattr(page, 'made_from', None)
    if made:
        return (f'<p class="page-source"><span><span>This page is made from</span> <code>{esc(made)}</code>: change the comment there</span>'
                f'<a href="{SOURCE}{esc(made)}">Open the header</a><a href="{twin}">Read it as text</a></p>')
    top = f'#{page.top}' if page.top else ''
    return (f'<p class="page-source"><span><span>This page is</span> <code>{esc(page.file)}</code></span>'
            f'<a href="{SOURCE}{esc(page.file)}{top}">Change this page</a><a href="{twin}">Read it as text</a></p>')


def text_of(htm):
    return re.sub(r'\s+', ' ', html.unescape(re.sub(r'<[^>]+>', ' ', htm))).strip()


def search_entries(page, book_title, kind=None, base=''):
    """kind and base: a language's word for the page's kind, and the folder
    its pages are under"""
    body = re.sub(r'<div class="code[^"]*">.*?</pre></div>', ' ', page.body, flags=re.S)
    body = re.sub(r'<div class="(cardstrip|table-wrap checks)".*?</div>\n?</div>', ' ', body, flags=re.S)
    body = re.sub(r'<p class="(step-time|where|filter)">.*?</p>', ' ', body, flags=re.S)
    cut = re.split(r'<h2[^>]*id="([^"]+)"[^>]*>(.*?)</h2>', body, flags=re.S)
    kind, url = kind or KINDS[page.entry['kind']], base + address(page.entry)
    out = [{'k': kind, 't': page.title, 'p': book_title, 'u': url, 'x': (text_of(page.lead) + ' ' + text_of(cut[0]))[:400], 'w': 3}]
    for k in range(1, len(cut), 3):
        out.append({'k': kind, 't': text_of(cut[k + 1]), 'p': page.title, 'u': f'{url}#{cut[k]}', 'x': text_of(cut[k + 2])[:400], 'w': 2})
    for name, what in getattr(page, 'checks', []):
        out.append({'k': kind, 't': name, 'p': page.title, 'u': f'{url}#{name}', 'x': text_of(what)[:160], 'w': 2, 'c': 1})
    return out


def load():
    home, books = read_nav()
    entries = [home] + pages_of(books)
    by_file = {}
    for e in entries:
        by_file.setdefault(e['file'], []).append(e)
    parts = {file: split(file, own) for file, own in by_file.items() if len(own) > 1}
    for e in entries:
        if e.get('from') and e['file'] not in parts:
            raise Fault(f'docs/nav.txt: {e["file"]} is one page, so it has no "from" line')
        if 'title' in e and e['file'] not in parts:
            raise Fault(f'docs/nav.txt: {e["file"]} is one page, so its title is its first heading, not a "title" line')
    first = {file: own[0] for file, own in by_file.items()}
    for key, (_, header) in MADE.items():
        first.setdefault(header, first[key])     # a link to the header leads to the reference's first page
    built = {e['key']: (Made(e, *MADE[e['file']]) if e['file'] in MADE else Page(e, first, parts)) for e in entries}
    return home, books, built


def announced(entry, books):
    """Whether a page may be listed: the first page, and a page of a book
    that docs/nav.txt does not call unannounced"""
    return entry['kind'] == 'home' or next(b for b in books if b['id'] == entry['book'])['announced']


def day_of(file):
    """The day a page's file last changed, as git has it, for the sitemap;
    today for a file git does not know yet or a clone with no history"""
    got = subprocess.run(['git', '-C', str(ROOT), 'log', '-1', '--format=%cs', '--', file], capture_output=True, text=True)
    return got.stdout.strip() if got.returncode == 0 and got.stdout.strip() else datetime.date.today().isoformat()


def into_sitemap(out, pages):
    """The announced pages as lines of the site's sitemap, which mk/blog.py
    wrote before; a build of the docs alone has none, and gets none"""
    sitemap = out / 'sitemap.xml'
    if not sitemap.is_file():
        return
    text = sitemap.read_text(encoding='utf-8')
    dates = {file: day_of(file) for file in sorted({e['file'] for e in pages})}
    lines = ''.join(f'  <url><loc>{SITE}{i18n.address(L, address(e))}</loc><lastmod>{dates[e["file"]]}</lastmod></url>\n'
                    for e in pages for L in i18n.site().LANGS if i18n.written(i18n.table_name(e), L))
    if text.count('</urlset>') != 1:
        raise Fault('sitemap.xml has no one </urlset> to put the docs\' pages before')
    sitemap.write_text(text.replace('</urlset>', lines + '</urlset>'), encoding='utf-8')


def into_llms(out, pages, books):
    """The announced pages at the end of the site's llms.txt, after what
    mk/blog.py wrote there: each with its first line and the address of its
    text. A build of the docs alone has no llms.txt, and gets none."""
    llms = out / 'llms.txt'
    if not llms.is_file():
        return
    names = {b['id']: b['title'] for b in books}
    lines, book = [], ''
    for page in pages:
        name = names.get(page.entry.get('book'), '')
        if name != book or not lines:
            lines += ['', '## Developer docs' + (f': {name}' if name else '')]
            book = name
        lines.append(f'- [{page.title}]({SITE}{text_copy(page.entry)}): {describe(re.sub(r'<[^>]+>', '', page.lead)) or HOME_DESC}')
    llms.write_text(llms.read_text(encoding='utf-8').rstrip('\n') + '\n' + '\n'.join(lines) + '\n', encoding='utf-8')


def asset_versions():
    return {kind: hashlib.sha256((ROOT / f'site/docs.{kind}').read_bytes()).hexdigest()[:12] for kind in ('css', 'js')}


def every_page():
    """english_pages() with the hidden parts too, and a page that says something
    else while a part is hidden both ways: the texts there are to translate,
    which mk/site_docs_i18n.py reads from these"""
    now = english_pages()
    with every_part():
        pages = english_pages()
    return {name: (where, page + now[name][1] if now.get(name, (where, page))[1] != page else page)
            for name, (where, page) in pages.items()}


def english_pages(loaded=None):
    """Every page as it is built in English: {its table's name: (its address,
    its HTML)}."""
    home, books, built = loaded or load()
    order, assets = pages_of(books), asset_versions()
    return {i18n.table_name(page.entry): (address(page.entry), render(page, books, built, order, announced(page.entry, books), assets))
            for page in built.values()}


def build(out):
    home, books, built = load()
    docs = out / 'docs'
    if docs.exists():
        shutil.rmtree(docs)
    (docs / 'img').mkdir(parents=True)
    for kind in ('css', 'js'):
        src = ROOT / f'site/docs.{kind}'
        shutil.copyfile(src, out / src.name)
    pages = english_pages((home, books, built))
    index = []
    titles = {b['id']: b['title'] for b in books}
    for page in built.values():
        e = page.entry
        where = docs if e['kind'] == 'home' else docs / e['book'] / e['slug']
        where.mkdir(parents=True, exist_ok=True)
        (where / 'index.html').write_text(pages[i18n.table_name(e)][1], encoding='utf-8')
        (out / text_copy(e).lstrip('/')).write_text(page.text(), encoding='utf-8')
        for rel in getattr(page, 'pictures', []):
            shutil.copyfile(ROOT / rel, docs / 'img' / picture_name(rel))
        if e['kind'] != 'home':
            index += search_entries(page, titles[e['book']])
    (docs / 'search.json').write_text(json.dumps(index, ensure_ascii=False, separators=(',', ':')), encoding='utf-8')

    def index_for(fragment, word, L):
        """The search rows in a language: each page's texts as its tables say them"""
        rows = []
        for page in built.values():
            e = page.entry
            if e['kind'] == 'home':
                continue
            name = i18n.table_name(e)
            lead = fragment(name, f'<p>{page.lead}</p>')[3:-4] if page.lead else ''
            said = types.SimpleNamespace(body=fragment(name, page.body), title=word(name, page.title), lead=lead, entry=e,
                                         checks=getattr(page, 'checks', []))
            rows += search_entries(said, word(name, titles[e['book']]), word(name, KINDS[e['kind']]), '/' + L['dir'])
        return rows
    left = i18n.build(out, pages, index_for)
    listed = [page for page in built.values() if announced(page.entry, books)]
    into_sitemap(out, [page.entry for page in listed])
    into_llms(out, listed, books)
    return len(built), len(index), len(built) - len(listed), left


# ---------------------------------------------------------------------- check

def tokens(css, dark):
    """A style sheet's color tokens of one theme: name to value."""
    if dark:
        m = re.search(r'@media \(prefers-color-scheme: dark\) \{\s*:root \{(.*?)\}', css, re.S)
    else:
        m = re.search(r'(?<![\w-]):root \{(.*?)\}', css, re.S)
    return dict(re.findall(r'--([\w-]+):\s*(#[0-9a-fA-F]{6})', m.group(1))) if m else {}


def repository():
    """Every file of the repository and every folder with one, as git has them:
    the committed ones, and a new one git does not ignore. Not what lies in the
    checkout: what a build left there is gone in the next checkout, and a page
    that names it would pass in the one and fail in the other."""
    got = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-co', '--exclude-standard', '-z'],
                         stdout=subprocess.PIPE, check=True).stdout.decode()
    have = {'.'}
    for name in filter(None, got.split('\0')):
        if (ROOT / name).exists():
            have.add(name)
            have.update(str(folder) for folder in Path(name).parents)
    return have


def check():
    """The docs with every part there, and as the site has them now: a hidden
    part is right on the day its switch is turned"""
    with every_part():
        problems = check_now()
        try:
            home, books = read_nav()
            whole = pages_of(books)
        except Fault:
            return problems
    if all(SWITCHES.values()):
        return problems
    problems += [p for p in check_now(whole) if p not in problems]
    return problems


def leads_in(out, hidden):
    """Each file of a build that leads to a page docs/nav.txt hides: its
    address, in any language, its text's, or its file in the repository. And
    each that links to a closed address"""
    marks = {address(e).rstrip('/'): address(e) for e in hidden}
    marks.update({SOURCE + e['file'].partition('#')[0]: e['file'].partition('#')[0] for e in hidden})
    problems = []
    for f in sorted(out.rglob('*')):
        rel = f.relative_to(out).as_posix()
        if any(re.search(re.escape(mark.strip('/')) + r'(?:\.md)?(?:/|$)', rel) for mark in marks):
            problems.append(f'{rel}: docs/nav.txt hides this page, and the build has it')
        if f.suffix not in ('.html', '.json', '.md', '.txt', '.xml', '.js'):
            continue
        text = f.read_text(encoding='utf-8')
        for mark, what in marks.items():
            if re.search(re.escape(mark) + r'(?![\w-])', text):
                problems.append(f'{rel}: it leads to {what}, which docs/nav.txt hides: put the text between <!-- if NAME --> and <!-- end -->')
        for shut in CLOSED:
            if shut in text:
                problems.append(f'{rel}: it links to {shut}, which docs/nav.txt says is closed')
    return problems


def check_now(whole=None):
    """whole: every page of docs/nav.txt, when this is the pass without the hidden ones"""
    problems = []
    have = repository()
    try:
        home, books, built = load()
    except Fault as e:
        return [str(e)]
    if REF:
        problems += REF.problems()
        # Check the actual book and generated reference, including the
        # text copies used for search. Test both switch positions.
        guides = {page.file: page for page in built.values()}
        if 'sdk/docs/start.md' in guides:
            expected = {p.relative_to(ROOT).as_posix() for p in (ROOT / 'sdk/docs').glob('*.md') if p.name != 'README.md'}
            for file in sorted(expected - set(guides)):
                problems.append(f'{file}: missing from the Apps book and reference')
            examples = guides.get('sdk/docs/examples.md')
            if examples:
                for file in sorted((ROOT / 'sdk/examples').glob('*/main.c')):
                    if f'../examples/{file.parent.name}/' not in examples.source:
                        problems.append(f'{file.parent.name}: the SDK examples page omits this app')
            store = guides.get('sdk/docs/store.md')
            if store and re.search(r'48 hours|automatic publication', store.source, re.I):
                problems.append('sdk/docs/store.md: a clear report cannot publish a version')
            for name in ('zy_sheet_draw', 'zy_sheet_row_box'):
                section = next((p for p in built.values() if f'id="{name}"' in p.body), None)
                if not section:
                    problems.append(f'{name}: no reference entry')
                    continue
                html = section.body.split(f'id="{name}"', 1)[1].split('</section>', 1)[0]
                if '>Level 1<' in html:
                    problems.append(f'{name}: missing from the original level 1 runtime')
                if REF.since.get(name) == 1 and ('Planned for level 2' not in html or 'original level 1 library' not in section.source):
                    problems.append(f'{name}: missing compatibility notice')
                if REF.since.get(name) == 2 and '>Level 2<' not in html:
                    problems.append(f'{name}: missing level 2 label')
    # the targets make knows: the Makefile's, and the ones its mk/ files define,
    # and the files a rule of theirs makes (src/i18n_tables.c), which no checkout has before its build
    targets, makes = set(), set()
    for mk in [ROOT / 'Makefile', *sorted((ROOT / 'mk').glob('*.mk')), *sorted((ROOT / 'mk/checks').glob('*.mk'))]:
        rules = mk.read_text(encoding='utf-8')
        targets.update(re.findall(r'^([A-Za-z0-9_.-]+):', rules, re.M))
        makes.update(re.findall(r'^((?:[\w.-]+/)+[\w.-]+):(?!=)', rules, re.M))
    # plastron's own Makefile: a target of it is right only where the text says plastron
    plastron = set(re.findall(r'^([A-Za-z0-9_.-]+):', (ROOT / 'plastron/Makefile').read_text(encoding='utf-8'), re.M))
    anchors = {}    # each file's anchors, over all its pages
    for page in built.values():
        anchors.setdefault(page.file, set()).update({page.top} | set(re.findall(r'\bid="([^"]+)"', page.body)))
    for file, page in built.items():
        text = page.source
        if '\u2014' in text:
            problems.append(f'{file}: it has an em dash; write a comma, a colon or two sentences')
        if not page.title:
            problems.append(f'{file}: no title')
        if page.entry['kind'] != 'home' and not page.lead:
            problems.append(f'{file}: no first paragraph under its title: that paragraph is the page\'s lead')
        if hasattr(page, 'made_from'):
            continue
        if not text.endswith('\n'):
            problems.append(f'{file}: no line end at its end')
        for rel, frag in page.links:
            if str(Path(rel)) not in have:
                problems.append(f'{file}: it links to {rel}, and there is no such file')
            elif frag and rel in anchors and frag not in anchors[rel]:
                problems.append(f'{file}: it links to {rel}#{frag}, and that page has no such part')
        for name in page.named:
            m = re.fullmatch(r'make ((?:[A-Za-z0-9_.-]+ ?)+)', name)
            if m and ' -' not in name:
                for t in m.group(1).split():
                    if t in plastron and all('plastron' in part for part in text.split('\n\n') if f'`{name}`' in part):
                        continue
                    if t not in targets and '=' not in t:
                        problems.append(f'{file}: it names `make {t}`, and the Makefile has no such target')
            elif re.fullmatch(r'(?:[\w.-]+/)+[\w.-]+', name) and not re.search(r'[<>*$]', name):
                top = name.split('/')[0]
                made = name in makes or name.startswith('plastron/out/') or any(part.startswith('build') for part in name.split('/'))    # what a build writes
                if top in have and str(Path(name)) not in have and not made and name not in OUTSIDE:
                    problems.append(f'{file}: it names `{name}`, and the repository has no such file')
    # the look's colors are the site's and the design's, value for value
    css = (ROOT / 'site/docs.css').read_text(encoding='utf-8')
    blog = (ROOT / 'site/blog.css').read_text(encoding='utf-8')
    design = (ROOT / 'design/tools/designdef.py').read_text(encoding='utf-8')
    for dark in (False, True):
        mine, theirs = tokens(css, dark), tokens(blog, dark)
        theme = 'dark' if dark else 'light'
        if not mine:
            problems.append(f'site/docs.css: no {theme} token block')
        for name, value in mine.items():
            if name in theirs:
                if theirs[name].lower() != value.lower():
                    problems.append(f'site/docs.css: --{name} is {value} in the {theme} theme, and site/blog.css has {theirs[name]}')
            else:
                m = re.search(r'\("%s",\s*"([0-9a-f]{6})",\s*"([0-9a-f]{6})"\)' % re.escape(name), design)
                if not m:
                    problems.append(f'site/docs.css: --{name} is no token of site/blog.css or of design/tools/designdef.py')
                elif '#' + m.group(2 if dark else 1) != value.lower():
                    problems.append(f'site/docs.css: --{name} is {value} in the {theme} theme, and the design has #{m.group(2 if dark else 1)}')
    rest = re.sub(r'(?<![\w-]):root \{.*?\}', '', re.sub(r'@media \(prefers-color-scheme: dark\) \{\s*:root \{.*?\}\s*\}', '', css, flags=re.S), flags=re.S)
    rest = re.sub(r'/\*.*?\*/', '', rest, flags=re.S)
    loose = sorted(set(re.findall(r'#[0-9a-fA-F]{3,8}\b', rest)))
    if loose:
        problems.append('site/docs.css: a color outside the two token blocks: ' + ' '.join(loose))
    # and every page builds, with a file behind each link to the docs' own
    # addresses: a page, a page's text, the style and the script. A link to
    # the rest of the site is followed where the whole site is built
    # (`make check-blog`, mk/blog.py)
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        shutil.copyfile(ROOT / 'site/llms.txt', out / 'llms.txt')
        try:
            build(out)
        except Fault as e:
            problems.append(str(e))
        else:
            now = {address(e) for e in pages_of(books)}
            problems += dead_links(out) + loose_marks(out) + unlisted(out) + leads_in(out, [e for e in whole or [] if address(e) not in now])
    if whole is not None:
        return problems     # the tables are the whole docs', which the other pass held
    # the translations: what is wrong or in another page's table, never what is missing
    names = {'frame'} | {i18n.table_name(page.entry) for page in built.values()}
    for b in books:
        if b['id'] in ('frame', 'home'):
            problems.append(f'docs/nav.txt: a book cannot be called {b["id"]}: that is a table of site/i18n/docs/')
    problems += i18n.faults(names) + i18n.misplaced(english_pages())
    # A source line's number is no text to translate: one line added to the
    # header would take the translations of every entry under it away
    for name, (_, page) in english_pages().items():
        numbered = [t for t in i18n.texts(page) if re.search(r'#L\d+"', t)]
        if numbered:
            problems.append(f'{name}: {len(numbered)} texts to translate name a line of a source file, the first {numbered[0]!r}')
    return problems


def loose_marks(out):
    """A built page that still shows the marks of bold: a ** that made no
    bold word, which a reader would see as two stars"""
    problems = []
    for page in sorted(out.rglob('*.html')):
        text = page.read_text(encoding='utf-8')
        m = re.search(r'<article.*?</article>', text, re.S)
        body = re.sub(r'<(pre|code)\b.*?</\1>', '', m.group(0) if m else text, flags=re.S)
        for hit in re.findall(r'[^<>\n]{0,40}\*\*[^<>\n]{0,20}', body):
            problems.append(f'{page.relative_to(out).as_posix()}: two stars show in the page, a bold that did not form: "{html.unescape(hit).strip()}"')
    return problems


def unlisted(out):
    """Each page of docs/nav.txt that the made llms.txt has no line for, and
    each link of a page's own text that is not a whole address"""
    problems = []
    lines = (out / 'llms.txt').read_text(encoding='utf-8').split('\n')
    home, books = read_nav()
    for e in [home] + pages_of(books):
        if announced(e, books) and not any(re.fullmatch(r'- \[.+\]\(' + re.escape(SITE + text_copy(e)) + r'\): .+', line) for line in lines):
            problems.append(f'llms.txt has no line for {address(e)} ({e["file"]})')
        copy = out / text_copy(e).lstrip('/')
        for target in re.findall(r'\]\(([^)\s]+)\)', re.sub(r'^```.*?^```|`[^`]+`', '', copy.read_text(encoding='utf-8'), flags=re.S | re.M)):
            if not re.match(r'https?:|mailto:|#', target):
                problems.append(f'{text_copy(e)}: its link to {target} is not a whole address')
    return problems


def dead_links(out):
    """Each link of a built page to an address of the docs, in any language,
    that no file of the build answers"""
    problems = []
    for page in sorted(out.rglob('*.html')):
        rel = page.relative_to(out).as_posix()
        for href in sorted(set(re.findall(r'\b(?:href|src)="([^"]+)"', page.read_text(encoding='utf-8')))):
            path = href[len(SITE):] if href.startswith(SITE + '/') else href
            path = path.partition('#')[0].partition('?')[0]
            if not re.match(r'(?:/[a-z]{2}(?:-[a-z]+)?)?/docs(?:[/.]|$)', path):
                continue
            file = out / path.lstrip('/')
            if path.endswith('/') or file.is_dir():
                file = file / 'index.html'
            if not file.is_file():
                problems.append(f'{rel}: it links to {href}, and the build has no such file')
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path)
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args()
    if args.check:
        problems = check()
        for p in problems:
            print('check-docs: ' + p, file=sys.stderr)
        if problems:
            return 1
        print('check-docs: ok')
        return 0
    if not args.out:
        ap.error('--out OUT, or --check')
    try:
        n, rows, quiet, left = build(args.out)
        print(f'docs: {n} pages, {rows} search entries' + (f' ({quiet} pages not announced: noindex, not in the sitemap)' if quiet else ''))
        if any(left.values()):
            print('docs: texts shown in English: ' + ', '.join(f'{code} {n}' for code, n in left.items() if n)
                  + ' (python3 mk/site_docs_i18n.py --todo)')
    except Fault as e:
        print(f'docs: {e}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
