# SPDX-License-Identifier: GPL-3.0-only
"""The Devices page, /handhelds/: does ZyperOS run on mine, the handhelds it
runs on, and two or three of them side by side. mk/blog.py writes it, a page a
language. All it says of a handheld is site/features.json's, the release's own
code; the names are config/handheld-names'. It asks nobody anything: the
search is site/devices.js over the list in the page."""
import html
import json
import re
import struct
from pathlib import Path

import board_art
import handheld_names

ROOT = Path(__file__).resolve().parents[1]
BOARD = "https://zyperos.com/board"
# A card's few words, by site/features.json's ids
FACTS = ("wi-fi", "bluetooth", "second-card-slot", "rumble", "portmaster-ports")
ORDER = ("TrimUI", "GKD", "More", "R36S")
# A cell's own words that need a sentence more: the label over the cell says it
ADDED = "With a motor you add"
UNIT = "Depends on the board"
WHY = {ADDED: "It has no motor of its own. If you add one, turn on “A rumble motor added to this R36S” at ZyperOS Installer's Board step."}


def esc(t):
    return html.escape(t, quote=True)


def vkey(v):
    return [int(n) for n in v.split(".")]


def data():
    return json.loads((ROOT / "site" / "features.json").read_text(encoding="utf-8"))


def listed(pages, feats):
    """The pages of the handhelds the release runs on (one with `work:` stands in In work), each with its line of
    names and its profile's id: its own, or the R36S's for a board of its"""
    lines = {e["of"]: e for e in handheld_names.read() if e["kind"] == "runs"}
    byname = {h["name"]: h["id"] for h in feats["handhelds"]}
    out = []
    for p in pages:
        if vkey(p["since"]) > vkey(feats["version"]) or p.get("work"):
            continue
        own = p.get("device") or byname.get(p["name"])
        out.append(dict(p, line=lines[p["slug"]], own=own, wears=own or "r36s"))
    return out


def cell(feats, page, row):
    """(state, words) of a page's handheld: site/features.json's, and what its
    board has another way"""
    differs = page["line"]["differs"].get(row)
    # A board of the release with its own word for it: the page's boards differ there, so the page says nothing
    has = {b["id"] for b in feats["boards"]}
    if any(b in has and d.get(row, differs) != differs for b, d in page["line"]["board_differs"].items()):
        differs = "?"
    if differs == "?":
        return None, None
    if differs:
        return (differs, None) if differs in ("cant", "not", "untried", "unread") else ("works", differs)
    c = next(r for r in feats["rows"] if r["id"] == row)["cells"][page["wears"]]
    return c[0], c[1] if len(c) > 1 else None


# The table's sections and the site's pixel icon of each (design/tools/site-pixel-icons.py), at the size the front page
# shows them: 2 pixels a cell, half of the file. A section with none stays a name
GROUP_ART = {"Connections": "wifi", "Controls": "pad", "Display": "handheld", "Sound": "cassette", "Power and lights": "battery",
             "Storage": "sd", "Games and ports": "cart"}


