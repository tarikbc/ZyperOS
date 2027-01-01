# USB radio test on the BatleXP G350

This is a development build for **one USB adapter at a time**. The [original investigation](README.md) and [hardware inventory](adapters.md) describe the starting image. The rows below are acceptance targets. No physical adapter has been qualified by these software tests.

| Adapter on hand | Wi-Fi to verify | Bluetooth to verify |
|---|---|---|
| RTL8723DU, often `0bda:d723` | `rtw88_8723du`, 2.4 GHz only. It should never offer 5 GHz on its own. | A separate USB Bluetooth interface, `btusb`, Realtek firmware and an HCI controller |
| RTL8821CU, often `0bda:c820` | `rtw88_8821cu`, 2.4 and 5 GHz. Test a 5 GHz-only access point and a name shared between bands. | The same test, **if this unit exposes Bluetooth**. Some products expose only Wi-Fi. |

Use the ID after any storage-mode switch. A chipset or Wi-Fi USB ID cannot prove the Bluetooth function is wired. If only Wi-Fi appears, record the USB interfaces before looking for a different driver.

## G350 launcher update for the radio test image

**Proven on 1.1.3-g350radio.1**. The G350 with the RTL8821CU was already connected at 5240 MHz. The same network was heard at 2437, 5240 and 5805 MHz. The scan completion event arrived 11.63 seconds after the request. The old launcher closed the socket at nine seconds, leaving only saved entries. It offered Auto and 5 GHz only on a network row heard on both bands. Bluetooth worked according to the owner.

The **1.1.3-g350radio.2** launcher reads the adapter's enabled frequencies before the scan. It accepts results when the supplicant sends its completion event. The control request and the scan have separate failure deadlines, following the shipped wpa_supplicant 2.11 sources in `src/common/wpa_ctrl.c` and `src/drivers/driver_nl80211_scan.c`. There is no minimum wait. A local replay with the G350 binaries and an isolated test socket reproduced the timeout on the previous launcher and returned the network on the updated launcher.

**Verified on the G350 with the RTL8821CU** (`0bda:c820`, `rtw88_8821cu`). With the updated launcher on the original radio image, the picker opened during scanning and responded to A, Left and Right. Rejoining the same saved network through the menu switched from 5240 MHz to 2437 MHz and back to 5240 MHz. The connected row agreed with `iw` and the supplicant on both bands. Each join completed with an IP address. Rejoining on Auto cleared the saved frequency restriction and connected at 5240 MHz.

**Verified on the same G350 after swapping to the RTL8723DU** (`0bda:d723`, `rtw88_8723du` and `btusb`). The boot ID and running launcher stayed the same. The device connected at 2437 MHz and reported 11 enabled channels, all at 2.4 GHz. The picker was absent during scanning and after the results arrived. One Down press selected the first network. Bluetooth loaded the RTL8723D firmware and powered on. A search from the Bluetooth menu found nine unnamed devices in BlueZ. The menu omits unnamed, unpaired devices. During discovery, a 1 MiB transfer over Wi-Fi passed its SHA-256 check.

**RTL8723DU playback with active Wi-Fi**. The launcher paired a realme Buds Air6 Pro headset and saved a controller-specific bond. The listener confirmed clear menu music. During a 16 MiB SSH transfer over 2437 MHz Wi-Fi, all five samples showed active 48 kHz stereo SBC playback. Bluetooth transmit bytes increased, the controller reported zero errors and all four 4 MiB blocks passed SHA-256 verification.

**RTL8723DU after a direct SSH reboot**. USB Accessories started off. The system reboot bypassed the [launcher power-off step](../../src/shelf_draw.c) that calls [usb_kept_save](../../src/main.c). The owner enabled the port and selected the network. Wi-Fi associated at 2437 MHz. Automatic joining with the port already powered remains unverified in this test. The Buds were bonded and trusted but disconnected about a minute after the adapter appeared. One manual connection restored clear stereo music without pairing again. A 4 MiB Wi-Fi transfer during playback passed SHA-256 verification.

### Automatic reconnection in 1.1.3-g350radio.3

**Proven causes on the previous launcher**

