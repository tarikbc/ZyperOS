/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See linkio.h. */
#include "linkio.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* A line into the kernel's log. Async-signal-safe: a job's child says its
 * writes with it too. */
static void say(const char *kmsg, const char *text)
{
	int fd = open(kmsg, O_WRONLY | O_APPEND | O_CLOEXEC);

	if (fd >= 0) {
		if (write(fd, text, strlen(text)) < 0) { /* nowhere to say so */ }
		close(fd);
	}
}

static void sayf(const ul_io *io, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void sayf(const ul_io *io, const char *fmt, ...)
{
	char line[400];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	say(io->c.kmsg, line);
}

/* A small file's first line, its end off; -1 unread */
static int read_small(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	out[0] = '\0';
	if (fd < 0)
		return -1;
	got = read(fd, out, n - 1);
	close(fd);
	if (got < 0)
		return -1;
	out[got] = '\0';
	out[strcspn(out, "\n")] = '\0';
	return 0;
}

/* One of the run directory's files, read whole if it is the running user's
 * own regular file of a few bytes, never through a link; -1 for none or not
 * that */
static int read_own(const ul_io *io, const char *name, char *out, size_t n)
{
	char path[600];
	struct stat st;
	ssize_t got;
	int fd;

	out[0] = '\0';
	snprintf(path, sizeof path, "%s/%s", io->c.run_dir, name);
	fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return -1;
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
	    st.st_size >= (off_t)n) {
		close(fd);
		return -1;
	}
	got = read(fd, out, n - 1);
	close(fd);
	out[got > 0 ? got : 0] = '\0';
	return 0;
}

static int read_online(const ul_io *io)
{
	char v[16];

	if (read_small(io->c.online, v, sizeof v) < 0)
		return -1;
	return !strcmp(v, "1") ? 1 : !strcmp(v, "0") ? 0 : -1;
}

/* The gadget's UDC file: 1 when it names a controller. Only read with no job
 * running: a read waits on the lock a hung write holds. */
static int read_bound(const ul_io *io)
{
	char v[64];

	if (read_small(io->udc_file, v, sizeof v) < 0)
		return -1;
	return v[0] != '\0';
}

static int read_dev(const ul_io *io)
{
	char v[16];

	return read_own(io, "dev", v, sizeof v) == 0 && v[0] == '1';
}

/* The request, if there is one: read once and deleted. 1 with *r. A file
 * that is not one is deleted and said. Taken by a rename first, which is
 * one step: a request renamed in after it stays there for the next look.
 * Read, then deleted by its name, a request renamed in between the two was
 * deleted unread, and its asker waited for an answer that never came. */
static int take_request(ul_io *io, ul_req *r)
{
	char path[600], taken[620], text[64];
	int got;

	snprintf(path, sizeof path, "%s/linkreq", io->c.run_dir);
	snprintf(taken, sizeof taken, "%s/linkreq.taken", io->c.run_dir);
	if (rename(path, taken) < 0)
		return 0;
	got = read_own(io, "linkreq.taken", text, sizeof text);
	unlink(taken);
	if (got < 0 || !ul_parse(text, r)) {
		say(io->c.kmsg, "usbrole: a link request that says nothing it knows: left out\n");
		return 0;
	}
	return 1;
}

static void write_line(ul_io *io)
{
	char line[192], path[600], tmp[620];
	int fd, n;

	ul_line(&io->s, line, sizeof line);
	if (!strcmp(line, io->line))
		return;
	n = (int)strlen(line);
	snprintf(path, sizeof path, "%s/link", io->c.run_dir);
	snprintf(tmp, sizeof tmp, "%s/link.new", io->c.run_dir);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0)
		return;
	if (write(fd, line, (size_t)n) == n && rename(tmp, path) == 0)
		snprintf(io->line, sizeof io->line, "%s", line);
	close(fd);
}

/* ---- a job's child: async-signal-safe calls only -------------------- */

/* "<what> failed (errno N)" */
static void say_failed(const char *kmsg, const char *what, int err)
{
	char line[300], num[12];
	size_t n = strlen(what), d = 0;
	unsigned e = err < 0 ? 0u : (unsigned)err;

	if (n > sizeof line - 40)
		n = sizeof line - 40;
	memcpy(line, what, n);
	if (n && line[n - 1] == '\n')
		n--;
	memcpy(line + n, " failed (errno ", 15);
	n += 15;
	do { num[d++] = (char)('0' + e % 10); e /= 10; } while (e && d < sizeof num);
	while (d)
		line[n++] = num[--d];
	line[n++] = ')';
	line[n++] = '\n';
	line[n] = '\0';
	say(kmsg, line);
}

