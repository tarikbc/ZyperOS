/* SPDX-License-Identifier: GPL-3.0-only */
/* One TLS 1.3 connection. The lab pins certificates. Two handhelds that meet
 * through a relay compare the TLS channel binding. On one network or one cable
 * the first ZyperOS handheld that joins is in, and TLS hides the match from
 * the others there. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifdef __APPLE__
#define _DARWIN_C_SOURCE /* TCP_KEEPALIVE and its like, for the tests */
#endif
#include "peer.h"
#include "peer_tls.h"
#include "heard.h"
#include "radio.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>

enum { SETUP_MS = 120000, CONNECT_MS = 10000, HELLO_MS = 5000, PLAY_MS = 5000 };
/* The radio's pulse, and how long one that says nothing is taken to be there */
#ifndef ZN_RADIO_PULSE_MS
#define ZN_RADIO_PULSE_MS 5000
#endif
enum { ALONE_MS = 3 * ZN_RADIO_PULSE_MS };
/* This player's last word is on its way for this long at most. The launcher
 * waits for this program to end, and gives it a second. */
enum { LEAVE_MS = 500 };
static int sock = -1, timeout_ms;
static SSL *tls;
static bool native;
static bool left;                     /* the other one said that it leaves */
static bool shared;                   /* the two games' own connection is over, by either one */
static int leave[2] = { -1, -1 };     /* from peer_match on: this one is to */

static int64_t now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static bool ready(int fd, short events, int64_t end)
{
	struct pollfd p[] = { { fd, events, 0 }, { STDIN_FILENO, 0, 0 }, { leave[0], POLLIN, 0 } };
	for (;;) {
		int64_t rest = end - now_ms();
		if (rest <= 0) return false;
		int n = poll(p, native ? 3 : 1, (int)rest);
		if (n < 0 && errno == EINTR) continue;
		return n == 1 && (p[0].revents & events);
	}
}

bool peer_local(struct in_addr addr)
{
	uint32_t ip = ntohl(addr.s_addr);
	return ip >> 24 == 127 || ip >> 24 == 10 || ip >> 20 == 0xac1 ||
	       ip >> 16 == 0xc0a8 || ip >> 16 == 0xa9fe;
}

static bool setup_fd(int fd)
{
	return fcntl(fd, F_SETFD, FD_CLOEXEC) == 0 &&
	       fcntl(fd, F_SETFL, O_NONBLOCK) == 0;
}

int peer_bound(int type, struct in_addr ip, unsigned port)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr = ip };
	const int fd = socket(AF_INET, type, 0), one = 1;
	if (fd < 0) return -1;
	if ((type == SOCK_STREAM && setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one)) ||
	    !setup_fd(fd) || bind(fd, (struct sockaddr *)&a, sizeof a)) {
		close(fd);
		return -1;
	}
	return fd;
}

static bool connect_peer(bool host, const char *ip, unsigned port)
{
	struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
	int one = 1;
	if (port > 65535 || (!host && !port) || !ip ||
	    inet_pton(AF_INET, ip, &addr.sin_addr) != 1 || !peer_local(addr.sin_addr)) return false;
	sock = socket(AF_INET, SOCK_STREAM, 0);
	if (sock < 0 || !setup_fd(sock)) return false;
	if (host) {
		socklen_t n = sizeof addr;
		if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) ||
		    bind(sock, (struct sockaddr *)&addr, sizeof addr) || listen(sock, 1) ||
		    getsockname(sock, (struct sockaddr *)&addr, &n)) return false;
		fprintf(stderr, "LISTENING %u\n", (unsigned)ntohs(addr.sin_port));
		fflush(stderr);
		if (!ready(sock, POLLIN, now_ms() + SETUP_MS)) return false;
		int fd = accept(sock, (struct sockaddr *)&addr, &n);
		close(sock);
		sock = fd;
		if (fd < 0 || !peer_local(addr.sin_addr) || !setup_fd(fd)) return false;
	} else if (connect(sock, (struct sockaddr *)&addr, sizeof addr) < 0) {
		int err = 0;
		socklen_t n = sizeof err;
		if (errno != EINPROGRESS || !ready(sock, POLLOUT, now_ms() + CONNECT_MS) ||
		    getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &n) || err) return false;
	}
	return setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) == 0;
}

