# TrimUI Smart Pro S

TrimUI's TG5050: an Allwinner A523 (four Cortex-A55 at up to 1416 MHz and
four at up to 2160 MHz, a Mali-G57 MC1), 1 GB of LPDDR4, an AXP2202 power
chip (AXP717C on the silk) with an AXP1530 for the big cores, an AIC8800D80
for Wi-Fi 6 and Bluetooth, a 4.96 in 720x1280 panel mounted turned, a fan,
two sticks, an FN switch and HOME, in the Smart Pro's body. ZyperOS runs
from its own microSD card and never writes to the handheld's eMMC: take the
card out and it starts TrimUI's system again.

Its device id is `smartpros`. It is in testing and **has not started on a
unit yet**: everything below is built from TrimUI's own firmware and other
people's notes, and nothing is seen on a Smart Pro S.

## Tried on a real Smart Pro S

| Part | State |
|---|---|
| Boot from the card | built, never run |
| Panel and backlight | built, never run |
| Controls, sticks, FN, HOME | built, never run |
| Sound, jack | built, never run |
| Battery, charging | built, never run |
| Wi-Fi | built, never run |
| Fan | built, never run |
| GPU (ARM's Mali driver) | built, never run |
| Bluetooth, rumble, side lights, ports, Player 2, Link Cable, USB host, video out | off, not built for it yet |

## What is done

- **Its own image** (plastron's `board/smartpros`, `configs/smartpros_defconfig`):
  the Brick's card layout and post scripts, so System Update, rootswitch and
  ZyperOS Installer treat it as they treat the Brick.
- **The kernel**: Allwinner's 5.15.147 BSP for the A523, as Radxa publishes
  it, with two patches: Arm's Mali kbase built into the kernel, and the panel
  driver asking the panel which of TrimUI's nine modules it is.
- **The boot loader**: mainline U-Boot and Jernej Skrabec's A523 BL31, from
  128 KiB into the card, with TrimUI's own DRAM values.
- **The launcher and Diatom**: the GKD Pixel 2's KMS, GBM and EGL path, with
  this board's parts by feature (`src/device/smartpros.c`,
  `diatom/port/smartpros.c`).
- **The controls**: sppad with this board's frames (`tools/sppad_smartpros.c`).
- **The drawing and the site's model**: the Smart Pro's body with HOME
  beside POWER and the fan's vents.
- **The boot animation**: the DRM splash, its frames and first start
  pictures turned onto the 720x1280 panel (`make-splash-frames.py --smartpros`).
- **ZyperOS Installer**: its row, the Brick's card layout, and its closed file.

## The hardware

Facts from TrimUI's firmware 1.0.1 (20251218, `trimui_tg5050_20251218_v1.0.1.7z`
on github.com/trimui/firmware_smartpro_s), its device tree, its U-Boot and its
programs, unless a line says otherwise.

| Part | Fact | Where from |
|---|---|---|
| Panel | DSI1, 4 lanes, RGB888, 720x1280; reset PD22; rails AXP2202 cldo4 (3.3 V) and cldo1 (1.8 V) | TrimUI's tree |
| Panel modules | TrimUI's U-Boot reads DCS 04h and DAh-DCh and picks one of nine modules (gc9702c, otm1289a, er68576, st7703, nv3052, axs1832, ft8756, gh7003, gh8555bc); with no match, the PB11 level (1: ft8756, else er68576). Six run at 69 MHz (h 720/752/756/844, v 1280/1296/1300/1309); the tree's own is ft8756 at 62.017 MHz | TrimUI's U-Boot, its kernel's copies of the tables |
| Backlight | pwm-backlight, PWM0 channel 0 on PD23, 50000 ns, 0-255 | TrimUI's tree |
| Controls | two microcontrollers, RX only, 19200 8N1: left on UART5 (PK17), right on UART7 (PK13), powered by PK12 and PK16. 19-byte frames: 0xFF, a byte not read, a 32-bit button word (low byte first), low-byte-first stick words (left X, Y at 6 and 8; right at 10 and 12), 0xFE | trimui_inputd |
| HOME, VOL+, VOL- | the LRADC: 410, 646 and 900 mV | TrimUI's tree |
| FN switch | PL11, polled; TrimUI sends it as SW_TABLET_MODE. Here: mute, as the Brick's switch | trimui_inputd, trimui_scened |
| Rumble | pwm-vibrator, PWM0 channel 7 (PK23), 50000 ns | TrimUI's tree |
| LEDs | 17 on the LED controller (PH19); TrimUI's driver draws 23-LED frames | TrimUI's tree and kernel |
| Fan | pwm-fan, PWM0 channel 10 (PB6), 40000 ns, inverted. TrimUI's `thermald` sets it every 5 s from the hottest of three zones: off under 42 C, states 11 to 21 at 42, 48, 51, 54, 57, 60, 63, 66, 70 and 75 C. Here the kernel's thermal zones do the same with active trips | thermald |
| Sound | the A523's own codec: line out to the speakers' amplifier (PH6), HPOUT to the jack, the jack read by the codec. TrimUI sets LINEOUT Gain to 23 at each start | TrimUI's tree, runtrimui.sh |
| Wi-Fi, Bluetooth | AIC8800D80 on SDIO1 (PG0-PG5), enables PL7, PM5 and PM1; Bluetooth on UART1 at 1500000 | TrimUI's tree and scripts |
| Battery | 5000 mAh, 4.2 V, 1000 mA charge | TrimUI's tree |
| DRAM | LPDDR4 at 1200 MHz, 1 GB | boot0's table |
| Storage | microSD on SDC0 (card detect PF6), eMMC on SDC2, which this system keeps off | TrimUI's tree |
| Boot | the boot ROM reads the card first, from 128 KiB on a GPT card | a third party's notes (github.com/MidG971/trimui_smart_pro_s at c6f267d) |