static int put(const char *kmsg, const char *what, const char *path, const char *text)
{
	int fd, err = 0;

	say(kmsg, what);
	if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) {
		err = errno;
	} else {
		if (write(fd, text, strlen(text)) < 0)
			err = errno;
		close(fd);
	}
	if (err)
		say_failed(kmsg, what, err);
	return !err;
}

/* ---- the loop's side ------------------------------------------------- */

static void launch(ul_io *io, const ul_step *st, unsigned now)
{
	char bind_say[400];
	int p[2];
	pid_t pid;

	if (st->bind && !io->udc[0]) {
		say(io->c.kmsg, "usbrole: no gadget controller to bind the gadget to\n");
		ul_job_end(&io->s, 0, read_bound(io), now);
		return;
	}
	snprintf(bind_say, sizeof bind_say, "usbrole: the gadget's UDC, bind %s\n", io->udc);
	if (pipe(p) < 0) {
		sayf(io, "usbrole: the link's %s left out: no pipe (%s)\n", ul_job_name(st->kind), strerror(errno));
		ul_job_end(&io->s, 0, read_bound(io), now);
		return;
	}
	pid = fork();
	if (pid < 0) {
		sayf(io, "usbrole: the link's %s left out: no process for it (%s)\n", ul_job_name(st->kind),
		     strerror(errno));
		close(p[0]);
		close(p[1]);
		ul_job_end(&io->s, 0, read_bound(io), now);
		return;
	}
	if (pid == 0) {
		char ok = 1;

		close(p[0]);
		if (st->unbind)
			ok = ok && put(io->c.kmsg, "usbrole: the gadget's UDC, unbind\n", io->udc_file, "\n");
		if (st->bind)
			ok = ok && put(io->c.kmsg, bind_say, io->udc_file, io->udc);
		if (st->reconnect) {
			ok = ok && put(io->c.kmsg, "usbrole: soft_connect disconnect\n", io->soft, "disconnect");
			if (ok) {
				struct timespec gap = { 0, (long)UL_RECONNECT_MS * 1000000L };

				while (nanosleep(&gap, &gap) < 0 && errno == EINTR) { }
				ok = put(io->c.kmsg, "usbrole: soft_connect connect\n", io->soft, "connect");
			}
		}
		ok = ok ? 0 : 1;
		if (write(p[1], &ok, 1) < 0) { /* the loop takes no answer as a failure */ }
		_exit(0);
	}
	close(p[1]);
	fcntl(p[0], F_SETFD, FD_CLOEXEC);
	fcntl(p[0], F_SETFL, fcntl(p[0], F_GETFL) | O_NONBLOCK);
	io->job_fd = p[0];
}

/* A job's end, if it came: its byte (0 every write made), or the pipe shut
 * with none (the child gone without one: a failure) */
static void job_end(ul_io *io, unsigned now)
{
	char b;
	ssize_t got;
	int was = io->s.job;

	if (io->job_fd < 0)
		return;
	got = read(io->job_fd, &b, 1);
	if (got < 0 && (errno == EAGAIN || errno == EINTR))
		return;                         /* on its way still */
	close(io->job_fd);
	io->job_fd = -1;
	if (io->s.late)
		sayf(io, "usbrole: the controller answered after all (%s)\n", ul_job_name(was));
	ul_job_end(&io->s, got == 1 && b == 0, read_bound(io), now);
}

static void said(ul_io *io, int ev, unsigned now)
{
	if (ev & UL_EV_OUT)
		say(io->c.kmsg, "usbrole: the cable came out\n");
	if (ev & UL_EV_PLUG)
		sayf(io, "usbrole: power in: plug %u, the gadget bound to see what is on the cable\n", io->s.plug);
	if (ev & UL_EV_COMPUTER)
		sayf(io, "usbrole: a computer on the cable (it reset the bus in %u ms)\n", now - io->s.plug_at);
	if (ev & UL_EV_CHARGER)
		sayf(io, "usbrole: a charger on the cable (no reset in %u ms)\n", UL_PROBE_MS);
	if (ev & UL_EV_LATE)
		sayf(io, "usbrole: the controller did not answer (%s, %u.%u s): the link waits for it\n",
		     ul_job_name(io->s.job), UL_LATE_MS / 1000, UL_LATE_MS % 1000 / 100);
}

