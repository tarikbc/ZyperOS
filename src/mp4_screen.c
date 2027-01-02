/* SPDX-License-Identifier: GPL-3.0-only */
#include "mp4_screen.h"
#include "hometoast.h"
#include "mp4home_screen.h"
#include "mp4browse.h"
#include "mp4thumb.h"
#include "ds/layout.h"
#include "ds/pixel.h"
#include "menu.h"
#include "theme.h"
#include "mpage.h"
#include "menukeys_screen.h"   /* mk_locked */

#include "aout_route.h"
#include "app.h"
#include "hareart.h"
#include "home.h"
#include "i18n.h"
#include "covercolor.h"
#include "mp4art.h"
#include "musicdl.h"
#include "mp4c.h"
#include "mp4idx.h"
#include "net.h"
#include "nowplaying_screen.h"
#include "panel.h"
#include "taskhold.h"
#include "usbdrive_screen.h"
#include "texload.h"
#include "ui.h"
#include "sheetdoor.h"   /* page_select: what SELECT opens */
#include "uisound.h"
#include "usblink.h"
#include "zyperdraw.h"
#include "levels.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"   /* desk_note_cover_looks: tools/desk's `state` */
#endif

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

/* ---- MP4: covers --------------------------------------------------------- */

bool file_nonempty(const char *p)
{
	struct stat st;

	return stat(p, &st) == 0 && st.st_size > 0;
}

/* Album `al`'s cover, when there is one on the card: true, with where in
 * `out`.
 *
 * The first time an album is asked about, a cover already on the card - from
 * an earlier visit - is found by looking. Otherwise the daemon is asked for the
 * one the music carries, and this answers false until cover_answers hears
 * back, a few milliseconds later. */
/* WHAT A LOOK ON THE CARD FOUND, KEPT. The shelf asks for a card's cover each
 * frame until the card has its picture (mp4_card_want), and a held direction
 * brings cards on faster than their pictures come. An album whose cover is a
 * picture in its own folder had that folder listed at each of those calls,
 * and Singles had one or two files asked after: card reads once a frame, for
 * each card that waits, on the thread that draws.
 *
 * So the answer of the first look is kept for each album: the picture's
 * path, or "" for none. It is forgotten with the library (a card read
 * again), and for one album when its cover may have changed: a cover that
 * landed (Album Art, the daemon's answer) and the transfer screen's
 * cover_recheck, under which files come and go. */
static struct { unsigned gen; int n; char **path; unsigned char *fit; } g_found;
enum { FIT_UNKNOWN, FIT_YES, FIT_NO };
static unsigned g_looks;

/* A look on the card for a cover, counted for tools/desk's `state` */
static void looked(void)
{
	g_looks++;
#ifdef ZYPEROS_DESK
	desk_note_cover_looks(g_looks);
#endif
}

static char **found_slot(int al)
{
	int i;

	if (g_found.gen != g_mp4_gen || g_found.n != g_mp4.nalbums) {
		for (i = 0; i < g_found.n; i++) free(g_found.path[i]);
		free(g_found.path);
		free(g_found.fit);
		g_found.path = calloc((size_t)(g_mp4.nalbums > 0 ? g_mp4.nalbums : 1), sizeof *g_found.path);
		g_found.fit = calloc((size_t)(g_mp4.nalbums > 0 ? g_mp4.nalbums : 1), sizeof *g_found.fit);
		if (!g_found.path || !g_found.fit) {
			free(g_found.path);
			free(g_found.fit);
			g_found.path = NULL;
			g_found.fit = NULL;
		}
		g_found.n = g_found.path ? g_mp4.nalbums : 0;
		g_found.gen = g_mp4_gen;
	}
	return al >= 0 && al < g_found.n ? &g_found.path[al] : NULL;
}

static void found_forget(int al)
{
	char **f = found_slot(al);

	if (f) {
		free(*f);
		*f = NULL;
		g_found.fit[al] = FIT_UNKNOWN;     /* another picture may be there: judged again */
	}
}

static void found_keep(int al, const char *path)
{
	char **f = found_slot(al);

	if (f) { free(*f); *f = strdup(path); }
}

static bool cover_where(int al, char *out, size_t n);

/* Album `al`'s cover, when there is one on the card to show: true, with where
 * in `out`. Every picture of an album comes through here (the shelf's card,
 * the lists' thumbnails, Now Playing), so this is where one too large to
 * decode is turned away (mp4art_image_fits): judged once for each album, by
 * its header, and from then on the album has no picture of its own, which is
 * the cover ZyperOS draws (COV_NONE), never an empty place. */
bool cover_file(int al, char *out, size_t n)
{
	if (!cover_where(al, out, n)) return false;
	if (!found_slot(al)) return mp4art_image_fits(out);
	if (g_found.fit[al] == FIT_UNKNOWN) {
		const int fit = mp4art_image_fit(out);

		looked();
		/* A file the card would not give this time is not judged: it is no
		 * picture for now, and it is looked at again, where "too large"
		 * kept it away until the library was read again */
		if (fit < 0) return false;
		g_found.fit[al] = fit ? FIT_YES : FIT_NO;
		if (g_found.fit[al] == FIT_NO) {
			fprintf(stderr, "mp4: a cover too large to show, or of a kind whose size is not read: %s\n", out);
			g_cov[al].st = COV_NONE;
			if (g_mp4.albums[al].singles) found_keep(al, "");
		}
	}
	return g_found.fit[al] == FIT_YES;
}

