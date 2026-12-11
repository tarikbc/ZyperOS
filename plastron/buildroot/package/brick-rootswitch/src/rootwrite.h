/* rootswitch's root update, the new root written over the root partition and
 * read back from the card, with the SoC's watchdog petted all the way; apart
 * so the host can test it (ZyperOS's tools/rootswitch-check.c, make
 * check-rootswitch).
 *
 * The A133's watchdog runs from its driver's probe on: sunxi_wdt starts it
 * with its longest timeout, 16 s (CONFIG_SUNXI_WDOG_BOOTON, TrimUI's own
 * setting), and the kernel never pets it. A start has those 16 s to reach
 * the system's own petter, and a root update comes before that: up to the
 * root partition's 512 MB written and read back, 1.1.1's root 371 MB. At
 * the card speeds the Brick's and the Smart Pro's logs show (writes of 5 to
 * 53 MB/s, reads of about 24 MB/s at this point of the start, 65 at best)
 * that is 18 s at the very best and a minute or more on most cards. Unpetted,
 * the watchdog resets the handheld in the middle of the write, and as a
 * write cut short starts over at the next start, at every start after.
 *
 * So the update pets it itself while it works, as a board's flash writer
 * does when its watchdog runs (OpenWrt's sysupgrade hands procd's open
 * watchdog to the program that writes, which keeps petting it): a pet
 * before each chunk written and each chunk read back. Each chunk's write
 * reaches the card before its pwrite returns (O_DSYNC), so the next pet
 * follows it: buffered, the writes would wait in the page cache, up to a
 * fifth of the free RAM (vm.dirty_ratio), for one fsync at the end, a single
 * wait the 16 s do not cover on a slow card. A pet is a write to the device,
 * its simplest one (the kernel's watchdog API: any write pings it), the way
 * BusyBox's watchdog pets it, and one a stand-in file sees.
 */
#ifndef ROOTSWITCH_ROOTWRITE_H
#define ROOTSWITCH_ROOTWRITE_H

#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

#define CHUNK (1024 * 1024)

/* The card's reads and writes. The host's check brings its own: a slow card,
 * and a plain file for the partition, which takes no BLKFLSBUF */
#ifndef ROOTWRITE_CHECK
#include <linux/fs.h>

static ssize_t card_read(int fd, void *to, size_t n, off_t at)
{
	return pread(fd, to, n, at);
}

static ssize_t card_write(int fd, const void *from, size_t n, off_t at)
{
	return pwrite(fd, from, n, at);
}

/* What's read back has to come from the card, not the page cache */
static int card_drop_cache(int fd)
{
	return ioctl(fd, BLKFLSBUF, 0);
}
#endif

/* One pet of the watchdog, when there is one (-1: none) */
static void watchdog_pet(int watchdog)
{
	if (watchdog >= 0 && write(watchdog, "", 1) < 0) {
		/* Only a device that has gone fails it: none left to pet */
	}
}

/* The watchdog handed on to the system's own petter (init.d/brick's watchdog,
 * or plastron's hwdog), once the new root is written and checked: the magic
 * close's "V", which pets it once more. The device stops when its file
 * closes, at the exec of the root's /sbin/init (rootswitch opens it
 * O_CLOEXEC), and the petter opens and starts it again, as systemd closes
 * and disarms the watchdog when it switches to the real root. A start that
 * stops before that exec (no root to mount, no init) still ends in the
 * watchdog's reset, as one with no update does. A write that failed hands
 * nothing on: the exec closes it without the "V" and it keeps running, so a
 * root left half written resets the handheld within the 16 s, and the next
 * start writes it again */
static void watchdog_hand_on(int watchdog)
{
	if (watchdog >= 0 && write(watchdog, "V", 1) < 0) {
		/* Only a device that has gone fails it: nothing to stop */
	}
}

static unsigned char file_chunk[CHUNK], card_chunk[CHUNK];

/* Writes the update over the root partition and reads it back from the card,
 * the watchdog petted before each chunk either way. 0 when the root
 * partition now holds it, and the watchdog handed on */
static int write_root(int update, off_t length, const char *device, int watchdog)
{
	off_t done;
	int root = open(device, O_RDWR | O_DSYNC);

	if (root < 0)
		return -1;
	for (done = 0; done < length; done += CHUNK) {
		size_t n = length - done < CHUNK ? length - done : CHUNK;

		watchdog_pet(watchdog);
		if (card_read(update, file_chunk, n, done) != (ssize_t)n ||
		    card_write(root, file_chunk, n, done) != (ssize_t)n)
			goto fail;
	}
	watchdog_pet(watchdog);
	if (fsync(root) != 0 || card_drop_cache(root) != 0)
		goto fail;
	for (done = 0; done < length; done += CHUNK) {
		size_t n = length - done < CHUNK ? length - done : CHUNK;

		watchdog_pet(watchdog);
		if (card_read(update, file_chunk, n, done) != (ssize_t)n ||
		    card_read(root, card_chunk, n, done) != (ssize_t)n ||
		    memcmp(file_chunk, card_chunk, n) != 0)
			goto fail;
	}
	close(root);
	watchdog_hand_on(watchdog);
	return 0;
fail:
	close(root);
	return -1;
}

#endif
