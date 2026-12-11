CHECKS += check-r36s-rk915
#| built-in Wi-Fi on the R36S clones with Rockchip's RK915 on their sdio slot: the rk915 package
#| (the driver at github.com/ImanolBarba/rk915's pinned commit, a module of the image's kernel, and
#| its two firmware files checked by their SHA-256 into /lib/firmware) on the R36S's image alone;
#| the kernel's two 9-r36s-rk915 patches (dw_mmc's `supports-rk915` slot, the FUNCE quirk by the
#| chip's compatible, as it answers with the WILC1000's SDIO ids) and the config the driver needs,
#| with no WILC1000 SDIO driver; `board/r36s/dts/rk3326-rk915.dtsi` (GPIO0_A2 as the slot's
#| mmc-pwrseq-simple, the slot non-removable and SDIO only, the chip's wifi@1); and usbrole loading
#| it by the card's SDIO alias. Host Python. The same script holds a built tree (`--dtb`), the dtsi
#| laid on the R36S's tree (`--kernel`, in `make r36s-kernel`) and an image's root (`--target`, in
#| the R36S's post-image: rk915.ko for its alias, both firmware files with their sums)

check-r36s-rk915:
	@python3 -I plastron/scripts/r36s-rk915-check.py
