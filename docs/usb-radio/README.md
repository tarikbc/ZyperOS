# USB Wi-Fi and Bluetooth on ZyperOS

Baseline analysis and proposal for `d16a5d58c`, 26 December 2026. [Adapter evidence and firmware](adapters.md) · [1,021 USB IDs from the G350 image](usb-ids.csv) · [Existing user guide](../../site/blog/zyperos-wifi-adapter.html)

**Implementation update** — [G350 test guide and implementation notes](TESTING.md). The build now targets RTL8821CU for 5 GHz plus Bluetooth and RTL8723DU for 2.4 GHz plus Bluetooth. The findings and proposed stages below describe the original checkout. The pilot uses a per-controller snapshot instead of the proposed loop filesystem.

**Start with a G350 and an RTL8821CU that exposes Bluetooth.** First establish a 5 GHz connection on the unchanged image. Then enable the USB Bluetooth stack and demonstrate that headphones continue playing during a 5 GHz transfer. Repeat on the Pixel 2 and R36S, then test a second controller family. Keep Wi-Fi, Bluetooth and the USB power switch independent.

| User goal | What the evidence establishes | Work to ship |
|---|---|---|
| Join an existing 5 GHz network | **Proven in source** that dual-band drivers ship and normal joins have no explicit band restriction. A simulated 5 GHz-only network appears in the real parser. | Verify real associations by frequency. Show available and connected bands. Allow an explicit 5 GHz choice on a shared network name. |
| Run a 5 GHz hotspot | **Proven** that the current hostapd configuration fixes the radio to 2.4 GHz channel 6. | Separate opt-in feature. Check AP capability and regulatory permissions per channel. Preserve the 2.4 GHz default. |
| Pair a Bluetooth device over USB | **Proven** that the shared kernel disables Bluetooth. The images also lack service integration and the profiles disable the menu. | Build the controller, firmware and services, handle hotplug, persist pairings and connect the existing audio UI. Validate gamepads separately. |
| Use both concurrently | **Unverified on hardware.** A chip name, Wi-Fi association, or USB High-Speed enumeration alone cannot establish it. | Measure each product revision on each board. Verify power, coexistence, disconnects and recovery. |

The inventory identifies 42 product names or labels, including provisional and regional variants. Eleven have USB identification evidence. The remaining 31 need a matching ID and interface capture. No combination has been qualified for both functions on these images. The exhaustive part is the module alias inventory for the inspected image. Its IDs include Wi-Fi-only devices, firmware loaders and overlapping drivers.

## Where to enable it

Scope follows `DEV_WIFI_ADAPTER` in the [device profiles](../../src/device/) and the [image mapping](../../config/handhelds). These six profiles share three RK3326-family image builds. Resolve actual board and port capabilities before offering either radio.

| Image and profiles | Existing port behavior | Integration constraint |
|---|---|---|
| [Pixel 2](../../src/device/pixel2_profile.c) · `px2_defconfig` | The [ID pin and accessory policy](../../plastron/buildroot/board/px2/rootfs-overlay/etc/default/usbrole) determine host mode. The user can answer USB Accessory or choose Automatic. | Respect [USB power decisions](../../src/usbpower.c), chargers and computer mode. An inserted plug alone does not authorize VBUS. |
| [BatleXP G350](../../src/device/g350_profile.c) · `g350_defconfig` | One USB-C port. `ROLE=demand` defaults to cold idle. Turn on **MENU → Connections → USB Accessories**. A still-valid request can survive a launcher restart. | Preserve host power across the virtual CD switch. Real unplug, incoming power or explicit Off must release it. The adapter cannot power itself up in cold idle. |
| [R36S](../../src/device/r36s_profile.c), [R36H](../../src/device/r36h_profile.c), [R46H](../../src/device/r46h_profile.c), [RGB20S](../../src/device/rgb20s_profile.c) · `r36s_defconfig` | The OTG port normally starts as host. [USB holds](../../src/usbport.h) can yield it for computer use, including transfer, SSH and cable play. [Boot overrides](../../plastron/buildroot/board/r36s/boot-prelude.cmd) apply on variants such as Y3506. | Test each board's real wiring. Preserve device-only overrides and relinquish both radios on loss of host mode. |

