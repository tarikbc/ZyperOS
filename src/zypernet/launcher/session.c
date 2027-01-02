/* SPDX-License-Identifier: GPL-3.0-only */
#include "session.h"
#include "../radio.h"
#include "../../design.h"
#include "../../spawn.h"
#include "../../wipe.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* The program's time to go on SIGTERM, then SIGKILL, and as long again */
#define GO_MS 1000

static void sys_signal(long pid, int sig) { kill((pid_t)pid, sig); }

static unsigned sys_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)((uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}

static void sys_sleep(unsigned ms)
{
	const struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };

	nanosleep(&t, NULL);
}

static bool sys_random(void *out, size_t n)
{
	int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
	if (fd < 0) return false;
	const bool ok = read(fd, out, n) == (ssize_t)n;
	close(fd);
	return ok;
}

mp_system_calls mp_sys = { spawn_talk, sys_signal, spawn_ended, sys_now, sys_sleep, sys_random, NULL };

const mp_profile *mp_system(const char *tag)
{
	for (size_t i = 1; tag && i < ZN_PROFILE_COUNT; i++)
		if (!strcmp(tag, zn_profiles[i].tag)) return &zn_profiles[i];
	return NULL;
}

bool mp_supported(const char *tag, const char *file)
{
	const mp_profile *p = mp_system(tag);
	const char *ext = file ? strrchr(file, '.') : NULL;
	if (!p || !ext) return false;
	return !strcasecmp(ext, ".zip") || zn_extension(p, ext);
}

static void fail(mp_session *s, mp_error err)
{
	s->stage = MP_ERROR;
	s->error = err;
}

static bool path(char *out, size_t n, const char *root, const char *name)
{
	int k = snprintf(out, n, "%s/%s", root, name);
	return k > 0 && (size_t)k < n;
}

static bool core_path(char *out, size_t n, const char *root, const mp_profile *p)
{
	int k = snprintf(out, n, "%s/cores/%s_libretro.so", root, zn_match_core(p));
	return k > 0 && (size_t)k < n;
}

static bool tell(mp_session *s, const char *data, size_t n)
{
	if (send(s->fd, data, n,
#ifdef MSG_NOSIGNAL
	         MSG_NOSIGNAL
#else
	         0
#endif
	    ) == (ssize_t)n) return true;
	fail(s, MP_NETWORK);
	return false;
}

bool mp_new_id(char id[MP_ID + 1])
{
	unsigned char b[MP_ID / 2];

	id[0] = 0;
	if (!mp_sys.random(b, sizeof b)) return false;
	for (size_t i = 0; i < sizeof b; i++) snprintf(id + 2 * i, 3, "%02x", b[i]);
	return true;
}

/* The program with the session's own arguments, and its ID behind them */
static bool start(mp_session *s, char **args, int n)
{
	args[n++] = (char *)"--session";
	args[n++] = s->id;
	args[n] = NULL;
	if (s->phone && mp_sys.free_port) mp_sys.free_port();
	if ((s->pid = mp_sys.spawn(args, &s->fd)) < 0) {
		s->pid = 0;
		return false;
	}
	s->stage = MP_WAIT;
	return true;
}

/* On the handheld's own hotspot and on the cable nobody else can open the
 * page. On the network it asks who comes, and goes on with this game's key,
 * PIN and count where it has them. */
bool mp_begin_stream(mp_session *s, const mp_stream *to)
{
	char *args[24], line[DOOR_LINE + 8];
	const bool again = to->way == ZN_WAY_NETWORK && to->door && *to->door;
	int n = 0;

	*s = (mp_session){ .fd = -1, .stage = MP_ERROR, .host = true, .phone = true, .streamed = true, .way = to->way };
	if (strlen(to->id) != MP_ID || strlen(to->self) >= sizeof s->ip) return false;
	strcpy(s->id, to->id);
	strcpy(s->ip, to->self);
	args[n++] = (char *)to->exe;
	args[n++] = (char *)"--browser";
	args[n++] = (char *)"--bind";  args[n++] = s->ip;
	args[n++] = (char *)"--share"; args[n++] = (char *)to->share;
	args[n++] = (char *)"--web";   args[n++] = (char *)to->web;
	args[n++] = (char *)"--lang";  args[n++] = (char *)(to->lang && *to->lang ? to->lang : "en");
	args[n++] = (char *)"--theme"; args[n++] = (char *)to->theme;
	if (again || to->way != ZN_WAY_NETWORK) {
		args[n++] = (char *)(again ? "--again" : "--open");
		args[n++] = (char *)"1";
	}
	if (!start(s, args, n)) return false;
	if (!again) return true;
	snprintf(line, sizeof line, "DOOR %s\n", to->door);
	const bool ok = tell(s, line, strlen(line));
	wipe(line, sizeof line);
	return ok;
}

