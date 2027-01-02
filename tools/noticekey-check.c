/* SPDX-License-Identifier: GPL-3.0-only */
/* "A friend can play", a toast with the menu's key at its right end, on every handheld in
 * config/handhelds, with the key that opens its menu, its own or each one the
 * player can choose (MENU Button):
 *
 *   - ui_button_surface's key is ui_button's: as wide, and its letters pixel
 *     for pixel but for the rings' edges, which are smoothed another way. The
 *     marks (dots, square, triangle) are held by their ink alone: the host's
 *     software renderer has no smoothing for them, so a small square is a row
 *     and a column larger there
 *   - in every language the line is whole beside it, never cut with dots, and
 *     the toast is no taller than Diatom takes
 *   - no key for the d-pad, the volume keys and a chord */
#include "../src/ui.h"
#include "../src/albumfit.h"
#include "../src/ds/button.h"
#include "../src/device/profile.h"
#include "../src/i18n.h"
#include "../src/notice.h"
#include "../src/platform.h"
#include "../src/toast.h"

#include <math.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void plat_draw_to_screen(void) {}
void zy_grid(void) {}
void zy_head(void) {}
void zy_rgb(void) {}
/* No picture on this toast */
bool vidstill_named(const char *path) { (void)path; return false; }
void *vidstill_bytes(FILE *f, size_t *n) { (void)f; (void)n; return NULL; }
FILE *card2io_fopen(const char *path, const char *mode) { (void)path; (void)mode; return NULL; }
albumfit_kind albumfit_size_mem(const void *b, size_t n, int *w, int *h) { (void)b; (void)n; (void)w; (void)h; return (albumfit_kind)0; }
/* ui_quit's, which this check never calls */
void ds_sysart_free(void) {}

static int fails;

static uint32_t px_of(const SDL_Surface *s, int x, int y)
{
	return ((const uint32_t *)(const void *)((const uint8_t *)s->pixels + (size_t)y * (size_t)s->pitch))[x];
}

static void same_key(SDL_Surface *screen, SDL_Renderer *r, const char *dev, const char *as, int size)
{
	const ds_rgb g = theme()->surface;
	const ds_key k = ds_key_of("MENU");
	const int w = ui_button_width("MENU", size);
	SDL_Surface *b = ui_button_surface("MENU", size, theme());
	long there = 0, here = 0;
	int off = 0;

	if (!b || b->w != w || b->h != size) {
		printf("noticekey: FAIL: %s, %s: %s\n", dev, as, b ? "another size than ui_button's" : "no key");
		fails++;
		SDL_FreeSurface(b);
		return;
	}
	SDL_SetRenderDrawColor(r, g.r, g.g, g.b, 255);
	SDL_RenderClear(r);
	ui_button(r, "MENU", w / 2 + 20, size / 2 + 20, size, UI_BUTTON_PLAIN);
	SDL_RenderPresent(r);
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < w; x++) {
			const uint32_t q = px_of(b, x, y);
			const int a = (int)(q >> 24), v = (int)(px_of(screen, x + 20, y + 20) >> 8 & 255);
			const int m = ((int)(q >> 8 & 255) * a + g.g * (255 - a)) / 255;

			off += abs(v - m) > 40;
			there += abs(v - g.g);
			here += abs(m - g.g);
		}
	}
	SDL_FreeSurface(b);
	if ((k.mark == DS_KEY_MARK_NONE && off) || labs(there - here) * (k.mark == DS_KEY_MARK_NONE ? 20 : 12) > there) {
		printf("noticekey: FAIL: %s, %s, %d high: %d pixels are not ui_button's, ink %ld for its %ld\n",
		       dev, as, size, off, here, there);
		fails++;
	}
}

/* Words of the launcher's own over a game: whole on two lines and three, three
 * at most, and inside the panel and what Diatom takes. A name is one line, cut. */