Some R36S-V22 boards, the R36XX and R36S Plus put Wi-Fi on the OTG lines. A free external host connection cannot be assumed. Ultra variants can use an RK915 over SDIO. The [R36S notes](../devices/r36s.md) describe the variants. Keep an onboard radio usable when another interface appears. Qualify simultaneous internal and external Wi-Fi separately. TrimUI and [RG35XX SP](../devices/rg35xxsp.md) use built-in radio paths outside the initial target. Use profile capabilities and device hooks throughout.

## How a plug becomes a connection

1. **Kernel and image.** [Build script](../../plastron/scripts/build.sh) assembles Buildroot 2026.02.3 from [defconfigs](../../plastron/buildroot/configs/) and flavor fragments. The shared Linux 7.1.2 [generated configuration](../../plastron/buildroot/board/px2/linux.config) comes from the ROCKNIX baseline and [Pixel 2 changes](../../plastron/buildroot/board/px2/linux-px2.config), with [G350](../../plastron/buildroot/board/g350/linux-g350.fragment) and [R36S](../../plastron/buildroot/board/r36s/linux-r36s.fragment) additions. The defconfigs and [external.mk](../../plastron/buildroot/external.mk) supply firmware, regulatory data and mode switching. [zyperos.config](../../plastron/buildroot/board/zyperos/zyperos.config) adds nl80211 hostapd with ACS off and Realtek's RTL8188EU driver for AP support. The [AIC package](../../plastron/buildroot/package/aic8800/aic8800.mk) has a separate loader and firmware.
2. **USB role and binding.** [usbrole](../../plastron/buildroot/package/usbrole/src/usbrole.c) owns the port. It enumerates devices present at startup and listens for kernel events. USB and SDIO `MODALIAS` values go through `modprobe` and `modules.alias`. A whole-device bind with a matching [switch rule](../../plastron/buildroot/package/usbrole/src/rule.c) invokes `/lib/udev/usb_modeswitch /<name>` without a udev daemon. IDs such as `0bda:1a2b`, `148f:2878`, `0e8d:2870` and `a69c:5723` may belong to the installer disk. The operational device enumerates again. The G350 distinguishes the switch from removal of an operational accessory.
3. **Driver and firmware.** USB interface matches select drivers. Wi-Fi registers a wireless PHY and network device. The shared [kernel patches](../../plastron/buildroot/board/px2/patches/linux/) include three rtw88 fixes for RTL8821CU power, RX teardown and shutdown, plus DWC2 patch 044 for disconnecting host children on a role change. Turning off one function must leave a sibling function powered.
4. **Presence and user intent.** [G350](../../src/device/g350.c) and [R36S](../../src/device/r36s.c) reuse [Pixel 2 code](../../src/device/pixel2.c). The adapter path tests `/sys/class/net/wlan0` in `plat_has_wifi()`. The [Pixel 2](../../sd/pixel2/device.sh), [G350](../../sd/g350/device.sh) and [R36S](../../sd/r36s/device.sh) card scripts follow that interface every two seconds. [launch.sh](../../sd/zyperos/launch.sh) rereads the saved `WIFI` setting on arrival and honors the existing `wifi=usb` reset hold. Removal stops the supplicant. This single-name observation can miss a rapid replacement. Verify that risk with event traces.
5. **Joining and addressing.** The [locked start/stop script](../../plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/wpa_supplicant) runs `wpa_supplicant` on `wlan0` with `-W -D nl80211` and `$USERDATA_PATH/wifi/wpa_supplicant.conf`. `wpa_cli -a` hands join/drop events to [wifi-dhcp](../../plastron/buildroot/board/px2/rootfs-overlay/usr/lib/zyperos/wifi-dhcp), the sole owner of `udhcpc`. [wifi-watch](../../plastron/buildroot/board/px2/rootfs-overlay/usr/lib/zyperos/wifi-watch) already reads `FREQUENCY`. [wifi.c](../../src/wifi.c) uses the control CLI for scan, saved networks and connection state. A completed association and IP address establish a usable connection in the UI.
6. **Menu and hotspot.** [Wi-Fi menu](../../src/wifi_menu.c) and [menu runner](../../src/menu_runner.c) select a normal network by SSID. [Link](../../src/link.c) can select a specific BSSID for a temporary connection. [hotspot.c](../../src/hotspot.c) takes the interface away from the supplicant, runs hostapd with `hw_mode=g` and `channel=6` plus DHCP service, then restores station use. Changes affect Wi-Fi File Transfer, Player 2 and Link.