bool mp_begin_indexed(mp_session *s, const char *root, bool host, const char *tag, const char *rom,
                      const char *self, const char *peer, mp_library write_index, void *ctx, const mp_route *route)
{
	int n = 0;
	char exe[1024], core[1024], cores[1024], library[128], *args[32];
	*s = (mp_session){ .fd = -1, .link = -1, .stage = MP_ERROR, .host = host, .own = host ? MP_OWN : MP_COPY, .profile = mp_system(tag) };
	s->internet = route && route->relay;
	s->phone = route && route->web;
	if (s->phone) s->way = route->way;
	if (s->phone && (!host || s->internet || (peer && *peer) ||
	    !s->profile || s->profile->transport != MP_RADIO)) return false;
	if (!host && !s->internet && !(peer && *peer)) return false;
	if (s->internet && !host && (!route->invite || strlen(route->invite) != 8 ||
	    strspn(route->invite, "0123456789") != 8)) return false;
	if (!self || !*self || (host && !rom) || (rom && !mp_supported(tag, rom)) ||
	    !path(exe, sizeof exe, root, "zypernet") || !path(cores, sizeof cores, root, "cores") ||
	    (host && !core_path(core, sizeof core, root, s->profile))) return false;
	if (!mp_new_id(s->id)) return false;
	strcpy(s->dir, "/tmp/zypernet.XXXXXX");
	if (!mkdtemp(s->dir)) { s->dir[0] = 0; return false; }
	args[n++] = exe;
	args[n++] = s->phone ? "--browser" : host ? "--host" : "--join";
	args[n++] = "--bind"; args[n++] = (char *)self;
	if (peer && *peer) { args[n++] = "--peer"; args[n++] = (char *)peer; }
	if (rom && route && route->label && *route->label) { args[n++] = "--label"; args[n++] = (char *)route->label; }
	if (!s->phone && route && route->name && *route->name) { args[n++] = "--name"; args[n++] = (char *)route->name; }
	if (s->internet) { args[n++] = "--relay"; args[n++] = (char *)route->relay; }
	if (host && !s->phone && route && route->direct) { args[n++] = "--direct"; args[n++] = "1"; }
	args[n++] = "--dir"; args[n++] = s->dir;
	if (s->phone) {
		if (strlen(self) >= sizeof s->ip) return false;
		strcpy(s->ip, self);
		args[n++] = "--web"; args[n++] = (char *)route->web;
		args[n++] = "--lang"; args[n++] = (char *)(route->lang ? route->lang : "en");
		if (route->way != ZN_WAY_NETWORK) { args[n++] = "--open"; args[n++] = "1"; }
		if (route->way == ZN_WAY_HOTSPOT) { args[n++] = "--hotspot"; args[n++] = "1"; }
	} else {
		args[n++] = host ? "--core" : "--cores"; args[n++] = host ? core : cores;
		if (rom) { args[n++] = "--system"; args[n++] = (char *)tag; }
	}
	if (rom) { args[n++] = "--rom"; args[n++] = (char *)rom; }
	if (!host && write_index) {
		if (!path(library, sizeof library, s->dir, "library")) return false;
		int file = open(library, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
		if (file < 0) return false;
		bool ok = write_index(ctx, file);
		if (close(file) || !ok) return false;
		args[n++] = "--library"; args[n++] = library;
	}
	if (!start(s, args, n)) return false;
	if (s->internet && !host) {
		char line[10];
		snprintf(line, sizeof line, "%.8s\n", route->invite);
		return tell(s, line, 9);
	}
	return true;
}

bool mp_begin(mp_session *s, const char *root, bool host, const char *tag, const char *rom,
              const char *self, const char *peer)
{
	return mp_begin_indexed(s, root, host, tag, rom, self, peer, NULL, NULL, NULL);
}

const char *mp_code(const mp_session *s)
{
	return s->secure[0] && (s->asked || (s->there && s->way == ZN_WAY_NETWORK)) ? s->secure : s->url;
}

void mp_address(const mp_session *s, const char *name, char *out, size_t n)
{
	const char *host = name && *name ? name : s->ip;
	if (s->port == 80) snprintf(out, n, "http://%s", host);
	else snprintf(out, n, "http://%s:%u", host, s->port);
}

static int digit(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }

static bool unhex(const char *hex, uint8_t *out, size_t n)
{
	if (strspn(hex, "0123456789abcdef") < 2 * n) return false;
	for (size_t i = 0; i < n; i++) out[i] = (uint8_t)(digit(hex[2 * i]) << 4 | digit(hex[2 * i + 1]));
	return true;
}

/* The code for the page on zyperos.com, from "port certificate key" as the
 * broker said them. After the # a browser sends nothing to any server.
 * site/play/start.js reads it, 59 bytes as base64url: the version, the
 * system's wire ID, the way, our address, the web port, the data channel's
 * port, the key and our certificate's SHA-256. A change of any of them, or of
 * what the two say to each other, is a new version, and the site has to know
 * it first. False for words that are not those. */
static bool secure_url(mp_session *s, const char *said)
{
	static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	uint8_t b[59] = { MP_PAGE_VERSION, (uint8_t)(s->profile - zn_profiles), (uint8_t)s->way };
	_Static_assert(ZN_DS_VERSION == 3, "another radio record is another MP_PAGE_VERSION, and site/play/start.js knows it");
	_Static_assert(sizeof MP_PAGE + (sizeof b * 8 + 5) / 6 <= sizeof s->secure, "the code fits");
	char *end;
	const unsigned long port = strtoul(said, &end, 10);
	if (!port || port > 65535 || *end++ != ' ' || strlen(end) != 64 + 1 + DOOR_KEY || end[64] != ' ' ||
	    inet_pton(AF_INET, s->ip, b + 3) != 1 || !unhex(end, b + 27, 32) ||
	    !unhex(end + 65, b + 11, DOOR_KEY / 2)) return false;
	b[7] = (uint8_t)(s->port >> 8);
	b[8] = (uint8_t)s->port;
	b[9] = (uint8_t)(port >> 8);
	b[10] = (uint8_t)port;
	char *p = s->secure + snprintf(s->secure, sizeof s->secure, MP_PAGE);
	unsigned held = 0, bits = 0;
	for (size_t i = 0; i < sizeof b; i++) {
		held = held << 8 | b[i];
		for (bits += 8; bits >= 6; bits -= 6) *p++ = set[held >> (bits - 6) & 63];
	}
	if (bits) *p++ = set[held << (6 - bits) & 63];
	*p = 0;
	return true;
}

static bool size(const char *from, unsigned most, unsigned *out)
{
	char *end;
	const unsigned long n = strtoul(from, &end, 10);

	if (end == from || *end || n > most) return false;
	*out = (unsigned)n;
	return true;
}

/* What is before the next tab of a line, into `out`, and what follows it: NULL
 * for a line with no tab, or for more than fits */
static const char *word(const char *from, char *out, size_t n)
{
	const size_t len = strcspn(from, "\t");

	if (!from[len] || len >= n) return NULL;
	memcpy(out, from, len);
	out[len] = 0;
	return from + len + 1;
}

/* Treat the helper as a finite state machine. No line from a peer can
 * select a file path, start a command or stand in for a player's consent. */
static void line(mp_session *s, const char *msg)
{
	if (s->id[0] && !s->known) {
		/* Its first line: this session's program, and no other one */
		s->known = !strncmp(msg, "SESSION ", 8) && !strcmp(msg + 8, s->id);
		if (!s->known) fail(s, MP_FAILED);
	} else if (!strncmp(msg, "ERROR ", 6)) {
		const char *why = msg + 6;
		fail(s, !strcmp(why, "declined") ? MP_DECLINED :
		        !strcmp(why, "version") ? MP_VERSION :
		        !strcmp(why, "core") || !strcmp(why, "incompatible") ? MP_INCOMPATIBLE :
		        !strcmp(why, "rom") || !strcmp(why, "storage") ? MP_CONTENT : MP_NETWORK);
	} else if (s->stage == MP_WAIT && !strcmp(msg, "WAIT")) {
		return;
	} else if (s->phone && s->stage == MP_WAIT && !s->port && !strncmp(msg, "PORT ", 5)) {
		char *end;
		unsigned long port = strtoul(msg + 5, &end, 10);
		if (!port || port > 65535 || *end) { fail(s, MP_FAILED); return; }
		s->port = (unsigned)port;
	} else if (s->phone && s->port && s->stage == MP_WAIT && !s->secure[0] && !strncmp(msg, "DIRECT ", 7)) {
		if (!secure_url(s, msg + 7)) { fail(s, MP_FAILED); return; }
	} else if (s->phone && !strcmp(msg, "SECURE")) {
		s->asked = s->secure[0] != 0;
	} else if (s->phone && !strncmp(msg, "KEPT ", 5)) {
		/* Only while we wait for a guest. A phone that comes after one is
		 * nobody's, and it never ends or disturbs that one's session. */
		struct in_addr a;
		if (inet_pton(AF_INET, msg + 5, &a) != 1) { fail(s, MP_FAILED); return; }
		if (s->stage == MP_SCAN) snprintf(s->again, sizeof s->again, "%s", msg + 5);
	} else if (s->phone && s->port && s->stage == MP_WAIT && !strcmp(msg, "OPEN")) {
		char addr[32];
		mp_address(s, NULL, addr, sizeof addr);
		snprintf(s->url, sizeof s->url, "%s/play/", addr);
		s->stage = MP_SCAN;
	} else if (s->phone && s->port && s->stage == MP_WAIT && !strncmp(msg, "DOOR ", 5) &&
	           strlen(msg + 5) == DOOR_LINE - 1 && strspn(msg + 5, "0123456789abcdef") == DOOR_KEY &&
	           msg[5 + DOOR_KEY] == ' ' && strspn(msg + 6 + DOOR_KEY, "0123456789") == DOOR_PIN) {
		char addr[32];
		mp_address(s, NULL, addr, sizeof addr);
		snprintf(s->url, sizeof s->url, "%s/play/#%.*s", addr, DOOR_KEY, msg + 5);
		memcpy(s->pin, msg + 6 + DOOR_KEY, DOOR_PIN);
		if (s->streamed) memcpy(s->door, msg + 5, DOOR_LINE);
		s->stage = MP_SCAN;
	} else if (s->phone && !strncmp(msg, "WRONG ", 6)) {
		if (s->door[0]) s->door[DOOR_LINE - 2] = msg[6];
		if (atoi(msg + 6) >= DOOR_MAX) memset(s->pin, 0, sizeof s->pin);
	} else if (s->phone && !s->streamed && s->stage == MP_SCAN && !strcmp(msg, "JOINED")) {
		memset(s->again, 0, sizeof s->again);
		s->stage = MP_CHECK;
	} else if (s->phone && (s->stage == MP_CHECK || s->stage == MP_SEND || s->stage == MP_TRANSFER) && !strcmp(msg, "LEFT")) {
		/* Gone before the host's YES was read: the next browser may come.
		 * What the host said to this one is never for that one (ds.h). */
		s->bytes = 0;
		s->stage = MP_SCAN;
		tell(s, "AGAIN\n", 6);
	} else if (s->stage == MP_WAIT && s->host && s->internet && !strncmp(msg, "ROOM ", 5) &&
	           strlen(msg + 5) == 8 && strspn(msg + 5, "0123456789") == 8) {
		snprintf(s->code, sizeof s->code, "%.4s %.4s", msg + 5, msg + 9);
	} else if (!s->phone && s->stage <= MP_PAIR && (!strcmp(msg, "VERSION 0") || !strcmp(msg, "VERSION 1"))) {
		s->version = msg[8] == '1';
	} else if (s->internet && s->stage == MP_WAIT && !strncmp(msg, "PAIR ", 5) &&
	           strlen(msg + 5) == 8 && strspn(msg + 5, "0123456789") == 8) {
		snprintf(s->code, sizeof s->code, "%.4s %.4s", msg + 5, msg + 9);
		s->stage = MP_PAIR;
	} else if (!s->phone && s->stage == (s->internet ? MP_CHECK : MP_WAIT) && !*s->other && !strncmp(msg, "PEER ", 5)) {
		/* The other one is in, by its name. The host's game has its system
		 * with its title, so a page has the icon from here on and never this
		 * handheld's own game's. */
		char tag[8];
		const char *title = word(msg + 5, s->other, sizeof s->other);
		if (title) title = word(title, tag, sizeof tag);
		if (!title || !*s->other) { fail(s, MP_FAILED); return; }
		if (!s->host) {
			const mp_profile *p = mp_system(tag);
			if (!p || !*title || strlen(title) >= sizeof s->title) { fail(s, MP_FAILED); return; }
			s->profile = p;
			strcpy(s->title, title);
		}
		s->version = false;
		s->stage = MP_CHECK;
	} else if (s->stage == MP_CHECK && !strncmp(msg, s->phone ? "SEND " : "COPY ", 5) && (s->phone || *s->other)) {
		if (!size(msg + 5, 512u * 1024u * 1024u, &s->bytes) || !s->bytes) { fail(s, MP_CONTENT); return; }
		s->stage = s->phone ? MP_SEND : MP_TRANSFER;
	} else if (!s->phone && s->stage == MP_TRANSFER && !strncmp(msg, "COPIED ", 7)) {
		if (!size(msg + 7, s->bytes, &s->copied)) { fail(s, MP_FAILED); return; }
	} else if (!s->host && s->stage == MP_CHECK && zn_own_saves(s->profile) && s->own == MP_COPY && !strncmp(msg, "OWN ", 4)) {
		unsigned at;
		if (!size(msg + 4, 1u << 24, &at)) { fail(s, MP_FAILED); return; }
		s->own = (int)at;
	} else if (!s->phone && (s->stage == MP_READY || s->stage == MP_CABLED) && !strcmp(msg, "LEFT")) {
		s->left = true;
	} else if (!s->phone && (s->stage == MP_READY || s->stage == MP_CABLED) && !strcmp(msg, "BACK")) {
		s->away = false;
		s->carried = true;
		s->back_at = mp_sys.now();
	} else if (!s->phone && s->carried && (s->stage == MP_READY || s->stage == MP_CABLED) && !strncmp(msg, "AWAY ", 5)) {
		if (!size(msg + 5, 3600, &s->away_s)) { fail(s, MP_FAILED); return; }
		s->away = true;
		s->away_at = mp_sys.now();
	} else if ((s->stage == MP_READY || s->stage == MP_CABLED) && s->relinked && !strcmp(msg, "LINKED")) {
		s->stage = MP_CABLED;
	} else if ((s->stage == MP_CHECK || s->stage == MP_TRANSFER || s->stage == MP_START) &&
	           (!strncmp(msg, "READY ", 6) || !strncmp(msg, "LOBBY ", 6))) {
		const mp_profile *p = mp_system(msg + 6);
		bool lobby = *msg == 'L';
		/* A browser's DS has its lobby before the start. Two handhelds start
		 * once both have the game. */
		if (!p || s->profile != p || (s->phone ? lobby == (s->stage == MP_START) : lobby || !*s->other || s->copied != s->bytes)) {
			fail(s, MP_INCOMPATIBLE);
			return;
		}
		s->stage = lobby ? MP_LOBBY : MP_READY;
		/* No other browser comes in from here on */
		memset(s->pin, 0, sizeof s->pin);
		memset(s->url, 0, sizeof s->url);
		memset(s->secure, 0, sizeof s->secure);
	} else fail(s, MP_FAILED);
}

/* What the program said, and the connection with it that LINKED has. A
 * descriptor with another session is nobody's. The one from before ends with
 * the game's own copy, which has the new one first. */
static ssize_t said(mp_session *s, char *buf, size_t n)
{
	union { struct cmsghdr head; char room[CMSG_SPACE(sizeof(int))]; } ctl;
	struct iovec v = { buf, n };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = ctl.room, .msg_controllen = sizeof ctl.room };
	const ssize_t got = recvmsg(s->fd, &m, 0);

	for (struct cmsghdr *c = got < 0 ? NULL : CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c)) {
		int fd;
		if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS || c->cmsg_len != CMSG_LEN(sizeof fd)) continue;
		memcpy(&fd, CMSG_DATA(c), sizeof fd);
		if (s->up && (s->stage == MP_READY || s->stage == MP_CABLED) && !fcntl(fd, F_SETFD, FD_CLOEXEC)) {
			if (s->link >= 0) close(s->link);
			s->link = fd;
			s->relinked = true;
		} else close(fd);
	}
	return got;
}

