/* SPDX-License-Identifier: GPL-3.0-only */
/* One match over as many connections as it takes. See carry.h. */
#include "carry.h"
#include "gamewire.h"
#include "peer.h"
#include "peer_tls.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>

#include "../monoclock.h"

/* A message, in TLS, big-endian:
 *
 *   0  1  'D' what the game said, or this program of the games' own connection
 *         (gamewire.h), 'A' none of it, 'E' a player left and no more comes, 'X'
 *         the match is over for another reason
 *   1  1  a question's number, 0 for none
 *   2  2  the bytes that follow, of 'D' alone
 *   4  4  how many of the other one's 'D' this end has
 *   8  1  the number of the other one's last question, which this answers, or 0
 *   9  1  1 once this connection is steady for this end
 *
 * A new connection, after its TLS: the host's proof (32 bytes); the guest's and
 * its count, 4 bytes; then messages, the host's first one at once, as its count
 * is in it. */
enum { HEAD = 10, BODY = 8192, PROOF = 32, COUNT = 4, TAG = 12, PROBE = 4 + TAG };
_Static_assert((int)BODY >= (int)ZN_DS_MAX, "a packet of each radio fits a message");

/* An end with nothing to say says so each PULSE_MS, and one with MISSED of them
 * not heard is away. From then on nothing but a player's last word counts on
 * that connection, and the guest looks whether it can reach the host by a new
 * one, each PULSE_MS too. Through a relay there is no other one, so the match
 * goes on with it as soon as it is heard again. */
enum { PULSE_MS = 250, MISSED = 3 };
/* A new connection carries the match once it is steady: each end asks a question
 * each PULSE_MS, and has had STEADY answers in a row, each before its next
 * question. A plug that only touches, and a radio at its edge, so leave the two
 * games standing, and do not start and stop them. */
enum { STEADY = 4 };
/* And a wait has an end: as long as two handhelds have to get to the same place
 * before a match (SETUP_MS in broker.c and diatom/src/netplay.c). It is counted
 * from the break to a steady connection, however many came and went between. */
enum { HOLD_S = 120 };
/* One that connects has as long for its proof as any other one that joins
 * (peer.c), and the host hears this many at once: a newer one takes the place
 * of the oldest, so nobody who only waits there keeps the player out. */
enum { PROOF_MS = 5000, CALLERS = 4 };
/* What may be on its way and not known to be there. The game's end is not read
 * while it is full. The other end says its count before a quarter has come. */
enum { KEEP = 262144 };
/* The two games' own connection, where they have one (gamewire.h), is there this
 * soon on a link that is good, or there is none to be had */
enum { WIRE_MS = 5000 };
/* This end leaves: its last word is on its way for this long at most, as peer.c's */
enum { LEAVE_MS = 500 };

/* LEFT: the other player. OVER: this one, or the launcher here. */
typedef enum { GOES, LEFT, OVER, LOST, WRONG } how;
enum step { NONE, CONNECT, SHAKE, HEAR, SAY };

/* One that connected and has proved nothing yet */
typedef struct {
	enum step step;
	SSL *tls;
	int fd;
	short want;
	long until;
	uint8_t b[PROOF + COUNT];
	size_t at, end;
} caller;

static struct {
	carry_match m;
	struct in_addr mask;
	uint8_t secret[PROOF];
	int door, asks;                 /* the host's two, or the guest's question alone */
	caller callers[CALLERS];
	long ask_at;

	SSL *tls;                       /* the connection; fd -1 for none */
	int fd;
	bool knows;                     /* the other end said what it has on this one */
	bool mute;                      /* nothing goes on it any more, and it may have a last word to read */
	bool steady, theirs;            /* this one is, for this end and for the other one */
	bool asks_it, answered;         /* a question to be said; its answer is here */
	uint8_t question, answer;       /* the last of this end's; the other one's to answer, 0 for none */
	unsigned row;                   /* answers in a row */
	long question_at;
	bool owes;                      /* the count is to be said at once */
	bool away;                      /* as the launcher was told */
	bool wired;                     /* the game here has its own connection with the other one, or needs none */
	long wire_until;                /* that one is being made; 0 for not yet on this connection */
	long heard, said, lost_at;

