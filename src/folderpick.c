/* SPDX-License-Identifier: GPL-3.0-only */
/* See folderpick.h. Moved from src/shelfbuild.c, where it read Roms/ alone,
 * so the second card's games are placed by the same rule. */
#include "folderpick.h"
#include "card2io.h"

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
		if (e->d_name[0] == '.') continue;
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

#define ES_PICK_MAX 12

void lib_folder_choose(const char *root, const char *log, const char *shown,
                       const char *tag, const char *home, const char *es,
                       const char *exts, const roms_dirs *d,
                       char *folder, size_t fn, game_list *out, roms_unread *unread)
{
	lib_folder_choose_seen(root, log, shown, tag, home, es, exts, d, folder, fn, out, unread,
	                       NULL, NULL);
}

void lib_folder_choose_seen(const char *root, const char *log, const char *shown,
                            const char *tag, const char *home, const char *es,
                            const char *exts, const roms_dirs *d,
                            char *folder, size_t fn, game_list *out, roms_unread *unread,
                            lib_seen_fn seen, void *ctx)
{
	system_cfg one;
	const char *there[ES_PICK_MAX];
	game_list lists[ES_PICK_MAX];
	int games[ES_PICK_MAX], n = 0, k, pick, home_games;
	char name[LIB_NAME];

	memset(&one, 0, sizeof one);
	snprintf(one.es, sizeof one.es, "%s", es);
	for (k = 0; n < ES_PICK_MAX && cfg_es_at(&one, k, name, sizeof name); k++) {
		const char *on_card = roms_dirs_find(d, name);

		if (on_card && strcasecmp(on_card, home)) there[n++] = on_card;
	}
	lib_scan_listing_seen(root, home, exts, out, seen, ctx);
	if (unread && lib_read_fault(out->err)) roms_unread_add(unread, home);
	snprintf(folder, fn, "%s", home);
	if (n == 0) return;
	home_games = out->count;
	memset(lists, 0, sizeof lists);
	for (k = 0; k < n; k++) {
		lib_scan_listing_seen(root, there[k], exts, &lists[k], seen, ctx);
		if (unread && lib_read_fault(lists[k].err)) roms_unread_add(unread, there[k]);
		games[k] = lists[k].count;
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
	for (k = 0; k < n; k++) {
		if (k != pick && games[k] > 0)
			fprintf(stderr, "%s: %-16s does not read %s/%s (%d game%s): one folder a shelf, "
			        "%s/%s's\n", log, tag, shown, there[k], games[k], games[k] == 1 ? "" : "s",
			        shown, folder);
		lib_free(&lists[k]);
	}
}
