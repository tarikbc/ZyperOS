/* SPDX-License-Identifier: GPL-3.0-only */
/* See mpage.h. */
#include "mpage.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"   /* desk_note_focus: tools/desk's `state` */
#endif

#include "aout_route.h"   /* mp4_screen_poll */
#include "design.h"
#include "ds/layout.h"
#include "home.h"
#include "hometoast.h"
#include "i18n.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "mp4_screen.h"
#include "mp4c.h"
#include "mp4browse.h"
#include "mp4idx.h"
#include "mp4songs.h"       /* ms_initial: the letter a name is filed under */
#include "mp4thumb.h"
#include "nowplaying_screen.h"
#include "platform.h"
#include "sheetdoor.h"
#include "theme.h"
#include "topbar.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "zyperdraw.h"

#include <stdio.h>
#include <string.h>

app *g_mpage_app;
int  g_mpage_shot = -1;

bool mpage_loaded(void)
{
	const mu_now *mn = mp4c_now();

	return mn->state == MU_PLAYING || mn->state == MU_PAUSED;
}

/* How long something plays, as words: "36 min", "6 h 12 min"; "" for 0 */
void mpage_length(long long ms, char *out, size_t n)
{
	const int min = (int)((ms + 30000) / 60000);

	out[0] = '\0';
	if (ms <= 0) return;
	if (min >= 60) snprintf(out, n, T(S_MP4_LEN_H_MIN), min / 60, min % 60);
	else           snprintf(out, n, T(S_MP4_LEN_MIN), min < 1 ? 1 : min);
}

/* After a screen over the page: whether the page is done too. SELECT on Now
 * Playing closes Now Playing alone while a page is under it (g_mp4_paged),
 * so what comes back as MP4_CLOSE is MENU's Quit, the power button, or what
 * MP4 was opened over ending: all of MP4 closes. */
