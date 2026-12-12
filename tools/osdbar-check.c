/* The volume and brightness bar: what src/osdbar.c draws, without a screen.
 *
 * Three programs show this one drawing - the launcher, Diatom over a game, and
 * portkeys over a port - and only the first can be looked at off the device.
 * So what makes the bar mean what it says is held here instead: a segment lit
 * for every step up to the level and no further, at both scales it is drawn
 * at; nothing drawn outside the buffer's margin, which the panel's cursor
 * layer would show as a box; the colors where they belong, read from the
 * design tokens (src/design.h) in BOTH themes, so a theme that is a wrong
 * index or a color left as a literal shows; the rim as wide as DESIGN.md's
 * frame; a fade step, which only converts the bar painted before it, the
 * same pixels as the bar painted fresh, and any other change painted again;
 * and its life, in and held and out, at the moments the hosts ask about.
 * And the holds that fill the same pill (holds): SELECT's as MENU, with
 * MENU's key on its left as a mark or a word, and Hold to Unlock's, with an
 * open padlock, their segments over the hold's twentieths.
 *
 *   osdbar-check                checks
 *   osdbar-check --pam DIR      also writes the bars it drew as PAM images
 *
 * Links src/osdbar.c and NOT SDL. */
#include "../src/design.h"
#include "../src/osdbar.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static const char *pam_dir;

static void dump(const char *name, const uint32_t *px, int w, int h)
{
	char path[512];
	FILE *f;
	int i;

	if (!pam_dir) return;
	snprintf(path, sizeof path, "%s/%s.pam", pam_dir, name);
	if (!(f = fopen(path, "wb"))) return;
	fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
	for (i = 0; i < w * h; i++) {
		unsigned char p[4] = { px[i] >> 16 & 255, px[i] >> 8 & 255, px[i] & 255, px[i] >> 24 };
		fwrite(p, 1, 4, f);
	}
	fclose(f);
}

/* The pill's geometry as src/osdbar.c lays it out, to find a segment's middle:
 * 452 wide, centered in the buffer, which is wider for the boost's cells */
#define PILL_L ((OSDBAR_W - 452) / 2.0f)
#define SEG_X0 (PILL_L + 84.0f)
#define SEG_X1 (PILL_L + 452.0f - 30.0f)
#define MID_Y  (12.0f + 32.0f)

static uint32_t at(const uint32_t *px, int w, float scale, float ux, float uy)
{
	return px[(int)(uy * scale) * w + (int)(ux * scale)];
}

static int is_color(uint32_t p, int r, int g, int b)
{
	return abs((int)(p >> 16 & 255) - r) < 6 && abs((int)(p >> 8 & 255) - g) < 6 &&
	       abs((int)(p & 255) - b) < 6 && (p >> 24) > 250;
}

static const char *tag(int theme)
{
	return theme == DS_LIGHT ? "light" : "dark";
}

static int is_rgb(uint32_t p, ds_rgb c)
{
	return is_color(p, c.r, c.g, c.b);
}

/* A lit segment is the theme's accent-ink for volume and its light for
 * brightness, an unlit one its track: the colors are the function's, not the
 * system's, so one control does not change color as it is scrolled past. */
static void segments(int theme, float scale, int kind, int level, int max)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	ds_rgb on = kind == OSDBAR_BRIGHT ? th->light : th->accent_ink;
	char what[160], name[64];
	int w, h, i, x, y, edge_empty = 1;
	float sw = (SEG_X1 - SEG_X0 - 4.0f * (max - 1)) / max;

	osdbar_size(scale, &w, &h);
	osdbar_render(px, w, h, w, scale, theme, kind, level, max, 1.0f, false);
	snprintf(name, sizeof name, "%s-%s-%d-of-%d-at-%.3f", tag(theme),
	         kind == OSDBAR_BRIGHT ? "bright" : "volume", level, max, scale);
	dump(name, px, w, h);
	for (i = 0; i < max; i++) {
		uint32_t p = at(px, w, scale, SEG_X0 + i * (sw + 4) + sw / 2, MID_Y);
		snprintf(what, sizeof what, "%s: segment %d %s", name, i + 1, i < level ? "lit" : "dark");
		ck(is_rgb(p, i < level ? on : th->track), what);
	}
	/* The outermost ring of pixels: the margin is there so nothing reaches it */
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			if ((x == 0 || y == 0 || x == w - 1 || y == h - 1) && (px[y * w + x] >> 24) > 2)
				edge_empty = 0;
	snprintf(what, sizeof what, "%s: nothing at the buffer's edge", name);
	ck(edge_empty, what);
}

