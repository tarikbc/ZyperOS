/* SPDX-License-Identifier: GPL-3.0-only */
/* What MP4's player has over a video (src/video_player.h) */
#include "video_player.h"
#include "cliptrim.h"

#include "albumgrid.h"
#include "cheevos.h"
#include "db.h"
#include "ds/caption.h"
#include "ds/mark.h"
#include "farplay.h"
#include "farvid.h"
#include "hometoast.h"
#include "menu_runner.h"
#include "mp4_screen.h"
#include "mp4c.h"
#include "mp4thumb.h"
#include "mp4video.h"
#include "mpage.h"
#include "music_screen.h"
#include "nextcard.h"
#include "nowplaying_screen.h"
#include "panel.h"
#include "ui.h"
#include "video_screen.h"
#include "vidplace.h"
#include "vidstate.h"
#include "vidsubs.h"
#include "vidtape.h"
#include "shotname.h"
#include "uisound.h"

#include <math.h>

/* ---- Fit and Fill, and how fast ------------------------------------------------ */

#define FILL "videofill"

static struct { bool read, on, moving; unsigned t0; } g_fill;

bool vplay_filled(void)
{
	if (!g_fill.read) {
		g_fill.read = true;
		g_fill.on = db_get_int(db_dev(), FILL, 0) != 0;
	}
	return g_fill.on;
}

void vplay_fill_turn(unsigned now)
{
	g_fill.on = !vplay_filled();
	g_fill.moving = true;
	g_fill.t0 = now;
	db_set_int(db_dev(), FILL, g_fill.on);
}

float vplay_fill(void)
{
	const float to = vplay_filled() ? 1.0f : 0.0f;
	const unsigned since = plat_now_ms() - g_fill.t0;

	/* The whole of a game's picture, always */
	if (vplay_clip()) return 0;

	if (!g_fill.moving || since >= DS_MS_TURN) return to;
	return fabsf(1.0f - to - ds_turn((float)since / DS_MS_TURN));
}

/* True for each frame of the way, and for the one it ends on */
static bool fill_moves(unsigned now)
{
	const bool was = g_fill.moving;

	if (was && now - g_fill.t0 >= DS_MS_TURN) g_fill.moving = false;
	return was;
}

/* The last a clip's alone, which Y turns to as well */
static const double SPEEDS[] = { 1.0, 1.25, 1.5, 2.0, 0.75, 0.5 };
#define SPEEDS_N ((int)(sizeof SPEEDS / sizeof SPEEDS[0]))

/* By the show's or the film's folder and name: a folder may have many */
static bool speed_key(const char *track, char *out, size_t n)
{
	const int al = track ? ml_album_of(&g_mp4, track) : -1;

	if (al < 0) return false;
	snprintf(out, n, "videospeed.%.*s/%s", g_mp4.albums[al].dir, g_mp4.tracks[g_mp4.albums[al].first].path,
	         g_mp4.albums[al].name);
	return true;
}

static int speed_at(double x)
{
	int i;

	for (i = 0; i < SPEEDS_N; i++)
		if (fabs(SPEEDS[i] - x) < 0.01) return i;
	return 0;
}

double vplay_speed_of(const char *track)
{
	char key[LIB_PATH + 160], val[16];

	if (!speed_key(track, key, sizeof key)) return 1.0;
	db_get_str(db_dev(), key, val, sizeof val, "1");
	return SPEEDS[speed_at(atof(val))];
}

double vplay_speed_after(double x, int d) { return SPEEDS[(speed_at(x) + d + SPEEDS_N) % SPEEDS_N]; }
void vplay_speed_word(double x, char *out, size_t n) { snprintf(out, n, "%gx", SPEEDS[speed_at(x)]); }

static void speed_turn(int dir)
{
	const int n = vplay_clip() ? SPEEDS_N : SPEEDS_N - 1;
	const double x = SPEEDS[(speed_at(mp4c_speed()) + dir + n) % n];
	char key[LIB_PATH + 160], val[16];

	mp4c_set_speed(x);
	/* A clip begins at its own speed each time */
	if (vplay_clip() || !speed_key(mp4c_track(mp4c_now()->index), key, sizeof key)) return;
	snprintf(val, sizeof val, "%.2f", x);
	db_set_str(db_dev(), key, val);
}

/* Over a video a toast has no sound of its own: the film has the ear */
static void say(toast_tone tone, const char *text) { hometoast_sentences(TOASTART_TV, tone, text, true); }

/* ---- L2 and R2, single pictures, and the part that loops --------------------------- */

#define WIND_STEP_MS 1500      /* each doubling of a film's */
#define PART_LEAST   1.0
#define SIDE_START_S 3.0        /* mp4c_prev's */

static struct {
	unsigned wind_t0;
	int      wind_d, wind_of;   /* which way, and the queue's place it began on */
	bool     stepped;
	int      choosing;      /* 0 no, 1 its start, 2 its end */
	bool     trim;          /* for Trim, not for Loop */
	double   from, to;      /* `to` 0: no part */
	int      index;         /* the queue's place it is a part of */
} g_way = { .index = -1 };

/* The one of Album's that is open (vplay_side_open) */
static struct {
	const vplay_side *s;
	vplay_side_end how;
	bool ended;
	double at;              /* where it last was: a server that went quiet ends it there */
	bool away;              /* a shot's: no answer */
	char path[320];
} g_side;

static const vplay_far *far_one(void) { return g_side.s ? g_side.s->far : NULL; }

/* A game's own video, as Album says, or by where the hotkey puts it. A music
 * video is MP4's "clip" (vidstate_clip) and plays as a film does. */
bool vplay_clip(void)
{
	const char *t = mp4c_track(mp4c_now()->index);

	return g_side.s ? g_side.s->clip : t && !strncmp(t, SHOT_DIR "/", sizeof SHOT_DIR);
}

static vt_of tape_of(void) { return vplay_clip() ? VT_OF_RECORDING : VT_OF_FILM; }

bool vplay_plays(void) { return far_one() ? farplay_moves() : mp4c_to_play(); }

/* A key of the player's, or what else stops it for a moment */
static void hold(void)
{
	if (far_one()) farplay_hold();
	else if (mp4c_to_play()) mp4c_toggle();
}

static void go_on(void)
{
	if (far_one()) farplay_go();
	else if (!mp4c_to_play()) mp4c_toggle();
}

void vplay_slow_turn(void) { mp4c_set_speed(fabs(mp4c_speed() - 0.5) < 0.01 ? 1.0 : 0.5); }

double vplay_wind(int d, unsigned now)
{
	int k;

	if (d != g_way.wind_d) { g_way.wind_d = d; g_way.wind_t0 = now; g_way.wind_of = mp4c_now()->index; }
	/* A video that ran out under it: the next plays until it is held anew */
	if (!d || g_way.wind_of != mp4c_now()->index || far_one()) return 0;
	g_way.stepped = false;
	k = vplay_clip() ? 0 : (int)((now - g_way.wind_t0) / WIND_STEP_MS);
	return d * (double)(4 << (k > 3 ? 3 : k));
}

bool vplay_jumps(void) { return far_one() != NULL; }
const char *vplay_way_word(void) { return T(far_one() ? S_MP4_HINT_SEEK : S_HOTKEYS_REWIND); }

