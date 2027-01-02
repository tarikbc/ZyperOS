# ZyperOS guide

The [README](../README.md) is the short version: what ZyperOS is, its features,
how it compares and how to install it. This is the long version: installing,
every system's folder and BIOS file, every control, menu row and setting, and
the reasons behind them.

**On this page**

- [Installing](#installing), [the first start](#the-first-start), [the TrimUI Brick](#the-trimui-brick), [the TrimUI Brick Pro](#the-trimui-brick-pro), [the TrimUI Smart Pro](#the-trimui-smart-pro), [the TrimUI Smart Pro S](#the-trimui-smart-pro-s), [the R36S](#the-r36s), [the Powkiddy RGB20S](#the-powkiddy-rgb20s), [the BatleXP G350](#the-batlexp-g350) and [the Anbernic RG35XX SP](#the-anbernic-rg35xx-sp)
- [Supported systems](#supported-systems), [BIOS files](#bios-files) and a note for [each system](#nintendo-ds)
- [Controls and menus](#controls-and-menus), [Scraper](#where-covers-names-and-videos-come-from), [Achievements](#achievements), [When nobody presses a button](#when-nobody-presses-a-button), [Screensaver](#screensaver), [Date & Time](#date--time), [Shaders](#shaders) and [in a game](#in-a-game)
- [Languages](#languages), [Light and dark](#light-and-dark), [Screen Colors and Night Mode](#screen-colors-and-night-mode), [Battery and power](#battery-and-power) and [Rumble](#rumble)
- [File transfer](#file-transfer), [Private Network](#private-network), [System Update](#system-update), [PortMaster](#portmaster), [Apps](#apps) and [Files and Books](#files-and-books)
- [Changing discs](#changing-discs), [Multiplayer](#multiplayer), [Player 2](#player-2), [Link Cable](#link-cable), [Share Games](#share-games), [Share Screen](#share-screen), [Core Settings](#core-settings), [Audio](#audio), [Equalizer](#equalizer), [Improved Speaker](#improved-speaker) and [MP4](#mp4)
- [The shelf](#the-shelf), [Delete Game](#delete-game), [Storage](#storage), [Ports](#ports) and [Coming from EmulationStation](#coming-from-emulationstation)
- [Questions](#questions), [How it compares](#how-it-compares) and [Screens](#screens)

## Installing

ZyperOS 1.1.2 is out for the GKD Pixel 2, the TrimUI Brick, Brick Pro, Smart Pro and Smart Pro S, the R36S and the handhelds its card runs (the Powkiddy RGB20S among them), the BatleXP G350 and the Anbernic RG35XX SP. [The latest release](https://github.com/tarikbc/ZyperOS/releases/latest) on GitHub has the card images and [ZyperOS Installer](../installer/) for macOS, Windows and Linux, and for Android phones with a USB card reader. On the TrimUI handhelds, the installer also adds the closed files their graphics need (and on the Brick, the Brick Pro and the Smart Pro, their Wi-Fi), which ZyperOS does not pass on, so install them with the installer, not an image writer. On the R36S, it asks which board you have, for its screen, and on the G350 and the RG35XX SP, which screen panel.

1. **Write the card.** Download ZyperOS Installer for your computer from [zyperos.com/download](https://zyperos.com/download/): the `.zip` for macOS, the `.exe` for Windows, the `.deb` or `.rpm` for Linux, or the `-Android.apk` for an Android phone (Android 6.0 or newer, with a USB card reader on the phone: its own card slot can't be written). Put the microSD card in the computer or the card reader. The installer asks one thing at a time: choose **Install ZyperOS**, then your handheld, then the card (on Android, the handheld and the card come first), then the board (the R36S and the handhelds on its card) or the screen panel (the G350 and the RG35XX SP); keep the latest release, and check the card's name and size on the last step before you start. It deletes everything on the card: a spare one is best, or [copy your games and saves](#before-you-erase-a-card) to the computer first. To put your games on in the same go, choose **Add games now** when it asks (not on Android): you choose them while ZyperOS installs, and the installer then copies your games, BIOS files, PICO-8 and PortMaster's file. It can compress games on the way, into Beehive packs among others ([Beehive packs](#beehive-packs)). To bring your games and saves from another system's card, or from the ZyperOS card of another handheld, choose **Migrate from another system** as the first step (not on Android). For the Pixel 2, you can also download the card image, `ZyperOS-v<version>-pixel2.img.xz`, and write it with any program that writes disk images. The TrimUI handhelds need the installer, which adds their closed files ([on the TrimUI Brick](#the-trimui-brick)), the R36S takes its board's screen from it ([the R36S](#the-r36s)), and the G350 and the RG35XX SP their panel ([the BatleXP G350](#the-batlexp-g350), [the Anbernic RG35XX SP](#the-anbernic-rg35xx-sp)).
2. **Put the card in the handheld and turn it on.** On a handheld with two card slots, ZyperOS goes in the slot marked **TF1-OS** (or the first slot, TF1/INT). The first start sets the card up in about a minute, turning the rest of it into space for games, music and saves (a card set up by the installer with **Add games now** skips this). Every boot after that comes straight up, and the first one ends with [the tutorial](#the-first-start). If it ever stops partway, the card's PX2BOOT drive has `zyperos-setup.txt`, a record of what it did: post it on [the ZyperOS Board](https://zyperos.com/board/new?kind=bug), with the file's text pasted in.
3. **The time zone sets itself.** **MENU > Date & Time** starts on **Auto**, which asks ipwho.is where you are each time the handheld gets internet ([how](#date--time)). To use your own zone, pick it there, which turns Auto off. Wi-Fi sets the time whenever it connects; without it, set the time there too, and it keeps it.
4. **Add games** with the installer's **Add or manage games**, which sorts them onto their shelves and can compress them, or by hand to the folders in `Roms/`. After that first start, turn the handheld off and put the card back in the computer, where it shows up as ZYPEROS, or send them over, with Wi-Fi or the USB cable: [a card with no games](#file-transfer) shows both ways. Windows may also ask to format two drives it can't read: those are ZyperOS's system, so choose **Cancel** ([the card in a computer](#the-card-in-a-computer)).
5. **Add the extras you want.** [PortMaster](#portmaster) installs from the Ports shelf over Wi-Fi, or [with no Wi-Fi](#portmaster-without-wi-fi) from a file ZyperOS Installer copies to the card. Copy Flycast to `Emulators/Flycast`. A shelf with nothing in it stays hidden, except Ports, which holds PortMaster's entry until you install it.

New versions come to the handheld with [System Update](#system-update) over Wi-Fi, or over the USB cable from [the File Transfer page](#the-file-transfer-page). On a computer, the installer's **Update ZyperOS** puts a new version on a card that has ZyperOS and keeps its games, music and saves. To build the card image yourself instead, see [building.md](building.md).

Each device's card is a disk image written over the whole card, so a fresh
install erases it.

The image is [plastron](../plastron/), the small
Linux both devices run ZyperOS on: a boot partition and the system itself,
read-only, and on the Brick also a small partition for system data such as
Bluetooth pairings. At the first boot, in about a minute, the rest of the
card becomes ZYPEROS, an exFAT partition, with ZyperOS on it. Games, music,
saves and settings live there, and it is the partition a computer sees.

The first start writes down what it does as it goes, in `zyperos-setup.txt`
on the card's small PX2BOOT partition, which a computer shows as a drive of
its own: the handheld's memory, the card and how fast it runs, then a line
every second with how far the copy has got, the clocks, the temperature and
the battery, and every message from the system. If the first start ever
stops, or the handheld restarts in the middle of it, put the card in a
computer and send me that file ([the ZyperOS Board](https://zyperos.com/board/new?kind=bug)
or the Discord): it says what happened up to that moment. Each start adds to
it, so a card that tried twice has both. When the handheld restarted by
itself, the next start also puts in the system's own report of what went
wrong, which it keeps in memory across the restart. Turning the handheld off
with the power button loses that report, so if it freezes, wait a minute
before you do.

The device itself is never written to. The Brick boots from the card before
its own system, so **removing the card brings the stock system back**;
[Undoing it](#undoing-it) covers the rest.

Copying from macOS leaves `._name` metadata files beside everything. They are
harmless - the launcher skips every name beginning with a dot, so they never
show up as games - and `dot_clean /Volumes/ZYPEROS` removes them if they
bother you.

### Before you erase a card

On a card that has ZyperOS, copy `Roms`, `Saves`, `Bios` and `Music` to the
computer, with `Videos` and `Audiobooks` if you use them. Copy them back after
the card's first start, with the handheld turned off before the card comes
out. Save states and settings are in `.userdata`, a folder computers hide (in
Finder, Cmd-Shift-. shows it), and don't come along with those: save in the
game first, so your progress is in `Saves`. **Update ZyperOS** needs none of
this: it keeps all of it.

### The card in a computer

On the Pixel 2 the card has four partitions, in an MBR table:

| | | |
|---|---|---|
| PX2BOOT | FAT, 64 MB | the boot partition: each system's kernel and the file that says which one starts. Leave it as it is |
| (none) | 512 MB | system slot A, read-only (squashfs) |
| (none) | 512 MB | system slot B, where System Update puts the next version |
| ZYPEROS | exFAT, the rest of the card | games, music, saves and settings |

PX2BOOT and ZYPEROS have the partition types a Mac, Windows and Linux open
(0x0C and 0x07). A Mac shows both. Windows shows both too, and can give
the two system slots a drive letter as well, then ask for each, **You need
to format the disk in drive X: before you can use it**: choose **Cancel**. Formatting a slot erases
that system, and the card may no longer start.

If ZYPEROS has no drive letter in Windows, right-click Start, open **Disk
Management**, find the card (a Removable disk the card's size), right-click
the large exFAT partition, choose **Change Drive Letter and Paths**, then
**Add**. If Disk Management shows the card as **No Media**, or not at all,
the reader does not see the card: try another reader, or leave the card in
the handheld and use [Flash Drive](#plugging-into-a-computer), which gives
the computer ZYPEROS alone.

Building it yourself instead is in [building.md](building.md).

BIOS files go **loose in `Bios/`**, not in a folder per system: that directory
is handed to the core as its system directory, and a core asks for a filename
inside it. [BIOS files](#bios-files) lists each one.

The consoles on the shelf come from `systems.cfg`, so the list in
[Supported systems](#supported-systems) is the shipped one rather than a fixed
one: a line removed from the config takes its shelf with it, and a system whose
folder is empty is hidden until there is something in it.

### Wi-Fi on the Pixel 2

The Pixel 2 has no radio of its own. A USB Wi-Fi adapter in its USB-C port gives it Wi-Fi while it's plugged in, and with it box art, RetroAchievements and Wi-Fi File Transfer: one whose chip ZyperOS has a driver for, like the TP-Link TL-WN725N on a USB-C adapter. ZyperOS has drivers for these USB chips: Realtek's RTL8188EU (on Realtek's own driver) and the other 802.11n chips the kernel's rtl8xxxu drives (the RTL8188GU and the RTL8188CUS among them), rtw88's RTL8822BU, RTL8821CU, RTL8821AU/RTL8811AU, RTL8812AU, RTL8814AU, RTL8822CU and RTL8723DU, rtw89's Wi-Fi 6 RTL8851BU, RTL8852AU, RTL8852BU and RTL8852CU, and the RTL8187, RTL8187B and RTL8192DU; MediaTek's MT7601U, MT7610U, MT7612U and MT7663U, the Wi-Fi 6 MT7921AU and the Wi-Fi 7 MT7925U; Ralink's RT2870, RT3070, RT3370, RT3572, RT3573, RT5370 and RT5572, and the older 802.11g RT2571W, RT2573, RT2671 and RT2570; Atheros's AR9271, AR7010, AR9170, AR5523 and AR6004; Marvell's 88W8766, 88W8797, 88W8801, 88W8997 and 88W8388; Redpine's RS9113 and RS9116; Broadcom's BCM43143, BCM43236, BCM43242 and BCM43569 and Cypress's CYW4373; and, on AIC's own driver, the Wi-Fi 6 AIC8800D80 (such as the Tenda U11). Adapters on ZyDAS's ZD1211, Intersil's Prism54 and Atmel's AT76C50x have no driver here: Linux's firmware collection has no firmware for them. One that first shows up as a CD drive or a USB drive with its Windows driver on it, as some RTL8821CU adapters and most AIC8800D80 ones do, is switched to its Wi-Fi when it goes in. An RTL8821CU or RTL8811CU adapter stays powered while it is plugged in, even with Wi-Fi idle: rtw88 powered that chip off and on at every scan, and on an R36S the adapter dropped off USB at those power cycles. ZyperOS's kernel carries rtw88's patches from the linux-wireless list that keep it powered. The RTL8188EU driver's power saving is off while it is on a network, since that chip is known to drop off some routers over and over with it on. If the handheld restarts by itself just as an adapter's Wi-Fi comes up, Wi-Fi stays off at the next start and Zyper says so: turn it on again in **MENU > Connections > Wi-Fi**, or take the adapter out and put it back. Without one, USB File Transfer (below) moves files over the USB cable. An adapter that has Bluetooth too gives it [Bluetooth headsets](#bluetooth-from-a-usb-adapter).

### The first start

The first time ZyperOS starts on a handheld, Zyper says hello in each of its eleven languages in turn, each named in its own words: **UP** and **DOWN** look, the screen speaks the one you are on, and **A** keeps it (**MENU > Language** changes it later). Then he teaches the buttons, one step each: the D-pad's LEFT and RIGHT (or the left stick's), A, B, X (a game's details), Y in those details (a favorite), MENU, leaving a game (MENU, then X), a screenshot (MENU+L1), which is saved as on any screen, recording where your handheld can (MENU+L1 held to start, and pressed to stop), locking the screen (MENU+L2) and unlocking it (SELECT and START held), Quick Settings (SELECT, then practice in a game), the volume, the brightness and POWER. The lock lessons lock only the picture on the screen, never the handheld. A small picture of the handheld, turned to show where each one is, shows what it does, and the step waits for you to press it. The shoulder keys come with two of them, lit beside the D-pad (L1/R1 jump the shelf, and do not count as a move) and SELECT (L2/R2 change the song, or a Grid's size). A press of another button gets Zyper's answer, which button that was and which to try. If your handheld has no MENU button (some R36S clones have no FN), wait five seconds on that step: it offers **R3**, or **SELECT** held for a second, and the one you use opens MENU from then on ([MENU Button](#controls-and-menus) changes it later). POWER does not turn the handheld off in its own step, so it can be tried, and the volume and brightness keys change the real levels. The first time, the screen starts at full brightness, and so does the volume where the handheld can tell that no headphones are in (the R36S and the RG35XX SP cannot, and keep their usual volume). Both stay as you leave them.

Then he asks five things, each shown as you look at it: the theme, the home screen, the screensaver (Clock, Game Videos or Album; stay on one for two seconds and it plays, nearly as large as the screen), the button sounds (Wood, Glass, Bubble or Off) and, on a card with tracks, the menu music, which plays while On is chosen. **LEFT** and **RIGHT** look, **A** keeps it, and **START** skips the rest at any point but the unlock step, where it is half of the hold; the foot of the screen names both, **A** Choose and **START** Skip. The whole start takes about a minute. Each choice is a MENU row later, and **MENU > Help > Show Tutorial** runs the tutorial again. A start straight back into a game skips it until the next start that comes to the shelf, and a handheld turned off before the power step starts it again. A handheld updated from a ZyperOS that had no tutorial shows it once too.

<div align="center">

<table>
  <tr>
    <td align="center"><img src="../res/readme/tour-theme.png" width="320" alt="The tutorial asks: Light or dark? The home screen shown in both themes"><br><sub>Light or dark?</sub></td>
    <td align="center"><img src="../res/readme/tour-home.png" width="320" alt="The tutorial asks for the home screen: Spotlight, Gallery or Grid"><br><sub>Your home screen</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/tour-sounds.png" width="320" alt="The tutorial asks for the button sounds: Wood, Glass, Bubble or Off"><br><sub>Button sounds</sub></td>
    <td align="center"><img src="../res/readme/tour-music.png" width="320" alt="The tutorial asks for the menu music: On or Off"><br><sub>Menu music</sub></td>
  </tr>
</table>

</div>

### Undoing it

On the Brick, remove the card: ZyperOS never writes to the device, so the
Brick's own system starts as before. On the Pixel 2 the system lives on the
card, so a card with another system takes its place.

ZyperOS keeps everything on the card: battery saves in `Saves/`; settings,
states and achievements in `.userdata/`; Wi-Fi networks and their passwords
in `.userdata/brick/wifi/` (`pixel2` on the Pixel 2); and on the Brick, the
Bluetooth pairings in its small system partition. Reformat the card and all
of it goes, with nothing kept anywhere else, so wipe the card before you give
it away.

Keep the stock card as your way back: ZyperOS goes on a second card, and
swapping cards switches systems ([keeping the stock card
safe](https://zyperos.com/blog/gkd-pixel-2-stock-firmware/)). Your games come
over as files, each into its console's folder under `Roms/` ([the
folders](#supported-systems)).

## The TrimUI Brick

<p align="center">
  <img src="../res/readme/brick/systems.png" width="512" alt="The ZyperOS home on the TrimUI Brick's 1024x768 screen: the PS1 with ZyperOS's own system art, and MENU, the Brick's key, for Settings">
  <img src="../res/readme/brick/controls-tab.png" width="512" alt="The in-game Controls tab on the TrimUI Brick, beside a drawing of the Brick that lights the keys you set">
</p>

From 1.0.6, ZyperOS runs on a second handheld, the TrimUI Brick (TG3040), drawn for its own 1024x768 screen and its keys. It runs from its own microSD card and never writes to the Brick's storage: take the card out, and the Brick starts its own system, as before.

- **Install it with ZyperOS Installer.** Pick **TrimUI Brick**. The Brick's graphics and Wi-Fi need closed files made for its chips (Imagination's GPU driver and XRadio's Wi-Fi firmware), which ZyperOS does not pass on, so the installer downloads them from where they are published on GitHub (Creality's Sonic Pad SDK, and TrimUI's own Wi-Fi firmware as Knulli has it), checks each one, and puts them only on your card. An image writer gives the card none of them, so use the installer. If the Brick says the card is missing them, its ZYPEROS drive has `zyperos-no-start.txt`, what the Brick found at that start: send it on [the ZyperOS Discord](https://discord.gg/Ust8sE22Tm), then choose **Update ZyperOS** in the installer, which puts them back.
- **Wi-Fi is built in,** so File Transfer, box art, achievements and System Update need no adapter. A USB Wi-Fi adapter does not work on it: its system has only its own chip's driver.
- **There since 1.1.0:** the Dreamcast, NAOMI, Atomiswave, Nintendo 64, PSP and Saturn, whose cores draw with the Brick's graphics chip; the old-screen [shaders](#shaders), in games and on ZyperOS's own screens; Border's Blur; [Screen Colors and Night Mode](#screen-colors-and-night-mode); and [Flash Drive](#plugging-into-a-computer), with the question a computer's cable asks.
- **New in 1.1.1:** Wi-Fi File Transfer makes the Brick [its own network](#wi-fi-file-transfer-with-no-network) for a phone when there is no Wi-Fi around, [NES Player 2](#player-2) works over that network or the USB cable, and the [Link Cable](#link-cable) links a Game Boy game with another Brick or a Pixel 2 over Wi-Fi.
- **Also new in 1.1.1:** PortMaster's ports, OpenBOR, your own PICO-8 and Splore, and a standalone Flycast you add, as on the Pixel 2. Over a port, the volume keys, F1 and F2 and POWER work, and **MENU** opens the [in-game menu over it](#portmaster), over your PICO-8 too. In 1.1.1 the volume bar, a screenshot and On-Screen Stats do not show over a port on the Brick. From 1.1.2 the volume bar, **Getting hot**, **Battery almost empty** and the screenshot (MENU+L1) do, on a layer of the display engine's own above the port's picture; On-Screen Stats still does not. Ports that need Weston (PortMaster's Westonpack) may not start.
- **Also new in 1.1.1:** rumble in games ([Rumble](#rumble)), the [Charge Limit](#battery-care) and the charging screen while the Brick is off, the battery and the [side lights](#controls-and-menus) on its LEDs, the boot screen in your [theme](#light-and-dark), **MENU + START** held to go home (**Force Quit**), and a **Last Restart** code with a crash report after a start that never finished ([a restart](#a-start-that-takes-too-long-or-a-restart)). A tester has used Bluetooth headphones with it.
- **Its top USB-C port as a USB host,** as TrimUI's own system has it: what you plug in that wants power is asked about, as on the Pixel 2 ([Plugging something in](#plugging-something-in)), and the [Link Cable](#link-cable) goes over one USB-C cable too. Its chip reads the cable's Type-C lines, so a charger, or a computer that gives power, is never powered and never asked about. From 1.1.3 its system has the drivers for an Android phone's **USB tethering**, for the phone's internet: answer **Phone** and turn the tethering on ([File transfer](#file-transfer)). A pad or a keyboard [works the launcher](#a-usb-pad-or-keyboard). It has no drivers yet for USB headphones or sticks: they get power and show up, but do nothing.
- **New in 1.1.2:** TrimUI's newer GPU driver, the one its own firmware ships, so PortMaster's 3D ports run with it and the PSP's God of War: Chains of Olympus and Final Fantasy Tactics: The War of the Lions no longer crash; **Color**, **Effect** and **Brightness** for its [LED Lights](#controls-and-menus); its side switch as the [FN switch](#controls-and-menus), **Mute** as before until you give it another job; the Blur border at no cost in frames; and its USB-C port powers the other handheld on the Link Cable's one cable, as the Pixel 2's and the R36S's do.
- **The Brick Hammer** runs the same card. From 1.1.2 so does **the Brick Pro (TG4040)**, with a device tree of its own ([the TrimUI Brick Pro](#the-trimui-brick-pro)). The TG4070 runs Android, and ZyperOS does not run on it.

I don't have a Brick myself: players on [the ZyperOS Discord](https://discord.gg/Ust8sE22Tm) test it for me. If you have one, your logs help a lot (**Download logs** on File Transfer's page, or the card's `.userdata/brick/logs`).

## The TrimUI Brick Pro

<p align="center">
  <img src="../res/readme/brickpro/systems.png" width="512" alt="The ZyperOS home on the TrimUI Brick Pro's 1024x768 screen: the PS1 with ZyperOS's own system art, and MENU for Settings">
  <img src="../res/readme/brickpro/controls-tab.png" width="512" alt="The in-game Controls tab on the TrimUI Brick Pro, beside a drawing of the Brick Pro that lights the keys you set">
</p>

From 1.1.2, the Brick's card runs the TrimUI Brick Pro (TG4040): the Brick's chip, the A133P, in a larger body with a 3.95 in 1024x768 screen, two sticks, L3, R3 and HOME. It starts a device tree of its own, with its panel, keys and sticks set as TrimUI's own firmware sets them. Only the TG4040: the TG4070 (the Brick Pro U, or Brick Hammer Pro U) has a Snapdragon chip and runs Android, and ZyperOS does not run on it. The model is on the label on the back. As on the Brick, it runs from its own microSD card and never writes to the handheld's storage: take the card out, and the Brick Pro starts its own system again.

- **Install it with ZyperOS Installer.** Pick **TrimUI Brick Pro**. The installer writes the Brick's card with one line more, `zy_handheld=brickpro` in `brick-boot.txt` on its BRICKBOOT drive, which starts the Brick Pro's device tree, and adds the Brick's closed files for its graphics and Wi-Fi ([the TrimUI Brick](#the-trimui-brick)). An image writer gives the card none of them, so use the installer. A card with no such line is a Brick card.
- **Its keys and sticks.** The Brick's keys, F1 and F2 for the brightness among them, and three more: **HOME** goes home at a press, as **MENU+START** held does ([Force Quit](#controls-and-menus)), and **L3** and **R3** are the sticks' clicks. Both sticks reach the games that read them, and the left one moves through the menus. [Sticks](#controls-and-menus) measures each stick, Left Stick as D-pad is on, as on the Smart Pro, and **MENU Button** can make R3 or L3 open MENU. The tutorial and the Controls tab draw the Brick Pro itself.
- **Its side switch** is the [FN switch](#controls-and-menus), **Mute** as it ships, as on the Brick: **MENU > System > FN Switch** gives it another job.
- **Its LED Lights.** The low battery's red and the start of the charging bar show on the two lights at the top of its face, and the rest of the bar on both stick rings. **MENU > LED Lights** has the Brick's rows, with **Color**, **Effect** and **Brightness**, and a switch for each place: **Top Lights**, **Left Stick Ring**, **Right Stick Ring** and **Back Lights**.
- **The rest is the Brick's:** Wi-Fi and Bluetooth on the Brick's chip; the Dreamcast, NAOMI, Atomiswave, Nintendo 64, PSP and Saturn on its graphics chip, with TrimUI's newer GPU driver; PortMaster's ports; rumble; [Screen Colors and Night Mode](#screen-colors-and-night-mode); Player 2; and the Link Cable over Wi-Fi, or over one USB-C cable from its bottom port. Its folder on the card is the Brick's, `.userdata/brick`.
- **Not used yet:** its back USB-C port and its video out.

If you have one, your logs help a lot (**Download logs** on File Transfer's page, or the card's `.userdata/brick/logs`). [Its notes for developers](devices/brickpro.md) have what is known about its hardware.

## The TrimUI Smart Pro

<p align="center">
  <img src="../res/readme/smartpro/systems.png" width="512" alt="The ZyperOS home on the TrimUI Smart Pro's 1280x720 screen, in 16:9">
  <img src="../res/readme/smartpro/controls-tab.png" width="512" alt="The in-game Controls tab on the TrimUI Smart Pro, beside a drawing of the Smart Pro that lights the keys you set">
</p>

From 1.1.1, ZyperOS runs on the TrimUI Smart Pro (TG5040), TrimUI's wide handheld with two sticks: the Brick's system, drawn for the Smart Pro's own 1280x720 screen in 16:9 and its keys. It runs from its own microSD card, as on the Brick: take the card out, and the Smart Pro starts its own system again.

- **Install it with ZyperOS Installer.** Pick **TrimUI Smart Pro**. Its graphics and Wi-Fi are the Brick's chips and need the Brick's closed files, which the installer downloads, checks and puts only on your card ([the TrimUI Brick](#the-trimui-brick)). An image writer gives the card none of them, so use the installer.
- **Its screen and sticks.** The launcher fills the 1280x720 screen in 16:9, and both sticks reach the games that read them. **Left Stick as D-pad** (**MENU > System**, under Hotkeys, `On` to start with) also moves the d-pad with the left stick in games of systems whose controllers had no stick, such as the NES, the Game Boy, the Genesis and the arcade, and in your PICO-8. The Nintendo 64, PlayStation, PSP, Dreamcast and Saturn keep the stick as a stick. `Off` leaves the left stick to the games that read it.
- **As on the Brick:** Wi-Fi built in; the Dreamcast, NAOMI, Atomiswave, Nintendo 64, PSP and Saturn, drawn by its graphics chip, with some stutter in heavy Nintendo 64 games; the old-screen [shaders](#shaders); [Screen Colors and Night Mode](#screen-colors-and-night-mode); Bluetooth headphones for game sound; and wired headphones in its jack.
- **Ports:** [PortMaster's ports](#portmaster), OpenBOR, your own [PICO-8](#pico-8) and Splore. Over a port, VOL+ and VOL- change the sound, **MENU+VOL** the brightness, and POWER works as on the Brick; **MENU** opens the [in-game menu over it](#portmaster), over your PICO-8 too, with its Shader and Border. In 1.1.1 the volume bar and a screenshot do not show over a port, as on the Brick. From 1.1.2 they do, on a layer of the display engine's own above the port's picture, turned as the Smart Pro's screen is. Ports that need Weston (PortMaster's Westonpack) may not start. With no Wi-Fi, ZyperOS Installer can put PortMaster on the card ([PortMaster without Wi-Fi](#portmaster-without-wi-fi)).
- **Also:** [rumble](#rumble); the battery and the [side lights](#controls-and-menus) on its LEDs, with **L2+R2** for the battery level; [Player 2](#player-2) over Wi-Fi or the USB cable; the [Link Cable](#link-cable) over Wi-Fi with another Smart Pro, a Brick or a Pixel 2; and **MENU + START** held to go home (**Force Quit**). A computer lists it as TrimUI Smart Pro.
- **Also on it:** its own network for File Transfer and Player 2 when there is no Wi-Fi around, the [Charge Limit](#battery-care), the charging screen when a charger goes in while it is off, and the question a computer's cable asks. Its port is never a USB host: its chip's Type-C logic is off in TrimUI's own system too, so nothing tells it what is plugged in. So there is no phone's USB tethering and no Link Cable over one cable on it: the Link Cable is over Wi-Fi.
- **New in 1.1.2:** TrimUI's newer GPU driver, with ports such as the Super Mario Galaxy port; **MENU > System** shows 8 rows, not 6; **Timing**'s **Smooth** locks Game Boy, Game Boy Color, GBA, DS and Mega Drive games to its 59.40 Hz panel; [LED Lights](#controls-and-menus) turns each stick ring and the center light on or off, the center light in the **Color** you pick; and its switch on the bottom edge is the [FN switch](#controls-and-menus).
- **The rest is the Brick's,** with three differences: its folder on the card is `.userdata/smartpro` (`.userdata/brick` on the Brick), brightness is **MENU+VOL** (it has no F1 and F2), and its FN switch does **Nothing** until **MENU > System > FN Switch** gives it a job, where the Brick's mutes. USB File Transfer is at `10.55.0.2`, as on the Brick.

I don't have a Smart Pro myself: players on [the ZyperOS Discord](https://discord.gg/Ust8sE22Tm) test it for me. If you have one, your logs help a lot (**Download logs** on File Transfer's page, or the card's `.userdata/smartpro/logs`).

## The TrimUI Smart Pro S

<p align="center">
  <img src="../res/readme/smartpros/systems.png" width="512" alt="The ZyperOS home on the TrimUI Smart Pro S's 1280x720 screen, in 16:9">
  <img src="../res/readme/smartpros/controls-tab.png" width="512" alt="The in-game Controls tab on the TrimUI Smart Pro S, beside a drawing of the Smart Pro S that lights the keys you set">
</p>

From 1.1.2, ZyperOS runs on the TrimUI Smart Pro S (TG5050): the Smart Pro's body on a new chip, Allwinner's A523, with a Mali-G57 graphics chip, an AIC8800D80 for Wi-Fi 6 and Bluetooth, a fan, HOME and an FN switch. It does not take the Smart Pro's card: it has an image of its own, with its own kernel and graphics driver, built from the facts in TrimUI's own firmware. It runs from its own microSD card and never writes to the handheld's storage: take the card out, and it starts TrimUI's system again.

- **Install it with ZyperOS Installer.** Pick **TrimUI Smart Pro S**. Its one closed file is ARM's graphics library for the Mali-G57 (47 MB), which ZyperOS does not pass on: the installer puts it only on your card. Without it ZyperOS can't start, so use the installer, not an image writer: a card written another way shows a screen that says the card needs ZyperOS Installer, with a QR code to [zyperos.com/fix](https://zyperos.com/fix/).
- **Its screen, keys and sticks.** The launcher fills its 1280x720 screen in 16:9. Both sticks reach your games, with L3 and R3, and the left one moves through the menus; [Sticks](#controls-and-menus) measures each stick, and Left Stick as D-pad is on, as on the Smart Pro. **HOME** goes home at a press, as **MENU+START** held does ([Force Quit](#controls-and-menus)), and brightness is **MENU+VOL**, as on the Smart Pro.
- **Its FN switch** mutes everything as it ships, as the Brick's switch does: **MENU > System > FN Switch** gives it another job ([the FN switch](#controls-and-menus)).
- **Its 17 lights,** the center light and a ring round each stick, show the battery and the rest as the Smart Pro's do, with **L2+R2** for the battery level. **MENU > LED Lights** has **Color**, **Effect** and **Brightness**, and a switch for the **Center Light**, the **Left Stick Ring** and the **Right Stick Ring**.
- **Inside:** both CPU clusters, the big cores up to 2.16 GHz, under each system's [clocks](#clocks-per-system); the fan, which follows TrimUI's own curve; and [rumble](#rumble).
- **Wi-Fi and Bluetooth** on its own chip: Wi-Fi File Transfer, box art and System Update, Player 2 and the [Link Cable](#link-cable) over Wi-Fi, and Bluetooth headsets and pads.
- **Also:** [PortMaster's ports](#portmaster), and [Screen Colors and Night Mode](#screen-colors-and-night-mode).
- **The USB cable.** It has two USB-C ports: the computer's cable and the charger go in the bottom one. A computer's cable opens USB File Transfer, also when the cable goes in after the page is open, and a charger only charges, whether its cable goes in before or after. Developer Mode's SSH works on the cable.
- **Not on it yet:** the Link Cable over a USB cable, the [Charge Limit](#battery-care), and a USB host: the bottom port is always the computer's, and the top one, TrimUI's port for accessories, is not used yet, so there is no phone's USB tethering, and nothing plugged into either gets power.

Its folder on the card is `.userdata/smartpros`. I don't have a Smart Pro S myself: a player on [the ZyperOS Discord](https://discord.gg/Ust8sE22Tm) ran 1.1.2's release candidates on theirs for me. If you have one, your logs help a lot (**Download logs** on File Transfer's page, or the card's `.userdata/smartpros/logs`). [Its notes for developers](devices/smartpros.md) have what is known about its hardware.

## The R36S

<p align="center">
  <img src="../res/readme/r36s/systems.png" width="512" alt="The ZyperOS home on the R36S: the PS1 with ZyperOS's own system art, and FN, the R36S's key, for Settings">
  <img src="../res/readme/r36s/controls-tab.png" width="512" alt="The in-game Controls tab on the R36S, beside a drawing of the R36S that lights the keys you set">
</p>

From 1.1.1, ZyperOS runs on the R36S, the cheap vertical handheld with two sticks and the Pixel 2's chip, the RK3326. It has no storage of its own: it starts from the card in its slot, so the card it came with stays as it is, and putting that card back brings its own system back.

- **Install it with ZyperOS Installer.** Pick **R36S**, then, on the **Board** step, the name printed on its board under the back cover (R36S-V12, V21, V22, V30 and their kin), or **Not sure**. If you can't see the name, from 1.1.3 you can put the card the R36S came with in your computer or card reader and choose **Read my stock card** (or **Choose a .dtb file**, for a copy of its device tree): the step picks the board that card fits, or shows the few it fits for you to pick from. It only reads that card. The same step lists the boards of the R36H and the R46H, the R36S's board in landscape cases of their own ([the R36H](devices/r36s.md#the-r36h), [the R46H](devices/r36s.md#the-r46h)). On the R46H, 1.1.2 starts and the screen stays dark: [its page](https://zyperos.com/handhelds/r46h/) says what is known. From 1.1.3 the step has the R36H Pro Max's board too, HL-R45H-V22, with a 1024x768 screen, an FN key and Wi-Fi of its own ([the R36H Pro Max](devices/r36s.md#the-r36h-pro-max)), and its **Clone boards** have the R36 Ultra X, with a 4.5 in 1024x768 screen, FN for MENU, one card slot and Wi-Fi of its own ([the R36 Ultra X](devices/r36s.md#the-r36-ultra-x)). The **Clone boards** also have the R36Max's three boards, **R36Max · Type 1**, **Type 2** and **Type 3**, the R36S clone tree's hardware with a 4.0 in 720x720 screen and no radio of its own ([the R36Max](devices/r36s.md#the-r36max)); no unit has started it yet. Boards differ, and with them the screen: the board sets it. It needs no closed files. Put the card in the slot marked **TF1-OS**. A second card with games can go in **TF2-GAME**: put it in with the handheld off (the two slots share their power, and a card going in while it runs makes the system card start over), and its games join the library ([Storage](#storage)). Clone boards sold as the R36S have rows of their own, under the step's **Clone boards** ([the clones](devices/r36s.md#clones)); the K36, a handheld of its own on such a board, is there too, as **K36 · Panel 1** and **K36 · Panel 4** ([its page](https://zyperos.com/handhelds/k36/)). And the R36S Plus, its square 720x720 screen laid out for it, is **R36S Plus-V20**, with the common boards ([the R36S Plus](devices/r36s.md#the-r36s-plus)). The [R36S post](https://zyperos.com/blog/install-custom-firmware-r36s/) has the steps.
- **Its keys and sticks.** FN is ZyperOS's **MENU**, and FN with VOL+ or VOL- sets the brightness. Both sticks reach your games, with L3 and R3, and the left one moves through the menus. [Sticks](#controls-and-menus) measures each stick so a full push reaches the end both ways, and Left Stick as D-pad is on, as on the Smart Pro.
- **Sound and charging.** Headphones play, but the R36S cannot tell when they are in, so no headphone mark shows. The speaker's volume stops before it distorts, with a boost above the top. It charges from its DC port, not its OTG port: the top bar shows it, and POWER or Auto Off with a charger in shows the charging screen. Once the battery has been full for about ten minutes, that screen, dark by then, turns the R36S off, so it does not stay warm on the charger; POWER starts it. Left on its home with a charger in, it does the same once Auto Off has turned the screen off and nothing runs in the background.
- **Wi-Fi.** Most boards have no Wi-Fi of their own: a USB Wi-Fi adapter in its OTG port, on a USB-C to USB-A adapter, gives it [Wi-Fi File Transfer](#file-transfer), box art, achievements and System Update, and [its own network](#wi-fi-file-transfer-with-no-network) for a phone when there is none around, if the adapter can make one. It takes the same adapters as the Pixel 2 ([Wi-Fi on the Pixel 2](#wi-fi-on-the-pixel-2)). Some boards, the R36S-V22 for one, have a Wi-Fi chip of their own on the OTG port's lines, and it works as such an adapter: with that chip and no cable in at power-on, File Transfer works over Wi-Fi, and with a computer's cable in at power-on, MENU has USB File Transfer instead. The R36XX is one of them, its chip an RTL8188ETV: its tree does not power that chip, so a card for it needs the line `zy_board=r36xx` in `r36s-boot.txt` on the card's R36SBOOT drive, which makes ZyperOS power it: ZyperOS Installer's **R36XX-V21** row writes it. The R36 Ultra has a Wi-Fi chip of its own too, Rockchip's RK915, which ZyperOS turns on when the card is made for it (the installer's Clone boards, R36 Ultra · V1 or V2), with Wi-Fi File Transfer while it is on a network.
- **As on the Pixel 2:** [PortMaster's ports](#portmaster), OpenBOR, your own [PICO-8](#pico-8) and Splore, with **MENU** (FN) over them; the old-screen [shaders](#shaders); [Player 2](#player-2) on a friend's phone, over the adapter's network; and the [Link Cable](#link-cable) with a Pixel 2 over one USB-C cable, where the R36S gives the power and joins.
- **Its light.** One light, red or green, in **MENU > LED Lights**: Charging Bar, Low Battery, Files and Covers and Achievements. One light cannot show the battery's level or the volume's steps. **Color**, under them, picks the light's color when nothing else shows, its own other color or `Red`, as the stock firmware's "Change LED to Red" does; each part then shows in the other color (with Red, the other color while it charges and red when full), and the color stays from one start to the next. That other color is green on some boards and blue on others: ZyperOS Installer names it for the board you pick where it is known (`Green` on an R36S-V21), and otherwise the row says `Green or Blue`. To name yours, take the `#` off `#zy_light=green` or `#zy_light=blue` in `r36s-boot.txt` on the card's `R36SBOOT` partition; a card for an R36S-V30 or V22 2534 made with 1.1.2 says `Blue`, and if your light is green, change its `zy_light=blue` line to `zy_light=green`. On a clone board whose light can go dark, **Color** has `Off` too: dark until the light has something to show. The genuine R36S's light is always one of its two colors, so it has no `Off`. Most clone boards have no Color row: their light is dark at rest. Some boards also have a red light that their charger lights by itself while it charges, handheld on or off: ZyperOS cannot turn it off, so it can show beside the green or blue.
- **File Transfer over the USB cable.** Plug the computer in with a USB-A to USB-C cable and a message says so, as on the other handhelds ([how it tells](devices/r36s.md#what-the-port-can-tell)); **SELECT** then has **USB Cable**, with Web Portal and Flash Drive ([how](#plugging-into-a-computer)). **USB File Transfer** opened first works too, and asks which of the two once the computer is there; Player 2 and Developer Mode's SSH over the cable are reached that way. With Developer Mode on, its **SSH over USB** switch keeps the port a computer's for as long as the handheld is on, with no File Transfer open ([Developer Mode](#plugging-into-a-computer)); the port powers no adapter then.
  - On a board with a Wi-Fi chip of its own (the R36S-V22 and the R36S Plus), plug the computer's cable in before power-on for USB File Transfer, or use File Transfer over Wi-Fi with no cable in. The chip shares the port's lines, so with the cable in it is off, and Wi-Fi with it.
- **A phone's [USB tethering](#plugging-something-in):** put a USB-C to USB-A adapter in the OTG port and the phone's own USB-A cable in that (a USB-C to USB-C cable does not connect the two). The R36S powers the phone without asking, and asks **Use the Phone's Internet** when its tethering comes on.
- **What it does not have:** Bluetooth of its own ([some USB adapters bring it](#bluetooth-from-a-usb-adapter)), a rumble motor, Wi-Fi of its own on most boards, and a Charge Limit, since its DC port charges through a charger of its own that ZyperOS cannot stop. A charger going in while it is off does not turn it on.

I test it on my own R36S-V21, and players on [the ZyperOS Discord](https://discord.gg/Ust8sE22Tm) test it on theirs. If you have one, your logs help a lot (**Download logs** on Wi-Fi File Transfer's page, or the card's `.userdata/r36s/logs`). [Its page for developers](devices/r36s.md) has what is known about its hardware.

### R36S family profiles under review

The development build uses six new launcher profiles on the R36S image.
Each profile supplies the handheld name, screen layout and button prompts.
The latest release does not include these profile changes.

In the development installer, select **R36S**.
On the **Board** screen, select the row for your hardware.

| Handheld | Board choice | Default MENU key |
| --- | --- | --- |
| K36 | **K36 · Panel 1** or **K36 · Panel 4** | FN |
| XiFan R36 Pro | **XiFan R36 Pro (K36 · Panel 4 screen)** | FN |
| R36XX | **R36XX-V21** | FN |
| R36 Ultra | **R36 Ultra · V1** or **R36 Ultra · V2** | FN |
| RX6H | **RX6H** | R3 (press the right stick) |
| R36Max | **R36Max · Type 1**, **Type 2** or **Type 3** | FN |

The R36 Pro row covers only units with the K36 Panel 4 screen.
The dedicated R36 Pro settings still need a hardware test.
The RX6H has no FN key. Its tutorial shows R3 for MENU.
Nobody has started ZyperOS on an R36Max yet.

A card with the K36 board setting keeps the K36 profile after an update.
[How ZyperOS selects a profile](devices/r36s.md#launcher-profiles-on-the-r36s-image)
explains how earlier cards identify the board.

## The Powkiddy RGB20S

<p align="center">
  <img src="../res/readme/rgb20s/controls-tab.png" width="512" alt="The in-game Controls tab on the Powkiddy RGB20S, beside a drawing of the RGB20S that lights the keys you set">
</p>

The Powkiddy RGB20S is the R36S's board design, the RK3326 and the same keys on the same lines, in a case of its own with another 640x480 screen and a rumble motor. So the R36S's card runs it, and from 1.1.2 ZyperOS wears its own name, keys and drawing on it.

- **Install it with ZyperOS Installer.** Pick **Powkiddy RGB20S**: its card is the R36S's, and the installer writes two lines in the card's `r36s-boot.txt`: `zy_panel=rgb20s` for its screen, which also tells ZyperOS it is an RGB20S, and `zy_board=rgb20s` for its motor (without it the motor runs from the start). It needs no closed files. Put the card in the slot marked **TF1-OS**, on its right side. A second card with games goes in **TF2-GAME**, on its left, with the handheld off.
- **Its keys and sticks.** The R36S's: FN, the crescent under SELECT and START, is ZyperOS's **MENU**, and FN with VOL+ or VOL- sets the brightness. Its sticks are under the screen; both reach your games, with L3 and R3, and the left one moves through the menus. Its four shoulder keys stand side by side on the ridge across its back, L1 and R1 outside.
- **Rumble.** Its motor is the pad's rumble: a game that rumbles makes it buzz ([Rumble](#rumble)).
- **The rest is the R36S's:** Wi-Fi from a USB adapter in its OTG port, File Transfer over Wi-Fi or over the USB cable, its one light in **MENU > LED Lights**, and charging from its DC port.
- **Also on it:** headphones, a second card in TF2, a phone's USB tethering and the Link Cable. Some units have a Wi-Fi switch on the right side; no device tree for it names a radio, so ZyperOS takes its Wi-Fi from an adapter.

[Its notes for developers](devices/r36s.md#the-powkiddy-rgb20s) say how its screen and its motor work on the R36S's card.

## The BatleXP G350

<p align="center">
  <img src="../res/readme/g350/systems.png" width="512" alt="The ZyperOS home on the BatleXP G350: the PS1 with ZyperOS's own system art, and M, the G350's key, for Settings">
  <img src="../res/readme/g350/controls-tab.png" width="512" alt="The in-game Controls tab on the BatleXP G350, beside a drawing of the G350 that lights the keys you set">
</p>

From 1.1.2, ZyperOS runs on the BatleXP G350, a landscape handheld with a 3.5 in 640x480 screen, two sticks and a rumble motor, on the R36S's chip, the RK3326. It has an image of its own, ported by vibeveloper with nbsimmons's findings. It has no storage of its own: it starts from the card in its **TF1/INT** slot.

- **Install it with ZyperOS Installer.** Pick **BatleXP G350**, then, on the **Choose the board** step, its screen panel: **Panel 0 · ST7703**, the card's own default, or **Panel 1 · NV3051D**, the panel of rev-1 boards. If the screen stays black, install again and pick the other one. For Panel 1 the installer writes `zy_panel=1` in `g350-boot.txt` on the card's G350BOOT drive, and **Update** keeps the panel the card has. It needs no closed files. Put the card in **TF1/INT**.
- **Its keys and sticks.** **M**, the round key, is ZyperOS's **MENU**, and M with VOL+ or VOL- sets the brightness. Both sticks reach your games, with L3 and R3, and the left one moves through the menus. [Sticks](#controls-and-menus) measures each stick, and Left Stick as D-pad is on, as on the Smart Pro.
- **Sound and rumble.** Its speaker and its headphone jack, switching between them as the plug goes in and out, and its motor for the games that rumble ([Rumble](#rumble)).
- **Wi-Fi from a USB adapter.** Set **MENU > Connections > USB Accessories** to **On**, and its one USB-C port powers a USB Wi-Fi adapter, for Wi-Fi, [Wi-Fi File Transfer](#file-transfer), box art, achievements, System Update, [Sync](#sync), [Player 2](#player-2) and the [Link Cable](#link-cable). It takes the same adapters as the Pixel 2 ([Wi-Fi on the Pixel 2](#wi-fi-on-the-pixel-2)). **Off**, as it ships, the port gives no power, so a charger and a computer's cable work as before; taking the adapter out sets it back to **Off**. An adapter that is in when you turn the G350 off gets its power again at the next start, and Wi-Fi comes back on by itself if you left it on.
- **The USB cable.** USB File Transfer and [Flash Drive](#plugging-into-a-computer) over a USB-A to USB-C cable from a computer, at its own address. It charges from the same port, and shows the charging screen while it is off. Once the battery has been full for about ten minutes with the screen dark, it turns off, as the R36S does; POWER starts it.
- **A second card for games** goes in **TF2/EXT**, with the handheld off: its games join the library ([Storage](#storage)).
- **As on the Pixel 2:** [PortMaster's ports](#portmaster), 32-bit ports and ports that ask for desktop OpenGL among them, the old-screen [shaders](#shaders), and [Screen Colors and Night Mode](#screen-colors-and-night-mode).
- **What it does not have:** Bluetooth of its own ([some USB adapters bring it](#bluetooth-from-a-usb-adapter)); LED lights (it has a green power light, and an orange one that its charger lights by itself); and a Charge Limit, since it charges through a chip of its own, which ZyperOS cannot stop.

Its folder on the card is `.userdata/g350`. If you have one, your logs help a lot (**Download logs** on File Transfer's page, or the card's `.userdata/g350/logs`). [Its notes for developers](devices/g350.md) have what is known about its hardware.

## The Anbernic RG35XX SP

<p align="center">
  <img src="../res/readme/rg35xxsp/systems.png" width="512" alt="The ZyperOS home on the Anbernic RG35XX SP's 640x480 screen: the PS1 with ZyperOS's own system art, and MENU for Settings">
  <img src="../res/readme/rg35xxsp/controls-tab.png" width="512" alt="The in-game Controls tab on the Anbernic RG35XX SP, beside a drawing of the open RG35XX SP that lights the keys you set">
</p>

From 1.1.2, ZyperOS runs on the Anbernic RG35XX SP, a clamshell on Allwinner's H700 with a 3.5 in 640x480 screen in its lid and Wi-Fi built in. It has an image of its own, with its own kernel, device tree and boot loader, from mroemore's port. It starts from the card in its first slot, **TF1/INT**.

- **Install it with ZyperOS Installer.** Pick **Anbernic RG35XX SP**, then, on the **Choose the board** step, its screen panel: **Plus panel**, the card's own default and the panel most units have, or **V2 panel**. If the screen stays black or white, install again and pick the other one; **Update** keeps the panel the card has. It needs no closed files. Put the card in **TF1/INT**.
- **Its screen, keys and speaker.** Its 640x480 screen on either panel, its keys as printed (the d-pad, A, B, X, Y, L1, L2, R1, R2, SELECT, START and **MENU**), and its speaker. It has no sticks and no brightness keys: **MENU** with **VOL+** or **VOL-** sets the brightness, as on the Pixel 2. The tutorial and the Controls tab draw it open flat.
- **Wi-Fi is built in,** for Wi-Fi File Transfer, box art, System Update, [Player 2](#player-2) on a phone and the [Link Cable](#link-cable), with no adapter.
- **A second card for games** goes in **TF2/EXT**, with the handheld off, from 1.1.3: its games join the library ([Storage](#storage)). ZyperOS stays on the card in **TF1/INT**.
- **New, and nobody has tried them on an RG35XX SP yet:** Player 2, the Link Cable, [Screen Colors and Night Mode](#screen-colors-and-night-mode) and [rumble](#rumble). Tell us [on the Board](https://zyperos.com/board) how they do on yours.
- **PortMaster and its ports, and OpenBOR,** from 1.1.3 ([PortMaster](#portmaster)). By cocaodev, who tried ports on one unit.
- **A TV on the mini HDMI port,** from 1.1.3, shows the picture, and the sound stays on the handheld's speaker. A TV plugged in during a download or a File Transfer waits until that is done. One that you unplug while a port runs leaves the handheld's screen dark until the port ends.
- **Not on it yet:** your own PICO-8, the Charge Limit, the Link Cable over a USB cable and Bluetooth.

Its folder on the card is `.userdata/rg35xxsp`. If you have one, your logs help a lot (**Download logs** on File Transfer's page, or the card's `.userdata/rg35xxsp/logs`). [Its notes for developers](devices/rg35xxsp.md) have what is known about its hardware.

## Supported systems

Every system has a folder under `Roms/`, and a system with nothing in its folder is hidden. The consoles come from `config/systems.cfg`.

| Console | Put games in | File types | Core |
|---|---|---|---|
| Atari 2600 | `Roms/Atari 2600` | `.a26` `.bin` `.zip` | Stella 2014 |
| Game & Watch | `Roms/Game & Watch` | `.mgw` | Game & Watch |
| ColecoVision | `Roms/ColecoVision` | `.col` `.cv` `.bin` `.rom` `.zip` | Gearcoleco |
| Atari 5200 | `Roms/Atari 5200` | `.a52` `.bin` `.zip` | a5200 |
| Vectrex | `Roms/Vectrex` | `.vec` `.bin` `.zip` | vecx |
| SG-1000 | `Roms/SG-1000` | `.sg` `.zip` | Genesis Plus GX |
| NES | `Roms/NES` | `.nes` `.fds` `.unf` `.unif` `.zip` | FCEUmm |
| MSX2 | `Roms/MSX2` | `.rom` `.mx1` `.mx2` `.dsk` `.cas` `.m3u` `.zip` | blueMSX |
| Atari 7800 | `Roms/Atari 7800` | `.a78` `.bin` `.zip` | ProSystem |
| Master System | `Roms/Master System` | `.sms` `.zip` | Genesis Plus GX |
| Game Boy | `Roms/Game Boy` | `.gb` `.dmg` `.zip` | mGBA, or Gambatte |
| Genesis | `Roms/Genesis` | `.md` `.gen` `.bin` `.smd` `.zip` `.hive` | Genesis Plus GX, Genesis Plus GX Beehive or PicoDrive |
| TurboGrafx-16 and CD | `Roms/TurboGrafx-16` | `.pce` `.sgx` `.cue` `.ccd` `.chd` `.toc` `.m3u` `.hive` `.zip` | Beetle PCE Fast, Beetle SuperGrafx, or Beetle SuperGrafx Beehive |
| Atari Lynx | `Roms/Atari Lynx` | `.lnx` `.o` `.zip` | Handy |
| Game Gear | `Roms/Game Gear` | `.gg` `.zip` | Genesis Plus GX |
| Neo Geo | `Roms/Neo Geo` | `.zip` `.7z` | FinalBurn Neo |
| SNES | `Roms/SNES` | `.sfc` `.smc` `.zip` `.hive` | Snes9x 2010, Snes9x Beehive or Snes9x |
| Sega CD | `Roms/Sega CD` | `.chd` `.cue` `.hive` `.iso` `.m3u` | PicoDrive or Genesis Plus GX Beehive |
| 3DO | `Roms/3DO` | `.iso` `.chd` `.cue` | Opera |
| Doom | `Roms/Doom` | `.wad` `.iwad` `.pwad` `.m3u` | PrBoom |
| 32X | `Roms/32X` | `.32x` `.zip` | PicoDrive |
| Saturn | `Roms/Saturn` | `.cue` `.chd` `.iso` `.ccd` `.mds` `.hive` `.m3u` | YabaSanshiro, or YabaSanshiro Beehive |
| Virtual Boy | `Roms/Virtual Boy` | `.vb` `.vboy` `.zip` | Beetle VB |
| PlayStation | `Roms/PlayStation` | `.cue` `.chd` `.pbp` `.m3u` `.ccd` `.toc` `.iso` `.mdf` `.cbn` `.exe` | PCSX ReARMed |
| Neo Geo CD | `Roms/Neo Geo CD` | `.chd` `.cue` | NeoCD |
| Nintendo 64 | `Roms/Nintendo 64` | `.n64` `.z64` `.v64` `.zip` | ParallelN64, or Mupen64Plus-Next; on the GKD Pixel 2 also arqN64 |
| Neo Geo Pocket | `Roms/Neo Geo Pocket` | `.ngp` `.ngc` `.ngpc` `.npc` `.zip` | Beetle NeoPop |
| Game Boy Color | `Roms/Game Boy Color` | `.gbc` `.cgb` `.zip` | mGBA, or Gambatte |
| WonderSwan | `Roms/WonderSwan` | `.ws` `.wsc` `.zip` | Beetle WonderSwan |
| Neo Geo Pocket Color | `Roms/Neo Geo Pocket Color` | `.ngp` `.ngc` `.ngpc` `.npc` `.zip` | Beetle NeoPop |
| Dreamcast | `Roms/Dreamcast` | `.chd` `.cdi` `.gdi` `.cue` `.m3u` | flycast2021, or Flycast if you add it |
| WonderSwan Color | `Roms/WonderSwan Color` | `.ws` `.wsc` `.zip` | Beetle WonderSwan |
| J2ME | `Roms/J2ME` | `.jar` `.kjx` | FreeJ2ME-Plus |
| Game Boy Advance | `Roms/Game Boy Advance` | `.gba` `.agb` `.zip` | mGBA, or gpSP |
| ScummVM | `Roms/ScummVM` | a folder per game | ScummVM |
| Pokémon Mini | `Roms/Pokemon Mini` | `.min` `.zip` | PokeMini |
| OpenBOR | `Roms/OpenBOR` | `.pak` | OpenBOR |
| Nintendo DS | `Roms/Nintendo DS` | `.nds` `.zip` | DSperate |
| PSP | `Roms/PSP` | `.iso` `.cso` `.chd` `.pbp` | PPSSPP |
| PICO-8 | `Roms/PICO-8` | `.p8` `.png` | Your own PICO-8 ([how](#pico-8)), or FAKE-08 |
| TIC-80 | `Roms/TIC-80` | `.tic` `.png` | TIC-80 |
| Arcade | `Roms/Arcade` | `.zip` `.7z` | FinalBurn Neo |
| MAME | `Roms/MAME` | `.zip` | MAME 2003-Plus |
| NAOMI | `Roms/NAOMI` | `.zip` `.7z` | flycast2021 |
| Atomiswave | `Roms/Atomiswave` | `.zip` `.7z` | flycast2021 |
| Ports | `Roms/Ports` | `.sh`, with the port's folder beside it | PortMaster |

EmulationStation's folder names work too, as they are: `nds`, `gba`, `psx`, `megadrive`, `pcengine` and the rest ([coming from EmulationStation](#coming-from-emulationstation)).

### BIOS files

BIOS files go loose in `Bios/`. TurboGrafx-CD games need `syscard3.pce` and PlayStation games `scph5501.bin`. Sega CD games need `bios_CD_U.bin`, and a European or Japanese disc `bios_CD_E.bin` or `bios_CD_J.bin` as well. Neo Geo CD games need the Neo Geo CD BIOS in a folder of its own, `Bios/neocd/neocd.bin`. The 32X needs no BIOS. A multi-disc PlayStation or Dreamcast game goes in a folder of its own with an `.m3u` listing its discs; in the game, **MENU > Disc** (on the Game tab, under Quick Slot) changes the disc. Game Boy Advance runs without its BIOS; add `gba_bios.bin` if you want the original boot animation. A game you were already playing goes on where you left it, on the BIOS it was saved with, and shows the animation the next time it starts from the beginning. Take the file out again and a game left with it starts from its own save, and ZyperOS says so as it starts. gpSP, its second core, uses `gba_bios.bin` too when it is there and a BIOS of its own when not, and starts the game without the animation. The Atari 7800 runs without one too; add `7800 BIOS (U).rom` for the Atari logo at start. The Dreamcast, NAOMI and Atomiswave need their BIOS in `Bios/dc/`: `dc_boot.bin`, `naomi.zip` and `awbios.zip`. A NAOMI or Atomiswave game can have its BIOS in its own zip, so ZyperOS tries it either way, and asks for the file by name when the game did not start and it is not there. The Nintendo DS needs none for most games. A `firmware.bin` that is no real dump (an empty file, or one cut short) keeps every DS game from starting: ZyperOS says so, and deleting it is enough. The 3DO needs `panafz10.bin` and the Lynx `lynxboot.img`; the Atari 5200 and the Pokémon Mini run without theirs (`5200.rom`, `bios.min`). MSX2 cartridges start with nothing added: ZyperOS brings C-BIOS, a free MSX BIOS, into `Bios/Machines`. A disk (`.dsk`) or a tape (`.cas`) needs a real MSX2+'s BIOS, the `MSX2+` folder from blueMSX's `Machines` folder, in `Bios/Machines`, and the shelf says so under the game. blueMSX's own `Machines` and `Databases` folders can go in `Bios/` whole: ZyperOS never writes over a file of yours, and a cartridge then plays on your machine. Saturn games need the Saturn's BIOS, `saturn_bios.bin` (or `sega_101.bin` or `mpr-17933.bin`). ColecoVision games need the ColecoVision's BIOS, `coleco.rom` (or `colecovision.rom` or `os7.u2`): without it the shelf says so under the game. A Famicom Disk System game (an `.fds` file on the NES shelf) needs the Disk System's BIOS, `disksys.rom` (8 KB), while the NES's cartridges need nothing: without it the shelf says "Needs disksys.rom in Bios" under the game. In the game, **L1** turns the disk to its other side while it is out of the drive and **R1** puts it in or takes it out; a pop-up says which disk and side ("Disk 1 · Side B"). The Super Game Boy needs no BIOS (its row is in the Game Boy's menu, below). A BIOS file of the wrong size, such as an empty or cut-short copy, is named under the game with the size it should be ("Bios/saturn_bios.bin is 0 bytes; it should be 512 KB"), instead of a black screen. When a good copy under one of its other names is there too, the shelf tells you to delete the bad one. Neo Geo games and Beehive packs start without a BIOS check too; if one doesn't start and its BIOS is missing, the shelf names it ("Needs neogeo.zip in Bios"). The PSP and the SG-1000 need no BIOS.

A PC Engine CD will not start without `syscard3.pce`, and ZyperOS says so by name rather than letting the core refuse the disc. HuCards on the same shelf need nothing and are unaffected.

SuperGrafx games (`.sgx`, zipped or not: Daimakaimura, Aldynes, Battle Ace, 1941 Counter Attack, Madou King Granzort) go on the TurboGrafx-16 shelf too, and start on Beetle SuperGrafx, the shelf's second core: Beetle PCE Fast, the first, has no SuperGrafx. You can also pick Beetle SuperGrafx for the whole shelf on its **Core** row; it plays the HuCards and the CDs as well. A save state is one core's own, so a game left on the other core starts from the beginning and says so; the battery save, the console's save memory that CD games use, is the same file for both.

### Nintendo DS

Nintendo DS runs on DSperate, which ZyperOS ships, with ZyperOS's own in-game menu. A game starts with the top screen alone. While it runs, DSperate gives its threads a core each, as its own frontend does, and the CPU stays at its top clock. On my Pixel 2, light scenes hold 60 frames a second, and a busy Mario Kart DS race drops to about 40: the game keeps its speed and sound, and the frames it cannot draw in time are left out. **L1** and **R1** are the DS's L and R. **L2** shows the other screen. **R2** shows the bottom screen and turns the stylus on: the d-pad moves a cursor and **A** touches. **R2** again turns the stylus off and goes back. The in-game menu's Display tab also has **Screens** (Single, Stacked or Top Focus), **Swap Screens** and **Stylus**. When a game asks you to blow into the microphone or to shout, hold **SELECT+Y**: the game hears a blow until you let go of Y (the **Microphone** hotkey, which you can move in **Hotkeys**). A DraStic save (`Saves/<game>.dsv`, from ROGUE OS or another system) is taken over the first time a game runs on DSperate. Encrypted ROM dumps need `bios7.bin`, `bios9.bin` and `firmware.bin` in `Bios/`. A DS game reads its language from the firmware, and a `firmware.bin` carries the language of the console it was dumped from, so ZyperOS tells DSperate which language to use with each game and leaves the file alone. **Game Language** in the console's menu, under **Core**, is **Auto** to start with (the language of **MENU > Language** where the DS has it, English where it doesn't, as Português (Brasil) and 简体中文 are not on a DS) or one of English, Español, Français, Deutsch, Italiano, 日本語 and 简体中文 outright; 简体中文 is for the iQue DS's games, which are the only ones that have it. A game resumes where you left it only in the language it was left in: after a change of **Game Language** it starts fresh, in the new one, with a note that says why, and its battery save keeps your progress. A save state you load yourself keeps the language it was saved in, and **Reset** in the in-game menu starts the game again in the row's language. A zipped DS game is unpacked the first time it runs, into a hidden `.dsperate` folder beside the zip, so it starts at once the next time. ZyperOS keeps the most recently played of those copies, up to 2 GB a folder, and removes the oldest ones. **Delete Game** takes a game's copy with it, **Rename** renames it, and **MENU > System > Storage** shows them all as **Unpacked DS Games**, which deletes them in one go. Saves and save states do not need the copy: a game whose copy was removed is unpacked again the next time it starts, which takes a few seconds.

### Arcade and Neo Geo

A cartridge game can be zipped, one game a zip, as No-Intro sets come: ZyperOS unpacks its largest file, the game, whether the zip stores it, or compresses it with Deflate (every zip tool's usual way) or LZMA (7-Zip's option). A zip compressed with bzip2 or Zstandard is not read; the shelf says so under the game, and zipping it again with Deflate fixes it. A zip whose game does not match its own checksum was damaged on the way to the card: it does not start, and the shelf asks for the file to be copied again. Its saves are named after the zip, as before.

Arcade games are ROM sets, one `.zip` per game, named the way FinalBurn Neo names it (`ssf2.zip` is Super Street Fighter II). Keep the name and keep the zip whole: the name says which game it is, and the core checks every chip inside. Vertical games such as 1941 are turned upright on their own. **Neo Geo games** are FinalBurn Neo sets too (`mslug.zip` is Metal Slug), and every one needs `neogeo.zip`, the Neo Geo's own BIOS set, in `Bios/` or beside the game.

### ScummVM

<img align="right" width="320" src="../res/readme/scummvm.png" alt="The ScummVM shelf: freeware games, each a folder, as cards">

ScummVM games are folders: copy each game's folder, as it came, into `Roms/ScummVM`, and the shelf shows it under the folder's name. ScummVM works out which game it is from the files. A `.scummvm` file in the folder, holding the game's ScummVM ID (`sky` for Beneath a Steel Sky, `queen` for Flight of the Amazon Queen), names it for certain, for the rare folder ScummVM reads as more than one game. **A** clicks, **B** right-clicks and the d-pad moves the pointer (**R1** or **R2** held makes it slow); **Y** skips a cutscene, **START** opens ScummVM's menu, where the game saves and loads, and **SELECT** a keyboard. ScummVM has no save states, so save from that menu before you quit.

<br clear="right">

### J2ME

J2ME games are the `.jar` files of the Java phones. They run on FreeJ2ME-Plus, which brings its own Java: the first J2ME game you start unpacks it into `Bios/` (about 60 MB), which takes a little while once. A phone's keys are on the pad: the d-pad is its arrows, **A** its OK key, **SELECT** and **START** the left and right soft keys, **X** 0, **B** 7, **Y** 9, **L1** 1, **R1** 3, **L2** `*` and **R2** `#`.

From 1.1.3, a J2ME game has save states as other games do: **Save**, **Load** and the Quick Slot. A state is made for the ZyperOS it was saved on and loads only on the card that made it, so save in the game itself as well before an update. Sync leaves these states out.

### OpenBOR

<img align="right" width="320" src="../res/readme/openbor.png" alt="The in-game menu over a paused OpenBOR game: the Game tab, with Continue and Quit">

OpenBOR games are modules, one `.pak` file each, run by OpenBOR itself rather than a libretro core. A module that came as a folder has to be packed into a `.pak` first. On every handheld; on the Anbernic RG35XX SP from 1.1.3. Its buttons, and the in-game menu over it, are under [Controls and menus](#controls-and-menus).

<br clear="right">

### Saturn

Saturn games run on YabaSanshiro and need the Saturn's BIOS in `Bios/` (above). The Saturn is the most a Pixel 2 is asked to run: it runs some games, and not at full speed. Flicky's Flock, a homebrew game, ran at about 37 frames a second of 60; Virtua Fighter 2, in its high-resolution mode, at about a third of its speed.

The Saturn pad has six face buttons, A, B and C in a row with X, Y and Z over them, and L and R on top. Each face cap is the Saturn button it names (A, B, X, Y), **R1** is **C**, **L1** is **Z**, and L2 and R2 are the Saturn's L and R, as most Saturn emulators lay them out. In a game played on A, B and C, such as Virtua Fighter 2, the third one is on R1. The Controls tab in the game's menu changes any of them.

### PICO-8

PICO-8 carts are `.p8` files or `.p8.png` images. Copy them into `Roms/PICO-8`. They run on FAKE-08, an open reimplementation, so you don't need Lexaloffle's PICO-8.

**Your own PICO-8.** On every handheld but the Anbernic RG35XX SP, ZyperOS can also run the PICO-8 you bought from Lexaloffle. It plays every cart as PICO-8 does, and it adds **Splore**, PICO-8's online cart browser. ZyperOS never comes with PICO-8 and never downloads it: it is Lexaloffle's to sell, and you add your own copy. Every PICO-8 purchase includes the **PICO-8 for Raspberry Pi** download, `pico-8_<version>_raspi.zip` (0.2.7 is the newest). Only that zip has `pico8_64`, the build the handheld runs.

There are two ways to add it:

- **With ZyperOS Installer:** choose **PICO-8** on the installer's **Add Files** page. **Install ZyperOS** with games added now copies it with ZyperOS; **Add or manage games** copies it to a card that already has ZyperOS, with no password and no system write. The installer only reads the zip on your computer and copies two files to your card. It sends nothing anywhere and keeps no copy.
- **By hand:** copy the zip as it comes, or its two files `pico8_64` and `pico8.dat`, into `Bios/PICO-8` on the card (with File Transfer, Flash Drive, or the card in a computer). At the next start, or after **Rescan**, ZyperOS takes the two files out of the zip and says so. Another zip there, such as the Windows one, gets a message that says it is not the Raspberry Pi zip.

Once your PICO-8 is on the card:

- **Carts open in it.** MENU on the PICO-8 shelf, **Core**, goes back to fake08 and forward again. FAKE-08 keeps save states, Resume and Undo Load; PICO-8 has no save states.
- **Splore** is the PICO-8 shelf's first entry. It needs Wi-Fi to list and download carts. With Wi-Fi off, ZyperOS asks first: **Turn On Wi-Fi** joins your saved network, and **Open Offline** opens Splore with the carts it downloaded before. Its favourites stay in Splore.
- **A cart's own saves** (high scores, progress) are one set for both players, in `Saves/cdata`, so you can switch players and keep them. PICO-8's settings and Splore's downloads are in `Saves/PICO-8`.
- **The picture** follows the shelf's **Display** row, as FAKE-08's does: **Full Screen** fills the screen, **Original Shape** and **Square Pixels** fill its height (480 x 480), **Sharp Pixels** is three times PICO-8's 128 pixels (384 x 384), **Sharp Pixels, Zoomed** and **Fill, Edges Cut** fill its width and cut the top and the bottom, and **Actual Size** is 128 x 128. Until you pick a mode, your PICO-8 plays at **Original Shape**. **MENU** in a cart opens the same menu as in any game, with its **Game**, **Display** and **Controls** tabs (**L1** and **R1**), and only the rows that work over PICO-8. **Display** there is the mode: a new mode starts the cart again (play since its last save is lost), so ZyperOS asks first. **Border**, **Shader**, **Screen Colors** and **On-Screen Stats** are on that tab too, as in a game; **On-Screen Stats** shows the frames a second and the rest of its line over PICO-8, and the low-battery dot shows as over any game.
- **Its buttons:** the d-pad is PICO-8's arrows, **B** its O button, **A** its X button, and **START** its own pause menu (its **shutdown** ends it). **MENU** opens ZyperOS's menu over it, and **X** there quits at once, from any tab. **MENU+START** held for a second (**Force Quit**) goes back home, even when PICO-8 stops answering. The volume keys and **MENU+VOL** work as in any game, and **POWER** ends PICO-8 before the handheld turns off.
- **Your own buttons:** the **Controls** tab over it gives each button what you choose, for this cart or every PICO-8 cart, as in any game. PICO-8 takes new buttons only as it starts, so when you go back to the cart with new buttons, ZyperOS asks to start it again: **Start Again** does it now (play since the cart last saved is lost), **Cancel** keeps them for the next start.
- **Reset:** **MENU**, **Game** tab, **Reset** starts the cart again, after a question.
- **Hotkeys:** the ones you set (SELECT and a button, in **MENU** > **System** > **Hotkeys** or **Controls** > **Hotkeys**) work over it too: **Reset Game**, **Quit**, **Next Shader** and **Next Display** do what they do in a game. Quick Save, Quick Load, Faster, Slower, Fast Forward and Microphone do nothing, as PICO-8 has no save states and no microphone. **MENU+L1** takes a screenshot of the cart, into `Screenshots/PICO-8`. As in a game, the cart never sees a hotkey's buttons; SELECT alone still reaches it.
- **Auto Off** turns the handheld off after its time with no button pressed, as in a game (not on the charger). Play since the cart last saved is lost.

Before your PICO-8 is on the card, Splore shows **Not installed**, and **A** opens a page that says how to add it. The TrimUI Brick and the TrimUI Smart Pro have your own PICO-8 from 1.1.1, together with their ports ([the Brick](#the-trimui-brick), [the Smart Pro](#the-trimui-smart-pro)).

### PSP

<img align="right" width="320" src="../res/readme/controls-psp.png" alt="A PSP game's Controls tab in the in-game menu, on D-pad as Stick, with the d-pad lit on the Pixel 2 beside the rows">

PSP games run on PPSSPP, with no BIOS: copy the `.iso`, `.cso`, `.chd` or `.pbp` into `Roms/PSP`. ZyperOS ships PPSSPP's own files, the PSP's fonts among them, and puts them in `Bios/PPSSPP`. The PSP's buttons are where a PlayStation pad has them, **L1** and **R1** its L and R. The Pixel 2 has no analog stick, and a PSP game moves with its stick or with its d-pad, game by game. A game starts with the d-pad as the d-pad; **R2** turns it into the analog stick, and **R2** again turns it back; **D-pad as Stick** in the in-game menu's Controls tab does the same. ZyperOS remembers this for each game, so a game you play with the stick starts with it the next time. A game's own saves are in `Saves/PSP/SAVEDATA`, as on a PSP's memory stick, so saves from PPSSPP on another system copy straight in.

PPSSPP uses the PSP's own 480x272 resolution by default. The GKD Pixel 2, R36S family and BatleXP G350 use Vulkan when available. The other handhelds use OpenGL ES.

**Backend** in Core Settings selects the graphics system for the next game launch. If your selection differs from the active graphics system, the row shows both. **Now** shows the active graphics system. **Next** shows your selection. Quit the game. Open it again to apply the change. If Vulkan cannot start, the game can still use OpenGL ES.

A heavy 3D game can still run slower than a real PSP on the Pixel 2. **Frame Rate** in Core Settings is on Auto: a game draws up to 60 pictures a second, and where the handheld cannot keep that, ZyperOS holds the game at an even 30 while you play, and the game keeps its speed. After a minute with room to spare it lets the game go up again. The two God of War games start at 30 on these handhelds. **Up to 60** never holds a game back, and **30** always does; a change works at once, for every PSP game on the card. A game that draws 30 by itself, as the Grand Theft Auto games do, plays the same with all three.

<br clear="right">

### Doom

Doom games are WADs, run by PrBoom. An IWAD is a whole game: `doom.wad`, `doom2.wad`, `tnt.wad` and `plutonia.wad` from id Software's games, or `freedoom1.wad` and `freedoom2.wad` from [Freedoom](https://freedoom.github.io), which are free. A mod is a PWAD: put it beside its IWAD, and it runs with the first IWAD it finds there, Doom II's first. For a mod that wants another IWAD, or several mods at once, write an `.m3u` that lists the IWAD and then the mods, one file a line. The d-pad walks and turns, **B** fires, **A** opens doors and presses switches, **L1** and **R1** step sideways, **L2** and **R2** change the weapon, **SELECT** shows the map and **START** opens Doom's menu. On a handheld with two sticks, the left one walks and steps sideways and the right one turns, beside the d-pad, so there **R1** fires and **L1** opens doors too, with both thumbs on the sticks. You run all the time, and the d-pad turns as fast as the original game's keyboard does; hold **Y** to walk. The handheld rumbles, softly, when you fire and when you are hit. **Quit Game** in Doom's menu quits to the shelf, as the in-game menu's Quit does. Save states work inside a level. PrBoom's own settings: ZyperOS keeps its base ones in `Bios/prboom/prboom.cfg`; put a `prboom.cfg` of your own in `Roms/Doom` for every Doom game, or `<game>.prboom.cfg` for one, and the core saves what you change in its menus to `Saves/<game>/prboom.cfg`.

### ColecoVision

ColecoVision games run on Gearcoleco and need its BIOS (above). **B** and **A** are the controller's left and right buttons. Its keypad is on the rest: **Y** 1, **X** 2, **L1** 3, **R1** 4, **L2** 5, **R2** 6, **START** `*` and **SELECT** `#`. A game's menu asks for 1 to 4 for a one-player game.

### SG-1000

SG-1000 games are `.sg` files and run on Genesis Plus GX, the Master System's core. **B** and **A** are the controller's buttons 1 and 2, **Y** and **X** press them for you as turbo, and **START** is the console's PAUSE button.

### TIC-80

TIC-80 carts are `.tic` files, or `.png` cart images, and run on TIC-80's own core, in any of its languages: Lua, MoonScript, Fennel, JavaScript, Python, Wren, Squirrel, Janet, Scheme or WebAssembly. A cart's saved data is kept, but TIC-80 has no save states.

### Dreamcast

Dreamcast games run on flycast2021, the 2021 libretro [Flycast](https://github.com/flyinghead/flycast), drawn on the GPU inside the emulator, with saves, states and resume like any other system. Standalone Flycast is the second choice if you add it.

A game on more than one disc, such as Shenmue or Skies of Arcadia, goes in as an `.m3u` that lists its discs, in a folder of its own or beside them, as a PlayStation game does (the shelf then shows the `.m3u` alone), and **MENU > Disc** changes the disc ([Changing discs](#changing-discs)). Standalone Flycast does not open an `.m3u`, so such a game always starts on flycast2021, even with the shelf's **Core** set to Flycast, and its own **Core** row says flycast2021.


### Beehive packs

A Beehive pack (`.hive`) is one game in one file with its music compressed:
an SNES MSU-1 game (its ROM, `.msu` file and `.pcm` tracks), a Mega Drive
MSU-MD game (its ROM and the CD image of its music), or a Sega CD, PC
Engine CD or Saturn disc. An MSU-1 game of 1 to 2 GB is usually about 100 MB
as a pack; Sonic R, a 652 MB Saturn disc, is 67.5 MB. Put it in the shelf's
folder like any other game: `Roms/SNES`, `Roms/Genesis`, `Roms/Sega CD`,
`Roms/TurboGrafx-16` or `Roms/Saturn`. The Beehive cores play them: Snes9x
Beehive, Genesis Plus GX Beehive, Beetle SuperGrafx Beehive and YabaSanshiro
Beehive, on those shelves' Core row ([the system menu](#the-system-menu)).
Each shelf keeps its own default core, and a pack starts on the shelf's
Beehive core by itself, whichever core the shelf is set to. On the Saturn an
`.m3u` starts on YabaSanshiro Beehive too. A Beehive core plays the shelf's
other games the same as the stock core, so you can also set the shelf to it.
An MSU-MD pack and a Sega CD pack need the Sega CD BIOS in `Bios/`,
a PC Engine CD pack `syscard3.pce` and a Saturn pack the Saturn's BIOS, as their discs do.

A Sega CD pack goes on from the save you made with the same game's `.chd` or
`.cue`, and the disc from the pack's, when the two files have the same name:
`Sonic CD (USA).chd` and `Sonic CD (USA).hive` both save in
`Saves/Sonic CD (USA).srm`.

Packs are made with `beehive`
([moroboshi69/beehive](https://github.com/moroboshi69/beehive)). ZyperOS
Installer makes them too, as it adds games: its **Compress files**, off until
you turn it on, with `.hive` chosen in **Compression Settings…**, turns each
game that can be one into a pack on the computer before copying it. On the
handheld it is on the card, over SSH ([SSH over the cable](#ssh-over-the-cable)):

```
/mnt/SDCARD/ZyperOS/beehive pack "/roms/SNES/Super Metroid MSU-1/"
/mnt/SDCARD/ZyperOS/beehive pack -p high -o "/roms/Sega CD/" "/roms/Sega CD/Sonic CD (USA).chd"
```

The first packs a game in a folder of its own: the `.hive`, named after the
game, lands beside that folder, on the SNES shelf. The second packs one file,
and `-o` names the folder the pack goes in: without it the pack lands one
folder up, in `Roms`, where no shelf shows it. The originals stay until you
delete them. A big game takes minutes on a handheld; on a computer, where it is
much faster, the same tool builds with Rust's `cargo`:

```
cargo install --locked --git https://github.com/moroboshi69/beehive beehive
```

`beehive verify` checks a pack, and `beehive chd` makes a `.chd` of a `.cue`,
`.iso` or Dreamcast `.gdi`, as chdman does; a PSP `.iso` becomes a DVD `.chd`,
as `chdman createdvd` makes. Achievements do not work for a
`.hive`: its hash is not the game's.

## Controls and menus

| | |
|---|---|
| **Left/Right** | move left or right along the shelf |
| **Up/Down** | jump to the previous or next initial on the games shelf, and the letter you land on shows big for a moment. On a shelf shown as a list (MENU > View), Up and Down step along it and Left and Right jump an initial; in the grid, Up and Down move a row and stop at the top and bottom |
| **L1/R1** | jump three systems on the systems row, seven games on a games shelf, coming round at the ends. In the grid and the list, a screenful or to the last game, then round to the first |
| **L2/R2** | In the games Grid, **L2** makes the covers smaller. **R2** makes them larger. The handheld keeps the size for all games grids. In Home's Grid they do the same to the systems, with a size of its own. On Home's Spotlight and Gallery and in other shelf views, these buttons select the previous or next song. MP4 takes priority during playback. For a book, they change chapters. |
| **A** | open a system, a folder of games, or start a game |
| **B** | up one folder of games, or back to the systems row from a shelf's top |
| **X** | the details of the game under the cursor, with **Favorite** and **Delete Game** among their rows. **Y** there makes the game a favorite, or no longer one, from any row. X is the same on every list: more about what is under the cursor |
| **Y** | start the game from the start, without its resume point, when it has one. In a game's details (**X**), and an app's, Y is **Favorite**. On other screens it is the screen's second action, named at the foot. Nothing on MP4's shelf |
| **START** | on a games shelf: the row of covers turns into the grid, the grid into a list of names, and the list back into covers. It is MENU > View's setting, kept for each shelf. Nothing on MP4's shelf. On the home: Spotlight turns into Gallery, Gallery into Grid, and Grid back into Spotlight, MENU > Home Screen's setting |
| **Volume rocker** | volume, everywhere, including in game |
| **F1/F2** | brightness, everywhere, including in game |
| **MENU** (on the systems row) | the ZyperOS menu - settings that are about the firmware |
| **MENU** (inside a system) | that system's menu, below |
| **MENU** (in game) | the in-game menu, in four tabs that L1 and R1 go round: **Game** (Continue, Save, Load, Undo Load after a load, Quick Slot, Disc in a game on more than one disc, Multiplayer in a game two can play, Core Settings, Cheats, Achievements, Reset, Quit), **Display** (Display, Shader, Strength while the shader is an old screen, a DS game's Screens, Swap Screens and Stylus, and On-Screen Stats), **Controls** (what each button does, Pak in a Nintendo 64 game) and **Achievements** (the game's list, A opening one, or why it has none; A on the Game tab's Achievements row turns to it). See **Changing a button** below and **Player 2**. It opens when you let go, so MENU can be held for brightness, and it opens on the tab and row you left while you play the same game |
| **X** (in the in-game menu) | Quit, from any row of any tab: the game ends and the shelf comes back, as A on Quit does. The Quit row shows the X button to remind you |
| **SELECT+R1** (in game) | quick save: a state into the Quick Slot |
| **SELECT+L1** (in game) | quick load: the state in the Quick Slot |
| **SELECT+L2** (in game) | hold: rewind. Tap: slow motion, and again to end it. **L2** held alone rewinds too, where games can spare it. See **Rewind, fast forward and slow motion** below |
| **SELECT+R2** (in game) | hold: fast forward. Tap: fast forward stays on, each tap goes to the next speed, and after Max it ends. **R2** held alone is fast forward too, where games can spare it |
| **SELECT+Y**, held (in a Nintendo DS game) | the microphone: while you hold it, the game hears you blow into it. In other games SELECT+Y is the game's |
| **SELECT + a button you choose** (in game) | your own hotkeys: Faster, Slower, Next Shader, Next Display, Reset Game and Quit, none until you set them in **Hotkeys** (below) |
| **MENU** (in the first menu) | opens Quick Settings. MENU there closes both screens. In a submenu MENU still closes the whole menu. B goes back one screen |
| **MENU+L1** | a screenshot of the screen, on any screen: the home, a shelf, a menu. It goes to Screenshots/ZyperOS on the card and shows in the home's Album, named ZyperOS, beside your games' screenshots. In a game it is the game's own picture, in Screenshots/ under the game's system. Over a port it is the port's picture, in Screenshots/Ports. MENU opens the menu when it is let go, so a button pressed while it is held does not open it |
| **MENU+L2** | locks the handheld. A game or port pauses. The clock shows Zyper and the unlock keys. A playing video stays visible and dim. Press a button to see the unlock keys again. Hold **SELECT+START** to unlock. The ring around the padlock shows your progress on the clock. A video uses the hold bar. Change the lock shortcut or the hold time in **MENU > System > Hotkeys**. |
| **MENU+START**, held a second | **Force Quit**, as Hotkeys and the Controls pages name it: the way out of anything. Whatever runs ends (a game, saved as POWER saves it; a port; a screen that stopped answering) and the home comes back. Use it when a game or a port will not let you out. On the TrimUI Brick Pro and Smart Pro S, **HOME** does the same at a press |
| **SELECT** | [Quick Settings](#quick-settings), from anywhere but a running game - the in-game menu included. A download, a sync or a file transfer goes on meanwhile. Again to close it. With music, a book or a video on the card, **A** right after it opens MP4, their player |
| **MENU+SELECT** (in game) | pauses the game under Quick Settings; the game goes on as you close it |
| **POWER** | powers off. In a game, the game is saved first, and the next start goes straight back into it, paused on the frame it was left at with its menu up: nothing of it moves or sounds until you go on. After a crash or a power cut, the next start is the home instead. A port is ended, not saved, so save in the port first. One [that has save states](#portmaster) is saved, and the next start goes straight back into it, paused with its menu up, as with a game. After any other port, the next start is the home. With **MENU > System > Power Button > Turn Off** on **Hold**, POWER has to be held for a second, and a press alone does nothing: a bar at the top of the screen fills while it is held, on the home, in a game and over a port. **While music, a book or a video plays in MP4**, on either setting: a press locks the handheld (as MENU+L2 does) and the music or the video goes on, picture and sound, and POWER held for a second, the bar filling, powers off, from the lock too. It works in a game and over your PICO-8 too, as MP4 plays on behind them. With nothing playing, or paused (a paused video too), POWER does what the setting says. **When a game stops answering,** hold POWER: for 4 seconds on the Pixel 2, the R36S and the handhelds its card runs, for 6 seconds on the TrimUI handhelds. The handheld writes to the card what the system still holds for it (saves and settings already made; what the frozen game had not saved is lost) and turns off, ahead of its power chip's own forced power-off (at 6 seconds on the Pixel 2 and the R36S, at 10 on the TrimUI handhelds), which writes nothing. A frozen game is asked to save and end first, so it can take until just before that time: keep POWER held until the handheld is off. On the G350 and the RG35XX SP there is only the power chip's own forced power-off. **To turn the handheld on**, press POWER: a short press is enough, and **MENU > System > Power Button > Turn On** makes it a hold of half a second or more (the times your handheld's power chip has), for a handheld that starts by itself in a bag |

**On the Pixel 2:**

| | |
|---|---|
| **MENU** (the FUNCTION key) | opens the menu when it is let go, and works as a modifier when held |
| **MENU+VOL** | brighter / dimmer (VOL+ / VOL-), everywhere, including in game: the Pixel 2 has no brightness keys of its own |
| **L2+R2** (outside a game) | Flash the battery level on the side lights. A single button acts on release. The pair keeps the current song and cover size. |

**On the TrimUI handhelds** (the Brick, the Brick Pro, the Smart Pro and the
Smart Pro S), **L2+R2** (outside a game) flashes the battery level on their
LEDs the same way, and L2 or R2 alone acts as it is let go, as on the Pixel 2.

**The FN switch.** The TrimUI handhelds have a switch with two positions: the
side switch on the Brick and the Brick Pro, the switch on the Smart Pro's
bottom edge, and the Smart Pro S's FN switch. **MENU > System > FN Switch**,
under Sticks, gives it one job, which holds while the switch is on:

| | |
|---|---|
| **Mute** | no sound while the switch is on, from the speakers or headphones (see **The FN switch on Mute** in [In a game](#in-a-game)) |
| **Fast Forward** | a game runs at Fast Forward's speed, **Fast Forward Speed** under Hotkeys, while the switch is on |
| **Night Mode** | Night Mode's warmer screen while the switch is on, whatever Night Mode's own row says |
| **Lights Off** | the LED lights stay dark while the switch is on; L2+R2 still flashes the level |
| **Wi-Fi Off** | Wi-Fi is off while the switch is on, and back as it was after |
| **Nothing** | the switch does nothing |

**A** opens the list, with a line under it on what the one under the cursor
does, and Left and Right change it in place. It is **Mute** on a new card on
the Brick, the Brick Pro and the Smart Pro S, as the Brick's switch always
muted, and **Nothing** on the Smart Pro, whose switch did nothing before
1.1.2. A job changed with the switch on lets go of the old one and takes the
new one at once, and a start puts right what the switch says. Over a port,
Mute holds; the other jobs stay as they were when the port started, until you
are back in ZyperOS.

**The Pixel 2's four side lights** show the battery, and a few things worth a
glance. The TrimUI handhelds show the same on their LEDs, as four groups of
them, in colour: green for the level, red for a low battery, amber where the
Pixel 2's bottom light is red and green at once. On the Smart Pro and the
Smart Pro S, the centre light is the bottom group, and the rings round the two
sticks make the other three, each group a part of both rings. On the Brick
Pro, the low battery's red and the start of the charging bar are on the two
lights at the top of its face, and the rest of the bar on both stick rings:

| | |
|---|---|
| **charging** | a bar fills up from the bottom, starting from a light for each full quarter it already has: at 50% the bottom two stay lit and the other two fill in. A full battery holds all four, still, and so does a battery held at the **Charge Limit**, at its level |
| **below 10%**, on the battery | the bottom light flashes red every five seconds; below 5%, twice every two seconds |
| **volume or brightness** changing | the level, in eight steps: each light is two, and a blinking light is a half. Volume at 0 is the bottom light red |
| **files moving**, in Flash Drive and on File Transfer's page | a wave fills the four lights and empties them: from the top down while files come in to the card, from the bottom up while they go out. It moves faster for a faster transfer; with both ways moving, it shows the way that moves more |
| **files or covers done** | a light climbs the four twice when a File Transfer batch is in, or the Scraper finishes |
| **an achievement** | a sparkle: two pairs of lights take turns |
| **L2+R2** (outside a game) | the level, flashed four times: all four lights at 75% and up, three at 50, two at 25, one at 10, the bottom light red below that |
| **Battery Level**, if you turn it on | the same level, held still, off the cable (and on it with Charging Bar off), on the home and in games. Everything above shows over it, then it comes back; below 10% the red flash says it instead |
| **the rest of the time** | dark |

MENU > LED Lights turns the first six on or off: one switch each, and one,
Files and Covers, for files moving and files or covers done; and Battery
Level, which is off until you turn it on. The red flash shows through
everything else; L2+R2 flashes the level whatever is chosen. On the Pixel 2
the lights are on or off, with nothing between, so there is no brightness to
set.

On the TrimUI handhelds, three rows under a line give the LEDs more:
**Color**, the color they show at rest, when nothing else shows (**Theme
Accent**, which follows your theme's accent, or one of the accents by name);
**Effect**, how they show it, **Off** (dark, as it ships), **Steady** or
**Breathe** (slowly in and out); and **Brightness**, **Low**, **Medium** (as
it ships) or **High**, for everything the lights show, the battery's too.
Under them is a switch, **On** or **Off**, for each place that shows the color
at rest: the **Center Light**, the **Left Stick Ring** and the **Right Stick
Ring** on the Smart Pro and the Smart Pro S, and the **Top Lights**, the
**Left Stick Ring**, the **Right Stick Ring** and the **Back Lights** on the
Brick Pro. The [FN switch](#controls-and-menus) on **Lights Off** keeps them
all dark while it is on. The BatleXP G350 and the Anbernic RG35XX SP have no
such lights, and no LED Lights row.

MENU means three different menus depending on where you are, and each one is
about the thing you are looking at: the firmware on the systems row, one
console inside it, the running game in a game. Press **MENU** again in the
first menu for **Quick Settings**. There is no time limit between presses.
**B** goes back one screen. **MENU** in Quick Settings closes both screens.
In a submenu such as Play Time or Wi-Fi, **MENU** still closes the whole menu.

**MENU is in six tabs:** Games, Display, Sound, Connections, System and Help,
with **L1** and **R1** going round them. MENU opens on the tab you left it on,
and every list goes round: Down on the last row goes to the first, and a long
list carries on past its end, while a held button stops at the end.

**Search Games and Random Game.** **MENU > Search Games** finds any game by a
few letters of its name, on any system, and lists every game it finds, the
best first, each with its cover. The one you are on opens to show its system,
year and genre, how long you played it, its achievements and the collections
it is in. **A** starts it, **X** opens its details without starting it, **Y**
starts it from the beginning when it would resume, and **B** goes back to the
keyboard. There **B** deletes, and with nothing left to delete it closes the
search, as in every search. **Random Game** picks one and starts
it, from every system in MENU or from one shelf in that system's menu.

**MENU > Controls** lists the buttons in eight tabs, each drawn as your
handheld prints it (the Pixel 2's round SE and ST keys, the Brick's square and
play keys), with "+" for buttons held together and "," for one press after the
other.
**L1** and **R1**, or Left and Right, change the tab. The tabs cover movement, the shelf, games, hotkeys, MP4, Album, a clip, and common controls.
**Controls** in MP4's MENU and in Album's opens their own tab.
The shelf always runs horizontally.

**Changing a button.** The in-game menu's **Controls** tab (MENU in a game, then
R1 twice from Game, or L1 once) lists the Pixel 2's buttons one by one: A, B,
X, Y, L1, R1, L2, R2, START and SELECT. The Pixel 2 is drawn beside the rows,
and it lights the button the row is about, so you do not have to guess which
cap "R2" is. Each row says what that button does in this game, in the game
system's own words: on a PlayStation game the faces are the cross, circle,
triangle and square.

- **Left and Right** step through what the button can do: any button the
  system has, then a turbo of each face button, then Nothing. **A** opens the
  same choices as a list, with a tick on what it does now and "default" beside
  what ZyperOS gives it. A on a choice takes it, and B goes back with no change.
- **Giving a button what another already does swaps them.** Make Y the
  PlayStation's cross and B becomes the square, so nothing is lost by accident.
  A turbo and Nothing never swap: Y can be a turbo cross while B stays a cross.
- **A game button left with no button** gets a quiet row under the button that
  caused it, "Cross has no button now". A turbo of it counts as a button.
- **A value that differs from its default** is drawn in the accent color.
- **It works at once.** Press Continue and the game plays with the new buttons.
  MENU, SELECT with a shoulder, the volume keys and POWER cannot be changed, and
  the hotkeys stay where they are whatever you set.

**One game or a whole system.** **Applies To**, the tab's first row, is **This
Game** or the system by name ("PlayStation"). Changes under **This Game** are
kept for that game alone, and then it keeps its own buttons: a change to the
system's later does not reach it. Changes under the system's name reach every
game of it that has no buttons of its own, from its next start, and this one
at once. Both are kept on the card. A game with buttons of its own shows
**Applies To** in the accent color, and **Buttons: This Game** on its details
page on the shelf (X on the game); A on that row opens the same list, to change
buttons for the next start. Undoing a change, so the buttons are back to the
default, takes its mark away too. **Reset Buttons**, near the end of the tab, is
live when what shows differs from its default; it asks first, and puts back the
game's buttons, or ZyperOS's for every game of the system. Rename and Delete
Game take a game's buttons with them.

**The d-pad as the stick.** The Pixel 2 has no analog stick, and some games
need one. **D-pad as Stick**, On or Off for each game, makes the d-pad the
left stick in Nintendo 64 games (On to start with, but Off in the three that are
played with the d-pad alone: Kirby 64, Mischief Makers and Tetrisphere),
Dreamcast, PlayStation and PSP games. In a Nintendo 64 or Dreamcast game, SELECT then the d-pad is the
system's own d-pad (the tab's SELECT row says "C buttons" or "Held: D-pad"). On
the PSP, R2 in the game turns it on and off, and the row agrees. A
PlayStation game moves with the stick only in the pad's analog mode, which many
games turn on themselves.

**The sticks in a PlayStation game.** On a handheld with sticks, a game starts
with the pad digital, as a real DualShock does, so the sticks do nothing until
the pad is in its analog mode. Many games turn it on themselves. In the others,
press **L3** and **R3** together (both sticks in), with no other button held; the
same press turns it off again. A game made before the DualShock may have no use
for the sticks at all. **D-pad as Stick** is not this switch: it makes the d-pad
push the left stick. With **R3** or **L3** as the **MENU Button**, that button
never reaches the game, so choose another one to press the two together.

On those four systems any button but SELECT can turn the d-pad too: give it
**Stick On/Off**, and each press turns the d-pad into the stick and back (a
pop-up says which, and the game keeps it), or **Stick While Held**, and the
d-pad is the stick while you hold the button and the d-pad again when you let
go (with D-pad as Stick on, the other way round). They are the last two of a
button's choices. The PSP's R2 is Stick On/Off from the start; give it to
another button, or make R2 something else.

**Two buttons on one game button.** Giving a button what another button
gives swaps the two, so nothing is lost by accident. To have both, open the
button's list with A, move to the choice the other button gives, and press
**Y** instead of A: the foot of the list says what each key does. Both rows
then show the other button's small glyph after the value, and the handheld
lights both. Give either row something else to undo it.

**Face Buttons** (Dreamcast, Saturn and Neo Geo Pocket games) swaps all four
faces at once: **By Letter**, each cap gives the button it names, or **By
Place**, each cap gives the button in its place on the original pad. It reads
Mixed after a change to one face.

**Hotkeys.** Every hotkey is SELECT held and one more button, and you choose
which: **MENU > System > Hotkeys** for every game, or the Controls tab's
**Hotkeys** row in a game, where **Applies To** says This Game, the system or
Every Game, as Changing a button does. Each row is an action and its buttons:
**Quick Save** (SELECT+R1 to start with), **Quick Load** (SELECT+L1),
**Rewind** (SELECT+L2), **Fast Forward** (SELECT+R2), six that do nothing
until you give them buttons: **Faster**, **Slower**, **Next Shader**, **Next
Display**, **Reset Game** and **Quit**, and last **Microphone** (SELECT+Y),
for Nintendo DS games (below). Press A on a row, hold SELECT, press
the button you want, and let go. If those buttons already do something else,
ZyperOS asks whether to swap the two. Reset Game pauses and asks first, since
a reset loses what you played since your last save. Quit leaves at once, and
the game resumes where you left it next time. Under them, **Force Quit** is
MENU+START held, the way home: it never changes, and neither does POWER.
**Reset Hotkeys** puts the rest back.

**Microphone** is the one hotkey you hold. Your handheld has no
microphone, so a Nintendo DS game that asks you to blow or shout
(Nintendogs, the candles in Phantom Hourglass and many others) hears a blow
for as long as you hold SELECT+Y: hold SELECT, press Y, and keep Y down
(SELECT can go). Let go, and the game hears silence again. It works only
in a DS game that listens: in any other game, and in a DS game before it
first listens, SELECT+Y goes to the game as before.

**Rewind** and **Fast Forward** are each a hold and a tap, below. Until 1.1.3
SELECT+L2 and SELECT+R2 were Slower and Faster. If you had changed any of the
three speed hotkeys, yours stay as they were and Rewind has no buttons until
you give it some. A handheld that goes back to an older ZyperOS keeps your
hotkeys there too.

The screenshot is MENU's, not SELECT's: **Screenshot** (MENU+L1) and **Lock
Screen** (MENU+L2), at the end of **MENU > System > Hotkeys** with **Hold to
Unlock**, work on every screen, in a game and over a port. A game's Hotkeys list does not
show them. A **screenshot** in a game is the game's own picture, saved as a PNG in
`Screenshots/<system>/` on the card, named after the game and the time; a
pop-up shows it small, and the home's **Album** has it (see
[Album](#album)). **Next Shader** and **Next Display** turn on the
system's next shader or display mode and say which.

**To record a game**, on the GKD Pixel 2, hold the same two buttons, MENU+L1, until a red dot and a time come up at the top
right. Press them once to stop, a short press: the pop-up says **Recording saved**. The recording is the game's own
picture and sound, with no shader, border or pop-up in it, an MP4 in
`Screenshots/<system>/` beside the game's screenshots, and Album plays it. It
can be as long as you like. It stops by itself when the card has less than
200 MB free (the pop-up then says **The card is almost full**), when the video
reaches 4 GB, which takes hours (**The video reached 4 GB**), and when the
game ends. It is saved each time. Open the in-game menu and it waits: the menu
is not in the video, which goes on as the game does. Press the same buttons in
the menu to end it there. While it records, and until the pop-up comes, the
buttons take no screenshot; with no recording, a short press takes one. Only the systems that leave the handheld
enough room are recorded this way, the 2D ones for now. In another, holding
records the whole screen where the handheld can (next), and else takes a
screenshot, and the pop-up says **ZyperOS does not record this system**. On a
handheld that records neither, the hold takes a screenshot, as a press does.
A release candidate records games on more handhelds, for players who want to try it.

**To record the whole screen**, a handheld has to pass a test first: its games keep
their speed while it records. [Every feature on every handheld](feature-matrix.md)
says which ones passed, in the row Recording the whole screen. On the others only
the release candidates have it, for players who want to try it. Hold
the same buttons on the home, in a menu, over a port or in PICO-8. It goes on as
you open a game or a port and come back, until you press them again. The red dot
and the time stay in sight on every screen and are not in the video. A screen
with a password, a code, typed text or the name of a network, an account or
another device is hidden: the video has Zyper on a card and no sound there, and the dot
is a **padlock** until it is over, the first time with **Hidden in the recording**
beside it. So are your [Immich](#immich) photos, also one you saved to the
handheld, while its name in `Pictures` starts with `Immich`. Other pictures in
`Pictures` are shown. In a heavy game the video can have fewer and
smaller pictures, so that the game stays smooth, and it says so once. A video
begun on the home is in `Screenshots/ZyperOS/`, one begun in a game or a port
beside its screenshots. The screen is recorded or shared, one at a time: while it
is shared, the hold says so, and one more ends the sharing and records. If the battery runs out while it records, the next start
keeps what was recorded, and says so. Album has it at its place meanwhile, with
**Repairing the recording** on it.

**MENU Button**, the first of those rows, is the button that opens MENU:
your handheld's own MENU key (FN on the R36S, M on the G350), **R3** or **L3** on a handheld
with sticks, or **Hold SELECT**, SELECT held alone for a second. Left and Right
step through the ones your handheld has. The one you pick opens MENU on every
screen, in a game and over a port, MENU's chords go with it (R3+L1 takes a
screenshot), and a game never sees it: with R3, a PlayStation game has no R3.
A port still sees it. With **Hold SELECT**, a short SELECT is still SELECT's,
and SELECT with another button pressed within the second is a hotkey as
before; hold SELECT a second, then START, to go back to the home. While you
hold SELECT, a bar at the top of the screen fills with MENU's key on its
left, as the volume's does; when it is full, a check comes at its end and
the handheld buzzes once (where it has a motor): let go and MENU opens. Your
handheld's own MENU key opens MENU whatever you pick.

If your handheld has no MENU key, or its key does nothing, hold **START** and
**SELECT** together for ten seconds. **Hold SELECT** opens MENU from then on.
If the physical MENU key works, press it at Home to restore its choice.
Then select that key under **MENU > System > Hotkeys > MENU Button**.
On a Pixel 2, it is the button with three dots. The first press alone
leaves Hold SELECT on. With no MENU key, hold SELECT to open the menu,
then tap SELECT for Quick Settings. Hold SELECT again to close both.

The Hotkeys list's last row in a game, **All Controls**, opens what you could
always read here: what a system adds (the Nintendo 64's C buttons, hold
SELECT and press X, A, B or Y, and which Pak is in; a DS game's two screens
and the stylus), then your hotkeys, and under them "SELECT alone stays the
game's", then the last page, In a game: MENU, MENU then X (Quit), volume,
brightness and POWER. Left and right change the page, B goes back, and MENU
goes back to the game.

**Sticks** (on a handheld whose sticks can be calibrated: the R36S and the
handhelds on its card, the TrimUI Brick Pro, Smart Pro and Smart Pro S, and
the BatleXP G350). A
stick often reaches further one way than the other, so a game reads a full
push on the short side as a part push: in Super Mario 64, Mario walks one way
and runs the other. **Sticks**, under Hotkeys in **MENU > System** and in a
game's **Controls** tab, measures how far each stick goes each way and makes
every way reach the end, for every game, port and emulator. It says
**Default** until you calibrate, then **Calibrated**. The tutorial does it
once too, after the power step; START skips it there.

1. Let go of both sticks while a ring fills round the circle.
2. Spin the left stick slowly round its edge, two or three turns. The outline
   grows as it reaches further; once every way has been reached twice and the
   outline holds still for a second, the stick is done by itself.
3. Do the same with the right stick. It saves by itself.

If a stick is broken and never finishes, press **Y** (**Skip Stick**) during
its turn. That stick keeps what it had, and the other one is measured and
saved by itself. Skip both and nothing changes. The tutorial's step has the
same key.

Then **Try It** opens: Zyper walks under 90% of a push left or right and
runs past it. Up and down, his head follows the stick under 90%; past it he
jumps, or lies down. The push shows as a way and a share ("Left 100%") with
what Zyper does under it (Still, Walk, Run, Look Up, Look Down, Jump, Lie
Down), and
each of the four ways lights its mark on the circle the first time the stick
passes 90% that way: all four, and Zyper is glad. **Y** switches to
how the sticks were before, to feel the difference, and Y again back. **A**
or **B** leaves; the calibration is what stays. **B** during the measure
cancels it and keeps what was there. With a calibration kept, **START** is
**Reset** for as long as the measure is up: it asks first, then puts the
sticks back as the handheld came.

**Left Stick as D-pad** (on a handheld with a left stick: the R36S, the
Brick Pro, the Smart Pro, the Smart Pro S, the G350). In a game of a system whose own controllers had a d-pad and no
stick, the left stick moves as the d-pad too: the NES, the SNES, the Game
Boy, the Genesis, Arcade and MAME, PICO-8 and the like. It is a row of the
game's **Controls** tab, right under **Applies To**, **On** from the start:
turn it **Off** for this game, or with Applies To on the system for every
game of it, and the paused game takes it at once. It moves as the stick moves
the launcher's lists: a direction from half the way out, let go under a
third, and in eight ways, so diagonals work. The d-pad still works beside
it. A system whose games read a stick keeps it as a stick: the Nintendo 64,
the PlayStation, the PSP, the Dreamcast, the Saturn, Doom, J2ME and ScummVM.
In an arcade game with a wheel or a dial, or an Atari 2600 paddle game, the
stick turns it and presses the d-pad at once; turn it Off for those games.
On your own PICO-8 the stick is PICO-8's left stick, which it reads as its
directions: the menu over it has the same row, and a change holds from the
cart's next start, so the menu asks to start the cart again.

**OpenBOR has the in-game menu too**, though it runs as a program of its
own rather than a libretro core. MENU stops the game where it is and opens
the same menu as in any game, with its **Game**, **Display** and **Controls**
tabs (**L1** and **R1**), and only the rows that work over OpenBOR. **Game**
has Continue and Quit. **Display** has **Screen Colors**, as in a game;
OpenBOR draws its own picture, so it has no Display mode, Shader or Border
there. **Controls** has **All Controls**, which lists OpenBOR's buttons (A
attacks, B jumps, X is the second attack, Y the special, L1 and R1 the third
and fourth, START pauses into OpenBOR's own menu, SELECT saves a screenshot)
and then In a game, where POWER quits and turns the handheld off. OpenBOR
keeps its own saves and has no save states, so there is no Save, Load or
Reset. Quit ends the game and goes back to the shelf, and X does the same
from any tab, as in every in-game menu.
The standalone Flycast, when a card has it for the Dreamcast, gets the same
tabs. Its buttons are set in its own menus, so All Controls there has only
the In a game page.

**About ZyperOS has six tabs**, changed with L1 and R1, or Left and Right. The first shows the
version, network address, battery charge and awake time. The second shows the
card's used, available and total storage in decimal GB, then estimated battery
health, full-charge capacity and design capacity in mAh. On a handheld built
with more than one screen panel (the TrimUI Brick, Brick Pro, Smart Pro and Smart Pro S),
it ends with **Panel**: the panel its system found at the start, such as
`jd9168`, or Unknown when it could not tell. A page taller than the screen
holds still: **Up** and **Down** scroll it a line at a time. Health is the battery
controller's full-charge capacity divided by its design capacity, rounded and
capped at 100%. It is an estimate, not an independent battery-wear measurement.
A device that does not report the capacities shows "unknown" instead. The page
refreshes its storage and capacity readings every two seconds; the charge state
uses the status corner's shared fast cache. It also tells the story of the name beside a photo of Zyper ([the name](../README.md#the-name)), and thanks the projects ZyperOS is built on ([credits](../README.md#credits)).

The ZyperOS menu opens from the systems row and is about the device rather
than any one console:

| | |
|---|---|
| **Play Time** | per game or per system, by day, week, month, year or all time |
| **Wi-Fi** | the network's name when connected, or why it is not |
| **Bluetooth** | the connected headset, or `Not connected` - pair, connect and forget |
| **Audio Output** | `Auto` or `Speaker`, and where Auto landed - see **Audio** below |
| **Audio Channels** | `Auto`, `Stereo`, `Mono`, `Mono left` or `Mono right` - see **Audio** below. `Auto` on a new device and after an upgrade |
| **Equalizer** | the preset of the output in use, `Off` on a new card; **A** opens its page: the speaker's or the headphones' preset and five bands - see [Equalizer](#equalizer) |
| **Improved Speaker** | `On` or `Off`: the handheld's own speaker tuned to sound fuller and clearer. Only on a handheld a tuning was made for, and only for the speaker - see [Improved Speaker](#improved-speaker). `Off` until you turn it on |
| **Rumble** | `Off`, `Low`, `Medium` or `Full` for every game, each step felt as you choose it - see [Rumble](#rumble). `Full` on a new card |
| **Wi-Fi File Transfer** | the file server; needs Wi-Fi and says so when there is none. With no network (on the Pixel 2, the R36S and the G350 with an adapter in, and on the Brick, the Brick Pro, the Smart Pro and the Smart Pro S) it says `Hotspot`, and makes the handheld its own network for a phone to join - see below. While a computer is on the USB cable it is **USB File Transfer** instead, at `http://zyperos.local`, or the address on the File Transfer page (each handheld's own, the same every time); where Flash Drive can start from there, it asks first: **Web Portal** (the page) or **Flash Drive** |
| **Immich** | your own photo server: `Off`, `On`, `Backup off`, or `Sign in again` - see [Immich](#immich) |
| **Date & Time** | the clock and the time zone, set with left and right - see below |
| **Rewind and Speed** | in System, under Hotkeys: rewind, fast forward and slow motion, for every game - see **Rewind, fast forward and slow motion** above |
| **Clock** | `12-hour` or `24-hour`, for the clock on the shelf and here. `12-hour` on a new device |
| **Power Button** | **A** opens its page. **Turn On** is how long POWER is held to start the handheld: `Press`, the shortest and what a new card has, or `Hold 0.5 s`, and `Hold 1 s` or `Hold 2 s` too on the TrimUI handhelds and the RG35XX SP, whose power chip has them. The handheld's power chip keeps the time, so it holds while the handheld is off; a battery run flat puts the chip's own back for one start. **Turn Off** is `Press`, what a new card has, or `Hold`, POWER held for a second - see [POWER](#controls-and-menus) |
| **Auto Off** | how long a game or a menu waits without a button before the handheld turns off, `2 min` on a new device; the home screen has its own line. **A** opens the page - see [When nobody presses a button](#when-nobody-presses-a-button). On USB File Transfer the screen goes off when nothing is moving, and only dims while files are on their way; a button, a browser coming to the page or files starting to move light it fully, and files keep moving while it is dark |
| **Screensaver** | what the handheld does on its home screen when nobody presses a button: when the screensaver comes, what it shows and how long it plays. `After 1 min` on a new device - see [When nobody presses a button](#when-nobody-presses-a-button) |
| **LED Lights** | the Pixel 2 and the TrimUI Brick, Brick Pro, Smart Pro and Smart Pro S, whose LEDs also have **Color**, **Effect**, **Brightness** and a switch for each place (above), and the R36S (its one light has Charging Bar, Low Battery, Files and Covers and Achievements, and **Color**, `Red` or its other color (`Green`, `Blue`, or `Green or Blue` where the card does not say), its color when nothing else shows, [the R36S](#the-r36s)): a page of switches for what the side lights show on their own, `Charging Bar`, `Low Battery`, `Volume and Brightness`, `Files and Covers` and `Achievements`, each `On` or `Off`, and the row under the cursor plays its pattern on the lights; the row says how many are on, `All on` only when every part is. L2+R2 shows the level in all four. `5 on` on a new device (Battery Level starts off) |
| **Slow Down At** | in System, under LED Lights, on the RK3326 handhelds (the Pixel 2, the R36S, R36S Plus, R36H, R46H, RGB20S and G350): the temperature at which the chip starts to slow down to cool off, `85°C`, `90°C` or `95°C`. It is `90°C` on the R36S and `85°C` on the others until you change it. Higher keeps a heavy game at full speed for longer, and the handheld gets hotter; **Getting hot** comes at the same temperature. It is set again at every start. On the TrimUI handhelds it stays at or under where their own system slows the chip, never over it: `58°C` or `63°C` on the Brick and Brick Pro, `70°C`, `75°C` or `80°C` on the Smart Pro, `60°C`, `65°C` or `70°C` on the Smart Pro S, the highest until you change it. Lower keeps the handheld cooler, and a heavy game slows down sooner; **Getting hot** stays at `85°C` there |
| **FN Switch** | in System, under Sticks, on the TrimUI handhelds: the FN switch's job while it is on, `Mute`, `Fast Forward`, `Night Mode`, `Lights Off`, `Wi-Fi Off` or `Nothing` - see **The FN switch** above. `Mute` on a new card, `Nothing` on the Smart Pro |
| **System Order** | the home's systems `A to Z` by name, on a new device and after an upgrade, or by `Release Date`. Home shows Favorites, Apps, MP4, Album, Ports, Recents, Collections and All Games before the systems. It skips unavailable or hidden shelves. Add your games stays last |
| **Home Systems** | which shelves the home shows: `All`, or how many are on. A opens a switch for Favorites, Recents (the ten games played last), Collections (once you have one), Album (once the card has a picture, or [Immich](#immich) shows photos) and every system with games; Left, Right or A turns one on or off. A hidden system leaves the home, Random Game and Search; its games stay on Favorites, Recents, Collections and the card. The last system on stays on. On a card it erases, ZyperOS Installer for Android's **Systems** step sets which systems are on before the card's first start |
| **Game Names** | `Short`, as it ships, or `File Name`: how every game is named, on the shelves in every view, Favorites, Recents, Collections, Album, Search, Play Time, a game's details and the in-game menu - see [the shelf](#the-shelf) |
| **Appearance** | `Light`, `Dark` or `Auto`, which is dark in Night Mode's hours (**Night From** to **Until**, 9:00 PM to 7:00 AM to start) and light the rest of the day. `Light` on a new device. A handheld that had `Auto` in 1.0.5 keeps it, on the hours it had; one that 1.0.6 turned to `Light` or `Dark` keeps that - see [Light and dark](#light-and-dark) |
| **Theme** | your look, in Display: **Accent** (ten colors, the same in both themes), **Light Background** and **Dark Background** (three tones each), **Folder Color**, **Corners** (`Rounded` or `Square`), **Highlight**, **Zyper** (`On` or `Off`) and **Reset to Default**. Left and right change a row at once; A opens its list, where the whole screen shows the choice under the cursor and B puts back what you had. **Folder Color** is the color of the folders of games on the shelves and of the consoles' folders on the File Transfer page: `System Colors`, each folder in its own system's color, or one of the ten accents for every folder. Its list shows three folders in the color under the cursor. **Highlight** is how the game or system in focus is marked on the home and the shelves: `Bar` (it grows a little, a short bar under it), `Border` (a ring in the accent round it), `Lift` (it rises on a soft shadow; the default) or `None` (it grows, nothing else); in each, the others step back a little. Its list shows three of your systems marked that way. Menus keep their highlight bar whatever it says. `Lime`, `Warm`, `Black`, `System Colors`, `Rounded`, `Lift` and Zyper `On` on a new device; an upgrade keeps the Theme you set, and one never changed gets `Lift`, where 1.1.2 had `Bar` |
| **Scraper** | box art, its sources and video snaps - see below. Its value is how many games have no cover, or `Complete` |
| **Achievements** | the RetroAchievements account, or `Sign in`. **A** opens its page, which downloads every game's achievements for offline play - see **Achievements** below |
| **Shader** | `Off`, `CRT`, `CRT Curved`, `Scanlines` or `LCD Grid` for ZyperOS's own screens: the home, the shelves, the menus and every screen while no game is on. A opens the list, and the choice under the cursor shows on the whole screen until you choose. Each system's games keep their own shader, set in the system's menu or in a game. `Off` on a new device and after an upgrade |
| **Strength** | right under Shader while it is an old screen: `10%` to `100%`, how dark its lines and grid are on ZyperOS's screens. Left and right step it 10% at a time and stop at the ends. `100%` on a new device and after an upgrade |
| **Developer Mode** | in System, under About ZyperOS, there once you unlock it (hold **L2** and **R2** together for five seconds on About ZyperOS's first page; the same hold turns it off again): its page has SSH over Wi-Fi and SSH over USB; on a development image, `On` keeps the USB link to a computer always up, with `Off` a message says when one is plugged in - see **Plugging into a computer** |
| **ScreenScraper** | in Connections, under USB Accessories: the account Downloads' Videos and Names and Details need, and the covers' first source. `Link`, `Linked as <your name>`, `Sign in again` after a sign-in that did not work, or `Not in this build`. **A** with no account signs in: the user name, **START**, the password, on one keyboard. **A** on a linked one asks once, then unlinks it |
| **RetroAchievements** | under ScreenScraper: the account achievements and their downloads use. `Sign in`, `Linked as <your name>`, or `Sign in again` after a sign-in that did not work or a download it refused. **A** opens its page. **Account** signs in the same way; on a linked one it asks once, then signs out: what you earned stays on your account, and unlocks still waiting are kept for your next sign-in. **Achievement Pop-ups** is `On` (as it ships) or `Off`: whether a pop-up over the game says an achievement you unlock, and how many you have as the game starts. Off, no pop-up and no sound comes, and an unlock still counts: it goes to your account and is in the game's achievements list. **Progress Pop-ups** is `On` (as it ships) or `Off`: whether a pop-up over the game says each step of an achievement that counts (`74 / 100`). Off, unlocks still show (they are **Achievement Pop-ups**'), and the count is still in the game's achievements list. **Show Game on Profile** is `On` or `Off`: whether your RetroAchievements profile shows the game you are playing, on Wi-Fi and for games with achievements. Signing in turns it `On`, where you have not chosen; on an account that was signed in before ZyperOS had this row it is `Off` until you turn it on. Apps that read your profile, for a Discord status say, see it too. Off, achievements still unlock and still go to your account |
| **About ZyperOS** | in System, under Update Channel: six tabs: version, address, charge and uptime; storage, estimated battery health and the screen panel where a handheld has more than one; the name; the thanks; the Discord and the tip |
| **Developer Tools** | System's last row, under Developer Mode, there only while Developer Mode is on: pages for looking inside the handheld, in English - see **Developer Tools** below |
| **Test This Build** | on a test build (a release candidate or a test card) alone, Help's first row, its value the build's name: a QR code that opens this build's tests on your phone, and three steps. Test, answer each test on the phone, then come back and press **A** I'm Done: with Wi-Fi the logs go to the Board, and the code is drawn again to send your report with them. The handheld keeps where you are for each version. Its first start asks once, with **Start Testing** to open it |
| **Controls** | in Help: every button and what it does, a page per place |
| **Show Tutorial** | the tutorial a new handheld starts with, again - see [The first start](#the-first-start) |
| **What's New** | in Help, under Show Tutorial: the new things in this version that your handheld has, each with a picture, what it does and where it is. **A** opens it |
| **Report a Bug** | in Help, under What's New: a QR code that opens the Board's bug form on your phone, with your handheld, version, board and Last Restart filled in. With Wi-Fi the logs go with it. With Wi-Fi off it asks to turn it on, and **Y** turns it on later. With no way online the logs are saved on the card as `zyperos-logs.tar.gz`, in the folder `ZyperOS/logs`: add that file to your report, or plug in a computer and press **Y** for **USB File Transfer**, whose page sends them and opens the form on the computer, with them. What that page sends or downloads is made as you press: the logs of that moment, with the saved ones in a folder of their own. The next report over Wi-Fi takes the saved ones along too, and the card then keeps them as `zyperos-logs-sent.tar.gz`. **X** shows what goes with the report |
| **Suggest an Idea** | under Report a Bug: a QR code that opens the Board's form on an idea, with your handheld and version filled in; nothing is sent from the handheld |
| **Tests and Fixes** | Help's last row, there while the card's `Tests` folder has a test: small tests that find why something does not work on your handheld. Put a test you were given in that folder and it is a row here, with the number of its Board item; one that is not for your handheld or your version says so. **A** opens it: what it does, its whole script to read, and what it sends. Nothing runs until you choose **Start Test**. It shows each step and asks what you see, with **Not Sure** always an answer and **Y** to see the step again. **B** stops it, and everything goes back as it was, as it does when the test ends. Then you see your answers: **A** keeps them on the card, and **Report a Bug** sends them with your logs. After a restart or **POWER** in the middle of a test, or before you chose, ZyperOS asks at the next start whether to keep the answers you gave. On a test build (a release candidate or a test card) the first row is **Test This Build**, its value the build's name: a QR code that opens this build's tests on your phone, and three steps. Test, answer each test on the phone, then come back and press **A** I'm Done: with Wi-Fi the logs go to the Board, and the code is drawn again to send your report with them. The handheld keeps where you are for each version. A test build's first start asks once, with **Start Testing** to open it |

The Pixel 2 has no radio, so the rows that need Wi-Fi show only while a
USB Wi-Fi adapter is plugged in: Wi-Fi and Wi-Fi File Transfer here (USB
File Transfer stays, with a computer on the cable), and Album Art and Get Lyrics in MP4's.
Downloads stays, here and in a console's menu: its download says it needs
Wi-Fi, and its counts and Systems need none. The ScreenScraper and
RetroAchievements rows need the internet to sign in, so they show with an
adapter in or a phone's USB tethering. Bluetooth is
there while an adapter that has it too is in. With an adapter in, any Wi-Fi network will do, a hotspot too: a
phone's, an Android handheld's or a laptop's. USB tethering from an Android
phone or handheld is internet too, with no adapter (see **File transfer**):
while it is on, Album Art is back, and Downloads' download works.

A test in **Tests and Fixes** is a file with the `.zytest` ending that was
signed for ZyperOS; no other file runs. While one runs, your games, saves and
settings on the cards are read-only to it, and ZyperOS puts back the lights
it turned on. If it asks you to restart the handheld, do: something was not
put back. To write a test, see [Writing a test](board-tests.md).

### Quick Settings

Press **MENU** to open the menu. Release it, then press it again for Quick Settings.
The hint at the top shows your key, including **FN**, **L3** or **R3**.
The physical MENU key still works when you choose a stick.

**SELECT** also opens Quick Settings directly at Home, on a shelf or on most pages.
In a running game, SELECT belongs to the game. You can hold MENU and press
SELECT together to go directly to Quick Settings. Closing it resumes play.
Over a port or PICO-8, open the menu first. SELECT in the menu still works.

At the top are the time, the date and the battery. Under them are the song, the brightness, the volume, and a tile for each thing you may want to change at once:

- **The song:** **A** opens [MP4](#mp4), and **Y** plays or pauses it from any tile. The cursor starts here, so SELECT, then A is the way to MP4. It is not there on a card with nothing to play.
- **Brightness** and **Volume:** LEFT and RIGHT change them. At the top, RIGHT held for a second, or pressed three times, opens [the boost](#past-the-top-the-boost), as the brightness and volume keys do.
- **Wi-Fi** and **Bluetooth:** **A** turns Wi-Fi on or off on a Pixel 2. On the other handhelds, and for Bluetooth on all of them, **A** opens the page with the switch at Home. That page stays closed over a game. On those handhelds, choose **Stop** in a paused game to end the listed connections. The saved Wi-Fi setting stays the same.
  A hotspot has a dot with waves on both sides. The tile asks before it stops a game connection or a share. Choose **Cancel** or press **B** to keep it. Choose **Turn Off** to turn off Wi-Fi or the hotspot and end the listed connections. A USB game link stays open.
- **Night Mode**, **LED Lights** and **SSH** (once Developer Mode is on): **A** turns one on or off. A filled square is on, an empty one is off. Night Mode turned off while it is **By Hours** is By Hours again when you turn it on. SSH is one switch for both ways, over Wi-Fi and over USB: off, neither lets anyone in. On an R36S with something in its USB port, turning it on leaves SSH over USB off, as that would cut the power to what is plugged in.
- **Rumble**, **Appearance** and **Auto Off:** **A** goes to the next choice.
- **File Transfer**, **Lock Screen** and **Power Off:** **A** opens it or does it. Power Off asks first.
- **Record Screen**, over a game that your handheld records, and everywhere where it [records the whole screen](#controls-and-menus): **A** closes Quick Settings and starts a video of the screen, as MENU+L1 held does, over a game or a port too. Its line says Off, or how long the video has run. **A** again stops it.
- **Private Network**, once you are signed in: **A** turns it on or off, and you stay signed in. **X** opens [its page](#private-network).
- **Multiplayer:** over a paused game its line says who plays with you, or Off, and **A** opens [its list](#player-2). In a game that only one can play, the line is One Player. At Home **A** opens the page to join another handheld's game.
- **Share Games:** **A** opens [its page](#share-games), to send games to another handheld or to receive them. Its line says Sending, Receiving or Waiting while games move. With no Wi-Fi it is there on a handheld that can send over a USB-C cable.
- **Share Screen:** its line says Off, On, or how many watch. **A** opens [its page](#share-screen), to start a share or to stop one, and **B** there is Quick Settings again. Over a port it is there while a share runs.

**X** opens the details of a tile that has its own page: your networks on Wi-Fi, the headsets on Bluetooth, the hours of Night Mode. Over a paused game the tiles work, and X does not open their pages. **L1** and **R1** turn the page when there is more than one. **B** or **SELECT** returns to the same screen and row. **MENU** also closes the menu under Quick Settings. You see only what your handheld has: no Rumble without a motor, no LED Lights without lights that can go dark. Over a paused game, Wi-Fi stays on the sheet. Bluetooth, File Transfer, Private Network and Share Games are absent. Every setting here is the same one as in MENU.

### A game that takes a moment to start

Most games start at once: the shelf stays on the screen until the game's
first picture. A game that takes longer than half a second (a zipped Nintendo
64 game, about 4 s on a Pixel 2, or a Dreamcast game's first start) shows its
cover in the middle of the screen with its name, a bar and a line that says
what is happening: **Unpacking the game.** while a zip is unpacked (the bar
fills), **Loading the game.**, and **Restoring where you were.** while it goes
back to where you left it. The game's first picture replaces it.

**Continue**, **Load** and **Reset** in the in-game menu go back to the game
from its own paused picture, never a black screen. If that takes longer than
half a second (a large save state), the paused picture dims, Zyper appears,
and a line says **Resuming.**, **Loading the save state.** or **Starting
again.** until the game plays.

### See a choice before you take it

In an option's list, the choice under the cursor shows at once, before you press **A**. Appearance, the accent, the backgrounds, Folder Color, Highlight and the Shader repaint the whole screen, Home Screen and a shelf's View and Sort By redraw what is behind the list, Battery Icon and Time Zone change the corner, Language puts every word in that language, and Night Mode shows its warmth. UI Sounds and Audio Channels play the cursor's own click that way, Menu Music plays the volume and, once you rest on one, the track, and Rumble buzzes each level. In a game, Screens, Quick Slot and a button's jobs show a picture beside the list, and On-Screen Stats shows the stats where they would go. **B** puts back what you had; nothing is saved until **A**.

### Downloads

MENU > **Downloads** is every download of game data in one place: covers,
video snaps, names and details, and achievements. It is a page of its own,
with Zyper beside its heading; under the heading, about how long a download
takes (`about 12 min`), `Needs Wi-Fi`, or `Everything is here`. The page
draws at once and says `Counting…` while it looks at the card, a system at a
time; the next time it opens it shows what it counted and counts again
behind it.

| Row | What it is |
|---|---|
| **Download** | first, so **A**, **A** from MENU gets everything: every kind that is in it, the servers at the same time. Its value says how much and how long (`186 MB · about 12 min`), `Nothing to fetch`, `Needs Wi-Fi`, or how far a download has got (`Downloading · 41%`); over the keys, what it adds and what the card has (`186 MB to fetch · 11.2 GB free`), in red when the card would keep less than 200 MB, and then **A** says `Not enough room on the card` |
| **Covers**, **Videos**, **Names and Details**, **Achievements**, **Cheats** | each kind with its mark and what is still missing (`41 missing`, `63 to fetch`, `199 to look up`, `150 to download`, `640 to check`), `Complete`, `Ready offline`, `Off` or `Link your account`. **LEFT** and **RIGHT** take a kind in or out of **Download**, and its size and time change at once. Over the keys, where it comes from and its room on the card. **A** opens the kind's own page, below |
| **Music** | on a card with music, the last row, one down from Cheats (the rows scroll): album covers and lyrics for the songs in MP4. **Download** gets them with everything else; **Left/Right** turns that off. Its value says how many albums and songs there are to look up. **A** opens **Album Art** and **Get Lyrics** to run one by itself (see MP4) |
| **Y** Systems | a table: a row per system, a column per kind. A cell says what is missing, a tick when nothing is, or a dash when it is off for that system. **A** switches the cell, **X** opens Details, where **Delete Video Snaps**, **Delete Achievement Sets** or **Delete Cheats** deletes that kind for the system, after a question: its games and saves stay, **Y** opens the system's games |
| **START** Settings | **SteamGridDB**'s key; **Video Snaps**; **Videos For**, which games get a video: **All Games**, **Favorites** or **Played**, for every system with videos on, each with how many and how much; **Names and Details** (`On` or `Off`, the same as its row); and **On the Card**, each kind's room, where **A** deletes every video snap or every achievement set, after a question. The ScreenScraper and RetroAchievements accounts are rows of **MENU > Connections** |

Every kind is in **Download** to start, but each system's videos stay off
until you switch them on (a snap is a megabyte or three), and achievements
need a RetroAchievements sign-in.

A kind that says `Link your account` needs one: Videos and Names and Details
a ScreenScraper account, Achievements a RetroAchievements one. **A** on its
page (or on the Achievements page, or on **Sign in again** at the end of a
download) opens **MENU > Connections** with the cursor on the account's row,
where **A** signs in. **B** closes the menu.

**Cheats** come from libretro's cheat list (libretro-database, CC BY-SA 4.0):
a download reads the list's index once (about 4 MB) and then takes only the
files of the games on your card, a few KB each, so the game's Cheats list
has them with no network. Your own `.cht` file in `Cheats/<console>/` is never
replaced. libretro rebuilds its list every day; **Download** looks for
changes once a day and takes again only the games whose files changed. On the
Card deletes the downloaded cheats; your own files stay, and cheats that were
on turn off.

**A kind's page** has each system's icon over a tick, lit when the system
lacks nothing (dim when its switch is off), and two tiles: what the card
has, and what a download adds. **A** downloads that kind alone.
**Achievements** opens its own page, below.

**A system's games** (**Y** on Systems) lists them with a mark per kind:
lit when the card has it, dim when it does not, struck through when
RetroAchievements has nothing for the game. Under the list, what the game
under the cursor has and lacks. **A** opens the game's panel: its cover,
video, names and achievements, each with its value. **A** on the cover or the
video opens its **Cover and Video** page; **A** on the names or the
achievements gets them, and **Get What's Missing** gets everything it lacks,
one after another, each value turning as its file lands. What the game has
stays as it is: a game with a cover and no video gets only the video.

**The download** shows one stream: the game it is asking about beside Zyper,
its system, its kind and its source, a bar and how far (`214 / 573`). What
came last lands big, the six before it move along, each with its kind's mark
(a set has its count). Over the keys, how many of each kind came and the time
left, or why it waits: `Waiting for Wi-Fi`, or `RetroAchievements asked for a
pause · 0:42`. **B** continues in the background; **Y** stops. Then **All
done** (or **Stopped**, and why): what came, as a wall, the counts, and **A**
again for what is missing.

A console's own menu has **Downloads** where Box Art was: the same page for
that console alone, its name as the heading.

**A second card.** On a handheld with a second card slot (the R36S's
**TF2-GAME**, the G350's and the RG35XX SP's **TF2/EXT**), Downloads counts and gets the games on the second card too,
while the card is in and its games are in the library (**MENU > System > Storage**,
**Use for Games**: [Storage](#storage)). A cover and a video go beside the game on that
card, as its **Cover and Video** page puts them, and so does an achievement
set; names go in the library, and cheats in the system card's `Cheats/`,
where a game's Cheats list reads them. A game on both cards gets them on the
system card. Take the card out during a download and its part stops there,
with nothing more written to it; the rest goes on. Put it back and the page
counts its games again: the next download gets what is still missing.

### Where covers, names and videos come from

A download gets every system's covers first, then the names, years and synopses
of games that already have a cover but no name, unless **Names and Details**
is off: then a run fetches only what is missing, the covers and the videos. It asks ScreenScraper first when it is
linked, libretro right after each game ScreenScraper does not have, and
SteamGridDB last. A game ScreenScraper does not know is not asked about
again for 30 days.

The ScreenScraper account (**MENU > Connections**) brings covers with each
game's year, genre and synopsis, and the video snaps. A build needs
ScreenScraper's developer pair for any of it.

| In Downloads' Settings | What it is |
|---|---|
| **SteamGridDB** | the API key as its last four characters (`••••1a2b`), `Key refused`, or `Link`. Its page types a key in, checks it once, and unlinks it; the File Transfer page takes one pasted. Covers the other two do not have |
| **Video Snaps** | the Video Snaps page, below |
| **Names and Details** | `On` to start: a run also looks up the names, years and synopses of games that have a cover and no name, one ScreenScraper request each. Covers that came by File Transfer or from libretro have none, so on a card full of them that is the long part of a run. `Off` skips it; **A** switches it |

libretro needs no account: covers by file name, and for zipped games by
checksum.

**Video Snaps** are a few seconds of a game's own screen, from ScreenScraper.
After a second on a game, while a bar under its cover fills, the cover turns
wide into its snap, which loops; it goes back to the cover when the focus
moves or a menu opens. Its page:

| Row | What it is |
|---|---|
| **Play on the Shelf** | `On` to start |
| **Sound** | `Muted` (to start), `Quiet` or `Full`. Never over music playing in MP4; Menu Music dips under it |
| each console | `On` or `Off`: whether that console's snaps play on the shelf, and the room they take |
| **Delete All** | deletes every snap, after a question |

A snap is `Roms/<console>/.media/<name>.mp4`, beside its cover, so one put
there by hand plays too.

**A download goes on behind the menus.** **B** on a download closes the
page and it goes on: the corner by the battery shows an arrow into a tray in
a ring that fills as it goes, and MENU's Downloads row says how far. Open
the page again to see it where it is, or how it ended. While you play a game
it waits, and it goes on when you leave the game. When it ends well behind
the screens, a message says so on the shelf (`Downloads done`, `41 covers · 150
achievement sets`). Powering off stops it; the next one starts from what is
missing.

**Auto Off waits for a download.** While a download, from MENU or a
console's menu, is fetching, Auto Off does not count, so a library left to
scrape overnight is not cut short; the count starts again, whole, when the run
ends. The power button still powers the device off, and so does the battery
running flat. System Update's download, PortMaster's install, Storage
measuring the card and files moving over File Transfer wait the same way.

For what neither has, like homebrew, hacks and ports, give it a free [SteamGridDB](https://www.steamgriddb.com) API key (steamgriddb.com, Preferences, API) in **MENU > Downloads > Settings**, or paste the key on the File Transfer page, which beats typing 32 characters. A run then asks SteamGridDB last, for a portrait cover by the game's name. The key stays on the card's settings and shows only its last four characters.

**Your own covers.** Some games aren't in any collection, like fan translations. Add your own: a PNG named exactly like the game file, in `Roms/<console>/.media/`. `Black Castle.gb` wants `Black Castle.png`. Around 512 pixels on the long side is plenty.

Covers go over USB or Wi-Fi File Transfer too: drag a console's `.media` folder onto that console's folder on the page, and its covers land in the card's `.media` (Cmd-Shift-. shows hidden folders in Finder). Safari leaves hidden folders out of a folder it sends, so a whole console's folder sent from Safari arrives without its covers: send its `.media` folder on its own. The litter a Mac leaves, `.DS_Store` and `._` files, always stays behind.

### Achievements

Sign in under **MENU > Downloads > Settings > RetroAchievements** with your RetroAchievements account. A game's first start needs Wi-Fi, to identify the game and fetch its achievements. From then on it plays offline too: what you unlock without Wi-Fi shows at once, with its notice and Zyper, and waits on the card. When the handheld is on Wi-Fi again, on the shelf, the waiting unlocks go to your account by themselves, and a message at the top says how many went. Each one is dated when you earned it, up to 14 days back, the most RetroAchievements takes.

While some wait, the game's list says how many under its name, and an achievement opened with A says "earned, not sent yet". A game you have never played with Wi-Fi says "not checked yet" on its Achievements row, and A on the row says how it gets its achievements. A game ZyperOS cannot identify says so instead, with or without Wi-Fi: "not for this system" for systems whose games are all discs it has no reader for (Sega CD, Saturn, 3DO, Neo Geo CD), and "not for this file" for a kind of file it cannot read where another works, like a PlayStation `.ccd` (a `.cue` and `.bin` gets its achievements). Offline unlocks are softcore, the only mode ZyperOS plays. Play a Game Boy Advance game on mGBA, the default, for its achievements: RetroAchievements lists gpSP, the other GBA core, as a core not to use for them.

**MENU > Downloads > Achievements** gets them for every game at once, ahead of time, so a game you first play on a plane has its achievements too.

| On the page | What it is |
|---|---|
| the systems | each system's icon over a tick, lit when every game of it has been checked |
| **Ready Offline** | the games whose achievements are on the card, and on how many systems |
| **To Download** | the games never checked, and about how much they will add to the card (`+14 MB`); `all checked` when there are none |
| under the heading | about how long a download takes (`about 3 min`), `Every game checked`, `Sign in to download`, or `Needs Wi-Fi` |
| over the keys | what a download will add (with the card's room when it has less than 2 GB free) and how many games RetroAchievements has nothing for (`23 games have none`: a hack, a copy it does not know, or a game with no achievements) |
| **A** Download | asks RetroAchievements about every game: the game it is asking about, its system and how many games it has looked at (`214 / 553`). Each set that arrives shows with its badges (`Just added: ...`). **B** continues in the background, **Y** stops. Then **All done**: the games ready offline and the achievements your account already had for them; or **Stopped**, with why; or **Sign in again** when RetroAchievements refused the account, and **A** signs in |
| **Y** Account | signs in again, or as somebody else. Signed out, **A** signs in |

A download asks only what is missing. A game whose achievements are already
on the card is checked against RetroAchievements' count, and fetched again
only when its set changed there; the achievements your account already has
come along, so a game shows them as earned offline too. The first download
reads each new game once to tell which game it is (a big PSP `.pbp` takes a
while); later ones read only files that are new or changed. It keeps to
RetroAchievements' pace, one request at a time; if RetroAchievements asks for
a pause, the page says so and counts it down. If Wi-Fi drops, the page says
`Waiting for Wi-Fi` and goes on by itself when it is back; stopped any other
way, the next download picks up where it left off. Auto Off waits for it, as
for a Scraper run.

In a game, **MENU** has an **Achievements** tab, one **L1** from Game: the game's list with your count and points on top, each achievement with its badge, its points (or its count while it moves) and, once you have it, the earned color. **A** opens one, and the list goes round. A game with no list says why there: not signed in, never played with Wi-Fi, on their way, none on RetroAchievements, or a system or kind of file ZyperOS cannot identify. The Game tab's Achievements row keeps the count, and **A** on it turns to the tab.

Over the list, **Pop-ups in This Game** says which pop-ups come over this game alone: **Up** from the first achievement, then **LEFT** and **RIGHT**, or **A** to choose from the three. **All** shows every one. **Unlocks Only** keeps the pop-up of an achievement you unlock and hides the steps on the way ("74 / 100"). **Off** shows none and plays no sound. Everything still counts and is sent. A change counts at once, and the card remembers it for this game; other games stay as they are. Until you choose, the row says what **MENU > Connections > RetroAchievements** has for every game (**Progress** when only **Progress Pop-ups** is on there).

**Which files.** A PlayStation game is identified by its boot program on the disc, as RetroAchievements does, so a `.cue` and `.bin`, an `.iso`, a `.chd`, a `.pbp` (PSone Classics, its first disc) and an `.m3u` (its first disc) of the same game get the same achievements. A PSP game is identified by its `PARAM.SFO` and `EBOOT.BIN`, from an `.iso`, a `.cso` or a `.chd` alike; a PSP `.pbp` (a PSN game) is identified by the whole file, as RetroAchievements does. A Dreamcast game is identified by its `IP.BIN` and the boot program it names, from a `.gdi`, a `.cue`, a `.chd` or a `.cdi` alike. ZyperOS reads only the part of the disc it needs, never the whole image, except a PSP `.pbp`, which it reads once, in the background, the first time you play it with Wi-Fi. A CHD made with zstd (`chdman -c cdzs`) can't be read yet; chdman's usual CHD (`createcd`, `createdvd`) can.

<img src="../res/readme/cheevos-waiting.png" width="400" alt="A game's achievements list, its heading saying '3 / 36 · 2 waiting to send': two achievements earned offline, not sent yet">

<img src="../res/readme/achtab.png" width="400" alt="The in-game menu's Achievements tab: '3 / 8 · 25 / 105 points' under the tab row, then each achievement with its badge, its name and its points, the three earned in color">

<img src="../res/readme/cheevo-notice.png" width="400" alt="The notice over a game when an achievement unlocks: its badge at the left, 'Unlocked · 10 points' over its name, and Zyper at the right">

An unlock shows its badge, its name and its points for a few seconds, with Zyper at the right. To play with none, turn off **MENU > Connections > RetroAchievements > Achievement Pop-ups**: unlocks still count. For one game, use **Pop-ups in This Game** in its Achievements tab. Each achievement's badge is a small picture (64 pixels) from RetroAchievements, kept on the card beside the game's achievements. It is fetched when the handheld is online and the game is not running, never during a game, so no frame waits on the network. Until a badge is on the card, in the list and in the pop-up a trophy takes its place, and it changes to the badge by itself. A handheld that is never online can get them from a computer: `tools/ra-sets.py` puts each game's achievements and badges on the card.

### When nobody presses a button

From 1.1.3, **MENU > Screensaver** and **MENU > Auto Off** open the same page. It has three
tabs, **Home**, **Charger** and **Game** (L1 and R1), and each shows in small
pictures what the screen does, in order, and for how long.

- **On the home screen**, the screensaver comes after its time, plays for its
  whole time at your own brightness, then the screen dims for 20 seconds, goes
  dark, and the handheld turns off. **Plays For** is 1, 2, 5, 10 or 30 minutes,
  1 hour, or `Until a press`, which ends when 20% of the battery is left. It is
  5 minutes on a new device. With the screensaver off, **Turns Off After** sets
  how long the home screen waits.
- **On the charger**, the screen goes dark at the end and the handheld stays on.
  The screensaver plays for the same time, or `Until a press`: a clock on your
  desk. The R36S and its relatives and the G350 cannot end a charge while they are
  on, so they turn off when the battery is full.
- **In a game**, there is no screensaver. **Turns Off After** is the time without
  a button, 30 seconds to 10 minutes, or `Never`. 20 seconds before the end a
  line counts down over the game; any button keeps the handheld on, and the game
  does not get that press. The game goes on where you were the next time, if its
  system has save states. Your own PICO-8 has none and shows no line: play since
  the cart last saved is lost. A port is never turned off, and neither is a game
  on the charger.

A press while the screen is dim or dark only lights it. The handheld stays on
while a job runs in the background, with the screen dark: a download from **MENU
> Downloads**, a System Update, PortMaster's install, the library updating, a
card being checked, files moving over File Transfer, an SSH session, or music
playing. In a game the downloads wait, so they do not keep it on there. A
recording of the screen or of a game keeps the handheld on, and the home screen
lit.

If you update from an older version, your times stay as they were, and the
handheld never turns off sooner than before.

### Screensaver

<div align="center">
<img src="../res/readme/screensaver-clock.png" width="420" alt="The clock screensaver at 21:40: big pixel digits over Maringá at night, its cathedral lit blue, and Zyper asleep on the grass">
<img src="../res/readme/screensaver.png" width="420" alt="Game Videos: Metal Gear Solid's video snap over the whole screen, the time at the top left, START's hint, Play, at the top right, its console, system and name at the foot, and Zyper looking over that box">
</div>

The screensaver comes on when nothing has been pressed on the home screen or a
shelf for the time you pick, 15 seconds to 10 minutes, a minute to start with.
**Any button** goes back to the shelf as it was, and does nothing else. The
volume and brightness buttons change their own setting and leave it be.

**MENU > Screensaver > Shows** picks what plays. A opens the list, with a
picture of each, and the tutorial asks for it too. Rest on one for two
seconds and it plays, large, before you pick it: A takes it, B goes back to
the list.

- **Clock** shows the date above the time, as on the lock screen.
  The landscape follows the time of day. The sun and the moon cross its sky, windows light up at
  dusk, and Zyper sleeps at night. South of the equator the place is Maringá,
  in Brazil, where Zyper is from; elsewhere it is a mountain valley. At night
  its cathedral changes color, as the real one does. Watch it
  for a while: every 45 seconds Zyper gets up to something, and what he does
  follows the hour, the place and the time of year. The place has seasons
  (snow in the valley's winter, Maringá's trees in flower in their own
  months) and weather of its own, which is not the weather outside your
  window. Some days and some minutes are not like the others: look at it on
  New Year's night, at Easter, at 12:34 or at 4:04. A few things are rare
  enough that you may never see them. And now and then, about once in four
  hours, a white Fusca drives in with a golden retriever on its roof: Shurastey,
  Zyper's friend, who travels. The two play, or lie down together for a while,
  and the car takes him on. On May 23 he stays the whole day. On a handheld
  whose date and time were never set, Game Videos play until they are; the
  list says so, and where to set them (**MENU > Date & Time**).
- **Game Videos**: the video snaps of random games over the whole screen, 15
  seconds each. Each one starts with the time, and the game's name and system in a box that
  Zyper looks over. After a moment they slide away and the video has the whole screen.
  **START** boots the game on screen, as A on its card would, at any time. A handheld whose clock was never set shows
  these in place of the clock.
- **Album**: your favorites, or every picture when you have none, one fading
  into the next. Each starts with its game, its day and the time, and then has
  the whole screen.

- It never starts in a game or over a menu, MP4 or File Transfer, while music
  plays, File Transfer is on or a long job (a fetch, an update, PortMaster's
  install) runs, or under 20% on battery.
- **It plays for as long as you pick**, at your own brightness: see [When
  nobody presses a button](#when-nobody-presses-a-button).
- **It is cheap:** muted, and drawn only when the picture changes. On battery
  it ends when the battery falls under 20%, or when the chip gets hot, and
  waits for a button.
- It plays the snaps on the card (`Roms/<console>/.media/<name>.mp4`) of the
  consoles whose Video Snaps are on. **With no snaps on the card it shows the
  games' covers**, each for 8 seconds; with no covers either, it does nothing.

### Date & Time

Date & Time has a row for each part of the clock and one for the time zone,
each changed with left and right and set the moment it changes, so the time
holds through a power-off. The zones are one or two cities per hour of offset,
west to east. **A** on the time zone row opens a list of every choice, Auto
first, with a tick on the one that is on: **A** picks one and **B** goes back
with nothing changed. Each time Wi-Fi connects it sets the clock, so with
Wi-Fi this screen is mainly for the zone. A Pixel 2 with no adapter cannot get the time
from a network: set it here once.

The time zone sets itself. Its row starts on **Auto**, the first choice,
left of Honolulu: each time the handheld gets internet, over Wi-Fi or a
phone's USB tethering, it asks [ipwho.is](https://ipwho.is), a free service,
where you are, by the handheld's internet address, and sets that time zone,
so a trip to another zone needs nothing from you. Picking a zone on the row
turns Auto off, and your zone stays; left back to Auto turns it on again. The
row says what Auto found, `Auto (Sao Paulo)`, and just `Auto` until its first
answer, while the zone you had stays. It asks once a connection and at most
every three hours, and with no answer it keeps the zone it has. It sets the
zone's own name, so daylight saving and half-hour zones follow on their own.
The clock is still set as above, by the network, each time Wi-Fi or the
phone's tethering connects. A card from before 1.0.5 is switched to Auto
once, at its first start of 1.0.5.

Games read the same zone: a game with a clock of its own, such as Pokemon's
day and night, keeps the time of the zone chosen here, and a new zone
reaches the next game started.

The shelf shows the time at its top left, and Wi-Fi and the battery at its
top right, with a Bluetooth headset on the Brick while one is connected, and a
headphone mark while headphones are in the jack. Wi-Fi's fan is crossed
while the radio is on and not connected, and gone when it is off. The battery
turns red at 10%, its fill blinks at 5%, and it shows a bolt while it charges.
The clock is not shown until it is set to 2026 or later, so a Pixel 2 that was
never set does not show a time that is not now. The same header is on every
MP4 screen - its shelf, an album's tracks, Now Playing and a video with its
controls - and over the menu of a paused game. While music plays, the song's
name stands in the header's middle, after a note; a name too long for its room
slides back and forth there, as a long game title does on the shelf, and one
that fits stays still.

Wi-Fi File Transfer and Scraper's fetch need a network, and go quiet without one rather than
disappearing - a row that vanishes teaches nobody why. Achievements stays reachable
either way, because signing in is the thing you go there to do, and Bluetooth
and Play Time need no network at all.

### Wi-Fi File Transfer with no network

On the Pixel 2 or the R36S with a Wi-Fi adapter in, or on the Brick, with no network
joined - Wi-Fi off, or on with nothing in range - Wi-Fi File Transfer makes
the handheld its own Wi-Fi network for as long as the screen is open. The
row says `Hotspot`.

1. Open **Wi-Fi File Transfer**. The screen shows a QR code, the network's name
   (`ZyperOS-` and four characters of the radio's address), its password and
   the PIN. **B** closes it.
2. Point the phone's camera at the code and join the network it offers. A
   laptop joins by the name and the password instead.
3. The phone opens the transfer page by itself, in its sign-in sheet, at
   `10.42.1.1`. Type the PIN.

The password and the PIN are new every time the screen opens. Close the
screen and the network goes, and Wi-Fi comes back as it was: on and joining
your saved networks if it was on, off if it was off.

The sign-in sheet is a small browser and cannot do everything. On an iPhone
it uploads but cannot save a download; on Android it downloads but cannot
pick a file to upload. The page says so at the top, and how to open it in the
real browser instead: on an iPhone, tap **Cancel**, then **Use Without
Internet**, and open `10.42.1.1` in Safari; on Android, tap the menu, then **Use
this network as is**, and open `10.42.1.1` in Chrome. The phone has no
internet on this network; it comes back when the phone leaves it.

On the Brick the network is its own Wi-Fi chip's (the XR829), with nothing
to plug in. Opening the screen takes a few seconds more than on the Pixel
2, as the chip starts again without the Wi-Fi's own program; it starts again
once more as the screen closes.

On the Pixel 2 the adapter needs a driver that can be an access point. The TL-WN725N v2/v3
(RTL8188EUS) can, with Realtek's own driver, which plastron gives it. USB
adapters on the kernel's rtw88 (the AC1200 8822BU, such as Edimax
EW-7822ULC / `7392:b822`, and the AC600 8821CU) use the same hostapd path,
and so do the kernel's other drivers (rtw88's other chips, rtw89, MediaTek's mt76, Ralink's rt2x00, Atheros's and the rest);
try Wi-Fi File Transfer with no network joined. An adapter that cannot shows **Could not start the hotspot.**

On a network, that driver's power saving is off: with it on, this chip is
known to drop off some routers over and over. Each join and each drop, with
the reason the network or the adapter gave, goes in
`.userdata/pixel2/logs/wifi.log`, which File Transfer's **Download logs**
packs with the other logs. While joined, the signal goes there too: its
strength, speed and channel every minute and when it changes a lot, and at
each drop the last one seen, so a log says whether the adapter was on a weak
signal when it lost the network. Each line also counts the packets sent,
received and failed since the one before: packets sent and none received, on a
good signal, is an adapter that stopped working while it stayed on the network.

A drop in the middle of joining used to count as a wrong password: the
network then stayed off for 10 seconds, and longer each time it happened
again. A network that already joined with its password now tries again at
once instead, one time for each join, so a password that really changed
still waits as before.

A password hides as you type it, as on a phone: each letter shows for a
second or until the next one, then it is a dot. **SELECT** shows all of it,
to check it before **START**, and hides it again. The same goes for the
RetroAchievements, ScreenScraper and SteamGridDB sign-ins and Private
Network's token.

On the Play Time screen, **left and right** change the window - all time, this
year, this month, this week, today - and **Y** switches between one row per
game and one per system. The row under the cursor gets its own line at the
bottom: how many times it has been launched, its longest single session, when
it was last played, and how many of those sessions ended in a flat battery or
a crash rather than a quit. That last number only appears when it is not zero.

On the Wi-Fi screen, **Y** rescans and **X** opens Details on a saved network:
**Connect** (not on the one you are on) and **Forget**, which asks first. Forgetting the one you are connected through is
allowed - refusing would leave a row that is visibly saved and visibly
un-forgettable, which is worse to explain than the consequence.

### The system menu

The system menu opens on a shelf of games and applies to that system alone:

| | |
|---|---|
| **Games** | how many the shelf found |
| **Core** | which core runs them; left/right/A choose on a shelf that has more than one (the Game Boy's and the Game Boy Color's, mGBA or Gambatte; the SNES's, snes9x2010, snes9x_beehive or snes9x; the Genesis's, genesis_plus_gx, genesis_plus_gx_beehive or picodrive; the Sega CD's, picodrive or genesis_plus_gx_beehive; the TurboGrafx-16's, mednafen_pce_fast, mednafen_supergrafx or mednafen_supergrafx_beehive; the Saturn's, yabasanshiro or yabasanshiro_beehive; the Game Boy Advance's, mGBA or gpSP; the Nintendo 64's; the Dreamcast's). The next game started runs on it. A game left on the other core starts fresh and says so: a resume point is one core's own. Its battery save is the same file for both, and so is the clock of a cartridge that has one (Pokémon Gold, Silver and Crystal), a `.rtc` file beside the save: the game's time goes on after a change of core. A game's details (X) say which core it starts on while its shelf has more than one |
| **Game Language** | the Nintendo DS shelf's: left/right/A go round `Auto`, English, Español, Français, Deutsch, Italiano, 日本語 and 简体中文, saved the moment it changes. `Auto` is the language of MENU > Language where the DS has it and English where it does not, and the row says which. The next game started speaks it, whatever the language of the `firmware.bin` in `Bios/`. A game whose resume point was left in another language starts fresh in this one, with a note that says so, its battery save kept; a save state you load keeps its own language until Reset |
| **Super Game Boy** | the Game Boy and Game Boy Color shelves', under Core, on mGBA: `Off` to start with, as before, or `Its Games`, where a game made for the Super Game Boy starts as one, in its own colors and border (no BIOS needed; other games start as before). For this system alone, saved the moment it changes, for the next game started. With its border the picture is 256x224: 2x on the Pixel 2, 3x on the Brick at Sharp Pixels |
| **Timing** | the Game Boy, Game Boy Color, Game Boy Advance, Nintendo DS and Genesis shelves', under Core (and under Game Language on the DS's): `Smooth` to start with, or `Exact`, for this system alone; left/right/A flip it, saved the moment it changes, for the next game started. The screen refreshes 60.08 times a second and these consoles make 59.7 to 59.9 frames. `Smooth` shows one game frame each refresh, so motion is even, and the game runs up to 0.6% faster than the console: a GBA game 3.5 seconds fast in 10 minutes. `Exact` keeps the console's own speed, for timers and rhythm games, and about every 3 seconds one frame stays on the screen for two refreshes |
| **Reset Core Settings** | under Core (and Timing): puts the options of the core in the Core row back to their defaults for every game of the system, after it asks, as the in-game [Core Settings](#core-settings) row does. No game needs to start, so it is the way back when a game no longer starts after a change there. Dimmed while that core's options are all at their defaults. On a shelf of two cores, only the Core row's core's options go |
| **Sort By** | left/right; `Name`, `Play Time`, `Last Played` or `Recently Added` |
| **Favorites First** | right under Sort By: `Off` to start with, or `On`, where the shelf's favorites come first and its other games after them, each part in the Sort By order. Left, right or A turn it over. For this shelf alone; folders of games stay first |
| **View** | left/right, or A for the list; `Covers`, the row of covers, `Grid`, two rows of covers in cells shaped like the shelf's own art, `List`, the games as a list of names with the focused one's cover, or its video snap, beside it at full height, or `Video`, the focused game's video snap on the whole screen with the covers in a band at the foot; after 2 seconds with no press while a snap plays, the band and the game's name go away so the video has the whole screen, and any button brings them back. START on the shelf steps it too, without the menu |
| **Display** | how the picture fills the screen: Full Screen, Original Shape, Square Pixels, Sharp Pixels, Sharp Pixels, Tall, Sharp Pixels, Zoomed, Fill, Edges Cut or Actual Size; left/right cycles it, and A opens the list, with a small picture of your game in the mode under the cursor and a line that says what it does; saved the moment it changes. `Square Pixels` (1.1.0) draws every pixel of the game square, whatever shape its core asks for, as tall as the screen (as wide, for a wide game such as the GBA's): an NES or SNES game at 8:7, a Game Gear game at 10:9, a PC Engine game at 16:15, as RetroArch's 1:1 PAR does with integer scaling off. `Sharp Pixels` draws them square too, at a whole number of times their size, so it can leave a border all round |
| **Border** | under Display, while the display mode leaves room around the system's games, and always on the Game Boys (the Game Boys and other handhelds, a Sharp Pixels picture smaller than the screen): `Off` to start with, black as before; `Blur`, the game's own picture blurred and darker around it; on the Game Boy, Game Boy Color and Game Boy Advance, in any display mode, `Handheld`, a drawing of the handheld's own face around the game at its full size, cut at the screen's edge, and `Handheld, Whole`, the game smaller so the whole screen glass and some of the body show (not for the Advance on the Pixel 2, where the game would be tiny); choosing either turns the system's Display to Sharp Pixels, the size the frames are drawn for; or `Your Own`, the first PNG in `Borders/<the system's folder>/` on the card (or in NextUI's `Overlays/<tag>/`), shown only when there is one; **Borders** on the [File Transfer page](#the-file-transfer-page) puts one there and shows how it sits. For this system alone; the same row is in a game's Display tab, where it changes the game's at once |
| **Handheld Color** | under Border while it is a Game Boy Color frame: the handheld's color, `Yellow`, `Red`, `Purple`, `Green`, `Teal` or `Clear Purple` |
| **Shader** | `Off`, `Sharp-Shimmerless`, `CRT`, `CRT Curved`, `Scanlines` or `LCD Grid`, and on the Game Boy, Game Boy Color and Game Boy Advance `LCD No Backlight` too. The original Game Boy also offers `Game Boy DMG`. Each system keeps its own choice: left, right or A steps it, saved the moment it changes. The next game started plays with it |
| **Strength** | right under Shader while it is `CRT`, `CRT Curved`, `Scanlines`, `LCD Grid`, `LCD No Backlight` or `Game Boy DMG`: `10%` to `100%`, for this system alone. Left and right step it 10% at a time and stop at the ends |
| **Downloads** | MENU > Downloads for this system alone (below): what it is missing, and **Download** gets it |
| **Rescan Folder** | read the card again, for ROMs that arrived since boot |

On Favorites and Recents the menu is only Games, Random Game, Sort By and View; Recents has
**Card Picture** too: `Cover`, as it starts, or `Last Screen`, each card the screen where you left
the game (the picture saved with its resume point) with its cover small in the corner. A game with
no resume point shows its cover. A opens the two as a list with a picture of each. On Collections it
is the collection's own (see [Collections](#collections)). The rest is about one
console, and a game there takes its console's Display wherever it was
started from.

### Free games

From 1.1.3, a new card comes with a few free games, each on its console's shelf, so there is something to play at the first start.
The home of a new card starts on the SNES once, right after the tutorial, where ZyperOS's own game, Fetch, is; after that it starts where you left it.
Each was made by its author and is shared under an open license; a game's Details says who made it, and A on its **License** row shows the license and where the source is. The whole texts are on the card, in `Licenses/Free Games/`.

While they are the only games on the card, the home's last card is **Add your games**: A shows the two ways to add your own, from a computer or a phone.
The same page comes once after the first free game you play.
The card goes when your first game arrives.

They are plain files in `Roms/`, so Delete Game takes one off, and **MENU > System > Storage > Free Games** deletes them all together, with their saves. Your own games stay, even one with the same name.
Deleted, they do not come back. A System Update adds none, and a card that already runs ZyperOS never gets them.

### Collections

A collection is a list of games of your own, from any system: couch games, RPGs to finish, the
kids' games. Press X on a game and choose **Add to Collection**: a tick shows each collection the
game is in, A puts it in or takes it out, and **New Collection** names a new one on the keyboard,
with the game as its first. The row's value says how many collections the game is in.

Once a collection has a game, the home has a **Collections** group after Recents and before All Games.
Its shelf shows each collection as a folder with its count; A opens it, and B goes back. Inside,
games of every system mix, each with its system under its name, and each starts on its own
system's core. MENU on the shelf, headed by the collection's name:

| Row | What it does |
|---|---|
| **Games** | in a collection: how many games it has |
| **Random Game** | in a collection: one of its games, picked and started |
| **Sort By** | `Added` (the order the games went in, to start with), `Name`, `Last Played` or `System` (the home's order of the systems). One order for every collection |
| **View** | `Covers`, `Grid` or `List`, as on any shelf |
| **Rename** | a new name for the collection, on the keyboard |
| **Remove from Collection** | in a collection: the game under the cursor out of it. The game stays on the card |
| **Delete Collection** | asks first, the cursor on **Cancel**. The list goes; its games stay on the card |

MENU > Home Systems can hide the group. A game you rename or delete on the handheld follows into
every list.

On the card, each collection is a text file, `Collections/<name>.txt`, one game a line, as its
path from the card's root: `/Roms/SNES/Chrono Trigger (USA).sfc`. This is the format MinUI and
NextUI use, so a list from another handheld, or one you write by hand, shows up after a rescan.
A line for a game that is not on the card stays in the file and comes back with the game. Lines
starting with `#` are notes. ZyperOS reads up to 36 collections.

### All Games

**All Games** is one shelf with every game on the card, from every system, in one list. It is off
until you turn it on: **MENU > Display > Home Systems**, then **All Games**. It sits on the home
after Collections and before the first system.

It has the games of the systems you turned off the home too, and a second card's games with the
rest. It opens as a list, A to Z by name; START turns it into covers, a grid or the video view, as
on any shelf. Each game shows its system: its short name (GBA, SNES, PS1) on its cover, and at
the end of its row in the list. A game that is on two systems is there twice, each with its
system.

To get across a big library, Left and Right in the list (Up and Down on the covers) jump a letter,
and the letter shows big as it lands, as on every shelf. Held, Up and Down go faster the longer you
hold them, and the letter you are running through shows too. **MENU > Search Games** on the shelf finds a game by a few letters of its name, and A puts
the cursor on it. MENU on the shelf also has **Random Game**, **Sort By** (Name, Play Time, Last
Played, Recently Added or System), **Favorites First** and **View**. In the System order, the jump
goes a system at a time.

### Album

When the card has a picture, Home shows **Album** after **MP4** and before **Ports**.
Album keeps this position even when the media library is empty.
It holds every screenshot you take (MENU+L1, under
Hotkeys above), every recording of a game, every clip you save from a rewind, and every picture you put in the card's **`Pictures`**
folder, PNG or JPEG, in folders of your own if you like. **A** opens it.

- **Library** is every picture, the newest first, under a heading for each
  day: Today, Yesterday, the weekday, then the date, then the month and the
  year for older ones.
- **Albums** (L1 and R1 change the tab) sorts them: **Favorites**,
  **Pictures** (your own), **Videos** (your recordings and clips, once you have one),
  one album for each game, and **Recently Deleted**. A opens an album and B
  goes back.

On a picture, **A** opens it on the whole screen and **X** opens **Details**,
where you make it a favorite, delete it and the rest (below). MENU > Home
Systems can hide Album.

**L2** zooms out and **R2** zooms in. Zoomed in, three large pictures fill a
row and every day has its heading. Zoomed out, the pictures are grouped by
month, then by year. Album remembers the zoom.

**Y** sorts the Library: `Newest First`, `Oldest First`, `Game Name`, `System` or
`Largest First`.

**Select Several**, in MENU, is for many pictures at once. **A** picks one,
**START** picks all, and **X** has what you can do with them: add them to your favorites,
delete them, bring them back from Recently Deleted, or save your Immich photos to
the handheld. **B** leaves it.

**START** with a picture open plays a slideshow from there, with music from your card.
A song that already plays goes on. With none, your favorite songs play.

| Button | What it does |
|---|---|
| **A** | pauses the pictures and the music, and plays on |
| **Left** and **Right** | the picture before and the next one |
| **L1** and **R1** | the song before and the next one |
| **X** | **Music** (your favorites, all songs, a playlist, an album or `Off`), **Each Picture** (3, 6 or 10 seconds), **Order** and **Song Names** |
| **B** | ends it |

MP4 keeps its own place: after the slideshow, its song is where it was.

**MENU** in Album also has **Play Slideshow**, **Sort By**, **Zoom**, **Controls**
(every button of Album), and **Shortcuts**: which button zooms, and which
changes the tab or the day. Press A on one, then the button you
want for it: L1, R1, L2, R2 or START. If another shortcut has that
button, Album asks to swap them. **Reset Shortcuts** puts them all back.

With a picture open, Left and Right step through them, and L1 and R1 go to
the day before and the day after. **A** hides the name and the strip of
pictures so nothing covers the picture. They stay hidden while you step
through the others, until you press A again.
**R2** zooms in, up to four times, and the d-pad then moves the picture;
**L2** zooms out, and B shows the whole picture again. B goes back.
A recording has a play mark: there **A** plays it over the whole screen, as
MP4 plays a video. The buttons are a clip's (below), but **Left** and
**Right** go ten seconds back or ahead a tap, further the longer you hold
them, and one picture while it is paused. The controls go away while it
plays, and any button brings them back. Music that was playing in MP4 waits,
and goes on when you leave the recording. A recording does not zoom.

A **clip** has a play mark too. It is the last 30 seconds of a game, saved
with X while you hold Rewind (Rewind, below). It is not a video: the game
itself plays it, so it is sharp and small. **A** plays it, and then:

| Button | What it does |
|---|---|
| **A** | pauses, and plays on |
| **L2** and **R2**, held | rewind and fast forward, with sound |
| **Left** and **Right** | a tap goes 5 seconds back or ahead, or one picture while it is paused. Held, they run through the whole clip in about 2 seconds, with no sound |
| **Y** | slow motion |
| **L1** and **R1** | the clip before and the clip after |
| **X** | the clip's menu |
| **B** | back to Album |

The menu has **Play from Here**, which lets you play the game from that
moment. It is a practice run: nothing you do there is saved. MENU there has
**Continue** and **Back to Clip**. The menu also has **Loop** (`Off`, `Whole
Clip` or `Section`); **Save This Frame**, a screenshot of it; **Trim**, which
saves a part as a new clip; **Name**; and **Export as Video**, which makes an
MP4 to share and keeps the clip. Your save, your resume point and your play
time are never touched. A clip needs its game on the card, and the emulator it
was made with: after an update that changes that emulator, Album says so and
the clip shows only its picture. Clips do not go to [Immich](#immich); export
one as a video for that.

**X** opens **Details**, here and on the page:

| Row | What it does |
|---|---|
| **Play Game** | starts the game the screenshot or the recording is of. Not for a system you turned off in Home Systems |
| **Use as Cover** | makes the screenshot the game's cover (not for a recording). The cover you had is kept as **Before**. **Change Cover** in a game's own details has that game's screenshots, and the way back ([a game's details](#where-covers-names-and-videos-come-from)) |
| **Add to Favorites** | or **Remove from Favorites** |
| **Delete** | moves it to Recently Deleted |

**Delete does not ask** (only on a card with no room left, where the picture
would go for good), because nothing is lost: the picture goes to
**Recently Deleted** and stays there 30 days, each one showing the days it
has left. There, **X** has **Restore**, which puts it back where it was, and
**Delete Forever**, which takes it off the card after asking. After 30 days a
picture goes by itself. The game always stays. Album stays on the home
while Recently Deleted holds a picture, even with no other left.

A photo over 25 megapixels is too large for the handheld's memory: Album
lists it and says it cannot be shown. A phone's usual 12 or 24 megapixels
are fine.

The screenshots and the recordings stay on the card in `Screenshots/<system>/`. To copy them to
a computer or a phone, open [File Transfer](#the-file-transfer-page) and
its **Album**: tap the pictures you want, then **Download**. To put pictures
in `Pictures`, use [Flash Drive](#plugging-into-a-computer) (the whole
ZYPEROS drive) or put the card in a card reader. A screenshot of a game you
renamed or deleted stays. OpenBOR's own screenshots, which it takes with
SELECT into `Saves/openbor/ScreenShots`, are in Album too, under OpenBOR.

### Immich

[Immich](https://immich.app) is a free photo server that runs on a computer of
your own: your phone's photos go to it and stay with you. If you have
one, ZyperOS can back your screenshots and recordings up to it, and show its
photos in Album. It is on every handheld, and needs Wi-Fi. It is off until you
connect it, and nothing is sent before that.

What you need:

- Immich 2.0.0 or newer, installed on your own computer or home server. Immich
  is not a part of ZyperOS; its own page says how to install it.
- Your account on it: an email and a password. An account that signs in only
  through another service cannot sign in here.
- The computer on, and the handheld on the same Wi-Fi, or an address that works
  from outside.

With none of it, leave this off: your screenshots stay on the card, and
Album works the same.

To connect:

1. **MENU > Connections > Immich**, then **A** Connect. The handheld looks for
   your server on your home network. Choose it, or **Another Address** to type
   one, such as `photos.example.com`.
2. Type your email and password. You do this once: the handheld makes a key
   of its own and forgets the password. A server on your home network is
   usually an `http://` address, which is not secure: sign in on
   your home Wi-Fi, and ZyperOS then uses that server only there. A server on
   the Internet, such as `photos.example.com`, is always asked by `https://`;
   ZyperOS does not take an `http://` address there, since others could read
   your password on the way. A server on your
   [private network](#private-network) works from anywhere at its `http://`
   address there (`100.64.` to `100.127.`), while **Private Network** is on.
   The search asks your computers there too, and gives each one time to answer.
   When none answers, the page shows those computers: choose the one that has
   your server, and type its port if it is another than 2283.
   To type it, use the computer's name or its number as **MENU > Connections >
   Private Network** shows them, such as `nas`, `nas.nord` or
   `nas.tail1234.ts.net`. ZyperOS keeps the name, so it still finds the
   computer when its number changes.
3. Choose **What to Show Here**: **All Photos**, **Some Albums**, or **None**
   (back up only). Choose Some Albums or None on a handheld that others play.
4. Choose **Back Up** or **Not Now**. Back Up says how many screenshots and
   recordings go at once. With Not Now nothing is sent, until you turn on
   **Back Up Screenshots** on the same page of the menu.

With the backup on, screenshots and recordings go up by themselves: after each game,
when you open Album, and when Wi-Fi comes back. They are in your timeline
and in an album named **ZyperOS**, with the game's name. A small cloud on a
picture means that it still waits. The `Pictures` folder is never sent, nor is
your cover art: "Screenshots backed up" is about screenshots and recordings
only. Nothing is sent while you play, while the screen is recorded, while
somebody watches your Share Screen, or under 10% of battery with no charger.

**Album** has a third tab, **Immich**, with your photos and albums. The
pictures you have seen stay on the handheld (200 MB at most, and less when
the card is almost full: 200 MB stay free for your own files), so they show
with no Wi-Fi too. **X** on a photo has **Save to Handheld**, which puts a
copy in `Pictures`. **A** on a video plays it with its sound, straight from
your server: nothing of it is put on the card, so it needs the network. A
server that keeps smaller copies of large videos sends those. The handheld cannot
delete or change anything in Immich. It does look: **Status** and a picture's
Details say what Immich has, and when that was last checked if there is no
connection now. A screenshot that you deleted in Immich is not sent again by
itself: **Status** says so, and **A** on it asks. A recording of the screen never shows
this tab, its photos or the sign-in.

The same row in MENU then has the settings: turn the backup off, **Back Up
Now**, choose again what shows (**Photos Here**), or **Disconnect**, which
leaves every picture on the card and in Immich.

The key is on the card, and it can see your photos: choose **Disconnect**, with
Wi-Fi on, before you give the card or the handheld away or sell it. If one is
lost, or gone already, remove its key in Immich (Account Settings > API Keys,
"ZyperOS" and the handheld's name). A sign-in that ends in the middle takes its
key back: at once, or, with the server out of reach just then, the next time
the handheld is on that network. A key that is still there can be removed in
the same place, and signing in again removes it too.

An `http://` server that is not on your private network is asked for nothing on
any other Wi-Fi, by itself or with Back Up Now: **Status** says how many files wait for home Wi-Fi, and
Album shows the photos you have seen. They go when you are home again. If home
changes, sign in again there. An `https://` server works from anywhere.

A card with another account's backup is not sent by itself: **Status** says
`Card of another Immich`, and **A** on it asks. It is the same with a card the
handheld has not backed up before and that has pictures on it: `New card, not
backed up`.

Display is per-system, because a Game Boy and a Genesis do not want the
same answer. Set here it applies from the next launch; the same row in the
in-game menu changes the running game as you press it, which is the one to use
when you want to see the difference rather than guess at it. Either way it is
written the moment it changes - there is no confirm step to hang the save off.

Sort By is per-system for the same reason. Alphabetical is the only sane way
to find a title you can name, and no help at all when you are coming back to
the two or three you are actually playing, which on a large shelf are
scattered through the alphabet. Play Time and Last Played read the same
session rows the Play Time screen does; Recently Added is the ROM's timestamp
on the card. Whichever order you pick, games it knows nothing about sort to
the bottom rather than into the middle, and two games it cannot tell apart
fall back to name - a shelf that reshuffles itself when nothing has changed
reads as broken even when the top of it is right.

View is per-system too: a shelf with good covers reads well as a row, a
shelf where you want more covers at once as the grid, and an Arcade shelf
or a library of hundreds of games better as a list. The grid takes its
cells' shape from the shelf's art: tall boxes, square thumbnails or wide
screenshots each fill their cells, and art of another shape sits whole over
its own colors. START on a shelf steps it at a press, the same setting as
the menu's row, and the foot says where it goes: `Grid` under the covers,
`List` under the grid, `Covers` under the list.

**Folders of games.** A folder inside a system's folder on the card is a
folder on its shelf, as deep as you like (`Roms/Game Boy Advance/Rom Hacks/Translations/Mother 3.gba`
shows as the folder Rom Hacks, with Translations in it): the folders come first, A to Z,
each a pixel-art folder in the system's color (or one color for every
folder: **Folder Color** in MENU > Display > Theme) with how many games it
holds, then the games loose in
it, in the shelf's Sort By order. A opens a folder and B goes back up one,
onto the folder you left. A folder is one game when it holds that game's
set: an `.m3u`, a PSP game's `EBOOT.PBP`, two or more discs of the one game,
or a `.cue` (or `.gdi`) with its tracks; or when its one disc image is named
as the folder is (`God of War/God of War (USA).iso`). An `.m3u` loose beside
its discs is one game too: the discs it lists are not on the shelf, in the
Grid, in Search Games or in Random Game, and the `.m3u` starts the game. A ScummVM game's folder is one game too. Any other folder
is a folder of games, also with one game in it, so `PSP/Favorites/Ridge Racer (USA).iso`
shows as the folder Favorites with Ridge Racer in it. Saves and save states go by the game's file name,
as they always have, so two copies of one game in two folders share them. In the list (MENU > View >
List) the focused game's video snap plays where its cover is. The Ports shelf never looks into its folders: they are the ports'
own. Favorites, Search Games, Random Game, Storage, Delete Game and Play
Time all find the games in folders, and after a game the shelf comes back
in the folder it was in.

Rescan Folder is what makes a ROM that arrived after boot appear without a
restart. Wi-Fi File Transfer already does it for you on the way out of the transfer
screen; this is the same thing by hand, for a card written some other way.

### Shaders

How a game's picture is drawn onto the screen at its last step.
`Off` draws each of the game's pixels as the nearest screen pixels, so at a
size that is not a whole number of times the game's (a 256-wide NES picture
stretched to 640 is 2.5 times) some of its pixels are two screen pixels wide
and some three, and a scrolling picture shimmers as they swap.
`Sharp-Shimmerless`, zadpos's shader, keeps every pixel the same size: a
screen pixel inside one of the game's pixels is that pixel exactly, and only
one that falls across two of them mixes the two, by how much of it each
covers. The picture stays as sharp as it can at that size and a scroll stays
steady. At a whole number of times (Sharp Pixels, Actual Size) the two are the
same. Square Pixels is seldom a whole number of times (a 224-line NES picture on
the Brick's 768 lines is about 3.4 times), so it looks its best with
Sharp-Shimmerless.

The other four draw an old screen. `CRT` is Timothy Lottes's CRT shader: a
dark line between the picture's lines, and one of each three columns of the
screen dimmed in red, green or blue, as the stripes of a TV tube, with the
light they take given back. `CRT Curved` is the same with the glass curved
and the corners round, and the picture's edges go into the curve.
`Scanlines` is Sharp-Shimmerless with a dark band under each of the game's
lines, and nothing more; `LCD Grid` has the band around each of its pixels,
as on a Game Boy's screen. The CRT's lines are most even where the
picture's height is a whole number of times the game's: Sharp Pixels, Tall draws
a 224-line SNES game at twice its height. These four end on the
handheld's GPU, on the Pixel 2, the Brick and the R36S alike.

`LCD No Backlight` is for the Game Boy, the Game Boy Color and the Game Boy
Advance alone, and only their Shader rows offer it. Their screens had no
light behind them: a light pixel let the light through to the screen's
dull grey backing, so a white background looked like the screen itself,
not a glowing white, and many games were drawn for that. This is LCD Grid
with each pixel faded toward that backing by how light it is: white
becomes the backing, black stays black, and the colors between move a
little. A dark pixel also casts a faint shadow down and to the right on
the backing, which shows next to light pixels. On the Pixel 2, as the
other four. An idea from mattakins's Pixel Transparency for RetroArch;
ZyperOS draws it with its own shader.

`Game Boy DMG` gives original Game Boy games dark ink, a green background,
a fine grid and a soft shadow. Lower **Strength** to bring back more of
the game's original colors. This choice only affects the Game Boy system.

The in-game menu's **Shader** row, in its Display tab right under Display, changes it for
the game's system, from the next frame after Continue (the paused picture
behind the menu stays as it was); the system menu's row does the same from
the shelf. A system that never had its own plays with what **MENU >
Display > Shader** set for every system before 1.0.6, so your games look as
they did.

**MENU > Display > Shader**, opened from the home, is for ZyperOS's own
screens: the home, the shelves, the menus and every screen while no game is
on. It offers `Off` and the four old screens. The screen keeps its own
sharp pixels, words and all, and the old screen's lines, grille or grid go
over it, as a white picture through that shader would show them; `CRT
Curved` curves the whole screen too. While a game is on, its own shader is
the one you see, its in-game menu included, and a video in the player plays
as it is. It is `Off` to start with, and with `Off` the screen is drawn
exactly as before. On the Pixel 2, the Brick and the R36S alike.

Under each Shader row, while the shader is one of the old screens, a
**Strength** row says how strongly it is drawn: `100%` is the shader as it
is, and each step of 10% down makes the dark lines and grid lighter, down to
`10%`, a faint hint of them. On the CRT it softens the scanlines and the
stripes together; a curved CRT keeps its curve. On `LCD No Backlight` the
backing, its shadows and the grid fade together. Like Shader, it is kept per
system, and **MENU > Display > Strength** is ZyperOS's own screens'. It is
`100%` to start with, the shaders as they were before the row.

Here are the six looks on the Pixel 2's 640x480 screen, a part of the picture at twice its size:

<div align="center">

<img src="../res/readme/shaders.png" width="720" alt="Balloon Fight's balloon fighters six ways: Off, Sharp-Shimmerless, CRT, CRT Curved, Scanlines and LCD Grid">

</div>

Sharp-Shimmerless is zadpos's, and so are the scanlines and the grid; the CRT is Timothy Lottes's. Each is in the public domain ([Credits](../README.md#credits)).

### In a game

**In a game, X and Y are turbo A and turbo B** - hold one down and it presses
the button repeatedly for you instead of you mashing it. It applies to a whole
system rather than to one game.

Ten systems have it: **NES, SG-1000, Master System, TurboGrafx-16, Game Boy,
Game Boy Color, Game Boy Advance, Game Gear, Neo Geo Pocket and Neo Geo Pocket
Color**. Those consoles had two face buttons,
so X and Y are spare and turbo can have them. Genesis and SNES are left out
because their pads use X and Y for real buttons.

Diatom does the pulsing, not the emulator core, which is why it works the same
on all ten rather than only on the one core that happens to implement turbo.

**On Game Boy Advance, L2 rewinds and R2 is fast forward**, as on the other
systems that leave them free. Turn off **L2 and R2 Alone** in **Controls** >
**Rewind and Speed** and on mGBA they are turbo L and turbo R again, the
emulator's own turbo; on gpSP, which has none, they do nothing.

**Rewind, fast forward and slow motion** work as a video recorder's do.

- **Rewind:** hold SELECT+L2 and the game goes back; let go and you play on
  from there. While you hold it, R2 goes forward again as far as you came,
  and Y puts you back where you started. Going back past a save that you made
  in the game undoes that save too, on the card as well: save again after it.
- **Fast forward:** hold SELECT+R2, and it gets faster while you hold it. Tap
  it and the game stays fast; each tap goes to the next speed, `2x`, `3x`,
  `Max` and then back to normal. It starts at **Fast Forward Speed**.
- **Slow motion:** tap SELECT+L2, and again to end it. While the game is fast
  or slow, a tap of SELECT+L2 is always back to normal speed.
- **L2 and R2 alone:** hold L2 or R2 without SELECT for the same rewind and
  fast forward. This is on from the start where games can spare them, and off
  where they need them, such as PlayStation, WonderSwan and Atari 2600; **L2 and
  R2 Alone** turns it on or off for a game, a system or every game. Turned on
  where games need them, it takes the two from the game, and the Controls tab
  says which button the game has lost. On these systems it takes the place of
  something from the start, and Off gives that back: Turbo L and R on Game Boy
  Advance, the six-button switch on TurboGrafx-16, and keypad 3 and 1 on Atari
  5200 (L1 still shows the whole keypad).
- **While you hold Rewind:** Left and Right step one picture at a time, Up and
  Down jump to a save or a mark, A sets a mark, and B goes back to it and
  times each try. A mark lasts as long as the
  tape does (**Rewind Length**). B keeps the game as it was first, for **Undo
  Load** in the menu, and does not go back past a save the game made since.
  There are no marks where the emulator keeps the save to itself, as ZyperOS
  cannot see it there: Neo Geo Pocket, Atari Lynx, Pokémon Mini, arcade, MAME,
  Neo Geo, MSX2, 3DO and PICO-8.
- **Save a clip:** press X while you hold Rewind. X and **Save a Clip** are at
  the foot of the picture for as long as you hold it, in every game that
  clips work for. It saves the last 30
  seconds of play, wherever on the tape you are, and
  [Album](#album) plays it. Clips work for NES, SNES, Game Boy, Game Boy
  Color, Game Boy Advance, Genesis, Sega CD, 32X, Master System, Game
  Gear, SG-1000, TurboGrafx-16, Neo Geo Pocket, WonderSwan, Atari 2600,
  5200, 7800 and Lynx, ColecoVision, Virtual Boy, Pokémon Mini,
  PlayStation, 3DO, MSX2, Arcade, MAME, Neo Geo and PICO-8 games. They
  are not ready yet for Doom, Vectrex, Nintendo DS, Neo Geo CD and J2ME
  games, nor for emulators you added yourself: X says NO CLIP / IN THIS
  GAME there.
- **After a Load or a Reset:** rewind to before it, and it is undone.

**Rewind and Speed > Button Guide** lists all of these with your own buttons.

**MENU > System > Rewind and Speed** has the settings for every game, and the
Controls tab's **Rewind and Speed** row in a game has them for This Game, the
system or Every Game:

| | |
|---|---|
| **Rewind** | `Auto`, `On` or `Off`. Auto is on for the systems your handheld runs with time to spare (NES, SNES, Genesis, Game Boy, Game Boy Advance and others like them) and off for the heavier ones (PlayStation, Nintendo DS, arcade games), whose games may stutter with it on. Nintendo 64, Dreamcast, NAOMI, Atomiswave, Saturn and PSP games cannot rewind; slow motion and fast forward work there |
| **Rewind Length** | how far back a game can go: `10`, `30` or `60 Seconds` |
| **Fast Forward Speed** | `1.5x`, `2x`, `3x` or `Max`. Max has no top: the game runs as fast as the handheld can, and On-Screen Stats says the speed it reached |
| **Slow Motion Speed** | `3/4x`, `1/2x` or `1/4x` |
| **Sound** | `Follow Speed`, the game's sound faster, slower or backward with the picture, or `Off`, silence at every speed but the normal one |
| **VHS Effect** | the lines, the jumps and the words of a video tape while a game rewinds, and its words at the other speeds |
| **L2 and R2 Alone** | whether L2 and R2 work without SELECT: `Auto`, `On` or `Off`. Auto is on where games can spare them, and for a system or a game it says which: `Auto · On` or `Auto · Off`. With On, the game does not get those two buttons. A button you gave another job in the Controls tab keeps it, and one you set to None is free. `Not Available` on Nintendo DS, whose L2 and R2 are the screens and the stylus, and where a game runs without Diatom, such as OpenBOR |
| **Last Time On...** | your last 10 seconds, played before a game goes on from its save: `Off`, `After a Day` away or `Always`. Any button skips it; with nobody there, the game waits in its menu after half a minute. It needs Rewind Saves |
| **Rewind Saves** | `Auto`, `On` or `Off`: the last 10 seconds are kept beside each save state, so you can rewind as soon as you go on. Auto is on where Rewind's Auto is. Up to 0.3 MB a save there, about 2 MB on the heavier systems |

Achievements go back with the game: the progress toward one is what it was at
that moment, and one already won stays won.
**Faster** and **Slower** (under Hotkeys above) step the speed through 1.5x,
2x, 3x and Max and back, once you give them buttons. Game recordings keep fast
and slow sections silent. Some cores stop sending sound at fast
speeds. Music in MP4 keeps its own speed. The picture moves in steps because the
handheld draws every other frame to give the game more time. Each game starts
at normal speed, and the speed stays where you left it through the in-game
menu.

The speed is as fast as the game can go, up to the step. NES games reach it,
and Genesis comes close. A heavy SNES or Game Boy Advance game tops out at
about 2.5x, so there 3x means as fast as that game can go.

**Quick save and quick load** are SELECT+R1 and SELECT+L1 in a game: a state
saved into the in-game menu's **Quick Slot**, and loaded back from it, with a
pop-up that names the slot. The game keeps running while the state is
written. Quick Slot is one of the six slots of Save and Load, slot 1 until you
pick another, and each system remembers its own. A system whose emulator keeps
no states (ScummVM and TIC-80) has no Quick Slot, and there R1 and L1 under
SELECT are the game's.

**On-Screen Stats.** The last row of the in-game menu's Display tab draws a
small line over the game, for every game until you turn it off. Left and
right turn it on and off; A opens its page:

| | |
|---|---|
| **On-Screen Stats** | `On` or `Off` |
| **Shows** | A opens the list of items, each `On` or `Off`: FPS (the new pictures the game draws a second, so `30` for a game that draws every second frame), Speed (how fast the game runs against its own speed, only when it is not at full speed, as `0.8x` when the game runs slow or `2x` in fast forward; a game that draws 30 pictures a second at full speed is `1x`, so it shows no speed), CPU Temperature, CPU Load, CPU Clock, Battery and Time. One stays on. `FPS` and `Speed` to start with |
| **Corner** | `Top Left`, `Top Right`, `Bottom Left` or `Bottom Right`. In a top corner it moves under the volume bar, or left of the low-battery dot, rather than meet them |
| **Edge Distance** | `Close`, `Normal` or `Far` from the screen's edges |
| **Background** | `Pill`, a rounded box in the theme's colors, or `Shadow` around the text alone |
| **Opacity** | `100%`, `75%` or `50%` |
| **Text Color** | `Theme`, `White`, `Green` or `Yellow`. White, green and yellow take the dark pill in the light theme, so they read |
| **Size** | `Normal` or `Small` |

A band at the top of the page shows the corner of your game at its real size,
with the line in it as each row changes it. Diatom reads the temperature, load,
clock and battery twice a second, and only for the items that are on.

**Undo Load.** Every load you make, the in-game menu's Load or SELECT+L1,
first keeps the game as it was a moment before. After a load the in-game
menu's Game tab has **Undo Load**, under Load: A on it takes the game back to
that moment, so a slot loaded by mistake costs nothing. One is kept, for each
game, until the next load replaces it.

**Save states are packed** as they are written, the six slots and the resume
point alike, so they take little of the card: a Nintendo 64 game's is about
1.5 MB where it was 16, and a PSP game's is no longer 40 MB on every quit.
States made before 1.0.5 load as they did. ZyperOS 1.0.4 and older cannot
read the new ones: there a game starts from its beginning instead, its
battery save kept.

**The Nintendo 64's Pak.** An N64 game's controller holds the Rumble Pak, so
the Pixel 2 shakes. A game that saves to the Controller Pak, the N64's memory
card (Mario Kart 64's ghosts, and games that save nowhere else), takes it in
the **Pak** row of the in-game menu's Controls tab: left, right or A turns it, at once, and the
game keeps it. The Controller Pak's saves are kept in the game's own save
file in `Saves/`, whichever Pak is in. On the RG35XX SP the controller starts
with the Controller Pak: choose the Rumble Pak in the same row.

**The Nintendo 64's cores.** N64 games run on ParallelN64 with Glide64,
which keeps Super Mario 64 and Mario Kart 64 at full speed on the Pixel 2.
For a game it draws badly, pick Mupen64Plus-Next in the N64 shelf's menu,
on the **Core** row; the shelf keeps the choice. On the GKD Pixel 2 the row
has a third, arq_n64: arqN64, which draws with Vulkan. All read the same battery
saves, and the buttons work the same on all: A and B are the N64's A and
B, L2 is Z, the d-pad is the stick, SELECT with X, A, B or Y is a C button,
and the Pak row is there too. A
save state is one core's own, so a game left on the other core starts from
the beginning, says so as it starts, and keeps its battery save.

**The Game Boy Advance's two cores.** GBA games run on mGBA. gpSP, first
made for the PSP, runs the GBA's code through a recompiler: for a game that
runs slowly on mGBA on your handheld, pick gpSP in the GBA shelf's menu, on
the **Core** row (the shelf keeps the choice), or on the game's own Core row
in its details (X). Both read the same battery save, so a game moved from
one core to the other keeps its progress, and the clock of a cartridge that
has one is the time of day on both. A save state is one core's own, so a
game left on the other core starts from the beginning and says so. With **L2 and R2
Alone** off, L2 and R2 do nothing on gpSP (they are mGBA's turbo L and R), and
the Core Settings are gpSP's own. RetroAchievements lists gpSP as a core
not to use for achievements, and gpSP does not show them the cartridge's
save memory, so an achievement that reads it never unlocks there: play on
mGBA for achievements.

**SELECT stays a game button.** Most systems have a SELECT of their own, so a
press of SELECT is either the game's or the hotkeys', decided by what comes
next. SELECT and then a shoulder (R1, L1, R2, L2) is a hotkey, and the game
never sees that SELECT; so is SELECT and then Y in a Nintendo DS game that
listens to its microphone. Pressed together, either may come first: a shoulder
up to a tenth of a second before SELECT is a hotkey too. SELECT and then any
other button goes to the game at once, with that button, so A+B+START+SELECT
still resets a game. SELECT pressed alone reaches the game as you let go of
it, for as long as you held it, and SELECT held alone for longer than 0.4
seconds is the game's, held; a shoulder pressed after that is still a hotkey,
until you press another button under that SELECT.

Volume and brightness show the same bar at the top of the screen in the
launcher, in a game, in the in-game menu and over a port: a pill with a mark
at its left and a segment for each step. The mark says which of the two it
is: a speaker whose waves grow with the volume, and a cross at silence, and a
sun whose rays grow with the brightness. The mark and the segments are lime
for volume and amber for brightness, on a bar in the theme that is on, light
or dark.

**Felt at the top, heard at each step.** The moment the volume or the
brightness reaches its top, the handheld taps once, at your Rumble level, so
you feel the top without looking; pressing on at the top taps no more until
you come down and reach it again. Each step of the volume makes a short pop
at the new level, as a Mac does, so you hear how loud it is now: the button
sound of your **MENU > UI Sounds** voice (Wood, Glass or Bubble), every step
alike, a held key's too. **UI Sounds Off** turns the pop off as well. There
is no pop at 0, where there is no sound, and none for the brightness. In a
game and over a port the pop plays inside the game's own sound, so it costs
no frame, opens nothing, and comes with the game's own small delay; in the
menus it plays beside the menu music or MP4, as the other button sounds do.

**The FN switch on Mute.** On the TrimUI handhelds, the [FN
switch](#controls-and-menus) mutes everything while it is on, the speaker and
headphones alike, when **MENU > System > FN Switch** is **Mute**, as it ships
on the Brick, the Brick Pro and the Smart Pro S. While it is on, a crossed speaker sits
next to the battery at the top right, and the volume keys show the bar with
the speaker crossed and the word **Muted** in place of its steps (in a game,
the crossed speaker alone). Flip the switch back to hear sound again.

### Past the top: the boost

Some films and games are quiet even at the top of the volume. At the top,
**hold VOL+ one second more**, or **press it three more times**, each press
within a second of the last. The bar's end pushes out and a big red cell
fills as you hold or press; let go early and it drains back. Full, it opens
red boost cells past the top, each a little taller than the last, and you
feel a second tap (at your Rumble level). Each cell makes the sound 3 dB
louder, up to six cells, +18 dB, and its pop is 3 dB louder too; a limiter keeps the loudest moments from
clipping, so a quiet film gets louder and a loud one only gets flatter. The
top three cells compress harder, so a game or a cart that is loud already
gets louder too: cells 1 to 3 sound as clean as ever, and cells 4 to 6 trade
some of the sound's cleanness for loudness, a little at cell 4 and plainly
at cell 6. A held key stops at the first cell: press for each next one. **VOL-** empties
the cells one by one, stops at the top, and the next press folds them away.

The boost works in a game, in MP4 and over a port, and stays as the volume
does, also after a restart, until you turn it down under the top. MP4's lock
screen never opens it, so a key held in a pocket cannot. While MP4 plays
behind the home or a menu, the volume keys there work on its boost exactly as
in the player: the bar shows the cells, and you open, fill and empty them the
same way. In a game's menu the keys work on the game's boost the same way, so
VOL- there empties one cell, as in the game. With music playing behind a
game, each boost step you make in the game is heard in the music at once.
With nothing playing, the bar in the other menus is the plain one and the
menu music is never boosted. Plugging headphones in or out closes it.

Brightness works the same way (**F2** on the Brick, **MENU+VOL+** on the
Pixel 2), with three cells. The top rung is already the backlight's brightest,
so the boost cannot make more light: it lifts the dark and middle tones of the
picture instead, which helps a dark game, and makes a bright scene look a
little flatter. It costs no speed and no battery.

## Languages

ZyperOS speaks English, 简体中文, Español, Português (Brasil), Français, Deutsch, 日本語, Italiano, Tiếng Việt, 한국어 and Русский. The first start asks for yours before anything else, and **MENU > Language** changes it at once, with no restart. Every screen follows it, down to the charging screen and the boot screen's line, and the File Transfer page follows the handheld. Chinese, Japanese, Korean and Russian each have a face of their own. Text is never cut to fit: where a language's words run long, that place gets a short form of its own. Switching languages costs no speed.

<div align="center">

<table>
  <tr>
    <td align="center"><img src="../res/readme/tour-language.png" width="240" alt="The first start: Zyper says 你好! beside the list of languages, each in its own words, 简体中文 chosen"><br><sub>Your language first</sub></td>
    <td align="center"><img src="../res/readme/menu-pt.png" width="240" alt="The ZyperOS menu in Portuguese, Idioma: Português (Brasil) chosen"><br><sub>MENU in Português</sub></td>
    <td align="center"><img src="../res/readme/menu-ja.png" width="240" alt="The ZyperOS menu in Japanese"><br><sub>MENU in 日本語</sub></td>
  </tr>
</table>

</div>

## Light and dark

ZyperOS has two themes, Light and Dark. **MENU > Display > Appearance** chooses `Light`, `Dark` or `Auto`, and the first start asks Light or Dark too. Auto is dark in Night Mode's hours and light the rest of the day: set the hours with **Night From** and **Until** on the **Night Mode** page (9:00 PM to 7:00 AM to start), whether Night Mode itself is on or not. Auto only follows those hours: Night Mode still decides the warmth on its own, and nothing in Night Mode changes when you pick or leave Auto. At Night From and Until the theme turns together with Night Mode's warmth, in the menus and under a game, and on the Pixel 2 and the Brick the boot screen follows it. Every screen follows it. The File Transfer page follows the phone or computer it is open on instead. For the night, **Night Mode** is on the same tab: it warms the whole screen, always or by the same hours, and never changes the theme.

**MENU > Display > Theme** makes them yours: an accent from ten (lime, green, teal, blue, purple, pink, red, orange, yellow and silver), a background for each theme (warm, neutral or cool grey in light; black, deep blue or dark grey in dark), the folders' color (System Colors, each folder in its system's own, or one of the ten accents for every folder), rounded or square corners, and Zyper on or off. Both themes are drawn small at the top as you change them, and **Reset to Default** puts them back. ZyperOS works out every other color from the two you pick and keeps every word at the contrast it has as it ships.

<table>
  <tr>
    <td><img src="../res/readme/display.png" width="360" alt="MENU's Display tab, on Theme, with both themes' chips beside it"></td>
    <td><img src="../res/readme/theme.png" width="360" alt="The Theme page: both themes drawn small, then Accent, Light Background and Dark Background"></td>
  </tr>
</table>

<div align="center">

<table>
  <tr>
    <th>Light</th>
    <th>Dark</th>
  </tr>
  <tr>
    <td><img src="../res/readme/shelf-n64.png" width="360" alt="The Nintendo 64 shelf in the light theme, Super Mario 64's box in the middle"></td>
    <td><img src="../res/readme/dark/shelf-n64.png" width="360" alt="The Nintendo 64 shelf in the dark theme, Super Mario 64's box in the middle"></td>
  </tr>
  <tr>
    <td><img src="../res/readme/list.png" width="360" alt="The Game Boy Advance shelf as a list in the light theme"></td>
    <td><img src="../res/readme/dark/list.png" width="360" alt="The Game Boy Advance shelf as a list in the dark theme"></td>
  </tr>
  <tr>
    <td><img src="../res/readme/grid-favorites.png" width="360" alt="Favorites as a grid in the light theme"></td>
    <td><img src="../res/readme/dark/grid-favorites.png" width="360" alt="Favorites as a grid in the dark theme"></td>
  </tr>
  <tr>
    <td><img src="../res/readme/systems.png" width="360" alt="The Spotlight home in the light theme"></td>
    <td><img src="../res/readme/dark/systems.png" width="360" alt="The Spotlight home in the dark theme"></td>
  </tr>
  <tr>
    <td><img src="../res/readme/home-grid.png" width="360" alt="The Grid home in the light theme"></td>
    <td><img src="../res/readme/dark/home-grid.png" width="360" alt="The Grid home in the dark theme"></td>
  </tr>
  <tr>
    <td><img src="../res/readme/media.png" width="360" alt="A game's Cover and Video page in the light theme"></td>
    <td><img src="../res/readme/dark/media.png" width="360" alt="A game's Cover and Video page in the dark theme"></td>
  </tr>
</table>

</div>

## Screen Colors and Night Mode

### Screen Colors

**MENU > Display > Screen Colors** sets Temperature (cooler to warmer), Tint, Contrast, Saturation and Gamma, each from -10 to +10, or a ready-made look: Vivid, Intense, Warm, Cool or Muted. The Look list shows each look on the whole screen as you move to it. They change the whole screen, the shelf and every game alike, in the display itself, so no game slows down. Standard, as it ships, leaves every color as the game draws it. The RG35XX SP has no Saturation row.

In a game, the in-game menu's **Display** tab has a **Screen Colors** row too: A opens the same page over the paused game, so you can fix colors or contrast while you look at the game behind it. A change is kept for the whole screen, as from MENU, and **B** goes back to the menu.

### Night Mode

**MENU > Display > Night Mode** opens its page, which warms the whole screen for the night, on top of your Screen Colors: always, or **By Hours** between **Night From** and **Until** (9:00 PM to 7:00 AM as it ships). **Night Warmth** sets how warm, from 1 to 10. It turns on and off at the hour in games and ports too. **Appearance**'s `Auto` turns dark by the same Night From and Until, so with Appearance on Auto the two rows are there to set even while Night Mode is off.

## Battery and power

### Battery care

A battery too low to start says so and charges first; a charger plugged in while the Pixel 2, the TrimUI Brick, Brick Pro or Smart Pro, the Powkiddy RGB20S or the BatleXP G350 is off shows the charge and the time to full (hold POWER to start; on a Brick, on a card written with ZyperOS Installer from 1.1.1 on, as the start that shows it lives in the card's boot loader, which System Update does not change); **Getting hot** warns before the handheld slows down to cool, over a game or a port, and on the RK3326 handhelds (the Pixel 2, the R36S and the others its image runs, the G350) **MENU > System > Slow Down At** moves where that starts, 85°C, 90°C or 95°C, so a heavy game keeps its speed longer at a hotter chip; over a port or your PICO-8, which keep no save state, **Battery almost empty** comes at 5% to say to save in the game before the battery runs out; and **MENU > System > Charge Limit** stops charging at 80, 85 or 90% to keep the battery young, and holds it within 2 points of the limit on the cable (78 to 80% at 80%), on the Pixel 2 and the TrimUI Brick, Brick Pro and Smart Pro. Need it all for a trip? **Y** on the charging screen charges to 100% this time; the limit is back when the cable comes out.

### Clocks per system

8-bit and handheld systems run the CPU, memory and GPU under lower ceilings, measured to keep every frame, and so does the 16-bit generation a step higher. Lower clocks run at lower voltage, which saves battery. At the first frame that comes late, a game goes back to full clocks for the rest of the session.

Full clocks on a Pixel 2 with a PX30S go up to 1512 MHz at 1.15 V, as GKD's own system runs it. A Pixel 2 with the older RK3326 stays at 1296 MHz.

## Rumble

Dreamcast games, PlayStation games (as a DualShock) and Game Boy Color rumble cartridges shake the handheld, and Nintendo 64 games get a Rumble Pak. (The Controller Pak is under [In a game](#in-a-game).) The motor stops while the in-game menu is open.

ZyperOS passes a port's rumble to the motor too, where the port has rumble and it is turned on in its own settings, on the handhelds that run ports and have a motor. It has been felt on a Pixel 2, with a small test port. Nobody has tried it on the others yet, so tell us if you feel it there, or if you do not. **MENU > Sound > Rumble** counts for them as for games, `Off` included.

**How strong.** **MENU > Sound > Rumble** is `Off`, `Low`, `Medium` or `Full` for every game: none, 35%, 65% or all of what a game asks the motor for. `Full` on a new card, as ZyperOS always ran it. Each step buzzes the motor once at its level, so you feel it before you leave the row; in its list, the level under the cursor buzzes as you reach it. In a game whose core uses the motor, the in-game menu's Controls tab has a **Rumble** row too, for **This Game** or the whole system, as **Applies To** says: a game without its own level follows its system's, and a system without its own follows MENU's, which its list marks `Default`. A change reaches the paused game at once. A system that shakes harder than the handheld wants keeps its own share under every level: Doom's rumble is 35%, so `Low` there is 12%. On the TrimUI Brick and the Smart Pro the motor is either on or off, so a level is how much of the time it runs: `Full` all the time, `Medium` 65% and `Low` 35% of it, in steps too quick to feel apart, so the shake is softer. A soft shake is never under a quarter of the time, or the motor would not start.

## Cheats

Cheats are RetroArch's `.cht` files: libretro's cheat list, or a file of your own. They are switched on and off per game in the in-game menu.

**Getting them.** **MENU > Downloads** fetches libretro's cheats for the games on your card, only their files, a few KB each (libretro-database, CC BY-SA 4.0). After that they work with no Wi-Fi. A file of your own goes in `Cheats/<System>/` on the card, named as the game without its extension: `Cheats/SNES/Super Metroid (USA).cht` for `Roms/SNES/Super Metroid (USA).sfc`. A card from NextUI moves over as it is: its names (`Super Metroid (USA).sfc.cht`) and its tag folders (`Cheats/SFC/`) count too. Your file is shown first, and a download never replaces it.

**In a game**, the Game tab's **Cheats** row says how many are on (`2 On`, or `None`). A opens the game's list: your file first, then libretro's files, each under its code type (`Game Genie`, `GameShark`). A, left or right turns a cheat on or off at once. **Turn All Off** is the last row. **Y** searches the list with the keyboard, and **START** puts the ones that are on first. **X** quits the game, as anywhere in its menu, and the foot says so. A game with no cheats says why: libretro has none for it, or Downloads has not looked yet, and how to add a file by hand.

**Achievements stop while a cheat is on.** From the first cheat you turn on, the game's achievements wait until the game starts again with every cheat off: the Achievements row says `Paused`, and the Achievements tab says why. Turning the cheats off again does not bring them back in the same session, because what a cheat changed in the game stays. Signed in to RetroAchievements, the first cheat in a game with achievements asks first, with the cursor on Cancel. It asks once a game.

**On the shelf**, a game with cheats on says `2 cheats on` under its name, after its play time and achievements. **Starting a game** with cheats on shows a pop-up, `2 cheats on`, so none is forgotten. A game that stopped by itself last time with cheats on asks whether to start without them; **Without Cheats** starts it with none this time and keeps them set for later.

Whether a code works is up to the game's emulator core: a cheat in the list that the core cannot use does nothing. A cheat can also break a game or its save, so save a state before you try one.

## Core Settings

In a game, **MENU > Core Settings** (on the Game tab, over Cheats) lists the options of the core that runs it, with the core's own names for them and their values. **LEFT** and **RIGHT** change one, and **A** opens the list when there are more than two. A value is kept for that system and goes to the core at once; the next game of the system starts with it too. Putting an option back to its default forgets it. **Reset Core Settings**, the last row, puts every option of the core back to its default for every game of the system, after it asks; it is dimmed while every option is at its default. Some cores leave out the options that do nothing in the game you play, or that belong to another option you have off: such a row comes and goes as you change that option, and a value you gave it is kept. Some options take effect only when the game starts again (the core's name for those often says "Restart"): **Reset** starts it again.

**ParallelN64 timing.** The Framerate (restart) row sets the timing for this game only. Close the game and open it again to apply the change. The fullspeed setting uses one CPU Count tick per instruction. The original setting uses the core’s game table or two ticks for an unlisted game. A previous shelf setting still applies to games without their own choice. Reset Core Settings clears both the shelf setting and all game choices for this core. It keeps each game’s Pak choice and saves.

**When a game stops.** A game that stops by itself while you play ends at the shelf with **The game stopped by itself.** under its name. Its last save is untouched, and the next start goes on from it. A game that does not reach its first picture is tried one more time by itself; if that fails too, the shelf says **The game closed before it could start.**

**When a game does not start.** The same reset is in the system's menu, with no game running: **MENU** on the shelf, then **Reset Core Settings**. And when a game stops before its first picture while you have changed its core's settings, the shelf asks once whether to put them back: **Cancel** keeps them, **Reset** puts them back. A missing BIOS or a damaged game file stops a game early too, so keep them if you know the cause; the question comes back only after the settings change again.

**A damaged emulator file.** If the emulator's own file on the card is damaged, ZyperOS writes it again from the copy in its system and starts the game in the same press of **A**. The damaged file stays beside the new one as `<name>.damaged`. If the card gives the new file back changed too, the shelf says **ZyperOS's files on this card are damaged. Try another card.**

**Neo Geo mode.** On the Neo Geo shelf, **Neo-Geo mode** (FinalBurn Neo's option) picks the BIOS a game boots with, so the game plays as on an arcade cabinet (MVS) or on the home console (AES): **Use bios set in BIOS dipswitch** (as it starts, the game's own default), **MVS Europe/Asia (English)**, **MVS USA (English - Censored)**, **MVS Japan (Japanese)**, **AES Europe/Asia (English)**, **AES Japan (Japanese)** or **UNIBIOS** (the Universe BIOS). It takes effect at **Reset** or the next start. The BIOS comes from `neogeo.zip` in `Bios/`: AES Europe/Asia needs `neo-epo.bin` in it, AES Japan `neo-po.bin`, and UNIBIOS one of the `uni-bios_*.rom` files. When the file for a mode is not in `neogeo.zip`, FinalBurn Neo plays the game with its default BIOS instead, MVS Asia/Europe, and the menu does not say so. A game that needs a BIOS of its own does not show the option.

## File transfer

**Wi-Fi File Transfer** (MENU, with Wi-Fi) and **USB File Transfer** (the same
row while a computer is on the USB cable) put the card's folders in a web
browser: ROMs, Music, Audiobooks, Videos, Menu Music, BIOS, Saves and Save
States, the folder of an [app](#apps) that has one, such as `Books`, and on a
handheld with a second card in, the **Second Card** too. The screen
shows the handheld's name, its address (a number like `10.42.99.45`) and a
four-digit PIN, new each time it opens. The page is at `zyperos.local`, or
at the number. With two handhelds on one computer's USB, `zyperos.local`
reaches only one of them: type the number each one shows. (Over the cable
each also answers to a name of its own, like `pixel2-4f2a.local`: the model
and four characters that stay the same on that handheld.) The name is the
easier one to type, and the number always works. Over the USB cable the name comes first (`http://zyperos.local`)
and the number under it: if `zyperos.local` does not open, as on some Windows
computers, type the number. Over Wi-Fi the number comes first, because
anyone on the network could answer for a name, so the number on the
handheld's own screen is the one to trust. The local name appears below
the number when it is ready. Private Network has its own line below them.
The page asks for the PIN and opens as the fourth digit goes in. Five wrong
PINs and the page waits 30 seconds.

Once someone has typed the PIN, the handheld's screen looks like Flash
Drive's: **Download** (files coming to the card) and **Upload** (files going
from it), each with its speed and how much has moved since the screen opened,
lit while files move that way. While a file comes in, a bar under Download
shows how far it is. Under them, **Now** says what happened last, with the
file's name, and **Browsers** (and **SSH** over the cable) who is connected.
The address and the PIN stay at the top for the next browser.

On the Pixel 2, an Android phone or handheld with USB tethering opens it too on the USB
cable, with no adapter: answer **Phone** when the handheld asks what you
plugged in, and turn on the phone's **USB tethering**. The Brick (its top
USB-C port) and the Brick Pro (its bottom one) ask the same question, and
have the drivers for it from 1.1.3. The R36S takes the
phone on a USB-C to USB-A adapter in its OTG port, with the phone's own USB-A
cable (never a USB-C to USB-C one), and powers it without asking, so turn the
tethering on, and it asks **Use the
Phone's Internet**: **Go Online** (Cancel leaves the phone charging, and
asks again the next time its tethering comes on). The phone shares its
network over the cable and gives the handheld an address there, and the
handheld is online through the phone: two links of a chain show in the top
corner, by the battery. File Transfer does not open by itself, as most
people plug a phone in for its internet: **MENU > Connections > USB File Transfer** opens
it with that address first (`192.168.x.y`) and "in the phone's browser"
under it: type it in the phone's browser, then the PIN. No name is shown
there, since a phone's browser does not look `.local` names up. Close the
screen and the phone stays connected and charging. Unplug the phone or turn USB
tethering off, and the screen says the cable is unplugged (behind the shelf,
it closes 10 seconds later). While USB tethering is on, the handheld
has the phone's internet: its clock sets itself from it, and **MENU >
Downloads**, Cover and Video, System Update
and PortMaster's install work over it as over Wi-Fi. Since the phone may be
on mobile data, **Download** in MENU > Downloads and what you get from a game's
page there ask first: **Download** goes on, and **Not Now** gets nothing and
leaves the page as it was. A System Update download that was cut short waits
for **A** rather than starting again by itself. **Sync**, once you turned it
on, also runs over the phone's internet, by itself: to stop it, turn **Sync**
off in **MENU > Connections > Sync**. A phone's or a handheld's Wi-Fi
hotspot, joined with a USB Wi-Fi adapter, is Wi-Fi like any other and holds
nothing back.

With Wi-Fi joined as well, the phone goes first: you plugged it in for its
internet. **USB File Transfer** in MENU then says **Online**, and the Wi-Fi
page **Online through your phone**, as this may be mobile data. A download
that began on Wi-Fi ends on Wi-Fi, and Wi-Fi takes over when the phone goes.
If the phone and your Wi-Fi use the same addresses (both `192.168.1.x`, for
example), the handheld cannot tell their devices apart: Sync may then not
reach your other device until you unplug the phone.

An iPhone shares its internet over the cable too, from 1.1.3: tap **Trust**
on the iPhone and turn on **Personal Hotspot** in its Settings. It asks again
each time the handheld starts. On the GKD Pixel 2, the R36S and the handhelds
on its card, the BatleXP G350, the TrimUI Brick and the Brick Pro; nobody has
tried one yet, so please tell us how yours does. An iPhone's browser cannot
open the handheld's files over that cable: use Wi-Fi File Transfer. Some Android devices have no USB tethering at all (the AYN
Thor, an Android gaming handheld, offers it neither in Settings nor in its
USB notification): with one of those, use Wi-Fi File Transfer too, or
**Flash Drive** with a USB-C to USB-A adapter on the phone and a USB-A to
USB-C cable.

The phone charges from the handheld while it is on the cable. On a USB-C to
USB-C cable a phone always takes the side that waits for power, so the
handheld is its USB host, and a USB host powers the cable: without that the
phone drops the connection. The handheld cannot ask the phone to give power
instead (that needs USB Power Delivery, which the Pixel 2 does not have).
A charge limit on the phone, if it has one (Pixel's Charging optimization
or Samsung's Battery protection, for example), keeps its battery from
filling up from the handheld's.

The name is answered by the handheld itself (multicast DNS, which macOS,
Windows 10 and later, iOS, Android and most Linux desktops ask by
themselves), on the cable while USB File Transfer is open and on the Wi-Fi
network while Wi-Fi File Transfer is. With two ZyperOS handhelds on one
network the second takes `zyperos-2.local`, and each screen shows its own.
If every name it tries is taken (three in a session), the handheld stops
using a name until File Transfer opens again, and shows the address alone.
It answers only its own link: packets that came through a router, or from
outside its subnet, get no answer.

Leaving the screen rescans the shelf, so games that arrived are on it.

A new card comes with a few [free games](#free-games). On a blank card, select **Add your games** on Home. Press **A** to see both transfer options.
**A** starts USB File Transfer (with a computer on the cable it asks **Web Portal**, where the cursor is, or **Flash Drive**) and **Y** Wi-Fi File Transfer. On the Pixel 2
the cable and the Wi-Fi adapter use the same port, so the way that cannot
start now is dimmed and says why, and lights up as you plug in or unplug.
When the first games arrive, by either screen or any other way, the home
shows them, and Zyper cheers.

On the G350, whose port powers an accessory only when asked, the Wi-Fi way lists five steps: **Open Settings > Connections**, **Turn on USB Accessories**, **Plug in the Wi-Fi adapter**, **Press Y** and **Open the address it shows**. Under them it says **Turn USB Accessories on first.** while that row is off, and **Plug in the Wi-Fi adapter first.** once it is on.

### Adding games over Wi-Fi

1. Join a network under **MENU > Connections > Wi-Fi**.
2. Open **MENU > Connections > Wi-Fi File Transfer**. It shows an address in large type, its name `zyperos.local` under it, and a PIN.
3. Open that address (or `http://zyperos.local`) in a browser on your phone or computer, and type the PIN. [The page](#the-file-transfer-page) opens on ROMs.
4. Drag games into their console's folder, albums into `Music`, books into `Audiobooks` or films into `Videos`. They're on the shelf when you leave the screen.

### Adding games over the USB cable

The same thing over a cable, with no Wi-Fi, called USB File Transfer. It works with a Mac, Linux, or Windows 11; Windows 10 has no driver for this kind of connection.

1. Plug the device into the computer with a USB cable. It only charges at first. Press **SELECT** for Quick Settings, **A** on **USB Cable**, and choose **Web Portal**. Or open **MENU > Connections > USB File Transfer**, which takes Wi-Fi File Transfer's place while a computer is on the cable, and choose **Web Portal** if it asks ([why](#plugging-into-a-computer)). While the computer connects, it shows a bar; then `http://zyperos.local` in large type, the handheld's own address under it (each handheld has its own, such as `10.42.99.45`), and a PIN.
2. Open `http://zyperos.local` in a browser on that computer, and type the PIN. If it does not open, as on some Windows computers, type the number under it: it always works. With two handhelds on the computer, use the number each one shows.
3. Drag games into their console's folder, albums into `Music`, books into `Audiobooks` or films into `Videos`. They're on the shelf when you leave the screen, or, with the transfer behind the shelf, a moment after they arrive.

### Leaving the transfer screen

**B** closes File Transfer when nothing is moving. While files move, it asks first, with three choices:

- **Keep Going**: the screen goes, and the files keep moving behind the shelf while you use ZyperOS. A mark beside the clock says File Transfer is on, with a ring that fills as a file arrives, and **MENU > Connections > USB File Transfer** (or Wi-Fi File Transfer) opens the screen again with the same PIN.
- **Stop After This File**: the file on its way finishes, then File Transfer closes. The page says which files stayed on the computer.
- **Cancel Now**: File Transfer closes at once. The file that was half written is deleted, so it never shows on the shelf as a broken game.

A game can't run while files move, because the game takes what moves them: starting one asks **Not Now**, **Play After This File** or **Cancel and Play**. With nothing moving, File Transfer closes for the game.

### The File Transfer page

The page that opens in the browser is the same for Wi-Fi File Transfer, the handheld's own network and USB File Transfer, on a computer or a phone. It needs no app and no account, only the PIN on the handheld's screen.

<div align="center">

<table>
  <tr>
    <td align="center"><img src="../res/readme/portal.png" width="440" alt="The File Transfer page on a computer: the card's folders down the left with their pixel art, an NES folder open, and an upload under the folders with the time left"><br><sub>On a computer: the folders at the left, an upload under them</sub></td>
    <td align="center"><img src="../res/readme/portal-pin.png" width="150" alt="The File Transfer page on a phone, asking for the PIN in four boxes, with Zyper above them"><br><sub>The PIN</sub></td>
    <td align="center"><img src="../res/readme/portal-phone.png" width="150" alt="The File Transfer page on a phone: the folders as chips, ROMs open with a folder per console, each with its pixel art, and the Upload button"><br><sub>On a phone</sub></td>
  </tr>
</table>

</div>

- **The PIN** goes in four boxes, and the page opens when the fourth digit lands; a paste fills all four. Zyper shuts his eyes while you type. Five wrong PINs and the page waits 30 seconds.
- **The card's eight folders:** ROMs, Music, Audiobooks, Videos, Menu Music, BIOS, Saves and Save States. Every folder wears ZyperOS's pixel art: each console's folder its own picture from the home screen, on a tile in its color, and the others a cartridge, a vinyl album for Music, a book with headphones, a video tape, a cassette for Menu Music, a chip, a memory card and a floppy disk. Hidden folders such as `.media` stay out of the lists.
- **The Second Card**, on a handheld with a second card in ([Storage](#storage)), is a place of its own beside the system card's folders: the card as it is, with its own folder names, as the handheld reads them. Its games folder stays where it is, so ZyperOS can find its games, and under the folders each card's free space shows, one line a card.
- **An app's own folder**, such as `Books`, is a place of its own after Videos while that [app](#apps) is on the card. An app you install with the page open has its place the next time you open File Transfer.
- **Each game wears the cover the shelf shows for it:** its own from `.media`, or the one EmulationStation left beside it ([coming from EmulationStation](#coming-from-emulationstation)).
- **Album** is your screenshots and pictures by day. Tap the ones you want and **Download**: one comes as it is, several as one ZIP. Nothing here is changed or deleted.
- **Borders** has a screen for each system with games on the card, with your picture around the place its games take. Tap one, or drop a picture on it, to put yours there; **⋯** has **Change** and **Remove**. It is a PNG of your handheld's screen size, or larger in the same shape, and the page says so before it stores one that does not fit. A new one turns the system's **Border** to `Your Own`. A line under it says when the system's Display fills the screen and no border shows.
- **Upload** by dropping files anywhere on the page, into the folder that is open, or onto a folder's row. A dropped folder keeps the folders inside it, and a console's `.media` folder of covers too. **Upload** and **Upload folder** use the file picker instead. The uploads under the folders say how much is left and about how long it takes, and each file shows its progress.
- **The card's free space** is under the folders. Files that don't fit are caught before anything is sent, and the page offers to send the ones that fit.
- **Drag to move:** drag a file or a folder onto a folder's row, or onto a folder above in the path at the top, and it moves there on the card. On a phone, hold a row still for a moment to lift it. A disc set's folder moves whole and a `.cue` takes its tracks with it; a game's covers, saves and save states stay where they are, since they go by its name. If the folder already has something of that name, nothing moves and the page says so.
- **Pick several:** **Select** in a row's ⋯, Ctrl or Cmd with a click, or a finger held still on a row picks it. Then a tap picks or unpicks any other row (Shift with a click picks the rows in between), and a bar at the foot says how many and offers **Select all**, **Move to folder** and **Delete**. **Move to folder** (also in each row's ⋯) opens on the folders beside the one you are in, so another console's folder is one tap away; open a folder to go in, use the path to go back up, or make a **New folder** there. Dragging one picked row still moves them all. After a move, a note says what went where, with **Undo**.
- **Each file and folder has a ⋯** (or a right-click on a computer) for Download, Rename and Delete. Delete always asks first. A console's own folder (GBA, NES and the rest at the top of ROMs, and their folders in Save States) has Open alone: ZyperOS finds a system's games by that folder's name, so the page never moves, renames or deletes it, and says so when you drag or pick it. Everything in it still moves, renames and deletes, your own folders of games too. **New folder** makes one. In an album or a book, **Tidy names** renames its files and the folder to the names MP4 shows, and lists each rename before it makes any.
- **On a phone** the folders are a row of chips, **Upload** is a button under your thumb, and the rest is behind the ⋯ at the top.
- **Settings**, at the foot of the folders (behind the ⋯ on a phone), holds the rest:
  - **Update ZyperOS** over the USB cable, where the handheld has no internet: the page finds the newest release on GitHub and downloads its files to the computer, you drop them on the page, and the handheld checks the release's signature and every file, then installs it as System Update does.
  - **Box art and album covers** over the USB cable use the computer's internet: the page fetches the missing covers from libretro's collection and the Cover Art Archive, and the handheld matches each one to its game or album.
  - **The SteamGridDB key**, pasted in, which beats typing 32 characters on the handheld. The page never shows it again, only its last four characters.
  - **Show hidden folders**, for the covers in `.media`.
  - **Download logs** gets the handheld's logs for a bug report ([below](#sending-the-logs)).
- **An upload that loses Wi-Fi goes on:** it waits for the handheld and goes on from where it stopped, so a few seconds without the router no longer cost a whole disc. The page says how much the handheld kept, and **Stop sending** lets it go. The Wi-Fi log now records the signal too.
- **On the handheld's own network** the page opens by itself in the phone's sign-in sheet, with a note on what that small browser can't do.

The page is light or dark as the phone or computer is. When File Transfer closes, the handheld reads the card again, so what arrived is on the shelf.

### When the page does not open

Until a browser opens the page, the screen shows the connection as the
handheld sees it, in steps, each ticked when it is done, and the ones after
the step it is waiting on dimmed:

| Step | Ticked when | If it waits too long |
|---|---|---|
| **Cable** (USB) | the computer took the handheld and opened its network | `Waiting` with a computer that didn't connect: after 5 seconds, unplug the cable and plug it back in, which can take a few tries, or use a USB-A to USB-C cable, which connects every time ([why](#plugging-something-in)). `Unplugged`: no computer is on the cable; after 5 seconds, the hint says some cables only charge. After 10 seconds with a computer that does not answer: try another USB port or cable. After 10 seconds with the computer answering and no network: it has no driver for the handheld; on Windows, look in Device Manager |
| **Address** (USB) | the computer answers at the address the handheld gave it, the one beside its own (`10.42.99.46` for `10.42.99.45`) | after 10 seconds: check Network adapters in Windows' Device Manager |
| **Wi-Fi** (Wi-Fi) | the handheld is on a network | after 5 seconds: connect to Wi-Fi first |
| **Browser** | a browser asked for the page | after 30 seconds: type `http://zyperos.local`, or the address on the File Transfer page, and turn off any VPN or proxy |

A step that waits too long shows its hint under it, in place of the other
steps. Once a browser opens the page the screen is the usual one, and if the
cable comes out the steps come back.

The USB cable is a network of two addresses, the handheld's and the
computer's beside it (a /30, such as `10.42.99.45` and `10.42.99.46`).
Each handheld has its own, made from its serial, the same every time, so
two handhelds on one computer are two networks. A /30 is narrower than any
other network the computer is on, so the computer sends the handheld's
address down the cable even when its Wi-Fi, a VPN or an office network also
uses `10.42.x.x`. On the
Pixel 2, if the handheld's address server has stopped, USB File Transfer
starts it again.

### SSH over the cable

While **USB File Transfer** is open on the Pixel 2 or the Brick, the
computer on the cable can also open a shell on the handheld:

```
ssh root@zyperos.local
```

or `ssh root@` and the number on the File Transfer page, if the name does
not work or two handhelds are on the computer. The password is the PIN on the screen. To skip it next time, give the
handheld your key once, with the PIN:

```
ssh-copy-id root@zyperos.local
```

The key stays on the card, in `.userdata/pixel2/ssh/` (`brick` on the Brick), with the handheld's
own host key, so the computer knows it the next time. The screen's **SSH**
row says `Waiting`, or how many are signed in. SSH only listens on the
cable's address, never on Wi-Fi, and only while the screen is open: closing
it ends every session. Five wrong PINs, on the page and in SSH together,
turn SSH off (`Locked`) until the screen opens again, and end any session
that is open. It does not start while a Wi-Fi adapter is in (`not with
Wi-Fi`), which on the Pixel 2 cannot happen with the cable in its one port.
On the Brick, whose Wi-Fi is built in, it does not start while Wi-Fi is on:
turn Wi-Fi off first. Copying files with `scp` needs its `-O` flag, since the
handheld has no SFTP server: `scp -O game.zip root@zyperos.local:/mnt/SDCARD/Roms/SNES/`.

A release image starts no SSH at boot and has no keys in it; this screen is
the only way in. A development image already has SSH on every interface with
the developer's key, so there the row says `Dev image` and the PIN is not
used.

### Plugging into a computer

On the Pixel 2 and the TrimUI Brick the USB port only charges until you say
otherwise. On the Brick, a computer sees no device at first (for up to 3
seconds as the cable goes in, while it tells a computer from a charger). On
the Pixel 2, it sees a network adapter, GKD Pixel 2, as soon as the cable
goes in, for about a second: that adapter is how another ZyperOS handheld
that powers the Pixel 2 knows it ([Link Cable](#link-cable)).

When you plug in a computer, the handheld charges. Nothing opens, and nothing
covers what you were doing. A message says **Computer Connected**, once for
each plug; during a game, it comes when you leave the game. To use the cable
for your files, press **SELECT** for Quick Settings. **USB Cable**, beside the
music, says what the cable does now, and **A** opens the list:

| | |
|---|---|
| **Charge Only** | where each plug starts: nothing more |
| **Web Portal** | opens USB File Transfer, the page in the computer's browser, with the link to the computer for as long as that screen is open |
| **Flash Drive** | the card's ZYPEROS drive becomes a USB drive the computer opens like any other, with no driver (Windows 10 too). On the Smart Pro S from 1.1.3, in its bottom port. On the RG35XX SP from 1.1.3 too. It is ZYPEROS alone (games, music, saves), not the whole card: the computer sees "ZyperOS Games partition", and ZyperOS Installer lists it and never writes a system there: to install or erase, put the card in a card reader. It can put an update on it for [System Update](#system-update) to install, though: **Update over Flash Drive**, as the screen says under the eject line. ZyperOS steps aside: the screen says "Connected as a flash drive", with two tiles under it, Download (to the card) and Upload (from the card): each says, once a second, how fast it moves that way (its mark lit while it moves) and how much moved since the start (the handheld sees blocks, not files, so there is no time left). "Eject it on the computer to finish." When you eject it on the computer, or pull the cable, the card comes back (checked first if the computer left it unfinished) and ZyperOS starts again where it was. POWER meanwhile stops it and turns the handheld off safely, and B ejects it from the handheld (both hints at the foot); if the computer wrote to the card in the last few seconds, B asks first, since it may still be copying. Ejecting on the computer is still the best way. MENU and a volume key change the brightness there too, with the level on the side lights as on the shelf. If something still uses the card, nothing is shared and ZyperOS comes back. "The card is still shared" means that the drive did not let the card go: take the cable out, press POWER, and turn the handheld on again. ZyperOS never uses the card while a computer can write to it. With a second card in ([Storage](#storage)), the computer gets both cards, as two drives, and the screen says so: "The computer sees two drives: ZYPEROS and the second card." (or the card's own name) |
| **Developer (SSH)** | development images only, beside Flash Drive: the link stays on until the cable comes out, for the image's own SSH |

Unplugging always goes back to charging only. With Developer Mode on, SSH
stays on whatever you choose, and the message shows what to type
(`ssh root@zyperos.local`). **Flash Drive** asks first then, since SSH stops
while the computer has the card and comes back when you eject it.

The list starts on Web Portal, so A and A again open the page; up and down
move, and B closes it. While files move, it asks before it ends them.
**MENU > Connections > USB File Transfer** opens the same list. With File
Transfer already on behind the shelf, or on an image without Flash Drive,
the row opens File Transfer at once. On the R36S the row always opens File
Transfer, and that screen asks once the computer is there (below).

**On the Smart Pro,** plug the computer into the port that charges it. Its USB link and its charger's input are on the same USB power supply in its device tree.

**The R36S has the message too.** Plug the computer into its OTG port with a
USB-A to USB-C cable (a USB-C to USB-C one leaves the computer waiting for
power), and **Computer Connected** comes within about two seconds, with the
screen on. A computer does not charge the R36S, which charges from its other
port: its **USB Cable** says **Off** in place of **Charge Only**. The R36S
Plus, the R36H Pro Max, the R46H with the 1024x768 screen, the R36XX, the
RGB20S and an R36S-V30 with a Wi-Fi chip soldered on have no message, nor has
an R36S with a motor its owner added. Nobody has tried it on an R36S-V30 yet.
You can also open **USB File Transfer** first and then plug the computer in;
leaving the screen gives the port back. From a computer with only USB-C ports, put a USB-C to USB-A adapter
on the computer, a USB-A to USB-C adapter into it, and a USB-C to USB-C
cable from there to the R36S, in that order (that reached my Mac).

**Flash Drive** on the R36S starts from that screen: the moment the
computer has the link, the screen asks the same question as the row does on
the other handhelds, **Web Portal** or **Flash Drive**, starting on Web
Portal. **Web Portal** keeps the page, with its address and PIN. **Flash
Drive** makes the card the computer's USB drive, as above: the same page,
eject on the computer or with **B**, and POWER to stop and turn off safely.
**B** closes File Transfer. It asks each time you open the screen, until
someone signs in on the page; if the cable comes out before you answer, the
question goes, and comes back with the computer. Pulling the cable ends
Flash Drive at once, and so does the computer going to sleep: the card comes
back, checked if the computer left it unfinished, and ZyperOS starts again
where it was.

### Plugging something in

The Pixel 2 and the Brick power what is plugged
into their port only when you say so. The Brick's chip reads the cable's
Type-C lines, so a charger, or a computer that gives power, is never asked
about; but a computer whose port takes the waiting side looks like an
accessory there too, so the question is the same. The Smart Pro's port is
never a host.

The Pixel 2 powers what is plugged into its port only when you say so. Its
USB-C port has no chip that tells a Wi-Fi adapter, USB-C headphones or a
keyboard from a computer that has not connected yet (its port is waiting
to be powered), and a computer must never be powered by the handheld (a
Mac waited 10, 16 and over 30 seconds in my tests). So when something like
that is plugged in, the shelf asks, two seconds after it goes in, **What
did you plug in?**, a list of three, each with a line that says what it is
for (Up and Down move, **A** chooses):

| | |
|---|---|
| **USB Accessory** (headphones, Wi-Fi, keyboard) | the port powers it, and it works (the adapter brings Wi-Fi, the headphones the sound, a pad or a keyboard [the buttons](#a-usb-pad-or-keyboard)). While the on-screen keyboard is open, a keyboard's letters, digits and symbols type there: Enter is done, Backspace deletes, Escape cancels, Tab shows a password or hides it, Left and Right move the cursor |
| **Computer** | where it starts, and what B and MENU mean: no power, and a message says your computer didn't connect: plug the cable in again. It can take a few tries: at each plug, the computer's USB-C port and the handheld's settle which side gives power, and only one way round makes the link. Some computers' USB-C ports take the waiting side every time, as a phone's does, and then plugging in again never helps. The message also names the way that always works: a USB-A to USB-C cable, with USB-A at the computer, whose port always gives power. A computer with only USB-C ports can use a USB-C to USB-A adapter, or a USB-C hub, with that cable |
| **Phone** (its internet, or files in its browser) | the port powers the phone, and a message asks you to turn on **USB tethering** on it (on Android: **Settings > Network & internet > Hotspot & tethering > USB tethering**; Samsung: **Connections > Mobile Hotspot and Tethering**). A phone's USB-C port takes the side that waits for power every time, so the handheld is its USB host, and USB tethering shares the phone's network over the cable. A few seconds later the handheld is online through the phone (two links of a chain in the top corner), and **MENU > Connections > USB File Transfer** opens on the address the phone gave the handheld (192.168.x.y): open it in the phone's browser and type the PIN, as below. A phone with no USB tethering (some Android devices have none, the AYN Thor among them) has two other ways: use Wi-Fi File Transfer, or a USB-C to USB-A adapter on the phone for **Flash Drive**. With an iPhone, the message says to tap **Trust** on it and to turn on **Personal Hotspot**. For your files with an iPhone, use Wi-Fi File Transfer, or a USB-C to USB-A adapter on the iPhone and a USB-A to USB-C cable. **Flash Drive** on a phone needs that adapter too: with it, the phone gives power and **Computer Connected** asks, as for a computer. The phone charges from the handheld while it is connected (see **File transfer** for why, and what a phone's charge limit does) |

The question goes by itself when the thing is unplugged or the computer
connects. Every plug is asked about on its own, however soon after the last
one: a cable swapped for an adapter in a second is asked about like any
other. The handheld never powers the port in the first seconds after it
starts, while a computer or a charger powers it, or once a computer has
shown up on it during that plug; USB Accessory does not change that.

Nothing comes up over a game. Something plugged in while you play waits,
unpowered, and is asked about when you're back on the shelf. While a plug
waits for an answer (put off, plugged in during a game, or answered
Computer by mistake), a small USB mark shows in the shelf's top corner, and
**MENU > Connections > USB Device**, at the top of the tab, asks the question again for
it, with no replug. USB File Transfer in MENU turns the link on by itself
too.

An accessory that was powered when you turned the Pixel 2 off is powered again
at the next start, with no question. So is a Wi-Fi adapter that comes out during
a match with another handheld, for as long as the match waits. A question that
pops up by itself ignores a button you were already holding, and any press in
its first half second, so a press meant for the menu does not answer it.

**MENU > Connections > USB Accessories** sets what happens, as on a phone: **Ask**, the
default, or **Automatic**, where an accessory gets power two seconds after
it goes in, with no question, under the same rules. Its one risk, said when
you choose it: a computer that has not connected yet gets about two seconds
of power before the handheld sees it on the cable and stops; that plug then
stays unpowered until it comes out. Once a computer has shown up, Automatic
pauses: until the port has been empty for 3 seconds, anything plugged in
gets the question instead (a computer whose port drops and comes back when
the power goes is never fed again, and an adapter swapped in is one press
away), and the message says to plug the computer in again. The second
time you answer **USB Accessory**, once the accessory has its power, the
shelf asks once, **Power without asking?**: **Automatic** turns this
setting to Automatic, **Keep Asking** leaves it on Ask, and either answer
is kept, so the offer never comes back.

**Developer Mode** is a shell on your own handheld, on the Pixel 2 and the
Brick alike. It stays hidden until you unlock it: on the first page of
**MENU > System > About ZyperOS**, hold **L2** and **R2** together for five
seconds.
**MENU > System > Developer Mode** then opens its page; the same hold on
About turns it off again. While it is on and a computer is on the USB cable, the link stays up
and SSH listens on the cable's address (the handheld's own, on the File
Transfer page) for as long as the cable is in, through a game too; of
the cable's choices, only Flash Drive ends SSH. Auto Off waits while SSH is on with a computer on the cable. There are two ways in: a key you put in the card's `Developer`
folder (a `.pub` file or `authorized_keys`), or the password the page
shows, made new for each plug and kept nowhere. Five wrong passwords lock it
until the next plug. The password never meets a network: while Wi-Fi is on
(an adapter in the Pixel 2, or the Brick's own Wi-Fi), SSH stays off, unless
the page's **SSH over Wi-Fi** is on, which lets a key alone sign in, on every
address, the cable's too. On the Brick, turn Wi-Fi off to sign in with the
password over the cable.

The page's **SSH over USB** is on with Developer Mode. Off, nobody signs in
over the cable, in a game and over a port too, until you turn it on again.

On the R36S (and the R36S Plus, R36H, R46H and RGB20S), whose USB port powers
an adapter rather than waiting for a computer, **SSH over USB** is off as it
ships. On, the port stays a computer's for as
long as the handheld is on, through games, restarts and a power-off, so SSH
over the cable is there with no File Transfer open, and a computer plugged
in gets the same question as on the Pixel 2. While it is on the port powers
nothing: no Wi-Fi adapter, DAC or Link Cable on it (it says so as you turn
it on). Use a USB-A to USB-C cable from the computer. With no Wi-Fi seen
while it is on, **MENU > Connections > Wi-Fi** and the home of a card with
no games say **Turn off SSH over USB first**; A on that row opens the switch,
and B brings you back to Wi-Fi. A page that needs the cable to another handheld
([Share Games](#share-games), [Multiplayer](#multiplayer)) asks **Turn SSH Off**: **Turn Off** turns the
switch off and the page goes on, and **B** leaves it on and goes back. It
stays off after; turn it on again with **SSH** in Quick Settings or on this
page. Developer Mode turned off turns it off too.

On a development image (one built with the developer's key, whose SSH
starts at boot), **Developer Mode** (MENU > System) keeps the
link on whenever a computer is plugged in, with no question, so
`ssh root@` and the handheld's cable address, with the developer's key,
always works (`tools/cable-host` prints the address of each handheld on the
computer's cables). It is on by
default, and kept on the card as `.userdata/pixel2/developer` (`brick` on the Brick), which the
system reads at boot. A release image never turns the link on at boot,
whatever that file says.

**Developer Tools**, the last row of **MENU > System** while Developer Mode
is on, holds pages for looking inside the handheld, in English on every
handheld. L1/R1 go round its groups, A opens a page, and in a page L1/R1 go
to the group's next one; B goes back. **Y** on any page saves a snapshot:
the page's values as text and its picture, in the card's `Developer`
folder. Nothing on a page changes the handheld unless **A** asks first.

- **Buttons and Input** shows the handheld's 3D model. **A** starts a test,
  and only then are the keys read: every key you hold presses down on the
  model and lights, the sticks lean the way you push them, and the model
  turns to show a shoulder or a side key you press (a side key held with a
  shoulder turns it three quarters toward that side, tilted back, so both
  show); each shows what the
  kernel sent (its evdev code, 1 down, 0 up, 2 a
  repeat, and the time held); nothing opens, nothing changes and no chord
  fires. Hold **B** for five seconds to stop, a ring filling round it (a
  short B is tested like any key); ten seconds with nothing pressed or
  held stops it too.
  **POWER** pressed is shown and does nothing; held, it turns the handheld
  off as always. MENU+START held a second (**Force Quit**) still goes Home.
- **GPIO** lists every line the handheld's device tree names (its keys,
  the headphone jack's, the charger's, the motor's and the lights'), each
  with its direction and its state now, 1 for active (a key held reads 1),
  read twice a second; Left/Right
  filter them, A shows a line's facts. It only reads.
- **Hardware Check** buzzes the motor once at the level chosen, and walks
  the lights: each one white alone for a second, in order.
- **Screen** shows test patterns on the whole screen (color bars, greys, a
  checker, each color, a tearing bar), Up/Down changing them and
  Left/Right stepping the backlight for the test; B puts it back.
- **Sound** plays a tone (440 Hz, 1 kHz, a sweep or noise) on the left, the
  right or both sides, with where the sound goes and the volume.
- **Power and USB** shows the battery's level, its current now and its
  average over the last 20 seconds on one row, with its voltage and
  whether it charges (from a DC charger too),
  every charger and power line the kernel has, the USB port's role and 5 V,
  what is plugged in and the temperatures.
- **Clocks** shows the CPU's, the GPU's and the memory's clocks live, each
  step they have and the one they are on.
- **Memory and Card** shows the memory used and each program's share; A
  measures the card's read speed (it only reads).
- **Network** shows the cable and Wi-Fi, what the USB port is doing (a host
  and what is plugged in, such as a Wi-Fi adapter, or a gadget and what is
  at its far end), zyperos.local and SSH, the default route's gateway and
  the DNS servers; A checks the internet.
- **Logs** shows zyperos.log as it grows, the kernel's log, the crash
  reports and the last restart; a long line goes on under itself, so
  nothing is cut. Up holds a log still, and **START** saves the log pack
  into the `Developer` folder.
- **Design System**, **Glyphs**, **3D Model** and **Text** show ZyperOS's
  colors with their contrast, its type, its motion and a gallery of every
  Zyper, each with the place he is used; this handheld's button glyphs;
  the handheld's 3D drawing, turned by hand with each key lit; and every
  string in each language, the ones too wide for a row marked.

On a wide screen such as the Smart Pro's, a page's readout stands beside
its rows. A line too long for its place slides to show its end.

### A USB pad or keyboard

From 1.1.3, on the Pixel 2, the R36S and its family, the G350, the Brick and the Brick
Pro, a pad or a keyboard on the USB port moves the shelf and every menu
beside the handheld's own buttons, from the moment it is plugged in. Pull it
out with a button held, and the button is let go.

In games it plays as player 1 together with the handheld's own buttons, its
sticks as sticks where the game's system has them. It plays in ports and
PICO-8 the same way, a pad plugged in while they run too. On a handheld with
no sticks of its own, plug the pad in before you open a port that needs
sticks: a pad that comes later has its buttons and d-pad at once, its left
stick is the d-pad, and its sticks work from the port's next start. A friend
can play player 2 on it: **Multiplayer** has it as
[USB Controller](#a-usb-controller).

- **Pads.** Xbox pads and the ones that speak their protocol, PlayStation's
  and most that call themselves a gamepad. **A** is the button with an A on
  it, on a Nintendo pad too, and the cross on PlayStation's. The left stick
  is the d-pad on ZyperOS's screens, and the guide button is MENU, in games
  and ports too: with a volume key it is the brightness. Two pads plugged in
  are one player.
- **Keyboards.** The arrows move, **X** is A, **Z** is B, **S** is X, **A**
  is Y, **Q** and **W** are L1 and R1, **E** and **R** are L2 and R2,
  **Enter** is START, **Backspace** is SELECT, **Esc** is MENU, and **-** and
  **=** are the volume, as its own volume keys are. While the on-screen
  keyboard is open, the letters, digits and symbols type there, as on a US
  keyboard: Enter is done, Backspace deletes, Escape cancels, and Left and
  Right move the cursor.
  In games it plays with the same keys. A port reads the keyboard itself, so
  there the keys are what the port makes of them.
- **What does not work.** Pads over Bluetooth: USB only. A Switch Pro
  Controller on the Brick and the Brick Pro, which have no driver for it. And
  joysticks whose buttons have numbers and no names, since nothing says which
  one is A. On the Pixel 2, the clicks of a pad's sticks do nothing in a port.
  A few ports that cannot use ZyperOS's own pad look for the USB pad
  by themselves, and may take it as a second one.
- **POWER is the handheld's own.** Nothing plugged in turns it off or locks
  it, a keyboard's power key included.

## System Update

<img align="right" width="360" src="../res/readme/update.png" alt="MENU > System Update: 0.1.0 to 0.1.1, System and ZyperOS, A Download, B Back">

**MENU > System Update** keeps ZyperOS up to date over Wi-Fi. It looks each time Wi-Fi connects and once a day, and Zyper tells you once when there is something new. Its page shows the two versions and what's new in full, scrolling with up and down; **A** downloads, checks and installs it, and **Restart Now** starts the new version. The download goes on in the background while you play, with a mark in the top corner showing how far it is, and Zyper tells you when it's ready to install. Auto Off waits for it, and if Wi-Fi drops or the handheld turns off, it goes on from where it stopped once Wi-Fi is back. Only the files that changed download, each one checked against a list signed with ZyperOS's key. It needs 25% battery, or the charger.

**Update Channel**, the row right under System Update in **MENU > System**, says what it offers: **Stable**, the releases alone, as it ships, or **Test**, the release candidates too, the test builds that come before a release. **Test** asks first (**Switch to Test**), since a test build may have bugs, and your logs help fix them; **Stable** comes back at once. Stable never offers an older version, so after a test build, updates come again with the first stable release newer than it. While it is on Test, **About ZyperOS** shows the row too.

A new version starts on trial: if it doesn't start, the handheld goes back to the one before by itself. A system that cannot even be loaded is tried one more time, and then the other one starts in the same start; System Update says which version did not start. If no system on the card starts, the handheld turns itself off. That is in the card's boot files, so it needs a card written, or updated with **Update ZyperOS**, by ZyperOS Installer from 1.1.3 on. **Y** rolls back one version by hand. A card installed with two 512 MB system slots, which new installs have, updates the system itself too, written to the slot that isn't running. A card from before the slots, or with smaller ones, gets updates of ZyperOS, and a new system for it comes with a fresh install from the ZyperOS Installer.

System Update does not change the card's boot files: the boot loader, its scripts and the lines for each board. On the R36S and the handhelds that use its card, some fixes are in those files, such as 1.1.3's for a screen that stays dark at low brightness and for the sound, the picture or the light of some clone boards. **Update ZyperOS** in ZyperOS Installer brings them, and keeps your games, your saves and the board you chose. The release's notes say when a version has such a fix.

Without Wi-Fi, **Update ZyperOS** on [the File Transfer page](#the-file-transfer-page) installs a new version over the USB cable, with the same checks.

With no network and no browser at hand, **ZyperOS Installer** on the computer puts the update on the card over [Flash Drive](#plugging-into-a-computer): start Flash Drive, open the installer, choose the handheld's Flash Drive and **Update over Flash Drive**. It copies the version your handheld's Update Channel offers into one folder on its card, checked against the release's SHA256SUMS; **Eject Flash Drive** on its last page ejects the drive. Nothing else on the card changes, and no password is asked. ZyperOS starts again, a message says the update is on the card, and **MENU > System Update** shows **A Install**, then **A Restart Now**, with the same checks as over Wi-Fi. The Flash Drive's screen says so too: "To update, open ZyperOS Installer on the computer."

<br clear="right">

## PortMaster

<img align="right" width="360" src="../res/readme/portmaster.png" alt="Install PortMaster: its crane icon, PortMaster's version, what it is, and the download's bar at 9.8 of 24 MB">

[PortMaster](https://portmaster.games) is the port store Linux handhelds share: PC games made to run on them, such as Stardew Valley and Celeste, each with what it needs. ZyperOS installs the official PortMaster app, as muOS, Knulli and ROCKNIX use it.

On the Ports shelf, PortMaster's entry has a cover of its own, drawn for ZyperOS in its pixel style for the light and dark themes: a dock crane lowering a game cartridge onto a stack of shipping containers. It is the same cover before and after the install, on Favorites too. The entry says **Install** until PortMaster is on the card. **A** opens its page, and **Install** downloads PortMaster's latest stable release from its GitHub over Wi-Fi (a USB Wi-Fi adapter on the Pixel 2), about 24 MB. ZyperOS checks it against the size and checksums PortMaster and GitHub publish, then unpacks it into `Roms/Ports`. Nothing goes in place until all of it checks out, so a cut-off download leaves no half-installed PortMaster. Then **A** opens it, from the page or the shelf, like any port, and PortMaster updates itself from then on. No Wi-Fi on the handheld: see [PortMaster without Wi-Fi](#portmaster-without-wi-fi).

Its first start unpacks its own files and downloads its catalog of ports, which takes a few minutes. Pick the ports you want in PortMaster; they are on the Ports shelf when you leave it. A port you have as a zip (from 1.1.3): put the zip in `Roms/Ports` with File Transfer, Flash Drive or a card reader, and ZyperOS installs it by itself, with a line at the top of the screen as it starts and as it is done. It needs PortMaster on the card, and no Wi-Fi. The zip is removed once the port is in. One of a port that is already there is left alone, so nothing of yours is written over, and so is one that is no port or has no room on the card; ZyperOS says so once. The zip needs the port's `.sh` file and its folder at the top, or both in a folder called `ports`. Many ports of commercial games need the game's own files from a copy you own, and PortMaster says which and where they go: [the File Transfer page](#the-file-transfer-page) sends them from a computer to the port's folder, under **ROMs > Ports**, over Wi-Fi or the USB cable. Ports copied from another system's ports folder run too. They need PortMaster on the card: **A** on a port without it opens PortMaster's page, which says so.

**Ports on the second card.** On a handheld with a second card slot, PortMaster can keep its ports on the second card: turn on **Use for PortMaster** in **MENU > System > Storage**, on the second card's tab, or set **Install Ports On** to **Second Card** on PortMaster's details (**X** on its entry). They are the same setting, kept for each card. PortMaster then installs, updates and removes ports in the second card's `ports` folder, and lists the ports on that card. PortMaster itself, its settings and its runtimes stay on the system card, and so do the ports already there: they still play from the Ports shelf. With the second card out, PortMaster uses the system card.

When a port runs, ZyperOS steps aside to give it the memory, puts its own PortMaster settings for the handheld in place, and keeps the volume keys and **POWER** working. PortMaster is not part of ZyperOS: it comes from the PortMaster team, under the MIT license.

**Memory for big ports.** Every handheld keeps a swap in its own memory, compressed (zram), half the memory's size: about 490 MB on a 1 GB handheld. When a big port fills the memory, the pages used least are compressed and kept, where the port would otherwise be closed for lack of memory. While the memory is not full it costs nothing, and a game runs as it would without it; when it is full, compressing takes some of the CPU. A port that sets up a zram swap of its own does so over it, and the swap is back at the next start. [Download logs](#sending-the-logs) says the memory and the swap on the **Memory** line of its `about.txt`.

If PortMaster closes with an error, ZyperOS says so when it comes back, with the line of PortMaster's log that tells what went wrong, and offers **Reinstall**. **Reinstall PortMaster** is also on PortMaster's details (**X** on its entry). It puts a fresh copy of PortMaster's latest stable release on the card: your ports, their saves, the runtimes and the themes you downloaded stay, and PortMaster's own settings start over. Before each start, ZyperOS also removes a PortMaster list or settings file that a cut-off write left half-written, so PortMaster makes it again instead of closing as it starts. A port whose `port.json` leaves something out no longer keeps PortMaster from opening either: ZyperOS puts the PortMaster team's own fix for it into the stable release, which does not have it yet.

**Graphics.** Press **X** on any port to open its details. **Default** means the port uses its own graphics settings. The cursor skips this row when you cannot change it. This applies to ports with save states, ports that cannot use Vulkan on your handheld and handhelds without ZyperOS's Vulkan for ports. You see the same row for a port on the second card or in Favorites or Search.

**Vulkan.** From 1.1.3, most ports can use **OpenGL** or **Vulkan** on the GKD Pixel 2, the R36S family and the BatleXP G350. Press **Left**, **Right** or **A** on **Graphics** to change the renderer for the next start. The handheld remembers your choice for that port. A port has no choice when it is a 32-bit program, needs OpenGL ES 3 or opens in a window system of its own (Weston). On the TrimUI Smart Pro S, only FNA games such as Celeste have the choice, and OpenGL is the start of every port.

A port that has Vulkan of its own, such as Grand Theft Auto: San Andreas, draws with it. An FNA game, such as Celeste or TMNT: Shredder's Revenge, draws with Vulkan through ZyperOS's FNA3D. Every other port keeps its OpenGL, and ZyperOS turns that into Vulkan. This can be slower than OpenGL. Try it when a port has wrong pictures or runs slowly, and keep what works best.

Celeste starts with Vulkan on the GKD Pixel 2. Its title screen ran at 38 frames per second with Vulkan and 28 with OpenGL. On the R36S, OpenGL was faster at 44 frames per second, compared with 30 for Vulkan. Every other port with this choice starts with OpenGL unless you change it. Vulkan gave no speed increase in TMNT: Shredder's Revenge. It used about 100 to 170 MB more memory in these two games. On the R36S, Grand Theft Auto: San Andreas ran faster with Vulkan than with OpenGL.

If Vulkan shows no picture, ZyperOS switches the port back to OpenGL. If the port closes before its first picture, ZyperOS starts it again immediately with OpenGL. If you leave a black screen, the port uses OpenGL the next time. A message on the shelf says "Starts with OpenGL now". The **Graphics** row also shows **OpenGL**.

**OpenGL.** A port draws with OpenGL ES or with desktop OpenGL, whichever it was made for. From 1.1.2, on the GKD Pixel 2, the R36S (and the handhelds on its card) and the BatleXP G350, a port that asks for desktop OpenGL gets it from the handheld's GPU, as on other systems for these handhelds; before, it got OpenGL ES in its place, and a port that draws with desktop OpenGL could not start. The TrimUI Brick, the TrimUI Smart Pro and the TrimUI Smart Pro S have their GPU maker's closed driver, which has OpenGL ES alone: there, a port that needs desktop OpenGL starts only when it brings its own (many PortMaster ports bring gl4es, which draws desktop OpenGL with OpenGL ES).

From 1.1.3, on the GKD Pixel 2, the R36S (and the handhelds on its card) and the BatleXP G350, Stardew Valley draws with the handheld's own OpenGL in place of the gl4es it brings, which takes less of the GPU for the same picture. Every other port keeps the one it brings.

On those with a 640 x 480 screen it also draws its light and its rain in one step: in the rain the town runs at 37 frames a second on an R36S, where it ran at 31, with the same picture. It is made for version 1.6.15.24356 of the game without mods. Any other draws as it did.

**A port that needs PortMaster says so.** Press **A** on one while PortMaster is not on the system card, and the page that installs PortMaster opens, with the port's name ("Stardew Valley needs PortMaster to run."). Install it there, then start the port again. With no network the page names the two ways to get PortMaster: connect to Wi-Fi, or add it to the card with ZyperOS Installer ([PortMaster without Wi-Fi](#portmaster-without-wi-fi)). A PortMaster folder that another system left on a second card does not count.

A port that closes as it starts says why over the Ports shelf when ZyperOS knows it (from 1.1.3): a library or RetroArch it needs and ZyperOS does not have, too little memory, a file that could not be read, a crash. **Report a Bug** is on that message where a report can help. A port that does not start usually says why in its own log too, `log.txt` in its folder under **ROMs > Ports**: a library, a runtime or a screen size it lacks. [Download logs](#sending-the-logs) carries it for the ten ports that ran last, with PortMaster's own log, so you can send it without taking the card out. When a port's first start sets itself up (converting its textures or patching its game files), the setup's own log goes in beside it too, where the step that failed is told.

**Runtimes.** Many ports run on a runtime, a file PortMaster downloads as it installs them (Mono, Godot, DotNet). From 1.1.3, a port that needs one that is not on the card gets it at its start, over Wi-Fi: PortMaster's window says which one, its size and how far it is, and the port goes on when it is there. That covers the few ports whose list leaves out a runtime their setup needs, such as Hotline Sanzu, a runtime that was deleted, and one a cut download left half-written. With no Wi-Fi, or no room on the card, the window names every one that is missing, and the port's game files stay as they are. A runtime copied from a computer to `Roms/Ports/PortMaster/libs` on the first card works too. And when a port's setup fails, PortMaster's window says so; with some ports it said the setup was complete, and the game did not start.

<img align="right" width="320" src="../res/readme/ports-controls.png" alt="Controls over a port: the d-pad, A, B, X, L1/R1 and START+SELECT as its README says them">

**MENU** over a port, or over PortMaster, pauses it under the same in-game menu as in any game, with its **Game**, **Display** and **Controls** tabs: **Game** has **Continue** and **Quit**, back to the Ports shelf; **Display** has **Screen Colors**; **Controls** has **All Controls**. **X** quits from any tab, as in every in-game menu. The game stops where it is and nothing you press in the menu reaches it. **All Controls** reads the port's own files: what its README says each button does, the keyboard key each button types for it (its gptokeyb keymap), the buttons that work in every port (**MENU**, **MENU** then **X** to quit, the volume keys, **MENU + VOL** for brightness, **SELECT + START**, PortMaster's own way to end a port, and **POWER**), and, last, what its PortMaster entry says to copy where. Over PortMaster it lists PortMaster's own buttons: **Up/Down** move, **L1/R1** a page, **A** chooses, **B** goes back, **X** filters the list, **Y** uninstalls a port. **Quit** ends the port, its helpers and the runtime it mounted, then the shelf comes back. On every handheld that has ports.

**Save states of ports.** From 1.1.3, on the GKD Pixel 2, the R36S (and the handhelds on its card) and the BatleXP G350, a port that ZyperOS has been tried with has **Save** and **Load** in the in-game menu, with the same slots as a game, and **Undo Load** after a load. **Quit** and **POWER** save it too, so **A** on the shelf goes on where you left it, and **Y** starts it from the beginning. A save takes a few seconds, as it holds the port's whole memory. When a port cannot be saved at that moment (it is loading, or plays a video), the menu says why, and nothing changes. A port that ends in another way (its own menu, **SELECT + START**, a crash) starts from the beginning the next time, with the saves it made itself; the state from before is still in **Load**, as **Auto**. If it cannot be saved when you choose **Quit** or press **POWER**, the screen says why and lets you go back to it first. When you start one from the beginning and end it, or when a state cannot be loaded at the start, **Undo Load** brings back the game from before, so a short new start never costs you a long old game. **Undo Load** keeps what it goes over too: choose it again to come back. As for J2ME games, a state is made for the ZyperOS it was saved on and loads only on the card that made it, so save in the port itself as well before an update, and Sync leaves these states out. A port without the two rows keeps its own saves alone.

<br clear="right">

### PortMaster without Wi-Fi

A handheld with no Wi-Fi (or no adapter for it) installs PortMaster from a file on the card instead: PortMaster's own **full installer**, `Install.Full.PortMaster.sh` from [PortMaster's releases](https://github.com/PortsMaster/PortMaster-GUI/releases/latest), about 660 MB. It carries PortMaster and the runtimes most ports need (Mono, Godot, the JRE and others), so many ports start without a download too. Put it on the card in one of two ways:

- **ZyperOS Installer:** choose **Add or manage games**, then **PortMaster** on the **Add Files** page. The installer downloads the file from PortMaster's latest release, checks it against GitHub's checksum, keeps it on your computer for the next card, and copies it to `Roms/Ports/PortMaster-offline` on the card, read back and compared. A new card has no place for it until its first start: after **New Install** with games added later, start the card in the handheld once, then insert it in the computer again and choose **Add or manage games**. With games added now, **PortMaster** on Add Files copies it in the same install.
- **By hand:** download `Install.Full.PortMaster.sh` (not the `x86_64` one, which is for PCs) on a computer, and copy it, under that name, into a folder `PortMaster-offline` in `Roms/Ports`: with [File Transfer](#the-file-transfer-page) (**ROMs > Ports**, make the folder, upload the file) over the USB cable, or with the card in the computer. `Install.PortMaster.sh` (PortMaster alone, 24 MB) and `PortMaster.zip` (with its `PortMaster.zip.md5` beside it) work too.

Then **Install** on PortMaster's page works with no network, and says it installs from the PortMaster file on the card. ZyperOS reads the file as data and never runs it: it checks the file is whole (its size and the MD5 its own header gives), takes PortMaster and the runtimes out of it, checks PortMaster again, unpacks it into `Roms/Ports` with ZyperOS's own settings for the handheld, and puts the runtimes in `PortMaster/libs`. A file that is cut short or damaged is refused with nothing installed: copy it again. While the file is in that folder, **Install** and **Reinstall** use it even with Wi-Fi on. It stays on the card after the install, so a **Reinstall** works with no network too; delete the `PortMaster-offline` folder (File Transfer can) to get the room back, about 660 MB, and **Install** downloads again. PortMaster itself needs a network for its catalog of ports and its own updates; ports you copy to the card yourself run without one.

## Apps

Apps are programs and games made for ZyperOS itself, each one file, each in a box of its own that keeps it to its own folder. They are new in ZyperOS 1.1.3, and they open on every handheld. The reports from real handhelds so far are about our own apps: Files, Books and Limit Test. Nobody has tried any app on a real TrimUI Brick, Smart Pro or Anbernic RG35XX SP yet, and on a GKD Pixel 2 only an early test version ran. [Every feature on every handheld](feature-matrix.md) says, in the row App store, where that was tried on a real one. Where the system cannot start apps, the Apps page says "Apps are not ready on this handheld yet."

**The Apps shelf** is on the home just before MP4, on a handheld whose system starts apps, once the card has an app. A card with no app has no Apps shelf. On a handheld that does not start apps yet, Apps is on the home too, and **A** on it opens a page that says so: "Apps are not ready on this handheld yet."

- Each app shows its icon, its name, and under the name what it is ("Puzzle game"), and how long you have played it. **START** steps the shelf between Covers, Grid and List, as on any shelf.
- **A** opens it. It starts as a port does: ZyperOS steps aside, **MENU** pauses it under the in-game menu with **Continue**, **Quit** and its **All Controls**, and when you quit you are back on the shelf, on the same app. It is on Recents, and its time counts in Play Time.
- **X** opens its **Details**: its version, its size on the card, who made it, what it asks for beyond its own folder with the maker's reason for each (rumble, the LEDs, the internet, a folder of the card), its license, **Favorite** (**Y** too, from any row) and **Remove App**. Where the system has the store, an app from it has **Store Page** there in place of those facts, which its page lists (below).
- **Remove App** asks first. It takes the app and its saves off the card. A folder of your own files that the app used, such as `Books`, stays. **MENU > System > Storage** has Apps as a row, with each app's size, and **A** on an app there removes it the same way.
- Under a name, **Broken** means the app's files on the card cannot be read: remove it and put it on again. **Stopped** means ZyperOS's catalog stopped that version, and it does not start; your saves stay. Where the system has the store, **A** on a stopped app says why and offers **Update** when the store has a safe version.

**Putting on an app of your own** is for people who make one: with [Developer Mode](#plugging-something-in) on, `zyper push` from the app SDK (`sdk/` in the repository, [docs/apps.md](apps.md)) sends a pack over the cable, and the shelf says **From the card** under it. Such an app has not been checked by anyone but you.

**The store** is the shelf's first entry, **Get Apps**, on a system that has it: one catalog of open-source apps, each built from its source and checked before it is listed.

- **L1/R1** turn its four tabs: **Games**, **Apps**, **Tools**, and **Installed**, which lists what is on the card. It opens on the first of them that has something. Up and Down move through the list, and the app under the cursor is beside it: a picture of it, its name, what it is and who made it, one line about it, and its size. An app your handheld cannot run (one that needs a stick, on a handheld with none) is not listed.
- **A** opens an app's page. Its one button is **A**: **Install** puts it on the card, a ring shows the download, and then it says **Open**. Left/Right step through its pictures, and Down reads on: what it is, what is new, what it asks for with the maker's reason for each, who made it, its license and its source. **X** on an app that is on the card, here and in the list, opens its **Details**: **Favorite** (**Y** too), **Open** while an update waits, and **Remove App**.
- **An app that asks for something** (rumble, the LEDs, the internet, a folder of the card) lists it before it installs, and waits for your **Install**. An app that asks for nothing installs at once.
- **Updates install by themselves** while the handheld is on Wi-Fi, never during a game and never over a phone's mobile data. An update that asks for more than the version you have waits: its page says **Update**, and it asks first. **Not Now** keeps the version you have.
- **With no internet** the store shows the list it last had, and a download that was cut short says **Paused** and goes on by itself when the internet is back. With no list yet it says how to connect, and gets the list by itself when the internet comes. When the catalog itself has no list yet, the store says **Nothing here yet**, and **A** asks again.
- **A stopped app** has its reason on its page, and **Update** gets the version that is safe.

## Files and Books

Two apps made by ZyperOS, from **Get Apps** on the [Apps](#apps) shelf. They run on a handheld that starts apps (see that section). Neither asks for the internet.

### Files

Files is a file manager: copy, move, rename and delete what is on your cards, on the handheld, with no computer. With a second card in, it shows both.

- **A** opens a folder, shows a picture, reads a text file and looks inside a zip. **B** goes back.
- **X** opens **Details**: **Copy**, **Move**, **Rename**, **Information** and **Delete**, and **Extract Here** on a zip. Where the handheld can send, **Send to a Handheld** is there too.
- **To copy or move,** choose it in Details, go to the folder it goes to and press **START**. While something is on its way, START says **Copy Here** or **Move Here**, and **Y** lets it go with nothing changed. START does not open its list until your hands are free. At the top of a card a file goes in a folder, so make one with **New Folder** first.
- **Y** selects several files at once.
- **START** has **New Folder**, **Search**, **Sort By**, **Hidden Files** and **Select All**.

Delete asks first, and it cannot be undone. When a name is there already, Files asks whether to keep both or replace it. A move to the other card takes the original off only after the whole copy is there.

**A** on an open text file edits it, a line at a time. **Save** is in START's list. The first save keeps the file as it was, and **Restore the Old File** brings it back.

ZyperOS's own folders, such as `Roms`, `Saves` and `Bios`, cannot be renamed, moved or deleted. Ports, and the games of a system whose games are programs, can only be changed with [File Transfer](#file-transfer) or a card reader.

### Books

Books is a book reader. Put your books in the `Books` folder at the top of the card, and they are on its shelf with their covers. It reads EPUB and FB2 books, and plain text and HTML files. [File Transfer](#file-transfer) has `Books` as a place of its own, so books can go there over Wi-Fi or the USB cable. Four classics come with it: Alice's Adventures in Wonderland, The Adventures of Sherlock Holmes, Dom Casmurro and Don Quijote.

- **R1** and **L1** turn the page, and **A** goes to the next one. **R2** and **L2** go to the next chapter and the one before.
- **X** opens **Details**: **Text**, with the size of the text, the typeface, the line space, the margins and a light or dark page; **Bookmark** for this page; **Contents**; and **Search**.
- **START** opens the contents, with your bookmarks and Search on tabs beside them (**L1** and **R1**).

On the shelf, **START** changes the view, **Y** sorts, and **X** opens a book's Details: **About This Book**, **Finished** and **Delete**, which asks first and takes the file off the card.

It keeps your page in every book, also when you play a game or turn the handheld off. It does not open PDF files, comics or books locked with DRM, and it cannot show books in Arabic, Hebrew or Hindi yet. Audiobooks play in [MP4](#mp4).

## Changing discs

A game on more than one disc, a PlayStation or Dreamcast game, or a Saturn
game on YabaSanshiro Beehive, with an `.m3u` in a folder of its own or beside
its discs (the shelf then shows the `.m3u` alone, not each disc), has a
**Disc** row in the in-game menu: MENU, the Game tab, just under Quick Slot.
Its value is the disc in the tray, by the name the emulator gives
it, or "Disc 2 of 3" when that name is too long for the row. **Left** and
**Right** (or **A**) pick the next or the last disc, going round: Left on disc 1
is the last disc. The game sees the lid open, a new disc go in and the lid
close, as it would on a console, so when it asks for disc 2, change the disc,
choose **Continue** and the game goes on. A game on one disc has no Disc row,
and neither has a system whose emulator has no disc tray.

ZyperOS keeps the disc that was in when you left the game (from 1.1.3). The
next start has that disc in, also when the game starts from its own save and
not from where you left it. To go back to disc 1, change the disc in the menu.
To start a game over from another disc, as you would with Gran Turismo 2's two
modes, change the disc and then choose **Reset** in the same menu. **Y** on the
shelf starts a game over when it has a place to go on from, and puts disc 1 in.
An `.m3u` that has other discs now, or the same ones in another order, starts
with disc 1 too.

## Multiplayer

See [ZyperNet multiplayer](system/zypernet.md) for a comparison of the four ways to play on each system.

In a build with Multiplayer, select a game and press **X**.
Open **Multiplayer** to start a new game with a friend.
You can also open **MENU > Game > Multiplayer** in a supported game.
Read the new game prompt before you leave your current game.

* For two handhelds, choose **Two Handhelds**. Then choose **Host** on one and **Join** on the other.
  A guest can also open **MENU > Connections > Multiplayer** without a game.
  Choose **Wireless** on both. The host makes a wireless network of its own for the match, so you need no router and no password.
  Your home Wi-Fi comes back when the match ends.
  The guest sees the handhelds near it, each with its name and the system of its game. **A** on the right one joins it, and the match starts.
  For a USB data cable, choose **USB Cable** on both handhelds.
  If a handheld asks **Turn SSH Off**, choose **Turn Off**: SSH over USB uses the same port.
  A guest without the game gets a copy for the match alone. It is gone when the match ends.
  Only share games that you have permission to share.
  Anyone with a ZyperOS handheld near you can join a host that waits. The host sees the name of the one that joined.
  Sync, Share Games, Private Network and SSH over Wi-Fi stop until your own Wi-Fi is back.
  On NES, SNES, N64, GB, GBC and GBA, a match between two handhelds stops any active screen share.
  Volume, brightness and mute work on each handheld during the match.
  Press **MENU** to pause. Both games stop, and the other handheld shows **The other player paused**.
  The menu is the one of every game, with Quick Settings on **SELECT**.
  You can change the shader, the display, the buttons and the other settings of your own handheld.
  Gray rows do not work in a match: Save, Load, Quick Slot, Reset, Cheats and Core Settings are some of them.
  Choose **Continue** to go on, or **Quit** to end the match. On the other handheld, **X** ends it too.
  To leave at once, hold **MENU** and **START** for one second.
  A match waits when its link breaks, for example when the cable or a Wi-Fi adapter comes out, or you walk too far away.
  Both games stop at the same moment. After two seconds both handhelds show **Link lost** and the time that is left.
  Put the cable or the adapter back in, or go near the other handheld again. The game goes on by itself when the link is steady.
  After two minutes the match ends. **X** ends it sooner.
  A Game Boy game of your own asks you then what to do next ([Link Cable](#link-cable)).
  A handheld that is off cannot come back into the match.
* For Nintendo DS, choose **Two Handhelds** or **Phone or Computer**.
  For a browser, use a trusted Wi-Fi network, a hotspot or a computer on the USB cable.
  Scan the QR code. Alternatively, open the address on the handheld. On Wi-Fi, enter the Game PIN.
  On Wi-Fi, the code opens a page on `zyperos.com`. The handheld asks once whether it can reach that page.
  Without internet, the code opens the handheld's own page.
  The usual address is `http://zyperos.local`. Press **Y** for the IP address.
  The host approves a temporary copy. The browser connection uses no encryption.
  The guest can keep the copy. The phone shows the game title, transfer progress and verification status.
  The browser runs Player 2's DS.
  The browser does not need a game file from the guest.
* The DS game starts two seconds after both players connect and verify the game.
  Press **A** to start immediately. Press **B** to cancel.
  Open local wireless in the game on both devices. Create a game on one and join on the other.
  Use a mode that supports two cartridges. This build does not support Download Play.
* On the phone, tap the screen button beside **Player 2**.
  **Standard** puts the pad beside or below the game.
  **Overlay** puts transparent controls over the picture.
  **Screen Only** hides the pad. To restore it, tap **Screens** and select **Standard** or **Overlay**.
* For DS screen layouts on the handheld, press **MENU** and then **R1** for **Display**.
  Choose **Screens** for the layout, **Swap Screens** for the order or **Stylus** for the pointer.
  In the browser, tap or drag on the DS touch screen.
  In Single, swap to the touch screen first. The MIC button simulates blowing into the DS microphone.
* On NES, SNES, Nintendo 64, GB, GBC and GBA, choose **Phone or Computer** or **USB Controller**.
  The pages are the same as for Nintendo DS.
  NES, SNES and Nintendo 64 games use two controllers on one console.
  GB, GBC and GBA games use two linked consoles.
  The phone shows the second screen. A USB controller uses the handheld display.
* On GB and GBC, **Two Handhelds** is the Game Boy's [Link Cable](#link-cable): each player has their own game and their own save.
* On Nintendo DS, each player who has the game plays from their own in-game save, and progress in the match stays in it.
  The game starts again for the match, so save in the game first.
  A guest without the game plays a temporary copy with no save. A browser has no save.
* Every other match uses temporary saves. They do not change your regular saves.

See the [mode map](../tools/zypernet/MULTIPLAYER.md) for limits and checks.

### Nintendo 64 multiplayer

Choose a game with a two-player mode. Use a `.z64`, `.n64` or `.v64` file, or a ZIP with a compatible game.
Each match has two players. Nintendo 64 has no **Take Turns** option.

- For two handhelds, choose **Two Handhelds**. Use **Wireless** or a USB data cable.
- To add a phone to a running game, open **MENU > Game > Multiplayer > Phone or Computer**.
  The phone can show the game while the handheld uses hardware graphics.
  If the phone cannot receive a picture, use its controls and watch the handheld.
- For a fresh game, press **X** for **Details** in the library.
  Select **Multiplayer > Phone or Computer**. This starts a temporary ParallelN64 session.
- For a second controller on a supported handheld, select **Multiplayer > USB Controller**.

On the handheld, use **L2** for Z with the default controls.
Hold **SELECT** and press **X**, **A**, **B** or **Y** for C up, right, down or left.

On the phone, move the analog stick a short distance for fine control.
Release it to return to the center. Use the D-pad and the four yellow C buttons separately.
You can hold Z and a face button while you steer.
See the [keyboard and gamepad controls](../tools/zypernet/STREAMING.md#nintendo-64-controls).

## Player 2

Who plays the game's second player: nobody, your own buttons (**Take
Turns**, for a game played in turns, the players passing the handheld),
a friend on a controller plugged into the handheld, or a friend on their
phone or on a computer, with nothing to install.

All of it is in **MENU > Game > Multiplayer**, on every system. The list has
only what the game and the handheld can do. The row says who has player 2:
`Off`, `Take Turns`, `USB Controller`, `Waiting` (a browser can join, nobody
plays yet) or `Connected`.

### Invite a friend

This suggestion applies to NES, SNES, Nintendo 64, GB, GBC, GBA and Nintendo DS.
At each ordinary launch, ZyperOS looks for signs that the game supports two players.
If it finds one, it shows **Multiplayer** and **A friend can play** for four seconds.
Press **MENU** during the message to highlight **Multiplayer**.
Press **A** to see the choices.
You can also open **MENU > Game > Multiplayer** later.
From the game list, press **X** for **Details**. Then select **Multiplayer**.

ZyperOS checks the player count in your library. It also recognizes Fetch on SNES from the cartridge header.
Some Game Boy Advance and Nintendo DS games request multiplayer during play.
A request that arrives by the first visible game frame can trigger the message at startup.
ZyperOS remembers a later request for that game in your local library.
The message can then appear the next time you start the game. It will not appear midway through play.

Opening **Multiplayer** cancels a pending message for this run only.
ZyperOS skips the message during multiplayer. It sets no limit per system and ignores the old reminder settings.
The message does not guarantee that the game will work with another player.
You can try **Multiplayer** even when no message appears.

Choose **Two Handhelds** to play with a second ZyperOS device.
A guest without the game can open **MENU > Connections > Multiplayer**.
The host shows what to choose on the other one.

During solo play, ZyperOS pauses the game while you choose a connection.
The page says what the match does to your game and your saves, before the press that starts it.
Press **B** to cancel setup. You can then return to your solo game.
A match uses separate temporary saves. GB and GBC on two handhelds use your own ([Link Cable](#link-cable)), and so does Nintendo DS.
Choose **Phone or Computer** for a browser. Use a trusted network.
A browser as the Nintendo DS guest needs a copy of the game. The host must approve it.
**Devices Connected** means the devices can communicate.
Both players must then open local wireless in the game.
One player hosts the in-game match. The other joins.
Press **MENU** on the handheld to see the reminder again.
On the phone, open **Screens**.
See [Multiplayer](../tools/zypernet/MULTIPLAYER.md) for connection options and save behavior.

### Take Turns

<div align="center"><img src="../res/readme/multiplayer-turns.png" width="420" alt="Multiplayer's Take Turns page over a paused game: the game, one handheld for the two players, and the keys to go on with the game or to stop"></div>

On every handheld, in a game of a system that had a second controller (NES,
SNES, Genesis, Master System, SG-1000, TurboGrafx-16, Atari 2600, 5200 and
7800, ColecoVision, Neo Geo, Arcade, MAME, PlayStation, Saturn, Sega CD,
32X, 3DO, Neo Geo CD, MSX2, Vectrex and TIC-80), the handheld's buttons can
be player 1 and player 2 at once. A game that takes turns (Super Mario
Bros., a golf game, a puzzle game with two players) then hears player 2 on
the same buttons: pass the handheld at each turn, with nothing to press.

1. Open **MENU > Game > Multiplayer**.
2. Select **Take Turns**. The game goes on with it at once.
3. To stop, open **Multiplayer** again, select **Take Turns** and press **B**.

Left and Right on the **Multiplayer** row turn it on and off too. Releases
before this one named it **Same Buttons**.
The next game starts with **Take Turns** off.

For GB, GBC and GBA, use two linked consoles.
To play from your own GB or GBC save on two handhelds, see [Link Cable](#link-cable).

### A USB controller

On a handheld that reads [a USB pad or keyboard](#a-usb-pad-or-keyboard), a USB controller normally controls player 1.
Connect the controller. Then open **MENU > Game > Multiplayer > USB Controller**.

- In a game of a system in the list above, and on Nintendo 64, the controller is player 2 at once and the game goes on.
- On GB, GBC or GBA, ZyperOS asks first and starts a temporary linked match.
  The handheld shows both screens.

Nintendo DS has **Two Handhelds** and **Phone or Computer**, and no controller.
To give the controller back to player 1, open **USB Controller** again and press **B**.

The next game starts with the controller on player 1.
If you disconnect it during play, ZyperOS keeps your choice.
A notice says
**Player 2** left the game, and joined it when the controller is back. A
friend's browser wins here too: starting it gives the controller back to
player 1 (a pop-up says **USB Controller** over **Player 1**), and while the
browser is on, USB Controller cannot be chosen. USB controllers only, and a
keyboard counts as one; two plugged in are one player.

### A friend's phone

A friend can use a phone or computer as player 2 without an app.
The handheld controls player 1. Use **Sound** on the phone to switch its audio on or off.
For Nintendo 64, see [Nintendo 64 multiplayer](#nintendo-64-multiplayer) for phone controls and video.

<div align="center">

<table>
  <tr>
    <td align="center"><img src="../res/readme/multiplayer-hotspot.png" width="320" alt="Multiplayer's Phone or Computer page on the handheld's own network: a QR code, the network's name and its password, and the keys to go on and to stop"><br><sub>On the handheld: scan to join</sub></td>
    <td align="center"><img src="../res/readme/play-phone.png" width="150" alt="The play page on a phone held upright: Player 2, Sound and Picture at the top, the game's picture, SELECT and START under it, then a large d-pad and B and A in pixel art, low on the screen"><br><sub>On the phone</sub></td>
    <td align="center"><img src="../res/readme/play-phone-side.png" width="330" alt="The play page on a phone on its side: the picture the whole height in the middle, SELECT and the d-pad at the left, START, B and A at the right"><br><sub>On its side</sub></td>
  </tr>
</table>

</div>

In an NES, SNES or Nintendo 64 game, open **MENU > Game > Multiplayer > Phone or Computer**.
On GB, GBC and GBA the pages are the same, and ZyperOS asks before it starts a temporary linked match.
Select how the friend connects:

| | |
|---|---|
| **Wi-Fi** (the handheld joined your home Wi-Fi, say) | the page shows a QR code, the address and a four-digit **Game PIN**. The friend's phone or computer is on the same network: the phone's camera on the code opens the game at once, and a browser that opens the address asks for the PIN first. **Y** shows the IP address, for a browser that does not find the name. The handheld stays on its network, the internet too. The PIN is new for each game, and the same all game, so the friend's page comes back by itself after you stop and start it |
| **Hotspot** (a Wi-Fi adapter in, on the Pixel 2 and the R36S; always, on the Brick, the Smart Pro and the RG35XX SP) | the handheld makes its own Wi-Fi network, as File Transfer does with no network around, and shows its QR code, the network's name and its password. The friend points the phone's camera at the code and joins; the game opens on the phone by itself, in its sign-in sheet. If it does not, the page's next code opens it, or the address beside it. The next code comes once a phone has joined the network, or when you press **A** |
| **USB Cable** | a computer on the cable: the link comes up, as USB File Transfer's does, and the page shows the address to open on the computer (`http://zyperos.local`, say; **Y** shows the IP address). Windows 10 has no driver for the link, as for USB File Transfer. Use a USB-A to USB-C cable from the computer on an R36S |

The list starts on the way you last used on that network, and on **USB
Cable** while a computer is on the cable. A way that cannot be used says
why, for example with no Wi-Fi adapter in, and you can select another one.

When the friend's browser is in, the page shows both devices for two
seconds and the game goes on. **A** goes on at once.

- **B** on the code page stops it. The handheld's network goes, and Wi-Fi comes back as it was.
- **MENU** goes back to the game and leaves it waiting. Your friend can still join while you play.

Each time the menu closes while nobody has joined, a notice over the game
says **Multiplayer** over **Waiting**, so you never forget that it waits.
Open **Phone or Computer** again to see the code, or to stop it with **B**.

The browser wins: starting it turns Take Turns off (back in the game a
pop-up says **Take Turns** over **Off**), and while it is on, Take Turns
and USB Controller cannot be chosen, on the list or with Left and Right
on the row.

On a hotel or guest network, phones often cannot reach each other, and the
friend's page never opens: press **B**, select **Hotspot**, and your friend
scans that code instead. To go back, press **B** and select **Wi-Fi**; the
page waits a few seconds for the handheld to join the network again.

A notice
says **Player 2** over **Joined the game** when the friend's browser starts
to play, and **Player 2** over **Left the game** once it has been gone five
seconds, the row saying `Connected` until then. A phone whose link drops
for a moment and comes back by itself was never gone, and nothing is said.
A phone that just goes quiet (it walked out of range) is let go after five
seconds of silence, so its notice comes about ten seconds after it went.
The game's end stops it too, however it ends: quit,
POWER, a crash. The handheld's network goes, and Wi-Fi comes back as it
was. If it stops by itself (the handheld's network, the Wi-Fi network it
was on or the page's server went away), a notice says **Multiplayer** over
**Stopped**, and you can start it again from the list.

**What the friend sees** is the game's picture, as large as the screen
takes it, and the system's pad under it. An NES game has the d-pad at the
left, **B** and **A** at the right, and SELECT and START over them. A Super
Nintendo game has **Y**, **X**, **B** and **A** as a diamond, where its own
pad has them, and **L** and **R** as two bars over the pad, each as wide as
the half under it. Several fingers at once work, a thumb can roll from one
key to the next, and the place between two keys holds both: B and A, or Y
and B for a run and a jump. In Chrome on an Android phone a press
gives a short vibration (not with the phone on silent, and not in the
phone's sign-in sheet, which cannot vibrate: open `10.42.1.1/play` in
Chrome for it). An iPhone has no way to do that for a web page. Nothing
zooms the page: a double tap on the pad is two presses, and a double tap
or a pinch anywhere else does nothing. Turned on its side, the picture
takes the whole height, with the pad's halves either side. The page speaks
the handheld's language and wears the handheld's theme, light or dark with
its accent and corners, whatever the phone is set to. At the top it says
**Connecting**, **Player 2**, **The game is full** (someone else is player
2; it keeps trying, and takes the place when it is free), **The host
stopped Player 2** (you stopped Player 2 and the game goes on) or **The
game ended**. After **The host stopped Player 2** the page keeps trying: on
the cable and on a Wi-Fi network it plays again by itself when you start
Player 2 again. On the hotspot the network's password is
new each time, so the friend scans the new code first. A browser that
opened the address by hand on a Wi-Fi network shows four boxes for the PIN
on the handheld's screen first; After five wrong PINs in all, from
anyone on the network, the handheld takes no PIN, and its own page and the
friend's say so: the code still works, or stop it with **B** and start it again for a new
PIN. A friend who is already playing plays on.

On a computer the keyboard is the pad, and the bar names the keys:

| | |
|---|---|
| **Arrow keys** | the d-pad |
| **Z** | B |
| **X** | A |
| **Shift** | SELECT |
| **Enter** | START |

The keys are the letters printed on them, on any keyboard layout.

**Sound**, at the top right, is the game's sound on the phone. It starts
with your friend's first touch, as a browser allows none before. Beside the
handheld you hear both, the phone a moment later: switch one of them off.
The phone remembers its switch for the next game. An iPhone set to silent
makes no sound here either.

**Picture**, beside it, off: for a friend who watches the handheld and uses
the phone only as a pad. Zyper sleeps where the picture was, and the pad
stays where it is. Switched on again, the picture is back at once.

The page needs a recent browser (Safari 16.4 or Chrome 103 and later): an
older one says it is too old to show the game. A button left held never
stays held: the page lets go of everything when it is hidden or loses the
focus, and the handheld lets go of player 2's buttons a second after the
page stops saying them (a phone that locked, or walked out of range). A
friend who leaves the page, with Back or for another site, frees player 2's
place at once, so coming back is never told the game is full; Back brings
the game back.

The page's server listens only on the handheld's address on that link,
not on the address of another network the handheld's Wi-Fi may be on, and
no other site can show the page inside its own.

A game controller paired with the phone or the computer does not work yet.
It needs the page over HTTPS, which comes with a later update.

## Link Cable

On two handhelds, a Game Boy or Game Boy Color game can be linked as by the
Game Boy's link cable: trade and battle in Pokémon, or play Tetris against
each other. Each player has their own game and their own in-game save, and what
you trade stays.

It is in **MENU > Game > Multiplayer > Two Handhelds**. Until 1.1.2 it had a row of
its own, **Link Cable**, with a four-digit code. The code is gone.

Both handhelds need the same ZyperOS version. If they differ, the guest says
**Update ZyperOS on both handhelds** ([System Update](#system-update)).

1. Save in the game on both handhelds.
2. On one handheld, open **MENU > Game > Multiplayer > Two Handhelds**.
   Choose **Host**, then **Wireless**.
   It waits, and says what to choose on the other one.
3. On the other handheld, open its game and do the same with **Join**.
   It lists the handhelds near it, each with its name and the system of its game.
   Press **A** on the right one.
4. Both games go on, linked. Use the link in the game as with a real cable (in
   Pokémon, the Cable Club).

The page says what happens to your game before you start. The link plays on
Gambatte. A game that runs on mGBA starts again on it from your in-game save, and
the page says **Save in the game first**. Your choice of core stays as it is.

Two editions can link (Pokémon Red and Blue). Open your own edition first, then
choose **Join** from its menu. A guest who joins from **MENU > Connections**
plays their own copy of the host's game from its save, or a copy for the match
alone when they have none. That copy is gone after the match, and it has no save.

Each handheld makes or joins the network by itself. A Pixel 2, an R36S and the
others with no Wi-Fi of their own need a Wi-Fi adapter for **Wireless**.

**With a USB-C cable instead:** choose **USB Cable** on both handhelds, and join
the two with one USB-C to USB-C cable. One of the two gives the other one power
for as long as they are linked, so its battery goes down faster. Two R36Ses
cannot link on a cable. A Smart Pro, a Smart Pro S and an RG35XX SP link by
**Wireless** alone: their ports are no USB host.

Once linked, both players open the game's own two-player mode. If one is there
first, its page says **Waiting** until the other one is there too, and then the
game goes on by itself. **MENU** and **X Quit** work meanwhile.

While two games are linked, neither can rewind or go in slow motion: the other
one would not go with it, and a trade would break. The two games run in
step, so while a menu is open on one, the other's game is paused too. It says
**The other player paused** and goes on when that one's does.

If the link breaks (the cable or a Wi-Fi adapter comes out, or one of you walks
too far away), both games stop. After two seconds both handhelds show **Link lost**
and the time that is left. Put the cable or the adapter back in, or go near the
other handheld again, and both games go on by themselves where they were. **X**
quits meanwhile.

If the other player ends their game, or the link is not back in two minutes, the
game here stays held, before it reads anything from the missing link, and asks
what next. Above the question stands **The other player left** when that
one ended the game, and else **Link lost**:

- **Link Again** joins the two again. Choose it on both handhelds. The game goes
  on where it was. **B** is Link Again.
- **Keep Playing** lets the game go on without the other one, as a Game Boy
  with no cable in. Some games stop or go wrong then: one that waits for the
  other's next byte stands still, and one that sends gets nothing back.
- **Quit** ends the game.

A handheld that lost its power cannot come back into the link, so the other one
asks after the two minutes. The game's end stops the link, however it ends, and each
handheld's Wi-Fi comes back as it was. Nothing is saved to the Wi-Fi list.

## Sync

Sync keeps your saves, your save states and the settings you choose the same
on your handhelds, your phone and your computer. It runs on
[Syncthing](https://syncthing.net): your devices talk to each other
directly, encrypted from end to end, with no server and no account. It is
off until you turn it on, in **MENU > Connections > Sync**. It needs a
network: a Pixel 2, an R36S or a G350 needs its Wi-Fi adapter in (or a
phone's USB tethering); a Brick's, a Smart Pro's and a Smart Pro S's Wi-Fi
is built in.

**Two handhelds.** Put both on the same Wi-Fi and turn Sync on on both.

1. On one: **Sync > Devices > Add a Handheld**. It lists the handhelds near
   it with Sync on; choose the other one with **A**.
2. Both show the same six digits. If they match, press **A** on each.
3. Both say **Paired with ...**. From now on they find each other on any
   network, at home or away.

**A computer or a phone.** Install Syncthing there (on a phone, Syncthing for
Android). Then on the handheld: **Sync > Devices > Add a Phone or Computer**.

To keep all of them in one folder, do this first in Syncthing on the computer:
**Actions > Settings > General > Edit Folder Defaults**, and set **Folder
Path** to a folder such as `~/ZyperOS`. From then on every new folder goes
there, ZyperOS's and any other. Folders that sync already stay where they are.

1. It lists the devices running Syncthing it finds: on the same Wi-Fi, and
   any that asks to connect already. Each shows its name (or its address)
   and the first seven letters of its ID; on the computer, **Actions > Show
   ID** shows its own. Choose it with **A**.
2. The handheld shows its own name and the first seven letters of its ID.
   In Syncthing on the computer, choose **Add Device** when it asks about
   your handheld (or **Edit** if it is there already), open **Sharing**,
   tick **Auto Accept** and **Save**: every ZyperOS folder comes at once,
   and any new one later.
3. Once the computer connects, the handheld shows the first letters of
   its ID. Check them on the computer (**Actions > Show ID**) and press
   **A** if they match: only then does the handheld share its folders.
4. The handheld says **Linked with ...** once the computer takes the
   folders.

Not on the same Wi-Fi: choose **Pair From Away** under the list. The
handheld shows its ID as a QR code; in Syncthing there choose **Add Remote
Device** and scan it (press **Y** to see it as text, to type it). Once the
computer reaches the handheld, over the internet, the handheld asks: press
**A** (Accept).

A computer that is always on keeps the newest saves for handhelds that are
off. Every handheld paired with that computer is added to the others by
itself, and shows on **Devices** as **Through** the computer until they
meet.

**What syncs.** **Sync > What Syncs** has a switch for each: Saves, States,
Favorites and Play Time, Theme and Look, Sounds and Music, Language and
Clock, Game Options and Cheats, and BIOS are on; Wi-Fi and Accounts (your
saved networks and their passwords, your RetroAchievements and ScreenScraper
sign-ins) is off. What belongs to one handheld's hardware never syncs: the
display, the sticks' calibration, the lights, brightness and volume,
hotkeys and button maps, shaders, the battery, USB.

**BIOS.** The card's **Bios** folder goes to your other handhelds, so a
game you left on one goes on on the other: a Nintendo DS resume made with
BIOS files does not load on a handheld without them, and the other way
round. A BIOS file only one handheld has is copied to the others; a file of
a wrong size is never sent, and a good one replaces it; when two handhelds
have different good files of one name (a DS's **firmware.bin**, with its
owner's name and language), the one already shared stays and the other is
kept with the older copies. A BIOS file you delete on one handheld stays on
the others. If a DS game's resume still cannot load, the game starts from
its own save and says so: **Made on ... with other BIOS files**.

A memory card that all of a system's games share is in this folder too: Neo
Geo CD's is one file, `Bios/neocd/neocd.srm`. It goes to your other handhelds,
and Sync does not ask about it: if two handhelds each wrote theirs, one stays
and the other is kept for 30 days in `Bios/.stversions/neocd`.

**Status** on the Sync page (and Sync's row in MENU) says **Up to date**
when every device you sync with was reached and has everything. If one was
not reached, it says when it last synced, and after a few minutes it names
the device: **Den PC: not seen** (Devices says when it was last seen). **Sync Now** makes the handheld
look at every folder at once and try to reach every device that is not
connected; the row says **Checking...** until that is done.

On **Devices**, each connected device says **Up to date**, or how many
files are still to send or to get; one that is not connected says when the
handheld last saw it (**Seen 3 h ago**).

**When.** A game's save is sent as the game ends, and a newer one is
fetched before a game starts: the loading picture says **Getting your newer
save from ...**, or **Getting BIOS files from ...** (press **B** to play
with what you have). If the handheld cannot find out whether a newer one is
there, it says **Checking ...** for a few seconds, then the game starts with
the save you have. Sync never runs
while a game runs, and waits off the charger under 5% and while the
handheld is hot. The top bar shows two arrows while files move, and keeps
them in orange when a sync was cut short (the Wi-Fi lost), until it
finishes: wait for it before you pick up the other handheld.

**Two saves of one game.** If you played the same game on two handhelds
while they could not reach each other, the next start asks which save to
play: both, newer first, with where and how long each was played. The other
one is kept for 30 days. An arcade game's settings and high scores are part
of its save here: they go with the one you pick.

**Older copies.** A save that is replaced or deleted on one device goes to
the folder's `.stversions` on the others. No copy stays there longer than 30
days. Of copies made close together only one stays, the older: one each 30
seconds for the first hour, one an hour for the first day, then one a day.
The save you did not pick is there too, for all of the 30 days, with its time
in the name twice: give it the game's own name to play it again. Look there
too when a game starts with **The game's save failed**: the file the game had
stays on that card beside the save, its name ending in `.srm.unread`, and
what you save from then on is sent as always.

Remove a handheld that you no longer use from Sync.

**Where the files are**, as your computer sees them: a folder for each
system's saves (**Game Boy Advance**, on the card `Saves/Game Boy
Advance`), the cores' own save folders as they are (a PSP's
`Saves/PSP/SAVEDATA`), and **ZyperOS States** (the card's
`.userdata/shared/.zyperos`) with **ZyperOS Cores.txt** beside them: a
state loads only in the core that made it. When you turn Sync on, it copies
each game's save from `Saves/` into its system's folder, and the game uses
that one from then on; the one in `Saves/` stays as it was.

**Delete Game** with Sync on deletes only the game, its cover and its video:
its saves and states stay, here and on your other devices. A port goes whole,
with its save states: they are never sent to another device.

## Private Network

With Private Network, your handheld and your other devices can reach each other
from any Wi-Fi, not only the one at home. For example, a computer at work can
open File Transfer and send a game to it. On the same Wi-Fi you do not need it.

It works with **Tailscale** and with NordVPN's **Meshnet**, one at a time. Both
are apps that join your own phone, computer and handheld in a private group
over the internet. Nobody else is in it unless you invite them. You use your
own account; ZyperOS adds no server and no account of its own, is not part of
either app, and gets nothing from them.

It is off until you sign in, in **MENU > Connections > Private Network**, where
you first choose the app you use. To change from one to the other, sign out
first.

If you use neither, first make an account with one of them and sign in to its
app on your computer or phone. In NordVPN, turn Meshnet on too. **Y** on that
first page shows these steps, with a code for this page.

**Signing in to Tailscale.** Your phone can be on any network.

1. Press **A**, and scan the code with your phone.
2. Sign in on Tailscale's page, and choose **Connect**.
3. The handheld says **This Handheld Is Connected**, and the name your other
   devices see.

On a computer, open the address under the code instead. **Y** has two more
ways, which most people never need. **Auth Key** is a key from Tailscale's
settings, typed on the handheld: good for a handheld you set up for somebody
else. **Own Server** is for people who run Headscale: type its address, and the
code opens that server's page. With `http://` in front, the handheld cannot
tell your server from another one that answers in its place, so use that only
on a Wi-Fi you trust.

A sign-in to Tailscale ends after 180 days at most. Then nothing connects, and
the row says `Sign in again`. To keep it, open the handheld's menu on
Tailscale's **Machines** page and choose **Disable key expiry**.

**Signing in to Meshnet.** Have the handheld and your phone on the same Wi-Fi.

1. Press **A**, and scan the code with your phone.
2. On the page that opens, follow its steps to make an access token in your
   Nord account, paste it and press **Join**.
3. The handheld says **This Handheld Is Connected**, and the name your other
   devices see. If another device does not list it yet, open Meshnet on that
   device.

**Added a device to Meshnet,** or took one off it? Open the Private Network
page once, so the handheld sees it. With Tailscale it sees it by itself.

For Meshnet on a computer, open the address under the code and type the PIN;
that page is not encrypted, so use it only on a Wi-Fi you trust. **Y** types
the token on the handheld instead. A token can last 30 days or have no end.
When one ends, the devices it already knows still connect, and the row says
`Sign in again`.

**The mark in the top bar,** three joined dots left of the Wi-Fi's, shows it
is connected. It is faint while it connects or waits, and red when it could
not connect or needs you to sign in again; the row in MENU says which.

**What it reaches.** Only what you open: File Transfer while its page is up,
and SSH, for developers, while it is on. File Transfer then shows two
addresses: the one for this Wi-Fi, and **From another Wi-Fi**. Open that one on
your computer or phone, with Tailscale or Meshnet on there. Sync does not need
Private Network: paired devices find each other from any Wi-Fi without it. It
does not hide or change the handheld's other internet use.

**In a game it stops**, and goes on when you leave the game, so it costs no
speed there. It also waits while the battery is under 5%, while the handheld
is hot, and with no Wi-Fi.

**When it cannot connect on a Wi-Fi.** On a Wi-Fi whose own addresses are the ones your private network uses, the handheld cannot connect there. The row says **Needs another Wi-Fi**, and its page says **Private Network cannot work on this Wi-Fi. Use another one.**

**Turning it off.** Press **X** on this handheld, the first in the row: its
details name the account, where the service says it. **Turn Off** keeps the
sign-in. **Sign Out** takes the token or the key off the card
and the handheld off your network. Signed out with no network, after the
sign-in ended, or just before the power goes, the handheld can stay listed
there: remove it in the Meshnet page of any of your other devices, or on
Tailscale's **Machines** page.

**Who can read it.** The card has no lock, so anybody who holds it can read the
token and the handheld's key, as they can your Wi-Fi's password. If you lose
the card, sign in to your Nord account on the web, open **NordVPN** and revoke
the token there, and remove the handheld from Meshnet. With Tailscale, remove
the handheld on its **Machines** page.

ZyperOS is not made, checked or supported by Nord Security or Tailscale Inc.

## Share Screen

Share Screen shows your handheld, live, in the browser of a phone or a
computer on the same Wi-Fi: the home, the menus and whatever you play, with
its sound. Nothing to install on the other screen. It is on every handheld;
on the TrimUI Smart Pro S and the Anbernic RG35XX SP it is new, and one tester of
1.1.3-rc.1 on each said that it did not work. It is off until you turn
it on, in **MENU > Connections > Share Screen**, in the middle of a game
in **MENU > Display > Share Screen**, or from its tile in
[Quick Settings](#quick-settings).

**Before you start.** Choose USB Cable, Wi-Fi or Hotspot. The last row,
**Hide Sensitive Screens**, starts On for each share. Viewers see a card
and hear silence when you open a private ZyperOS screen. This includes
the code for joining the share.

To show those screens, select **Hide Sensitive Screens** before you choose
a connection. Read the warning. **Cancel** keeps them hidden. If you choose
**Show All Screens**, everyone who watches now or joins later can see
passwords, PINs, sign-in codes, private photos and what you type. They can
record it on their device. To change this choice during a share, stop
sharing and start again. This setting does not change **Record Screen**.

**To watch.** Point a phone's camera at the code on the handheld's screen:
the page opens and shows the handheld. On a computer, type the **Address**
into a browser. Then enter the four digits of the **Code**. On Wi-Fi the
number comes first. A second line shows the local name when available.
With two handhelds on one Wi-Fi, one name can be `zyperos-2.local`.
Include the port if the handheld shows one, such as `:81`. Some
Android phones do not open a name that ends in `.local`; the code they scan
has the number. Tap **Sound** on the page to hear it. Up to four screens can watch at once.

**With no Wi-Fi around.** Choose **Hotspot** as the way: the handheld makes its
own network, as for [Wi-Fi File Transfer](#wi-fi-file-transfer-with-no-network),
and shows a code, the network's name, its password and the PIN. Point the phone's
camera at the code and join the network. The page opens by itself, in the phone's
sign-in sheet: type the PIN. The sheet is a small browser. If it shows no
picture, open the address on the handheld in Safari or Chrome. A computer joins by the name and the password, and then opens
the address.

**On a TV.** On a TV with Google Cast, or one with a Chromecast in its HDMI
port, choose the TV in the list that Share Screen opens. The TV must be on, and on
the same Wi-Fi. The picture and the sound go to it, a moment behind your
hands; the handheld plays the sound too, and you can turn its volume down: the TV
stays as loud.
**Phones and Computers** on the TV's page shows the code, so a browser can watch at the
same time. A TV whose remote opens something else ends the share. Choose only a TV
that you know: ZyperOS cannot tell whether a device that calls itself a TV is one.

**With a recording.** One of the two runs at a time. While you record, A on
Share Screen says so; press A again to stop the recording and share. The
recording is saved, and is in Album. While it is being saved, the browser
shows a card for a moment.

**While you share.** Press B to close the page and keep sharing.
The box in the top right corner shows how many people watch. The line
around the box moves up when someone joins and down when someone leaves.
With UI Sounds on, two notes go up for a join and down for a departure.
Viewers who turn on Sound can hear them too. If ZyperOS
cannot send whole pictures in time, it sends smaller ones and tells you. On the
TrimUIs a heavy game may run slower while you share. Share only on a
Wi-Fi that you trust: the page and its code are not encrypted on their way, as
with Wi-Fi File Transfer.

**In a port.** The share goes on into the port and back out of it, with the
same code. Viewers see all that a port shows, also what you type in it. A few ports
cannot be shown: the other screen says so, and the picture is back when you leave
the port.
A share to a TV ends when a port or an app starts, and so does a share over USB
Cable or Hotspot.

**To stop.** Open Share Screen again and press A. A share also stops by itself
when the Wi-Fi goes away, when you open the card on a computer as a USB drive,
and when the handheld restarts, goes dark on the charger or under MENU's lock,
or is turned off. While somebody watches, it does not go dark by itself on the
charger. Start it again when you are back.
A share that nobody touches for an hour, on the handheld itself, ends by
itself, unless a film or music plays in MP4.

After 5 wrong codes the handheld shows a new one. If that happens three
times, only the code a phone scans works until you stop and start again.

## Share Games

Share Games copies games from one ZyperOS handheld to another, with their
covers and videos: to a friend's handheld, or to your own second one. The
games stay on yours too. Both need this ZyperOS, and nothing else: no
computer and no account.

It is on every handheld. It goes over Wi-Fi, with a USB Wi-Fi adapter in
where Wi-Fi is not built in, or over a USB-C cable between two handhelds that
can use the [Link Cable](#link-cable)'s: not the TrimUI Smart Pro, the Smart
Pro S or the Anbernic RG35XX SP.

**Send one game.** Press **X** on the game and choose **Send to a
Handheld** in its details. In a game, the in-game menu has it too.

**Send many.** Open **MENU > Connections > Share Games** and choose
**Send**. The shelf comes back with **Pick games to send** in the top bar.
Press **A** or **Y** on a game to pick it: a tick shows on its cover, and the
same button takes it off again. Pick on as many shelves as you like, up to 48
games; the top bar counts them and their size. **X** opens a game's details, as on
any shelf. **START** sends them. **B** on the home stops picking; with games
picked it asks first.

**Send To** lists the handhelds it finds, each by its name (`Brick 0C11`)
and the way to it. **X** opens **Details**: everything that goes, with its
size. Choose a handheld with **A**. It says **Asking Brick 0C11** until the
other one answers. If nobody is found, look at the other handheld's version:
Share Games is in ZyperOS 1.1.3 and newer, and an older one never answers. If
it says that the other one **has another ZyperOS version**, update both.

**On the other one**, on the same Wi-Fi, there is nothing to open: it only
has to show its home, not a game. A page comes up, **Games from Pixel 2
7F2A**, with a row for each game that comes and its size, and the room the
card has. Choose **Take Them**. The cursor starts on **Not Now**, so a press
by accident takes nothing. With a second card in, **Up** goes to a **Card**
row, and **Left/Right** pick the card the games go to. On the second card a game
goes into its system's first folder there, whatever folder it had on the
other handheld.

A line under the rows counts the games that are **already here**: that
handheld has the same game, or that game in another version. Nothing of them
is sent, and its copy stays as it is: Share Games never replaces a file. A
row can say why a game does not come:

- **No room**: the card is full before that game.
- **Not taken here**: that handheld has no place for it.

Then both show how much is in and the speed, the time left, and a row for each
game, with a tick on each as it lands. A game is on its shelf, in its system, as soon as it is
in.

**With no Wi-Fi network around.** On the one that receives, open **Share
Games** and choose **Receive**: it makes its own Wi-Fi network and shows a
code of four digits. On the one that sends, that handheld is on the Send To
list as **Its own network**: choose it, type the code on the number pad and
press **START**. Both need their Wi-Fi for this (a Wi-Fi adapter in, where
it is not built in). When they are done, each one's Wi-Fi is as it was.
Four digits are quick to type, not strong: nothing else
of the handheld answers on that network, and games still come only after
**Take Them**.

**With a USB-C cable.** Put one USB-C to USB-C cable between the two, open
**Share Games > Receive** on one and send from the other. There is no code
and nothing to choose: the other one comes up on the Send To list as
**USB-C cable**. One handheld powers the other while the cable is in, so
its battery goes down faster. It works between the same handhelds as the
[Link Cable](#link-cable)'s cable, not on a Smart Pro, a Smart Pro S or an
RG35XX SP. An R36S can only
give the power, and one of the two has to take it, so two R36Ses cannot
share over a cable: use Wi-Fi between them. With Developer Mode's **SSH over
USB** on, an R36S keeps that port for a computer: with no Wi-Fi the page asks
to turn it off first, and on Wi-Fi it says that the cable works once it is
off.

**What goes.** The game, with every disc and track of it, its cover and its
video. A BIOS file its system needs goes along when the other handheld
lacks it, as a row of its own (**PlayStation BIOS**). **Never a save or a
save state**: the other one starts each game fresh. For your own saves on
your own handhelds, use [Sync](#sync). PortMaster and MP4's music,
audiobooks and videos are not sent.

**Ports.** A port goes like a game, with its whole folder. A port is a
program, not a game file, and the page on the other handheld says so: **This
is a program. Take it only from somebody you know.** Most ports keep their
saves in their own folder, so those go with it. So does a login that a port
keeps there: send such a port only to a handheld of your own. A port that is
already there stays as it is, with its own saves. The other handheld starts
it once [PortMaster](#portmaster) is installed there. Not every port runs on
every handheld, and the page does not know that about a port. A handheld that
runs no ports, such as the RG35XX SP, says **Not taken here**. A port that
nothing on the card names a folder for cannot be sent.

**Stopping.** **B** on the page asks: **Keep Going** closes the page and the
games keep moving while you use the shelf, with a mark beside the clock
that fills as they go (**MENU > Connections > Share Games** opens the page
again); **Stop After This Game**, on the one that sends, lets the one on
its way finish; **Cancel Now** stops at once and deletes the half file that
had arrived. Files of a game that came whole before a stop stay, and when
you send that game again only the rest of it goes. The file a game starts by
is sent last, so a disc of several files that did not all come has no
**.cue** yet: send it again to finish it. If the two lose each other (out of range, the cable out), the
page says **Waiting for ...**: what arrived is kept, and it goes on by
itself when they are back, for ten minutes. A game cannot start while games
move: starting one asks **Not Now**, **Play After This Game** or **Cancel
and Play**. Share Games and File Transfer are never on at the same time:
close one first.

## Audio

Sound can come out of four places, and ZyperOS picks in a fixed order:

**a USB-C headphone adapter, then wired headphones, then Bluetooth, then the
speaker.**

A USB headphone adapter and a USB Bluetooth radio do different jobs. The
first takes sound directly. The second needs a connected audio device.
On a USB radio build, enable **USB Accessories** and connect a compatible
radio. Pairing just a gamepad leaves the audio output alone. The TrimUI
Brick, Brick Pro, Smart Pro and Smart Pro S have built-in Bluetooth.

A cable wins outright, in every setting. Someone who physically plugged
something in has said what they want more plainly than any menu can, and a
headset that merely happens to be connected has not said anything at all.

The **Audio Output** row has two positions rather than three. `Auto` follows
the rule above; `Speaker` refuses Bluetooth and nothing else - a cable still
works through it. There is no third "Headset" position because it would do
nothing `Auto` does not already do: `Auto` takes a headset whenever one is
connected, and neither setting can route to one that is not there. The row
shows where the sound actually went - `Auto (Wired)` - because `Auto` on its
own names a rule, not a place you can hear.

The **Audio Channels** row starts on `Auto`: mono on the Pixel 2's speaker,
which is one speaker, and stereo everywhere else - headphones in the jack, a
USB-C adapter, and the Brick's two speakers. The row says which it is making
now, `Auto (Mono)` or `Auto (Stereo)`, and plugging headphones in switches it
as the jack notices them. `Stereo` is stereo everywhere, the speaker
included. Mono is the two channels averaged, so it is never louder than the
louder of them and never clips.

The other choices are for anyone who hears with one ear. `Mono` plays
the two channels as one in both ears, so nothing a game or a song puts on one
side alone is lost. `Mono left` and `Mono right` put that sound in one ear
only, with the other silent, on headphones, a Bluetooth headset or a USB-C
adapter. On the speaker they play as `Mono`, since a speaker is not on one
ear. It covers games, MP4 and the menu music alike, and takes effect as you
change it.

The wired jack has its own volume range, not the speaker's. The two are about
9 dB apart, and the level is re-mapped the moment a cable goes in or out, so
plugging in mid-game does not arrive at nine decibels louder than you left it.

### Menu music

Music plays behind the shelf and the menus, never over a game, a port or MP4:
ZyperOS's eleven tracks, and your own. Yours go in `Menu Music`, a folder of
their own at the top of the card, beside `Music` and `Videos`: copy MP3 and Ogg
files there with the card in a computer, in Flash Drive, or on File Transfer's
page. Folders inside it play too, two deep (`Menu Music/Album/Disc 1/01
Song.mp3`), and a song you copy on plays once File Transfer closes. `Roms/BGM`,
where ROGUE OS and ZyperOS before 1.0.5 kept menu music, no longer plays: move
its songs into `Menu Music`. **MENU > Menu Music**:

| Row | What it is |
|---|---|
| **Music** | `On` or `Off`. `On` on a new device |
| **Volume** | 10% to 100%, under the system volume. `50%` to start |
| **ZyperOS Tracks** | `On`: ZyperOS's ten tracks play in the shuffle with yours. `Off`: yours alone. `On` to start. The row is there once you have music of your own; until then ZyperOS's tracks play |
| **Track** | `Shuffle`, which plays every track once before any plays again, or one track over and over, yours first, then ZyperOS's |
| **Song Pop-up** | `On` or `Off`: whether a message at the top says each new song's name on the shelf, and MP4's track when L2 or R2 moves it. `On` to start |
| **Playing** | the song playing; A goes to the next |

On the home and games shelves outside their Grids, **R2** is the next song and **L2** the one
before, back through the last 32 heard; after going back, R2 goes forward through
them again before anything new. With **Track** on one song, L2 and R2 move the
setting to the song before or after it in the list, which then plays over and
over. A press while the music is off, or quiet under a video snap's sound, is
refused with a sound. While MP4 plays behind the shelf the menu music is quiet,
and L2 and R2 move MP4 instead (below); with MP4 paused they are the menu
music's again.

Each time a new song starts on the shelf - by itself, by shuffle or by a press -
Zyper pops up at the top of the screen for two seconds with its name: the game or the
artist it is from above, from the file's own tags (ID3 in an MP3, the comments
in an Ogg), and the song's title below, or the file's name, tidied, when it has
no tags. A name too long for the panel scrolls, and the pop-up stays until it has
been read. It never blocks a button, and a menu, a game or MP4 puts it away. A
song that changes while a menu is open is not announced afterwards.

### Bluetooth

A paired headset reconnects by itself at boot and mid-session, and game audio
follows it without relaunching anything. The bond survives a reboot.

**Pairing is on the Bluetooth screen.** Put the headset in pairing mode, press
**Y** to search, **A** to pair and connect, **X** for more: **Forget** is there. The toggle at the
top turns the radio on and off. Connecting a headset there disconnects any
other, because choosing one is the point; a headset that reconnects by itself
never pushes another off.

Only devices that advertise a name are listed. A scan in an ordinary room finds
a dozen BLE beacons and somebody's television, and BlueZ names everything it
cannot identify after its own address - so the list would otherwise be
unusable. A device you have already paired is always shown, named or not.

**Forget means forget.** The bond, the ALSA PCM and BlueZ's cached copy of the
device all go. Scanning leaves a cache entry for everything in range, so
leaving the screen sweeps the ones you never paired with.

The one thing that matters underneath is the agent: headsets pair "Just Works"
and need `NoInputNoOutput`. With the default agent every attempt fails with an
authentication error that looks like a broken key, a broken chip, or broken
headphones, and is none of them.

**A headset paired now carries sound straight away**, a running game's
included.

**The menu music and the button sounds play on the headset too**, on the
shelf and in the menus, at the headset's volume like everything else, and the
FN switch on Mute silences them there as well. MP4, games and menus share one
connection, so you hear them all, and a game that runs fast leaves the music
and the menu sounds at their own speed.

**Ports and standalone PICO-8** use the same output as MP4 when they use
the default ALSA device. A port that selects its own sound device can bypass
the mixer.

**The volume keys control the whole mix.** When the Bluetooth connection
reports absolute volume, the keys set the headset's volume and its buttons
can move the handheld's level too. With a USB adapter and no confirmed
absolute volume, the handheld adjusts the audio before sending it. The
headset's buttons then control its own level separately.

**The headset's play, pause and skip buttons control MP4**, wherever you are,
a game included.

One thing behaves differently on a Bluetooth sink and is not a bug:

- **there is roughly 100-150 ms of latency**, from SBC, the radio and the
  headset's own buffer, so a button's sound comes that long after the press.
  That is what Bluetooth audio costs on any device and nothing here can tune
  it away.

If a headset goes away, the game keeps running. Once ZyperOS sees the
disconnect, the whole mix moves to the next available output. A failed
connection can interrupt audio and pause MP4. Check **Audio Output**
before resuming playback.

#### Bluetooth from a USB adapter

From 1.1.3 the Pixel 2, the G350 and the R36S and its family that take a USB
Wi-Fi adapter have Bluetooth headsets too, when the adapter has Bluetooth
beside its Wi-Fi: both work at the same time. **MENU > Connections >
Bluetooth** is there while such an adapter is in, and pairing is as above. The
headset you used last connects by itself when the adapter goes in or the
handheld starts. Each adapter keeps its own pairings on the card, and they
are not encrypted there. One adapter at a time, and headsets only: no pads and
no microphone. It has been tried on a G350, with an RTL8821CU and an RTL8723DU
adapter, and not on the others yet.

## Equalizer

**MENU > Sound > Equalizer** shapes the sound by its low, middle and high notes: the music and videos in MP4, the menu music, games and ports. It is the same row in **MP4's MENU**, so you can open it while a song or a video plays and hear each change as you make it.

The speaker and headphones each keep their own preset, `Off`, `Bass`, `Voice`, `Treble` or `Custom`, so the bass you like on headphones does not make the small speaker strain. The page shows the one in use now (**Speaker** or **Headphones**, which covers the jack, a USB-C adapter and a Bluetooth headset). **A** on it opens the presets, each with a picture of its curve, and you hear the one under the cursor before you choose it. Under it are five bands, `120 Hz`, `250 Hz`, `1 kHz`, `4 kHz` and `7 kHz`, each from -6 to +6 dB: change one and the preset becomes `Custom`, starting from the curve you had. `Off` on a new card, and `Off` is no filter at all, so nothing changes until you choose a preset.

While the page is open, MP4 keeps only a little sound waiting, so a step is heard in under a tenth of a second, and each gain moves over 20 ms, so a step never clicks. A boost that takes a loud song past full scale is bent gently rather than cut. Ports get the equalizer on a system that has its plugin; a port that plays straight to the hardware keeps its own sound.

## Improved Speaker

**MENU > Sound > Improved Speaker**, under Equalizer, makes the handheld's own speaker sound fuller and clearer. A handheld's speaker is tiny: it plays no bass, rings in the low mids and is dull at the top. A tuning made for that one speaker takes away what it cannot play, evens out what it can, and holds the level steady so nothing clips.

It is `Off` until you turn it on, on a new card and after an update, because it changes how loud the speaker is. Left, Right or **A** turns it on and off, and you hear the change at once, so it is easy to compare.

- **Only the speaker.** Headphones on the jack, a USB-C adapter and a Bluetooth headset are never changed, whatever the row says.
- **Only where a tuning was made.** A handheld with no tuning for its speaker has no row. The TrimUI Smart Pro and the Anbernic RG35XX SP have one.
- **With the Equalizer, not in place of it.** Your Equalizer preset is applied first and the speaker's tuning after it.
- **What it covers:** games, ports and standalone emulators, the music and videos in MP4, and the menu music. Not the interface's own sounds, not apps, and not a port that opens the sound chip by itself.

A tuning is a small text file, and making one for another handheld is described in [speaker tuning](speaker-tuning.md).

## MP4

Home shows **MP4** by default, even on a blank card. Press **A** to open it.
After the scan, **No media yet** means the player found no supported files.
Copy files to **Music**, **Videos** or **Audiobooks** on the system card.
MP4 does not scan the second card. Press **MENU** and select **Rescan Folder**.
Press **B** on the empty screen to return to **MP4** on Home.

With media, MP4 Home shows the selected song, book,
or video and its saved position when it has one. **Left** and **Right**
change the item. **A** plays or resumes it. **X** opens the show's episodes,
the book's files, or **Up Next** for the current song. **Y** shuffles music
videos when you have them.

Press **Down** for **Music**, **Videos**, **Audiobooks** and **Search**.
Only available categories appear. A card with only videos also gives direct
access to its shows and films. **B** returns to the previous selection.

**SELECT**, then **A** on the Quick Settings song tile, opens MP4 home.
If a file is playing or paused, the shortcut opens **Now Playing** first.
Press **B** to return to MP4 home. Press **B** again to return to your
previous screen.

### Browse music and clips

**Music** opens a row of album covers. Use **Left** and **Right** to
browse. **L1** and **R1** switch between **Albums**, **Artists** and
**Music Videos**. Only tabs with media appear.

- **A** opens an album or artist. An artist with one album and no other
  songs opens that album directly.
- **X** plays the selected album or artist. **Y** shuffles all your songs.
- On **Music Videos**, **A** plays a clip. **X** opens **Up Next**.
  **Y** shuffles only clips.
- Press **Up** or **Down** on Albums or Artists to open the music library.
  Select **Albums** or **Artists** to switch tabs. **B** returns to the covers.
- On a music video, **Up** or **Down** opens the video library.
  Press **Y** in the clip queue to shuffle the clips.

Add an optional `fanart.jpg` beside an album's `cover.jpg` for the large
background. Put `artist.jpg` in the artist's folder for a portrait.
PNG and JPEG files also work. Without a portrait, MP4 uses album artwork.

The browser uses your current **Player Look** and **Tape Style**.
**START** still changes the look while a song plays.

### Music library

- **Playlists** has **Favorites**, three lists ZyperOS keeps by itself
  (**Recently Added**, **Recently Played**, **Most Played**, fifty songs
  each), your own playlists, and **New Playlist**, which asks for a name.
  **X** on one of your own playlists renames or deletes it (its songs stay
  on the card), and on a playlist's page a song's details have **Move Up** and
  **Move Down**.
  With songs in the card's **Menu Music** folder, a **Menu Music** row plays
  them here too, so they need not be on the card twice.
- **Artists** opens the artist portraits. Select an artist to see their albums
  and **All Songs**. A single album opens directly when it contains all their songs.
- **Albums** returns to the covers. Each tab remembers the last selection.
- **Search** finds music and videos. Use **L1** and **R1** to switch between the results.
- **Songs** is every song on the card by title.
- **A cover** is the picture in the album's songs, or a `cover.jpg`,
  `folder.jpg` or `.png` in its folder. A picture up to 4096 pixels on a side
  is shown: a JPEG or a PNG, and also a GIF, a BMP or a WebP saved under one
  of those names. For a larger one, or a picture of another kind, MP4 draws
  the album's cover itself, as it does for an album with none.
- **An album** opens its page: the cover, the year, how long it plays, and its
  songs in the order they play, each with its number and its length. A on a
  song plays the album from there and opens Now Playing; on the song already
  playing it just opens Now Playing. **Y** shuffles the songs in the current list.

In **Songs**, **L1** and **R1** jump by initial.
**X on a song opens Details**: **Play Next** puts it right after the song that
plays, **Add to Up Next** puts it last, **Add to Playlist** adds it to one of
your playlists or to a new one, **Favorite** marks it, and **Go to Artist**
and **Go to Album** open its artist's and its album's pages. **Favorite**
makes the song a favorite, or no longer one; a favorite has a heart at its
row's end.

A playlist is a file: `Music/Playlists/<name>.m3u8`, a song a line, the way
music programs on a computer write them. Copy your own playlists there with
File Transfer and they show under Playlists (an `.m3u` is read too); the
ones made on the handheld open on a computer. A change made on the handheld
keeps what else your music program wrote in the file. The favorites are
`Favorites.m3u8` in the same folder.

The titles, numbers, lengths and years come from the songs' tags. MP4 reads
them once, behind the music, the first time it opens after music was copied
on, and keeps them on the card beside the covers; until a song is read it
shows by its file's name. A song with no tags keeps its file's and its
folders' names, as before.

MENU, anywhere in MP4, opens MP4's menu, with the rows that fit where you
are. **Player Look** and **Tape Style** come first wherever there are songs,
then **Sleep Timer**, **Equalizer** and **Lock Screen**, then **Album Art**
and **Get Lyrics** (below), **Rescan Folder** for music copied on while
the handheld was running, **Controls** for MP4's buttons, and **Quit** last. Video pages also have **Repeat**.

**Shuffle All**, the Library's last row, plays every song on the card in a
random order.

**Player Look** changes how Now Playing shows a song: **Cover**, the album's
cover large; **Cassette**, the look a new card starts with, a pixel-art tape that fills the screen, whose reels turn with the
song through its window, the next song rewinding it, the song and the album
on its label; **Vinyl**, a record in the cover's color turning at 33⅓ with
the cover as its label, its rings the album's songs and the tonearm's needle
on the one playing; **Classic**, a big clock over bars that move with the music,
and the album's tracks beside it; **Spectrum**, the music as 32 bars across
the screen under the cover. A on it opens the list, with the
look under the cursor playing in a small screen beside it; Left and Right
change it straight away. START on a song's Now Playing changes it too, one
look at a time. Paused, the bars come to rest. Books and videos keep their
own screen.

**Tape Style**, under Player Look while it is Cassette, picks the tape:
**Pinstripe** (to start with), **Cover Band**, **Ferric**, **Metal**,
**Clear**, **Red** or **Worn**. A opens the list with the tape playing in its
picture, and L2 and R2 on a song's Now Playing step round them: R2 the next
tape, L2 the one before.

Open **Up Next** to see the current queue. **Y** switches between shuffle and
the original order. The current song keeps playing. **X** opens song details.

**SELECT**, then **A** on the song opens MP4 from anywhere that is not a
running game: the shelf, every menu, and the in-game menu, where the game
waits paused underneath ([Quick Settings](#quick-settings)). Inside MP4 SELECT
is Quick Settings too, as you let it go, and **A** on the song there is Now
Playing, from any page while something plays or is paused. With START, SELECT
locks the screen instead (below). B goes back one screen: Now Playing to the page it was opened
from, a page to the one before, and MP4 home back to the previous screen. The exceptions are Wi-Fi File Transfer and a
Box Art fetch, which only keep working while they are on screen.

Albums go in `Music/`, a folder per artist and one inside it per album:
`Music/Radiohead/The Bends/01 Planet Telex.mp3`. A folder of
tracks straight under `Music/` is filed under its artist when its tags say
clearly who that is
(the album artist, or the artist every track agrees on), moving to
`Music/<artist>/<album>/` with its cover; one with no clear answer - a
podcast, a mix - stays an album of its own. Songs straight in `Music/`, in no
folder at all, are moved into `Music/Singles/` the next time the shelf is
read, a name already there getting " (2)", and Singles has a cover of its own
at `Music/.media/Singles.png` until you replace it. Now Playing shows the
picture a song there carries in its own file, and Singles' cover for a song
with none. Wi-Fi File Transfer
reaches `Music/` too, and albums sent that way are on the shelf when you leave
its screen. MP3, M4A, M4B, MP4, AAC, FLAC, Ogg, Opus and WAV play. Tracks play in
file-name order, and the number at the front of a file name is left off the
name shown.

**Audiobooks** go in `Audiobooks/`, in the same two shapes: an author's folder
with a folder per book, or a book's folder on its own. A book is one M4B or a
folder of files, which play in name order. A on a book goes straight to Now
Playing and carries on where you left it: its place is kept every thirty
seconds while it plays, whenever it pauses or moves to the next file, and when
the Brick turns off. B from there is the book's files, and A on one starts it
from its beginning. A book played to its end says Finished under its cover,
and A on it starts it over. Books always play in order, so on their Now
Playing, **Y** changes the speed. In **Audiobooks**, use **L1** and **R1** to jump by author. Press **X** to see the files without starting playback. A book's cover is the one its files carry, or the picture in its
folder: one named cover or folder, or the only one there.

**After a power-off.** If the handheld turns off while something plays -
the battery runs out, you hold POWER down, or you turn it off - MP4 opens by
itself at the next start, on Now Playing, paused at the same second: the same
song in the same album (in Shuffle All, the songs after it come in a new
order), the same book at its place and speed, the same video at its picture.
Press A to carry on. If a game was running too, the game comes back first,
with its menu up: press SELECT there, then A, for Now Playing, paused at the
same place. It keeps that place every thirty seconds while it plays,
and at once when the launcher turns the handheld off, so after a sudden power
cut it goes back at most half a minute. Something paused when the power went
stays where it is, and MP4 waits to be opened.

### Browse shows and films

**Videos** opens directly on the posters. If you have shows and films,
it opens **All**. Use **L1** and **R1** to switch between **All**, **Shows**
and **Films**. A card with only music videos opens the clip browser.
Press **Up** or **Down** for **Continue Watching**, **Shuffle Clips**, **Folders**,
**Recently Added** and **Search**. Choose a category to switch tabs in place.
Use **Left** and **Right** to browse the posters. **A** opens the
seasons or film details. **X** plays or resumes the selection directly.
In film details, press **A** to play or **X** for more actions.
**B** returns to the poster you selected.

For a show, put an optional `description.txt` and `fanart.jpg` in the
show folder, beside `poster.jpg`. For a film such as `Dawn.mp4`, use
`Dawn.jpg`, `Dawn.txt` and `Dawn-fanart.jpg` beside the video.
Use plain UTF-8 text for a short description. MP4 shows up to three
lines. It reads these files locally. It does not download plot summaries.

**Videos** go in `Videos/` on the card, in any folders you like. A film can go directly in this folder or in a folder of its own. A show is one card, whatever seasons it has: a folder with its episodes in it, `Videos/Planet Earth/01 From Pole to Pole.mp4`, or with a folder for each season, `Videos/Night Ferry/Season 2/Night Ferry - S02E01 - Back Ashore.mkv`. MP4 reads the season, the number and the title from the names: `S01E03`, `1x03`, `Episode 3` and numbers that run like a season's at the start all work, and what a download adds, such as `720p` or `x264`, is left out. Other videos outside a clip folder are films, each with its own card. Two shows with the same name have their years after it, from their folders: `Star Dock (1978)` and `Star Dock (2003)`. A folder named `Specials` comes last. A picture named like the film, `Where the Light Is.jpg`, or `poster.jpg` in a film's or a show's own folder, is its cover; otherwise MP4 takes one from the video itself. Films and episodes remember where you stopped. On a playing film, **L1** and **R1** go to the film before it or the next one in the list you opened it from.

**Music videos** go in `Videos/Music Videos/` or `Videos/Music Clips/`.
You can use artist folders or names such as `01 Mira Vale - Violet Exit.mp4`.
These numbers do not make a show. **Shuffle Clips** plays the clips in
random order. Clips start at the beginning and stay out of **Continue Watching**.

In **Videos**, press **Down** and select **Folders** to browse the card. Select a folder and press
**X** for **Folder Type**. Choose **Music Videos**, **Shows** or **Films**.
Choose **Automatic** to remove your choice. The files stay in place.

**Continue Watching** shows the latest film or episode. **A** plays it.
**X** opens the list of all shows and films in progress, newest first.
**Recently Added** lists new files. **Search** finds shows, episodes,
films and clips. A row says how long a video is, how much is left of one you started, or has a tick when you have watched it. A video is watched when it has played into its last minute. **Y** marks it watched, or not watched, by hand, and **X** has **Play from Start** and **Mark Season as Watched**. `Too big` means that your handheld could not keep up with a video like it.

**A show's page** shows its poster and episodes. **L1** and **R1** switch
seasons. On narrow screens the current season can appear on its own. **A** plays that episode, and the next ones follow it, from one season into the next. In an episode's last 20 seconds a card names the next one: **A** plays it at once, **B** hides the card and the video stops at its end, and if you press nothing the next one starts. A video you started goes on where you left it, and says so (`From 18:20`); **L1** plays it from the start. So does one that comes by itself after another. A video that cannot be played stops there and says which, instead of going on to the next. **Down** on a playing episode lists its season's episodes, and **A** plays one. **Y** changes between **Fit** (the whole picture) and **Fill** (no black bars, the sides cut). **X** has **Subtitles**, **Audio** (the video's other sound tracks), **Speed** (0.75x to 2x, kept for the show or the film), **Loop** (`Off`, `Whole Video` or `Section`, a part you choose), **Picture** (the same Fit and Fill), **VHS Effect** (the look of a video tape, off until you turn it on), the **Sleep Timer** (15, 30 or 60 minutes, or the end of the episode) and **Lock Screen**. **MENU** has **Repeat** and the **Equalizer**. A faster speed is more work: on a large video some pictures may be skipped, and the sound goes on.

**Subtitles** come from a `.srt` file beside the video with the same name (`My Show - S01E01.srt`, or with a language before the end, `My Show - S01E01.en.srt`), and from the text tracks inside an MKV or MP4. **Up** on a playing video opens them: **Off**, the languages, **Size** (Small, Medium or Large) and **Delay**, which moves them a quarter of a second at a time when they do not match the sound. Your language is kept for the next videos. Subtitles that are pictures (PGS and VobSub, from Blu-rays and DVDs) are not shown, nor are the styles of `.ass` tracks, only their words. Arabic, Greek, Hebrew, Hindi, Persian, Thai and Traditional Chinese have no font on the handheld yet.

The Pixel 2 has no hardware video decoder that its Linux can use, so its four cores decode in software. **H.264 in an .mp4 plays smoothly up to 720p**; 854x480 or 640x360 is the size to make for its 640x480 screen, and costs a fraction of the battery. HEVC and VP9 play up to about 480p. 1080p only just keeps up, dropping frames when the picture moves a lot. AV1 plays up to 1440x1080 at 24 fps, 1280x720 at 60 fps and 1920x1080 at 30 fps; 1920x1080 at 60 fps does not keep up. MKV, WebM, MOV and AVI files play too, if the video inside them is one of those. A video too big to play smoothly says so over its picture, and one whose picture cannot play here says that instead of staying black.

**Y** turns a video between **Fit**, the whole picture, and **Fill**, which covers the screen and cuts the sides. The controls show when you press a button and go away by themselves.

**Repeat**, in **MENU** on the Videos pages and on a playing video, is how videos play on: `Off`, each once and in order; `One`, the video playing again and again; or `All`, the whole show round again (a film plays again). It is `Off` on a new card, changes a video already playing, and leaves music's play mode as it is. With `One` or `All` the controls show its mark before the time left, and the screen stays on while the video plays.

**Lock Screen** prevents accidental button presses. Press **SELECT + START** together on an MP4 screen to lock it.
You can also use **MENU+L2** or choose **Lock Screen** in the menu or Details.
A short press of **POWER** locks the handheld while a song, book or video plays.

The date stays above the time on the lock screen and the screensaver.
During playback, the song title and artist share a line below the clock.
The two lines beside the padlock show the keys and how long to hold them.
The screen goes dark after four seconds. Press a button to see the lock again.
A playing video stays visible and dim. A press shows the unlock keys near the top of the video.
A paused video goes dark like music.

The volume buttons and Bluetooth headset controls still work.
During playback, press **POWER** on the lock screen to see how to turn off the handheld.
Hold **POWER** for one second to turn it off.
Hold **SELECT + START** to unlock. The default hold time is two seconds.
The ring around the padlock shows your progress on the clock. A video uses the hold bar. Auto Off saves your place in a paused book.

With something playing or paused, SELECT, then A goes straight to **Now Playing**: the
cover, the track, where in it you are, and what comes next.

While it plays you can leave MP4 and keep listening. On the systems row and a
games shelf, **L2** and **R2** then do what L1 and R1 do on Now Playing - the
track before or the next, or a book's chapter - and Zyper pops up with what
plays now: the artist and the title, or the book and its chapter. R2 on the
last track of an album playing in order has nowhere to go, and says so with a
sound.

| | |
|---|---|
| **A** | pause, or play |
| **L1/R1** | previous / next track, or chapter in a book that has them; the next episode of a show, or the next film of the list you opened it from. More than three seconds in, L1 starts the track or chapter over |
| **L2/R2** | held, for a video: rewind and fast forward, faster the longer you hold. For a song on the Cassette look, the tape's style: R2 the next, L2 the one before, its name shown for a moment. On the other looks and a book they do nothing, and say so with a sound |
| **Left/Right** | back or ahead ten seconds; held, a minute a step after a second and five minutes after three |
| **Y** | the play mode, for a song: In Order, Repeat All, Repeat One, Shuffle; Fit or Fill, for a video; the speed for a book, 1x to 2x and 0.75x, kept for each book |
| **Up** | Lyrics, for a song: its words, the line that is sung in the middle when they have times. Down or B goes back. Subtitles, for a video |
| **Down** | Up Next, for a song: the songs that will play. A plays one now, X opens its Details, where **Remove from Up Next** takes it out, and Up on the first row, or B, goes back |
| **X** | Details. For a song: Add to Playlist, Favorite, Go to Artist, Go to Album, Mode and Sleep Timer. For a video: Subtitles, Audio, Speed, Loop, Picture, VHS Effect, the Sleep Timer and Lock Screen; A, Left and Right turn the ones with a value. For a book: Lock Screen |
| **B** | the page it was opened from |
| **MENU** | MP4's menu |
| **SELECT + START** | lock the screen |
| **SELECT** | Quick Settings |

The foot of Now Playing shows the keys as the shelves do, a button and a word:
A pause or play, B back, X Details, Y the play mode
or the speed, L1/R1 the track, and the d-pad's sides seek. On a video, Y is
Fit or Fill and L1/R1 the episode or the video. The row is
one row in every language: where the words do not fit it, B's Back is left
out.

**Details' Mode row changes the play mode** (X on Now Playing, then A on
Mode): in order, then repeat all, then repeat one, then shuffle, and round
again. Its mark sits
beside the track count on that screen, which is the one place a mode is shown -
so the mode is set where it can be read. Shuffle starts from the track you
chose and plays the rest in a random order, and when
it runs out it shuffles again and carries on - never starting the new round
with the song that ended the last. The mode is kept across restarts.

**Lyrics** come from the card. A `.lrc` file beside a song with the same
name (`01 First Light.mp3` and `01 First Light.lrc`) has a time for each
line, and the page follows the song line by line. Words kept inside the
song's own tags are shown too; they usually have no times, and go by with
the song. The top bar of Now Playing shows the two pages: Up for Lyrics,
Down for Up Next.

**Get Lyrics**, in MENU anywhere in MP4, finds the words of the songs that
have none, over Wi-Fi. MENU > Downloads' **Download** gets them too, and
album covers, with everything else it downloads. It asks LRCLIB, a free lyrics database that needs no
account, by each song's title and artist, and saves what it finds beside the
song as a `.lrc` file, with a time for each line where LRCLIB has them. So
the words are on the card from then on, with no Wi-Fi, and a computer's
player reads the same files. B stops it; what it saved stays. A song it
found nothing for is not asked about again for a month. It asks about 80
songs a minute at the most, to stay under what LRCLIB allows, so a large
library takes a while.

**Search**, in the Library, finds a song by its title, its artist or its
album: type a few letters and press START. The songs it finds are a list
like any other, so A plays and X is Details, with Favorite inside. It finds your
videos too, on a tab of their own: **L1** and **R1** turn between them.

**Sleep Timer** pauses the music by itself: after 15, 30 or 60 minutes, or
at the end of the song that plays. It is in MENU in MP4, and in Details (X) on
Now Playing, where A turns it. Its row shows the minutes left. The music is
paused, not stopped, so it is where you left it the next day, and Auto Off
turns the handheld off after it as usual.

**Game Volume** sets the game level while MP4 plays music.
Press **MENU** in a game. Press **MENU** again to open Quick Settings.
The Volume row shows **Game Volume** beside the master volume.
Use **Left** and **Right** to adjust the game level.
The initial setting is **Off**. ZyperOS saves the setting for all games.
At its top, hold **Right** for a second, or press it three times, to open a
boost for the game alone. The boost of the master volume makes both the game
and the music louder. Plugging headphones in or out closes both boosts.
**VOL+** and **VOL-** change the master volume.
Pause the music to hear the game at its normal level.
Press **Y** in Quick Settings to pause or resume the music.
Press **A** on the song to open MP4.

This setting also applies to FreeJ2ME, standalone PICO-8 and ports that use
the default ALSA output on a system with the shared mixer.
Apps use a separate audio path. A port that opens a hardware device directly
can bypass Game Volume, the equalizer and boost.

A book's files and a series' episodes are a list over their shelf, with what
is playing under a rule at the foot. A on one plays from there and opens Now
Playing; on the one already playing it just opens Now Playing. The shoulders
and the d-pad's sides do what they do on Now Playing. Auto Off waits while
music plays, the way it does on the charger.

Covers come from the music. The first time an album is shown, MP4 takes the
picture its files carry and keeps it beside the album, in
`Music/<artist>/.media/`, the way box art sits in `Roms/<system>/.media`. An
album whose files carry none gets a generated card.

**Album Art**, in MENU on MP4's shelf, fetches covers over Wi-Fi for every
album with none, or with one smaller than the shelf draws it - 461px. It asks
MusicBrainz which record the album is, from the artist and album folder names
and the number of tracks - the track count is what tells a same-named single,
or another band, from the album - and takes that record's front cover from
the Cover Art Archive at 500px. An album it has supplied is remembered and not
asked about again; one it could not find is asked about on every run, since a
cover may be added later. MusicBrainz takes a request a second, so a large
library takes a while: seven albums took a minute on the Brick.

## The shelf

Systems use ZyperOS's own animated pixel console art on an open background. Each system is its own console, drawn for ZyperOS, and it moves: a handheld plays its startup, a console takes its cartridge or its disc while its keys and lights work, and Favorites' heart beats. Games use a
straight row of box art. The selected item grows and the others stay quiet,
with no perspective or reflection on these pages.

The shelf always runs horizontally. Left and right move between systems or games.
L1 and R1 jump three systems on the systems row, coming round past either end
as a step does, and seven games on a games shelf's Covers and Video.
Up and down jump by initial on a games or album shelf. A opens a system or starts a game.
B returns to the systems row. Fancy Pants and UI Direction are removed.
Old saved layout and card-style values do not change this behavior.

MENU > Home Screen selects Spotlight, Gallery or Grid; START on the home steps
from one to the next, and its hint at the foot names the next. MENU > System Order puts the
systems A to Z by name (3DO, 32X, Arcade, Atari 2600 ...) or by their release
dates. Home shows Favorites, Apps, MP4, Album, Ports, Recents, Collections
and All Games before the systems. It skips unavailable or hidden shelves.
Add your games stays last. MENU > Home Systems lists the shelves you can show or hide. Spotlight puts the system name
beside its animated console sprite, with nearby systems below. Gallery puts the
focused sprite between its neighbors and shows the full system name below.
Grid shows the systems in three rows of six, each sprite with its short name,
the focused one underlined and its full name and count under the grid; Up and
Down move a row there, and L1 and R1 a screenful or to the last system. **L2**
makes the sprites smaller there and **R2** larger, in four sizes, and the
handheld keeps the size you choose. Until you choose one, it takes the largest
that shows every system, or the smallest when there are too many for that.
Spotlight and Grid use short names, such as GBA and N64.
These labels do not rename any folder. Every layout remembers the same
selected system.

Appearance selects Light, Dark or Auto. Console sprites retain their source
colors in both themes. Only the focused system animates. The top bar shows the
clock at the left, a background song when one is playing or paused, and Wi-Fi
and the battery at the right. A long song title shortens before the status
marks. MENU > Battery Icon shows the battery as its mark alone (Bars), with
its charge written inside it (Percentage, the default), with the time left
beside it (Time Left, "2h 15m"), or with both (Both). The charge is cut out
of the battery's fill, so it reads over the full part and the empty part
alike; on the cable a bolt stands beside the battery, and at 10% and under
the whole battery turns red. Time Left is your own use since the last
charge: how fast the battery has gone down, on average, since the cable came
out, games, menus and music alike, so it changes little when a game starts or
ends. It counts to where ZyperOS saves and powers off (2%), not to 0%. Right
after a charge it starts from the gauge's own number, where the gauge can say
its current, and moves to that average over the first minutes; turning the
handheld off and on keeps the average, unless it was charged in between. It
never shows more than a day. On the cable it
shows the time to full, or to the Charge Limit, from the gauge's current as
the charging screen does, then On hold at the limit, and Charged once the
charger is done: the level can be at 100% a while before that, and the
charging screen then still says Almost full.
Until there is a time, and where the charger's gauge cannot say, nothing is
written beside the battery.

The games page uses a horizontal cover row. The focused cover is larger than its
neighbors. Its full scraped title, play time and achievement count appear below.
A resumes an available saved game or starts it otherwise. Y starts it
from the start; X opens its details, where Y makes it a favorite. A game without a cover keeps a readable text fallback.

In the games **Grid**, press **L2** for smaller covers or **R2** for larger covers.
The same game stays selected. Changing the size closes an open preview and cancels a pending preview.
When you stop on a game, its video preview starts to load. A border fills around the cover, and one second after you stopped the preview opens.
It fills the screen and keeps its original shape. A game without a preview keeps its cover.
Press **B** to return to the same game. The preview stays closed until you move.
Press **A** to start or resume the game.

**Change Cover**, for a game you took screenshots of, opens them beside the
cover the shelf shows now. Left and right move along them, the newest first,
and A makes one the cover. **Put Back** gives you the old one again: press A on
the screenshot that is the cover, or go left to **Before**. The old cover stays
kept however many screenshots you try, and a game that had none goes back to
none.

Above it, **Cover and Video** opens a page for the game's cover and its video
snap. At the left, **Now** is the cover the shelf shows, with where it came
from. At the right, **Found** is what the sources offer: libretro first, then
ScreenScraper (with an account) and SteamGridDB (with a key), each picture
named under it ("Box Front · USA", "Title Screen", "Fan Cover") with its
source. Left and right move along them; A shows one big beside Now, and A
again makes it the cover. The cover it replaces is kept as **Before**, first
in the row: A on it puts it back (one level, either way). A cover of your own
stays there however many from the sources you try. Below, the game's
video: its picture plays muted while a row of it is chosen; **Watch** plays it
on the whole screen with its sound, **Download** or **Replace** fetches it
from ScreenScraper, and **Delete** removes it after a question. Download and
Replace show only when ScreenScraper has a video to fetch; when there is none,
a line beside the empty picture says why: no Wi-Fi, ScreenScraper not linked,
no video of that game, or nothing for that system. Ports are such a system:
libretro and ScreenScraper have none of them, so their covers come from
SteamGridDB, and with no key the page says where to link it. With no
network the page still shows the cover, plays the video and puts Before back,
and says to connect, or to add covers from a computer with File Transfer.
ScreenScraper counts each of its pictures as a request on your account, so
only the small copies of the pictures on screen are fetched, and the whole one
only when you look closer. The row's value says what is missing: `No cover` or
`No video`.

Two covers that may both be your own have one place as **Before**. The other
goes to **Album**, under **Pictures**, and a pop-up says so: open it there,
press X, and **Use as Cover** gives it back to its game. On the card it is
`Pictures/Covers/<console>/<name>.png`. On a full card it waits beside the
game's cover as `Roms/<console>/.media/<name>.png.kept` until there is room.

<div align="center">
<table>
  <tr>
    <td align="center"><img src="../res/readme/media.png" width="320" alt="A game's Cover and Video page: Now at the left, the pictures found at the right with the focused one named Box Front, USA, from ScreenScraper, and the game's video with Watch, Replace and Delete"><br><sub>What the sources offer, beside the cover you have</sub></td>
    <td align="center"><img src="../res/readme/media-look.png" width="320" alt="Look Closer: one picture big beside the cover on the shelf, with Back and Use as Cover"><br><sub>A look before anything changes</sub></td>
  </tr>
</table>
</div>

**File**, the last of a game's facts in its details, is the game's file name
as it is on the card, with the brackets the shelf leaves out of the title:
"Final Fantasy VII (USA) (Disc 1)", "Mother 3 (English) (v1.3)". It is how you
tell two copies of a game apart, a region, a revision, a disc or a hack's
version. A game in a folder of its own shows the folder and the file it starts
by ("FF7/Final Fantasy VII (USA) (Disc 1)"), and a ScummVM game its folder. A
game on more than one disc, a set in its own folder or an `.m3u`, has
**Discs** under it: how many. A name too long for the row slides along it.

**Game Names**, in **MENU > Display** under Home Systems, is **Short** as it
ships: the downloaded name, or else the file's name without its brackets. A
Doom game's file (`freedoom1.wad`) shows as its game (Freedoom: Phase 1).
**File Name** names each game by its file's whole name, every bracket in it,
without the extension: "Final Fantasy VII (USA) (Disc 1)". A game in a
folder of its own goes by the folder's name. It is for the whole handheld:
the shelves in every view, Favorites, Recents, Collections, Album,
Search, Play Time, a game's details and the in-game menu. Every shelf takes
it at once, with no rescan, and an order by name sorts again. A name you gave
an arcade set or a port with Rename (below) shows under both.

**Rename**, above Delete Game, gives the game a new name. A opens the
keyboard with the game's name as its file has it. START renames. The game's
file takes the new name, with its extension. A disc set or ScummVM game in a
folder of its own renames the folder. Its saves, its save states and Auto,
its cover and video snap, its achievement set, the EmulationStation pictures
and video named after it and its `gamelist.xml` entry follow, and so do its
favorite, play time and details. The shelf shows the new name, and the next
scrape can find the game by it. A file another game uses too, such as the
save a `.gb` and a `.gbc` of one name share, is copied, so the other game
keeps it. A name cannot be empty, start or end with a dot, or have
`/ \ : * ? " < > |`, and it cannot be another game's name on the shelf: the
message says why, and the keyboard opens again.
With [Sync](#sync) on, its saves and save states also stay under the old name,
for your other devices that still have the game under it. A new name
that has another save there already is taken, like another game's name.

Arcade sets (on FinalBurn Neo, MAME, and NAOMI and Atomiswave zips), BIOS
sets and ports keep their file's name, because the core or PortMaster finds
them by it. On them, **Rename** changes only the name ZyperOS shows, and no
file moves: the keyboard is titled **Rename Shown Name** and opens on the
name shown, and any character is fine, `:` and `/` too. The new name shows
everywhere the game is named, and a download of names does not replace it.
To go back, press START on an empty field, or on the name the game would show
without yours (the keyboard shows that name dimmed once the field is empty).

### Delete Game

Press X on the game, choose **Delete Game** at the bottom of its details, and answer **Delete**. The cursor starts on **Cancel**, and B is Cancel too. It works from Favorites as well, and on Ports: a port goes with the folders its PortMaster `port.json` names, its saves in them, and with its save states, and PortMaster itself always stays.

<div align="center">

<table>
  <tr>
    <td align="center"><img src="../res/readme/info-delete.png" width="320" alt="A game's details, the cursor on Delete Game"><br><sub>Delete Game, the last row of a game's details</sub></td>
    <td align="center"><img src="../res/readme/delete-ask.png" width="320" alt="Delete Game's question: Delete Metal Gear Solid? Its saves and states, cover and video go too. This cannot be undone. Delete, and Cancel under the cursor"><br><sub>It asks first, on Cancel</sub></td>
  </tr>
</table>

</div>

What goes, and nothing else:

- **The game:** its file, or its folder for a game in a folder of its own (a multi-disc set with its `.m3u`, a ScummVM game). A folder of games it is kept in stays, with the other games in it. A `.cue`, `.gdi` or `.toc` at the top of the folder takes the track files it names, and a `.cue` its `.sbi`. An arcade set is its `.zip`, and on NAOMI and Atomiswave the folder of its name that holds its CHD.
- **Its saves:** `Saves/<game>.srm`, `.sav` and DraStic's `.dsv`, and the arcade cores' own, in `Saves/fbneo/`, `Saves/mame2003-plus/` and `Saves/reicast/`.
- **Its save states:** the six slots and the autosave, with their pictures.
- **Its cover and video snap** in `.media/`, and its cached achievement set.
- **Its details, title, favorite and play time** in the card's library.

A file that another game on the card still uses stays: a save two systems' games of the same name both write, a cover a `.cue` and a `.chd` of one name share, a `.bin` that a second `.cue` names. A BIOS set on a shelf, like `neogeo.zip`, is never deleted. Achievements you earned stay on your account. If a `.cue` or `.m3u` names a file outside the game's folder, nothing is deleted and the handheld says so. Ports are not deleted from here: a port's files are spread over its script, its folder and PortMaster's shared ones, so delete it with File Transfer.

### Storage

**MENU > System > Storage**, just above System Update. The bar shows the card by part: games, saves and save states, art (covers and video snaps), media (music, videos, audiobooks), ZyperOS itself, and the rest. Under it, every system and folder by size; A on a system opens its page, with its games largest first. A on a game there asks Delete Game's question, and **X** opens its details. A on Music, Videos or Audiobooks opens its albums, films and books by size, with your own menu music and the covers and playlists beside them; A on one asks before it goes, with the room it gives back. **Y** changes the order of the list you are on: by size, A to Z, or last played (not on Music, Videos and Audiobooks, where nothing records what was played). Each list keeps its order. The first time, Zyper measures the card while you wait; after that the page opens at once and updates itself.

<div align="center">

<table>
  <tr>
    <td align="center"><img src="../res/readme/storage.png" width="320" alt="MENU > Storage: 120.5 GB used and 7.4 GB free of 128 GB, a bar by part, three recommendations, then PlayStation, Videos and Sega CD by size"><br><sub>The card by part, then by size</sub></td>
    <td align="center"><img src="../res/readme/storage-system.png" width="320" alt="PlayStation's page: 3.8 GB in six games, its bar of games, saves and art, Delete Video Snaps, then its games largest first"><br><sub>A system's games, largest first</sub></td>
    <td align="center"><img src="../res/readme/storage-music.png" width="320" alt="Music's page: 5.2 GB in 318 songs, then its albums largest first, and Y beside the list for the order"><br><sub>Music's albums; Y changes the order</sub></td>
  </tr>
</table>

</div>

**Unused Art** deletes the covers and video snaps of games that are no longer on the card; a fetch in **MENU > Downloads** can bring them back. **Old Save States** deletes the save states of games none of whose states was written in a year and that you have not played in one. Your saves stay. **Unpacked DS Games** deletes the copies of zipped Nintendo DS games that DSperate unpacked so they start at once; your saves and states stay, and each game unpacks again the next time it starts. Each asks first, with the room it gives back, and the cursor on Cancel.

**A second card for games.** On a handheld with a second card slot (**TF2-GAME** on the R36S and the handhelds on its card, **TF2/EXT** on the BatleXP G350 and the Anbernic RG35XX SP), a card of games in it joins the library, its games on the shelves beside the system card's. Put it in with the handheld off: on some handhelds the two slots share their power. The first time, ZyperOS says **A second card is in TF2**, with its size, its format and how many games are on it, and asks **Add its games to the library?**: **Add Its Games** puts them on the shelves, and **Not Now** leaves them for Storage to add later. A card from another system is read as it is, in exFAT, FAT32 or ext4, and nothing on it is moved or renamed. A game's details (**X**) have a **Card** row, **System Card** or **Second Card**. While the card is out, its games stay on the shelves in grey, and **A** on one says to put the card back. The same game on both cards shows once, the system card's copy. Saves stay on the system card, and ports on the second card show on the Ports shelf and start from it, while PortMaster stays on the system card.

**Storage has a tab for each card** then, **System Card** and **Second Card**, and **L1** and **R1** change between them. The second card's tab has **Use for Games**, whether its games are in the library; **Use for PortMaster**, whether [PortMaster](#portmaster) installs ports on it (shown while PortMaster is on the system card and the card's games are in the library); **Eject**, which stops reading the card so it can come out safely; and **Games on Both Cards**, which deletes the second card's copies of games the system card has too. When a card's exFAT has errors and it cannot be opened, Storage says so, with **A** for **Repair**. [Downloads](#downloads), [File Transfer's page](#the-file-transfer-page) and [Flash Drive](#plugging-into-a-computer) know the second card too.

### Ports

A port (a PortMaster port, OpenBOR, the standalone Flycast) starts behind a
loading screen: its cover, its name and "Starting. This can take a minute.",
until the port draws its own picture. A port's first start can install for a
long time, hours for a big game: PortMaster downloads the runtimes the port
needs, or the port unpacks its game from an installer. When a start takes more
than a few seconds, the foot of the loading screen shows the last line the
port and PortMaster print, as it changes (the file being downloaded, how far
along it is), so you can see that it still runs. A window of PortMaster's own, such as its patcher, shows
over the loading screen. After a minute, the screen says that a first start
can install for hours, and how to leave: hold **MENU** and **START**. **MENU**
opens the port's menu over the loading screen, with **Keep Waiting** and
**Quit** on its Game tab. Everything a port prints is also in File Transfer's
**Download logs**. Ports are on every handheld, the Anbernic RG35XX SP from 1.1.3. The
line at the foot and the screen after a minute are on the GKD Pixel 2, the R36S
(and the handhelds on its card), the BatleXP G350 and the TrimUI Smart Pro S;
the TrimUI Brick and the TrimUI Smart Pro do not have them yet.

## Coming from EmulationStation

Knulli, ROCKNIX, ArkOS, AmberELEC, ROGUE OS, RetroPie, Recalbox and the other
systems built on EmulationStation (ES) keep each console's games in a short
folder, such as `roms/nds`, with the pictures, videos and details they
scraped beside the games. Copy those folders into `Roms/` on the ZyperOS card
as they are. ZyperOS reads them, and they still work in the other system:
ZyperOS writes nothing in them but its own covers in `.media/`.

**Folders.** Each system reads its ZyperOS folder or its ES folder:

| ZyperOS folder | ES folders it also reads |
|---|---|
| `Nintendo DS` | `nds` |
| `Game Boy Advance`, `Game Boy Color`, `Game Boy` | `gba`, `gbav`, `gbc`, `gb`, `sgb` |
| `SNES` | `snes`, `sfc`, `superfamicom` |
| `NES` | `nes`, `famicom`, `fds` |
| `Genesis` | `genesis`, `megadrive`, `md`, `megadrive-japan` |
| `PlayStation`, `PSP` | `playstation`, `psx`, `ps1`; `psp`, `pspminis` |
| `Nintendo 64` | `n64` |
| `TurboGrafx-16` | `pcengine`, `tg16`, `turbografx`, `pcenginecd`, `tg16cd`, `turbografxcd`, `tg-cd`, `supergrafx`, `sgfx` |
| `Sega CD`, `32X`, `Master System`, `Game Gear` | `segacd`, `megacd`, `sega32x`, `mastersystem`, `sms`, `gamegear`, `gg` |
| `Neo Geo`, `Neo Geo CD`, `Neo Geo Pocket (Color)` | `neogeo`, `neocd`, `neogeocd`, `ngp`, `ngpc` |
| `Arcade`, `MAME` | `fbneo`, `fba`, `cps1`, `cps2`, `cps3`; `mame2003`, `mame2003plus` |

ROCKNIX's and AmberELEC's hacks folders are read too: `nesh`, `snesh`,
`gbh`, `gbch`, `gbah`, `genh`, `megadriveh` and `gamegearh`, and ArkOS's
`snes-hacks`. The rest are in `ZyperOS/systems.cfg` on the card, on its
`es|` lines (Atari 2600 is `atari2600`, WonderSwan is `wswan`, and so on).
Capitals do not count, so `playstation` is the `PlayStation` folder and
`wonderswan` the `WonderSwan` one. A shelf shows the games of all its
system's folders together: the ZyperOS folder's and every ES folder's, so
the games in `cps1`, `cps2` and `cps3` are all on the Arcade shelf, and
`nesh`'s are with `nes`'s. Nothing needs to move. Each game keeps its save
states, cover and video by the folder it is in. The same file in two of the
folders is shown once: the one with a save state, else the ZyperOS folder's,
else the one in the folder with the most games, else the first in the order
above.

**What ZyperOS reads, in order.** ZyperOS's own cover and video snap come
first: `.media/<game>.png` and `.media/<game>.mp4`, from Box Art, the
Scraper or Cover and Video. A game with none uses ES's:

- the cover: `gamelist.xml`'s `<thumbnail>`, then `<image>`, then
  `images/<game>-thumb`, `images/<game>-image`, `images/<game>`,
  `media/box2dfront/<game>`, `media/images/<game>`, `boxart/<game>` and
  `downloaded_images/<game>` (`.png`, then `.jpg`), and last the game's
  logo, `<marquee>` or `images/<game>-marquee.png`;
- the video snap: `gamelist.xml`'s `<video>`, then `videos/<game>-video.mp4`,
  `videos/<game>.mp4`, `media/videos/<game>.mp4` and
  `downloaded_videos/<game>.mp4`.

A cover with an ES video has the play mark, and the video plays when you rest
on the game, as a ZyperOS snap does. The File Transfer page shows the same
cover beside each game. **Box Art** counts an ES cover as a
cover, so it fetches covers only for games with none. **Cover and Video**
shows an ES cover as Now, from EmulationStation; a cover you choose there is
ZyperOS's own, and shows from then on.

**Names, details and favorites.** A moment after each start, ZyperOS reads
each folder's `gamelist.xml` and keeps, for each game that has no details
yet, its `<name>`, `<desc>`, `<releasedate>`, `<genre>`, `<players>`,
`<developer>`, `<publisher>` and `<rating>`, and makes a game with
`<favorite>true</favorite>` a favorite. The shelf shows the names at once.
A game that has details from the Scraper or a rename keeps them, and a
ScreenScraper scrape later replaces what came from `gamelist.xml`. ES's
`<name>` is not used when it is only the file's name: ZyperOS's own tidy
name is shorter.

The details' last row is **Delete Game**. It asks first, naming the game and
saying that its saves, states, cover and video go with it and that this cannot
be undone; the cursor starts on Cancel, and B is Cancel. The game's files go -
its folder for a game in one, the tracks a top-level `.cue`, `.gdi` or `.toc`
names, an arcade set's `.zip` - with its saves in `Saves/`, its save states and
their pictures, its cover and video snap and the cover kept as Before, its
cached achievement set, and its
details, favorite and play time in the library. Each path is built from the
game's own name, never matched by a pattern; a file another game on the card
still uses stays, a BIOS set such as `neogeo.zip` is never deleted, and a
sheet that names a file outside the game's folder stops the whole delete. The
shelf moves to the next game, or the one before at the end; a shelf left with
no games goes from the home. A port goes with its script, the folders its
`port.json` or its script names that no other port uses, and its cover and
video; its saves are in those folders. PortMaster itself stays, and so does a
port that nothing names a folder for.

Card art comes from, in order:

1. box art in `Roms/<system>/.media/<name>.png`, whether you put it there or
   MENU > Downloads fetched it. With a ScreenScraper account the fetch asks
   ScreenScraper first. It stores the game's name, year, genre and synopsis.
   Without an account, or for a game ScreenScraper does not have, it asks
   libretro: by file name, and where no name matches, by checksum: a zip
   records its ROM's CRC, which names the game in No-Intro's list - the catalog
   libretro files its covers under - so a file still carrying an older name
   finds its box anyway. On the main card that found 29 more, every one the
   right game. With a SteamGridDB key (MENU > Downloads > Settings > SteamGridDB, or pasted on the
   File Transfer page), what libretro still has no cover for is asked of
   SteamGridDB last, by name, and taken only when the name is a close match:
   a portrait 600x900 grid in PNG or JPEG. Fetched art is shrunk to the size it is drawn at - libretro
   ships covers at its own resolution, which on some systems is two to three
   times the pixels this screen can show, and every one of those pixels is
   decode time on every scroll past. Art you put there yourself is never
   touched, whatever size it is - only what the fetch brings in;
2. **the autosave preview** - the frame you were looking at when you stopped,
   which for a game in progress is a better card than any box;
3. a generated slab: the system's color, the title, and the title's first
   letter enormous and barely there behind it.

**Game names.** A valid ScreenScraper reply supplies the displayed game name.
The launcher stores the name even if no cover exists or its download fails.
It shows the cleaned filename when no stored name exists.
It keeps the ROM filename and all launch, save, cover, favorite, and play-time keys.

The shelf updates when you leave the scrape screen, including after a stopped run.
No restart is necessary. The selected game stays selected on its system and Favorites shelves.
Name order uses the displayed name. Equal names use the filename to keep a stable order.
Play Time, Last Played, and Recently Added keep their primary order.

With a ScreenScraper account, the bulk scrape requests missing names even when covers already exist.
These requests keep the existing covers, including covers that you added.
The progress line counts saved names separately from downloaded covers.
Games with both a cover and a stored title keep the normal skip policy.
Use a game's Replace action to request its metadata and cover again.
The libretro cover fallback does not supply a stored display name.

**Adding a cover by hand.** Some games have no cover anywhere the fetch looks -
fan translations, homebrew, a dump no catalog lists. Put one in yourself over
Wi-Fi File Transfer: open `Roms/<system>/.media/` in its file browser and upload a
PNG named exactly like the ROM file, with `.png` in place of its extension -
`Black Castle.gb` wants `Black Castle.png`. Box Art never overwrites a cover
that is already there, and Replace only swaps yours out when ScreenScraper or
libretro has a cover to put in its place. Keep it near 512 pixels on the long
side: a cover you add is drawn as it is and never resized, so a 2000-pixel scan
is decoded at full size whenever its card comes into view.

Pressing A on a game with an autosave does not start it, it continues it.

## Questions

### My games don't show up

Check the folder name against the [table of systems](#supported-systems), spelled exactly, and that the file type is listed for that console. A console with nothing in its folder is hidden. Games sent over Wi-Fi File Transfer appear when you leave its screen. Games copied any other way while the device is on appear after **Rescan Folder** in that console's menu, or after a restart. The log names every file a console's folder left out, and the file types it takes.

### Where are my saves

Battery saves are `.srm` files in `Saves/`, named after the game. A Game Boy cartridge with a clock (Pokémon Gold, Silver and Crystal) keeps it beside the save, in a `.rtc` file; a `.sav` from VBA-M, BGB, mGBA or SameBoy, renamed `.srm`, brings the clock it has at its end. A game on several discs keeps the disc you left it on there too, in a `.disc` file, which [Sync](#sync) leaves on the handheld you played on. Save states, the autosave included, are in `.userdata/shared/.zyperos/`, one folder per console. Neo Geo Pocket Color games write no `.srm`, so their progress lives in the autosave.

A game whose battery save you put in or changed after you left it starts from that save, not from where you left it, and says so: going on from there would bring the old save back.

### Sending the logs

Open **MENU > Connections > Wi-Fi File Transfer** (**USB File Transfer** over the USB cable), open its address in a browser, and click **Download logs** under the folders (behind the ⋯ on a phone). You get one `.tar.gz` file holding the last ten boots' logs, on the Pixel 2 the USB port's last 50 plugs (`usb.log`: what was plugged in, what the handheld asked and did, and how long it stayed) and the Wi-Fi adapter's joins and drops, each drop with the reason the network or the adapter gave and the last signal seen (`wifi.log`), on a handheld that runs ports the logs of the ten ports that ran last and PortMaster's own (`ports/<port>/log.txt`: what each printed the last time it started, such as a library or runtime it could not find, the last 256 KB of a long one, with the time it was written, and beside it the log a port's first-time setup wrote, such as `repack.log`, `patchlog.txt` or, when it failed, `patchlog_error.txt`, its last 64 KB), Sync's own log when Sync has run (`syncthing.log`: why it stopped, if it did, its last 256 KB), on the Brick, the Brick Pro, the Smart Pro, the Smart Pro S and the RG35XX SP the battery's level and voltage at each start, at each jump of the level, as each game starts and ends and at each power-off (`battery.log`, which shows whether the battery really runs down while the handheld is off), with the power chip's own word on it on the Brick, the Brick Pro and the Smart Pro, and on the Smart Pro S and the RG35XX SP, in the same file, the battery's current and the processor's temperature, with a line every ten minutes on the charger (on the Smart Pro S also the temperature of the battery, the power chip and the GPU, the fan's step, and the charger's voltage and current limit), on the Pixel 2, the R36S, the G350 and the RG35XX SP the record the first start keeps on the card's boot partition (`zyperos-setup.txt`: the memory's type, the card, and each message from the system as the copy ran), and a short summary of the device, ready to send to whoever is helping you. Logs that **Report a Bug** saved on the card and no report has taken yet are in it too, in a folder named for when they were saved; when the two are more than the Board takes in one file (10 MB), the saved ones stay on the card and the file's name ends in `-without-saved`. Wi-Fi network, headset, account and Sync device names are masked in it, and so are Sync's device IDs and network addresses and the serial numbers of the handheld's chip and of USB devices, and the logs on the card are left as they are. The logs themselves are on the card, in `.userdata/brick/logs/` on the Brick and `.userdata/pixel2/logs/` on the Pixel 2.

### A start that takes too long, or a restart

A start normally reaches the home in about 2 seconds. If it takes longer, the boot screen says what it is doing after 5 seconds ("Checking the card · C3"), and after 20 seconds "Taking longer than usual" and what to do: if it stays like that, hold **POWER** for 10 seconds and turn the handheld on again. When the card's check is the slow part, which can take minutes on a full card after the handheld was not turned off cleanly, the screen shows how long it has taken ("1 min 20 s"), under it the time left ("About 3 min left", then "Almost done") and a bar that fills. The time left is from the card's last check, so a card's first check shows "This can take a few minutes on a full card" and a bar that sweeps instead. The help to hold POWER shows only when the check has not moved for a minute. If the check cannot repair the card, the screen says "This card is damaged", and ZyperOS writes nothing on it. First try to copy your saves on a computer. Then write the card again with ZyperOS Installer, which erases it. Testers can hold **SELECT** for 2 seconds on the boot screen to see the system's latest lines.

If a start never finished, or the handheld froze while you played, and it was restarted, Zyper says so once on the home, with a short code such as **K1W · 0.6 s**: where it stopped (K1 is the kernel before the card was found, C3 the card's check, L1 ZyperOS starting, H while playing) and why (W a watchdog, P a crash, E the reset line: RESET pressed, or a short dip of the power). For that last one he says **I was restarted!**, since it is no freeze; the Pixel 2, the R36S and the G350 have a power chip that keeps this reason. If ZyperOS itself stopped and started again, with no restart of the handheld, he says that, with the code **HC**. While he is up, **X** opens **Report a Bug**, which sends that code and your logs to the Board; any other button puts him away and does what it always does. **MENU > System > About ZyperOS** keeps that code as **Last Restart** for 30 days, and **A** on that page opens **Report a Bug** while the row is there. The full report is in your logs ([above](#sending-the-logs)) and in `zyperos-crash.txt` on the card's boot drive (PX2BOOT on the Pixel 2, BRICKBOOT on the Brick); **Report a Bug** sends it with the code, which helps find the cause.

## How it compares

The GKD Pixel 2 has several operating systems to choose from. This is ZyperOS beside the one it comes with and four others, from what each one's own pages, code and releases say in November 2026. ROGUE OS set the bar for this handheld, and ZyperOS set out to match it.

| | ZyperOS | Stock<sup>1</sup> | ROGUE OS | TortOS | ROCKNIX | plumOS Pixel2 |
|---|---|---|---|---|---|---|
| **Source, license** | GPL-3.0 | — | Its changed files, no license named | GPL-3.0 | GPL-2.0 for its own code | MIT for its own code |
| **Install, latest** | Card image or ZyperOS Installer, v1.0.6 (Nov 2026) | On the card it comes with | Card image, then v1.22's files (Aug 2025) | Card image or TortOS Installer, v2.1.1 (Oct 2026) | Card image, 20261101 (Nov 2026) | Card image, v0.1.4 (Aug 2026), in testing |
| **Systems** | 45, and Ports | Over 100 folders | 117<sup>2</sup> | 11 | 120<sup>2</sup> | 86<sup>2</sup> |
| **Games without taking the card out** | Wi-Fi or USB web page at zyperos.local, its own hotspot, SSH | Samba | USB cable, SSH | Wi-Fi or USB web page | Samba, SFTP, USB cable | Samba, SFTP, FTP |
| **Box art on the device** | libretro, ScreenScraper<sup>3</sup>, SteamGridDB | On a computer (Skraper) | ScreenScraper | libretro, ScreenScraper | ScreenScraper | libretro |
| **RetroAchievements** | Yes | — | — | Yes | Yes | — |
| **Achievements offline** | Yes: sent when Wi-Fi is back, dated when earned | — | — | Yes: sent later | No: needs the internet | — |
| **System updates** | Over Wi-Fi or the USB cable, A/B with roll back | — | Copy the new files | TortOS Installer, on a computer | Over the air, or a file | A file you copy, A/B with roll back |
| **First-start tutorial** | Yes | — | — | — | — | — |
| **Themes** | Light and dark, and Night Mode by the clock on the Pixel 2; ten accents, three backgrounds each, a folder color, square or rounded corners | EmulationStation themes | 13 launcher skins | 2 card art styles | Yes, with a downloader | Your own themes |
| **Languages** | 11: English, 简体中文, Español, Português (Brasil), Français, Deutsch, 日本語, Italiano, Tiếng Việt, 한국어, Русский | — | 21, in its launcher | English | 36 | 6 |
| **Menu music** | 10 free tracks and yours, from a folder of its own | — | — | — | Yes | — |
| **Media player** | Music, audiobooks, video | — | Music, video | Music, audiobooks | Music, video | Music |
| **PortMaster** | Yes, installed from the Ports shelf with one press, with the in-game menu over every port | Yes | Yes | — | Yes | Yes |
| **Rumble** | Yes | — | Yes | No | Yes | — |
| **Shaders** | Sharp-Shimmerless, and CRT (flat or curved), scanlines and an LCD grid at a strength you set, for one system or every system | — | A screen filter in DraStic | — | Built in, per game or per system | — |
| **Change a button** | In the game, for one game or a system, with the d-pad as a stick | — | — | — | — | — |
| **LED Lights** | Battery (charging, low, its level all the time), volume and brightness, files moving and finished, achievements: each on or off | — | — | Battery | Battery | — |
| **Choose the home's systems** | Each system on or off, and Favorites and Recents, the ten games played last | — | — | — | — | — |
| **Folders of games, a grid and a list** | Folders to any depth, each with its count; covers, a grid in the shape of the art, or a list for each system | EmulationStation's | — | — | EmulationStation's | — |
| **Storage by part and by game** | Yes, with recommendations and media pages | — | — | — | — | — |
| **Pick a game's cover on the device** | From three sources, a big look first, the old one kept to put back | — | — | — | — | — |
| **Rename a game on the device** | With its saves, states, art and EmulationStation entry | — | — | — | — | — |
| **Video previews on the shelf** | Yes | — | — | — | — | — |
| **Charge limit** | 80, 85 or 90% | — | — | — | — | — |
| **Battery time left** | Time left, or time to full on the cable, alone or with the charge in the battery | — | — | — | — | — |
| **A DS game's language** | Picked per game, whatever `firmware.bin` says | — | — | — | — | — |
| **Charging screen when off** | Yes | — | — | — | — | — |
| **A second player in a browser** | NES games: a friend's phone or computer, over the handheld's own Wi-Fi or the USB cable | — | — | — | — | — |
| **Boot time** | 1.6 s<sup>4</sup>, about 2 s from power on<sup>5</sup> | 30 to 40 s from power on<sup>5</sup> | — | 2.2 s<sup>4</sup> | — | — |

— means none of the sources below says either way. The Pixel 2 has no Wi-Fi of its own, so on every system a Wi-Fi feature needs a USB Wi-Fi adapter. Knulli, muOS, twigUI (spruceOS) and a MinUI port run on the Pixel 2 too.

1. GameKiddy publishes no documentation for the stock firmware. Its column is from Retro Game Corps' review of February 2025, and the firmware may have changed since.
2. No count is published, so this is the systems in its own list, counted without tools, media players and ports. Hacks and regions can be entries of their own.
3. In builds made with ScreenScraper's developer key.
4. Each project's own number, and not measured the same way: ZyperOS's from the kernel's start to the home screen, on the Pixel 2 (mean of 10 starts), and TortOS's from power on to its shelf.
5. My own count on my Pixel 2, from power on until it can be used, with the stock card it came with and with ZyperOS: the stock firmware takes over 30 seconds, usually close to 40; ZyperOS about 2.

<details>
<summary><b>Sources</b></summary>

- **ZyperOS:** the README, this guide and the code, [v1.0.6](https://github.com/tarikbc/ZyperOS/releases/tag/v1.0.6); the boot times I measured on my Pixel 2 (notes 4 and 5) and [#83](https://github.com/tarikbc/ZyperOS/pull/83).
- **Stock:** [Retro Game Corps, February 2025](https://retrogamecorps.com/2025/02/01/how-to-make-the-gkd-pixel-ii-software-suck-less/); the boot time is my own count (note 5).
- **ROGUE OS:** [README](https://github.com/Ninoh-FOX/PIXEL2-ROGUE-OS/blob/f567073e9dd9d5f688a23728067d043af2fbdc20/README.md), [v1.22](https://github.com/Ninoh-FOX/PIXEL2-ROGUE-OS/releases/tag/GKDPIXELII_1.22), [system list](https://github.com/Ninoh-FOX/PIXEL2-ROGUE-OS/blob/f567073e9dd9d5f688a23728067d043af2fbdc20/EMUELEC/SYSTEM/usr/local/share/emulationstation/es_systems.cfg), [launcher skins](https://github.com/Ninoh-FOX/PIXEL2-ROGUE-OS/tree/f567073e9dd9d5f688a23728067d043af2fbdc20/EMUELEC/SYSTEM/usr/local/share/iux/skins), [launcher languages](https://github.com/Ninoh-FOX/PIXEL2-ROGUE-OS/tree/f567073e9dd9d5f688a23728067d043af2fbdc20/EMUELEC/SYSTEM/usr/local/share/iux/translations).
- **TortOS:** [README](https://github.com/ericreinsmidt/TortOS/blob/aafe6dee0d8221642e68d8b17fb17c6c5a39f8e1/README.md), [guide](https://github.com/ericreinsmidt/TortOS/blob/aafe6dee0d8221642e68d8b17fb17c6c5a39f8e1/docs/guide.md), [plastron's README](https://github.com/ericreinsmidt/plastron/blob/b67f5ec86a601f878f1bc8452d16af7112950f3d/README.md), [v2.1.1](https://github.com/ericreinsmidt/TortOS/releases/tag/v2.1.1).
- **ROCKNIX:** [README](https://github.com/ROCKNIX/distribution/blob/13d241a7d35fbe9b895ef04519f62bdb3a57d31f/README.md), [features](https://rocknix.org/), [adding games](https://rocknix.org/play/add-games/), [scraper](https://rocknix.org/configure/scraper/), [RetroAchievements](https://rocknix.org/play/retro-achievements/), [updates](https://rocknix.org/play/update/), [themes](https://rocknix.org/configure/themes/), [shaders](https://rocknix.org/configure/shaders/), [RK3326 systems](https://github.com/ROCKNIX/distribution/blob/13d241a7d35fbe9b895ef04519f62bdb3a57d31f/documentation/PER_DEVICE_DOCUMENTATION/RK3326/SUPPORTED_EMULATORS_AND_CORES.md), [Pixel 2 device tree](https://github.com/ROCKNIX/distribution/blob/13d241a7d35fbe9b895ef04519f62bdb3a57d31f/projects/ROCKNIX/devices/RK3326/linux/dts/rockchip/rk3326s-gkd-pixel2.dts) and [settings](https://github.com/ROCKNIX/distribution/tree/13d241a7d35fbe9b895ef04519f62bdb3a57d31f/projects/ROCKNIX/packages/hardware/quirks/devices/GameKiddy%20GKD%20Pixel2), [menu music](https://github.com/ROCKNIX/emulationstation-next/blob/f6c542872e3850c5f432929ead219547a897cd4a/es-app/src/guis/GuiMenu.cpp), [languages](https://github.com/ROCKNIX/emulationstation-next/blob/f6c542872e3850c5f432929ead219547a897cd4a/es-app/src/guis/GuiMenu.cpp#L1627-L1670), [20261101](https://github.com/ROCKNIX/distribution/releases/tag/20261101).
- **plumOS Pixel2:** [README](https://github.com/game-de-it/plumOS-pixel2_v2/blob/dec872c042229c1d38443f7e8e3fe962fc369e81/README.md), [network](https://github.com/game-de-it/plumOS-pixel2_v2/blob/dec872c042229c1d38443f7e8e3fe962fc369e81/docs/user/network.md), [updates](https://github.com/game-de-it/plumOS-pixel2_v2/blob/dec872c042229c1d38443f7e8e3fe962fc369e81/docs/user/updates.md), [folders](https://github.com/game-de-it/plumOS-pixel2_v2/blob/dec872c042229c1d38443f7e8e3fe962fc369e81/docs/user/storage.md), [system list](https://github.com/game-de-it/plumOS-pixel2_v2/blob/dec872c042229c1d38443f7e8e3fe962fc369e81/package/frontend-pixel2/systems.json), [scraper](https://github.com/game-de-it/plumOS-pixel2_v2/blob/dec872c042229c1d38443f7e8e3fe962fc369e81/package/app-layer-pixel2/bin/plumos-thumbnail-scraper), [languages](https://github.com/game-de-it/plumOS-pixel2_v2/tree/dec872c042229c1d38443f7e8e3fe962fc369e81/vendor/plumos-frontend/seed/share/frontend/lang), [v0.1.4](https://github.com/game-de-it/plumOS-pixel2_v2/releases/tag/v0.1.4).
- **The others:** [Knulli 20260511](https://github.com/knulli-cfw/knulli-linux/releases/tag/20260511), [muOS](https://github.com/MustardOS/mustardos.github.io/blob/HEAD/_data/devices/rk-pixel-2.yml), [twigUI](https://github.com/spruceUI/twigUI-next), [MinUI for the Pixel 2](https://github.com/NukeBomB3000/minui-gkd-pixel2).

</details>

## Screens

<div align="center">

<table>
  <tr>
    <td align="center"><img src="../res/readme/shelf.png" width="240" alt="The PlayStation shelf: Metal Gear Solid's box large, Crash Bandicoot and Spyro the Dragon beside it, a heart before the focused game's name"><br><sub>Your games, cover by cover</sub></td>
    <td align="center"><img src="../res/readme/favorites.png" width="240" alt="Favorites: Sonic The Hedgehog 2 between Metroid Fusion and Super Mario 64, Genesis under its name"><br><sub>Favorites from every system</sub></td>
    <td align="center"><img src="../res/readme/shelf-snes.png" width="240" alt="The SNES shelf: Super Mario World's box between Donkey Kong Country and Super Metroid"><br><sub>Box art the handheld finds itself</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/systems.png" width="240" alt="The Spotlight home: PlayStation's console large, the other systems in a row below"><br><sub>Every system, in pixel art</sub></td>
    <td align="center"><img src="../res/readme/gallery.png" width="240" alt="The Gallery home: PlayStation's console centered between its neighbors"><br><sub>Or the Gallery home</sub></td>
    <td align="center"><img src="../res/readme/media.png" width="240" alt="Metal Gear Solid's Cover and Video page: its cover now, the boxes, title screen and screenshots the sources offer, and its video"><br><sub>Pick a cover, and see it first</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/cheevo-notice.png" width="240" alt="An achievement's unlock notice: its badge, 'Unlocked · 10 points' over its name, and Zyper at the right"><br><sub>RetroAchievements, and Zyper cheers</sub></td>
    <td align="center"><img src="../res/readme/gamemenu-shader.png" width="240" alt="The in-game menu over a paused Spyro the Dragon, on its Display tab and Shader row: Sharp-Shimmerless, with the Game and Controls tabs beside it"><br><sub>A shader for each system, in the Display tab</sub></td>
    <td align="center"><img src="../res/readme/controls-tab.png" width="240" alt="The in-game menu's Controls tab over a paused Spyro the Dragon: Applies To This Game, D-pad as Stick Off, and the Pixel 2 drawn beside the rows with Y and B lit, Y now giving Cross and B Square"><br><sub>Change a button: the Pixel 2 shows which</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/portmaster.png" width="240" alt="Install PortMaster: its crane icon, PortMaster's version, what it is, and the download's bar at 9.8 of 24 MB"><br><sub>PortMaster with one press</sub></td>
    <td align="center"><img src="../res/readme/storage.png" width="240" alt="MENU > Storage: the card in one bar by part, three recommendations, then every system by size"><br><sub>What fills the card</sub></td>
    <td align="center"><img src="../res/readme/battery.png" width="240" alt="MENU > Battery Icon set to Time Left: the corner reads 3 h 25 min beside the battery"><br><sub>The battery, as time left</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/mp4.png" width="240" alt="MP4's shelf of an album, a film and a book, each marked with what it is"><br><sub>Your albums, books and films, in MP4</sub></td>
    <td align="center"><img src="../res/readme/info.png" width="240" alt="Metal Gear Solid's details: Synopsis, Year, Genre, File, Achievements and Favorite, and Y Favorite at the foot"><br><sub>A game's details, one button away</sub></td>
    <td align="center"><img src="../res/readme/menu.png" width="240" alt="The ZyperOS menu on its Games tab, About and Display beside it"><br><sub>The device's settings in six tabs</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/folders.png" width="240" alt="The Game Boy Advance shelf: the folder Commercial Owned as a pixel folder with 4 on its label, Friends Games beside it, 4 games under its name"><br><sub>Your folders, as you made them</sub></td>
    <td align="center"><img src="../res/readme/list.png" width="240" alt="The Game Boy Advance shelf as a list: four folders with their counts, then the games, each with a small card, the focused folder's card on the right"><br><sub>Or a list, per system</sub></td>
    <td align="center"><img src="../res/readme/list-inside.png" width="240" alt="Inside the folder Commercial Owned as a list: Golden Sun focused, its box art on the right, B Back"><br><sub>A folder open, its covers beside it</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/home-grid.png" width="240" alt="The Grid home: eighteen systems' consoles in three rows of six, each with its name, NES underlined, its whole name and 18 games under the grid"><br><sub>Or the Grid home, 18 systems at once</sub></td>
    <td align="center"><img src="../res/readme/grid-favorites.png" width="240" alt="Favorites as a grid of square cells: boxes of every shape from seven systems, the portrait and landscape ones whole over their own colors blurred, Sonic The Hedgehog 2 ringed"><br><sub>Every shape of art, at home in one grid</sub></td>
    <td align="center"><img src="../res/readme/grid-snap.png" width="240" alt="The PlayStation shelf as a grid, Metal Gear Solid's video snap opened two cells wide over its neighbors"><br><sub>A game's video opens wide in the grid</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="../res/readme/es-shelf.png" width="240" alt="The PlayStation shelf read from Knulli's psx folder: Metal Gear Solid's box between Crash Bandicoot and Spyro the Dragon, each with a play mark for its video"><br><sub>Your EmulationStation art, as it is</sub></td>
    <td align="center"><img src="../res/readme/info-rename.png" width="240" alt="Metal Gear Solid's details: File, Achievements, Favorite, Add to Collection, Cover and Video and Rename (chosen), and Y Favorite at the foot"><br><sub>Rename a game on the handheld</sub></td>
    <td align="center"><img src="../res/readme/rename.png" width="240" alt="The keyboard titled Rename, holding Metal Gear Solid (USA)"><br><sub>The new name, on the keyboard</sub></td>
  </tr>
</table>

<sub>The shots show real box art to show what the Scraper does. The games and their art belong to their owners: a new card comes with a few [free games](#free-games) by their authors, and with no other game and no art.</sub>

</div>
