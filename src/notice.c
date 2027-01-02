/* SPDX-License-Identifier: GPL-3.0-only */
/* See notice.h for why the launcher draws this and Diatom shows it. */
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "i18n.h"
#include "notice.h"
#include "vidstill_img.h"
#include "mp4look.h"
#include "noticeart.h"
#include "platform.h"
#include "private.h"
#include "toastplace.h"
#include "ui.h"

#define NOTICE_MAX_W 1024        /* Diatom refuses anything wider or taller */
#define NOTICE_MAX_H 256

/* One pixel of the destination, straight alpha, BGRA byte order - which is
 * what SDL_PIXELFORMAT_ARGB8888 already is in memory on a little-endian host,
 * and both ends of this are little-endian.
 *
 * Laid over what is there by how much of it there is: over nothing, the
 * color as it is at its own alpha. It used to mix the color with the
 * destination's bytes as if they were an opaque color, and the buffer starts
 * as transparent black, so the 85% slab was stored 15% of the way to black -
 * unseen on a dark slab, and a grey one where Light's is surface. */
static void blend(uint8_t *dst, unsigned b, unsigned g, unsigned r, unsigned a)
{
	unsigned keep, out;

	if (a == 0) return;
	if (a == 255) {
		dst[0] = (uint8_t)b; dst[1] = (uint8_t)g;
		dst[2] = (uint8_t)r; dst[3] = 255;
		return;
	}
	keep = dst[3] * (255 - a);     /* the destination's share, times 255 */
	out = a * 255 + keep;          /* the alpha this leaves, times 255 */
	dst[0] = (uint8_t)((b * a * 255 + dst[0] * keep + out / 2) / out);
	dst[1] = (uint8_t)((g * a * 255 + dst[1] * keep + out / 2) / out);
	dst[2] = (uint8_t)((r * a * 255 + dst[2] * keep + out / 2) / out);
	dst[3] = (uint8_t)((out + 127) / 255);
}

/* `s` in `f` with its baseline at `base`, `k` pixels a pixel of the face's:
 * the launcher's faces are open at its canvas's size, and a panel of fewer
 * pixels takes each of its own as the mean of those it covers. */
static void draw_text(uint8_t *out, int ow, int oh, TTF_Font *f, const char *s, int x, int base,
                      float k, SDL_Color col)
{
	SDL_Surface *t;
	int w, h, top, dx, dy;

	if (!f || !s || !*s || k <= 0) return;
	t = ui_text_surface(f, s, col);
	if (!t) return;
	w = (int)ceilf(t->w * k);
	h = (int)ceilf(t->h * k);
	top = base - (int)lroundf((TTF_FontAscent(f) + ui_text_overhang(f, s)) * k);
	for (dy = 0; dy < h; dy++) {
		const float y0 = dy / k, y1 = (dy + 1) / k;

		if (top + dy < 0 || top + dy >= oh) continue;
		for (dx = 0; dx < w; dx++) {
			const float x0 = dx / k, x1 = (dx + 1) / k;
			float sum = 0;
			int sx, sy;

			if (x + dx < 0 || x + dx >= ow) continue;
			for (sy = (int)y0; sy < t->h && sy < y1; sy++) {
				const uint8_t *row = (const uint8_t *)t->pixels + (size_t)sy * t->pitch;
				const float hy = fminf(y1, sy + 1) - fmaxf(y0, sy);

				for (sx = (int)x0; sx < t->w && sx < x1; sx++)
					sum += row[sx * 4 + 3] * hy * (fminf(x1, sx + 1) - fmaxf(x0, sx));
			}
			blend(out + ((size_t)(top + dy) * ow + x + dx) * 4, col.b, col.g, col.r,
			      (unsigned)lroundf(fminf(255.0f, sum * k * k)));
		}
	}
	SDL_FreeSurface(t);
}

/* A picture `h` pixels tall, as wide as its shape makes it or `square`, or
 * NULL */
