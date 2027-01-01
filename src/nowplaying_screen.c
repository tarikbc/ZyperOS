/* SPDX-License-Identifier: GPL-3.0-only */
#include "nowplaying_screen.h"
#include "music_screen.h"
#include "clock_saver.h"
#include "osdbar_marks.h"
#include "osdbar.h"
#include "ds/gauge.h"
#include "pixelbox.h"
#include "menukeys.h"
#include "hometoast.h"
#include "mp4_screen.h"
#include "seekstep.h"
#include "menukeys_screen.h"

#include "aout_route.h"
#include "app.h"
#include "blur.h"
#include "i18n.h"
#include "keyhints.h"
#include "farplay.h"
#include "footline.h"
#include "keyhints_draw.h"
#include "keyrepeat.h"   /* repeat_stage: a second, three */
#include "mp4frame.h"    /* MPF_TOO_BIG, MPF_NO_PICTURE */
#include "mp4video.h"
#include "nowplaying_looks.h"
#include "panel.h"
#include "private.h"
#include "sheetdoor.h"
#include "topbar.h"
#include "ui.h"
#include "video_player.h"
#include "video_screen.h"
#include "vidsubs.h"
#include "vidstate.h"
#include "ds/flex.h"     /* the band, laid out by rules */
#include "ds/layout.h"   /* DS_FOOT_Y */
#include "ds/mark.h"     /* ds_bar_in */
#include "uisound.h"
#include "usbdrive_screen.h"
#include "zyperdraw.h"
#include "levels.h"
#include "textadd.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"   /* desk_note_focus: tools/desk's `state` */
#endif

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- MP4: Now Playing ---------------------------------------------------- */

/* How far one step of left or right seeks: src/seekstep.h, by the length of
 * what plays. Ten seconds a tap, further the longer it is held, and never
 * more than a share of the track a second, so a song is crossed in seconds
 * and a seventeen-hour book in about twenty as before. */
double seek_step(const in_state *in, in_button b)
{
	return seek_step_for(in->pressed[b], SDL_GetTicks() - in->down_since[b], mp4c_now()->len);
}

void mmss(char *out, size_t n, double sec)
{
	int t = sec > 0 ? (int)(sec + 0.5) : 0;

	/* Hours past the hour: a seventeen-hour book read "-1014:46" in minutes. */
	if (t >= 3600) snprintf(out, n, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
	else           snprintf(out, n, "%d:%02d", t / 60, t % 60);
}

/* The cover where the shelf puts the card it is looking at, in the same kind
 * of light, and the words beside it. Its own screen and not a panel over the
 * shelf: it is the one screen left open for as long as an album lasts, and
 * what is behind a panel is a picture of games. */
#define NP_SIDE 432                              /* the cover, on screen */
#define NP_X    80
#define NP_Y    ((ZYPEROS_SCREEN_H - NP_SIDE) / 2 - 28)
#define NP_TX   (NP_X + NP_SIDE + 56)            /* the words beside it */
#define NP_TW   (ZYPEROS_SCREEN_W - NP_TX - 64)

/* Whether chapter `i` has a title worth reading, and not only its number -
 * Dungeon Crawler Carl's thirty-seven are "001" to "037" - or none. */
static bool chapter_titled(int i)
{
	const char *t = mp4c_chapter_title(i);
	const char *p;

	for (p = t; *p && (isdigit((unsigned char)*p) || *p == ' '); p++) { }
	return t[0] && *p;
}

/* A chapter as Now Playing names it: its own title when it has one worth
 * reading, "Chapter 3" when the title is only its number or missing. */
void chapter_label(int i, char *out, size_t n)
{
	if (chapter_titled(i)) snprintf(out, n, "%s", mp4c_chapter_title(i));
	else                   snprintf(out, n, T(S_MP4_CHAPTER), i + 1);
}

/* One line of the words, sliding when it is wider than the column. `y` is
 * the top of its line (ui_line_y). */
static void np_line(SDL_Renderer *r, ui_font_role role, const char *s, int y,
                    unsigned phase, SDL_Color col, unsigned *wait)
{
	TTF_Font *f = ui_font(role);
	unsigned w = ui_pingpong_wait(ui_text_width(f, s) - NP_TW, phase);

	ui_text_marquee(r, f, s, NP_TX, ui_line_y(role, y), NP_TW, phase, col);
	if (w < *wait) *wait = w;
}

static void np_hints(SDL_Renderer *r, bool playing, int kind, int count, int cy,
                     bool video, Uint8 alpha);

/* Returns how long until the picture would change by itself, in ms - 0 while
 * a line is sliding - so the loop can leave the screen alone until then. */
unsigned np_draw(app *a, const mu_now *mn, const char *next)
{
	SDL_Renderer *r = a->r;
	SDL_Rect cov = { NP_X, NP_Y, NP_SIDE, NP_SIDE };
	TTF_Font *fs = ui_font(UI_F_META);
	/* MP4's lime for everything that is not the cover or the words, the
	 * same its shelf and its menus wear: the light around the cover and along
	 * the foot, and as **accent-ink**, lime as a mark, the bar, the mode's
	 * mark and the word for a stopped track. It was the cover's own most
	 * vivid color once, which made one mark two colors a screen apart; Eric's
	 * call, 2026-09-19. */
	unsigned rgb = ZYPEROS_ACCENT, wait = (unsigned)-1, phase;
	SDL_Color acc = ui_col(theme()->accent_ink, 255);
	const char *state = mn->state == MU_PLAYING ? NULL
	                  : mn->state == MU_PAUSED  ? T(S_MP4_PAUSED) : T(S_MP4_STOPPED);
	int book = mp4c_is_book() ? ml_album_of(&g_mp4, mp4c_track(mn->index)) : -1;
	double k = mn->len > 0 ? mn->at / mn->len : 0;
	char t0[16], t1[16], line[200], fit[200];
	int y, ty, bar, fill, left, right;

	/* A book played to its end says so, rather than that it stopped. */
	if (mn->state == MU_STOPPED && book >= 0 && g_book_done && g_book_done[book])
		state = T(S_MP4_FINISHED);

	g_frame_no++;
	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	/* The shelf's wash along the foot, and the lift a cover in MP4 gets:
	 * light in Dark, and on Light the wash laid on and a shadow
	 * under the cover (DESIGN.md 7, focus-small). */
	ui_lift(r, &(SDL_Rect){ 0, ZYPEROS_SCREEN_H - 240, ZYPEROS_SCREEN_W, 480 },
	        rgb, UI_LIFT_WASH);
	npl_pix_frame(r, &cov);
	if (g_np.tex) SDL_RenderCopy(r, g_np.tex, NULL, &cov);

	/* Title, artist and album slide together when they are too long, on one
	 * clock that starts over with each track. `y` is the top of each line,
	 * and every line is placed by it (ui_line_y). */
	phase = mq_phase(MQ_NP, mn->index, (int)strlen(mn->title));
	y = NP_Y + 36;
	{
		/* Where in the queue, and the mode it is playing in beside it. The
		 * count is the order being HEARD, so shuffled it still runs 1 to n.
		 *
		 * The mark half again the text's height, centered on it: at the
		 * text's own height the 1 in repeat one and shuffle's crossing were
		 * too small to read at arm's length. Eric, 2026-09-19.
		 *
		 * Centered on the ink, not the em box: the box keeps a descender's
		 * depth below the baseline that "1 of 12" never uses, so its middle
		 * sat the mark 3.5px low on the device. On the capitals' middle,
		 * which is where ui_line_y puts them in the line. */
		int th = ui_font_line(UI_F_META), gs = th * 3 / 2, gx = NP_TX;
		/* No mark on a book: it plays in order, whatever the mode. */
		int g = mp4c_is_book() ? -1 : MP4_MODES[mp4c_mode()].glyph;

		ty = ui_line_y(UI_F_META, y);

		/* A book with chapters counts those instead of its one file. */
		if (mp4c_is_book() && mp4c_chapters() > 1) {
			snprintf(line, sizeof line, T(S_MP4_CHAPTER_OF),
			         mp4c_chapter_now() + 1, mp4c_chapters());
			gx += ui_text(r, fs, line, NP_TX, ty, -1, UI_TEXT_DIM) + 18;
		} else if (mn->count > 1) {
			snprintf(line, sizeof line, "%d / %d", mn->index + 1, mn->count);
			/* Not tabular: it changes with the track, not every second,
			 * and a 1 in a fixed-width cell read as "1 of  14". */
			gx += ui_text(r, fs, line, NP_TX, ty, -1, UI_TEXT_DIM) + 18;
		}
		if (g >= 0) ui_glyph_draw(r, (ui_glyph)g, gx + gs / 2, y + th * 2 / 5, gs, acc);
		/* A book's speed where music's mode mark would be, and only when it
		 * is not the ordinary one. */
		if (mp4c_is_book() && fabs(mp4c_speed() - 1.0) > 0.01) {
			snprintf(line, sizeof line, "%gx", mp4c_speed());
			ui_text(r, fs, line, gx, ty, -1, acc);
		}
	}
	/* Room under it for the larger mark and for the title to stand clear of
	 * the line above - which read as one block with it at 6px. */
	y += ui_font_line(UI_F_META) + 24;
	{
		/* A chapter with a title of its own is what is playing; one that
		 * is only a number leaves the book's title there. */
		char chap[128];
		const char *top = mn->title;

		if (mp4c_is_book() && mp4c_chapters() > 1) {
			int ci = mp4c_chapter_now() < 0 ? 0 : mp4c_chapter_now();

			/* The book's own "Chapter 3" is only a number too */
			chapter_label(ci, chap, sizeof chap);
			if (chapter_titled(ci) && strncmp(chap, "Chapter ", 8) != 0) top = chap;
		}
		np_line(r, UI_F_TITLE, top, y, phase, UI_TEXT, &wait);
	}
	y += ui_font_line(UI_F_TITLE) + 10;
	np_line(r, UI_F_MENU, mn->artist, y, phase, UI_TEXT_SOFT, &wait);
	y += ui_font_line(UI_F_MENU);
	np_line(r, UI_F_MENU, mn->album, y, phase, UI_TEXT_DIM, &wait);

	/* Where in the track. What is left rather than the whole length on the
	 * right, because the question is usually how long until the next one. */
	bar = NP_Y + NP_SIDE - 132;
	fill = (int)(NP_TW * (k < 0 ? 0 : k > 1 ? 1 : k) + 0.5);
	npl_pix_bar(r, &(SDL_Rect){ NP_TX, bar, NP_TW, UI_BAR_H }, fill, state != NULL);
	/* Tabular, so the clock ticking does not move what sits beside it. */
	mmss(t0, sizeof t0, mn->at);
	ty = ui_line_y(UI_F_META, bar + 16);
	left = NP_TX + ui_text_tabular(r, fs, t0, NP_TX, ty, -1, UI_TEXT_SOFT);
	right = NP_TX + NP_TW;
	if (mn->len > 0) {
		mmss(t1, sizeof t1, mn->len > mn->at ? mn->len - mn->at : 0);
		snprintf(line, sizeof line, "-%s", t1);
		right -= ui_text_tabular(r, fs, line, NP_TX + NP_TW, ty, 1, UI_TEXT_SOFT);
	}
	/* Between the two times rather than on the column's middle, which a book's
	 * hours pushed them into: "16:54:47Stopped". */
	if (state) ui_text(r, fs, state, (left + right) / 2, ty, 0, acc);

	/* The last line, its line ending where the cover does. */
	if (next && next[0]) {
		snprintf(line, sizeof line, T(S_MP4_NEXT), next);
		ui_fit_text(fs, line, fit, sizeof fit, NP_TW);
		ui_text(r, fs, fit, NP_TX,
		        ui_line_y(UI_F_META, NP_Y + NP_SIDE - ui_font_line(UI_F_META)), -1,
		        UI_TEXT_DIM);
	}

	np_hints(r, state == NULL, mp4c_is_book() ? 1 : 0, 0, 0, false, 255);
	{
		/* The top bar, as on every MP4 screen (2026-11-09): the clock at
		 * the left, the marks and the battery's words at the right */
		unsigned corner = draw_topbar(r, theme_index(), UI_TEXT_SOFT,
		                              wait <= 50 || frames_wanted());
		if (corner < wait) wait = corner;
	}
	return wait;
}

/* Now Playing in the look that is on (MENU > Player Look, DESIGN.md 11.64):
 * Cover is np_draw above, as it always was; the others are
 * src/nowplaying_looks.c's. A book and a video are always Cover's. */
unsigned np_draw_now(app *a, const mu_now *mn, const char *next)
{
	mp4l_id look = np_look_for();

	return look == MP4L_COVER ? np_draw(a, mn, next) : npl_draw(a, look, mn);
}

/* ---- MP4: the lock screen -------------------------------------------------
 *
 * mine, 2026-11-05, in place of MP4's pocket lock (#51, Eric's design,
 * 2026-09-30), whose chord - F1+F2 held for a second, FUNCTION and both volume
 * keys on the Pixel 2 - it replaced. X on any MP4 screen while something
 * plays, SELECT and START pressed together there (2026-11-09), or MENU's Lock
 * Screen, locks. While locked every button but the volume keys is blocked,
 * POWER included, and SELECT and START held together for hold-unlock unlock:
 * the rules are src/mp4lock.h's, and why those.
 *
 * The lock screen - Now Playing under the scrim, and over it a panel saying
 * it is locked and how to open it, with a bar the hold fills - shows for
 * hold-lock-lit as it locks, again for as long at every press of a blocked
 * button (2026-11-09), and while the pair is held. Music: otherwise dark, the
 * backlight out (My pick, "dark until unlocked") - a book playing drew about
 * 470 mA with it on and 300 with it off, measured before #51 was built -
 * except the volume keys, which
 * light the lock screen with the volume bar over it for as long as the bar
 * shows, and then let it go dark again. A video keeps playing in sight,
 * since that is what it was locked to watch, and the volume bar comes over
 * the picture alone.
 *
 * A headset's play, pause and skip still work: mp4c_poll reads them, and it
 * runs here as everywhere. Auto Off still powers off a locked player once the
 * music has stopped long enough - it is no button. */

static bool g_lock_asked;                /* MENU's Lock Screen, for mp4_menu */

void mp4_ask_lock(void) { g_lock_asked = true; }

/* QUIT: MP4's MENU, its last row or X on any row, as the in-game menu's Quit
 * and its X (2026-11-18). MP4 closes as SELECT closes it - MP4_CLOSE up
 * through every screen of it to mp4_front, which puts back what it
 * was opened over: the home, a menu, a paused game's menu. What plays keeps
 * playing, as it does after SELECT; A pauses it first for silence. What is
 * paused is let go (mp4_quit): on 1.1.1-test.3 a song paused and quit stayed
 * in the top bar on the home with MP4 closed (mine, 2026-11-27). */
static bool g_quit_asked;                /* MENU's Quit, for mp4_menu */

void mp4_ask_quit(void) { g_quit_asked = true; }

/* Both shuffle actions persist the mode and choose a starting track.
 * The queue shuffles the remaining tracks after the first pick. */
int mp4_shuffle_start(int count)
{
	if (count <= 0) return -1;
	mp4_set_mode(MUQ_SHUFFLE);
	return (int)((plat_now_ms() * 2654435761u >> 7) % (unsigned)count);
}

/* Keep album queues separate from a shuffle of every song on the card. */
bool mp4_play_all(bool shuffle)
{
	const char **paths = calloc((size_t)(g_mp4.ntracks > 0 ? g_mp4.ntracks : 1), sizeof *paths);
	int i, t, n = 0;

	if (!paths) return false;
	for (i = 0; i < g_mp4.nalbums; i++)
		if (g_mp4.albums[i].kind == ML_MUSIC)
			for (t = 0; t < g_mp4.albums[i].n; t++)
				paths[n++] = g_mp4.tracks[g_mp4.albums[i].first + t].path;
	if (n > 0) {
		mp4_play(paths, n, shuffle ? mp4_shuffle_start(n) : 0, 0, false, 1.0, NULL, NULL);
		fprintf(stderr, "mp4: %s all, %d songs\n", shuffle ? "shuffle" : "play", n);
	}
	free(paths);
	return n > 0;
}

bool mp4_shuffle_all(void)
{
	return mp4_play_all(true);
}

/* Whether a lock can happen here: something playing, and MP4 not opened over
 * a paused game, whose power rule belongs to the game. */
bool lock_allowed(void)
{
	return mp4c_playing() && !g_mp4_over;
}

/* SELECT and START on an MP4 screen, as mp4chord_step reads them (the rule
 * and why is src/mp4lock.h's): what this pass's press of the two came to.
 * Every MP4 loop reads its buttons with mp4_input, which says it, and asks
 * mp4_quick, and mp4_select, for SELECT. */
static mp4chord  g_mp4_chord;
static mp4c_said g_mp4_said;

void mp4_input(app *a)
{
	plat_input_poll(&a->in);
	g_mp4_said = mp4chord_step(&g_mp4_chord, a->in.down, a->in.pressed);
	/* SELECT is pressed on an MP4 screen as it is let go with no START:
	 * that is the press page_select reads (mp4_quick) */
	a->in.pressed[IN_SELECT] = g_mp4_said == MP4C_SELECT && sheet_opens(sheet_place());
}

/* SELECT alone, let go, where it is MP4's own: no sheet opens there */
bool mp4_select(void) { return g_mp4_said == MP4C_SELECT && !sheet_opens(sheet_place()); }

mp4_quicked mp4_quick(app *a, mp4_exit *how)
{
	const unsigned gen = g_mp4_gen;
	/* A game's recording is on MP4's own player, which MP4 would take from it */
	const select_end end = page_select(a, &(select_page){ .stay = vplay_side_on() });
	const sheet_asks asks = sheet_mp4_asks();
	const mu_state st = mp4c_now()->state;

	if (end == SELECT_NOT && asks == SHEET_ASKS_NOTHING) return MP4Q_NOT;
	/* The word that closed MP4's menu and panels over this screen */
	g_menu_closing = false;
	mp4_input_reset();
	if (end == SELECT_GONE || asks == SHEET_ASKS_CLOSE || g_mp4_gone || !a->running) {
		*how = MP4_CLOSE;
		return MP4Q_LEAVE;
	}
	/* The library read again while the sheet was up, by a page of its own */
	if (gen != g_mp4_gen) {
		*how = MP4_REBUILT;
		return MP4Q_LEAVE;
	}
	if (asks != SHEET_ASKS_NOW) return MP4Q_DRAW;
	sheet_mp4_now();
	return st == MU_PLAYING || st == MU_PAUSED ? MP4Q_NOW : MP4Q_DRAW;
}

/* START changes the player style on Now Playing. */
bool mp4_start(void) { return g_mp4_said == MP4C_START; }

/* A screen of MP4's coming up: a SELECT down already is not its own */
void mp4_input_reset(void)
{
	g_mp4_chord = (mp4chord){ 0 };
	g_mp4_said = MP4C_NONE;
}

/* X where a screen has nothing of a row's to offer but the lock (a book's Now
 * Playing, an album's old track list, MP4's cover shelves): its details, as X is
 * everywhere, with Lock Screen as its row. Over `under`'s picture, or the
 * screen the launcher is on with none. */
typedef struct {
	bool   picked;
	void (*under)(app *a, void *ctx);
} lockmore;

static int lockmore_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	(void)ctx; (void)max;
	*heading = mp4c_now()->title;
	rows[0] = (menu_row){ T(S_SYSMENU_MP4_LOCK), NULL, true };
	return 1;
}