/* Where album `al`'s picture is, whatever it holds */
static bool cover_where(int al, char *out, size_t n)
{
	char base[LIB_PATH * 2], **found;
	cover_state *c;
	unsigned now = plat_now_ms();

	if (!g_cov || al < 0 || al >= g_mp4.nalbums) return false;
	c = &g_cov[al];
	ml_cover_base(g_mp4_root, &g_mp4, al, base, sizeof base);
	if (!base[0]) return false;
	found = found_slot(al);
	/* Singles' is its own, the one put there for it or one put in its place,
	 * never a song's, which Now Playing alone shows (song_cover): its songs have nothing to do with one another, and the
	 * first one's picture became the album's (2026-10-05). So it is looked
	 * for on the card, once (g_found), and MP4 is never asked. */
	if (g_mp4.albums[al].singles) {
		bool there;

		if (found && *found) {
			if (!(*found)[0]) return false;
			return snprintf(out, n, "%s", *found) < (int)n;
		}
		looked();
		snprintf(out, n, "%s.jpg", base);
		there = file_nonempty(out);
		if (!there) {
			snprintf(out, n, "%s.png", base);
			there = file_nonempty(out);
		}
		found_keep(al, there ? out : "");
		return there;
	}
	if (c->st == COV_JPG || c->st == COV_PNG) {
		snprintf(out, n, "%s.%s", base, c->st == COV_JPG ? "jpg" : "png");
		return true;
	}
	if (c->st == COV_FOLDER) {
		if (found && *found && (*found)[0]) return snprintf(out, n, "%s", *found) < (int)n;
		looked();
		/* Gone from its folder since it was found: looked for anew, as
		 * cover_recheck has it */
		if (!ml_folder_image(g_mp4_root, &g_mp4, al, out, n)) { c->st = COV_UNKNOWN; return false; }
		found_keep(al, out);
		return true;
	}
	if (c->st == COV_NONE) return false;
	if (c->st == COV_ASKED && now - c->asked_ms < 5000) return false;

	looked();
	/* A picture beside a video wins even when the daemon already cached
	 * a frame from an earlier visit. Cache the answer per library. */
	if (g_mp4.albums[al].kind == ML_VIDEOS &&
	    ml_folder_image(g_mp4_root, &g_mp4, al, out, n)) {
		c->st = COV_FOLDER;
		found_keep(al, out);
		return true;
	}
	snprintf(out, n, "%s.jpg", base);
	if (file_nonempty(out)) { c->st = COV_JPG; return true; }
	snprintf(out, n, "%s.png", base);
	if (file_nonempty(out)) { c->st = COV_PNG; return true; }
	if (mp4c_cover_ask(g_mp4.tracks[g_mp4.albums[al].first].path, base)) {
		c->st = COV_ASKED;
		c->asked_ms = now;
	}
	return false;
}

/* Each video's own picture, as far as it is known, by its number in the
 * library, made again with it (g_mp4_gen) */
static cover_state *g_vcov;
static unsigned g_vcov_gen;

bool video_picture(int track, char *out, size_t n)
{
	char base[LIB_PATH * 2];
	cover_state *c;
	unsigned now = plat_now_ms();

	if (track < 0 || track >= g_mp4.ntracks) return false;
	if (!g_vcov || g_vcov_gen != g_mp4_gen) {
		free(g_vcov);
		g_vcov = calloc((size_t)g_mp4.ntracks, sizeof *g_vcov);
		g_vcov_gen = g_mp4_gen;
		if (!g_vcov) return false;
	}
	c = &g_vcov[track];
	ml_video_base(g_mp4_root, &g_mp4, track, base, sizeof base);
	if (c->st == COV_FOLDER) return ml_video_image(g_mp4_root, &g_mp4, track, out, n);
	if (c->st == COV_NONE || (c->st == COV_ASKED && now - c->asked_ms < 5000)) return false;
	if (ml_video_image(g_mp4_root, &g_mp4, track, out, n)) { c->st = COV_FOLDER; return true; }
	snprintf(out, n, "%s.jpg", base);
	if (file_nonempty(out)) { c->st = COV_JPG; return true; }
	snprintf(out, n, "%s.png", base);
	if (file_nonempty(out)) { c->st = COV_PNG; return true; }
	if (mp4c_cover_ask(g_mp4.tracks[track].path, base)) {
		c->st = COV_ASKED;
		c->asked_ms = now;
	}
	return false;
}

/* What is known about album `al`'s cover, forgotten when the file it names is
 * no longer on the card, so cover_file looks again and asks MP4 for the one
 * the music carries. The transfer screen's: files there come and go under the
 * launcher, and a cover moved off the card stayed "a JPG" until a restart, so
 * its embedded picture was never copied out again (2026-10-05). */
/* Album `al` has no picture of its own, on the card or in its music: its
 * cover is the one ZyperOS draws (ui_make_cover). False while that is not
 * known yet. */
bool cover_none(int al)
{
	return g_cov && al >= 0 && al < g_mp4.nalbums && g_cov[al].st == COV_NONE;
}

void cover_recheck(int al)
{
	char base[LIB_PATH * 2], p[LIB_PATH * 2 + 8];
	cover_state *c;

	if (!g_cov || al < 0 || al >= g_mp4.nalbums) return;
	c = &g_cov[al];
	/* A cover turned away for its size may have been put right meanwhile */
	if (found_slot(al) && g_found.fit[al] == FIT_NO && c->st == COV_NONE) c->st = COV_UNKNOWN;
	/* What was found on the card for it is looked for again from here */
	found_forget(al);
	if (c->st == COV_JPG || c->st == COV_PNG) {
		ml_cover_base(g_mp4_root, &g_mp4, al, base, sizeof base);
		snprintf(p, sizeof p, "%s.%s", base, c->st == COV_JPG ? "jpg" : "png");
		if (!file_nonempty(p)) c->st = COV_UNKNOWN;
	} else if (c->st == COV_FOLDER &&
	           !ml_folder_image(g_mp4_root, &g_mp4, al, p, sizeof p)) {
		c->st = COV_UNKNOWN;
	}
}

/* The song of Singles that Now Playing asked its own picture for: the base it
 * is kept at, whether the answer is awaited, and that its file carries none */
static struct {
	char     base[LIB_PATH * 2];
	bool     asked, none;
	unsigned asked_ms;
} g_song;

/* The picture song `track` carries, on the card from an earlier play or asked
 * of the daemon, as cover_file does for an album: 1 with where in `out`, 0
 * while it is asked, -1 when the file carries none. */
static int song_cover(const char *track, char *out, size_t n)
{
	char base[LIB_PATH * 2];
	unsigned now = plat_now_ms();

	ml_file_cover_base(g_mp4_root, track, base, sizeof base);
	if (strcmp(g_song.base, base)) {
		memset(&g_song, 0, sizeof g_song);
		snprintf(g_song.base, sizeof g_song.base, "%s", base);
	}
	snprintf(out, n, "%s.jpg", base);
	if (file_nonempty(out)) return 1;
	snprintf(out, n, "%s.png", base);
	if (file_nonempty(out)) return 1;
	if (g_song.none) return -1;
	if (g_song.asked && now - g_song.asked_ms < 5000) return 0;
	if (mp4c_cover_ask(track, base)) {
		g_song.asked = true;
		g_song.asked_ms = now;
	}
	return 0;
}

/* What the daemon said about the covers it was asked for. Matched by path, not
 * by album number, so an answer that lands after a rescan finds the album it
 * was about or none at all. True when anything landed, so a shelf that only
 * draws when something changes knows it has. */
