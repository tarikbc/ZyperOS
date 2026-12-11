/* SPDX-License-Identifier: GPL-3.0-only */
/* See linkowner.h. */
#include "linkowner.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* "key=" at the start of a word of `line`: its value's start, or NULL */
static const char *field(const char *line, const char *key)
{
	size_t k = strlen(key);

	for (const char *p = line; *p; ) {
		while (*p == ' ') p++;
		if (!strncmp(p, key, k) && p[k] == '=') return p + k + 1;
		while (*p && *p != ' ' && *p != '\n') p++;
		if (*p == '\n') break;
	}
	return NULL;
}

/* The value at v, up to its word's end, into out */
static bool word(const char *v, char *out, size_t n)
{
	size_t i = 0;

	if (!v) return false;
	while (v[i] && v[i] != ' ' && v[i] != '\n') {
		if (i + 1 >= n) return false;
		out[i] = v[i];
		i++;
	}
	out[i] = '\0';
	return i > 0;
}

static bool number(const char *v, unsigned *out)
{
	char w[16], *end;
	unsigned long n;

	if (!word(v, w, sizeof w) || w[0] < '0' || w[0] > '9') return false;
	n = strtoul(w, &end, 10);
	if (*end || n > 0xffffffffUL) return false;
	*out = (unsigned)n;
	return true;
}

static bool flag(const char *v, bool *out)
{
	char w[4];

	if (!word(v, w, sizeof w) || (strcmp(w, "0") && strcmp(w, "1"))) return false;
	*out = w[0] == '1';
	return true;
}

bool linkowner_parse(const char *line, linkowner_state *st)
{
	linkowner_state s;
	char w[16];

	memset(&s, 0, sizeof s);
	if (!line || !number(field(line, "plug"), &s.plug)) return false;
	if (!word(field(line, "peer"), w, sizeof w)) return false;
	if (!strcmp(w, "none")) s.peer = LINKOWNER_NONE;
	else if (!strcmp(w, "probe")) s.peer = LINKOWNER_PROBE;
	else if (!strcmp(w, "charger")) s.peer = LINKOWNER_CHARGER;
	else if (!strcmp(w, "computer")) s.peer = LINKOWNER_COMPUTER;
	else return false;
	if (!word(field(line, "want"), w, sizeof w) || (strcmp(w, "on") && strcmp(w, "off"))) return false;
	s.want_on = !strcmp(w, "on");
	if (!flag(field(line, "bound"), &s.bound)) return false;
	if (!word(field(line, "job"), s.job, sizeof s.job) ||
	    (strcmp(s.job, "none") && strcmp(s.job, "bind") && strcmp(s.job, "unbind") &&
	     strcmp(s.job, "rebind") && strcmp(s.job, "reconnect")))
		return false;
	if (!flag(field(line, "late"), &s.late)) return false;
	if (!number(field(line, "done"), &s.done)) return false;
	if (!word(field(line, "result"), w, sizeof w)) return false;
	if (!strcmp(w, "none")) s.result = LINKOWNER_RESULT_NONE;
	else if (!strcmp(w, "done")) s.result = LINKOWNER_RESULT_DONE;
	else if (!strcmp(w, "failed")) s.result = LINKOWNER_RESULT_FAILED;
	else return false;
	if (!flag(field(line, "dev"), &s.dev)) return false;
	*st = s;
	return true;
}

bool linkowner_read(const char *dir, linkowner_state *st)
{
	char path[320], line[256];
	int fd;
	ssize_t got;

	if (!dir) return false;
	snprintf(path, sizeof path, "%s/" LINKOWNER_STATE, dir);
	if ((fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) < 0) return false;
	got = read(fd, line, sizeof line - 1);
	close(fd);
	if (got <= 0) return false;
	line[got] = '\0';
	return linkowner_parse(line, st);
}

/* ---- the writes: async-signal-safe ------------------------------------- */

/* src appended to dst at *at, kept within n (the last byte for the 0) */
static void put(char *dst, size_t n, size_t *at, const char *src)
{
	while (*src && *at + 1 < n) dst[(*at)++] = *src++;
	dst[*at] = '\0';
}

static void put_num(char *dst, size_t n, size_t *at, unsigned v)
{
	char d[12];
	int k = 0;

	do { d[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < (int)sizeof d);
	while (k && *at + 1 < n) dst[(*at)++] = d[--k];
	dst[*at] = '\0';
}

void linkowner_request_text(char *buf, size_t n, const char *verb, unsigned plug, unsigned id)
{
	size_t at = 0;

	if (!n) return;
	buf[0] = '\0';
	put(buf, n, &at, verb);
	put(buf, n, &at, " ");
	put_num(buf, n, &at, plug);
	put(buf, n, &at, " ");
	put_num(buf, n, &at, id);
	put(buf, n, &at, "\n");
}

/* `text` into `dir`/`name`, beside then renamed */
static bool whole(const char *dir, const char *name, const char *text)
{
	char path[320], tmp[330];
	size_t at = 0, len = strlen(text);
	int fd;
	bool ok;

	if (!dir) return false;
	put(path, sizeof path, &at, dir);
	put(path, sizeof path, &at, "/");
	put(path, sizeof path, &at, name);
	at = 0;
	put(tmp, sizeof tmp, &at, path);
	put(tmp, sizeof tmp, &at, ".new");
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0) return false;
	ok = write(fd, text, len) == (ssize_t)len;
	close(fd);
	if (ok) ok = rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	return ok;
}

bool linkowner_request(const char *dir, const char *verb, unsigned plug, unsigned id)
{
	char text[64];

	linkowner_request_text(text, sizeof text, verb, plug, id);
	return whole(dir, LINKOWNER_REQ, text);
}

bool linkowner_dev(const char *dir, bool on)
{
	/* The launcher can start before the owner has made its folder: made
	 * here as the owner makes it (root's own, 0700), so the word waits for
	 * it there */
	if (dir && mkdir(dir, 0700) < 0 && errno != EEXIST) return false;
	return whole(dir, LINKOWNER_DEV, on ? "1\n" : "0\n");
}

unsigned linkowner_next_id(unsigned last, const linkowner_state *st, bool have_state)
{
	unsigned next = last + 1;

	if (have_state && st->done >= next) next = st->done + 1;
	return next ? next : 1;
}
