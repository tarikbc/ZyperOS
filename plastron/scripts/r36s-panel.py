#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An R36S panel's overlay, from the device tree its own firmware boots.

    python3 plastron/scripts/r36s-panel.py STOCK.dtb [OUT.dtbo]
    python3 plastron/scripts/r36s-panel.py --clone STOCK.dtb OUT.dtbo [NAME]

R36S units ship with several panels (ZyperOS's docs/devices/r36s.md,
"Panels"), and the one ZyperOS's device tree drives is only the first. The
firmware a unit came with knows its own: its device tree's panel node holds
the panel's init sequence, its timings, its delays and its DSI settings.
This reads them out of that file (STOCK.dtb, from the unit's own card, or a
.dts) and writes a device tree overlay that puts them on ZyperOS's panel for
ROCKNIX's generic-dsi driver, which plastron's R36S kernel has built in:
OUT.dtbo, overlays/mipi-panel.dtbo by default. Copy it to the R36S card's
boot partition (R36SBOOT) as overlays/mipi-panel.dtbo, where its boot script
lays it over the device tree (board/r36s/boot-prelude.cmd).

With --clone, a clone board's whole overlay for ZyperOS's clone tree
(board/r36s/dts/rk3326-gameconsole-r36s-clone-zyperos.dts): the panel as
above, with its reset and power, the sticks' enable line, the speaker's
amplifier and the battery, from the board's stock tree (a .dtb), as
board/r36s/overlays/clone-*.dtbo are made (their README). NAME names a board
the overlay serves with others. A tree that differs from the clone tree's
lines is refused, with what differs.