static bool retry(int result, int64_t end)
{
	int err = SSL_get_error(tls, result);
	if (err == SSL_ERROR_WANT_READ) return ready(sock, POLLIN, end);
	if (err == SSL_ERROR_WANT_WRITE) return ready(sock, POLLOUT, end);
	return false;
}

/* Do not let an encrypted private key prompt on the protocol's stdin. */
static int no_password(char *buf, int n, int writing, void *arg)
{
	(void)buf; (void)n; (void)writing; (void)arg;
	return 0;
}

static SSL_CTX *context(void)
{
	SSL_CTX *ctx = SSL_CTX_new(TLS_method());
	if (!ctx) return NULL;
	SSL_CTX_set_session_cache_mode(ctx, SSL_SESS_CACHE_OFF);
	if (!SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION) ||
	    !SSL_CTX_set_max_proto_version(ctx, TLS1_3_VERSION) ||
	    !SSL_CTX_set_num_tickets(ctx, 0) || !SSL_CTX_set_max_early_data(ctx, 0)) {
		SSL_CTX_free(ctx);
		return NULL;
	}
	return ctx;
}

static bool handshake(SSL_CTX *ctx, bool host, int ms)
{
	tls = SSL_new(ctx);
	if (!tls || !SSL_set_fd(tls, sock)) return false;
	if (host) SSL_set_accept_state(tls);
	else SSL_set_connect_state(tls);
	int64_t end = now_ms() + ms;
	for (;;) {
		ERR_clear_error();
		int r = SSL_do_handshake(tls);
		if (r == 1) return true;
		if (!retry(r, end)) return false;
	}
}

bool peer_open(bool host, const char *ip, unsigned port, const char *cert,
               const char *key, const char *peer_cert)
{
	if (tls || !cert || !key || !peer_cert || signal(SIGPIPE, SIG_IGN) == SIG_ERR) return false;
	bool ok = false;
	SSL_CTX *ctx = context();
	BIO *in = BIO_new_file(peer_cert, "r");
	X509 *pin = in ? PEM_read_bio_X509(in, NULL, NULL, NULL) : NULL;
	BIO_free(in);
	if (!ctx || !pin) goto done;
	SSL_CTX_set_default_passwd_cb(ctx, no_password);
	SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, NULL);
	if (!SSL_CTX_use_certificate_file(ctx, cert, SSL_FILETYPE_PEM) ||
	    !SSL_CTX_use_PrivateKey_file(ctx, key, SSL_FILETYPE_PEM) ||
	    !SSL_CTX_check_private_key(ctx) ||
	    !X509_STORE_add_cert(SSL_CTX_get_cert_store(ctx), pin) ||
	    !X509_VERIFY_PARAM_set_flags(SSL_CTX_get0_param(ctx), X509_V_FLAG_PARTIAL_CHAIN)) goto done;
	if (!connect_peer(host, ip, port) || !handshake(ctx, host, CONNECT_MS)) goto done;
	X509 *other = SSL_get0_peer_certificate(tls);
	ok = other && SSL_get_verify_result(tls) == X509_V_OK && X509_cmp(other, pin) == 0;
	if (ok) timeout_ms = SETUP_MS;
done:
	SSL_CTX_free(ctx);
	X509_free(pin);
	if (!ok) peer_close();
	return ok;
}

bool peer_play(void)
{
	if (!tls) return false;
	timeout_ms = PLAY_MS;
	return true;
}

/* An early read during prediction must not wait for the rest of a
 * fragmented TLS record. Stage up to one complete input. */
static unsigned char ahead[40];
static size_t have;

bool peer_readable(size_t bytes)
{
	if (!tls || bytes > sizeof ahead || have >= bytes) return true;
	size_t n = 0;
	ERR_clear_error();
	int result = SSL_read_ex(tls, ahead + have, bytes - have, &n);
	if (result == 1) {
		have += n;
		return have == bytes;
	}
	int err = SSL_get_error(tls, result);
	if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) return false;
	timeout_ms = 0;
	peer_close();
	return true; /* the required receive will report the failure */
}

