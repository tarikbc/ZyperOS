/* SPDX-License-Identifier: GPL-3.0-only */
/* The last game again without the launcher: the lines DIATOM_LAST_GAME kept
 * (src/framerec.h), sent to a Diatom that listens, the game left alone for so
 * many seconds, then stopped. For comparing two graphics drivers on the same
 * scene with nobody at the buttons.
 *
 *   dtreplay SOCKET LINES SECONDS
 *
 * What Diatom answers goes to the output, with the time. 0: the game ran and
 * ended when asked; 1: it did not start, or ended by itself. */
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define START_MS 90000      /* a game's load, from a slow card */
#define END_MS   20000

static long long ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000ll + t.tv_nsec / 1000000;
}

static int fd;

static int put(const char *p, size_t n)
{
	while (n) {
		ssize_t k = write(fd, p, n);

		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) { perror("dtreplay: write"); return -1; }
		p += k;
		n -= (size_t)k;
	}
	return 0;
}

/* Until a line that starts with one of the two words: 1 or 2, or 0 once `at`
 * has come, -1 when Diatom hung up */
static int until(const char *one, const char *two, long long at)
{
	static char buf[8192];
	static size_t used;

	for (;;) {
		struct pollfd p = { .fd = fd, .events = POLLIN };
		char *nl;
		long long left;
		ssize_t k;

		while ((nl = memchr(buf, '\n', used))) {
			size_t len = (size_t)(nl - buf) + 1;
			int got = 0;

			*nl = '\0';
			/* RUNNING and how it ended; what else it says names files */
			if (!strncmp(buf, one, strlen(one))) got = 1;
			else if (!strncmp(buf, two, strlen(two)) || !strncmp(buf, "ERROR", 5)) got = 2;
			if (got) printf("%lld %s\n", ms(), buf);
			memmove(buf, buf + len, used - len);
			used -= len;
			if (got) return got;
		}
		if (used == sizeof buf) used = 0;       /* no line of ours is this long */
		left = at - ms();
		if (left <= 0) return 0;
		if (poll(&p, 1, (int)left) < 0 && errno != EINTR) return -1;
		if (!(p.revents & (POLLIN | POLLHUP | POLLERR))) continue;
		k = read(fd, buf + used, sizeof buf - used);
		if (k <= 0) return -1;
		used += (size_t)k;
	}
}

int main(int argc, char **argv)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	static char lines[65536];
	size_t n;
	FILE *f;
	int got, seconds;

	if (argc != 4 || (seconds = atoi(argv[3])) <= 0 || strlen(argv[1]) >= sizeof a.sun_path) {
		fprintf(stderr, "usage: dtreplay SOCKET LINES SECONDS\n");
		return 2;
	}
	if (!(f = fopen(argv[2], "r"))) { perror(argv[2]); return 2; }
	n = fread(lines, 1, sizeof lines, f);
	fclose(f);
	strcpy(a.sun_path, argv[1]);
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { perror(argv[1]); return 1; }
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (put(lines, n) != 0) return 1;
	if ((got = until("RUNNING", "EXIT", ms() + START_MS)) != 1) {
		printf("dtreplay: the game did not start (%d)\n", got);
		return 1;
	}
	if ((got = until("EXIT", "EXIT", ms() + seconds * 1000ll)) != 0) {
		printf("dtreplay: the game ended by itself (%d)\n", got);
		return 1;
	}
	if (put("STOP\n", 5) != 0) return 1;
	got = until("EXIT", "EXIT", ms() + END_MS);
	if (got != 1) printf("dtreplay: no end within %d s (%d)\n", END_MS / 1000, got);
	return got != 1;
}