Needs dtc (Device Tree Compiler: `brew install dtc`, `apt install
device-tree-compiler`). Written from the formats alone: the Rockchip BSP's
panel-init-sequence (each command its data type, its delay in ms and its
length, then its bytes) and generic-dsi's panel_description lines (G for
the panel's globals, M for a mode, I for an init command), as plastron's
kernel patch 4-rocknix-panel-generic-dsi.patch reads them.
"""
import hashlib
import os
import re
import struct
import subprocess
import sys

# Panels with no enable wait, known by their init sequence (the sha256 of
# their I lines, joined by newlines). Panel 4v22, an NV3051D (stock tree
# rk3326-r36s-panel4-type2-linux.dtb): its table already ends with SLPOUT
# and 200 ms, then DISPON and 20 ms, as mainline's
# panel-newvision-nv3051d.c powers this controller up, with nothing after;
# generic-dsi's own DISPON and SLPOUT after the table do nothing in Display
# On and Sleep Out mode (New Vision's NV3052C datasheet, V01, p.46 and
# p.39; the NV3051D's own is not public). On my R36S (board V21) its boot
# logo shows 0.12 s sooner without the 120 ms. The other panels keep it:
# none of them was tested.
NO_ENABLE_WAIT = {
    '751b6b95703be8be3c7c28f2863391937cd420063a40762441206a23cd35a996': 'panel 4v22',
}

# Panels whose stock trees give another panel's size, known by their init
# sequence as above: (width, height) in mm, what the overlay's G line says
# instead. The R36S Plus's ST7703, 720x720 (board R36S Plus-V20 2025-03-18):
# all three of its stock trees (dArkOSen-R36S's, dArkOSRE-R36's and
# arkos4clone's) say 153 x 85, a 16:9 panel's, for a 4.0 in square, 71.8 mm
# a side by its diagonal (no unit measured yet).
PANEL_SIZE = {
    '2819d4e2bab93b8616025875d5ce965db86a65af7154ceea8cc6fae179a7624b': (72, 72, 'the R36S Plus\'s 4.0 in square'),
}


def dts_of(path):
    """The device tree as text: a .dts as it is, a .dtb through dtc"""
    with open(path, 'rb') as f:
        head = f.read(4)
    if head == b'\xd0\x0d\xfe\xed':
        return subprocess.run(['dtc', '-q', '-I', 'dtb', '-O', 'dts', path], check=True,
                              capture_output=True, text=True).stdout
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()


def node_around(text, at):
    """The node that holds position `at`: its body, from its { to its }"""
    depth, i = 0, at
    while i > 0:
        i -= 1
        if text[i] == '}':
            depth += 1
        elif text[i] == '{':
            if depth == 0:
                break
            depth -= 1
    start, depth, j = i, 0, i
    while j < len(text):
        if text[j] == '{':
            depth += 1
        elif text[j] == '}':
            depth -= 1
            if depth == 0:
                return text[start:j + 1]
        j += 1
    sys.exit('r36s-panel: the panel node does not end')


def cells(body, name, default=None):
    """A property's <cells> as integers, from the node's own lines only"""
    m = re.search(r'^\s*' + re.escape(name) + r'\s*=\s*<([^>]*)>;', body, re.M)
    if not m:
        return default
    return [int(v, 0) for v in m.group(1).split()]


def one(body, name, default=None):
    v = cells(body, name)
    return v[0] if v else default


def own_lines(body):
    """The node's own properties, without its children's"""
    out, depth = [], 0
    for line in body.splitlines()[1:]:
        if '{' in line:
            depth += 1
        if depth == 0:
            out.append(line)
        if '}' in line:
            depth -= 1
    return '\n'.join(out)


def timings(body):
    """Each mode under display-timings: (name, phandle, its numbers)"""
    m = re.search(r'display-timings\s*\{', body)
    if not m:
        sys.exit('r36s-panel: the panel node has no display-timings')
    dt = node_around(body, m.end())
    native = one(own_lines(dt), 'native-mode')
    modes = []
    # A mode node, with its label when dtc -@ kept one ("timing0: original {")
    for mm in re.finditer(r'\n\s*(?:[\w-]+:\s*)?([\w@,.-]+)\s*\{', dt[1:]):
        sub = node_around(dt, mm.end() + 1)
        get = lambda n: one(sub, n, 0)
        modes.append((mm.group(1), get('phandle'), {
            'clock': get('clock-frequency') // 1000,
            'h': (get('hactive'), get('hfront-porch'), get('hsync-len'), get('hback-porch')),
            'v': (get('vactive'), get('vfront-porch'), get('vsync-len'), get('vback-porch')),
        }))
    if not modes:
        sys.exit('r36s-panel: display-timings has no mode')
    return modes, native


def init_lines(seq):
    """The BSP's panel-init-sequence as generic-dsi's I lines: each command
    the bytes it sends (seq=), and the wait after it (wait=, in hex, as the
    driver reads it)"""
    out, i = [], 0
    while i + 3 <= len(seq):
        kind, delay, n = seq[i], seq[i + 1], seq[i + 2]
        data = seq[i + 3:i + 3 + n]
        if len(data) < n:
            sys.exit('r36s-panel: panel-init-sequence ends inside a command')
        if kind not in (0x05, 0x15, 0x39, 0x03, 0x13, 0x23, 0x29):
            sys.exit('r36s-panel: unknown command type 0x%02x in panel-init-sequence' % kind)
        line = 'I seq=' + ''.join('%02x' % b for b in data)
        if delay:
            line += ' wait=%x' % delay
        out.append(line)
        i += 3 + n
    return out


def panel_description(text, src):
    """The panel's generic-dsi lines out of a stock tree's text: its G line,
    one M line and its I lines; and the mode, the format and the number of
    init commands, for the report"""
    m = re.search(r'panel-init-sequence\s*=\s*\[([0-9a-fA-F\s]*)\]', text)
    if not m:
        sys.exit('r36s-panel: no panel-init-sequence in %s: not an R36S firmware\'s device tree?' % src)
    body = node_around(text, m.start())
    props = own_lines(body)
    seq = [int(b, 16) for b in m.group(1).split()]
    modes, native = timings(body)
    width, height = one(props, 'width-mm', 52), one(props, 'height-mm', 70)
    # The panel's power-up waits and DSI flags as the overlay that lit
    # board R36S-V12's panel 4 has them (ZyperOS #478): prepare 20 ms, reset
    # 150, init 20, enable 120, ready 20, and the DSI clock off between
    # transfers (MIPI_DSI_CLOCK_NON_CONTINUOUS, 0x400) over the stock tree's
    # flags. The stock trees' own delay properties are the BSP driver's, which
    # counts its waits differently, and generic-dsi's would reset for 1 ms.
    delays = (20, 150, 20, 120, 20)
    init = init_lines(seq)
    known = hashlib.sha256('\n'.join(init).encode()).hexdigest()
    no_enable = NO_ENABLE_WAIT.get(known)
    if known in PANEL_SIZE:
        width, height = PANEL_SIZE[known][:2]
    if no_enable:
        delays = (20, 150, 20, 0, 20)
    fmt = {0: 'rgb888', 1: 'rgb666', 2: 'rgb666_packed', 3: 'rgb565'}.get(one(props, 'dsi,format', 0), 'rgb888')
    lines = ['G size=%d,%d delays=%s format=%s lanes=%d flags=0x%x' % (
        width, height, ','.join(str(d) for d in delays), fmt, one(props, 'dsi,lanes', 4),
        one(props, 'dsi,flags', 0x3) | 0x400)]
    # One mode, the one nearest 60 Hz: several stock trees make the native
    # one 68 to 78 Hz ("original") and keep a 60 Hz one beside it
    # ("adjust"), which games want; the others' extra modes keep the clock
    # with porches that do not give their rates
    rate = lambda t: t['clock'] * 1000.0 / (sum(t['h']) * sum(t['v']))
    t = min((t for _, _, t in modes), key=lambda t: abs(rate(t) - 60))
    lines.append('M clock=%d horizontal=%s vertical=%s default=1' % (
        t['clock'], ','.join(map(str, t['h'])), ','.join(map(str, t['v']))))
    lines += init
    return lines, t, fmt, no_enable, len(init)


def described(lines, indent='\t'):
    """panel_description = the lines, one string a line"""
    out = [indent + 'panel_description =']
    out += [indent + '\t"%s"%s' % (l, ',' if k < len(lines) - 1 else ';') for k, l in enumerate(lines)]
    return out


def dtc_overlay(dts, dst):
    """The overlay's text beside it (NAME.dts) and dtc's build of it (dst)"""
    os.makedirs(os.path.dirname(dst) or '.', exist_ok=True)
    out = dst[:-5] + '.dts' if dst.endswith('.dtbo') else dst + '.dts'
    with open(out, 'w') as f:
        f.write('\n'.join(dts))
    subprocess.run(['dtc', '-q', '-@', '-I', 'dts', '-O', 'dtb', '-o', dst, out], check=True)


# ---- --clone: a clone board's overlay ---------------------------------------
#
# The R36S clone boards wire the panel's reset and power, the sticks' enable
# and the speaker's amplifier each its own way, and their batteries differ;
# the rest (the buttons, the rails, the DC port, the OTG port's 5 V, the
# second slot) is the same on all of them and is ZyperOS's clone tree's,
# rk3326-gameconsole-r36s-clone-zyperos.dts. This reads a clone's stock tree
# as rocknix_dtbo.py does, which ROCKNIX runs at a clone's first start
# (stolen/overlay_server at 04e5e55b82d30c5c03d060f44cb6d7cd8840f531, MIT,
# (c) 2025 Danil Zagoskin: the panel, its reset, its power switch or enable
# line, the joypad's lines, the headphone jack and the amplifier), and
# writes them as
# an overlay on that tree's labels, which are ROCKNIX's EE clone's
# (rk3326-gameconsole-eeclone.dts). What the clone tree takes as given is
# checked against the stock tree here, and a board that differs is refused
# rather than written wrong.

# The clone tree's: each GPIO line it holds for every board, as (bank, pin,
# active low) as the board's stock tree names it, and the buttons' pins
CLONE_TREE = {
    'dc_det': (3, 5, 0),       # the DC port (dc-charger)
    'vcc_host': (3, 4, 0),     # the OTG port's 5 V
    'sdio_cd': (0, 2, 1),      # the second slot's card detect
    'hp_det': (2, 22, 1),      # the headphone jack (the clone tree reads it
                               # active high: its dts says why)
}
CLONE_BUTTONS = {(2, 13), (2, 14), (3, 10), (3, 11), (3, 12), (3, 13), (3, 14), (3, 16),
                 (3, 17), (3, 18), (3, 19), (3, 20), (3, 21), (3, 22), (3, 23), (3, 24), (3, 25)}
# The RK817's rails a panel's power can be on, by the clone tree's labels
PMIC_RAILS = {'LDO_REG8': 'vcc3v0_dvp'}
GPIO_BANKS = {'ff040000': 0, 'ff250000': 1, 'ff260000': 2, 'ff270000': 3}


class Node:
    def __init__(self, name, parent):
        self.name, self.parent, self.props, self.kids = name, parent, {}, []

    def u32s(self, k):
        v = self.props.get(k)
        return None if v is None else list(struct.unpack('>%dI' % (len(v) // 4), v))

    def text(self, k):
        v = self.props.get(k)
        return None if v is None else v.rstrip(b'\0').decode(errors='replace')

    def walk(self):
        yield self
        for k in self.kids:
            yield from k.walk()

    def child(self, name):
        return next((k for k in self.kids if k.name == name), None)

    def on(self):
        return self.text('status') in (None, 'okay', 'ok')


def fdt_tree(path):
    """A .dtb's nodes (a .dts through dtc first): the flattened tree's own
    format, its structure block's tokens over its strings block"""
    with open(path, 'rb') as f:
        data = f.read()
    if data[:4] != b'\xd0\x0d\xfe\xed':
        data = subprocess.run(['dtc', '-q', '-I', 'dts', '-O', 'dtb', path], check=True,
                              capture_output=True).stdout
    _, _, off_struct, off_strings = struct.unpack('>IIII', data[:16])
    i, root, cur = off_struct, None, None
    while True:
        tok, = struct.unpack('>I', data[i:i + 4])
        i += 4
        if tok == 1:            # FDT_BEGIN_NODE
            end = data.index(b'\0', i)
            node = Node(data[i:end].decode(), cur)
            i = (end + 4) & ~3
            if cur:
                cur.kids.append(node)
            else:
                root = node
            cur = node
        elif tok == 2:          # FDT_END_NODE
            cur = cur.parent
        elif tok == 3:          # FDT_PROP
            size, name_at = struct.unpack('>II', data[i:i + 8])
            i += 8
            end = data.index(b'\0', off_strings + name_at)
            cur.props[data[off_strings + name_at:end].decode()] = data[i:i + size]
            i = (i + size + 3) & ~3
        elif tok == 9:          # FDT_END
            return root


