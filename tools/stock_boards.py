"""What an R36S board's stock device tree says, for the installers' "Read my
stock card": one line of facts for each board of the installer's list, read
from the overlays and trees ZyperOS's card has for them, and the test trees
both installers' readers are held to.

tools/installer-data.py writes them (make installer-data) and checks them
(make check-installer-data):

  installer/src-tauri/src/stock-boards.json          the desktop installer's
  installer-data.json's r36s.stock                   the Android app's
  installer/src-tauri/testdata/stock-trees.json      the test trees

A player's stock tree names, for its board, the panel's commands, reset, power
and enable lines, the volume keys, the sticks' enable line and the speaker's
amplifier. The same facts are in this repository for every board the card can
drive: plastron's board/r36s/overlays/panel-*.dts and clone-*.dts, over
ZyperOS's three trees (board/r36s/dts). They are read here from those, so an
overlay that changes changes its line, and nothing of a panel is typed by hand.

Boards whose lines are the same share one: the tree cannot tell them apart, and
the installers show them all.
"""
import hashlib
import importlib.util
import json
import os
import re
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BOARD = "plastron/buildroot/board/r36s"
DESKTOP = "installer/src-tauri/src/stock-boards.json"
VECTORS = "installer/src-tauri/testdata/stock-trees.json"

# A board whose own panel no overlay has, on another board's by its row: its
# stock tree's commands are this overlay's, on the genuine board's lines.
# R36S-Y02's ST7703 (r36s.rs: the B6 and C1 values it has of its own) is the
# one R36S-V12 Variant 2's Panel 1 has
OWN_INIT = {"y02": "clone-v2p1"}

# Boards whose stock trees don't agree on the speaker, nor on which of the
# panel's two modes is the native one: neither is compared, which leaves these
# two alike (panel, lines, power, sticks), and the installers show both. Trees
# for each are about with the amplifier's line, without it, and with it on the
# headphone output, and R36S-V12 Variant 1 Panel 8 A's own is wrong about it
# (r36s-panel.py, SPEAKER_FROM_SPKO and STOCK_LINK). One V12 Variant 1's tree
# named no amplifier, and read as the G80C's
TREES_DISAGREE = ("v1p8a", "g80p8")

# A board whose stock tree's native mode is not the one its overlay has, and
# the overlay that has it. R36S-V12 Type 2 Panel 1 with the amplifier has the
# panel, lines, power and sticks of the two above. Its tree names the
# amplifier on the headphone output and the 58.5 Hz mode as the native one,
# which no other tree here has together: with both, the tree is this board's.
# With that amplifier and another native mode, which is how dArkOSen-R36S has
# Variant 1 Panel 8 A, the installers show all three
NATIVE_MODE = {"t2p1a": "clone-v1p8a"}

# The Y3506's boards on Panel 2 are told apart by the headphone line: ssp2's
# has its own, and the 2548's and the V06's are one (the V06's tree is the
# 2548's but for names, the charge light and the slots' speeds), so a tree
# with that line shows both


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return re.sub(r"/\*.*?\*/", "", f.read(), flags=re.S)


