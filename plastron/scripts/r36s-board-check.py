#!/usr/bin/env python3
"""The genuine R36S boards' own overlays (make check-r36s-boards).

Some boards the R36S's card starts on its genuine tree
(board/r36s/dts/rk3326-gameconsole-r36s-zyperos.dts) have a part of their own
that tree leaves out. Each such board has an overlay,
board/r36s/overlays/board-ID.dtbo, that r36s-boot.txt's zy_board=ID picks,
and U-Boot lays it on the tree after the panel's overlay (boot-slots.cmd).
The genuine tree itself stays as it is for every other board.

  r36xx  the R36XX: its own Wi-Fi chip, an RTL8188ETV on the OTG
         controller's USB lines, powered by the RK817's LDO9 at 3.3 V, on
         for good (vcc_wifi), as the R36XX's own tree has it
         (lcdyk0517/arkos4clone at 984506ce201e1433aafacba87409a9969fab1943,
         boot/dArkOS/consoles/r36xx/rk3326-r36xx-linux.dtb, MIT, read as
         data). The genuine tree has LDO9 as an empty node, which the kernel
         turns off 30 s after the start.

  r46h   the R46H on board HL-R46H-V20 2025-09-09: its vibration motor, on
         GPIO2_C5, active high (its stock tree's gpio-motor), as the
         joypad's force feedback (rumble-gpios, plastron's kernel patch
         9-px2-joypad-gpio-rumble.patch), and its name.

  r46hv22  the R46H on board HL-R46H-V22 2026-03-12: its motor on GPIO0_A0
         (its stock joypad's rumble line), its battery's capacity and curve
         as its stock tree has them (3140 mAh, board R36S-V12 Panel 0's), and
         its name.

  r36s-board-check.py
      Each overlay: its .dtbo is dtc's build of its .dts; it holds the
      board's lines below and nothing else; the card, the boot scripts,
      r36s-boot.txt and usbrole know it.
  r36s-board-check.py --base R36S.dtb [--fdtoverlay PATH] [--dtc PATH]
      And each overlay laid on the built genuine tree after each panel's
      overlay, with fdtoverlay (libfdt's fdt_overlay_apply, as U-Boot's fdt
      apply): the tree that comes out has the board's lines, differs from
      the tree with the panel alone by those lines only, and the genuine
      tree alone has none of them. post-image.sh and make r36s-kernel run
      this on the trees they built.
  r36s-board-check.py --tree DTB --board ID
      Whether one whole device tree has the board's lines: it fails on the
      genuine tree and passes on the tree with the board's overlay.
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
# The clone check's device tree reader and its ok/FAIL lines, shared
_spec = importlib.util.spec_from_file_location('r36s_clone_check', os.path.join(HERE, 'r36s-clone-check.py'))
cc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(cc)
check, load, nodes, Overlay = cc.check, cc.load, cc.nodes, cc.Overlay

PLASTRON = os.path.join(HERE, '..')
REPO = os.path.join(PLASTRON, '..')
BOARD = os.path.join(PLASTRON, 'buildroot', 'board', 'r36s')
OVERLAYS = os.path.join(BOARD, 'overlays')
DTC = 'dtc'

# The RK817's LDO9 in the genuine tree: &i2c0 (px30.dtsi's i2c@ff180000),
# rk817: pmic@20, regulators, LDO_REG9 (rk3326-gameconsole-r3xs.dtsi)
LDO9 = '/i2c@ff180000/pmic@20/regulators/LDO_REG9'

# The joypad and the battery in the genuine tree (rk3326-gameconsole-r36s.dts,
# rk3326-gameconsole-r3xs.dtsi), by their labels
JOYPAD, BATTERY = 'joypad', 'battery'

# Each board: its model, and what its own tree has that the genuine tree
# leaves out: an RK817 rail it needs on for good (the node, its name and its
# voltage), a motor's line for the joypad (bank, pin, flags), its battery's
# capacity and curve
BOARDS = {
    'r36xx': dict(model='GameConsole R36XX', rail=LDO9, name='vcc_wifi', uv=3300000),
    'r46h': dict(model='HL-R46H-V20 2025-09-09', motor=(2, 21, 0)),
    'r46hv22': dict(model='HL-R46H-V22 2026-03-12', motor=(0, 0, 0), battery=dict(uah=3140000, ocv=[
        (4177000, 100), (4105000, 95), (4036000, 90), (3990000, 85), (3955000, 80), (3928000, 75),
        (3886000, 70), (3842000, 65), (3812000, 60), (3790000, 55), (3760000, 50), (3726000, 45),
        (3697000, 40), (3666000, 35), (3633000, 30), (3604000, 25), (3574000, 20), (3537000, 15),
        (3494000, 10), (3442000, 5), (3400000, 0)])),
}

# The battery's properties a board's overlay gives it
BATTERY_PROPS = ['charge-full-design-microamp-hours', 'ocv-capacity-table-0']


def targets(b):
    """The nodes a board's overlay changes, as its fragments name them"""
    return ['/'] + ([b['rail']] if 'rail' in b else []) + ([JOYPAD] if 'motor' in b else []) + \
        ([BATTERY] if 'battery' in b else [])


