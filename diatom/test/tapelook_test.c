/* A rewind's picture (src/tapelook.h): its sizes, its speeds, a game's name,
 * and that no strength, size or moment of it reads or writes past a picture
 * (built with the address sanitizer). How it looks is the eye's to judge. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tapelook.h"

static int g_fail, g_pass;
static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}
static void name(const char *path, int most, const char *want)
{
	char got[64];

	tape_name(path, got, sizeof got, most);
	if (strcmp(got, want)) printf("  \"%s\" gave \"%s\"\n", path, got);
	ck(!strcmp(got, want), want);
}

/* The key at the foot (`key`) is to be read for as long as it is held: at a
 * rewind's full speed its letters are where they are with no tape at all, as
 * bright at any moment, all of them on a picture however narrow, and the
 * line over it is clear of it. */
enum { KEY_MOST = 640 * 480 };
static uint32_t g_dark[KEY_MOST], g_one[KEY_MOST];
static int key_lit(const tape_look *l, int w, int h, uint64_t ms, int *ow, int *oh)
{
	const uint32_t *o = tape_draw(g_dark, w, h, (size_t)w * 4, 4, l, ms, ow, oh);
	int n = 0;

	for (int i = 0; o && i < *ow * *oh; i++) n += (o[i] >> 8 & 255) > 130;
	return n;
}
static void key_read(int w, int h)
{
	static const char KEY[] = "X SAVE A CLIP", CUT[] = "X SAVE A CLI ";
	const tape_look still = { .key = KEY }, wound = { .k = .7, .worn = 1, .key = KEY }, cut = { .key = CUT };
	const tape_look both = { .key = KEY, .foot = "A GAME" }, gone = { .key = KEY, .key_gone = 1 }, alone = { .foot = "A GAME" };
	int ow, oh, i, n, letters = 0, off = 0, x0 = 1 << 20, x1 = -1, y0 = 1 << 20, y1 = -1, name = -1, foot = -1;
	double least = 1e9, most = 0;
	const uint32_t *o;
	char what[96];

#define KEY_CK(C, W) (snprintf(what, sizeof what, "%d x %d: %s", w, h, W), ck(C, what))
	tape_begin();
	for (n = 0; n < 120; n++) {
		const uint64_t ms = 7000 + (uint64_t)n * 53;
		double all = 0;

		o = tape_draw(g_dark, w, h, (size_t)w * 4, 4, &still, ms, &ow, &oh);
		memcpy(g_one, o, (size_t)(ow * oh) * 4);
		for (i = 0; i < ow * oh; i++) all += g_one[i] >> 8 & 255;
		if (all < least) least = all;
		if (all > most) most = all;
		o = tape_draw(g_dark, w, h, (size_t)w * 4, 4, &wound, ms, &ow, &oh);
		for (i = 0; i < ow * oh; i++) {
			if ((g_one[i] >> 8 & 255) < 130) continue;
			letters++;
			off += (int)(o[i] >> 8 & 255) < (int)(g_one[i] >> 8 & 255) - 24;
			if (i % ow < x0) x0 = i % ow;
			if (i % ow > x1) x1 = i % ow;
			if (i / ow < y0) y0 = i / ow;
			if (i / ow > y1) y1 = i / ow;
		}
	}
	KEY_CK(letters > 120 * 300, "the key and its word are there");
	KEY_CK(off == 0, "a tape at full speed bends none of it");
	KEY_CK(least > .9 * most, "it does not blink");
	KEY_CK(x0 >= 10 && x1 < ow - 8 && y1 < oh - 14 * (oh >= 400 ? 2 : 1), "it is clear of the edges, and of the time bar's place");
	KEY_CK(key_lit(&cut, w, h, 7000, &ow, &oh) < key_lit(&still, w, h, 7000, &ow, &oh), "its last letter is on the picture");
	KEY_CK(!key_lit(&gone, w, h, 7000, &ow, &oh), "gone, nothing of it is");
	o = tape_draw(g_dark, w, h, (size_t)w * 4, 4, &both, 7000, &ow, &oh);
	for (i = 0; i < ow * y0; i++) if ((o[i] >> 8 & 255) > 130) name = i / ow;
	KEY_CK(name > 0 && name < y0 - 2, "the line over it does not touch it");
	o = tape_draw(g_dark, w, h, (size_t)w * 4, 4, &alone, 7000, &ow, &oh);
	for (i = 0; i < ow * oh; i++) if ((o[i] >> 8 & 255) > 130) foot = i / ow;
	/* A key made smaller for its room stands in the middle of its row */
	KEY_CK(foot >= y1 && foot - y1 <= 4 * (oh >= 400 ? 2 : 1), "and with no key that line has the foot");
#undef KEY_CK
}