void vplay_stepped(bool on) { g_way.stepped = on; }
bool vplay_is_stepped(void) { return g_way.stepped; }

static bool part_on(void) { return g_way.to > 0 && g_way.index == mp4c_now()->index; }

static void part_choose(bool trim)
{
	g_way.choosing = 1;
	g_way.trim = trim;
	g_way.to = 0;
	g_way.index = mp4c_now()->index;
	hold();
}

bool vplay_choosing(void) { return g_way.choosing && g_way.index == mp4c_now()->index; }

bool vplay_choosing_end(void) { return vplay_choosing() && g_way.choosing == 2; }

bool vplay_choose_key(in_button key)
{
	const mu_now *mn = mp4c_now();

	if (!vplay_choosing()) return false;
	if (key == IN_BACK) {
		uisound_play(DS_SOUND_BACK);
		g_way.choosing = 0;
		return true;
	}
	switch (key) {
	case IN_ACCEPT: break;
	/* Those that move it, and those that are no page's */
	case IN_LEFT: case IN_RIGHT: case IN_L2: case IN_R2:
	case IN_SELECT: case IN_START: case IN_POWER: case IN_VOLUP: case IN_VOLDN: case IN_BRIGHTUP: case IN_BRIGHTDN: return false;
	default: return true;
	}
	if (g_way.choosing == 1) {
		uisound_play(DS_SOUND_ACCEPT);
		g_way.from = mn->at;
		g_way.choosing = 2;
		return true;
	}
	if (mn->at < g_way.from + PART_LEAST) {
		uisound_play(DS_SOUND_DENY);
		say(TOAST_WARNING, T(g_way.trim ? S_MP4_TRIM_SHORT : S_MP4_PART_SHORT));
		return true;
	}
	uisound_play(DS_SOUND_ACCEPT);
	g_way.choosing = 0;
	if (g_way.trim) {
		g_side.s->trim(g_side.s->ctx, g_way.from, mn->at);
		go_on();
		return true;
	}
	g_way.to = mn->at;
	/* A part goes round, so the whole of it does not */
	if (mp4c_video_mode() == MUQ_REPEAT_ONE) video_repeat_set(MUQ_IN_ORDER);
	mp4c_seek_by(g_way.from - mn->at);
	go_on();
	return true;
}

/* Each pass: round again at the part's end */
static void part_step(void)
{
	const mu_now *mn = mp4c_now();

	if (g_way.index != mn->index) { g_way.to = 0; g_way.choosing = 0; g_way.index = mn->index; }
	if (part_on() && mn->state == MU_PLAYING && mp4c_winding() == 0 && mp4c_at_live() >= g_way.to) mp4c_seek_by(g_way.from - mn->at);
}

/* Off, all of it, or a part: Whole Video is MENU's Repeat One */
/* One opened from Album has its own: MP4's Repeat is its films' */
static bool loops_whole(void) { return g_side.s ? mp4c_aside_loops() : mp4c_video_mode() == MUQ_REPEAT_ONE; }
static int loop_now(void) { return part_on() ? 2 : loops_whole() ? 1 : 0; }
static void loop_turn(int d, bool *take)
{
	const int to = (loop_now() + d + 3) % 3;

	g_way.to = 0;
	if (g_side.s) mp4c_aside_loop(to == 1);
	else if (to == 1) video_repeat_set(MUQ_REPEAT_ONE);
	else if (mp4c_video_mode() == MUQ_REPEAT_ONE) video_repeat_set(MUQ_IN_ORDER);
	*take = to == 2;
}

bool vplay_tape(SDL_Renderer *r, const mu_now *mn, float k, const SDL_Rect *pic, const SDL_Rect *src)
{
	const bool clip = vplay_clip(), on = part_on(), plays = vplay_plays();
	const double x = mp4c_winding(), at = mp4c_at_live();
	deck_view v = { .ctl = k, .at = at, .len = mn->len, .rate = mp4c_speed(), .title = vplay_title(mn) };

	if (!vidtape_on(tape_of())) return false;
	v.kind = x < 0 ? DECK_REW : x > 0 ? DECK_FF : g_way.choosing == 1 ? DECK_SET_START : g_way.choosing == 2 ? DECK_SET_END
	       : !plays ? (g_way.stepped ? DECK_JOG : DECK_STILL) : clip && v.rate < 0.99 ? DECK_SLOW : DECK_PLAY;
	if (on) { v.from = g_way.from; v.to = g_way.to; }
	else if (g_way.choosing == 2) { v.from = g_way.from; v.to = at > g_way.from ? at : g_way.from + 0.01; }
	v.say[DECK_B] = T(S_CONTROLS_BACK);
	v.say[DECK_SIDES] = T(S_MP4_HINT_SEEK);
	v.say[DECK_L2] = vplay_way_word();
	if (vplay_choosing()) {
		v.say[DECK_A] = T(g_way.choosing == 1 ? S_MP4_SET_START : S_MP4_SET_END);
		v.top = T(g_way.choosing == 1 ? S_TAPE_SET_START : S_TAPE_SET_END);
	} else {
		v.say[DECK_A] = T(plays ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY);
		v.say[DECK_Y] = clip ? T(v.rate < 0.99 ? S_MP4_HINT_NORMAL : S_MP4_HINT_SLOW) : np_video_fills() ? T(vplay_filled() ? S_MP4_FIT : S_MP4_FILL) : "";
		v.say[DECK_X] = T(S_GAMES_DETAILS);
		v.say[DECK_L1] = mn->count > 1 ? T(video_is_episode(mp4c_track(mn->index)) ? S_MP4_HINT_EPISODE : S_MP4_HINT_VIDEO) : clip ? T(S_MP4_HINT_CLIP) : "";
	}
	return vidtape_draw(r, &v, pic, src ? src : &(SDL_Rect){ 0, 0, 0, 0 });
}

void vplay_wind_said(SDL_Renderer *r, int top) { vplay_wind_pill(r, mp4c_winding(), top); }

void vplay_wind_pill(SDL_Renderer *r, double x, int top)
{
	TTF_Font *f = page_font(PAGE_ACTION);
	const int pad = DS_GRID * 2, h = DS_HINT_GLYPH + pad;
	const int gap = DS_GRID, arrows = 2 * DS_MORE_H + gap / 2;
	char said[16];
	SDL_Rect box;
	int ax;

	if (x == 0) return;
	snprintf(said, sizeof said, "%gx", fabs(x));
	box = (SDL_Rect){ ZYPEROS_SCREEN_W - DS_MARGIN - ui_text_width(f, "32x") - arrows - gap - 2 * pad, top + DS_RELATED, 0, h };
	box.w = ZYPEROS_SCREEN_W - DS_MARGIN - box.x;
	ui_round_rect(r, &box, h / 2, ui_col(theme()->surface, 235));
	/* Left of the number the way it goes, which keeps its place as that grows */
	for (ax = 0; ax < 2; ax++) ds_side_mark(r, box.x + pad + (x < 0 ? 0 : DS_MORE_H) + ax * (DS_MORE_H + gap / 2), box.y + h / 2.0f, x < 0, UI_TEXT);
	ui_text(r, f, said, box.x + box.w - pad, ui_cap_y(f, box.y + h / 2), 1, UI_TEXT);
}

