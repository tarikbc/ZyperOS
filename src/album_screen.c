/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's page. See src/album_screen.h. */
#include "../diatom/src/clipfile.h"
#include "album_screen.h"

#include "album_immich.h"
#include "album_state.h"
#include "album_show.h"
#include "album_view.h"
#include "albumfit.h"
#include "albumkeys_screen.h"
#include "albummend.h"
#include "card2img.h"
#include "artscrape.h"
#include "artshrink.h"
#include "artsrc.h"
#include "card2_shelf.h"
#include "coverkeep.h"
#include "media_screen.h"
#include "mediafetch.h"
#include "snapshelf.h"
#include "about_screen.h"
#include "aout_route.h"
#include "biosfile.h"
#include "clock.h"
#include "confirmq.h"
#include "db.h"
#include "device/desk.h"
#include "ds/focus.h"
#include "ds/glyph.h"
#include "ds/layout.h"
#include "hometoast.h"
#include "home.h"
#include "immich_screen.h"
#include "immichd.h"
#include "immichpics.h"
#include "meshd.h"
#include "i18n.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "library.h"
#include "menumotion.h"
#include "mpage.h"
#include "panel.h"
#include "pixelart.h"
#include "private.h"
#include "shotname.h"
#include "stats.h"
#include "texload.h"
#include "clip_screen.h"
#include "vidstill_img.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"
#include "shelfbuild.h"
#include "spritetex.h"

#include <SDL_image.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* How long the first frame waits for the card's pictures: a card of a few
 * hundred has them by then, and opens with them; a larger one opens at once
 * and has them when they are read */
#define READ_WAIT 100
/* ...and how long it is before the page says that it reads them */
#define READ_SAID 500
/* The pictures asked of the art workers and not yet back, at most: under
 * their queue of 24, so none asked is ever dropped unseen */
#define ASK_MAX 12
/* A tile's and an album's corners, and the size of the words on them */
#define TILE_RADIUS 6
#define CARD_RADIUS 10
/* A game's cover in its album's corner: the side it is read at, and drawn at */
#define COVER_SIDE 96
#define COVER_DRAWN 40
/* A cell of the pixel art on an album with no picture to show, in units */
#define ART_CELL 8

#define ALBUM_SORT_KEY "album.sort"
/* What Sort By was kept as while it had two choices: read where there is no
 * ALBUM_SORT_KEY yet */
#define ALBUM_OLDEST_KEY "album.oldest"
#define ALBUM_ZOOM_KEY "album.zoom"
/* A tile too small for words on it */
#define SMALL_TILE 100
/* How often a long work on many pictures says how far it is, in ms, and how
 * many sizes are read between two looks at the clock */
#define WORK_SAID 100
#define SIZES_EACH 64

static int g_pending;

/* ---- the clock, as src/shotname.h keeps a time -------------------------- */

/* When a picture was taken, as the shelf said it: "today 21:40", "3d ago"
 * (stats_ago's days, and the time it was taken for today and yesterday) */
void album_when_words(long when, char *out, size_t n)
{
	char ago[48], clock[16];
	int y, mo, d, h, mi, s;
	time_t now = time(NULL), then;
	struct tm tm;

	shot_parts(when, &y, &mo, &d, &h, &mi, &s);
	memset(&tm, 0, sizeof tm);
	tm.tm_year = y - 1900;
	tm.tm_mon = mo - 1;
	tm.tm_mday = d;
	tm.tm_hour = h;
	tm.tm_min = mi;
	tm.tm_sec = s;
	tm.tm_isdst = -1;
	then = mktime(&tm);
	stats_ago((long)then, (long)now, ago, sizeof ago);
	if (shot_days_before(when, album_now()) <= 1) {
		strftime(clock, sizeof clock, g_clock24 ? "%H:%M" : "%I:%M %p", &tm);
		snprintf(out, n, "%s %s", ago, clock[0] == '0' && !g_clock24 ? clock + 1 : clock);
	} else {
		snprintf(out, n, "%s", ago);
	}
}

/* ---- names -------------------------------------------------------------- */

void album_path(const alb_item *it, char *out, size_t n)
{
	if (it->days > 0) snprintf(out, n, "%s/%s/%s", P_CARD, ALB_DELETED_DIR, it->path);
	else snprintf(out, n, "%s/%s", P_CARD, it->path);
}

/* The folder of its shelf that a picture's path says, Screenshots/<folder>/,
 * as the shelf spells it (src/library.h, "The folders of one shelf"); NULL for
 * OpenBOR's own pictures and for a folder that is none of them */
static const char *folder_in(const system_cfg *s, const char *path)
{
	const size_t d = strlen(SHOT_DIR);
	const char *has;

	if (strncmp(path, SHOT_DIR "/", d + 1)) return NULL;
	for (int k = 0; (has = lib_shelf_folder(s->home, s->folder, k, NULL)); k++) {
		const size_t l = strlen(has);

		if (l && !strncmp(path + d + 1, has, l) && path[d + 1 + l] == '/') return has;
	}
	return NULL;
}

/* The game of shelf `owner` that the picture at `path` is of, by the part of
 * its name that is the game's: its place on the shelf, -1 for one that is not
 * on the card. Two folders of one shelf can have a game each by that name:
 * the picture is of the one in its own folder. */
static int game_at(app *a, int owner, const char *path, const char *part, size_t plen)
{
	const system_cfg *s = &a->sys.systems[owner];
	const game_list *gl = sys_games_c(&a->view[owner]);
	const char *in = folder_in(s, path);
	char key[256];
	int first = -1;

	for (int k = 0; k < gl->count; k++) {
		if (gl->items[k].folder) continue;
		shot_game_part(gl->items[k].name, key, sizeof key);
		if (strlen(key) != plen || memcmp(key, part, plen)) continue;
		if (!in || !strcmp(game_system_folder(s, &gl->items[k]), in)) return k;
		if (first < 0) first = k;
	}
	return first;
}

/* A game's name as its shelf shows it, from the part of a file's name that
 * is the game's (the hotkey's shot_game_part, OpenBOR's module): the game's
 * own title when it is on the card, else that part as a title */
static void game_title(album_state *st, int owner, const char *path, const char *part, size_t plen, char *out, size_t n)
{
	app *a = st->a;
	char name[256];
	const char *in;
	int k;

	if (owner < 0 || owner >= sys_kept(a)) {
		snprintf(out, n, "%.*s", (int)plen, part);
		return;
	}
	if ((k = game_at(a, owner, path, part, plen)) >= 0) {
		snprintf(out, n, "%s", sys_games_c(&a->view[owner])->items[k].title);
		return;
	}
	snprintf(name, sizeof name, "%.*s", (int)plen, part);
	in = folder_in(&a->sys.systems[owner], path);
	lib_display_title(db_lib(), in ? in : a->sys.systems[owner].folder, "", name, out, n);
}

/* The game of a cover of the player's own that is in Pictures (src/coverkeep.h) */
static bool kept_cover_of(album_state *st, const alb_item *it, int *shelf, int *game)
{
	app *a = st->a;
	char folder[256], name[256];

	if (!coverkeep_path(it->path, folder, sizeof folder, name, sizeof name)) return false;
	for (int i = 0; i < sys_kept(a); i++) {
		const game_list *gl = sys_games_c(&a->view[i]);

		/* A group's games are their systems', and MP4 has none (owner_of) */
		if (a->view[i].owner || is_mp4(&a->sys.systems[i])) continue;
		for (int k = 0; k < gl->count; k++) {
			if (gl->items[k].folder || !coverkeep_is(name, gl->items[k].name) ||
			    strcmp(game_folder(&a->sys.systems[i], &gl->items[k]), folder))
				continue;
			*shelf = i;
			*game = k;
			/* A game may have a name that ends as a second picture's does */
			if (!strcmp(name, gl->items[k].name)) return true;
			for (int j = k + 1; j < gl->count; j++)
				if (!gl->items[j].folder && !strcmp(name, gl->items[j].name) &&
				    !strcmp(game_folder(&a->sys.systems[i], &gl->items[j]), folder))
					*game = j;
			return true;
		}
	}
	return false;
}

bool album_game_of(album_state *st, const alb_item *it, int *shelf, int *game)
{
	int k;

	if (it->kind == ALB_PIC) return kept_cover_of(st, it, shelf, game);
	if (!alb_of_game(it) || it->owner < 0 || it->owner >= sys_kept(st->a)) return false;
	if ((k = game_at(st->a, it->owner, it->path, alb_base(it), it->glen)) < 0) return false;
	*shelf = it->owner;
	*game = k;
	return true;
}

void album_words(album_state *st, const alb_item *it, char *name, size_t nn, char *facts, size_t fn)
{
	app *a = st->a;
	const char *base = alb_base(it), *sys;
	char when[80], game[192];

	if (st->list_imm) {
		album_imm_words(st, it, name, nn, facts, fn);
		return;
	}
	if (it->kind == ALB_PIC) {
		const char *dot = strrchr(base, '.');

		snprintf(name, nn, "%.*s", (int)(dot ? dot - base : (long)strlen(base)), base);
		sys = ALB_PICTURES_DIR;
	} else {
		game_title(st, it->owner, it->path, base, it->glen, name, nn);
		sys = it->owner >= 0 && it->owner < sys_kept(a) ? a->sys.systems[it->owner].name : SHOT_LAUNCHER_DIR;
		/* A clip the player named: that, and its game under it */
		if (it->kind == ALB_CLIP || (it->kind == ALB_VIDEO && !it->lost)) {
			char p[1536], meta[CLIP_META_MOST], own[128] = "";
			FILE *f;

			album_path(it, p, sizeof p);
			if (it->kind == ALB_CLIP) {
				if (clip_meta(p, meta, sizeof meta)) (void)clip_said(meta, "name", own, sizeof own);
			} else if ((f = fopen(p, "rb"))) {
				(void)vidstill_name(f, own, sizeof own);
				fclose(f);
			}
			if (own[0]) {
				snprintf(game, sizeof game, "%s", name);
				snprintf(name, nn, "%s", own);
				sys = game;
			}
		}
	}
	if (it->days > 0) {
		snprintf(facts, fn, TN(S_ALBUM_GOES_IN, it->days), it->days);
	} else {
		album_when_words(it->when, when, sizeof when);
		snprintf(facts, fn, "%s \xc2\xb7 %s", sys, when);
	}
	if (it->ms) {
		const size_t have = strlen(facts);
		char len[24];

		vidstill_time(it->ms, len, sizeof len);
		snprintf(facts + have, fn - have, " \xc2\xb7 %s", len);
	}
}

/* ---- the model ---------------------------------------------------------- */

/* The system a deleted picture was of, by the folder its path kept */
static int owner_of(app *a, const char *path)
{
	const bool bor = !strncmp(path, SHOT_OPENBOR_DIR, strlen(SHOT_OPENBOR_DIR));

	for (int si = 0; si < sys_kept(a); si++) {
		const system_cfg *sc = &a->sys.systems[si];

		if (a->view[si].owner || is_mp4(sc)) continue;
		if (bor ? !strcmp(sc->tag, "OPENBOR") : folder_in(sc, path) != NULL) return si;
	}
	return -1;
}

static void model_free(album_state *st)
{
	free(st->it);
	free(st->del);
	st->it = st->del = NULL;
	st->n = st->ndel = st->nal = 0;
}

static void albums_build(album_state *st);
static void list_build(album_state *st, int cur, int top);

/* What the reader read, taken into the model */
static void model_take(album_state *st)
{
	model_free(st);
	album_read_take(st->rd, &st->it, &st->n, &st->del, &st->ndel);
	st->rd = NULL;
	fprintf(stderr, "album: read the card, %d pictures\n", st->n);
	alb_fav_load(db_lib(), P_CARD, st->it, st->n);
	for (int i = 0; i < st->ndel; i++)
		if (alb_of_game(&st->del[i])) st->del[i].owner = (short)owner_of(st->a, st->del[i].path);
	albums_build(st);
}

/* Recently Deleted read again: its list, a small file, and no folder. Those
 * that were there keep their order, and what Select Several marked. */
static void deleted_read(album_state *st)
{
	alb_item *was = st->del;
	const int nwas = st->ndel;

	st->del = NULL;
	st->ndel = alb_deleted(P_CARD, album_now() / 86400, &st->del);
	if (st->ndel < 0) st->ndel = 0;
	for (int i = 0, k = 0; st->picking && st->list_del && i < nwas && k < st->ndel; i++)
		if (!strcmp(was[i].path, st->del[k].path)) st->del[k++].pick = was[i].pick;
	free(was);
	for (int i = 0; i < st->ndel; i++)
		if (alb_of_game(&st->del[i])) st->del[i].owner = (short)owner_of(st->a, st->del[i].path);
}

/* The albums and their names, from the pictures in memory */
static void albums_build(album_state *st)
{
	if (st->tab == ALBUM_TAB_IMMICH) {
		album_imm_albums(st);
		return;
	}
	st->nal = alb_albums(st->it, st->n, st->del, st->ndel, st->al, ALBUM_ALBUMS);
	for (int i = 0; i < st->nal; i++) {
		const alb_album *al = &st->al[i];

		switch (al->kind) {
		case ALB_A_FAV: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", T(S_LIBRARY_FAVORITES)); break;
		case ALB_A_PICS: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", ALB_PICTURES_DIR); break;
		case ALB_A_VIDEOS: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", T(S_ALBUM_VIDEOS)); break;
		case ALB_A_DELETED: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", T(S_ALBUM_DELETED)); break;
		case ALB_A_GAME:
			if (al->owner < 0) snprintf(st->al_name[i], sizeof st->al_name[i], "%s", al->game);
			else game_title(st, al->owner, st->it[al->first].path, al->game, strlen(al->game), st->al_name[i], sizeof st->al_name[i]);
			break;
		case ALB_A_IMMICH: break;
		}
	}
}

/* ---- what is in sight --------------------------------------------------- */

static bool pictures(const album_state *st)
{
	return st->tab == ALBUM_TAB_LIBRARY || st->open >= 0;
}

bool pictures_in_sight(const album_state *st)
{
	return pictures(st);
}

/* What the page in sight can be sorted by, in the menu's order: the server
 * gives its photos by their date alone, and a game's album or Pictures is all
 * of one name */
static int sorts_of(const album_state *st, alb_sort out[ALB_SORTS])
{
	const alb_album_kind in = st->open >= 0 ? st->al[st->open].kind : ALB_A_FAV;
	int n = 0;

	out[n++] = ALB_S_NEWEST;
	out[n++] = ALB_S_OLDEST;
	if (st->tab == ALBUM_TAB_IMMICH) return n;
	if (in == ALB_A_FAV || in == ALB_A_VIDEOS) {
		out[n++] = ALB_S_GAME;
		out[n++] = ALB_S_SYSTEM;
	}
	out[n++] = ALB_S_LARGEST;
	return n;
}

alb_sort album_sort_now(const album_state *st)
{
	alb_sort s[ALB_SORTS];

	for (int i = sorts_of(st, s); i-- > 0;)
		if (s[i] == st->sort) return st->sort;
	return ALB_S_NEWEST;
}