### What the scan actually loses

I ran `wifi_scan_parse()` against these synthetic `scan_results` rows on the host. The BSSID column below gives the final byte of `02:00:00:00:00:xx`. All secured inputs used `[WPA2-PSK-CCMP][ESS]`.

| SSID | BSSID / MHz / dBm / security, in input order | Result today |
|---|---|---|
| Both | 01 / 2437 / −30 / WPA2, 02 / 5180 / −41 / WPA2 | One row, 01, −30, secured |
| Only5 | 03 / 5200 / −36 / WPA2 | One row, 03, −36, secured |
| Mismatch | 04 / 2437 / −50 / open, 05 / 5240 / −34 / WPA2 | One row, **05, −34, open** |

**Proven cause.** The parser splits the frequency into `f[1]` and discards it. For a stronger duplicate it copies the signal and BSSID while retaining the first row's security flag. That can show the wrong password prompt. The ordinary join leaves the BSSID to the supplicant, so the displayed strongest BSSID cannot establish which band was joined. No real association or downgrade was tested.

**Risks to measure.** The 8,192-byte scan buffer, the [24-network cap](../../src/wifi.h) before sorting and the stable-count polling in `wifi_scan_poll()` can affect dense or slow scans. Test them with actual results and completion events before attributing any missing network to scan timing.


## Bluetooth gaps and precedents

