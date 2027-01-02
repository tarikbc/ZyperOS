/* SPDX-License-Identifier: GPL-3.0-only */
#include "saver_screen.h"

#include "album_show.h"
#include "app.h"
#include "card2_shelf.h"
#include "card2io.h"
#include "cartlabel.h"
#include "clock.h"
#include "clock_saver.h"
#include "ctl_channel.h"
#include "ds/focus.h"
#include "esmedia.h"
#include "mp4video.h"
#include "mp4c.h"
#include "home.h"
#include "panel.h"
#include "pixelbox.h"
#include "randgame.h"
#include "saver.h"
#include "saver_card.h"
#include "share_screen.h"
#include "shelf_draw.h"
#include "shelfbuild.h"
#include "snaps.h"
#include "snapview.h"
#include "taskhold.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"

#include <SDL.h>
#include <SDL_image.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

/* ---------- the screensaver (src/saver.h; DESIGN.md 11.37) ---------------- *
 *
 * A MODE OF THE SHELF'S LOOP, not a screen of its own: the loop goes on
 * doing everything it does (the power button and Auto Off, the dark screen on
 * the cable, a computer plugged in, px2-open's commands), and where it would
 * draw the shelf it draws this. So the screensaver never has to remember to
 * be a good citizen, and cannot outlive what ends the shelf: idle_due is
 * asked before saver_pass on every pass.
 *
 * What it plays is the video snaps the scraper keeps (src/snaps.c), one at a
 * time through the same daemon thread the shelf's focused cover uses
 * (snap_ask), muted always; with no snap on the card, the covers, one drawn
 * frame each; with neither, nothing, and it does not try again until a button
 * is pressed. */

static struct {
	bool         on;
	bool         video;              /* the pool is of snaps; else of covers */
	bool         album, waits;       /* Album's slideshow in place of them; the card being read for it */
	bool         clock;              /* the clock in place of them */
	unsigned     started, last_draw;
	saver_beat   beat;               /* its passes' ends: another had the screen */
	saver_frames frames;             /* what they took, for the log */
	plat_ram     memory;             /* ...and the memory's clock at the last */
	bool         spent;              /* it cannot be shown now: not again until a press */
	saver_show   show;
	saver_recent recent;
	int         *shelf, *game;       /* the pool: a game on a shelf with a snap */
	int          n, cap;
	int          at;                 /* the pool entry on screen */
	/* The shelves as the pool counts them, by tag, and the file of the game
	 * on screen: a shelf that comes as this runs (Recents, by Sync) moves
	 * the ones after it (saver_pool_follow) */
	char         tags[CFG_MAX_SYSTEMS][sizeof ((system_cfg *)0)->tag];
	int          ntags;
	char         file[LIB_PATH];
	char         title[LIB_NAME], sysname[CFG_STR];
	unsigned     accent;
	SDL_Texture *cover;
	int          cw, ch;
	char         tag[CFG_STR];       /* its system's */
	saver_card   card;
	pixelbox     keys_box;
} g_sv;

static void saver_art_free(void)
{
	saver_card_free(&g_sv.card);
	pixelbox_free(&g_sv.keys_box);
}

static void saver_pool_free(void)
{
	free(g_sv.shelf);
	free(g_sv.game);
	g_sv.shelf = g_sv.game = NULL;
	g_sv.n = g_sv.cap = 0;
}

static void saver_tags_note(const app *a)
{
	for (g_sv.ntags = 0; g_sv.ntags < sys_kept(a); g_sv.ntags++)
		snprintf(g_sv.tags[g_sv.ntags], sizeof g_sv.tags[0], "%s", a->sys.systems[g_sv.ntags].tag);
}

static bool saver_pool_add(int shelf, int game)
{
	if (g_sv.n == g_sv.cap) {
		int cap = g_sv.cap ? g_sv.cap * 2 : 256;
		int *s = realloc(g_sv.shelf, (size_t)cap * sizeof *s);
		int *g;

		if (!s) return false;
		g_sv.shelf = s;
		if (!(g = realloc(g_sv.game, (size_t)cap * sizeof *g))) return false;
		g_sv.game = g;
		g_sv.cap = cap;
	}
	g_sv.shelf[g_sv.n] = shelf;
	g_sv.game[g_sv.n++] = game;
	return true;
}

