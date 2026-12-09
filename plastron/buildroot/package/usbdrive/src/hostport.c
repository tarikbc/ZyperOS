/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See hostport.h. */
#include "hostport.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

bool hostport_hold(const char *request, long pid)
{
	char tmp[512], text[24];
	int fd, n = snprintf(text, sizeof text, "%ld\n", pid);
	bool ok;

	if (pid <= 0 || snprintf(tmp, sizeof tmp, "%s.new", request) >= (int)sizeof tmp) return false;
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0) return false;
	ok = write(fd, text, (size_t)n) == n;
	close(fd);
	if (ok) ok = rename(tmp, request) == 0;
	if (!ok) unlink(tmp);
	return ok;
}

void hostport_let_go(const char *request)
{
	unlink(request);
}

int hostport_suspended(const char *udc_class, const char *udc)
{
	char dir[512];
	struct dirent *e;
	int got = -1;
	DIR *d;

	if (!udc || !udc[0] || snprintf(dir, sizeof dir, "%s/%s/device", udc_class, udc) >= (int)sizeof dir)
		return -1;
	if (!(d = opendir(dir))) return -1;
	/* The controller's device holds its gadget's device, gadget.N (N as
	 * the kernel numbers gadgets), whose attribute the gadget's driver makes
	 * at its bind and takes away at its unbind */
	while (got < 0 && (e = readdir(d))) {
		char path[800], text[8];
		ssize_t k;
		int fd;

		if (strncmp(e->d_name, "gadget.", 7)) continue;
		snprintf(path, sizeof path, "%s/%s/suspended", dir, e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		k = read(fd, text, sizeof text - 1);
		close(fd);
		if (k > 0 && (text[0] == '0' || text[0] == '1')) got = text[0] == '1';
	}
	closedir(d);
	return got;
}
