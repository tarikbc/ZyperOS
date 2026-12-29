#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fail on missing cases, incorrect outputs, inactive paths or stale logs."""
from collections import defaultdict
from pathlib import Path
import re
from statistics import median
import sys


def require(ok, why):
    if not ok:
        raise ValueError(why)


def verify(text, rewrite):
    one_way = ["stock:B", "trial:B", "trial:J", "trial:T", "trial:G", "trial:GJT", "ref:B"]
    cases = [f"{lazy} {spec}" for lazy in ("enabled", "disabled") for spec in one_way + one_way[::-1]]
    data = re.split(r"^case ", text, flags=re.MULTILINE)[1:]
    require([c.splitlines()[0] for c in data] == cases, "wrong run sequence")
    result = defaultdict(list)
    for group, case in zip(cases, data):
        lazy, spec = group.split()
        core, flags = spec.split(":")
        rows = case.splitlines()
        require(rows.count("PSP_TEST_DONE=1") == 1, group)
        measure = [line for line in rows if line.startswith("MEASURE ")]
        require(len(measure) == 1, group)
        fields = dict(v.split("=") for v in measure[0].split()[1:])
        for key, val in dict(begin="10", end="130", calls="120", images="120", hash60="f1402000",
                             hash120="f211a000", sync="00000000", list="35000003" if rewrite else "35000001").items():
            require(fields[key] == val, f"{group} {key}")
        times = [line.split()[1:] for line in rows if line.startswith("MS ")]
        require(len(times) == 1 and len(times[0]) == 120 and all(float(t) >= 0 for t in times[0]), group)
        image = "a19e32f5"
        if rewrite:
            image = "583d5ced" if lazy == "enabled" else "69d27ced"
            # The original DavPSP build can retain the first picture when
            # a game does not report a CPU write. Keep this difference visible.
            if core == "ref" and rewrite == 2 and lazy == "disabled":
                print("DavPSP reference only: separate image check after an unreported texture change")
                image = "583d5ced"
        expected = f"SAMPLE w=480 h=270 format=37 rgb={image} distinct_from_corner=129242 lit=129600"
        require([line for line in rows if line.startswith("SAMPLE ")] == [expected] * 3, f"{group} image")
        stats = [line for line in rows if line.startswith("ZYPSP ")]
        if core == "trial":
            ge = int("G" in flags)
            jit = 4 if "J" in flags else 0
            hits = 31652 if "T" in flags and lazy == "disabled" else 0
            checks = 30 if lazy == "enabled" else 31918 - hits
            posts, invalidations = 266, 0
            if rewrite:
                posts = 665 if rewrite == 1 else 532
                invalidations = 133 if rewrite == 1 else 0
                hits = 63306 if "T" in flags and lazy == "disabled" else 0
                if lazy == "disabled":
                    checks = 63838 - hits
                elif rewrite == 1:
                    checks = 264
            expected = (f"ZYPSP ge={ge} posts={posts*ge} vsrt={jit} hits={hits} "
                        f"checks={checks} invalidations={invalidations}")
            require(stats == [expected], f"{group} counters {stats}")
        else:
            require(not stats, f"{group} unexpected trial")
        elapsed = float(fields["elapsed"])
        require(0 < elapsed < 35, group)
        result[group].append(1000 * elapsed / 120)
    for group, runs in result.items():
        print(f"{group:22} {median(runs):.3f} ms/frame  ({runs[0]:.3f}, {runs[1]:.3f})")
    print("Linux ARM64 lavapipe, 28 runs, 84 checked images, rewrite mode", rewrite)


if __name__ == "__main__":
    verify(Path(sys.argv[1]).read_text(), int(sys.argv[2]))