	/* What this end said: `used` bytes from `first` on, each message its two
	 * bytes of length and itself. Message number `oldest` is the first of them,
	 * `next` the one to send now, which begins `at` bytes after it, and `made`
	 * the newest. */
	uint8_t keep[KEEP];
	size_t first, used, at;
	uint32_t oldest, next, made;
	uint32_t has;                   /* how many of the other one's are here */
	size_t unsaid;                  /* their bytes since the count was last said */

	uint8_t out[HEAD + BODY], in[HEAD + BODY];
	size_t out_at, out_end, in_used;
	short out_want, in_want;
	size_t body_at, body_end;       /* of `in`: on its way to the game here */

	bool ending, ended;             /* the game here is done; and the other one told */
	char line[64];
	size_t typed;
} c;

static void put16(uint8_t *p, size_t n) { p[0] = (uint8_t)(n >> 8); p[1] = (uint8_t)n; }
static size_t get16(const uint8_t *p) { return (size_t)p[0] << 8 | p[1]; }
static void put32(uint8_t *p, uint32_t n) { put16(p, n >> 16); put16(p + 2, n & 0xffff); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)get16(p) << 16 | (uint32_t)get16(p + 2); }

static bool nonblocking(int fd)
{
	return !fcntl(fd, F_SETFD, FD_CLOEXEC) && !fcntl(fd, F_SETFL, O_NONBLOCK);
}

/* ---- the secret ---------------------------------------------------------- */

/* What only the two of this match can say of `what`, whose first byte tells one
 * use from another */
static bool sealed(uint8_t out[PROOF], const uint8_t *what, size_t n)
{
	size_t len = 0;
	return EVP_Q_mac(NULL, "HMAC", NULL, "SHA256", NULL, c.secret, sizeof c.secret, what, n, out, PROOF, &len) && len == PROOF;
}

/* `side` has the secret, and is the end of this very connection */
static bool proof(uint8_t out[PROOF], char side, SSL *tls)
{
	static const char label[] = "EXPORTER-Channel-Binding"; /* RFC 9266 */
	uint8_t what[1 + 32] = { (uint8_t)side };
	return SSL_export_keying_material(tls, what + 1, 32, label, sizeof label - 1, NULL, 0, 1) == 1 &&
	       sealed(out, what, sizeof what);
}

/* The guest's question, whether its match's host is there, and its answer. Any
 * other handheld's search and its answers are no part of this, and the bytes
 * are no proof: that is asked for in TLS. */
static bool probe(uint8_t out[PROBE], bool answer)
{
	uint8_t all[PROOF];
	if (!sealed(all, (const uint8_t *)(answer ? "!" : "?"), 1)) return false;
	memcpy(out, answer ? "ZNS" : "ZNR", 3);
	out[3] = ZN_WIRE;
	memcpy(out + 4, all, TAG);
	return true;
}

/* ---- what was said ------------------------------------------------------- */

static void ring(size_t from, uint8_t *out, const uint8_t *in, size_t n)
{
	size_t at = (c.first + from) % KEEP;
	for (size_t part; n; n -= part, at = 0) {
		part = n < KEEP - at ? n : KEEP - at;
		if (out) { memcpy(out, c.keep + at, part); out += part; }
		else { memcpy(c.keep + at, in, part); in += part; }
	}
}

static bool room(void) { return KEEP - c.used >= 2 + BODY; }

static void say(const uint8_t *body, size_t n)
{
	uint8_t len[2];
	put16(len, n);
	ring(c.used, NULL, len, 2);
	ring(c.used + 2, NULL, body, n);
	c.used += 2 + n;
	c.made++;
}

/* The other one has `count` of them, so these go. False for a count that no end
 * of this match can have. */
static bool confirmed(uint32_t count)
{
	if (count - (c.oldest - 1) > c.made - (c.oldest - 1)) return false;
	while (c.oldest != count + 1) {
		uint8_t len[2];
		ring(0, len, NULL, 2);
		const size_t n = 2 + get16(len);
		c.first = (c.first + n) % KEEP;
		c.used -= n;
		/* One of before this connection is not sent on it */
		if (c.next == c.oldest++) c.next++;
		else c.at -= n;
	}
	return true;
}

static void head(char kind, size_t n)
{
	c.out[0] = (uint8_t)kind;
	c.out[1] = c.asks_it ? c.question : 0;
	put16(c.out + 2, n);
	put32(c.out + 4, c.has);
	c.out[8] = c.answer;
	c.out[9] = c.steady;
	c.asks_it = false;
	c.answer = 0;
}