/* The mute switch down (osdbar_look's muted): the volume's bar has no step
 * and no boost, whatever the level, the speaker crossed in text-soft with no
 * wave, and the pill only as wide as the mark and the host's word with the
 * bar's own end padding, centered, as tall and as high: 84 with no word (a
 * host with no font, Diatom), 84 + word + 30 with one. Brightness ignores it. */
static float body_edge(const uint32_t *px, int w, float scale, int dir)
{
	/* the pill body's outermost column with more than half its alpha on
	 * the middle row, from the left (dir 1) or the right (-1), in units */
	int x = dir > 0 ? 0 : w - 1, y = (int)(MID_Y * scale);

	for (; x >= 0 && x < w; x += dir)
		if ((px[y * w + x] >> 24) > 128) return (x + 0.5f) / scale;
	return -1;
}

static void muted(int theme, float scale)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H], plain[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	const float cx = OSDBAR_W / 2.0f, unit = 1.5f / scale;
	char what[160], name[64];
	osdbar_look l;
	int w, h, k;

	osdbar_size(scale, &w, &h);
	for (k = 0; k < 2; k++) {
		const float ww = k ? 120.0f : 0.0f, want = k ? 84 + 120 + 30 : 84;
		float left, right, x0;

		osdbar_look_plain(&l, OSDBAR_VOLUME, 13, 20);
		l.ncells = 3;
		l.fill[0] = l.fill[1] = 1;
		l.grow = 1;
		l.muted = true;
		l.word_w = ww;
		osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(name, sizeof name, "%s-volume-muted-%s-at-%.3f", tag(theme),
		         k ? "word" : "mark", scale);
		dump(name, px, w, h);
		left = body_edge(px, w, scale, 1);
		right = body_edge(px, w, scale, -1);
		x0 = cx - want / 2;
		snprintf(what, sizeof what, "%s: the pill %.0f wide, hugging what it holds (%.1f to %.1f)",
		         name, want, left, right);
		ck(osdbar_pill_w(&l) == want && fabsf(left - x0) <= unit && fabsf(right - (cx + want / 2)) <= unit, what);
		snprintf(what, sizeof what, "%s: centered", name);
		ck(fabsf((left + right) / 2 - cx) <= unit, what);
		snprintf(what, sizeof what, "%s: the word starts after the mark's room", name);
		ck(fabsf(osdbar_word_x(&l) - (x0 + 84)) < 0.01f, what);
		snprintf(what, sizeof what, "%s: as tall as the bar", name);
		ck((at(px, w, scale, cx, 12 + 2) >> 24) > 128 && (at(px, w, scale, cx, 12 + 62) >> 24) > 128 &&
		   (at(px, w, scale, cx, 12 - 2) >> 24) < 40, what);
		snprintf(what, sizeof what, "%s: the cross in text-soft", name);
		ck(is_rgb(at(px, w, scale, x0 + DS_LEVEL_MARK + 10, MID_Y), th->text_soft), what);
		snprintf(what, sizeof what, "%s: the speaker's body in text-soft", name);
		ck(is_rgb(at(px, w, scale, x0 + DS_LEVEL_MARK - 15.5f, MID_Y), th->text_soft), what);
		snprintf(what, sizeof what, "%s: no step, no word painted, past the mark", name);
		ck(!is_rgb(at(px, w, scale, x0 + 84 + 4, MID_Y), th->accent_ink) &&
		   !is_rgb(at(px, w, scale, x0 + 84 + 4, MID_Y), th->track), what);
	}
	snprintf(what, sizeof what, "%s: the word's room is the steps'", tag(theme));
	ck(OSDBAR_WORD_X0 == (int)SEG_X0 && OSDBAR_WORD_X1 == (int)SEG_X1 && OSDBAR_WORD_CY == (int)MID_Y, what);
	l.word_w = 5000;
	ck(osdbar_pill_w(&l) == 452, "a word wider than the steps' room is held to it: the bar's 452");
	osdbar_look_plain(&l, OSDBAR_VOLUME, 13, 20);
	ck(osdbar_pill_w(&l) == 452, "not muted: 452");
	/* brightness has no mute: the same bar as without it */
	osdbar_look_plain(&l, OSDBAR_BRIGHT, 6, 11);
	osdbar_render_look(plain, w, h, w, scale, theme, &l, 1.0f, false);
	l.muted = true;
	l.word_w = 100;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s: brightness the same muted or not", tag(theme));
	ck(!memcmp(px, plain, (size_t)w * h * sizeof px[0]) && osdbar_pill_w(&l) == 452, what);
}