bool cover_answers(void)
{
	char base[LIB_PATH * 2], file[LIB_PATH * 2 + 8], b[LIB_PATH * 2];
	bool landed = false;
	size_t fl;
	int i;

	while (mp4c_cover_take(base, sizeof base, file, sizeof file)) {
		landed = true;
		fl = strlen(file);
		if (g_song.asked && !strcmp(g_song.base, base)) {
			g_song.asked = false;
			g_song.none = fl == 0;
			continue;
		}
		for (i = 0; g_cov && i < g_mp4.nalbums; i++) {
			char pic[LIB_PATH * 2 + 8];

			ml_cover_base(g_mp4_root, &g_mp4, i, b, sizeof b);
			if (strcmp(b, base)) continue;
			/* Nothing in the files: a picture in the album's folder, which
			 * is where a book's cover usually is, before the card. */
			g_cov[i].st = fl > 0 ? (fl > 4 && !strcmp(file + fl - 4, ".png") ? COV_PNG : COV_JPG)
			            : ml_folder_image(g_mp4_root, &g_mp4, i, pic, sizeof pic)
			            ? COV_FOLDER : COV_NONE;
			/* The picture found here is the one cover_file gives: no second look */
			if (g_cov[i].st == COV_FOLDER) found_keep(i, pic);
			else found_forget(i);
			break;
		}
		for (i = 0; g_vcov && g_vcov_gen == g_mp4_gen && i < g_mp4.ntracks; i++) {
			if (g_vcov[i].st != COV_ASKED) continue;
			ml_video_base(g_mp4_root, &g_mp4, i, b, sizeof b);
			if (!strcmp(b, base)) g_vcov[i].st = fl > 0 ? COV_UNKNOWN : COV_NONE;
		}
	}
	return landed;
}

/* A cover's shape, wherever it is drawn: square, and square-cornered - Eric's
 * call, 2026-09-18; a sleeve is a square. An ARGB8888 surface, replaced when
 * it had to be cropped.
 *
 * Square by taking the middle of it. Covers are square nearly always, and the
 * ones that are not are a scan with a few pixels of scanner either side - the
 * first card has one, 245 by 225 - which cropping loses and stretching would
 * put into the picture. */
void cover_shape(SDL_Surface **ps)
{
	SDL_Surface *s = *ps, *sq;
	int side = s->w < s->h ? s->w : s->h;

	if (s->w != s->h &&
	    (sq = SDL_CreateRGBSurfaceWithFormat(0, side, side, 32,
	                                         SDL_PIXELFORMAT_ARGB8888))) {
		SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_NONE);
		SDL_BlitSurface(s, &(SDL_Rect){ (s->w - side) / 2, (s->h - side) / 2,
		                                side, side }, sq, NULL);
		SDL_FreeSurface(s);
		*ps = sq;
	}
}

/* A cover as Now Playing draws it, and its main color into `rgb` (the
 * Player Looks', src/covercolor.h). NULL when the file will not decode. */
static SDL_Texture *load_cover(SDL_Renderer *r, const char *path, unsigned *rgb)
{
	SDL_Surface *raw = mp4art_image_fits(path) ? IMG_Load(path) : NULL, *s;
	SDL_Texture *t;

	if (!raw) return NULL;
	s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(raw);
	if (!s) return NULL;
	cover_shape(&s);
	if (rgb && SDL_LockSurface(s) == 0) {
		*rgb = cover_main_rgb(s->pixels, s->w, s->h, s->pitch);
		SDL_UnlockSurface(s);
	}
	t = SDL_CreateTextureFromSurface(r, s);
	SDL_FreeSurface(s);
	if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	return t;
}

void np_forget(void)
{
	if (g_np.tex) SDL_DestroyTexture(g_np.tex);
	g_np.tex = NULL;
	g_np.album = -1;
	g_np.song[0] = '\0';
	g_np.done = false;
	g_np.rgb = CFG_NO_COLOR;
}

/* Bring the Now Playing cover up to date with album `al`, which may be -1 for
 * nothing, and the song playing from it (NULL: the album's cover alone). A
 * song of Singles shows the picture its own file carries, since its songs
 * share no record, and Singles' cover when it carries none. Called every
 * frame; it costs a comparison once the cover is in. */
void np_cover(app *a, int al, const char *track)
{
	char path[LIB_PATH * 2 + 8];
	const char *song = al >= 0 && track && g_mp4.albums[al].singles ? track : "";
	int w, h;

	if (al != g_np.album || strcmp(song, g_np.song)) {
		np_forget();
		g_np.album = al;
		snprintf(g_np.song, sizeof g_np.song, "%s", song);
	}
	if (g_np.done || al < 0) return;
	if (song[0]) {
		int got = song_cover(song, path, sizeof path);

		if (!got) return;
		if (got > 0) {
			g_np.tex = load_cover(a->r, path, &g_np.rgb);
			g_np.done = g_np.tex != NULL;
			if (g_np.done) return;
		}
		/* None, or not a picture: Singles' cover */
	}
	if (cover_file(al, path, sizeof path)) {
		unsigned t0 = plat_now_ms();

		g_np.tex = load_cover(a->r, path, &g_np.rgb);
		fprintf(stderr, "mp4: cover for %s in %u ms\n", g_mp4.albums[al].name,
		        plat_now_ms() - t0);
		/* There, and not a picture: the card, as for an album with none. */
		if (!g_np.tex) g_cov[al].st = COV_NONE;
	}
	if (!g_np.tex && g_cov[al].st == COV_NONE) {
		g_np.tex = ui_make_cover(a->r, g_mp4.albums[al].name, ZYPEROS_ACCENT,
		                         &w, &h);
	}
	g_np.done = g_np.tex != NULL;
}

/* Card `i` on MP4's shelf - game_get_tex's half for MP4. Its album's cover
 * when the card holds one, decoded on the worker like any box art; the
 * generated card when the music carries none, drawn on the worker too;
 * nothing yet while the daemon is being asked, which cover_answers settles a
 * few milliseconds later. Asked for while the slot is empty or holds the card
 * of the theme that was, which it shows until its replacement lands, as a
 * game's slot does. */
/* An album's card where it has no cover, or one that will not decode: a
 * game's card (src/cardart.h), square - its ground, MP4's art faint in its
 * corner, and its name as every game's is - so a shelf of albums with no
 * art reads as a games shelf of them does (DESIGN.md 11.67) */
