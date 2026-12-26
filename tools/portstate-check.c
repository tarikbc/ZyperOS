/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* portstate-check: the two sides tools/portstate.c talks to, for its check
 * (tools/portstate-check.sh), with no SDL and no display.
 *
 *   portstate-check port       a game: a count that goes up ten times a second, each on a line of
 *                              its own output, and the port's side of the two pipes in ZY_STATE_FDS
 *                              as plastron's SDL2 speaks it. PORT_NO=CODE: it cannot be saved.
 *                              PORT_LATE=MS: it presents its first frame after that long
 *   portstate-check ask SOCK LINE    a line to the helper's socket; its answer's lines */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static int line_in(int fd, char *out, size_t n)
{
	size_t k = 0;
	char   c;

	for (;;) {
		ssize_t r = read(fd, &c, 1);

		if (r < 0 && errno == EINTR) continue;
		if (r != 1) return -1;
		if (c == '\n') break;
		if (k + 1 < n) out[k++] = c;
	}
	out[k] = '\0';
	return 0;
}

static int port(void)
{
	const char *fds = getenv("ZY_STATE_FDS"), *no = getenv("PORT_NO"), *late = getenv("PORT_LATE");
	int   r = -1, w = -1, count = 0, wait = late ? atoi(late) / 100 : 0;
	char  ask[1100], path[1200];
	struct timespec t0, t;

	if (fds && sscanf(fds, "%d,%d", &r, &w) != 2) r = w = -1;
	setvbuf(stdout, NULL, _IOLBF, 0);
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (;; count++) {
		struct pollfd pf = { r, POLLIN, 0 };

		clock_gettime(CLOCK_MONOTONIC, &t);
		/* The count, and the clock since the start: a load must not take it back */
		printf("count %d clock %ld\n", count, (long)(t.tv_sec - t0.tv_sec));
		usleep(100000);
		if (r < 0 || count < wait) continue;
		if (count == wait) dprintf(w, "ready %d\n", (int)getpid());
		if (poll(&pf, 1, 0) <= 0) continue;
		if (line_in(r, ask, sizeof ask)) { r = -1; continue; }
		if (!strcmp(ask, "can")) {
			if (no) dprintf(w, "no %s the check asked for it\n", no);
			else dprintf(w, "yes\n");
		} else if (!strncmp(ask, "letgo ", 6)) {
			FILE *f;

			if (no) { dprintf(w, "no %s the check asked for it\n", no); continue; }
			snprintf(path, sizeof path, "%s/gl.bin", ask + 6);
			if (!(f = fopen(path, "w"))) { dprintf(w, "no failed %s: %s\n", path, strerror(errno)); continue; }
			fprintf(f, "%d\n", count);
			fclose(f);
			dprintf(w, "gone %d\n", (int)getpid());
			/* Let go: it waits here, and here it is saved */
			if (line_in(r, ask, sizeof ask)) return 3;
			if (strcmp(ask, "goon") != 0 || !(f = fopen(path, "r"))) { dprintf(w, "lost failed %s\n", path); continue; }
			if (fscanf(f, "%d", &count) != 1) count = -1000;
			fclose(f);
			printf("back at %d\n", count);
			dprintf(w, "back\n");
		}
	}
}

static int ask(const char *sock, const char *line)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int  fd = socket(AF_UNIX, SOCK_STREAM, 0), i;
	char buf[1200];
	ssize_t r;

	if (fd < 0 || strlen(sock) >= sizeof a.sun_path) return 2;
	strcpy(a.sun_path, sock);
	/* The helper makes its socket as it starts */
	for (i = 0; connect(fd, (struct sockaddr *)&a, sizeof a) != 0; i++) {
		if (i == 50) { printf("no helper at %s\n", sock); return 1; }
		usleep(100000);
	}
	dprintf(fd, "%s\n", line);
	shutdown(fd, SHUT_WR);
	while ((r = read(fd, buf, sizeof buf)) > 0) fwrite(buf, 1, (size_t)r, stdout);
	close(fd);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "port")) return port();
	if (argc == 4 && !strcmp(argv[1], "ask")) return ask(argv[2], argv[3]);
	return 2;
}