/* Near enough to a color to be it: antialiasing and the shadow showing
 * through the body's 7% move a channel by a few steps, not six. */
static int near_rgb(uint32_t p, ds_rgb c)
{
	return abs((int)(p >> 16 & 255) - c.r) < 6 && abs((int)(p >> 8 & 255) - c.g) < 6 &&
	       abs((int)(p & 255) - c.b) < 6;
}

/* The pill itself: its body the theme's surface at 93% (a little more where
 * the shadow shows through it), its rim the theme's edge, and the shadow
 * under it the theme's own opacity - 40% in Salt & Pepper, 18% in Beard,
 * where a shadow is the only lift a light ground gives. The shadow is read
 * 1.5 units under the pill, where the body has ended and the shadow's own
 * lower edge, 4 units lower and 8 units soft, is still 81% there. */
static void pill(int theme, float scale)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	char what[160];
	int w, h;
	uint32_t body, shadow;
	float shows = 0.07f * th->bar_shadow / 255.0f;   /* the shadow through the body */

	osdbar_size(scale, &w, &h);
	osdbar_render(px, w, h, w, scale, theme, OSDBAR_VOLUME, 10, 20, 1.0f, false);

	body = at(px, w, scale, SEG_X0 + 50, 12.0f + 8.0f);
	snprintf(what, sizeof what, "%s at %.3f: the body is the surface", tag(theme), scale);
	ck(near_rgb(body, th->surface), what);
	snprintf(what, sizeof what, "%s at %.3f: 93%% opaque, plus what the shadow adds through it", tag(theme), scale);
	ck(abs((int)(body >> 24) - (int)((0.93f + shows) * 255 + 0.5f)) <= 2, what);

	shadow = at(px, w, scale, SEG_X0 + 50, 12.0f + 64.0f + 1.5f);
	snprintf(what, sizeof what, "%s at %.3f: the shadow is the theme's opacity", tag(theme), scale);
	ck(abs((int)(shadow >> 24) - (int)(0.8125f * th->bar_shadow + 0.5f)) <= 3, what);

	if (scale == 1.0f) {
		uint32_t rim = at(px, w, scale, SEG_X0 + 50, 12.0f + 1.0f);
		/* The frame is DESIGN.md 3.2's: edge is the DS_FRAME-unit line
		 * around a surface. The pixel row DS_FRAME - 1 units in (its middle
		 * 2.5 in) is still the edge, the one a unit past it the surface */
		uint32_t rim_in = at(px, w, scale, SEG_X0 + 50, 12.0f + DS_FRAME - 1.0f);
		uint32_t past = at(px, w, scale, SEG_X0 + 50, 12.0f + DS_FRAME + 1.0f);
		snprintf(what, sizeof what, "%s: the rim is the edge", tag(theme));
		ck(near_rgb(rim, th->edge), what);
		snprintf(what, sizeof what, "%s: the rim is DS_FRAME (%d) units wide", tag(theme), DS_FRAME);
		ck(near_rgb(rim_in, th->edge) && near_rgb(past, th->surface), what);
	}
}

/* The holds (src/osdbar.h's OSDBAR_HOLD_STEPS): POWER's, SELECT's as the
 * MENU Button and Hold to Unlock fill the same pill, twenty segments in
 * accent-ink (the player's accent as a mark, as the volume's) over track,
 * the levels' boost no part of them. Their marks where the speaker is:
 * POWER's in the accent, as it always was; SELECT's and the unlock's in the
 * text while held: MENU's key as running text draws it (its ring and the
 * three dots down its middle; or its word, the pill as much wider as the
 * word needs and the steps after it), and the lock screen's padlock shut.
 * Done, accent-ink: MENU's check past the last segment, the pill grown both
 * ways to hold it, and the padlock open, its shackle up with its right leg
 * out of the body. */