/* True when there was something to read */
static bool hear(mp_session *s)
{
	/* READY can span the solo game's save. An EOF or ERROR during
	 * that handoff still invalidates the launch. The fd is nonblocking.
	 * A streamed game's wrong PINs count after a failure too. */
	if (s->fd < 0 || (s->stage == MP_ERROR && !s->streamed)) return false;
	char buf[512];
	ssize_t n = said(s, buf, sizeof buf);
	if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return false;
	if (n <= 0) {
		/* How it ended says whether the game was over (mp_gone) */
		if (s->streamed) {
			close(s->fd);
			s->fd = -1;
		} else fail(s, MP_NETWORK);
		return false;
	}
	for (ssize_t i = 0; i < n; i++) {
		if (!buf[i] || s->used + 1 >= sizeof s->input) { fail(s, MP_FAILED); break; }
		if (buf[i] == '\n') {
			s->input[s->used] = 0;
			line(s, s->input);
			if (s->phone) memset(s->input, 0, sizeof s->input);
			s->used = 0;
			if (s->stage == MP_ERROR && !s->streamed) break;
		} else s->input[s->used++] = buf[i];
	}
	if (s->phone) wipe(buf, sizeof buf);
	return true;
}

void mp_poll(mp_session *s) { hear(s); }

bool mp_up(mp_session *s)
{
	if (s->stage != MP_READY || !s->profile->cable || s->up) return false;
	return s->up = tell(s, "UP\n", 3);
}