/* The next message on its way, when there is one for now */
static void fill(long now)
{
	char kind = 'A';
	size_t n = 0;
	if (c.out_end || c.fd < 0 || c.mute || c.ended) return;
	if (!c.steady && now >= c.question_at) {
		if (!c.answered) c.row = 0;
		c.question = (uint8_t)(c.question % 255 + 1);
		c.question_at = now + PULSE_MS;
		c.answered = false;
		c.asks_it = c.owes = true;
	}
	if (c.knows && c.steady && c.theirs && c.next != c.made + 1) {
		uint8_t len[2];
		kind = 'D';
		ring(c.at, len, NULL, 2);
		n = get16(len);
		ring(c.at + 2, c.out + HEAD, NULL, n);
		c.at += 2 + n;
		c.next++;
	} else if (c.knows && c.ending) kind = 'E';
	else if (!c.owes && c.unsaid < KEEP / 4 && now - c.said < PULSE_MS) return;
	head(kind, n);
	c.unsaid = 0;
	c.owes = false;
	c.out_at = 0;
	c.out_end = HEAD + n;
	c.out_want = POLLOUT;
}

/* ---- the connection ------------------------------------------------------ */

static void hang_up(SSL **tls, int *fd)
{
	SSL_free(*tls);
	if (*fd >= 0) close(*fd);
	*tls = NULL;
	*fd = -1;
}

/* This one is over. A message that came whole is here and counted, so it stays
 * for the game; what came of the next one comes again. */
static void lose(const char *why)
{
	if (c.fd < 0) return;
	fprintf(stderr, "zypernet: the connection went: %s\n", why);
	hang_up(&c.tls, &c.fd);
	c.out_at = c.out_end = 0;
	c.in_used = c.body_end;
}

/* The match goes on with this one */
static void adopt(caller *who, bool knows)
{
	lose("there is a new one");
	c.tls = who->tls;
	c.fd = who->fd;
	*who = (caller){ .fd = -1 };
	c.heard = c.said = now_ms();
	c.knows = knows;
	c.mute = c.ended = c.steady = c.theirs = c.asks_it = c.answered = false;
	c.answer = 0;
	c.question_at = 0;
	c.in_want = POLLIN;
	c.wired = !c.m.give;
	c.wire_until = 0;
	gamewire_close();
}

/* From the oldest that the other one lacks. False when the two cannot be joined. */
static bool resume(uint32_t count)
{
	if (!confirmed(count)) {
		fprintf(stderr, "zypernet: the two ends of the match do not meet: %u of %u to %u\n", count, c.oldest - 1, c.made);
		return false;
	}
	c.at = 0;
	c.next = c.oldest;
	c.knows = true;
	return true;
}

static how failed(int error, short *want)
{
	if (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE) {
		*want = error == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT;
		return GOES;
	}
	return error == SSL_ERROR_ZERO_RETURN ? LEFT : LOST;
}

static how send_out(void)
{
	size_t n;
	if (!c.out_end) return GOES;
	ERR_clear_error();
	const int r = SSL_write_ex(c.tls, c.out, c.out_end, &n);
	if (r != 1) return failed(SSL_get_error(c.tls, r), &c.out_want);
	c.ended = c.out[0] == 'E' || c.out[0] == 'X';
	c.out_end = 0;
	c.said = now_ms();
	return GOES;
}

static how used(size_t n);

/* A whole message in `in`, if there is one, and the game's next word in it */
static how message(void)
{
	if (c.body_end || c.in_used < HEAD) return GOES;
	const size_t n = get16(c.in + 2);
	const uint32_t count = get32(c.in + 4);
	const char kind = (char)c.in[0];
	if (n > BODY || c.in[9] > 1 || (kind == 'D') != (n != 0) || !kind || !strchr("DAEX", kind)) return WRONG;
	if (c.in_used < HEAD + n) return GOES;
	if (kind == 'E') return LEFT;
	if (kind == 'X') return WRONG;
	/* Too late: the other one says it again on the next connection */
	if (c.mute) return used(HEAD + n);
	if (c.knows ? !confirmed(count) : !resume(count)) return WRONG;
	if (c.in[1]) {
		c.answer = c.in[1];
		c.owes = true;
	}
	if (c.in[8] && c.in[8] == c.question && !c.answered) {
		c.answered = true;
		if (++c.row >= STEADY && !c.steady) c.steady = c.owes = true;
	}
	c.theirs = c.theirs || c.in[9];
	if (kind == 'D') {
		if (c.m.radio && !c.m.radio->valid(c.in + HEAD, n, 1 - c.m.seat, c.m.seat)) return WRONG;
		c.has++;
		c.unsaid += n;
		c.body_at = HEAD;
		c.body_end = HEAD + n;
		return GOES;
	}
	return used(HEAD);
}

