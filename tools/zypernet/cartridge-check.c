/* SPDX-License-Identifier: GPL-3.0-only */
/* Two processes over an ordered test socket. The radio check separately
 * covers the real TLS channel. The Python harness supplies only local files. */
#include "cartridge.h"
#include "peer.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fd;
static bool corrupt;
static uint8_t changed[65536];

bool peer_send(const void *data, size_t n)
{
	if (n > sizeof changed) abort();
	const uint8_t *p = data;
	if (corrupt && n == sizeof changed) {
		memcpy(changed, p, n);
		changed[0] ^= 1;
		p = changed;
		corrupt = false;
	}
	while (n) {
		ssize_t sent = write(fd, p, n);
		if (sent < 0 && errno == EINTR) continue;
		if (sent <= 0) return false;
		p += sent;
		n -= (size_t)sent;
	}
	return true;
}

bool peer_recv(void *data, size_t n)
{
	if (n > sizeof changed) abort();
	uint8_t *p = data;
	while (n) {
		ssize_t got = read(fd, p, n);
		if (got < 0 && errno == EINTR) continue;
		if (got <= 0) return false;
		p += got;
		n -= (size_t)got;
	}
	return true;
}

static size_t agreed, went;
static void moved(size_t n) { went += n; }

static bool approval(bool sending, size_t size)
{
	agreed = size;
	printf("%s %zu\n", sending ? "SEND" : "TAKE", size);
	return getchar() == 'Y';
}

int main(int argc, char **argv)
{
	if (argc != 7) return 2;
	signal(SIGPIPE, SIG_IGN);
	setvbuf(stdout, NULL, _IOLBF, 0);
	alarm(20);
	bool host = !strcmp(argv[1], "host");
	fd = atoi(argv[2]);
	uint8_t core[32] = { 1, 2, 3 };
	if (!strcmp(argv[6], "other")) core[0]++;
	corrupt = !strcmp(argv[6], "corrupt");
	int own;
	const char *error = radio_cartridge(host, argv[3], strcmp(argv[4], "-") ? argv[4] : NULL,
	                                    strcmp(argv[5], "-") ? argv[5] : NULL, host ? "" : "Example", core, approval, moved, &own);
	if (error) printf("ERROR %s\n", error);
	else if (went != agreed) printf("ERROR %zu of %zu bytes were said\n", went, agreed);
	else {
		printf("READY %d\n", own);
		(void)getchar();
	}
	radio_cartridge_close();
	radio_cartridge_close();
	close(fd);
	return error != NULL;
}
