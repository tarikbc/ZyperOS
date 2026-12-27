#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check-site-videos: the home page's YouTube part, in every language, is what site/videos.json
says, and mk/site_videos.py chooses the four quotes and orders the list as its first lines tell.

It builds the site and reads the ten pages as a browser would, with its own count of who stands
where, then gives the choice made-up channels. Python's standard library only.
"""
import json
import subprocess
import sys
import tempfile
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "mk"))
import blog_i18n  # noqa: E402
import site_videos  # noqa: E402

bad = []


def same(what, got, want):
    if got != want:
        bad.append(f"{what}:\n    has   {got}\n    wants {want}")


class Part(HTMLParser):
    """The part's links, quotes and translations, in the page's order"""

    def __init__(self):
        super().__init__()
        self.depth, self.tags, self.zone, self.text, self.seen = 0, [], "", None, 0
        self.links = {"big": [], "small": [], "list": []}
        self.quotes, self.translations, self.pictures, self.tokens = [], [], [], 0

    def handle_comment(self, data):
        self.tokens += data == "videos"

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        kind = a.get("class", "").split()
        if tag == "section":
            self.depth = 1 if "yt-section" in kind else 0
            self.seen += self.depth
        if not self.depth:
            return
        self.zone = {"yt-big": "big", "yt-small": "small", "yt-all": "list", "yt-pop": ""}.get(kind[0] if kind else "", self.zone)
        if tag == "a" and self.zone:
            self.links[self.zone].append(a)
        elif tag == "img" and a.get("src"):
            self.pictures.append(a["src"])
        elif tag == "blockquote":
            self.quotes.append([a.get("lang"), ""])
            self.text = self.quotes[-1]
        elif tag == "p" and "yt-tr" in kind:
            self.translations.append([len(self.quotes) - 1, ""])
            self.text = self.translations[-1]

    def handle_endtag(self, tag):
        if tag == "section":
            self.depth = 0
        if tag in ("blockquote", "p"):
            self.text = None

    def handle_data(self, data):
        if self.text is not None:
            self.text[1] += data


def expected(d, code):
    """The channels in the page's order, counted in a second way: one after another, the best that is left"""
    left, order = list(d["channels"]), []
    most = {c["id"]: max([v["views"] for v in d["videos"] if v["channel"] == c["id"]], default=0) for c in left}
    while left:
        own = [c for c in left if c["language"] == code] or left
        size = max(c["subscribers"] for c in own)
        order.append(max((c for c in own if c["subscribers"] == size), key=lambda c: most[c["id"]]))
        left.remove(order[-1])
    by_views = [[v for v in sorted(d["videos"], key=lambda v: -v["views"]) if v["channel"] == c["id"]] for c in order]
    four = [next(v["id"] for v in own if v["quote"]) for own in by_views if any(v["quote"] for v in own)][:4]
    return four, [v["id"] for own in by_views for v in own]


def pages(d, out):
    videos = {v["id"]: v for v in d["videos"]}
    for L in blog_i18n.LANGS:
        code, name = L["code"], f"/{L['dir']}" if L["dir"] else "/"
        p = Part()
        p.feed((out / L["dir"] / "index.html").read_text(encoding="utf-8"))
        four, every = expected(d, code)
        same(f"{name} parts, tokens left", (p.seen, p.tokens), (1, 0))
        starts = [max(0, videos[i]["quote"]["second"] - 5) for i in four]
        address = lambda i, at: f"https://www.youtube.com/watch?v={i}" + (f"&t={at}s" if at else "")
        got = p.links["big"] + p.links["small"]
        same(f"{name} quotes' links", [a["href"] for a in got], [address(i, at) for i, at in zip(four, starts)])
        same(f"{name} quotes' popups", [(a.get("data-yt"), a.get("data-at")) for a in got],
             [(i, str(at)) if videos[i]["embed"] else (None, None) for i, at in zip(four, starts)])
        same(f"{name} quotes", [tuple(q) for q in p.quotes], [(videos[i]["language"], f"“{videos[i]['quote']['text']}”") for i in four])
        word = site_videos.Page(d, blog_i18n.Lang(L), str).words["Translation"]
        same(f"{name} translations", [tuple(t) for t in p.translations],
             [(n, f"{word} {videos[i]['quote']['translations'][code]}") for n, i in enumerate(four) if videos[i]["language"] != code])
        froms = [videos[i].get("start", 0) for i in every]
        same(f"{name} list", [a["href"] for a in p.links["list"]], [address(i, at) for i, at in zip(every, froms)])
        same(f"{name} list's popups", [(a.get("data-yt"), a.get("data-at")) for a in p.links["list"]],
             [(i, str(at)) if videos[i]["embed"] else (None, None) for i, at in zip(every, froms)])
        for src in {s.split("?")[0] for s in p.pictures} | {a["data-face"].split("?")[0] for a in got if "data-face" in a}:
            if not (out / src.lstrip("/")).is_file():
                bad.append(f"{name}: {src} is not in the site")