void mp4_album_card_order(app *a, int s, int i, unsigned rgb, ui_card_order *card)
{
	const char *tag = a->sys.systems[s].tag, *key = home_art_key(tag);
	char art[UI_CARD_PATH] = "";

	ui_card_order_set(card, a->view[s].list.items[i].title, rgb, true);
	if (key && key[0]) snprintf(art, sizeof art, "%s/system-icons/%s-still.png", P_ROOT, key);
	ui_card_order_game(card, tag, art, NULL);
}

void mp4_card_want(app *a, int s, int i)
{
	sysview *v = &a->view[s];
	char path[LIB_PATH * 2 + 8];
	ui_card_order card;
	int al;

	if (!v->album || i < 0 || i >= v->list.count) return;
	al = v->album[i];
	if (al < 0 || al >= g_mp4.nalbums) return;
	if (cover_file(al, path, sizeof path)) {
		/* A cover that will not decode is the card in the shelf's color,
		 * as shelf_put has always made it */
		mp4_album_card_order(a, s, i, a->sys.systems[shelf_owner(a, s, i)].accent, &card);
		if (texload_want_or_draw(s, i, path, NULL, &card)) return;
		/* No worker - a shot - so here, as game_get_tex does without one. */
		if (v->tex[i]) SDL_DestroyTexture(v->tex[i]);
		v->tex[i] = load_cover(a->r, path, NULL);
		if (v->tex[i]) {
			SDL_QueryTexture(v->tex[i], NULL, NULL, &v->tw[i], &v->th[i]);
			v->cb[i] = 1.0f;
			return;
		}
		g_cov[al].st = COV_NONE;             /* there, and not a picture */
	}
	if (g_cov && g_cov[al].st == COV_NONE) {
		SDL_Surface *ground;

		mp4_album_card_order(a, s, i, ZYPEROS_ACCENT, &card);
		if (texload_want_or_draw(s, i, NULL, NULL, &card)) return;
		/* No worker (a shot): made here, its ground noted for the Grid to
		 * set the name on at the cell's size, as game_get_tex does */
		if (v->tex[i]) SDL_DestroyTexture(v->tex[i]);
		v->tex[i] = ui_make_card_for(a->r, &card, &v->tw[i], &v->th[i], &ground);
		grid_note(a, s, i, ground, true);
		if (ground) SDL_FreeSurface(ground);
		v->cb[i] = 1.0f;
	}
}

/* ---- MP4: the play mode --------------------------------------------------- */

/* A shuffle action and the player change the same persisted mode. */
void mp4_set_mode(muq_mode mode)
{
	if ((unsigned)mode >= MUQ_MODES) return;
	mp4c_set_mode(mode);
	db_set_str(db_dev(), "mp4.mode", MP4_MODES[mode].key);
}

void mp4_turn_mode(int d)
{
	mp4_set_mode((muq_mode)(((int)mp4c_mode() + (d < 0 ? MUQ_MODES - 1 : 1)) % MUQ_MODES));
}

void mp4_cycle_mode(void)
{
	mp4_turn_mode(1);
}

/* ---- MP4: what it is open over ------------------------------------------ */

/* NULL is the shelf. The in-game menu hands over its style for as long as MP4
 * is up, because a game is paused underneath: the list is drawn over that
 * game's frame rather than a shelf it is not on, and power stops the game
 * rather than the device - which is what that menu's power rule does, and why
 * it has one. MP4 is modal and never opens itself, so one of each is enough. */
bool              g_mp4_paged;   /* see mp4_screen.h */
const menu_style *g_mp4_over;
void             *g_mp4_over_ctx;
bool              g_mp4_gone;    /* that rule ended what was underneath */

/* With a paused game underneath, leave MP4 and let its owner stop the
 * game before the display handover. On the shelf we own the handover. */
bool mp4_display_changed(app *a)
{
	if (!plat_display_changed()) return false;
	if (mp4_up() || (g_mp4_over && g_mp4_over->backdrop)) g_mp4_gone = true;
	else display_handoff(a);
	return true;
}

/* The power button or Auto Off, inside MP4. It closes MP4 either way; what
 * else it does is up to whatever MP4 is open over. */
void mp4_power(app *a)
{
	const menu_style *over = g_mp4_over;
	void *ctx = g_mp4_over_ctx;

	/* A page of the menu's over a port has no rule of its own: the menu's */
	if (!over || !over->on_power) over = panel_over(&ctx);
	if (over && over->on_power) {
		if (over->on_power(a, ctx) == MENU_DONE)
			g_mp4_gone = true;
		return;
	}
	power_off(a);
}

/* SELECT, from anywhere but a running game - the shelf, every menu, and the
 * in-game menu, where the game waits paused underneath: MP4, and straight to
 * Now Playing when something is playing or paused. Only the Home card
 * opens the empty library.
 *
 * `over` is the menu it opened over, or NULL for the shelf and the screens
 * that draw it. True when that menu's power rule ended it too. */
static void mp4_front(app *a, bool now);

static bool open_front(app *a, const menu_style *over, void *ctx, bool shortcut)
{
	/* From a panel of MP4's own (its menu, a song's details): MP4 is up
	 * already, and is not opened inside itself */
	if (mp4_up()) return false;
	snap_off();

	/* SELECT with nothing on the card to play: a press nothing can act on. */
	if (shortcut && g_mp4.ntracks == 0) { uisound_play(DS_SOUND_DENY); return false; }
	uisound_play(DS_SOUND_ACCEPT);
	g_mp4_over = over;
	g_mp4_over_ctx = ctx;
	g_mp4_gone = false;
	mp4_front(a, shortcut && mpage_loaded());
	g_mp4_over = NULL;
	g_mp4_over_ctx = NULL;
	/* Nothing MP4 did closes the menu it may have been opened over. */
	g_menu_closing = false;
	return g_mp4_gone;
}

bool mp4_open(app *a, const menu_style *over, void *ctx)
{
	return open_front(a, over, ctx, true);
}

void mp4_browse(app *a)
{
	open_front(a, NULL, NULL, false);
}

/* The covered pages' work (select_page), the last one first: MP4 opened over
 * a page can have a page of its own covered too */
typedef struct under {
	void (*step)(app *a);
	const struct under *below;
} under;
static const under *g_under;
static int g_covered;

