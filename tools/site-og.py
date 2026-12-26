#!/usr/bin/env python3
"""zyperos.com's share pictures (og:image, 1200 x 630), in every language.

    python3 tools/i18n-shots.py --device pixel2 --keep SHOTS/pixel2 systems nowplaying-cassette
    ... the same for each handheld of site/devices.json
    python3 tools/site-og.py --shots SHOTS [--lang pt-BR] [--out DIR] [NAME ...]
    python3 tools/site-og.py --list [NAME ...]      the frames those pictures show

Writes site/og/<language>/<NAME>.jpg: home, one for each row of
mk/site_share.py (which page has which picture, and what it shows), one
for each handheld's page (site/handhelds/<NAME>.html), with its name and that
handheld, and one for each post with a share: line (site/blog/<NAME>.html: the
shots its Brick, its Pixel 2 and its R36S show). tools/site-og.html lays it out.
Its words are the site's own: the headline from site/i18n/<code>.json, and the
line under it from site/i18n/pages/<code>.json (LINE in mk/blog.py). A row's
headline is a text its page has already, so no picture has words of its own.
--out draws into another folder: a sample to look at before it is the site's.

Needs Google Chrome (CHROME= names another) and ImageMagick's magick. Run it
again when a poster, the home or one of those words changes, and commit what
it writes: Cloudflare Pages' build has neither tool. make check-blog fails
when a page's picture is missing in a language."""
import argparse, html, json, math, os, subprocess, sys, tempfile, urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "mk"))
import blog  # noqa: E402
import devices_page  # noqa: E402
import site_i18n  # noqa: E402
import site_share  # noqa: E402

CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
HEADLINE = "Pick up.<br>Play on."
DEVICES = {d["id"]: d for d in json.loads((ROOT / "site/devices.json").read_text(encoding="utf-8"))["devices"]}


def said(folder, code, text):
    if code == "en":
        return text
    words = json.loads((ROOT / "site/i18n" / folder / (code + ".json")).read_text(encoding="utf-8"))
    return words[text]


class Frames:
    """What a picture asks for, noted and not looked for: --list"""

    def __init__(self):
        self.asked = []


def device(id, shots, code, shot, x, y, w):
    if id not in DEVICES:
        sys.exit("site-og: no handheld %s in site/devices.json" % id)
    m = DEVICES[id]["model"]
    # Whose screens it shows: a board of the R36S's own shows the R36S's, as on the home page
    wears = DEVICES[id].get("captures") or id
    if isinstance(shots, Frames):
        shots.asked.append((wears, shot))
        return {}
    if shot == "off":
        (a, b, _, d) = m["screen_px"]
        return {"poster": m["poster"], "poster_px": m["poster_px"], "screen_px": m["screen_px"], "screen": None,
                "wide": (b[0] - a[0]) / (d[1] - a[1]) > 1.5, "x": x, "y": y, "w": w}
    screen = shots / wears / code / (shot + ".png")
    if not screen.is_file():
        sys.exit("site-og: no %s (tools/i18n-shots.py --device %s --keep %s %s)" % (screen, wears, shots / wears, shot))
    (a, b, _, d) = m["screen_px"]
    return {"poster": m["poster"], "poster_px": m["poster_px"], "screen_px": m["screen_px"], "screen": screen.as_uri(),
            "wide": (b[0] - a[0]) / (d[1] - a[1]) > 1.5, "x": x, "y": y, "w": w}


# Where a row's handhelds stand, by how many it shows: x, y and width of each
TWO = ((606, 40, 330), (842, 150, 336))
THREE = ((600, 26, 290), (900, 26, 280), (752, 306, 290))
# The group's place in its picture
LEFT, RIGHT, TOP, BOTTOM = 592, 1188, 16, 616
# The group's rows, back to front, each about as wide as the others. A white
# body stands beside a dark or colored one and at no end of a row: at an end
# it is lost on the light ground. One that is not named here gets a place from rows().
GROUP = (("r36splus", "r36ultra", "rg35xxsp", "brickpro", "rgb20s"),
         ("brick", "r36s", "r36h", "r36xx", "g350"),
         ("smartpro", "pixel2", "smartpros"))
# How the group fans out: a row's ends lean by so many degrees and hang so many pixels lower than its middle
FAN = ((12, 32), (8, 16), (4, 6))
OVER = 1.11  # the widest row's handhelds side by side, by the place's width: how far they lie on each other
LAP = 8      # how far a row goes over the one behind it


def one(id):
    """A handheld alone, as on its own page's picture: x, y, width"""
    pw, ph = DEVICES[id]["model"]["poster_px"]
    w = min(570, round(540 * pw / ph))
    return 1180 - w if pw > ph else 890 - w // 2, 315 - round(w * ph / pw / 2), w