/* Exactly len bytes, with one deadline for the entire call. */
static bool transfer(const unsigned char *src, unsigned char *dst, size_t len)
{
	if (!tls) return false;
	int64_t end = now_ms() + timeout_ms;
	while (len) {
		size_t n = 0;
		if ((!src && !dst) || now_ms() >= end) goto failed;
		ERR_clear_error();
		int r = src ? SSL_write_ex(tls, src, len, &n) : SSL_read_ex(tls, dst, len, &n);
		if (r != 1) {
			if (!retry(r, end)) goto failed;
			continue;
		}
		if (src) src += n;
		else dst += n;
		len -= n;
	}
	return true;
failed:
	timeout_ms = 0; /* no SSL_shutdown after a failed or incomplete TLS operation */
	peer_close();
	return false;
}

bool peer_send(const void *data, size_t len) { return transfer(data, NULL, len); }

/* What peer_readable took off the stream comes first, in parts where a
 * message's first byte is read by itself. */
bool peer_recv(void *data, size_t len)
{
	const size_t kept = len < have ? len : have;
	memcpy(data, ahead, kept);
	have -= kept;
	memmove(ahead, ahead + kept, have);
	return kept == len ? tls != NULL : transfer(NULL, (unsigned char *)data + kept, len - kept);
}

enum receive_result { FAILED, CLOSED, WAIT, DATA };
static enum receive_result receive(void *buf, size_t len, size_t *n, int64_t end);

static bool soon(short events, int64_t end)
{
	for (;;) {
		struct pollfd p = { sock, events, 0 };
		const int64_t rest = end - now_ms();
		const int r = rest > 0 ? poll(&p, 1, (int)rest) : 0;
		if (r >= 0 || errno != EINTR) return r > 0;
	}
}

/* TLS's own word of an end, which nobody else on the network can say, and then
 * the other one's, which comes once this one is there. What it said before
 * that was for a game which is over. A link that broke has no answer, and an
 * answer is no word of a player who left, but where both ends see one
 * connection end: this one may be first to know what the other one did. */
static void farewell(void)
{
	const int64_t end = now_ms() + LEAVE_MS;
	unsigned char rest[4096];
	enum receive_result r = WAIT;
	size_t n;
	int said;

	ERR_clear_error();
	while ((said = SSL_shutdown(tls)) < 0)
		if (SSL_get_error(tls, said) != SSL_ERROR_WANT_WRITE || !soon(POLLOUT, end)) return;
	while (r == DATA || (r == WAIT && soon(POLLIN, end))) r = receive(rest, sizeof rest, &n, end);
	left = left && shared;
}

bool peer_match(void)
{
	return leave[0] >= 0 || (!pipe(leave) && setup_fd(leave[0]) && setup_fd(leave[1]));
}

bool peer_leave(void)
{
	const int was = errno;
	const bool ok = leave[1] >= 0 && write(leave[1], "", 1) == 1;
	errno = was;
	return ok;
}

int peer_leaving(void) { return leave[0]; }
bool peer_left(void) { return left; }

void peer_close(void)
{
	if (tls && timeout_ms && leave[0] >= 0 && !left) farewell();
	else if (tls && timeout_ms) SSL_shutdown(tls); /* nonblocking, best effort */
	SSL_free(tls);
	if (sock >= 0) close(sock);
	tls = NULL;
	sock = -1;
	native = false;
	have = 0;
	timeout_ms = 0;
}

/* A fresh server key in process memory. No trust store or working wall
 * clock on either handheld is required. Nothing is taken from a claim in the
 * certificate. */