static menu_result lockmore_key(app *a, void *ctx, in_button key, int sel)
{
	lockmore *x = ctx;

	(void)a; (void)sel;
	if (key == IN_X) return MENU_DONE;
	if (key != IN_ACCEPT) return MENU_STAY;
	x->picked = true;
	return MENU_DONE;
}

static void lockmore_backdrop(app *a, void *ctx, float scrim)
{
	lockmore *x = ctx;

	x->under(a, NULL);
	ui_scrim_k(a->r, 0, scrim);
}

/* A panel of mp4_keys' was up: the screen under it is to be drawn again */
bool g_mp4_keys_panel;

static bool keys_more(app *a, void (*under)(app *, void *))
{
	in_state *in = &a->in;

	levels_keys(in, BOOST_OPEN);
	if (in->pressed[IN_X]) {
		lockmore x = { false, under };

		if (!lock_allowed()) { uisound_play(DS_SOUND_DENY); return false; }   /* nothing playing to lock over */
		uisound_play(DS_SOUND_ACCEPT);
		mp4_panel_run(a, &(menu_style){ .accent = ZYPEROS_ACCENT, .fixed_w = menu_std_width(a),
		                                .backdrop = under ? lockmore_backdrop : NULL }, lockmore_build, lockmore_key, &x);
		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
		mp4_input_reset();
		g_mp4_keys_panel = true;
		return x.picked && a->running && !g_mp4_gone && lock_allowed();
	}
	if (g_mp4_said == MP4C_LOCK) {
		if (lock_allowed()) { uisound_play(DS_SOUND_ACCEPT); return true; }
		uisound_play(DS_SOUND_DENY);
	}
	return false;
}

/* The volume and brightness keys on an MP4 screen, X, and SELECT with START.
 * True when the screen should lock. */
bool mp4_keys(app *a)
{
	return keys_more(a, NULL);
}

static void np_under(app *a, void *ctx);

/* The same on a screen where X is the screen's own (MP4's music pages, where
 * X is a song's details, DESIGN.md 11.92): SELECT with START still locks, and
 * so does a short press on POWER */
bool mp4_keys_chord(app *a)
{
	levels_keys(&a->in, BOOST_OPEN);
	if (g_mp4_said == MP4C_LOCK) {
		if (lock_allowed()) { uisound_play(DS_SOUND_ACCEPT); return true; }
		uisound_play(DS_SOUND_DENY);
	}
	return false;
}

/* "Hold (SELECT) + (START) to unlock" is three pieces - the words before the
 * keys, the keys drawn as buttons (DESIGN.md 11.9), the words after - and a
 * row of the lock panel is some of them in that order, centered. "Hold
 * (POWER) to turn off" is the same three, with one key. */
enum { LOCK_HOLD = 1, LOCK_PAIR = 2, LOCK_TAIL = 4 };
#define LOCK_GAP   14            /* between the words and the keys */

typedef struct {
	char        hold[64];        /* the words before the keys, their space off */
	const char *tail;            /* ...and after */
	const char *keys[2];         /* the keys, one or two ("+" between) */
	int         nkeys, size;
	float       press[2];
	int         rows[2], nrows;  /* how it is laid out: one row, or two */
	int         widest;
} lock_line;

static int lock_keys_width(TTF_Font *f, const lock_line *ln)
{
	int w = 0, i;

	for (i = 0; i < ln->nkeys; i++)
		w += (i ? 12 + ui_text_width(f, "+") + 12 : 0) + ui_button_width(ln->keys[i], ln->size);
	return w;
}

static int lock_row_width(TTF_Font *f, const lock_line *ln, int parts)
{
	int w = 0;

	if ((parts & LOCK_HOLD) && ln->hold[0]) w += ui_text_width(f, ln->hold);
	if (parts & LOCK_PAIR) {
		if (w) w += LOCK_GAP;
		w += lock_keys_width(f, ln);
	}
	if ((parts & LOCK_TAIL) && ln->tail[0]) w += (w ? LOCK_GAP : 0) + ui_text_width(f, ln->tail);
	return w;
}

static void lock_row(SDL_Renderer *r, TTF_Font *f, const lock_line *ln, int parts, int cx, int y,
                     SDL_Color dim)
{
	int x = cx - lock_row_width(f, ln, parts) / 2, gs = ln->size, i;
	int mid = y + gs / 2, ty = ui_cap_y(f, mid);
	bool any = false;

	if ((parts & LOCK_HOLD) && ln->hold[0]) { x += ui_text(r, f, ln->hold, x, ty, -1, dim); any = true; }
	if (parts & LOCK_PAIR) {
		if (any) x += LOCK_GAP;
		for (i = 0; i < ln->nkeys; i++) {
			if (i) {
				x += 12;
				x += ui_text(r, f, "+", x, ty, -1, dim) + 12;
			}
			ui_button_pressed(r, ln->keys[i], x + ui_button_width(ln->keys[i], gs) / 2, mid, gs,
			                  UI_BUTTON_PLAIN, ln->press[i], 1, dim.a / 255.f);
			x += ui_button_width(ln->keys[i], gs);
		}
		any = true;
	}
	if ((parts & LOCK_TAIL) && ln->tail[0]) ui_text(r, f, ln->tail, x + (any ? LOCK_GAP : 0), ty, -1, dim);
}

