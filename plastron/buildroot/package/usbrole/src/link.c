/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See link.h. */
#include "link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ul_init(ul_state *s, int bound)
{
	memset(s, 0, sizeof *s);
	s->power = -1;
	s->bound = bound != 0;
}

/* The probe's time starts once nothing more is coming for it: its bind ended
 * (or failed), or a request let the gadget go */
static void probe_clock(ul_state *s, unsigned now)
{
	if (s->peer == UL_PEER_PROBE && !s->probe_timing && s->job == UL_JOB_NONE &&
	    (s->bound || s->stuck || s->hold < 0)) {
		s->probe_timing = 1;
		s->probe_at = now;
	}
}

int ul_power(ul_state *s, int online, unsigned now)
{
	if (online < 0)
		return UL_EV_NONE;
	if (s->host)
		online = 0;             /* the port's own 5 V: no plug */
	if (online && s->power != 1) {
		s->power = 1;
		s->plug++;
		s->plug_at = now;
		s->peer = UL_PEER_PROBE;
		s->hold = 0;
		s->stuck = 0;
		s->probe_timing = 0;
		probe_clock(s, now);
		return UL_EV_PLUG;
	}
	if (!online && s->power == 1) {
		s->power = 0;
		s->peer = UL_PEER_NONE;
		s->hold = 0;
		s->stuck = 0;           /* letting go is a new want, not the failed one again */
		s->probe_timing = 0;
		return UL_EV_OUT;
	}
	s->power = online ? 1 : 0;
	return UL_EV_NONE;
}

int ul_host(ul_state *s, int host, unsigned now)
{
	s->host = host != 0;
	return s->host ? ul_power(s, 0, now) : UL_EV_NONE;
}

int ul_udc_host(const char *state)
{
	return state && (!strncmp(state, "default", 7) || !strncmp(state, "addressed", 9) ||
	                 !strncmp(state, "configured", 10));
}

int ul_udc(ul_state *s, const char *state, unsigned now)
{
	(void)now;
	if (s->peer != UL_PEER_PROBE || !ul_udc_host(state))
		return UL_EV_NONE;
	s->peer = UL_PEER_COMPUTER;
	s->probe_timing = 0;
	if (s->dev && s->hold == 0)
		s->hold = 1;
	return UL_EV_COMPUTER;
}

int ul_tick(ul_state *s, unsigned now)
{
	int ev = UL_EV_NONE;

	probe_clock(s, now);
	if (s->peer == UL_PEER_PROBE && s->probe_timing && now - s->probe_at >= UL_PROBE_MS) {
		s->peer = UL_PEER_CHARGER;
		s->probe_timing = 0;
		ev |= UL_EV_CHARGER;
	}
	if (s->job != UL_JOB_NONE && !s->late && now - s->job_at >= UL_LATE_MS) {
		s->late = 1;
		ev |= UL_EV_LATE;
	}
	return ev;
}

void ul_dev(ul_state *s, int dev)
{
	s->dev = dev != 0;
	if (s->dev && s->peer == UL_PEER_COMPUTER && s->hold == 0)
		s->hold = 1;
}

unsigned ul_request(ul_state *s, const ul_req *r)
{
	unsigned replaced = s->waiting.verb != UL_REQ_NONE ? s->waiting.id : 0;

	s->waiting = *r;
	return replaced;
}

static void start(ul_state *s, ul_step *out, int kind, int unbind, int bind, int reconnect,
                  unsigned id, unsigned now)
{
	out->kind = kind;
	out->unbind = unbind;
	out->bind = bind;
	out->reconnect = reconnect;
	out->id = id;
	s->job = kind;
	s->job_id = id;
	s->job_at = now;
	s->late = 0;
}

static void answer(ul_state *s, ul_step *out, unsigned id, int result, int dropped)
{
	out->answered = id;
	out->answer = result;
	out->dropped = dropped;
	s->done = id;
	s->result = result;
}