/* The pool's shelves where they are now: a shelf that went is past the last */
static void saver_pool_follow(app *a)
{
	int to[CFG_MAX_SYSTEMS], i;
	bool moved = false;

	for (i = 0; i < g_sv.ntags; i++) {
		if ((to[i] = sys_at_tag(a, g_sv.tags[i])) < 0) to[i] = CFG_MAX_SYSTEMS;
		if (to[i] != i && g_sv.tags[i][0]) moved = true;
	}
	if (!moved) return;
	for (i = 0; i < g_sv.n; i++)
		if (g_sv.shelf[i] < g_sv.ntags) g_sv.shelf[i] = to[g_sv.shelf[i]];
	saver_tags_note(a);
}

/* The game on screen, by its shelf's tag and its file, as A finds it now;
 * false when it is off the card */
static bool saver_here(app *a, int *shelf, int *game)
{
	const game_list *gl;

	saver_pool_follow(a);
	*shelf = g_sv.shelf[g_sv.at];
	if (*shelf >= a->sys.count) return false;
	gl = sys_games(&a->view[*shelf]);
	for (*game = 0; *game < gl->count; ++*game)
		if (!strcmp(gl->items[*game].file, g_sv.file)) return true;
	return false;
}

/* A console's covers by stem, sorted, as snap_names_for lists its snaps: one
 * listing of its .media. NULL, and 0, when there are none. The caller frees. */
static char **saver_cover_stems(const char *roms, const char *folder, int *count)
{
	char dir[CFG_STR * 4], **v = NULL;
	struct dirent *e;
	int n = 0, cap = 0;
	DIR *d;

	*count = 0;
	snprintf(dir, sizeof dir, "%s/%s/.media", roms, folder);
	/* the second card's through src/card2io.h */
	if (!(d = card2io_opendir(dir))) return NULL;
	while ((e = readdir(d))) {
		size_t len = strlen(e->d_name);
		char *stem;

		if (e->d_name[0] == '.' || len < 5 || strcasecmp(e->d_name + len - 4, ".png")) continue;
		if (n == cap) {
			char **w = realloc(v, (size_t)(cap = cap ? cap * 2 : 64) * sizeof *w);

			if (!w) break;
			v = w;
		}
		if (!(stem = strndup(e->d_name, len - 4))) break;
		v[n++] = stem;
	}
	closedir(d);
	if (n) qsort(v, (size_t)n, sizeof *v, snap_name_cmp);
	*count = n;
	return v;
}

/* The games it may show: those Random Game picks from every system (not MP4's
 * albums, not Favorites' copies, not a Ports shelf with only PortMaster's
 * offer) that have a snap on the card and on for their console with `video`,
 * else a cover, as the shelf finds them (src/esmedia.h's game_media_listed:
 * the game's own in .media, else EmulationStation's, gamelist.xml's
 * ./images/... too). One listing of each console's .media and its index,
 * here and once, as the screensaver begins: no file is looked at per game.
 * Until 2026-11-23 it read .media alone, and a system whose gamelist.xml
 * named its pictures never came on (moroboshi69 on the Discord). */
static void saver_pool_build(app *a, bool video)
{
	int i, j;

	saver_pool_free();
	saver_tags_note(a);
	for (i = 0; i < a->sys.count; i++) {
		const system_cfg *s = &a->sys.systems[i];
		/* Every game of the system, in every folder (sys_games): the index
		 * is pick_launch's, which opens the game's folder */
		const game_list *gl = sys_games(&a->view[i]);

		if (is_mp4(s) || a->view[i].owner || pm_only_offer(a, i) || !s->folder[0]) continue;
		/* Each card's games of the system from the folders they are in
		 * there (game_folder): the system card's, then a second card's
		 * (src/card2_shelf.h), whose games are not shown while it is out */
		const game_entry *firsts[2][LIB_SIBS + 1] = { { NULL } };

		for (j = 0; j < gl->count; j++) {
			const game_entry *g = &gl->items[j];
			const game_entry **at = &firsts[g->card ? 1 : 0][g->sib <= LIB_SIBS ? g->sib : 0];

			if (!g->folder && !*at && !card2_shelf_grey(g)) *at = g;
		}
		for (int c = 0; c < 2 * (LIB_SIBS + 1); c++) {
			const game_entry *first = firsts[c / (LIB_SIBS + 1)][c % (LIB_SIBS + 1)];
			const char *roms, *folder;
			char **stems = NULL;
			int n = 0;

			if (!first) continue;
			roms = game_roms_root(s, first);
			folder = game_folder(s, first);
			/* EmulationStation's index of the folder, as the shelf's cover
			 * worker builds it (nothing to read where there is none) */
			es_build(roms, folder);
			if (video) {
				const snap_names *sn = snap_names_for(roms, folder, s->folder);

				if (!sn->on) continue;
				stems = sn->stems;
				n = sn->n;
			} else {
				stems = saver_cover_stems(roms, folder, &n);
			}
			for (j = 0; j < gl->count; j++) {
				const game_entry *g = &gl->items[j];

				if (g->folder || g->card != first->card || g->sib != first->sib || card2_shelf_grey(g))
					continue;
				if (game_media_listed(roms, folder, g->file, g->name, video ? ES_VIDEO : ES_COVER,
				                      stems, n) &&
				    !saver_pool_add(i, j))
					break;
			}
			/* snap_names_for's lists are its own, kept; the covers' are ours */
			if (!video) {
				while (n > 0) free(stems[--n]);
				free(stems);
			}
		}
	}
}