select_end page_select(app *a, const select_page *p)
{
	static const select_page NONE;
	under mine = { NULL, g_under };
	select_end end;

	if (!p) p = &NONE;
	/* A computer plugged in under a page is told of over it, and the page
	 * stays. The shelf's loop has it with USB's questions; over a game
	 * nothing is said */
	if (!p->shelf && !p->over && !g_in_game_menu && !g_port_menu && sheet_place() == SHEET_HOME)
		usb_computer_say(a, !p->stay);
	if (!select_now(a, p->shelf || p->stay, p->over)) return SELECT_NOT;
	if (p->stay) { uisound_play(DS_SOUND_DENY); return SELECT_NOT; }
	ram_idle_set(false);             /* a still page's slow clock is its own */
	/* Its pictures are nobody's to see meanwhile, as under MP4's menu */
	if (mp4_up()) mp4c_video_show(false);
	mine.step = p->step;
	g_under = &mine;
	g_covered++;
	end = select_open(a, p->over, p->ctx);
	g_covered--;
	g_under = mine.below;
	/* As MENU closes them: each page and menu up to the game's own loop */
	if (end == SELECT_RESUME) g_menu_closing = true;
	return end;
}

int page_depth(void) { return g_covered; }

bool page_covered(void) { return g_covered > 0 || mk_locked(); }

void page_under_tick(app *a)
{
	const under *u;

	for (u = g_under; u; u = u->below)
		if (u->step) u->step(a);
}

/* MP4 opening by itself at a start, on what it resumed (src/mp4resume.h):
 * straight to Now Playing, paused, as SELECT opens it on something paused,
 * but with no sound of its own - nothing was pressed */
void mp4_resume_open(app *a)
{
	snap_off();
	if (g_mp4.ntracks == 0) return;
	g_mp4_over = NULL;
	g_mp4_over_ctx = NULL;
	g_mp4_gone = false;
	mp4_front(a, true);
	g_menu_closing = false;
}

/* ---- Audiobooks --------------------------------------------------------- */

/* A list of books owns an ordered array of album indices. A book's files
 * use the scan order, the same order as its player queue. The page runner
 * drops either list on a library rescan. */
typedef struct {
	int *books;
	int al, count;
} book_page;

static int book_current(int al)
{
	if (!mpage_loaded() || !mp4c_is_book()) return -1;
	const ml_album *b = &g_mp4.albums[al];
	const int i = mp4c_now()->index;
	return i >= 0 && i < b->n && !strcmp(mp4c_path(), g_mp4.tracks[b->first + i].path) ? i : -1;
}

/* A negative file means resume the book. Choosing another file explicitly
 * starts it at zero. Opening the current file never replaces its queue. */
static mp4_exit book_play(app *a, int al, int file)
{
	const ml_album *b = &g_mp4.albums[al];
	const int current = book_current(al);
	if (current < 0 || (file >= 0 && current != file)) {
		double at = 0;
		if (file < 0) file = book_place(al, &at);
		const char **paths = calloc((size_t)b->n, sizeof *paths);
		if (!paths) { uisound_play(DS_SOUND_DENY); return MP4_BACK; }
		for (int i = 0; i < b->n; i++) paths[i] = g_mp4.tracks[b->first + i].path;
		mp4_play(paths, b->n, file, at, true, book_speed(al), g_mp4.artists[mp4_artist_of(al)].name, b->name);
		free(paths);
	}
	return mp4_now_screen(a);
}

static int book_count(mpage *p) { return ((book_page *)p->ctx)->count; }

static const char *book_name(void *ctx, int i)
{
	const book_page *c = ctx;
	if (c->books) return g_mp4.albums[c->books[i]].name;
	return g_mp4.tracks[g_mp4.albums[c->al].first + i].name;
}

static const char *book_author(void *ctx, int i)
{
	const book_page *c = ctx;
	return g_mp4.artists[mp4_artist_of(c->books[i])].name;
}

static const char *book_status(void *ctx, int i)
{
	const book_page *c = ctx;
	const int al = c->books ? c->books[i] : c->al;
	const int current = book_current(al);
	if (current >= 0 && (c->books || i == current))
		return T(mp4c_now()->state == MU_PAUSED ? S_MP4_ROW_PAUSED : S_MP4_ROW_PLAYING);
	return c->books && g_book_done && g_book_done[al] ? T(S_BOOKS_FINISHED) : "";
}

static void book_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	(void)sf;
	p->col = (SDL_Rect){ b->list.x, b->list.y, b->list.w - DS_ROWS_PLATE_OUT, 0 };
	p->rows = b->rows;
}

static void book_side(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait)
{
	(void)sf;
	const book_page *c = p->ctx;
	const int al = c->books ? c->books[p->cursor] : c->al;
	const ml_album *book = &g_mp4.albums[al];
	const char *author = g_mp4.artists[mp4_artist_of(al)].name;
	const unsigned phase = mq_phase(MQ_HEAD, al, p->cursor);
	SDL_Rect cover = b->media;
	cover.h -= 142;
	SDL_Texture *tex = mp4thumb_whole(a, al, MPAGE_COVER_PX);
	if (tex) mb_image_in(a->r, tex, cover, DS_RADIUS_CARD, false);
	else {
		ui_round_rect(a->r, &cover, DS_RADIUS_CARD, ui_col(theme()->raised, 255));
		mb_glyph(a->r, DS_PIXEL_MP4_CHAPTERS, cover.x + cover.w / 2, cover.y + cover.h / 2, 120);
	}
	const int y = cover.y + cover.h;
	mb_text_line(a->r, page_font(PAGE_GAME_TITLE), book->name, cover.x, y + 35, cover.w, UI_TEXT, phase, wait);
	if (*author && strcmp(author, book->name))
		mb_text_line(a->r, page_font(PAGE_META), author, cover.x, y + 79, cover.w, UI_TEXT_SOFT, phase, wait);
	if (book_current(al) >= 0) {
		char at[24], len[24], time[64], detail[180];
		const mu_now *mn = mp4c_now();
		mmss(at, sizeof at, mn->at);
		mmss(len, sizeof len, mn->len);
		snprintf(time, sizeof time, "%s / %s", at, len);
		if (mn->state == MU_PAUSED) snprintf(detail, sizeof detail, T(S_MP4_PAUSED_NOTE), time);
		else if (mp4c_chapters() > 1 && mp4c_chapter_now() >= 0)
			chapter_label(mp4c_chapter_now(), detail, sizeof detail);
		else SDL_strlcpy(detail, time, sizeof detail);
		mb_text_line(a->r, page_font(PAGE_CHROME), detail, cover.x, y + 119, cover.w, UI_TEXT_SOFT, phase, wait);
	}
}

