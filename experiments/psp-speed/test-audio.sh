#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "${1:?prepared trial directory}/front/diatom"
test -f src/psp_stretch.h
export ZYPEROS_HEADLESS=1 SDL_RENDER_DRIVER=software SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
work=$(mktemp -d)
echo "Audio traces in $work"
make -s -j3 all stub
for mode in B A; do
 ZY_PSP_TEST="$mode" make -s check-framerate-e2e check-lateskip check-pace check-states
 for cost in 10000 18000 19500; do
  folder="$work/$mode-$cost"
  mkdir "$folder"
  ZY_PSP_TEST="$mode" DIATOM_TEST_CLOCK=0 STUBCORE_NAME=PPSSPP STUBCORE_FRAME_US="$cost" \
   build/desktop/diatom --frames 600 --core "$PWD/build/desktop/stubcore.so" \
   --save "$folder" --system "$folder" >"$folder/log" 2>&1
 done
done
python3 -I - "$work" <<'PY'
from pathlib import Path
import re
import sys


def trace(mode, cost):
    log = (Path(sys.argv[1]) / f"{mode}-{cost}" / "log").read_text()
    if "audio dropped 0 frame(s)" not in log:
        raise ValueError("speaker queue drop")
    samples = int(re.search(r"audio IN  peak .*?of (\d+) non-zero", log)[1])
    frames = int(re.search(r"audio OUT peak .*?of (\d+) samples non-zero", log)[1]) // 2
    duration = re.search(r"600 frames in ([0-9.]+)s", log)[1]
    extension = re.search(r"speaker extended by (\d+)", log)
    return samples, duration, frames, int(extension[1]) if extension else 0


for cost in [10000, 18000, 19500]:
    a, b = trace("B", cost), trace("A", cost)
    if a[:2] != b[:2] or a[3] or (a != b if cost == 10000 else not (b[2] > a[2] and b[3] > 0)):
        raise ValueError((cost, a, b))
    print(cost, "us per turn, input samples, duration, output frames, added frames", a, b)
PY