/* A cover as a texture, through the surface texload makes one from: ARGB8888,
 * the one format every GPU path of the launcher takes (a texture straight
 * from IMG_LoadTexture of an RGB file drew nothing on the Pixel 2's GL). */
static SDL_Texture *saver_cover_load(SDL_Renderer *r, const char *path, int *w, int *h)
{
	SDL_Surface *conv = cart_label_load(path);   /* a PICO-8 cart as its label */
	SDL_Texture *t;

	if (!conv) return NULL;
	t = SDL_CreateTextureFromSurface(r, conv);
	cart_label_sharp(t, conv);
	*w = conv->w;
	*h = conv->h;
	SDL_FreeSurface(conv);
	if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	return t;
}

/* The next one: picked, checked to be on the card, and asked for. False when
 * none could be found. */
static bool saver_next(app *a, unsigned now)
{
	int tries = 6, k;

	if (g_sv.cover) { SDL_DestroyTexture(g_sv.cover); g_sv.cover = NULL; }
	saver_pool_follow(a);
	for (k = 0; k < tries; k++) {
		int i = saver_pick(g_sv.n, rg_random(), &g_sv.recent);
		const system_cfg *s;
		const game_entry *g;
		char path[LIB_PATH * 2];

		if (i < 0) return false;
		saver_recent_add(&g_sv.recent, i);
		if (g_sv.shelf[i] >= a->sys.count || g_sv.game[i] >= sys_games(&a->view[g_sv.shelf[i]])->count)
			continue;
		s = &a->sys.systems[g_sv.shelf[i]];
		g = &sys_games(&a->view[g_sv.shelf[i]])->items[g_sv.game[i]];
		/* The file as the shelf takes it: its own, else EmulationStation's */
		if (card2_shelf_grey(g) ||
		    !game_media(game_roms_root(s, g), game_folder(s, g), g->file, g->name,
		                g_sv.video ? ES_VIDEO : ES_COVER, true, path, sizeof path))
			continue;
		if (!g_sv.video && !(g_sv.cover = saver_cover_load(a->r, path, &g_sv.cw, &g_sv.ch))) continue;
		g_sv.at = i;
		snprintf(g_sv.title, sizeof g_sv.title, "%s", g->title[0] ? g->title : g->name);
		snprintf(g_sv.sysname, sizeof g_sv.sysname, "%s", s->name);
		snprintf(g_sv.file, sizeof g_sv.file, "%s", g->file);
		g_sv.accent = s->accent;
		snprintf(g_sv.tag, sizeof g_sv.tag, "%s", s->tag);
		saver_show_begin(&g_sv.show, now, !g_sv.video);
		if (g_sv.video) {
			/* Muted, whatever the setting says for the shelf: a screensaver
			 * is never a sound that nobody asked for */
			g_snap_force_vol = 0;
			snap_ask(path, false);
			g_snap_force_vol = -1;
		}
		fprintf(stderr, "saver: %s/%s (%s)\n", game_system_folder(s, g), g->file, g_sv.video ? "video" : "cover");
		return true;
	}
	return false;
}

bool saver_up(void) { return g_sv.on; }

bool saver_memory_slow(void) { return g_sv.on && g_sv.clock; }

bool saver_spent(void) { return g_sv.spent; }

void saver_fresh(void) { g_sv.spent = false; }

void saver_stop(app *a, const char *why)
{
	char took[160];

	(void)a;
	if (!g_sv.on) return;
	g_sv.on = false;
	saver_beat_clear(&g_sv.beat);
	/* The daemon stops that same frame, and the picture is let go */
	snap_off();
	if (g_sv.album) album_saver_end();
	if (g_sv.clock) clock_saver_end();
	g_sv.album = g_sv.clock = false;
	if (g_sv.cover) { SDL_DestroyTexture(g_sv.cover); g_sv.cover = NULL; }
	saver_art_free();
	saver_pool_free();
	fprintf(stderr, "saver: ended, %s (%u s)\n", why, (plat_now_ms() - g_sv.started) / 1000);
	saver_frames_say(&g_sv.frames, g_sv.memory == PLAT_RAM_SLOW ? "slow" : g_sv.memory == PLAT_RAM_FULL ? "at full" : NULL, took,
	                 sizeof took);
	fprintf(stderr, "saver: %s\n", took);
	memset(&g_sv.frames, 0, sizeof g_sv.frames);
	g_sv.memory = PLAT_RAM_ONE;
	redraw_now();
}

