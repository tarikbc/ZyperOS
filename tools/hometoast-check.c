/* SPDX-License-Identifier: GPL-3.0-only */
/* The top bar under a toast of the launcher's own (src/hometoast.c), on a
 * clock this check gives it: a frame is drawn when one is asked for and at no
 * other time, the bar first and the toast after it, as the launcher does. The
 * notice's pixels, the text and the sound are stand-ins; the toasts' turns,
 * their times and what the bar leaves are src/'s own.
 *
 * And what a text becomes on it: its first sentence the news, the rest the
 * detail; one that stands for as long as its cause does; one before work that
 * draws nothing, and what the work came to in its place.
 *
 * However a toast goes - by itself, with another after it, taken away early, a
 * live one cut off by a menu - the clock and the battery are whole again in the
 * last frame drawn, as nothing draws another until something else changes. */
#include "../src/app.h"
#include "../src/hometoast.h"
#include "../src/mp4c.h"
#include "../src/toast.h"
#include "../src/ui.h"
#include "../src/uisound.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLOCK_X0 64
#define CLOCK_X1 162
#define BATT_X0  900
#define BATT_X1  960

static unsigned now = 1000;
static int fails, ran, wide = 800, osd;
static SDL_Renderer *r;

Uint32 g_redraw_at, g_moved_at;
shot_status shot_st;

unsigned plat_now_ms(void) { return now; }
void plat_osd_now(int *kind, int *level) { *kind = osd; *level = 0; }
const ds_theme *theme(void) { return &DS_THEME[0]; }
int theme_index(void) { return 0; }
bool record_runs(void) { return false; }
static int marked;
void private_mark(void) { marked++; }
const char *private_plain(const char *s) { return s; }
float notice_scale(void) { return 1.0f; }
float notice_head_k(void) { return 1.0f; }
int notice_head_w(const char *s) { return (int)strlen(s) * 10; }
int notice_room(toastart_id art) { return art ? 740 : 800; }

static uint8_t *slab(toast_box *b)
{
	memset(b, 0, sizeof *b);
	b->w = wide;
	b->h = 100;
	b->slab_h = 96;
	b->lines = 1;
	return calloc((size_t)b->w * b->h, 4);
}

/* The words of the last toast made */
static char head[256], body[512];

uint8_t *notice_pixels(const notice *n, int ix, int key_w, const char *word, toast_box *b)
{
	(void)ix; (void)key_w; (void)word;
	snprintf(head, sizeof head, "%s", n->head ? n->head : "");
	snprintf(body, sizeof body, "%s", n->body ? n->body : "");
	return slab(b);
}

uint8_t *notice_slab(const char *head, toastart_id art, int head_w, int body_w, int ix, toast_box *b)
{
	(void)head; (void)art; (void)head_w; (void)body_w; (void)ix;
	return slab(b);
}

void notice_place(SDL_FRect *at, bool bar_up)
{
	at->x = (1024 - at->w) / 2;
	at->y = bar_up ? 106 : 15;
}

TTF_Font *ui_font(ui_font_role role) { (void)role; return (TTF_Font *)&fails; }
int ui_text_width(TTF_Font *f, const char *s) { (void)f; return (int)strlen(s) * 10; }
void ui_fit_drawn(const char *s) { (void)s; }
int TTF_FontAscent(const TTF_Font *f) { (void)f; return 30; }

void ui_text_marquee(SDL_Renderer *to, TTF_Font *f, const char *s, int x, int y, int w, unsigned ms, SDL_Color c)
{
	(void)to; (void)f; (void)s; (void)x; (void)y; (void)w; (void)ms; (void)c;
}

int ui_button_width(const char *label, int size) { (void)label; return size; }

void ui_button_pressed(SDL_Renderer *to, const char *label, int cx, int cy, int size, int st,
                       float press, float scale, float op)
{
	(void)to; (void)label; (void)cx; (void)cy; (void)size; (void)st; (void)press; (void)scale; (void)op;
}

SDL_Texture *ui_bake(SDL_Renderer *to, const char *what, int k, int w, int h,
                     void (*draw)(SDL_Renderer *r, int k, int w, int h))
{
	static SDL_Texture *t;

	(void)what; (void)k; (void)w; (void)h; (void)draw;
	if (!t) t = SDL_CreateTexture(to, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 8, 8);
	return t;
}

int uisound_setting(void) { return 0; }

uis_cue uisound_toast(uis_toasts *last, int setting, uis_toast what, bool in_game, bool media, unsigned at)
{
	(void)last; (void)setting; (void)what; (void)in_game; (void)media; (void)at;
	return (uis_cue){ 0 };
}

void uisound_cue(uis_cue c) { (void)c; }
void uisound_release(void) { }
bool mp4c_heard(void) { return false; }

static void ck(bool ok, const char *what)
{
	ran++;
	if (!ok) { printf("FAIL %s, at %u ms\n", what, now); fails++; }
}

/* The live toast (the song's, the library's): up until `live_till`, a frame
 * asked for with each one, as src/shelf_draw.c does */
