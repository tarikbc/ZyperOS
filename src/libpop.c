/* SPDX-License-Identifier: GPL-3.0-only */
/* The library's pop-up's life and words. See src/libpop.h. */
#include "libpop.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "design.h"
#include "i18n.h"

void libpop_begin(libpop *p, unsigned now, bool asked)
{
	/* The last read's words still up: this one takes the slab where it is,
	 * with no second slide */
	bool up = p->on && p->seen;
	unsigned shown = p->shown_at, serial = p->serial;

	memset(p, 0, sizeof *p);
	p->reading = true;
	p->began = now;
	p->asked = asked;
	p->on = true;
	p->serial = serial;
	if (up) {
		p->seen = true;
		p->shown_at = shown;
	}
}

void libpop_ask(libpop *p)
{
	if (!p->reading) return;
	p->asked = true;
}

void libpop_found(libpop *p, int games)
{
	if (p->reading && games > p->found) p->found = games;
}

void libpop_end(libpop *p, bool known, int added, int gone, int systems, unsigned now)
{
	bool up = p->seen;

	if (!p->reading) return;
	p->reading = false;
	p->ended = now;
	/* Said when it was asked for or when the card changed: a read nobody
	 * asked for that changed nothing says nothing, up or not */
	if (known && (p->asked || added > 0 || gone > 0)) {
		p->result = true;
		p->added = added;
		p->gone = gone;
		p->systems = systems;
		p->serial++;
		/* Up already: the words change where they are. Not up yet: in
		 * from here, as a new pop-up */
		if (!up) p->shown_at = now;
		p->seen = true;
		p->on = true;
		return;
	}
	p->fading = up;
	p->on = up;
}

/* Coming in: **quick** on **out**, from when it came up (or in again) */
static float come_in(const libpop *p, unsigned now)
{
	unsigned since = now - p->shown_at;

	return ds_out(since >= DS_MS_QUICK ? 1.0f : (float)since / DS_MS_QUICK);
}

libpop_show libpop_at(libpop *p, unsigned now, float *alpha, float *rise)
{
	float in, out = 1.0f;
	libpop_show what;

	if (!p->on) return LIBPOP_NONE;
	if (p->reading) {
		/* A read nobody asked for shows nothing while it reads, unless
		 * it took the last one's slab while its words were up */
		if (!p->asked && !p->seen) return LIBPOP_NONE;
		if (!p->seen) {
			p->seen = true;
			p->shown_at = now;
			p->serial++;
		}
		what = LIBPOP_READING;
	} else {
		unsigned since = now - p->ended, hold = p->fading ? 0 : DS_MS_HOLD_SHORT;

		if (since >= hold + DS_MS_FADE_OUT) {
			p->on = p->result = p->fading = false;
			return LIBPOP_NONE;
		}
		if (since > hold) out = 1.0f - (float)(since - hold) / DS_MS_FADE_OUT;
		what = p->result ? LIBPOP_RESULT : LIBPOP_READING;
	}
	in = come_in(p, now);
	*alpha = in < out ? in : out;
	*rise = (1.0f - in) * LIBPOP_RISE;
	return what;
}

void libpop_again(libpop *p, unsigned now)
{
	if (p->on && p->seen) p->shown_at = now;
}

unsigned libpop_due(const libpop *p)
{
	return p->on && p->reading && p->asked && !p->seen ? p->began : UINT_MAX;
}

void libpop_words(const libpop *p, libpop_show what, char *head, size_t hn, char *body, size_t bn)
{
	head[0] = body[0] = '\0';
	if (what == LIBPOP_READING) {
		snprintf(head, hn, TN(S_LIBRARY_FOUND, p->found), p->found);
		snprintf(body, bn, "%s", T(S_LIBRARY_UPDATING));
		return;
	}
	if (what != LIBPOP_RESULT) return;
	if (p->added <= 0 && p->gone <= 0) {
		snprintf(head, hn, "%s", T(S_LIBRARY_AS_SHOWN));
		snprintf(body, bn, "%s", T(S_LIBRARY_NO_NEW));
		return;
	}
	/* One fact a line, each whole in every language with a count of
	 * thousands: the large line the new games, or the games gone when none
	 * came; the small one the systems that came, else the games gone
	 * beside new ones, else that the shelves have it now */
	if (p->added > 0) snprintf(body, bn, TN(S_LIBRARY_NEW_GAMES, p->added), p->added);
	else snprintf(body, bn, TN(S_LIBRARY_GAMES_GONE, p->gone), p->gone);
	if (p->systems > 0) snprintf(head, hn, TN(S_LIBRARY_NEW_SYSTEMS, p->systems), p->systems);
	else if (p->added > 0 && p->gone > 0) snprintf(head, hn, TN(S_LIBRARY_GAMES_GONE, p->gone), p->gone);
	else snprintf(head, hn, "%s", T(S_LIBRARY_ON_SHELVES));
}
