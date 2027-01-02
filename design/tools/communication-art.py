#!/usr/bin/env python3
"""The pictures of how ZyperOS talks to the player (docs/system/communication.md).

    make native
    make communication-art      all of them, into design/illustrations/communication/
    python3 design/tools/communication-art.py --out DIR

Each is a frame that the launcher draws, or the top of one, not a pixel changed: headless,
on the demonstration card of tools/readme-shots.py, in Light, with no art of
any game. design/tools/values-art.py takes them. Needs Pillow.
"""
import argparse
import importlib.util
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('values_art', ROOT / 'design/tools/values-art.py')
values = importlib.util.module_from_spec(spec)
spec.loader.exec_module(values)

# The picture: the card it is on, and the launcher's options
FRAMES = {
    'row': ('demo', ['--menu-tab', '3', '--menu', 'Wi-Fi']),
    'page': ('demo', ['--downloads', '1']),
    'keyboard': ('demo', ['--keyboard']),
    'zyper-waits': ('demo', ['--lastboot', 'stage=L1;reason=W;kernel_time=118.4', '--heatpop', '1500']),
    'toast-done': ('demo', ['--immich', 'said-saved']),
    'toast-failed': ('demo', ['--screen', 'games', '--gm-said', '2']),
    'toast-first': ('demo', ['--screen', 'games', '--said', 'scrape-room']),
    'toast-plain': ('demo', ['--screen', 'games', '--gm-said', '0']),
}
# The one that is values-art.py's too, by its name there
SAME = {'question': 'delete'}

# The pair that stands side by side and ends after a row: a build with no
# ScreenScraper key says so in the row under it. And the four toasts, each the
# strip it stands in, over what is under it
TOAST = 136
TOP = {'row': 604, 'page': 604, 'toast-done': TOAST, 'toast-failed': TOAST, 'toast-first': TOAST, 'toast-plain': TOAST}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path, default=ROOT / 'design/illustrations/communication')
    args = ap.parse_args()
    if not values.BINARY.is_file():
        sys.exit('communication-art: build-native/zyperos is not there: run make native first')
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        frames = values.take_frames(Path(folder), [*FRAMES, *SAME.values()], FRAMES)
    for name in [*FRAMES, *SAME]:
        frame = frames[SAME.get(name, name)]
        frame.crop((0, 0, frame.width, TOP.get(name, frame.height))).save(args.out / (name + '.png'), optimize=True)
    print(f'communication-art: {len(FRAMES) + len(SAME)} pictures in {args.out}')


if __name__ == '__main__':
    main()
