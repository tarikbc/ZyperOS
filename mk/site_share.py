"""Which share picture (og:image) each page of zyperos.com has: one row a page.

A link to a page shows a picture, site/og/<language>/<name>.jpg, 1200 x 630,
which tools/site-og.py draws in every language. The home has home.jpg and a
handheld's page its own (site/handhelds/). Every other page has a row here:
PAGES by its address, a book of the docs once for all of its pages, and POSTS
by the post's file name. mk/blog.py, mk/docs.py and mk/site_i18n.py read the
rows for the pages, tools/site-og.py for the pictures, so a new page is one row
and one run of that tool. make check-blog names a page that has only the home's
picture, a row with no page, and a picture that is not drawn.

A picture's words are the page's own: its headline is a text that the page
says already, with its translations, so a row brings no text to translate. A
post's headline is its crumb:, the short name its breadcrumb has. No picture
says a number that the next release changes.

A row's `shows` is handheld:screen, one to three of them: a handheld of
site/devices.json and what tools/i18n-shots.py calls the screen; "off" is a
dark screen, and "all" every handheld the release runs on, at one scale.
A post with a share: line of its own (mk/blog.py) needs no row.

A picture whose screens are a coming release's ends its `shows` with that
release, "@1.1.3": the page keeps the home's picture until site/release.json
says that release is out, and then wears its own. So a picture never shows
what nobody can download yet.

    python3 mk/site_share.py          every row and its picture's name
"""
import html
import json
import re
from collections import namedtuple
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# words: the folder of site/i18n/ whose tables have the headline ("pages",
# "download"...). label: the small line over it, in label_words' tables
Row = namedtuple("Row", "name words headline shows label label_words art")


def row(name, words, headline, shows, label=None, label_words="pages", art=()):
    return Row(name, words, headline, shows, label, label_words, tuple(art))


def docs(name, headline, shows, words="docs/frame"):
    return row(name, words, headline, shows, "Docs", "docs/frame")


# An address that ends in * is every page under it; the longest one wins
PAGES = {
    "/handhelds/": row("handhelds", "pages", "Does ZyperOS run on mine?", "all", "Devices"),
    "/download/": row("download", "download", "Download ZyperOS.", "brick:systems r36s:systems",
                      art=("apple", "windows", "debian", "fedora", "ubuntu", "android")),
    "/fix/": row("fix", "fix", "Your handheld didn’t start?", "r36s:off"),
    "/tip/": row("tip", "tip", "ZyperOS is free.<br>Enjoy it.", "pixel2:systems", art=("zyper",)),
    "/blog/": row("blog", "pages", "ZyperOS Blog", "brick:systems pixel2:systems r36s:systems"),
    "/docs/": docs("docs", "Build for ZyperOS", "pixel2:systems brick:systems", "docs/home"),
    "/docs/system/*": docs("docs-system", "How ZyperOS works", "pixel2:systems"),
    "/docs/porting/*": docs("docs-porting", "Port to a handheld", "all"),
    "/docs/contributing/*": docs("docs-contributing", "Contribute", "brick:systems"),
    "/docs/reference/*": docs("docs-reference", "Reference", "r36s:systems"),
}