static bool identity(SSL_CTX *ctx)
{
	EVP_PKEY *key = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "prime256v1");
	X509 *cert = X509_new();
	X509_NAME *name = X509_NAME_new();
	bool ok = key && cert && name && X509_set_version(cert, 2) &&
	          ASN1_INTEGER_set(X509_get_serialNumber(cert), 1) &&
	          X509_gmtime_adj(X509_getm_notBefore(cert), 0) &&
	          X509_gmtime_adj(X509_getm_notAfter(cert), 86400) &&
	          X509_set_pubkey(cert, key) &&
	          X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char *)"ZyperNet", -1, -1, 0) &&
	          X509_set_subject_name(cert, name) && X509_set_issuer_name(cert, name) &&
	          X509_sign(cert, key, EVP_sha256()) > 0 &&
	          SSL_CTX_use_certificate(ctx, cert) && SSL_CTX_use_PrivateKey(ctx, key) &&
	          SSL_CTX_check_private_key(ctx);
	X509_NAME_free(name);
	X509_free(cert);
	EVP_PKEY_free(key);
	return ok;
}

/* The connection between two handhelds: each message gone at once, no more on
 * its way than a page's bar can be ahead by, and a handheld that went with no
 * word found out, as the radio's three missed pulses do. */
static bool as_peer(int fd)
{
	const int one = 1, sent = 262144, seconds = ALONE_MS / 3000, times = 2;
#ifdef __linux__
	const int idle = TCP_KEEPIDLE;
	const unsigned alone = ALONE_MS;
	if (setsockopt(fd, IPPROTO_TCP, TCP_USER_TIMEOUT, &alone, sizeof alone)) return false;
#else
	const int idle = TCP_KEEPALIVE;
#endif
	return !setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) &&
	       !setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sent, sizeof sent) &&
	       !setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one) &&
	       !setsockopt(fd, IPPROTO_TCP, idle, &seconds, sizeof seconds) &&
	       !setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &seconds, sizeof seconds) &&
	       !setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &times, sizeof times);
}

SSL *peer_secure(bool host, int fd)
{
	SSL_CTX *ctx = context();
	SSL *s = ctx && setup_fd(fd) && as_peer(fd) && (!host || identity(ctx)) ? SSL_new(ctx) : NULL;
	SSL_CTX_free(ctx);      /* the connection has its own hold of it */
	if (s && !SSL_set_fd(s, fd)) { SSL_free(s); s = NULL; }
	if (!s) return NULL;
	if (host) SSL_set_accept_state(s);
	else SSL_set_connect_state(s);
	return s;
}

SSL *peer_take(int *fd)
{
	SSL *s = native && !have ? tls : NULL;
	if (!s) return NULL;
	*fd = sock;
	tls = NULL;
	sock = -1;
	peer_close();
	return s;
}

bool peer_pair(bool host, int fd, bool (*confirm)(unsigned))
{
	static const char label[] = "EXPORTER-Channel-Binding"; /* RFC 9266 */
	uint8_t binding[32], accept, other;
	bool ok = false;
	if (tls) { close(fd); return false; }
	sock = fd;
	native = true;
	SSL_CTX *ctx = context();
	if (!ctx || signal(SIGPIPE, SIG_IGN) == SIG_ERR || !setup_fd(sock) || !as_peer(sock) ||
	    (host && !identity(ctx)) || !handshake(ctx, host, confirm ? CONNECT_MS : HELLO_MS) ||
	    (!host && !SSL_get0_peer_certificate(tls))) goto done;
	timeout_ms = confirm ? SETUP_MS : HELLO_MS;
	if (!confirm) { ok = true; goto done; }
	if (SSL_export_keying_material(tls, binding, sizeof binding, label, sizeof label - 1, NULL, 0, 1) != 1)
		goto done;
	/* The number is display-only. Each side sends a yes or no on this
	 * channel. Never accept a number supplied by the other endpoint. */
	uint64_t code = 0;
	for (unsigned i = 0; i < 8; i++) code = (code << 8) | binding[i];
	accept = confirm((unsigned)(code % 100000000u)) ? 1 : 0;
	ok = peer_send(&accept, 1) && accept && peer_recv(&other, 1) && other == 1;
done:
	SSL_CTX_free(ctx);
	if (!ok) peer_close();
	return ok;
}

void peer_setup(void) { timeout_ms = SETUP_MS; }

/* A TLS read can have a write to finish first. Retry that same read as
 * soon as the socket is writable, before polling for more input. */
