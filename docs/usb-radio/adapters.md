# USB adapters with 5 GHz Wi-Fi and Bluetooth

Research snapshot for [the implementation plan](README.md) at ZyperOS `d16a5d58c`, 26 December 2026. The [USB ID index](usb-ids.csv) covers the entire Wi-Fi and loader alias set in the inspected G350 image. Search it for a lowercase `vendor:product` pair **after** any storage-mode switch.

**The baseline images had USB Bluetooth disabled.** See the [G350 pilot](TESTING.md) for the new build and the two adapters under test. This is a hardware shortlist for testing. It separates documented products from chip families that require more evidence. Only a test on the specific product, revision, handheld and image can establish concurrent operation. A manufacturer may reuse a name or a USB ID. No exhaustive worldwide list of rebrands can be inferred from Linux driver tables.

## Which unit to test first

1. **An RTL8821CU already on hand, if it exposes a Bluetooth interface.** ZyperOS has brought up `0bda:c820` on a [G350](../devices/g350.md) and joined and hosted Wi-Fi on an [RGB20S](../devices/r36s.md). Neither record establishes the association frequency or Bluetooth. For a documented specimen, Hardkernel names both the ID and the absence of a virtual CD on the 5BK. Check permitted channels against the exact unit. Hardkernel lists 5.725–5.825 GHz and reports a channel 161 test. A test confined to channel 36 could wrongly reject that unit.
2. **A TP-Link Archer TX10UB Nano, D-Link AX9U A1 or Edimax EW-7611UXB with the ID below.** All three are named in the [Linux 7.1.2 Wi-Fi table](https://github.com/gregkh/linux/blob/v7.1.2/drivers/net/wireless/realtek/rtw89/rtw8851bu.c) and explicitly handled in [btusb](https://github.com/gregkh/linux/blob/v7.1.2/drivers/bluetooth/btusb.c). This exercises a second Wi-Fi driver and non-Realtek vendor IDs.
3. **An ALFA AWUS036AXM or AWUS036AXML** for the first MediaTek trial. Check power and physical fit on the handheld before recommending either. These exercise separate Wi-Fi and Bluetooth firmware paths.

## Products with USB identification evidence

“Vendor” means the manufacturer identifies the product and ID. “Linux” means the driver or its commit identifies it. “Reported” means an individual unit was identified in an external report. IDs indicate where to start testing. The version column is the advertised Bluetooth version where established, independent of Wi-Fi frequency.

| Product | Bluetooth | USB ID and evidence | Wi-Fi module in image | Bluetooth investigation |
|---|---|---|---|---|
| [Hardkernel / ODROID WiFi Module 5BK](https://www.hardkernel.com/shop/wifi-module-5bk/) | 4.2 | `0bda:c820` vendor | `rtw88_8821cu` | Realtek HCI. Test direct enumeration first. |
| [ALFA AWUS036EACS](https://www.alfa.com.tw/products/awus036eacs_1) | Combo | [`0bda:c820` vendor](https://docs.alfa.com.tw/Support/Compat/) | `rtw88_8821cu` | Check the EACS suffix. ACS is a different product. |
| [TP-Link Archer T2UB Nano V1](https://www.tp-link.com/us/home-networking/usb-adapter/archer-t2ub-nano/v1/) | 4.2 | [`0bda:c820` reported for T2UB Nano](https://askubuntu.com/questions/1549400/how-to-install-drivers-for-tp-link-archer-t2ub-nano-ac600-usb-2-0-wi-fi-bluetoot) | `rtw88_8821cu` for that ID | Verify the actual revision and storage mode. The T2U lacks the B in its name. |
| [TP-Link Archer TX10UB Nano](https://www.tp-link.com/us/home-networking/usb-adapter/archer-tx10ub-nano/) | 5.3 | [`3625:010b` Linux](https://kernel.googlesource.com/pub/scm/linux/kernel/git/stable/linux-stable/%2B/dd889b8e3f9f92bd7fee2c7312450c941b9aa1b0) | `rtw89_8851bu` | Explicit Realtek handling. Capture both interfaces after any switch. |
| [D-Link AX9U rev. A1](https://www2.dlink.com/en/products/ax9u) | 5.3 | [`2001:332a` Linux](https://cos.googlesource.com/third_party/kernel/%2B/7c1e37878a2f53c8fb4c1ca0b9b93a5334e365f5) | `rtw89_8851bu` | Explicit Realtek handling. Do not transfer this result to AC13U. |
| [Edimax EW-7611UXB](https://www.edimax.com/edimax/merchandise/merchandise_detail/data/edimax/global/bluetooth/ew-7611uxb/) | 5.3 | [`7392:e611` Linux](https://kernel.googlesource.com/pub/scm/linux/kernel/git/stable/linux-stable/%2B/6dda9f06990544206289a8fa8524ae519a486f67) | `rtw89_8851bu` | Explicit Realtek handling. Verify UXB suffix. |
| [Edimax EW-7611UCB](https://www.edimax.com/edimax/mw/cufiles/files/download/datasheet/EW-7611UCB_Datasheet_English.pdf) | 4.0 | [`7392:b611` reported](https://github.com/batocera-linux/batocera.linux/issues/6637) | `rtw88_8821au` | No explicit `7392:b611` Realtek fixup in 7.1.2. Check class binding, setup and firmware. |
| [ALFA AWUS036AXM](https://www.alfa.com.tw/products/awus036axm) | 5.2 | [`0e8d:7961` reported](https://github.com/morrownr/USB-WiFi/issues/323) | `mt7921u` | MT7921AUN. Verify the controller requests the packaged firmware variant. |
| [ALFA AWUS036AXML](https://www.alfa.com.tw/products/awus036axml) | 5.2 | [`0e8d:7961` reported](https://github.com/morrownr/USB-WiFi/discussions/260) | `mt7921u` | Same family. [Linux field notes](https://github.com/morrownr/USB-WiFi/blob/main/home/FAQ.md#question-5) describe cross-radio startup issues on older kernels. |
| [LG AN-WF500 TV dongle](https://solutions.lg.com/us/tv-home-theater-accessories/lg-an-wf500-usb-dongle-adapter) | Combo | [`043e:3101` reported](https://manuals.plus/devices/usb/043e/device/3101) | `brcmfmac` | [BCM43242](https://media.digikey.com/pdf/Data%20Sheets/Cypress%20PDFs/BCM43242_RevD_Sep21%2C2016.pdf). Check for a usable HCI function, its own ID and Broadcom patch requirements. |
| Generic AX902, AIC8800D80 MCU1 | Combo | [`a69c:5721` to `a69c:8d81` reported](https://github.com/shenmintao/aic8800d80/issues/110) | `aic_load_fw` / `aic8800_fdrv` for the operational ID | Specific Debian report with a different loader and firmware. Defer pending MCU identification, firmware review and reproducible tests. |

## More products with both functions

The following products have vendor specifications or field reports. Where only a chip is known, the module is a **candidate**. Capture the actual post-switch ID and interface descriptors before adding a compatibility claim. Each linked name is a separate model, even when grouped by chip.

| Models and evidence | Chip or lead | What to verify |
|---|---|---|
| [ODROID WiFi Module 5B and COMFAST CF-813B](https://www.hardkernel.com/shop/wifi-module-5bk/), [CF-813B product page](https://comfastwifi.com/650m-mini-dual-band-bluetooth-42-wi-fi-wireless-network-card) | RTL8821CU family | Hardkernel describes 5B as sharing the chip and 5BK as an OEM CF-813B. Verify the individual USB IDs. |
| COMFAST [CF-726B](https://www.encomfast.com/uploadfile/Specification/CF-726B.pdf) and [CF-759BF](https://www.encomfast.com/uploadfile/Specification/CF-759BF.pdf) | RTL8821CU, Bluetooth 4.2 | Check `rtw88_8821cu` and HCI after ejection. |
| [EDUP EP-AC1662](https://www.edup.cn/usb-adaptersBr3/EPAC1662.html?act=specification) | RTL8821CU, USB 2.0 | Verify the operational ID and both interfaces. |
| [EDUP EP-AC1690S](https://www.edup.cn/usb-adaptersBr3/EPAC1690S.html?act=specification) | Dual-band 2×2 AC, Bluetooth 4.1 | Confirm silicon, USB transport and power draw. |
| [iGrentech LGX - L3 BT SE and TOP-4515AC](https://handhelds.wiki/R36S_Compatibility_Lists) | RTL8821CU, community reports on dArkOSen | Capture a 5 GHz association and HCI on each. The community list also mentions an unnamed, power-hungry RTL8822CU. |
| [LM Technologies LM845](https://www.lm-technologies.com/product/wifi-802-11ac-and-bluetooth-4-2-mini-usb-adapter-lm845/) | Realtek, Bluetooth 4.2 | Confirm silicon and ID before selecting the Wi-Fi and Bluetooth firmware. |
| [COMFAST CF-927BF](https://www.encomfast.com/uploadfile/Specification/CF-927BF.pdf) | RTL8822BU, Bluetooth 4.2 | Check `rtw88_8822bu` and the required Bluetooth configuration file. |
| [LM Technologies LM842](https://www.lm-technologies.com/product/wifi-802-11ac-bluetooth-5-0-2t2r-usb-combi-adapter-lm842/) | RTL8822CU, Bluetooth 5.0 | Confirm SKU and ID for `rtw88_8822cu`. Measure peak draw. |
| [BrosTrend WB1](https://www.brostrend.com/pages/wb1-specification), COMFAST [CF-943F](https://www.encomfast.com/wp-content/uploads/2025/11/CF-943F.pdf) and [CF-943AX](https://www.encomfast.com/wp-content/uploads/2025/11/CF-943AX.pdf) | RTL8851BU, Bluetooth 5.4 | Verify ID against the five `rtw89_8851bu` entries and confirm `btrtl` runs. |
| EDUP [EP-AX900](https://www.edup.cn/index.php/usb-adaptersBr3/EPAX900.html?act=specification), [EP-AX900S](https://www.edup.cn/index.php/usb-adaptersBr3/EPAX900S.html?act=specification), [EP-AX910](https://www.edup.cn/usb-adaptersBr3/EPAX910.html?act=specification) and [EP-AX910S](https://www.edup.cn/usb-adaptersBr3/EPAX910S.html?act=specification) | RTL8851BU, Bluetooth 5.3 | Check each revision and vendor ID for the Realtek Bluetooth setup path. |
| [UGREEN AX900 75109](https://eu.ugreen.com/sl/products/75109-amz) | Wi-Fi 6, Bluetooth 5.4 | Determine chip and ID. Verify both functions on Linux. |
| [ALFA AWUS036EAXM](https://www.alfa.com.tw/products/awus036eaxm) | MT7921AUN, Bluetooth 5.2 | Verify `mt7921u` ID and firmware. Test on USB 2.0. |
| [LM Technologies LM848](https://www.lm-technologies.com/product/wi-fi-6-802-11ax-usb-adapter-lm848/) | Wi-Fi 6, Bluetooth 5.2 | Identify its controller and USB 2.0 behavior. |
| [Mercusys MA20NB V1](https://www.mercusys.com/saudi/product/adapter/ma20nb/v1/), [MA60XNB V1](https://www.mercusys.com/en/product/adapter/ma60xnb/v1/), [MA60XHB V1](https://www.mercusys.com/en/product/adapter/ma60xhb/v1/) | AC650 or AX900 combos | Check each ID. Shared speed ratings cannot identify a chipset. |
| Simplecom [NW632](https://www.simplecom.com.au/simplecom-nw632-wi-fi-5-bluetooth-5-0-usb-adapter-dual-band-ac1200.html), [NW830](https://www.simplecom.com.au/simplecom-nw830-wi-fi-6-and-bluetooth-5-3-combo-usb-adapter-dual-band-ax900.html), [NW831](https://www.simplecom.com.au/simplecom-nw831-wi-fi-6-and-bluetooth-5-3-combo-usb-adapter-dual-band-ax900.html) | AC1200 or AX900 combos | Determine each ID, firmware and HCI transport. |
| [Cudy WU900H 1.0](https://www.cudy.com/en-us/products/wu900h-1-0) | AX900, Bluetooth 5.4 | Check the H model specifically. |
| [Tenda U11 and U11 Pro](https://ausite.tendacn.com/website/service/help) **only in editions explicitly sold with Bluetooth** | Regional listings include Bluetooth 5.4 | ZyperOS names a U11 for Wi-Fi. Verify exact revision, chip, MCU and descriptors before treating it as a combo. |
| [BrosTrend WB2P](https://www.brostrend.com/pages/wb2p-specification) | AIC8800M80, Bluetooth 5.4 | Outside the documented D80 firmware set. Treat as a separate port. |

## Chip and firmware coverage

A combo dongle usually exposes separate USB interfaces. In [a captured RTL8821CU descriptor](https://askubuntu.com/questions/1303035/rtl8821cu-wifi-bluetooth-usb-0bdac820), the wireless network interface and the Bluetooth interfaces have different classes. [Linux btusb](https://github.com/gregkh/linux/blob/v7.1.2/drivers/bluetooth/btusb.c) can bind a standard Bluetooth device or interface (`e0/01/01`) and apply vendor-specific setup, including Realtek `0bda` and MediaTek `0e8d`. An explicit entry in the setup table alone cannot make an absent interface enumerate. Some modules put Bluetooth on UART, have a separate USB product ID or need a different transport.

The following is a crosswalk for every module group in the [image inventory](usb-ids.csv). IDs in this section are **examples for locating the Wi-Fi driver**. Only the product evidence above and actual USB descriptors can establish what a retail unit implements.

### Realtek

The [7.1.2 btrtl USB controller table](https://github.com/gregkh/linux/blob/v7.1.2/drivers/bluetooth/btrtl.c) selects firmware by the controller's version and bus. Buildroot's `BR2_PACKAGE_LINUX_FIRMWARE_RTL_88XX_BT` includes `rtl_bt/rtl88*.bin` in its 20251011 firmware snapshot. Check the files requested on the exact revision. The existing `rtw88` and `rtw89` Wi-Fi firmware does a separate job.

| Chip | Wi-Fi module | Example USB ID | Bluetooth firmware under `rtl_bt/` |
|---|---|---|---|
| RTL8821AU | `rtw88_8821au` | `0bda:0821`, `7392:b611` | `rtl8821a_fw.bin` |
| RTL8821CU | `rtw88_8821cu` | `0bda:c820` | `rtl8821c_fw.bin` and optional `rtl8821c_config.bin` |
| RTL8822BU | `rtw88_8822bu` | [`0bda:b82c` multifunction](https://github.com/morrownr/88x2bu-20210702/blob/main/supported-device-IDs) | `rtl8822b_fw.bin` and **required** `rtl8822b_config.bin` |
| RTL8822CU | `rtw88_8822cu` | `0bda:c82c` | `rtl8822cu_fw.bin` |
| RTL8851BU | `rtw89_8851bu` | `0bda:b851` and the three AX900 IDs above | `rtl8851bu_fw.bin` |
| RTL8852AU | `rtw89_8852au` | `0bda:885a`, `0bda:885c` | `rtl8852au_fw.bin` |
| RTL8852BU | `rtw89_8852bu` | [`0bda:b852` multifunction, `b832` single function](https://github.com/morrownr/rtl8852bu-20250826/blob/main/supported-device-IDs) | `rtl8852bu_fw.bin` |
| RTL8852CU | `rtw89_8852cu` | `0bda:c85a`, `0bda:c85d` | `rtl8852cu_fw.bin` or `rtl8852cu_fw_v2.bin` depending on revision |

A shared driver also covers Wi-Fi-only variants. Keep RTL8811, 8812, 8814 and 8832 variants out of the combo list unless that product has separate Bluetooth evidence. [RTL8733BU](https://www.qogrisys.com/product/468.html) is a separate lead with no demonstrated matching Wi-Fi module here.

### Other controllers and transports

| Wi-Fi module and IDs | Evidence and next check |
|---|---|
| `mt7663u`, `0e8d:7663`, [LG LGSBWAC02 `043e:310c`](https://git.zx2c4.com/linux-rng/commit/drivers/bluetooth/btusb.c?id=467e98cda80fd2fd966bc21652335643b30dac8f) | MT7663BUN is a module example. `mediatek/mt7663pr2h.bin` is present in the inspected image. Check HCI and both radio start orders. |
| `mt7921u`, `0e8d:7961` | MT7921AU family. Buildroot's `MEDIATEK_MT7921_BT` firmware option installs `mediatek/BT_RAM_CODE_MT7961_1_2_hdr.bin`. The firmware archive also has a `_1a_2_hdr.bin` variant. Match the actual request. |
| `mt7925u`, `0e8d:7925` | `MEDIATEK_MT7925_BT` supplies `mediatek/mt7925/BT_RAM_CODE_MT7925_1_1_hdr.bin`. No particular retail combo validated. |
| `mt76x0u`, `0e8d:7650` and `mt76x2u`, `0e8d:7632` | Investigate MT7650U and [MT7662U](https://www.mediatek.com/products/broadband-wifi/mt7662u) modules such as HC-M7662BU1. Require the actual HCI ID and setup trace. The [btmtk setup path](https://github.com/gregkh/linux/blob/v7.1.2/drivers/bluetooth/btmtk.c) and [firmware list](https://github.com/gregkh/linux/blob/v7.1.2/drivers/bluetooth/btmtk.h) do not establish those older parts. |
| `mwifiex_usb`, `1286:2043` → `2044` and `1286:2052` → `204e` | 88W8797 and [88W8997](https://www.nxp.com/products/wireless-connectivity/wi-fi-plus-bluetooth-plus-802-15-4/2-4-5-ghz-dual-band-2x2-wi-fi-5-802-11ac-plus-bluetooth-5-3-solution%3A88W8997). Both operational IDs have Marvell handling in `btusb`. Verify the dual-band SKU, combo firmware and re-enumeration. |
| `rsi_usb`, `1618:9113`, `1618:9116` | Dual-band variants of [RS9113](https://www.mouser.com/catalog/specsheets/RS9113_Module_Family_Datasheet-8577218.pdf) and [RS9116](https://www.silabs.com/wireless/wi-fi/rs9116-wi-fi-transceiver-socs). [RSI coexistence](https://github.com/gregkh/linux/blob/v7.1.2/drivers/net/wireless/rsi/Kconfig) uses `BT_HCIRSI` through the Wi-Fi driver. Review [operating mode and firmware](https://github.com/gregkh/linux/blob/v7.1.2/drivers/net/wireless/rsi/rsi_91x_hal.c) including `rs9113_wlan_bt_dual_mode.rps` and `rs9116_wlan_bt_classic.rps`. Test separately from `btusb`. |
| `brcmfmac`, `0a5c:bd1f`, `043e:3101`, `0a5c:bd27`, `04b4:bd29` | BCM43242, LG's product above, [BCM43569](https://media.digikey.com/pdf/Data%20Sheets/Cypress%20PDFs/BCM43569_RevI_Jul1%2C2016.pdf) and [CYW4373](https://www.infineon.com/part/CYW4373). Identify the board-specific Bluetooth transport, patch and firmware license. USB Wi-Fi with UART Bluetooth would require additional wiring. |
| `aic_load_fw` and `aic8800_fdrv`, `a69c:8d80`, `a69c:8d81`, `368b:8d81` | The [pinned AIC8800D80 package](../../plastron/buildroot/package/aic8800/aic8800.mk) checks U02 firmware hashes, omits vendor Bluetooth-only files and leaves `CONFIG_AIC_ZLP_QUIRK` unset. The loader matches `8d80` and `8d81`, the network driver matches `8d81`. Trace the MCU and each USB transition. A loader alias for another chip cannot prove firmware support. Do not change a global quirk on the strength of the AX902 report. |

### Exclusions and controls

- **2.4 GHz controls** include the [guide's TL-WN725N v2/v3](../../site/blog/zyperos-wifi-adapter.html), RTL8723BU `0bda:b720`, RTL8723DU `0bda:d723` and Edimax EW-7611ULB / V2. Bluetooth alone cannot satisfy the two-radio requirement. `7392:a611` even has a Realtek entry in `btusb`.
- **Dual-band Wi-Fi by itself** is useful. The guide's Edimax EW-7822ULC, D-Link AC13U, ASUS USB-AC51 and ALFA AWUS036ACM have no confirmed Bluetooth function in this survey. Keep their Wi-Fi support.
- **Other image modules** with no substantiated dual-band USB combo product in this review are `8188eu`, `rtl8xxxu`, `rtw88_8723du`, `rtl8187`, `mt7601u`, `rt73usb`, `rt2500usb`, `usb8xxx`, `rt2800usb`, `rtl8192du`, `rtw88_8812au`, `rtw88_8814au`, `ar5523`, `ath6kl_usb`, `ath9k_htc` and `carl9170`. See [kernel coverage checks](../../tools/kernelconfig-check.sh) for omitted drivers.

## How the index was made

The local `plastron/out/g350-sdcard.img` identified as 1.1.2 had a SquashFS root A at LBA 163840 (512-byte sectors). The following read-only extraction returned the same alias file as the local G350 build target. Determine the offset and release again for another image.

```sh
unsquashfs -offset 83886080 -cat plastron/out/g350-sdcard.img \
  lib/modules/7.1.2/modules.alias > /tmp/g350-7.1.2.alias
sha256sum /tmp/g350-7.1.2.alias
```

The SHA-256 was `695a9436f42002e0e8c8d11c210ca5dc68041c70ac8a7168467d159745fc2c7a`.

1. Take all `alias usb:` rows. On **this image** remove the five phone and Ethernet modules `ipheth`, `cdc_ether`, `rndis_host`, `r8153_ecm` and `cdc_ncm`. Reclassify modules after changes to the image, especially after enabling Bluetooth.
2. Group the remaining 1,048 aliases from 34 modules by the exact lower-case VID:PID. Keep all candidate modules and interface class/subclass/protocol tuples. `any` indicates an unconstrained interface in the alias. This gives 1,021 distinct IDs, including loader IDs and overlapping drivers.
3. Match literal `USB_DEVICE(0xvvvv, 0xpppp)` entries immediately followed by `.driver_info = BTUSB_…` in the build's `btusb.c`. The CSV records the first flag only. Seven IDs intersect, comprising three AX900 products, two Marvell modules, one LG module and one 2.4 GHz Edimax. A blank means no such literal match. This search deliberately cannot resolve class matches, different Bluetooth IDs, other transports or usable bands.
4. The final column has selected research notes. The CSV is an audit of the image's module aliases, **never a runtime allowlist or a count of compatible products**. For each verified unit record the retail name, revision, pre/post IDs, interface descriptors, loaded drivers, firmware requests, handheld and board, build ID, allowed channels, actual joined frequency, Bluetooth profiles tested and simultaneous results.