/* "Hold %s ...", %s the keys: the words either side of them, which are
 * drawn, their spaces off; on one row where it fits `room`, and else on
 * two, broken where the two rows come out the most even */
static void lock_line_lay(TTF_Font *f, lock_line *ln, const char *fmt, const char *k1, const char *k2,
                          int room, int size)
{
	const char *at = strstr(fmt, "%s");
	int hn = at ? (int)(at - fmt) : (int)strlen(fmt);

	ln->size = size;
	ln->press[0] = ln->press[1] = 0;
	while (hn > 0 && fmt[hn - 1] == ' ') hn--;
	snprintf(ln->hold, sizeof ln->hold, "%.*s", hn, fmt);
	ln->tail = at ? at + 2 : "";
	while (*ln->tail == ' ') ln->tail++;
	ln->keys[0] = k1;
	ln->keys[1] = k2;
	ln->nkeys = k2 ? 2 : 1;
	ln->rows[0] = LOCK_HOLD | LOCK_PAIR | LOCK_TAIL;
	ln->nrows = 1;
	ln->widest = lock_row_width(f, ln, ln->rows[0]);
	if (ln->widest > room) {
		/* The words before over the keys and the rest, or the words before
		 * and the keys over the rest: whichever is the narrower */
		int a1 = lock_row_width(f, ln, LOCK_HOLD | LOCK_PAIR);
		int a2 = lock_row_width(f, ln, LOCK_TAIL);
		int b1 = lock_row_width(f, ln, LOCK_HOLD);
		int b2 = lock_row_width(f, ln, LOCK_PAIR | LOCK_TAIL);
		int wa = a1 > a2 ? a1 : a2, wb = b1 > b2 ? b1 : b2;

		if (ln->tail[0] && (!ln->hold[0] || wa <= wb)) {
			ln->rows[0] = LOCK_HOLD | LOCK_PAIR;
			ln->rows[1] = LOCK_TAIL;
			ln->widest = wa;
			ln->nrows = 2;
		} else if (ln->hold[0]) {
			ln->rows[0] = LOCK_HOLD;
			ln->rows[1] = LOCK_PAIR | LOCK_TAIL;
			ln->widest = wb;
			ln->nrows = 2;
		}
	}
}

static int lock_line_h(const lock_line *ln) { return ln->nrows * ln->size + (ln->nrows - 1) * 8; }

static void lock_line_draw(SDL_Renderer *r, TTF_Font *f, const lock_line *ln, int cx, int y, SDL_Color dim)
{
	int i;

	for (i = 0; i < ln->nrows; i++)
		lock_row(r, f, ln, ln->rows[i], cx, y + i * (ln->size + 8), dim);
}

/* The live landscape owns the clock. Only the two captions and the ring
 * move at input speed. A song change never restarts the scene or the hold. */
static pixelbox lock_box;
static struct {
	bool ready, shown;
	unsigned at;
	float from, opacity;
} reminder;
typedef struct { char title[128], artist[128]; } lock_track;
static struct {
	lock_track shown, next;
	bool ready, changing, moving;
	unsigned changed, since;
	float height, from, opacity, exit_from;
	int offset, exit_offset;
} caption;

void lock_panel_end(void)
{
	pixelbox_free(&lock_box);
	clock_lock_end();
	memset(&caption, 0, sizeof caption);
	memset(&reminder, 0, sizeof reminder);
}

bool lock_panel_moving(void)
{
	return caption.moving;
}

static void lock_box_draw(SDL_Renderer *r, const SDL_Rect *box, Uint8 alpha)
{
	int w = pixelbox_cells(box->w), h = pixelbox_cells(box->h);
	float u = pixelbox_cell();

	pixelbox_draw(r, &lock_box, box->x + (box->w - w * u) / 2, box->y + (box->h - h * u) / 2, w, h, 0, 0, alpha);
}

static void lock_mark(SDL_Renderer *r, int cx, int cy, SDL_Color ink)
{
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, ink.a);
	for (int y = 0; y < PIXEL_MARKS_LOCK_H; y++) {
		const char *row = PIXEL_MARKS_LOCK[y];
		for (int x = 0; x < PIXEL_MARKS_LOCK_W; ) {
			int start = x;
			while (row[x] == 'X' || row[x] == 'x') x++;
			if (x == start) x++;
			else SDL_RenderFillRect(r, &(SDL_Rect){ cx - 32 + start * 4, cy - 30 + y * 4, (x - start) * 4, 4 });
		}
	}
}

static void lock_dial(SDL_Renderer *r, int cx, int cy, const mp4lock *l, SDL_Color ink)
{
	const float progress = mp4lock_ring(l);
	const SDL_Color accent = ink.b > 127 ? (SDL_Color){190, 242, 60, 255} : (SDL_Color){48, 78, 0, 255};

	ds_ring_dashes(r, cx, cy, 46, 6, OSDBAR_HOLD_STEPS, ui_fade(ink, .4f));
	if (progress > 0) ds_ring_fill(r, cx, cy, 46, 6, progress, accent);
	lock_mark(r, cx, cy, l->holding ? accent : ink);
}

/* Never measure sound while the display is off. A paused song, a stale
 * sample or a player with no analyser gets the resting mark. */
static void lock_levels(SDL_Renderer *r, int x, int cy, bool playing, SDL_Color ink)
{
	uint8_t bands[MP4C_BANDS];
	unsigned age;
	bool live = false;

	if (playing && !shot_path) {
		mp4c_bands_keep();
		live = mp4c_bands(bands, &age) && age < MP4C_BANDS_LEASE;
	}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, ink.a);
	for (int i = 0; i < 5; i++) {
		static const int rest[5] = { 12, 24, 36, 20, 28 };
		int peak = 0;

		if (live)
			for (int j = i * MP4C_BANDS / 5; j < (i + 1) * MP4C_BANDS / 5; j++)
				if (bands[j] > peak) peak = bands[j];
		int h = live ? 6 + peak * 38 / 255 : rest[i];
		SDL_RenderFillRect(r, &(SDL_Rect){ x + i * 11, cy - h / 2, 6, h });
	}
}

static void lock_song(SDL_Renderer *r, const lock_track *track, bool playing, unsigned phase, int cy, SDL_Color ink)
{
	TTF_Font *title = ui_face_at(44, true), *meta = ui_font(UI_F_META);
	const int room = ZYPEROS_SCREEN_W - 2 * DS_INSET - 70;
	const int tw = ui_text_width(title, track->title);
	const int aw = *track->artist ? ui_text_width(meta, track->artist) + 44 : 0;
	const int x = (ZYPEROS_SCREEN_W - 70 - (tw + aw > room ? room : tw + aw)) / 2;
	const SDL_Color shade = ui_fade((SDL_Color){8, 10, 22, 150}, ink.a / 255.f);

	lock_levels(r, x, cy, playing, ink);
	if (tw + aw > room) {
		char full[288];
		snprintf(full, sizeof full, "%s%s%s", track->title, aw ? " · " : "", track->artist);
		ui_text_marquee(r, title, full, x + 70, ui_cap_y(title, cy), room, phase, ink);
		return;
	}
	if (ink.b > 127) ui_text(r, title, track->title, x + 70, ui_cap_y(title, cy) + 3, -1, shade);
	ui_text(r, title, track->title, x + 70, ui_cap_y(title, cy), -1, ink);
	if (aw) {
		int dot = x + 70 + tw + 22;

		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, ink.a);
		for (int dy = -6; dy <= 6; dy++) {
			int w = 6 - abs(dy);
			SDL_RenderDrawLine(r, dot - w, cy + dy, dot + w, cy + dy);
		}
		if (ink.b > 127) ui_text(r, meta, track->artist, dot + 22, ui_cap_y(meta, cy) + 3, -1, shade);
		ui_text(r, meta, track->artist, dot + 22, ui_cap_y(meta, cy), -1, ink);
	}
}

static int lock_caption(SDL_Renderer *r, const mp4lock *l, const mu_now *mn, int cy, SDL_Color ink)
{
	const bool song = l->music && mn && mn->title[0] && !mn->vw;
	const char *title = song ? mn->title : "", *artist = song ? mn->artist : "";
	const float target = song ? 1 : 0;
	const unsigned now = l->now;
	float alpha = 1;
	int rise = 0;

	if (!caption.ready || strcmp(caption.next.title, title) || strcmp(caption.next.artist, artist)) {
		snprintf(caption.next.title, sizeof caption.next.title, "%s", title);
		snprintf(caption.next.artist, sizeof caption.next.artist, "%s", artist);
		caption.changed = now;
		caption.from = caption.height;
		caption.exit_from = caption.opacity;
		caption.exit_offset = caption.offset;
		caption.changing = caption.ready;
		if (!caption.ready) {
			caption.shown = caption.next;
			caption.height = target;
			caption.since = now;
			caption.ready = true;
		}
	}
	if (caption.changing) {
		const unsigned elapsed = now - caption.changed;
		const float k = ds_turn((float)elapsed / DS_MS_TURN);

		caption.height = caption.from + (target - caption.from) * k;
		if (elapsed < DS_MS_EXIT) {
			const float exit = ds_in((float)elapsed / DS_MS_EXIT);
			alpha = caption.exit_from * (1 - exit);
			rise = caption.exit_offset - (int)lroundf(exit * (18 + caption.exit_offset));
		} else {
			caption.shown = caption.next;
			caption.since = caption.changed + DS_MS_EXIT;
			alpha = ds_out((float)(elapsed - DS_MS_EXIT) / DS_MS_MOVE);
			rise = (int)lroundf((1 - alpha) * 18);
		}
		caption.changing = elapsed < DS_MS_TURN;
		caption.moving |= caption.changing;
	}
	caption.opacity = alpha;
	caption.offset = rise;
	if (caption.shown.title[0])
		lock_song(r, &caption.shown, mn && mn->state == MU_PLAYING, now - caption.since, cy + rise, ui_fade(ink, alpha));
	return (int)lroundf(60 * caption.height);
}

/* Two left-aligned lines beside one ring, centred as a unit. The second
 * line owns the duration, so a different setting never moves the clock. */
static void lock_clock(app *a, const mp4lock *l, const mu_now *mn, const char *seconds, const lock_line *off)
{
	SDL_Renderer *r = a->r;
	TTF_Font *f = ui_font(UI_F_META);
	const int cx = ZYPEROS_SCREEN_W / 2, room = ZYPEROS_SCREEN_W - 2 * DS_INSET - 118;
	int kind, level, top, y, w1, w2, left;
	char instruction[256];
	SDL_Color ink;
	lock_line keys;

	plat_osd_now(&kind, &level);
	top = clock_lock_draw(a, l->now, !off && (!kind || kind == OSDBAR_UNLOCK), &ink);
	/* A shorter grid must still leave the date and clock clear on every
	 * panel. A held POWER bar owns the date slot, so its hint uses the
	 * song slot until the bar leaves. */
	if (top < 324) top = 324;
	if (off && kind && kind != OSDBAR_UNLOCK) {
		lock_line_draw(r, f, off, cx, top, ink);
		y = top + lock_line_h(off);
	} else {
		y = top + lock_caption(r, l, mn, top + 25, ink);
		if (off) lock_line_draw(r, f, off, cx, 14, ink);
	}
	snprintf(instruction, sizeof instruction, T(S_MP4_CLOCK_UNLOCK), "%s", seconds);
	lock_line_lay(f, &keys, instruction, "SELECT", "START", room, 66);
	keys.press[0] = mp4lock_key(l, 0);
	keys.press[1] = mp4lock_key(l, 1);
	w1 = lock_row_width(f, &keys, LOCK_HOLD | LOCK_PAIR);
	w2 = lock_row_width(f, &keys, LOCK_TAIL);
	left = cx + 59 - (w1 > w2 ? w1 : w2) / 2;
	lock_dial(r, left - 68, y + 55, l, ink);
	lock_row(r, f, &keys, LOCK_HOLD | LOCK_PAIR, left + w1 / 2, y, ink);
	lock_row(r, f, &keys, LOCK_TAIL, left + w2 / 2, y + 59, ink);
}