static bool saver_begin(app *a, unsigned now)
{
	/* The shelf's own snap gives way, and the first listing is of snaps */
	snap_off();
	g_sv.video = true;
	saver_pool_build(a, true);
	if (g_sv.n == 0) {
		g_sv.video = false;
		saver_pool_build(a, false);
	}
	saver_recent_clear(&g_sv.recent);
	g_sv.started = g_sv.last_draw = now;
	if (g_sv.n == 0 || !saver_next(a, now)) {
		fprintf(stderr, "saver: nothing to show (no snaps, no covers); waits for a button\n");
		saver_pool_free();
		g_sv.spent = true;
		return false;
	}
	fprintf(stderr, "saver: starts, %d %s\n", g_sv.n, g_sv.video ? "games with a video" : "games (no snaps on the card: covers)");
	g_sv.on = true;
	return true;
}

/* One frame, `alpha` of the clip faded up, into the target that is set; the
 * two keys with `keys`. The picture on the ink both
 * themes keep for content (MP4's full view does too), and the game's name and
 * system and the two keys in boxes of pixel art (src/pixelbox.h), the clock's
 * own cells, so they read on any picture. */
static void saver_frame(app *a, float alpha, bool keys)
{
	SDL_Renderer *r = a->r;
	const ds_rgb ink = DS_THEME[DS_DARK].ink;
	const float u = pixelbox_cell();
	/* In cells: from the screen's edge, and round a box's words */
	const int edge = pixelbox_cells(48), pad = pixelbox_cells(26), padv = pixelbox_cells(18);
	const int gap = 12;
	const float in = g_sv.show.tell.at;
	TTF_Font *fc = page_font(PAGE_CHROME);
	SDL_Texture *t = NULL;
	SDL_Rect src = { 0, 0, 0, 0 };
	int w = 0, h = 0;
	Uint8 al = (Uint8)(255 * (alpha < 0 ? 0 : alpha > 1 ? 1 : alpha) + 0.5f);
	/* The two boxes' places first: a cover goes where they are not
	 * (saver_art_place) */
	const char *back = T(S_SAVER_BACK), *play = T(S_GAMES_PLAY);
	const int hint_w = page_hint_width("START", play, false), back_w = ui_text_width(fc, back);
	const int kw = pixelbox_cells((float)(hint_w > back_w ? hint_w : back_w)) + 2 * pad;
	const int kh = saver_top_cells();
	const saver_card_words game = { .name = g_sv.title, .sys = g_sv.sysname, .tag = g_sv.tag, .accent = g_sv.accent };
	const SDL_Rect game_q = saver_card_place(r, &g_sv.card, &game);
	const float kx = floorf((float)ZYPEROS_SCREEN_W / u - (float)(edge + kw)) * u, ky = (float)edge * u;
	const SDL_Rect keys_q = { (int)kx, (int)ky, (int)((float)(kw + 1) * u) + 1, (int)((float)(kh + 1) * u) + 1 };
	const SDL_Rect time_q = saver_time_place();

	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	if (g_sv.video) {
		t = snapv_texture(&w, &h, &src);
		/* A host shot has no daemon: a screenshot it is given, or the test
		 * picture MP4's shots use */
		if (g_shot_saver >= 0) {
			static SDL_Texture *pic;

			if (g_shot_saver_pic && !pic) pic = IMG_LoadTexture(r, g_shot_saver_pic);
			if (pic) {
				t = pic;
				SDL_QueryTexture(pic, NULL, NULL, &w, &h);
			} else {
				if (!mp4v_texture(NULL)) mp4v_test_picture(r, 640, 480);
				t = mp4v_texture(NULL);
				w = 640; h = 480;
			}
			src = (SDL_Rect){ 0, 0, 0, 0 };
		}
		if (t && w > 0 && h > 0) {
			/* The whole screen, in its own shape, never stretched, the
			 * slabs over it */
			saver_rect at = saver_fit((saver_rect){ 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H }, w, h, 8.0f);

			SDL_RenderCopyF(r, t, src.w > 0 ? &src : NULL, &(SDL_FRect){ at.x, at.y, at.w, at.h });
		}
	} else if (g_sv.cover && g_sv.cw > 0 && g_sv.ch > 0) {
		/* A cover is small: not blown up past a third more, on a ground of
		 * its own, as large as it goes clear of both slabs */
		saver_rect at = saver_art_place(ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H,
		                                (saver_rect){ game_q.x, game_q.y, game_q.w, game_q.h },
		                                (saver_rect){ keys_q.x, keys_q.y, keys_q.w, keys_q.h },
		                                (saver_rect){ time_q.x, time_q.y, time_q.w, time_q.h },
		                                gap, g_sv.cw, g_sv.ch, 1.34f);

		SDL_RenderCopyF(r, g_sv.cover, NULL, &(SDL_FRect){ at.x, at.y, at.w, at.h });
	}
	/* Fading up from black, and to it */
	if (al < 255) {
		SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, (Uint8)(255 - al));
		SDL_RenderFillRect(r, NULL);
	}
	/* The game at the foot and the time at the top's left. A shot's is never
	 * the one frame in thirty with Zyper's eyes shut, nor is a frame that
	 * will hold, as a cover's does for a second */
	saver_card_draw(r, &g_sv.card, &game, in, g_shot_saver >= 0 || g_clock_held || SDL_GetTicks() - g_sv.last_draw > 400 ? 1000 : plat_now_ms());
	/* The keys, at the top's right: START plays it, anything else goes back.
	 * They do so while they are away too */
	if (keys && in > 0) {
		const float cx = kx + (float)pad * u, cy = ky + (float)padv * u;
		const SDL_Rect was = saver_top_slide(r, in);

		pixelbox_draw(r, &g_sv.keys_box, kx, ky, kw, kh, 0, 0, 255);
		page_hint_fade(r, "START", play, (int)cx, (int)(cy + DS_HINT_GLYPH / 2.0f), false, false, 255);
		ui_text(r, fc, back, (int)cx, ui_cap_y(fc, (int)lroundf(ky + (float)(kh - padv) * u - DS_LINE_META / 3.0f)), -1, UI_TEXT_DIM);
		saver_slide_end(r, &was);
	}
}

