/* SPDX-License-Identifier: GPL-3.0-only */
/* The card's boot partition, to read a file of it (the log pack's setup
 * record, src/logpack.h). The seam alone, with no SDL: src/platform.h has it
 * for the rest of ZyperOS, and src/device/bootread.h, which goes into a
 * handheld's <id>_hw.c, a file that builds without SDL. */
#ifndef ZYPEROS_BOOTFILES_H
#define ZYPEROS_BOOTFILES_H

#include <stdbool.h>

/* 1 with the folder it is at in `dir` until the close, -1 when it could not
 * be had (said on stderr), 0 on a handheld whose system keeps no record
 * there. The partition's writers wait between the two: read, and close. Any
 * thread. */
typedef struct {
	char dir[256];
	int  lock;       /* the hook's own: src/bootlock.h's */
	bool mounted;    /* the same: a mount to let go of */
} boot_read;
int plat_boot_read_open(boot_read *b);     /* optional: 0, no record */
void plat_boot_read_close(boot_read *b);   /* optional: nothing to let go of */

#endif