- A direct system reboot skipped the sole writer of `usb-kept`. The [launcher](../../src/usbdrive_screen.c) now records changes in the confirmed host role on demand-powered ports while it runs. It clears the marker on Off or a computer connection. The [existing startup rules](../../src/usbpower.c) still check incoming power, computer detection and whether an accessory appeared.
- The saved bond was trusted and a manual connection worked. The USB stack powered the controller without requesting the saved headset. [BlueZ 5.79's policy](https://github.com/bluez/bluez/blob/5.79/plugins/policy.c#L751-L752) handles specific disconnect events. Restoring a bond on a fresh boot does not trigger those events.

[The launcher](../../src/bt.c) saves the last trusted, bonded headset with a BlueALSA playback route per controller in `bt-audio-<controller>` under the device's userdata directory. The file contains the peer address only. On observing a powered controller without a current sink, it requests that device once. Disconnect or Forget clears the matching choice. A headset out of range can still be connected from the menu. The launcher never pairs a device automatically.

**Verified on the G350 with the RTL8723DU and realme Buds Air6 Pro**. The new launcher wrote both settings during playback. After `sync` and a direct SSH reboot, the boot ID changed. No menu input or manual connection command was used. Times below are kernel uptime.

| Seconds | Observed event |
|---:|---|
| 1.75 | USB host power requested from the saved state |
| 2.27 | Adapter `0bda:d723` enumerated |
| 5.09 | BlueZ registered the Buds' AVRCP input device |
| 7.64 | Wi-Fi associated at 2437 MHz |
| 17.00 | SSH confirmed the saved Buds connected and a live 48 kHz stereo SBC stream |

The log showed one successful automatic connection request. The listener confirmed clear music. Before and after a 4 MiB SHA-256-verified transfer over Wi-Fi, the A2DP transport was active and unmuted, HCI transmit bytes advanced and the controller reported zero errors. This reboot test covered the RTL8723DU only.

On a G350 already running the radio test image, the launcher patch replaces only `ZyperOS/zyperos.elf`, `ZyperOS/.files` and `ZyperOS/VERSION` on the data partition. Keep the rest of the directory. Skip step 1 below for this patch.

## First test without a console

1. Use a spare card and keep your current card unchanged. This change requires the new kernel, root filesystem and launcher together. A launcher-only update cannot add `btusb` to the original image. A development image may include your local SSH public key. Keep it private.
2. On the G350, connect one adapter through a data-capable USB-C host adapter. Under **MENU → Connections**, enable **USB Accessories**. If asked what you plugged in, choose **USB Accessory**. This is the same port used for a computer connection. Leave the cable disconnected during the radio tests.
3. Start with the **RTL8821CU**. Turn on **Wi-Fi**. Press **Y** to rescan. Join a 5 GHz-only network with **A**. Open Wi-Fi again and check that the connected row reports **5 GHz**. Use an access point and channel permitted in your region. A separate 5 GHz network name makes the first check unambiguous.
4. On the RTL8821CU, **Wi-Fi band** appears below the Wi-Fi switch, including while scanning. Press **A** on it to open the choices, or use **Left** and **Right**. Choose **2.4 GHz**, then press **A** on a network shared by both bands. Verify the connected row shows **2.4 GHz**. Repeat for **5 GHz**. A disconnected shared network shows **2.4/5 GHz**. Test a network seen on only the other band and check that the message offers a rescan or Auto. The picker starts at **Auto** on each visit. Apply Auto by pressing **A** on the network again to clear a saved restriction. Opening the menu alone leaves the saved setting intact.
5. If **Bluetooth** appears, open it, use **A** to turn it on, put headphones in pairing mode and press **Y** to search. Press **A** on the headphones to pair. Play audio while transferring a file over Wi-Fi. Check volume, dropouts and the file contents. Test a compatible gamepad separately if available. A game needs its own support for external controllers.
6. Switch Wi-Fi off and back on while playing audio. Switch Bluetooth off and back on during a Wi-Fi transfer. Verify that each radio works independently. Leave both on with the headset playing, reboot, and verify USB power, Wi-Fi and audio before using the controls. Disconnect the headset in the menu and verify the next boot leaves it disconnected. Press **A** to connect again. Press **X** and confirm to forget.
7. Unplug during playback and during a scan. Check that the speaker returns, the rows disappear and the launcher still responds. Replug without rebooting. Also boot with no dongle and insert it later.
8. Swap to the **RTL8723DU**. Expect no band picker. Open Wi-Fi and press **A** on the shared network to join on Auto, clearing a previous 5 GHz restriction. Expect **2.4 GHz**. Pair the same headphones again. A bond belongs to a specific controller. Forget them on one controller, reboot and check that the other controller still has its bond.
9. After unplugging the dongle, test a normal computer connection, USB File Transfer and Flash Drive mode. Safely eject before returning to the launcher. Test one more boot with the adapter.

## Optional evidence on the handheld

Use a local console or the development image's existing SSH access over Wi-Fi. A Wi-Fi or power-off test will disconnect that SSH session. These commands only inspect current state.

```sh
for f in /sys/bus/usb/devices/*/uevent; do
    echo "$f"
    grep -E '^(DRIVER|PRODUCT|INTERFACE|MODALIAS)=' "$f"
done
readlink -f /sys/class/net/wlan0/device
ls -l /sys/class/bluetooth/
for f in /sys/class/bluetooth/hci*/device; do readlink -f "$f"; done
iw dev wlan0 link
iw reg get
wpa_cli -i wlan0 status | grep -E '^(wpa_state|freq|ip_address)='
dmesg | grep -Ei 'btusb|bluetooth|rtl_bt|rtw88|firmware|usb-bt'
```

With Bluetooth on and its controller present, these checks show the stack and the audio route.

```sh
bluetoothctl show
bluetoothctl devices Connected
bluealsa-aplay -l
ls -l /run/usb-bt
if test -f /tmp/zyperos_btsink; then head -n 3 /tmp/zyperos_btsink; fi
```

- A completed Wi-Fi association, an IP address and `freq=5180`, for example, establish a 5 GHz connection on channel 36. Seeing a network in scan results alone does not establish the connection.
- If there is no HCI, check for a USB Bluetooth interface (normally `e0/01/01`) and the driver link. If there is an HCI but powering it fails, inspect the exact firmware request and error in `dmesg`.
- A Bluetooth link alone does not establish audio. The A2DP playback stream should appear in BlueALSA, followed by a sink file. A gamepad alone should never change the speaker route.
- With a headset known to support absolute volume, start at a low level and reboot. Check the **first automatic connection** before touching the Bluetooth menu. Expect `native` and `SoftVolume: false`. Step VOL− and VOL+ and verify the matching BlueZ transport's `Volume` changes in both directions. A later manual connection can mask missing service records at startup.
- Check the handoff when the PCM opens in software mode before the headset reports native volume. With both saved levels at 9 and the headset at a different low position, expect the BlueZ transport to reach 9. BlueALSA 4.3.1 skips unchanged [mixer writes](https://github.com/arkq/bluez-alsa/blob/v4.3.1/src/asound/bluealsa-ctl.c#L1051-L1098). Changing [SoftVolume](https://github.com/arkq/bluez-alsa/blob/v4.3.1/src/bluealsa-dbus.c#L977-L1008) alone leaves the headset where it was. The launcher closes the playback switch before removing software attenuation. Opening it with the requested level sends both controls together. Check the transport independently of the PCM reading.
- Test VOL− to zero, then VOL+ at Home and in a game. Check the selected A2DP sink with `bluealsa-cli info`. USB images report `native` on the third line of the sink file only when the matching BlueZ A2DP source transport exposes `Volume`. Expect `SoftVolume: true` with `software` or with the older two-line file. Both channels must follow the level and there should be no BlueZ unknown-property errors. Repeat after reconnecting.
- On USB Bluetooth, compare the same signal through Menu Music at 50%, a game and MP4, one at a time, with flat EQ and no fades or ducking. Each should send 25% amplitude with 2 dB of headroom, about 19.86% of the original signal before headset volume. MP4 takes its 2 dB in the decoder. Changing Menu Music must leave games and MP4 alone.
- Run `make check-pcmmix` on Linux to check the direct output helpers and the shared mixer in both native and software headset modes. Check that switching back to the speaker, wired headphones or a USB DAC restores the original gain.
- Exercise the full range **headlessly** with `make check-bt check-levels check-pkkeys check-portkeys-flow`. The G350 requests 0, 32 and 63 at 0/20, 10/20 and 20/20. The six red bars fill in 20 steps. Steps 1, 5, 10, 15 and 20 request 66, 79, 95, 111 and 127. Step 10 fills three bars, including on profiles with four local boost cells. Verify a new connection clears the override, mute stays independent and red cells add no software gain. For listening checks use low settings only. At 1/20, 2/20 and 3/20 expect requests of 3, 6 and 9. A headset may round them.
- Simulate two headsets. A native report of 33/127 should show 10/20, survive a reconnect through a different adapter and leave the second headset and speaker levels alone. Verify 0 is restored as mute. A software fallback must keep a separate level. Verify an incoming report updates the open mixer without an echo and that an above-cap request cannot unlock the red range.
- Record the build, printed adapter revision, USB ID and interface drivers, cold boot or hotplug, frequency, connection state, and the first error. Redact addresses, network names and personal identifiers. **Never share `bluetooth.json` or the supplicant configuration.** Both contain private credentials.

## What changed in this branch

- The [shared fragment](../../plastron/buildroot/board/zyperos/usb-radio.config) and [kernel source config](../../plastron/buildroot/board/px2/linux-px2.config) enable the USB radio stack for the G350, Pixel 2 and R36S images. The profiles gate the Bluetooth row on a live controller. The existing USB role owner handles module aliases and power.
- [Wi-Fi](../../src/wifi.c) subscribes to the supplicant before starting a scan. A completion event releases the results, including late 5 GHz entries. The client keeps BSSID, signal and security together and uses the selected radio's allowed frequencies. [The menu](../../src/wifi_menu.c) displays the associated frequency and follows roaming.
- [Bluetooth startup](../../plastron/buildroot/package/usbrole/src/bluetooth) runs BlueZ and BlueALSA on demand. [The listener](../../plastron/buildroot/package/usbrole/src/usb-bt.c) follows BlueZ adapters, media interfaces and BlueALSA playback streams over D-Bus. It selects a single controller by address and uses its current HCI path. Multiple controllers on a hub are unsupported.
- BlueZ keeps its working files under `/run/usb-bt`. Pair and forget operations atomically snapshot controller state to `.userdata/g350/bluetooth.json` on the G350. This avoids colon-containing filenames on exFAT and leaves no loop mount for Flash Drive mode to detach. The card copy is **unencrypted**. Keep the card and backups private.
- The snapshot excludes the service discovery cache. [BlueZ 5.79](https://github.com/bluez/bluez/blob/5.79/src/device.c#L3899-L3908) treats a saved service list as completed discovery, but [AVRCP](https://github.com/bluez/bluez/blob/5.79/profiles/audio/avrcp.c#L4151-L4168) needs the full service record to negotiate volume. For bonded classic A2DP sinks, startup omits the list from the working copy of `info`. BlueZ then [discovers services before connecting profiles](https://github.com/bluez/bluez/blob/5.79/src/device.c#L2475-L2513) with the existing pairing.
- This pilot covers **joining** 5 GHz networks. Hotspot and Link Cable hosting retain their 2.4 GHz default. No country is forced. Further adapter families and the other handhelds require separate hardware tests.

## Repeatable software checks

```sh
make -j4 check-bt check-link check-menus check-devices check-kernel-config \
  check-usbrole check-usbwifi check-usbpower check-wifi-start check-wifi-dhcp
make -C plastron kernel-config-check
```

`check-bt` runs [the radio tests](../../tools/usb-radio-check.py). Linux also exercises a private supplicant socket, BlueZ trust writes and audio resume across adapter swaps, failed connects, disconnects and forgotten devices. For the full build, follow the [build guide](../building.md), including the pinned core checks, then build the G350 image with `make -C plastron g350`.

## Results on this checkout

| Check | Result |
|---|---|
| G350 incremental development build | Passed. The packed root filesystem occupied 469,700,608 bytes in a 512 MiB slot. The image contains the local development SSH public key and starts Dropbear at boot. Keep it private. |
| Card inspection | Passed. The Wi-Fi aliases match `0bda:c820` and `0bda:d723`. A separate `e0/01/01` interface matches `btusb`. The required `rtl8723d_config.bin` link resolves to `rtl8821c_config.bin`. |
| Isolated copy of the packed root filesystem | The D-Bus system bus started. The service saved an empty pairing snapshot and stopped cleanly. BlueZ 5.79, BlueALSA 4.3.1 and iw 6.17 ran. |
| Private D-Bus with simulated adapters and audio streams | The G350 listener handled an empty boot, power-on and player registration on `hci3`, two headsets, unplug, replacement on `hci0` and shutdown. No Bluetooth hardware or audio output was involved. |
| Host and Linux checks | 24 targeted Make checks passed, plus kernel config regeneration, the Linux radio tests and the concurrent DHCP test. The main-branch preflight and hardware checks remain open. |

The cached cores in the original local `vendor` directory predated four patches. The build used a separate cache with freshly verified DSperate, FreeJ2ME, Virtual Boy and Parallel N64 builds. For DSperate, Ubuntu Noble's 3 November 2026 package snapshot reproduced the repository's pinned checksum with the x86-64 cross compiler. The current packages produced a different checksum. All core checks stayed enabled.

To reuse this checkout's separate cache when it is present, pass `ZYPEROS_VENDOR="$PWD/plastron/out/g350-radio-vendor"` to `make -C plastron g350` from the repository root. The normal build target writes `plastron/out/g350-sdcard.img`. Preserve any existing image there before rebuilding.