static enum receive_result receive(void *buf, size_t len, size_t *n, int64_t end)
{
	while (now_ms() < end) {
		ERR_clear_error();
		int r = SSL_read_ex(tls, buf, len, n);
		if (r == 1) return DATA;
		int err = SSL_get_error(tls, r);
		if (err == SSL_ERROR_WANT_READ) return WAIT;
		if (err == SSL_ERROR_ZERO_RETURN) { left = true; return CLOSED; }
		if (err != SSL_ERROR_WANT_WRITE || !ready(sock, POLLOUT, end)) break;
	}
	timeout_ms = 0;
	return FAILED;
}

/* The local one, `local`, is there to read. Else false: it is the end. */
static bool wait_local(int local, int64_t end)
{
	if (!native || !tls) return false;
	for (;;) {
		unsigned char answer;
		size_t n;
		/* Drain already decrypted data before waiting. A peer that said
		 * yes first can still cancel: keep its byte for peer_recv, then
		 * watch for a close. No game data may precede local approval. */
		enum receive_result result = receive(&answer, 1, &n, end);
		if (result == DATA) {
			if (have || answer != 1) break;
			ahead[have++] = answer;
			continue;
		}
		if (result != WAIT) break;
		struct pollfd p[] = { { local, POLLIN, 0 }, { sock, POLLIN, 0 },
		                      { local == STDIN_FILENO ? -1 : STDIN_FILENO, POLLIN, 0 }, { leave[0], POLLIN, 0 } };
		int64_t rest = end - now_ms();
		if (rest <= 0) break;
		int ready_count = poll(p, 4, (int)rest);
		if (ready_count < 0 && errno == EINTR) continue;
		if (ready_count <= 0 || p[2].revents || p[3].revents || (p[1].revents & (POLLHUP | POLLERR | POLLNVAL))) break;
		if (p[1].revents) continue;
		if (p[0].revents & POLLIN) return true;
		break;
	}
	peer_close();
	return false;
}

bool peer_wait_answer(int64_t end) { return wait_local(STDIN_FILENO, end); }

/* Listen for an authenticated close while Diatom starts. Do not start the
 * play clock or heartbeat until both local processes have connected.
 * No attach bytes ever reach either core. */
int peer_attach(int listener)
{
	if (!wait_local(listener, now_ms() + SETUP_MS)) return -1;
	int local = accept(listener, NULL, NULL);
	if (local >= 0 && peer_both()) return local;
	if (local >= 0) close(local);
	return -1;
}

bool peer_both(void)
{
	uint8_t here = 1, other;
	return peer_send(&here, 1) && peer_recv(&other, 1) && other == here;
}

bool peer_address(struct sockaddr_in *out)
{
	socklen_t n = sizeof *out;
	return !getpeername(sock, (struct sockaddr *)out, &n) && out->sin_family == AF_INET;
}

/* One local stream, no second network listener or protocol parser. Each write
 * is bounded. A lost launcher closes stdin. `there` is asked once a second.
 * `games`: peer_link. False when the link broke, which has no last word. */
static bool relay(int local, heard *there, int games)
{
	unsigned char buf[8192];
	int64_t next = now_ms();
	for (;;) {
		struct pollfd fds[] = { { local, POLLIN, 0 }, { sock, POLLIN, 0 }, { STDIN_FILENO, POLLIN, 0 },
		                        { leave[0], POLLIN, 0 }, { games, POLLHUP, 0 } };
		const int pending = SSL_pending(tls);
		const int64_t now = now_ms();
		if (now >= next) {
			if (!heard_still(there, sock, now)) { timeout_ms = 0; return false; }
			next = now + HEARD_EACH_MS;
		}
		int r = poll(fds, 5, pending ? 0 : (int)(next - now));
		if (r < 0 && errno == EINTR) continue;
		shared = r > 0 && fds[4].revents;
		if (r < 0 || fds[2].revents || fds[3].revents || shared) return true;
		if (fds[0].revents) {
			ssize_t n = read(local, buf, sizeof buf);
			if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) return true;
			if (n > 0 && !peer_send(buf, (size_t)n)) return false;
		}
		if (pending || fds[1].revents) {
			size_t n = 0;
			enum receive_result result = receive(buf, sizeof buf, &n, now_ms() + PLAY_MS);
			if (result == WAIT) continue;
			if (result != DATA) return result == CLOSED;
			if (local < 0) return false;   /* nothing is said here beside the games' own */
			int64_t end = now_ms() + PLAY_MS;
			for (size_t off = 0; off < n;) {
				ssize_t sent = write(local, buf + off, n - off);
				if (sent > 0) off += (size_t)sent;
				else if (sent == 0 || (errno != EINTR && errno != EAGAIN) || !ready(local, POLLOUT, end)) return true;
			}
		}
	}
}

