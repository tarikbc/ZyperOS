#@ skips: linux
CHECKS += check-libco
#| the libco the cothread cores are built with keeps d8-d15 across `co_switch`, both ways
#| (`tools/libco-check.c`): ScummVM, Mupen64Plus-Next and ParallelN64 each get the side after of
#| `mk/patches/libco-aarch64-fpregs.patch` over their own `libco/aarch64.c` from
#| `mk/libco-aarch64.sh install`, and the cores `mk/core-stamp.sh`'s SHARED stamps with the patch
#| are the ones whose build scripts run it; the side before must be libretro-common 879c8d5's own
#| file and must fail (it lost all eight at every switch, and King's Quest I crashed in its first
#| transition), the side after must pass; install takes only an old file it knows; and
#| `mk/libco-aarch64.sh scan`, which `mk/payload.sh` and `tools/release.sh` run over every core,
#| finds the old `co_switch` in a program and passes the fixed one. The aarch64 parts run on an
#| aarch64 computer (CI's macOS job) or with `aarch64-linux-gnu-gcc` and `qemu-aarch64`; elsewhere
#| they say they skipped

check-libco:
	@sh tools/libco-check.sh