bool mpage_after(app *a, mp4_exit got, mp4_exit *how)
{
	(void)a;
	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static void page_draw(app *a, mpage *p, uint32_t now, uint32_t *wait)
{
	SDL_Renderer *r = a->r;
	const shelf_frame sf = games_frame();
	const gl_boxes b = gl_boxes_for(sf.sys, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME);
	const int sys_cy = sf.sys.y + sf.sys.h / 2;
	char count[40], fit[LB_LINE];
	key_hint h[KEYHINTS_MAX];
	uint32_t w;
	unsigned corner;
	int nh, cw;

	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	/* The shelf's wash along the foot, as Now Playing has it */
	ui_lift(r, &(SDL_Rect){ 0, ZYPEROS_SCREEN_H - sf.keys.h * 6, ZYPEROS_SCREEN_W, sf.keys.h * 12 },
	        ZYPEROS_ACCENT, UI_LIFT_WASH);

	if (p->layout) p->layout(p, &sf, &b);
#ifdef ZYPEROS_DESK
	/* What is in front, for tools/desk's `state`: the page by its heading,
	 * and the row the cursor is on */
	desk_note_focus(p->heading, p->cursor,
	                p->n > 0 && p->cursor < p->n && p->name_of ? p->name_of(p->ctx, p->cursor) : "");
#endif
	if (p->tabs && (!p->body || p->title)) {
		const float at = ds_tabs_p(p->tabs, now);
		int bar_cx, bar_w = ds_tabs_draw(r, p->tabs, at, sf.sys.x + sf.sys.w / 2, sys_cy, sf.sys.x,
		                                 sf.sys.x + sf.sys.w, 0, &bar_cx);

		ds_tabs_bar(r, bar_cx, sys_cy + DS_LINE_LABEL / 2 + DS_BAR / 2, bar_w);
		if (at < 1) *wait = 0;
	} else if (!p->body) {
		/* The heading and the place, as the List view has them */
		snprintf(count, sizeof count, "%d / %d", p->n ? p->cursor + 1 : 0, p->n);
		cw = ui_text_tabular_width(chrome, count);
		ui_fit_text(meta, p->heading, fit, sizeof fit, sf.sys.w - cw - DS_HINTS_GAP);
		ui_text(r, meta, fit, sf.sys.x, ui_cap_y(meta, sys_cy), -1, UI_TEXT_SOFT);
		ui_text_tabular(r, chrome, count, sf.sys.x + sf.sys.w, ui_cap_y(chrome, sys_cy), 1, UI_TEXT_DIM);
	}

	if (p->body) {
		p->body(a, p, &sf, wait);
	} else {
		w = ds_rows_draw(&p->m, r, &(ds_rows){
			.col = p->col, .rows = p->rows, .row_h = p->row_h, .count = p->n, .cursor = p->cursor,
			.every = in_held_every(&a->in), .name_of = p->name_of, .end_of = p->end_of,
			.lead = p->lead, .lead_w = p->lead_w, .mark_of = p->mark_of,
			.tone_of = p->tone_of, .done_of = p->done_of, .accent = true,
		}, p->ctx, now, mq_phase(MQ_ROWS, p->cursor, p->n));
		if (w < *wait) *wait = w;
		if (p->n == 0 && p->empty)
			ui_text(r, meta, p->empty, p->col.x + p->col.w / 2, ui_cap_y(meta, p->col.y + p->rows * p->row_h / 2), 0,
			        UI_TEXT_SOFT);
		if (p->n == 0 && p->empty_why)
			ui_text(r, chrome, p->empty_why, p->col.x + p->col.w / 2,
			        ui_cap_y(chrome, p->col.y + p->rows * p->row_h / 2 + (DS_LINE_META + DS_LINE_CHROME) / 2), 0,
			        UI_TEXT_DIM);
		if (p->side) p->side(a, p, &sf, &b, wait);
	}

	nh = p->hints ? p->hints(p, h) : 0;
	/* Over your PICO-8: anywhere else SELECT is Quick Settings, which no
	 * page's foot names */
	if (sheet_place() == SHEET_PORT && mpage_loaded() && !p->in_now && nh < KEYHINTS_MAX) h[nh++] = (key_hint){ "SELECT", T(S_MP4_LIB_NOW) };
	nh = keyhints_one_row(h, nh, sf.keys.w, KEYHINTS_GAP_SPREAD, keyhints_width, NULL);
	keyhints_draw(r, h, nh, sf.keys.x, sf.keys.x + sf.keys.w, sf.keys.y + sf.keys.h / 2, KEYHINTS_SPREAD,
	              true, 255);
	corner = draw_topbar(r, theme_index(), UI_TEXT_SOFT, *wait <= 50);
	if (corner < *wait) *wait = corner;
	if (p->tabs && p->title) {
		TTF_Font *head = page_font(PAGE_ACTION);

		ui_fit_text(head, p->title, fit, sizeof fit, 2 * header_half());
		ui_text(r, head, fit, ZYPEROS_SCREEN_W / 2, ui_cap_y(head, TOPBAR_MID), 0, UI_TEXT);
	}
	/* What a press said ("Plays next") comes and goes over everything */
	if (hometoast_on()) *wait = 0;
}

/* A page drawn under a panel of its own (MENU, Details, the keyboard, a run's
 * count): the panel's loop reads the card's index and may read the library
 * again (mp4_poll), so the page counts its rows afresh before it draws
 * them, and a page of a library that is gone draws the ground alone - its
 * rows are of albums and songs that are no longer there */
void mpage_behind(app *a, mpage *p)
{
	uint32_t wait = UINT32_MAX;

	if (p->gen != g_mp4_gen) {
		SDL_SetRenderDrawColor(a->r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
		SDL_RenderClear(a->r);
		return;
	}
	p->n = p->count(p);
	if (p->cursor >= p->n) p->cursor = p->n > 0 ? p->n - 1 : 0;
	page_draw(a, p, plat_now_ms(), &wait);
}

void mpage_under(app *a, void *ctx)
{
	mpage_behind(a, ctx);
}

/* What a press did: heard already as the press's own sound */
void mpage_say(const char *text)
{
	hometoast_say(TOASTART_CASSETTE, TOAST_PLAIN, text, true);
}

/* L1 or R1 in a list by name: to the first row of the letter before, or of
 * the next one. The row it lands on, or -1 at an end. */
static int letter_jump(mpage *p, int dir)
{
	char at[5], c[5];
	int i = p->cursor;

	ms_initial(p->letter_of(p->ctx, i), at);
	if (dir > 0) {
		for (i++; i < p->n; i++) {
			ms_initial(p->letter_of(p->ctx, i), c);
			if (strcmp(c, at)) return i;
		}
		return -1;
	}
	/* Back: this letter's first row, or from there the letter before's */
	for (; i > 0; i--) {
		ms_initial(p->letter_of(p->ctx, i - 1), c);
		if (strcmp(c, at)) break;
	}
	if (i < p->cursor) return i;
	if (i == 0) return -1;
	ms_initial(p->letter_of(p->ctx, i - 1), at);
	for (i--; i > 0; i--) {
		ms_initial(p->letter_of(p->ctx, i - 1), c);
		if (strcmp(c, at)) break;
	}
	return i;
}

/* The page under a panel opened from it (g_base_page): MENU, a song's details,
 * the keyboard and a run's count are over the page they came from, not over
 * MP4 Home */
static void page_base(app *a, void *ctx)
{
	mpage_behind(a, ctx);
}

/* Whether X and Y act on the focused row, where the page has them at all */
static bool keys_here(const mpage *p)
{
	return p->n > 0 && (!p->keys_on || p->keys_on(p));
}

mp4_exit mpage_run(app *a, mpage *p)
{
	void (*const base_page)(app *, void *) = g_base_page;
	void *const base_ctx = g_base_ctx;
	mp4_exit how = MP4_BACK;
	unsigned gen = g_mp4_gen, due = 0, drawn_state = 0;
	bool dirty = true;

	p->a = a;
	p->gen = gen;
	g_mpage_app = a;
	if (g_mpage_shot >= 0) {
		/* A shot: the page as it stands, once, with nothing read */
		uint32_t wait = UINT32_MAX;

		p->n = p->count(p);
		p->cursor = g_mpage_shot < p->n ? g_mpage_shot : p->n ? p->n - 1 : 0;
		page_draw(a, p, plat_now_ms(), &wait);
		return MP4_BACK;
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();
	mq_reset(MQ_ROWS);
	g_base_page = page_base;
	g_base_ctx = p;

	while (!want_quit && a->running) {
		const mu_now *mn;
		unsigned state, now;
		int was = p->cursor, k;
		mp4_exit got;
		mp4_quicked quick;

		mp4_screen_poll();
		if (cover_answers()) dirty = true;
		if (mp4thumb_landed()) dirty = true;
		/* The library read again under the page: what it lists is gone */
		if (gen != g_mp4_gen) { how = MP4_REBUILT; break; }
		p->n = p->count(p);
		if (p->cursor >= p->n) p->cursor = p->n ? p->n - 1 : 0;
		mn = mp4c_now();
		state = (unsigned)mn->state * 4096u + (unsigned)mn->index + mp4idx_gen() * 65536u;
		if (state != drawn_state) { drawn_state = state; dirty = true; }

		mp4_input(a);
		if (!a->running || mp4_display_changed(a)) { how = MP4_CLOSE; break; }
		if (a->in.quit_requested) { a->running = false; break; }
		if (usb_questions(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mp4_power(a); how = MP4_CLOSE; break; }
		quick = mp4_quick(a, &how);
		if (quick == MP4Q_LEAVE) break;
		if (quick == MP4Q_NOW && p->in_now) break;   /* the tape is under it */
		if (quick == MP4Q_DRAW) { dirty = true; continue; }
		if (select_waits()) dirty = true;    /* the frame it keeps is drawn now */

		if (p->up_back && p->cursor == 0 && a->in.pressed[IN_UP]) { uisound_play(DS_SOUND_BACK); break; }
		if (p->tabs && p->turn)
			for (k = 0; k < 2; k++) {
				const in_button b = k ? IN_R1 : IN_L1;

				if (!in_repeat(&a->in, b)) continue;
				if (!p->turn(p, k ? 1 : -1)) { uisound_play(DS_SOUND_EDGE); continue; }
				if (p->turned) { moved_sound(a, b); break; }
				/* Another list, under the cursor `turn` put */
				p->n = p->count(p);
				if (p->cursor >= p->n) p->cursor = p->n ? p->n - 1 : 0;
				p->m.set = false;
				moved_sound(a, b);
				dirty = true;
			}
		if (p->turned) break;
		if (p->down_open && (a->in.pressed[IN_DOWN] || a->in.pressed[IN_UP])) {
			uisound_play(DS_SOUND_ACCEPT);
			if (p->down_open(a, p, &how)) break;
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (p->navigate) {
			if (p->navigate(a, p)) dirty = true;
		} else if (p->n > 0) {
			if (in_repeat(&a->in, IN_UP))   p->cursor = list_step_heard(a, IN_UP, p->n, p->cursor);
			if (in_repeat(&a->in, IN_DOWN)) p->cursor = list_step_heard(a, IN_DOWN, p->n, p->cursor);
			for (k = 0; k < 2 && !p->tabs; k++) {
				const in_button b = k ? IN_R1 : IN_L1;
				int to;

				if (!in_repeat(&a->in, b)) continue;
				if (p->letter_of) to = letter_jump(p, k ? 1 : -1);
				else {
					to = p->cursor + (k ? p->rows : -p->rows);
					if (to < 0) to = 0;
					if (to >= p->n) to = p->n - 1;
					if (to == p->cursor) to = -1;
				}
				if (to < 0) { uisound_play(DS_SOUND_EDGE); continue; }
				p->cursor = to;
				moved_sound(a, b);
			}
		}
		if (mp4_keys_chord(a)) {
			mp4_locked(a);
			if (!a->running || g_mp4_gone) { how = MP4_CLOSE; break; }
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_BACK]) { uisound_play(DS_SOUND_BACK); break; }
		if (mp4_select() && p->in_now) { uisound_play(DS_SOUND_BACK); break; }
		if (a->in.pressed[IN_X]) {
			if (!p->x_key || !keys_here(p)) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			if (p->x_key(a, p, &how)) break;
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_Y]) {
			if (p->y_open) {
				if (p->y_open(a, p, &how)) break;
				plat_input_flush();
				memset(&a->in, 0, sizeof a->in);
				mp4_input_reset();
			} else if (!p->y_key || !keys_here(p)) uisound_play(DS_SOUND_DENY);
			else p->y_key(a, p);
			dirty = true;
			continue;
		}
		if (mp4_select()) {
			/* SELECT over your PICO-8: Now Playing, while there is one */
			if (!mpage_loaded()) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			quick = MP4Q_NOW;
		}
		if (quick == MP4Q_NOW) {
			got = mp4_now_screen(a);
			if (mpage_after(a, got, &how)) break;
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_MENU]) {
			got = mp4_menu(a, p->videos ? SMP_VIDEOS : SMP_PAGE);
			if (got == MP4_CLOSE) { how = MP4_CLOSE; break; }
			if (mpage_after(a, got, &how)) break;
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_ACCEPT]) {
			if (p->n == 0 || !p->accept) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			if (p->accept(a, p, &how)) break;
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (p->cursor != was || a->in.presses > 0) dirty = true;

		now = plat_now_ms();
		if (tick_theme(a)) dirty = true;
		if (dirty || now >= due) {
			uint32_t wait = UINT32_MAX;

			page_draw(a, p, now, &wait);
			plat_draw_osd(a->r);
			plat_present();
			due = now + (wait < 1000 ? wait : 1000);
			dirty = false;
		}
		ui_frame_rest(8);
	}
	g_base_page = base_page;
	g_base_ctx = base_ctx;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return how;
}

/* ---- what the pages share ----------------------------------------------------- */

/* A row's picture: a cover DS_ROWS_THUMB square, in the row's middle */
SDL_Rect mpage_thumb_box(SDL_Rect box)
{
	return (SDL_Rect){ box.x, box.y + (box.h - DS_ROWS_THUMB) / 2, DS_ROWS_THUMB, DS_ROWS_THUMB };
}

/* A row's mark in the same place: a tile of **raised** with the mark on it */
void mpage_thumb_mark(SDL_Renderer *r, SDL_Rect box, ui_glyph g, bool focus)
{
	SDL_Rect t = mpage_thumb_box(box);

	ui_round_rect(r, &t, DS_RELATED, ui_col(theme()->raised, 255));
	ui_glyph_draw(r, g, t.x + t.w / 2, t.y + t.h / 2, DS_HINT_GLYPH,
	              focus ? UI_TEXT : UI_TEXT_SOFT);
}

/* A full-width list: from the page's margins, as many rows as the List
 * view's rows take */
void mpage_wide(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	p->col = (SDL_Rect){ sf->sys.x, b->list.y, sf->sys.w, 0 };
	p->rows = b->media.h / p->row_h;
}

/* A clip preview and a live queue resolve their order differently. Only the
 * visible rows ask the thumbnail cache for art. */
typedef struct {
	mpage *page;
	int (*track)(void *, int);
} queue_rows;

static void queue_row(void *ctx, SDL_Renderer *r, int i, SDL_Rect row, bool focus, unsigned phase, uint32_t *wait)
{
	const queue_rows *q = ctx;
	mpage *p = q->page;
	const int tr = q->track(p->ctx, i);
	const char *path = tr >= 0 && tr < g_mp4.ntracks ? g_mp4.tracks[tr].path : NULL;
	const int cy = row.y + row.h / 2, side = DS_LINE_LABEL;
	const bool active = p->mark_of && p->mark_of(p->ctx, i) == UI_GLYPH_PLAY;
	const SDL_Color ink = focus ? ui_col(theme()->on_accent, 255) : UI_TEXT;
	const SDL_Color soft = focus ? ink : UI_TEXT_SOFT;
	TTF_Font *small = page_font(PAGE_CHROME);
	char by[256] = "", time[32] = "";
	int ms = 0;
	SDL_Rect art = {row.x, cy - side / 2, p->videos ? side * 16 / 9 : side, side};
	SDL_Texture *pic = NULL;
	if (path && p->videos) {
		const mi_video *v = mp4idx_video(path);
		if (v) ms = v->ms;
		ml_clip_artist(&g_mp4.tracks[tr], by, sizeof by);
		pic = mp4thumb_video(p->a, tr, art.w * 2);
	} else if (path) {
		const ms_lib *m = music_model();
		const int song = m ? ms_song_at(&g_mp4, m, path) : -1;
		if (song >= 0) {
			const ms_song *s = &m->songs[song];
			ms = s->ms;
			SDL_strlcpy(by, s->artist, sizeof by);
			pic = mp4thumb(p->a, s->album, MPAGE_THUMB_PX);
		}
	}
	if (!by[0] && p->end_of) SDL_strlcpy(by, p->end_of(p->ctx, i), sizeof by);
	if (pic) mb_image_in(r, pic, art, DS_RELATED, true);
	else mpage_thumb_mark(r, art, p->videos ? UI_GLYPH_FILM : UI_GLYPH_NOTE, focus);
	int end = row.x + row.w;
	if (active) {
		const bool playing = mp4c_playing();
		for (int bar = 0; bar < 3; ++bar) {
			int h = playing ? (bar == 0 ? 22 : bar == 1 ? 32 : 14) : DS_RELATED;
			const SDL_Rect level = {end - DS_HINT_GLYPH + bar * DS_HINT_GAP, cy - h / 2, DS_RELATED, h};
			ui_round_rect(r, &level, DS_RELATED / 2, focus ? ink : ui_col(theme()->accent_ink, 255));
		}
		end -= DS_HINT_GLYPH + DS_SECTION;
	} else if (ms > 0) {
		mmss(time, sizeof time, ms / 1000.0);
		ui_text_tabular(r, small, time, end, ui_cap_y(small, cy), 1, soft);
		end -= ui_text_tabular_width(small, time) + DS_SECTION;
	}
	const int x = art.x + art.w + DS_ROWS_LEAD_GAP, room = end - x;
	const char *name = p->name_of(p->ctx, i);
	char fit[LB_LINE];
	if (!focus) {
		ui_fit_text(page_font(PAGE_META), name, fit, sizeof fit, room);
		name = fit;
	}
	mb_text_line(r, page_font(PAGE_META), name, x, cy - (by[0] ? DS_LINE_CHROME / 2 : 0),
	             room, ink, phase, wait);
	if (by[0]) {
		ui_fit_text(small, by, fit, sizeof fit, room);
		ui_text(r, small, fit, x, ui_cap_y(small, cy + DS_LINE_META / 2), -1, soft);
	}
}

void mpage_queue_body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait, int (*track_of)(void *, int))
{
	char title[LB_LINE], fit[LB_LINE];
	TTF_Font *head = page_font(PAGE_ACTION);
	const int top = sf->sys.y - DS_HINT_GAP, pitch = DS_LIST_ROW + DS_SECTION;
	const int height = sf->keys.y - DS_SECTION - top;
	p->rows = SDL_max(1, height / pitch);
	snprintf(title, sizeof title, "%s · %d / %d", T(S_MP4_UP_NEXT), p->n ? p->cursor + 1 : 0, p->n);
	ui_fit_text(head, title, fit, sizeof fit, 2 * header_half());
	if (!hometoast_on()) ui_text(a->r, head, fit, ZYPEROS_SCREEN_W / 2, ui_cap_y(head, TOPBAR_MID), 0, UI_TEXT);
	queue_rows data = {p, track_of};
	const ds_rows rows = {
		.col = {sf->sys.x + DS_ROWS_PLATE_OUT, top, sf->sys.w - 2 * DS_ROWS_PLATE_OUT, height},
		.rows = p->rows, .row_h = pitch, .count = p->n, .cursor = p->cursor,
		.accent = true, .draw_row = queue_row, .every = in_held_every(&a->in),
	};
	const uint32_t next = ds_rows_draw(&p->m, a->r, &rows, &data, plat_now_ms(), mq_phase(MQ_ROWS, p->cursor, p->n));
	if (next < *wait) *wait = next;
}

/* ---- the bottom menu over a page ------------------------------------------------ */

int bottom_menu_run(app *a, bottom_run *b, bool rise)
{
	const unsigned gen = g_mp4_gen;
	int picked = BOTTOM_CLOSED;
	uint32_t due = 0;
	bool dirty = true;
	select_end end;

	/* What Quick Settings asked over a menu before this one is the screen's
	 * under them both (mp4_quick) */
	if (sheet_mp4_asks() != SHEET_ASKS_NOTHING) return BOTTOM_CLOSED;

	if (b->rows) b->rows(b);
	if (b->m.nrows < 1) return BOTTOM_CLOSED;
	if (b->m.sel < 0 || b->m.sel >= b->m.nrows) b->m.sel = 0;
	b->m.first = ds_bottom_menu_first(b->m.first, b->m.sel, b->m.nrows);
	b->m.at = 0;
	if (shot_path) {
		/* A shot: at rest over its page, once */
		b->under(a, b->under_ctx);
		ds_bottom_menu_draw(a->r, &b->m, anim_now());
		return BOTTOM_CLOSED;
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();
	if (rise && !(b->m.at = anim_now())) b->m.at = 1;
	while (!want_quit && a->running) {
		uint32_t now;
		int d;

		mp4_screen_poll();
		mp4_input(a);
		if (!a->running || mp4_display_changed(a)) { picked = BOTTOM_GONE; break; }
		if (a->in.quit_requested) { a->running = false; break; }
		if (usb_questions(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (g_mp4_gone) { picked = BOTTOM_GONE; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mp4_power(a); picked = BOTTOM_GONE; break; }
		if ((end = page_select(a, NULL)) != SELECT_NOT) {
			mp4_input_reset();
			if (end == SELECT_GONE || g_mp4_gone || !a->running) { picked = BOTTOM_GONE; break; }
			/* The sheet's song, MP4 to close, or a library read again: the
			 * menu closes, and the screen under it sees to that */
			if (end == SELECT_RESUME || sheet_mp4_asks() != SHEET_ASKS_NOTHING || gen != g_mp4_gen) break;
			dirty = true;
			continue;
		}
		if (select_waits()) dirty = true;    /* the frame it keeps is drawn now */
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_X] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (in_repeat(&a->in, IN_UP))   b->m.sel = list_step_heard(a, IN_UP, b->m.nrows, b->m.sel);
		if (in_repeat(&a->in, IN_DOWN)) b->m.sel = list_step_heard(a, IN_DOWN, b->m.nrows, b->m.sel);
		b->m.first = ds_bottom_menu_first(b->m.first, b->m.sel, b->m.nrows);
		d = a->in.pressed[IN_RIGHT] ? 1 : a->in.pressed[IN_LEFT] ? -1 : 0;
		if (d && !b->m.row[b->m.sel].dead && b->turn && b->turn(b, b->m.sel, d)) uisound_play(DS_SOUND_MOVE);
		if (a->in.pressed[IN_ACCEPT]) {
			if (b->m.row[b->m.sel].dead) {
				uisound_play(DS_SOUND_DENY);
			} else if (b->turn && b->turn(b, b->m.sel, 1)) {
				uisound_play(DS_SOUND_MOVE);
			} else {
				uisound_play(DS_SOUND_ACCEPT);
				picked = b->m.sel;
				break;
			}
		}
		if (mp4_keys_chord(a)) {
			mp4_locked(a);
			if (!a->running || g_mp4_gone) { picked = BOTTOM_GONE; break; }
			dirty = true;
			continue;
		}
		if (a->in.presses > 0) dirty = true;
		if (tick_theme(a)) dirty = true;
		now = plat_now_ms();
		/* Coming up, and over a page that moves by itself: every frame */
		if (b->live || (b->m.at && anim_now() - b->m.at < DS_MS_MOVE)) dirty = true;
		if (dirty || (int32_t)(now - due) >= 0) {
			if (b->rows) b->rows(b);
			b->under(a, b->under_ctx);
			ds_bottom_menu_draw(a->r, &b->m, anim_now());
#ifdef ZYPEROS_DESK
			/* In front for tools/desk's `state`, not the page just drawn under it */
			desk_note_focus(b->m.title ? b->m.title : "", b->m.sel, b->m.row[b->m.sel].word ? b->m.row[b->m.sel].word : "");
#endif
			plat_draw_osd(a->r);
			plat_present();
			due = now + 1000;
			dirty = false;
		}
		ui_frame_rest(8);
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();
	return picked;
}
