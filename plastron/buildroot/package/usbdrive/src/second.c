/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See second.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "second.h"

#include "cardslot.h"   /* package/cardslot: its files' words */

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/inotify.h>
#elif defined(__APPLE__) || defined(__FreeBSD__)
/* The host check's own watch (usbdrive itself runs on Linux) */
#include <sys/event.h>
#endif

/* A value into a field, cut at the field's size on a character's start, so
 * a label's UTF-8 is never left half a character */
static void put(char *dst, size_t n, const char *v, size_t len)
{
	if (len >= n) {
		len = n - 1;
		while (len && ((unsigned char)v[len] & 0xc0) == 0x80) len--;
	}
	memcpy(dst, v, len);
	dst[len] = 0;
}

bool sc_parse(const char *text, sc_state *o)
{
	memset(o, 0, sizeof *o);
	while (text && *text) {
		const char *eol = strchr(text, '\n'), *sp, *v;
		size_t len = eol ? (size_t)(eol - text) : strlen(text), klen, vlen;
		char key[16], num[24];

		sp = memchr(text, ' ', len);
		klen = sp ? (size_t)(sp - text) : len;
		v = sp ? sp + 1 : text + len;
		vlen = (size_t)(text + len - v);
		if (klen && klen < sizeof key) {
			memcpy(key, text, klen);
			key[klen] = 0;
			if (!strcmp(key, "state")) {
				put(o->state, sizeof o->state, v, vlen);
				o->there = true;
			} else if (!strcmp(key, "seq")) {
				put(num, sizeof num, v, vlen);
				o->seq = strtoul(num, NULL, 10);
			} else if (!strcmp(key, "disk")) put(o->disk, sizeof o->disk, v, vlen);
			else if (!strcmp(key, "dev")) put(o->dev, sizeof o->dev, v, vlen);
			else if (!strcmp(key, "label")) put(o->label, sizeof o->label, v, vlen);
			else if (!strcmp(key, "refused")) put(o->refused, sizeof o->refused, v, vlen);
		}
		text = eol ? eol + 1 : text + len;
	}
	return o->there;
}

bool sc_lendable(const sc_state *s)
{
	/* ZyperOS draws its page for two drives in the same states (its
	 * src/usbdrive_screen.c, usb_drive_second's LEND): tests/lend-check.sh
	 * holds the two lists the same */
	static const char *const LEND[] = { CS_STATE_MOUNTED, CS_STATE_EJECTED, CS_STATE_UNREADABLE, CS_STATE_FAILED };

	if (!s->there) return false;
	for (size_t i = 0; i < sizeof LEND / sizeof LEND[0]; i++)
		if (!strcmp(s->state, LEND[i])) return true;
	return false;
}

sc_answer sc_hold_answer(const sc_state *now, unsigned long asked)
{
	if (!now->there) return SC_NO;
	if (now->seq == asked) return SC_WAIT;
	return !strcmp(now->state, CS_STATE_HELD) ? SC_HELD : SC_NO;
}

bool sc_lun_file(const sc_state *s, char *out, size_t n)
{
	int w;

	/* A block device under /dev, as cardslot names it; nothing else goes
	 * to the computer */
	if (s->dev[0]) {
		if (strncmp(s->dev, "/dev/", 5) || strstr(s->dev, "/..")) return false;
		w = snprintf(out, n, "%s", s->dev);
	} else {
		if (!s->disk[0] || strchr(s->disk, '/') || !strcmp(s->disk, "..") || !strcmp(s->disk, ".")) return false;
		w = snprintf(out, n, "/dev/%s", s->disk);
	}
	return w > 0 && (size_t)w < n;
}

bool sc_mounted(const char *mounts, const char *dev)
{
	size_t n = strlen(dev);
	bool digit_end = n && isdigit((unsigned char)dev[n - 1]);

	if (!n) return false;
	while (mounts && *mounts) {
		const char *eol = strchr(mounts, '\n'), *rest;
		size_t len = eol ? (size_t)(eol - mounts) : strlen(mounts);
		size_t src = strcspn(mounts, " \n");

		if (src >= n && src <= len && !strncmp(mounts, dev, n)) {
			rest = mounts + n;
			/* the device itself, or one of its partitions: mmcblk1p2 of
			 * mmcblk1 (a name ending in a digit takes a "p"), sda2 of sda */
			if (src == n) return true;
			if (digit_end ? (rest[0] == 'p' && isdigit((unsigned char)rest[1]))
			              : isdigit((unsigned char)rest[0]))
				return true;
		}
		mounts = eol ? eol + 1 : mounts + len;
	}
	return false;
}

