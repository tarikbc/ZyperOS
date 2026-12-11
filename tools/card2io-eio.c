/* SPDX-License-Identifier: GPL-3.0-only */
/* src/card2io.c as it is, for check-card2-library, but for the folders of
 * the made-up second card named to give EIO when they are opened, as a damaged
 * exFAT's does on the device ("exFAT-fs: failed to test cluster bit"): the
 * host has no filesystem that fails so, and a folder of mode 000 is read by
 * a check run as root. The launcher has no such hook. */
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include "../src/pathat.h"

/* The folders under the mount that give EIO, NULL-ended; NULL for none */
const char *const *card2io_eio;

static int eio_at_dir(int root_fd, const char *rel, bool make);

#define at_dir eio_at_dir
#include "../src/card2io.c"
#undef at_dir

static int eio_at_dir(int root_fd, const char *rel, bool make)
{
	for (int i = 0; card2io_eio && card2io_eio[i]; i++)
		if (!strcmp(rel, card2io_eio[i])) {
			errno = EIO;
			return -1;
		}
	return at_dir(root_fd, rel, make);
}
