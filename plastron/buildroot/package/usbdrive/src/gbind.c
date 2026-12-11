/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See gbind.h. */
#include "gbind.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/inotify.h>
#else
#include <sys/event.h>
#endif

/* The owner's state line: the fields this needs (linkowner.h's line) */
typedef struct { unsigned plug, done; int result; bool late; char job[12]; } gb_state;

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

static bool read_state(const char *owner, gb_state *st)
{
	char path[300], line[256];
	const char *v;
	ssize_t got;
	int fd;

	snprintf(path, sizeof path, "%s/link", owner);
	if ((fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) < 0) return false;
	got = read(fd, line, sizeof line - 1);
	close(fd);
	if (got <= 0) return false;
	line[got] = '\0';
	memset(st, 0, sizeof *st);
	if (!(v = field(line, "plug"))) return false;
	st->plug = (unsigned)strtoul(v, NULL, 10);
	if (!(v = field(line, "done"))) return false;
	st->done = (unsigned)strtoul(v, NULL, 10);
	if (!(v = field(line, "result"))) return false;
	st->result = !strncmp(v, "done", 4) ? 1 : !strncmp(v, "failed", 6) ? -1 : 0;
	st->late = (v = field(line, "late")) && *v == '1';
	if ((v = field(line, "job"))) sscanf(v, "%11[a-z]", st->job);
	return true;
}

/* "<verb> <plug> <id>" in linkreq, beside then renamed */
static bool ask(const char *owner, const char *verb, unsigned plug, unsigned id)
{
	char path[300], tmp[310], text[64];
	int fd, n = snprintf(text, sizeof text, "%s %u %u\n", verb, plug, id);
	bool ok;

	snprintf(path, sizeof path, "%s/linkreq", owner);
	snprintf(tmp, sizeof tmp, "%s.new", path);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0) return false;
	ok = write(fd, text, (size_t)n) == n;
	close(fd);
	if (ok) ok = rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	return ok;
}

#ifndef __linux__
static int g_dirfd = -1;             /* the watched folder, with its kqueue */
#endif

/* A watch on the owner's folder: a line renamed in wakes it */
static int watch_open(const char *owner)
{
#ifdef __linux__
	int fd = inotify_init1(IN_CLOEXEC);

	if (fd >= 0 && inotify_add_watch(fd, owner, IN_MOVED_TO | IN_CLOSE_WRITE) < 0) {
		close(fd);
		fd = -1;
	}
	return fd;
#else
	int kq = kqueue(), dir = open(owner, O_RDONLY | O_CLOEXEC);
	struct kevent ev;

	if (kq < 0 || dir < 0) {
		if (kq >= 0) close(kq);
		if (dir >= 0) close(dir);
		return -1;
	}
	EV_SET(&ev, dir, EVFILT_VNODE, EV_ADD | EV_CLEAR, NOTE_WRITE, 0, NULL);
	if (kevent(kq, &ev, 1, NULL, 0, NULL) < 0) {
		close(kq);
		close(dir);
		return -1;
	}
	g_dirfd = dir;
	return kq;
#endif
}

static void watch_close(int fd)
{
	close(fd);
#ifndef __linux__
	if (g_dirfd >= 0) close(g_dirfd);
	g_dirfd = -1;
#endif
}

/* The next change in the folder, whenever it comes */
static bool watch_wait(int fd)
{
#ifdef __linux__
	char ev[1024];
	struct pollfd p = { fd, POLLIN, 0 };

	if (poll(&p, 1, -1) < 0 && errno != EINTR) return false;
	while (read(fd, ev, sizeof ev) < 0 && errno == EINTR) { }
	return true;
#else
	struct kevent got;

	return kevent(fd, NULL, 0, &got, 1, NULL) >= 0 || errno == EINTR;
#endif
}

static unsigned g_last_id;

bool gb_bind(const char *gadget, const char *udc, const char *owner, bool on,
             void (*say)(const char *fmt, const char *arg))
{
	char path[300];
	gb_state st;
	unsigned id;
	bool late_said = false, ok;
	int w, fd;

	if (!owner) {
		snprintf(path, sizeof path, "%s/UDC", gadget);
		if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) return false;
		ok = on ? write(fd, udc, strlen(udc)) == (ssize_t)strlen(udc) : write(fd, "\n", 1) == 1;
		close(fd);
		return ok;
	}
	/* The watch first, so the answer cannot come between the ask and it */
	if ((w = watch_open(owner)) < 0) {
		say("usbdrive: the link's owner cannot be followed (%s): nothing asked\n", strerror(errno));
		return false;
	}
	if (!read_state(owner, &st)) {
		say("usbdrive: no state from the link's owner%s: nothing asked\n", "");
		watch_close(w);
		return false;
	}
	id = st.done >= g_last_id ? st.done + 1 : g_last_id + 1;
	g_last_id = id;
	if (!ask(owner, on ? "on" : "off", st.plug, id)) {
		say("usbdrive: the link's owner could not be asked (%s)\n", strerror(errno));
		watch_close(w);
		return false;
	}
	say(on ? "usbdrive: the gadget's bind asked of the link's owner%s\n"
	       : "usbdrive: the gadget's unbind asked of the link's owner%s\n", "");
	for (;;) {
		if (read_state(owner, &st) && st.done == id) break;
		if (st.late && !late_said) {
			say("usbdrive: the controller did not answer the link's owner (its %s job): waiting\n", st.job);
			late_said = true;
		}
		if (!watch_wait(w)) {
			say("usbdrive: the link's owner can no longer be followed (%s)\n", strerror(errno));
			watch_close(w);
			return false;
		}
	}
	watch_close(w);
	if (st.result != 1)
		say(on ? "usbdrive: the link's owner did not bind the gadget%s\n"
		       : "usbdrive: the link's owner did not let the gadget go%s\n", "");
	return st.result == 1;
}