## The boot loader

`make -C plastron smartpros-bootloader` builds mainline U-Boot (v2027.01-rc4)
with TF-A's BL31 from Jernej Skrabec's `a523-v4` branch, with TrimUI's boot0
DRAM values, into `board/smartpros/bootloader/u-boot-sunxi-with-spl.bin`,
128 KiB into the card. It runs the card's `boot.scr`, the Brick's two-slot
script, and leaves its own times in the kernel's device tree (`/bootstage`),
which the start copies into the log pack. No SCP firmware: ZyperOS never
suspends to RAM.

## The kernel

`make -C plastron smartpros-kernel` builds Allwinner's 5.15.147 BSP
(radxa/kernel at e414998 with radxa/allwinner-bsp at 2045a3c) with
`board/smartpros/linux/smartpros_defconfig`. Everything the first frame
needs is built in (the display, the panel, the GPU's kbase, the controls'
UARTs, the keys, the card); Wi-Fi's modules load when Wi-Fi is on, after
ZyperOS's first frame. The kernel line has no earlycon, initcall_debug or
slub_debug.

## A test card

### Building it

    make -C plastron smartpros-kernel
    make -C plastron smartpros-fetch
    make -C plastron smartpros

`smartpros-fetch` fetches ARM's Mali library (49 MB) and the AIC8800's
firmware into `~/smartpros-runtime`, each checked. The image is
`plastron/out/smartpros-sdcard.img`.

### Writing it

ZyperOS Installer, Image file: it puts ARM's Mali library in the boot
partition's `closed/`. Without it nothing draws, and the card's
`zyperos-no-start.txt` says why.

### What to send back

- Whether the panel lights, and the log pack (File Transfer, Download
  logs): its hardware report says which panel module the kernel found and
  the boot's marks, from U-Boot's start to ZyperOS's first frame.
- With a UART on PB9/PB10 (115200), the boot log, if the panel stays dark.

## What is left, in order

1. A unit's first boot: DRAM, the 128 KiB lookup, the panel's ID read, the
   BSP kernel under this BL31, power off.
2. The controls' bit table and the sticks' directions on a unit; the FN
   switch's side for mute.
3. The volume windows by ear; the backlight's floor; the speaker and the
   jack switching (TrimUI's kernel switches the amplifier itself).
4. The closed file's message on the panel: the DRM splash has no picture
   for a card without ARM's library (the Brick's framebuffer splash has);
   the card's `zyperos-no-start.txt` says it until then.
5. Bluetooth (the AIC8800's attach), the side lights (the gauge on this
   kernel's LED driver), rumble, ports and portkeys on its DRM display.
6. The USB-C chip (HUSB311), the USB3 host and DisplayPort out.

## What only a unit can answer

Which way the panel's quarter turn goes; which panel module each unit has;
whether linux-firmware's AIC8800D80 files (v6.9.1.1) suit the BSP's driver,
whose own firmware in TrimUI's system is another build; how warm the fan's
curve keeps it.
