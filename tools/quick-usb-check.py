#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise SELECT > USB on the native launcher with usbmode's stand-in bus."""
from contextlib import closing
import runpy
import sqlite3
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
um = runpy.run_path(str(ROOT / 'tools/usbmode-check.py'))
dw = um['dw']
ACCESSORIES = 'USB Accessories'
FILES = 'File Transfer'
WIFI = 'Wi-Fi File Transfer'


def state(root, role, cap='', computer=0, vbus=0):
    dw.write_whole(root / 'usbrole/state', f'plug=0 ask=0 pin=0 vbus={vbus} computer={computer} '
                   f'role={role} auto=0 paused=0 fed=- {cap}\n')


def run(tmp, name, device, role, cap='', radio=False, occupied=False):
    internal = name in ('internal', 'internal-profile')
    base = tmp / f'base-{name}'
    um['desk'].make_card(base, device, False)

    def prep(root):
        um['r36s_cable'](root)
        um['put'](root / 'radio', 'internal\n' if internal else 'here\n' if radio else 'none\n')
        if occupied:
            (root / 'bus/1-1').mkdir()
        if role:
            state(root, role, cap, computer=int(name == 'previous-computer'))

    start = um['Start'](ROOT / 'build-native/zyperos', tmp, base, name, 'none',
                        'usbdrive usbdrive-hold', device=device, prep=prep)
    w, root = start.walk, start.root
    request = root / 'usbrole/host'

    def check(ok, why):
        if not ok:
            raise RuntimeError(f'{device} {name}: {why} ({w.state()})\n{w.text()[-900:]}')

    def step(key, page, focus):
        check(w.step(key, page, focus), f'{key} to {page}, {focus}')

    def requested(value):
        check(dw.until(lambda: request.read_text() == value + '\n'), f'request {value}')

    def toggle(on):
        check(w.press('a'), 'accept power change')
        requested('on' if on else 'off')
        # usbrole reports the change after the request. Wait for the new
        # value so the old frame cannot satisfy the focus check.
        check(w.afresh(), 'watch the power row')
        state(root, 'host' if on else 'device', cap)
        value = 'On ·' if on else 'Off ·'
        check(dw.until(lambda: any(line.startswith(value) for line in w.drawn_afresh())
                       and w.at(dw.USB, ACCESSORIES)), 'power change keeps focus on USB Accessories')

    try:
        check(w.up(), 'home')
        step('select', dw.SHEET, 'Music')
        if internal:
            step('down', dw.SHEET, 'Brightness')
            step('down', dw.SHEET, 'Volume')
            step('down', dw.SHEET, 'Wi-Fi')
            step('a', 'Wi-Fi', 'Wi-Fi')
            check(w.rows() == ['Wi-Fi', WIFI], 'only the built-in radio and its file transfer')
            step('down', 'Wi-Fi', WIFI)
            step('up', 'Wi-Fi', 'Wi-Fi')
            step('a', dw.SHEET, 'Wi-Fi')
            check(not request.exists(), 'no accessory request without an external port')
            print(f'  ok  {device} {name}', flush=True)
            return
        check(dw.usb_tile(w), 'USB below the two levels')
        if name in ('fixed', 'old', 'onboard', 'sdio'):
            step('a', dw.USB, WIFI if occupied else FILES)
            check(w.rows() == [WIFI if occupied else FILES], 'only the transfer row can be selected')
            check(w.state()['cursor'] == int(name == 'fixed'), 'fixed status only on fixed boards')
            check(not request.exists(), 'no power request')
            if name == 'sdio':
                step('b', dw.SHEET, dw.USB)
                # Without Share Screen, Wi-Fi fills page one's last slot.
                step('right', dw.SHEET, 'Wi-Fi')
                step('r1', dw.SHEET, 'Network')
                step('l1', dw.SHEET, 'Music')
                check(dw.usb_tile(w), 'back to USB')
                step('right', dw.SHEET, 'Wi-Fi')
                # Desk mode has no supplicant. Observe the launcher's
                # preference, which is also what boot reads on the board.
                dbpath = tmp / f'card-{name}/userdata/zyperos.db'
                with closing(sqlite3.connect(dbpath)) as db:
                    w.press('a')
                    check(dw.until(lambda: db.execute("SELECT value FROM settings WHERE key='wifi'").fetchone()
                                   == ('1',)), 'A requests Wi-Fi without leaving the sheet')
                    check(w.at(dw.SHEET, 'Wi-Fi'), 'Wi-Fi still selected')
        elif name == 'pin':
            step('a', dw.USB, ACCESSORIES)
            step('a', ACCESSORIES, 'Ask')
            step('down', ACCESSORIES, 'Automatic')
            step('b', dw.USB, ACCESSORIES)
            check(not request.exists(), 'no unconditional power on a pin-based port')
        elif name == 'adapter':
            step('a', dw.USB, ACCESSORIES)
            step('down', dw.USB, WIFI)
            step('up', dw.USB, ACCESSORIES)
            step('a', ACCESSORIES, 'Cancel')
            check('Turn off USB accessories?' in w.drawn() and
                  'USB devices will disconnect, including Wi-Fi and Bluetooth adapters.' in w.drawn(),
                  'warning explains the disconnect')
            step('b', dw.USB, ACCESSORIES)
            check(not request.exists(), 'cancel keeps the adapter powered')
            step('a', ACCESSORIES, 'Cancel')
            step('right', ACCESSORIES, 'Turn Off')
            toggle(False)
            step('b', dw.SHEET, dw.USB)
        elif name in ('empty', 'pending'):
            step('a', dw.USB, ACCESSORIES)
            step('down', dw.USB, FILES)
            step('a', FILES, WIFI)
            step('down', FILES, dw.CABLE)
            step('a', dw.CABLE, ACCESSORIES if role == 'host' else 'Connect a computer')
            requested('off')
            state(root, 'device')
            check(dw.until(lambda: w.at(dw.CABLE, 'Connect a computer')), 'wait for device role')
            state(root, 'device', vbus=1)
            dw.write_whole(root / 'peer', 'charger\n')
            step('b', FILES, dw.CABLE)
            step('a', dw.CABLE, 'Connect a computer')
            dw.write_whole(root / 'peer', 'computer\n')
            check(dw.until(lambda: w.at(dw.CABLE, 'Web Portal')), 'computer detected')
            check(w.rows() == ['Web Portal', 'Flash Drive', 'Charge Only'], 'file choices only')
        else:
            step('a', dw.USB, ACCESSORIES)
            toggle(role != 'host')
            if name == 'previous-computer':
                (root / 'bus/1-1').mkdir()
                dw.write_whole(root / 'radio', 'here\n')
                check(dw.until(lambda: WIFI in w.drawn_afresh() and w.at(dw.USB, ACCESSORIES)),
                      'adapter arrival changes the transfer row without moving the cursor')
                step('down', dw.USB, WIFI)
            step('b', dw.SHEET, dw.USB)
        print(f'  ok  {device} {name}', flush=True)
    finally:
        start.stop()


def main():
    with tempfile.TemporaryDirectory(prefix='zyper-quick-usb-') as directory:
        tmp = Path(directory)
        run(tmp, 'internal', 'r36s', 'host', 'manual=1', radio=True, occupied=True)
        run(tmp, 'internal-profile', 'r36xx', 'host', 'manual=1', radio=True, occupied=True)
        run(tmp, 'empty', 'g350', 'host')
        run(tmp, 'pending', 'g350', 'device')
        run(tmp, 'previous-computer', 'g350', 'device')
        run(tmp, 'adapter', 'g350', 'host', radio=True, occupied=True)
        run(tmp, 'host-on', 'r36s', 'device', 'manual=1')
        run(tmp, 'host-off', 'r36h', 'host', 'manual=1')
        run(tmp, 'fixed', 'rgb20s', 'host', 'fixed=1')
        run(tmp, 'old', 'r36s', 'host')
        run(tmp, 'onboard', 'r36splus', 'host', 'manual=1', radio=True, occupied=True)
        run(tmp, 'sdio', 'r36ultrax', 'host', 'manual=1', radio=True)
        run(tmp, 'pin', 'pixel2', 'device', 'pin_mode=1')


if __name__ == '__main__':
    main()