bool peer_link(int local, int games)
{
	heard there;
	return native && peer_play() && (local < 0 || setup_fd(local)) &&
	       heard_begin(&there, sock, now_ms()) && relay(local, &there, games);
}

/* One message slot per direction. A full slot stops reads from its
 * producer. A slow reader can never cause a drop, reorder or partial
 * datagram. Backpressure on one direction leaves the reverse direction
 * live. A silent radio (an in-game menu or a lobby) still has a live
 * peer. An encrypted zero length keeps an idle relay open and never goes
 * to the core. Three missed intervals end the match, including when a
 * network went away without sending FIN. */
typedef struct {
	uint8_t *bytes;
	size_t at, end;
	short want;
	int64_t deadline;
} radio_slot;

static bool radio_blocked(int error, radio_slot *slot)
{
	if (error != SSL_ERROR_WANT_READ && error != SSL_ERROR_WANT_WRITE) return false;
	slot->want = error == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT;
	if (!slot->deadline && slot->want == POLLOUT) slot->deadline = now_ms() + PLAY_MS;
	return true;
}

static bool radio_loop(int local, unsigned seat, const zn_radio_profile *profile, uint8_t *buf)
{
	radio_slot tx = { .bytes = buf, .want = POLLOUT };
	radio_slot rx = { .bytes = buf + profile->max + 3, .end = 2, .want = POLLIN };
	const unsigned other = 1 - seat;
	int64_t pulse = now_ms() + ZN_RADIO_PULSE_MS;
	int64_t expires = pulse + 2 * ZN_RADIO_PULSE_MS;
	for (;;) {
		short lib = (!tx.end ? POLLIN : 0) | (rx.at == rx.end ? POLLOUT : 0);
		short net = (tx.end ? tx.want : 0) | (rx.at < rx.end ? rx.want : 0);
		struct pollfd p[] = {
			{ lib ? local : -1, lib, 0 }, { net ? sock : -1, net, 0 }, { STDIN_FILENO, POLLIN, 0 }, { leave[0], POLLIN, 0 }
		};
		int64_t end = expires;
		if (rx.deadline && rx.deadline < end) end = rx.deadline;
		if (tx.deadline && tx.deadline < end) end = tx.deadline;
		int64_t now = now_ms();
		if (end <= now) return false;
		if (!tx.end && pulse < end) end = pulse;
		int rest = end > now ? (int)(end - now) : 0;
		bool buffered = rx.at < rx.end && rx.want == POLLIN && SSL_pending(tls) > 0;
		int r = poll(p, 4, buffered ? 0 : rest);
		if (r < 0 && errno == EINTR) continue;
		if (r < 0 || p[2].revents || p[3].revents) return true;
		if (p[0].revents & (POLLERR | POLLNVAL)) return true;      /* the game here is gone */
		if (p[1].revents & (POLLERR | POLLNVAL)) return false;
		bool fresh = false;
		if (!tx.end && (p[0].revents & (POLLIN | POLLHUP))) {
			/* One extra byte makes oversize and truncated local messages
			 * unambiguously invalid even on hosts without MSG_TRUNC. */
			ssize_t n = recv(local, tx.bytes + 2, profile->max + 1, 0);
			if (!n || (n < 0 && errno != EAGAIN && errno != EINTR)) return true;
			if (n > 0) {
				if ((size_t)n < profile->min || (size_t)n > profile->max ||
				    !profile->valid(tx.bytes + 2, (size_t)n, seat, other)) return false;
				tx.bytes[0] = (uint8_t)(n >> 8);
				tx.bytes[1] = (uint8_t)n;
				tx.end = (size_t)n + 2;
				tx.deadline = now_ms() + PLAY_MS;
				fresh = true;
			}
		}
		/* Local packets always take precedence. No heartbeat can bypass
		 * a blocked packet or add to the queue. */
		if (!tx.end && now_ms() >= pulse) {
			tx.bytes[0] = tx.bytes[1] = 0;
			tx.end = 2;
			tx.deadline = now_ms() + PLAY_MS;
			fresh = true;
		}
		/* Send immediately after recv. When TLS blocks, retry the same
		 * bytes only when OpenSSL's requested event arrives. */
		if (tx.end && (fresh || (p[1].revents & (tx.want | POLLHUP)))) {
			size_t n;
			ERR_clear_error();
			int result = SSL_write_ex(tls, tx.bytes + tx.at, tx.end - tx.at, &n);
			if (result == 1) {
				tx.at += n;
				tx.want = POLLOUT;
				if (tx.at == tx.end) {
					tx.at = tx.end = 0;
					tx.deadline = 0;
					pulse = now_ms() + ZN_RADIO_PULSE_MS;
				}
			} else if (!radio_blocked(SSL_get_error(tls, result), &tx)) return false;
		}
		bool deliver = false;
		if (rx.at < rx.end && (buffered || (p[1].revents & (rx.want | POLLHUP)))) {
			/* Read the length and body in this turn if both are ready.
			 * SSL can split either or coalesce several packets in one record. */
			for (int part = 0; part < 2; part++) {
				size_t n;
				ERR_clear_error();
				int result = SSL_read_ex(tls, rx.bytes + rx.at, rx.end - rx.at, &n);
				if (result != 1) {
					int error = SSL_get_error(tls, result);
					if (error == SSL_ERROR_ZERO_RETURN) { left = true; return rx.at == 0; }
					if (!radio_blocked(error, &rx)) return false;
					break;
				}
				if (!rx.deadline) rx.deadline = now_ms() + PLAY_MS;
				rx.want = POLLIN;
				rx.at += n;
				if (rx.at < rx.end) break;
				if (rx.end == 2) {
					size_t len = (size_t)rx.bytes[0] << 8 | rx.bytes[1];
					if (!len) {
						rx.at = 0;
						rx.deadline = 0;
						expires = now_ms() + 3 * ZN_RADIO_PULSE_MS;
						break;
					}
					if (len < profile->min || len > profile->max) return false;
					rx.end += len;
					continue;
				}
				if (!profile->valid(rx.bytes + 2, rx.end - 2, other, seat)) return false;
				expires = now_ms() + 3 * ZN_RADIO_PULSE_MS;
				deliver = true;
				break;
			}
		}
		if (rx.at == rx.end && (deliver || (p[0].revents & (POLLOUT | POLLHUP)))) {
			ssize_t put = send(local, rx.bytes + 2, rx.end - 2, 0);
			if (put < 0 && (errno == EAGAIN || errno == EINTR)) continue;
			if (put < 0) return true;
			if ((size_t)put != rx.end - 2) return false;
			rx.at = 0;
			rx.end = 2;
			rx.deadline = 0;
		}
	}
}

bool peer_radio_profile(int local, unsigned seat, const zn_radio_profile *profile)
{
	int kind;
	socklen_t n = sizeof kind;
	if (getsockopt(local, SOL_SOCKET, SO_TYPE, &kind, &n)) return false;
#ifdef __APPLE__
	/* Darwin's loopback tests use a datagram pair. */
	if (kind != SOCK_DGRAM) return false;
#else
	if (kind != SOCK_SEQPACKET) return false;
#endif
	if (!native || !tls || have || !profile || !profile->valid || profile->seats != 2 ||
	    seat >= profile->seats || !profile->min || profile->min > profile->max ||
	    profile->max > UINT16_MAX || !setup_fd(local) || !peer_play()) return false;
	uint8_t *buf = malloc(2 * (profile->max + 3));
	if (!buf) return false;
	bool ok = radio_loop(local, seat, profile, buf);
	free(buf);
	if (!ok) timeout_ms = 0;
	return ok;
}

bool peer_radio(int local_fd, unsigned my_seat)
{
	return peer_radio_profile(local_fd, my_seat, &zn_ds_radio);
}
