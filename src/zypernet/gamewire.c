/* SPDX-License-Identifier: GPL-3.0-only */
/* The connection between the games of two linked Game Boys. See gamewire.h. */
#include "gamewire.h"
#include "peer_tls.h"

#include <errno.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <openssl/crypto.h>
#include <openssl/rand.h>

enum { KEY = GAMEWIRE_OFFER - 2 };

static struct {
	int door, fd;           /* the host's, and the connection */
	struct in_addr other;
	uint8_t key[KEY], said[KEY];
	size_t at;              /* of the key that is here, or was said */
	bool host;
} w = { .door = -1, .fd = -1 };

static void drop(int *fd)
{
	if (*fd >= 0) close(*fd);
	*fd = -1;
}

void gamewire_close(void)
{
	drop(&w.door);
	drop(&w.fd);
	OPENSSL_cleanse(w.key, sizeof w.key);
	w.at = 0;
}

bool gamewire_open(struct in_addr own, struct in_addr other, uint8_t offer[GAMEWIRE_OFFER])
{
	struct sockaddr_in a;
	socklen_t n = sizeof a;

	gamewire_close();
	w.host = true;
	w.other = other;
	w.door = peer_bound(SOCK_STREAM, own, 0);
	if (w.door < 0 || listen(w.door, 1) || getsockname(w.door, (struct sockaddr *)&a, &n) || RAND_bytes(w.key, KEY) != 1) {
		perror("zypernet: no door for the other game");
		gamewire_close();
		return false;
	}
	memcpy(offer, &a.sin_port, 2);
	memcpy(offer + 2, w.key, KEY);
	return true;
}

bool gamewire_take(struct in_addr own, struct in_addr other, const uint8_t offer[GAMEWIRE_OFFER])
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr = other };

	gamewire_close();
	w.host = false;
	memcpy(&a.sin_port, offer, 2);
	memcpy(w.key, offer + 2, KEY);
	w.fd = peer_bound(SOCK_STREAM, own, 0);
	if (w.fd < 0 || (connect(w.fd, (struct sockaddr *)&a, sizeof a) && errno != EINPROGRESS)) {
		perror("zypernet: no way to the other game");
		gamewire_close();
		return false;
	}
	return true;
}

void gamewire_polls(struct pollfd p[GAMEWIRE_POLLS])
{
	p[0] = (struct pollfd){ w.door, POLLIN, 0 };
	p[1] = (struct pollfd){ w.at < KEY ? w.fd : -1, (short)(w.host ? POLLIN : POLLOUT), 0 };
}

/* As many bytes of the key as go or come now. False when that one is gone. */
static bool key_goes(void)
{
	while (w.at < KEY) {
		const ssize_t n = w.host ? recv(w.fd, w.said + w.at, KEY - w.at, 0)
		                         : send(w.fd, w.key + w.at, KEY - w.at, MSG_NOSIGNAL);
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
		if (n <= 0) return false;
		w.at += (size_t)n;
	}
	return true;
}

bool gamewire_turn(const struct pollfd p[GAMEWIRE_POLLS])
{
	if (w.door >= 0 && p[0].fd == w.door && p[0].revents) {
		struct sockaddr_in from;
		socklen_t n = sizeof from;
		const int fd = accept(w.door, (struct sockaddr *)&from, &n);

		if (fd >= 0 && (from.sin_addr.s_addr != w.other.s_addr || fcntl(fd, F_SETFD, FD_CLOEXEC) || fcntl(fd, F_SETFL, O_NONBLOCK))) close(fd);
		else if (fd >= 0) {
			/* A newer one in the place of the last: who only waits there keeps nobody out */
			drop(&w.fd);
			w.fd = fd;
			w.at = 0;
		}
		return false;
	}
	if (w.fd < 0 || p[1].fd != w.fd || !p[1].revents) return false;
	if (!key_goes() || (w.host && w.at == KEY && CRYPTO_memcmp(w.key, w.said, KEY))) {
		drop(&w.fd);
		w.at = 0;
		return false;
	}
	return w.host && w.at == KEY;
}

int gamewire_done(void)
{
	const int one = 1, fd = w.fd;

	if (fd < 0 || w.at < KEY) return -1;
	w.fd = -1;
	gamewire_close();
	/* Without O_NONBLOCK: the core waits in its read */
	if (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) || fcntl(fd, F_SETFL, 0)) {
		close(fd);
		return -1;
	}
	return fd;
}
