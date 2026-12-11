/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LINKOWNER_H
#define ZYPEROS_LINKOWNER_H

#include <stdbool.h>
#include <stddef.h>

/* The USB link's owner, where one program alone writes the controller.
 *
 * On a board whose usbrole defaults name the gadget (plastron's usbrole,
 * LINK_GADGET), usbrole is the only writer of the gadget's UDC file and of
 * the controller's soft_connect: it follows the cable's power all the time,
 * a game's too, checks each plug for a computer, and binds and lets go. Two
 * writers on one controller, each following the cable's power on its own
 * clock, met inside each other's writes: a connect on soft_connect landed in
 * the middle of a bind, which then failed with the controller left started
 * and no gadget data behind it (2026-12-05, a Brick that froze as the cable
 * went back in).
 *
 * The launcher (gadget.h, cablefresh.h, with an owner) and usbdrive ask it
 * through files in its own folder, root's alone:
 *
 *   link     its state, one line, written whole:
 *            plug=<n> peer=<none|probe|charger|computer> want=<off|on>
 *            bound=<0|1> job=<none|bind|unbind|rebind|reconnect> late=<0|1>
 *            done=<id> result=<none|done|failed> dev=<0|1>
 *   linkreq  a request, "<verb> <plug> <id>", written whole, which it reads
 *            once and deletes; verb on, off, fresh or reconnect; the plug
 *            the request is for (off: any); the id comes back in done=
 *   dev      Developer Mode, "1" or "0", kept
 *
 * Pure but for those files; the request and dev writes are async-signal-
 * safe, so a forked child (hwput.h) can make them. */

#define LINKOWNER_STATE "link"
#define LINKOWNER_REQ   "linkreq"
#define LINKOWNER_DEV   "dev"

enum { LINKOWNER_NONE, LINKOWNER_PROBE, LINKOWNER_CHARGER, LINKOWNER_COMPUTER };
enum { LINKOWNER_RESULT_NONE, LINKOWNER_RESULT_DONE, LINKOWNER_RESULT_FAILED };

typedef struct {
	unsigned plug;
	int      peer;          /* LINKOWNER_NONE .. LINKOWNER_COMPUTER */
	bool     want_on;
	bool     bound;
	char     job[12];       /* "none", "bind", "unbind", "rebind", "reconnect" */
	bool     late;
	unsigned done;
	int      result;        /* LINKOWNER_RESULT_* */
	bool     dev;
} linkowner_state;

/* One state line; false unless every field is there and makes sense
 * (unknown fields are passed over) */
bool linkowner_parse(const char *line, linkowner_state *st);

/* The owner's state from `dir`/link; false with no file or a bad line (no
 * owner yet: usbrole not started, or no link job on this board) */
bool linkowner_read(const char *dir, linkowner_state *st);

/* `dir`/linkreq, "<verb> <plug> <id>\n", written beside and renamed, so it
 * is read whole. Async-signal-safe. */
bool linkowner_request(const char *dir, const char *verb, unsigned plug, unsigned id);

/* The request's text into buf (for a job's step, hwput.h's whole write) */
void linkowner_request_text(char *buf, size_t n, const char *verb, unsigned plug, unsigned id);

/* `dir`/dev, "1\n" or "0\n", written beside and renamed, the folder made
 * first (0700) if the owner has not made it yet. Async-signal-safe. */
bool linkowner_dev(const char *dir, bool on);

/* The next id a writer asks with: above `last` (its own last one) and above
 * any the owner has said done, so an answer left from before this writer
 * started is never taken for its own */
unsigned linkowner_next_id(unsigned last, const linkowner_state *st, bool have_state);

#endif