/* ---- Select Several ------------------------------------------------------ */

/* A picture's mark (alb_item.pick): picked, or what was to be done to it is
 * done and the list does not know it yet (all_out) */
enum { PICK_NONE, PICK_ON, PICK_DONE };

static bool picked(const album_state *st, int i)
{
	return st->list_imm ? st->sel && st->sel[i] : album_at(st, i)->pick != PICK_NONE;
}

/* A recording that waits to be made whole, or could not be, is not picked with
 * others: what can be done to it is its own (Details) */
static bool may_pick(const album_state *st, int i)
{
	return !album_at(st, i)->lost;
}

static void pick_set(album_state *st, int i, bool on)
{
	if (picked(st, i) == on || (on && !may_pick(st, i))) return;
	if (st->list_imm) st->sel[i] = on;
	else album_at(st, i)->pick = on ? PICK_ON : PICK_NONE;
	st->nsel += on ? 1 : -1;
}

/* Every one in sight that can be is picked */
static bool all_picked(const album_state *st)
{
	int n = 0;

	if (!st->nsel) return false;
	for (int i = 0; i < st->nlist && n <= st->nsel; i++) n += may_pick(st, i);
	return n == st->nsel;
}

static void pick_stop(album_state *st)
{
	for (int i = 0; i < st->n; i++) st->it[i].pick = PICK_NONE;
	for (int i = 0; i < st->ndel; i++) st->del[i].pick = PICK_NONE;
	free(st->sel);
	st->sel = NULL;
	st->nsel = 0;
	if (st->picking) st->pick_at = anim_now() | 1;
	st->picking = false;
}

static bool pick_start(album_state *st)
{
	pick_stop(st);
	if (st->list_imm && !(st->sel = calloc((size_t)(st->nlist + 1), sizeof *st->sel))) return false;
	st->sel_of = st->nlist;
	st->picking = true;
	st->pick_at = anim_now() | 1;
	return true;
}

/* The list was made again: how many of it are picked, or nothing to pick from */
static void pick_again(album_state *st)
{
	if (!st->picking) return;
	if (!pictures(st) || !st->nlist) { pick_stop(st); return; }
	st->nsel = 0;
	for (int i = 0; i < st->nlist; i++) st->nsel += picked(st, i);
}

static void tex_free(album_state *st)
{
	for (int i = 0; i < st->ntex; i++)
		if (st->tex[i].t) SDL_DestroyTexture(st->tex[i].t);
	for (int i = 0; st->cov && i < st->ntex; i++)
		if (st->cov[i].t) SDL_DestroyTexture(st->cov[i].t);
	free(st->cov);
	st->cov = NULL;
	free(st->tex);
	st->tex = NULL;
	st->ntex = 0;
	st->win_first = 0;
	st->win_last = -1;
	st->said_read = false;
	for (int i = 0; i < 4; i++) {
		if (st->art[i]) SDL_DestroyTexture(st->art[i]);
		st->art[i] = NULL;
	}
	if (st->view.t) SDL_DestroyTexture(st->view.t);
	memset(&st->view, 0, sizeof st->view);
	st->view_for = -1;
	/* What was asked is for places that are no more */
	texload_bump();
	g_pending = 0;
}

static void ring_rest(album_state *st)
{
	if (st->cur >= 0 && st->cur < st->lay.n) {
		const alb_cell *c = &st->lay.cell[st->cur];

		st->ring_to[0] = (float)c->x;
		st->ring_to[1] = (float)c->y;
		st->ring_to[2] = (float)c->w;
		st->ring_to[3] = (float)c->h;
	}
	memcpy(st->ring_from, st->ring_to, sizeof st->ring_from);
	st->ring_at = 0;
}

/* The longer side a cell's picture is read at: no less than the cell is on
 * the panel, so none is drawn larger than it was read, and no more than
 * that needs. A tile is cut square from a picture, mostly of 4:3. */
static int tile_side(const album_state *st)
{
	float px = st->lay.n ? (float)st->lay.cell[0].w * ds_focus_k() * (pictures(st) ? 4.0f / 3 : 1) : 0;

	return px <= 128 ? 128 : px <= 256 ? 256 : 512;
}

/* The server's photos so far, laid out: the list, and where each sits */
static void imm_lay(album_state *st, int n)
{
	long *key = n > 0 ? malloc((size_t)n * sizeof *key) : NULL;
	int *list = n > 0 ? realloc(st->list, (size_t)n * sizeof *list) : NULL;

	if (list) st->list = list;
	if (!key || !list) n = 0;
	for (int i = 0; i < n; i++) list[i] = i;
	if (n) album_imm_keys(st, key, album_now());
	st->nlist = n;
	alb_lay_free(&st->lay);
	alb_lay_photos(key, n, !album_imm_headed(st), alb_zoom_tile(st->zoom), ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, &st->lay);
	free(key);
	/* Those that came while several are picked are not */
	if (st->sel && n > st->sel_of) {
		bool *sel = realloc(st->sel, (size_t)(n + 1) * sizeof *sel);

		if (!sel) { pick_stop(st); return; }
		memset(sel + st->sel_of, 0, (size_t)(n - st->sel_of + 1) * sizeof *sel);
		st->sel = sel;
		st->sel_of = n;
	}
}

/* More of them came: they go after the ones there are, whose places,
 * pictures and the focus stay as they are. Or the list is another now, and
 * can be shorter, or empty: the focus stays on its photo where that is still
 * there, and else on the last place before it. */
static void imm_grow(album_state *st)
{
	bool other = album_imm_another(st);
	int was = st->ntex, n = album_imm_begin(st), to = st->cur < n ? st->cur : n - 1;
	album_tex *tex;

	if (!other && was && n == was) return;
	if (other || !was || n < was) {
		for (int i = 0; i < n && st->focus_id[0]; i++)
			if (!strcmp(album_imm_item(st, i)->path, st->focus_id)) { to = i; break; }
		st->list_no++;
		pick_stop(st);          /* its places are other photos' now */
		list_build(st, to, st->top_to);
		return;
	}
	imm_lay(st, n);
	if (!(tex = realloc(st->tex, (size_t)st->lay.n * sizeof *tex))) { list_build(st, st->cur, st->top_to); return; }
	memset(tex + was, 0, (size_t)(st->lay.n - was) * sizeof *tex);
	st->tex = tex;
	st->ntex = st->lay.n;
}

/* The heading a picture of the card is under when the sort goes by a name:
 * its game's as its album says it, or its system's; `last` is the album the
 * one before it was in, which the next is mostly in too */
static const char *sort_word(const album_state *st, alb_sort by, const alb_item *it, int *last)
{
	const app *a = st->a;

	if (it->kind == ALB_PIC) return ALB_PICTURES_DIR;
	for (int k = *last, i = 0; by == ALB_S_GAME && i < st->nal; i++, k = k + 1 < st->nal ? k + 1 : 0)
		if (st->al[k].kind == ALB_A_GAME && alb_in_album(&st->al[k], it)) return st->al_name[*last = k];
	return it->owner >= 0 && it->owner < sys_kept(a) ? a->sys.systems[it->owner].name : SHOT_LAUNCHER_DIR;
}

/* The list's `n` places, the newest first, put in the order of `by`, with the
 * heading of each where that goes by a name. With no memory they stay. */
static void list_sort(album_state *st, alb_sort by, alb_item *it, int n)
{
	const bool named = by == ALB_S_GAME || by == ALB_S_SYSTEM;
	const char **word = named && n ? malloc((size_t)n * sizeof *word) : NULL;
	long long *bytes = by == ALB_S_LARGEST && n ? malloc((size_t)n * sizeof *bytes) : NULL;
	int last = 0;

	for (int i = 0; i < n; i++) {
		if (word) word[i] = sort_word(st, by, &it[st->list[i]], &last);
		if (bytes) {
			alb_sizes(P_CARD, &it[st->list[i]], 1, NULL);
			bytes[i] = it[st->list[i]].bytes;
		}
	}
	if ((!named || word) && (by != ALB_S_LARGEST || bytes) && alb_order(by, st->list, word, bytes, n)) st->word = word;
	else free(word);
	free(bytes);
}

/* The list in sight and its layout, made from the model; the focus on `cur`
 * or the last place before it, the scroll at `top` or as near as shows it */
static void list_build(album_state *st, int cur, int top)
{
	long *key = NULL, now = album_now();
	int n = 0;

	tex_free(st);
	alb_lay_free(&st->lay);
	free(st->list);
	free(st->word);
	st->list = NULL;
	st->word = NULL;
	st->nlist = 0;
	st->list_del = st->list_imm = false;
	st->words_for = -1;

	if (!pictures(st)) {
		alb_lay_albums(st->nal, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, &st->lay);
	} else if (st->tab == ALBUM_TAB_IMMICH) {
		st->list_imm = true;
		imm_lay(st, album_imm_begin(st));
	} else {
		const alb_album *al = st->open >= 0 ? &st->al[st->open] : NULL;
		alb_item *src = st->it;
		int count = st->n;
		alb_sort by = album_sort_now(st);

		/* Recently Deleted stays as it is, the one deleted last first */
		if (al && al->kind == ALB_A_DELETED) {
			src = st->del;
			count = st->ndel;
			st->list_del = true;
			by = ALB_S_NEWEST;
		}
		if (count > 0) {
			st->list = malloc((size_t)count * sizeof *st->list);
			key = malloc((size_t)count * sizeof *key);
		}
		if (st->list && key) {
			for (int i = 0; i < count; i++)
				if (!al || alb_in_album(al, &src[i])) st->list[n++] = i;
			list_sort(st, by, src, n);
			for (int i = 0; i < n; i++) {
				alb_head h;

				if (st->word) {
					key[i] = i && !strcmp(st->word[i], st->word[i - 1]) ? key[i - 1] : i;
					continue;
				}
				alb_head_of(src[st->list[i]].when, now, album_group(st), &h);
				key[i] = h.key;
			}
		}
		st->nlist = n;
		alb_lay_photos(key, n, (al && !st->word) || by == ALB_S_LARGEST, alb_zoom_tile(st->zoom), ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, &st->lay);
		free(key);
	}
	st->zoom_at = 0;
	st->tile_side = tile_side(st);
	if (st->lay.n > 0) {
		st->tex = calloc((size_t)st->lay.n, sizeof *st->tex);
		st->ntex = st->tex ? st->lay.n : 0;
		if (st->ntex && !pictures(st)) st->cov = calloc((size_t)st->lay.n, sizeof *st->cov);
	}
	st->cur = cur < 0 ? 0 : cur >= st->lay.n ? st->lay.n - 1 : cur;
	if (st->cur < 0) st->cur = 0;
	st->top_from = st->top_to = alb_aim(&st->lay, st->cur, top);
	st->top_at = 0;
	ring_rest(st);
	pick_again(st);
}

/* The pictures the list has read, kept across a change of it: a picture
 * that is still in the list keeps its texture, so a Delete leaves the others
 * on the screen and reads nothing again. */
typedef struct {
	int was, of;            /* its place in the list before, and how many that had */
	char path[256];
	album_tex x;
} kept_tex;

/* Takes them out of the list, which then frees none of them */
static int tex_keep(album_state *st, kept_tex **out)
{
	kept_tex *k;
	int n = 0;

	*out = NULL;
	if (!pictures(st) || !st->tex) return 0;
	for (int i = 0; i < st->ntex && i < st->nlist; i++) n += st->tex[i].t != NULL;
	if (!n || !(k = malloc((size_t)n * sizeof *k))) return 0;
	n = 0;
	for (int i = 0; i < st->ntex && i < st->nlist; i++) {
		if (!st->tex[i].t) continue;
		k[n].was = i;
		k[n].of = st->nlist;
		snprintf(k[n].path, sizeof k[n].path, "%s", album_at(st, i)->path);
		k[n++].x = st->tex[i];
		memset(&st->tex[i], 0, sizeof st->tex[i]);
	}
	*out = k;
	return n;
}

/* ...and puts each back where its picture is now: one come moves the rest by
 * one, and as many as left move them by that many at most. One whose picture
 * left is freed. */
static void tex_back(album_state *st, kept_tex *k, int n)
{
	for (int j = 0; j < n; j++) {
		const int left = k[j].of - st->nlist;
		int to = -1;

		for (int d = 1; pictures(st) && st->tex && d >= -(left > 1 ? left : 1) && to < 0; d--) {
			int i = k[j].was + d;

			if (i >= 0 && i < st->ntex && i < st->nlist && !st->tex[i].t && !strcmp(album_at(st, i)->path, k[j].path)) to = i;
		}
		if (to < 0) {
			SDL_DestroyTexture(k[j].x.t);
		} else {
			st->tex[to] = k[j].x;
			st->tex[to].asked = false;
		}
	}
	free(k);
}

/* The albums and the list again after the model changed, the focus on place
 * `cur` or the last one before it */
static void list_again(album_state *st, int cur)
{
	int open_kind = st->open >= 0 ? (int)st->al[st->open].kind : -1;
	short owner = st->open >= 0 ? st->al[st->open].owner : -1;
	char game[128] = "";

	if (st->open >= 0) snprintf(game, sizeof game, "%s", st->al[st->open].game);
	albums_build(st);
	/* The album that was open, where it is now: a game's can have moved,
	 * or gone with its last picture */
	if (open_kind >= 0) {
		st->open = -1;
		for (int i = 0; i < st->nal; i++)
			if ((int)st->al[i].kind == open_kind && st->al[i].owner == owner && !strcmp(st->al[i].game, game)) st->open = i;
		if (st->open < 0) {
			st->tab = ALBUM_TAB_ALBUMS;
			cur = st->keep_cur[ALBUM_TAB_ALBUMS];
		}
	}
	list_build(st, cur, st->top_to);
}

/* The deleted picture at place `at` went back where it was: into the card's
 * pictures at its place in their order, the card not read */
static void album_came_back(album_state *st, int at, alb_item x)
{
	kept_tex *k;
	int n = tex_keep(st, &k);

	x.days = 0;
	x.fav = x.pick = 0;
	alb_put_in(&st->it, &st->n, &x);
	deleted_read(st);
	list_again(st, at);
	tex_back(st, k, n);
}

/* The card's own picture at place `at` of the list in sight, to be changed:
 * never asked of the server's photos (list_imm) or the deleted ones, whose
 * places are in lists of their own */
static alb_item *card_item(album_state *st, int at)
{
#ifdef ZYPEROS_DESK
	if (st->list_imm || st->list_del || at < 0 || at >= st->nlist || st->list[at] >= st->n) {
		fprintf(stderr, "album: place %d is none of the card's pictures\n", at);
		abort();
	}
#endif
	return &st->it[st->list[at]];
}

bool album_mended_here(album_state *st, int at)
{
	alb_item *it, x;
	char rel[600], was[600];

	if (st->list_imm || st->list_del) return false;
	it = card_item(st, at);
	if (it->lost != ALB_MENDING) return false;
	for (int s = st->mended; albmend_next(&s, rel, sizeof rel);)
		if (albmend_was(s - 1, was, sizeof was) && !strcmp(was, it->path) && alb_one(P_CARD, rel, it->owner, &x) &&
		    x.lost != ALB_MENDING) {
			*it = x;
			return true;
		}
	return false;
}