static void saver_draw(app *a, float alpha)
{
	saver_frame(a, alpha, true);
	plat_draw_osd(a->r);
	plat_present();
}

/* --saver [cover]: what one frame of it is of, for a host shot, the first game on the
 * first shelf that has one, a test picture for its video or its cover when
 * the card has none (there is no daemon to play a snap) */
static void saver_shot_load(app *a)
{
	int i, j = 0;

	/* The game the shelf is on, else the first game on the first shelf */
	i = a->sys_cursor;
	if (i >= 0 && i < a->sys.count && !is_mp4(&a->sys.systems[i]) && !is_apps(&a->sys.systems[i]) &&
	    a->view[i].list.count > 0)
		j = a->view[i].cursor;
	else
		for (i = 0; i < a->sys.count; i++)
			if (!is_mp4(&a->sys.systems[i]) && !is_apps(&a->sys.systems[i]) && !a->view[i].owner &&
			    a->view[i].list.count > 0)
				break;
	if (i < a->sys.count) {
		const game_entry *g = sv_game(&a->view[i], j < a->view[i].list.count ? j : 0);

		snprintf(g_sv.title, sizeof g_sv.title, "%s", g->title[0] ? g->title : g->name);
		snprintf(g_sv.sysname, sizeof g_sv.sysname, "%s", a->sys.systems[i].name);
		g_sv.accent = a->sys.systems[i].accent;
		snprintf(g_sv.tag, sizeof g_sv.tag, "%s", a->sys.systems[i].tag);
	}
	g_sv.video = g_shot_saver == 0;
	if (!g_sv.video && !g_sv.cover) {
		/* A file given is loaded as saver_next loads a cover; with none, a
		 * cover of the card's, as the screensaver picks one (saver_pool_build,
		 * saver_next) */
		if (g_shot_saver_pic &&
		    (g_sv.cover = saver_cover_load(a->r, g_shot_saver_pic, &g_sv.cw, &g_sv.ch))) {
			/* loaded as saver_next loads one */
		} else if (!g_shot_saver_pic && (saver_pool_build(a, false), g_sv.n > 0) &&
		           saver_next(a, plat_now_ms())) {
			/* the card's own, its title and system with it */
			saver_pool_free();
		} else {
			saver_pool_free();
			if (!mp4v_texture(NULL)) mp4v_test_picture(a->r, 640, 480);
			g_sv.cover = mp4v_texture(NULL);
			g_sv.cw = 640;
			g_sv.ch = 480;
		}
	}
}