def group_art(group):
    if group not in GROUP_ART:
        return ""
    w, h = struct.unpack(">II", (ROOT / "site" / "pixel" / "icons" / (GROUP_ART[group] + ".png")).read_bytes()[16:24])
    return '<img src="/pixel/icons/%s.png" width="%d" height="%d" alt="" loading="lazy">' % (GROUP_ART[group], w // 2, h // 2)


def marks(I):
    """The four states, in the legend's order"""
    return {"works": I.tr("Works"), "untried": I.tr("Not tested"), "not": I.tr("Not yet"), "cant": I.tr("This hardware can't")}


def asks(inner, own="", look=' class="dv-untried"'):
    """The mark of Not tested outside the table: a button, whose note asks whoever has one, that handheld where it
    is one's (devices.js)"""
    return '<button type="button"%s data-ask="%s">%s</button>' % (look, own, inner)


def on_board():
    """The handhelds the Board's form knows by their id, so a link to it can fill one in (portal/tools/gen-header.mjs
    makes its list from the same file)"""
    return [d["id"] for d in json.loads((ROOT / "site" / "devices.json").read_text(encoding="utf-8"))["devices"] if d.get("name")]


def facts(feats, page, I):
    """Its five facts, one a line and each in the same place on every card.
    A mark says the state; its words are there for who cannot see it."""
    label = {"wi-fi": I.tr("Wi-Fi"), "bluetooth": I.tr("Bluetooth"), "second-card-slot": I.tr("Second card"),
             "rumble": I.tr("Rumble"), "portmaster-ports": I.tr("Ports")}
    say = marks(I)
    out = []
    for f in FACTS:
        state, words = cell(feats, page, f)
        if not state:
            continue
        if state == "works" and f == "wi-fi":
            words = I.tr("USB adapter") if words == "USB adapter" else I.tr("Built in")
            out.append('<div><dt>%s</dt><dd class="dv-works dv-val">%s</dd></div>' % (esc(label[f]), esc(words)))
        elif words:
            out.append('<div><dt>%s</dt><dd class="dv-%s dv-val">%s</dd></div>' % (esc(label[f]), state, esc(I.tr(words))))
        else:
            word = '<span class="dv-w">%s</span>' % esc(say[state])
            out.append('<div><dt>%s</dt>%s</div>' % (esc(label[f]), "<dd>%s</dd>" % asks(word, page["own"]) if state == "untried" else
                                                     '<dd class="dv-%s">%s</dd>' % (state, word)))
    return "".join(out)


def does(feats, page, I):
    """The same five in a sentence a state, for the answer"""
    word = {"wi-fi": I.tr("Wi-Fi"), "bluetooth": I.tr("Bluetooth"), "second-card-slot": I.tr("second card"),
            "rumble": I.tr("rumble"), "portmaster-ports": I.tr("ports")}
    out = {"works": [], "untried": [], "not": [], "cant": []}
    for f in FACTS:
        state, words = cell(feats, page, f)
        if state == "works" and f == "wi-fi":
            out["works"].append(I.tr("Wi-Fi with a USB adapter") if words == "USB adapter" else I.tr("Wi-Fi built in"))
        elif words == ADDED:
            out[state].append(I.tr("rumble with a motor you add"))
        elif state:
            out[state].append(word[f])
    lead = {"works": I.tr("Works:"), "untried": I.tr("Not tested:"), "not": I.tr("Not yet:"), "cant": I.tr("This hardware can't:")}
    return '<ul class="dv-does" hidden>%s</ul>' % "".join(
        '<li class="dv-%s"><span><b>%s</b> %s</span></li>' % (s, asks(esc(lead[s]), page["own"], "") if s == "untried" else esc(lead[s]),
                                                              esc(I.tr(", ").join(v))) for s, v in out.items() if v)


def is_clone(page, feats):
    """Sold as a clone of the R36S, on the installer's clone boards alone"""
    group = {b["id"]: b["group"] for b in feats["boards"]}
    rows = [b for b in page["line"]["boards"] if b in group]  # the release's
    return not page["own"] and bool(rows) and all(group[b] == "clone" for b in rows)


def is_board(page, feats):
    """A clone board: no body of its own to show, and it does what the R36S
    does. They stand together, by what is printed on them. A thing seen on
    one of them that is Not tested on the R36S makes it no other handheld."""
    r36s = {r["id"]: r["cells"][page["wears"]][0] for r in feats["rows"]}
    return is_clone(page, feats) and all(v in ("?", "cant") or r36s.get(row) == "untried" for row, v in page["line"]["differs"].items())


ROW = re.compile(r'<tr(?P<attrs>[^>]*)>\s*<th scope="row">(?P<title>.*?)</th>\s*<td>(?P<td>.*?)</td>\s*</tr>', re.S)
MARK = re.compile(r"\[(yes|no|unk)(?::[^\]]*)?\]")


def claims(pages, feats):
    """Each handheld page's own "what works" rows, held to site/features.json.
    A row with a tick, a cross or a dash names the features it speaks of, by
    their ids there: <tr data-feature="rumble">, more than one with spaces, or
    "-" for a row that is no feature of the table (the screen's size, the
    battery's capacity). A tick stands only where the release's own table says
    Works for every one of them, and a cross never where it says Works or Not
    tested (a dash is for that: nobody has said). A page
    of a handheld the release does not run on yet is read for its rows' ids
    alone. The problems found, a line each"""
    shown = {p["slug"]: p for p in listed(pages, feats)}
    ids = {r["id"] for r in feats["rows"]}
    name = {r["id"]: r["name"] for r in feats["rows"]}
    say = {"works": "Works", "untried": "Not tested", "not": "Not yet", "cant": "This hardware can't"}
    bad = []
    for p in pages:
        where = "site/handhelds/%s.html" % p["slug"]
        for m in ROW.finditer(p["body"]):
            mark = MARK.search(m["td"])
            if not mark:
                continue
            title = re.sub(r"<[^>]+>", "", m["title"])
            named = re.search(r'\bdata-feature="([^"]*)"', m["attrs"])
            if not named or not named[1].split():
                bad.append('%s: the row "%s" names no feature: <tr data-feature="..."> with the ids of site/features.json, '
                           'or "-" for a row that is none of them' % (where, title))
                continue
            for f in named[1].split():
                if f == "-":
                    continue
                if f not in ids:
                    bad.append('%s: the row "%s" names %s, which is no feature of site/features.json' % (where, title, f))
                    continue
                if p["slug"] not in shown:
                    continue
                state, _ = cell(feats, shown[p["slug"]], f)
                if state is None:
                    continue  # it depends on the unit (config/handheld-names): the page says which
                if (mark[1] == "yes" and state != "works") or (mark[1] == "no" and state in ("works", "untried")):
                    bad.append('%s: the row "%s" has a %s, and ZyperOS %s\'s table says %s for "%s" on it: change the row, or the table '
                               '(config/feature-gaps, then make feature-matrix and make site-features)'
                               % (where, title, {"yes": "tick", "no": "cross"}[mark[1]], feats["version"], say[state], name[f]))
    return bad


def count(pages, feats):
    """The number of handhelds ZyperOS runs on, and how many of them are new in the release: the cards of the Devices
    page, which has one for each handheld the release runs on. The R36S's clone boards share one box and are not in it.
    Every text and picture that gives the number is held to this (numbers), so it moves with the release alone."""
    cards = [p for p in listed(pages, feats) if not is_board(p, feats)]
    return len(cards), len([p for p in cards if p["since"] == feats["version"]])


# The numbers as the site's languages write them, 1 to 20; one with none here writes figures
WORDS = {
    "en": "one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty",
    "de": "ein zwei drei vier fünf sechs sieben acht neun zehn elf zwölf dreizehn vierzehn fünfzehn sechzehn siebzehn achtzehn neunzehn zwanzig",
    "es": "una dos tres cuatro cinco seis siete ocho nueve diez once doce trece catorce quince dieciséis diecisiete dieciocho diecinueve veinte",
    "fr": "une deux trois quatre cinq six sept huit neuf dix onze douze treize quatorze quinze seize dix-sept dix-huit dix-neuf vingt",
    "it": "una due tre quattro cinque sei sette otto nove dieci undici dodici tredici quattordici quindici sedici diciassette diciotto diciannove venti",
    "pt-BR": "um dois três quatro cinco seis sete oito nove dez onze doze treze quatorze quinze dezesseis dezessete dezoito dezenove vinte",
    "vi": "một hai ba bốn năm sáu bảy tám chín mười mười_một mười_hai mười_ba mười_bốn mười_lăm mười_sáu mười_bảy mười_tám mười_chín hai_mươi",
}


def gives(text, lang, n):
    """Whether a text says n, in figures or as its language writes it"""
    words = WORDS.get(lang, "").split()
    said = {str(n)} | ({words[n - 1].replace("_", " ")} if 0 < n <= len(words) else set())
    return any(re.search(r"(?<![\w.])%s(?![\w.]\w)(?!\w)" % re.escape(w), text, re.I) for w in said) or (
        lang in ("ja", "ko", "zh-Hans") and re.search(r"(?<![\d.])%d(?![\d.])" % n, text) is not None)


def numbers(pages, feats):
    """The texts and pictures that give the number of handhelds, held to count(): README.md, the home page, its nine
    languages and the README's numbers picture. The problems found, a line each"""
    total, new = count(pages, feats)
    bad = []
    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    home = (ROOT / "site" / "index.html").read_text(encoding="utf-8")
    number = r"(\d+|[A-Z][a-z]+)"
    places = (  # a place that must be there gives the total; "N more handhelds" is said only of a release with new ones
        ("README.md", readme, r"One system for %s handhelds" % number, total, True),
        ("README.md, the numbers picture's words", readme, r"systems, %s handhelds, \d+ languages" % number, total, True),
        ("README.md", readme, r"%s more handhelds?\b" % number, new, False),
        ("site/index.html", home, r"One system for %s handhelds" % number, total, True),
        ("site/index.html", home, r"Made for yours\.<br>%s handhelds\." % number, total, True),
        ("site/index.html", home, r"%s more handhelds?\b" % number, new, False))
    for where, text, pattern, n, needed in places:
        found = list(re.finditer(pattern, text))
        if needed and not found:
            bad.append("%s no longer has the sentence with the number of handhelds (%s)" % (where, pattern))
        for m in found:
            if not gives(m[1], "en", n):
                bad.append('%s says "%s", and it is %d: ZyperOS %s runs on %d handhelds, %d of them new (the cards of the Devices page)'
                           % (where, m[0], n, feats["version"], total, new))
    for path in sorted((ROOT / "site" / "i18n").glob("*.json")):
        if path.stem == "languages":
            continue
        for key, text in json.loads(path.read_text(encoding="utf-8")).items():
            m = re.search(r"One system for %s handhelds|Made for yours\.<br>%s handhelds|%s more handhelds?\b" % ((number,) * 3), key)
            if m and key in home or m and "news-text" in key:
                n = new if m[3] else total
                if not gives(text, path.stem, n):
                    bad.append('site/i18n/%s: "%s" is not %d there: %s' % (path.name, m[0], n, text))
    for theme in ("light", "dark"):
        name = "res/readme/numbers-%s.png" % theme
        said = re.search(rb"tEXtHandhelds\0(\d+)", (ROOT / name).read_bytes())
        if not said or int(said[1]) != total:
            bad.append("%s shows %s handhelds, and it is %d: python3 tools/readme-art.py draws it" % (name, said[1].decode() if said else "an unknown number of", total))
    return bad


def lists(pages, feats, latest):
    """README.md and site/llms.txt, the two texts read most, held to the
    release: every handheld of the release named in each (the clone boards as the R36S's clones), and the
    release llms.txt names. The problems found, a line each"""
    shown = listed(pages, feats)
    own = [p for p in shown if not is_board(p, feats)]
    bad = numbers(pages, feats)
    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    llms = (ROOT / "site" / "llms.txt").read_text(encoding="utf-8")
    top = next((line for line in llms.splitlines() if line.startswith("> ")), "")
    release = re.search(r"The latest release, (\d+\.\d+\.\d+),", top)
    if not release or release[1] != latest:
        bad.append("site/llms.txt's first paragraph names the latest release as %s, and site/release.json says %s"
                   % (release[1] if release else "nothing", latest))
    for p in own:
        # "the TrimUI Brick, Brick Pro, Smart Pro and Smart Pro S" names four: a name's last words are enough
        names = {p["name"], p["short"], re.sub(r"^(TrimUI|Anbernic|BatleXP|Powkiddy|GKD) ", "", p["name"])}
        for where, text in (("README.md", readme), ("site/llms.txt's first paragraph", top)):
            if not any(re.search(r"(?<![\w-])%s(?![\w-]| Plus| Pro| S\b| Ultra)" % re.escape(n), text) for n in names):
                bad.append("%s does not name the %s, which ZyperOS %s runs on" % (where, p["name"], feats["version"]))
    return bad


# What a sentence says of a feature, for make site-claims: the words that name it
SAID = (("bluetooth", r"Bluetooth"), ("rumble", r"[Rr]umble|shakes"), ("charge-limit", r"Charge Limit|charge limit"),
        ("link-cable-over-wi-fi", r"Link Cable"), ("link-cable-over-one-usb-c-cable", r"one USB-C cable|USB-C to USB-C cable"),
        ("nes-player-2", r"Player 2"), ("flash-drive", r"Flash Drive"), ("hotspot", r"hotspot|its own network|own Wi-Fi network"),
        ("second-card-slot", r"second card|TF2"), ("led-lights", r"LED Lights|side lights"), ("fn-switch", r"FN [Ss]witch"),
        ("screen-colors-and-night-mode", r"Screen Colors|Night Mode"), ("a-phones-internet-over-usb", r"tethering|phone's internet"),
        ("sound-on-a-usb-c-dac", r"\bDAC\b|USB-C headphones"), ("sync", r"\bSync\b"), ("portmaster-ports", r"PortMaster"),
        ("32-bit-ports", r"32-bit"), ("gpu-shaders", r"shaders"), ("file-transfer-over-the-cable", r"USB File Transfer"),
        ("headphones-noticed-when-they-go-in", r"headphone mark"), ("stick-calibration", r"MENU &gt; System &gt; Sticks|measures each stick"))


def site_claims(pages, feats, everything=False):
    """Every sentence of the handheld pages, the posts and README.md that names
    a handheld of the release and a feature together, with what the release's
    table says of the two. For a person to read at each release: a sentence can
    say "not on the R36S" and be right, so this is a list and no check. The
    ones the table says Works for are counted, and listed with --all"""
    shown = listed(pages, feats)
    names = sorted(((n, p) for p in shown for n in {p["name"], p["short"]}), key=lambda x: -len(x[0]))
    state = {"works": "Works", "untried": "Not tested", "not": "Not yet", "cant": "This hardware can't"}
    row = {r["id"]: r["name"] for r in feats["rows"]}
    files = [(ROOT / "README.md", None)] + [(f, None) for f in sorted((ROOT / "site" / "blog").glob("*.html"))]
    files += [(ROOT / "site" / "handhelds" / (p["slug"] + ".html"), p) for p in shown]
    out, fine = [], 0
    for path, page in files:
        for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for sentence in re.split(r"(?<=[.!?])\s+(?=[A-Z<\[])", re.sub(r"<[^>]+>", " ", line)):
                # "the R36S's card" names the card, not the R36S
                found = [p for name, p in names if re.search(r"(?<![\w-])%s(?![\w-]|'s| Plus| Pro| S\b| Ultra)" % re.escape(name), sentence)]
                # A sentence that says no agrees with a table that says no
                denies = re.search(r"\b(no|not|none|never|without|cannot|only)\b|n't\b|\[(no|unk)", sentence, re.I)
                who = list({p["slug"]: p for p in (found or ([page] if page else []))}.values())
                for f, words in SAID:
                    if f not in row or not re.search(words, sentence):
                        continue
                    for p in who:
                        st = cell(feats, p, f)[0]
                        if (st == "works" or denies) and not everything:
                            fine += 1
                        elif st:
                            out.append("%s:%d | %s | %s: %s | %s" % (path.relative_to(ROOT), n, p["short"], row[f], state[st],
                                                                    re.sub(r"\s+", " ", html.unescape(sentence)).strip()[:220]))
    return out, fine


def board_print(name):
    """What the installer's row says is printed on the board"""
    return name.split(" · ")[0]


def entries(shown, feats, I, work=()):
    """The search's list, in the page as JSON: no words of the page's own"""
    names = {b["id"]: b["name"] for b in feats["boards"]}
    group = {b["id"]: b["group"] for b in feats["boards"]}
    pick = {h["id"]: h["name"] for h in feats["installer"]}
    out, live = [], set()
    for p in shown:
        rows = [b for b in p["line"]["boards"] if b in names]
        all_names = list(p["line"]["names"])
        prints = []
        for b in rows:
            for x in board_print(names[b]).split(" or "):
                if x not in all_names + prints:
                    prints.append(x)
        own_row = p["own"] in pick
        # Which drawing shows its board, by the print typed: the longest that fits wins
        drawn = sorted({(handheld_names.key(n), board_art.of(p["slug"], n)) for n in all_names + prints} | {("", board_art.of(p["slug"]))})
        out.append({"k": "runs", "s": p["slug"], "n": p["name"], "a": all_names, "p": prints, "v": p["since"],
                    "bd": [list(x) for x in drawn if x[1]],
                    "pick": pick[p["own"]] if own_row else pick["r36s"],
                    "b": [] if own_row and p["own"] != "r36s" else
                    [{"n": names[b], "c": 1} if group[b] == "clone" else {"n": names[b]} for b in rows]})
        live |= {handheld_names.key(n) for n in all_names}
    # One with a page that stands in In work: the answer is the page's own words, and goes to it
    lines = {e["of"]: e for e in handheld_names.read() if e["kind"] == "runs"}
    for p in work:
        line = lines[p["slug"]]
        out.append({"k": "work", "s": p["slug"], "n": p["name"], "a": line["names"], "w": p["summary"],
                    "p": [x for b in line["boards"] if b in names for x in board_print(names[b]).split(" or ")]})
        live |= {handheld_names.key(n) for n in line["names"]}
    for e in handheld_names.read():
        if e["kind"] in ("work", "ask", "no"):
            if e["kind"] == "work" and handheld_names.key(e["names"][0]) in live:
                continue
            x = {"k": e["kind"], "n": e["names"][0], "a": e["names"]}
            if e["of"] != "-":
                x["i"] = int(e["of"])
            if e.get("why"):
                x["w"] = I.tr(e["why"])
            out.append(x)
        elif e["kind"] == "same":
            out.append({"k": "same", "a": e["names"], "w": I.tr(e["why"])})
    return out


def picture(p, art, I):
    """Its own body, or none: a handheld never shows another one's (mk/blog.py, device and case)"""
    if not p["model"]:
        return '<span class="dv-nopic"><i>%s</i><small>%s</small></span>' % (esc(p["short"]), esc(I.tr("No picture yet")))
    src, w, h = art(p)
    return '<img src="%s" width="%d" height="%d" alt="" loading="lazy" decoding="async">' % (src, w, h)


def render(pages, feats, I, art, families, shelf):
    """The page's <main>: art(page) gives its picture, (src, width, height);
    shelf is the handhelds' shelf in pixel art, (src, width, height)"""
    shown = listed(pages, feats)
    ver = feats["version"]
    say = marks(I)
    legend = "".join(asks(esc(v)) if k == "untried" else '<span class="dv-%s">%s</span>' % (k, esc(v)) for k, v in say.items())
    own_row = {h["id"] for h in feats["installer"]} - {"r36s"}
    prints = []
    for p in shown:
        if p["own"] in own_row:
            continue  # a handheld of its own in the installer, no board of the R36S's step
        for x in p["line"]["boards"]:
            b = next((b for b in feats["boards"] if b["id"] == x), None)
            if b:
                for w in board_print(b["name"]).split(" or "):
                    w = re.sub(r" (Variant|EE).*| 25\d\d.*|_V0\d_.*|^(25\d\d)$", "", w)
                    if w and w not in prints:
                        prints.append(w)
    chips = "".join('<li><button type="button" data-find="%s">%s</button></li>' % (esc(x), esc(x)) for x in prints)
    shown.sort(key=lambda p: ORDER.index(p["family"]))  # sorted keeps each family's own order
    cards, boards = [], []
    for p in shown:
        if is_board(p, feats):
            boards.append(p)
            continue
        new = I.tr("New in {version}", version=p["since"]) if p["since"] == ver else I.tr("Since {version}", version=p["since"])
        cards.append('<li class="dv-card" data-family="%s"><a href="/handhelds/%s/"><span class="dv-pic">%s</span>'
                     '<span class="dv-name">%s</span><span class="dv-new">%s</span></a><dl class="dv-facts">%s</dl>%s</li>'
                     % (p["family"], p["slug"], picture(p, art, I), esc(p["name"]), esc(new), facts(feats, p, I), does(feats, p, I)))
    fams = [f for f in ORDER if any(p["family"] == f for p in shown)]
    filters = '<li><button type="button" data-family="" aria-pressed="true">%s</button></li>' % esc(I.tr("All")) + "".join(
        '<li><button type="button" data-family="%s" aria-pressed="false">%s</button></li>' % (f, esc(I.tr(dict(families)[f]))) for f in fams)
    clones = ""
    if boards:
        # Every board of the release behind the tiles, by the installer's name for it
        on = {b for p in boards for b in p["line"]["boards"]}
        behind = [b["name"] for b in feats["boards"] if b["id"] in on]
        clones = ('<aside class="dv-clones" data-family="%s"><div class="dv-clones-say"><h3>%s</h3><p>%s</p><dl class="dv-facts">%s</dl>%s</div>'
                  '<ul class="dv-pcbs">%s</ul><details class="dv-every-board"><summary>%s</summary><ul class="dv-prints">%s</ul></details></aside>'
                  % (boards[0]["family"], esc(I.tr("R36S clones")),
                     esc(I.tr("Sold as the R36S, with another board inside: the R36S-V12 clones and the EE clone, G80C-MB and G80CA-MB, the K36, and Y3506, the “Soy Sauce”. "
                              "ZyperOS runs on these boards, and they do what the R36S does.")),
                     facts(feats, boards[0], I), does(feats, boards[0], I),
                     "".join('<li><a href="/handhelds/%s/"><span class="dv-pcb-art">%s</span><b>%s</b><span>%s</span></a></li>'
                             % (p["slug"], board_art.svg(board_art.of(p["slug"])) if board_art.of(p["slug"])
                                else "<i>%s</i><small>%s</small>" % (esc(p["short"]), esc(I.tr("No picture of its board yet"))),
                                esc(p["short"]), esc(I.tr("New in {version}", version=p["since"]) if p["since"] == ver
                                                     else I.tr("Since {version}", version=p["since"]))) for p in boards),
                     esc(I.tr("Every clone board: {n}", n=len(behind))),
                     "".join('<li><button type="button" data-find="%s">%s</button></li>' % (esc(n), esc(n)) for n in behind)))
    # A handheld with a page that the release does not run on yet: named, with its page, as work
    later = [p for p in pages if vkey(p["since"]) > vkey(ver)]
    not_in = I.tr("In work, and not in ZyperOS {version}:", version=ver)  # asked for with none too, so every language has it
    soon = ('<p class="dv-soon">%s %s</p>' % (esc(not_in), I.tr(", ").join(
        '<a href="/handhelds/%s/">%s</a>' % (p["slug"], esc(p["name"])) for p in later))) if later else ""
    # And one the release starts on and does not run right on yet
    work = [p for p in pages if p.get("work") and p not in later]
    if work:
        soon += ('<p class="dv-soon"><b>%s</b> %s <span>%s</span></p>' % (esc(I.tr("In work")), I.tr(", ").join(
            '<a href="/handhelds/%s/">%s</a>' % (p["slug"], esc(p["name"])) for p in work),
            esc(I.tr("ZyperOS {latest} does not run right on these yet. Each page says what is known.", latest=ver))))
    # A column each, but for the R36S's clones; one with no profile of its own by its page's name
    cols = [dict(p, own=p["own"] or p["slug"]) for p in shown if not is_board(p, feats)]
    head = '<th scope="col" class="dv-corner"><span class="dv-vh">%s</span></th>' % esc(I.tr("Feature")) + "".join(
        '<th scope="col" data-h="%s"><a href="/handhelds/%s/">%s</a></th>' % (p["own"], p["slug"], esc(p["short"])) for p in cols)
    body, group = [], None
    unit = I.tr(UNIT)  # asked for with no such cell too, so every language has it
    for r in feats["rows"]:
        if r["group"] != group:
            group = r["group"]
            body.append('<tr class="dv-group"><th scope="colgroup" colspan="%d">%s%s</th></tr>' % (len(cols) + 1, group_art(group), esc(I.tr(group))))
        tds = []
        for p in cols:
            state, own = cell(feats, p, r["id"])
            if r.get("facts"):
                # A fact's value (a chip's name, a version) is the same in every language; the word after it, which
                # says whose a driver is, is each language's
                whose = r["cells"][p["wears"]][2:]
                words = esc(own or (I.tr("Not known yet") if state == "unread" else say[state]))
                tds.append('<td class="dv-%s%s" data-h="%s">%s%s</td>'
                           % (state, " dv-val" if own else "", p["own"], words if own else '<span class="dv-w">%s</span>' % words,
                              ' <small>%s</small>' % esc(I.tr(whose[0], ctx="driver")) if own and whose else ""))
                continue
            if not state:  # its boards differ there
                state, own = "works", unit
            why = ' data-why="%s"' % esc(I.tr(WHY[own])) if own in WHY else ""
            # A size is the same in every language, and so are two
            sizes = re.fullmatch(r"(\d+x\d+)(?:(?:, | or )(\d+x\d+))*", own or "") and re.findall(r"\d+x\d+", own)
            tds.append('<td class="dv-%s dv-val" data-h="%s"%s>%s</td>'
                       % (state, p["own"], why, esc(I.tr(", ").join(sizes) if sizes else own if own == unit or re.fullmatch(r"[\d .]+", own) else I.tr(own))) if own else
                       '<td class="dv-%s" data-h="%s"><span class="dv-w">%s</span></td>' % (state, p["own"], esc(say[state])))
        note = ' <small>%s</small>' % esc(I.tr(r["note"])) if r.get("note") else ""
        body.append('<tr><th scope="row">%s%s</th>%s</tr>' % (esc(I.tr(r["name"])), note, "".join(tds)))
    opts = "".join('<option value="%s" data-short="%s">%s</option>' % (p["own"], esc(p["short"]), esc(p["name"])) for p in cols)
    picks = "".join('<select data-pick="%d" aria-label="%s" hidden>%s%s</select>'
                    % (i, esc(I.tr("Handheld {n}", n=i + 1)),
                       '<option value="">%s</option>' % esc(I.tr("Remove")) if i == 2 else "", opts) for i in range(3))
    def written(text, **values):
        """A translated text for the page: its own marks are escaped, as a translation changes and may bring a
        quote or an ampersand; the page's markup (a name's place) goes in after"""
        marks = {k: "\x00%d\x00" % n for n, k in enumerate(values)}
        out = esc(I.tr(text, **marks))
        for k, mark in marks.items():
            out = out.replace(mark, values[k])
        return out

    words = dict(
        h1=written("Does ZyperOS run on mine?"),
        hint=written("Type its name, or the text printed on its board."),
        placeholder=written("Brick, R36S, G80CA-MB"),
        about=written("For ZyperOS {version}, the latest release.", version=ver),
        tries=written("Try"),
        which=written("Which board is mine?"),
        which_body=written("Handhelds sold as the R36S have many boards inside, and each has its own screen. Turn yours off, open the back cover and read the name printed in white on the board. Then pick it here."),
        where_h=written("Where the name is"), prints_h=written("The names ZyperOS {version} knows", version=ver),
        clone=written("Genuine or clone?"),
        clone_1=written("G80C-MB, G80CA-MB, K36 and Y3506 are clone boards."),
        clone_2=written("R36S-V12 is on both. A genuine one has two memory chips beside the Rockchip chip. The clones that owners have opened have one."),
        clone_3=written("The card it came with has rk3326-r35s-linux.dtb on a genuine R36S, and rk3326-evb-lp3-v12-linux.dtb or rf3536k3ka.dtb on a clone."),
        shelf_alt=esc(I.tr("Nine of the handhelds ZyperOS runs on, in pixel art on one shelf, each on its own home screen")),
        h2=written("ZyperOS {version} runs on these", version=ver),
        h2_soft=written("Open one for how to install it and what works on it."),
        show=esc(I.tr("Show")),
        cmp=written("Side by side"),
        cmp_soft=written("Pick two or three handhelds."), 
        cmp_all=written("Every handheld ZyperOS {version} runs on. An R36S clone does what the R36S does.", version=ver),
        diff=written("Only what differs"), whole=written("Show every handheld"), few=written("Back to my pick"),
        means=written("Works: ZyperOS {version} has it, and no fault is known.", version=ver),
        means_untried=written("Not tested: ZyperOS {version} has it, and nobody has told us yet that it works there.", version=ver),
        on_board=" ".join(on_board()),
        note=written("Nobody has tried this one yet. Did it work on yours? {link}Tell us on the Board{end}: your handheld, what you did, and the file from Download logs in File Transfer.",
                     link='<a href="%s/new?kind=idea">' % BOARD, end="</a>"),
        add=written("Add a handheld"), all_same=written("They do the same."), sep=esc(I.tr(", ")),
        yes=written("Yes, it runs on the {name}.", name="<b data-n></b>"),
        two=written("Yes. Which of these is yours?"),
        step_1=written("Download ZyperOS Installer."), step_1_go=written("Download"),
        step_2=written("Write the card. Pick {pick}, then your microSD card.", pick="<strong data-pick></strong>"),
        step_2_board=written("Write the card. Pick {pick}. At the Board step, pick:", pick="<strong data-pick></strong>"),
        step_2_print=written("Write the card. Pick {pick}. At the Board step, pick the name printed on your board.", pick="<strong data-pick></strong>"),
        many=written("Pick the one printed on your board."),
        many_clone=written("Start with the first. If the screen stays black, write the card again with the next one."),
        step_3=written("Play. Put the card in the handheld and turn it on."),
        page=written("All about it"), find_print=written("Find my board"),
        work=written("Not yet. Somebody works on the {name}.", name="<b data-n></b>"),
        work_body=written("ZyperOS {version} does not run on it. The Board shows how far the work is.", version=ver), work_go=written("Follow the work"),
        work_page=written("See the {name} page", name="<span data-n></span>"),
        ask=written("Not yet on the {name}.", name="<b data-n></b>"),
        ask_body=written("People asked for it on the Board. Add your vote, and you hear when it changes."), ask_go=written("Vote for it"),
        no_go=written("Ask for it on the Board"),
        none=written("We don't know “{name}”.", name="<span data-n></span>"),
        none_body=written("No handheld on our list has that name. Is it one of the R36S's many relatives? Then try the text on its board. For another handheld, see first if somebody asked for it."),
        none_go=written("Look for it on the Board"),
        close=written("Close to it"), also=written("Did you mean another?"),
        s_runs=written("Runs"), s_work=written("In work"), s_not=written("Not yet"))
    where = "".join('<figure>%s<figcaption>%s</figcaption></figure>' % (board_art.svg(k), esc(c)) for k, c in (
        ("v12", I.tr("At the bottom, between the sticks")), ("v21", I.tr("At the top, and small at the bottom")),
        ("y3506", I.tr("Under the speaker"))))
    drawings = "".join('<template id="dv-board-%s">%s</template>' % (k, board_art.svg(k)) for k in board_art.KINDS)
    examples = "".join('<li><button type="button" data-find="%s">%s</button></li>' % (esc(x), esc(x)) for x in EXAMPLES(shown, prints))
    listing = json.dumps(entries(shown, feats, I, work), ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    return TEMPLATE.format(board=BOARD, chips=chips, cards="".join(cards), clones=clones, filters=filters, legend=legend,
                           soon=soon, head=head, body="".join(body), picks=picks, listing=listing, examples=examples, where=where, drawings=drawings,
                           shelf='<img src="%s" width="%d" height="%d" alt="%s">' % (shelf + (words["shelf_alt"],)), **words)


def EXAMPLES(shown, prints):
    """What the field offers to try: the first handheld, the R36S, a clone's print and one of two words"""
    names = [p["short"] for p in shown]
    out = [names[0]] + [n for n in ("R36S",) if n in names] + [x for x in prints if "MB" in x][-1:] + [n for n in names if " " in n and n != names[0]][-1:]
    return out[:4]


TEMPLATE = """<main class="dv">
<section class="dv-find in" aria-labelledby="dv-h">
  <h1 id="dv-h">{h1}</h1>
  <form role="search" class="dv-search" action="/handhelds/">
    <label for="dv-q">{hint}</label>
    <span class="dv-field"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="10.5" cy="10.5" r="6.5"/><path d="m15.5 15.5 5 5"/></svg>
    <input id="dv-q" name="q" type="search" autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false" enterkeyhint="search" placeholder="{placeholder}" aria-describedby="dv-about"></span>
  </form>
  <div class="dv-try"><span>{tries}</span><ul>{examples}</ul></div>
  <p class="dv-about" id="dv-about">{about}</p>
  <div class="dv-answer" id="dv-answer" aria-live="polite" hidden></div>
  <details class="dv-which" id="board"><summary>{which}</summary>
    <div class="dv-which-in">
      <div class="dv-read"><p>{which_body}</p>
        <h2>{clone}</h2><ul><li>{clone_1}</li><li>{clone_2}</li><li>{clone_3}</li></ul></div>
      <div class="dv-where"><h2>{where_h}</h2><div class="dv-where-row">{where}</div>
        <h2>{prints_h}</h2><ul class="dv-prints">{chips}</ul></div>
    </div></details>
</section>
<section class="dv-list" id="devices" aria-labelledby="dv-l">
  <figure class="dv-shelf"><div class="in">{shelf}</div></figure>
  <div class="in">
  <div class="dv-list-head"><div><h2 id="dv-l">{h2}</h2><p class="soft">{h2_soft}</p></div>
    <ul class="chips dv-filter" aria-label="{show}" hidden>{filters}</ul></div>
  <p class="dv-legend">{legend}</p>
  <ul class="dv-cards">{cards}</ul>
  {clones}
  {soon}
  </div>
</section>
<section class="in dv-compare" id="compare" aria-labelledby="dv-c"><h2 id="dv-c">{cmp}</h2><p class="soft" id="dv-cmp" data-all="{cmp_all}">{cmp_soft}</p>
  <div class="dv-picks" hidden>{picks}<label class="dv-check"><input type="checkbox" id="dv-diff" checked> {diff}</label>
  <button type="button" class="dv-plus" id="dv-plus">{add}</button>
  <button type="button" class="dv-whole" id="dv-whole" data-few="{few}">{whole}</button></div>
  <p class="dv-legend dv-legend-table">{legend}</p>
  <div class="dv-table" data-sep="{sep}"><table><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>
  <p class="soft dv-means">{means}<br>{means_untried}</p>
  <p class="dv-same" id="dv-same" hidden>{all_same}</p>
</section>
<template id="dv-t-runs"><h2>{yes}</h2><i data-does></i>
<ol class="dv-steps"><li><p>{step_1}</p><a class="btn go" href="/download/">{step_1_go}</a></li>
<li><p data-plain>{step_2}</p><p data-board>{step_2_board}</p><p data-print>{step_2_print}</p><ul class="dv-rows" data-rows></ul><p class="dv-tip" data-many>{many}</p><p class="dv-tip" data-many-clone>{many_clone}</p><button type="button" class="btn alt" data-open-board>{find_print}</button></li>
<li><p>{step_3}</p></li></ol>
<p class="dv-go"><a class="dv-link" data-page>{page}</a></p></template>
<template id="dv-t-same"><h2>{two}</h2><p data-w></p></template>
<template id="dv-t-work"><h2>{work}</h2><p>{work_body}</p><p class="dv-go"><a class="btn go" data-item>{work_go}</a></p></template>
<template id="dv-t-paged"><h2>{work}</h2><p data-w></p><p class="dv-go"><a class="btn go" data-page>{work_page}</a></p></template>
<template id="dv-t-ask"><h2>{ask}</h2><p>{ask_body}</p><p class="dv-go"><a class="btn go" data-item>{ask_go}</a></p></template>
<template id="dv-t-no"><h2>{ask}</h2><p data-w></p><p class="dv-go"><a class="btn go" href="{board}/new?kind=idea">{no_go}</a></p></template>
<template id="dv-t-none"><h2>{none}</h2><p>{none_body}</p><p class="dv-go"><a class="btn go" data-search>{none_go}</a></p></template>
<template id="dv-t-more"><h3 data-close>{close}</h3><h3 data-also>{also}</h3><ul class="dv-more"></ul></template>
{drawings}
<template id="dv-t-note" data-known="{on_board}">{note}</template>
<template id="dv-t-states"><i data-k="runs">{s_runs}</i><i data-k="work">{s_work}</i><i data-k="ask">{s_not}</i><i data-k="no">{s_not}</i></template>
<script type="application/json" id="dv-names">{listing}</script>
</main>
"""


if __name__ == "__main__":
    import sys

    import blog
    if sys.argv[1:] not in (["--claims"], ["--claims", "--all"]):
        sys.exit("python3 mk/devices_page.py --claims [--all]     make site-claims")
    feats = data()
    lines, fine = site_claims(blog.load_handhelds(blog.load_posts()), feats, "--all" in sys.argv)
    print("\n".join(lines))
    print("\nsite-claims: %d sentences name a handheld and a feature that ZyperOS %s's table does not say Works for; read each. %d more agree with it%s."
          % (len(lines), feats["version"], fine, "" if fine else " (listed above)"))