static void holds(int theme, float scale)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H], other[OSDBAR_W * OSDBAR_H];
	const ds_theme *th = &DS_THEME[theme];
	const float cx = PILL_L + 40.0f, sw = (SEG_X1 - SEG_X0 - 4.0f * 19) / 20;
	char what[200], name[80];
	osdbar_look l;
	int w, h, i;

	osdbar_size(scale, &w, &h);
	/* MENU's three dots in their ring: 9 of 20 lit */
	osdbar_look_menu(&l, 9, OSDBAR_HOLD_STEPS, "");
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-menu-dots-9-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	for (i = 0; i < OSDBAR_HOLD_STEPS; i++) {
		snprintf(what, sizeof what, "%s: segment %d %s", name, i + 1, i < 9 ? "lit" : "dark");
		ck(is_rgb(at(px, w, scale, SEG_X0 + i * (sw + 4) + sw / 2, MID_Y), i < 9 ? th->accent_ink : th->track),
		   what);
	}
	snprintf(what, sizeof what, "%s: the middle dot, the ring round it, the surface between", name);
	ck(is_rgb(at(px, w, scale, cx, MID_Y), th->text) &&
	   is_rgb(at(px, w, scale, cx - 17, MID_Y), th->text) &&
	   is_rgb(at(px, w, scale, cx + 17, MID_Y), th->text) &&
	   near_rgb(at(px, w, scale, cx - 10, MID_Y), th->surface) &&
	   is_rgb(at(px, w, scale, cx, MID_Y - 8.93f), th->text) &&
	   is_rgb(at(px, w, scale, cx, MID_Y + 8.93f), th->text), what);
	{
		int lime = 0, k;

		for (k = 0; k < w * h; k++)
			lime += (k % w) < (int)((PILL_L + 80) * scale) && is_rgb(px[k], th->accent_ink) &&
			        memcmp(&th->accent_ink, &th->text, sizeof th->text);
		snprintf(what, sizeof what, "%s: no accent in its mark while it fills", name);
		ck(!lime, what);
	}
	/* Full and done: the check in accent-ink past the last segment, the
	 * pill grown both ways by the boost's gap and an inset; half done,
	 * half of it */
	{
		const float grow = DS_BOOST_GAP + DS_INSET;
		const float x0 = OSDBAR_W / 2.0f - (452 + grow) / 2, seg_end = x0 + 84 + 20 * sw + 19 * 4;
		int k, lime = 0;

		osdbar_look_menu(&l, 20, OSDBAR_HOLD_STEPS, "");
		l.done = 1;
		osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(name, sizeof name, "%s-menu-dots-done-at-%.3f", tag(theme), scale);
		dump(name, px, w, h);
		snprintf(what, sizeof what, "%s: the pill grown both ways for its check", name);
		ck(fabsf(body_edge(px, w, scale, 1) - x0) < 2.5f / scale &&
		   fabsf(body_edge(px, w, scale, -1) - (x0 + 452 + grow)) < 2.5f / scale, what);
		for (k = (int)((seg_end + DS_BOOST_GAP) * scale); k < (int)((seg_end + grow) * scale); k++)
			lime += is_rgb(px[(int)((MID_Y + 4) * scale) * w + k], th->accent_ink) ||
			        is_rgb(px[(int)((MID_Y - 2) * scale) * w + k], th->accent_ink);
		snprintf(what, sizeof what, "%s: the check in accent-ink past the last segment (%d)", name, lime);
		ck(lime >= 2, what);
		snprintf(what, sizeof what, "%s: segment 20 lit, where it moved to", name);
		ck(is_rgb(at(px, w, scale, seg_end - sw / 2, MID_Y), th->accent_ink), what);
		l.done = 0.5f;
		osdbar_render_look(other, w, h, w, scale, theme, &l, 1.0f, false);
		snprintf(what, sizeof what, "%s: half done, the pill half grown", name);
		ck(fabsf(body_edge(other, w, scale, 1) - (OSDBAR_W / 2.0f - (452 + grow / 2) / 2)) < 2.5f / scale, what);
	}
	snprintf(what, sizeof what, "%s: as wide as the volume's bar", name);
	ck(osdbar_pill_w(&l) == 452, what);

	/* MENU's key printed with a word: the word where the mark is, in the
	 * ink, the pill as much wider as it needs, centered, its steps the same
	 * width after the word */
	osdbar_look_menu(&l, 20, OSDBAR_HOLD_STEPS, "MENU");
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-menu-word-20-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	{
		const float pw = osdbar_pill_w(&l), x0 = OSDBAR_W / 2.0f - pw / 2, room = pw - 452 + 84;
		int ink = 0, k;

		snprintf(what, sizeof what, "%s: wider than 452 for MENU (%.1f)", name, pw);
		ck(pw > 452 && pw < 452 + 120, what);
		snprintf(what, sizeof what, "%s: the pill centered, its ends where its width says", name);
		ck(fabsf(body_edge(px, w, scale, 1) - x0) < 2.5f / scale &&
		   fabsf(body_edge(px, w, scale, -1) - (x0 + pw)) < 2.5f / scale, what);
		for (i = 0; i < OSDBAR_HOLD_STEPS; i++) {
			snprintf(what, sizeof what, "%s: segment %d lit, after the word", name, i + 1);
			ck(is_rgb(at(px, w, scale, x0 + room + i * (sw + 4) + sw / 2, MID_Y), th->accent_ink), what);
		}
		for (k = (int)((x0 + 24) * scale); k < (int)((x0 + room - 20) * scale); k++)
			ink += is_rgb(px[(int)(MID_Y * scale) * w + k], th->text);
		snprintf(what, sizeof what, "%s: the word drawn in the text", name);
		ck(ink >= 4, what);
	}
	/* Every word a handheld's MENU is printed with fits the buffer, its
	 * shadow too: nothing at the buffer's edge */
	{
		static const char *const WORDS[] = { "MENU", "FN", "M", "SELECT" };
		size_t k;
		int x, y;

		for (k = 0; k < sizeof WORDS / sizeof WORDS[0]; k++) {
			int edge = 0;

			osdbar_look_menu(&l, 20, OSDBAR_HOLD_STEPS, WORDS[k]);
			osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
			for (y = 0; y < h; y++)
				for (x = 0; x < w; x++)
					if ((x == 0 || y == 0 || x == w - 1 || y == h - 1) && (px[y * w + x] >> 24) > 2) edge = 1;
			snprintf(what, sizeof what, "%s at %.3f: MENU as %s fits the buffer", tag(theme), scale, WORDS[k]);
			ck(!edge && !strcmp(l.word, WORDS[k]), what);
		}
	}
	/* Only capitals the pill has: none is the dots */
	osdbar_look_menu(&l, 3, OSDBAR_HOLD_STEPS, "menu");
	ck(l.word[0] == '\0', "a word with no capital the pill has is the dots");
	osdbar_look_menu(&l, 3, OSDBAR_HOLD_STEPS, "SELECTED!");
	ck(!strcmp(l.word, "SELECTE"), "a word is cut to the room the look keeps");

	/* Hold to Unlock: the padlock shut while it fills, in the text, both
	 * legs in the body; its segments the accent */
	osdbar_look_plain(&l, OSDBAR_UNLOCK, 12, OSDBAR_HOLD_STEPS);
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-unlock-12-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	for (i = 0; i < OSDBAR_HOLD_STEPS; i++) {
		snprintf(what, sizeof what, "%s: segment %d %s", name, i + 1, i < 12 ? "lit" : "dark");
		ck(is_rgb(at(px, w, scale, SEG_X0 + i * (sw + 4) + sw / 2, MID_Y), i < 12 ? th->accent_ink : th->track),
		   what);
	}
	snprintf(what, sizeof what, "%s: shut, in the text: the body and both legs down into it", name);
	ck(is_rgb(at(px, w, scale, cx, MID_Y + 10), th->text) &&
	   is_rgb(at(px, w, scale, cx - 7.2f, MID_Y - 4), th->text) &&
	   is_rgb(at(px, w, scale, cx + 7.2f, MID_Y - 4), th->text) &&
	   is_rgb(at(px, w, scale, cx, MID_Y - 14.2f), th->text) &&
	   near_rgb(at(px, w, scale, cx, MID_Y - 5), th->surface), what);
	/* Done: open, in accent-ink, the shackle up 4, its right leg out */
	l.done = 1;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(name, sizeof name, "%s-unlock-open-at-%.3f", tag(theme), scale);
	dump(name, px, w, h);
	snprintf(what, sizeof what, "%s: open, in accent-ink: the body, the left leg in it, the right one out above it", name);
	ck(is_rgb(at(px, w, scale, cx, MID_Y + 10), th->accent_ink) &&
	   is_rgb(at(px, w, scale, cx - 7.2f, MID_Y - 6), th->accent_ink) &&
	   is_rgb(at(px, w, scale, cx, MID_Y - 18.5f), th->accent_ink) &&
	   near_rgb(at(px, w, scale, cx + 7.2f, MID_Y - 3), th->surface) &&
	   near_rgb(at(px, w, scale, cx, MID_Y - 11), th->surface), what);
	snprintf(what, sizeof what, "%s: the segments still the accent", name);
	ck(is_rgb(at(px, w, scale, SEG_X0 + sw / 2, MID_Y), th->accent_ink), what);
	/* POWER's hold as it always was: its segments and its mark the accent */
	osdbar_look_plain(&l, OSDBAR_POWER, 12, OSDBAR_HOLD_STEPS);
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s at %.3f: POWER's hold in the accent, its mark too", tag(theme), scale);
	ck(is_rgb(at(px, w, scale, SEG_X0 + sw / 2, MID_Y), th->accent_ink) &&
	   is_rgb(at(px, w, scale, SEG_X0 + 15 * (sw + 4) + sw / 2, MID_Y), th->track) &&
	   is_rgb(at(px, w, scale, cx, MID_Y - 14), th->accent_ink), what);

	/* The boost is the levels' alone: a hold's look with cells draws none;
	 * and done is the holds' alone: a level's look with it draws the same */
	osdbar_look_plain(&l, OSDBAR_VOLUME, 12, 20);
	osdbar_render_look(other, w, h, w, scale, theme, &l, 1.0f, false);
	l.done = 1;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s at %.3f: a level has nothing done", tag(theme), scale);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), what);
	osdbar_look_plain(&l, OSDBAR_UNLOCK, 12, OSDBAR_HOLD_STEPS);
	osdbar_render_look(other, w, h, w, scale, theme, &l, 1.0f, false);
	l.ncells = 3;
	l.fill[0] = l.fill[1] = 1;
	l.grow = l.tick = 1;
	osdbar_render_look(px, w, h, w, scale, theme, &l, 1.0f, false);
	snprintf(what, sizeof what, "%s at %.3f: a hold draws no boost", tag(theme), scale);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), what);
}

