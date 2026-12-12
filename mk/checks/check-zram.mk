CHECKS += check-zram
#| the compressed swap in memory every handheld turns on at its start (plastron's
#| `package/zyperos/zyperos-zram`, `/etc/init.d/zram`): each handheld's kernel config, found as
#| `tools/kernelcfg.sh` finds it, has `SWAP`, `ZSMALLOC` and `ZRAM` built in with LZ4 (zram's own
#| on Linux 7.1, the crypto API's on the A133's 4.9), where the Brick's patches before 0063 had
#| none; each image installs the script, runs it in its inittab right after ZyperOS's start, has
#| BusyBox's `swapon -p`, and on 4.9 keeps `vm.swappiness` within its 0 to 100; and the script on
#| stand-in files: half of MemTotal, LZ4 before the size, priority 100, swappiness 180 (100 with the
#| Brick's `/etc/default/zram`) and page-cluster 0, a `/dev/zram0` already a swap or set up
#| otherwise left alone, no zram, no LZ4 or a failed swapon said in the kernel's log with nothing
#| half done, and a port's usual check finding the swap taken

check-zram:
	@sh tools/zram-check.sh