bool sc_read(const char *path, sc_state *out)
{
	char buf[2048];
	ssize_t n;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0) return sc_parse(NULL, out);
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	buf[n > 0 ? n : 0] = 0;
	return sc_parse(buf, out);
}

bool sc_request(const char *ctl, const char *word)
{
	char line[16];
	int len = snprintf(line, sizeof line, "%s\n", word), fd;
	struct stat st;
	bool ok;

	if (len <= 1 || len >= (int)sizeof line) return false;
	/* O_NONBLOCK: with nobody reading (no cardslot) the open fails with
	 * ENXIO at once instead of waiting for a reader */
	fd = open(ctl, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return false;
	/* cardslot's FIFO, nothing else of that name */
	ok = !fstat(fd, &st) && S_ISFIFO(st.st_mode) && write(fd, line, (size_t)len) == len;
	close(fd);
	return ok;
}

/* The state file's folder, watched for cardslot's next write: it writes
 * state.new and renames it over state (cardslot.h), so the folder sees a
 * file moved in */
typedef struct {
	int fd;      /* inotify's, or kqueue's */
	int dir;     /* the folder, open for kqueue's vnode filter; -1 on Linux */
} watch;

static bool watch_start(watch *w, const char *state_path)
{
	char dir[512];
	const char *slash = strrchr(state_path, '/');
	size_t len = slash ? (size_t)(slash - state_path) : 0;

	w->fd = w->dir = -1;
	if (len >= sizeof dir) return false;
	if (!slash) snprintf(dir, sizeof dir, ".");
	else if (!len) snprintf(dir, sizeof dir, "/");
	else { memcpy(dir, state_path, len); dir[len] = 0; }
#if defined(__linux__)
	if ((w->fd = inotify_init1(IN_CLOEXEC)) < 0) return false;
	if (inotify_add_watch(w->fd, dir, IN_MOVED_TO | IN_CLOSE_WRITE | IN_DELETE) < 0) {
		close(w->fd);
		w->fd = -1;
		return false;
	}
	return true;
#elif defined(__APPLE__) || defined(__FreeBSD__)
	{
		struct kevent ev;

		if ((w->dir = open(dir, O_RDONLY | O_CLOEXEC)) < 0) return false;
		if ((w->fd = kqueue()) < 0) {
			close(w->dir);
			w->dir = -1;
			return false;
		}
		/* A file moved into the folder, or out of it, writes the folder */
		EV_SET(&ev, w->dir, EVFILT_VNODE, EV_ADD | EV_CLEAR, NOTE_WRITE, 0, NULL);
		if (kevent(w->fd, &ev, 1, NULL, 0, NULL) < 0) {
			close(w->fd);
			close(w->dir);
			w->fd = w->dir = -1;
			return false;
		}
		return true;
	}
#else
	return false;
#endif
}

/* Until the folder changes: false only when the watch itself fails */
static bool watch_wait(watch *w)
{
#if defined(__linux__)
	char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));

	for (;;) {
		ssize_t n = read(w->fd, buf, sizeof buf);

		if (n > 0) return true;
		if (n < 0 && errno == EINTR) continue;   /* a signal, not an answer */
		return false;
	}
#elif defined(__APPLE__) || defined(__FreeBSD__)
	struct kevent ev;

	for (;;) {
		int n = kevent(w->fd, NULL, 0, &ev, 1, NULL);

		if (n > 0) return true;
		if (n < 0 && errno == EINTR) continue;
		return false;
	}
#else
	(void)w;
	return false;
#endif
}

static void watch_stop(watch *w)
{
	if (w->fd >= 0) close(w->fd);
	if (w->dir >= 0) close(w->dir);
	w->fd = w->dir = -1;
}

bool sc_hold(const char *ctl, const char *state_path, sc_state *held)
{
	sc_state now;
	unsigned long asked;
	watch w;
	sc_answer a = SC_NO;

	/* The watch first: a write between the read below and the request is
	 * not missed */
	if (!watch_start(&w, state_path)) return false;
	if (!sc_read(state_path, &now) || !sc_lendable(&now) || !sc_request(ctl, CS_REQ_HOLD)) {
		watch_stop(&w);
		return false;
	}
	asked = now.seq;
	/* cardslot answers every request with a write of its state; the card
	 * pulled out, or cardslot started again, writes one too */
	while (watch_wait(&w)) {
		sc_read(state_path, &now);
		if ((a = sc_hold_answer(&now, asked)) != SC_WAIT) break;
	}
	watch_stop(&w);
	if (a != SC_HELD) return false;
	*held = now;
	return true;
}
