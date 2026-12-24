/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's files that keep a song's path, told of a move: see mp4moved.h. */
#include "mp4moved.h"

#include "mp4hand.h"
#include "mp4plays.h"
#include "mp4resume.h"
#include "playlist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *g_card = "";

void mp4moved_card(const char *card) { g_card = card ? card : ""; }

int mp4moved_rel(const char *card, const pm_pair *p, int n, const char *rel, char *out, size_t size)
{
	char was[PM_PATH], now[PM_PATH];
	const size_t cl = strlen(card);
	int w;

	if (snprintf(was, sizeof was, "%s/%s", card, rel) >= (int)sizeof was) return 0;
	if (!pm_path(p, n, was, now, sizeof now)) {
		/* No pair holds it, or one does and the new path does not fit */
		int i;

		for (i = 0; i < n; i++) {
			const size_t fl = strlen(p[i].from);

			if (fl && !strncmp(was, p[i].from, fl) && (!was[fl] || was[fl] == '/')) return -1;
		}
		return 0;
	}
	if (strncmp(now, card, cl) || now[cl] != '/') return -1;
	w = snprintf(out, size, "%s", now + cl + 1);
	return w > 0 && (size_t)w < size ? 1 : -1;
}

/* One playlist. A song that goes where the card's lists cannot name it
 * keeps its line. A list that was not read whole and has a song to change
 * in what was read cannot be written: false. */
static bool list_moved(const char *name, const pm_pair *p, int n)
{
	pl_list l = { 0 };
	char now[PM_PATH];
	bool ok = true;
	int i, changed = 0;

	pl_read(g_card, name, &l);
	for (i = 0; i < l.n && ok; i++) {
		char *s;

		if (mp4moved_rel(g_card, p, n, l.songs[i], now, sizeof now) != 1) continue;
		if (!(s = strdup(now))) { ok = false; break; }
		free(l.songs[i]);
		l.songs[i] = s;
		changed++;
	}
	if (ok && changed) ok = pl_write(g_card, name, &l);
	pl_free(&l);
	return ok;
}

static bool lists_moved(const pm_pair *p, int n)
{
	char (*names)[PL_NAME] = NULL;
	bool ok;
	int count = 0, max = 64, i;

	/* Every one of them: asked for again with more room while the answer
	 * fills what there was */
	for (;;) {
		char (*more)[PL_NAME] = realloc(names, (size_t)max * sizeof *names);

		if (!more) { free(names); return false; }
		names = more;
		count = pl_names(g_card, names, max);
		if (count < max || max >= 65536) break;
		max *= 4;
	}
	ok = list_moved(PL_FAVORITES, p, n);
	for (i = 0; i < count; i++)
		if (!list_moved(names[i], p, n)) ok = false;
	free(names);
	return ok;
}

/* A record of songs as the plays are kept (src/mp4plays.h). A song the
 * record has at its new path already keeps that line, and the old one stays
 * as it is: nothing is written over. */
static bool record_moved(const char *record, const pm_pair *p, int n)
{
	char file[PM_PATH], now[PM_PATH];
	mp_plays r = { 0 };
	bool ok = true;
	int i, k, changed = 0, was;

	snprintf(file, sizeof file, "%s/Music/%s", g_card, record);
	mp_load(file, &r);
	was = r.n;
	for (i = 0; i < was && ok; i++) {
		char *s;

		if (mp4moved_rel(g_card, p, n, r.plays[i].song, now, sizeof now) != 1) continue;
		for (k = 0; k < was; k++)
			if (!strcmp(r.plays[k].song, now)) break;
		if (k < was) continue;
		if (!(s = strdup(now))) { ok = false; break; }
		free(r.plays[i].song);
		r.plays[i].song = s;
		changed++;
	}
	/* A record that was not read whole is never written (mp_save says no) */
	if (ok && changed) ok = mp_save(file, &r);
	mp_free(&r);
	return ok;
}

static bool plays_moved(const pm_pair *p, int n) { return record_moved(MP_FILE, p, n); }
/* The songs no words were found for, not asked about again for a month */
static bool asked_moved(const pm_pair *p, int n) { return record_moved(MP_LYR_ASKED, p, n); }

/* The queue kept for the next start: its tracks are from its own root,
 * which is the card */
static bool kept_moved(const pm_pair *p, int n)
{
	char file[PM_PATH], now[PM_PATH];
	mp4hand h;
	bool ok = true;
	int i, changed = 0;

	snprintf(file, sizeof file, "%s/%s", g_card, MP4RESUME_LIST);
	if (access(file, F_OK) != 0) return true;
	if (!mp4hand_read(file, &h)) return true;      /* not a queue: nothing the next start takes */
	for (i = 0; i < h.n && ok; i++) {
		char *s;

		if (mp4moved_rel(h.root, p, n, h.track[i], now, sizeof now) != 1) continue;
		if (!(s = strdup(now))) { ok = false; break; }
		free(h.track[i]);
		h.track[i] = s;
		changed++;
	}
	if (ok && changed) ok = mp4hand_write(file, &h);
	mp4hand_free(&h);
	return ok;
}

const pm_listener MP4MOVED[] = {
	{ "the playlists", lists_moved },
	{ "the plays", plays_moved },
	{ "the songs asked for their words", asked_moved },
	{ "the queue kept for the next start", kept_moved },
};
const int MP4MOVED_N = (int)(sizeof MP4MOVED / sizeof MP4MOVED[0]);
