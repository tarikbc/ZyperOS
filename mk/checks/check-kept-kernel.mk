CHECKS += check-kept-kernel
#@ handhelds
#| a kernel Buildroot builds (the RK3326 handhelds', the RG35XX SP's, QEMU's) is built again in a kept
#| output when what it is built from changed: plastron's own `scripts/build.sh`, run on a copy with
#| Buildroot's `make` stood in and `plastron/buildroot/external.mk` read by the real one, builds the
#| kernel and each driver built against it (`rk915`, `aic8800`, `rtl8188eu`) once more after a change to
#| a patch, the config, a fragment, a device tree, the symbol list or a hook's line, or when the output
#| has no record, and leaves it when nothing or only a file's time changed; and each file of this tree
#| that a hook of the kernel's build or its config names is in that sum (`LINUX_PLASTRON_INPUTS`). No
#| kernel is built

check-kept-kernel:
	@sh tools/kept-kernel-check.sh