/* Reverse a disappearing hint at its current opacity. The scrim is
 * independent of this envelope, including frames with no hint at all. */
static float reminder_opacity(unsigned now, bool show)
{
	if (!reminder.ready || shot_path) {
		reminder.ready = true;
		reminder.shown = show;
		reminder.opacity = reminder.from = show ? 1 : 0;
	} else if (show != reminder.shown) {
		reminder.from = reminder.opacity;
		reminder.shown = show;
		reminder.at = now;
	}
	const float target = show ? 1 : 0;
	if (reminder.opacity != target) {
		float k = show ? ds_out((float)(now - reminder.at) / DS_MS_QUICK) :
		                 ds_turn((float)(now - reminder.at) / DS_MS_FADE_OUT);
		reminder.opacity = k >= 1 ? target : reminder.from + (target - reminder.from) * k;
		caption.moving |= k < 1;
	}
	return reminder.opacity;
}

/* Tint every frame, even after the reminder has cleared. Never pause or
 * replace a playing picture and keep the bottom free for subtitles. */
void lock_panel(app *a, const mp4lock *l, const mu_now *mn, bool video, bool show)
{
	SDL_Renderer *r = a->r;
	TTF_Font *f = ui_font(UI_F_META);
	const int cx = ZYPEROS_SCREEN_W / 2, room = ZYPEROS_SCREEN_W - 2 * DS_INSET - 48;
	const bool power = mp4lock_power_hint(l);
	char seconds[16], instruction[256];
	lock_line opening, off;

	caption.moving = mp4lock_moving(l);
	mk_secs(mp4lock_hold(l), i18n_decimal_comma(), seconds, sizeof seconds);
	if (power) lock_line_lay(f, &off, T(S_MP4_HOLD_OFF), "POWER", NULL, room, 60);
	if (!video) {
		reminder.ready = false;
		lock_clock(a, l, mn, seconds, power ? &off : NULL);
		return;
	}
	ui_scrim_k(r, 0, .68f);
	const float op = reminder_opacity(l->now, show);
	if (op <= 0) return;
	snprintf(instruction, sizeof instruction, T(S_MP4_HOLD_UNLOCK), "%s", seconds);
	lock_line_lay(f, &opening, instruction, "SELECT", "START", room, 64);
	opening.press[0] = mp4lock_key(l, 0);
	opening.press[1] = mp4lock_key(l, 1);
	const int lines = lock_line_h(&opening) + (power ? 12 + lock_line_h(&off) : 0);
	const int badge = ui_text_width(f, T(S_MP4_LOCKED)) + 72;
	const int width = power && off.widest > opening.widest ? off.widest : opening.widest;
	const bool beside = width + badge + 40 <= room;
	const int pw = (beside ? width + badge + 40 : (width > badge ? width : badge)) + 48;
	const SDL_Rect box = { cx - pw / 2, 100 - (int)lroundf(16 * (1 - op)), pw, lines + 32 + (beside ? 0 : 68) };
	const int x = beside ? box.x + 24 : cx - badge / 2;
	const int mid = beside ? cx + (badge + 40) / 2 : cx, y = box.y + 16 + (beside ? 0 : 68);
	const int badge_y = beside ? box.y + box.h / 2 : box.y + 46;

	lock_box_draw(r, &box, (Uint8)lroundf(255 * op));
	lock_mark(r, x + 32, badge_y, ui_col(theme()->accent_ink, (Uint8)lroundf(255 * op)));
	ui_text(r, f, T(S_MP4_LOCKED), x + 72, ui_cap_y(f, badge_y), -1, ui_fade(UI_TEXT, op));
	lock_line_draw(r, f, &opening, mid, y, ui_fade(UI_TEXT, op));
	if (power) lock_line_draw(r, f, &off, mid, y + lock_line_h(&opening) + 12, ui_fade(UI_TEXT_SOFT, op));
}

/* The lock polls MP4 for the next song and for video frames. */
static void live_hold(bool locked)
{
	/* The player look rests. Only the lock's own lit song line leases bands. */
	npl_still(locked);
	vplay_still();
	if (locked) return;
	mp4c_video_show(false);
	mp4_input_reset();
}

/* A video playing keeps the screen lit: what it was locked to watch. Paused
 * it is a still picture, and the screen goes dark as over music. */
static bool live_poll(void)
{
	mp4_screen_poll();
	return mp4c_video_page() && vplay_plays();
}

/* Pictures are decoded only while somebody looks at them: none while the
 * screen is dark */
static bool live_changed(app *a, bool shown)
{
	bool video = mp4c_video_page() && shown;

	mp4c_video_show(video);
	return video && mp4v_update(a->r);
}

static void live_draw(app *a)
{
	np_draw_video(a, mp4c_now(), 0, 1);
}

static const mk_live MP4_LIVE = { live_hold, live_poll, live_changed, live_draw, mp4_power };

const mk_live *mp4_live(void)
{
	const mu_state st = mp4c_now()->state;

	return mp4_up() && (st == MU_PLAYING || st == MU_PAUSED) ? &MP4_LIVE : NULL;
}

/* Locked, until SELECT and START are held, or Auto Off. See above. */
void mp4_locked(app *a)
{
	mk_lock_live(a, &MP4_LIVE);
}

/* Every MP4 page opens the same menu. A rescan invalidates album indexes,
 * so MP4_REBUILT unwinds to Home before another frame can use them. */
static int g_np_depth;                   /* Now Playing is open, under whatever is */
/* Where the menu is open, for its rows (sys_menu_mp4_rows) */
static sm_mp4_place g_menu_place = SMP_SHELF;

/* A panel of MP4's own over one of its screens: a video's Subtitles and
 * Episodes, the Lock panel. MENU inside it closes it, and only it, as
 * MENU closes MP4's menu (mp4_menu): the word "every screen is closing"
 * that MENU leaves (g_menu_closing) is taken back here, and the screen under
 * the panel comes back as after B. Left standing, it made every later panel
 * of MP4 close the moment it opened, until MP4's menu or MP4's end cleared
 * it. True when MENU closed the panel. */
bool mp4_panel_run(app *a, const menu_style *st, menu_build_fn build, menu_key_fn key, void *ctx)
{
	bool by_menu;

	menu_run(a, st, build, key, ctx);
	by_menu = g_menu_closing;
	g_menu_closing = false;
	if (by_menu) panel_return();
	return by_menu;
}

static void np_video_under(app *a, void *ctx);

static bool np_video_up(void) { return g_np_depth > 0 && mp4c_video_page(); }

sm_mp4_place mp4_menu_place(void) { return g_menu_place; }

mp4_exit mp4_menu(app *a, sm_mp4_place place)
{
	unsigned gen = g_mp4_gen;
	bool by_menu;
	void (*const base_page)(app *, void *) = g_base_page;
	void *const base_ctx = g_base_ctx;

	/* A video's stands over its picture, as its Details do */
	if (np_video_up()) { g_base_page = np_video_under; g_base_ctx = NULL; }
	g_menu_place = place;
	zyperos_menu_for(a, SCREEN_GAMES);
	g_menu_place = SMP_SHELF;
	g_base_page = base_page;
	g_base_ctx = base_ctx;
	/* MENU inside it closed it, and only it: MP4 is still up, and may itself
	 * be over a menu SELECT opened it from, which has to stay open. So the
	 * screen under it comes back as after B. */
	by_menu = g_menu_closing;
	g_menu_closing = false;
	if (by_menu) panel_return();
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	/* Lock Screen closed the menu to lock from the screen underneath. */
	if (g_lock_asked) {
		g_lock_asked = false;
		if (lock_allowed()) mp4_locked(a);
	}
	if (want_quit || !a->running || g_message_stopped) return MP4_CLOSE;
	if (g_quit_asked) {
		g_quit_asked = false;
		if (mp4c_now()->state == MU_PAUSED) mp4_quit();
		return MP4_CLOSE;
	}
	return g_mp4_gen != gen ? MP4_REBUILT : MP4_BACK;
}

/* What the mode will actually play next, for "Next:". Repeat one says so
 * with its mark, and "Next:" naming the same song reads as a mistake. In a
 * book with chapters, the next chapter, until the last. */
static void np_next_name(char *next, size_t n)
{
	const mu_now *mn = mp4c_now();
	const char *nt;

	next[0] = '\0';
	if (mp4c_is_book() && mp4c_chapters() > 1 &&
	    mp4c_chapter_now() + 1 < mp4c_chapters())
		chapter_label(mp4c_chapter_now() + 1, next, n);
	else if ((mp4c_is_book() || mp4c_is_videos() || mp4c_mode() != MUQ_REPEAT_ONE) &&
	         (nt = mp4c_upcoming()))
		mp4c_name_of(nt, next, n);
	(void)mn;
}

/* ---- MP4: video -----------------------------------------------------------
 *
 * A file with a picture plays on the same Now Playing, in one view, as a
 * phone's or a TV's player does it (2026-11-15; there were two before, a
 * full screen and one with the picture smaller and its controls under it,
 * which Y turned between):
 *
 *   the picture   as wide as the screen at 16:9, under the header's band
 *                 (the clock, the title, the marks), the same in every
 *                 language: nothing of it is given up for the controls
 *   the controls  over the picture's foot on the theme's surface: the bar
 *                 with the time played and the time left at its two ends,
 *                 and the keys under it, wrapping onto a second row where a
 *                 language needs it, which only makes the band taller. Up
 *                 for hold-controls after any key and for as long as it is
 *                 paused, fading in over quick and out over fade-out; every
 *                 key also does what it does, the first one too. Y shows
 *                 them, or hides them at once
 *   the header    goes and comes with the controls, at the same pace, and
 *                 the ground around the picture goes to pure black with it
 *                 (2026-11-18: when the footer times out while a video
 *                 plays, the top bar goes with it and the ground goes
 *                 pitch black): hidden, there is
 *                 the picture and black, as a TV's player has it. A title
 *                 wider than the header's row slides there, as a long name
 *                 does everywhere (ui_text_marquee), from its start each
 *                 time the header comes back
 *   full screen   with the surround gone, the picture grows to the whole
 *                 screen, its shape kept, black only where its shape is not
 *                 the screen's: a 4:3 film fills the Pixel 2 (2026-11-19:
 *                 the video at full size once the surround is
 *                 gone). Over turn, after the
 *                 surround has gone; back to its box over quick, before
 *                 the surround comes back, so the header never stands over
 *                 the picture. A 16:9 film is the same size either way (its
 *                 box under the header is the screen's middle) and does not
 *                 wait for it
 *   paused        a play disc in the picture's middle (ds_play_disc), the
 *                 bar's fill faded
 *
 * The picture itself is the GPU's: the daemon's newest frame uploaded as YUV
 * (src/mp4video.c) and drawn UNDER the screen at the panel's own resolution
 * (plat_video_under), so on the Pixel 2 a 640x360 video is pixel for pixel.
 * The screen is presented when a new frame arrives - the video's own rate,
 * 24 to 30 times a second - and otherwise when the controls change. */

/* The player's column: the margins its words keep, and the header's band
 * the picture starts under */
#define NPV_X 64
#define NPV_Y 96

/* The band: its top to the bar's row (a section), the bar's row, and the
 * row to the keys; all on the 8-unit grid */
#define NPV_BAND_PAD 24
#define NPV_BAR_ROW  32
#define NPV_BAR_GAP  16

/* What the buttons do on Now Playing, listed most needed first: A, B, X,
 * then Y and L1/R1, then the d-pad. The foot is one row in every language
 * (DESIGN.md 12): where the words do not fit it, B's Back leaves, which
 * every screen has, then the last (keyhints_one_row). `kind`: 0 music, 1 a book. On a video
 * Y is Repeat (MP4's MENU > Repeat: Off, One, All), its mark beside the
 * time when it is not Off. */
/* Whether Fill and Fit differ: the picture is not the screen's shape */

int np_video_hints(key_hint *h, bool playing, const char *way, const char *y, int choosing)
{
	int n = 0;

	h[n].key = "B"; h[n++].label = T(S_CONTROLS_BACK);
	if (choosing) {
		h[n].key = "A"; h[n++].label = T(choosing > 1 ? S_MP4_SET_END : S_MP4_SET_START);
		h[n].key = "L2/R2"; h[n++].label = way;
		return n;
	}
	h[n].key = "A"; h[n++].label = playing ? T(S_MP4_HINT_PAUSE) : T(S_MP4_HINT_PLAY);
	h[n].key = "L2/R2"; h[n++].label = way;
	if (y) { h[n].key = "Y"; h[n++].label = y; }
	h[n].key = "X"; h[n++].label = T(S_GAMES_DETAILS);
	return n;
}