/* ---- one video, from Album ------------------------------------------------------- */

bool vplay_side_on(void) { return g_side.s != NULL; }
bool vplay_side_secret(void) { return g_side.s && g_side.s->secret; }
const char *vplay_title(const mu_now *mn) { return g_side.s ? g_side.s->name : mn->title; }

/* One that failed, said by the name the player has for it. A log is sent to
 * others, and what a server's is called is not for them. */
static void failed_say(const char *title)
{
	fprintf(stderr, "mp4: Cannot play %s\n", vplay_side_secret() ? g_side.path : title);
	hometoast_about(TOASTART_TV, TOAST_FAILED, title, T(S_MP4_VID_FAILED), true);
}

/* It is asked for and played, a server's from second `at` */
static bool side_play(double at)
{
	const vplay_far *far = far_one();

	if (!far) snprintf(g_side.path, sizeof g_side.path, "%s", g_side.s->path);
	else if (!far->open(g_side.s->ctx, g_side.path, sizeof g_side.path)) { failed_say(g_side.s->name); return false; }
	g_side.ended = false;
	g_side.at = at;
	if (far) farplay_begin(far->len);
	/* Before it plays: its sound waits for a picture that is looked at */
	mp4c_video_show(true);
	mp4c_aside(g_side.path, at);
	return true;
}

vplay_side_end vplay_side_open(app *a, const vplay_side *s)
{
	mp4_exit how = MP4_BACK;

	/* The place MP4 is at is written before its queue makes way */
	book_keep(true);
	g_side.s = s;
	g_side.how = VSIDE_BACK;
	if (side_play(0)) how = mp4_now_screen(a);
	farplay_end();
	g_side.s = NULL;
	mp4c_aside_end();
	/* After the player has its next word: its reads of this one end by that */
	if (s->far) s->far->close();
	return how == MP4_BACK ? g_side.how : VSIDE_AWAY;
}

bool vplay_side_step(int d)
{
	const mu_now *mn = mp4c_now();

	/* As a film's: some seconds in, back is its own start */
	if (d < 0 && (mn->at > SIDE_START_S || !g_side.s->prev)) {
		g_side.ended = false;
		mp4c_seek_by(-mn->at);
		return false;
	}
	if (d > 0 && !g_side.s->next) { uisound_play(DS_SOUND_EDGE); return false; }
	g_side.how = d < 0 ? VSIDE_PREV : VSIDE_NEXT;
	return true;
}

bool vplay_side_ended(void)
{
	const double len = mp4c_now()->len;

	/* The question is next (vplay_side_stalled) */
	if (far_one() && farvid_now() == FARVID_TIMEOUT) return true;
	/* Opened again it would fail again, and again after that; or what was
	 * here of it played, and its server gives no more */
	if (mp4c_take_failed() || (far_one() && farvid_now() == FARVID_NO)) { failed_say(g_side.s->name); return false; }
	g_side.ended = true;
	mp4c_aside_held(g_side.path, len > 0.1 ? len - 0.1 : 0);
	return true;
}

void vplay_side_press(void)
{
	if (g_side.ended) mp4c_seek_by(-mp4c_now()->at);
	g_side.ended = false;
	if (vplay_plays()) hold();
	else go_on();
}

void vplay_side_still(SDL_Renderer *r, const SDL_Rect *box)
{
	int w = 0, h = 0, fw, fh;

	if (!g_side.s || !g_side.s->still || SDL_QueryTexture(g_side.s->still, NULL, NULL, &w, &h) != 0) return;
	alb_fit(w, h, box->w, box->h, false, &fw, &fh);
	SDL_SetTextureScaleMode(g_side.s->still, SDL_ScaleModeLinear);
	SDL_RenderCopy(r, g_side.s->still, NULL, &(SDL_Rect){ box->x + (box->w - fw) / 2, box->y + (box->h - fh) / 2, fw, fh });
}

void vplay_side_waits(SDL_Renderer *r, int cx, int cy)
{
	TTF_Font *f = ui_font(UI_F_META);
	char who[96];
	int w;

	if (!far_one() || (farvid_now() != FARVID_AWAY && !g_side.away)) return;
	snprintf(who, sizeof who, T(S_SHARE_WAITING_FOR), far_one()->who);
	w = ui_text_width(f, who) + 56;
	ui_round_rect(r, &(SDL_Rect){ cx - w / 2, cy + 72, w, 68 }, 18, ui_col(theme()->surface, 237));
	ui_text(r, f, who, cx, ui_cap_y(f, cy + 72 + 34), 0, UI_TEXT);
}

typedef struct {
	void (*under)(app *a, void *ctx);
	char heading[320];
	menu_style st;
	bool again;
} stalled_ctx;

static int stalled_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	(void)max;
	*heading = ((stalled_ctx *)ctx)->heading;
	rows[0] = (menu_row){ T(S_GAMES_BACK), NULL, true };
	rows[1] = (menu_row){ T(S_UPDATE_TRY_AGAIN), NULL, true };
	return 2;
}

static menu_result stalled_key(app *a, void *ctx, in_button key, int sel)
{
	(void)a;
	if (key != IN_ACCEPT) return MENU_STAY;
	((stalled_ctx *)ctx)->again = sel == 1;
	return MENU_DONE;
}

static void stalled_backdrop(app *a, void *ctx, float scrim)
{
	((stalled_ctx *)ctx)->under(a, NULL);
	ui_scrim_k(a->r, 0, scrim);
}

static void stalled_words(stalled_ctx *c)
{
	snprintf(c->heading, sizeof c->heading, "%s\n%s", far_one()->stalled(), T(S_IMMICH_VIDEO_STALLED));
}

int vplay_side_stalled(app *a, void (*under)(app *a, void *ctx))
{
	const bool round = mp4c_aside_loops();
	stalled_ctx c = { .under = under };

	if (!far_one() || farvid_now() != FARVID_TIMEOUT) return 0;
	stalled_words(&c);
	c.st = (menu_style){ .accent = ZYPEROS_ACCENT, .fixed_w = menu_std_width(a), .backdrop = stalled_backdrop };
	mp4_panel_run(a, &c.st, stalled_build, stalled_key, &c);
	(void)mp4c_take_failed();
	if (!c.again || !a->running || want_quit || g_mp4_gone) return -1;
	if (!side_play(g_side.at)) return -1;
	mp4c_aside_loop(round);
	return 1;
}

/* ---- the next card, and the pill --------------------------------------------- */

static struct {
	nextcard card;
	unsigned up_at;         /* when the card came up: it slides in over quick */
	bool     up, said;      /* as last drawn: the card, a toast */
	bool     still;         /* ...and the card in its place */
	int      left;
	double   from;          /* where the video started, 0 for its start or said already */
	int      index;         /* the queue's place at the last pass, -1 none */
} g_vp = { .index = -1 };

void vplay_from(double at)
{
	g_vp.from = at;
	g_vp.index = -1;
	g_way.index = -1;
	nc_reset(&g_vp.card);       /* a new queue: nothing is answered in it */
}

