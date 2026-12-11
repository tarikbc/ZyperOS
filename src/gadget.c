/* SPDX-License-Identifier: GPL-3.0-only */
/* See gadget.h. */
#include "gadget.h"

#include "cablefresh.h"
#include "hwput.h"
#include "linkowner.h"
#include "linksteps.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static gadget_cfg g;
static char       g_udc_dir[320], g_udc_name[128];

/* The job on its way, and what was asked since. J_RECONNECT: an owner's
 * fresh link, its request written, its end not said yet. */
enum { J_NONE, J_BIND, J_UNBIND, J_REBIND, J_FRESH, J_RECONNECT };
static int      g_job = J_NONE;
static int      g_want = -1;           /* -1 nothing, 0 off, 1 on, 2 off and on */
static bool     g_fresh;
static int      g_known = -1;          /* bound, as the last job or read left it */
static unsigned g_bound_at, g_fail_at;
static bool     g_failed;
static bool     g_before;
static bool     g_ours;                /* gadget_ours */

/* With an owner (linkowner.h): its last state line, the request on its way
 * (its id) and the last id asked with, and whether a late one was said */
static linkowner_state g_ost;
static bool     g_ost_ok;
static unsigned g_req_id, g_last_id;
static bool     g_late_said, g_none_said;

void gadget_test_before(bool on) { g_before = on; }

void gadget_init(const gadget_cfg *c)
{
	g = *c;
	g_udc_dir[0] = g_udc_name[0] = '\0';
	g_job = J_NONE;
	g_want = -1;
	g_fresh = g_failed = g_ours = false;
	g_known = -1;
	g_bound_at = g_fail_at = 0;
	memset(&g_ost, 0, sizeof g_ost);
	g_ost_ok = g_late_said = g_none_said = false;
	g_req_id = g_last_id = 0;
}

static unsigned now(void) { return g.now_ms ? g.now_ms() : 0; }

static bool read_small(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	buf[0] = '\0';
	if (fd < 0) return false;
	got = read(fd, buf, n - 1);
	close(fd);
	buf[got > 0 ? got : 0] = '\0';
	return true;
}

/* The gadget's UDC file: bound when it names a controller. False with no
 * gadget (plastron's S40usbgadget has not made it). Only read with no job
 * on its way: a read waits on the lock a hung write holds. */
static bool read_bound(bool *bound)
{
	char cur[64];

	if (!g.gadget_udc || !read_small(g.gadget_udc, cur, sizeof cur)) return false;
	*bound = cur[0] != '\0' && cur[0] != '\n';
	g_known = *bound;
	return true;
}

const char *gadget_udc_dir(void)
{
	DIR *d;
	struct dirent *e;

	if (g_udc_dir[0]) return g_udc_dir;
	if (g.udc) {
		const char *base = strrchr(g.udc, '/');

		snprintf(g_udc_dir, sizeof g_udc_dir, "%s", g.udc);
		snprintf(g_udc_name, sizeof g_udc_name, "%s", base ? base + 1 : g.udc);
		return g_udc_dir;
	}
	if (!g.udc_class || !(d = opendir(g.udc_class))) return NULL;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.') {
			/* a name cut short is no UDC to bind by: the next one */
			if (snprintf(g_udc_name, sizeof g_udc_name, "%s", e->d_name) >= (int)sizeof g_udc_name) {
				g_udc_name[0] = '\0';
				continue;
			}
			snprintf(g_udc_dir, sizeof g_udc_dir, "%s/%s", g.udc_class, e->d_name);
			break;
		}
	closedir(d);
	return g_udc_dir[0] ? g_udc_dir : NULL;
}

int gadget_configured(void)
{
	char path[360], state[64];
	const char *dir = gadget_udc_dir();

	if (!g.state_tells || !dir) return -1;
	snprintf(path, sizeof path, "%s/state", dir);
	if (!read_small(path, state, sizeof state)) return -1;
	return link_udc_configured(state);
}

static void finish(int kind, int r);

/* A bind, an unbind or both, in hwput's child, not waited for */
static void start_job(int kind, bool unbind, bool bind)
{
	char say_bind[200];
	hwput_step steps[2];
	int n = 0, r;

	if (bind && !gadget_udc_dir()) {
		fprintf(stderr, "usb: no controller for the link\n");
		return;
	}
	if (unbind) steps[n++] = (hwput_step){ "usb: the gadget's UDC, unbind", g.gadget_udc, "\n", 0, false };
	if (bind) {
		snprintf(say_bind, sizeof say_bind, "usb: the gadget's UDC, bind %s", g_udc_name);
		steps[n++] = (hwput_step){ say_bind, g.gadget_udc, g_udc_name, 0, false };
	}
	r = hwput_run(&(hwput_job){ bind ? "the gadget's bind" : "the gadget's unbind", NULL, NULL,
	                            steps, n }, g_before);
	if (r == HWPUT_STARTED) g_job = kind;
	else if (g_before) finish(kind, r);
}