static unsigned g_asked;
static const tape_word *asked_for(const char *s) { (void)s; g_asked++; return NULL; }

/* The light of a line and of the time bar over a black picture without the
 * tape's own lines: the least of eight seconds as a part of the most. */
static double steady(bool bar)
{
	static uint32_t px[256 * 224];
	double least = 1e18, most = 0.0;
	int ow, oh, n, i;

	tape_begin();
	for (n = 0; n < 480; n++) {
		const tape_look l = { .top = bar ? NULL : "REW <<", .bar = bar ? 1.0 : 0.0, .at = .5 };
		const uint32_t *o = tape_draw(px, 256, 224, 256 * 4, 4, &l, (uint64_t)(100000 + n * 1000 / 60), &ow, &oh);
		double sum = 0.0;

		for (i = 0; o && i < ow * oh; i++) sum += o[i] >> 8 & 255;
		least = fmin(least, sum);
		most = fmax(most, sum);
	}
	return most > 0.0 ? least / most : 0.0;
}

int main(void)
{
	static const int size[][2] = { { 1, 1 }, { 96, 64 }, { 160, 144 }, { 160, 102 }, { 240, 160 }, { 256, 224 }, { 320, 240 }, { 640, 480 }, { 224, 320 } };
	unsigned i, j, w;
	int ow, oh;

	for (i = 0; i < sizeof size / sizeof size[0]; i++)
		for (j = 2; j <= 4; j += 2) {
			const int W = size[i][0], H = size[i][1];
			uint8_t *px = malloc((size_t)(W * H) * j);
			bool all = true;

			memset(px, 0xff, (size_t)(W * H) * j);
			tape_begin();
			for (w = 0; w < 240; w++) {
				const tape_look l = { .k = (w % 9) / 8.0, .worn = (w % 7) / 6.0, .forward = w & 1, .slow = w % 5 == 0, .still = w % 10 ? 0 : 1000, .still_y = (w % 7) / 7.0, .slow_ms = (uint64_t)w * 40, .gone = (w % 11) / 10.0,
				                      .top = "REW <<", .under = "-0:17", .foot = "A GAME WITH A LONG NAME!" };
				const uint32_t *o = tape_draw(px, W, H, (size_t)W * (size_t)j, (int)j, &l, w * 50, &ow, &oh);

				all = all && o && ow % W == 0 && oh == H * (ow / W) && oh >= 200 && !(o[ow * oh - 1] >> 24);
			}
			ck(all, "a picture of every size, look and moment");
			free(px);
		}
	/* The video player's controls on a film's page and a clip's: each kind,
	 * coming and going, with a part and with none, at a loop's ends, and with
	 * no picture in the page at all */
	{
		static const char *const say[DECK_KEYS] = { "BACK", "PAUSE", "NORMAL", "DETAILS", "SEEK", "CLIP", "REWIND" };
		bool all = true, lit = true, off = true;

		deck_reset(false, 0);
		for (w = 0; w < 400; w++) {
			const double ctl = w % 50 < 8 ? (w % 50) / 8.0 : w % 50 > 40 ? 0 : 1, at = w % 3 ? w / 13.0 : w % 2 ? -1 : 31;
			const deck_view v = { .kind = (deck_kind)(w / 50), .ctl = ctl, .at = at, .len = w % 100 == 99 ? 0 : 30, .rate = w % 2 ? .5 : 1,
			                      .from = w % 4 ? 0 : 4, .to = w % 4 ? 0 : w % 8 ? 20 : 40, .time = "0:17", .title = "A GAME WITH A LONG NAME!",
			                      .say = { say[0], say[1], say[2], say[3], say[4], say[5], say[6] }, .top = w % 7 ? NULL : "MAKING CLIP", .top_gone = (w % 11) / 10.0,
			                      .foot = w % 50 % 9 ? NULL : "TAPE END", .en = true };
			uint32_t *page = deck_page();
			const uint32_t *o;
			long n = 0;

			for (i = 0; page && i < DECK_W * DECK_H; i++) page[i] = 0;
			o = deck_draw(&v, w * 40);
			for (i = DECK_W * 380; o && i < DECK_W * DECK_H; i++) n += (o[i] & 255) > 100;
			all = all && page && o;
			/* One that plays and one that stands: a winding shows none */
			if (w == 30 || w == 80) lit = lit && n > 1000;
			if (w == 49 || w == 99) off = off && n < 200;
		}
		ck(all, "a page of every kind of control");
		ck(lit && off, "its keys and its bar are on it, and are gone again");
	}
	/* A film's name and a clip's have the same letters over the picture: the
	 * interface's own are for what the recorder has not */
	{
		static const char *const NAME[3] = { "S1 E5 \xc2\xb7 Two Lamps", "Caf\xc3\xa9 \xc2\xb7 Two", "S1 E5 \xc2\xb7 Two Lamps" };
		unsigned asked[3];

		for (w = 0; w < 3; w++) {
			const deck_view v = { .kind = DECK_PLAY, .ctl = 1, .len = 30, .rate = 1, .time = "0:17", .title = NAME[w], .en = w < 2, .word = asked_for };

			g_asked = 0;
			(void)deck_page();
			(void)deck_draw(&v, 9000);
			asked[w] = g_asked;
		}
		ck(!asked[0], "an episode's number and name are in the recorder's letters");
		ck(asked[1] && asked[2], "one with a letter it has not, or another language's, in the interface's");
	}
	/* A picture that stands still is the game's own once its noise has gone,
	 * colors in place, and with no tape at all (a clip a picture at a time) */
	{
		uint32_t px[256 * 224];
		tape_look l = { .k = 1.0, .forward = true, .slow = true, .still = 1000, .still_y = .5, .gone = 1.0, .foot_gone = 1.0, .top = "STILL", .under = "0:01" };
		bool same[3] = { true, true, true };

		for (i = 0; i < 256 * 224; i++) px[i] = (i * 2654435761u >> 7) & 0xffffff;
		for (w = 0; w < 3; w++) {
			static const uint64_t since[3] = { 200, 1400, 0 };
			const uint32_t *o;

			l.slow_ms = since[w];
			l.k = w == 2 ? 0.0 : 1.0;
			o = tape_draw(px, 256, 224, 256 * 4, 4, &l, 5000, &ow, &oh);
			for (i = 0; o && i < (unsigned)(ow * oh); i++)
				same[w] = same[w] && o[i] == px[(i / (unsigned)ow) / (unsigned)(ow / 256) * 256 + (i % (unsigned)ow) / (unsigned)(ow / 256)];
			same[w] = same[w] && o;
		}
		ck(!same[0], "a tape held still has its noise at first");
		ck(same[1], "and then every pixel is the game's");
		ck(same[2], "with no tape on it, from the first");
	}
	ck(steady(false) > .9, "the words keep their light");
	ck(steady(true) > .9, "and so does the time bar");
	key_read(256, 224);
	key_read(240, 160);
	key_read(160, 210);
	key_read(144, 224);
	key_read(640, 480);
	tape_free();

	ck(tape_speed(0) == 1.5 && tape_speed(1000) == 1.5, "1.5x for a second");
	ck(tape_speed(3000) == 4.0 && tape_speed(5500) == 6.0 && tape_speed(60000) == 6.0, "4x at 3 s, 6x from 5.5");
	ck(tape_worn(1.5) == 0.0 && tape_worn(6.0) == 1.0, "worn from 2.5x to 6x");

	name("/mnt/SDCARD/Roms/SNES/Donkey Kong Country (USA) (Rev 2).sfc", 24, "DONKEY KONG COUNTRY");
	name("Mega Man X (World) (Rev 1) (Mega Man X Legacy Collection).zip", 24, "MEGA MAN X");
	name("1943 - The Battle of Midway (USA).nes", 19, "1943");
	name("Wario Land 4.hive", 24, "WARIO LAND 4");
	name("A Very Long Name Of A Game.gb", 12, "A VERY LO...");
	name("Pok\xc3\xa9mon Red [!].gb", 24, "POKMON RED");
	name("", 24, "");
	printf("tapelook: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail != 0;
}
