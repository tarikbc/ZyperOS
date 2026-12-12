/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The gadget's link with usbrole its one owner (src/link.h, src/linkio.h),
 * replayed. The rules alone: a computer's plug, a charger's, a pull, a
 * replug while a write runs, the player's answers, Developer Mode's replug
 * with nobody asking, usbdrive's off and on, a request for a plug that has
 * ended, a request that comes while a write runs (the last word wins), a
 * write that fails (never tried again on the rules' own) and one that hangs
 * (said late, never a second one beside it), the port a host (its own power
 * no plug, the gadget let go). Then the same on a tree of its
 * own, the files and the child as usbrole runs them: what is written to the
 * gadget's UDC and to soft_connect, in what order, the state line, the
 * request file read once and deleted, one from before the start answered and
 * not run.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/link.h"
#include "../src/linkio.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* ---- the rules ------------------------------------------------------- */

static ul_step next(ul_state *s, unsigned now)
{
	ul_step st;

	if (!ul_next(s, now, &st))
		memset(&st, 0, sizeof st);
	return st;
}

static int has(const ul_state *s, const char *field)
{
	char line[192];

	ul_line(s, line, sizeof line);
	return strstr(line, field) != NULL;
}

static void computer_plug(void)
{
	ul_state s;
	ul_step st;

	ul_init(&s, 0);
	CHECK(ul_power(&s, 0, 0) == UL_EV_NONE, "no power at the start is no plug");
	CHECK(has(&s, "plug=0 peer=none want=off bound=0 job=none"), "the line before any plug");
	CHECK(ul_power(&s, 1, 100) == UL_EV_PLUG && s.plug == 1, "power in is plug 1");
	st = next(&s, 100);
	CHECK(st.kind == UL_JOB_BIND && st.bind && !st.unbind && st.id == 0, "the probe binds");
	CHECK(next(&s, 100).kind == UL_JOB_NONE, "no second job while one runs");
	CHECK(ul_udc(&s, "configured", 120) == UL_EV_COMPUTER, "a host's state during the probe is a computer");
	ul_job_end(&s, 1, 1, 130);
	CHECK(s.peer == UL_PEER_COMPUTER && s.bound, "a computer's plug stays bound");
	CHECK(next(&s, 200).kind == UL_JOB_NONE, "nothing to write for a computer waiting for the player");
	CHECK(ul_tick(&s, 9000) == UL_EV_NONE, "a computer is never taken for a charger later");
	CHECK(has(&s, "plug=1 peer=computer want=off bound=1 job=none late=0 done=0 result=none dev=0"),
	      "the line for a computer waiting for the player");
	/* the player: File Transfer */
	ul_request(&s, &(ul_req){ UL_REQ_ON, 1, 5 });
	st = next(&s, 300);
	CHECK(st.kind == UL_JOB_NONE && st.answered == 5 && st.answer == UL_RES_DONE, "on, bound already: done at once");
	CHECK(has(&s, "want=on") && has(&s, "done=5 result=done"), "held, and answered");
	/* the cable out */
	CHECK(ul_power(&s, 0, 400) == UL_EV_OUT, "power out ends the plug");
	st = next(&s, 400);
	CHECK(st.kind == UL_JOB_UNBIND && st.id == 0, "power out lets the gadget go, held or not");
	ul_job_end(&s, 1, 0, 410);
	CHECK(has(&s, "peer=none want=off bound=0"), "the line after the cable came out");
}

static void charger_plug(void)
{
	ul_state s;

	ul_init(&s, 0);
	ul_power(&s, 1, 1000);
	CHECK(next(&s, 1000).kind == UL_JOB_BIND, "a charger's plug is probed too");
	CHECK(ul_wait(&s, 1000) == UL_LATE_MS, "a job's lateness is the only clock while it runs");
	ul_job_end(&s, 1, 1, 1050);
	CHECK(ul_wait(&s, 1050) == UL_PROBE_MS, "the probe's time starts at its bind's end");
	CHECK(ul_udc(&s, "not attached", 2000) == UL_EV_NONE, "not attached is no computer");
	CHECK(ul_udc(&s, "suspended", 2000) == UL_EV_NONE, "suspended is no computer");
	CHECK(ul_tick(&s, 1050 + UL_PROBE_MS - 1) == UL_EV_NONE, "not a charger before the probe's time");
	CHECK(ul_tick(&s, 1050 + UL_PROBE_MS) == UL_EV_CHARGER, "a charger at the probe's time");
	CHECK(next(&s, 4100).kind == UL_JOB_UNBIND, "a charger's plug lets the gadget go");
	ul_job_end(&s, 1, 0, 4110);
	CHECK(has(&s, "peer=charger want=off bound=0"), "the line for a charger");
	CHECK(ul_udc(&s, "configured", 5000) == UL_EV_NONE, "the probe is over: a stale state says nothing");
	CHECK(next(&s, 5000).kind == UL_JOB_NONE, "nothing more for a charger");
}

static void replug_during_a_write(void)
{
	ul_state s;

	ul_init(&s, 0);
	ul_power(&s, 1, 0);
	CHECK(next(&s, 0).kind == UL_JOB_BIND, "plug 1 binds");
	ul_power(&s, 0, 20);
	ul_power(&s, 1, 40);
	CHECK(s.plug == 2 && s.peer == UL_PEER_PROBE, "out and in again while the bind runs is plug 2");
	CHECK(next(&s, 40).kind == UL_JOB_NONE, "plug 2 waits for plug 1's bind");
	ul_job_end(&s, 1, 1, 60);
	CHECK(s.probe_timing && s.probe_at == 60, "plug 2's probe counts from the bind's end");
	CHECK(next(&s, 60).kind == UL_JOB_NONE, "bound already for plug 2's probe");
	CHECK(ul_udc(&s, "configured", 500) == UL_EV_COMPUTER, "a computer on plug 2");
}

static void quick_pull(void)
{
	ul_state s;

	ul_init(&s, 0);
	ul_power(&s, 1, 0);
	next(&s, 0);
	ul_job_end(&s, 1, 1, 10);
	ul_udc(&s, "configured", 300);
	ul_request(&s, &(ul_req){ UL_REQ_ON, 1, 1 });
	next(&s, 310);
	ul_power(&s, 0, 400);
	ul_power(&s, 1, 450);
	CHECK(s.plug == 2 && s.hold == 0, "a quick replug is a new plug, its hold gone");
	CHECK(next(&s, 450).kind == UL_JOB_NONE && s.bound && s.probe_timing,
	      "out and in with no look between: still bound, the new plug's probe counts from now");
	/* with a look between, the pull's unbind comes first */
	ul_power(&s, 0, 500);
	CHECK(next(&s, 500).kind == UL_JOB_UNBIND, "the pull lets it go");
	ul_power(&s, 1, 510);
	CHECK(next(&s, 510).kind == UL_JOB_NONE, "the replug waits for the unbind");
	ul_job_end(&s, 1, 0, 520);
	CHECK(s.plug == 3 && next(&s, 520).kind == UL_JOB_BIND, "then the new plug's probe binds afresh");
}

static void requests(void)
{
	ul_state s;
	ul_step st;

	ul_init(&s, 0);
	ul_power(&s, 1, 0);
	next(&s, 0);
	/* during the probe's bind: an on, then an off before it ran */
	CHECK(ul_request(&s, &(ul_req){ UL_REQ_ON, 1, 7 }) == 0, "nothing replaced");
	CHECK(ul_request(&s, &(ul_req){ UL_REQ_OFF, 1, 8 }) == 7, "a later request replaces one that waits");
	ul_job_end(&s, 1, 1, 30);
	st = next(&s, 30);
	CHECK(st.kind == UL_JOB_UNBIND && st.id == 8, "the last word runs once the write before it ended");
	ul_job_end(&s, 1, 0, 40);
	CHECK(s.done == 8 && s.result == UL_RES_DONE, "answered with its id");
	CHECK(next(&s, 40).kind == UL_JOB_NONE, "let go by the player: the rules bind nothing more this plug");
	CHECK(ul_tick(&s, 40 + UL_PROBE_MS) == UL_EV_CHARGER,
	      "let go before any reset: a charger at the probe's time");
	/* a request for a plug that has ended */
	ul_request(&s, &(ul_req){ UL_REQ_ON, 7, 9 });
	st = next(&s, 50);
	CHECK(st.answered == 9 && st.answer == UL_RES_FAILED && st.dropped && st.kind == UL_JOB_NONE,
	      "on for another plug: answered failed, never run");
	ul_power(&s, 0, 60);
	ul_request(&s, &(ul_req){ UL_REQ_ON, 1, 10 });
	st = next(&s, 60);
	CHECK(st.answered == 10 && st.dropped, "on with no power: answered failed");
	ul_request(&s, &(ul_req){ UL_REQ_OFF, 0, 11 });
	st = next(&s, 70);
	CHECK(st.answered == 11 && st.answer == UL_RES_DONE, "off with any plug, nothing bound: done");
	/* fresh and reconnect */
	ul_power(&s, 1, 100);
	next(&s, 100);
	ul_job_end(&s, 1, 1, 110);
	ul_udc(&s, "configured", 200);
	ul_request(&s, &(ul_req){ UL_REQ_FRESH, 2, 12 });
	st = next(&s, 210);
	CHECK(st.kind == UL_JOB_REBIND && st.unbind && st.bind && st.id == 12, "fresh: unbind, then bind");
	ul_job_end(&s, 1, 1, 220);
	CHECK(has(&s, "want=on bound=1 job=none late=0 done=12 result=done"), "fresh holds the link");
	ul_request(&s, &(ul_req){ UL_REQ_RECONNECT, 2, 13 });
	st = next(&s, 230);
	CHECK(st.kind == UL_JOB_RECONNECT && st.reconnect && !st.bind && !st.unbind, "reconnect: soft_connect only");
	ul_job_end(&s, 1, 1, 560);
	CHECK(s.done == 13 && s.bound && s.hold == 1, "reconnect keeps the link and the hold");
	/* usbdrive: off, its configurations changed, on */
	ul_request(&s, &(ul_req){ UL_REQ_OFF, 2, 100 });
	CHECK(next(&s, 600).kind == UL_JOB_UNBIND, "usbdrive's off unbinds");
	ul_job_end(&s, 1, 0, 610);
	ul_request(&s, &(ul_req){ UL_REQ_ON, 2, 101 });
	st = next(&s, 620);
	CHECK(st.kind == UL_JOB_BIND && st.id == 101, "usbdrive's on binds again");
	ul_job_end(&s, 1, 1, 630);
	CHECK(has(&s, "want=on bound=1") && s.done == 101, "usbdrive's link held");
	/* reconnect with nothing bound */
	ul_request(&s, &(ul_req){ UL_REQ_OFF, 2, 102 });
	next(&s, 640);
	ul_job_end(&s, 1, 0, 650);
	ul_request(&s, &(ul_req){ UL_REQ_RECONNECT, 2, 103 });
	st = next(&s, 660);
	CHECK(st.answered == 103 && st.answer == UL_RES_FAILED && !st.dropped, "reconnect with nothing bound fails, no write");
}

static void developer_replug(void)
{
	ul_state s;

	ul_init(&s, 0);
	ul_dev(&s, 1);
	ul_power(&s, 1, 0);
	next(&s, 0);
	ul_job_end(&s, 1, 1, 10);
	ul_udc(&s, "configured", 400);
	CHECK(s.hold == 1 && has(&s, "want=on") && has(&s, "dev=1"), "Developer Mode holds a computer's plug, no request");
	/* the cable out and in while a game runs: nobody asks */
	ul_power(&s, 0, 1000);
	CHECK(next(&s, 1000).kind == UL_JOB_UNBIND, "the pull lets it go, Developer Mode too");
	ul_job_end(&s, 1, 0, 1010);
	ul_power(&s, 1, 5000);
	CHECK(next(&s, 5000).kind == UL_JOB_BIND, "the replug binds afresh");
	ul_job_end(&s, 1, 1, 5010);
	ul_udc(&s, "configured", 5400);
	CHECK(s.hold == 1 && s.bound && next(&s, 5400).kind == UL_JOB_NONE, "and keeps it for the computer");
	/* a charger in Developer Mode is still a charger */
	ul_power(&s, 0, 6000);
	next(&s, 6000);
	ul_job_end(&s, 1, 0, 6010);
	ul_power(&s, 1, 7000);
	next(&s, 7000);
	ul_job_end(&s, 1, 1, 7010);
	ul_tick(&s, 7010 + UL_PROBE_MS);
	CHECK(s.peer == UL_PEER_CHARGER && next(&s, 10100).kind == UL_JOB_UNBIND, "Developer Mode never holds a charger");
	/* turned on while a computer waits */
	ul_init(&s, 0);
	ul_power(&s, 1, 0);
	next(&s, 0);
	ul_job_end(&s, 1, 1, 10);
	ul_udc(&s, "configured", 300);
	CHECK(s.hold == 0, "no hold without Developer Mode");
	ul_dev(&s, 1);
	CHECK(s.hold == 1, "Developer Mode turned on holds the computer's plug");
}

static void failed_and_late(void)
{
	ul_state s;

	ul_init(&s, 0);
	ul_power(&s, 1, 0);
	next(&s, 0);
	ul_job_end(&s, 0, 0, 10);
	CHECK(s.stuck && next(&s, 20).kind == UL_JOB_NONE, "a failed bind is not tried again on the rules' own");
	CHECK(ul_tick(&s, 10 + UL_PROBE_MS) == UL_EV_CHARGER, "a probe whose bind failed ends as a charger");
	ul_request(&s, &(ul_req){ UL_REQ_ON, 1, 20 });
	CHECK(next(&s, 4000).kind == UL_JOB_BIND, "a request asks once more");
	CHECK(ul_tick(&s, 4000 + UL_LATE_MS - 1) == UL_EV_NONE, "not late before its time");
	CHECK(ul_tick(&s, 4000 + UL_LATE_MS) == UL_EV_LATE && s.late, "late at its time");
	CHECK(ul_tick(&s, 4000 + UL_LATE_MS + 500) == UL_EV_NONE, "late said once");
	CHECK(has(&s, "job=bind late=1"), "the line says the job and its lateness");
	CHECK(ul_wait(&s, 4000 + UL_LATE_MS + 500) == 0, "a late job sets no clock");
	ul_request(&s, &(ul_req){ UL_REQ_OFF, 1, 21 });
	CHECK(next(&s, 9000).kind == UL_JOB_NONE, "never a second write beside a hung one");
	ul_job_end(&s, 0, -1, 30000);
	CHECK(s.done == 20 && s.result == UL_RES_FAILED && !s.late, "the hung one's end, failed");
	CHECK(next(&s, 30000).kind == UL_JOB_NONE && s.done == 21, "then the off, bound not read: answered done");
}

/* The port a host (usbrole's role, the Brick's when a sink is on its CC):
 * the power on the cable is the port's own 5 V, no plug, and the gadget is
 * let go until the port is a device again */
static void host_port(void)
{
	ul_state s;
	ul_step st;

	ul_init(&s, 0);
	CHECK(ul_host(&s, 1, 0) == UL_EV_NONE, "a host with no plug in hand ends nothing");
	CHECK(ul_power(&s, 1, 10) == UL_EV_NONE && s.plug == 0, "the port's own power is no plug");
	CHECK(next(&s, 10).kind == UL_JOB_NONE, "nothing is bound for it");
	CHECK(ul_tick(&s, 10 + UL_PROBE_MS) == UL_EV_NONE && s.peer == UL_PEER_NONE, "and nothing is probed");
	ul_request(&s, &(ul_req){ UL_REQ_ON, 0, 30 });
	st = next(&s, 20);
	CHECK(st.kind == UL_JOB_NONE && st.answered == 30 && st.answer == UL_RES_FAILED && st.dropped,
	      "on while a host: failed, never run");
	ul_request(&s, &(ul_req){ UL_REQ_OFF, 0, 31 });
	st = next(&s, 30);
	CHECK(st.answered == 31 && st.answer == UL_RES_DONE, "off while a host: done, nothing bound");
	ul_dev(&s, 1);
	ul_power(&s, 1, 40);
	CHECK(next(&s, 40).kind == UL_JOB_NONE, "Developer Mode binds nothing on the port's own power");
	ul_dev(&s, 0);
	/* a device again with power on the cable: a plug (a charger after the adapter) */
	CHECK(ul_host(&s, 0, 100) == UL_EV_NONE, "to device ends nothing");
	CHECK(ul_power(&s, 1, 110) == UL_EV_PLUG && s.plug == 1, "power in on a device port is a plug again");
	CHECK(next(&s, 110).kind == UL_JOB_BIND, "and probed");
	ul_job_end(&s, 1, 1, 120);
	ul_udc(&s, "configured", 300);
	ul_request(&s, &(ul_req){ UL_REQ_ON, 1, 32 });
	next(&s, 310);
	CHECK(s.hold == 1 && s.bound, "a computer's plug held");
	/* to host with a plug in hand (usbrole's rule never hosts with power
	 * coming in; the link lets go all the same) */
	CHECK(ul_host(&s, 1, 400) == UL_EV_OUT && s.peer == UL_PEER_NONE && s.hold == 0, "to host ends the plug in hand");
	CHECK(next(&s, 400).kind == UL_JOB_UNBIND, "and lets the gadget go");
	ul_job_end(&s, 1, 0, 410);
	CHECK(ul_udc(&s, "configured", 420) == UL_EV_NONE, "no computer while a host");
	ul_request(&s, &(ul_req){ UL_REQ_FRESH, 1, 33 });
	st = next(&s, 430);
	CHECK(st.kind == UL_JOB_NONE && st.answered == 33 && st.answer == UL_RES_FAILED, "fresh for that plug: failed");
	CHECK(has(&s, "plug=1 peer=none want=off bound=0 job=none"), "the line while a host");
}

static void parse(void)
{
	ul_req r;

	CHECK(ul_parse("on 3 17\n", &r) && r.verb == UL_REQ_ON && r.plug == 3 && r.id == 17, "on");
	CHECK(ul_parse("off 0 1", &r) && r.verb == UL_REQ_OFF && r.plug == 0, "off for plug 0");
	CHECK(ul_parse("fresh 12 4000000000\n", &r) && r.verb == UL_REQ_FRESH && r.id == 4000000000u, "fresh, a big id");
	CHECK(ul_parse("reconnect 2 9\n", &r) && r.verb == UL_REQ_RECONNECT, "reconnect");
	CHECK(!ul_parse("on 3 0\n", &r), "an id of 0 is none");
	CHECK(!ul_parse("on 3\n", &r), "no id");
	CHECK(!ul_parse("bind 3 4\n", &r), "a verb it does not know");
	CHECK(!ul_parse("on 3 4 5\n", &r), "more than it knows");
	CHECK(!ul_parse("on -3 4\n", &r), "a plug that is no number");
	CHECK(!ul_parse("on 3 4\nx", &r), "a second line");
	CHECK(!ul_parse("", &r), "nothing");
}

/* ---- the files and the child ----------------------------------------- */

static char T[256];
static unsigned fake_now;
static unsigned clock_ms(void) { return fake_now; }

static void path(char *out, size_t n, const char *rel) { snprintf(out, n, "%s/%s", T, rel); }

/* A shell command, waited for: SIGCHLD back to its default around it, as
 * system() cannot wait for its child while it is ignored */
static int shell(const char *cmd)
{
	int r;

	signal(SIGCHLD, SIG_DFL);
	r = system(cmd);
	signal(SIGCHLD, SIG_IGN);
	return r;
}

static void put(const char *rel, const char *text)
{
	char p[400], tmp[420];
	FILE *f;

	path(p, sizeof p, rel);
	snprintf(tmp, sizeof tmp, "%s.new", p);
	f = fopen(tmp, "w");
	if (!f) { fails++; perror(tmp); return; }
	fputs(text, f);
	fclose(f);
	rename(tmp, p);
}

/* In place, as a sysfs file changes: usbrole keeps the controller's state open */
static void set_state(const char *text)
{
	char p[400];
	FILE *f;

	path(p, sizeof p, "udc/fake.udc/state");
	if (!(f = fopen(p, "w"))) { fails++; perror(p); return; }
	fputs(text, f);
	fclose(f);
}

static void get(const char *rel, char *out, size_t n)
{
	char p[400];
	FILE *f;
	size_t got;

	path(p, sizeof p, rel);
	out[0] = '\0';
	if (!(f = fopen(p, "r"))) return;
	got = fread(out, 1, n - 1, f);
	out[got] = '\0';
	fclose(f);
}

static int exists(const char *rel)
{
	char p[400];

	path(p, sizeof p, rel);
	return access(p, F_OK) == 0;
}

/* The job's end, as usbrole's poll would see it; then a look */
static void settle(ul_io *io)
{
	for (int i = 0; i < 50 && io->job_fd >= 0; i++) {
		struct pollfd p = { .fd = io->job_fd, .events = POLLIN };

		poll(&p, 1, 200);
		ul_io_look(io);
	}
	CHECK(io->job_fd < 0, "a job that should end did not");
}

static int line_has(const char *field)
{
	char line[256];

	get("run/link", line, sizeof line);
	if (!strstr(line, field)) {
		fprintf(stderr, "  the line: %s", line);
		return 0;
	}
	return 1;
}

static int kmsg_has(const char *text)
{
	static char log[65536];

	get("kmsg", log, sizeof log);
	return strstr(log, text) != NULL;
}

static void files(void)
{
	char p[400], v[256], cmd[1200];
	ul_io io;
	int reader;

	snprintf(T, sizeof T, "/tmp/link-check-%d", (int)getpid());
	snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s/run %s/gadget %s/udc/fake.udc", T, T, T, T);
	if (shell(cmd) != 0) { fails++; fprintf(stderr, "FAIL: the test's tree not made: %s\n", cmd); return; }
	path(p, sizeof p, "run");
	chmod(p, 0700);
	put("gadget/UDC", "");
	set_state("not attached\n");
	put("udc/fake.udc/soft_connect", "");
	put("online", "0\n");
	put("kmsg", "");
	/* a request left from before the start */
	put("run/linkreq", "on 1 41\n");

	char run[400], gadget[400], udc[400], online[400], kmsg[400];

	path(run, sizeof run, "run");
	path(gadget, sizeof gadget, "gadget");
	path(udc, sizeof udc, "udc");
	path(online, sizeof online, "online");
	path(kmsg, sizeof kmsg, "kmsg");
	fake_now = 1000;
	ul_io_start(&io, &(ul_cfg){ run, gadget, udc, online, kmsg, clock_ms });
	CHECK(!strcmp(io.udc, "fake.udc"), "the first controller");
	CHECK(!exists("run/linkreq") && line_has("plug=0 peer=none want=off bound=0 job=none late=0 done=41 result=failed"),
	      "a request from before the start: deleted, answered failed, not run");
	CHECK(kmsg_has("from before this start"), "and said");

	/* a computer's plug */
	put("online", "1\n");
	ul_io_look(&io);
	CHECK(line_has("plug=1 peer=probe") && line_has("job=bind"), "power in: the probe's bind runs");
	settle(&io);
	get("gadget/UDC", v, sizeof v);
	CHECK(!strncmp(v, "fake.udc", 8), "the bind wrote the controller's name to the gadget's UDC (got '%s')", v);
	CHECK(kmsg_has("usbrole: the gadget's UDC, bind fake.udc\n"), "the bind said before it");
	CHECK(line_has("bound=1 job=none"), "bound");
	set_state("configured\n");
	fake_now += 480;
	ul_io_look(&io);
	CHECK(line_has("peer=computer want=off bound=1"), "the controller's state: a computer");
	CHECK(kmsg_has("a computer on the cable (it reset the bus in 480 ms)"), "said with its time");

	/* the player's File Transfer, then its fresh link */
	put("run/linkreq", "on 1 5\n");
	ul_io_look(&io);
	CHECK(!exists("run/linkreq") && line_has("want=on") && line_has("done=5 result=done"), "on: held, answered at once");
	put("run/linkreq", "reconnect 1 6\n");
	ul_io_look(&io);
	CHECK(line_has("job=reconnect"), "reconnect runs");
	settle(&io);
	get("udc/fake.udc/soft_connect", v, sizeof v);
	/* a file here keeps the tail of a longer write before: the start is the last word */
	CHECK(!strncmp(v, "connect", 7), "soft_connect's last word is connect (got '%s')", v);
	CHECK(kmsg_has("usbrole: soft_connect disconnect\nusbrole: soft_connect connect\n"),
	      "disconnect, then connect, each said");
	CHECK(line_has("bound=1 job=none late=0 done=6 result=done"), "reconnect answered");

	/* the cable out */
	put("online", "0\n");
	ul_io_look(&io);
	settle(&io);
	get("gadget/UDC", v, sizeof v);
	CHECK(v[0] == '\n', "the pull unbound the gadget");
	CHECK(line_has("plug=1 peer=none want=off bound=0"), "the line after the pull");
	CHECK(kmsg_has("usbrole: the cable came out\n"), "said");
	put("run/linkreq", "on 1 7\n");
	ul_io_look(&io);
	CHECK(line_has("done=7 result=failed") && kmsg_has("for a plug that has ended"), "on for the ended plug: failed, said");

	/* a charger */
	set_state("not attached\n");
	put("online", "1\n");
	ul_io_look(&io);
	settle(&io);
	CHECK(line_has("plug=2 peer=probe want=off bound=1"), "the charger's probe");
	CHECK(ul_io_wait(&io) == UL_PROBE_MS, "the loop's clock is the probe's");
	fake_now += UL_PROBE_MS;
	ul_io_look(&io);
	settle(&io);
	CHECK(line_has("plug=2 peer=charger want=off bound=0"), "a charger, let go");
	CHECK(kmsg_has("a charger on the cable (no reset in 3000 ms)"), "said");

	/* Developer Mode: a replug with nobody asking */
	put("run/dev", "1\n");
	put("online", "0\n");
	ul_io_look(&io);
	settle(&io);
	put("online", "1\n");
	ul_io_look(&io);
	settle(&io);
	set_state("configured\n");
	fake_now += 300;
	ul_io_look(&io);
	CHECK(line_has("plug=3 peer=computer want=on bound=1") && line_has("dev=1"), "Developer Mode holds the computer's plug");
	put("online", "0\n");
	set_state("not attached\n");
	ul_io_look(&io);
	settle(&io);
	CHECK(line_has("peer=none want=off bound=0"), "the pull lets it go");
	put("online", "1\n");
	ul_io_look(&io);
	settle(&io);
	set_state("configured\n");
	ul_io_look(&io);
	CHECK(line_has("plug=4 peer=computer want=on bound=1"), "the replug holds it again, no request");
	put("run/dev", "0\n");

	/* a write that fails: the UDC file a folder */
	path(p, sizeof p, "gadget/UDC");
	unlink(p);
	mkdir(p, 0755);
	put("run/linkreq", "off 4 8\n");
	ul_io_look(&io);
	settle(&io);
	CHECK(line_has("done=8 result=failed"), "an unbind that could not write: failed");
	CHECK(kmsg_has("usbrole: the gadget's UDC, unbind failed (errno "), "said with its errno");
	rmdir(p);
	put("gadget/UDC", "fake.udc");

	/* a write that hangs: soft_connect a FIFO with no reader */
	path(p, sizeof p, "udc/fake.udc/soft_connect");
	unlink(p);
	if (mkfifo(p, 0600) < 0) { fails++; perror(p); return; }
	put("run/linkreq", "on 4 9\n");
	ul_io_look(&io);
	put("run/linkreq", "reconnect 4 10\n");
	ul_io_look(&io);
	CHECK(line_has("job=reconnect late=0"), "the reconnect runs, and hangs on its first write");
	fake_now += UL_LATE_MS;
	ul_io_look(&io);
	CHECK(line_has("job=reconnect late=1") && kmsg_has("did not answer (reconnect, 2.0 s)"), "late, said");
	put("run/linkreq", "off 4 11\n");
	ul_io_look(&io);
	CHECK(line_has("done=9 result=done"), "the on before it answered at once; nothing more while it hangs");
	CHECK(line_has("job=reconnect"), "never a second job beside it: the off waits");
	reader = open(p, O_RDONLY | O_NONBLOCK);
	for (int i = 0; i < 50 && io.job_fd >= 0; i++) {
		char drain[64];
		struct pollfd q = { .fd = io.job_fd, .events = POLLIN };

		poll(&q, 1, 100);
		while (read(reader, drain, sizeof drain) > 0) { }
		ul_io_look(&io);
	}
	close(reader);
	settle(&io);
	CHECK(kmsg_has("answered after all (reconnect)"), "its end said");
	CHECK(line_has("want=off bound=0 job=none late=0 done=11 result=done"), "then the off ran");

	/* the port a host (usbrole's role): the plug in hand ends, the gadget
	 * is let go, and the power on the cable, the port's own, is no plug */
	put("udc/fake.udc/soft_connect", "");
	set_state("not attached\n");
	put("run/linkreq", "on 4 12\n");
	ul_io_look(&io);
	settle(&io);
	CHECK(line_has("plug=4 peer=computer want=on bound=1"), "bound again before the port is a host");
	ul_io_host(&io, 1);
	settle(&io);
	get("gadget/UDC", v, sizeof v);
	CHECK(v[0] == '\n', "to host unbound the gadget");
	CHECK(line_has("plug=4 peer=none want=off bound=0 job=none"), "the plug in hand ended");
	CHECK(kmsg_has("usbrole: the port is a host: the power on it is its own"), "said");
	fake_now += UL_PROBE_MS;
	set_state("configured\n");
	ul_io_look(&io);
	CHECK(line_has("plug=4 peer=none want=off bound=0 job=none"), "the port's own power: no plug, nothing bound");
	put("run/linkreq", "on 4 13\n");
	ul_io_look(&io);
	CHECK(line_has("bound=0 job=none late=0 done=13 result=failed"), "on while a host: failed, not run");
	set_state("not attached\n");
	ul_io_host(&io, 0);
	CHECK(kmsg_has("usbrole: the port is a device again"), "said");
	settle(&io);
	CHECK(line_has("plug=5 peer=probe want=off bound=1"), "a device again, power in: a plug, probed");

	/* junk in the request file */
	put("run/linkreq", "hello\n");
	ul_io_look(&io);
	CHECK(!exists("run/linkreq") && kmsg_has("a link request that says nothing it knows"), "junk deleted, said");

	snprintf(cmd, sizeof cmd, "rm -rf %s", T);
	if (shell(cmd) != 0) { /* left for a look */ }
}

/* Every request is taken, however it falls against usbrole's look: an asker
 * (a thread, as usbdrive or the launcher) sends requests back to back, each
 * after the answer to the last, while usbrole looks as fast as it can. A
 * take that read the request and then deleted the file by its name deleted,
 * unread, one renamed in between, and its asker waited for ever: each
 * request here has 2 s for its answer, so a lost one fails, never hangs. */
#define TAKES 3000
static volatile int asker_on;
static int asker_lost;

static void *asker(void *arg)
{
	char want[64], p[400], tmp[420], text[64];
	FILE *f;

	(void)arg;
	for (unsigned id = 100; id < 100 + TAKES; id++) {
		path(p, sizeof p, "run/linkreq");
		snprintf(tmp, sizeof tmp, "%s.asker", p);
		snprintf(text, sizeof text, "on 1 %u\n", id);
		if (!(f = fopen(tmp, "w"))) break;
		fputs(text, f);
		fclose(f);
		rename(tmp, p);
		snprintf(want, sizeof want, " done=%u result=done ", id);
		for (int ms = 0;; ms++) {
			char line[256];

			get("run/link", line, sizeof line);
			if (strstr(line, want)) break;
			if (ms >= 2000) { asker_lost = (int)id; asker_on = 0; return NULL; }
			usleep(1000);
		}
	}
	asker_on = 0;
	return NULL;
}

static void takes_every_request(void)
{
	char p[400], cmd[1200], run[400], gadget[400], udc[400], online[400], kmsg[400];
	pthread_t t;
	ul_io io;

	snprintf(T, sizeof T, "/tmp/link-check-take-%d", (int)getpid());
	snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s/run %s/gadget %s/udc/fake.udc", T, T, T, T);
	if (shell(cmd) != 0) { fails++; fprintf(stderr, "FAIL: the test's tree not made: %s\n", cmd); return; }
	path(p, sizeof p, "run");
	chmod(p, 0700);
	put("gadget/UDC", "fake.udc\n");      /* bound: each "on" is answered with no write */
	set_state("configured\n");
	put("udc/fake.udc/soft_connect", "");
	put("online", "1\n");
	put("kmsg", "");
	path(run, sizeof run, "run");
	path(gadget, sizeof gadget, "gadget");
	path(udc, sizeof udc, "udc");
	path(online, sizeof online, "online");
	path(kmsg, sizeof kmsg, "kmsg");
	fake_now = 1000;
	ul_io_start(&io, &(ul_cfg){ run, gadget, udc, online, kmsg, clock_ms });
	ul_io_look(&io);
	CHECK(line_has("plug=1") && line_has("bound=1"), "the take test's plug, bound");
	asker_on = 1;
	pthread_create(&t, NULL, asker, NULL);
	while (asker_on)
		ul_io_look(&io);
	pthread_join(t, NULL);
	CHECK(!asker_lost, "request %d of %d never answered: taken away unread", asker_lost - 99, TAKES);
	snprintf(cmd, sizeof cmd, "rm -rf %s", T);
	if (shell(cmd) != 0) { /* left for a look */ }
}

int main(void)
{
	signal(SIGCHLD, SIG_IGN);    /* as usbrole: its jobs' children are never waited for */
	computer_plug();
	charger_plug();
	replug_during_a_write();
	quick_pull();
	requests();
	developer_replug();
	failed_and_late();
	host_port();
	parse();
	files();
	takes_every_request();
	if (fails) {
		fprintf(stderr, "usbrole link: %d failed\n", fails);
		return 1;
	}
	printf("usbrole link: the rules and the files hold (plugs, a charger, the player's answers, "
	       "Developer Mode's replug, usbdrive's off and on, failed and hung writes, the port a host)\n");
	return 0;
}