int np_hint_list(key_hint *h, bool playing, int kind, int count, bool video)
{
	int n = 0;

	/* The card that names the next episode takes A and B while it is up */
	if (video && vplay_card()) {
		h[n].key = "A"; h[n++].label = T(S_MP4_HINT_PLAY_NEXT);
		h[n].key = "B"; h[n++].label = T(S_KEYHINT_HIDE);
		h[n].key = KEYHINT_LEFT_RIGHT; h[n++].label = T(S_MP4_HINT_SEEK);
		return keyhints_one_row(h, n, ZYPEROS_SCREEN_W - 2 * DS_MARGIN, KEYHINTS_GAP_SPREAD, keyhints_width, "B");
	}
	/* Y: what it makes of the picture; nothing where it is the screen's
	 * shape already */
	if (video)
		return np_video_hints(h, playing, vplay_way_word(), vplay_clip() ? T(mp4c_speed() < 0.99 ? S_MP4_HINT_NORMAL : S_MP4_HINT_SLOW)
		                                  : np_video_fills() ? T(vplay_filled() ? S_MP4_FIT : S_MP4_FILL) : NULL,
		                      !vplay_choosing() ? 0 : vplay_choosing_end() ? 2 : 1);
	h[n].key = "A";  h[n++].label = playing ? T(S_MP4_HINT_PAUSE) : T(S_MP4_HINT_PLAY);
	h[n].key = "B";  h[n++].label = T(S_CONTROLS_BACK);
	/* X is Details on everything (DESIGN.md 11.92, 11.93): a song's, a
	 * video's, or a book's, where the lock is its row */
	h[n].key = "X";  h[n++].label = T(S_GAMES_DETAILS);
	{
		h[n].key = "Y";     h[n++].label = kind == 1 ? T(S_MP4_HINT_SPEED)
		                                  : T(S_MP4_HINT_MODE);
		h[n].key = "L1/R1"; h[n++].label = !mp4c_is_book() ? T(S_MP4_HINT_TRACK)
		                                  : mp4c_chapters() > 1 ? T(S_MP4_HINT_CHAPTER)
		                                                         : T(S_MP4_HINT_FILE);
	}
	h[n].key = KEYHINT_LEFT_RIGHT; h[n++].label = T(S_MP4_HINT_SEEK);
	return keyhints_one_row(h, n, ZYPEROS_SCREEN_W - 2 * DS_MARGIN, KEYHINTS_GAP_SPREAD, keyhints_width, "B");
}

/* The foot of the music view: the hints as the shelves' hints are drawn
 * (page_hint: a glyph and a word), spread from x 64 to 960 on one row
 * (np_hint_list keeps it to one; DESIGN.md 12). `cy` is the last row's middle (0 for a shelf's foot,
 * DS_FOOT_Y, every screen's), `alpha` how much of it shows. */
static void np_hints(SDL_Renderer *r, bool playing, int kind, int count, int cy,
                     bool video, Uint8 alpha)
{
	key_hint h[KEYHINTS_MAX];
	int n = np_hint_list(h, playing, kind, count, video);

	if (!cy) cy = canvas_foot_y();
	keyhints_draw(r, h, n, NPV_X, ZYPEROS_SCREEN_W - NPV_X, cy, KEYHINTS_SPREAD, true, alpha);
}

/* The bar from (x, y), `w` wide, in alpha `a`: its fill faded while paused
 * or stopped */
static void np_video_bar(SDL_Renderer *r, const mu_now *mn, bool plays, int x, int y, int w, Uint8 a)
{
	SDL_Color acc = ui_col(theme()->accent_ink, a);
	double k = mn->len > 0 ? mn->at / mn->len : 0;
	int fill = (int)(w * (k < 0 ? 0 : k > 1 ? 1 : k) + 0.5);

	ds_bar_in(r, &(SDL_Rect){ x, y, w, UI_BAR_H }, fill, ui_col(theme()->track, a),
	          plays ? acc : ui_fade(acc, NP_VIDEO_STANDS));
}

/* The picture under the header, the screen's width at 16:9, and no taller
 * than the room under the header: on a 16:9 canvas the picture is the whole
 * screen's, so under the header it is a little smaller, in the middle */
static SDL_Rect np_video_boxed(void)
{
	const int h = ZYPEROS_SCREEN_W * 9 / 16, room = ZYPEROS_SCREEN_H - NPV_Y;

	return (SDL_Rect){ 0, NPV_Y, ZYPEROS_SCREEN_W, h < room ? h : room };
}

/* The marks in the bar's row: Repeat's, and the subtitles' */
#define NPV_MARKS 2

#define TAPE_FRAME_MS 33     /* a tape's picture moves by itself, 30 times a second */

/* Where the player's parts go, laid out by rules from the canvas and what
 * it holds (np_player_layout): no y is typed. */
typedef struct {
	SDL_Rect pic;      /* the picture's 16:9 box */
	SDL_Rect band;     /* the controls' surface, from the bar's row to the screen's foot */
	SDL_Rect bar;      /* the bar between the two times */
	SDL_Rect t0, t1;   /* the time played, the time left */
	SDL_Rect mark[NPV_MARKS];  /* the marks of what is on, before the time left */
	int keys_cy;       /* the keys' last row's middle */
} np_player;

/* Repeat's mark in the bar's row (MP4's MENU > Repeat): music's marks at
 * music's size, half again the times' line, so repeat one's 1 reads at arm's
 * length as it does beside music's count */
#define NPV_MARK (ui_font_line(UI_F_META) * 3 / 2)

static void np_player_layout(np_player *L, const key_hint *h, int n, const char *t0, const char *t1,
                             int marks)
{
	static ds_flex F;
	TTF_Font *fs = ui_font(UI_F_META);
	int root, band, row, keys, bar, c0, c1 = -1, mk[NPV_MARKS], i;

	/* The picture: the canvas's width at 16:9, under the header's band. It
	 * stands apart: the band floats over its foot and never moves it. */
	L->pic = np_video_boxed();
	/* The band, laid out by rules (src/ds/flex.h) from the screen's foot up:
	 * the keys on every screen's foot, as many rows as their words take,
	 * spread as keyhints_draw spreads them; the bar's row over them, the
	 * time played and the time left at its two ends and the bar between;
	 * and the band as tall as they need, which only grows over the picture */
	root = ds_flex_begin(&F, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H,
	                     &(ds_box){ .dir = DS_COL, .justify = DS_J_END });
	band = ds_flex_add(&F, root, &(ds_box){ .dir = DS_COL, .gap = NPV_BAR_GAP,
	                                        .pad = { NPV_X, NPV_BAND_PAD, NPV_X, DS_FOOT_INSET } });
	row = ds_flex_add(&F, band, &(ds_box){ .dir = DS_ROW, .h = NPV_BAR_ROW, .gap = NPV_BAR_GAP,
	                                       .align = DS_A_CENTER });
	c0 = ds_flex_add(&F, row, &(ds_box){ .w = ui_text_tabular_width(fs, t0), .h = NPV_BAR_ROW });
	bar = ds_flex_add(&F, row, &(ds_box){ .h = UI_BAR_H, .grow = 1 });
	for (i = 0; i < marks; i++) mk[i] = ds_flex_add(&F, row, &(ds_box){ .w = NPV_MARK, .h = NPV_BAR_ROW });
	if (t1[0]) c1 = ds_flex_add(&F, row, &(ds_box){ .w = ui_text_tabular_width(fs, t1), .h = NPV_BAR_ROW });
	keys = ds_flex_add(&F, band, &(ds_box){ .dir = DS_ROW, .wrap = true, .gap = KEYHINTS_GAP_SPREAD,
	                                        .line_gap = KEYHINTS_ROW - DS_HINT_GLYPH });
	for (i = 0; i < n; i++)
		ds_flex_add(&F, keys, &(ds_box){ .w = keyhints_width(h[i].key, h[i].label), .h = DS_HINT_GLYPH });
	if (n == 0) ds_flex_add(&F, keys, &(ds_box){ .h = DS_HINT_GLYPH });
	ds_flex_solve(&F);
	L->band = ds_flex_rect(&F, band);
	L->t0 = ds_flex_rect(&F, c0);
	L->bar = ds_flex_rect(&F, bar);
	L->t1 = c1 >= 0 ? ds_flex_rect(&F, c1)
	                : (SDL_Rect){ ZYPEROS_SCREEN_W - NPV_X, L->t0.y, 0, NPV_BAR_ROW };
	for (i = 0; i < marks; i++) L->mark[i] = ds_flex_rect(&F, mk[i]);
	L->keys_cy = ds_flex_rect(&F, keys).y + ds_flex_rect(&F, keys).h - DS_HINT_GLYPH / 2;
}

/* The video's title in the header's row, between the clock and the marks, in
 * the clock's face: centered when it fits, else sliding in that room on
 * Now Playing's clock (MQ_NP, which the music view keeps and a video does
 * not share a frame with). How long until it moves by itself: 0 while it
 * slides, the rest of a hold at one end, never for one that fits. */
static unsigned np_video_title(SDL_Renderer *r, const char *title, int index)
{
	TTF_Font *fh = page_font(PAGE_ACTION);
	int half = header_half(), room = 2 * half, tw = ui_text_width(fh, title);
	int y = ui_cap_y(fh, TOPBAR_MID);
	unsigned phase;

	if (tw <= room) {
		ui_text(r, fh, title, ZYPEROS_SCREEN_W / 2, y, 0, UI_TEXT);
		return (unsigned)-1;
	}
	phase = mq_phase(MQ_NP, index, (int)strlen(title));
	ui_text_marquee(r, fh, title, ZYPEROS_SCREEN_W / 2 - half, y, room, phase, UI_TEXT);
	return ui_pingpong_wait(tw - room, phase);
}

/* The picture's box `grow` of the way from its place under the header to the
 * whole screen, on the turn curve, and the picture fitted in each */
static SDL_Rect np_video_box(const SDL_Rect *boxed, float grow, SDL_Rect *pic)
{
	SDL_Rect full = { 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H };
	SDL_Rect a = mp4v_fit(*boxed), b = mp4v_fit(full);
	float e = ds_turn(grow);
#define NPV_LERP(p, q) ((int)lroundf((p) + ((q) - (p)) * e))
	if (pic) *pic = (SDL_Rect){ NPV_LERP(a.x, b.x), NPV_LERP(a.y, b.y), NPV_LERP(a.w, b.w), NPV_LERP(a.h, b.h) };
	return (SDL_Rect){ NPV_LERP(boxed->x, full.x), NPV_LERP(boxed->y, full.y),
	                   NPV_LERP(boxed->w, full.w), NPV_LERP(boxed->h, full.h) };
#undef NPV_LERP
}

/* The picture of the video the queue is on: none while it opens, when the
 * frames still have the one before it. The same video again goes on over the
 * last picture of its round before. */
static SDL_Texture *np_video_texture(SDL_Rect *src)
{
	SDL_Texture *tex = mp4c_named() ? mp4v_texture_of(src, mp4c_play_id()) : NULL;

	return tex || !mp4c_round_of() ? tex : mp4v_texture_of(src, mp4c_round_of());
}

/* Since when the screen has waited for that picture, 0 while it does not */
static unsigned g_np_wait_ms;

#define NPV_RING_MS 50           /* the ring's next step (ds_wait_ring) */

/* The first picture on its way, as `tex` says it is not here, or a server's
 * video with no more of it here: the ring, once it has taken **hold-load**, so
 * one that comes soon is never announced. None for a video that is paused,
 * that nothing here decodes, or whose pictures a panel over it has stopped. In
 * the middle of `box`; when it moves on. */
