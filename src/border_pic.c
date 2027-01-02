/* SPDX-License-Identifier: GPL-3.0-only */
/* The Border's pictures. See src/border_pic.h. */
#include "border_pic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "db.h"
#include "i18n.h"
#include "dmodepreview.h"
#include "handframe.h"
#include "platform.h"

bool border_own_path(const system_cfg *s, char *out, size_t n)
{
	return border_own_find(P_CARD, s->folder, s->tag, out, n);
}

bool border_blur_here(void)
{
	/* Where Diatom draws every frame with the GPU, as it draws the old
	 * screens' shaders (the profile's gpu_shaders: the Pixel 2, the host, a
	 * Brick test kit's GPU path); a CPU path would paint every page again
	 * ten times a second */
	return plat_gpu_shaders();
}

bool border_room_kept(const app *a, int sys)
{
	const system_cfg *s = &a->sys.systems[sys];
	int sw, sh, fw, fh;
	bool known;
	double aspect;

	dmode_source_of(s->tag, &sw, &sh);
	aspect = dmode_shape_of(s->tag, &known);
	dmode_surface(&fw, &fh);
	return border_room(DMODES[a->view[sys].dmode].name, sw, sh, known ? aspect : 0.0, fw, fh);
}

border_offer border_offer_room(const app *a, int sys, bool room)
{
	const system_cfg *s = &a->sys.systems[sys];
	const hf_model *m = hf_model_for(s->tag);
	char own[CFG_STR * 3];
	int w, h, sc, gx, gy, gw, gh;
	bool frame, whole;

	dmode_surface(&w, &h);
	frame = m && hf_place(m, HF_CUT, w, h, &sc, &gx, &gy, &gw, &gh);
	whole = frame && hf_place(m, HF_WHOLE, w, h, &sc, &gx, &gy, &gw, &gh);
	return border_offer_make(room, border_blur_here(), room && border_own_path(s, own, sizeof own), frame, whole);
}

border_offer border_offer_for(const app *a, int sys)
{
	return border_offer_room(a, sys, border_room_kept(a, sys));
}

border_kind border_load_room(const app *a, int sys, bool room)
{
	const system_cfg *s = &a->sys.systems[sys];
	char key[CFG_STR + 16], v[16];

	border_key(s->tag, key, sizeof key);
	db_get_str(db_dev(), key, v, sizeof v, border_id(BORDER_OFF));
	return border_in_mode(border_shown(border_parse(v), border_offer_room(a, sys, room)),
	                      DMODES[a->view[sys].dmode].name);
}

border_kind border_load(const app *a, int sys)
{
	return border_load_room(a, sys, border_room_kept(a, sys));
}

bool border_choose(app *a, int sys, int d, bool room)
{
	const system_cfg *s = &a->sys.systems[sys];
	const border_kind k = border_step(border_load_room(a, sys, room), d, border_offer_room(a, sys, room));
	char key[CFG_STR + 16];
	int i;

	border_key(s->tag, key, sizeof key);
	db_set_str(db_dev(), key, border_id(k));
	if (!border_is_frame(k) || !strcmp(DMODES[a->view[sys].dmode].name, "integer")) return false;
	for (i = 0; i < DMODE_COUNT; i++)
		if (!strcmp(DMODES[i].name, "integer")) a->view[sys].dmode = i;
	return true;
}

void border_own_made_path(const system_cfg *s, char *out, size_t n)
{
	snprintf(out, n, "%s/borders/%s.dtov", P_USERDATA, s->tag);
}

bool border_own_made_for(const system_cfg *s, const char *png, const char *ram, char *made, size_t n)
{
	char key[CFG_STR * 4];
	SDL_Surface *pic;
	int w, h;
	bool ok;

	dmode_surface(&w, &h);
	border_own_made_path(s, made, n);
	border_own_key(png, w, h, key, sizeof key);
	if (border_own_made_is(made, key)) return true;
	if (!(pic = border_own_surface(png, w, h))) return false;
	ok = border_own_made_put(pic, made, key);
	/* A card with no room, or one that takes no write: the picture from
	 * memory's own file for this start, as before there was a made one */
	if (!ok && ram && border_write_dtov(pic, ram)) ok = snprintf(made, n, "%s", ram) < (int)n;
	SDL_FreeSurface(pic);
	return ok;
}