/* The recordings that were made whole, or given up, while the page is open
 * (src/albummend.h), each at its place, the focus on the picture it was on. Not
 * while the card is read: what that read may have it already, or not. */
static void mended_in(album_state *st)
{
	char rel[600], was[600];

	clip_trimmed_in(st);
	if (late_work_may()) albmend_go(P_CARD);
	if (albmend_full(rel, sizeof rel)) hometoast_about(TOASTART_CAMERA, TOAST_WARNING, T(S_ALBUM_MEND_FULL), T(S_ALBUM_MEND_DO), false);
	while (!st->rd && albmend_next(&st->mended, rel, sizeof rel)) {
		const bool imm = st->tab == ALBUM_TAB_IMMICH;      /* its lists are the server's */
		int on = pictures(st) && !imm && !st->list_del && st->nlist ? st->list[st->cur] : -1, at, n;
		int had = -1;
		kept_tex *k;
		alb_item x;

		if (!albmend_was(st->mended - 1, was, sizeof was)) was[0] = '\0';
		for (int i = 0; i < st->n && had < 0; i++)
			if (!strcmp(st->it[i].path, rel) || !strcmp(st->it[i].path, was)) had = i;
		if (had >= 0 && st->it[had].lost != ALB_MENDING) continue;
		if (!alb_one(P_CARD, rel, owner_of(st->a, rel), &x)) continue;
		if (x.lost == ALB_LOST) {
			const char *base = strrchr(rel, '/');
			char game[256];
			long when;

			base = base ? base + 1 : rel;
			hometoast_show(&(notice){ .head = T(S_ALBUM_BROKEN),
			                          .body = shot_parse(base, game, sizeof game, &when) ? game : base, .art = TOASTART_CAMERA,
			                          .tone = TOAST_FAILED, .whole = true }, NULL, NULL, 0);
		}
		if (had >= 0) {
			/* It waited in the list: what it is now, where it was */
			st->it[had] = x;
			for (int i = 0; pictures(st) && !imm && !st->list_del && i < st->ntex && i < st->nlist; i++)
				if (st->list[i] == had) st->tex[i].failed = false;
			st->words_for = -1;
			redraw_now();
			continue;
		}
		if (imm) {
			/* The card's lists are made again with their tab (turn_tab) */
			alb_put_in(&st->it, &st->n, &x);
			continue;
		}
		n = tex_keep(st, &k);
		if ((at = alb_put_in(&st->it, &st->n, &x)) >= 0) {
			list_again(st, st->cur);
			if (on >= at) on++;
			for (int i = 0; on >= 0 && !st->list_del && i < st->nlist; i++)
				if (st->list[i] == on && i != st->cur) {
					list_build(st, i, st->top_to);
					break;
				}
		}
		tex_back(st, k, n);
	}
}

void album_new_in(album_state *st, const char *rel)
{
	const int on = pictures(st) && !st->list_imm && !st->list_del && st->nlist ? st->list[st->cur] : -1;
	kept_tex *k;
	alb_item x;
	int at, n;

	/* While the card is read, that read has it or the next one does */
	if (st->rd || !alb_one(P_CARD, rel, owner_of(st->a, rel), &x)) return;
	for (int i = 0; i < st->n; i++)
		if (!strcmp(st->it[i].path, rel)) return;
	n = tex_keep(st, &k);
	if ((at = alb_put_in(&st->it, &st->n, &x)) >= 0) {
		list_again(st, st->cur);
		for (int i = 0; on >= 0 && i < st->nlist; i++)
			if (st->list[i] == on + (on >= at) && i != st->cur) {
				list_build(st, i, st->top_to);
				break;
			}
	}
	tex_back(st, k, n);
}

/* The picture at place `at` left the list in sight (deleted, deleted
 * forever, or no favorite any more in Favorites): the model changed in
 * memory, the card not read. `gone` when it left the card's pictures too. */
static void album_left(album_state *st, int at, bool gone)
{
	kept_tex *k;
	int n = tex_keep(st, &k);

	if (gone && !st->list_del) {
		int i = (int)(card_item(st, at) - st->it);

		memmove(&st->it[i], &st->it[i + 1], (size_t)(st->n - i - 1) * sizeof *st->it);
		st->n--;
	}
	if (gone) deleted_read(st);
	list_again(st, at);
	tex_back(st, k, n);
}

/* ---- motion ------------------------------------------------------------- */

static float glide(float from, float to, unsigned at, unsigned now, unsigned ms)
{
	float t;

	if (!at || now - at >= ms) return to;
	t = ds_out((float)(now - at) / (float)ms);
	return from + (to - from) * t;
}

static float top_now(const album_state *st, unsigned now)
{
	return glide((float)st->top_from, (float)st->top_to, st->top_at, now, DS_MS_MOVE);
}

/* A zoom of the grid under way */
static bool zooming(const album_state *st, unsigned now)
{
	return st->zoom_at && now - st->zoom_at < DS_MS_MOVE;
}

/* The grid at another zoom: the focus stays on its picture, which stays
 * about where it is on the screen, and every texture read is kept (one read
 * small shows at once and is read again larger). */
static void zoom_to(album_state *st, int z)
{
	const alb_cell *c;
	kept_tex *k;
	unsigned now = anim_now();
	float s, x, y;
	int n, first = st->win_first, last = st->win_last, top;

	if (z == st->zoom) return;
	st->zoom = z;
	db_set_int(db_dev(), ALBUM_ZOOM_KEY, z);
	if (!pictures(st) || !st->lay.n) return;
	c = &st->lay.cell[st->cur];
	s = (float)c->w;
	x = (float)c->x + (float)c->w / 2;
	y = (float)c->y + (float)c->h / 2 - top_now(st, now);
	n = tex_keep(st, &k);
	list_build(st, st->cur, 0);
	tex_back(st, k, n);
	if (!st->lay.n) return;
	c = &st->lay.cell[st->cur];
	top = (int)lroundf((float)c->y + (float)c->h / 2 - y);
	st->top_from = st->top_to = alb_aim(&st->lay, st->cur, top);
	/* The cells that have a texture stay in the window while it zooms */
	st->win_first = first;
	st->win_last = last;
	st->zoom_s = s / (float)c->w;
	st->zoom_x = x;
	st->zoom_y = y;
	st->zoom_at = now ? now : 1;
}

static void focus_to(album_state *st, int to)
{
	unsigned now = anim_now();
	const alb_cell *c = &st->lay.cell[to];

	for (int k = 0; k < 4; k++) st->ring_from[k] = glide(st->ring_from[k], st->ring_to[k], st->ring_at, now, DS_MS_QUICK);
	st->top_from = (int)lroundf(top_now(st, now));
	st->cur = to;
	st->top_to = alb_aim(&st->lay, to, st->top_to);
	st->ring_to[0] = (float)c->x;
	st->ring_to[1] = (float)c->y;
	st->ring_to[2] = (float)c->w;
	st->ring_to[3] = (float)c->h;
	st->top_at = st->ring_at = now ? now : 1;
	st->words_for = -1;
}

/* ---- pictures ----------------------------------------------------------- */

SDL_Texture *album_load_now(SDL_Renderer *r, const char *path, int max_side, int *w, int *h)
{
	SDL_Surface *s = vidstill_named(path) ? vidstill_load(path) : albumfit_reads(path) ? card2_img_load(path) : NULL;
	SDL_Texture *t;

	s = max_side < 0 ? albumfit_tile(s, -max_side) : albumfit_shrink(s, max_side);
	if (!s) return NULL;
	t = SDL_CreateTextureFromSurface(r, s);
	if (t) {
		*w = s->w;
		*h = s->h;
	}
	SDL_FreeSurface(s);
	return t;
}

/* The picture a cell shows: a picture's own, an album's newest */
static const alb_item *cell_item(const album_state *st, int i)
{
	if (pictures(st)) return album_at(st, i);
	if (st->al[i].first < 0 || st->al[i].kind == ALB_A_DELETED) return NULL;
	return &st->it[st->al[i].first];
}

/* A picture read, in place of one read smaller where there was one */
static void tex_put(album_state *st, album_tex *x, SDL_Surface *s, int side)
{
	SDL_Texture *t = SDL_CreateTextureFromSurface(st->a->r, s);

	if (t) {
		if (x->t) SDL_DestroyTexture(x->t);
		x->t = t;
		x->w = s->w;
		x->h = s->h;
	}
	x->side = side;
	x->failed = !x->t;
}

static void album_got(void *ctx, texload_got *g)
{
	album_state *st = ctx;

	if (g->sys == ALBUM_TILE_SYS) {
		album_tex *x = g->idx >= 0 && g->idx < st->ntex ? &st->tex[g->idx] : NULL;

		if (g_pending > 0) g_pending--;
		if (x) {
			x->asked = false;      /* one that left the window on the way is asked again when it is back */
			/* One read larger that failed leaves the smaller, and is not
			 * asked again every frame */
			if (!g->surf) {
				x->failed = !x->t;
				x->side = st->tile_side;
			} else if (g->idx >= st->win_first && g->idx <= st->win_last) tex_put(st, x, g->surf, st->tile_side);
		}
	}
	if (g->sys == ALBUM_COVER_SYS) {
		album_tex *x = st->cov && g->idx >= 0 && g->idx < st->ntex ? &st->cov[g->idx] : NULL;

		if (g_pending > 0) g_pending--;
		if (x && !x->t && g->surf) {
			x->t = SDL_CreateTextureFromSurface(st->a->r, g->surf);
			x->w = g->surf->w;
			x->h = g->surf->h;
		}
		if (x) x->failed = !x->t;
	}
	if (g->sys == ALBUM_VIEW_SYS && g->idx == st->view_for) {
		st->view.asked = false;
		/* A second read, larger, that failed leaves the first */
		if (g->surf) tex_put(st, &st->view, g->surf, st->view_side);
		else if (st->view.t) st->view.side = st->view_side;
		else st->view.failed = true;
	}
	if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
	/* Every picture in sight read, said once a list: for the checks */
	if (!st->said_read && st->win_last >= st->win_first) {
		bool all = true;

		for (int i = st->win_first; all && i <= st->win_last && i < st->ntex; i++)
			all = st->tex[i].t || st->tex[i].failed;
		if (all) {
			st->said_read = true;
			fprintf(stderr, "album: in sight read\n");
		}
	}
}

/* The page that is open, for a picture that comes while a menu, a question
 * or a message is over it: those draw the page under them through the
 * shelf's own pass, which takes what the workers made (shelf_put) */
static album_state *g_page;

bool album_put(texload_got *g)
{
	if (g->sys == ALBUM_SHOW_SYS) {
		album_show_got(g);
		return true;
	}
	if (g->sys != ALBUM_TILE_SYS && g->sys != ALBUM_VIEW_SYS && g->sys != ALBUM_COVER_SYS) return false;
	if (g_page) {
		album_got(g_page, g);
	} else if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
	return true;
}

/* What the server sent since the last pass */
static void imm_pass(album_state *st)
{
	/* The photo in focus, by its id: its place is the list's, which can go */
	if (st->list_imm && st->cur >= 0 && st->cur < st->nlist) snprintf(st->focus_id, sizeof st->focus_id, "%s", album_at(st, st->cur)->path);
	else st->focus_id[0] = '\0';
	if (!album_imm_pass(st)) return;
	if (st->open >= 0) {
		imm_grow(st);
	} else {
		albums_build(st);
		list_build(st, st->cur, st->top_to);
	}
}

/* What was asked and will not come: another part (MP4, a list Sync brought)
 * told the workers to let go of everything */
void album_ask_again(album_state *st)
{
	const unsigned gen = texload_gen();

	if (gen == st->asked_gen) return;
	st->asked_gen = gen;
	g_pending = 0;
	st->view.asked = false;
	for (int i = 0; i < st->ntex; i++) {
		st->tex[i].asked = false;
		if (st->cov) st->cov[i].asked = false;
	}
}

static void textures(album_state *st, int top);

void album_tick(album_state *st)
{
	/* The strip's pictures after a fast step, whose turn had not come */
	textures(st, st->top_to);
	texload_deliver(theme_index(), album_got, st);
	imm_pass(st);
}

/* The box art of the game an album is of; false for an album that is no
 * game's, a game no longer on the card, or one with no cover */
static bool cover_path(album_state *st, const alb_album *al, char *out, size_t n)
{
	app *a = st->a;
	const system_cfg *s;
	const game_entry *g;
	struct stat sb;
	int k;

	if (al->kind != ALB_A_GAME || al->owner < 0 || al->owner >= sys_kept(a) || al->first < 0 || al->first >= st->n) return false;
	if ((k = game_at(a, al->owner, st->it[al->first].path, al->game, strlen(al->game))) < 0) return false;
	s = &a->sys.systems[al->owner];
	g = &sys_games_c(&a->view[al->owner])->items[k];
	box_art_path(game_roms_root(s, g), game_folder(s, g), g->name, out, n);
	return stat(out, &sb) == 0 && sb.st_size > 0;
}

/* The cells near the window get their pictures, the nearest to the focus
 * first; those that left it give theirs back, but for while the grid zooms */
static void textures(album_state *st, int top)
{
	int first, last;
	bool hold = zooming(st, anim_now()) && st->win_last >= st->win_first;

	album_ask_again(st);
	if (!st->ntex) return;
	alb_window(&st->lay, top, &first, &last);
	/* A wide canvas's strip reaches past the rows round the focus */
	if (st->strip && st->cur >= first && st->cur <= last) {
		if (first > st->cur - st->strip) first = st->cur > st->strip ? st->cur - st->strip : 0;
		if (last < st->cur + st->strip) last = st->cur + st->strip < st->ntex ? st->cur + st->strip : st->ntex - 1;
	}
	for (int i = st->win_first; !hold && i <= st->win_last && i < st->ntex; i++) {
		album_tex *x = &st->tex[i];

		if ((i < first || i > last) && x->t) {
			SDL_DestroyTexture(x->t);
			x->t = NULL;
		}
	}
	st->win_first = hold && st->win_first < first ? st->win_first : first;
	st->win_last = hold && st->win_last > last ? st->win_last : last;
	for (int d = 0; d <= last - first; d++) {
		for (int s = -1; s <= 1; s += 2) {
			int i = st->cur + s * d;
			const alb_item *it;
			album_tex *x;
			char path[1536];

			if (i < first || i > last || i >= st->ntex || (d == 0 && s > 0)) continue;
			x = &st->tex[i];
			if (x->asked || x->failed || (x->t && (x->side >= st->tile_side || !album_tex_cut(x)))) continue;
			if (st->tab == ALBUM_TAB_IMMICH) {
				if (!album_imm_tile(st, i, path, sizeof path)) continue;
			} else {
				if (!(it = cell_item(st, i))) continue;
				if (it->lost) { x->failed = true; continue; }   /* nothing in it to show */
				album_path(it, path, sizeof path);
			}
			if (!texload_running()) {
				if (x->t) SDL_DestroyTexture(x->t);
				x->t = album_load_now(st->a->r, path, -st->tile_side, &x->w, &x->h);
				x->side = st->tile_side;
				x->failed = !x->t;
			} else if (g_pending < ASK_MAX && texload_want_fit(ALBUM_TILE_SYS, i, path, -st->tile_side)) {
				x->asked = true;
				g_pending++;
			}
		}
	}
	if (st->tab == ALBUM_TAB_IMMICH) album_imm_asked(st);
	/* A game's album has the game's cover small in its corner, as the
	 * shelf's card of a screenshot had: its own box art, where it has one */
	for (int i = first; st->cov && i <= last && i < st->ntex; i++) {
		album_tex *x = &st->cov[i];
		char path[1536];

		if (x->t || x->asked || x->failed) continue;
		if (!cover_path(st, &st->al[i], path, sizeof path)) { x->failed = true; continue; }
		if (!texload_running()) {
			x->t = album_load_now(st->a->r, path, COVER_SIDE, &x->w, &x->h);
			x->failed = !x->t;
			x->asked = true;
		} else if (g_pending < ASK_MAX && texload_want_fit(ALBUM_COVER_SYS, i, path, -COVER_SIDE)) {
			x->asked = true;
			g_pending++;
		}
	}
}

