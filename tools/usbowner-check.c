/* SPDX-License-Identifier: GPL-3.0-only */
/* Only the link's owner writes the USB controller, where the board gives it
 * one (the TrimUI Brick, the Smart Pro: plastron's usbrole with LINK_GADGET):
 *
 *     make check-usbowner
 *
 *   - the launcher's link (src/gadget.c with an owner, src/cablefresh.c),
 *     with the Brick's settings, on a folder of fake files: every bind,
 *     unbind and fresh link a request "<verb> <plug> <id>" written whole in
 *     the owner's linkreq, never a write to the gadget's UDC file or to
 *     soft_connect; each end said as before once the owner's state line
 *     names its id as done; after_bind on a bind or a fresh one that is
 *     done; the retry rule after a bind that failed; an answer left from
 *     before this launcher never taken for its own; a late job said, and
 *     its end; nothing asked with no owner; File Transfer's fresh link a
 *     "reconnect" request, then "wire: the cable connection made fresh"
 *   - usbdrive's binds (plastron's usbdrive, gbind.c) with an owner: "off"
 *     and "on" asked, each waited for until the owner says done, the UDC
 *     file never written; a failed answer is a failed bind; no owner's
 *     state, nothing asked; and with no owner (the Pixel 2), the UDC file
 *     written as before. */
#include "../src/cablefresh.h"
#include "../src/gadget.h"
#include "../src/hwput.h"
#include "../src/linkowner.h"
#include "../src/linksteps.h"
#include "../plastron/buildroot/package/usbdrive/src/gbind.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
	               printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } \
} while (0)

static char g_dir[64], g_log[128], g_owner[128], g_udc[128], g_net[128], g_gudc[128], g_sc[160];

static void nap(unsigned ms)
{
	struct timespec t = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000L };

	while (nanosleep(&t, &t) < 0 && errno == EINTR) { }
}

static void put_file(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);

	if (fd < 0) { perror(path); exit(1); }
	if (write(fd, text, strlen(text)) < 0) perror(path);
	close(fd);
}

static void read_file(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY);
	ssize_t got = fd >= 0 ? read(fd, buf, n - 1) : -1;

	if (fd >= 0) close(fd);
	buf[got > 0 ? got : 0] = '\0';
}

/* The whole log so far has `text` */
static bool log_has(const char *text)
{
	static char all[1 << 16];

	fflush(stderr);
	read_file(g_log, all, sizeof all);
	return strstr(all, text) != NULL;
}

/* How often `text` is in the log */
static int log_count(const char *text)
{
	static char all[1 << 16];
	int n = 0;

	fflush(stderr);
	read_file(g_log, all, sizeof all);
	for (const char *p = all; (p = strstr(p, text)); p += strlen(text)) n++;
	return n;
}

/* The fake clock the gadget's retry rule reads */
static unsigned g_now = 1000;
static unsigned fake_now(void) { return g_now; }

static int g_after;
static void after_bind(void) { g_after++; }

/* The owner's state line, as usbrole writes it (linkowner.h) */
static void owner_says(unsigned plug, const char *peer, const char *want, int bound, const char *job, int late,
                       unsigned done, const char *result)
{
	char path[200], tmp[210], line[256];

	snprintf(line, sizeof line, "plug=%u peer=%s want=%s bound=%d job=%s late=%d done=%u result=%s dev=0\n",
	         plug, peer, want, bound, job, late, done, result);
	snprintf(path, sizeof path, "%s/" LINKOWNER_STATE, g_owner);
	snprintf(tmp, sizeof tmp, "%s.new", path);
	put_file(tmp, line);
	rename(tmp, path);
}

/* The request waiting for the owner, taken as usbrole takes it (renamed
 * aside, then read and removed), "" none: a request renamed in after the
 * take stays for the next one */
static void take_request(char *buf, size_t n)
{
	char path[200], taken[220];

	snprintf(path, sizeof path, "%s/" LINKOWNER_REQ, g_owner);
	snprintf(taken, sizeof taken, "%s.taken", path);
	buf[0] = '\0';
	if (rename(path, taken) < 0) return;
	read_file(taken, buf, n);
	unlink(taken);
}

/* Nothing written where only the owner writes */
static void nothing_written(const char *when)
{
	char a[64], b[64];

	read_file(g_gudc, a, sizeof a);
	read_file(g_sc, b, sizeof b);
	CHECK(!a[0], "%s: the launcher wrote \"%s\" to the gadget's UDC file", when, a);
	CHECK(!b[0], "%s: the launcher wrote \"%s\" to soft_connect", when, b);
}

static void wait_child(void)
{
	for (int i = 0; i < 300 && hwput_busy(); i++) nap(10);
}