/* A job's end, said */
static void finish(int kind, int r)
{
	bool b = false;

	switch (kind) {
	case J_BIND:
	case J_REBIND:
		if (r == HWPUT_DONE) {
			g_known = 1;
			g_bound_at = now() ? now() : 1;
			g_failed = false;
			fprintf(stderr, "usb: the link to the computer is on%s (%s)\n",
			        kind == J_REBIND ? ", fresh" : "", g_udc_name);
			if (g.after_bind) g.after_bind();
		} else {
			g_failed = true;
			g_fail_at = now();
			read_bound(&b);
			fprintf(stderr, "usb: the link to the computer did not come on: again in %u s at most\n",
			        GADGET_RETRY_MS / 1000);
		}
		break;
	case J_UNBIND:
		if (r == HWPUT_DONE) {
			g_known = 0;
			fprintf(stderr, "usb: the link to the computer is off: charging only\n");
		} else {
			read_bound(&b);
			fprintf(stderr, "usb: the link to the computer did not go off\n");
		}
		break;
	case J_RECONNECT:
		if (r == HWPUT_DONE)
			fprintf(stderr, "wire: the cable connection made fresh\n");
		else
			fprintf(stderr, "usb: the fresh link did not happen: its owner's writes failed\n");
		break;
	default:
		break;                       /* the fresh link's child said its own */
	}
}

/* ---- with an owner (linkowner.h) ------------------------------------- */

static const char *job_word(int kind)
{
	return kind == J_BIND ? "on" : kind == J_UNBIND ? "off" : kind == J_REBIND ? "fresh" : "reconnect";
}

/* The owner's state line, read again: false with none (not started yet, or
 * no link job on this board), said once */
static bool owner_look(void)
{
	g_ost_ok = linkowner_read(g.owner, &g_ost);
	if (g_ost_ok) {
		g_none_said = false;
		g_known = g_ost.bound;
	}
	return g_ost_ok;
}

/* A request for this plug, its end said when the owner names its id */
static void owner_ask(int kind)
{
	unsigned id = linkowner_next_id(g_last_id, &g_ost, g_ost_ok);

	g_last_id = id;
	if (!linkowner_request(g.owner, job_word(kind), g_ost.plug, id)) {
		fprintf(stderr, "usb: the link's owner could not be asked (%s, plug %u)\n", job_word(kind), g_ost.plug);
		finish(kind, HWPUT_FAILED);
		return;
	}
	fprintf(stderr, "usb: asked of the link's owner: %s (plug %u)\n", job_word(kind), g_ost.plug);
	g_job = kind;
	g_req_id = id;
	g_late_said = false;
}

static void owner_pump(void)
{
	bool ok = owner_look();

	gadget_udc_dir();                        /* its name, for the lines */

	if (g_job == J_FRESH) {
		/* the child asking the computer; its request written only if the
		 * computer did not answer (cablefresh.h) */
		int r = hwput_take();

		if (r < 0) {
			if (hwput_busy()) return;
			r = HWPUT_FAILED;
		}
		g_job = r == HWPUT_DONE ? J_RECONNECT : J_NONE;
		g_late_said = false;
	}
	if (g_job != J_NONE) {
		if (!ok) return;                    /* it answers when it is back */
		if (g_ost.done != g_req_id) {
			if (g_ost.late && !g_late_said) {
				fprintf(stderr, "usb: the controller did not answer (%s, its owner's %s job, 2.0 s): "
				        "carrying on without it\n", job_word(g_job), g_ost.job);
				g_late_said = true;
			}
			return;
		}
		if (g_late_said)
			fprintf(stderr, "usb: the controller answered after all (%s)\n", job_word(g_job));
		finish(g_job, g_ost.result == LINKOWNER_RESULT_DONE ? HWPUT_DONE : HWPUT_FAILED);
		g_job = J_NONE;
	}
	if (g_want >= 0) {
		if (!ok) {
			if (!g_none_said)
				fprintf(stderr, "usb: no state from the link's owner: nothing asked of it\n");
			g_none_said = true;
			g_want = -1;
			return;
		}
		if (g_want == 2) {
			g_want = -1;
			owner_ask(J_REBIND);
			return;
		}
		if (g_want == 1 && !(g_ost.bound && g_ost.want_on)) {
			if (g_failed && now() - g_fail_at < GADGET_RETRY_MS) return;
			g_want = -1;
			owner_ask(J_BIND);
			return;
		}
		if (g_want == 0 && (g_ost.bound || g_ost.want_on)) {
			g_want = -1;
			owner_ask(J_UNBIND);
			return;
		}
		g_want = -1;                         /* as asked already */
	}
	if (g_fresh) {
		const char *dir = gadget_udc_dir();
		unsigned id;

		g_fresh = false;
		if (!dir || !ok) return;
		id = linkowner_next_id(g_last_id, &g_ost, true);
		g_last_id = id;
		cable_fresh(&(cable_fresh_cfg){ dir, g.ifname, g.peer, g.state_tells,
		                                g_bound_at && now() - g_bound_at < LINK_FRESH_MS, g.net,
		                                g.owner, g_ost.plug, id });
		if (hwput_busy()) {
			g_job = J_FRESH;
			g_req_id = id;
		}
	}
}