static how used(size_t n)
{
	c.in_used -= n;
	memmove(c.in, c.in + n, c.in_used);
	return message();
}

/* What is here of the other one's, up to a word for the game */
static how receive(void)
{
	how r = message();
	while (r == GOES && !c.body_end) {
		size_t n;
		ERR_clear_error();
		const int got = SSL_read_ex(c.tls, c.in + c.in_used, sizeof c.in - c.in_used, &n);
		if (got != 1) {
			r = failed(SSL_get_error(c.tls, got), &c.in_want);
			return r == LEFT && c.in_used ? WRONG : r;      /* in the middle of a message */
		}
		c.in_want = POLLIN;
		c.in_used += n;
		c.heard = now_ms();
		r = message();
		/* Each message is a TLS record: one that is not here yet wakes poll() */
		if (!SSL_pending(c.tls)) break;
	}
	return r;
}

/* ---- the game here ------------------------------------------------------- */

static void game_over(void)
{
	c.ending = true;
	c.in_used = c.body_end ? c.in_used - c.body_end : c.in_used;
	memmove(c.in, c.in + c.body_end, c.in_used);
	c.body_end = 0;
}

/* The word in `in` has been taken */
static void done(void)
{
	c.in_used -= c.body_end;
	memmove(c.in, c.in + c.body_end, c.in_used);
	c.body_end = 0;
}

/* A word of the other one's, to the game here. True when it has all of it. */
static bool deliver(void)
{
	while (c.body_at < c.body_end) {
		const ssize_t n = send(c.m.local, c.in + c.body_at, c.body_end - c.body_at, MSG_NOSIGNAL);
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOBUFS)) return false;
		if (n <= 0) { game_over(); return true; }
		c.body_at += (size_t)n;
	}
	done();
	return true;
}

/* The game here has its own connection with the other one now */
static bool wired(void)
{
	const int fd = gamewire_done();
	if (fd < 0) return true;        /* one from before the link broke; the next is on its way */
	c.wired = true;
	return c.m.give(fd);
}

/* The host's, of that connection: where it is, and that this one is in. Each
 * is said again when it was lost with a link, so an old one can come first. */
static bool wire_word(void)
{
	const uint8_t *b = c.in + c.body_at;
	const size_t n = c.body_end - c.body_at;
	if (c.m.host || (n != GAMEWIRE_OFFER && (n != 1 || *b != 1))) return false;
	return n == 1 ? wired() : (gamewire_take(c.m.own, c.m.other, b), true);
}

static how wire_turn(const struct pollfd p[GAMEWIRE_POLLS])
{
	const uint8_t in = 1;
	if (!gamewire_turn(p)) return GOES;
	say(&in, 1);
	return wired() ? GOES : WRONG;
}

/* On a link that is good again the two games' connection is a new one */
static how wire(long now)
{
	uint8_t offer[GAMEWIRE_OFFER];
	struct sockaddr_in to;
	socklen_t n = sizeof to;
	if (c.wire_until) {
		if (now < c.wire_until) return GOES;
		fprintf(stderr, "zypernet: the two games did not connect in %d ms\n", WIRE_MS);
		return WRONG;
	}
	c.wire_until = now + WIRE_MS;
	if (!c.m.host) return GOES;
	if (getpeername(c.fd, (struct sockaddr *)&to, &n)) return GOES;         /* it went just now */
	if (gamewire_open(c.m.own, to.sin_addr, offer)) say(offer, sizeof offer);
	return GOES;
}

/* All that is here for it, as far as it takes it */
static how hand_over(void)
{
	how r = GOES;
	while (r == GOES && c.body_end) {
		if (!c.m.give) { if (!deliver()) break; }
		else if (wire_word()) done();
		else return WRONG;
		r = message();
	}
	return r;
}