static void check_launcher(void)
{
	char req[64];
	int was;

	printf("  the launcher's link with an owner: requests, never the controller's files\n");
	gadget_init(&(gadget_cfg){ g_udc, NULL, g_gudc, g_net, "usb0", "10.42.0.2", false,
	                           after_bind, fake_now, g_owner });

	/* No owner yet (usbrole not started): nothing asked, no link */
	CHECK(!gadget_link(1), "no owner's state, and the link said on");
	take_request(req, sizeof req);
	CHECK(!req[0], "a request \"%s\" with no owner's state", req);
	CHECK(log_has("usb: no state from the link's owner: nothing asked of it"), "no owner not said");

	/* An answer from before this launcher (done=50) is not its own */
	owner_says(1, "computer", "off", 1, "none", 0, 50, "done");
	CHECK(gadget_link(1), "a computer's link asked on and not answered on");
	take_request(req, sizeof req);
	CHECK(!strcmp(req, "on 1 51\n"), "the first request \"%s\", not \"on 1 51\" (above the owner's done=50)", req);
	CHECK(gadget_link(-1), "a bind on its way answered off");
	gadget_pump();
	CHECK(!log_has("usb: the link to the computer is on"), "the end said before the owner said done");
	was = g_after;
	owner_says(1, "computer", "on", 1, "none", 0, 51, "done");
	gadget_pump();
	CHECK(log_has("usb: the link to the computer is on (udc)"), "the bind's end not said at done=51");
	CHECK(g_after == was + 1, "after_bind ran %d times at a done bind", g_after - was);
	CHECK(gadget_idle(), "not idle once the owner said done");
	CHECK(gadget_link(1), "a held link said off");
	take_request(req, sizeof req);
	CHECK(!req[0], "a request \"%s\" for a link held already", req);
	nothing_written("on");

	/* Off: the end said at its done */
	CHECK(!gadget_link(0), "off answered on");
	take_request(req, sizeof req);
	CHECK(!strcmp(req, "off 1 52\n"), "off: \"%s\"", req);
	owner_says(1, "computer", "off", 0, "none", 0, 52, "done");
	was = g_after;
	gadget_pump();
	CHECK(log_has("usb: the link to the computer is off: charging only"), "the unbind's end not said");
	CHECK(g_after == was, "after_bind ran at an unbind");
	nothing_written("off");

	/* A failed bind: said, and not asked again within the retry time */
	gadget_link(1);
	take_request(req, sizeof req);
	CHECK(!strcmp(req, "on 1 53\n"), "on again: \"%s\"", req);
	owner_says(1, "computer", "off", 0, "none", 0, 53, "failed");
	gadget_pump();
	CHECK(log_has("usb: the link to the computer did not come on: again in 5 s at most"), "a failed bind not said");
	gadget_link(1);
	take_request(req, sizeof req);
	CHECK(!req[0], "asked again at once after a failed bind: \"%s\"", req);
	g_now += GADGET_RETRY_MS + 1;
	gadget_pump();
	take_request(req, sizeof req);
	CHECK(!strcmp(req, "on 1 54\n"), "not asked again after the retry time: \"%s\"", req);

	/* A late job: said once, and its end */
	owner_says(1, "computer", "off", 0, "bind", 1, 53, "failed");
	gadget_pump();
	gadget_pump();
	CHECK(log_count("usb: the controller did not answer (on, its owner's bind job") == 1,
	      "a late job said %d times", log_count("usb: the controller did not answer (on, its owner's bind job"));
	owner_says(1, "computer", "on", 1, "none", 0, 54, "done");
	gadget_pump();
	CHECK(log_has("usb: the controller answered after all (on)"), "a late job's end not said");

	/* Fresh: unbind and bind by the owner, after_bind at its done */
	gadget_link(2);
	take_request(req, sizeof req);
	CHECK(!strcmp(req, "fresh 1 55\n"), "fresh: \"%s\"", req);
	was = g_after;
	owner_says(1, "computer", "on", 1, "none", 0, 55, "done");
	gadget_pump();
	CHECK(log_has("usb: the link to the computer is on, fresh (udc)"), "the fresh bind's end not said");
	CHECK(g_after == was + 1, "after_bind ran %d times at a done fresh bind", g_after - was);

	/* File Transfer's fresh link: a link not whole is made fresh by the
	 * owner ("reconnect"), the request written by the job's child */
	g_now += LINK_FRESH_MS + 1;
	gadget_fresh();
	wait_child();
	gadget_pump();
	take_request(req, sizeof req);
	CHECK(!strcmp(req, "reconnect 1 56\n"), "the fresh link's request: \"%s\"", req);
	CHECK(log_has("usb: a fresh link asked of the link's owner"), "the fresh link's request not said");
	CHECK(!log_has("wire: the cable connection made fresh"), "made fresh said before the owner said done");
	owner_says(1, "computer", "on", 1, "none", 0, 56, "done");
	gadget_pump();
	CHECK(log_has("wire: the cable connection made fresh"), "the fresh link's end not said at done");
	nothing_written("the fresh link");
}

