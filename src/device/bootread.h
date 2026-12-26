/* SPDX-License-Identifier: GPL-3.0-only */
/* plat_boot_read_open and plat_boot_read_close (src/bootfiles.h) for the
 * handhelds whose system keeps its setup record on the card's boot partition
 * (plastron's setuplog): included once by each one's src/device/<id>_hw.c.
 *
 * To read only. Where another has the partition mounted it is read there, as
 * it is; otherwise it gets a mount of its own, read-only, let go of at the
 * close. The writers' lock (src/bootlock.h) is held between the two: a
 * writer's mount beside a read-only one is "Device or resource busy". They
 * wait 3 s at most for it, so nothing but the read goes on under it. */
#ifndef ZYPEROS_BOOTREAD_H
#define ZYPEROS_BOOTREAD_H

#include "../bootfiles.h"
#include "../bootlock.h"
#include "../bootmount.h"

#include <stdio.h>
#include <string.h>
#ifdef __linux__
#include <sys/mount.h>
#include <sys/stat.h>
#endif

#define BOOT_READ_MOUNT "/run/zyperos-boot-read"

int plat_boot_read_open(boot_read *b)
{
	memset(b, 0, sizeof *b);
	b->lock = -1;
#ifdef __linux__
	{
		static const char *const step[] = { "lock", "mount" };
		char card[64] = "/dev/mmcblk0", dev[80], line[256], mounts[16384];
		FILE *f = fopen("/etc/default/datapart", "r");
		size_t len;
		int bad = 0;

		while (f && fgets(line, sizeof line, f)) {
			if (strncmp(line, "CARD=", 5)) continue;
			line[5 + strcspn(line + 5, "\n \t\"'")] = 0;
			if (line[5]) snprintf(card, sizeof card, "%.63s", line + 5);
		}
		if (f) fclose(f);
		len = strlen(card);
		snprintf(dev, sizeof dev, "%s%s1", card, len && card[len - 1] >= '0' && card[len - 1] <= '9' ? "p" : "");
		if ((b->lock = bootlock_take(BOOTLOCK_WAIT_MS)) >= 0) {
			len = 0;
			if ((f = fopen("/proc/mounts", "r"))) {
				len = fread(mounts, 1, sizeof mounts - 1, f);
				fclose(f);
			}
			mounts[len] = '\0';
			if (bootmount_find(mounts, dev, NULL, b->dir, sizeof b->dir, NULL)) return 1;
			mkdir(BOOT_READ_MOUNT, 0700);
			if (!mount(dev, BOOT_READ_MOUNT, "vfat",
			           MS_RDONLY | MS_NOATIME | MS_NOSUID | MS_NODEV | MS_NOEXEC, "")) {
				snprintf(b->dir, sizeof b->dir, "%s", BOOT_READ_MOUNT);
				b->mounted = true;
				return 1;
			}
			bad = 1;
		}
		fprintf(stderr, "logs: the boot partition %s not read: %s: %s\n", dev, step[bad], strerror(errno));
	}
	bootlock_drop(b->lock);
	b->lock = -1;
#endif
	b->dir[0] = '\0';
	return -1;
}

void plat_boot_read_close(boot_read *b)
{
#ifdef __linux__
	/* Busy with a reader that has it still: the point free at once, the
	 * partition when that one is done, as the boot theme's */
	if (b->mounted && umount(BOOT_READ_MOUNT) && umount2(BOOT_READ_MOUNT, MNT_DETACH))
		fprintf(stderr, "logs: %s not let go of: %s\n", BOOT_READ_MOUNT, strerror(errno));
#endif
	bootlock_drop(b->lock);
	b->lock = -1;
	b->mounted = false;
}

#endif
