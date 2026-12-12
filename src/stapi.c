/* SPDX-License-Identifier: GPL-3.0-only */
/* Syncthing's REST API on the loopback (src/stapi.h) */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "stapi.h"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0   /* a Mac's host build: SO_NOSIGPIPE below */
#endif

/* A connection to 127.0.0.1:port, or -1 when nothing listens */
static int dial(int port)
{
	struct sockaddr_in a;
	struct timeval tv = { STAPI_WAIT_MS / 1000, (STAPI_WAIT_MS % 1000) * 1000 };
	int s = socket(AF_INET, SOCK_STREAM, 0);

	if (s < 0) return -1;
	fcntl(s, F_SETFD, FD_CLOEXEC);
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#ifdef SO_NOSIGPIPE
	{
		int one = 1;

		setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
	}
#endif
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	/* The loopback answers a connect at once: refused when Syncthing is
	 * not up yet, never left waiting */
	if (connect(s, (struct sockaddr *)&a, sizeof a) < 0) {
		close(s);
		return -1;
	}
	return s;
}

static bool send_all(int s, const char *b, size_t n)
{
	while (n) {
		ssize_t w = send(s, b, n, MSG_NOSIGNAL);

		if (w < 0 && errno == EINTR) continue;
		if (w <= 0) return false;
		b += w;
		n -= (size_t)w;
	}
	return true;
}

bool stapi_path_ok(const char *path)
{
	const unsigned char *p = (const unsigned char *)path;

	if (!path || strncmp(path, "/rest/", 6)) return false;
	for (; *p; p++)
		if (*p <= 0x20 || *p >= 0x7f || *p == '#') return false;
	return true;
}

bool stapi_enc(const char *in, char *out, size_t n)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t k = 0;

	for (; in && *in; in++) {
		unsigned char c = (unsigned char)*in;

		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
		    c == '_' || c == '.' || c == '~') {
			if (k + 1 >= n) return false;
			out[k++] = (char)c;
		} else {
			if (k + 3 >= n) return false;
			out[k++] = '%';
			out[k++] = hex[c >> 4];
			out[k++] = hex[c & 15];
		}
	}
	if (k >= n) return false;
	out[k] = '\0';
	return true;
}

char *stapi_req(const stapi *s, const char *method, const char *path, const char *body, int *status)
{
	char head[1024], *buf = NULL, *p;
	size_t blen = body ? strlen(body) : 0, n = 0, cap = 0;
	int fd, hl;

	if (status) *status = -1;
	if (!s || !s->port || !method || !stapi_path_ok(path)) return NULL;
	if (strcmp(method, "GET") && strcmp(method, "POST") && strcmp(method, "PUT") && strcmp(method, "PATCH") &&
	    strcmp(method, "DELETE"))
		return NULL;
	hl = snprintf(head, sizeof head,
	              "%s %s HTTP/1.0\r\nHost: 127.0.0.1\r\nX-API-Key: %s\r\n"
	              "Content-Type: application/json\r\nContent-Length: %zu\r\n\r\n",
	              method, path, s->key, blen);
	if (hl < 0 || (size_t)hl >= sizeof head) return NULL;
	if ((fd = dial(s->port)) < 0) return NULL;
	if (!send_all(fd, head, (size_t)hl) || (blen && !send_all(fd, body, blen))) {
		close(fd);
		return NULL;
	}
	/* HTTP/1.0: the answer runs to the connection's end */
	for (;;) {
		ssize_t r;

		if (n + 4096 + 1 > cap) {
			size_t nc = cap ? cap * 2 : 16384;
			char *nb = realloc(buf, nc);

			if (!nb) break;
			buf = nb;
			cap = nc;
		}
		r = recv(fd, buf + n, cap - n - 1, 0);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) break;
		n += (size_t)r;
	}
	close(fd);
	if (!buf) return NULL;
	buf[n] = '\0';
	/* "HTTP/1.x 200 OK" */
	if (n < 12 || strncmp(buf, "HTTP/1.", 7)) {
		free(buf);
		return NULL;
	}
	if (status) *status = atoi(buf + 9);
	if (!(p = strstr(buf, "\r\n\r\n"))) {
		free(buf);
		return NULL;
	}
	p += 4;
	memmove(buf, p, n - (size_t)(p - buf) + 1);
	return buf;
}

bool stapi_do(const stapi *s, const char *method, const char *path, const char *body)
{
	int st;
	char *b = stapi_req(s, method, path, body, &st);

	free(b);
	return st >= 200 && st < 300;
}