void ul_io_start(ul_io *io, const ul_cfg *c)
{
	DIR *d;
	struct dirent *e;
	char path[600], v[64];
	ul_req r;

	memset(io, 0, sizeof *io);
	io->c = *c;
	io->state_fd = io->job_fd = -1;
	if ((d = opendir(c->udc_class))) {
		while (!io->udc[0] && (e = readdir(d)))
			if (e->d_name[0] != '.' && strlen(e->d_name) < sizeof io->udc)
				snprintf(io->udc, sizeof io->udc, "%s", e->d_name);
		closedir(d);
	}
	snprintf(io->udc_file, sizeof io->udc_file, "%s/UDC", c->gadget);
	snprintf(io->soft, sizeof io->soft, "%s/%s/soft_connect", c->udc_class, io->udc);
	if (io->udc[0]) {
		snprintf(path, sizeof path, "%s/%s/state", c->udc_class, io->udc);
		if ((io->state_fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0 &&
		    read(io->state_fd, v, sizeof v) < 0) { /* armed all the same */ }
	}
	ul_init(&io->s, read_bound(io) == 1);
	sayf(io, "usbrole: the gadget's link is usbrole's alone (%s, on %s)\n", c->gadget,
	     io->udc[0] ? io->udc : "no controller");
	/* A request left from before this start: for a plug numbered by a
	 * usbrole that is gone, so never run; answered, so its asker waits on
	 * nothing */
	if (take_request(io, &r)) {
		io->s.done = r.id;
		io->s.result = UL_RES_FAILED;
		sayf(io, "usbrole: a link request from before this start (%s, %u): not run\n",
		     ul_verb_name(r.verb), r.id);
	}
	ul_io_look(io);
}

void ul_io_look(ul_io *io)
{
	unsigned now = io->c.now();
	ul_step st;
	ul_req r;
	int ev = UL_EV_NONE;

	job_end(io, now);
	ev |= ul_power(&io->s, read_online(io), now);
	if (io->state_fd >= 0) {
		char state[64];
		ssize_t got = pread(io->state_fd, state, sizeof state - 1, 0);

		if (got >= 0) {
			state[got] = '\0';
			state[strcspn(state, "\n")] = '\0';
			ev |= ul_udc(&io->s, state, now);
		}
	}
	ul_dev(&io->s, read_dev(io));
	if (take_request(io, &r)) {
		unsigned gone = ul_request(&io->s, &r);

		if (gone)
			sayf(io, "usbrole: link request %u left out: a later one (%s, %u) came before it ran\n",
			     gone, ul_verb_name(r.verb), r.id);
	}
	ev |= ul_tick(&io->s, now);
	said(io, ev, now);
	while (ul_next(&io->s, now, &st)) {
		if (st.answered && st.dropped)
			sayf(io, "usbrole: link request %u for a plug that has ended (now %u%s): not run\n",
			     st.answered, io->s.plug, io->s.power == 1 ? "" : ", no power");
		else if (st.answered && st.answer == UL_RES_FAILED)
			sayf(io, "usbrole: link request %u: nothing bound to reconnect\n", st.answered);
		if (st.kind != UL_JOB_NONE) {
			launch(io, &st, now);
			if (io->s.job != UL_JOB_NONE)
				break;
		}
	}
	write_line(io);
}

void ul_io_host(ul_io *io, int host)
{
	if (io->s.host == (host != 0))
		return;
	/* a plug it ends is said here, not as a cable that came out */
	ul_host(&io->s, host, io->c.now());
	say(io->c.kmsg, host ? "usbrole: the port is a host: the power on it is its own, no plug, and the "
	                       "gadget's link waits until it is a device again\n"
	                     : "usbrole: the port is a device again: the gadget's link follows the cable's power\n");
	ul_io_look(io);
}

int ul_io_fds(const ul_io *io, struct pollfd *p)
{
	int n = 0;

	if (io->state_fd >= 0)
		p[n++] = (struct pollfd){ .fd = io->state_fd, .events = POLLPRI };
	if (io->job_fd >= 0)
		p[n++] = (struct pollfd){ .fd = io->job_fd, .events = POLLIN };
	return n;
}

unsigned ul_io_wait(const ul_io *io)
{
	return ul_wait(&io->s, io->c.now());
}
