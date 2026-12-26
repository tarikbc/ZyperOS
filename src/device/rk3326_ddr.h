/* SPDX-License-Identifier: GPL-3.0-only */
/* The RK3326's memory type for the log pack's hardware report: what the
 * loader's memory init found, which it leaves in the chip's registers and
 * plastron's setuplog reads the same way at a first start. Whether a clone's
 * RAM is the DDR3 of the first R36S or LPDDR3 decides what its memory can be
 * driven at (docs/devices/r36s.md), and no file of the kernel says it. */
#ifndef ZYPEROS_RK3326_DDR_H
#define ZYPEROS_RK3326_DDR_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef __linux__
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

/* From PMUGRF's OS_REG2 and OS_REG3 (Rockchip's SYS_REG: the type's low three
 * bits in OS_REG2 15:13 and, from version 3 in OS_REG3 31:28, its high two in
 * OS_REG3 13:12) and DDR_GRF_CON1 (bits 15:14 set: the PX30S), as setuplog
 * writes it: "LPDDR3 (OS_REG2 0x0000CAA0, OS_REG3 0x30000001)". "" where the
 * loader left nothing. */
static inline void rk3326_ddr_from(uint32_t reg2, uint32_t reg3, uint32_t con1, char *out, size_t n)
{
	static const char *const TYPE[32] = {
		[0] = "DDR4", [3] = "DDR3", [5] = "LPDDR2", [6] = "LPDDR3", [7] = "LPDDR4"
	};
	unsigned t = (reg2 >> 13) & 7;

	if (!n) return;
	out[0] = 0;
	if (!reg2 && !reg3) return;
	if (reg3 >> 28 >= 3) t |= ((reg3 >> 12) & 3) << 3;
	snprintf(out, n, "%s (OS_REG2 0x%08X, OS_REG3 0x%08X)%s", TYPE[t] ? TYPE[t] : "unknown",
	         (unsigned)reg2, (unsigned)reg3, (con1 >> 14 & 3) == 3 ? ", PX30S" : "");
}

#ifdef __linux__
/* One register, read through /dev/mem: 0 when it cannot be */
static inline uint32_t rk3326_reg(int fd, off_t at)
{
	const off_t page = 4096;
	void *m = mmap(NULL, (size_t)page, PROT_READ, MAP_SHARED, fd, at & ~(page - 1));
	uint32_t v;

	if (m == MAP_FAILED) return 0;
	v = *(volatile uint32_t *)((char *)m + (at & (page - 1)));
	munmap(m, (size_t)page);
	return v;
}
#endif

/* The same from the chip it runs on; "" on another: the image's kernel also
 * runs in QEMU, where nothing answers at these addresses */
static inline void rk3326_ddr_text(char *out, size_t n)
{
	if (!n) return;
	out[0] = 0;
#ifdef __linux__
	{
		char compat[256] = "";
		FILE *f = fopen("/proc/device-tree/compatible", "r");
		size_t got = f ? fread(compat, 1, sizeof compat - 1, f) : 0, i;
		int fd, ours = 0;

		if (f) fclose(f);
		/* Names one after another, each ended by a NUL */
		for (i = 0; i < got; i += strlen(compat + i) + 1)
			if (!strcmp(compat + i, "rockchip,rk3326") || !strcmp(compat + i, "rockchip,px30")) ours = 1;
		if (!ours || (fd = open("/dev/mem", O_RDONLY | O_SYNC | O_CLOEXEC)) < 0) return;
		rk3326_ddr_from(rk3326_reg(fd, 0xff010208), rk3326_reg(fd, 0xff01020c),
		                rk3326_reg(fd, 0xff630004), out, n);
		close(fd);
	}
#endif
}

#endif