# A post's file name in site/blog/ -> what its picture shows
POSTS = {
    "about-zyperos": "brick:systems",
    "customize-zyperos": "pixel2:theme @1.1.3",
    "thanks-eric": "pixel2:systems",
    "try-zyperos-on-mac": "pixel2:systems",
    "zyperos-1-1-2": "brick:systems g350:systems rg35xxsp:systems",
    "zyperos-add-games": "brick:hare @1.1.3",
    "zyperos-battery-care": "pixel2:charging @1.1.3",
    "zyperos-bios-files": "r36s:storage-bios @1.1.3",
    "zyperos-board": "pixel2:report-what @1.1.3",
    "zyperos-borders-and-overlays": "pixel2:border @1.1.3",
    "zyperos-box-art": "brick:downloads @1.1.3",
    "zyperos-controls-and-saves": "r36s:controls-hotkeys @1.1.3",
    "zyperos-developer-mode": "pixel2:dev-page @1.1.3",
    "zyperos-guide": "r36s:systems pixel2:systems",
    "zyperos-license-record": "r36s:systems",
    "zyperos-manage-storage": "r36s:storage @1.1.3",
    "zyperos-music-video": "pixel2:nowplaying-cassette @1.1.3",
    "zyperos-nintendo-ds": "brick:shelf @1.1.3",
    "zyperos-player-2": "brick:player2-hotspot @1.1.3",
    "zyperos-portmaster": "r36s:ports @1.1.3",
    "zyperos-retroachievements": "brick:cheevos @1.1.3",
    "zyperos-sync": "brick:sync r36s:sync @1.1.3",
    "zyperos-systems-and-folders": "r36s:systems",
    "zyperos-wifi-adapter": "g350:hotspot @1.1.3",
}


def numbers(version):
    return [int(n) for n in version.split(".")]


def waits(shows):
    """The release a picture waits for, or None when it can be shown"""
    release = shows.partition("@")[2].strip()
    latest = json.loads((ROOT / "site" / "release.json").read_text(encoding="utf-8"))["latest"]
    return release if release and numbers(release) > numbers(latest) else None


def row_of(address):
    if address in PAGES:
        return PAGES[address]
    under = [a for a in PAGES if a.endswith("*") and address.startswith(a[:-1])]
    return PAGES[max(under, key=len)] if under else None


def page_row(address):
    """The row of an English address of the site (/docs/system/card/), or None
    when it has none or its picture waits for a release"""
    r = row_of(address)
    return None if r and waits(r.shows) else r


def post_ready(slug):
    """A post has a row, and its picture can be shown"""
    return slug in POSTS and not waits(POSTS[slug])


def plain(headline):
    """A headline in one line, as a picture's alt has it"""
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", headline))).strip()


def wear(page, address, folder, words):
    """A page made from its own HTML file (mk/site_i18n.py's PAGES), whose
    og lines name the home's picture, with its own. words: its table"""
    r = page_row(address)
    if not r:
        return page
    alt = html.escape(plain(words.get(r.headline) or r.headline), quote=True)
    page = page.replace("/og/%s/home.jpg" % (folder or "en"), "/og/%s/%s.jpg" % (folder or "en", r.name))
    return re.sub(r'(<meta (?:property="og|name="twitter):image:alt" content=")[^"]*(")',
                  lambda m: m[1] + alt + m[2], page)


def problems(pictures, addresses, posts):
    """pictures: {a page's English address: its picture's name}. addresses:
    every page's. posts: the posts' file names. A line for each page with no
    picture of its own, and for each row that no page has"""
    out = []
    for address, name in sorted(pictures.items()):
        if name == "home" and address != "/":
            post = re.fullmatch(r"/blog/([^/]+)/", address)
            r = row_of(address)
            if waits(POSTS.get(post[1], "") if post else r.shows if r else ""):
                continue
            out.append("%s is shared with the home's picture: give it a row in %s of mk/site_share.py, then run tools/site-og.py"
                       % (address, "POSTS" if post else "PAGES"))
    for a in PAGES:
        if a.endswith("*") and not any(p.startswith(a[:-1]) for p in addresses) or not a.endswith("*") and a not in addresses:
            out.append("mk/site_share.py: no page has the address %s" % a)
    for slug in POSTS:
        if slug not in posts:
            out.append("mk/site_share.py: no post site/blog/%s.html" % slug)
    names = [r.name for r in PAGES.values()] + list(POSTS)
    out += ["mk/site_share.py: two rows for the picture %s" % n for n in sorted(set(names)) if names.count(n) > 1]
    return out


if __name__ == "__main__":
    for a, r in PAGES.items():
        print("%-24s %-28s %s" % (a, r.name, r.shows))
    for slug, shows in POSTS.items():
        print("%-24s %-28s %s" % ("/blog/", slug, shows))