static void lines_of(const char *dev, const char *path)
{
	static const struct { const char *body; bool whole; int lines; } L[] = {
		{ "On", true, 2 },
		{ "Both players, open two-player mode in the game, and then start it again.", true, 3 },
		{ "One of them.\nAnd a further fact.\nAnd one more.\nAnd the last.", true, NOTICE_GAME_LINES },
		{ "Both players, open two-player mode in the game, and then start it again.", false, 2 },
	};

	for (size_t i = 0; i < sizeof L / sizeof L[0]; i++) {
		const notice n = { .head = "Multiplayer", .body = L[i].body, .art = TOASTART_PAD, .whole = L[i].whole };
		const int lines = notice_render(&n, path, 0);
		unsigned char h[8] = { 0 };
		FILE *f = fopen(path, "rb");
		const float u = notice_scale();
		int w = 0, tall = 0;

		if (f) {
			if (fread(h, 1, 8, f) == 8) { w = h[4] | h[5] << 8; tall = h[6] | h[7] << 8; }
			fclose(f);
		}
		if (lines != L[i].lines || !w || w > (int)(ZYPEROS_SCREEN_W * u) * 7 / 8 || tall > 256) {
			printf("noticekey: FAIL: %s, \"%.20s...\": %d lines for %d, %d by %d\n", dev, L[i].body, lines,
			       L[i].lines, w, tall);
			fails++;
		}
	}
}

int main(void)
{
#define ONE(id) &device_profile_##id,
	static const device_profile *const dev[] = { ZY_HANDHELDS(ONE) };
	static const struct { in_button as; const char *name; } as[] = {
		{ IN_NONE, "its own key" }, { IN_SELECT, "SELECT" }, { IN_L3, "L3" }, { IN_R3, "R3" }
	};
	const char *path = "build-native/noticekey.dtov";
	SDL_Surface *s;
	SDL_Renderer *r;
	int said = 0;

	SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
	if (SDL_Init(SDL_INIT_VIDEO) || TTF_Init()) return 1;
	s = SDL_CreateRGBSurfaceWithFormat(0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, 32, SDL_PIXELFORMAT_ARGB8888);
	r = SDL_CreateSoftwareRenderer(s);
	if (!r || !ui_init(r, "design/fonts/menu.ttf")) { printf("noticekey: FAIL: no fonts\n"); return 1; }
	for (size_t d = 0; d < sizeof dev / sizeof dev[0]; d++) {
		if (!plat_profile_select(dev[d]->id)) { printf("noticekey: FAIL: no %s\n", dev[d]->id); return 1; }
		ds_keys_set(dev[d]->buttons, dev[d]->n_buttons);
		for (size_t k = 0; k < sizeof as / sizeof as[0]; k++) {
			const float u = notice_scale();
			const int key = (int)lroundf(NOTICE_KEY_SIZE * u);

			ds_keys_menu_as(as[k].as);
			for (int t = 0; t < 2; t++) {
				theme_show(t);
				same_key(s, r, dev[d]->id, as[k].name, key);
				same_key(s, r, dev[d]->id, as[k].name, 48);
			}
			for (int l = 0; l < LANG_COUNT; l++) {
				i18n_set((lang)l);
				const notice n = { .head = T(S_MULTIPLAYER_ROW), .body = T(S_MULTIPLAYER_HINT),
				                   .art = TOASTART_PAD, .key = "MENU" };
				toast_want q = { .art = toastart(TOASTART_PAD, false) };
				unsigned char h[8] = { 0 };
				toast_box b;
				FILE *f;

				q.head_w = (int)ceilf(notice_head_w(n.head) * u);
				q.body_w = (int)ceilf(ui_text_width(ui_font(UI_F_META), n.body) * u);
				q.key_w = (int)lroundf(ceilf(ui_button_width("MENU", key) / u) * u);
				toast_layout(&q, u, &b);
				if (!notice_render(&n, path, 0) || !(f = fopen(path, "rb"))) {
					printf("noticekey: FAIL: %s, %s, language %d: no notice\n", dev[d]->id, as[k].name, l);
					return 1;
				}
				if (fread(h, 1, 8, f) != 8) h[4] = h[5] = 0;
				fclose(f);
				said++;
				if ((h[4] | h[5] << 8) != b.w) {
					printf("noticekey: FAIL: %s, %s, language %d: the line is cut, %d of %d wide\n",
					       dev[d]->id, as[k].name, l, h[4] | h[5] << 8, b.w);
					fails++;
				}
			}
			i18n_set(0);
		}
		lines_of(dev[d]->id, path);
	}
	ds_keys_menu_as(IN_NONE);
	if (ui_button_surface("DPAD", 48, theme()) || ui_button_surface("VOL", 48, theme()) ||
	    ui_button_surface("L1/R1", 48, theme())) {
		printf("noticekey: FAIL: a key for the d-pad, the volume keys or a chord\n");
		fails++;
	}
	if (fails) return 1;
	printf("noticekey: ok, %zu handhelds, %d notices\n", sizeof dev / sizeof dev[0], said);
	return 0;
}