static bool book_navigate(app *a, mpage *p)
{
	const book_page *c = p->ctx;
	if (in_repeat(&a->in, IN_UP)) p->cursor = list_step_heard(a, IN_UP, p->n, p->cursor);
	if (in_repeat(&a->in, IN_DOWN)) p->cursor = list_step_heard(a, IN_DOWN, p->n, p->cursor);
	if (book_current(c->al) < 0) return false;
	const in_button keys[] = { IN_LEFT, IN_RIGHT, IN_L1, IN_R1 };
	for (int i = 0; i < 4; i++) {
		const in_button key = keys[i];
		if (!in_repeat(&a->in, key)) continue;
		moved_sound(a, key);
		if (key == IN_L1) mp4c_prev();
		else if (key == IN_R1) mp4c_next();
		else mp4c_seek_by((key == IN_LEFT ? -1 : 1) * seek_step(&a->in, key));
		return true;
	}
	return false;
}

static int book_hints(mpage *p, key_hint *h)
{
	const book_page *c = p->ctx;
	int n = 0;
	h[n++] = (key_hint){ "A", T(S_MP4_HINT_PLAY) };
	if (c->books || lock_allowed()) h[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	if (!c->books && book_current(c->al) >= 0) {
		h[n++] = (key_hint){ "L1/R1", T(mp4c_chapters() > 1 ? S_MP4_HINT_CHAPTER : S_MP4_HINT_FILE) };
		h[n++] = (key_hint){ KEYHINT_LEFT_RIGHT, T(S_MP4_HINT_SEEK) };
	}
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	return n;
}

static bool book_accept(app *a, mpage *p, mp4_exit *how)
{
	const book_page *c = p->ctx;
	const int al = c->books ? c->books[p->cursor] : c->al;
	if (mpage_after(a, book_play(a, al, c->books ? -1 : p->cursor), how)) return true;
	if (p->gen != g_mp4_gen) { *how = MP4_REBUILT; return true; }
	if (c->books) return mpage_after(a, mp4_home_book(a, al, true), how);
	const int current = book_current(al);
	if (current >= 0) p->cursor = current;
	return false;
}

static bool book_details(app *a, mpage *p, mp4_exit *how)
{
	const book_page *c = p->ctx;
	if (c->books) return mpage_after(a, mp4_home_book(a, c->books[p->cursor], true), how);
	if (mp4_keys(a)) mp4_locked(a);
	if (!a->running || g_mp4_gone) { *how = MP4_CLOSE; return true; }
	return false;
}

static mp4_exit book_rows(app *a, book_page *c, int cursor)
{
	mpage p = {
		.ctx = c, .count = book_count, .name_of = book_name, .end_of = book_status,
		.layout = book_layout, .side = book_side, .row_h = GL_ROW_H,
		.hints = book_hints, .accept = book_accept, .x_key = book_details, .cursor = cursor,
		.navigate = c->books ? NULL : book_navigate, .letter_of = c->books ? book_author : NULL,
	};
	if (c->books) snprintf(p.heading, sizeof p.heading, "MP4 / %s", T(S_SYSMENU_MP4_AUDIOBOOKS));
	else snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_AUDIOBOOKS), g_mp4.albums[c->al].name);
	return mpage_run(a, &p);
}

mp4_exit mp4_home_book(app *a, int al, bool chapters)
{
	if (!g_mp4.nartists || al < 0 || al >= g_mp4.nalbums || !g_mp4.albums[al].book || !g_mp4.albums[al].n)
		return MP4_BACK;
	if (!chapters) return book_play(a, al, -1);
	book_page c = { .al = al, .count = g_mp4.albums[al].n };
	int file = book_current(al);
	double at;
	if (file < 0) file = book_place(al, &at);
	return book_rows(a, &c, file);
}

mp4_exit mp4_books(app *a)
{
	const int n = ml_count_kind(&g_mp4, ML_BOOKS);
	if (!n || !g_mp4.nartists) return MP4_BACK;
	book_page c = { .books = calloc((size_t)n, sizeof *c.books) };
	if (!c.books) { uisound_play(DS_SOUND_DENY); return MP4_BACK; }
	const int total = ml_shelf_order_kind(&g_mp4, ML_BY_ARTIST, ML_BOOKS, c.books);
	int cursor = 0;
	for (int i = 0; i < total; i++) {
		const int al = c.books[i];
		if (!g_mp4.albums[al].n) continue;
		if (book_current(al) >= 0) cursor = c.count;
		c.books[c.count++] = al;
	}
	const mp4_exit how = c.count ? book_rows(a, &c, cursor) : MP4_BACK;
	free(c.books);
	return how;
}

/* The outer MP4 entry owns the session, including its nested pages. */
static int g_mp4_up;

bool mp4_up(void) { return g_mp4_up > 0; }

/* The card, Quick Settings and power-on resume all share one landing
 * page. Only a shortcut to a loaded file opens the player first. B from
 * that player builds Home from the current queue, including a track that
 * changed while the player was open. Quit and power close the session. */
static void mp4_front(app *a, bool now)
{
	/* Leave the underlying shelf selected. A late scan can then keep
	 * its tag, folder and game, or return to Home if it disappeared. */
	sheet_mp4_now();
	g_mp4_up++;
	if (now) mp4idx_open();
	if ((!now || mp4_now_screen(a) != MP4_CLOSE) && a->running && !want_quit)
		mp4_home(a);
	g_mp4_up--;
	if (a->running && plat_display_changed() && !(g_mp4_over && g_mp4_over->backdrop))
		display_handoff(a);
}

/* ---- MP4: Album Art -------------------------------------------------------- */

/* The artist an album is under, and its folder relative to the Music folder. */
int mp4_artist_of(int al)
{
	int ar;

	for (ar = 0; ar < g_mp4.nartists - 1; ar++)
		if (al < g_mp4.artists[ar].first + g_mp4.artists[ar].n) break;
	return ar;
}

void mp4_album_dir(int al, char *out, size_t n)
{
	const char *p = g_mp4.albums[al].n > 0 ? g_mp4.tracks[g_mp4.albums[al].first].path : "";
	const char *slash = strrchr(p, '/');

	snprintf(out, n, "%.*s", slash ? (int)(slash - p) : 0, p);
}

/* Which albums Album Art asks about: every one with no cover on the card, or
 * with one smaller on its short side than the shelf draws it - the album
 * frame's height, 461px - which the service has not already supplied. Eric's
 * rule, 2026-09-19. A cover the service gave is remembered, because its own
 * can be small too - La Strada's is 360px - and asking again would only fetch
 * the same one; an album it could not find is asked about on every run. */
/* The short side a cover must have not to be asked about again: the height
 * MP4's album row drew one, 461px, before its shelf was a games shelf's
 * (DESIGN.md 11.67), kept as Album Art's rule; larger than any cover is drawn
 * now (Now Playing's, NP_SIDE 432) */
