/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4plays.h. The file:
 *
 *   ZyperOS music plays 1
 *   play <TAB> count <TAB> last <TAB> path
 *
 * The path last and to the line's end, so it needs no escape but a line's
 * end, which no path on the card has (exFAT allows none). */
#include "mp4plays.h"

#include "atomic.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#define MP_MAGIC "ZyperOS music plays 1"
/* The most a record's file is: a hundred thousand songs are a tenth of it */
#define MP_MAX   (64L << 20)

void mp_free(mp_plays *p)
{
	int i;

	for (i = 0; i < p->n; i++) free(p->plays[i].song);
	free(p->plays);
	memset(p, 0, sizeof *p);
}

static mp_play *add(mp_plays *p, const char *song)
{
	if (p->n == p->cap) {
		int more = p->cap ? p->cap * 2 : 128;
		mp_play *bigger = realloc(p->plays, (size_t)more * sizeof *bigger);

		if (!bigger) return NULL;
		p->plays = bigger;
		p->cap = more;
	}
	if (!(p->plays[p->n].song = strdup(song))) return NULL;
	p->plays[p->n].count = 0;
	p->plays[p->n].last = 0;
	return &p->plays[p->n++];
}

bool mp_bump(mp_plays *p, const char *song, long long now)
{
	mp_play *e = NULL;
	int i;

	if (!song || !song[0] || strpbrk(song, "\n\r")) return false;
	for (i = 0; i < p->n && !e; i++)
		if (!strcmp(p->plays[i].song, song)) e = &p->plays[i];
	if (!e && !(e = add(p, song))) return false;
	if (e->count < INT_MAX) e->count++;
	e->last = now;
	return true;
}

/* qsort has no context: the record being ordered stands here */
static const mp_plays *g_p;

static int by_song(const void *a, const void *b)
{
	const int c = strcmp(g_p->plays[*(const int *)a].song, g_p->plays[*(const int *)b].song);

	return c ? c : *(const int *)a - *(const int *)b;
}

/* A song on two lines (a file put together by hand) is in the record once:
 * its counts together, its latest time, at the place of its first line. The
 * lines in their songs' order, so each song's lines are neighbors: every
 * line was compared with every line before it once, and a record of twenty
 * thousand songs was two hundred million comparisons at each load. */
static bool fold(mp_plays *p)
{
	int *ord, i, k, n;

	if (p->n < 2) return true;
	if (!(ord = malloc(sizeof *ord * (size_t)p->n))) return false;
	for (i = 0; i < p->n; i++) ord[i] = i;
	g_p = p;
	qsort(ord, (size_t)p->n, sizeof *ord, by_song);
	for (i = 0; i < p->n; i = k) {
		mp_play *first = &p->plays[ord[i]];

		for (k = i + 1; k < p->n && !strcmp(p->plays[ord[k]].song, first->song); k++) {
			mp_play *again = &p->plays[ord[k]];

			first->count = first->count > INT_MAX - again->count ? INT_MAX : first->count + again->count;
			if (again->last > first->last) first->last = again->last;
			free(again->song);
			again->song = NULL;
		}
	}
	free(ord);
	for (i = n = 0; i < p->n; i++)
		if (p->plays[i].song) p->plays[n++] = p->plays[i];
	p->n = n;
	return true;
}

/* The file's first line, with either line end */
static bool magic(const char *line)
{
	const size_t n = sizeof MP_MAGIC - 1;

	return !strncmp(line, MP_MAGIC, n) && (!strcmp(line + n, "\n") || !strcmp(line + n, "\r\n"));
}

bool mp_load(const char *file, mp_plays *out)
{
	FILE *f;
	char *line = NULL;
	size_t cap = 0;
	ssize_t len;
	struct stat st;

	memset(out, 0, sizeof *out);
	errno = 0;
	if (!(f = fopen(file, "rb"))) {
		/* No file is no record. A file that would not open is one this
		 * record does not have: never written over (mp_save) */
		out->part = errno != ENOENT && errno != ENOTDIR;
		return false;
	}
	/* No record comes near this: a file past it is no record, and is left as it is */
	if (fstat(fileno(f), &st) != 0 || st.st_size > MP_MAX) {
		out->part = true;
		fclose(f);
		return false;
	}
	if ((len = getline(&line, &cap, f)) < 0 || !magic(line)) {
		out->part = ferror(f) != 0;
		free(line);
		fclose(f);
		return false;
	}
	while ((len = getline(&line, &cap, f)) >= 0) {
		long long last;
		int count, at = 0;
		mp_play *e;

		/* A line with no end is a file cut short: what came before it stands */
		if (!len || line[len - 1] != '\n') break;
		line[--len] = '\0';
		if (len && line[len - 1] == '\r') line[--len] = '\0';
		/* A byte that is no text ends this line alone. It was read as the
		 * file's end before, and the next song saved the record without
		 * every line after it. */
		if (strlen(line) != (size_t)len) continue;
		if (sscanf(line, "play\t%d\t%lld\t%n", &count, &last, &at) != 2 || at <= 0 || !line[at] || count <= 0) continue;
		if (!(e = add(out, line + at))) { out->part = true; break; }
		e->count = count;
		e->last = last;
	}
	/* The card stopped giving the file: the rest of it is not here */
	if (ferror(f)) out->part = true;
	free(line);
	fclose(f);
	if (!fold(out)) out->part = true;
	return true;
}

bool mp_save(const char *file, const mp_plays *p)
{
	FILE *f;
	int i;

	if (p->part || !(f = atomic_open(file, 0644))) return false;
	fputs(MP_MAGIC "\n", f);
	for (i = 0; i < p->n; i++) fprintf(f, "play\t%d\t%lld\t%s\n", p->plays[i].count, p->plays[i].last, p->plays[i].song);
	if (ferror(f)) { atomic_abort(f, file); return false; }
	return atomic_commit(f, file);
}

static int by_last(const void *a, const void *b)
{
	const mp_play *x = &g_p->plays[*(const int *)a], *y = &g_p->plays[*(const int *)b];

	if (x->last != y->last) return x->last > y->last ? -1 : 1;
	return *(const int *)a - *(const int *)b;
}

static int by_count(const void *a, const void *b)
{
	const mp_play *x = &g_p->plays[*(const int *)a], *y = &g_p->plays[*(const int *)b];

	if (x->count != y->count) return y->count - x->count;
	return by_last(a, b);
}

static int top(const mp_plays *p, int *out, int max, int (*cmp)(const void *, const void *))
{
	int *all = malloc(sizeof *all * (size_t)(p->n ? p->n : 1)), i, n;

	if (!all) return 0;
	for (i = 0; i < p->n; i++) all[i] = i;
	g_p = p;
	qsort(all, (size_t)p->n, sizeof *all, cmp);
	n = p->n < max ? p->n : max;
	memcpy(out, all, (size_t)n * sizeof *out);
	free(all);
	return n;
}

int mp_recent(const mp_plays *p, int *out, int max) { return top(p, out, max, by_last); }
int mp_most(const mp_plays *p, int *out, int max) { return top(p, out, max, by_count); }