static unsigned np_video_ring(SDL_Renderer *r, const SDL_Rect *box, bool plays, const SDL_Texture *tex)
{
	const unsigned now = plat_now_ms();
	unsigned waited = farplay_waits();

	if ((tex && !waited) || !plays || !mp4c_video_asked() || (mp4c_named() && mp4v_trouble(NULL, 0, NULL) == MPF_NO_PICTURE)) {
		g_np_wait_ms = 0;
		return (unsigned)-1;
	}
	if (waited && (tex || !g_np_wait_ms)) g_np_wait_ms = now - waited;
	else if (!g_np_wait_ms) g_np_wait_ms = now | 1;
	waited = now - g_np_wait_ms;
	if ((int)waited < DS_MS_HOLD_LOAD) return DS_MS_HOLD_LOAD - ((int)waited > 0 ? waited : 0);
	ds_wait_ring(r, box->x + box->w / 2, box->y + box->h / 2, now);
	vplay_side_waits(r, box->x + box->w / 2, box->y + box->h / 2);
	return NPV_RING_MS;
}

bool np_video_fills(void)
{
	SDL_Rect full = { 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H }, fit = mp4v_fit(full);

	return !np_video_texture(NULL) || !SDL_RectEquals(&fit, &full);
}

unsigned np_video_head(SDL_Renderer *r, const char *title, int index, float fill, int y)
{
	const SDL_Rect at = { 0, y, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H };
	unsigned wait;

	SDL_RenderSetViewport(r, &at);
	ui_round_rect(r, &(SDL_Rect){ 0, 0, ZYPEROS_SCREEN_W, NPV_Y }, 0,
	              ui_col(theme()->surface, (Uint8)(255 * fill * NP_VIDEO_BAND)));
	draw_topbar(r, theme_index(), UI_TEXT_SOFT, true);
	wait = np_video_title(r, title, index);
	SDL_RenderSetViewport(r, NULL);
	return wait;
}

void np_video_foot(np_foot *f, const key_hint *h, int n)
{
	np_player L;

	np_player_layout(&L, h, n, "", "", 0);
	*f = (np_foot){ .band = L.band, .row = { L.t0.x, L.t0.y, L.t1.x - L.t0.x, L.t0.h }, .keys_cy = L.keys_cy, .head = NPV_Y, .gap = NPV_BAR_GAP };
}

bool np_video_grows(void)
{
	SDL_Rect a, b, boxed = np_video_boxed();

	/* Over the whole screen already; a recording is never filled */
	if (np_video_fills() && vplay_filled() && !vplay_clip()) return false;
	np_video_box(&boxed, 0, &a);
	np_video_box(&boxed, 1, &b);
	return !SDL_RectEquals(&a, &b);
}

/* A picture format's name as people know it, from FFmpeg's short one */
static void np_format_name(const char *ff, char *out, size_t n)
{
	static const struct { const char *ff, *name; } NAMES[] = {
		{ "h264", "H.264" }, { "hevc", "HEVC" }, { "av1", "AV1" }, { "vp8", "VP8" },
		{ "vp9", "VP9" }, { "mpeg4", "MPEG-4" }, { "mpeg2video", "MPEG-2" },
		{ "mpeg1video", "MPEG-1" }, { "prores", "ProRes" }, { "vc1", "VC-1" },
		{ "wmv3", "WMV" }, { "theora", "Theora" }, { "mjpeg", "Motion JPEG" },
	};
	size_t i;

	for (i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++)
		if (!strcmp(ff, NAMES[i].ff)) { snprintf(out, n, "%s", NAMES[i].name); return; }
	for (i = 0; i + 1 < n && ff[i]; i++) out[i] = (char)toupper((unsigned char)ff[i]);
	if (n) out[i] = 0;
}

/* What the daemon says of a picture this handheld cannot carry, on a toast
 * (11.7) at the picture's foot, just over the band: what it means, on one
 * line or two balanced, over what the video is ("AV1 · 1920x1080 · 60 fps").
 * Too big (MPF_TOO_BIG) it comes and goes with the controls at `al`; with no
 * picture at all (MPF_NO_PICTURE) it stands whole in the black, so the screen
 * is never only black. */
void np_video_notice(SDL_Renderer *r, const SDL_Rect *band, const mu_now *mn, Uint8 al)
{
	char ff[16], name[24], head[96];
	unsigned milli = 0;
	size_t at = 0;
	int trouble = mp4v_trouble(ff, sizeof ff, &milli);

	if (trouble == MPF_FINE) return;
	if (trouble == MPF_NO_PICTURE) al = 255;
	if (al == 0) return;
	np_format_name(ff[0] ? ff : "?", name, sizeof name);
	text_addf(head, sizeof head, &at, "%s", name);
	if (mn->vw > 0 && mn->vh > 0)
		text_addf(head, sizeof head, &at, " · %dx%d", mn->vw, mn->vh);
	if (milli > 0 && milli < 1000000) {
		double fps = milli / 1000.0;

		text_addf(head, sizeof head, &at, fabs(fps - round(fps)) < 0.01 ? " · %.0f fps" : " · %.2f fps", fps);
	}
	hometoast_lay(r, &(notice){ .head = trouble == MPF_TOO_BIG ? T(S_MP4_TOO_BIG) : T(S_MP4_NO_PICTURE),
	                            .body = head, .art = TOASTART_TV, .whole = true,
	                            .tone = trouble == MPF_TOO_BIG ? TOAST_WARNING : TOAST_FAILED },
	              al / 255.0f, band->y - DS_INSET);
}

/* One frame of the video, the controls and the header at `k` (0 hidden, 1
 * shown), the ground around the picture the theme's at 1 and black at 0, and
 * the picture `grow` of the way to the whole screen (drawn only with the
 * header gone, k 0). The run loop keeps the controls up while paused; the
 * lock draws them hidden and the picture whole, since no key they name does
 * anything while it is locked. When the frame changes by itself, the title's
 * slide: 0 while it moves. */
unsigned np_draw_video(app *a, const mu_now *mn, float k, float grow)
{
	SDL_Renderer *r = a->r;
	SDL_Rect src = { 0, 0, 0, 0 };
	SDL_Texture *tex = np_video_texture(&src);
	TTF_Font *fs = ui_font(UI_F_META);
	ds_rgb g = theme()->ground;
	SDL_Color soft = UI_TEXT_SOFT, bg;
	key_hint h[KEYHINTS_MAX];
	char t0[16], t1[48], left[16];
	np_player L;
	SDL_Rect pic, box;
	unsigned wait = (unsigned)-1, ring;
	int n, i, mark[NPV_MARKS], marks = 0;
	const bool plays = vplay_plays();
	const float fill = np_video_fills() ? vplay_fill() : 0;
	Uint8 al;

	if (vplay_side_secret()) private_mark();
	k = k < 0 ? 0 : k > 1 ? 1 : k;
	al = (Uint8)(255 * k + 0.5f);
	/* The ground: the theme's with the controls, and pure black without, the
	 * one eased to the other as they come and go (2026-11-18) */
	bg = (SDL_Color){ (Uint8)(g.r * k + 0.5f), (Uint8)(g.g * k + 0.5f), (Uint8)(g.b * k + 0.5f), 255 };
	n = np_hint_list(h, plays, 0, mn->count, true);
	mmss(t0, sizeof t0, mn->at);
	t1[0] = 0;
	if (mn->len > 0) {
		mmss(left, sizeof left, mn->len > mn->at ? mn->len - mn->at : 0);
		snprintf(t1, sizeof t1, "-%s", left);
		/* As a book says its own, where it is not the file's */
		if (fabs(mp4c_speed() - 1.0) > 0.01) snprintf(t1, sizeof t1, "%gx \xc2\xb7 -%s", mp4c_speed(), left);
	}
	/* Repeat's mark (MP4's MENU > Repeat), music's own, when it is not Off,
	 * and the subtitles' when they are on */
	if (MP4_MODES[mp4c_video_mode()].glyph >= 0) mark[marks++] = MP4_MODES[mp4c_video_mode()].glyph;
	if (vidsubs_on() >= 0) mark[marks++] = UI_GLYPH_CAPTIONS;
	np_player_layout(&L, h, n, t0, t1, marks);

	/* The header stands over the box's band: the picture grows only once
	 * it has gone (the run loop's order; held here too) */
	if (al > 0) grow = 0;
	box = np_video_box(&L.pic, grow < 0 ? 0 : grow > 1 ? 1 : grow, &pic);
	if (!tex) pic = box;             /* no shape of its own yet */
	/* From its place to the whole screen, its sides cut to that shape */
	if (fill > 0) {
		pic = (SDL_Rect){ (int)lroundf(pic.x * (1 - fill)), (int)lroundf(pic.y * (1 - fill)),
		                  (int)lroundf(pic.w + (ZYPEROS_SCREEN_W - pic.w) * fill),
		                  (int)lroundf(pic.h + (ZYPEROS_SCREEN_H - pic.h) * fill) };
		if (tex) mp4v_cut(&pic, &src);
	}
	if (vplay_tape(r, mn, k, &pic, tex ? &src : NULL)) {
		/* Its controls are on the tape; what is said, and what comes up over
		 * a film by itself, stay over it */
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
		vplay_said(a, &pic, L.band.y, k);
		np_video_ring(r, &pic, plays, tex);
		if (mp4c_named()) np_video_notice(r, &L.band, mn, al);
		vplay_draw(a, L.band.y, k);
		return TAPE_FRAME_MS;
	}
	plat_video_under(tex, &src, &pic, bg);
	ui_fit_frame();   /* the picture covers what was drawn (the host's fit check) */
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	/* Before the first picture: its box, empty, so nothing jumps, or with
	 * the still that Album has of it. */
	if (!tex) {
		ui_round_rect(r, &box, 0, (SDL_Color){ 0, 0, 0, 255 });
		vplay_side_still(r, &box);
	}

	/* The home's header, as on every MP4 screen (2026-11-09): the clock at
	 * the left, the marks at the right, and the title between them. It goes
	 * with the controls: above the picture's box there is only the ground,
	 * so the ground laid over it at what is gone of `k` fades all of it as
	 * one, on every device (over the Pixel 2's clear screen too: the blend
	 * is the same there, premultiplied), and hidden it is not drawn. */
	if (al > 0 && fill > 0) {
		/* Down from the screen's top edge as the controls come */
		wait = np_video_head(r, vplay_title(mn), mn->index, fill, -(int)lroundf((1 - k) * NPV_Y));
	} else if (al > 0) {
		draw_topbar(r, theme_index(), UI_TEXT_SOFT, true);
		wait = np_video_title(r, vplay_title(mn), mn->index);
		if (al < 255)
			ui_round_rect(r, &(SDL_Rect){ 0, 0, ZYPEROS_SCREEN_W, L.pic.y }, 0,
			              (SDL_Color){ bg.r, bg.g, bg.b, (Uint8)(255 - al) });
	}

	/* What is said, under everything else that is over the picture */
	vplay_said(a, &pic, L.band.y, k);
	ring = np_video_ring(r, &pic, plays, tex);
	if (ring < wait) wait = ring;
	if (!plays && mp4c_winding() == 0 && !vplay_choosing() && !vplay_is_stepped()) {
		const int d = NP_VIDEO_DISC;

		ds_play_disc(r, pic.x + (pic.w - d) / 2, pic.y + (pic.h - d) / 2, d, 255);
	}
	/* Until the file is open the daemon's word is of the one before */
	if (mp4c_named()) np_video_notice(r, &L.band, mn, al);
	if (al == 0) {
		vplay_draw(a, L.band.y, 0);
		return wait;
	}
	ui_round_rect(r, &L.band, 0, ui_col(theme()->surface, (Uint8)(al * NP_VIDEO_BAND)));
	soft.a = al;
	np_video_bar(r, mn, plays, L.bar.x, L.bar.y, L.bar.w, al);
	ui_text_tabular(r, fs, t0, L.t0.x, ui_cap_y(fs, L.t0.y + L.t0.h / 2), -1, soft);
	if (t1[0]) ui_text_tabular(r, fs, t1, L.t1.x + L.t1.w, ui_cap_y(fs, L.t1.y + L.t1.h / 2), 1, soft);
	for (i = 0; i < marks; i++)
		ui_glyph_draw(r, (ui_glyph)mark[i], L.mark[i].x + L.mark[i].w / 2, L.mark[i].y + L.mark[i].h / 2, L.mark[i].w,
		              ui_col(theme()->accent_ink, al));
	if (mp4c_winding() != 0) vplay_wind_said(r, L.pic.y);
	else if (!vplay_card() && !vplay_choosing() && !vplay_clip() && !vplay_side_on()) vplay_ways(r, L.pic.y, al, video_is_episode(mp4c_track(mn->index)));
	if (vplay_card()) keyhints_draw(r, h, n, NPV_X, ZYPEROS_SCREEN_W - NPV_X, L.keys_cy, KEYHINTS_SPREAD, true, al);
	else footline_draw(r, h, n, L.keys_cy, al);
	/* The next card over the band, or lower as the band goes */
	vplay_draw(a, L.band.y, k);
	return wait;
}