static bool owner_link(int op)
{
	owner_pump();
	if (op < 0) {
		if (g_want == 0) return false;
		if (g_want >= 1) return true;
		if (g_job == J_BIND || g_job == J_REBIND) return true;
		if (g_job == J_UNBIND) return false;
		return g_ost_ok && g_ost.bound;
	}
	g_ours = op != 0;
	if (op == 1) {
		if (g_want < 0 && g_job == J_NONE) {
			if (!g_ost_ok) {                    /* no owner: no gadget */
				if (!g_none_said)
					fprintf(stderr, "usb: no state from the link's owner: nothing asked of it\n");
				g_none_said = true;
				g_ours = false;
				return false;
			}
			if (g_ost.bound && g_ost.want_on) return true;
		}
		if (g_want != 2) g_want = 1;
	} else if (op == 0) {
		g_want = 0;
	} else {
		g_want = 2;
	}
	owner_pump();
	return op != 0;
}

void gadget_pump(void)
{
	bool b;

	if (g.owner) {
		owner_pump();
		return;
	}
	if (g_job != J_NONE) {
		int r = hwput_take();

		if (r < 0) {
			if (hwput_busy()) return;        /* on its way still */
			r = HWPUT_FAILED;
		}
		finish(g_job, r);
		g_job = J_NONE;
	} else if (hwput_busy()) {
		return;
	}
	if (g_want >= 0) {
		if (!read_bound(&b)) {
			g_want = -1;                     /* no gadget to bind */
			return;
		}
		if (g_want == 2) {
			g_want = -1;
			start_job(J_REBIND, b, true);
			return;
		}
		if (g_want == 1 && !b) {
			if (g_failed && now() - g_fail_at < GADGET_RETRY_MS) return;
			g_want = -1;
			start_job(J_BIND, false, true);
			return;
		}
		if (g_want == 0 && b) {
			g_want = -1;
			start_job(J_UNBIND, true, false);
			return;
		}
		g_want = -1;                         /* as asked already */
	}
	if (g_fresh) {
		const char *dir = gadget_udc_dir();

		g_fresh = false;
		if (!dir) return;
		if (g_before) {
			char path[360];
			hwput_step steps[2];

			snprintf(path, sizeof path, "%s/soft_connect", dir);
			steps[0] = (hwput_step){ "usb: soft_connect disconnect", path, "disconnect", 300, false };
			steps[1] = (hwput_step){ "usb: soft_connect connect", path, "connect", 0, false };
			hwput_run(&(hwput_job){ "soft_connect", NULL, NULL, steps, 2 }, true);
			return;
		}
		cable_fresh(&(cable_fresh_cfg){ dir, g.ifname, g.peer, g.state_tells,
		                                g_bound_at && now() - g_bound_at < LINK_FRESH_MS, g.net,
		                                NULL, 0, 0 });
		if (hwput_busy()) g_job = J_FRESH;
	}
}

bool gadget_link(int op)
{
	bool b;

	if (g.owner) return owner_link(op);
	gadget_pump();
	if (op < 0) {
		if (g_want == 0) return false;
		if (g_want >= 1) return true;
		if (g_job == J_BIND || g_job == J_REBIND) return true;
		if (g_job == J_UNBIND) return false;
		if (hwput_busy()) return g_known == 1;
		return read_bound(&b) && b;
	}
	g_ours = op != 0;
	if (op == 1) {
		if (g_want < 0 && g_job == J_NONE && !hwput_busy()) {
			if (!read_bound(&b)) {                  /* no gadget */
				g_ours = false;
				return false;
			}
			if (b) return true;
		}
		if (g_want != 2) g_want = 1;
	} else if (op == 0) {
		g_want = 0;
	} else {
		g_want = 2;
	}
	gadget_pump();
	return op != 0;
}

void gadget_fresh(void)
{
	g_fresh = true;
	gadget_pump();
}

bool gadget_idle(void)
{
	return g_want < 0 && !g_fresh && g_job == J_NONE && !hwput_busy();
}

bool gadget_ours(void)
{
	return g_ours;
}