void saver_shot(app *a)
{
	if (g_shot_clock) {
		clock_saver_draw(a, 0);
		return;
	}
	saver_shot_load(a);
	g_sv.show.tell.at = g_shot_saver_tell;
	saver_draw(a, g_shot_saver_alpha);
	g_sv.cover = NULL;
}

/* ---- in the tutorial (src/saver_screen.h) --------------------------------- */

#define DEMO_LOOK_MS 50        /* a still picture of Album's is looked at again */

static struct {
	unsigned     can;          /* 1 << saver_shows each */
	bool         reads;        /* the card read for Album */
	int          of;           /* the one that runs, -1 none */
	SDL_Texture *t;
	bool         drawn;        /* `t` is a picture of `of` */
	bool         fresh;        /* ...drawn in the last step */
	bool         up;           /* it has begun to grow */
	float        alpha;        /* the games' clip's */
} g_demo = { .of = -1 };

/* Album's pictures, the card's own or, on one with none but the launcher's
 * own screens, the tutorial's */
static void demo_album(app *a)
{
	const album_saver_is is = album_saver_begin(a);

	g_demo.reads = is == ALBUM_SAVER_WAIT;
	if (is == ALBUM_SAVER_NONE || (is == ALBUM_SAVER_READY && album_saver_own_screens())) {
		char from[LIB_PATH * 2];

		snprintf(from, sizeof from, "%s/res/tour/album", P_ROOT);
		if (!album_saver_stand_in(a, from)) return;
	}
	if (!g_demo.reads) g_demo.can |= 1u << SAVER_SHOWS_ALBUM;
}

unsigned saver_demo_begin(app *a)
{
	saver_demo_end();
	snap_off();
	snap_lend(true);
	g_sv.video = true;
	saver_pool_build(a, true);
	if (!g_sv.n) {
		g_sv.video = false;
		saver_pool_build(a, false);
	}
	saver_recent_clear(&g_sv.recent);
	g_demo.can = 1u << SAVER_SHOWS_CLOCK | (g_sv.n ? 1u << SAVER_SHOWS_GAMES : 0);
	demo_album(a);
	return g_demo.can;
}

/* `which` in place of the one that ran: what it needed is let go */
static void demo_turn(app *a, int which, unsigned now)
{
	if (g_demo.of == SAVER_SHOWS_GAMES) {
		snap_off();
		if (g_sv.cover) SDL_DestroyTexture(g_sv.cover);
		g_sv.cover = NULL;
	}
	g_demo.of = which;
	g_demo.drawn = g_demo.up = false;
	g_demo.alpha = 0;
	if (which == SAVER_SHOWS_GAMES && !saver_next(a, now)) {
		g_demo.can &= ~(1u << SAVER_SHOWS_GAMES);
		g_demo.of = -1;
	}
}

/* Its next moment: true when a frame is due */
static bool demo_moves(app *a, unsigned now)
{
	bool ready, due;

	if (g_demo.of == SAVER_SHOWS_CLOCK) return clock_saver_step(now);
	if (g_demo.of == SAVER_SHOWS_ALBUM) return album_saver_step(a, now);
	due = g_sv.video && snapv_update(a->r);
	ready = g_sv.video ? snapv_texture(NULL, NULL, NULL) != NULL : g_sv.cover != NULL;
	if (saver_show_step(&g_sv.show, now, ready, &g_demo.alpha)) {
		if (!saver_next(a, now)) g_demo.can &= ~(1u << SAVER_SHOWS_GAMES);
		g_demo.alpha = 0;
	}
	return due || saver_show_moving(&g_sv.show);
}

/* The picture, on a canvas of its own as large as the screen's and at no scale,
 * as every plate and word here is drawn; what was the target is it again */