int ul_next(ul_state *s, unsigned now, ul_step *out)
{
	int want;

	memset(out, 0, sizeof *out);
	if (s->job != UL_JOB_NONE)
		return 0;
	if (s->waiting.verb != UL_REQ_NONE) {
		ul_req r = s->waiting;

		s->waiting.verb = UL_REQ_NONE;
		s->stuck = 0;                   /* asked again: one more try */
		if (r.verb == UL_REQ_OFF) {
			s->hold = -1;
			if (s->bound)
				start(s, out, UL_JOB_UNBIND, 1, 0, 0, r.id, now);
			else
				answer(s, out, r.id, UL_RES_DONE, 0);
			probe_clock(s, now);
			return 1;
		}
		if (s->power != 1 || r.plug != s->plug) {
			answer(s, out, r.id, UL_RES_FAILED, 1);
			return 1;
		}
		switch (r.verb) {
		case UL_REQ_ON:
			s->hold = 1;
			if (s->bound)
				answer(s, out, r.id, UL_RES_DONE, 0);
			else
				start(s, out, UL_JOB_BIND, 0, 1, 0, r.id, now);
			return 1;
		case UL_REQ_FRESH:
			s->hold = 1;
			start(s, out, UL_JOB_REBIND, s->bound, 1, 0, r.id, now);
			return 1;
		default:                        /* UL_REQ_RECONNECT */
			if (s->bound)
				start(s, out, UL_JOB_RECONNECT, 0, 0, 1, r.id, now);
			else
				answer(s, out, r.id, UL_RES_FAILED, 0);
			return 1;
		}
	}
	if (s->stuck)
		return 0;
	want = s->power == 1 &&
	       (s->hold > 0 || (s->hold == 0 && (s->peer == UL_PEER_PROBE || s->peer == UL_PEER_COMPUTER)));
	if (want && !s->bound) {
		start(s, out, UL_JOB_BIND, 0, 1, 0, 0, now);
		return 1;
	}
	if (!want && s->bound) {
		start(s, out, UL_JOB_UNBIND, 1, 0, 0, 0, now);
		return 1;
	}
	return 0;
}

void ul_job_end(ul_state *s, int ok, int bound_now, unsigned now)
{
	int kind = s->job;

	if (bound_now >= 0)
		s->bound = bound_now != 0;
	else if (ok && kind != UL_JOB_RECONNECT)
		s->bound = kind != UL_JOB_UNBIND;
	if (!ok)
		s->stuck = 1;
	if (s->job_id) {
		s->done = s->job_id;
		s->result = ok ? UL_RES_DONE : UL_RES_FAILED;
	}
	s->job = UL_JOB_NONE;
	s->job_id = 0;
	s->late = 0;
	probe_clock(s, now);
}

unsigned ul_wait(const ul_state *s, unsigned now)
{
	unsigned w = 0, gone;

	if (s->job != UL_JOB_NONE && !s->late) {
		gone = now - s->job_at;
		w = gone >= UL_LATE_MS ? 1 : UL_LATE_MS - gone;
	}
	if (s->peer == UL_PEER_PROBE && s->probe_timing) {
		unsigned p;

		gone = now - s->probe_at;
		p = gone >= UL_PROBE_MS ? 1 : UL_PROBE_MS - gone;
		if (!w || p < w)
			w = p;
	}
	return w;
}

int ul_parse(const char *text, ul_req *r)
{
	static const struct { const char *word; int verb; } verbs[] = {
		{ "on ", UL_REQ_ON }, { "off ", UL_REQ_OFF }, { "fresh ", UL_REQ_FRESH },
		{ "reconnect ", UL_REQ_RECONNECT },
	};
	const char *p = NULL;
	char *end;
	unsigned long plug, id;

	memset(r, 0, sizeof *r);
	for (size_t i = 0; i < sizeof verbs / sizeof verbs[0]; i++)
		if (!strncmp(text, verbs[i].word, strlen(verbs[i].word))) {
			r->verb = verbs[i].verb;
			p = text + strlen(verbs[i].word);
			break;
		}
	if (!p || *p < '0' || *p > '9')
		return 0;
	plug = strtoul(p, &end, 10);
	if (*end != ' ' || end[1] < '0' || end[1] > '9')
		return 0;
	id = strtoul(end + 1, &end, 10);
	if ((*end && *end != '\n') || (*end == '\n' && end[1]) || !id || id > 0xffffffffUL ||
	    plug > 0xffffffffUL)
		return 0;
	r->plug = (unsigned)plug;
	r->id = (unsigned)id;
	return 1;
}

const char *ul_peer_name(int peer)
{
	switch (peer) {
	case UL_PEER_PROBE:    return "probe";
	case UL_PEER_CHARGER:  return "charger";
	case UL_PEER_COMPUTER: return "computer";
	default:               return "none";
	}
}

const char *ul_job_name(int job)
{
	switch (job) {
	case UL_JOB_BIND:      return "bind";
	case UL_JOB_UNBIND:    return "unbind";
	case UL_JOB_REBIND:    return "rebind";
	case UL_JOB_RECONNECT: return "reconnect";
	default:               return "none";
	}
}

const char *ul_verb_name(int verb)
{
	switch (verb) {
	case UL_REQ_ON:        return "on";
	case UL_REQ_OFF:       return "off";
	case UL_REQ_FRESH:     return "fresh";
	case UL_REQ_RECONNECT: return "reconnect";
	default:               return "none";
	}
}

void ul_line(const ul_state *s, char *out, size_t n)
{
	snprintf(out, n, "plug=%u peer=%s want=%s bound=%d job=%s late=%d done=%u result=%s dev=%d\n",
	         s->plug, ul_peer_name(s->peer), s->hold > 0 ? "on" : "off", s->bound,
	         ul_job_name(s->job), s->late, s->done,
	         s->result == UL_RES_DONE ? "done" : s->result == UL_RES_FAILED ? "failed" : "none",
	         s->dev);
}