#define ALBUM_CRISP 461

static int mp4art_jobs(mp4art_job *jobs, int max)
{
	int crisp = ALBUM_CRISP;
	int i, n = 0;

	for (i = 0; i < g_mp4.nalbums && n < max; i++) {
		char dir[LIB_PATH], key[LIB_PATH + 16], p[LIB_PATH * 2 + 8];
		mp4art_job *j = &jobs[n];
		int w = 0, h = 0;
		bool have;

		/* Not a book: MusicBrainz knows records, and a book's cover is its
		 * own file or the picture in its folder. Nor Singles, which is no
		 * record at all and has its own cover. */
		if (g_mp4.albums[i].n <= 0 || g_mp4.albums[i].kind != ML_MUSIC ||
		    g_mp4.albums[i].singles) continue;
		mp4_album_dir(i, dir, sizeof dir);
		snprintf(key, sizeof key, "mp4art.%s", dir);
		ml_cover_base(g_mp4_root, &g_mp4, i, j->base, sizeof j->base);
		snprintf(p, sizeof p, "%s.jpg", j->base);
		have = file_nonempty(p);
		if (!have) { snprintf(p, sizeof p, "%s.png", j->base); have = file_nonempty(p); }
		/* Remembered only while the cover it gave is on the card: one deleted
		 * since is asked about again, where the memory alone kept every such
		 * album off the list for good (2026-10-05). */
		if (have && db_has(db_lib(), key)) continue;
		/* A cover that is sharp enough, and one that can be shown: one too
		 * large to decode is no cover on any page (cover_file), so it is
		 * an album with none to Album Art too */
		if (have && mp4art_image_size(p, &w, &h) && (w < h ? w : h) >= crisp && w <= MP4ART_MAX_SIDE &&
		    h <= MP4ART_MAX_SIDE)
			continue;
		snprintf(j->artist, sizeof j->artist, "%s", g_mp4.artists[mp4_artist_of(i)].name);
		snprintf(j->album, sizeof j->album, "%s", g_mp4.albums[i].name);
		j->tracks = g_mp4.albums[i].n;
		j->id = i;
		n++;
	}
	return n;
}

/* A cover arrived for album `al`: remember where it came from, and drop the old
 * one from the shelf and from Now Playing so both draw the new one. The whole
 * worker queue is disowned, not just this card, because a decode of the OLD
 * file may already be in flight and would otherwise land on top. */
static void album_art_landed(app *a, int al, const char *rg)
{
	char dir[LIB_PATH], key[LIB_PATH + 16];
	int s;

	if (al < 0 || al >= g_mp4.nalbums) return;
	mp4_album_dir(al, dir, sizeof dir);
	snprintf(key, sizeof key, "mp4art.%s", dir);
	db_set_str(db_lib(), key, rg[0] ? rg : "fetched");
	if (g_cov) g_cov[al].st = COV_JPG;
	found_forget(al);
	for (s = 0; s < a->sys.count; s++) {
		sysview *v = &a->view[s];
		int k;

		if (!is_mp4(&a->sys.systems[s]) || !v->tex || !v->album) continue;
		for (k = 0; k < v->list.count; k++)
			if (v->album[k] == al && v->tex[k]) {
				SDL_DestroyTexture(v->tex[k]);
				v->tex[k] = NULL;
			}
	}
	texload_bump();
	if (g_np.album == al) np_forget();
}

/* ---- MP4: album covers from the web page (USB File Transfer) ------------
 *
 * Album Art's rules, answered for the page at the other end of the cable,
 * which asks MusicBrainz and the Cover Art Archive itself: the Pixel has no
 * network. Which albums want a cover is mp4art_jobs, which release a reply
 * names is mp4art_pick, and a cover that lands is remembered as Album Art
 * remembers its own. See hare_set_albums. */

/* Where an album's cover goes, as a path the page uploads to: the card's
 * Music/<artist>/.media/<album>.jpg is music/<artist>/.media/<album>.jpg. */
static bool album_cover_path(int al, char *out, size_t n)
{
	char base[LIB_PATH * 2];
	size_t root = strlen(g_mp4_root);

	ml_cover_base(g_mp4_root, &g_mp4, al, base, sizeof base);
	if (strncmp(base, g_mp4_root, root) || strncmp(base + root, "/Music/", 7))
		return false;
	return snprintf(out, n, "music/%s.jpg", base + root + 7) < (int)n;
}

/* The album a pick answered and its release group, until its cover lands.
 * One at a time: the page uploads each cover straight after its pick. */
static int  g_pick_al = -1;
static char g_pick_rg[64];

char *albums_wanted(size_t *len, char *why, size_t wn)
{
	mp4art_job *jobs = calloc((size_t)(g_mp4.nalbums > 0 ? g_mp4.nalbums : 1),
	                           sizeof *jobs);
	hj o = { 0 };
	bool first = true;
	int n, i, k;

	if (!jobs) { snprintf(why, wn, "out of memory"); return NULL; }
	n = mp4art_jobs(jobs, g_mp4.nalbums);
	hj_lit(&o, "{\"albums\":[");
	for (i = 0; i < n; i++) {
		char artists[MP4ART_TRIES][128], albums[MP4ART_TRIES][128];
		char url[1024], cover[LIB_PATH * 2];
		int tries = mp4art_tries(jobs[i].artist, jobs[i].album, artists, albums);

		if (!album_cover_path(jobs[i].id, cover, sizeof cover)) continue;
		if (!first) hj_lit(&o, ",");
		first = false;
		hj_lit(&o, "{\"id\":");
		hj_int(&o, jobs[i].id);
		hj_lit(&o, ",\"artist\":");
		hj_str(&o, jobs[i].artist);
		hj_lit(&o, ",\"album\":");
		hj_str(&o, jobs[i].album);
		/* The searches in Album Art's order, each asked only if the one
		 * before named nothing. */
		hj_lit(&o, ",\"searches\":[");
		for (k = 0; k < tries; k++) {
			if (!mp4art_search_url(artists[k], albums[k], url, sizeof url)) continue;
			if (k) hj_lit(&o, ",");
			hj_str(&o, url);
		}
		hj_lit(&o, "]}");
	}
	hj_lit(&o, "]}");
	free(jobs);
	return hj_done(&o, len, why, wn);
}