/* A hold's segments over its time: one lit for each twentieth, the next one
 * due at its first millisecond, all of them at the end */
static void hold_steps(void)
{
	const uint32_t totals[] = { 500, 1000, 2000, 3000, 5000, 1001 };
	size_t k;

	for (k = 0; k < sizeof totals / sizeof totals[0]; k++) {
		const uint32_t T = totals[k];
		uint32_t t;
		int ok = 1;

		for (t = 0; t <= T + 5; t++) {
			const int lit = osdbar_hold_lit(t, T), next = osdbar_hold_next_ms(t, T);

			if (lit != (t >= T ? OSDBAR_HOLD_STEPS : (int)((uint64_t)t * OSDBAR_HOLD_STEPS / T))) ok = 0;
			if (t >= T ? next != -1
			           : next <= 0 || osdbar_hold_lit(t + next, T) != lit + 1 ||
			             osdbar_hold_lit(t + next - 1, T) != lit) ok = 0;
		}
		ck(ok, "a hold's segments, and the wait to the next, over its whole time");
	}
	ck(osdbar_hold_lit(0, 0) == OSDBAR_HOLD_STEPS && osdbar_hold_next_ms(0, 0) == -1, "a hold of no time is done");
}

/* The bar is painted once and then only converted while it fades: a host
 * that fades by redrawing asks for the same bar at a new opacity on every
 * frame of the fade, and the opacity (and premultiplying) is the last step.
 * So a fade step must give exactly the pixels of the same bar painted fresh
 * at that opacity, and a change to anything else must paint it again.
 * "Fresh" is a render whose call before it differed in every input. */
