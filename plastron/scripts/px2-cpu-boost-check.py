#!/usr/bin/env python3
"""CPU Boost's steps in the GKD Pixel 2's device tree, offline (make check-cpu-boost).

A PX30S runs its CPU on BL31's SCMI clock and the PX30S table
(px30s_cpu0_opp_table, which plastron's 9-px2-px30s-tables.patch puts in
place of the RK3326 table on a PX30S). The table's two steps over 1296 MHz,
1416 and 1512, are there at the table's plain (L0) 1.15 V, as GKD's tree and
Rockchip's px30.dtsi have them, and turbo-mode, which cpufreq keeps out of
reach until boost is on: with boost off the CPU's top is 1296 MHz, as before
them; with boost on it is 1512 MHz. No step asks for more than the table's own
top voltage, 1.15 V, nor for a rate BL31's scmi_clk_cpu does not list (216 to
1608 MHz). A Pixel 2 with an RK3326 keeps the CRU and the RK3326 table, and
that table stays as it was: its steps, its voltages, its 1416 MHz turbo step
and its 1512 MHz step disabled. And the kernel's boost goes off again
(9-px2-cpufreq-boost-off.patch): cpufreq_boost_set_sw() works the top out of
the table afresh, so cpuinfo.max_freq, and boost_freq_req with it, come back
down when boost goes off.
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "buildroot", "board", "px2")
DTS = os.path.join(ROOT, "dts", "rk3326s-gkd-pixel2.dts")
BOOST_PATCH = os.path.join(ROOT, "patches", "linux", "9-px2-cpufreq-boost-off.patch")

# BL31 v1.37's scmi_clk_cpu rates (rkbin rk3326_bl31_v1.37.elf, the copy in
# board/px2/bootloader/u-boot-px2.bin): the CPU steps it lists, in MHz
BL31_CPU_MHZ = {216, 312, 408, 816, 1008, 1200, 1248, 1296, 1416, 1512, 1608}
# 600 MHz is not in that list: asked for it, BL31 sets the APLL to 600 MHz all
# the same (read back from the CRU's APLL registers on a Pixel 2, 2026-12-11)
BL31_CPU_ALSO = {600}

# The RK3326 table as it was before CPU Boost: (MHz, microvolts, turbo, disabled)
CRU_TABLE = [
    (408, (950000, 950000, 1350000), False, False),
    (600, (950000, 950000, 1350000), False, False),
    (816, (1050000, 1050000, 1350000), False, False),
    (1008, (1175000, 1175000, 1350000), False, False),
    (1200, (1300000, 1300000, 1350000), False, False),
    (1248, (1350000, 1350000, 1350000), False, False),
    (1296, (1350000, 1350000, 1350000), False, False),
    (1416, (1350000, 1350000, 1350000), True, False),
    (1512, (1350000, 1350000, 1350000), True, True),
]

failed = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failed.append(what)


def block(text, label):
    """The body of the node `label: name {` up to its closing brace"""
    m = re.search(r"\b" + re.escape(label) + r":\s*[\w,@-]+\s*\{", text)
    if not m:
        return None
    depth, i = 1, m.end()
    while depth and i < len(text):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
    return text[m.end():i - 1]


def strip_comments(text):
    return re.sub(r"/\*.*?\*/", "", re.sub(r"//[^\n]*", "", text), flags=re.S)


def steps(body):
    """(MHz, microvolts, turbo, disabled, latency) for each opp node"""
    out = []
    for m in re.finditer(r"opp-(\d+)\s*\{(.*?)\};", body, re.S):
        node = m.group(2)
        hz = re.search(r"opp-hz\s*=\s*/bits/\s*64\s*<(\d+)>", node)
        uv = re.search(r"opp-microvolt\s*=\s*<([\d\s]+)>", node)
        lat = re.search(r"clock-latency-ns\s*=\s*<(\d+)>", node)
        if not hz or not uv:
            check(False, "opp-%s has opp-hz and opp-microvolt" % m.group(1))
            continue
        mhz = int(hz.group(1)) // 1000000
        check(int(hz.group(1)) == int(m.group(1)), "opp-%s's opp-hz is its name's" % m.group(1))
        out.append((mhz, tuple(int(v) for v in uv.group(1).split()),
                    re.search(r"\bturbo-mode\s*;", node) is not None,
                    re.search(r'status\s*=\s*"disabled"', node) is not None,
                    int(lat.group(1)) if lat else None))
    return out


def tops(table):
    """The top MHz with boost off and with boost on: cpufreq leaves disabled
    nodes out of the table and turbo-mode ones out of reach without boost"""
    live = [s for s in table if not s[3]]
    return (max(s[0] for s in live if not s[2]), max(s[0] for s in live))


def main():
    with open(DTS) as f:
        dts = strip_comments(f.read())

    px30s = block(dts, "px30s_cpu0_opp_table")
    check(px30s is not None, "the PX30S table (px30s_cpu0_opp_table) is in the tree")
    if px30s is None:
        return
    t = steps(px30s)
    off, on = tops(t)
    print("     PX30S table: " + ", ".join("%d%s" % (s[0], " turbo" if s[2] else "") for s in t))
    check(off == 1296, "PX30S, boost off: the top is 1296 MHz, as before CPU Boost (it is %d)" % off)
    check(on == 1512, "PX30S, boost on: the top is 1512 MHz (it is %d)" % on)
    turbo = [s for s in t if s[2]]
    check([s[0] for s in turbo] == [1416, 1512], "PX30S: exactly 1416 and 1512 MHz are turbo-mode")
    top_uv = max(s[1][2] for s in t if not s[2])
    for s in turbo:
        check(s[1] == (1150000, 1150000, 1150000),
              "PX30S %d MHz at 1.15 V, its target, least and most (%s)" % (s[0], s[1]))
        check(s[1][2] <= top_uv, "PX30S %d MHz asks no more than the table's top, %d uV" % (s[0], top_uv))
        check(s[4] == 40000, "PX30S %d MHz with the table's 40 us clock latency" % s[0])
        check(not s[3], "PX30S %d MHz is not disabled" % s[0])
    for s in t:
        check(s[0] in BL31_CPU_MHZ | BL31_CPU_ALSO, "PX30S %d MHz is a rate BL31's scmi_clk_cpu sets" % s[0])
    check(all(not s[2] for s in t if s[0] <= 1296), "PX30S: no step to 1296 MHz is turbo")

    cru = block(dts, "gkd_pixel2_cpu0_opp_table")
    check(cru is not None, "the RK3326 table (gkd_pixel2_cpu0_opp_table) is in the tree")
    if cru is not None:
        c = steps(cru)
        check([s[:4] for s in c] == CRU_TABLE,
              "the RK3326 table, a Pixel 2 with an RK3326 on the CRU, is as it was before CPU Boost")
        check(tops(c) == (1296, 1416), "RK3326: 1296 MHz with boost off, 1416 with it on, as before")

    for cpu in range(4):
        node = re.search(r"&cpu%d\s*\{(.*?)\};" % cpu, dts, re.S)
        ok = node is not None and \
            "operating-points-v2 = <&gkd_pixel2_cpu0_opp_table>;" in node.group(1) and \
            "zyperos,px30s-operating-points-v2 = <&px30s_cpu0_opp_table>;" in node.group(1) and \
            "zyperos,px30s-clocks = <&scmi_clk 0>;" in node.group(1)
        check(ok, "cpu%d: the RK3326 table, and on a PX30S BL31's clock and the PX30S table" % cpu)

    vdd_arm = re.search(r"vdd_arm:\s*[\w@-]+\s*\{(.*?)\};", dts, re.S)
    vmax = re.search(r"regulator-max-microvolt\s*=\s*<(\d+)>", vdd_arm.group(1)) if vdd_arm else None
    check(vmax is not None and int(vmax.group(1)) >= 1150000, "vdd_arm reaches 1.15 V")

    if not os.path.exists(BOOST_PATCH):
        check(False, "9-px2-cpufreq-boost-off.patch is there")
        return
    with open(BOOST_PATCH) as f:
        patch = f.read()
    added = "\n".join(l[1:] for l in patch.split("\n") if l.startswith("+") and not l.startswith("+++"))
    reset = added.find("policy->cpuinfo.max_freq = 0;")
    table = added.find("ret = cpufreq_frequency_table_cpuinfo(policy);")
    check("drivers/cpufreq/cpufreq.c" in patch and "int cpufreq_boost_set_sw(" in patch,
          "the boost-off patch changes cpufreq_boost_set_sw()")
    check(reset >= 0 and table > reset,
          "cpufreq_boost_set_sw() starts cpuinfo.max_freq from nothing before it reads the table")
    check("policy->cpuinfo.max_freq = max_was;" in added,
          "and puts the old top back if the table gives none")


main()
if failed:
    print("\n%d CPU Boost device tree check(s) failed" % len(failed))
    sys.exit(1)
print("\nok: the PX30S's 1416 and 1512 MHz at 1.15 V behind boost, the RK3326 table as it was")