void vplay_still(void)
{
	nc_away(&g_vp.card);
	g_vp.up = false;
	vidtape_reset(false);
	vplay_wind(0, 0);
	g_way.stepped = false;
	/* What the queue did while no player was up is not said now */
	if (g_vp.index >= 0) g_vp.index = mp4c_now()->index;
}

/* What plays after this one by itself, NULL for nothing or itself again */
static const char *follows(void)
{
	const char *now = mp4c_track(mp4c_now()->index), *next = mp4c_upcoming();

	return now && next && !part_on() && strcmp(now, next) && !music_sleep_at_end() && !vidstate_clip(now) ? next : NULL;
}

static void say_from(double at)
{
	char when[16], said[64];

	mmss(when, sizeof when, at);
	snprintf(said, sizeof said, T(S_MP4_FROM_PLACE), when);
	/* There is a key to find and press, not a line to read alone */
	hometoast_show(&(notice){ .head = said, .art = TOASTART_TV, .quiet = true, .whole = true },
	               "L1", T(S_MP4_START_OVER), DS_MS_HOLD_LONG);
}

bool vplay_step(unsigned now)
{
	const mu_now *mn = mp4c_now();
	const bool heard = mn->state == MU_PLAYING || mn->state == MU_PAUSED;
	const bool was = g_vp.up, said = hometoast_on();
	bool draw = said || g_vp.said;

	if (heard) part_step();
	if (heard && g_side.s && mp4c_named()) g_side.at = mn->at;
	if (heard && vidsubs_step()) draw = true;
	if (fill_moves(now)) draw = true;
	g_vp.said = said;
	/* Going on from where it was left, said once the video is open; L1
	 * plays it from its start, as L1 does anywhere in one */
	if (g_vp.from > 0 && mn->len > 0) {
		if (g_vp.from >= VIDPLACE_EDGE) say_from(g_vp.from);
		g_vp.from = 0;
	}
	/* Another season begins: said as its first episode comes */
	if (mn->index != g_vp.index) {
		char is[48], before[48] = "";

		if (g_vp.index >= 0 && video_season_of(mp4c_track(mn->index), is, sizeof is)) {
			video_season_of(mp4c_track(g_vp.index), before, sizeof before);
			if (strcmp(is, before)) say(TOAST_PLAIN, is);
		}
		/* And where it goes on from, as one that was picked */
		if (g_vp.index >= 0) g_vp.from = mp4c_began_at();
		g_vp.index = mn->index;
	}
	/* In the seconds that pass, which at 2x are half the video's */
	g_vp.up = heard && nc_see(&g_vp.card, mn->index, mp4c_at_live() / mp4c_speed(), mn->len / mp4c_speed(),
	                          follows() != NULL);
	mp4c_stop_at_end(g_vp.card.hidden);
	if (g_vp.up && !was) { g_vp.up_at = now; g_vp.still = false; }
	if (g_vp.up != was || g_vp.card.left != g_vp.left || (g_vp.up && !g_vp.still)) draw = true;
	/* Its last frame is the one drawn once its time is up, in its place */
	if (g_vp.up) g_vp.still = now - g_vp.up_at >= DS_MS_QUICK;
	g_vp.left = g_vp.card.left;
	return draw;
}

/* Of the video it came up on alone: a key can turn the queue within a pass,
 * and what follows then is another */
bool vplay_card(void) { return g_vp.up && g_vp.index == mp4c_now()->index; }

void vplay_card_hide(void)
{
	nc_hide(&g_vp.card);
	g_vp.up = false;
	mp4c_stop_at_end(g_vp.card.hidden);
	fprintf(stderr, "mp4: next card hidden, stops at its end\n");
}

#define CARD_PIC_H (DS_VIDEO_NEXT_PIC * 9 / 16)
#define CARD_PAD   (DS_GRID * 2)
/* The hints' row under the picture, the card's whole width for them */
static int card_row(float keys) { return (int)lroundf(keys * (DS_HINT_GLYPH + DS_RELATED)); }
static int card_h(float keys)   { return CARD_PAD + CARD_PIC_H + card_row(keys) + DS_RELATED + UI_BAR_H + CARD_PAD; }

/* Where the controls' band has its top, `k` of the way up */
static int over_band(int band, float k)
{
	const int foot = ZYPEROS_SCREEN_H - DS_INSET;

	return (int)lroundf(foot + (band - DS_INSET - foot) * k);
}

void vplay_said(app *a, const SDL_Rect *pic, int band, float k)
{
	/* The picture's foot, or where a 16:9 one has it: a wider one's words
	 * stand in the black under it. The controls push them up. */
	const int wide = (ZYPEROS_SCREEN_H + ZYPEROS_SCREEN_W * 9 / 16) / 2;
	const int low = (pic->y + pic->h > wide ? pic->y + pic->h : wide) - DS_INSET;
	int foot = low < ZYPEROS_SCREEN_H - DS_MARGIN / 2 ? low : ZYPEROS_SCREEN_H - DS_MARGIN / 2;
	const int up = over_band(band, k);

	/* Read as it is drawn: the lock and a panel draw the picture too */
	vidsubs_step();
	if (k > 0 && up < foot) foot = up;
	if (vplay_card() && over_band(band, k) - card_h(1 - k) - DS_RELATED < foot) foot = over_band(band, k) - card_h(1 - k) - DS_RELATED;
	ds_caption_draw(a->r, vidsubs_text(), (ds_caption_size)vidsubs_size(), foot);
}

