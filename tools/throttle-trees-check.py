#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""MENU > System > Slow Down At on the TrimUI handhelds, held against their
device trees (src/throttle.h, src/device/profile.h's throttle):

- each profile's slow-down trip is the trip its tree's cooling map hangs on,
  by its place among the zone's trips and its degrees;
- the A133P's gpu_thermal_zone has no trips, so the row writes the CPU's
  zone alone;
- the row's choices go down from that trip, never over it, and the lowest
  stays over nothing the tree needs: every choice is far under the critical
  trip, the power-off.

Text only: no compiler, no device. The trees' numbers are TrimUI's own (its
Brick firmware 1.0.5 and 1.1.1, Brick Pro 1.1.1 and Smart Pro 1.1.1 trees
have the same zones); the Smart Pro S's tree takes the 5.15 BSP's
sun55iw3p1.dtsi zones (trip-point@0, @1, the critical) and drops @0, so its
70 C trip is each zone's trip 0.
"""
import re
import sys

STEP_DOWN = -5      # src/throttle.h, THROTTLE_DOWN_C
CHOICES = 3         # src/throttle.h, THROTTLE_CHOICES
CRIT_MARGIN = 20    # degrees every choice stays under the critical trip, at least

fails = 0


def ok(cond, what):
    global fails
    if cond:
        print("  ok   " + what)
    else:
        fails += 1
        print("  FAIL " + what)


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def block(text, start):
    """The text of the {...} block whose opening line matches `start`"""
    m = re.search(start, text, re.M)
    if not m:
        return None
    i = text.index("{", m.start())
    depth = 0
    for j in range(i, len(text)):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if depth == 0:
                return text[i + 1:j]
    return None


def num(s):
    return int(s, 16) if s.lower().startswith("0x") else int(s)


def zone_trips(zone):
    """[(name, label, phandle, mC, type)] in the order the kernel numbers them"""
    trips = block(zone, r"^\s*(?:\w+:\s*)?trips\s*\{")
    out = []
    if trips is None:
        return out
    for m in re.finditer(r"^\s*(?:(\w+):\s*)?([\w@-]+)\s*\{([^{}]*)\};", trips, re.M):
        body = m.group(3)
        t = re.search(r"temperature\s*=\s*<\s*(\w+)\s*>", body)
        k = re.search(r'type\s*=\s*"(\w+)"', body)
        ph = re.search(r"phandle\s*=\s*<\s*(\w+)\s*>", body)
        out.append((m.group(2), m.group(1), num(ph.group(1)) if ph else None,
                    num(t.group(1)) if t else None, k.group(1) if k else None))
    return out


def map_trip(zone):
    """The trip the zone's cooling map names: ('phandle', n) or ('label', name)"""
    maps = block(zone, r"^\s*cooling-maps\s*\{")
    if maps is None:
        return None
    m = re.search(r"trip\s*=\s*<\s*&?(\w+)\s*>", maps)
    if not m:
        return None
    v = m.group(1)
    return ("phandle", num(v)) if re.fullmatch(r"0x[0-9a-fA-F]+|\d+", v) else ("label", v)


def profile_row(path):
    """(trip, tree_c, def_c, step_c, zones) from a profile's .throttle line"""
    text = read(path)
    m = re.search(r"\.throttle\s*=\s*DEV_THROTTLE_A133P\(\s*(\d+)\s*,\s*(\w+)\s*,\s*(\d+)\s*\)", text)
    if m:
        zones = re.search(r"%s\[\]\s*=\s*\{([^}]*)\}" % re.escape(m.group(2)), text)
        names = re.findall(r'"([^"]+)"', zones.group(1)) if zones else None
        return 1, int(m.group(1)), int(m.group(1)), STEP_DOWN, names, int(m.group(3))
    m = re.search(r"\.throttle\s*=\s*\{([^}]*)\}", text)
    if not m:
        return None
    f = dict(re.findall(r"\.(\w+)\s*=\s*(-?\w+)", m.group(1)))
    return (int(f.get("trip", 0)), int(f.get("tree_c", 0)), int(f.get("def_c", 0)),
            int(f.get("step_c", 0)), None, int(f.get("choices", 0)))


def choices(tree, step, n):
    """src/throttle.c's, from the lowest: down to the tree's own, or up from it"""
    k = n if 0 < n <= CHOICES else CHOICES
    return [tree - (k - 1 - i) * 5 if step < 0 else tree + i * 5 for i in range(k)]


def a133p(pid, profile, tree_path):
    print("throttle-trees: %s (A133P, %s)" % (pid, tree_path))
    row = profile_row(profile)
    ok(row is not None, "%s: a Slow Down At row in %s" % (pid, profile))
    if row is None:
        return
    trip, tree_c, def_c, step, zones, n = row
    text = read(tree_path)
    cpu = block(text, r"^\s*(?:\w+:\s*)?cpu_thermal_zone\s*\{")
    gpu = block(text, r"^\s*(?:\w+:\s*)?gpu_thermal_zone\s*\{")
    ok(cpu is not None and gpu is not None, "%s: the tree has cpu_thermal_zone and gpu_thermal_zone" % pid)
    if cpu is None or gpu is None:
        return
    trips = zone_trips(cpu)
    mt = map_trip(cpu)
    at = -1
    for i, (_, label, ph, _, _) in enumerate(trips):
        if mt and ((mt[0] == "phandle" and ph == mt[1]) or (mt[0] == "label" and label == mt[1])):
            at = i
    ok(at == trip, "%s: the cooling map hangs on trip %d of cpu_thermal_zone (the profile's trip %d)" % (pid, at, trip))
    mc = trips[at][3] if at >= 0 else None
    ok(mc == tree_c * 1000, "%s: that trip is %s mC, the profile's %d C" % (pid, mc, tree_c))
    ok(at >= 0 and trips[at][4] == "passive", "%s: a passive trip" % pid)
    crit = [t[3] for t in trips if t[4] == "critical"]
    ok(len(crit) == 1, "%s: one critical trip, %s mC" % (pid, crit[0] if crit else None))
    ok(not zone_trips(gpu), "%s: gpu_thermal_zone has no trips, so the row writes the CPU's zone alone" % pid)
    ok(zones == ["cpu_thermal_zone"], "%s: the profile's throttle zones: %s" % (pid, zones))
    cs = choices(tree_c, step, n)
    ok(step == STEP_DOWN and def_c == tree_c and cs[-1] == tree_c and cs == sorted(cs),
       "%s: the choices %s, from the lowest, the tree's own last, never over it, and the start" % (pid, cs))
    ok(crit and all(c * 1000 <= crit[0] - CRIT_MARGIN * 1000 for c in cs),
       "%s: each choice %d C or more under the critical trip" % (pid, CRIT_MARGIN))


def a523(pid, profile, tree_path):
    print("throttle-trees: %s (A523, %s)" % (pid, tree_path))
    row = profile_row(profile)
    ok(row is not None, "%s: a Slow Down At row in %s" % (pid, profile))
    if row is None:
        return
    trip, tree_c, def_c, step, _, n = row
    text = read(tree_path)
    ok('#include "sun55iw3p1.dtsi"' in text, "%s: the tree takes sun55iw3p1.dtsi's zones" % pid)
    for z in ("cpub", "cpul", "gpu"):
        body = block(text, r"^&%s_thermal_zone\s*\{" % z)
        ok(body is not None, "%s: %s_thermal_zone's trips set here" % (pid, z))
        if body is None:
            continue
        trips = block(body, r"^\s*trips\s*\{") or ""
        ok(re.search(r"/delete-node/\s*trip-point@0\s*;", trips) is not None,
           "%s: %s drops trip-point@0 (TrimUI's 60 C, no map), so trip-point@1 is its trip 0" % (pid, z))
        t1 = re.search(r"trip-point@1\s*\{\s*temperature\s*=\s*<\s*(\d+)\s*>", trips)
        ok(t1 is not None and int(t1.group(1)) == tree_c * 1000,
           "%s: %s's trip-point@1 is %s mC, the profile's %d C" % (pid, z, t1.group(1) if t1 else None, tree_c))
        cr = re.search(r"\w+_crit@0\s*\{\s*temperature\s*=\s*<\s*(\d+)\s*>", trips)
        crit = int(cr.group(1)) if cr else None
        cs = choices(tree_c, step, n)
        ok(crit is not None and all(c * 1000 <= crit - CRIT_MARGIN * 1000 for c in cs),
           "%s: %s's critical trip %s mC, each choice %d C or more under it" % (pid, z, crit, CRIT_MARGIN))
    cs = choices(tree_c, step, n)
    ok(trip == 0 and step == STEP_DOWN and def_c == tree_c and cs[-1] == tree_c and cs == sorted(cs),
       "%s: trip 0, the choices %s, from the lowest, 70 C last, never over it, and the start" % (pid, cs))


def main():
    dts = "plastron/buildroot/board/%s/dts/%s.dts"
    a133p("brick", "src/device/brick_profile.c", dts % ("brick", "sun50iw10p1-trimui-brick"))
    # The Brick Pro's tree is the Brick's with a few nodes of its own, none of
    # them a thermal zone
    bp = dts % ("brick", "sun50iw10p1-trimui-brickpro")
    ok("thermal" not in read(bp).split('/include/ "sun50iw10p1-trimui-brick.dts"', 1)[-1],
       "brickpro: its tree sets no thermal zone of its own over the Brick's")
    a133p("brickpro", "src/device/brickpro_profile.c", dts % ("brick", "sun50iw10p1-trimui-brick"))
    a133p("smartpro", "src/device/smartpro_profile.c", dts % ("smartpro", "sun50iw10p1-trimui-smartpro"))
    a523("smartpros", "src/device/smartpros_profile.c", dts % ("smartpros", "sun55iw3p1-trimui-smartpros"))
    print("throttle-trees-check: %s" % ("all passed" if not fails else "%d failed" % fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