def battery_ok(node, b):
    """The battery's capacity and curve, as the board's tree has them"""
    want = b['battery']
    return (node is not None and node.u32s('charge-full-design-microamp-hours') == [want['uah']]
            and node.u32s('ocv-capacity-table-0') == [x for pair in want['ocv'] for x in pair])


def rail_on(node, b):
    """The rail as the board needs it: named, at its voltage, always on"""
    return (node is not None and node.text('regulator-name') == b['name']
            and node.u32s('regulator-min-microvolt') == [b['uv']]
            and node.u32s('regulator-max-microvolt') == [b['uv']]
            and 'regulator-always-on' in node.props)


def check_overlay(bid, b):
    path = os.path.join(OVERLAYS, 'board-%s.dtbo' % bid)
    print('board-%s' % bid)
    if not check(os.path.isfile(path) and os.path.isfile(path[:-5] + '.dts'), 'board-%s.dts and .dtbo are there' % bid):
        return
    with tempfile.TemporaryDirectory() as t:
        out = os.path.join(t, 'o.dtbo')
        try:
            r = subprocess.run([DTC, '-q', '-@', '-I', 'dts', '-O', 'dtb', '-o', out, path[:-5] + '.dts'])
        except FileNotFoundError:
            sys.exit('r36s-board-check: no %s (dtc: brew install dtc, apt install device-tree-compiler)' % DTC)
        same = r.returncode == 0 and nodes(load(out)) == nodes(load(path))
    check(same, 'its .dtbo is dtc\'s build of its .dts')
    with open(os.path.join(BOARD, 'boot-slots.cmd')) as f:
        room = int(re.search(r'fdt resize (\d+)', f.read()).group(1))
    check(os.path.getsize(path) < room, 'its %d bytes fit the %d bytes of room U-Boot makes (fdt resize)' % (
        os.path.getsize(path), room))
    o = Overlay(path)
    check(sorted(o.by) == sorted(targets(b)),
          'it changes the model and %s, nothing else: %s' % (' '.join(targets(b)[1:]), ' '.join(sorted(map(str, o.by)))))
    model = o.by.get('/') and o.by['/'].text('model')
    check(model == b['model'] and sorted(o.by['/'].props) == ['model'], 'model "%s"' % model)
    if 'rail' in b:
        rail = o.by.get(b['rail'])
        check(rail_on(rail, b), '%s: %s at %.1f V, always on' % (b['rail'], b['name'], b['uv'] / 1e6))
        mem = rail.at('regulator-state-mem') if rail is not None else None
        check(mem is not None and 'regulator-off-in-suspend' in mem.props, 'off in suspend, as the board\'s tree has it')
    if 'motor' in b:
        pad = o.by.get(JOYPAD)
        check(pad is not None and sorted(pad.props) == ['rumble-gpios'] and o.gpio(JOYPAD, 'rumble-gpios') == b['motor'],
              'the joypad: its motor on %s, active high (rumble-gpios), nothing else' % cc.name(b['motor']))
    if 'battery' in b:
        bat = o.by.get(BATTERY)
        check(bat is not None and sorted(bat.props) == BATTERY_PROPS and battery_ok(bat, b),
              'the battery: %d mAh and its curve, nothing else' % (b['battery']['uah'] // 1000))


def check_source():
    """The node the overlays name is the genuine tree's own, left empty there"""
    print('the genuine tree')
    with open(os.path.join(BOARD, 'dts', 'rk3326-gameconsole-r3xs.dtsi')) as f:
        src = f.read()
    m = re.search(r'^&i2c0 \{.*?^\trk817: pmic@20 \{.*?^\t\tregulators \{(.*?)^\t\t\};', src, re.M | re.S)
    ldo9 = m and re.search(r'^\t\t\tLDO_REG9 \{(.*?)^\t\t\t\};', m.group(1), re.M | re.S)
    check(ldo9 is not None, 'rk3326-gameconsole-r3xs.dtsi has &i2c0, pmic@20, regulators, LDO_REG9 (%s)' % LDO9)
    check(ldo9 is not None and ldo9.group(1).strip() == '/* unused */',
          'and LDO_REG9 is empty there, so each board that needs it says so')
    for f in sorted(os.listdir(os.path.join(BOARD, 'dts'))):
        if f.startswith('rk3326-gameconsole-r36s') and 'clone' not in f:
            with open(os.path.join(BOARD, 'dts', f)) as h:
                check('LDO_REG9' not in h.read(), '%s leaves LDO9 to rk3326-gameconsole-r3xs.dtsi' % f)
    # The joypad has no motor of its own there, so only a board's
    # rumble-gpios gives it one, and the kernel's joypad drives that line
    with open(os.path.join(BOARD, 'dts', 'rk3326-gameconsole-r36s-zyperos.dts')) as f:
        pad = re.search(r'^&joypad \{(.*?)^\};', f.read(), re.M | re.S)
    check(pad is not None and '/delete-property/ pwms;' in pad.group(1) and '/delete-property/ pwm-names;' in pad.group(1),
          'rk3326-gameconsole-r36s-zyperos.dts: the joypad has no rumble of its own (no pwms, no pwm-names)')
    patch = os.path.join(PLASTRON, 'buildroot', 'board', 'px2', 'patches', 'linux', '9-px2-joypad-gpio-rumble.patch')
    text = open(patch).read() if os.path.isfile(patch) else ''
    check('+\t\tdevice_property_present(dev, "rumble-gpios");' in text and
          'devm_gpiod_get(dev, "rumble", GPIOD_OUT_LOW)' in text,
          'the kernel\'s joypad takes rumble-gpios as its motor (9-px2-joypad-gpio-rumble.patch)')


def read(rel):
    with open(os.path.join(REPO, rel)) as f:
        return f.read()


def check_wiring():
    print('the card, the boot scripts and r36s-boot.txt')
    on_disk = sorted(f[6:-5] for f in os.listdir(OVERLAYS) if f.startswith('board-') and f.endswith('.dtbo'))
    check(on_disk == sorted(BOARDS), 'the overlays here are the boards above: %s' % ' '.join(on_disk))
    img = read('plastron/buildroot/board/r36s/genimage.cfg')
    check(all('file overlays/board-%s.dtbo { image = "board-%s.dtbo" }' % (i, i) in img for i in BOARDS),
          'genimage.cfg puts every overlay on the card')
    post = read('plastron/buildroot/board/r36s/post-image.sh')
    check(re.search(r'^cp .*"\$BOARD_DIR"/overlays/board-\*\.dtbo', post, re.M) is not None and
          re.search(r'^python3 -I "\$BR2_EXTERNAL_PX2_PATH/\.\./scripts/r36s-board-check\.py" \\\n'
                    r'\t--base "\$BINARIES_DIR/rk3326-gameconsole-r36s-zyperos\.dtb" ', post, re.M) is not None,
          'post-image.sh copies the overlays and checks them on the built genuine tree')
    check(re.search(r'^python3 -I /src/scripts/r36s-board-check\.py --base "\$IMAGES/rk3326-gameconsole-r36s-zyperos\.dtb"',
                    read('plastron/scripts/build-r36s-kernel.sh'), re.M) is not None,
          'make r36s-kernel checks them on the tree it built')
    slots = read('plastron/buildroot/board/r36s/boot-slots.cmd')
    m = re.search(r'\nif test -n "\$\{zy_board\}"; then\n'
                  r'\tif load \$\{devtype\} \$\{devnum\}:\$\{distro_bootpart\} \$\{zy_ovl_addr\} '
                  r'/overlays/board-\$\{zy_board\}\.dtbo; then\n'
                  r'\t\tfdt addr \$\{zy_fdt\}\n\t\tfdt resize \d+\n\t\tfdt apply \$\{zy_ovl_addr\}\n\tfi\nfi\n', slots)
    panel = slots.find('fdt apply ${zy_ovl_addr}')
    check(m is not None and panel != -1 and m.start() > panel and m.end() < slots.find('\nbooti '),
          'boot-slots.cmd: zy_board=ID lays overlays/board-ID.dtbo after the panel\'s, before booti')
    pre = read('plastron/buildroot/board/r36s/boot-prelude.cmd')
    clone = re.search(r'\nif test -n "\$\{zy_clone\}"; then\n(.*?)\nfi\n', pre, re.S)
    check(clone is not None and '\tsetenv zy_board\n' in clone.group(1) + '\n',
          'boot-prelude.cmd: a clone board never gets a genuine board\'s overlay')
    txt = read('plastron/buildroot/board/r36s/r36s-boot.txt')
    check(not re.search(r'^\s*zy_board=', txt, re.M) and all('\n#zy_board=%s\n' % i in txt for i in BOARDS),
          'r36s-boot.txt: each board\'s line there, commented out (a card as built picks none)')
    ur = read('plastron/buildroot/board/r36s/rootfs-overlay/etc/default/usbrole')
    names = re.search(r'^FACTS_REGULATORS="([^"]*)"', ur, re.M)
    check(names is not None and all(b['name'] in names.group(1).split() for b in BOARDS.values() if 'rail' in b),
          'usbrole\'s facts name each board\'s rail, so a start\'s log says whether it is on')


def check_applied(bid, b, base, tool):
    """The board's overlay on the built genuine tree, after each panel's"""
    panels = sorted(f for f in os.listdir(OVERLAYS) if f.startswith('panel-') and f.endswith('.dtbo'))
    print('board-%s on %s, after each panel\'s overlay' % (bid, os.path.basename(base)))
    genuine = load(base)
    if 'rail' in b:
        check(not rail_on(genuine.at(b['rail']), b) and 'regulator-always-on' not in genuine.at(b['rail']).props,
              'the genuine tree alone: %s not always on (the board\'s rail is not there)' % b['rail'])
    if 'motor' in b:
        check('rumble-gpios' not in genuine.at(sym(genuine, JOYPAD)).props,
              'the genuine tree alone: the joypad has no motor (no rumble-gpios)')
    if 'battery' in b:
        check(not battery_ok(genuine.at(sym(genuine, BATTERY)), b),
              'the genuine tree alone: its battery is not the board\'s')
    board = os.path.join(OVERLAYS, 'board-%s.dtbo' % bid)
    with tempfile.TemporaryDirectory() as t:
        for p in panels:
            alone, both = os.path.join(t, 'alone.dtb'), os.path.join(t, 'both.dtb')
            r1 = subprocess.run([tool, '-i', base, '-o', alone, os.path.join(OVERLAYS, p)], capture_output=True, text=True)
            r2 = subprocess.run([tool, '-i', base, '-o', both, os.path.join(OVERLAYS, p), board],
                                capture_output=True, text=True)
            if not check(r1.returncode == 0 and r2.returncode == 0, '%s then board-%s: fdtoverlay lays them%s' % (
                    p, bid, (': ' + (r1.stderr + r2.stderr).strip()) if r1.returncode or r2.returncode else '')):
                continue
            a, z = load(alone), load(both)
            ok, what = has_lines(z, b)
            # Nothing else moved: the same nodes and properties but the
            # rail's node (and its state-mem), the joypad's motor line, the
            # battery's numbers and the model
            changed = {('/', 'model')}
            if 'motor' in b:
                changed.add((sym(z, JOYPAD), 'rumble-gpios'))
            if 'battery' in b:
                changed |= {(sym(z, BATTERY), k) for k in BATTERY_PROPS}
            rail = b.get('rail')
            skip = lambda path: rail is not None and (path == rail or path.startswith(rail + '/'))
            rest = lambda root: [(p_, [kv for kv in props if (p_, kv[0]) not in changed])
                                 for p_, props in nodes(root) if not skip(p_)]
            host = z.at(z.at('/__symbols__').text('vcc_host'))
            otg = z.at(z.at('/__symbols__').text('usb20_otg'))
            ph = (host.u32s('phandle') or [None])[0] if host is not None else None
            check(ok and rest(a) == rest(z) and otg is not None and otg.u32s('vbus-supply') == [ph],
                  '%s then board-%s: %s, model "%s", the OTG port\'s 5 V still vcc_host, '
                  'nothing else changed' % (p, bid, what, z.text('model')))


def sym(root, label):
    """A label's node path, from the tree's __symbols__"""
    return root.at('/__symbols__').text(label)


def has_lines(root, b):
    """Whether a whole tree has the board's lines, and what they are"""
    ok, what = root.text('model') == b['model'], []
    if 'rail' in b:
        ok = ok and rail_on(root.at(b['rail']), b)
        what.append('%s %s at %.1f V always on' % (b['rail'].split('/')[-1], b['name'], b['uv'] / 1e6))
    if 'motor' in b:
        pad = root.at(sym(root, JOYPAD))
        v = pad.u32s('rumble-gpios') if pad is not None else None
        bank = root.at(sym(root, 'gpio%d' % b['motor'][0]))
        ph = (bank.u32s('phandle') or [None])[0] if bank is not None else None
        ok = ok and v == [ph, b['motor'][1], b['motor'][2]]
        what.append('the joypad\'s motor on %s' % cc.name(b['motor']))
    if 'battery' in b:
        ok = ok and battery_ok(root.at(sym(root, BATTERY)), b)
        what.append('its battery %d mAh and its curve' % (b['battery']['uah'] // 1000))
    return ok, ', '.join(what)


def check_tree(path, bid):
    b = BOARDS[bid]
    root = load(path)
    print('%s: the lines of board %s' % (os.path.basename(path), bid))
    ok, what = has_lines(root, b)
    check(ok, what)
    check(root.text('model') == b['model'], 'model "%s"' % root.text('model'))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--base')
    ap.add_argument('--fdtoverlay', default='fdtoverlay')
    ap.add_argument('--dtc', default='dtc')
    ap.add_argument('--tree')
    ap.add_argument('--board', choices=sorted(BOARDS))
    a = ap.parse_args()
    global DTC
    DTC = a.dtc
    if a.tree:
        check_tree(a.tree, a.board or 'r36xx')
    else:
        for bid, b in sorted(BOARDS.items()):
            check_overlay(bid, b)
        if a.base:
            for bid, b in sorted(BOARDS.items()):
                check_applied(bid, b, a.base, a.fdtoverlay)
        else:
            check_source()
            check_wiring()
    if cc.failed:
        print('r36s-board-check: %d failed' % len(cc.failed))
        sys.exit(1)
    print('r36s-board-check: all held')


if __name__ == '__main__':
    main()