static void demo_draw(app *a, unsigned now)
{
	SDL_Renderer *r = a->r;
	SDL_Texture *was;
	SDL_Rect view;
	float sx, sy;

	if (!g_demo.t) {
		g_demo.t = SDL_CreateTexture(r, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET,
		                             ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
		if (!g_demo.t) return;
		SDL_SetTextureScaleMode(g_demo.t, SDL_ScaleModeLinear);
	}
	was = SDL_GetRenderTarget(r);
	SDL_RenderGetViewport(r, &view);
	SDL_RenderGetScale(r, &sx, &sy);
	if (SDL_SetRenderTarget(r, g_demo.t) != 0) return;
	if (g_demo.of == SAVER_SHOWS_CLOCK) clock_saver_draw(a, now);
	else if (g_demo.of == SAVER_SHOWS_ALBUM) album_saver_frame(anim_now());
	else saver_frame(a, g_demo.alpha, false);
	SDL_SetRenderTarget(r, was);
	SDL_RenderSetScale(r, sx, sy);
	SDL_RenderSetViewport(r, &view);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	g_demo.drawn = true;
}

unsigned saver_demo_step(app *a, int want, bool up, unsigned now)
{
	/* The chip getting hot ends one here too: nothing runs or can be shown
	 * until that is said, and the home says it after the tutorial */
	const bool hot = g_heat.due;
	bool due;

	g_demo.fresh = false;
	if (g_demo.reads) demo_album(a);
	if (hot) want = -1;
	if (want != g_demo.of) demo_turn(a, want, now);
	if (hot) return 0;
	if (g_demo.of < 0) return g_demo.can;
	/* The clock begins as it is shown, so what Zyper gets up to is seen from
	 * its start; the others get their first picture ready before */
	if (g_demo.of == SAVER_SHOWS_CLOCK && !up) return g_demo.can;
	/* ...and what those say over it is said once it can be read */
	if (up && !g_demo.up) {
		if (g_demo.of == SAVER_SHOWS_ALBUM) album_saver_seen(now, now + DS_MS_DEMO_OPEN);
		else if (g_demo.of == SAVER_SHOWS_GAMES) saver_show_seen(&g_sv.show, now, now + DS_MS_DEMO_OPEN);
	}
	g_demo.up = up;
	due = demo_moves(a, now);
	if (up && (due || !g_demo.drawn)) {
		demo_draw(a, now);
		g_demo.fresh = true;
	}
	return g_demo.can;
}

unsigned saver_demo_next(unsigned now)
{
	if (g_demo.fresh || g_demo.of == SAVER_SHOWS_GAMES) return now;
	return g_demo.of == SAVER_SHOWS_CLOCK ? clock_saver_next(now) : now + DEMO_LOOK_MS;
}

SDL_Texture *saver_demo_picture(void)
{
	return g_demo.t;
}

void saver_demo_end(void)
{
	if (g_demo.can) {
		snap_off();
		snap_lend(false);
		album_saver_end();
		clock_saver_end();
		if (g_sv.cover) SDL_DestroyTexture(g_sv.cover);
		g_sv.cover = NULL;
		saver_art_free();
		saver_pool_free();
	}
	if (g_demo.t) SDL_DestroyTexture(g_demo.t);
	memset(&g_demo, 0, sizeof g_demo);
	g_demo.of = -1;
}

void saver_demo_shot(app *a, int which)
{
	/* A shot is one moment, as the small one's (saver_pick_draw): the host's
	 * time made the clock's a day's or a night's picture */
	if (!g_shot_clock) g_shot_clock = "10:08";
	saver_demo_begin(a);
	g_demo.of = which;
	if (which == SAVER_SHOWS_GAMES) saver_shot_load(a);
	if (which == SAVER_SHOWS_ALBUM) {
		/* The card is read here: a shot has no next frame */
		while (g_demo.reads) {
			SDL_Delay(5);
			demo_album(a);
		}
		album_saver_step(a, anim_now());
	}
	g_demo.alpha = g_shot_saver_alpha;
	g_sv.show.tell.at = g_shot_saver_tell;
	album_saver_pose(g_shot_saver_tell);
	demo_draw(a, plat_now_ms());
	g_sv.cover = NULL;
}

static bool saver_pass_once(app *a, bool due);

/* One pass of the shelf's loop, after the power button and Auto Off have had
 * theirs. True when the screensaver took the pass (the loop goes round
 * again). Its end is kept, whatever the pass did and however long its snap
 * took to open, so the next pass's gap is only what came between
 * (saver_beat_lost). */
bool saver_pass(app *a, bool due)
{
	bool took = saver_pass_once(a, due);

	if (g_sv.on) saver_beat_done(&g_sv.beat, plat_now_ms());
	return took;
}

static bool saver_pass_once(app *a, bool due)
{
	unsigned now = plat_now_ms();
	bool press = false, newpic = false, ready, draw;
	float alpha = 0;
	int b;

	/* A gap: a menu, a game or a message had the screen in between, and
	 * whatever this drew is not on it any more */
	if (g_sv.on && saver_beat_lost(&g_sv.beat, now)) saver_stop(a, "something else had the screen");
	if (!g_sv.on) {
		if (!due) {
			if (g_sv.waits) album_saver_end();
			g_sv.waits = false;
			return false;
		}
		/* Screensaver Shows on Album: its slideshow, once the card is
		 * read; the games' videos where it has no picture */
		/* A handheld whose clock was never set has no time to tell: the games */
		if (g_saver_shows == SAVER_SHOWS_CLOCK && clock_is_set(time(NULL))) {
			snap_off();
			g_sv.on = g_sv.clock = true;
			g_sv.video = false;
			g_sv.started = now;
			g_sv.last_draw = 0;
			fprintf(stderr, "saver: starts, the clock\n");
		} else if (g_saver_shows == SAVER_SHOWS_ALBUM) {
			album_saver_is is = album_saver_begin(a);

			g_sv.waits = is == ALBUM_SAVER_WAIT;
			if (g_sv.waits) return false;
			if (is == ALBUM_SAVER_READY) {
				snap_off();
				g_sv.on = g_sv.album = true;
				g_sv.video = false;
				g_sv.started = now;
				g_sv.last_draw = 0;
			}
		}
		if (!g_sv.on && !saver_begin(a, now)) return false;
	}
	/* Decoding video warms the chip: "Getting hot" (src/heat.h) is due, so
	 * the screensaver goes, and the shelf says it as it does on any pass
	 * (heat_watch takes it). It stays gone until a button. */
	if (g_heat.due) {
		g_sv.spent = true;
		saver_stop(a, "the chip is getting hot");
		return true;
	}
	/* A button: START boots the game on screen, as A on its card would; the
	 * volume and brightness keys do their own work and leave it be; any
	 * other goes back to the shelf as it was, and is spent doing that */
	for (b = 0; b < IN_COUNT; b++)
		if (a->in.pressed[b] && b != IN_VOLUP && b != IN_VOLDN && b != IN_BRIGHTUP &&
		    b != IN_BRIGHTDN)
			press = true;
	if (press) {
		bool boot = !g_sv.album && !g_sv.clock && a->in.pressed[IN_START] && g_sv.at >= 0 && g_sv.at < g_sv.n;
		int shelf = boot ? g_sv.shelf[g_sv.at] : -1, game = boot ? g_sv.game[g_sv.at] : -1;

		if (boot) boot = saver_here(a, &shelf, &game);
		saver_stop(a, boot ? "START" : "a button");
		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
		if (boot) {
			uisound_play(DS_SOUND_ACCEPT);
			g_pick.shelf = shelf;
			g_pick.game = game;
			g_pick.hold_ms = 0;
			pick_launch(a);
		}
		return true;
	}

	/* Its time is over, and no button: something works now, somebody joined
	 * a share, a low battery (src/putdown.h) */
	if (!due) {
		saver_stop(a, "the home is wanted");
		return true;
	}

	if (g_sv.clock) {
		newpic = clock_saver_step(now);
		ready = true;
	} else if (g_sv.album) {
		newpic = album_saver_step(a, now);
		ready = true;
	} else if (g_sv.video) {
		newpic = snapv_update(a->r);
		ready = snapv_texture(NULL, NULL, NULL) != NULL;
	} else {
		ready = g_sv.cover != NULL;
	}
	if (!g_sv.album && !g_sv.clock && saver_show_step(&g_sv.show, now, ready, &alpha)) {
		if (!saver_next(a, now)) {
			g_sv.spent = true;
			saver_stop(a, "nothing more to show");
			return true;
		}
		alpha = 0;
	}
	/* A frame when the daemon put out a new picture, while a fade moves, a
	 * moment after the volume bar, and once a second regardless (the
	 * heartbeat the shelf has): a cover or a held picture is one drawn frame */
	draw = newpic || (!g_sv.album && !g_sv.clock && saver_show_moving(&g_sv.show)) || now - g_sv.last_draw >= 1000 ||
	       plat_osd_until() != UINT32_MAX;
	/* The housekeeping every pass of the shelf's loop does through
	 * tick_theme - a File Transfer behind the shelf, the update's daily look,
	 * the theme's hour - and a theme that turned is a frame */
	g_ctl_shelf_pass = true;
	if (tick_theme(a)) draw = true;
	g_ctl_shelf_pass = false;
	if (draw) {
		/* From here: a clip opened above, and tick_theme's work, are no
		 * part of what a frame takes to make. They show in how far apart
		 * the frames came. */
		const unsigned began = plat_now_ms();
		unsigned drawn;

		if (g_sv.clock) clock_saver_draw(a, now);
		else if (g_sv.album) album_saver_frame(now);
		else saver_frame(a, alpha, true);
		plat_draw_osd(a->r);
		drawn = plat_now_ms();
		plat_present();
		saver_frame_was(&g_sv.frames, began, drawn, plat_now_ms());
		g_sv.memory = plat_ram_held();
		g_sv.last_draw = now;
	} else {
		plat_input_wait(saver_rest(g_sv.clock, g_sv.clock ? clock_saver_next(now) : 0,
		                           mp4c_playing() || g_xs.on || share_polls(), now));
	}
	return true;
}