static how listen_to_game(void)
{
	uint8_t b[BODY];
	/* One byte more than a packet may have tells one that is too long */
	const size_t most = c.m.radio ? c.m.radio->max + 1 : BODY;
	const ssize_t n = recv(c.m.local, b, most, 0);
	if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return GOES;
	if (n <= 0) game_over();
	else if (c.m.radio && ((size_t)n > c.m.radio->max || !c.m.radio->valid(b, (size_t)n, c.m.seat, 1 - c.m.seat))) return WRONG;
	else say(b, (size_t)n);
	return GOES;
}

/* ---- the other handheld, found again ------------------------------------- */

static bool alone(void) { return c.fd < 0 || c.mute; }
static bool silent(long now) { return now - c.heard >= MISSED * PULSE_MS; }
static bool good(long now) { return !alone() && c.steady && c.theirs && !silent(now); }

static bool eligible(struct in_addr a)
{
	return peer_local(a) && !((a.s_addr ^ c.m.own.s_addr) & c.mask.s_addr) &&
	       (!c.m.other.s_addr || a.s_addr == c.m.other.s_addr);
}

static void no_way(void)
{
	for (int i = 0; i < CALLERS; i++) {
		hang_up(&c.callers[i].tls, &c.callers[i].fd);
		c.callers[i].step = NONE;
	}
	if (c.door >= 0) close(c.door);
	if (c.asks >= 0) close(c.asks);
	c.door = c.asks = -1;
}

/* This end's address is there, with its network, and what the other one comes
 * to is open. Without that there is no way until the launcher's next word. */
static void a_way(void)
{
	struct ifaddrs *list;
	no_way();
	c.mask.s_addr = 0;
	if (getifaddrs(&list)) { perror("zypernet: the addresses here"); return; }
	for (struct ifaddrs *i = list; i; i = i->ifa_next)
		if (i->ifa_addr && i->ifa_netmask && i->ifa_addr->sa_family == AF_INET &&
		    ((struct sockaddr_in *)(void *)i->ifa_addr)->sin_addr.s_addr == c.m.own.s_addr)
			c.mask = ((struct sockaddr_in *)(void *)i->ifa_netmask)->sin_addr;
	freeifaddrs(list);
	c.asks = c.mask.s_addr ? peer_bound(SOCK_DGRAM, c.m.own, c.m.host ? c.m.port : 0) : -1;
	if (c.asks >= 0 && c.m.host) {
		c.door = peer_bound(SOCK_STREAM, c.m.own, c.m.port);
		if (c.door < 0 || listen(c.door, CALLERS)) no_way();
	}
	if (c.asks < 0) fprintf(stderr, "zypernet: no way to the other one from here: %s\n", strerror(errno));
	c.ask_at = 0;
}

static caller *place(long now)
{
	caller *p = c.callers;
	for (int i = 0; i < CALLERS && p->step; i++)
		if (!c.callers[i].step || c.callers[i].until < p->until) p = &c.callers[i];
	hang_up(&p->tls, &p->fd);
	*p = (caller){ .fd = -1, .until = now + PROOF_MS };
	return p;
}

static void dismiss(caller *who)
{
	hang_up(&who->tls, &who->fd);
	who->step = NONE;
}

/* A connection, made or on its way, and its TLS */
static void call(int fd, enum step step, long now)
{
	caller *p = place(now);
	p->fd = fd;
	p->step = step;
	p->want = step == CONNECT ? POLLOUT : POLLIN;
	p->tls = peer_secure(c.m.host, fd);
	if (!p->tls) dismiss(p);
}

static void answer_door(long now)
{
	struct sockaddr_in from;
	socklen_t n = sizeof from;
	const int fd = accept(c.door, (struct sockaddr *)&from, &n);
	if (fd < 0) return;
	if (!eligible(from.sin_addr)) { close(fd); return; }
	call(fd, SHAKE, now);
}