/* ---- usbdrive's binds -------------------------------------------------- */

/* The fake owner: takes each request, says it done (or failed), writes what
 * it took into g_took */
static char g_took[256];
static volatile int g_answer_failed, g_fake_on;
static void *fake_owner(void *arg)
{
	(void)arg;
	while (g_fake_on) {
		char req[64], verb[16];
		unsigned plug, id;

		take_request(req, sizeof req);
		if (req[0] && sscanf(req, "%15s %u %u", verb, &plug, &id) == 3) {
			strncat(g_took, req, sizeof g_took - strlen(g_took) - 1);
			nap(30);                   /* a write takes a moment */
			owner_says(plug, "computer", strcmp(verb, "off") ? "on" : "off", strcmp(verb, "off") != 0,
			           "none", 0, id, g_answer_failed ? "failed" : "done");
		}
		nap(5);
	}
	return NULL;
}

static void say(const char *fmt, const char *arg) { fprintf(stderr, fmt, arg ? arg : ""); }

static void check_usbdrive(void)
{
	char gadget[160], udcfile[200], got[64];
	pthread_t t;

	printf("  usbdrive's binds with an owner: asked and waited for, the UDC file never written\n");
	snprintf(gadget, sizeof gadget, "%s/gadget", g_dir);
	snprintf(udcfile, sizeof udcfile, "%s/UDC", gadget);
	mkdir(gadget, 0700);
	put_file(udcfile, "");

	/* No owner's state: nothing asked */
	{
		char path[200];

		snprintf(path, sizeof path, "%s/" LINKOWNER_STATE, g_owner);
		unlink(path);
	}
	CHECK(!gb_bind(gadget, "fake.udc", g_owner, true, say), "a bind with no owner's state said done");
	read_file(udcfile, got, sizeof got);
	CHECK(!got[0], "no owner's state, and the UDC file written \"%s\"", got);

	owner_says(2, "computer", "off", 1, "none", 0, 7, "done");
	g_fake_on = 1;
	pthread_create(&t, NULL, fake_owner, NULL);
	CHECK(gb_bind(gadget, "fake.udc", g_owner, false, say), "the unbind not done");
	CHECK(gb_bind(gadget, "fake.udc", g_owner, true, say), "the bind not done");
	CHECK(!strcmp(g_took, "off 2 8\non 2 9\n"), "the owner took \"%s\", not \"off 2 8\\non 2 9\\n\"", g_took);
	g_answer_failed = 1;
	CHECK(!gb_bind(gadget, "fake.udc", g_owner, true, say), "a failed answer read as done");
	CHECK(log_has("usbdrive: the link's owner did not bind the gadget"), "a failed bind not said");
	g_fake_on = 0;
	pthread_join(t, NULL);
	read_file(udcfile, got, sizeof got);
	CHECK(!got[0], "usbdrive wrote \"%s\" to the UDC file, the owner's", got);

	/* No owner (the Pixel 2): the UDC file written here, as before */
	CHECK(gb_bind(gadget, "fake.udc", NULL, true, say), "with no owner, the bind failed");
	read_file(udcfile, got, sizeof got);
	CHECK(!strcmp(got, "fake.udc"), "with no owner, the UDC file has \"%s\"", got);
}

int main(void)
{
	char path[200];

	snprintf(g_dir, sizeof g_dir, "/tmp/usbowner-check-XXXXXX");
	if (!mkdtemp(g_dir)) { perror("mkdtemp"); return 1; }
	snprintf(g_log, sizeof g_log, "%s/zyperos.log", g_dir);
	if (!freopen(g_log, "w", stderr)) { perror(g_log); return 1; }
	setvbuf(stderr, NULL, _IONBF, 0);
	snprintf(g_owner, sizeof g_owner, "%s/owner", g_dir);
	snprintf(g_udc, sizeof g_udc, "%s/udc", g_dir);
	snprintf(g_net, sizeof g_net, "%s/net", g_dir);
	snprintf(g_gudc, sizeof g_gudc, "%s/gadget-UDC", g_dir);   /* not beside "udc": a Mac's folders ignore case */
	snprintf(g_sc, sizeof g_sc, "%s/soft_connect", g_udc);
	mkdir(g_owner, 0700);
	mkdir(g_udc, 0700);
	mkdir(g_net, 0700);
	snprintf(path, sizeof path, "%s/usb0", g_net);
	mkdir(path, 0700);
	snprintf(path, sizeof path, "%s/usb0/carrier", g_net);
	put_file(path, "0\n");
	snprintf(path, sizeof path, "%s/state", g_udc);
	put_file(path, "configured\n");
	put_file(g_gudc, "");
	put_file(g_sc, "");

	check_launcher();
	check_usbdrive();

	printf("usbowner: %d failed (the log: %s)\n", fails, g_log);
	return fails ? 1 : 0;
}
