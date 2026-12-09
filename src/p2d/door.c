/* SPDX-License-Identifier: GPL-3.0-only */
/* p2d's door: see door.h */
#include "door.h"

#include <stdio.h>
#include <string.h>

#include <netinet/in.h>
#include <sys/socket.h>

#include "guest.h"

/* An address that sent a wrong PIN: its wrong ones in a row, and until when
 * it waits */
typedef struct {
	door_peer who;
	int       tries;
	long      locked_until;
} peer;

static char g_pin[GUEST_PIN_MAX + 1];
static size_t g_pin_len;
static int g_wrong;
/* Only an address that sent a wrong PIN has a place, and a p2d counts fewer
 * than P2_WRONG_MAX wrong ones before the door closes: never full */
static peer g_peer[P2_WRONG_MAX];
static int g_npeers;

void door_init(const char *pin, int wrong)
{
	size_t n = pin ? strlen(pin) : 0;

	memset(g_pin, 0, sizeof g_pin);
	g_pin_len = n <= GUEST_PIN_MAX ? n : 0;
	if (g_pin_len) memcpy(g_pin, pin, g_pin_len);
	g_wrong = wrong < 0 ? 0 : wrong > P2_WRONG_MAX ? P2_WRONG_MAX : wrong;
	memset(g_peer, 0, sizeof g_peer);
	g_npeers = 0;
}

bool door_on(void)
{
	return g_pin_len > 0;
}

int door_wrong(void)
{
	return g_wrong;
}

static peer *peer_of(const door_peer *who, bool add)
{
	peer *p;

	for (int k = 0; k < g_npeers; k++)
		if (g_peer[k].who.n == who->n && !memcmp(g_peer[k].who.a, who->a, who->n)) return &g_peer[k];
	if (!add) return NULL;
	p = &g_peer[g_npeers < P2_WRONG_MAX ? g_npeers++ : P2_WRONG_MAX - 1];
	memset(p, 0, sizeof *p);
	p->who = *who;
	return p;
}

/* Length-independent, as hare.c's: how long it takes says nothing about how
 * much of the PIN was right */
static bool pin_is(const char *s, int n)
{
	unsigned char diff = 0;

	if (n != (int)g_pin_len) return false;
	for (int i = 0; i < n; i++) diff |= (unsigned char)(s[i] ^ g_pin[i]);
	return diff == 0;
}

door_says door_knock(const door_peer *who, const char *pin, int n, long now_ms, int *left)
{
	peer *p = peer_of(who, false);
	int by_addr, by_pin;

	*left = 0;
	if (g_wrong >= P2_WRONG_MAX) return DOOR_CLOSED;
	if (p && now_ms < p->locked_until) return DOOR_LOCKED;
	if (pin_is(pin, n)) {
		if (p) p->tries = 0;
		return DOOR_IN;
	}
	if (!p) p = peer_of(who, true);
	if (++g_wrong >= P2_WRONG_MAX) return DOOR_CLOSED;
	if (++p->tries >= DOOR_TRIES) {
		p->tries = 0;
		p->locked_until = now_ms + DOOR_LOCK_MS;
		return DOOR_LOCKED;
	}
	by_addr = DOOR_TRIES - p->tries;
	by_pin = P2_WRONG_MAX - g_wrong;
	*left = by_addr < by_pin ? by_addr : by_pin;
	return DOOR_WRONG;
}

bool door_keep(const char *path)
{
	char tmp[256], b[16];
	int fd, len;
	bool ok;

	if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) {
		errno = ENAMETOOLONG;
		return false;
	}
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (fd < 0) return false;
	len = snprintf(b, sizeof b, "%d\n", g_wrong);
	ok = write(fd, b, (size_t)len) == len;
	ok = close(fd) == 0 && ok;
	if (ok && rename(tmp, path) == 0) return true;
	unlink(tmp);
	return false;
}

bool door_peer_of(int fd, door_peer *out)
{
	struct sockaddr_storage ss;
	socklen_t len = sizeof ss;

	memset(out, 0, sizeof *out);
	if (getpeername(fd, (struct sockaddr *)&ss, &len) != 0) return false;
	if (ss.ss_family == AF_INET) {
		memcpy(out->a, &((const struct sockaddr_in *)&ss)->sin_addr, 4);
		out->n = 4;
	} else if (ss.ss_family == AF_INET6) {
		const struct in6_addr *a6 = &((const struct sockaddr_in6 *)&ss)->sin6_addr;

		if (IN6_IS_ADDR_V4MAPPED(a6)) {
			memcpy(out->a, a6->s6_addr + 12, 4);
			out->n = 4;
		} else {
			memcpy(out->a, a6->s6_addr, 16);
			out->n = 16;
		}
	} else {
		return false;
	}
	return true;
}