void vplay_draw(app *a, int band, float k)
{
	const ds_theme *t = theme();
	SDL_Renderer *r = a->r;
	TTF_Font *small = page_font(PAGE_CHROME), *meta = page_font(PAGE_META);
	const float keys = 1 - k;
	const int pic_h = CARD_PIC_H, pad = CARD_PAD, h = card_h(keys), foot = over_band(band, k);
	const unsigned since = plat_now_ms() - g_vp.up_at;
	const float in = since >= DS_MS_QUICK ? 1.0f : ds_out((float)since / DS_MS_QUICK);
	const char *next = follows();
	char left[48], name[200];
	SDL_Rect box, pic;
	SDL_Texture *tex;
	int x, y, room, over;

	if (!vplay_card() || !next) return;
	box = (SDL_Rect){ ZYPEROS_SCREEN_W - DS_MARGIN - DS_VIDEO_NEXT, foot - h, DS_VIDEO_NEXT, h };
	/* In from the right edge */
	box.x += (int)lroundf((1.0f - in) * (DS_VIDEO_NEXT + DS_MARGIN));
	ui_lift(r, &box, CFG_NO_COLOR, UI_LIFT_FOCUS_SMALL);
	ui_round_rect(r, &box, DS_RADIUS_PANEL, ui_col(t->edge, 255));
	ui_round_rect(r, &(SDL_Rect){ box.x + DS_FRAME, box.y + DS_FRAME, box.w - 2 * DS_FRAME, box.h - 2 * DS_FRAME },
	              DS_RADIUS_PANEL - DS_FRAME, ui_col(t->surface, 255));
	pic = (SDL_Rect){ box.x + pad, box.y + pad, DS_VIDEO_NEXT_PIC, pic_h };
	tex = video_index(next) >= 0 ? mp4thumb_video(a, video_index(next), DS_VIDEO_NEXT_PIC * 2) : NULL;
	if (tex) {
		SDL_RenderCopy(r, tex, NULL, &pic);
	} else {
		ui_round_rect(r, &pic, DS_RELATED, ui_col(t->raised, 255));
		ui_glyph_draw(r, UI_GLYPH_FILM, pic.x + pic.w / 2, pic.y + pic.h / 2, DS_HINT_GLYPH, UI_TEXT_DIM);
	}

	x = pic.x + pic.w + pad;
	room = box.x + box.w - pad - x;
	/* Its two lines at the picture's middle */
	y = pic.y + (pic.h - DS_LINE_CHROME - DS_LINE_META) / 2;
	snprintf(left, sizeof left, T(S_MP4_NEXT_IN), g_vp.card.left);
	ui_text(r, small, left, x, ui_cap_y(small, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
	y += DS_LINE_CHROME;
	video_next_name(next, mp4c_track(mp4c_now()->index), name, sizeof name);
	over = ui_text_width(meta, name) - room;
	if (over > 0)
		ui_text_marquee(r, meta, name, x, ui_cap_y(meta, y + DS_LINE_META / 2), room,
		                mq_phase(MQ_HEAD, g_vp.index, (int)strlen(name)), UI_TEXT);
	else ui_text(r, meta, name, x, ui_cap_y(meta, y + DS_LINE_META / 2), -1, UI_TEXT);
	if (keys > 0) {
		const Uint8 al = (Uint8)(255 * keys + 0.5f);
		const int cy = pic.y + pic.h + DS_RELATED + DS_HINT_GLYPH / 2;

		page_hint_fade(r, "A", T(S_MP4_HINT_PLAY_NEXT), pic.x, cy, false, false, al);
		page_hint_fade(r, "B", T(S_KEYHINT_HIDE),
		               pic.x + page_hint_width("A", T(S_MP4_HINT_PLAY_NEXT), false) + DS_HINTS_GAP, cy, false, false, al);
	}
	/* How far to the next one, along the card's foot */
	ds_bar_in(r, &(SDL_Rect){ box.x + pad, box.y + box.h - pad - UI_BAR_H, box.w - 2 * pad, UI_BAR_H },
	          (box.w - 2 * pad) * (NC_BEFORE_S - g_vp.card.left) / NC_BEFORE_S, ui_col(t->track, 255),
	          ui_col(t->accent_ink, 255));
}

void vplay_ended(void)
{
	const char *track = mp4c_track(mp4c_now()->index);
	char said[256], title[160];

	if (mp4c_take_failed()) {
		video_title(track, title, sizeof title);
		failed_say(title);
		return;
	}
	video_end_words(track, said, sizeof said);
	say(TOAST_DONE, said);
}

/* ---- X: Details ---------------------------------------------------------------- */

typedef enum { VM_SUBS, VM_AUDIO, VM_SPEED, VM_LOOP, VM_PICTURE, VM_VHS, VM_FRAME, VM_TRIM, VM_NAME, VM_SLEEP, VM_LOCK, VM_ROWS } vmore_row;

#define VSUBS_MAX 44       /* Off, the tracks, Size and Delay */

typedef struct {
	video_words   words;
	char          subs[128], audio[128], speed[8];
	ds_bottom_row row[VM_ROWS];
	int id[VM_ROWS], n;        /* which VM_ each row is */
} vmore_ctx;

typedef struct {
	void     (*under)(app *a, void *ctx);
	char       name[VSUBS_MAX][128], value[VSUBS_MAX][96], late[32];
	const char *size[DS_CAPTION_SIZES];
	unsigned char sound[VSUBS_MAX];
	menu_choice choice[VSUBS_MAX];
	menu_style st;
} vsubs_ctx;

/* Off, each of them, how big and how late */
static int vsubs_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static const str_id SIZES[DS_CAPTION_SIZES] = { S_MP4_SUBS_SMALL, S_MP4_SUBS_MEDIUM, S_MP4_SUBS_LARGE };
	vsubs_ctx *c = ctx;
	int n = vidsubs_n(), i, k = 0;
	const int late = vidsubs_delay();
	char num[16];

	if (n > max - 3) n = max - 3;
	if (n > VSUBS_MAX - 3) n = VSUBS_MAX - 3;
	*heading = T(S_MP4_SUBS);
	memset(c->sound, 0, sizeof c->sound);
	memset(c->choice, 0, sizeof c->choice);
	rows[k++] = (menu_row){ T(S_MENU_OFF_TITLE), vidsubs_on() < 0 ? MENU_TICK : NULL, true };
	for (i = 0; i < n; i++, k++) {
		bool file;
		const bool drawn = vidsubs_name(i, c->name[i], sizeof c->name[i], &file);
		const char *from = !drawn ? T(S_MP4_SUBS_NO_FONT) : T(file ? S_MP4_SUBS_BESIDE : S_MP4_SUBS_INSIDE);

		if (vidsubs_on() == i) menu_glyph_value(UI_GLYPH_CHECK, from, c->value[i], sizeof c->value[i]);
		else snprintf(c->value[i], sizeof c->value[i], "%s", from);
		rows[k] = (menu_row){ c->name[i], c->value[i], drawn };
	}
	for (i = 0; i < DS_CAPTION_SIZES; i++) c->size[i] = T(SIZES[i]);
	c->sound[k] = MENU_SND_RING;
	c->choice[k] = (menu_choice){ .n = DS_CAPTION_SIZES, .cur = (unsigned char)vidsubs_size(), .labels = c->size };
	rows[k++] = (menu_row){ T(S_MP4_SUBS_SIZE), c->size[vidsubs_size()], true };
	snprintf(num, sizeof num, "%s%d.%02d", late > 0 ? "+" : late < 0 ? "-" : "", abs(late) / 4, abs(late) % 4 * 25);
	snprintf(c->late, sizeof c->late, T(S_MP4_SUBS_SECONDS), late ? num : "0");
	c->sound[k] = MENU_SND_NO_A;
	rows[k++] = (menu_row){ T(S_MP4_SUBS_DELAY), c->late, true };
	return k;
}

static menu_result vsubs_key(app *a, void *ctx, in_button key, int sel)
{
	const int d = key == IN_LEFT ? -1 : key == IN_RIGHT ? 1 : 0;
	int n = vidsubs_n();

	(void)a;
	(void)ctx;
	if (n > VSUBS_MAX - 3) n = VSUBS_MAX - 3;
	/* X closes what X or Up opened */
	if (key == IN_X) return MENU_DONE;
	if (key == IN_ACCEPT && sel <= n) { vidsubs_set(sel - 1); return MENU_CHANGED; }
	if (d && sel == n + 1) { vidsubs_size_turn(d); return MENU_CHANGED; }
	if (d && sel == n + 2) { vidsubs_delay_turn(d); return MENU_CHANGED; }
	return MENU_STAY;
}

/* The words go on under it, so a size and a delay are seen as they turn */
static void vsubs_backdrop(app *a, void *ctx, float scrim)
{
	vsubs_ctx *c = ctx;

	c->under(a, NULL);
	ui_scrim_k(a->r, 0, scrim);
}

static void vsubs_run(app *a, void (*under)(app *a, void *ctx))
{
	static vsubs_ctx c;

	c.under = under;
	c.st = (menu_style){ .accent = ZYPEROS_ACCENT, .fixed_w = menu_std_width(a), .backdrop = vsubs_backdrop,
	                     .sound = c.sound, .choices = c.choice, .start_sel = vidsubs_on() + 1 };
	mp4_panel_run(a, &c.st, vsubs_build, vsubs_key, &c);
}

void vplay_subs(app *a, void (*under)(app *a, void *ctx))
{
	if (vidsubs_n() == 0) { say(TOAST_PLAIN, T(S_MP4_SUBS_NONE_HERE)); return; }
	vsubs_run(a, under);
}

/* The rows as they read now, and the video that plays: another may have
 * started by itself since the last frame */
static void vmore_rows(bottom_run *b)
{
	vmore_ctx *c = b->ctx;
	const mu_now *mn = mp4c_now();
	const int track = video_index(mp4c_track(mn->index)), n = vidsubs_n(), on = vidsubs_on(), sound = vidsubs_sound_on();
	const vplay_side *side = g_side.s;
	char left[48];
	bool file;

	if (track >= 0) video_about(track, &c->words);
	else c->words = (video_words){ 0 };
	if (!c->words.title[0]) snprintf(c->words.title, sizeof c->words.title, "%s", vplay_title(mn));
	/* What is left of it now, not where it was last kept */
	c->words.facts[0] = '\0';
	mpage_length((long long)((mn->len - mn->at) * 1000), left, sizeof left);
	if (side) snprintf(c->words.facts, sizeof c->words.facts, "%s", side->facts);
	else if (left[0]) snprintf(c->words.facts, sizeof c->words.facts, T(S_MP4_LEFT), left);
	video_about_head(&b->m, &c->words);

	snprintf(c->subs, sizeof c->subs, "%s", T(n ? S_MENU_OFF_TITLE : S_MP4_SUBS_NONE));
	if (on >= 0) vidsubs_name(on, c->subs, sizeof c->subs, &file);
	c->row[VM_SUBS] = (ds_bottom_row){ .word = T(S_MP4_SUBS), .value = c->subs, .dead = n < 1 };
	/* Nothing known of its sound: one track, which it does not name */
	if (vidsubs_sounds() > 0) vidsubs_sound_name(sound < 0 ? 0 : sound, c->audio, sizeof c->audio);
	else snprintf(c->audio, sizeof c->audio, T(S_MP4_TRACK_N), 1);
	c->row[VM_AUDIO] = (ds_bottom_row){ .word = T(S_MP4_AUDIO), .value = c->audio, .dead = vidsubs_sounds() < 2 };
	snprintf(c->speed, sizeof c->speed, "%gx", SPEEDS[speed_at(mp4c_speed())]);
	c->row[VM_SPEED] = (ds_bottom_row){ .word = T(S_MP4_SPEED), .value = c->speed };
	{
		const str_id LOOP[3] = { S_MENU_OFF_TITLE, vplay_clip() ? S_ALBUM_CLIP_WHOLE : S_MP4_WHOLE_VIDEO, S_ALBUM_CLIP_PART };

		c->row[VM_LOOP] = (ds_bottom_row){ .word = T(S_ALBUM_CLIP_LOOP), .value = T(LOOP[loop_now()]) };
	}
	c->row[VM_VHS] = (ds_bottom_row){ .word = T(S_SPEED_VHS), .value = T(vidtape_on(tape_of()) ? S_MENU_ON_TITLE : S_MENU_OFF_TITLE) };
	c->row[VM_PICTURE] = (ds_bottom_row){ .word = T(S_MP4_PICTURE), .value = T(vplay_filled() ? S_MP4_FILL : S_MP4_FIT) };
	c->row[VM_SLEEP] = (ds_bottom_row){ .word = T(S_MP4_SLEEP), .value = music_sleep_text() };
	c->row[VM_LOCK] = (ds_bottom_row){ .word = T(S_SYSMENU_MP4_LOCK) };
	c->row[VM_FRAME] = (ds_bottom_row){ .word = T(S_ALBUM_CLIP_FRAME) };
	c->row[VM_TRIM] = (ds_bottom_row){ .word = T(S_ALBUM_CLIP_TRIM), .dead = !side || !side->trim || clip_trim_busy() };
	c->row[VM_NAME] = (ds_bottom_row){ .word = T(S_ALBUM_CLIP_NAME) };
	c->n = 0;
	for (int k = 0; k < VM_ROWS; k++) {
		/* One of Album's has one sound and no words; a clip shows whole;
		 * and what cannot be done with this one is not said */
		if (side && (k == VM_SUBS || k == VM_AUDIO)) continue;
		if (k == VM_PICTURE && vplay_clip()) continue;
		if ((k == VM_FRAME || k == VM_TRIM) && !(side && side->frame)) continue;
		if (k == VM_NAME && !(side && side->rename)) continue;
		c->id[c->n] = k;
		c->row[c->n++] = c->row[k];
	}
	b->m.row = c->row;
	b->m.nrows = c->n;
}

static bool vmore_turn(bottom_run *b, int row, int d)
{
	switch (((vmore_ctx *)b->ctx)->id[row]) {
	case VM_AUDIO:   vidsubs_sound_turn(d); return true;
	case VM_SPEED:   speed_turn(d); return true;
	case VM_LOOP:    loop_turn(d, &b->take); return true;
	case VM_VHS:     vidtape_turn(tape_of()); return true;
	case VM_PICTURE: vplay_fill_turn(plat_now_ms()); return true;
	case VM_SLEEP:   music_sleep_turn(d); if (vplay_side_on() && music_sleep_at_end()) music_sleep_turn(d); return true;
	default:         return false;
	}
}

/* On the tape with the picture, or, with VHS Effect off, over it */
static bool vmore_draw(bottom_run *b)
{
	const bool tape = vidtape_on(tape_of());

	vidtape_menu(tape ? &b->m : NULL);
	return tape;
}

static int vmore_picked(const vmore_ctx *c, int row) { return row < 0 || row >= c->n ? -1 : c->id[row]; }

/* The keyboard over the picture, which waits for it */
static void side_rename(void (*under)(app *a, void *ctx))
{
	void (*const was_page)(app *, void *) = g_base_page;
	void *const was_ctx = g_base_ctx;
	const bool played = mp4c_to_play();

	if (played) mp4c_toggle();
	g_base_page = under;
	g_base_ctx = NULL;
	g_side.s->rename(g_side.s->ctx);
	g_base_page = was_page;
	g_base_ctx = was_ctx;
	if (played && !mp4c_to_play()) mp4c_toggle();
}

bool vplay_more(app *a, void (*under)(app *a, void *ctx))
{
	vmore_ctx c;
	bottom_run b = { .under = under, .live = true, .rows = vmore_rows, .turn = vmore_turn, .draw = vmore_draw, .ctx = &c };
	int picked = vmore_picked(&c, bottom_menu_run(a, &b, true));

	/* The subtitles' own list, and Details again on the same row */
	while (picked == VM_SUBS && a->running && !g_mp4_gone) {
		vsubs_run(a, under);
		if (a->running && !g_mp4_gone) picked = vmore_picked(&c, bottom_menu_run(a, &b, false));
	}
	vidtape_menu(NULL);
	if (picked == VM_LOOP) part_choose(false);
	if (picked == VM_TRIM) part_choose(true);
	if (picked == VM_NAME) side_rename(under);
	if (picked == VM_FRAME) g_side.s->frame(g_side.s->ctx);
	return picked == VM_LOCK && a->running && !g_mp4_gone;
}

/* ---- the ways out of the picture ------------------------------------------------ */

/* Up's word and Down's, each in a pill of its own at the picture's top right,
 * with the controls: the d-pad's other two keys seek, in the band */
void vplay_ways(SDL_Renderer *r, int top, Uint8 al, bool episodes)
{
	const char *const key[2] = { "^", "v" }, *const word[2] = { T(S_MP4_SUBS), T(S_MP4_EPISODES) };
	const int h = DS_HINT_GLYPH + DS_GRID * 2, pad = DS_GRID * 2;
	int i, y = top + DS_RELATED;

	for (i = 0; i < (episodes ? 2 : 1); i++, y += h + DS_RELATED) {
		const int w = page_hint_width(key[i], word[i], false) + 2 * pad;
		const SDL_Rect box = { ZYPEROS_SCREEN_W - DS_MARGIN - w, y, w, h };

		ui_round_rect(r, &box, h / 2, ui_col(theme()->surface, (Uint8)(al * 0.92f)));
		page_hint_fade(r, key[i], word[i], box.x + pad, box.y + h / 2, false, false, al);
	}
}

/* ---- Down: the season's episodes -------------------------------------------------- */

typedef struct { char name[200], end[80]; } veps_row;

typedef struct {
	void     (*under)(app *a, void *ctx);
	char       season[48];
	veps_row  *row;
	int        first, n;      /* its episodes among the library's tracks */
	int        now;           /* the one that plays */
	int        from;          /* the first in the panel, of a season with more than it holds */
	int        picked;        /* the track to play, -1 */
	unsigned   gen;           /* the library these are the numbers of */
	menu_style st;
} veps_ctx;

static int veps_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	veps_ctx *c = ctx;
	int i;

	*heading = c->season;
	for (i = 0; i < c->n - c->from && i < max; i++) {
		veps_row *r = &c->row[c->from + i];

		/* Of a library that is gone, the words as they were */
		if (c->gen == g_mp4_gen) video_row_words(c->first + c->from + i, r->name, sizeof r->name, r->end, sizeof r->end);
		if (c->from + i == c->now) snprintf(r->end, sizeof r->end, "%s", T(S_MP4_EP_PLAYING));
		rows[i] = (menu_row){ r->name, r->end[0] ? r->end : MENU_TICK, true };
	}
	return i;
}