/* The guest's question came, or the host's answer to this one's */
static void read_asks(long now)
{
	uint8_t b[PROBE + 1], want[PROBE];
	struct sockaddr_in from;
	socklen_t n = sizeof from;
	const ssize_t got = recvfrom(c.asks, b, sizeof b, 0, (struct sockaddr *)&from, &n);
	if (got != PROBE || !eligible(from.sin_addr) || !probe(want, !c.m.host) || CRYPTO_memcmp(b, want, PROBE)) return;
	if (c.m.host) {
		if (probe(b, true)) (void)sendto(c.asks, b, PROBE, 0, (struct sockaddr *)&from, n);
		return;
	}
	if (!alone() || c.callers[0].step || ntohs(from.sin_port) != c.m.port) return;
	const int fd = peer_bound(SOCK_STREAM, c.m.own, 0);
	if (fd < 0) return;
	if (!connect(fd, (struct sockaddr *)&from, n) || errno == EINPROGRESS) call(fd, CONNECT, now);
	else close(fd);
}

/* No network to send it on is an answer too: none comes, and the next one goes
 * with the next pulse */
static void ask(long now)
{
	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons((uint16_t)c.m.port), .sin_addr = c.m.other };
	uint8_t b[PROBE];
	if (probe(b, false)) (void)sendto(c.asks, b, PROBE, 0, (struct sockaddr *)&to, sizeof to);
	c.ask_at = now + PULSE_MS;
}

/* One step after the next, for as long as none waits. The host proves itself
 * first: the guest gives up its old connection only for the match's own host,
 * and its count is said once nothing more can come on that one. */
static how admit(caller *w)
{
	uint8_t right[PROOF];
	for (;;) {
		size_t n;
		int r, error = 0;
		socklen_t len = sizeof error;
		ERR_clear_error();
		switch (w->step) {
		case CONNECT:
			if (getsockopt(w->fd, SOL_SOCKET, SO_ERROR, &error, &len) || error) return LOST;
			w->step = SHAKE;
			continue;
		case SHAKE:
			if ((r = SSL_do_handshake(w->tls)) != 1) return failed(SSL_get_error(w->tls, r), &w->want);
			w->at = 0;
			w->end = PROOF;
			w->step = HEAR;
			if (!c.m.host) continue;
			if (!proof(w->b, 'H', w->tls)) return LOST;
			w->step = SAY;
			continue;
		case SAY:
			if ((r = SSL_write_ex(w->tls, w->b, w->end, &n)) != 1) return failed(SSL_get_error(w->tls, r), &w->want);
			if (!c.m.host) { adopt(w, false); return GOES; }
			w->at = 0;
			w->end = PROOF + COUNT;
			w->step = HEAR;
			continue;
		case HEAR:
			if ((r = SSL_read_ex(w->tls, w->b + w->at, w->end - w->at, &n)) != 1)
				return failed(SSL_get_error(w->tls, r), &w->want);
			if ((w->at += n) < w->end) continue;
			if (!proof(right, c.m.host ? 'G' : 'H', w->tls) || CRYPTO_memcmp(right, w->b, PROOF)) return LOST;
			if (c.m.host) {
				const uint32_t count = get32(w->b + PROOF);
				adopt(w, true);
				return resume(count) ? GOES : WRONG;
			}
			lose("the other one is there again");
			if (!proof(w->b, 'G', w->tls)) return LOST;
			put32(w->b + PROOF, c.has);
			w->end = PROOF + COUNT;
			w->step = SAY;
			continue;
		case NONE:
			return GOES;
		}
	}
}

/* ---- the launcher -------------------------------------------------------- */

static bool address(const char *word, struct in_addr *out)
{
	out->s_addr = 0;
	return !strcmp(word, "-") || (inet_pton(AF_INET, word, out) == 1 && peer_local(*out));
}

/* "WAY", or "WAY own other" */
static bool way(char *line)
{
	struct in_addr own, other;
	char *to;
	if (!c.m.returns) return false;
	if (!strcmp(line, "WAY")) {
		lose("the launcher says that the way is gone");
		no_way();
		return true;
	}
	if (strncmp(line, "WAY ", 4) || !(to = strchr(line + 4, ' '))) return false;
	*to++ = 0;
	if (!address(line + 4, &own) || !own.s_addr || !address(to, &other) || (!c.m.host && !other.s_addr)) return false;
	c.m.own = own;
	c.m.other = other;
	a_way();
	return true;
}

static how launcher(void)
{
	char *end;
	if (c.typed >= sizeof c.line) return WRONG;     /* no line of its is so long */
	const ssize_t n = read(STDIN_FILENO, c.line + c.typed, sizeof c.line - c.typed);
	if (n <= 0) return OVER;
	c.typed += (size_t)n;
	while ((end = memchr(c.line, '\n', c.typed))) {
		*end = 0;
		if (!way(c.line)) return WRONG;
		c.typed -= (size_t)(end + 1 - c.line);
		memmove(c.line, end + 1, c.typed);
	}
	return GOES;
}

