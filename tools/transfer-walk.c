/* SPDX-License-Identifier: GPL-3.0-only */
/* Only in the two walks' test launcher. As in portal-serve.c, tell the
 * client the PIN and port of its own scratch server. Use a private channel
 * to the parent so neither value goes into the launcher's log. */
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>

#include "hare.h"
#include "httpd.h"

bool transfer_walk_start(const int *ports, int nports)
{
	const char *channel = getenv("TRANSFER_WALK_FD");
	char message[32];
	int n;

	if (!channel || !httpd_start_on("127.0.0.1", ports, nports)) return false;
	n = snprintf(message, sizeof message, "%s %d", hare_pin(), hare_port());
	if (n < 0 || n >= (int)sizeof message || send(atoi(channel), message, n, 0) != n) {
		httpd_stop();
		return false;
	}
	return true;
}