/* ---- the frame ---------------------------------------------------------- */

static void heading_words(const alb_head *h, char *out, size_t n)
{
	static const str_id WDAY[7] = { S_ALBUM_WDAY_SUN, S_ALBUM_WDAY_MON, S_ALBUM_WDAY_TUE, S_ALBUM_WDAY_WED,
	                                S_ALBUM_WDAY_THU, S_ALBUM_WDAY_FRI, S_ALBUM_WDAY_SAT };

	switch (h->kind) {
	case ALB_H_TODAY: snprintf(out, n, "%s", T(S_ALBUM_TODAY)); break;
	case ALB_H_YESTERDAY: snprintf(out, n, "%s", T(S_ALBUM_YESTERDAY)); break;
	case ALB_H_WEEKDAY: snprintf(out, n, "%s", T(WDAY[h->wday % 7])); break;
	case ALB_H_DAY:
		if (h->dated) snprintf(out, n, T(S_ALBUM_DAY_YEAR), clock_month_dated(h->mon - 1), h->day, h->year);
		else snprintf(out, n, T(S_ALBUM_DAY), clock_month_dated(h->mon - 1), h->day);
		break;
	case ALB_H_MONTH:
		if (h->dated) snprintf(out, n, T(S_ALBUM_MONTH_YEAR), T((str_id)(S_CLOCK_MONTH_JAN + h->mon - 1)), h->year);
		else snprintf(out, n, "%s", T((str_id)(S_CLOCK_MONTH_JAN + h->mon - 1)));
		break;
	case ALB_H_YEAR: snprintf(out, n, "%d", h->year); break;
	}
}

static void head_text(album_state *st, int hi, char *out, size_t n)
{
	alb_head h;

	if (st->word) {
		snprintf(out, n, "%s", st->word[st->lay.head[hi].item]);
		return;
	}
	alb_head_of(album_at(st, st->lay.head[hi].item)->when, album_now(), album_group(st), &h);
	heading_words(&h, out, n);
}

/* A picture's middle, cut to the shape of `dst`, drawn: by the nearest
 * pixel when it is drawn larger than it is, smoothly when smaller */