bool mp_left(mp_session *s)
{
	while (!s->left && hear(s)) {}
	return s->left;
}

bool mp_away(mp_session *s)
{
	while (hear(s)) {}
	return s->away;
}

bool mp_linked(mp_session *s)
{
	const bool was = s->relinked;

	s->relinked = s->relinked && s->stage != MP_CABLED;
	return was && s->stage == MP_CABLED;
}

unsigned mp_since(const mp_session *s) { return mp_sys.now() - (s->away ? s->away_at : s->back_at); }

unsigned mp_away_left(const mp_session *s)
{
	const unsigned ms = mp_sys.now() - s->away_at;
	return ms < s->away_s * 1000 ? (s->away_s * 1000 - ms + 999) / 1000 : 0;
}

void mp_tell_way(mp_session *s, const char *self, const char *other)
{
	char line[sizeof s->told];

	if (s->stage != MP_READY && s->stage != MP_CABLED) return;
	hear(s);
	/* Before the match began nobody reads a way, and a relay's is the relay */
	if (!s->carried || s->internet || s->stage == MP_ERROR) return;
	const int n = self ? snprintf(line, sizeof line, "WAY %s %s\n", self, *other ? other : "-")
	                   : snprintf(line, sizeof line, "WAY\n");
	if (!strcmp(line, s->told) || !tell(s, line, (size_t)n)) return;
	strcpy(s->told, line);
}