def panel_script():
    """plastron/scripts/r36s-panel.py, which made the overlays: its names for
    a stock tree's parts are the ones the installers look for"""
    spec = importlib.util.spec_from_file_location("r36s_panel", os.path.join(ROOT, "plastron/scripts/r36s-panel.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def fail(why):
    raise SystemExit("stock_boards: " + why)


def node(text, head):
    """The first node opened by `head`: what is inside its braces, or None"""
    m = re.search(r"(?:^|\s)" + head + r"\s*\{", text)
    if not m:
        return None
    depth = 1
    for i in range(m.end(), len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if not depth:
            return text[m.end():i]
    fail("a node that does not end: " + head)


def line(body, prop):
    """A property's one GPIO, "gpio3 PC0 low" (low: active low), or None"""
    m = re.search(r"(?:^|\s)%s\s*=\s*<&gpio(\d) (\w+) (\w+)>;" % re.escape(prop), body or "")
    if not m:
        return None
    pin = m.group(2)
    if pin.startswith("RK_P"):
        pin = "ABCD".index(pin[4]) * 8 + int(pin[5:])
    low = {"GPIO_ACTIVE_LOW": 1, "GPIO_ACTIVE_HIGH": 0}.get(m.group(3), m.group(3))
    return line_name(int(m.group(1)), int(pin), int(low))


def line_name(bank, pin, low):
    return "gpio%d P%s%d %s" % (bank, "ABCD"[pin // 8], pin % 8, "low" if low else "high")


def supply(body):
    m = re.search(r"\svdd-supply = <&(\w+)>;", body or "")
    return m and m.group(1)


def on(body):
    return body is not None and 'status = "okay"' in body


def commands(overlay):
    """An overlay's panel commands, [(bytes, wait)], and its mode as the
    installers write one: "29000 640,46,2,44 480,165,2,14" """
    text = read("%s/overlays/%s.dts" % (BOARD, overlay))
    general = re.findall(r'"G ([^"]*)"', text)
    mode = re.findall(r'"M clock=(\d+) horizontal=([\d,]+) vertical=([\d,]+) default=1"', text)
    init = [(bytes.fromhex(s), int(w or "0", 16))
            for s, w in re.findall(r'"I seq=([0-9a-f]+)(?: wait=([0-9a-f]+))?"', text)]
    if len(general) != 1 or " lanes=4 " not in general[0] or len(mode) != 1 or not init \
            or len(init) != len(re.findall(r'"I ', text)):
        fail("%s.dts's panel is not one this reads" % overlay)
    return init, " ".join(mode[0])


def init_sum(init):
    """The commands' own bytes, each after its length, the waits left out: a
    board's overlay may wait otherwise than its stock tree"""
    return hashlib.sha256(b"".join(bytes([len(b)]) + b for b, _ in init)).hexdigest()


def genuine(panel_line, overlay, init_of):
    """A board on the R36S's own tree: the lines are that tree's"""
    common = read(BOARD + "/dts/rk3326-gameconsole-r3xs.dtsi")
    r36s = read(BOARD + "/dts/rk3326-gameconsole-r36s.dts")
    text = read("%s/overlays/%s.dts" % (BOARD, overlay))
    if "-gpios" in text or "-supply" in text:
        fail("%s.dts has lines of its own" % overlay)
    keys = node(common, "gpio-keys-vol")
    panel = node(common, r"internal_display: panel@0")
    if not re.search(r"\s%s: LDO_REG8\s*\{" % supply(node(common, "&internal_display")), common):
        fail("the genuine tree's panel is not on LDO_REG8")
    return {
        "init": init_sum(commands(init_of)[0]),
        "volume": "%s, %s" % (line(node(keys, "button-volume-up"), "gpios"), line(node(keys, "button-vol-down"), "gpios")),
        "reset": line(panel, "reset-gpios"),
        "power": "LDO_REG8",
        "enable": "none",
        "sticks": line(r36s, "amux-en-gpios"),
        "sound": None,
        "mode": commands(overlay)[1] if init_of == overlay else None,
        "native": False,
        "jack": None,
    }


def clone(overlay):
    """A board on the clone tree: its overlay names its own lines"""
    text = read("%s/overlays/%s.dts" % (BOARD, overlay))
    tree = read(BOARD + "/dts/rk3326-gameconsole-r36s-clone-zyperos.dts")
    ee = read(BOARD + "/dts/rk3326-gameconsole-eeclone.dts")
    if not on(node(tree, "&adc_keys")):
        fail("the clone tree's volume keys are not on the ADC")
    panel = node(text, "&internal_display")
    rail = supply(panel)
    if rail == "vcc18_lcd0":
        power = line(node(text, "&vcc18_lcd0"), "gpio")
    elif rail and re.search(r"\s%s: LDO_REG8\s*\{" % rail, ee):
        power = "LDO_REG8"
    else:
        fail("%s.dts's panel is on %s" % (overlay, rail))
    amp = line(node(text, "&spk_amp"), "enable-gpios")
    cards = [c for c in ("amplified", "classd-amp", "simple") if on(node(text, r"&\{/rk817-sound-%s\}" % c))]
    if len(cards) != 1 or (cards[0] == "simple") == bool(amp):
        fail("%s.dts's sound is not one this reads" % overlay)
    init, mode = commands(overlay)
    board = overlay[len("clone-"):]
    unsure = board in TREES_DISAGREE
    if board in NATIVE_MODE:
        other, mode = commands(NATIVE_MODE[board])
        if other != init:
            fail("%s's panel is not %s's" % (NATIVE_MODE[board], overlay))
    return {
        "init": init_sum(init),
        "volume": "ADC",
        "reset": line(panel, "reset-gpios"),
        "power": power,
        "enable": "none",
        "sticks": line(node(text, "&joypad"), "amux-en-gpios"),
        # From the headphone output, or from the RK817's own class D
        "sound": None if unsure else (amp or "none") + (", headphone output" if cards == ["amplified"] else ""),
        "mode": None if unsure else mode,
        "native": board in NATIVE_MODE,
        "jack": None,
    }


def y3506(overlay):
    """A board on the Y3506 tree. Its sound is not compared: the stock trees
    for one printed board disagree on it, and the panel's supply is always on
    and named in some of them only"""
    text = read("%s/overlays/%s.dts" % (BOARD, overlay))
    tree = read(BOARD + "/dts/rk3326-gameconsole-r36s-y3506-zyperos.dts")
    init, mode = commands(overlay)
    jack = line(text, "simple-audio-card,hp-det-gpios")
    return {
        "init": init_sum(init),
        "volume": "%s, %s" % (line(node(tree, r"&\{/gpio-keys-vol/button-volume-up\}"), "gpios"),
                              line(node(tree, r"&\{/gpio-keys-vol/button-vol-down\}"), "gpios")),
        # The R36S's own, which that tree keeps
        "reset": line(node(read(BOARD + "/dts/rk3326-gameconsole-r3xs.dtsi"), "internal_display: panel@0"), "reset-gpios"),
        "power": None,
        "enable": line(node(tree, "&internal_display"), "enable-gpios"),
        "sticks": line(tree, "amux-en-gpios"),
        "sound": None,
        "mode": mode,
        # Its overlays have their stock tree's native mode (r36s-panel.py)
        "native": True,
        "jack": jack,
    }


MAY_BE_NONE = {"power", "sound", "mode", "jack"}


def rows(boards):
    """The boards' facts, the boards that share every one of them together"""
    out = []
    for b in boards:
        if not b["panel"] and not b["clone"]:
            continue
        if b["panel"]:
            overlay = "panel-" + b["panel"]
            facts = genuine(b, overlay, OWN_INIT.get(b["id"], overlay))
        else:
            overlay = "clone-" + b["clone"]
            y = "y3506" in read("%s/overlays/%s.dts" % (BOARD, overlay))
            facts = y3506(overlay) if y else clone(overlay)
        for k, v in facts.items():
            if v is None and k not in MAY_BE_NONE:
                fail("%s: no %s" % (b["id"], k))
        for row in out:
            if {k: row[k] for k in facts} == facts:
                row["boards"].append(b["id"])
                break
        else:
            out.append(dict(boards=[b["id"]], **facts))
    return out


# ---- the test trees ---------------------------------------------------------

BANKS = [("gpio0", 0xff040000, 0x80), ("gpio1", 0xff250000, 0x81), ("gpio2", 0xff260000, 0x82), ("gpio3", 0xff270000, 0x83)]


def cells(*v):
    return struct.pack(">%dI" % len(v), *v)


def text_prop(*v):
    return b"".join(s.encode() + b"\0" for s in v)


def fdt(tree):
    """A flattened device tree: tree is (name, {property: bytes}, [nodes])"""
    names, struct_ = bytearray(), bytearray()
    at = {}

    def pad(b):
        return b + b"\0" * (-len(b) % 4)

    def put(n):
        name, props, kids = n
        struct_.extend(cells(1) + pad(name.encode() + b"\0"))
        for k, v in props.items():
            if k not in at:
                at[k] = len(names)
                names.extend(k.encode() + b"\0")
            struct_.extend(cells(3, len(v), at[k]) + pad(v))
        for k in kids:
            put(k)
        struct_.extend(cells(2))

    put(tree)
    struct_.extend(cells(9))
    off_struct = 40 + 16
    off_names = off_struct + len(struct_)
    head = cells(0xd00dfeed, off_names + len(names), off_struct, off_names, 40, 17, 16, 0, len(names), len(struct_))
    return head + b"\0" * 16 + bytes(struct_) + bytes(names)


def gpio(name):
    bank, pin, level = name.split()
    p = "ABCD".index(pin[1]) * 8 + int(pin[2:])
    return cells(BANKS[int(bank[4:])][2], p, int(level == "low"))


def stock_tree(row, init, script, vendor=False, lanes=4, own_switch=False, second_panel=False):
    """A stock tree that says what `row` says, in the names the stock kernels
    give each part"""
    seq = b"".join(bytes([0x05 if len(b) == 1 else 0x15 if len(b) == 2 else 0x39, w & 0xff, len(b)]) + b for b, w in init)
    clock, h, v = (row["mode"] or "50000 640,450,46,450 480,17,5,13").split()
    h, v = ([int(x) for x in s.split(",")] for s in (h, v))

    def mode(name, handle, khz):
        keys = ("hactive", "hfront-porch", "hsync-len", "hback-porch", "vactive", "vfront-porch", "vsync-len", "vback-porch")
        return (name, dict({"clock-frequency": cells(khz * 1000), "phandle": cells(handle)},
                           **{k: cells(x) for k, x in zip(keys, h + v)}), [])

    # The mode the row has, and one far from 60 Hz beside it: the native one
    # on every board but the Y3506, whose native mode is the row's
    modes = ("display-timings", {"native-mode": cells(0x91 if row["native"] else 0x90)},
             [mode("original", 0x90, int(clock) * 2), mode("adjust", 0x91, int(clock))])
    panel = {"compatible": text_prop("simple-panel-dsi"), "status": text_prop("okay"),
             "dsi,format": cells(0), "dsi,lanes": cells(lanes), "reset-gpios": gpio(row["reset"]), "panel-init-sequence": seq}
    switch = []
    if row["power"] == "LDO_REG8" or row["power"] is None:
        panel["power-supply"] = cells(0x70)
    elif own_switch:
        panel["enable-gpios"] = gpio(row["power"])
    else:
        panel["power-supply"] = cells(0x71)
        switch = [("vcc18-lcd0", {"compatible": text_prop("regulator-fixed"), "gpio": gpio(row["power"]),
                                  "enable-active-high": b"", "phandle": cells(0x71)}, [])]
    if row["enable"] != "none":
        panel["enable-gpios"] = gpio(row["enable"])
    if row["volume"] == "ADC":
        keys = ("rockchip-key" if vendor else "adc-keys", {"compatible": text_prop("rockchip,key" if vendor else "adc-keys")}, [])
    else:
        keys = ("gpio-keys-vol", {"compatible": text_prop("gpio-keys")},
                [(n, {"gpios": gpio(g), "linux,code": cells(code)}, [])
                 for n, code, g in zip(("button-volume-up", "button-vol-down"), (115, 114), row["volume"].split(", "))])
    pad = {"compatible": text_prop(script.VENDOR_PADS[0] if vendor else script.NAMED_PADS[0]),
           "rocker0-gpios" if vendor else "amux-en-gpios": gpio(row["sticks"])}
    codec = {"compatible": text_prop("rockchip,rk817-codec")}
    sound = {"compatible": text_prop("simple-audio-card")}
    amp, _, output = (row["sound"] or "none").partition(", ")
    if amp != "none":
        (sound if vendor else codec)["spk-con-gpio" if vendor else "spk-ctl-gpios"] = gpio(amp)
    if output:
        codec["use-ext-amplifier"] = b""
    if row["jack"]:
        sound["simple-audio-card,hp-det-gpio"] = gpio(row["jack"])
    panels = [("panel@0", panel, [modes])]
    if second_panel:
        panels.append(("panel@1", dict(panel), [modes]))
    return ("", {"model": text_prop("Test board"), "compatible": text_prop("rockchip,rk3326")}, switch + [
        keys, ("joypad", pad, []), ("rk817-sound", sound, []),
        ("i2c@ff180000", {}, [("pmic@20", {}, [
            ("regulators", {}, [("LDO_REG8", {"regulator-name": text_prop("vcc_lcd"), "phandle": cells(0x70)}, [])]),
            ("codec", codec, [])])]),
        ("dsi@ff450000", {}, panels),
        ("pinctrl", {}, [("%s@%x" % (n, base), {"compatible": text_prop("rockchip,gpio-bank"), "gpio-controller": b"",
                                                "phandle": cells(handle)}, []) for n, base, handle in BANKS]),
    ])


def vectors(table):
    """Each line's own tree with the boards it is, then trees that are no
    board's and files that are no tree, all of which are "not known" """
    script = panel_script()
    overlay = {}
    text = read("installer/src-tauri/src/r36s.rs")
    for i, p in re.findall(r'\(\s*"([a-z0-9-]+)", "[^"]+", (?:"[a-z]+", )?"([a-z0-9]+)"', text):
        overlay.setdefault(i, p)
    out = []

    def add(name, data, boards=()):
        out.append({"name": name, "boards": list(boards), "tree": data.hex()})

    def init_of(row):
        b = row["boards"][0]
        path = "%s/overlays/clone-%s.dts" % (BOARD, b)
        if b in OWN_INIT:
            return commands(OWN_INIT[b])[0]
        return commands("clone-" + b if os.path.exists(os.path.join(ROOT, path)) else "panel-" + overlay[b])[0]

    for row in table:
        vendor = row["boards"][0] in ("eep4", "ultrav1", "ultrav2", "eep1")
        add(row["boards"][0], fdt(stock_tree(row, init_of(row), script, vendor)), row["boards"])
    by = {b: r for r in table for b in r["boards"]}
    # A tree for the clones that names the panel's power line on the panel
    r = by["g80p8"]
    add("the panel's power line on the panel itself", fdt(stock_tree(r, init_of(r), script, own_switch=True)), r["boards"])
    # The trees for it that name a speaker's amplifier, each way they do. On
    # the headphone output it may be the Type 2's too
    for amp, more in (("gpio3 PA7 high", []), ("gpio3 PA7 high, headphone output", by["t2p1a"]["boards"])):
        add("the G80C's panel with the speaker on " + amp, fdt(stock_tree(dict(r, sound=amp), init_of(r), script)), r["boards"] + more)
    # The Type 2's tree for a newer kernel, which lists more modes, one of them
    # nearer 60 Hz than the native one, and its panel's power line on the panel
    r = by["t2p1a"]
    more = stock_tree(r, init_of(r), script, own_switch=True)
    modes = more[2][-2][2][0][2][0][2]
    modes.append(("rate-60-00", dict(modes[1][1], **{"clock-frequency": cells(31080000), "hsync-len": cells(60), "phandle": cells(0x92)}), []))
    add("more modes than the native one", fdt(more), r["boards"])
    # The same panel in a mode of its own: both boards that have it
    r = by["ultrav1"]
    add("a mode no board has", fdt(stock_tree(dict(r, mode="40000 " + r["mode"].split(" ", 1)[1]), init_of(r), script)),
        ["ultrav1", "ultrav2"])

    v21 = by["v21"]
    init = init_of(v21)
    good = fdt(stock_tree(v21, init, script))
    add("commands no board has", fdt(stock_tree(v21, init[:-1] + [(b"\x2a", 0)], script)))
    add("a reset on another line", fdt(stock_tree(dict(v21, reset="gpio3 PB7 low"), init, script)))
    add("the sticks on another line", fdt(stock_tree(dict(v21, sticks="gpio2 PB3 low"), init, script)))
    add("the volume keys on other lines", fdt(stock_tree(dict(v21, volume="gpio2 PA2 low, gpio2 PA1 low"), init, script)))
    k36 = by["k36p1"]
    add("a clone's speaker on the headphone output", fdt(stock_tree(dict(k36, sound=k36["sound"] + ", headphone output"), init_of(k36), script)))
    add("a panel on 2 lanes", fdt(stock_tree(v21, init, script, lanes=2)))
    add("two panels", fdt(stock_tree(v21, init, script, second_panel=True)))

    def without(tree, name):
        return (tree[0], tree[1], [without(k, name) for k in tree[2] if k[0] != name])

    whole = stock_tree(v21, init, script)
    add("no panel", fdt(without(whole, "panel@0")))
    add("no mode", fdt(without(whole, "display-timings")))
    add("no joypad, as the boot loader's own tree has it", fdt(without(whole, "joypad")))

    # Files that are no whole tree. The head's fields by their place: total
    # size 4, structure 8, strings 12, version 20
    def patched(at, value):
        return good[:at] + cells(value) + good[at + 4:]

    add("an empty file", b"")
    add("a head cut short", good[:24])
    add("a tree cut in half", good[:len(good) // 2])
    add("a tree cut in its names", good[:-9])
    add("not a tree", b"load mmc 1:1 a.dtb\n" * 8)
    add("a size larger than the file", patched(4, 0xffffffff))
    add("a structure past the end", patched(8, 0xfffffffc))
    add("a structure over its own head", patched(8, 0))
    add("a structure off its 4 bytes", patched(8, 57))
    add("names past the end", patched(12, 0xffffffff))
    add("a version this format never had", patched(20, 3))
    seq = good.index(cells(3, sum(3 + len(b) for b, _ in init)))
    add("a property of 4 GB", good[:seq + 4] + cells(0xffffffff) + good[seq + 8:])
    add("a property's name past the end", good[:seq + 8] + cells(0x7fffffff) + good[seq + 12:])
    add("a token that is none", good[:seq] + cells(7) + good[seq + 4:])
    add("no end", good[:56] + cells(4) * ((len(good) - 56) // 4))
    head = lambda body: cells(0xd00dfeed, 56 + len(body) + 4, 56, 56 + len(body), 40, 17, 16, 0, 4, len(body)) + b"\0" * 16 + body + b"\0" * 4
    add("nodes in nodes without end", head(cells(1, 0) * 400))
    add("more ends than nodes", head(cells(1, 0) + cells(2) * 5 + cells(9)))
    add("a second root", head(cells(1, 0, 2, 1, 0, 2, 9)))
    broken = stock_tree(v21, init, script)
    broken[2][-2][2][0][1]["panel-init-sequence"] += b"\x39\x00\xf0\x01"
    add("a command longer than the sequence", fdt(broken))
    odd = stock_tree(v21, init, script)
    odd[2][-2][2][0][1]["reset-gpios"] = b"\0\0\0\x83\0\0"
    add("a line of half its cells", fdt(odd))
    loop = stock_tree(v21, init, script)
    loop[2][-2][2][0][1]["phandle"] = cells(0x70)
    loop[2][-2][2][0][1]["power-supply"] = cells(0x70)
    loop[2][-2][2].insert(0, loop[2][-2][2].pop(0))
    add("a panel that is its own supply", fdt(without(loop, "LDO_REG8")))
    zero = stock_tree(v21, init, script)
    for m in zero[2][-2][2][0][2][0][2]:
        for k in m[1]:
            m[1][k] = cells(0xffffffff if k == "clock-frequency" else 0)
    add("modes of no size", fdt(zero), v21["boards"])
    return out


def desktop_text(table):
    return json.dumps({
        "generated": "tools/installer-data.py writes this file (make installer-data) from plastron's "
                     "board/r36s overlays and trees: edit those, never here",
        "rows": table,
    }, indent=1, ensure_ascii=False) + "\n"


def vectors_text(table):
    head = '{\n "generated": "tools/installer-data.py writes this file (make installer-data): test trees made from the overlays, no vendor\'s",\n "trees": [\n'
    return head + ",\n".join("  " + json.dumps(v, ensure_ascii=False) for v in vectors(table)) + "\n ]\n}\n"