static void draw_cut(SDL_Renderer *r, const album_tex *x, const SDL_Rect *dst)
{
	SDL_Rect src = { 0, 0, x->w, x->h };

	if ((long)x->w * dst->h > (long)x->h * dst->w) {
		src.w = (int)((long)x->h * dst->w / dst->h);
		src.x = (x->w - src.w) / 2;
	} else {
		src.h = (int)((long)x->w * dst->h / dst->w);
		src.y = (x->h - src.h) / 2;
	}
	SDL_SetTextureScaleMode(x->t, (float)dst->w * ds_focus_k() >= (float)src.w ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
	SDL_RenderCopy(r, x->t, &src, dst);
}

static void draw_tabs(album_state *st)
{
	const char *const TAB[ALBUM_TABS] = { T(S_ALBUM_LIBRARY), T(S_ALBUM_ALBUMS), "Immich" };
	const int tabs = album_tabs();
	SDL_Renderer *r = st->a->r;
	TTF_Font *on = ui_face_at(34, true), *off = ui_face_at(34, false);
	int cy = DS_ALBUM_TABS_Y + DS_ALBUM_TABS_H / 2, w[ALBUM_TABS], small[ALBUM_TABS], x, x0, x1;
	const char *prev = abk_name(st->keys.key[ABK_PREV]), *next = abk_name(st->keys.key[ABK_NEXT]);
	int bw = ui_button_width(prev, 32), nw2 = ui_button_width(next, 32);
	alb_tabs_row row;

	/* The top bar's row: what its clock and its marks leave of it */
	header_room(&x0, &x1);
	if (st->picking) {
		char said[96], fit[96];

		snprintf(said, sizeof said, TN(S_ALBUM_SELECTED, st->nsel), st->nsel);
		ui_fit_text(on, said, fit, sizeof fit, x1 - x0);
		ui_text(r, on, fit, alb_line_x(ui_text_width(on, fit), x0, x1, ZYPEROS_SCREEN_W), ui_cap_y(on, cy), -1, UI_TEXT);
		return;
	}
	if (st->open >= 0) {
		char count[32];
		int full = ui_text_width(on, st->al_name[st->open]), nw = full, cw;

		if (st->list_imm) album_imm_count(st, count, sizeof count);
		else snprintf(count, sizeof count, "%d", st->lay.n);
		cw = ui_text_width(off, count);
		/* A name longer than that room slides */
		if (nw > x1 - x0 - 16 - cw) nw = SDL_max(x1 - x0 - 16 - cw, 0);
		x = alb_line_x(nw + 16 + cw, x0, x1, ZYPEROS_SCREEN_W);
		if (full > nw) ui_text_marquee(r, on, st->al_name[st->open], x, ui_cap_y(on, cy), nw, anim_now(), UI_TEXT);
		else ui_text(r, on, st->al_name[st->open], x, ui_cap_y(on, cy), -1, UI_TEXT);
		ui_text(r, off, count, x + nw + 16, ui_cap_y(off, cy), -1, UI_TEXT_DIM);
		return;
	}
	for (int i = 0; i < tabs; i++) {
		w[i] = ui_text_width(i == st->tab ? on : off, TAB[i]);
		small[i] = ui_text_width(ui_face_at(28, i == st->tab), TAB[i]);
	}
	alb_tabs_fit(w, small, tabs, st->tab, bw, nw2, x0, x1, ZYPEROS_SCREEN_W, &row);
	if (row.small) on = ui_face_at(28, true), off = ui_face_at(28, false);
	ui_button(r, prev, row.prev + bw / 2, cy, 32, UI_BUTTON_PLAIN);
	for (int i = row.first; i < row.first + row.n; i++) {
		TTF_Font *f = i == st->tab ? on : off;
		char fit[64];

		x = row.x[i];
		if (i != st->tab) {
			ui_text(r, f, TAB[i], x, ui_cap_y(f, cy), -1, UI_TEXT_DIM);
			continue;
		}
		ui_fit_text(f, TAB[i], fit, sizeof fit, row.w);
		ui_text(r, f, fit, x, ui_cap_y(f, cy), -1, UI_TEXT);
		ui_round_rect(r, &(SDL_Rect){ x, DS_ALBUM_TABS_Y + DS_ALBUM_TABS_H - 7, row.w, 5 }, 2, ui_col(theme()->accent_ink, 255));
	}
	ui_button(r, next, row.next + nw2 / 2, cy, 32, UI_BUTTON_PLAIN);
}

/* An album with no picture of its own to show: its art, on its plate. */
static void draw_album_art(album_state *st, SDL_Renderer *r, const alb_album *al, const SDL_Rect *q)
{
	const char *const *rows;
	int w, h, at;

	switch (al->kind) {
	case ALB_A_IMMICH:
		/* One of the server's whose cover is not here: a heart on its
		 * favorites, the prints on all of it, and nothing on an album */
		if (!strcmp(al->game, "favorites")) goto heart;
		if (strcmp(al->game, "all")) return;
		at = 3, rows = PIXEL_THINGS_IMMICH_PHOTOS_ALL;
		w = PIXEL_THINGS_IMMICH_PHOTOS_ALL_W, h = PIXEL_THINGS_IMMICH_PHOTOS_ALL_H;
		break;
	case ALB_A_FAV:
	heart:
		at = 0, rows = PIXEL_THINGS_ALBUM_FAVORITES;
		w = PIXEL_THINGS_ALBUM_FAVORITES_W, h = PIXEL_THINGS_ALBUM_FAVORITES_H;
		break;
	case ALB_A_PICS:
		at = 1, rows = PIXEL_THINGS_ALBUM_PICTURES;
		w = PIXEL_THINGS_ALBUM_PICTURES_W, h = PIXEL_THINGS_ALBUM_PICTURES_H;
		break;
	case ALB_A_DELETED:
		at = 2, rows = PIXEL_THINGS_ALBUM_DELETED;
		w = PIXEL_THINGS_ALBUM_DELETED_W, h = PIXEL_THINGS_ALBUM_DELETED_H;
		break;
	default:
		return;
	}
	if (!st->art[at]) st->art[at] = sprite_texture(r, rows, w, h);
	if (!st->art[at]) return;
	sprite_draw_in(r, st->art[at], w, h, at == 3 ? 5 : ART_CELL, q);
}

/* The few words on a picture: a pill at one of its corners */
static void draw_pill(SDL_Renderer *r, const char *s, int right, int top)
{
	TTF_Font *f = ui_face_at(24, false);
	int w = ui_text_width(f, s) + 20;
	SDL_Rect q = { right - w, top, w, 32 };

	ui_round_rect(r, &q, 16, (SDL_Color){ 0, 0, 0, 168 });
	ui_text(r, f, s, q.x + 10, ui_cap_y(f, q.y + 16), -1, (SDL_Color){ 255, 255, 255, 255 });
}

void album_play_mark(SDL_Renderer *r, float x, float cy, float h, SDL_Color c)
{
	const float w = h * .86f;
	SDL_Vertex v[3] = { { { x, cy - h / 2 }, c, { 0, 0 } }, { { x + w, cy }, c, { 0, 0 } }, { { x, cy + h / 2 }, c, { 0, 0 } } };

	SDL_RenderGeometry(r, NULL, v, 3, NULL, 0);
}

void album_lost_mark(SDL_Renderer *r, const SDL_Rect *q, bool never)
{
	const float h = (float)(q->h < q->w ? q->h : q->w) * .34f, cx = (float)q->x + (float)q->w / 2, cy = (float)q->y + (float)q->h / 2;
	const float t = h * .07f, d = h * .72f;
	const SDL_Color back = ui_col(theme()->raised, 255), ink = UI_TEXT_DIM;
	const int two[6] = { 0, 1, 2, 2, 1, 3 };

	album_play_mark(r, cx - h * .36f, cy, h, ink);
	/* The bar across it, on a wider one of the tile's own color */
	for (int k = 0; never && k < 2; k++) {
		const float w = k ? t : t * 3;
		const SDL_Color c = k ? ink : back;
		const SDL_Vertex v[4] = { { { cx - d - w, cy + d - w }, c, { 0, 0 } }, { { cx - d + w, cy + d + w }, c, { 0, 0 } },
		                          { { cx + d - w, cy - d - w }, c, { 0, 0 } }, { { cx + d + w, cy - d + w }, c, { 0, 0 } } };

		SDL_RenderGeometry(r, NULL, v, 4, two, 6);
	}
}

/* Select Several's circle at a tile's upper left, with a check when it is
 * picked; `part` of the way in */
static void draw_circle(SDL_Renderer *r, const SDL_Rect *q, bool on, float part, bool small)
{
	const int full = small ? 24 : 38, in = small ? 4 : 10, d = (int)lroundf((float)full * (.6f + .4f * part)), edge = small ? 2 : 3;
	const Uint8 a = (Uint8)lroundf(255 * part);
	const SDL_Rect c = { q->x + in + (full - d) / 2, q->y + in + (full - d) / 2, d, d }, m = { c.x + edge, c.y + edge, d - 2 * edge, d - 2 * edge };

	ui_round_rect(r, &c, d / 2, on ? ui_col(theme()->accent, a) : (SDL_Color){ 255, 255, 255, a });
	if (on) ui_glyph_draw(r, UI_GLYPH_CHECK, c.x + d / 2, c.y + d / 2, d * 3 / 5, ui_col(theme()->on_accent, a));
	else ui_round_rect(r, &m, m.w / 2, (SDL_Color){ 0, 0, 0, (Uint8)lroundf(168 * part) });
}

/* A recording's pill at its tile's lower right: the play mark and how long
 * it is; on the smallest tiles the mark alone */
static void draw_length(SDL_Renderer *r, const alb_item *it, const SDL_Rect *q, bool small)
{
	TTF_Font *f = ui_face_at(24, false);
	char s[24] = "";
	SDL_Rect p = { 0, 0, small ? 26 : 32, small ? 24 : 32 };
	const int in = small ? 4 : 6;

	if (!small && it->ms) {
		vidstill_time(it->ms, s, sizeof s);
		p.w = 12 + 14 + 8 + ui_text_width(f, s) + 12;
	}
	p.x = q->x + q->w - in - p.w;
	p.y = q->y + q->h - in - p.h;
	ui_round_rect(r, &p, p.h / 2, (SDL_Color){ 0, 0, 0, 168 });
	album_play_mark(r, (float)p.x + (s[0] ? 12 : ((float)p.w - 12) / 2 + 1), (float)p.y + (float)p.h / 2, small ? 12 : 14,
	                (SDL_Color){ 255, 255, 255, 255 });
	if (s[0]) ui_text(r, f, s, p.x + 12 + 14 + 8, ui_cap_y(f, p.y + p.h / 2), -1, (SDL_Color){ 255, 255, 255, 255 });
}

/* Where the grid is in a zoom's move: the focused cell's middle in the
 * window, that middle in the grid, how large the cells are of their size,
 * and how far the move is (1 at rest) */
typedef struct { float x, y, cx, cy, s, t; } grid_at;

static grid_at grid_now(const album_state *st, int top, unsigned now)
{
	const alb_cell *c = &st->lay.cell[st->cur];
	grid_at g = { .cx = (float)c->x + (float)c->w / 2, .cy = (float)c->y + (float)c->h / 2, .s = 1, .t = 1 };

	g.x = g.cx;
	g.y = g.cy - (float)top;
	if (zooming(st, now)) {
		g.t = ds_out((float)(now - st->zoom_at) / (float)DS_MS_MOVE);
		g.s = st->zoom_s + (1 - st->zoom_s) * g.t;
		g.x = st->zoom_x + (g.x - st->zoom_x) * g.t;
		g.y = st->zoom_y + (g.y - st->zoom_y) * g.t;
	}
	return g;
}

static SDL_Rect cell_at(const album_state *st, int i, const grid_at *g)
{
	const alb_cell *c = &st->lay.cell[i];
	float x = g->x + ((float)c->x - g->cx) * g->s, y = g->y + ((float)c->y - g->cy) * g->s;
	int l = (int)lroundf(x), t = (int)lroundf(y);

	return (SDL_Rect){ l, t + DS_ALBUM_TOP, (int)lroundf(x + (float)c->w * g->s) - l, (int)lroundf(y + (float)c->h * g->s) - t };
}

/* The first heading worth drawing at `top`, a zoom's room over it kept: a
 * card can have a heading a day for years */
static int heads_from(const alb_layout *l, int top)
{
	int lo = 0, hi = l->nhead;

	while (lo < hi) {
		int mid = (lo + hi) / 2;

		if (l->head[mid].y < top - 2 * l->view_h) lo = mid + 1;
		else hi = mid;
	}
	return lo;
}

/* The grid's place while the card is read: plates where the first pictures
 * will be, and after a moment a line that says so */
static void draw_reading(album_state *st)
{
	SDL_Renderer *r = st->a->r;
	int w = 0, gap = DS_ALBUM_GAP, cols, tile = alb_zoom_tile(st->zoom), room = ZYPEROS_SCREEN_W - 2 * DS_ALBUM_SIDE;

	if (st->tab == ALBUM_TAB_LIBRARY) {
		cols = (room + gap + (tile + gap) / 2) / (tile + gap);
		w = (room - gap * (cols - 1)) / cols;
		SDL_RenderSetClipRect(r, &(SDL_Rect){ 0, DS_ALBUM_TOP, ZYPEROS_SCREEN_W, st->lay.view_h });
		for (int y = DS_ALBUM_TOP + DS_ALBUM_HEAD_H; y < DS_ALBUM_TOP + st->lay.view_h; y += w + gap)
			for (int c = 0; c < cols; c++)
				ui_round_rect(r, &(SDL_Rect){ DS_ALBUM_SIDE + c * (w + gap), y, w, w }, TILE_RADIUS, ui_col(theme()->raised, 255));
		SDL_RenderSetClipRect(r, NULL);
	}
	if (anim_now() - st->rd_at >= READ_SAID) {
		TTF_Font *f = ui_font(UI_F_META);

		ui_text(r, f, T(S_ALBUM_READING), DS_ALBUM_SIDE, ui_cap_y(f, ZYPEROS_SCREEN_H - DS_ALBUM_INFO_UP + 26), -1, UI_TEXT_DIM);
	}
}

static void draw_cells(album_state *st, int top)
{
	SDL_Renderer *r = st->a->r;
	TTF_Font *hf = ui_face_at(28, true), *nf = page_font(PAGE_META);
	int first = st->win_first, last = st->win_last;
	bool pics = pictures(st);
	unsigned now = anim_now();
	grid_at g = grid_now(st, top, now);
	char s[160];
	/* Select Several's circles, in or on their way in or out */
	const float moved = glide(0, 1, st->pick_at, now, DS_MS_QUICK), circles = st->picking ? moved : st->pick_at ? 1 - moved : 0;

	if (pics)
		for (int i = heads_from(&st->lay, top); i < st->lay.nhead; i++) {
			SDL_Color col = UI_TEXT_SOFT;
			int y = (int)lroundf(g.y + ((float)st->lay.head[i].y - g.cy) * g.s) + DS_ALBUM_TOP;

			if (y > DS_ALBUM_TOP + st->lay.view_h) break;
			/* The headings of the new zoom come in as it settles */
			col.a = (Uint8)lroundf((float)col.a * g.t);
			head_text(st, i, s, sizeof s);
			ui_text(r, hf, s, DS_ALBUM_SIDE, ui_cap_y(hf, y + DS_ALBUM_HEAD_H / 2), -1, col);
			if (!i && st->tab == ALBUM_TAB_LIBRARY) album_backup_words_draw(r, ZYPEROS_SCREEN_W - DS_ALBUM_SIDE, y + DS_ALBUM_HEAD_H / 2, col.a);
		}
	/* Smaller than they will be, more of them are in sight */
	while (g.s < 1 && first > 0 && cell_at(st, first - 1, &g).y + cell_at(st, first - 1, &g).h > DS_ALBUM_TOP) first--;
	while (g.s < 1 && last + 1 < st->lay.n && cell_at(st, last + 1, &g).y < DS_ALBUM_TOP + st->lay.view_h) last++;
	for (int i = first; i <= last && i < st->lay.n; i++) {
		const alb_cell *c = &st->lay.cell[i];
		const album_tex *x = st->ntex ? &st->tex[i] : NULL;
		SDL_Rect q = cell_at(st, i, &g);

		if (q.y + q.h < DS_ALBUM_TOP - 80 || q.y > DS_ALBUM_TOP + st->lay.view_h + 80) continue;

		if (x && x->t) {
			const alb_item *of = st->tab == ALBUM_TAB_IMMICH ? NULL : cell_item(st, i);

			if (of && alb_from_immich(of)) private_mark();     /* one saved from there */
			draw_cut(r, x, &q);
		} else {
			ui_round_rect(r, &q, pics ? TILE_RADIUS : CARD_RADIUS, st->list_imm ? album_imm_color(st, i) : ui_col(theme()->raised, 255));
			if (!pics) draw_album_art(st, r, &st->al[i], &q);
			else if (album_at(st, i)->lost) album_lost_mark(r, &q, album_at(st, i)->lost == ALB_LOST);
		}
		if (pics) {
			const alb_item *it = album_at(st, i);
			ui_glyph cloud = album_backup_mark(it);

			if ((it->kind == ALB_VIDEO || it->kind == ALB_CLIP) && !it->lost && !st->list_imm) draw_length(r, it, &q, c->w < SMALL_TILE);
			if (cloud != UI_GLYPH_COUNT) album_backup_mark_draw(r, &q, cloud);
			if (st->list_imm && album_imm_ms(st, i)) album_imm_video_mark(r, &q, album_imm_ms(st, i));
			if (circles > 0) draw_circle(r, &q, st->picking && picked(st, i), circles, c->w < SMALL_TILE);
			/* On the smallest tiles the days are the line's to say, under the grid */
			if (it->days > 0) {
				if (c->w < SMALL_TILE) continue;
				snprintf(s, sizeof s, T(S_ALBUM_DAYS_LEFT), it->days);
				draw_pill(r, s, q.x + q.w - 6, q.y + 6);
			} else if (it->fav) {
				float hr = c->w < SMALL_TILE ? 7 : 10, in = hr * 2;

				draw_heart(r, (float)q.x + in, (float)(q.y + q.h) - in + 1, hr + 1, (SDL_Color){ 0, 0, 0, 120 });
				draw_heart(r, (float)q.x + in, (float)(q.y + q.h) - in, hr, (SDL_Color){ 255, 255, 255, 255 });
			}
		} else {
			const alb_album *al = &st->al[i];
			char name[160];

			if (st->cov && st->cov[i].t && x && x->t) {
				SDL_Rect cq = { q.x + 8, q.y + q.h - 8 - COVER_DRAWN, COVER_DRAWN, COVER_DRAWN };

				ui_round_rect(r, &(SDL_Rect){ cq.x - 2, cq.y - 2, cq.w + 4, cq.h + 4 }, 4, (SDL_Color){ 255, 255, 255, 255 });
				draw_cut(r, &st->cov[i], &cq);
			}
			if (al->count > 0) {
				snprintf(s, sizeof s, "%d", al->count);
				draw_pill(r, s, q.x + q.w - 8, q.y + q.h - 40);
			}
			ui_fit_text(nf, al->kind == ALB_A_DELETED ? T(S_ALBUM_DELETED_SHORT) : st->al_name[i], name, sizeof name, c->w - 4);
			ui_text(r, nf, name, q.x + 2, ui_cap_y(nf, q.y + q.h + 26), -1, UI_TEXT_SOFT);
		}
	}
}

/* Recently Deleted has one order: the one deleted last first */
static bool sorts_here(const album_state *st) { return pictures(st) && st->nlist > 0 && !st->list_del; }

static void album_draw(album_state *st)
{
	app *a = st->a;
	SDL_Renderer *r = a->r;
	unsigned now = anim_now();
	int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H, top = (int)lroundf(top_now(st, now));
	int info = H - DS_ALBUM_INFO_UP + 26, foot = H - (768 - DS_FOOT_Y), nf = 0;
	bool pics = pictures(st);
	key_hint hints[5];
	char zoom[24];
	float ring[4];

	/* The server's photos and albums, their names too, with a photo here or
	 * none yet: never in a recording */
	if (st->tab == ALBUM_TAB_IMMICH) private_mark();
	draw_background(a);
	draw_status(a);
	draw_tabs(st);

	if (!st->lay.n) {
		TTF_Font *f = ui_font(UI_F_META);
		bool del = st->open >= 0 && st->al[st->open].kind == ALB_A_DELETED;

		if (st->rd) draw_reading(st);
		else if (st->tab == ALBUM_TAB_IMMICH) {
			const int cy = DS_ALBUM_TOP + st->lay.view_h / 2;
			const bool offline = !album_imm_waits(st) && imp_offline();
			if (offline) ui_text(r, f, album_imm_reason(), W / 2, ui_cap_y(f, cy - DS_GRID * 4), 0, UI_TEXT);
			ui_text(r, f, album_imm_nothing(st), W / 2, ui_cap_y(f, cy + (offline ? DS_GRID * 4 : 0)), 0, UI_TEXT_DIM);
		}
		else ui_text(r, f, T(del ? S_ALBUM_DELETED_EMPTY : S_ALBUM_EMPTY), W / 2, ui_cap_y(f, DS_ALBUM_TOP + st->lay.view_h / 2), 0, UI_TEXT_DIM);
		hints[nf++] = (key_hint){ "B", T(st->open >= 0 ? S_GAMES_BACK : S_GAMES_SYSTEMS) };
		keyhints_draw(r, hints, nf, DS_ALBUM_SIDE, W - DS_ALBUM_SIDE, foot, KEYHINTS_SPREAD, true, 255);
		return;
	}

	textures(st, top);
	SDL_RenderSetClipRect(r, &(SDL_Rect){ 0, DS_ALBUM_TOP, W, st->lay.view_h });
	draw_cells(st, top);
	for (int k = 0; k < 4; k++) ring[k] = glide(st->ring_from[k], st->ring_to[k], st->ring_at, now, DS_MS_QUICK);
	if (zooming(st, now)) {
		grid_at g = grid_now(st, top, now);
		SDL_Rect q = cell_at(st, st->cur, &g);

		ring[0] = (float)q.x, ring[1] = (float)(q.y - DS_ALBUM_TOP + top), ring[2] = (float)q.w, ring[3] = (float)q.h;
	}
	ds_focus_ring(r, (SDL_FRect){ ring[0], ring[1] + (float)(DS_ALBUM_TOP - top), ring[2], ring[3] },
	              pics ? TILE_RADIUS : CARD_RADIUS, 255);
	SDL_RenderSetClipRect(r, NULL);

	/* The heading that scrolled away, kept in sight */
	if (pics) {
		int hi = alb_head_at(&st->lay, top);

		if (hi >= 0) {
			TTF_Font *f = ui_face_at(26, true);
			char s[160];
			int w;

			head_text(st, hi, s, sizeof s);
			w = ui_text_width(f, s) + 32;
			ui_round_rect(r, &(SDL_Rect){ DS_ALBUM_SIDE - 8, DS_ALBUM_TOP + 4, w, 42 }, 21, ui_col(theme()->ground, 230));
			ui_text(r, f, s, DS_ALBUM_SIDE + 8, ui_cap_y(f, DS_ALBUM_TOP + 25), -1, UI_TEXT_SOFT);
		}
	}
	/* With no way to the server: only what was seen before shows */
	const char *s = album_imm_pill(st);
	if (s) {
		TTF_Font *f = ui_face_at(26, false);
		int w = ui_text_width(f, s) + 32;

		ui_round_rect(r, &(SDL_Rect){ W - DS_ALBUM_SIDE + 8 - w, DS_ALBUM_TOP + 4, w, 42 }, 21, ui_col(theme()->ground, 230));
		ui_text(r, f, s, W - DS_ALBUM_SIDE - 8, ui_cap_y(f, DS_ALBUM_TOP + 25), 1, UI_TEXT_DIM);
	}
	/* The rail, as the Grid view's */
	if (st->lay.height > st->lay.view_h) {
		int x = W - DS_RAIL_INSET - DS_BAR, h = st->lay.view_h - 16, mh = h * st->lay.view_h / st->lay.height, my;

		if (mh < DS_RAIL_MIN) mh = DS_RAIL_MIN;
		my = DS_ALBUM_TOP + 8 + (int)((long)(h - mh) * top / (st->lay.height - st->lay.view_h));
		ui_round_rect(r, &(SDL_Rect){ x, DS_ALBUM_TOP + 8, DS_BAR, h }, DS_BAR / 2, ui_col(theme()->track, 255));
		ui_round_rect(r, &(SDL_Rect){ x, my, DS_BAR, mh }, DS_BAR / 2, ui_col(theme()->accent_ink, 255));
	}

	/* The line about what is in focus: its name, and at the right its facts */
	{
		TTF_Font *title = page_font(PAGE_GAME_TITLE), *meta = page_font(PAGE_META);
		int x = DS_ALBUM_SIDE, right = W - DS_ALBUM_SIDE, room, fw;
		bool fav = false;

		if (st->words_for != st->cur) {
			if (pics) {
				album_words(st, album_at(st, st->cur), st->name, sizeof st->name, st->facts, sizeof st->facts);
				if (!st->list_imm && !st->list_del && album_sort_now(st) == ALB_S_LARGEST) {
					const size_t have = strlen(st->facts);
					char size[32];

					bios_size_text((unsigned long long)album_at(st, st->cur)->bytes, size, sizeof size);
					snprintf(st->facts + have, sizeof st->facts - have, " \xc2\xb7 %s", size);
				}
			} else {
				const alb_album *al = &st->al[st->cur];

				snprintf(st->name, sizeof st->name, "%s", st->al_name[st->cur]);
				st->facts[0] = '\0';
				if (al->kind == ALB_A_VIDEOS) snprintf(st->facts, sizeof st->facts, TN(S_ALBUM_VIDEO_COUNT, al->count), al->count);
				else if (al->count >= 0) snprintf(st->facts, sizeof st->facts, TN(S_ALBUM_COUNT, al->count), al->count);
			}
			st->words_for = st->cur;
			st->name_at = now;
		}
		if (pics) fav = album_at(st, st->cur)->fav && !st->list_del;
		fw = ui_text_width(meta, st->facts);
		ui_text(r, meta, st->facts, right, ui_cap_y(meta, info), 1, UI_TEXT_DIM);
		if (fav) {
			float hr = ui_cap_height(title) * .55f;

			draw_heart(r, (float)x + hr, (float)info, hr, ui_col(theme()->favorite, 255));
			x += (int)lroundf(hr * 2) + 16;
		}
		room = right - fw - 36 - x;
		if (ui_text_width(title, st->name) > room) ui_text_marquee(r, title, st->name, x, ui_cap_y(title, info), room, now - st->name_at, UI_TEXT);
		else ui_text(r, title, st->name, x, ui_cap_y(title, info), -1, UI_TEXT);
	}

	if (st->doing_of) {
		/* What is done to all that were picked: how far it is, in the buttons' place */
		TTF_Font *f = ui_font(UI_F_META);
		char s[48];

		snprintf(s, sizeof s, "%d / %d", st->doing, st->doing_of);
		ui_text(r, f, s, W / 2, ui_cap_y(f, foot), 0, UI_TEXT_DIM);
		return;
	}
	if (st->picking) {
		hints[nf++] = (key_hint){ "B", T(S_GAMES_BACK) };
		hints[nf++] = (key_hint){ "START", T(all_picked(st) ? S_ALBUM_UNSELECT_ALL : S_ALBUM_SELECT_ALL) };
		if (st->nsel) hints[nf++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
		hints[nf++] = (key_hint){ "A", T(picked(st, st->cur) ? S_ALBUM_UNSELECT : S_ALBUM_SELECT) };
		nf = keyhints_one_row(hints, nf, W - 2 * DS_ALBUM_SIDE, KEYHINTS_GAP_SPREAD, keyhints_width, "B");
		keyhints_draw(r, hints, nf, DS_ALBUM_SIDE, W - DS_ALBUM_SIDE, foot, KEYHINTS_SPREAD, true, 255);
		return;
	}
	hints[nf++] = (key_hint){ "B", T(st->open >= 0 ? S_GAMES_BACK : S_GAMES_SYSTEMS) };
	if (pics) {
		snprintf(zoom, sizeof zoom, "%s/%s", abk_name(st->keys.key[ABK_OUT]), abk_name(st->keys.key[ABK_IN]));
		hints[nf++] = (key_hint){ zoom, T(S_ALBUM_ZOOM) };
		if (sorts_here(st)) hints[nf++] = (key_hint){ "Y", T(S_ALBUM_HINT_SORT) };
		if (album_at(st, st->cur)->lost != ALB_MENDING) hints[nf++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
		hints[nf++] = (key_hint){ "A", T(S_GAMES_VIEW) };
		/* Where a language's words do not fit the row, Zoom leaves: MENU says it too */
		nf = keyhints_one_row(hints, nf, W - 2 * DS_ALBUM_SIDE, KEYHINTS_GAP_SPREAD, keyhints_width, zoom);
	} else {
		hints[nf++] = (key_hint){ "A", T(S_GAMES_OPEN) };
	}
	keyhints_draw(r, hints, nf, DS_ALBUM_SIDE, W - DS_ALBUM_SIDE, foot, KEYHINTS_SPREAD, true, 255);
}

#ifdef ZYPEROS_DESK
/* tools/desk's `state`: "Album Library", "Album Albums" or "Album <the
 * album that is open>", the focused place, and the picture's path or the
 * album's name ("" with nothing in sight): tools/album-walk-check.py */
static void album_desk_note(const album_state *st)
{
	char screen[192];

	snprintf(screen, sizeof screen, "Album %s", st->open >= 0 ? st->al_name[st->open]
	         : st->tab == ALBUM_TAB_LIBRARY ? "Library" : st->tab == ALBUM_TAB_IMMICH ? "Immich" : "Albums");
	desk_note_focus(screen, st->lay.n ? st->cur : -1,
	                !st->lay.n ? "" : pictures(st) ? album_at(st, st->cur)->path : st->al_name[st->cur]);
}
#endif

static void album_base(app *a, void *ctx)
{
	(void)a;
	album_draw(ctx);
}

void album_draw_page(album_state *st)
{
	album_draw(st);
}

SDL_Rect album_cell_on_screen(const album_state *st, int i)
{
	const alb_cell *c;

	if (i < 0 || i >= st->lay.n) return (SDL_Rect){ ZYPEROS_SCREEN_W / 2, ZYPEROS_SCREEN_H / 2, 0, 0 };
	c = &st->lay.cell[i];
	return (SDL_Rect){ c->x, c->y + DS_ALBUM_TOP - st->top_to, c->w, c->h };
}

void album_focus(album_state *st, int to)
{
	if (to < 0 || to >= st->lay.n) return;
	st->cur = to;
	st->top_from = st->top_to = alb_aim(&st->lay, to, st->top_to);
	st->top_at = 0;
	st->words_for = -1;
	ring_rest(st);
	textures(st, st->top_to);
}

void album_tile_draw(album_state *st, int i, const SDL_Rect *dst)
{
	if (alb_from_immich(album_at(st, i))) private_mark();
	if (i >= 0 && i < st->ntex && st->tex[i].t) draw_cut(st->a->r, &st->tex[i], dst);
	else ui_round_rect(st->a->r, dst, TILE_RADIUS, st->list_imm ? album_imm_color(st, i) : ui_col(theme()->raised, 255));
}

/* ---- Album's menu ------------------------------------------------------- */

static const str_id ZOOM[ALB_ZOOMS] = { S_ALBUM_ZOOM_DAYS, S_ALBUM_ZOOM_RECENT, S_ALBUM_ZOOM_MONTHS, S_ALBUM_ZOOM_YEARS };

/* Immich's last, and only where there is one */
enum { MENU_SHOW, MENU_SEVERAL, MENU_SORT, MENU_ZOOM, MENU_KEYS, MENU_CONTROLS, MENU_IMMICH, MENU_ROWS };

/* The rows' choices, by place, for the runner's list (menu.h) */
static struct { menu_choice c[MENU_ROWS]; const char *sort[ALB_SORTS], *zoom[ALB_ZOOMS]; } g_menu;

static const char *sort_name(alb_sort s)
{
	static const str_id NAME[ALB_SORTS] = { [ALB_S_NEWEST] = S_ALBUM_NEWEST, [ALB_S_OLDEST] = S_ALBUM_OLDEST, [ALB_S_GAME] = S_ALBUM_SORT_GAME,
	                                        [ALB_S_SYSTEM] = S_SORT_SYSTEM, [ALB_S_LARGEST] = S_ALBUM_SORT_LARGEST };

	return T(NAME[s]);
}

/* The sorts of the page in sight and the place of the one that is on */
static int sort_at(const album_state *st, alb_sort by[ALB_SORTS], int *n)
{
	const alb_sort now = album_sort_now(st);
	int at = 0;

	*n = sorts_of(st, by);
	for (int i = 0; i < *n; i++)
		if (by[i] == now) at = i;
	return at;
}

/* A long work on all that are picked, or on every picture, says how far it is
 * in the buttons' place, ten times a second */
typedef struct { album_state *st; int from; unsigned last; } work_run;

static void work_step(void *ctx, int done)
{
	work_run *w = ctx;
	album_state *st = w->st;

	st->doing = w->from + done;
	if (anim_now() - w->last < WORK_SAID) return;
	w->last = anim_now();
	album_draw(st);
	plat_draw_osd(st->a->r);
	plat_present();
}

static work_run work_begin(album_state *st, int of)
{
	st->doing = 0;
	st->doing_of = of;
	return (work_run){ .st = st, .last = anim_now() };
}

/* ...and what was pressed meanwhile was for nothing that is in sight now */
static void work_end(album_state *st)
{
	st->doing = st->doing_of = 0;
	plat_input_flush();
	memset(&st->a->in, 0, sizeof st->a->in);
}

/* Every picture's size, for Largest First: read once while the page is open */
static void sizes_read(album_state *st)
{
	work_run w;
	int i = 0;

	while (i < st->n && st->it[i].bytes) i++;
	if (i == st->n) return;
	w = work_begin(st, st->n);
	for (; i < st->n; i += SIZES_EACH) {
		alb_sizes(P_CARD, &st->it[i], SDL_min(SIZES_EACH, st->n - i), NULL);
		work_step(&w, i);
	}
	work_end(st);
}

static void sort_set(album_state *st, alb_sort by)
{
	st->sort = by;
	db_set_int(db_dev(), ALBUM_SORT_KEY, (int)by);
	if (album_sort_now(st) == ALB_S_LARGEST) sizes_read(st);
	if (st->list_imm) pick_stop(st);      /* its places are other photos' now */
	/* The other end of the stream, on its first picture */
	st->keep_cur[ALBUM_TAB_LIBRARY] = st->keep_top[ALBUM_TAB_LIBRARY] = 0;
	if (pictures(st)) list_build(st, 0, 0);
}

static bool can_show(const album_state *st) { return pictures(st) && st->nlist > 0 && !st->list_del && !st->picking; }
static bool can_pick(const album_state *st) { return pictures(st) && st->nlist > 0 && !st->picking; }

static int menu_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	album_state *st = ctx;
	alb_sort by[ALB_SORTS];
	int n, at = sort_at(st, by, &n);

	(void)max;
	*heading = T(S_ALBUM_NAME);
	for (int i = 0; i < n; i++) g_menu.sort[i] = sort_name(by[i]);
	for (int z = 0; z < ALB_ZOOMS; z++) g_menu.zoom[z] = T(ZOOM[z]);
	g_menu.c[MENU_SORT] = (menu_choice){ .n = (unsigned char)n, .cur = (unsigned char)at, .labels = g_menu.sort };
	g_menu.c[MENU_ZOOM] = (menu_choice){ .n = ALB_ZOOMS, .cur = (unsigned char)st->zoom, .labels = g_menu.zoom };
	rows[MENU_SHOW] = (menu_row){ T(S_ALBUM_SHOW), "", can_show(st) };
	rows[MENU_SEVERAL] = (menu_row){ T(S_ALBUM_SEVERAL), "", can_pick(st) };
	rows[MENU_SORT] = (menu_row){ T(S_SYSMENU_SORT_BY), g_menu.sort[at], true };
	rows[MENU_ZOOM] = (menu_row){ T(S_ALBUM_ZOOM), g_menu.zoom[st->zoom], true };
	rows[MENU_KEYS] = (menu_row){ T(S_ALBUM_SHORTCUTS), "", true };
	rows[MENU_CONTROLS] = (menu_row){ T(S_SYSMENU_CONTROLS), "", true };
	if (!immichd_on()) return MENU_IMMICH;
	/* Its settings let go of the list, and of what is picked in it */
	rows[MENU_IMMICH] = (menu_row){ "Immich", immich_row_value(), !st->picking };
	return MENU_ROWS;
}

/* Immich's settings were open: what shows of it can be other, or nothing */
static void imm_changed(album_state *st)
{
	album_imm_close(st);
	if (st->tab != ALBUM_TAB_IMMICH) return;
	st->open = -1;
	if (album_tabs() <= ALBUM_TAB_IMMICH) st->tab = ALBUM_TAB_LIBRARY;
	albums_build(st);
	list_build(st, 0, 0);
}

static menu_result menu_key(app *a, void *ctx, in_button key, int sel)
{
	album_state *st = ctx;
	bool side = key == IN_LEFT || key == IN_RIGHT;

	if (!side && key != IN_ACCEPT) return MENU_STAY;
	switch (sel) {
	case MENU_SHOW:
		/* It has the whole screen: started once the menu is gone */
		if (side || !can_show(st)) return MENU_STAY;
		st->show_asked = true;
		return MENU_DONE;
	case MENU_SEVERAL:
		return !side && can_pick(st) && pick_start(st) ? MENU_DONE : MENU_STAY;
	case MENU_SORT: {
		alb_sort by[ALB_SORTS];
		int n, at = sort_at(st, by, &n);

		sort_set(st, by[(at + (key == IN_LEFT ? n - 1 : 1)) % n]);
		return MENU_CHANGED;
	}
	case MENU_ZOOM: {
		int z = st->zoom + (key == IN_LEFT ? -1 : 1);

		if (z < 0 || z >= ALB_ZOOMS) return MENU_STAY;
		zoom_to(st, z);
		return MENU_CHANGED;
	}
	case MENU_KEYS:
		if (side) return MENU_STAY;
		album_keys_screen(a, &st->keys);
		return MENU_CHANGED;
	case MENU_CONTROLS:
		if (side) return MENU_STAY;
		controls_screen_at(a, CTL_ALBUM);
		return MENU_CHANGED;
	case MENU_IMMICH:
		if (side || st->picking) return MENU_STAY;
		immich_row_open(a);
		imm_changed(st);
		return MENU_CHANGED;
	default:
		return MENU_STAY;
	}
}

static menu_style page_menu(app *a)
{
	return (menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .choices = g_menu.c };
}

/* ---- the menus over the page (DESIGN.md 11.3) --------------------------- */

static void menu_under(app *a, void *ctx)
{
	album_state *st = ctx;

	(void)a;
	texload_deliver(theme_index(), album_got, st);
	album_draw(st);
}

/* Y, Sort By: the order that is on has the cursor and a check. False when the
 * page closes, as for every one of these. */
static bool sort_menu(album_state *st)
{
	alb_sort by[ALB_SORTS];
	ds_bottom_row row[ALB_SORTS];
	bottom_run b = { .under = menu_under, .under_ctx = st, .live = true };
	int n, at = sort_at(st, by, &n), k;

	for (int i = 0; i < n; i++) row[i] = (ds_bottom_row){ .word = sort_name(by[i]) };
	b.m.title = T(S_SYSMENU_SORT_BY);
	b.m.row = row;
	b.m.nrows = n;
	b.m.sel = at;
	b.m.check = at + 1;
	k = bottom_menu_run(st->a, &b, true);
	if (k == BOTTOM_GONE || !st->a->running) return false;
	if (k >= 0 && k != at) sort_set(st, by[k]);
	return true;
}

/* X while several are picked: what can be done to all of them */
static bool several_menu(album_state *st)
{
	ds_bottom_row row[2];
	album_all what[2];
	int n = 0, k;
	char title[96];
	bottom_run b = { .under = menu_under, .under_ctx = st, .live = true };

	if (st->list_imm) {
		row[n++] = (ds_bottom_row){ .word = T(S_IMMICH_SAVE) };
	} else if (st->list_del) {
		what[n] = ALBUM_ALL_RESTORE;
		row[n++] = (ds_bottom_row){ .word = T(S_ALBUM_RESTORE) };
		what[n] = ALBUM_ALL_FOREVER;
		row[n++] = (ds_bottom_row){ .word = T(S_ALBUM_FOREVER) };
	} else {
		bool all = true;

		/* All of them favorites already: taken off, else all made one */
		for (int i = 0; i < st->nlist; i++) all = all && (!picked(st, i) || album_at(st, i)->fav);
		what[n] = all ? ALBUM_ALL_UNFAV : ALBUM_ALL_FAV;
		row[n++] = (ds_bottom_row){ .word = T(all ? S_ALBUM_FAV_REMOVE : S_ALBUM_FAV_ADD) };
		what[n] = ALBUM_ALL_DELETE;
		row[n++] = (ds_bottom_row){ .word = T(S_GAMEMENU_DELETE_YES) };
	}
	snprintf(title, sizeof title, TN(S_ALBUM_SELECTED, st->nsel), st->nsel);
	b.m.title = title;
	b.m.row = row;
	b.m.nrows = n;
	k = bottom_menu_run(st->a, &b, true);
	if (k == BOTTOM_GONE || !st->a->running) return false;
	if (k < 0) return true;
	if (!st->list_imm) album_do_all(st, what[k]);
	else if (album_imm_save_all(st)) pick_stop(st);
	return st->a->running;
}

/* ---- the keys ----------------------------------------------------------- */

static void said_failed(album_state *st)
{
	uisound_play(DS_SOUND_DENY);
	hometoast_sentences(TOASTART_CAMERA, TOAST_FAILED, T(S_ALBUM_NOT_MOVED), true);
}

/* The question before a picture leaves the card for good. That Immich has it
 * is said only when it said so a moment ago (immichd_seek, as the picture's
 * menu opened), and else nothing of Immich. */
static bool forever_ask(album_state *st, int at, cq_id ask, cq_id stays)
{
	app *a = st->a;
	char q[512];

	if (immichd_stays(album_at(st, at)->path)) ask = stays;
	cq_text(ask, q, sizeof q);
	return confirm_ask(a, ask, q) && a->running;
}

/* Delete on a card with no room for a line in Recently Deleted's list, when
 * the player deletes to make room: off the card, asked first */
static bool delete_full(album_state *st, int at)
{
	if (!forever_ask(st, at, CQ_ALBUM_FULL, CQ_ALBUM_FULL_STAYS)) return false;
	if (!alb_remove(db_lib(), P_CARD, album_at(st, at))) { said_failed(st); return false; }
	album_left(st, at, true);
	return true;
}

bool album_do_delete(album_state *st, int at)
{
	if (!alb_delete(db_lib(), P_CARD, album_at(st, at), album_now() / 86400)) {
		if (errno == ENOSPC) return delete_full(st, at);
		said_failed(st);
		return false;
	}
	uisound_play(DS_SOUND_ACCEPT);
	hometoast_say(TOASTART_CAMERA, TOAST_PLAIN, T(S_ALBUM_MOVED), true);
	album_left(st, at, true);
	immichd_look();
	return true;
}

bool album_do_delete_lost(album_state *st, int at)
{
	app *a = st->a;

	uisound_play(DS_SOUND_ACCEPT);
	if (!confirm_ask(a, CQ_ALBUM_FOREVER, T(S_ALBUM_BROKEN_ASK)) || !a->running) return false;
	if (!alb_remove(db_lib(), P_CARD, album_at(st, at))) { said_failed(st); return false; }
	album_left(st, at, true);
	return true;
}

bool album_do_again(album_state *st, int at)
{
	if (!albmend_again(P_CARD, album_at(st, at)->path)) { said_failed(st); return false; }
	uisound_play(DS_SOUND_ACCEPT);
	hometoast_say(TOASTART_CAMERA, TOAST_PLAIN, T(S_ALBUM_MENDING), true);
	card_item(st, at)->lost = ALB_MENDING;
	return true;
}

bool album_do_restore(album_state *st, int at)
{
	alb_item x = *album_at(st, at);

	if (!alb_restore(P_CARD, &x)) { said_failed(st); return false; }
	uisound_play(DS_SOUND_ACCEPT);
	hometoast_say(TOASTART_CAMERA, TOAST_DONE, T(S_ALBUM_RESTORED), true);
	album_came_back(st, at, x);
	immichd_look();
	return true;
}

bool album_do_forever(album_state *st, int at)
{
	uisound_play(DS_SOUND_ACCEPT);
	if (!forever_ask(st, at, CQ_ALBUM_FOREVER, CQ_ALBUM_FOREVER_STAYS)) return false;
	if (!alb_forever(P_CARD, album_at(st, at))) { said_failed(st); return false; }
	album_left(st, at, true);
	return true;
}

bool album_do_fav(album_state *st, int at)
{
	alb_item *it = album_at(st, at);

	if (st->list_del || it->lost || !alb_fav_set(db_lib(), it, !it->fav)) { uisound_play(DS_SOUND_DENY); return false; }
	uisound_play(DS_SOUND_ACCEPT);
	/* In Favorites, one that is no favorite any more leaves the album */
	if (st->open >= 0 && st->al[st->open].kind == ALB_A_FAV) album_left(st, at, false);
	else st->nal = alb_albums(st->it, st->n, st->del, st->ndel, st->al, ALBUM_ALBUMS);
	return true;
}

/* ---- to all that are picked ---------------------------------------------- */

/* The pictures that are picked, in the order of the list; the caller's to
 * free. NULL with no memory. */
static alb_item **picks(album_state *st, int *n)
{
	alb_item **p = malloc((size_t)(st->nsel + 1) * sizeof *p);

	*n = 0;
	for (int i = 0; p && i < st->nlist && *n < st->nsel; i++)
		if (album_at(st, i)->pick == PICK_ON) p[(*n)++] = album_at(st, i);
	return p;
}

/* The model after something was done to those marked PICK_DONE: `gone` when
 * they left the card's pictures or Recently Deleted, and else they only leave
 * the Favorites, where that is what is in sight. `back` are `nback` that came
 * out of Recently Deleted. The focus goes to the next that is left. */
static void all_out(album_state *st, bool gone, const alb_item *back, int nback)
{
	const bool leave = gone || (st->open >= 0 && st->al[st->open].kind == ALB_A_FAV);
	int cur = st->cur, n, to = 0;
	kept_tex *k;

	for (int i = 0; leave && i < st->cur; i++)
		if (album_at(st, i)->pick == PICK_DONE && (gone || !album_at(st, i)->fav)) cur--;
	n = tex_keep(st, &k);
	for (int i = 0; i < st->n; i++) {
		if (st->it[i].pick == PICK_DONE && gone) continue;
		if (st->it[i].pick == PICK_DONE) st->it[i].pick = PICK_NONE;
		if (to != i) st->it[to] = st->it[i];
		to++;
	}
	st->n = to;
	if (nback) alb_put_all(&st->it, &st->n, back, nback);
	if (gone) deleted_read(st);
	list_again(st, cur);
	tex_back(st, k, n);
	if (!st->nsel) pick_stop(st);
}

/* Each of `p` marked as the first `done` of them are done */
static void all_mark(alb_item *const *p, int done)
{
	for (int i = 0; i < done; i++) p[i]->pick = PICK_DONE;
}

/* A favorite, or none any more, each of `p`: one write for all of them */
static int all_fav(album_state *st, alb_item *const *p, int n, bool on, work_run *w)
{
	const bool one = n > 1 && db_begin(db_lib());
	int done = 0;

	while (done < n && (p[done]->fav == on || alb_fav_set(db_lib(), p[done], on))) work_step(w, ++done);
	if (!one || db_commit(db_lib())) return done;
	/* The card did not have them: what it still says */
	db_rollback(db_lib());
	for (int i = 0; i < st->n; i++) st->it[i].fav = 0;
	alb_fav_load(db_lib(), P_CARD, st->it, st->n);
	return 0;
}

/* Delete's: into Recently Deleted. One that is not on the card any more is
 * left out and the rest still go; *why is the first that stopped it, 0 when
 * all went. */
static int all_delete(alb_item *const *p, int n, work_run *w, int *why)
{
	int done = 0;

	*why = 0;
	for (int i = 0; i < n; i++) {
		const int k = alb_delete_all(db_lib(), P_CARD, (const alb_item *const *)(p + i), n - i, album_now() / 86400, work_step, w);
		const int no = errno;

		all_mark(p + i, k);
		done += k;
		i += k;
		w->from = i + 1;
		if (i >= n) break;
		if (!*why) *why = no ? no : EIO;
		if (no != ENOENT) { *why = no; break; }
	}
	return done;
}

/* Out of Recently Deleted, each where it was or beside what is there now */
static int all_restore(alb_item *const *p, int n, work_run *w, alb_item **back)
{
	alb_item **b = malloc((size_t)(n + 1) * sizeof *b), *x = malloc((size_t)(n + 1) * sizeof *x);
	int done = 0;

	for (int i = 0; b && x && i < n; i++) x[i] = *p[i], b[i] = &x[i];
	if (b && x) done = alb_restore_all(P_CARD, b, n, work_step, w);
	all_mark(p, done);
	for (int i = 0; i < done; i++) x[i].days = 0, x[i].fav = x[i].pick = 0;
	free(b);
	*back = x;
	return done;
}

/* Delete on a card with no room for Recently Deleted's list: those that are
 * left off the card for good, asked once. False when one could not go. */
static bool all_full(album_state *st)
{
	const int asked = st->nsel;
	int done = 0, n;
	alb_item **p;
	work_run w;
	char s[512];

	snprintf(s, sizeof s, TN(S_ALBUM_N_FULL_ASK, asked), asked);
	if (!confirm_ask(st->a, CQ_ALBUM_FULL, s) || !st->a->running) return true;
	if (!(p = picks(st, &n))) return false;
	w = work_begin(st, n);
	while (done < n && alb_remove(db_lib(), P_CARD, p[done])) work_step(&w, ++done);
	work_end(st);
	all_mark(p, done);
	free(p);
	if (done) all_out(st, true, NULL, 0);
	return done == n;
}

void album_do_all(album_state *st, album_all what)
{
	static const str_id SAID[] = { [ALBUM_ALL_FAV] = S_ALBUM_N_FAVED, [ALBUM_ALL_UNFAV] = S_ALBUM_N_UNFAVED, [ALBUM_ALL_DELETE] = S_ALBUM_N_MOVED,
	                               [ALBUM_ALL_RESTORE] = S_ALBUM_N_RESTORED };
	int done = 0, why = 0, n;
	alb_item *back = NULL, **p;
	work_run w;
	char s[512];
	bool ok;

	if (st->list_imm || !st->nsel) { uisound_play(DS_SOUND_DENY); return; }
	if (what == ALBUM_ALL_FOREVER) {
		snprintf(s, sizeof s, TN(S_ALBUM_N_FOREVER_ASK, st->nsel), st->nsel);
		if (!confirm_ask(st->a, CQ_ALBUM_FOREVER, s) || !st->a->running) return;
	}
	if (!(p = picks(st, &n))) { said_failed(st); return; }
	w = work_begin(st, n);
	switch (what) {
	case ALBUM_ALL_FAV:
	case ALBUM_ALL_UNFAV:
		done = all_fav(st, p, n, what == ALBUM_ALL_FAV, &w);
		all_mark(p, done);
		break;
	case ALBUM_ALL_DELETE: done = all_delete(p, n, &w, &why); break;
	case ALBUM_ALL_RESTORE: done = all_restore(p, n, &w, &back); break;
	case ALBUM_ALL_FOREVER:
		done = alb_forever_all(P_CARD, (const alb_item *const *)p, n, work_step, &w);
		all_mark(p, done);
		break;
	}
	work_end(st);
	free(p);
	if (done) all_out(st, what >= ALBUM_ALL_DELETE, back, back ? done : 0);
	free(back);
	ok = done == n;
	if (!ok && why == ENOSPC) ok = all_full(st);
	if (!st->a->running) return;
	if (!ok) {
		said_failed(st);
	} else if (done && what != ALBUM_ALL_FOREVER) {
		uisound_play(DS_SOUND_ACCEPT);
		snprintf(s, sizeof s, TN(SAID[what], done), done);
		hometoast_say(TOASTART_CAMERA, what == ALBUM_ALL_DELETE ? TOAST_PLAIN : TOAST_DONE, s, true);
	}
	if (done && (what == ALBUM_ALL_DELETE || what == ALBUM_ALL_RESTORE)) immichd_look();
}

/* Use as Cover (Board 21): the picture copied in as the game's cover, as
 * the row of that name in the game's details does (media_screen.h), the
 * cover from before its screenshots kept as Before */
bool album_do_cover(album_state *st, int at, int shelf, int game)
{
	app *a = st->a;
	const system_cfg *s = &a->sys.systems[shelf];
	const game_entry *g = &sys_games_c(&a->view[shelf])->items[game];
	const alb_item *it = album_at(st, at);
	const char *roms = game_roms_root(s, g), *folder = game_folder(s, g);
	char from[1536], dest[1536], said[320];

	album_path(it, from, sizeof from);
	/* One from Pictures was put there by anyone: a file that is no picture
	 * is not made a cover, which no page here would show */
	if (it->kind == ALB_PIC && !art_is_cover(from)) {
		media_no_picture();
		return false;
	}
	/* One from Pictures is the player's own, and has no record */
	if (it->kind == ALB_PIC ? !mf_file_use(roms, folder, g->name, from, NULL, dest, (int)sizeof dest)
	                        : !mf_file_use_own(roms, folder, g->name, from, it->when, dest, (int)sizeof dest)) {
		media_cover_unchanged(g->name);
		return false;
	}
	art_shrink(dest);
	st->covers_changed = true;
	if (coverkeep_out(P_CARD, roms, folder, g->name)) {
		hometoast_sentences(TOASTART_CAMERA, TOAST_DONE, T(S_MEDIA_KEPT), true);
		return true;
	}
	snprintf(said, sizeof said, T(S_ALBUM_COVER_NOW), g->title);
	hometoast_say(TOASTART_CAMERA, TOAST_DONE, said, true);
	return true;
}

static void turn_tab(album_state *st, int d)
{
	const int from = st->tab;
	unsigned now = anim_now();

	st->keep_cur[st->tab] = st->cur;
	st->keep_top[st->tab] = (int)lroundf(top_now(st, now));
	st->tab = (st->tab + d + album_tabs()) % album_tabs();
	/* The Library's headings can be the games' (sort_word), and the
	 * server's albums were in their place */
	if (st->tab != ALBUM_TAB_LIBRARY || from == ALBUM_TAB_IMMICH) albums_build(st);
	list_build(st, st->keep_cur[st->tab], st->keep_top[st->tab]);
}

/* A press on a picture. False when the page is to close. */
static bool picture_keys(album_state *st)
{
	app *a = st->a;

	/* One that is being repaired has no Details: not known yet what it is */
	if (a->in.pressed[IN_X] && album_at(st, st->cur)->lost == ALB_MENDING) {
		uisound_play(DS_SOUND_DENY);
		return true;
	}
	/* A opens it; X opens it with Details up, and is back here as they close */
	if (a->in.pressed[IN_ACCEPT] || a->in.pressed[IN_X]) {
		int to;

		uisound_play(DS_SOUND_ACCEPT);
		to = album_view(st, st->cur, album_cell_on_screen(st, st->cur), a->in.pressed[IN_X]);
		if (to == ALBUM_VIEW_PLAY) return false;
		if (to >= 0) album_focus(st, to);
		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
	}
	return true;
}

/* While several are picked, the buttons that have a meaning of their own
 * then: 1 when one was pressed, 0 for none of them, -1 when the page closes */
static int several_keys(album_state *st)
{
	app *a = st->a;

	if (a->in.pressed[IN_BACK]) {
		uisound_play(DS_SOUND_BACK);
		pick_stop(st);
		return 1;
	}
	if (a->in.pressed[IN_X]) {
		if (!st->nsel) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		return several_menu(st) ? 1 : -1;
	}
	if (a->in.pressed[IN_START]) {
		const bool on = !all_picked(st);

		uisound_play(DS_SOUND_ACCEPT);
		for (int i = 0; i < st->nlist; i++) pick_set(st, i, on);
		return 1;
	}
	if (a->in.pressed[IN_ACCEPT]) {
		if (!may_pick(st, st->cur)) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		pick_set(st, st->cur, !picked(st, st->cur));
		return 1;
	}
	if (a->in.pressed[IN_Y] || a->in.pressed[st->keys.key[ABK_PREV]] || a->in.pressed[st->keys.key[ABK_NEXT]]) {
		uisound_play(DS_SOUND_DENY);
		return 1;
	}
	return 0;
}

/* This pass's keys; false when the page closes */
static bool album_keys(album_state *st)
{
	int several;
	app *a = st->a;
	in_button b = in_repeat(&a->in, IN_LEFT) ? IN_LEFT : in_repeat(&a->in, IN_RIGHT) ? IN_RIGHT :
	              in_repeat(&a->in, IN_UP) ? IN_UP : in_repeat(&a->in, IN_DOWN) ? IN_DOWN : IN_NONE;
	const in_button prev = st->keys.key[ABK_PREV], next = st->keys.key[ABK_NEXT], out = st->keys.key[ABK_OUT], in = st->keys.key[ABK_IN];

	/* While the card is read there is nothing to do but leave */
	if (st->rd) {
		if (a->in.pressed[IN_BACK]) uisound_play(DS_SOUND_BACK);
		return !a->in.pressed[IN_BACK];
	}
	if (a->in.pressed[IN_MENU]) {
		menu_style ms = page_menu(a);

		uisound_play(DS_SOUND_ACCEPT);
		menu_run(a, &ms, menu_build, menu_key, st);
		if (st->show_asked && a->running) album_focus(st, album_show(st, st->cur));
		st->show_asked = false;
		return a->running;
	}
	if (st->picking && (several = several_keys(st))) return several > 0;
	if (a->in.pressed[IN_BACK]) {
		uisound_play(DS_SOUND_BACK);
		if (st->open < 0) return false;
		st->open = -1;
		list_build(st, st->keep_cur[st->tab], st->keep_top[st->tab]);
		return true;
	}
	if (st->open < 0 && (a->in.pressed[prev] || a->in.pressed[next])) {
		step_sound(a, a->in.pressed[prev] ? IN_L1 : IN_R1, 0, 1);
		turn_tab(st, a->in.pressed[prev] ? -1 : 1);
		return true;
	}
	if (a->in.pressed[IN_Y] && sorts_here(st)) {
		uisound_play(DS_SOUND_ACCEPT);
		return sort_menu(st);
	}
	/* Neither Y nor X does anything without a picture: said, as anywhere */
	if (a->in.pressed[IN_Y] || (a->in.pressed[IN_X] && (!st->lay.n || !pictures(st)))) {
		uisound_play(DS_SOUND_DENY);
		return true;
	}
	if (!st->lay.n) return true;
	if (a->in.pressed[out] || a->in.pressed[in]) {
		int z = st->zoom + (a->in.pressed[out] ? 1 : -1);

		if (!pictures(st) || z < 0 || z >= ALB_ZOOMS) {
			uisound_play(DS_SOUND_EDGE);
		} else {
			step_sound(a, a->in.pressed[out] ? IN_L1 : IN_R1, 0, 1);
			zoom_to(st, z);
			fprintf(stderr, "album: zoom %d\n", z);
		}
		return true;
	}
	if (b != IN_NONE) {
		int to = alb_move(&st->lay, st->cur, b == IN_LEFT ? -1 : b == IN_RIGHT ? 1 : 0, b == IN_UP ? -1 : b == IN_DOWN ? 1 : 0);

		/* An end: heard on the press, never again while it is held */
		if (to < 0) {
			if (a->in.pressed[b]) uisound_play(DS_SOUND_EDGE);
		} else {
			step_sound(a, b, st->cur, to);
			focus_to(st, to);
		}
		return true;
	}
	if (pictures(st)) {
		return picture_keys(st);
	} else if (a->in.pressed[IN_ACCEPT]) {
		uisound_play(DS_SOUND_ACCEPT);
		st->keep_cur[st->tab] = st->cur;
		st->keep_top[st->tab] = st->top_to;
		st->open = st->cur;
		if (st->tab == ALBUM_TAB_IMMICH) album_imm_opened(st);
		list_build(st, 0, 0);
	}
	return true;
}

/* ---- the page ----------------------------------------------------------- */

/* The card's pictures are read: into the page */
static void card_in(album_state *st)
{
	model_take(st);
	list_build(st, 0, 0);
}

static void album_open(album_state *st, app *a, bool wait)
{
	memset(st, 0, sizeof *st);
	st->a = a;
	st->open = -1;
	st->win_last = -1;
	st->view_for = -1;
	st->play_shelf = st->play_game = -1;
	st->sort = (alb_sort)db_get_int(db_dev(), ALBUM_SORT_KEY, db_get_int(db_dev(), ALBUM_OLDEST_KEY, 0) ? ALB_S_OLDEST : ALB_S_NEWEST);
	if ((int)st->sort < 0 || st->sort >= ALB_SORTS) st->sort = ALB_S_NEWEST;
	st->zoom = db_get_int(db_dev(), ALBUM_ZOOM_KEY, ALB_ZOOM_SHIPS);
	if (st->zoom < 0 || st->zoom >= ALB_ZOOMS) st->zoom = ALB_ZOOM_SHIPS;
	album_keys_load(&st->keys);
	st->mended = albmend_count();
	st->rd = album_read_start(a, st->sort == ALB_S_LARGEST);
	st->rd_at = anim_now();
	list_build(st, 0, 0);
	/* A shot is of the page with its pictures, however long they take */
	if (st->rd && album_read_done(st->rd, wait ? SDL_MUTEX_MAXWAIT : READ_WAIT)) card_in(st);
}

static void album_close(album_state *st)
{
	album_imm_close(st);
	tex_free(st);
	alb_lay_free(&st->lay);
	free(st->list);
	free(st->word);
	free(st->sel);
	model_free(st);
}

void album_screen(app *a)
{
	album_state *st = calloc(1, sizeof *st);
	unsigned opened = plat_now_ms();
	bool drawn = false;
	int base;

	if (!st) return;
	album_open(st, a, false);
	/* Album opened: what waits for Immich goes (nothing with none), and what
	 * went is held against the server, since the page says it is there. Its
	 * private network is wanted now, and not once the start is over. */
	immichd_hold(true);
	if (immichd_on() && immichd_by_mesh()) meshd_need();
	g_page = st;
	base = panel_base();
	g_base_page = album_base;
	g_base_ctx = st;
	while (!want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (plat_display_changed()) { display_handoff(a); break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		page_select(a, NULL);
		levels_keys(&a->in, BOOST_HIDE);
		if (st->rd && album_read_done(st->rd, 0)) card_in(st);
		mended_in(st);
		if (!album_keys(st)) break;
		if (g_menu_closing) break;

		texload_deliver(theme_index(), album_got, st);
		imm_pass(st);
		album_imm_save_pass(st);
		immichd_hold(false);
		tick_tint(a);
		tick_theme(a);
		album_draw(st);
#ifdef ZYPEROS_DESK
		album_desk_note(st);
#endif
		panel_leave_draw(a, 0);
		plat_draw_osd(a->r);
		plat_present();
		if (!drawn) {
			drawn = true;
			fprintf(stderr, "album: first frame %u ms\n", (unsigned)plat_now_ms() - opened);
		}
		ui_frame_rest(16);
	}
	mm_close(base, anim_now(), 0, g_menu_closing);
	g_base_page = NULL;
	g_base_ctx = NULL;
	{
		int shelf = st->play_shelf, game = st->play_game;
		bool covers = st->covers_changed, known = !st->rd;
		int n = st->n, ndel = st->ndel;

		if (st->rd) album_read_drop(st->rd);
		st->rd = NULL;
		g_page = NULL;
		album_close(st);
		free(st);
		/* The shelves' cards were made from the covers there were */
		if (covers) {
			free_all_textures(a);
			snapshelf_media_changed();
		}
		/* The home's group with what the page knows of the card, which is
		 * not read for it again */
		if (known && a->running) {
			shelf_album_counted(n, ndel);
			refresh_shots_shelf(a);
		}
		/* Play Game: the game's shelf, on it, and its start, as a pick from
		 * anywhere else is (pick_launch) */
		if (shelf >= 0 && a->running) {
			g_pick.shelf = shelf;
			g_pick.game = game;
			g_pick.hold_ms = 0;
			pick_launch(a);
		}
	}
}

/* ---- a shot ------------------------------------------------------------- */

const char *shot_album;

void album_shot(app *a)
{
	static album_state st;
	static bool made;
	const char *name = shot_album;

	if (!made) {
		made = true;
		album_open(&st, a, true);
		/* What the page read, for the checks that run a shot of it */
		fprintf(stderr, "album: %d pictures, first [%s] second [%s]\n", st.n, st.n > 0 ? st.it[0].path : "",
		        st.n > 1 ? st.it[1].path : "");
		/* delete-now: X on the first picture, as the page does it */
		if (!strcmp(name, "delete-now") && st.n > 0) {
			char was[256];

			snprintf(was, sizeof was, "%s", st.it[0].path);
			if (alb_delete(db_lib(), P_CARD, &st.it[0], album_now() / 86400)) fprintf(stderr, "album: deleted [%s]\n", was);
			album_left(&st, 0, true);
		}
		if (shot_immich && !strncmp(shot_immich, "tab-", 4)) {
			/* --immich tab-...: with --album, the tab, an album of it, or the viewer */
			if (strncmp(shot_immich, "tab-library", 11)) {
				album_imm_shot(&st, shot_immich);
				st.tab = ALBUM_TAB_IMMICH;
				albums_build(&st);
				if (strcmp(name, "immich")) st.open = strstr(shot_immich, "album") ? 2 : 0;
				list_build(&st, 0, 0);
			}
		} else if (!strcmp(name, "albums")) {
			st.tab = ALBUM_TAB_ALBUMS;
			list_build(&st, 0, 0);
		} else if (!strcmp(name, "open") || !strcmp(name, "videos")) {
			const alb_album_kind want = name[0] == 'v' ? ALB_A_VIDEOS : ALB_A_GAME;

			st.tab = ALBUM_TAB_ALBUMS;
			for (int i = 0; i < st.nal; i++)
				if (st.al[i].kind == want) { st.open = i; break; }
			list_build(&st, 0, 0);
		} else if (!strcmp(name, "deleted") || !strcmp(name, "deleted-empty") || !strcmp(name, "forever-ask")) {
			/* The newest picture deleted, for the album to have one */
			if (strcmp(name, "deleted-empty") && st.n > 0) {
				alb_delete(NULL, P_CARD, &st.it[0], album_now() / 86400 - 4);
				album_left(&st, 0, true);
			}
			st.tab = ALBUM_TAB_ALBUMS;
			st.open = st.nal - 1;
			list_build(&st, 0, 0);
		} else if (!strncmp(name, "by-", 3)) {
			/* The Library in each of its orders */
			static const char *const BY[ALB_SORTS] = { "newest", "oldest", "game", "system", "largest" };

			for (int i = 0; i < ALB_SORTS; i++)
				if (!strcmp(name + 3, BY[i])) st.sort = (alb_sort)i;
			list_build(&st, 0, 0);
		} else if (!strncmp(name, "several", 7)) {
			/* Two picked, the focus on the next; or all of them */
			const bool all = !strcmp(name, "several-all");

			pick_start(&st);
			st.pick_at = 0;
			for (int i = all ? 0 : 1; i < st.nlist && (all || i < 4); i += all ? 1 : 2) pick_set(&st, i, true);
			if (!all && st.nlist > 4) album_focus(&st, 4);
		} else if (!strcmp(name, "empty")) {
			st.tab = ALBUM_TAB_ALBUMS;
			st.open = 0;                  /* Favorites, with none */
			list_build(&st, 0, 0);
		} else if (!strncmp(name, "zoom-", 5)) {
			/* The Library at each of its zooms */
			zoom_to(&st, atoi(name + 5) % ALB_ZOOMS);
			st.zoom_at = 0;
		} else if (!strcmp(name, "reading")) {
			/* Before the card is read, long enough for its line */
			model_free(&st);
			list_build(&st, 0, 0);
			st.rd = album_read_start(a, false);
			st.rd_at = anim_now() - READ_SAID;
		} else if (!strcmp(name, "library-scrolled")) {
			list_build(&st, st.lay.n - 1, 0);
		} else if (!strcmp(name, "sheet-deleted")) {
			if (st.n > 0) {
				alb_delete(NULL, P_CARD, &st.it[0], album_now() / 86400 - 4);
				album_left(&st, 0, true);
			}
			st.tab = ALBUM_TAB_ALBUMS;
			st.open = st.nal - 1;
			list_build(&st, 0, 0);
		}
	}
	if (!strncmp(name, "slideshow", 9)) {
		album_show_shot(&st, name + 9);
		return;
	}
	if (!strncmp(name, "viewer", 6) || !strncmp(name, "sheet", 5)) {
		album_view_shot(&st, name);
		return;
	}
	album_draw(&st);
	if (strstr(name, "-ask")) ui_fit_frame();   /* the question covers the page's words (the host's fit check) */
	if (!strcmp(name, "menu")) {
		/* MENU on the page: its rows, over the Library */
		menu_row rows[MENU_ROWS];
		const char *heading;
		int n = menu_build(&st, rows, MENU_ROWS, &heading);
		menu_style ms = page_menu(a);

		menu_draw_styled(a, &ms, heading, rows, n, MENU_ZOOM);
	} else if (!strcmp(name, "sort-by")) {
		sort_menu(&st);
	} else if (!strcmp(name, "several-details")) {
		several_menu(&st);
	} else if (!strcmp(name, "several-ask") || !strcmp(name, "several-full-ask")) {
		/* Delete Forever on all that are picked, and Delete on a full card */
		const str_id ask = name[8] == 'f' ? S_ALBUM_N_FULL_ASK : S_ALBUM_N_FOREVER_ASK;
		char s[512];

		snprintf(s, sizeof s, TN(ask, 12), 12);
		confirm_preview(a, ask == S_ALBUM_N_FULL_ASK ? CQ_ALBUM_FULL : CQ_ALBUM_FOREVER, s);
	} else if (!strcmp(name, "shortcuts") || !strcmp(name, "shortcut-wait")) {
		album_keys_shot(a, !strcmp(name, "shortcut-wait"));
	} else if (!strcmp(name, "forever-ask")) {
		/* X in Recently Deleted: the one question Album asks */
		confirm_preview(a, CQ_ALBUM_FOREVER, T(S_ALBUM_FOREVER_ASK));
	} else if (!strcmp(name, "full-ask")) {
		/* ...but for Delete on a card with no room left */
		confirm_preview(a, CQ_ALBUM_FULL, T(S_ALBUM_FULL_ASK));
	} else if (!strcmp(name, "lost-ask")) {
		/* ...and for a recording that could not be made whole */
		confirm_preview(a, CQ_ALBUM_FOREVER, T(S_ALBUM_BROKEN_ASK));
	}
}