SDL_Surface *border_own_cached(const system_cfg *s, char *path, size_t n)
{
	static char put_for[CFG_STR * 4];
	char file[CFG_STR * 3], made[CFG_STR * 3];
	SDL_Surface *pic;
	int w, h;

	if (!border_own_path(s, file, sizeof file)) { if (n) path[0] = 0; return NULL; }
	dmode_surface(&w, &h);
	pic = border_own_kept(file, w, h, path, n);
	/* The list drew it: the picture a game's start sends is this one, kept
	 * as a file, so the start decodes nothing */
	if (pic && strcmp(put_for, path)) {
		border_own_made_path(s, made, sizeof made);
		/* Asked once for each picture, also where the card did not take
		 * it: a list draws this every frame (border_send then makes it) */
		if (!border_own_made_is(made, path)) border_own_made_put(pic, made, path);
		snprintf(put_for, sizeof put_for, "%s", path);
	}
	return pic;
}

const char *border_color_label(const char *word)
{
	static const struct { const char *word; str_id id; } NAMES[] = {
		{ "yellow", S_GAMEMENU_COLOR_YELLOW }, { "red", S_GAMEMENU_COLOR_RED },
		{ "purple", S_GAMEMENU_COLOR_PURPLE }, { "green", S_GAMEMENU_COLOR_GREEN },
		{ "teal", S_GAMEMENU_COLOR_TEAL }, { "clear_purple", S_GAMEMENU_COLOR_CLEAR_PURPLE },
	};
	size_t i;

	for (i = 0; word && i < sizeof NAMES / sizeof NAMES[0]; i++)
		if (!strcmp(word, NAMES[i].word)) return T(NAMES[i].id);
	return word ? word : "";
}

const char *border_color_value(const app *a, int sys)
{
	const hf_model *m = hf_model_for(a->sys.systems[sys].tag);
	border_kind k = border_load(a, sys);

	if (!m || m->ncolors < 2 || (k != BORDER_HANDHELD && k != BORDER_WHOLE)) return NULL;
	return border_color_label(m->color_name[border_color_load(a, sys)]);
}

void border_color_step(const app *a, int sys, int d)
{
	const hf_model *m = hf_model_for(a->sys.systems[sys].tag);
	char key[CFG_STR + 16];
	int c;

	if (!m || m->ncolors < 2) return;
	c = ((border_color_load(a, sys) + (d < 0 ? -1 : 1)) % m->ncolors + m->ncolors) % m->ncolors;
	snprintf(key, sizeof key, "border_color.%s", a->sys.systems[sys].tag);
	db_set_int(db_dev(), key, c);
}

border_kind border_color_kind(const app *a, int sys)
{
	return border_offer_for(a, sys).whole ? BORDER_WHOLE : border_load(a, sys);
}

int border_color_load(const app *a, int sys)
{
	const system_cfg *s = &a->sys.systems[sys];
	const hf_model *m = hf_model_for(s->tag);
	char key[CFG_STR + 16];
	int c;

	if (!m) return 0;
	snprintf(key, sizeof key, "border_color.%s", s->tag);
	c = db_get_int(db_dev(), key, 0);
	return c >= 0 && c < m->ncolors ? c : 0;
}

#define BORDER_FRAME_MADE_AS 1

static bool border_frame_place(const app *a, int sys, border_kind kind, const hf_model **mp,
                               int *w, int *h, int *gx, int *gy, int *gw, int *gh)
{
	const hf_model *m = hf_model_for(a->sys.systems[sys].tag);
	int scale;

	if (!m || (kind != BORDER_HANDHELD && kind != BORDER_WHOLE)) return false;
	dmode_surface(w, h);
	if (!hf_place(m, kind == BORDER_WHOLE ? HF_WHOLE : HF_CUT, *w, *h, &scale, gx, gy, gw, gh))
		return false;
	if (mp) *mp = m;
	return true;
}

static SDL_Surface *border_frame_render(const hf_model *m, int color, int w, int h,
                                        int gx, int gy, int gw, int gh)
{
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);

	if (!s) return NULL;
	/* ARGB8888 on a little-endian CPU is B, G, R, A in memory: hf's BGRA,
	 * rows packed; pitch w * 4 for 32-bit surfaces SDL makes */
	if (s->pitch != w * 4) { SDL_FreeSurface(s); return NULL; }
	hf_render(m, color, w, h, gx, gy, gw, gh, (uint8_t *)s->pixels);
	return s;
}

SDL_Surface *border_frame_surface(const app *a, int sys, border_kind kind, int color,
                                  int *gx, int *gy, int *gw, int *gh)
{
	const hf_model *m;
	int w, h;

	if (!border_frame_place(a, sys, kind, &m, &w, &h, gx, gy, gw, gh)) return NULL;
	return border_frame_render(m, color, w, h, *gx, *gy, *gw, *gh);
}