static menu_result veps_key(app *a, void *ctx, in_button key, int sel)
{
	veps_ctx *c = ctx;

	(void)a;
	if (key != IN_ACCEPT) return MENU_STAY;
	if (c->from + sel != c->now) c->picked = c->first + c->from + sel;
	return MENU_DONE;
}

static void veps_backdrop(app *a, void *ctx, float scrim)
{
	veps_ctx *c = ctx;

	c->under(a, NULL);
	ui_scrim_k(a->r, 0, scrim);
}

/* `max` rows of it, about the one that plays where it has more */
static bool veps_open(veps_ctx *c, int max)
{
	const char *track = mp4c_track(mp4c_now()->index);

	c->picked = -1;
	c->n = video_season_tracks(track, &c->first, c->season, sizeof c->season);
	c->now = video_index(track) - c->first;
	c->from = c->n <= max || c->now < max / 2 ? 0 : c->now - max / 2 > c->n - max ? c->n - max : c->now - max / 2;
	c->row = c->n > 0 ? calloc((size_t)c->n, sizeof *c->row) : NULL;
	return c->row != NULL;
}

void vplay_episodes(app *a, void (*under)(app *a, void *ctx))
{
	veps_ctx c = { .under = under, .gen = g_mp4_gen };

	if (!veps_open(&c, MENU_RUN_ROWS)) return;
	c.st = (menu_style){ .accent = ZYPEROS_ACCENT, .fixed_w = menu_std_width(a), .backdrop = veps_backdrop,
	                     .start_sel = c.now - c.from };
	mp4_panel_run(a, &c.st, veps_build, veps_key, &c);
	free(c.row);
	/* A card read again under it has other tracks */
	if (c.picked >= 0 && c.gen == g_mp4_gen && a->running && !g_mp4_gone) video_play(c.picked);
}