/* The line that the program named, as it counts them (broker.c's lookup) */
bool mp_found(const mp_session *s, char *out, size_t n)
{
	char library[128], row[4096 + 16];
	FILE *f = s->own > 0 && path(library, sizeof library, s->dir, "library") ? fopen(library, "r") : NULL;
	bool found = false;
	int at = 1;

	if (!f) return false;
	while (at <= s->own && !found && fgets(row, sizeof row, f)) {
		const char *tab = strchr(row, '\t');
		const size_t len = strlen(row);
		const bool whole = len && row[len - 1] == '\n';
		if (at == s->own && whole && tab) {
			row[len - 1] = 0;
			found = (size_t)snprintf(out, n, "%s", tab + 1) < n;
		}
		if (whole) at++;
	}
	fclose(f);
	return found;
}

bool mp_accept(mp_session *s)
{
	if (s->stage != MP_PAIR && s->stage != MP_SEND && s->stage != MP_LOBBY) return false;
	if (!tell(s, "YES\n", 4)) return false;
	s->stage = s->stage == MP_PAIR ? MP_CHECK : s->stage == MP_LOBBY ? MP_START : MP_TRANSFER;
	return true;
}

uint32_t mp_elapsed(const mp_session *s, uint32_t now)
{
	uint32_t ms = s->counting ? now - s->since : 0;
	return ms > DS_MS_HOLD_DEMO ? DS_MS_HOLD_DEMO : ms;
}

