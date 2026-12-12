/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The USB gadget's link, where usbrole is its one owner: the rules.
 *
 * On a board whose defaults name the gadget (LINK_GADGET in
 * /etc/default/usbrole: the TrimUI Brick's and the Smart Pro's), usbrole is
 * the only writer of that gadget's UDC file and of the controller's
 * soft_connect. Two writers on one controller raced at every change of the
 * cable's power: plastron's usbgadget wrote soft_connect within a second of
 * it, and ZyperOS bound or unbound the gadget within 0.2 s of the same change.
 * The 4.9 kernel ordered neither against the other, and a connect that landed
 * inside the bind left the controller started with no gadget data: the
 * computer's first setup request was a NULL pointer in interrupt context, and
 * the handheld stopped. So one program follows the cable and makes every
 * write, one at a time, and ZyperOS and usbdrive ask it (linkio.h's files).
 *
 *  - Power in is a new plug, with a number. The gadget is bound for its check
 *    (the probe): a computer configures it, which moves the controller's
 *    state off "not attached" (to "default", "addressed" or "configured"),
 *    and a charger never does. A plug with none UL_PROBE_MS after the
 *    probe's bind is a charger, and the gadget is let go. A computer's keeps
 *    it bound until the player answers (a request: on, or off).
 *  - Power out ends the plug: the gadget is let go, Developer Mode's too.
 *  - Developer Mode (dev): a computer's plug is held with no request, so its
 *    link comes back after a replug while a game runs and nothing of the
 *    launcher's is looking. The pull let it go, so the next plug's bind is a
 *    fresh one.
 *  - Requests (on, off, fresh, reconnect) are for a plug, by its number: one
 *    for a plug that has ended is answered as failed, never run on the next.
 *    One that comes while a write runs waits for its end, and a later one
 *    takes its place (the last word wins).
 *  - One write at a time: a write that hangs would only hang the next one
 *    behind it. A job that runs UL_LATE_MS is said, never cut short.
 *  - A write that failed is not tried again on the rules' own: a request, or
 *    the next plug, asks again.
 *  - While the port is a host (usbrole's role, on a port that can be one),
 *    the power on the cable is the port's own 5 V, no plug's: a plug in
 *    hand ends, the gadget is let go, and no reading of the power makes a
 *    plug until the port is a device again. A request for a plug is then
 *    answered as failed; off is done.
 *
 * Pure: no files, no clock of its own. tests/link-check.c replays plugs.
 */
#ifndef USBROLE_LINK_H
#define USBROLE_LINK_H

#include <stddef.h>

#define UL_PROBE_MS     3000u   /* a computer configures the gadget within this */
#define UL_LATE_MS      2000u   /* a write that has not ended by now is said */
#define UL_RECONNECT_MS 300u    /* reconnect: from "disconnect" to "connect" */

enum { UL_PEER_NONE, UL_PEER_PROBE, UL_PEER_CHARGER, UL_PEER_COMPUTER };
enum { UL_JOB_NONE, UL_JOB_BIND, UL_JOB_UNBIND, UL_JOB_REBIND, UL_JOB_RECONNECT };
enum { UL_RES_NONE, UL_RES_DONE, UL_RES_FAILED };
enum { UL_REQ_NONE, UL_REQ_ON, UL_REQ_OFF, UL_REQ_FRESH, UL_REQ_RECONNECT };

typedef struct {
	int      verb;          /* UL_REQ_* */
	unsigned plug;          /* the plug it is for */
	unsigned id;            /* the asker's number, echoed in done= */
} ul_req;

typedef struct {
	unsigned plug;          /* power-ins counted, 0 before the first */
	int      power;         /* power in at the last reading: 1, 0, -1 none yet */
	unsigned plug_at;       /* when this plug's power came */
	int      peer;          /* UL_PEER_* */
	int      hold;          /* 1 held on (want=on), -1 let go by a request, 0 the rules' */
	int      bound;         /* the gadget's UDC names a controller */
	int      job;           /* UL_JOB_* running now */
	unsigned job_id;        /* the request it answers, 0 the rules' own */
	unsigned job_at;
	int      late;          /* the job has run UL_LATE_MS */
	unsigned done;          /* the last request answered */
	int      result;        /* how: UL_RES_* */
	int      dev;           /* Developer Mode */
	int      probe_timing;  /* the probe's time running, since probe_at */
	unsigned probe_at;
	int      stuck;         /* a write failed: the rules write no more this plug */
	int      host;          /* the port is a host: its power its own, no plug */
	ul_req   waiting;       /* a request for after the job, verb UL_REQ_NONE for none */
} ul_state;

/* What a job writes, in this order */
typedef struct {
	int      kind;          /* UL_JOB_*, UL_JOB_NONE for no job */
	int      unbind, bind, reconnect;
	unsigned id;            /* the request it answers, 0 the rules' own */
	unsigned answered;      /* a request answered with no write: its id, 0 none */
	int      answer;        /* and how: UL_RES_* */
	int      dropped;       /* that request was for a plug that ended, or none */
} ul_step;

/* What a reading changed, for the log: bits */
enum { UL_EV_NONE = 0, UL_EV_PLUG = 1, UL_EV_OUT = 2, UL_EV_COMPUTER = 4, UL_EV_CHARGER = 8,
       UL_EV_LATE = 16 };

/* At the start: the gadget bound or not, no plug yet */
void ul_init(ul_state *s, int bound);

/* The cable's power (1 in, 0 out, -1 unreadable: nothing changes).
 * UL_EV_PLUG for a new plug, UL_EV_OUT for its end. While the port is a
 * host, every reading is the port's own: no plug. */
int ul_power(ul_state *s, int online, unsigned now);

/* The port's role as usbrole sets it: 1 a host, 0 a device. To host ends a
 * plug in hand (UL_EV_OUT); to device, the next power-in reading is a new
 * plug. */
int ul_host(ul_state *s, int host, unsigned now);

/* The controller's state ("not attached", "configured", ...): UL_EV_COMPUTER
 * when it shows a computer during the probe */
int ul_udc(ul_state *s, const char *state, unsigned now);

/* Whether a controller's state shows a host: "default", "addressed" or
 * "configured" */
int ul_udc_host(const char *state);

/* The clock: UL_EV_CHARGER when the probe's time ran out, UL_EV_LATE the
 * first time a job has run UL_LATE_MS (either or both, as bits) */
int ul_tick(ul_state *s, unsigned now);

/* Developer Mode as the launcher (or usbgadget at boot) says */
void ul_dev(ul_state *s, int dev);

/* A request: kept for when no job runs; the id it took the place of (never
 * answered), 0 none */
unsigned ul_request(ul_state *s, const ul_req *r);

/* With no job running, what to do now: a job to start (out->kind, and the
 * state says it runs from now) or a request answered at once (out->answered).
 * 1 when either. */
int ul_next(ul_state *s, unsigned now, ul_step *out);

/* The job ended: ok or not, and the UDC file as read after it (1 bound, 0 not,
 * -1 unread) */
void ul_job_end(ul_state *s, int ok, int bound_now, unsigned now);

/* Milliseconds until the clock matters (the probe's end, a job's lateness),
 * 0 for never */
unsigned ul_wait(const ul_state *s, unsigned now);

/* A request's text, "<verb> <plug> <id>": 1 and *r when it is one */
int ul_parse(const char *text, ul_req *r);

/* The state line for the launcher, ended by "\n", into out (n bytes):
 * plug= peer= want= bound= job= late= done= result= dev= */
void ul_line(const ul_state *s, char *out, size_t n);

/* Names, for the log and the line */
const char *ul_peer_name(int peer);
const char *ul_job_name(int job);
const char *ul_verb_name(int verb);

#endif