/* ---- shots -------------------------------------------------------------------- */

#define SHOT_ROWS 32

void vplay_shot(app *a, int al, int ep, int what)
{
	/* A recording's, for a clip's controls to be held beside (check-clipcontrols), and a film's */
	static const struct { bool tape, held; double speed; int choosing; double wind; bool film; } REC[] = {
		{ false, false, 1, 0, 0, false }, { false, true, 1, 0, 0, false }, { false, false, .5, 0, 0, false }, { false, true, .5, 0, 0, false },
		{ false, true, 1, 1, 0, false }, { false, true, 1, 2, 0, false }, { false, false, 1, 0, -4, false }, { false, false, 1, 0, 4, false },
		{ true, false, 1, 0, 0, false }, { true, true, 1, 0, 0, false },
		{ false, false, 1, 0, 0, true }, { false, true, 1, 0, 0, true }, { true, false, 1, 0, 0, true }, { true, true, 1, 0, 0, true },
		{ false, false, 1, 0, -4, true }, { false, false, 1, 0, 4, true }
	};
	const int rec = what >= VSHOT_REC && what < VSHOT_REC + (int)(sizeof REC / sizeof *REC) ? what - VSHOT_REC : -1;
	const bool clip = what >= 32 && (rec < 0 || !REC[rec].film);
	const ml_album *b = &g_mp4.albums[al];
	const char **paths = calloc((size_t)b->n + 1, sizeof *paths);
	mu_now mn = { .state = what == 22 || what == 23 || what == 25 || (rec >= 0 && REC[rec].held) ? MU_PAUSED : MU_PLAYING, .at = what <= 1 ? 1388.0 : 560.0, .len = 1400.0, .vw = 640, .vh = 360 };
	static const char *const SAID[] = {
		"The tide is out.", "- Did you hear the bell?\n- Not from here.",
		"Whoever rang it wanted us to come down to the harbor before the ferry left without us.",
		"\xe2\x99\xaa Low tide, slow tide \xe2\x99\xaa", "The tide is out.\nWe walk from here.",
		"\xe6\xbd\xae\xe3\x81\x8c\xe5\xbc\x95\xe3\x81\x84\xe3\x81\x9f\xe3\x80\x82\n\xe3\x81\x93\xe3\x81\x93\xe3\x81\x8b\xe3\x82\x89\xe6\xad\xa9\xe3\x81\x8f\xe3\x82\x88\xe3\x80\x82",
		"\xec\x8d\xb0\xeb\xac\xbc\xec\x9d\xb4\xec\x95\xbc.\n\xec\x97\xac\xea\xb8\xb0\xec\x84\x9c\xeb\xb6\x80\xed\x84\xb0 \xea\xb1\xb8\xec\x9e\x90.",
		"\xe9\x80\x80\xe6\xbd\xae\xe4\xba\x86\xe3\x80\x82\n\xe6\x88\x91\xe4\xbb\xac\xe4\xbb\x8e\xe8\xbf\x99\xe9\x87\x8c\xe8\xb5\xb0\xe3\x80\x82",
		"\xd0\x9e\xd1\x82\xd0\xbb\xd0\xb8\xd0\xb2.\n\xd0\x94\xd0\xb0\xd0\xbb\xd1\x8c\xd1\x88\xd0\xb5 \xd0\xbf\xd0\xbe\xd0\xb9\xd0\xb4\xd1\x91\xd0\xbc \xd0\xbf\xd0\xb5\xd1\x88\xd0\xba\xd0\xbe\xd0\xbc.",
	};
	int i;

	if (!paths) return;
	for (i = 0; i < b->n; i++) paths[i] = g_mp4.tracks[b->first + i].path;
	if (ep >= b->n) ep = b->n - 1;
	video_title(paths[ep], mn.title, sizeof mn.title);
	/* A game's recording by itself, slow or not, in place of the show */
	if (clip) {
		paths[0] = SHOT_DIR "/SNES/Super Metroid (USA) 2026-11-20 21.39.02.mp4";
		mp4c_shot_videos(paths, 1, ep = 0, &mn);
	} else mp4c_shot_videos(paths, b->n, ep, &mn);
	free(paths);
	mp4v_test_picture(a->r, 640, 360);
	{
		int sound, subs;

		vidsubs_play(mp4c_track(ep), &sound, &subs);
		mp4c_sound(sound >= 0 ? sound : 1);
		if (what >= 5 && what <= 14) {
			while (vidsubs_size() != (what >= 6 && what <= 8 ? what - 6 : 1)) vidsubs_size_turn(1);
			vidsubs_said(mp4c_track(ep), subs, mn.at - 1, 0, SAID[what >= 11 ? what - 6 : what == 9 ? 3 : what == 10 ? 4 : what >= 6 ? what - 6 : 0]);
			vidsubs_step();
		}
	}
	if (what <= 1 || what == 10) {
		g_vp.index = mp4c_now()->index;
		g_vp.card.left = 12;
		g_vp.up = true;
		g_vp.up_at = plat_now_ms() - DS_MS_QUICK;
	}
	if (what >= 17) {
		if (!vplay_filled()) vplay_fill_turn(plat_now_ms() - DS_MS_TURN);
		while (speed_at(mp4c_speed()) != (rec < 0 ? 2 : speed_at(REC[rec].speed))) speed_turn(1);
	}
	if (what == 2 || what == 3) {
		bool take;

		while (what == 3 && !music_sleep_at_end()) music_sleep_turn(1);
		loop_turn(1, &take);
	}
	if (what >= 19) {
		vidtape_reset(true);
		if ((rec < 0 ? what <= 23 || what == 33 : REC[rec].tape) != vidtape_on(tape_of())) vidtape_turn(tape_of());
		if (what == 21 || what == 24) mp4c_wind(what == 21 ? -8 : 16);
		if (what == 23 || what == 25 || what == 31) part_choose(false);
		if (what == 31) g_way.choosing = 2;
		if (rec >= 0) {
			if (REC[rec].choosing) part_choose(false);
			g_way.choosing = REC[rec].choosing;
			if (REC[rec].wind != 0) mp4c_wind(REC[rec].wind);
		}
		if (what == 20) {
			static vmore_ctx c;
			bottom_run b = { .ctx = &c };
			bool take;

			loop_turn(1, &take);
			b.m.sel = VM_VHS;
			vmore_rows(&b);
			vidtape_menu(&b.m);
		}
	}
	{
		const bool alone = what == 0 || what == 18 || (what >= 6 && what <= 14 && what != 9);

		np_draw_video(a, mp4c_now(), alone ? 0.0f : 1.0f, alone ? 1.0f : 0.0f);
	}
	if (what == 4) say_from(mn.at);
	if (what == 15) say(TOAST_PLAIN, T(S_MP4_SUBS_NONE_HERE));
	if (what == 31) say(TOAST_WARNING, T(S_MP4_PART_SHORT));
	if (what == 32) say(TOAST_WARNING, T(S_MP4_TRIM_SHORT));
	hometoast_shot(a->r);
	if (what == 16) {
		static veps_ctx c;
		menu_row rows[SHOT_ROWS];
		const char *heading = "";

		c.gen = g_mp4_gen;
		if (!veps_open(&c, SHOT_ROWS)) return;
		i = veps_build(&c, rows, SHOT_ROWS, &heading);
		ui_scrim(a->r, 0);
		menu_draw(a, heading, rows, i, c.now - c.from, menu_std_width(a), ZYPEROS_ACCENT);
		free(c.row);
	}
	if (what == 5) {
		static vsubs_ctx c;
		menu_row rows[VSUBS_MAX];
		const char *heading = "";

		i = vsubs_build(&c, rows, VSUBS_MAX, &heading);
		ui_scrim(a->r, 0);
		menu_draw(a, heading, rows, i, vidsubs_on() + 1, menu_std_width(a), ZYPEROS_ACCENT);
	}
	if (what == 2 || what == 3) {
		vmore_ctx c;
		bottom_run b = { .ctx = &c };

		if (what == 3) b.m.sel = VM_SLEEP;
		vmore_rows(&b);
		ds_bottom_menu_draw(a->r, &b.m, anim_now());
	}
}