/* The launcher shows the time that the wait has */
static void tell(bool away)
{
	if (away == c.away) return;
	c.away = away;
	if (away) {
		c.lost_at = now_ms();
		printf("AWAY %d\n", HOLD_S);
	} else {
		fprintf(stderr, "zypernet: the match goes on after %ld ms\n", now_ms() - c.lost_at);
		puts("BACK");
	}
}

/* ---- the loop ------------------------------------------------------------ */

/* This end leaves, and says so where it can be heard: after what is on its way,
 * as no other message can go inside it. Then the other one closes, so the word
 * was not lost with this end's socket. */
static void farewell(char word)
{
	const long until = now_ms() + LEAVE_MS;
	while (c.fd >= 0 && !c.mute) {
		if (!c.out_end && !c.ended) {
			head(word, 0);
			c.out_end = HEAD;
		}
		if (c.out_end) {
			if (send_out() != GOES) return;
			if (c.ended) { SSL_shutdown(c.tls); shutdown(c.fd, SHUT_WR); }
		}
		const long left = until - now_ms();
		struct pollfd p = { c.fd, (short)(POLLIN | (c.out_end ? POLLOUT : 0)), 0 };
		const int r = left > 0 ? poll(&p, 1, (int)left) : 0;
		if (r < 0 && errno == EINTR) continue;          /* the launcher's own word to go, in the middle of this */
		if (r <= 0) return;
		if (p.revents & ~POLLOUT) {
			const ssize_t n = recv(c.fd, c.in, sizeof c.in, 0);
			if (!n || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) return;
		}
	}
}

/* A connection that broke. Its last word may be here still: a player who left
 * closes it with bytes of this end's unread, and the system calls that an
 * error of the next write. */
static how broke(how r, bool writing)
{
	if (r != LOST) return r;
	if (writing) { c.mute = true; c.out_end = 0; return GOES; }
	lose("no word of an end");
	return c.m.returns ? GOES : WRONG;
}