def body(id):
    """Where a poster's handheld is in it, without the empty edge: x, y, width, height"""
    said = subprocess.run(["magick", str(ROOT / "design/handhelds" / DEVICES[id]["model"]["poster"]), "-alpha", "extract", "-threshold", "16%",
                           "-format", "%@", "info:"], stdout=subprocess.PIPE, text=True, check=True).stdout
    w, h, x, y = (int(n) for n in said.replace("x", "+").split("+"))
    return x, y, w, h


def rows(size):
    """GROUP's rows with the handhelds in size (id -> width, height), and a
    place for one GROUP does not name: a wide one beside the wide one of the
    middle row, another in the narrowest row. The widest row then gives its
    narrowest upright ones away, never one at its ends, while that makes it narrower."""
    out = [[i for i in r if i in size] for r in GROUP]
    new = [i for i in size if not any(i in r for r in GROUP)]
    across = lambda r: sum(size[i][0] for i in r)
    wide = lambda i: size[i][0] > size[i][1]
    for i in new:
        r = out[1] if wide(i) else min(out, key=across)
        r.insert(next((k + 1 for k, other in enumerate(r) if wide(i) and wide(other)), len(r) // 2), i)
    while new:
        most, least = max(out, key=across), min(out, key=across)
        may = sorted((i for i in most[1:-1] if not wide(i)), key=lambda i: size[i][0])
        if not may or across(least) + size[may[0]][0] >= across(most):
            break
        most.remove(may[0])
        least.insert(len(least) // 2, may[0])
    return out


def places(size):
    """The group: every handheld at one scale (a poster's pixels are the same
    length on each), in rows that lie on each other like a fan, each one's
    middle on top. id -> the center's x and y, the lean in degrees; back to front; and the scale."""
    table = rows(size)
    scale = min((RIGHT - LEFT) * OVER / max(sum(size[i][0] for i in r) for r in table),
                (BOTTOM - TOP) * .99 / sum(max(size[i][1] for i in r) for r in table))
    out, reach, y = [], {}, 0
    for n, (row, (lean, hang)) in enumerate(zip(table, FAN)):
        at = [2 * k / (len(row) - 1) - 1 for k in range(len(row))]  # -1 to 1 along the row
        for i, u in zip(row, at):
            a, w, h = math.radians(abs(lean * u)), size[i][0] * scale / 2, size[i][1] * scale / 2
            reach[i] = w * math.cos(a) + h * math.sin(a), h * math.cos(a) + w * math.sin(a)
        tall = max(size[i][1] for i in row) * scale
        step, x = (RIGHT - LEFT - 2 * sum(reach[i][0] for i in row)) / (len(row) - 1), LEFT
        for i, u in zip(row, at):
            high = size[i][1] * scale
            # A low one among tall ones stands higher, so no hole is left over it; the front row's small one goes up to it
            up = (tall - high) * .62 if tall - high > tall * .25 else tall * .17 if row is table[-1] and size[i][0] < size[i][1] else 0
            out.append(((n, -abs(u), u), i, x + reach[i][0], y + tall - high / 2 + hang * u * u - up, lean * u))
            x += 2 * reach[i][0] + step
        y += tall - LAP
    middle = (min(y - reach[i][1] for _, i, _, y, _ in out) + max(y + reach[i][1] for _, i, _, y, _ in out)) / 2
    return {i: (x, y + (TOP + BOTTOM) / 2 - middle, turn) for _, i, x, y, turn in sorted(out)}, scale


def group(show, listed):
    """Every handheld with a model that the release runs on"""
    own = {p["own"] or p.get("device") for p in devices_page.listed(blog.load_handhelds(blog.load_posts()), devices_page.data())}
    ids = [d["id"] for d in DEVICES.values() if d["id"] in own and not d.get("test")]
    if listed:
        return [show(i, "systems", 0, 0, 0) for i in ids]
    bodies = {i: body(i) for i in ids}
    at, scale = places({i: b[2:] for i, b in bodies.items()})
    out = []
    for i, (x, y, turn) in at.items():
        left, top, w, h = bodies[i]
        out.append(dict(show(i, "systems", round(x, 2), round(y, 2), round(DEVICES[i]["model"]["poster_px"][0] * scale, 2)),
                        turn=round(turn, 2), center=[left + w / 2, top + h / 2]))
    return out


def stand(shows, show, listed):
    """A row's handhelds in their places, and where its words must end"""
    shows = shows.partition("@")[0].strip()  # the release its screens wait for
    if shows == "all":
        return dict(edge=LEFT - 16, devices=group(show, listed))
    each = [s.split(":") for s in shows.split()]
    if not 1 <= len(each) <= 3:
        sys.exit("site-og: one to three handhelds in a row, not %r" % shows)
    places = [one(each[0][0])] if len(each) == 1 else TWO if len(each) == 2 else THREE
    # Never into the handheld, and no wider than the words of the other pictures
    return dict(edge=min(places[0][0] - 16, 600), devices=[show(id, shot, *place) for (id, shot), place in zip(each, places)])


def pictures(shots, code):
    """name -> what tools/site-og.html draws, as a function: a picture that is not asked for needs no frames"""
    base = {"lang": code, "headline": said("", code, HEADLINE), "line": said("pages", code, blog.LINE)[len("ZyperOS. "):]}
    listed = isinstance(shots, Frames)
    show = lambda id, shot, x, y, w: device(id, shots, code, shot, x, y, w)
    yield "home", lambda: dict(base, edge=584, devices=[show("smartpros", "systems", 600, 14, 580),
                                                show("rg35xxsp", "nowplaying-cassette", 590, 196, 310),
                                                show("r36s", "systems", 742, 262, 290),
                                                show("pixel2", "nowplaying-cassette", 890, 300, 300)])
    for r in site_share.PAGES.values():
        yield r.name, lambda: dict(base, wrap=True, headline=said(r.words, code, r.headline), art=r.art,
                                   label=r.label and said(r.label_words, code, r.label), **stand(r.shows, show, listed))
    posts = blog.load_posts()
    for post in posts:
        if post["slug"] in site_share.POSTS and not post.get("share"):
            yield post["slug"], lambda: dict(base, wrap=True, headline=html.escape(said("blog/" + post["slug"], code, post["crumb"])), art=(),
                                             label=said("pages", code, blog.TOPICS[post["topic"]][0]),
                                             **stand(site_share.POSTS[post["slug"]], show, listed))
            continue
        if post.get("share"):
            brick, pixel2, r36s = post["share"].split()
            yield post["slug"], lambda: dict(base, label=post["crumb"], headline=said("pages", code, post["share_headline"]), edge=584,
                                     devices=[show("brick", brick, 600, 26, 290), show("pixel2", pixel2, 900, 26, 280),
                                              show("r36s", r36s, 752, 306, 290)])
    for page in blog.load_handhelds(posts):
        # A handheld with no model of its own shows none, as on its page
        id = page.get("device") or page.get("case")
        # Its picture was drawn with its model, whose screen's corners come with its line in site/devices.json
        if page.get("poster"):
            continue
        if not id:
            yield page["slug"], lambda: dict(base, label=page["name"], edge=1160, devices=[])
            continue
        pw, ph = DEVICES[id]["model"]["poster_px"]
        w = min(570, round(540 * pw / ph))
        x = 1180 - w if pw > ph else 890 - w // 2
        yield page["slug"], lambda: dict(base, label=page["name"], edge=min(x - 20, 660),
                                 devices=[show(id, "systems", x, 315 - round(w * ph / pw / 2), w)])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--list", action="store_true", help="only say the frames that the pictures show, HANDHELD SCREEN a line")
    ap.add_argument("--out", type=Path, default=ROOT / "site" / "og", help="another folder for the pictures than site/og")
    ap.add_argument("--shots", type=Path, help="tools/i18n-shots.py's frames: SHOTS/<handheld>/<code>/<shot>.png")
    ap.add_argument("--lang", action="append", help="only this language (its code)")
    ap.add_argument("name", nargs="*", help="only these pictures")
    a = ap.parse_args()
    names = {name for name, _ in pictures(Frames(), "en")}
    for name in a.name:
        if name not in names:
            sys.exit("site-og: no picture %s (mk/site_share.py has a row for each page)" % name)
    if a.list:
        frames = Frames()
        for name, what in pictures(frames, "en"):
            if not a.name or name in a.name:
                what()
        print("\n".join("%s %s" % f for f in sorted(set(frames.asked)) if f[1] != "off"))
        return
    if not a.shots:
        ap.error("--shots is needed to draw")
    with tempfile.TemporaryDirectory() as tmp:
        for lang in site_i18n.LANGS:
            if a.lang and lang["code"] not in a.lang:
                continue
            for name, what in pictures(a.shots.resolve(), lang["code"]):
                if a.name and name not in a.name:
                    continue
                png, out = Path(tmp) / "og.png", a.out.resolve() / (lang["dir"] or "en") / (name + ".jpg")
                png.unlink(missing_ok=True)
                drawn = what()
                url = (ROOT / "tools/site-og.html").as_uri() + "#" + urllib.parse.quote(json.dumps(drawn))
                # The group's small, leaning screens are drawn at twice the size, for even edges
                size = "2" if any("turn" in d for d in drawn["devices"]) else "1"
                subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--allow-file-access-from-files",
                                "--force-device-scale-factor=" + size, "--virtual-time-budget=8000", "--user-data-dir=" + tmp + "/profile",
                                "--window-size=1200,630", "--screenshot=" + str(png), url],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
                if not png.is_file():
                    sys.exit("site-og: Chrome drew nothing for %s in %s" % (name, lang["code"]))
                out.parent.mkdir(parents=True, exist_ok=True)
                subprocess.run(["magick", str(png), *(["-filter", "Lanczos", "-resize", "1200x630"] if size == "2" else []), "-strip", "-sampling-factor", "4:4:4", "-interlace", "JPEG", "-quality", "86", str(out)], check=True)
                print("site-og:", out)


if __name__ == "__main__":
    main()