| Layer | Evidence in this checkout | Implication |
|---|---|---|
| Kernel | [linux-px2.config](../../plastron/buildroot/board/px2/linux-px2.config) disables `BT`, `RFKILL`, `HID_SUPPORT` and module unloading, and trims unused symbols. The inspected G350 image has no `btusb`. | A matching Wi-Fi interface can work with the HCI controller entirely absent from Linux. A menu switch cannot fix this. |
| System | G350 image lacks `rtl_bt` firmware, BlueZ, BlueALSA, the Bluetooth helpers and `iw`. It contains `dbus-daemon`. [post-build.sh](../../plastron/buildroot/board/px2/post-build.sh) removes its automatic startup. | Provide complete firmware and a single owner for on-demand D-Bus and Bluetooth startup. Verify the final filesystem after pruning. |
| Launcher | [plat_has_bluetooth()](../../src/profile.c) returns the static profile flag. The six profiles set it false. [Connections](../../src/sysmenu_screen.c) and [main.c](../../src/main.c) gate the UI and audio. Their [build descriptors](../../src/device/) omit `DEV_HELPER_BTPLAYER` and `DEV_HELPER_BTALSA`. | Separate hardware policy from live controller state. Package the helpers through [cross.mk](../../mk/cross.mk), [payload.sh](../../mk/payload.sh) and [card-scripts.sh](../../mk/card-scripts.sh). |
| Runtime | [bt.c](../../src/bt.c) and [bt-alsa.sh](../../sd/zyperos/bt-alsa.sh) assume `hci0`. Some paths enumerate every adapter's bonds, others cache an address. The trusted classic `LinkKey` check misses LE-only bonds. `bt_disconnect_others()` can disconnect devices besides headsets. | Select the live adapter by identity, keep pairings separate, and make audio switching profile-specific. An HCI index can be reused on a swap. |
| Persistence | [Brick's post-build](../../plastron/buildroot/board/brick/post-build.sh) links BlueZ and BlueALSA state into an ext4 partition. The [G350 layout](../../plastron/buildroot/board/g350/genimage.cfg) and its siblings use read-only system slots and exFAT data. | BlueZ needs writable state, Unix permissions and directories named for colon-separated addresses. Direct storage on exFAT is unsuitable. |

**Upstream, stock and other firmware evidence**

- Linux [btusb](https://github.com/gregkh/linux/blob/v7.1.2/drivers/bluetooth/btusb.c) binds USB Bluetooth independently of Wi-Fi. The repository's [ROCKNIX baseline](../../plastron/buildroot/board/px2/linux.config.rocknix) has modular Bluetooth and `btusb` with Realtek and Broadcom support, RFKILL and UHID. Its MediaTek helper is off. [Pixel 2 documentation](https://gkdpixel.com/pixel-2/) describes the stock IUX/ROCKNIX platform and USB requirement for both radios.
- [G350 PCB, stock device tree and live traces](../devices/g350.md) explain why the ID pin cannot provide insertion detection. ZyperOS measured 4.991 V in host mode and brought up `0bda:c820` and `0bda:d723` as `wlan0`. The reported 480 Mbps is USB bus speed. [G350 community guidance](https://handhelds.wiki/BATLEXP_G350_Buying_Guide) lists dual-band Wi-Fi via OTG. [ArkOS setup](https://www.joeysretrohandhelds.com/guides/batlexp-g350-setup-guide/) also uses an external adapter.
- [R36S stock and board notes](../devices/r36s.md) document host mode and the RGB20S RTL8821CU trial. An [ArkOS-R3XS report](https://github.com/AeolusUX/ArkOS-R3XS/issues/229) describes both bands after a disk-to-Wi-Fi switch. A [Plus report](https://github.com/AeolusUX/ArkOS-R3XS/discussions/233) describes interference with onboard Wi-Fi. These are test leads. No controlled stock-firmware comparison of simultaneous 5 GHz and Bluetooth was available.
- ZyperOS already supports Bluetooth through the [Brick](../../plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/bluetooth) and [Smart Pro S](../../plastron/buildroot/board/smartpros/rootfs-overlay/etc/init.d/bluetooth) scripts. Reuse their D-Bus, BlueZ, BlueALSA and player contracts. Their UART attach, fixed rfkill index and chip-specific power sequencing belong to those boards.

## Implementation plan

Treat the stages as independently testable changes. Wi-Fi client work and Bluetooth image work can proceed independently after the baseline. The first combined milestone is 5 GHz station mode plus stereo Bluetooth audio. Gamepads and 5 GHz hosting have distinct acceptance tests.

### 1. Establish the baseline on the unchanged card

Record the image ID, handheld, board, battery level, adapter revision and OTG path. Capture the port role, whole-device and interface descriptors, `modalias`, driver links, firmware requests and USB ancestry at boot and hotplug. Check at least one directly enumerating unit and one storage-mode unit. Use a legal 5 GHz-only AP on a channel supported by the actual adapter, then a 2.4 GHz-only AP and a shared SSID. Include a 2.4 GHz-only adapter as a control.

```sh
# Run on the handheld over a suitable console. Redact identifiers before sharing.
cat /sys/bus/usb/devices/*/uevent
readlink -f /sys/class/net/wlan0/device
wpa_cli -i wlan0 status
wpa_cli -i wlan0 signal_poll
wpa_cli -i wlan0 scan_results
```

Require `wpa_state=COMPLETED`, `freq=` in the expected band, an IP address and a successful local transfer. Compare `FREQUENCY` from `signal_poll`. Check the AP's station record where available. On a diagnostic build add `iw phy`, `iw reg get` and `iw dev wlan0 link`. Classify failures by the first missing step, from host power through enumeration, switch, driver, firmware, allowed channels, scan, authentication and DHCP. Do not patch a driver on the basis of a network name alone.

### 2. Make Wi-Fi band selection observable and reliable

1. In [wifi.h](../../src/wifi.h) and [wifi.c](../../src/wifi.c), parse MHz into each BSS record and keep its BSSID, security flags and signal together. Group compatible records by SSID and security, aggregate their available bands, and keep the strongest complete record. Make conflicting security choices explicit. Never silently turn a saved protected network into an open join. Keep the Link path keyed by BSSID.
2. Subscribe to [supplicant control events](https://w1.fi/wpa_supplicant/devel/wpa__ctrl_8h.html) before requesting a scan. Handle completion, busy, failure and interface removal. Test delayed results and truncation. If needed, enumerate individual BSS records through the control interface and rank them before applying the display limit. Preserve the DHCP action monitor.
3. Show **2.4 GHz**, **5 GHz** or **both** beside a scan result. Show the associated frequency from `STATUS` on the connected row and refresh it on roaming. Leave an unknown value unknown and distinguish 6 GHz. Update the menu, localized strings, saved-network lookup and headless fixtures.
4. Default to **Auto**. Offer **5 GHz only** per compatible saved network. The built `wpa_supplicant-2.11/wpa_supplicant/wpa_supplicant.conf` documents a network-level `freq_list` for BSS selection. Derive it from the active PHY and [cfg80211 regulatory information](https://docs.kernel.org/driver-api/80211/cfg80211.html). Store the preference separately, regenerate it when the adapter or rules change, and clear the restriction on Auto. Keep roaming within the band. Avoid a global scan filter or permanent BSSID pin. If no legal channel remains, explain why and offer Auto. Roll back a failed edit without losing credentials.
5. Respect the driver's and regulatory database's limits. If a country setting is needed, take a validated user selection, apply it through the normal wireless stack and read back the effective rules. Never infer location from language, force a country to unlock channels or assume that every SKU supports channel 36.

### 3. Build the USB Bluetooth stack

Change the source kernel fragment, regenerate with `make -C plastron kernel-config` and compare with `make -C plastron kernel-config-check`. Extend [kernel checks](../../tools/kernelconfig-check.sh) and image assertions for all three flavors. Use a Buildroot fragment referenced only by their flavor manifests. Preserve the other images and existing wireless modules.

| Test in temporary configurations | Result and decision |
|---|---|
| G350 Linux 7.1.2 `olddefconfig` with `CONFIG_BT=m`, `BT_BREDR=y`, `BT_LE=y`, `BT_HCIBTUSB=m`, `BT_HCIBTUSB_RTL=y`, `BT_HCIBTUSB_MTK=y`, `BT_RFCOMM=m`, `RFKILL=y`, `HID_SUPPORT=y`, `HID=y`, `HID_GENERIC=y` and `UHID=y` | The control configuration was stable. The trial also selected controller helpers, crypto dependencies, `RSI_COEX`, `BT_HCIRSI`, USB and I²C HID, Bluetooth debugfs and RFKILL LEDs. Review the full diff, especially the RSI operating mode and new input devices. Keep dependencies justified by the chosen profiles. RFCOMM is for HFP if retained. |
| Buildroot 2026.02.3, all three defconfigs with their release fragments, then temporary `olddefconfig` | All 11 requested symbols survived. Under `BR2_PACKAGE_` these were `BLUEZ5_UTILS` plus `_CLIENT`, `_TOOLS`, `_DEPRECATED`, `_PLUGINS_HID` and `_PLUGINS_HOG`, `BLUEZ_ALSA`, `LINUX_FIRMWARE_RTL_88XX_BT`, `LINUX_FIRMWARE_MEDIATEK_MT7921_BT`, `LINUX_FIRMWARE_MEDIATEK_MT7925_BT` and `IW`. BlueALSA pulled in audio and SBC. |

These were configuration experiments. Build and inspect the real images before accepting the feature. Include deprecated BlueZ tools only while users of `hciconfig` and `hcitool` remain. Keep `iw` for diagnostics or use nl80211 directly. Verify firmware names against [the controller matrix](adapters.md), applicable licenses, module dependencies, aliases, trimmed symbols, executable helpers, D-Bus policy, ALSA plugins, compressed size, boot slots, update payload and idle resource cost. Test that the Wi-Fi driver releases only its own interfaces. A missing vendor setup entry needs a matching upstream fix or a demonstrated device-specific correction.


### 4. Handle independent hotplug and power

Keep `usbrole` responsible for USB roles, switching and alias loading. A shared radio service should subscribe to kernel network and Bluetooth events **before** enumerating existing interfaces, reconcile identities once, and serialize transitions. Use the existing scripts for supplicant and DHCP ownership. Retire the adapter polling path as the event-driven owner takes over. Prevent a second owner on startup.

- Track USB parent path, enumeration instance, interface index, PHY, HCI index and BlueZ controller address. Map each function to its own device. Two functions can arrive in either order, and an adapter may expose only one. Only claim a combo when their physical relationship is established. Invalidate work from a previous enumeration on removal.
- Keep the current single-WLAN policy initially. On boards with an onboard WLAN, protect it from accidental selection changes. For explicit external selection, pass the chosen interface through [wifi.c](../../src/wifi.c), init, DHCP, signal monitoring, hotspot, Link, transfer and connectivity checks together. Test both probe orders before enabling that case.
- Give the profiles a Bluetooth policy such as absent, built-in or USB. Report USB states including missing, initializing, off, ready, blocked and failed. On insertion restore each radio's own preference from [boot settings](../../sd/zyperos/launch.sh). Default Bluetooth off on first attachment. Honor Wi-Fi's existing reset hold. A Bluetooth firmware error must leave working Wi-Fi usable, and vice versa.
- For an enabled controller, prepare state, ensure a single system bus, then start `bluetoothd`. Observe D-Bus name ownership and ObjectManager additions/removals, set [Adapter1.Powered](https://github.com/bluez/bluez/blob/master/doc/org.bluez.Adapter.rst) for the selected adapter and wait for property changes. Coordinate BlueZ AutoEnable with the saved switch. Register BlueALSA and the player when the relevant services exist. Report failures with the responsible layer. Never use `hciattach`, a hard-coded rfkill node, a timed restart or a whole-device reset for USB.
- Bluetooth Off stops discovery, clears routes and powers down that controller through BlueZ. Wi-Fi Off stops its station or AP and DHCP. Neither cuts VBUS. On physical removal or role loss cancel pending operations, release profile resources, clear stale UI state and retain preferences. On a deliberate port handoff, quiesce clients before yielding the port. Handle surprise removal even when no final command can reach the controller.

For the pilot, [rtw8821cu.c](https://github.com/gregkh/linux/blob/v7.1.2/drivers/net/wireless/realtek/rtw88/rtw8821cu.c) matches `0bda:c820` on `ff/ff/ff`. [rtw8821c.c](https://github.com/gregkh/linux/blob/v7.1.2/drivers/net/wireless/realtek/rtw88/rtw8821c.c) sets `RTW_BAND_2G | RTW_BAND_5G`. [rtw88 main.c](https://github.com/gregkh/linux/blob/v7.1.2/drivers/net/wireless/realtek/rtw88/main.c) registers both bands and derives shared-antenna and coexistence flags from eFuse. [coex.c](https://github.com/gregkh/linux/blob/v7.1.2/drivers/net/wireless/realtek/rtw88/coex.c) handles 5 GHz antenna routing. Leave this to the driver and inspect its actual behavior if concurrent use fails.

### 5. Keep bonds, audio and input working across swaps

**Persistence proposal.** Prototype a private ext4 filesystem in a file under the device's `.userdata`, preserving both update slots and existing cards. The G350 kernel has loop and ext4 support and the target has `mke2fs` and `e2fsck`. Verify the mount tools on every image. Size the file from measurements of pairing and update workloads. Create it atomically on first use, validate ownership and contents, mount at a controlled root-only location with `nodev,nosuid,noexec` and link the state directories at image build time as Brick does. Treat removable media as untrusted. Root-only runtime permissions offer no secrecy to someone with the card. If the backing file is invalid or storage is full, surface the failure and preserve existing bonds.

[Port cleanup](../../sd/zyperos/launch.sh) currently detaches card-backed loop devices. Give it explicit ownership information so it leaves the Bluetooth mount alone. Before Flash Drive export, data unmount or shutdown, stop state writers, flush, unmount and detach in order. Refuse an unsafe export. Remount on return before resuming services. Exclude keys and state files from transfers over the web, sync and log packs. Test this storage design against interrupted writes, updates and rollback before adopting it.

**Pairing and audio.** Adapt [bt_screen.c](../../src/bt_screen.c), [bt_menu.c](../../src/bt_menu.c), [bt.c](../../src/bt.c), [bt-alsa.sh](../../sd/zyperos/bt-alsa.sh) and [btplayer](../../tools/btplayer.c) to the chosen controller. Scope trust, bonding, reconnect, forget and manual-disconnect state by local and peer identity. Keep pairing user-initiated and close the pairing window on every exit. Check persisted classic and LE bonds after a daemon restart. Replace fixed `/org/bluez/hci0` media registration with the selected adapter path.

Use BlueALSA's A2DP source with SBC first. Follow [Brick's ALSA configuration](../../sd/brick/device.sh) for `ALSA_CONFIG_PATH` and `.asoundrc`. Publish `/tmp/zyperos_btsink` only for a usable audio transport. Update [routing](../../src/aout_route.c) and [volume](../../src/btvol.c) on transport changes. Restore the appropriate speaker, wired headset or USB DAC when it disappears. Test menu, music, games and ports. Qualify HFP separately if required.

**Controllers.** Enable BlueZ HID and HID-over-GATT with UHID. Ensure switching headphones leaves a paired controller connected. [Platform input discovery](../../src/device/pixel2.c) can choose the first eligible `BTN_SOUTH` device. Preserve the internal pad, distinguish virtual input and verify player assignment in Diatom, menus and ports. Pairing alone does not establish that a game receives input.

### 6. Offer 5 GHz hosting separately

Keep the compatible 2.4 GHz default. In [hotspot.c](../../src/hotspot.c) query the selected PHY for AP mode and effective channel permissions before taking the station down. For the initial 5 GHz option use `hw_mode=a` and an allowed non-DFS channel with initiation permitted. Exclude disabled, radar-required and no-IR channels. Keep existing authentication and DHCP behavior. Wait for hostapd's enabled state and confirm the actual frequency from a client. On failure restore prior station state, explain the error and offer 2.4 GHz explicitly. Test File Transfer, Player 2 and Link independently, including a peer that supports only 2.4 GHz.

## Verification and release gates

| Test | Required observations |
|---|---|
| Cold boot, hotplug, CD switch, quick replacement, missing firmware and reversed probe order | Each interface has the intended driver. One service owner per function. No duplicate DHCP clients, stale adapter state or host-power loss during switching. A single-radio device keeps working. |
| 2.4 GHz, 5 GHz, same SSID, different security, crowded scan, roam, no permitted channel | Correct band and security appear. Auto and 5 GHz only behave as requested. Validate association frequency, IP and a local file transfer. A failed edit leaves the original profile usable. |
| Bluetooth alone, both on, either off first, new controller at the same index | Discovery, pairing, disconnect, reconnect and forget act on the selected controller. A2DP audio and input survive independent Wi-Fi changes. No cross-adapter bonds. |
| Audio plus sustained 5 GHz transfer and gamepad input, repeated on 2.4 GHz | Record transfer integrity, throughput, audio underruns, input loss, USB disconnects, VBUS/current and battery behavior against single-radio runs. Investigate resets or drops before qualification. |
| Unplug during pairing, transfer or playback, suspend/resume, USB role changes, port exit, Flash Drive, A/B update and rollback | Audio falls back, the menu stays usable, bonds survive, and power follows each board policy. No corrupt state, blocked exports or unrelated device regressions. |
| Rollout | Begin with G350 plus a confirmed RTL8821CU combo. Repeat on Pixel 2 and a host-capable R36S. Include an RTL8851BU OEM ID and MT7921AU, a switchable unit and a Wi-Fi-only control. Record separate results for R36H, R46H, RGB20S and each affected variant before claiming support. |

**Checks run for this draft.** The following existing headless tests passed on the checkout. The concurrent DHCP case skipped on macOS without `flock` and passed in the Linux builder. The parser exercise and configuration trials above used temporary files. These tests establish a baseline for existing code.

```sh
make -j 4 check-kernel-config check-modeswitch check-usbrole check-usbpower \
  check-wifi-start check-wifi-dhcp check-wifi-watch check-wifi-held check-link \
  check-bt check-audioout check-usbwifi check-usbhold check-logpack check-devices
```

**Before shipping.** Add failing-first tests for the scan cases, frequency policy, control events, composite USB descriptors, hotplug ordering, Bluetooth lifecycle, controller-specific storage, routing and legal AP selection. Add image checks for all three flavors. Use [CONTRIBUTING.md](../../CONTRIBUTING.md), a claimed Board item, every applicable [PR template section](../../.github/pull_request_template.md) and [the build guide](../building.md). Run `make preflight` on main with the changes merged and `make check-handhelds` if adding a handheld or a row for one in a shared file. Publish the tested combinations in the adapter guide and device notes. No firmware was changed or rebuilt, no physical unit was tested and no release gate is claimed by this draft.
