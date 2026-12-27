/* SPDX-License-Identifier: GPL-3.0-only */
/* See folderpick.h. Moved from src/shelfbuild.c, where it read Roms/ alone,
 * so the second card's games are placed by the same rule. */
#include "folderpick.h"
#include "card2io.h"
#include "macfiles.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

void roms_dirs_read(const char *root, roms_dirs *d)
{
	DIR *dh;
	struct dirent *e;
	int cap = 0;

	d->read = true;
	/* the second card's with no link on the way (src/card2io.h) */
	if (!(dh = card2io_opendir(root))) {
		d->err = errno;
		return;
	}
	for (;;) {
		/* the end, or the card failing to read on (errno) */
		errno = 0;
		if (!(e = readdir(dh))) {
			d->err = errno;
			break;
		}
		if (card_hidden_name(e->d_name)) continue;
		if (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN) continue;
		if (e->d_type == DT_UNKNOWN) {
			char p[LIB_PATH * 2];
			struct stat st;

			snprintf(p, sizeof p, "%s/%s", root, e->d_name);
			if (card2io_stat(p, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
		}
		if (d->n == cap) {
			int more = cap ? cap * 2 : 64;
			char (*bigger)[LIB_NAME] = realloc(d->name, (size_t)more * sizeof *bigger);

			if (!bigger) break;
			d->name = bigger;
			cap = more;
		}
		snprintf(d->name[d->n++], LIB_NAME, "%s", e->d_name);
	}
	closedir(dh);
}

void roms_dirs_free(roms_dirs *d)
{
	free(d->name);
	memset(d, 0, sizeof *d);
}

void roms_unread_add(roms_unread *u, const char *name)
{
	char (*bigger)[LIB_NAME];

	for (int i = 0; i < u->n; i++)
		if (!strcmp(u->name[i], name)) return;
	if (!(bigger = realloc(u->name, (size_t)(u->n + 1) * sizeof *bigger))) return;
	u->name = bigger;
	snprintf(u->name[u->n++], LIB_NAME, "%s", name);
}

void roms_unread_free(roms_unread *u)
{
	free(u->name);
	memset(u, 0, sizeof *u);
}

const char *roms_dirs_find(const roms_dirs *d, const char *name)
{
	for (int i = 0; i < d->n; i++)
		if (!strcasecmp(d->name[i], name)) return d->name[i];
	return NULL;
}

bool sib_lists_add(sib_lists *s, int sib, const char *folder, game_list *list)
{
	sib_list *bigger = realloc(s->of, (size_t)(s->n + 1) * sizeof *bigger), *f;

	if (!bigger) {
		lib_free(list);
		return false;
	}
	s->of = bigger;
	f = &s->of[s->n++];
	memset(f, 0, sizeof *f);
	f->sib = sib;
	snprintf(f->folder, sizeof f->folder, "%s", folder);
	f->list = *list;
	memset(list, 0, sizeof *list);
	for (int k = 0; k < f->list.count; k++) f->list.items[k].sib = (unsigned char)sib;
	return true;
}

void sib_lists_free(sib_lists *s)
{
	for (int i = 0; i < s->n; i++) lib_free(&s->of[i].list);
	free(s->of);
	memset(s, 0, sizeof *s);
}

void lib_folder_choose(const char *root, const char *log, const char *shown,
                       const char *tag, const char *home, const char *es,
                       const char *exts, const roms_dirs *d,
                       char *folder, size_t fn, game_list *out, sib_lists *sibs,
                       roms_unread *unread)
{
	lib_folder_choose_seen(root, log, shown, tag, home, es, exts, d, folder, fn, out, sibs, unread,
	                       NULL, NULL);
}

/* What the folders read before this one hold, under this one's count: the
 * shelf's games so far, never starting over at a sibling's first */
typedef struct {
	lib_seen_fn seen;
	void *ctx;
	int before;
} seen_on;

static void seen_add(int games, void *ctx)
{
	const seen_on *s = ctx;

	s->seen(s->before + games, s->ctx);
}

void lib_folder_choose_seen(const char *root, const char *log, const char *shown,
                            const char *tag, const char *home, const char *es,
                            const char *exts, const roms_dirs *d,
                            char *folder, size_t fn, game_list *out, sib_lists *sibs,
                            roms_unread *unread, lib_seen_fn seen, void *ctx)
{
	seen_on on = { seen, ctx, 0 };
	system_cfg one;
	const char *there[LIB_SIBS];
	const char *names[LIB_SIBS + 1];
	game_list lists[LIB_SIBS], *all[LIB_SIBS + 1];
	lib_left left[LIB_SIBS + 1];
	int number[LIB_SIBS], games[LIB_SIBS], n = 0, k, pick, home_games, nall = 0;
	char name[LIB_NAME];

	memset(sibs, 0, sizeof *sibs);
	memset(&one, 0, sizeof one);
	snprintf(one.es, sizeof one.es, "%s", es);
	for (k = 0; k < LIB_SIBS && cfg_es_at(&one, k, name, sizeof name); k++) {
		const char *on_card = roms_dirs_find(d, name);

		if (!on_card || !strcasecmp(on_card, home)) continue;
		number[n] = k + 1;
		there[n++] = on_card;
	}
	lib_scan_listing_seen(root, home, exts, out, seen, ctx);
	if (unread && lib_read_fault(out->err)) roms_unread_add(unread, home);
	snprintf(folder, fn, "%s", home);
	if (n == 0) return;
	home_games = on.before = out->count;
	memset(lists, 0, sizeof lists);
	for (k = 0; k < n; k++) {
		lib_scan_listing_seen(root, there[k], exts, &lists[k], seen ? seen_add : NULL, &on);
		if (unread && lib_read_fault(lists[k].err)) roms_unread_add(unread, there[k]);
		games[k] = lists[k].count;
		on.before += games[k];
	}
	pick = lib_folder_pick(home_games, games, n);
	if (pick >= 0) {
		fprintf(stderr, "%s: %-16s reads %s/%s (%d game%s): %s/%s has none\n", log, tag, shown,
		        there[pick], games[pick], games[pick] == 1 ? "" : "s", shown, home);
		lib_free(out);
		*out = lists[pick];
		memset(&lists[pick], 0, sizeof lists[pick]);
		snprintf(folder, fn, "%s", there[pick]);
	}
	names[nall] = folder;
	all[nall++] = out;
	for (k = 0; k < n; k++) {
		if (k == pick || games[k] <= 0) {
			lib_free(&lists[k]);
			continue;
		}
		fprintf(stderr, "%s: %-16s reads %s/%s too (%d game%s)\n", log, tag, shown, there[k],
		        games[k], games[k] == 1 ? "" : "s");
		names[nall] = there[k];
		all[nall++] = &lists[k];
	}
	/* A game in two of them once, by the copy with the player's save */
	lib_drop_copies(all, names, nall, exts, left);
	for (k = 0; k < nall; k++) {
		if (left[k].before)
			fprintf(stderr, "%s: %-16s left out %d of %s/%s: on the shelf from a folder before it\n",
			        log, tag, left[k].before, shown, names[k]);
		if (left[k].after)
			fprintf(stderr, "%s: %-16s left out %d of %s/%s: a save of it is another folder's\n",
			        log, tag, left[k].after, shown, names[k]);
	}
	/* Moved into `sibs` once the last has been held against them all */
	for (k = 0; k < n; k++)
		if (k != pick && games[k] > 0) sib_lists_add(sibs, number[k], there[k], &lists[k]);
}

/* Where `saved` has the listing of a folder of this name in any case, with
 * these extensions and not taken yet; -1 for nowhere */
static int saved_at(const saved_lib *saved, const char *name, const char *exts)
{
	for (int i = 0; i < saved->count; i++) {
		const saved_shelf *sh = &saved->shelves[i];

		if (!sh->taken && !strcasecmp(sh->folder, name) && !strcmp(sh->exts, exts)) return i;
	}
	return -1;
}

bool lib_folder_saved(saved_lib *saved, const char *es, const char *exts,
                      char *folder, size_t fn, game_list *out)
{
	system_cfg one;
	char name[LIB_NAME];
	int first = -1;

	memset(&one, 0, sizeof one);
	snprintf(one.es, sizeof one.es, "%s", es);
	for (int k = 0; k < LIB_SIBS && cfg_es_at(&one, k, name, sizeof name); k++) {
		int at = saved_at(saved, name, exts);

		if (at >= 0 && (first < 0 || at < first)) first = at;
	}
	if (first < 0) return false;
	snprintf(folder, fn, "%s", saved->shelves[first].folder);
	return savedlib_take(saved, saved->shelves[first].folder, exts, out);
}

void lib_sibs_saved(saved_lib *saved, const char *es, const char *exts, const char *own,
                    sib_lists *sibs)
{
	system_cfg one;
	char name[LIB_NAME];

	memset(sibs, 0, sizeof *sibs);
	memset(&one, 0, sizeof one);
	snprintf(one.es, sizeof one.es, "%s", es);
	for (int k = 0; k < LIB_SIBS && cfg_es_at(&one, k, name, sizeof name); k++) {
		game_list l = { 0 };
		int at;

		if (!strcasecmp(name, own) || (at = saved_at(saved, name, exts)) < 0) continue;
		if (savedlib_take(saved, saved->shelves[at].folder, exts, &l))
			sib_lists_add(sibs, k + 1, saved->shelves[at].folder, &l);
	}
}