char *album_pick(int id, const char *json, size_t n, size_t *len,
                 char *why, size_t wn)
{
	char rg[64] = "", cover[LIB_PATH * 2] = "", base[LIB_PATH * 2], *slash;
	hj o = { 0 };

	if (id < 0 || id >= g_mp4.nalbums || g_mp4.albums[id].kind != ML_MUSIC) {
		snprintf(why, wn, "no such album");
		return NULL;
	}
	if (mp4art_pick(json, n, g_mp4.albums[id].n, rg, sizeof rg) &&
	    album_cover_path(id, cover, sizeof cover)) {
		/* The .media folder, which an album whose files never carried a
		 * cover does not have: the upload needs it to exist. */
		ml_cover_base(g_mp4_root, &g_mp4, id, base, sizeof base);
		if ((slash = strrchr(base, '/'))) { *slash = '\0'; mkdir(base, 0755); }
		g_pick_al = id;
		snprintf(g_pick_rg, sizeof g_pick_rg, "%s", rg);
	} else {
		rg[0] = cover[0] = '\0';
	}
	hj_lit(&o, "{\"rg\":");
	hj_str(&o, rg);
	hj_lit(&o, ",\"cover\":");
	hj_str(&o, cover);
	hj_lit(&o, "}");
	return hj_done(&o, len, why, wn);
}

/* Every upload, from the transfer screen: a game's cover is shrunk, and the
 * cover of the album last picked is taken as Album Art takes one, the PNG the
 * files carried removed and the release group remembered. */
void xfer_after_write(const char *abs)
{
	char base[LIB_PATH * 2], p[LIB_PATH * 2 + 8];

	hareart_after_write(abs);
	if (g_pick_al < 0 || g_pick_al >= g_mp4.nalbums) return;
	ml_cover_base(g_mp4_root, &g_mp4, g_pick_al, base, sizeof base);
	snprintf(p, sizeof p, "%s.jpg", base);
	if (strcmp(p, abs)) return;
	snprintf(p, sizeof p, "%s.png", base);
	remove(p);
	if (g_logs_app) album_art_landed(g_logs_app, g_pick_al, g_pick_rg);
	g_pick_al = -1;
}

/* Album Art, from MP4's menu: MusicBrainz and the Cover Art Archive, for the
 * albums mp4art_jobs chooses. The covers change on the shelf behind the panel
 * as they arrive. B stops. */
/* Album Art's two halves for a run that is not this screen's (Downloads'
 * music lane, src/musicdl.h): the albums to ask about, and a cover that
 * arrived */
int mp4_art_jobs(mp4art_job *jobs, int max) { return mp4art_jobs(jobs, max); }
void mp4_art_landed(app *a, int al, const char *rg) { album_art_landed(a, al, rg); }

static bool g_art_panel;

bool mp4_art_panel(void)
{
	return g_art_panel;
}

static void album_art(app *a);

void album_art_screen(app *a)
{
	g_art_panel = true;
	album_art(a);
	g_art_panel = false;
}

static void album_art(app *a)
{
	mp4art_job *jobs;
	mp4art_status st;
	menu_row rows[3];
	char head[300], fit[200], where[64], counts[160];
	bool working, done = false;
	int n, lv;
	float k;

	if (!net_online()) {
		say_needs_wifi();
		return;
	}
	/* Downloads' music lane is getting the covers behind the screens
	 * (src/musicdl.h): its run is the one, and this panel's would end it */
	if (musicdl_running()) { uisound_play(DS_SOUND_DENY); return; }
	jobs = calloc((size_t)(g_mp4.nalbums > 0 ? g_mp4.nalbums : 1), sizeof *jobs);
	if (!jobs) return;
	n = mp4art_jobs(jobs, g_mp4.nalbums);
	/* The one async slot, which an account answer from a game just quit may
	 * still be holding - the same reason Box Art gives it up first. */
	sync_abandon();
	working = mp4art_begin(jobs, n, "/tmp/zyperos-musicbrainz.json");
	free(jobs);
	fprintf(stderr, "album art: %d album%s to ask about\n", n, n == 1 ? "" : "s");

	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	lv = panel_open();
	while (!done && !want_quit && a->running) {
		if (working && mp4art_step(plat_now_ms()) == 0) {
			working = false;
			mp4art_status_get(&st);
			fprintf(stderr, "album art: %d found, %d not found, %d failed%s%s\n",
			        st.found, st.missing, st.failed, st.problem[0] ? " - " : "",
			        st.problem);
		}
		mp4art_status_get(&st);
		if (st.landed >= 0) album_art_landed(a, st.landed, st.rg);

		if (working)
			ui_fit_text(ui_font(UI_F_LABEL), st.now[0] ? st.now : T(S_MP4_ART_STARTING),
			            fit, sizeof fit, ZYPEROS_SCREEN_W * 3 / 4);
		const char *status = working ? fit : st.problem[0] ? st.problem
		                   : n == 0 ? T(S_MP4_ART_ALL_CRISP) : T(S_MP4_ART_DONE);
		snprintf(head, sizeof head, "%s\n%s", T(S_MP4_ART_TITLE), status);
		snprintf(where, sizeof where, "%d / %d", st.done, st.n);
		if (st.failed)
			snprintf(counts, sizeof counts, T(S_MP4_ART_COUNTS_FAILED),
			         st.found, st.missing, st.failed);
		else
			snprintf(counts, sizeof counts, T(S_MP4_ART_COUNTS), st.found, st.missing);
		rows[0] = (menu_row){ T(S_MP4_ART_ALBUMS), where,  false };
		rows[1] = (menu_row){ T(S_MP4_ART_COVERS), counts, false };
		rows[2] = (menu_row){ working ? b_legend(S_KEYHINT_STOP) : b_legend(S_KEYHINT_CLOSE), NULL, false };

		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (mp4_display_changed(a)) { mp4art_cancel(); break; }
		if (a->in.quit_requested) { mp4art_cancel(); a->running = false; return; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			mp4art_cancel();
			power_off(a);
			return;
		}
		if (menu_leaving(a)) done = true;
		levels_keys(&a->in, BOOST_OPEN);
		/* MP4 is read under this panel as under a menu (menu_run_body, #45):
		 * a run over many albums takes minutes, and the album that played
		 * stopped at the end of its song until the panel was closed */
		mp4_poll();

		/* Idle does not count while covers are arriving: it is the device
		 * doing what it was asked, and powering off halfway loses the rest.
		 * Said as every long task says it (src/taskhold.h). */
		if (working) task_note(TASK_COVERS, plat_now_ms());

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		menu_draw(a, head, rows, 3, -1, menu_std_width(a), ZYPEROS_ACCENT);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	mp4art_cancel();
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}