def choice():
    """The rule on made-up channels: a name, a language, its subscribers, and its videos (views, a quote or none)"""
    def data(*channels):
        return {"channels": [{"id": n, "language": code, "subscribers": size} for n, code, size, _ in channels],
                "videos": [{"id": f"{n}{i}", "channel": n, "views": views, "quote": quote or None}
                           for n, _, _, videos in channels for i, (views, quote) in enumerate(videos)]}

    def rows(what, d, code, four, every=None):
        same(what, [v["id"] for v in site_videos.shown(d, code)], four)
        same(what + ", the second count", expected(d, code)[0], four)
        if every:
            same(what + ", the list", [v["id"] for v in site_videos.listed(d, code)], every)
            same(what + ", the list, the second count", expected(d, code)[1], every)

    # As on the day the rule was made: Portuguese P, Q, R; English S, C; French A, with no quote
    P, Q, R = ("P", "pt-BR", 115000, [(30000, 0), (17000, 1)]), ("Q", "pt-BR", 16900, [(4900, 1)]), ("R", "pt-BR", 5630, [(11500, 1), (5900, 0)])
    S, C, A = ("S", "en", 11600, [(9400, 1)]), ("C", "en", 737, [(47, 1)]), ("A", "fr", 41, [(1200, 0)])
    today = data(P, Q, R, S, C, A)
    rows("English: its own two, then the biggest", today, "en", ["S0", "C0", "P1", "Q0"], ["S0", "C0", "P0", "P1", "Q0", "R0", "R1", "A0"])
    rows("Portuguese: its own three, then the biggest", today, "pt-BR", ["P1", "Q0", "R0", "S0"], ["P0", "P1", "Q0", "R0", "R1", "S0", "C0", "A0"])
    rows("German, with no channel: by size", today, "de", ["P1", "Q0", "S0", "R0"], ["P0", "P1", "Q0", "S0", "R0", "R1", "C0", "A0"])
    rows("French: a channel with no quote has no place, and leads the list", today, "fr", ["P1", "Q0", "S0", "R0"],
         ["A0", "P0", "P1", "Q0", "S0", "R0", "R1", "C0"])
    rows("a channel once, with its most viewed quote", data(("P", "pt-BR", 9, [(5, 1), (8, 1), (9, 0)]), S), "de", ["S0", "P1"], ["S0", "P2", "P1", "P0"])
    T, U = ("T", "en", 500, [(10, 1), (3, 1)]), ("U", "en", 500, [(20, 1), (2, 1)])
    for order in ((T, U), (U, T)):
        rows("as many subscribers: views decide, a channel stays together", data(*order), "de", ["U0", "T0"], ["U0", "U1", "T0", "T1"])


d = site_videos.load()
choice()
with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp) / "site"
    subprocess.run(["sh", str(ROOT / "mk/site.sh"), str(out)], check=True, stdout=subprocess.DEVNULL)
    pages(d, out)
if bad:
    sys.exit("check-site-videos: the page and site/videos.json differ (mk/site_videos.py)\n  " + "\n  ".join(bad))
print(f"check-site-videos: ok, {len(blog_i18n.LANGS)} pages have the quotes and the {len(d['videos'])} videos of site/videos.json")