bool mp_counted(mp_session *s, uint32_t now, bool visible, bool press)
{
	if (s->stage != MP_LOBBY || !visible) return false;
	if (!s->counting) { s->since = now; s->counting = true; }
	return press || mp_elapsed(s, now) >= DS_MS_HOLD_DEMO;
}

bool mp_countdown(mp_session *s, uint32_t now, bool visible, bool press)
{
	return mp_counted(s, now, visible, press) && mp_accept(s);
}

bool mp_command(const mp_session *s, const char *root, mp_launch *run)
{
	if (!s->profile || s->stage != MP_READY || (s->profile->cable && s->own != MP_COPY)) return false;
	int n = snprintf(run->game, sizeof run->game, "%s/%s", s->dir, s->profile->game);
	run->socket[0] = 0;
	return n > 0 && (size_t)n < sizeof run->game &&
	       core_path(run->core, sizeof run->core, root, s->profile) &&
	       (s->profile->cable || path(run->socket, sizeof run->socket, s->dir, "play.sock"));
}

void mp_leave(mp_session *s)
{
	if (s->pid <= 0 || s->left_at) return;
	mp_sys.signal(s->pid, SIGTERM);
	s->left_at = mp_sys.now();
	if (!s->left_at) s->left_at = 1;
}

bool mp_gone(mp_session *s, int *status)
{
	if (s->pid > 0 && !mp_sys.ended(s->pid, status)) return false;
	s->pid = 0;
	return true;
}