static unsigned live_till;
static float clock_k = 1.0f, batt_k = 1.0f, least = 1.0f;
static int frames;
static const char *kept;      /* said in every frame, as the cable's is */

static void frame(void)
{
	int x0 = 0, x1 = 0;
	const float k = hometoast_over_bar(&x0, &x1);

	if (kept) hometoast_keep(TOASTART_CHECK, TOAST_WARNING, kept);
	clock_k = toast_aside(CLOCK_X0, CLOCK_X1, x0, x1, k);
	batt_k = toast_aside(BATT_X0, BATT_X1, x0, x1, k);
	if (clock_k < least) least = clock_k;
	if (now < live_till && !hometoast_on()) {
		toast_live at;

		hometoast_live(r, "A song", TOASTART_SONGS, 100, 0, 1.0f, 0.0f, &at);
		redraw_now();
	}
	hometoast_draw(r);
	frames++;
}

/* `ms` on the clock, each frame no closer than 16 ms to the last one */
static void run(unsigned ms)
{
	const unsigned end = now + ms;
	static unsigned drawn;

	for (; now < end; now++)
		if ((Sint32)(now - g_redraw_at) >= 0 && now - drawn >= 16) {
			g_redraw_at = now + 60000;         /* the clock's next minute */
			frame();
			drawn = now;
		}
}

static void say(const char *s, bool quiet) { hometoast_say(TOASTART_CHECK, TOAST_PLAIN, s, quiet); }

static void whole(const char *what)
{
	char s[160];

	ck(clock_k == 1.0f && batt_k == 1.0f, what);
	snprintf(s, sizeof s, "%s: gone and nothing left to draw", what);
	ck(!hometoast_on() && (Sint32)(g_redraw_at - now) > 1000, s);
	least = 1.0f;
}

/* `text` in whole sentences is `news` over `detail` */
static void split(const char *text, const char *news, const char *detail)
{
	char s[640];

	hometoast_sentences(TOASTART_CHECK, TOAST_PLAIN, text, true);
	run(200);
	snprintf(s, sizeof s, "\"%s\" is \"%s\" over \"%s\", not \"%s\" over \"%s\"", text, news, detail, head, body);
	ck(!strcmp(head, news) && !strcmp(body, detail), s);
	hometoast_clear();
	run(400);
}