typedef struct { int theme, kind, level, max; float scale; } bar_in;

static void draw(uint32_t *px, bar_in b, float alpha, bool premul)
{
	int w, h;

	osdbar_size(b.scale, &w, &h);
	osdbar_render(px, w, h, w, b.scale, b.theme, b.kind, b.level, b.max, alpha, premul);
}

static void fresh(uint32_t *px, bar_in b, float alpha, bool premul)
{
	bar_in z = { 1 - b.theme, b.kind == OSDBAR_VOLUME ? OSDBAR_BRIGHT : OSDBAR_VOLUME, 2, 7,
	             b.scale == 1.0f ? 0.625f : 1.0f };
	static uint32_t scratch[OSDBAR_W * OSDBAR_H];

	draw(scratch, z, 1.0f, false);
	draw(px, b, alpha, premul);
}

static void repaints(void)
{
	static uint32_t want[OSDBAR_W * OSDBAR_H], got[OSDBAR_W * OSDBAR_H], before[OSDBAR_W * OSDBAR_H];
	const bar_in x = { DS_DARK, OSDBAR_VOLUME, 13, 20, 0.625f };
	const bar_in v[] = {
		{ DS_LIGHT, OSDBAR_VOLUME, 13, 20, 0.625f },
		{ DS_DARK, OSDBAR_BRIGHT, 13, 20, 0.625f },
		{ DS_DARK, OSDBAR_VOLUME, 14, 20, 0.625f },
		{ DS_DARK, OSDBAR_VOLUME, 13, 19, 0.625f },
		{ DS_DARK, OSDBAR_VOLUME, 13, 20, 1.0f },
	};
	const char *field[] = { "the theme", "the kind", "the level", "the max", "the scale" };
	const float fades[] = { 0.4f, 0.05f, 0.0f, 1.0f };
	char what[160];
	int w, h, i, k;
	size_t n;

	osdbar_size(x.scale, &w, &h);
	n = (size_t)w * h * sizeof want[0];
	for (k = 0; k < 4; k++) {
		int premul;
		for (premul = 0; premul < 2; premul++) {
			fresh(want, x, fades[k], premul);
			draw(got, x, 1.0f, false);           /* the bar at full ... */
			draw(got, x, 0.7f, !premul);         /* ... a step of the fade ... */
			draw(got, x, fades[k], premul);      /* ... and the step asked about */
			snprintf(what, sizeof what, "a fade step to %.2f%s is the bar painted fresh at it",
			         fades[k], premul ? ", premultiplied," : "");
			ck(!memcmp(want, got, n), what);
		}
	}
	/* x painted, then v asked for, then v painted fresh to compare with: a
	 * field the buffer were kept across would give x's pixels for v */
	fresh(before, x, 1.0f, false);
	for (i = 0; i < (int)(sizeof v / sizeof v[0]); i++) {
		int vw, vh;

		osdbar_size(v[i].scale, &vw, &vh);
		fresh(got, x, 1.0f, false);
		draw(got, v[i], 1.0f, false);
		fresh(want, v[i], 1.0f, false);
		snprintf(what, sizeof what, "a change to %s paints the bar again", field[i]);
		ck(!memcmp(want, got, (size_t)vw * vh * sizeof want[0]), what);
		if (vw == w && vh == h) {
			snprintf(what, sizeof what, "and %s changes what is drawn", field[i]);
			ck(memcmp(before, want, n) != 0, what);
		}
	}
}