void mp_end(mp_session *s)
{
	/* Give a waiting browser the reason for leaving. The broker emits
	 * its final status after sending the close frame. Never wait on
	 * a browser round trip or on a game which has already started. */
	if (s->phone && !s->streamed && s->fd >= 0 && (s->stage == MP_SEND || s->stage == MP_LOBBY) &&
	    tell(s, "NO\n", 3) && s->pid > 0) {
		struct pollfd p = { s->fd, POLLIN, 0 };
		(void)poll(&p, 1, 60);
	}
	/* Only our own unreaped child. SIGTERM cancels a pending accept or TLS
	 * read. A streamed game's line stays open until then: its last count of
	 * wrong PINs can come with the end. */
	if (!s->streamed && s->fd >= 0) { close(s->fd); s->fd = -1; }
	mp_leave(s);
	int status;
	bool killed = false;
	for (unsigned since = s->left_at; !mp_gone(s, &status); mp_sys.sleep(10)) {
		if (mp_sys.now() - since < GO_MS) continue;
		if (killed) {
			fprintf(stderr, "multiplayer: ZyperNet did not go on SIGKILL either\n");
			s->pid = 0;
			break;
		}
		fprintf(stderr, "multiplayer: ZyperNet did not go on SIGTERM\n");
		mp_sys.signal(s->pid, SIGKILL);
		killed = true;
		since = mp_sys.now();
	}
	while (hear(s)) {}
	if (s->fd >= 0) { close(s->fd); s->fd = -1; }
	if (s->up && s->link >= 0) {
		/* Over for the game here too, whatever became of the program */
		shutdown(s->link, SHUT_RDWR);
		close(s->link);
		s->link = -1;
	}
	memset(s->pin, 0, sizeof s->pin);
	memset(s->url, 0, sizeof s->url);
	memset(s->secure, 0, sizeof s->secure);
	if (*s->dir) {
		static const char *const files[] = { "play.sock", "library" };
		char file[128];
		for (unsigned i = 1; i < ZN_PROFILE_COUNT; i++)
			if (path(file, sizeof file, s->dir, zn_profiles[i].game) && unlink(file) && errno != ENOENT)
				perror("multiplayer: clearing game");
		for (unsigned i = 0; i < sizeof files / sizeof *files; i++)
			if (path(file, sizeof file, s->dir, files[i]) && unlink(file) && errno != ENOENT)
				perror("multiplayer: clearing session");
		if (rmdir(s->dir) && errno != ENOENT) perror("multiplayer: session directory");
		s->dir[0] = 0;
	}
}
