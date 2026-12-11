#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""make check-brickpro-board: the TrimUI Brick Pro on the Brick's image.

The Brick Pro (TG4040) is the Brick's A133P on a board of its own. Its
device tree, board/brick/dts/sun50iw10p1-trimui-brickpro.dts, includes the
Brick's and changes only what TrimUI's own Brick Pro tree (firmware 1.1.1,
sunxi.fex) has otherwise, written out here by hand, apart from the tree:

  - the panel's timings and backlight pin (lcd0), twi3 on PE3/PE4 with its
    alias (the sticks' bus, /dev/i2c-3), the battery's 5000 mAh (TrimUI's
    box and product page; its tree still has the Brick's 3000);
  - the sticks' 5 V on PD11 as a fixed regulator that stays on, and so no
    led_power_gpio on the LED controller, as TrimUI's tree has none;
  - its keys and sticks (the brick-pad node), which check-brick-pad holds to
    TrimUI's input daemon;
  - nothing else: every other property of the two compiled trees is the same.

The panel: kernel patch 0053 adds the gh7003, the Brick Pro's panel, as
TrimUI's Brick Pro U-Boot has it: its 167 commands and waits, written out
here as that U-Boot's table at 0x4a09e8c4 reads (count,command:parameters),
checked after the Brick's six by 0xda-0xdc reading 70 03 0a, and left out of
the Smart Pro's set. The jd9168 table the Brick Pro's U-Boot sends its other
panel is the Brick's, byte for byte.

The image: the kernel's build makes every sun50iw10p1-trimui-*.dts in the
board's folder, post-image.sh copies every tree, and the card has
a/brickpro.dtb beside a/brick.dtb.

Host Python and dtc, no device."""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
BOARD = os.path.join(ROOT, 'plastron', 'buildroot', 'board', 'brick')
fails = 0

# TrimUI's Brick Pro U-Boot (firmware 1.1.1, u-boot.fex in its boot package),
# its gh7003 table: count,command:parameters, and its waits
GH7003 = ''.join([
    '1,ee:01 1,ea:07 1,eb:12 1,0a:5f 1,17:35 1,1d:44 1,21:01 1,28:28 1,29:19 1,2a:63 1,2b:2f 1,2c:cf '
    '1,2d:33 1,ee:02 1,39:9f 1,00:00 1,01:0c 1,02:12 1,03:05 1,04:0f 1,05:37 1,06:0e 1,07:12 1,08:14 '
    '1,09:0e 1,0a:11 1,0b:58 1,0c:13 1,0d:18 1,0e:3a 1,0f:3d 1,10:3f 1,20:0d 1,21:0e 1,22:12 1,23:05 '
    '1,24:09 1,25:31 1,26:0a 1,27:0c 1,28:0c 1,29:0e 1,2a:11 1,2b:58 1,2c:13 1,2d:18 1,2e:3a 1,2f:3d '
    '1,30:3f 1,ee:04 1,00:04 1,01:01 1,02:80 1,03:04 1,04:00 1,06:07 1,07:05 1,08:12 1,09:0a 1,0a:1e '
    '1,0b:00 1,20:40 1,22:80 1,24:08 1,2a:00 1,30:1f 1,40:80 1,41:55 1,ee:05 1,00:00 1,01:08 1,02:05 '
    '1,03:05 1,07:04 1,08:0c 1,09:00 1,0a:1f 1,0b:35 1,0c:66 1,10:09 1,11:0f 1,12:05 1,13:05 1,19:19 '
    '1,1a:f6 1,40:55 1,41:00 1,43:03 1,44:01 1,45:81 1,46:05 1,ee:06 1,00:45 1,02:01 1,04:88 1,06:cd '
    '1,08:ef 1,09:cd 1,0a:ab 1,0b:89 1,0c:67 1,0d:45 1,0e:23 1,0f:01 1,ee:07 1,00:3c 1,01:3c 1,02:3c '
    '1,03:3c 1,04:3c 1,05:3c 1,06:0c 1,07:3c 1,08:05 1,09:01 1,0a:1f 1,0b:1d 1,0c:1b 1,0d:19 1,0e:17 '
    '1,0f:15 1,10:13 1,11:11 1,12:08 1,13:3c 1,14:3c 1,15:0d 1,20:3c 1,21:3c 1,22:3c 1,23:3c 1,24:3c '
    '1,25:3c 1,26:0c 1,27:3c 1,28:04 1,29:00 1,2a:1e 1,2b:1c 1,2c:1a 1,2d:18 1,2e:16 1,2f:14 1,30:12 '
    '1,31:10 1,32:08 1,33:3c 1,34:3c 1,35:0d 1,ee:08 1,10:00 1,12:da 1,13:db 1,14:10 1,22:69 1,ee:0f '
    '1,00:01 1,01:10 1,ee:00 1,ea:00 1,eb:00 1,36:42 1,35:00 0,11: wait:250 0,29: wait:250 END '
]).split()

# And its jd9168 table, which is the Brick's
JD9168 = ''.join([
    '3,df:9168f9 1,de:00 2,b2:007e 2,b3:007e 6,c1:001000000000 7,bb:02240761194444 2,be:1af2 '
    '14,c3:10175a175a0505050515153105df 7,c4:118000df090614 '
    '23,ce:0003030303030303030303030303030303030303030f03 9,cf:00014001ca01ca01ca '
    '23,d0:001f1f1f1f1f1f1f1f1f1f03010507090b1e151f1f151f '
    '23,d1:001f1f1f1f1f1f1f1f1f1f02000406080a1e151f1f151f '
    '23,d2:001f1f1f1f1f1f1f1f1f1f00020a0806041f151f1f151e '
    '23,d3:001f1f1f1f1f1f1f1f1f1f01030b0907051f151f1f151e '
    '37,d4:3000000400060000000000030300110001c0040101118001c00501010000000400061802e3 '
    '8,d5:6873000808000300 6,b7:00d80000d800 '
    '38,c8:7f695a4e4a3b402a4443446351594c483a280f7f695a4e4a3b402a4443446351594c483a280f 1,de:02 '
    '4,bb:005b5c41 3,b5:005a0a 1,c6:22 1,d7:12 3,cc:150435 1,de:00 1,35:00 0,11: wait:120 0,29: '
    'wait:50 END '
]).split()

# What the Brick Pro's tree has otherwise than the Brick's: path:property
# and its value as dtc -s prints it (TrimUI's tree, firmware 1.1.1)
WANT = {
    '//aliases:twi3': '"/soc@03000000/twi@0x05002c00", "/soc@03000000/twi@0x05002c00"',
    '//soc@03000000/lcd0@01c0c000:lcd_bl_en': '<0x45 0x07 0x0b 0x01 0x01 0x00 0x03 0x01>',
    '//soc@03000000/lcd0@01c0c000:lcd_dclk_freq': '<0x39>',
    '//soc@03000000/lcd0@01c0c000:lcd_hbp': '<0x28>',
    '//soc@03000000/lcd0@01c0c000:lcd_hspw': '<0x0a>',
    '//soc@03000000/lcd0@01c0c000:lcd_ht': '<0x4a0>',
    '//soc@03000000/lcd0@01c0c000:lcd_vbp': '<0x0b>',
    '//soc@03000000/lcd0@01c0c000:lcd_vt': '<0x320>',
    '//soc@03000000/ledc@0x05018000:led_power_gpio': None,
    '//soc@03000000/pinctrl@0300b000/twi3@0:allwinner,muxsel': '<0x02>',
    '//soc@03000000/pinctrl@0300b000/twi3@0:allwinner,pins': '"PE3", "PE4"',
    '//soc@03000000/pinctrl@0300b000/twi3@1:allwinner,pins': '"PE3", "PE4"',
    '//soc@03000000/s_twi@0x07081400/pmu@34/bat-power-supply:pmu_battery_cap': '<0x1388>',
    '//soc@03000000/twi@0x05002c00:#address-cells': '<0x01>',
    '//soc@03000000/twi@0x05002c00:#size-cells': '<0x00>',
    '//soc@03000000/twi@0x05002c00:clock-frequency': '<0x30d40>',
    '//soc@03000000/twi@0x05002c00:clocks': 'twi3',
    '//soc@03000000/twi@0x05002c00:compatible': '"allwinner,sun50i-twi"',
    '//soc@03000000/twi@0x05002c00:device_type': '"twi3"',
    '//soc@03000000/twi@0x05002c00:interrupts': '<0x00 0x0a 0x04>',
    '//soc@03000000/twi@0x05002c00:pinctrl-0': 'twi3@0',
    '//soc@03000000/twi@0x05002c00:pinctrl-1': 'twi3@1',
    '//soc@03000000/twi@0x05002c00:pinctrl-names': '"default", "sleep"',
    '//soc@03000000/twi@0x05002c00:reg': '<0x00 0x5002c00 0x00 0x400>',
    '//soc@03000000/twi@0x05002c00:status': '"okay"',
    '//soc@03000000/twi@0x05002c00:twi-supply': 'aldo2',
    '//soc@03000000/twi@0x05002c00:twi_vol': '<0x325aa0>',
    '//vcc-5v-sticks:compatible': '"regulator-fixed"',
    '//vcc-5v-sticks:enable-active-high': '',
    '//vcc-5v-sticks:gpio': '<0x45 0x03 0x0b 0x01 0x01 0x01 0x01>',
    '//vcc-5v-sticks:regulator-always-on': '',
    '//vcc-5v-sticks:regulator-boot-on': '',
    '//vcc-5v-sticks:regulator-max-microvolt': '<0x4c4b40>',
    '//vcc-5v-sticks:regulator-min-microvolt': '<0x4c4b40>',
    '//vcc-5v-sticks:regulator-name': '"vcc-5v-sticks"',
}


def check(ok, what):
    global fails
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        fails += 1


def read(rel):
    with open(os.path.join(ROOT, rel)) as f:
        return f.read()


def strings(v):
    """A property's value as dtc 1.8 prints it: a string list is the same
    bytes written either way, "a", "b" or "a\\0b" (dtc 1.7, Ubuntu 24.04's
    and CI's, prints a .dtb's list the second way), so a string's \\0 ends
    one string and starts the next"""
    if not v.startswith('"'):
        return v
    parts = [p for s in re.findall(r'"((?:[^"\\]|\\.)*)"', v) for p in re.split(r'(?<!\\)\\0', s)]
    return ', '.join('"%s"' % p for p in parts)


def tree(dts):
    """A device tree source compiled and printed back, as path:property ->
    value, phandles named by the node they point at; a string list as dtc 1.8
    prints it, whichever dtc printed it (strings)"""
    with tempfile.TemporaryDirectory() as t:
        dtb = os.path.join(t, 'x.dtb')
        subprocess.run(['dtc', '-q', '-I', 'dts', '-O', 'dtb', '-o', dtb, dts], check=True, cwd=os.path.dirname(dts))
        text = subprocess.run(['dtc', '-q', '-s', '-I', 'dtb', '-O', 'dts', dtb], check=True,
                              capture_output=True, text=True).stdout
    nodes, props, path = {}, {}, []
    for line in text.split('\n'):
        s = line.strip()
        m = re.match(r'^(?:[\w-]+: )?([^=;{]+?)\s*\{$', s)
        if m:
            path.append(m.group(1).strip())
            continue
        if s == '};':
            path.pop()
            continue
        m = re.match(r'^phandle = <(0x[0-9a-f]+)>;$', s)
        if m:
            nodes[m.group(1)] = path[-1]
        if s.endswith(';'):
            k, _, v = s[:-1].partition('=')
            k = k.strip()
            if k not in ('phandle', 'linux,phandle'):
                props['/'.join(path) + ':' + k] = strings(v.strip())
    return props, nodes


def table(c_text, name):
    """A u8 table of brick_panel.c (count, command, parameters; DELAY, ms;
    END) as count,command:parameters and wait:ms"""
    m = re.search(r'static const u8 %s\[\] = \{(.*?)\n\};' % name, c_text, re.S)
    if not m:
        return None
    body = re.sub(r'/\*.*?\*/', '', m.group(1), flags=re.S)
    v = [256 if t == 'DELAY' else 257 if t == 'END' else int(t, 0)
         for t in re.findall(r'0x[0-9a-fA-F]+|\d+|DELAY|END', body)]
    out, i = [], 0
    while i < len(v):
        if v[i] == 257:
            out.append('END')
            break
        if v[i] == 256:
            out.append('wait:%d' % v[i + 1])
            i += 2
            continue
        n, cmd = v[i], v[i + 1]
        out.append('%d,%02x:%s' % (n, cmd, ''.join('%02x' % x for x in v[i + 2:i + 2 + n])))
        i += 2 + n
    return out


def patched_panel():
    """brick_panel.c's lines the patches add, 0012, 0024 and 0053 in order,
    as a file: enough to read its tables and its ID rules"""
    text = ''
    for p in sorted(os.listdir(os.path.join(BOARD, 'linux', 'patches'))):
        if p[:4] in ('0012', '0024', '0053'):
            text += read('plastron/buildroot/board/brick/linux/patches/' + p) + '\n'
    return text


def main():
    pro, pnodes = tree(os.path.join(BOARD, 'dts', 'sun50iw10p1-trimui-brickpro.dts'))
    brick, _ = tree(os.path.join(BOARD, 'dts', 'sun50iw10p1-trimui-brick.dts'))
    named = {}
    for k, v in pro.items():
        m = re.fullmatch(r'<(0x[0-9a-f]+)>', v)
        named[k] = pnodes.get(m.group(1), v) if m and k.split(':')[1] in ('clocks', 'pinctrl-0', 'pinctrl-1', 'twi-supply') else v
    # The keys' and sticks' node is check-brick-pad's (plastron/scripts/brick-pad-check.py)
    differ = {k for k in set(pro) | set(brick) if pro.get(k) != brick.get(k) and not k.startswith('//brick-pad:')}
    check(differ == set(WANT), 'the Brick Pro\'s tree differs from the Brick\'s in its listed properties alone'
          + ('' if differ == set(WANT) else ' (also: %s; not: %s)' % (sorted(differ - set(WANT))[:4], sorted(set(WANT) - differ)[:4])))
    bad = [k for k, v in WANT.items() if (named.get(k) if v is not None else pro.get(k)) != v]
    check(not bad, 'each has TrimUI\'s Brick Pro value: the panel\'s 57 MHz, 1184 x 800, PH11; twi3 on PE3/PE4; '
          'the 5 V on PD11 always on; 5000 mAh' + ('' if not bad else ' (not: %s)' % bad[:4]))
    dts = read('plastron/buildroot/board/brick/dts/sun50iw10p1-trimui-brickpro.dts')
    check(dts.count('/include/ "sun50iw10p1-trimui-brick.dts"') == 1, 'it includes the Brick\'s tree, not a copy')

    panel = patched_panel()
    added = '\n'.join(l[1:] for l in panel.split('\n') if l.startswith('+') and not l.startswith('+++'))
    check(table(added, 'gh7003_init') == GH7003 and len(GH7003) == 168,
          'patch 0053\'s gh7003 table is the Brick Pro U-Boot\'s, 167 commands and waits, in order')
    check(table(added, 'jd9168_init') == JD9168, 'the jd9168 table is the Brick Pro U-Boot\'s too')
    rule = re.search(r'\n\+\t\}\n\+#ifndef CONFIG_LCD_BRICK_PANEL_SMARTPRO\n\+[^\n]*\n'
                     r'\+\tif \(da\[0\] == 0x70 && db\[0\] == 0x03 && dc\[0\] == 0x0a\)\n'
                     r'\+\t\treturn &gh7003_panel;\n\+#endif\n', '\n' + re.sub(r'(?m)^ ', '+', panel))
    check(rule is not None, 'the gh7003 is found by 0xda-0xdc reading 70 03 0a, after the six, '
          'not in the Smart Pro\'s set')

    build = read('plastron/scripts/build-brick-kernel.sh')
    check('for dts in /src/buildroot/board/$DEV/dts/sun50iw10p1-trimui-*.dts; do' in build,
          'the kernel\'s build makes every tree in the board\'s folder')
    post = read('plastron/buildroot/board/brick/post-image.sh')
    check('for f in "$KERNEL"/*.dtb; do cp "$f" "$BINARIES_DIR/"; done' in post,
          'post-image.sh copies every tree')
    img = read('plastron/buildroot/board/brick/genimage.cfg')
    check('file a/brickpro.dtb { image = "brickpro.dtb" }' in img and 'file a/brick.dtb { image = "brick.dtb" }' in img,
          'the card has a/brickpro.dtb beside a/brick.dtb')

    if fails:
        print('check-brickpro-board: %d failed' % fails)
        sys.exit(1)
    print('check-brickpro-board: all passed')


if __name__ == '__main__':
    main()
