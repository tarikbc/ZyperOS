#!/usr/bin/env python3
"""The R36S family's CPU steps, against their own stock trees (make check-r36s-cpu-steps).

The card boots one of three trees, and each tree's CPU table ends where the
stock trees of the boards that boot it end, never above:

  genuine  rk3326-gameconsole-r36s-zyperos.dts (the genuine boards, the R36H,
           the R36XX): 1008, 1296 and 1512 MHz, 1512 at 1.35 V. The tree an
           R36S-V21's stock card boots (rk3326-rg351mp-linux.dtb) has 1008,
           1200, 1248, 1296 and 1512 MHz, 1512 at 1.35 V for the two lowest
           PVTM bins (L0, L1) and 1.30 and 1.25 V for the better ones, with
           rockchip,max-volt 1.35 V; so do the 14 trees dArkOSRE ships for
           the genuine boards (southoz/dArkOSRE-R36 at
           3f372c85aa53a26b265c3dc0c2661ec0fae5faf0, files/BOOT/dtb/r36s/,
           read as data). No bin is read here, so a step's voltage is the
           lowest bin's.
  y3506    rk3326-gameconsole-r36s-y3506-zyperos.dts (the Y3506 boards, on
           the genuine tree): 1008 and 1296 MHz. Their stock trees end at
           1296: the 2551's stock card's (rk3326-r35s-linux.dtb) and the
           ten in dArkOSRE's files/BOOT/dtb/soysauce/ (V03, V04, V05).
  clone    rk3326-gameconsole-r36s-clone-zyperos.dts (the clone boards, on
           ROCKNIX's EE clone): 1008 and 1296 MHz, as before. Its boards'
           stock trees differ: the K36's and the R36S-V12 EE clone's (Stock
           Panel 1 and Panel 4) have 1416 and 1512 with status "disabled",
           the R36 Ultra's and dArkOSRE's V12 and G80 clone trees have them
           on. The tree goes no higher than the lowest of them.

The steps come from three files: px30.dtsi (the kernel's, PX30_TABLE below),
board/px2/dts/rk3326.dtsi (ROCKNIX's, which takes 600, 816 and 1200 out and
adds 1416 as a turbo step, which needs cpufreq's boost, off on every
handheld here), then each tree's own &cpu0_opp_table. A turbo step must stay
above every plain step: the kernel leaves boost steps out of cpuinfo's top
and bottom alone, and ondemand looks its target up in the whole table, so a
turbo step under a plain one is a step it picks with boost off.

No overlay on the card (board/r36s/overlays) touches a CPU table, so a board
never changes its tree's steps. vdd_arm reaches each tree's top voltage.
Diatom holds the CPU at cpuinfo_max_freq (diatom/port/port_cpufreq.h, its
fast clock; port/pixel2.c, its full power), so the hold reaches the top step
whatever it is.

  r36s-cpu-steps-check.py
      The sources, offline (host Python only).
  r36s-cpu-steps-check.py --dtb-dir DIR [--dtc PATH]
      The trees a build made instead (DIR/rk3326-gameconsole-r36s-*.dtb),
      read with dtc: each one's CPU table, its steps' voltages, the four
      cores on it, vdd_arm's range and the soc-thermal zone's cooling map
      over every step. post-image.sh and make r36s-kernel run this on the
      trees they built, where only plastron's files are there.
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BOARD = os.path.join(HERE, "..", "buildroot", "board")
DTS = os.path.join(BOARD, "r36s", "dts")
OVERLAYS = os.path.join(BOARD, "r36s", "overlays")
RK3326 = os.path.join(BOARD, "px2", "dts", "rk3326.dtsi")
R3XS = os.path.join(DTS, "rk3326-gameconsole-r3xs.dtsi")
EECLONE = os.path.join(DTS, "rk3326-gameconsole-eeclone.dts")
TREES = {
    "genuine": os.path.join(DTS, "rk3326-gameconsole-r36s-zyperos.dts"),
    "y3506": os.path.join(DTS, "rk3326-gameconsole-r36s-y3506-zyperos.dts"),
    "clone": os.path.join(DTS, "rk3326-gameconsole-r36s-clone-zyperos.dts"),
}
# Which tree each includes, for the steps it inherits
PARENT = {"genuine": None, "y3506": "genuine", "clone": None}
PORT_CPUFREQ = os.path.join(HERE, "..", "..", "diatom", "port", "port_cpufreq.h")
PORT_PIXEL2 = os.path.join(HERE, "..", "..", "diatom", "port", "pixel2.c")

UV135 = (1350000, 1350000, 1350000)
# px30.dtsi's cpu0_opp_table in the kernel this builds (linux 7.1.2):
# MHz -> (microvolts, turbo)
PX30_TABLE = {
    600: ((950000, 950000, 1350000), False),
    816: ((1050000, 1050000, 1350000), False),
    1008: ((1175000, 1175000, 1350000), False),
    1200: ((1300000, 1300000, 1350000), False),
    1296: (UV135, False),
}

# Each tree's boards' stock tables, the plain steps on (MHz -> L0's
# microvolts), as the trees above have them
STOCK = {
    "genuine": {1008: 1175000, 1200: 1300000, 1248: 1350000, 1296: 1350000, 1512: 1350000},
    "y3506": {1008: 1175000, 1200: 1300000, 1248: 1350000, 1296: 1350000},
    # the K36's and the EE clone's (Stock P1, P4), the lowest top of the
    # clone tree's boards: 1416 and 1512 there with status "disabled"
    "clone": {408: 950000, 600: 950000, 816: 1050000, 1008: 1175000, 1104: 1300000,
              1200: 1300000, 1248: 1350000, 1296: 1350000},
}
STOCK_MAX_VOLT = {"genuine": 1350000, "y3506": 1350000, "clone": 1350000}
# What each tree's table is, (MHz, microvolts, turbo)
WANT = {
    "genuine": [(1008, (1175000, 1175000, 1350000), False), (1296, UV135, False), (1512, UV135, False)],
    "y3506": [(1008, (1175000, 1175000, 1350000), False), (1296, UV135, False)],
    "clone": [(1008, (1175000, 1175000, 1350000), False), (1296, UV135, False), (1416, UV135, True)],
}
DTBS = {
    "genuine": "rk3326-gameconsole-r36s-zyperos.dtb",
    "y3506": "rk3326-gameconsole-r36s-y3506-zyperos.dtb",
    "clone": "rk3326-gameconsole-r36s-clone-zyperos.dtb",
}

failed = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failed.append(what)


def read(path):
    with open(path) as f:
        return re.sub(r"/\*.*?\*/", "", re.sub(r"//[^\n]*", "", f.read()), flags=re.S)


def body(text, start):
    """The text inside the braces that open at or after start."""
    i = text.find("{", start)
    depth, j = 0, i
    while j < len(text):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if not depth:
                return text[i + 1:j]
        j += 1
    return ""


def opp_edits(text):
    """A file's &cpu0_opp_table edits: (deleted MHz, {MHz: (uV, turbo, disabled, latency)})"""
    deleted, added = set(), {}
    for m in re.finditer(r"&cpu0_opp_table\s*\{", text):
        b = body(text, m.start())
        deleted |= {int(x) // 1000000 for x in re.findall(r"/delete-node/\s*opp-(\d+)\s*;", b)}
        for n in re.finditer(r"opp-(\d+)\s*\{", b):
            node = body(b, n.start())
            hz = re.search(r"opp-hz\s*=\s*/bits/\s*64\s*<(\d+)>", node)
            uv = re.search(r"opp-microvolt\s*=\s*<([\d\s]+)>", node)
            lat = re.search(r"clock-latency-ns\s*=\s*<(\d+)>", node)
            mhz = int(n.group(1)) // 1000000
            check(hz is not None and int(hz.group(1)) == int(n.group(1)),
                  "opp-%s's opp-hz is its name's" % n.group(1))
            added[mhz] = (tuple(int(v) for v in uv.group(1).split()) if uv else None,
                          re.search(r"\bturbo-mode\s*;", node) is not None,
                          re.search(r'status\s*=\s*"disabled"', node) is not None,
                          int(lat.group(1)) if lat else None)
    return deleted, added


def apply(table, edits):
    deleted, added = edits
    out = {k: v for k, v in table.items() if k not in deleted}
    for mhz, (uv, turbo, disabled, _) in added.items():
        if not disabled:
            out[mhz] = (uv, turbo)
    return out


def listed(table):
    return [(mhz, table[mhz][0], table[mhz][1]) for mhz in sorted(table)]


def show(steps):
    return ", ".join("%d%s" % (s[0], " turbo" if s[2] else "") for s in steps)


def judge(name, steps):
    """What every tree's table must be, from its steps (MHz, uV, turbo)"""
    plain = [s for s in steps if not s[2]]
    turbo = [s for s in steps if s[2]]
    stock = STOCK[name]
    top = max(s[0] for s in plain)
    check(top == max(stock),
          "%s: the top plain step, %d MHz, is its stock trees' top, %d MHz" % (name, top, max(stock)))
    for s in plain:
        check(s[0] in stock, "%s: %d MHz is a step of its stock trees" % (name, s[0]))
        if s[0] in stock:
            check(s[1][0] >= stock[s[0]],
                  "%s: %d MHz at %d uV, no less than its stock trees' %d" % (name, s[0], s[1][0], stock[s[0]]))
        check(max(s[1]) <= STOCK_MAX_VOLT[name],
              "%s: %d MHz asks no more than its stock trees' top voltage, %d uV" % (name, s[0], STOCK_MAX_VOLT[name]))
    check(all(t[0] > top for t in turbo),
          "%s: every turbo step (%s) is above every plain step, so boost off leaves it out" %
          (name, ", ".join(str(t[0]) for t in turbo) or "none"))


def sources():
    shared = read(RK3326)
    base = apply(PX30_TABLE, opp_edits(shared))
    print("     px30.dtsi with rk3326.dtsi: " + show(listed(base)))
    tables = {}
    for name in ("genuine", "y3506", "clone"):
        parent = tables[PARENT[name]] if PARENT[name] else base
        if name == "clone":
            # its whole include chain: ROCKNIX's EE clone, then ZyperOS's
            parent = apply(base, opp_edits(read(EECLONE)))
        tables[name] = apply(parent, opp_edits(read(TREES[name])))
        steps = listed(tables[name])
        print("     %s: %s" % (name, show(steps)))
        check(steps == WANT[name], "%s: its table is %s" % (name, show(WANT[name])))
        judge(name, steps)

    deleted, added = opp_edits(read(TREES["genuine"]))
    s = added.get(1512)
    check(s is not None and s[0] == UV135 and s[3] == 40000 and not s[1] and not s[2],
          "genuine: 1512 MHz at 1.35 V (target, least and most), 40 us, a plain step, on")

    # vdd_arm reaches each tree's top voltage: the genuine and Y3506 trees
    # on rk3326-gameconsole-r3xs.dtsi's, the clone tree on the EE clone's
    for name, path in (("genuine", R3XS), ("clone", EECLONE)):
        text = read(path)
        m = re.search(r"vdd_arm:\s*[\w@-]+\s*\{", text)
        hi = re.search(r"regulator-max-microvolt\s*=\s*<(\d+)>", body(text, m.start())) if m else None
        top = max(max(s[1]) for s in listed(tables[name]))
        check(hi is not None and int(hi.group(1)) >= top,
              "%s: vdd_arm reaches %d uV (%s)" % (name, top, os.path.basename(path)))
    y = read(TREES["y3506"])
    check(re.search(r"vdd_arm", y) is None, "y3506: vdd_arm is the genuine tree's")

    # The trees' own files leave the soc-thermal zone and the cores' tables
    # as px30.dtsi has them, and no overlay touches a CPU table
    for path in [RK3326, R3XS, EECLONE] + list(TREES.values()):
        text = read(path)
        check(re.search(r"soc[-_]thermal|cooling-maps|&cpu[0-3]\s*\{[^}]*operating-points", text) is None,
              "%s leaves the soc-thermal zone and the cores' table alone" % os.path.basename(path))
    touch = [f for f in sorted(os.listdir(OVERLAYS)) if f.endswith(".dts")
             and re.search(r"opp-table|operating-points|\bopp-\d|cpu0_opp|&cpu[0-3]\b|cpu@",
                                  read(os.path.join(OVERLAYS, f)))]
    check(not touch, "no overlay on the card touches a CPU table%s" % (": " + ", ".join(touch) if touch else ""))

    # The hold: the top is cpuinfo_max_freq, whatever the table's top is
    port = read(PORT_CPUFREQ)
    check('on ? "cpuinfo_max_freq" : "cpuinfo_min_freq"' in port and '"%sscaling_min_freq"' in port,
          "Diatom's fast clock holds scaling_min_freq at cpuinfo_max_freq")
    check(read(PORT_PIXEL2).count('DIATOM_CPUFREQ "cpuinfo_max_freq" }') >= 1,
          "Diatom's full power lifts scaling_max_freq to cpuinfo_max_freq")


def dtb_table(text, path):
    """From dtc's output: the table cpu@0 runs, its cores, vdd_arm and the cooling map"""
    def node_body(name):
        m = re.search(r"\n\t*(?:[\w-]+:\s*)?" + re.escape(name) + r"\s*\{", text)
        return body(text, m.start()) if m else None

    def phandle_of(b):
        m = re.search(r"\n\t*phandle = <(0x[0-9a-f]+)>;", "\n" + own(b))
        return int(m.group(1), 16) if m else None

    def own(b):
        out, depth = [], 0
        for line in b.split("\n"):
            if depth == 0 and not line.rstrip().endswith("{"):
                out.append(line)
            depth += line.count("{") - line.count("}")
        return "\n".join(out)

    cpus = {}
    for c in range(4):
        b = node_body("cpu@%d" % c)
        ref = re.search(r"operating-points-v2 = <(0x[0-9a-f]+)>", own(b)) if b else None
        sup = re.search(r"cpu-supply = <(0x[0-9a-f]+)>", own(b)) if b else None
        cells = re.search(r"#cooling-cells = <0x02>", own(b)) if b else None
        cpus[c] = (int(ref.group(1), 16) if ref else None, int(sup.group(1), 16) if sup else None,
                   bool(cells), phandle_of(b) if b else None)
    table = node_body("opp-table-0")
    steps = []
    if table is not None:
        for n in re.finditer(r"\n\t*opp-(\d+)\s*\{", table):
            node = own(body(table, n.start()))
            if re.search(r'status = "disabled"', node):
                continue
            hz = re.search(r"opp-hz = <([^>]*)>", node)
            uv = re.search(r"opp-microvolt = <([^>]*)>", node)
            v = [int(x, 16) for x in hz.group(1).split()] if hz else [0]
            steps.append((sum(x << (32 * i) for i, x in enumerate(reversed(v))) // 1000000,
                          tuple(int(x, 16) for x in uv.group(1).split()) if uv else (),
                          re.search(r"\bturbo-mode;", node) is not None))
    steps.sort()
    vdd = None
    for m in re.finditer(r"\n\t*(?:[\w-]+:\s*)?DCDC_REG2\s*\{", text):
        b = own(body(text, m.start()))
        if 'regulator-name = "vdd_arm"' in b:
            hi = re.search(r"regulator-max-microvolt = <(0x[0-9a-f]+)>", b)
            vdd = (phandle_of(body(text, m.start())), int(hi.group(1), 16) if hi else None)
    zone = node_body("soc-thermal")
    maps = re.findall(r"cooling-device = <([^>]*)>", zone or "")
    return phandle_of(table) if table is not None else None, steps, cpus, vdd, maps


def built(directory, dtc):
    for name in ("genuine", "y3506", "clone"):
        path = os.path.join(directory, DTBS[name])
        if not os.path.exists(path):
            check(False, "%s: %s is there" % (name, path))
            continue
        text = subprocess.run([dtc, "-q", "-I", "dtb", "-O", "dts", path], check=True,
                              capture_output=True, text=True).stdout
        ph, steps, cpus, vdd, maps = dtb_table(text, path)
        print("     built %s: %s" % (name, show(steps)))
        check(steps == WANT[name], "built %s (%s): its table is %s" % (name, DTBS[name], show(WANT[name])))
        judge(name, steps)
        check(all(cpus[c][0] == ph and ph is not None for c in range(4)),
              "built %s: the four cores run that table" % name)
        check(vdd is not None and all(cpus[c][1] == vdd[0] for c in range(4)),
              "built %s: the four cores' supply is vdd_arm" % name)
        top = max((max(s[1]) for s in steps), default=0)
        check(vdd is not None and vdd[1] is not None and vdd[1] >= top,
              "built %s: vdd_arm reaches %d uV (its top %s)" % (name, top, vdd[1] if vdd else None))
        cpu0 = cpus[0][3]
        mine = [m.split() for m in maps if len(m.split()) == 3 and cpu0 is not None and int(m.split()[0], 16) == cpu0]
        full = bool(mine) and all(int(x, 16) == 0xffffffff for m in mine for x in m[1:])
        check(cpus[0][2] and full,
              "built %s: the soc-thermal zone cools cpu0 over every step (THERMAL_NO_LIMIT both ends)" % name)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dtb-dir", help="also check the trees a build made, in this folder")
    ap.add_argument("--dtc", default="dtc", help="dtc to read them with")
    a = ap.parse_args()
    if a.dtb_dir:
        built(a.dtb_dir, a.dtc)
    else:
        sources()
    if failed:
        print("\n%d R36S CPU step check(s) failed" % len(failed))
        sys.exit(1)
    print("\nok: the genuine tree's CPU up to 1512 MHz at 1.35 V, the Y3506 and clone trees to 1296, "
          "each its own stock trees'")


main()