/* The tape's own click with the voice's sound, on the Cassette look alone
 * (my pick in the Tape Styles lab: a click on A and on a track change, no
 * hiss): heard as UI Sounds are, so Off is silent */
static void tape_click(ds_sound s, bool video)
{
	if (!video && np_look_for() == MP4L_CASSETTE) uisound_play(s);
}

/* MP4_CLOSE for the power button, which leaves MP4 altogether;
 * MP4_BACK for B, which is the album's tracks underneath; MP4_REBUILT when
 * MENU's Rescan Folder replaced the library. MENU otherwise comes back here. */
/* Now Playing as what is under a panel (the song's details) */
static void np_under(app *a, void *ctx)
{
	char next[128];

	(void)ctx;
	np_next_name(next, sizeof next);
	np_draw_now(a, mp4c_now(), next);
}

/* ...and the video, its controls up, still under its details */
static void np_video_under(app *a, void *ctx)
{
	(void)ctx;
	np_draw_video(a, mp4c_now(), 1, 0);
}

/* mp4c_seek_by immediately shows its clamped target. Keep the direction
 * only for a step that actually moved within the current PLAY. */
static void np_seek_key(app *a, in_button b, mp4l_wind *wind)
{
	const int dir = b == IN_LEFT ? -1 : 1;
	const unsigned play = mp4c_play_id();
	const double before = mp4c_now()->at;

	moved_sound(a, b);
	mp4c_seek_by(dir * seek_step(&a->in, b));
	/* A new press can follow a tap before its animation ends. */
	if (a->in.pressed[b]) wind->dir = 0;
	mp4l_disc_seek(wind, play, plat_now_ms(), dir, before, mp4c_now()->at);
}

#define JUMP_S 10                /* L2 and R2 where a video does not wind */