static how pass(void)
{
	enum { LINE, STOP, GAME, NET, DOOR, ASKS, WIRE, FIRST = WIRE + GAMEWIRE_POLLS };
	struct pollfd p[FIRST + CALLERS];
	const long now = now_ms();
	how r;

	if (!c.wired && good(now) && (r = wire(now)) != GOES) return r;
	for (fill(now); c.fd >= 0 && c.out_end && c.out_want == POLLOUT; fill(now)) {
		if ((r = broke(send_out(), true)) != GOES) return r;
		if (c.out_end) break;
	}
	if (!alone() && c.m.returns && silent(now)) {
		fprintf(stderr, "zypernet: nothing heard for %ld ms\n", now - c.heard);
		c.mute = true;
		c.out_end = 0;
	}
	tell(!good(now) || !c.wired);
	/* This player is gone, and the other one knows it or cannot be told */
	if (c.ending && (c.ended || alone())) return OVER;
	if (c.away && now - c.lost_at >= HOLD_S * 1000L) {
		fprintf(stderr, "zypernet: the other one did not come back in %d s\n", HOLD_S);
		return WRONG;
	}

	long due = c.away ? c.lost_at + HOLD_S * 1000L : LONG_MAX;
	if (!alone() && !silent(now) && c.heard + MISSED * PULSE_MS < due) due = c.heard + MISSED * PULSE_MS;
	if (!alone() && !c.out_end && c.said + PULSE_MS < due) due = c.said + PULSE_MS;
	if (!alone() && !c.out_end && !c.steady && c.question_at < due) due = c.question_at;
	if (c.wire_until && !c.wired && good(now) && c.wire_until < due) due = c.wire_until;
	if (!c.m.host && alone() && c.asks >= 0 && !c.callers[0].step) {
		if (now >= c.ask_at) ask(now);
		if (c.ask_at < due) due = c.ask_at;
	}
	p[LINE] = (struct pollfd){ STDIN_FILENO, POLLIN, 0 };
	p[STOP] = (struct pollfd){ peer_leaving(), POLLIN, 0 };
	/* A game with a connection of its own is over when its launcher says so */
	p[GAME] = (struct pollfd){ c.ending || c.m.give ? -1 : c.m.local, (short)((room() ? POLLIN : 0) | (c.body_end ? POLLOUT : 0)), 0 };
	p[NET] = (struct pollfd){ c.fd, (short)((c.body_end ? 0 : c.in_want) | (c.out_end ? c.out_want : 0)), 0 };
	/* With a word for the game waiting, one that hung up is heard after it */
	if (!p[NET].events) p[NET].fd = -1;
	p[DOOR] = (struct pollfd){ c.door, POLLIN, 0 };
	p[ASKS] = (struct pollfd){ c.asks, POLLIN, 0 };
	gamewire_polls(p + WIRE);
	for (int i = 0; i < CALLERS; i++) {
		const caller *w = &c.callers[i];
		p[FIRST + i] = (struct pollfd){ w->step ? w->fd : -1, w->want, 0 };
		if (w->step && w->until < due) due = w->until;
	}
	const long left = due == LONG_MAX ? -1 : due - now > 0 ? due - now : 0;
	/* More of it can be in TLS's own hands than on the socket */
	const bool held = c.fd >= 0 && !c.body_end && SSL_pending(c.tls) > 0;
	if (poll(p, FIRST + CALLERS, held ? 0 : (int)left) < 0) return errno == EINTR ? GOES : WRONG;

	if (p[STOP].revents) return OVER;
	if ((r = wire_turn(p + WIRE)) != GOES) return r;
	if (p[LINE].revents && (r = launcher()) != GOES) return r;
	if ((p[GAME].revents & POLLOUT) && (r = hand_over()) != GOES) return r;
	if (!c.ending && (p[GAME].revents & ~POLLOUT)) {
		if (!room()) game_over();       /* it hung up, and no more of it can be kept */
		else if ((r = listen_to_game()) != GOES) return r;
	}
	/* The launcher's word can have taken any of these away */
	if (c.fd >= 0 && c.fd == p[NET].fd && (held || p[NET].revents)) {
		if (c.out_end && c.out_want == POLLIN && (r = broke(send_out(), true)) != GOES) return r;
		if ((r = broke(receive(), false)) != GOES) return r;
		if ((r = hand_over()) != GOES) return r;
	}
	for (int i = 0; i < CALLERS; i++) {
		caller *w = &c.callers[i];
		if (!w->step || w->fd != p[FIRST + i].fd) continue;
		if (p[FIRST + i].revents) {
			r = admit(w);
			if (r == WRONG) return r;
			if (r != GOES) dismiss(w);
		} else if (now >= w->until) dismiss(w);
	}
	if (c.door >= 0 && c.door == p[DOOR].fd && p[DOOR].revents) answer_door(now);
	if (c.asks >= 0 && c.asks == p[ASKS].fd && p[ASKS].revents) read_asks(now);
	return GOES;
}

carry_end carry(const carry_match *match)
{
	static const char label[] = "EXPORTER-ZyperNet-Match";
	how r = WRONG;

	memset(&c, 0, sizeof c);
	c.m = *match;
	c.fd = c.door = c.asks = -1;
	for (int i = 0; i < CALLERS; i++) c.callers[i].fd = -1;
	c.tls = peer_take(&c.fd);
	c.oldest = c.next = 1;
	c.in_want = POLLIN;
	c.knows = true;
	c.heard = c.said = now_ms();
	c.wired = !c.m.give;
	if (c.tls && (c.m.give || nonblocking(c.m.local)) &&
	    SSL_export_keying_material(c.tls, c.secret, sizeof c.secret, label, sizeof label - 1, NULL, 0, 0) == 1) {
		if (c.m.returns) a_way();
		c.steady = c.theirs = true;     /* the two have said all of their start on it */
		/* Two games with a connection of their own begin once they have it */
		c.away = !c.wired;
		c.lost_at = now_ms();
		if (c.wired) puts("BACK");
		while ((r = pass()) == GOES) {}
		if (r == OVER || r == WRONG) farewell(r == OVER ? 'E' : 'X');
	}
	no_way();
	gamewire_close();
	hang_up(&c.tls, &c.fd);
	OPENSSL_cleanse(c.secret, sizeof c.secret);
	return r == LEFT ? CARRY_LEFT : r == OVER ? CARRY_OVER : CARRY_BROKE;
}
