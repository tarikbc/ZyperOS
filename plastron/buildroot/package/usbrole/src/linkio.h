/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The gadget's link, where usbrole is its one owner: the files (link.h has
 * the rules and why).
 *
 * In usbrole's run directory, root's own (/run/usbrole):
 *
 *   link     the state, usbrole's alone, written whole (beside, then
 *            renamed) whenever a field changes, one line:
 *            plug=<n> peer=<none|probe|charger|computer> want=<off|on>
 *            bound=<0|1> job=<none|bind|unbind|rebind|reconnect> late=<0|1>
 *            done=<id> result=<none|done|failed> dev=<0|1>
 *   linkreq  a request, written whole by ZyperOS or usbdrive, read once and
 *            deleted here: "<verb> <plug> <id>", verb on, off, fresh or
 *            reconnect; its id comes back in done= when it has been handled
 *            (a later request before it ran takes its place, and the earlier
 *            one is never answered); one there as usbrole starts is from
 *            before it and is answered as failed, never run
 *   dev      Developer Mode, "1" or "0", kept: ZyperOS writes it when the
 *            setting changes, and a development image's usbgadget at boot
 *
 * Every write to the gadget's UDC file and to the controller's soft_connect
 * is made here, in a child, one job at a time, each said in the kernel's log
 * just before it ("usbrole: the gadget's UDC, bind 5100000.udc-controller"),
 * so a write that hangs names itself; the loop is never held by one. Its end
 * comes back through a pipe the loop polls.
 *
 * The paths come in a ul_cfg, so tests/link-check.c runs all of it on a tree
 * of its own; "root's own" is the running user's (root in usbrole). */
#ifndef USBROLE_LINKIO_H
#define USBROLE_LINKIO_H

#include <poll.h>

#include "link.h"

typedef struct {
	const char *run_dir;     /* link, linkreq, dev */
	const char *gadget;      /* the gadget's configfs folder (LINK_GADGET) */
	const char *udc_class;   /* /sys/class/udc: its first controller */
	const char *online;      /* the cable's power: the supply's "online" */
	const char *kmsg;        /* the log: /dev/kmsg */
	unsigned  (*now)(void);  /* milliseconds, a monotonic clock */
} ul_cfg;

typedef struct {
	ul_cfg   c;
	ul_state s;
	char     udc[256];        /* the controller's name, "" for none */
	char     udc_file[600];   /* the gadget's UDC */
	char     soft[600];       /* the controller's soft_connect */
	int      state_fd;        /* the controller's state, its changes polled */
	int      job_fd;          /* the job's end, -1 with none */
	char     line[192];       /* the state line as last written */
} ul_io;

/* The link's files and its first look */
void ul_io_start(ul_io *io, const ul_cfg *c);

/* Everything looked at again: a job's end, the power, the controller's
 * state, Developer Mode, a request, the clock; the next write started; the
 * state line written when it changed. At every event, and at ul_io_wait. */
void ul_io_look(ul_io *io);

/* The port's role as usbrole sets it (1 a host, 0 a device), said in the
 * log when it changes, and looked at again at once: to host lets the gadget
 * go (link.h) */
void ul_io_host(ul_io *io, int host);

/* The files to poll (into p, at most 2): the controller's state (POLLPRI)
 * and a job's end (POLLIN). How many. */
int ul_io_fds(const ul_io *io, struct pollfd *p);

/* Milliseconds until the clock matters, 0 for never */
unsigned ul_io_wait(const ul_io *io);

#endif