int main(int argc, char **argv)
{
	static uint32_t px[OSDBAR_W * OSDBAR_H];
	static uint32_t other[OSDBAR_W * OSDBAR_H];
	float a, rise;
	int w, h, t;

	if (argc == 3 && !strcmp(argv[1], "--pam")) pam_dir = argv[2];

	osdbar_size(1.0f, &w, &h);
	ck(w == OSDBAR_W && h == OSDBAR_H, "the buffer is the design's size at scale 1");
	osdbar_size(0.625f, &w, &h);
	ck(w == 373 && h == 58, "and 373 x 58 on the Pixel 2's panel");

	for (t = 0; t < DS_THEMES; t++) {
		segments(t, 1.0f, OSDBAR_VOLUME, 0, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 13, 20);
		segments(t, 1.0f, OSDBAR_VOLUME, 20, 20);
		segments(t, 0.625f, OSDBAR_VOLUME, 7, 20);
		segments(t, 1.0f, OSDBAR_BRIGHT, 0, 11);
		segments(t, 0.625f, OSDBAR_BRIGHT, 6, 11);
		segments(t, 0.625f, OSDBAR_BRIGHT, 11, 11);
		pill(t, 1.0f);
		pill(t, 0.625f);
		muted(t, 1.0f);
		muted(t, 0.625f);
		holds(t, 1.0f);
		holds(t, 0.625f);
	}
	repaints();
	hold_steps();

	/* A theme that is no theme draws the default, Beard, rather than past
	 * the table: the index comes from a file another process writes */
	osdbar_size(1.0f, &w, &h);
	osdbar_render(px, w, h, w, 1.0f, DS_LIGHT, OSDBAR_VOLUME, 5, 20, 1.0f, false);
	osdbar_render(other, w, h, w, 1.0f, 99, OSDBAR_VOLUME, 5, 20, 1.0f, false);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), "an unknown theme draws Beard");
	osdbar_render(other, w, h, w, 1.0f, -1, OSDBAR_VOLUME, 5, 20, 1.0f, false);
	ck(!memcmp(px, other, (size_t)w * h * sizeof px[0]), "and so does a negative one");

	/* Premultiplied and faded: no channel above the alpha, and half the alpha
	 * at half the fade, which is what the display controller blends with */
	osdbar_size(0.625f, &w, &h);
	osdbar_render(px, w, h, w, 0.625f, DS_DARK, OSDBAR_VOLUME, 10, 20, 0.5f, true);
	{
		uint32_t p = at(px, w, 0.625f, SEG_X0 + 2, MID_Y);
		int ok = 1, i;
		for (i = 0; i < w * h; i++) {
			uint32_t q = px[i], A = q >> 24;
			if ((q >> 16 & 255) > A || (q >> 8 & 255) > A || (q & 255) > A) ok = 0;
		}
		ck(ok, "premultiplied: no channel brighter than its alpha");
		ck(abs((int)(p >> 24) - 128) <= 2, "half the fade, half the alpha");
	}

	/* Its life */
	ck(osdbar_envelope(0, 0, &a, &rise) && a == 0 && rise == OSDBAR_RISE,
	   "appearing: clear, and a slide above its place");
	ck(osdbar_envelope(OSDBAR_IN_MS / 2, OSDBAR_IN_MS / 2, &a, &rise) &&
	   fabsf(a - ds_out(0.5f)) < 0.01f, "arrives on the quintic ease-out");
	ck(osdbar_envelope(OSDBAR_IN_MS / 2, OSDBAR_IN_MS / 2, &a, &rise) &&
	   fabsf(rise - (1 - ds_out(0.5f)) * OSDBAR_RISE) < 0.01f, "and the slide is on the same curve");
	ck(osdbar_envelope(OSDBAR_IN_MS, OSDBAR_IN_MS, &a, &rise) && a == 1 && rise == 0,
	   "in: whole and in place");
	ck(OSDBAR_IN_MS == DS_MS_QUICK && OSDBAR_HOLD_MS == DS_MS_HOLD_BAR &&
	   OSDBAR_OUT_MS == DS_MS_FADE_OUT, "its times are the design's");
	ck(osdbar_envelope(5000, OSDBAR_HOLD_MS, &a, &rise) && a == 1,
	   "held until the hold is up");
	ck(osdbar_envelope(5000, OSDBAR_HOLD_MS + DS_MS_FADE_OUT / 2, &a, &rise) &&
	   fabsf(a - 0.5f) < 0.01f && rise == 0, "half way out, half there, no slide");
	ck(!osdbar_envelope(5000, DS_MS_HOLD_BAR + DS_MS_FADE_OUT, &a, &rise), "then gone");
	ck(osdbar_next_change(10, 10) == 0, "moving while it comes in");
	ck(osdbar_next_change(500, 400) == OSDBAR_HOLD_MS - 400, "still until the fade");
	ck(osdbar_next_change(5000, OSDBAR_HOLD_MS + 10) == 0, "moving while it goes");

	if (fails) { printf("osdbar: %d FAILED\n", fails); return 1; }
	printf("osdbar: ok\n");
	return 0;
}