static SDL_Surface *picture_load(const char *path, int h, bool square)
{
	SDL_Surface *img, *argb, *out;
	int w;

	if (!path || !*path || h <= 0) return NULL;
	/* A recording's is the still it carries */
	if (!(img = vidstill_named(path) ? vidstill_load(path) : IMG_Load(path))) return NULL;
	argb = SDL_ConvertSurfaceFormat(img, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(img);
	if (!argb) return NULL;
	w = square || argb->h <= 0 ? h : (int)((long)h * argb->w / argb->h);
	if (w < 1) w = 1;
	if (w > h * 3) w = h * 3;
	out = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
	if (out) {
		SDL_SetSurfaceBlendMode(argb, SDL_BLENDMODE_NONE);
		if (SDL_BlitScaled(argb, NULL, out, NULL) != 0) {
			SDL_FreeSurface(out);
			out = NULL;
		}
	}
	SDL_FreeSurface(argb);
	return out;
}

/* A picture laid on the slab as it is, only where the slab is */
static void lay(uint8_t *px, int w, int h, const SDL_Surface *a, int ax, int ay)
{
	int x, y;

	for (y = 0; y < a->h; y++) {
		const uint8_t *row = (const uint8_t *)a->pixels + (size_t)y * a->pitch;

		if (ay + y < 0 || ay + y >= h) continue;
		for (x = 0; x < a->w; x++) {
			uint8_t *dst;

			if (ax + x < 0 || ax + x >= w) continue;
			dst = px + ((size_t)(ay + y) * w + ax + x) * 4;
			if (dst[3] == 255) blend(dst, row[x * 4 + 0], row[x * 4 + 1], row[x * 4 + 2], row[x * 4 + 3]);
		}
	}
}

/* Signed distances, in the mark's own units: to a disc, and to a capsule, the
 * segment a-b fattened by r */
static double sd_disc(double x, double y, double cx, double cy, double r)
{
	return sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r;
}

static double sd_capsule(double x, double y, double ay, double by, double r)
{
	/* upright: a and b on x = 0 */
	double t = (y - ay) / (by - ay);

	if (t < 0.0) t = 0.0;
	if (t > 1.0) t = 1.0;
	return sd_disc(x, y, 0.0, ay + (by - ay) * t, r);
}

/* The thermometer, `size` pixels tall and half as wide, antialiased by its
 * distance as the slab's corners are: a stem and a bulb outlined in a
 * 3.4-unit stroke of `ink`, and the mercury, a disc in the bulb and a bar up
 * the stem, in `fill`, in a 28 x 56 box (the battery and heat lab's,
 * design/mock). ARGB8888 pixels, straight alpha. */
SDL_Surface *notice_heat_mark(int size, ds_rgb ink, ds_rgb fill)
{
	SDL_Surface *s;
	int w = (size + 1) / 2, x, y;
	double k = 56.0 / size;   /* units a pixel */

	if (size <= 0) return NULL;
	s = SDL_CreateRGBSurfaceWithFormat(0, w, size, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s) return NULL;
	for (y = 0; y < size; y++) {
		uint8_t *row = (uint8_t *)s->pixels + (size_t)y * s->pitch;

		for (x = 0; x < w; x++) {
			double ux = (x + 0.5) * k - 14.0, uy = (y + 0.5) * k - 26.0;
			double body = fmin(sd_capsule(ux, uy, -18.0, 9.0, 6.0),
			                   sd_disc(ux, uy, 0.0, 17.0, 10.0));
			double merc = fmin(sd_disc(ux, uy, 0.0, 17.0, 6.0),
			                   sd_capsule(ux, uy, -12.0, 16.0, 2.4)) / k;
			double ring = (fabs(body) - 1.7) / k;   /* in pixels */
			double am = 0.5 - merc, ar = 0.5 - ring, a;
			const ds_rgb *c;

			am = am < 0.0 ? 0.0 : am > 1.0 ? 1.0 : am;
			ar = ar < 0.0 ? 0.0 : ar > 1.0 ? 1.0 : ar;
			/* The two never meet (the mercury is inside the stroke's gap),
			 * so a pixel is one or the other */
			c = am >= ar ? &fill : &ink;
			a = am >= ar ? am : ar;
			row[x * 4 + 0] = c->b;
			row[x * 4 + 1] = c->g;
			row[x * 4 + 2] = c->r;
			row[x * 4 + 3] = (uint8_t)(a * 255.0 + 0.5);
		}
	}
	return s;
}

float notice_scale(void)
{
	const device_profile *p = plat_profile();

	return mp4t_px_per_unit(p->screen.panel_w, p->screen.panel_h, p->screen.turn, p->screen.active_h_mm);
}

void notice_place(SDL_FRect *at, bool bar_up)
{
	const float s = notice_scale();
	const int w = (int)lroundf(at->w * s), surface = (int)lroundf(ZYPEROS_SCREEN_W * s);

	at->x = toast_place_x(surface, w) / s;
	at->y = toast_place_y(s, bar_up) / s;
}

SDL_Texture *notice_texture(SDL_Renderer *r, const char *path, SDL_FRect *at)
{
	FILE *f = fopen(path, "rb");
	SDL_Texture *t = NULL;
	SDL_Surface *s = NULL;
	unsigned char hd[8];

	if (!f) return NULL;
	if (fread(hd, 1, 8, f) == 8 && !memcmp(hd, "DTOV", 4)) {
		const int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8;

		s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
		if (s && fread(s->pixels, 4, (size_t)w * h, f) == (size_t)w * h) t = SDL_CreateTextureFromSurface(r, s);
		if (t) {
			SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
			SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
			at->w = w / notice_scale();
			at->h = h / notice_scale();
			notice_place(at, false);
		}
	}
	if (s) SDL_FreeSurface(s);
	fclose(f);
	return t;
}

static bool file_write(const char *path, const uint8_t *px, const toast_box *b, bool slot)
{
	const int head[2] = { b->w, b->h }, at[4] = { b->pic.x, b->pic.y, b->pic.w, 0 };
	unsigned char hdr[8], tr[12];
	FILE *f = fopen(path, "wb");
	bool ok;
	int k;

	if (!f) return false;
	memcpy(hdr, "DTOV", 4);
	memcpy(tr, "SLOT", 4);
	for (k = 0; k < 2; k++) { hdr[4 + k * 2] = (unsigned char)head[k]; hdr[5 + k * 2] = (unsigned char)(head[k] >> 8); }
	for (k = 0; k < 4; k++) { tr[4 + k * 2] = (unsigned char)at[k]; tr[5 + k * 2] = (unsigned char)(at[k] >> 8); }
	ok = fwrite(hdr, 1, sizeof hdr, f) == sizeof hdr &&
	     fwrite(px, 4, (size_t)b->w * b->h, f) == (size_t)b->w * b->h &&
	     (!slot || fwrite(tr, 1, sizeof tr, f) == sizeof tr);
	/* The close is where a buffered write lands, and where a full /tmp says
	 * so. A file cut short is not one to hand Diatom: false, and the caller
	 * sends no OVERLAY line for it. */
	return fclose(f) == 0 && ok;
}

/* The toast at its widest, in panel pixels. Diatom refuses an overlay wider
 * than the panel rather than clip it, so a long name must be cut here: 144 of
 * the achievement titles in the 180-ROM test library are over 40 characters
 * and the longest is 64. A margin off the panel's edges too, so it reads as
 * laid over the game. */
static int widest(float s)
{
	const int w = (int)(ZYPEROS_SCREEN_W * s) * 7 / 8;

	return w > NOTICE_MAX_W ? NOTICE_MAX_W : w;
}

float notice_head_k(void)
{
	return ui_font(UI_F_TITLE) ? (float)ui_font_line(UI_F_META) / (float)ui_font_line(UI_F_TITLE) : 1.0f;
}

static TTF_Font *head_font(void) { return ui_font(UI_F_TITLE) ? ui_font(UI_F_TITLE) : ui_font(UI_F_META); }

int notice_head_w(const char *s)
{
	return (int)ceilf(ui_text_width(head_font(), s) * notice_head_k());
}

static toast_want slab_want(int stand_w, float s)
{
	return (toast_want){ .pic_w = (int)lroundf(stand_w * s), .pic_h = stand_w > 0 ? toast_pic_h(s) : 0 };
}

int notice_room(int stand_w)
{
	const float s = notice_scale();
	const toast_want q = slab_want(stand_w, s);

	return (int)(toast_text_room(&q, s, widest(s)) / s);
}

uint8_t *notice_slab(const char *head, int stand_w, int head_w, int body_w, int theme_ix, toast_box *b)
{
	const ds_theme *t = theme_at(theme_ix);
	const float s = notice_scale();
	toast_want q = slab_want(stand_w, s);
	uint8_t *px;

	q.head_w = (int)ceilf(head_w * s);
	q.body_w = (int)ceilf(body_w * s);
	toast_layout(&q, s, b);
	if (!(px = malloc((size_t)b->w * b->h * 4))) return NULL;
	toast_paint((uint32_t *)(void *)px, b->w, b, &q, t, theme_ix == DS_DARK);
	if (head) draw_text(px, b->w, b->h, head_font(), head, b->text_x, b->head_base, s * notice_head_k(), ui_col(t->text, 255));
	return px;
}

/* `text` into `out`: one line cut to `room`, or with `whole` each of its
 * facts whole, on as many lines as it takes. How many, `max` at most. */
static int lay_lines(TTF_Font *f, const char *text, int room, bool whole, char (*out)[LB_LINE], int max)
{
	const char *at = text;
	char fact[512];
	int n = 0;

	if (!*text) return 0;
	if (!whole) {
		ui_fit_drawn(text);
		ui_fit_text(f, text, out[0], LB_LINE, room);
		return 1;
	}
	while (*at && n < max) {
		const char *end = strchr(at, '\n');
		const size_t len = end ? (size_t)(end - at) : strlen(at);

		snprintf(fact, sizeof fact, "%.*s", (int)len, at);
		ui_fit_drawn(fact);
		n += ui_balance_lines(f, fact, room, max - n, out + n);
		at += len + (end ? 1 : 0);
	}
	return n;
}

static int lines_w(TTF_Font *f, char (*lines)[LB_LINE], int n)
{
	int w = 0, i;

	for (i = 0; i < n; i++)
		if (ui_text_width(f, lines[i]) > w) w = ui_text_width(f, lines[i]);
	return w;
}

static uint8_t *pixels(const notice *n, int theme_ix, int key_w, const char *word, toast_box *b, int most)
{
#ifdef ZYPEROS_DESK
	/* One that did not work, or warns, has why or what to do under it
	 * (DESIGN.md 11.8): tools/i18n-shots.py fails on this line */
	if ((n->tone == TOAST_FAILED || n->tone == TOAST_WARNING) && !(n->body && *n->body))
		fprintf(stderr, "toast: no description: %s\n", n->head);
#endif
	static const toastart_id SIGN[TOAST_TONES] = {
		[TOAST_DONE] = TOASTART_S_OK, [TOAST_FAILED] = TOASTART_S_NO, [TOAST_WARNING] = TOASTART_S_WARN };
	TTF_Font *fb = ui_font(UI_F_META), *fh = head_font();
	const ds_theme *t = theme_at(theme_ix);
	const float s = notice_scale(), kh = s * notice_head_k();
	char lines[TOAST_LINES][LB_LINE], under[TOAST_LINES - 1][LB_LINE];
	SDL_Surface *pic = NULL, *zs = NULL;
	toast_want q = { .tone = n->tone, .value = n->value, .target = n->target };
	int room, zpad = 0, i;
	uint8_t *px;

	if (!fb || s <= 0) return NULL;
	if (n->slot) q.pic_w = q.pic_h = toast_pic_h(s);
	else if ((pic = picture_load(n->picture, toast_pic_h(s), n->square))) { q.pic_w = pic->w; q.pic_h = pic->h; }
	q.art = toastart(n->art, n->gray);
	q.sign = toastart(SIGN[n->tone], false);
	if (n->zyper && (zs = noticeart_zyper(toast_pic_h(s), false, t, &zpad))) q.end_w = zs->w;

	if (key_w > 0) {
		q.key_w = (int)lroundf(key_w * s);
		if (!word) word = "";
		ui_fit_drawn(word);
		q.word_w = (int)ceilf(ui_text_width(fb, word) * s);
	}

	room = toast_text_room(&q, s, widest(s));
	/* The description is never short of a line for a name that takes two: the
	 * name is cut to one (11.7) */
	q.bodies = lay_lines(fb, n->body ? n->body : "", (int)(room / s), n->whole, under, most - 1);
	q.heads = lay_lines(fh, n->head ? n->head : "", (int)(room / kh), n->whole, lines, q.bodies > most - 2 ? 1 : 2);
	memcpy(lines + q.heads, under, (size_t)q.bodies * sizeof *under);
#ifdef ZYPEROS_DESK
	/* Words that English needs more lines for are too long to read on a
	 * toast, and longer still in another language (11.8). The shots fail on
	 * this line too. */
	if (n->whole && i18n_lang() == LANG_EN && q.heads + q.bodies > TOAST_LINES_EN)
		fprintf(stderr, "toast: %d lines in English, %d at most: %s\n", q.heads + q.bodies, TOAST_LINES_EN, n->head);
#endif
	q.head_w = (int)ceilf(lines_w(fh, lines, q.heads) * kh);
	q.body_w = (int)ceilf(lines_w(fb, lines + q.heads, q.bodies) * s);
	if (q.head_w > room) q.head_w = room;
	if (q.body_w > room) q.body_w = room;

	toast_layout(&q, s, b);
	px = malloc((size_t)b->w * b->h * 4);
	if (px) {
		toast_paint((uint32_t *)(void *)px, b->w, b, &q, t, theme_ix == DS_DARK);
		if (pic) lay(px, b->w, b->h, pic, b->pic.x, b->pic.y);
		if (zs) lay(px, b->w, b->h, zs, b->end_x, (b->slab_h - zs->h) / 2);
		for (i = 0; i < q.heads + q.bodies; i++) {
			const bool h = i < q.heads;

			draw_text(px, b->w, b->h, h ? fh : fb, lines[i], b->text_x, b->base[i], h ? kh : s,
			          ui_col(h ? t->text : t->text_soft, 255));
		}
		if (key_w > 0) draw_text(px, b->w, b->h, fb, word, b->word_x, b->word_base, s, ui_col(t->text_soft, 255));
		/* A sign over a drawing; a picture says it by itself */
		if (!q.pic_w) toast_paint_sign((uint32_t *)(void *)px, b->w, b, &q);
	}
	if (pic) SDL_FreeSurface(pic);
	if (zs) SDL_FreeSurface(zs);
	return px;
}

uint8_t *notice_pixels(const notice *n, int theme_ix, int key_w, const char *word, toast_box *b)
{
	return pixels(n, theme_ix, key_w, word, b, TOAST_LINES);
}

int notice_render(const notice *n, const char *path, int theme_ix)
{
	const float s = notice_scale();
	SDL_Surface *key = NULL;
	toast_box b;
	uint8_t *px;
	bool ok;

	/* A private name would be in a recording: the file is drawn over the game
	 * by Diatom, where no mark hides it (src/private.h) */
	if (private_plain(n->head) != n->head || private_plain(n->body) != n->body) {
		fprintf(stderr, "notice: not drawn, a private name is in it\n");
		return 0;
	}
	/* No renderer here, so the glyph is pixels too, one to one as the rest */
	if (n->key && s > 0) key = ui_button_surface(n->key, (int)lroundf(NOTICE_KEY_SIZE * s), theme_at(theme_ix));
	px = pixels(n, theme_ix, key ? (int)ceilf(key->w / s) : 0, NULL, &b, NOTICE_GAME_LINES);
	if (px && key) lay(px, b.w, b.h, key, b.key_x, b.key_cy - key->h / 2);
	if (key) SDL_FreeSurface(key);
	ok = px && b.h <= NOTICE_MAX_H && file_write(path, px, &b, n->slot);
	free(px);
	return ok ? b.lines : 0;
}