class Stock:
    """A stock tree, with its phandles resolved"""
    def __init__(self, path):
        self.root = fdt_tree(path)
        self.by_phandle = {}
        for n in self.root.walk():
            v = n.u32s('phandle')
            if v:
                self.by_phandle[v[0]] = n

    def find(self, test):
        return [n for n in self.root.walk() if test(n)]

    def gpio(self, node, prop):
        """A GPIO property's line as (bank, pin, active low), or None. A
        phandle that names no GPIO bank (some stock trees carry numbers
        copied from another tree) is no line."""
        v = node.u32s(prop)
        if not v or len(v) != 3:
            return None
        bank = self.by_phandle.get(v[0])
        if bank is None or 'gpio-controller' not in bank.props or '@' not in bank.name:
            return None
        b = GPIO_BANKS.get(bank.name.split('@')[1])
        return None if b is None else (b, v[1], v[2] & 1)


def pin_name(line):
    return 'gpio%d P%s%d' % (line[0], 'ABCD'[line[1] // 8], line[1] % 8)


def gpio_cells(line):
    return '<&gpio%d %d %d>;\t/* %s, active %s */' % (
        line[0], line[1], line[2], pin_name(line), 'low' if line[2] else 'high')


def pins_cells(line, pull='pcfg_pull_none'):
    return '<%d %d 0 &%s>;\t/* %s, a GPIO */' % (line[0], line[1], pull, pin_name(line))


def clone_main(args):
    if len(args) not in (2, 3):
        sys.exit('usage: r36s-panel.py --clone STOCK.dtb OUT.dtbo [NAME]')
    src, dst = args[:2]
    st = Stock(src)
    # The board's name: its stock tree's model, or NAME for an overlay that
    # serves several boards with the same facts
    model = (args[2] if len(args) == 3 else '') or st.root.text('model') or os.path.basename(src)
    refuse = lambda why: sys.exit('r36s-panel: %s: %s' % (model, why))

    panel = next(iter(st.find(lambda n: 'panel-init-sequence' in n.props)), None)
    if panel is None:
        refuse('no panel-init-sequence: not a stock tree?')
    lines, t, fmt, no_enable, n_init = panel_description(dts_of(src), src)

    # The panel's reset, and its power: a switch on a GPIO (a fixed
    # regulator, which the clone tree's vcc18_lcd0 is), an RK817 rail, or an
    # enable line on the panel itself
    reset = st.gpio(panel, 'reset-gpios')
    if reset is None:
        refuse('the panel has no reset line')
    enable = st.gpio(panel, 'enable-gpios')
    switch = rail = None
    psu = panel.u32s('power-supply')
    if psu:
        reg = st.by_phandle.get(psu[0])
        if reg is not None and reg.text('compatible') == 'regulator-fixed':
            switch = st.gpio(reg, 'gpio')
            if switch is None or switch[2] or 'enable-active-high' not in reg.props:
                refuse('the panel\'s power switch is not a GPIO on while high')
        elif reg is not None and reg.name in PMIC_RAILS:
            rail = PMIC_RAILS[reg.name]
        else:
            refuse('the panel\'s power is on %s, which the clone tree has no label for' %
                   (reg.name if reg is not None else 'nothing'))
    elif enable is None:
        refuse('the panel has neither a power supply nor an enable line')

    # The joypad: its sticks' lines and channels, and its buttons on the
    # clone tree's pins
    pad = next(iter(st.find(lambda n: n.text('compatible') in ('odroidgo3-joypad', 'rocknix-singleadc-joypad'))), None)
    if pad is None:
        refuse('no odroidgo3-joypad')
    amux = {k: st.gpio(pad, k) for k in ('amux-en-gpios', 'amux-a-gpios', 'amux-b-gpios')}
    if None in amux.values():
        refuse('the sticks\' lines are not all GPIOs')
    mapping = pad.u32s('amux-channel-mapping') or [0, 1, 2, 3]
    inverts = [k for k in ('invert-absx', 'invert-absy', 'invert-absrx', 'invert-absry') if k in pad.props]
    buttons = {st.gpio(k, 'gpios')[:2] for k in pad.kids if st.gpio(k, 'gpios')}
    if buttons != CLONE_BUTTONS:
        refuse('its buttons are on other pins than the clone tree\'s (%s)' %
               ', '.join(pin_name(b + (0,)) for b in sorted(buttons ^ CLONE_BUTTONS)))

    # The volume keys on the ADC, as the clone tree has them
    if not st.find(lambda n: n.on() and n.text('compatible') in ('rockchip,key', 'adc-keys')):
        refuse('its volume keys are not on the ADC')

    # The lines the clone tree holds for every board, as this tree has them
    charger = next(iter(st.find(lambda n: n.text('compatible') == 'rk817,charger')), None)
    host = next(iter(st.find(lambda n: n.name == 'vcc_host' or n.text('regulator-name') == 'vcc_host')), None)
    sdio = next(iter(st.find(lambda n: n.name.endswith('@ff380000') and n.on())), None)
    sound = next(iter(st.find(lambda n: n.name == 'rk817-sound')), None)
    have = {
        'dc_det': charger and st.gpio(charger, 'dc_det_gpio'),
        'vcc_host': host and st.gpio(host, 'gpio'),
        'sdio_cd': sdio and st.gpio(sdio, 'cd-gpios'),
        'hp_det': sound and st.gpio(sound, 'simple-audio-card,hp-det-gpio'),
    }
    for k, want in CLONE_TREE.items():
        if have[k] != want:
            refuse('its %s is %s, the clone tree\'s %s' % (
                k, pin_name(have[k]) if have[k] else 'none', pin_name(want)))
    if any(n.on() and n.name.endswith('@ff390000') for n in st.root.walk()):
        refuse('its eMMC is on: the clone tree boots from the SD card')

    # The speaker's amplifier: the codec's spk-ctl-gpios (the BSP codec's
    # external amplifier), or none
    codec = next(iter(st.find(lambda n: n.text('compatible') == 'rockchip,rk817-codec')), None)
    amp = codec and st.gpio(codec, 'spk-ctl-gpios')

    # The battery: the BSP battery's capacity and curve (21 voltages from
    # empty to full, in mV), resistance (mOhm), and its charger's current,
    # voltage and end current (mA, mV)
    bat = next(iter(st.find(lambda n: n.text('compatible') == 'rk817,battery')), None)
    if bat is None or charger is None:
        refuse('no rk817 battery and charger')
    one_of = lambda n, k: (n.u32s(k) or [None])[0]
    capacity, res = one_of(bat, 'design_capacity'), one_of(bat, 'bat_res')
    ocv = bat.u32s('ocv_table')
    current, voltage = one_of(charger, 'max_chrg_current'), one_of(charger, 'max_chrg_voltage')
    finish = one_of(charger, 'chrg_finish_cur')
    if not (capacity and res and current and voltage and finish and ocv and len(ocv) == 21):
        refuse('its battery or charger misses a number')

    name = os.path.basename(dst)[:-5] if dst.endswith('.dtbo') else os.path.basename(dst)
    dts = ['/dts-v1/;', '/plugin/;', '',
           '/*',
           ' * The R36S clone board %s, on ZyperOS\'s clone tree' % model,
           ' * (rk3326-gameconsole-r36s-clone-zyperos.dts), from the stock tree of',
           ' * %s (%s)' % (st.root.text('model'), os.path.join(
               os.path.basename(os.path.dirname(os.path.abspath(src))), os.path.basename(src))),
           ' * by plastron/scripts/r36s-panel.py --clone',
           ' */']
    if no_enable:
        dts.append('/* %s: no enable wait (NO_ENABLE_WAIT in r36s-panel.py says why) */' % no_enable)
    dts += ['', '&{/} {', '\tmodel = "R36S clone: %s";' % model, '};', '']
    dts += ['/* Its panel, on its own reset and power */',
            '&internal_display {', '\tcompatible = "rocknix,generic-dsi";']
    dts += described(lines)
    dts += ['\treset-gpios = ' + gpio_cells(reset)]
    if enable:
        dts += ['\tenable-gpios = ' + gpio_cells(enable)]
    supply = rail or 'vcc18_lcd0'
    dts += ['\tvdd-supply = <&%s>;' % supply, '\tiovcc-supply = <&%s>;' % supply, '};', '',
            '&lcd_rst {', '\trockchip,pins = ' + pins_cells(reset), '};', '']
    if switch:
        dts += ['/* Its power switch */',
                '&vcc18_lcd0 {', '\tgpio = ' + gpio_cells(switch), '};', '',
                '&vcc18_lcd_n {', '\trockchip,pins = ' + pins_cells(switch), '};', '']
    else:
        dts += ['/* No power switch: %s */' % ('the RK817\'s %s' % rail if rail else 'the panel\'s enable line'),
                '&vcc18_lcd0 {', '\tstatus = "disabled";', '};', '']
    dts += ['/* Its sticks\' multiplexer */',
            '&joypad {',
            '\tamux-en-gpios = ' + gpio_cells(amux['amux-en-gpios']),
            '\tamux-a-gpios = ' + gpio_cells(amux['amux-a-gpios']),
            '\tamux-b-gpios = ' + gpio_cells(amux['amux-b-gpios']),
            '\tamux-channel-mapping = <%s>;' % ' '.join(map(str, mapping))]
    dts += ['\t%s;' % k for k in inverts]
    dts += ['};', '']
    # The sound card with the amplifier when the stock tree's codec has
    # one's line (spk-ctl-gpios), as rocknix_dtbo.py chooses; without one,
    # the card whose speaker is the RK817's own class D (SPKO), which the
    # stock kernel's codec plays the speaker on when its tree names no
    # external amplifier (the Rockchip BSP's rk817_codec.c, use-ext-amplifier)
    if amp:
        dts += ['/* Its speaker on an amplifier of its own, from the headphone output */',
                '&spk_amp {', '\tstatus = "okay";', '\tenable-gpios = ' + gpio_cells(amp), '};', '',
                '&spk_amp_enable_h {', '\trockchip,pins = ' + pins_cells(amp), '};', '',
                '&{/rk817-sound-amplified} {', '\tstatus = "okay";', '};', '']
    else:
        dts += ['/* No amplifier line in its stock tree: its speaker on the RK817\'s class D (SPKO) */',
                '&{/rk817-sound-simple} {', '\tstatus = "okay";', '};', '']
    pairs = ', '.join('<%d %d>' % (mv * 1000, 100 - 5 * k) for k, mv in enumerate(reversed(ocv)))
    dts += ['/* Its battery and charging */',
            '&battery {',
            '\tcharge-full-design-microamp-hours = <%d>;' % (capacity * 1000),
            '\tfactory-internal-resistance-micro-ohms = <%d>;' % (res * 1000),
            '\tconstant-charge-current-max-microamp = <%d>;' % (current * 1000),
            '\tconstant-charge-voltage-max-microvolt = <%d>;' % (voltage * 1000),
            '\tcharge-term-current-microamp = <%d>;' % (finish * 1000),
            '\tocv-capacity-table-0 = %s;' % pairs,
            '};', '']
    dtc_overlay(dts, dst)
    print('r36s-panel: %s: %s: reset %s, power %s, sticks %s, %s, %d init commands, %dx%d' % (
        dst, model, pin_name(reset),
        pin_name(switch) if switch else rail or 'enable ' + pin_name(enable),
        pin_name(amux['amux-en-gpios']), 'amplifier ' + pin_name(amp) if amp else 'no amplifier',
        n_init, t['h'][0], t['v'][0]))


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--clone':
        return clone_main(sys.argv[2:])
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__.split('\n\n')[1])
    src = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) == 3 else 'overlays/mipi-panel.dtbo'
    text = dts_of(src)
    lines, t, fmt, no_enable, n_init = panel_description(text, src)
    dts = ['/dts-v1/;', '/plugin/;', '',
           '/* A panel, from %s, by plastron/scripts/r36s-panel.py */' % os.path.basename(src)]
    if no_enable:
        dts.append('/* %s: no enable wait (NO_ENABLE_WAIT in r36s-panel.py says why) */' % no_enable)
    size = PANEL_SIZE.get(hashlib.sha256('\n'.join(l for l in lines if l.startswith('I ')).encode()).hexdigest())
    if size:
        dts.append('/* %s: %d x %d mm, not the stock tree\'s size (PANEL_SIZE in r36s-panel.py says why) */'
                   % (size[2], size[0], size[1]))
    dts += ['&internal_display {', '\tcompatible = "rocknix,generic-dsi";']
    dts += described(lines)
    dts += ['};', '']
    dtc_overlay(dts, dst)
    print('r36s-panel: %s: %d init commands, %d mode(s), %dx%d %s' % (
        dst, n_init, 1, t['h'][0], t['v'][0], fmt))
    print('r36s-panel: copy it to the R36S card\'s boot partition as overlays/mipi-panel.dtbo')


if __name__ == '__main__':
    main()