void vplay_side_shot(app *a, const vplay_side *s, const char *what)
{
	const double len = s->far && s->far->len > 0 ? s->far->len : 34.2;
	const char *path = s->far ? ".far/1" : s->path;
	const bool waits = !strncmp(what, "wait", 4), stalled = !strcmp(what, "timeout");
	mu_now mn = { .state = MU_PLAYING, .at = waits ? 0 : len * 0.35, .len = len, .vw = 256, .vh = 224 };

	g_side.s = s;
	g_side.away = !strcmp(what, "waits-away");
	mp4c_shot_videos(&path, 1, 0, &mn);
	mp4c_video_show(true);
	if (waits) farplay_shot(DS_MS_HOLD_LOAD);
	else mp4v_test_picture(a->r, mn.vw, mn.vh);
	np_draw_video(a, mp4c_now(), strcmp(what, "playing") ? 1 : 0, 1);
	if (stalled) {
		stalled_ctx c = { 0 };
		menu_row rows[2];
		const char *heading;

		stalled_words(&c);
		stalled_build(&c, rows, 2, &heading);
		ui_scrim(a->r, 0);
		menu_draw(a, heading, rows, 2, 0, menu_std_width(a), ZYPEROS_ACCENT);
	}
	if (!strcmp(what, "details")) {
		static vmore_ctx c;
		bottom_run b = { .ctx = &c };

		vmore_rows(&b);
		ds_bottom_menu_draw(a->r, &b.m, anim_now());
	}
	g_side.s = NULL;
	g_side.away = false;
	farplay_end();
}