void border_frame_made_path(const system_cfg *s, char *out, size_t n)
{
	snprintf(out, n, "%s/borders/%s-frame.dtov", P_USERDATA, s->tag);
}

bool border_frame_made_for(const app *a, int sys, border_kind kind, int color,
                           const char *ram, char *made, size_t n,
                           int *gx, int *gy, int *gw, int *gh)
{
	const system_cfg *s = &a->sys.systems[sys];
	const hf_model *m;
	char key[160];
	SDL_Surface *pic;
	int w, h;
	bool ok;

	if (color < 0) color = border_color_load(a, sys);
	if (!border_frame_place(a, sys, kind, &m, &w, &h, gx, gy, gw, gh)) return false;
	border_frame_made_path(s, made, n);
	snprintf(key, sizeof key, "frame:%s:%s:%d.%dx%d.%dx%d+%d+%d.%d",
	         s->tag, border_id(kind), color, w, h, *gw, *gh, *gx, *gy, BORDER_FRAME_MADE_AS);
	if (border_own_made_is(made, key)) return true;
	if (!(pic = border_frame_render(m, color, w, h, *gx, *gy, *gw, *gh))) return false;
	ok = border_own_made_put(pic, made, key);
	/* Fall back to RAM when the card refuses writes */
	if (!ok && ram && border_write_dtov(pic, ram)) ok = snprintf(made, n, "%s", ram) < (int)n;
	SDL_FreeSurface(pic);
	return ok;
}

SDL_Surface *border_frame_cached(const app *a, int sys, border_kind kind, int color, char *key, size_t n,
                                 SDL_Rect *at)
{
	static SDL_Surface *kept;
	static char of[96];
	static SDL_Rect kept_at;
	int gx, gy, gw, gh;

	if (color < 0) color = border_color_load(a, sys);

	snprintf(key, n, "frame:%s:%s:%d", a->sys.systems[sys].tag, border_id(kind), color);
	if (kept && !strcmp(of, key)) {
		*at = kept_at;
		return kept;
	}
	if (kept) SDL_FreeSurface(kept);
	kept = border_frame_surface(a, sys, kind, color, &gx, &gy, &gw, &gh);
	kept_at = (SDL_Rect){ gx, gy, gw, gh };
	snprintf(of, sizeof of, "%s", kept ? key : "");
	*at = kept_at;
	return kept;
}

static bool border_prepare(app *a, int sys, char *made, size_t made_n, char *rect, size_t rect_n, bool log)
{
	const system_cfg *s = &a->sys.systems[sys];
	border_kind k = border_load(a, sys);

	if (k == BORDER_HANDHELD || k == BORDER_WHOLE) {
		int gx, gy, gw, gh;

		if (border_frame_made_for(a, sys, k, -1, BORDER_FILE, made, made_n, &gx, &gy, &gw, &gh)) {
			/* The window with it: the game at the frame's own scale */
			snprintf(rect, rect_n, "\trect=%dx%d+%d+%d", gw, gh, gx, gy);
			return true;
		}
		if (log) fprintf(stderr, "border: %s: no frame drawn\n", s->name);
		return false;
	}
	if (k == BORDER_OWN) {
		char png[CFG_STR * 3];

		/* The picture at the surface's size, made when it was chosen: no
		 * PNG is decoded at a game's start while its file is the same */
		if (border_own_path(s, png, sizeof png) && border_own_made_for(s, png, BORDER_FILE, made, made_n)) {
			rect[0] = '\0';
			return true;
		}
		if (log) fprintf(stderr, "border: %s: cannot use %s\n", s->name, png[0] ? png : "(no picture)");
		return false;
	}
	return false;
}

void border_run_keys(app *a, int sys, char *keys, size_t n)
{
	char made[CFG_STR * 3], rect[64];
	size_t used = strlen(keys);

	if (!border_prepare(a, sys, made, sizeof made, rect, sizeof rect, false)) return;
	if (used + 6 + strlen(made) + strlen(rect) + 2 <= n)
		snprintf(keys + used, n - used, "%spath=%s%s", keys[0] ? "\t" : "", made, rect);
}

void border_send(app *a, int sys)
{
	border_kind k = border_load(a, sys);
	char made[CFG_STR * 3], rect[64];

	if (k == BORDER_BLUR) {
		plat_resident_line("SETBORDER\tblur=1");
		return;
	}
	if (border_prepare(a, sys, made, sizeof made, rect, sizeof rect, true)) {
		plat_resident_line("SETBORDER\tpath=%s%s", made, rect);
		return;
	}
	plat_resident_line("SETBORDER");
}