static mp4_exit mp4_now_screen_run(app *a)
{
	mp4l_wind previous = { 0 };
	struct {
		mu_state st;
		int at, len, index, count, mode, chapter, speed;
		int battery_pct;
		bool charging, video;
		char title[128], artist[128], album[128];
		SDL_Texture *tex;
	} shown, drawn;
	bool plays;
	int way, way_drawn = -1;         /* opening or open, and to play or held */
	unsigned due = 0, ctl_until = 0, ctl_at = 0;
	float ctl = 1, ctl_drawn = -1, grow = 0, grow_drawn = -1;
	int trouble_seen = MPF_FINE;
	vw_minute fine = { .index = -1 };
	mp4_exit how = MP4_BACK;

	mq_reset(MQ_NP);
	memset(&drawn, 0, sizeof drawn);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();
	ctl_until = plat_now_ms() + DS_MS_HOLD_CONTROLS;
	ctl_at = plat_now_ms();
	g_np_wait_ms = 0;
	/* An end from before this screen is not one to leave it for, but a video
	 * that would not open may have said so while this one came up */
	mp4c_drop_over();
	vplay_still();

	while (!want_quit && a->running) {
		const mu_now *mn;
		char next[128] = "";
		unsigned now;
		bool touched = false, video, fresh = false, lock = false, over;
		mp4_quicked quick;
		int b, dir;
		mp4l_wind wind = previous;

		/* Only the foreground music screen carries a seek to its next
		 * frame. A panel, menu, lock or video skips that handoff. */
		previous = (mp4l_wind){ 0 };
		mp4_screen_poll();
		cover_answers();
		mn = mp4c_now();
		/* A queue of videos has the video's page from the press on: it is
		 * known to be one long before the file is open and says its size,
		 * and a song's page until then is of nothing that plays */
		video = mp4c_video_page();
		/* A queue of videos played to its end, or stopped there: back to
		 * what is under this, which says what is next */
		if (mp4c_take_over()) {
			if (!vplay_side_on()) { vplay_ended(); break; }
			if (!vplay_side_ended()) break;
		}
		if ((b = vplay_side_stalled(a, np_video_under))) {
			if (g_mp4_gone || !a->running) how = MP4_CLOSE;
			if (b < 0) break;
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			memset(&drawn, 0, sizeof drawn);
			ctl_until = plat_now_ms() + DS_MS_HOLD_CONTROLS;
			continue;
		}
		over = video && vplay_step(plat_now_ms());
		/* Pictures are decoded only while somebody looks at them. A video
		 * that is not open yet has none said, and its sound waits for them. */
		mp4c_video_show(video || (mp4c_is_videos() && mp4c_waiting()));
		mp4_input(a);
		if (!a->running || mp4_display_changed(a)) { how = MP4_CLOSE; break; }
		if (a->in.quit_requested) { a->running = false; how = MP4_CLOSE; break; }
		/* A plug on the USB port asks here too, as at the shelf: a DAC
		 * plugged in to listen gets its question (usb_questions) */
		if (usb_questions(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			redraw_now();
			continue;
		}
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mp4_power(a); how = MP4_CLOSE; break; }
		quick = mp4_quick(a, &how);
		if (quick == MP4Q_LEAVE) break;
		if (quick != MP4Q_NOT) {             /* its song is here already */
			memset(&drawn, 0, sizeof drawn);
			ctl_drawn = -1;
			grow_drawn = -1;
			continue;
		}
		if (select_waits()) touched = true;  /* the frame it keeps is drawn now */
		/* A song, with its pages: not a book, a video or a folder of them */
		const bool music = !video && !mp4c_is_book() && !mp4c_is_videos();

		/* L2 and R2 held rewind a video and run it forward, and the film goes
		 * on as they are let go. MENU with L2 is the lock. Any other key ends
		 * it first: what that opens is over a film that stands or plays. */
		if (video) {
			const bool other = a->in.held[IN_MENU] || a->in.presses > (a->in.pressed[IN_L2] ? 1 : 0) + (a->in.pressed[IN_R2] ? 1 : 0);
			const int d = other ? 0 : (a->in.held[IN_R2] ? 1 : 0) - (a->in.held[IN_L2] ? 1 : 0);

			mp4c_wind(vplay_wind(d, plat_now_ms()));
			if (d) ctl_until = plat_now_ms() + DS_MS_HOLD_CONTROLS;
			if (a->in.presses > 0) vplay_stepped(false);
			/* The ends of the part that loops */
			if (vplay_choosing()) {
				bool took = false;

				for (b = 0; b < IN_COUNT; b++)
					if (a->in.pressed[b] && vplay_choose_key((in_button)b)) took = true;
				if (took) {
					plat_input_flush();
					memset(&a->in, 0, sizeof a->in);
					mp4_input_reset();
					ctl_until = plat_now_ms() + DS_MS_HOLD_CONTROLS;
				}
			}
		}
		if (a->in.pressed[IN_BACK] || mp4_select()) uisound_play(DS_SOUND_BACK);
		if (a->in.pressed[IN_BACK] && video && vplay_card()) vplay_card_hide();
		else if (a->in.pressed[IN_BACK]) break;
		if (mp4_select()) { how = g_mp4_paged ? MP4_BACK : MP4_CLOSE; break; }
		if (a->in.pressed[IN_MENU] && !vplay_side_on()) {
			mp4c_video_show(false);
			how = mp4_menu(a, SMP_NOW);
			if (how != MP4_BACK) break;
			memset(&drawn, 0, sizeof drawn);     /* the menu drew over it */
			continue;
		}

		/* A, and only A. X did the same thing here and pausing in the list,
		 * which made one button mean two things a screen apart; X is Details
		 * now, on every MP4 screen (2026-12-23). */
		if (a->in.pressed[IN_ACCEPT] && video && vplay_card()) { uisound_play(DS_SOUND_ACCEPT); mp4c_next(); }
		else if (a->in.pressed[IN_ACCEPT])  { uisound_play(DS_SOUND_ACCEPT); tape_click(DS_SOUND_TAPE_KEY, video); if (vplay_side_on()) vplay_side_press(); else mp4c_toggle(); }
		/* The mode, on music; on a book, which plays in order whatever the
		 * mode says, its speed; on a video, Fit and Fill (DESIGN.md 11.93),
		 * kept; its Repeat is MENU's */
		/* A song's favorite is a row of its details, as everything that is
		 * done to a row is (X); Y is how it plays */
		if (a->in.pressed[IN_Y]) {
			uisound_play(video && !vplay_clip() && !np_video_fills() ? DS_SOUND_EDGE : DS_SOUND_ACCEPT);
			if (video && vplay_clip()) vplay_slow_turn();
			else if (video)                { if (np_video_fills()) vplay_fill_turn(plat_now_ms()); }
			else if (mp4c_is_book())  book_cycle_speed();
			else { mp4_cycle_mode(); memset(&drawn, 0, sizeof drawn); }
		}
		/* START turns the Player Look, round as MENU's row does, kept at
		 * once (DESIGN.md 11.67); as it is let go, since SELECT with START
		 * locks (mp4_input). A song's alone: a book shows its chapters
		 * and a video its picture whatever the look (np_look_for). */
		if (mp4_start()) {
			if (mp4c_is_book() || mp4c_is_videos() || video) {
				uisound_play(DS_SOUND_DENY);
			} else {
				uisound_play(DS_SOUND_MOVE);
				np_look_set((mp4l_id)((np_look() + 1) % MP4L_COUNT));
				memset(&drawn, 0, sizeof drawn);
			}
		}
		/* L2 and R2 step the style of a look that has several, today the
		 * Cassette's tapes: R2 the next, L2 the one before, round, kept at
		 * once, the pill saying which (DESIGN.md 11.64; my pick in the MP4
		 * Menu lab, 2026-12-23). One press, one style: no repeat. A look
		 * with one style and a book say no; a video winds (above). Not with MENU held,
		 * whose L2 is the lock. L1 and R1 have the track here. */
		if (!video && (a->in.pressed[IN_L2] || a->in.pressed[IN_R2]) && !a->in.held[IN_MENU]) {
			if (music && np_look() == MP4L_CASSETTE) {
				uisound_play(DS_SOUND_MOVE);
				np_tape_set(mp4t_step(np_tape(), a->in.pressed[IN_R2] ? 1 : -1));
				npl_tape_said();
				memset(&drawn, 0, sizeof drawn);
			} else {
				uisound_play(DS_SOUND_DENY);
			}
		}
		/* A song's pages (DESIGN.md 11.92, my picks in the Music Player lab,
		 * 2026-12-22): Lyrics are over the tape, Up from it, Up Next is
		 * under it, Down from it, and X is the song's details. Up and Down stepped the tape's style here (the
		 * Tape Styles lab, 2026-11-23); the style is MENU's Tape Style row
		 * alone now. A book and a video have neither page. */
		if (music && (a->in.pressed[IN_UP] || a->in.pressed[IN_DOWN] || a->in.pressed[IN_X])) {
			mp4_exit got;

			uisound_play(a->in.pressed[IN_X] ? DS_SOUND_ACCEPT : DS_SOUND_MOVE);
			got = a->in.pressed[IN_X] ? music_more_now(a, np_under, NULL)
			    : a->in.pressed[IN_UP] ? music_lyrics(a) : music_up_next(a, true);
			if (got == MP4_REBUILT || (got == MP4_CLOSE && (g_mp4_gone || !a->running))) { how = got; break; }
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			memset(&drawn, 0, sizeof drawn);
			continue;
		}
		/* Up on a video is its subtitles (DESIGN.md 11.93), as it is a
		 * song's words */
		if (vplay_side_on() && (a->in.pressed[IN_UP] || a->in.pressed[IN_DOWN])) {
			uisound_play(DS_SOUND_EDGE);
		} else if (video && a->in.pressed[IN_UP]) {
			uisound_play(vidsubs_n() ? DS_SOUND_MOVE : DS_SOUND_DENY);
			mp4c_video_show(false);
			vplay_subs(a, np_video_under);
			if (g_mp4_gone || !a->running) { how = MP4_CLOSE; break; }
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			memset(&drawn, 0, sizeof drawn);
			ctl_until = plat_now_ms() + DS_MS_HOLD_CONTROLS;
		}
		/* Down is the season's episodes, as it is what plays next on a
		 * song; a film has none */
		if (vplay_side_on()) {
			/* said above */
		} else if (video && a->in.pressed[IN_DOWN] && !video_is_episode(mp4c_track(mn->index))) {
			uisound_play(DS_SOUND_EDGE);
		} else if (video && a->in.pressed[IN_DOWN]) {
			uisound_play(DS_SOUND_MOVE);
			mp4c_video_show(false);
			vplay_episodes(a, np_video_under);
			if (g_mp4_gone || !a->running) { how = MP4_CLOSE; break; }
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			memset(&drawn, 0, sizeof drawn);
			ctl_until = plat_now_ms() + DS_MS_HOLD_CONTROLS;
		}
		/* A video's X is its Details (DESIGN.md 11.93), the picture still
		 * under it and its sound going on, as under MENU */
		if (video && (a->in.pressed[IN_X] || (a->in.pressed[IN_MENU] && vplay_side_on()))) {
			uisound_play(DS_SOUND_ACCEPT);
			mp4c_video_show(false);
			lock = vplay_more(a, np_video_under);
			if (g_mp4_gone || !a->running) { how = MP4_CLOSE; break; }
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			memset(&drawn, 0, sizeof drawn);
			ctl_until = plat_now_ms() + DS_MS_HOLD_CONTROLS;
		}
		if (vplay_side_on()) {
			if ((a->in.pressed[IN_L1] || a->in.pressed[IN_R1]) && vplay_side_step(a->in.pressed[IN_L1] ? -1 : 1)) break;
		} else {
			if (in_repeat(&a->in, IN_L1)) {
				wind.dir = 0;
				moved_sound(a, IN_L1); tape_click(DS_SOUND_TAPE_WIND, video); mp4c_prev();
			}
			if (in_repeat(&a->in, IN_R1)) {
				wind.dir = 0;
				moved_sound(a, IN_R1); tape_click(DS_SOUND_TAPE_WIND, video); mp4c_next();
			}
		}
		/* Once for all three: a held button's second read in a step is false */
		const bool to_left = in_repeat(&a->in, IN_LEFT), to_right = in_repeat(&a->in, IN_RIGHT);

		if (video && vplay_clip() && mp4c_named() && mn->state == MU_PAUSED && !vplay_choosing()) {
			/* A clip that stands: a picture at a time */
			if (to_left != to_right) { mp4c_step(to_right ? 1 : -1); vplay_stepped(true); }
		} else if (video && vplay_choosing()) {
			/* A second a press as a loop's ends are found; L2 and R2 are its long way */
			if (to_left)  { moved_sound(a, IN_LEFT); mp4c_seek_by(-1); }
			if (to_right) { moved_sound(a, IN_RIGHT); mp4c_seek_by(1); }
		} else {
			if (to_left) np_seek_key(a, IN_LEFT, &wind);
			if (to_right) np_seek_key(a, IN_RIGHT, &wind);
		}
		if (video && vplay_jumps() && !a->in.held[IN_MENU]) {
			if (in_repeat(&a->in, IN_L2)) { moved_sound(a, IN_L2); mp4c_seek_by(-JUMP_S); }
			if (in_repeat(&a->in, IN_R2)) { moved_sound(a, IN_R2); mp4c_seek_by(JUMP_S); }
		}
		/* X: a song's and a video's Details above; a book's here, with the
		 * lock in it */
		if (lock || (music || video ? mp4_keys_chord(a) : keys_more(a, np_under))) {
			g_mp4_keys_panel = false;
			mp4_locked(a);
			if (!a->running || g_mp4_gone) { how = MP4_CLOSE; break; }
			memset(&drawn, 0, sizeof drawn);   /* the screen is back: draw it */
			ctl_drawn = -1;
			grow_drawn = -1;
			continue;
		}
		if (g_mp4_keys_panel) {
			g_mp4_keys_panel = false;
			if (!a->running || g_mp4_gone) { how = MP4_CLOSE; break; }
			memset(&drawn, 0, sizeof drawn);   /* the panel is gone: the screen again */
			ctl_drawn = -1;
			grow_drawn = -1;
			continue;
		}

		for (b = 0; b < IN_COUNT && !touched; b++)
			touched = a->in.pressed[b] || a->in.down[b];
		/* A new theme is a change like any other here: every pixel of it. */
		if (tick_theme(a)) touched = true;
		now = plat_now_ms();

		if (video) {
			/* The controls: up for hold-controls after any press, and for
			 * as long as it is paused; in over quick, out over fade-out.
			 * The picture grows to the whole screen over turn once they
			 * have gone, and is back in its box, over quick, before they
			 * come again; a picture that does not grow waits for nothing. */
			float dt;
			bool want, grows;
			int tr;

			fresh = mp4v_update(a->r);
			/* The daemon finding the file too big for this CPU: the
			 * controls come up as on a key, so the notice with them is
			 * read; it, or no picture at all, drawn as it changes */
			tr = mp4c_named() ? mp4v_trouble(NULL, 0, NULL) : trouble_seen;
			if (tr != trouble_seen) {
				if (tr == MPF_TOO_BIG) ctl_until = now + DS_MS_HOLD_CONTROLS;
				trouble_seen = tr;
				ctl_drawn = -1;
				if (tr == MPF_TOO_BIG) vidstate_judged(mp4c_path(), true);
			}
			/* Played on for a minute with its pictures kept up: not too
			 * big here, whatever was said of one like it */
			if (vw_minute_passed(&fine, tr == MPF_FINE && mn->state == MU_PLAYING && fabs(mp4c_speed() - 1.0) <= 0.01,
			                     mn->index, mp4c_video_shown(), now))
				vidstate_judged(mp4c_path(), false);
			/* Any key shows them and does what it does, but the volume's
			 * and the brightness's: their bar comes alone, over the picture */
			for (b = 0; b < IN_COUNT; b++)
				if (a->in.pressed[b] && b != IN_VOLUP && b != IN_VOLDN &&
				    b != IN_BRIGHTUP && b != IN_BRIGHTDN) { ctl_until = now + DS_MS_HOLD_CONTROLS; break; }
			plays = vplay_plays();
			way = plays | mp4c_named() << 1;
			want = !plays || (int)(ctl_until - now) > 0;
			grows = np_video_grows();
			dt = (float)(now - ctl_at);
			if (want) {
				if (grows && grow > 0) grow = grow - dt / DS_MS_QUICK > 0 ? grow - dt / DS_MS_QUICK : 0;
				else { grow = 0; ctl = ctl + dt / DS_MS_QUICK < 1 ? ctl + dt / DS_MS_QUICK : 1; }
			} else if (ctl > 0) {
				ctl = ctl - dt / DS_MS_FADE_OUT > 0 ? ctl - dt / DS_MS_FADE_OUT : 0;
			} else {
				grow = !grows ? 1 : grow + dt / DS_MS_TURN < 1 ? grow + dt / DS_MS_TURN : 1;
			}
			ctl_at = now;
			if (fresh || touched || over || ctl != ctl_drawn || grow != grow_drawn ||
			    drawn.at != (int)(mn->at + 0.5) ||
			    drawn.st != mn->state || way != way_drawn || !drawn.video || (int)(now - due) >= 0) {
				Uint32 osd;
				unsigned wait;

				/* The header coming back: its title reads from the start */
				if (ctl > 0 && ctl_drawn == 0) mq_reset(MQ_NP);
				wait = np_draw_video(a, mn, ctl, grow);
#ifdef ZYPEROS_DESK
				desk_note_focus(T(S_MP4_LIB_NOW), -1, mn->title);
#endif
				plat_draw_osd(a->r);
				osd = plat_osd_until();
				plat_present();
				ctl_drawn = ctl;
				grow_drawn = grow;
				memset(&drawn, 0, sizeof drawn);
				drawn.video = true;
				drawn.at = (int)(mn->at + 0.5);
				drawn.st = mn->state;
				way_drawn = way;
				/* A sliding title is drawn as it moves, paused too, when no
				 * new picture would; its holds are slept through */
				due = now + (wait < 1000 ? wait : 1000);
				if (osd != UINT32_MAX && (int)(osd - due) < 0) due = osd;
			}
			/* A frame is due every 33 to 42 ms; looking every 4 catches it
			 * within a few, which LEAD in src/mp4d/vid.c allows for. */
			SDL_Delay(4);
			continue;
		}

		/* The queue's track, not mp4c_path: that goes blank when an album
		 * ends, and the screen should still show the album that just did. */
		np_cover(a, ml_album_of(&g_mp4, mp4c_track(mn->index)), mp4c_track(mn->index));
		np_next_name(next, sizeof next);

		/* Drawn when what it shows has changed, not every pass. This is the
		 * screen left open for the length of an album, and a present a frame
		 * for forty minutes of one still picture is battery spent on nothing.
		 * The clock is kept in whole seconds, which is all it shows. */
		memset(&shown, 0, sizeof shown);
		shown.st = mn->state;
		shown.at = (int)(mn->at + 0.5);
		shown.len = (int)(mn->len + 0.5);
		shown.index = mn->index;
		shown.count = mn->count;
		memcpy(shown.title, mn->title, sizeof shown.title);
		memcpy(shown.artist, mn->artist, sizeof shown.artist);
		memcpy(shown.album, mn->album, sizeof shown.album);
		shown.tex = g_np.tex;
		shown.mode = mp4c_is_book() ? -1 : (int)mp4c_mode();
		shown.chapter = mp4c_chapter_now();
		shown.speed = (int)(mp4c_speed() * 100 + 0.5);
		/* Now Playing has its own draw clock, separate from g_redraw_at.
		 * Include the battery even when paused and no playback time moves. */
		if (!battery_now(&shown.battery_pct, &shown.charging)) shown.battery_pct = -1;

		dir = mp4l_disc_wind(&wind, music && np_look() == MP4L_VINYL ? mp4c_play_id() : 0, now,
		                      a->in.down[IN_LEFT], a->in.down[IN_RIGHT]);
		previous = wind;
		if (dir || touched || memcmp(&shown, &drawn, sizeof shown) || (int)(now - due) >= 0) {
			unsigned wait = dir ? npl_draw_wind(a, mn, &wind) : np_draw_now(a, mn, next);
			Uint32 osd;

#ifdef ZYPEROS_DESK
			/* For tools/desk's `state`: this screen is in front, with no
			 * rows, and the song it shows */
			desk_note_focus(T(S_MP4_LIB_NOW), -1, mn->title);
#endif
			/* A song's two pages, said in the top bar's middle: the d-pad's
			 * up and down, Lyrics over the tape and Up Next under it */
			if (music) {
				char words[120];
				int w;

				snprintf(words, sizeof words, "%s \xc2\xb7 %s", T(S_MP4_LYRICS), T(S_MP4_UP_NEXT));
				w = page_hint_width("^ v", words, false);
				page_hint_fade(a->r, "^ v", words, (ZYPEROS_SCREEN_W - w) / 2, DS_MARGIN, false, false, 255);
			}
			/* What a press said ("Added to Favorites"), while it is up */
			if (hometoast_on()) wait = 0;

			/* Asked after the draw, which is what retires a line whose
			 * time is up - asked before, it names a moment already past. */
			plat_draw_osd(a->r);
			osd = plat_osd_until();
			plat_present();
			drawn = shown;
			/* At least once a second whatever happens, which is also how
			 * often the clock changes. The volume line needs one more frame
			 * at the moment it is due to go. */
			due = now + (wait < 1000 ? wait : 1000);
			if (osd != UINT32_MAX && (int)(osd - due) < 0) due = osd;
			/* A look moving draws every frame, paced by the panel: a sleep
			 * on top of the present's wait would halve it (ui_frame_rest) */
			if (wait == 0) ui_frame_rest(16);
			else SDL_Delay(8);
		} else {
			SDL_Delay(16);
		}
	}

	mp4c_wind(0);
	mp4c_video_show(false);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return how;
}

/* Now Playing, counted while it is open, so MENU's Shuffle All knows to
 * carry on in it rather than open another on top (mp4_menu). */
mp4_exit mp4_now_screen(app *a)
{
	mp4_exit how;

	g_np_depth++;
	how = mp4_now_screen_run(a);
	g_np_depth--;
	return how;
}
