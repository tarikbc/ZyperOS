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
 * keeps its line. A list that was not read whole (not text, past 8 MB) is
 * passed over: nothing ever writes it, its page shows it as it is, and its
 * lines keep naming the old places, as the lines of songs a card no longer
 * has do. It is not a list that "could not be written this time": answered
 * as that, one such file from a computer kept every later move from the
 * favorites and from all the other playlists, and every move of the
 * system's own from being made. False for a list that was read whole and
 * would not be written, and for one that could not be read this time. */
static bool list_moved(const char *name, const pm_pair *p, int n)
{
	pl_list l = { 0 };
	char now[PM_PATH];
	bool ok = true;
	int i, changed = 0;

	pl_read(g_card, name, &l);
	if (l.part && l.bad) {
		for (i = 0; i < l.n; i++)
			if (mp4moved_rel(g_card, p, n, l.songs[i], now, sizeof now) == 1) {
				fprintf(stderr, "mp4: the playlist %s was not read whole and is never written: its lines stay\n", name);
				break;
			}
		pl_free(&l);
		return true;
	}
	/* Not read this time (the card would not open or give it, no memory):
	 * it may be read later, and the go is kept for it */
	if (l.part) {
		fprintf(stderr, "mp4: the playlist %s could not be read now: the move is kept for it\n", name);
		pl_free(&l);
		return false;
	}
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

static int by_name(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* A record of songs as the plays are kept (src/mp4plays.h). The whole go at
 * once: each line by the path it had before the go, so two songs that swap
 * their paths swap their lines. A song whose new path a line that stays has
 * keeps its line as it is, and so does that one: nothing is written over. */
static bool record_moved(const char *record, const pm_pair *p, int n)
{
	char file[PM_PATH], now[PM_PATH];
	mp_plays r = { 0 };
	char **to = NULL;
	const char **stay = NULL;
	bool ok = true, again;
	int i, moved = 0, changed = 0;

	snprintf(file, sizeof file, "%s/Music/%s", g_card, record);
	mp_load(file, &r);
	/* A record that was not read whole is never written (mp_save says no):
	 * passed over, as a playlist that was not read whole is. It is a
	 * memory of habit, and the songs it could not follow count from none. */
	if (!r.n || r.part) {
		if (r.part) fprintf(stderr, "mp4: %s was not read whole and is never written: its lines stay\n", record);
		mp_free(&r);
		return true;
	}
	to = calloc((size_t)r.n, sizeof *to);
	stay = calloc((size_t)r.n * 2, sizeof *stay);
	if (!to || !stay) ok = false;
	for (i = 0; i < r.n && ok; i++)
		if (mp4moved_rel(g_card, p, n, r.plays[i].song, now, sizeof now) == 1) {
			if (!(to[i] = strdup(now))) ok = false;
			moved++;
		}
	/* The lines that stay, by name, and each line that moves looked for in
	 * them; one found there stays too, which can stop another: again until
	 * none is */
	do {
		int ns = 0, nt = 0;
		const char **took = stay + r.n;

		again = false;
		if (!ok || !moved) break;
		for (i = 0; i < r.n; i++)
			if (to[i]) took[nt++] = to[i];
			else stay[ns++] = r.plays[i].song;
		qsort(stay, (size_t)ns, sizeof *stay, by_name);
		qsort(took, (size_t)nt, sizeof *took, by_name);
		for (i = 0; i < r.n; i++) {
			const char *key = to[i], **two;

			if (!key) continue;
			/* Two lines that would have one path: the second stays */
			two = bsearch(&key, took, (size_t)nt, sizeof *took, by_name);
			while (two && two > took && !strcmp(two[-1], key)) two--;
			if (bsearch(&key, stay, (size_t)ns, sizeof *stay, by_name) || (two && *two != key)) {
				free(to[i]);
				to[i] = NULL;
				moved--;
				again = true;
				break;
			}
		}
	} while (again);
	for (i = 0; i < r.n && ok; i++)
		if (to[i]) {
			free(r.plays[i].song);
			r.plays[i].song = to[i];
			to[i] = NULL;
			changed++;
		}
	/* A record that was not read whole is never written (mp_save says no) */
	if (ok && changed) ok = mp_save(file, &r);
	if (to) for (i = 0; i < r.n; i++) free(to[i]);
	free(to);
	free(stay);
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
	{ .name = "the playlists", .moved = lists_moved },
	{ .name = "the plays", .moved = plays_moved },
	{ .name = "the songs asked for their words", .moved = asked_moved },
	{ .name = "the queue kept for the next start", .moved = kept_moved },
};
const int MP4MOVED_N = (int)(sizeof MP4MOVED / sizeof MP4MOVED[0]);