int main(void)
{
	SDL_Surface *px = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_ARGB8888);
	unsigned t0;
	int i;

	if (!px || !(r = SDL_CreateSoftwareRenderer(px))) { fprintf(stderr, "no software renderer\n"); return 2; }

	/* One, by itself: half away on its way in, away, and back */
	say("one", false);
	run(60);
	ck(clock_k > 0.0f && clock_k < 1.0f, "the clock goes as the toast comes");
	run(400);
	ck(clock_k == 0.0f && batt_k == 0.0f, "away under a long toast");
	run(6000);
	whole("one toast");

	/* A short one changes nothing, at any frame */
	wide = 300;
	say("short", false);
	run(6000);
	ck(least == 1.0f, "a short toast leaves the clock");
	whole("a short toast");
	wide = 800;

	/* Two in a row, and three, and a short one after a long one */
	say("first", false);
	say("second", false);
	run(12000);
	ck(least == 0.0f, "two in a row were over the clock");
	whole("two in a row");
	say("a", false);
	say("b", false);
	say("c", false);
	run(16000);
	whole("three in a row");
	say("long", false);
	run(300);
	say("then short", false);
	wide = 300;
	run(12000);
	whole("a short one after a long one");
	wide = 800;

	/* Two said at once, as a damaged second card's are (src/card2_shelf.c): the
	 * first stands for its whole time with the other behind it, then none is up
	 * for the gap, then the second has its whole time */
	say("its games", false);
	say("it has errors", false);
	run(300);
	ck(hometoast_stands() && !strcmp(head, "its games"), "the first of two comes first");
	t0 = now - 300;
	while (hometoast_stands() && now - t0 < 20000) run(1);
	ck(now - t0 >= DS_MS_HOLD_SHORT && !strcmp(head, "its games"), "and stands for its whole time with one behind it");
	t0 = now;
	while (!hometoast_stands() && now - t0 < 20000) run(1);
	ck(now - t0 >= HOMETOAST_GAP_MS && now - t0 < 1000 && !strcmp(head, "it has errors"), "the second comes after it is gone");
	t0 = now;
	while (hometoast_on() && now - t0 < 20000) run(1);
	ck(now - t0 >= DS_MS_HOLD_SHORT - DS_MS_QUICK, "and has its whole time too");
	run(1000);
	whole("two said at once");

	/* One pressed over another, where it is */
	say("plays next", true);
	run(300);
	say("plays next too", true);
	run(6000);
	whole("one in another's place");

	/* Taken away early, at every point of its way in and out */
	for (i = 0; i < 2400; i += 40) {
		say("early", false);
		run((unsigned)i + 1);
		hometoast_clear();
		run(400);
		ck(clock_k == 1.0f && batt_k == 1.0f && !hometoast_on(), "taken away early");
	}
	run(1000);
	whole("taken away early");
	say("x", false);
	say("y", false);
	run(500);
	hometoast_clear();
	run(2000);
	whole("two taken away together");

	/* The level bar over it: it stands lower, under the clock's row */
	say("low", false);
	run(400);
	osd = 1;
	redraw_now();
	run(50);
	ck(clock_k == 1.0f, "the clock is there with the toast under the level bar");
	osd = 0;
	redraw_now();
	run(6000);
	whole("the level bar");

	/* A live one cut off, and one a toast takes the place of */
	live_till = now + 500;
	redraw_now();
	run(400);
	ck(clock_k == 0.0f, "away under a live toast");
	run(3000);
	whole("a live toast cut off");
	live_till = now + 500;
	redraw_now();
	run(300);
	say("over it", false);
	run(8000);
	whole("a toast in a live one's place");

	/* Into a page that stays when the launcher is gone: the newest one, and
	 * none left; not one whose time is over, and not a picture's */
	ck(!hometoast_into(r), "nothing to put into a page");
	say("older", false);
	run(300);
	say("newest", false);
	ck(hometoast_into(r) && !hometoast_on(), "put into a page, and gone");
	run(1000);
	whole("put into a page");
	hometoast_show(&(notice){ .head = "shot", .picture = "a.png" }, NULL, NULL, 0);
	ck(!hometoast_into(r) && hometoast_on(), "a picture's stays out of the page");
	hometoast_clear();
	run(1000);
	say("over", false);
	run(100);
	now += 20000;
	ck(!hometoast_into(r), "one whose time is over stays out of the page");
	run(2000);
	whole("one whose time is over");

	/* A text in whole sentences: the news without its full stop, a question
	 * with its mark, a sentence alone without its full stop too but a wait
	 * with its dots, no dot of a number or an address an end, and the marks of
	 * a script with no spaces */
	split("It did not download. Try again.", "It did not download", "Try again.");
	split("Signed out.", "Signed out", "");
	split("Checking the key...", "Checking the key...", "");
	split("\u5df2\u9000\u51fa\u3002", "\u5df2\u9000\u51fa", "");
	split("No USB tethering? Use Wi-Fi. Or a cable.", "No USB tethering?", "Use Wi-Fi. Or a cable.");
	split("Version 1.1.3 is at zyperos.com. Update.", "Version 1.1.3 is at zyperos.com", "Update.");
	split("Not on this Wi-Fi\nOnly on Home. So it is.", "Not on this Wi-Fi", "Only on Home. So it is.");
	split("\u5df2\u5220\u9664\u3002\u91ca\u653e\u4e86 2 MB\u3002", "\u5df2\u5220\u9664", "\u91ca\u653e\u4e86 2 MB\u3002");
	hometoast_about(TOASTART_CHECK, TOAST_PLAIN, "Dr. Mario. Vol. 2", "It stays.", true);
	run(200);
	ck(!strcmp(head, "Dr. Mario. Vol. 2") && !strcmp(body, "It stays."), "a name is the news, its full stops with it");
	hometoast_about(TOASTART_CHECK, TOAST_PLAIN, "Dr. Mario", "Made on another card", true);
	run(200);
	ck(!strcmp(body, "Made on another card."), "what stands under it is a sentence, with its full stop");
	hometoast_clear();
	run(1000);

	/* One that stands: on no clock, behind any other, back after it, and gone
	 * once its cause is */
	kept = "The cable did not connect. Plug it in again.";
	redraw_now();
	run(30000);
	ck(hometoast_stands() && clock_k == 0.0f, "stands for as long as its cause does");
	ck(!strcmp(head, "The cable did not connect") && !strcmp(body, "Plug it in again."), "its words");
	say("meanwhile", true);
	run(600);
	ck(!strcmp(head, "meanwhile"), "another goes before it");
	run(6000);
	ck(hometoast_stands() && !strcmp(head, "The cable did not connect"), "and it is back after");
	say("once more", false);
	run(400);
	kept = NULL;
	hometoast_keep(0, 0, NULL);
	ck(hometoast_on() && !strcmp(head, "once more"), "its cause gone while another is up: that one stays");
	run(8000);
	whole("one that stood behind another");
	kept = "The cable did not connect. Plug it in again.";
	redraw_now();
	run(2000);
	kept = NULL;
	hometoast_keep(0, 0, NULL);
	run(2000);
	whole("one that stood");

	/* Before work that draws nothing: whole in the one frame there is, and what
	 * the work came to takes its place */
	hometoast_wait(TOASTART_CHECK, "Deleting...");
	frame();
	ck(hometoast_stands() && !strcmp(head, "Deleting..."), "whole in the frame before the work");
	now += 5000;
	say("Deleted", true);
	run(100);
	ck(hometoast_stands() && !strcmp(head, "Deleted"), "what it came to, in its place");
	run(6000);
	whole("a wait and its end");
	hometoast_wait(TOASTART_CHECK, "Ejecting...");
	frame();
	now += 5000;
	redraw_now();
	run(2000);
	whole("a wait with nothing after it");

	printf("hometoast-check: %d checks, %d failed, %d frames\n", ran, fails, frames);
	return fails != 0;
}
