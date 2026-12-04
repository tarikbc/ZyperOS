/* SPDX-License-Identifier: GPL-3.0-only */
/* The Shader list's demonstration (DESIGN.md 11.3, a choice with a picture):
 * a game-like scene of its own (Zyper on a ledge, a bone, a score, stars;
 * no game's art), drawn here at a console's 256x224, through
 * each of Diatom's filters as the handheld draws it, and the top left of it
 * kept at the handheld's own pixels, one image a filter and, for an old
 * screen, a Strength step. CRT Curved's is its whole screen instead, its
 * curve made larger so it reads that small (curved_small). LCD No
 * Backlight's, which only the Game Boy's three offer, is a Game Boy Color's
 * 160x144 scene of the same things on white (draw_handheld), at the square
 * pixels Original Shape draws it with: white is what it changes. Each filter is
 * Diatom's GLSL (diatom/port/gles_shaders.h) in C, line for line: the same
 * numbers in the same order, in float as the GPU's highp is.
 *
 *     build-native/shaderdemo OUT_DIR
 *
 * writes OUT_DIR/<panel>/<filter>.png (at 100%) and <filter>-<strength>.png
 * (10 to 90): a panel's pictures, which src/shaderdemo.c reads by the
 * panel's size (dmode_surface).
 *
 *     build-native/shaderdemo --rgb565 OUT_DIR
 *
 * is for setting them beside a device's (tools/shaderdemo-device.sh): the
 * scene as a core hands it over, in RGB565 (OUT_DIR/scene.rgb565, the stub
 * core's STUBCORE_IMAGE), and what each filter makes of that, the whole
 * 640x480 panel at 100% and 50% (OUT_DIR/<filter>[-50].png).
 *
 *     build-native/shaderdemo --image SCENE.ppm FILTER STRENGTH W H OUT.ppm
 *
 * is any picture up to 256x224 (a binary PPM) through one filter, drawn at
 * W x H: what Diatom's GLSL makes of it, for setting beside what a GPU drew
 * (tools/p8fx-gl-check.py, your PICO-8's shader). */
#include <SDL.h>
#include <SDL_image.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* A 256x224 console's picture, as NES, Super NES and Mega Drive games draw,
 * shown 4:3 as Original Shape shows it: a scale no panel divides evenly,
 * where Off's pixels come out of two sizes and Sharp-Shimmerless's do not */
#define SW 256
#define SH 224

static unsigned char scene[SH][SW][3];
/* The scene's size: SW x SH, or the handheld's, smaller (draw_handheld) */
static int g_sw = SW, g_sh = SH;

/* ---- the scene: a sky, a score, a hero on a ledge, a coin, a slope ---------- */

static void put(int x, int y, unsigned rgb)
{
	if (x < 0 || y < 0 || x >= g_sw || y >= g_sh) return;
	scene[y][x][0] = (unsigned char)(rgb >> 16);
	scene[y][x][1] = (unsigned char)(rgb >> 8);
	scene[y][x][2] = (unsigned char)rgb;
}

/* A 3x5 font for the score's letters and digits */
static const char *GLYPH(char c)
{
	switch (c) {
	case '0': return "111101101101111";
	case '2': return "111001111100111";
	case '4': return "101101111001001";
	case 'S': return "111100111001111";
	case 'C': return "111100100100111";
	case 'O': return "111101101101111";
	case 'R': return "110101110101101";
	case 'E': return "111100110100111";
	default:  return "000000000000000";
	}
}

static void text(int x, int y, const char *s, unsigned rgb, unsigned shadow)
{
	for (; *s; s++, x += 4) {
		const char *g = GLYPH(*s);

		for (int j = 0; j < 5; j++)
			for (int i = 0; i < 3; i++)
				if (g[j * 3 + i] == '1') {
					put(x + i + 1, y + j + 1, shadow);
					put(x + i, y + j, rgb);
				}
	}
}

/* Zyper, ZyperOS's own schnauzer, 16 x 16: his ears, white brows and
 * beard, his nose and tongue, sitting */
static const char *ZYPER[16] = {
	"....KK....KK....",
	"...KGGK..KGGK...",
	"...KGGGKKGGGK...",
	"..KGGGGGGGGGGK..",
	"..KGWWGGGGWWGK..",
	"..KGGEGGGGEGGK..",
	"..KGGGGGGGGGGK..",
	"...KWWWNNWWWK...",
	"...KWWWWWWWWK...",
	"....KWWPPWWK....",
	".....KWPPWK.....",
	"....KKKKKKKK....",
	"...KGGGGGGGGK...",
	"..KGGGGGGGGGGK..",
	"..KGGK....KGGK..",
	"..KKK......KKK..",
};

static void zyper(int x, int y)
{
	for (int j = 0; j < 16; j++)
		for (int i = 0; i < 16; i++) {
			unsigned c;

			switch (ZYPER[j][i]) {
			case 'K': c = 0x2b2b33; break;
			case 'G': c = 0x8a8f9a; break;
			case 'W': c = 0xf2f2f2; break;
			case 'E': case 'N': c = 0x111111; break;
			case 'P': c = 0xff7aa8; break;
			default:  continue;
			}
			put(x + i, y + j, c);
		}
}

static void draw_scene(void)
{
	g_sw = SW;
	g_sh = SH;
	/* The sky in bands, deep blue to pale, as a console's palette steps */
	static const unsigned SKY[8] = { 0x16205a, 0x1d2c74, 0x25398c, 0x2e49a3, 0x3a5cb8,
	                                 0x4f75cb, 0x6a92db, 0x8cb2ea };
	for (int y = 0; y < SH; y++)
		for (int x = 0; x < SW; x++) put(x, y, SKY[y * 8 / 150 < 8 ? y * 8 / 150 : 7]);
	/* Stars */
	static const int STAR[][2] = { { 12, 22 }, { 47, 15 }, { 70, 28 }, { 88, 10 }, { 130, 18 },
	                               { 170, 30 }, { 210, 12 }, { 260, 24 }, { 300, 8 } };
	for (size_t k = 0; k < sizeof STAR / sizeof STAR[0]; k++) {
		put(STAR[k][0], STAR[k][1], 0xffffff);
		put(STAR[k][0] + 1, STAR[k][1], 0x9fb4ff);
		put(STAR[k][0], STAR[k][1] + 1, 0x9fb4ff);
	}
	/* A cloud */
	for (int y = 0; y < 14; y++)
		for (int x = 0; x < 40; x++) {
			int dx = x - 20, dy = y - 9;

			if (dx * dx / 4 + dy * dy * 2 < 100 || (x > 6 && x < 22 && y > 2 && (x - 14) * (x - 14) + (y - 7) * (y - 7) < 40))
				put(150 + x, 36 + y, y > 10 ? 0xc6d4f2 : 0xf4f7ff);
		}
	/* The score, top left */
	text(4, 4, "SCORE", 0x9ff0c8, 0x101830);
	text(28, 4, "4200", 0xffffff, 0x101830);
	/* A grassy ledge of stone blocks under him: a grass edge with tufts,
	 * then grey blocks with dark joints */
	for (int y = 48; y < 74; y++)
		for (int x = 0; x < 64; x++) {
			unsigned c;

			if (y < 51) c = (y == 48 && x % 5 == 2) ? 0x9ef06a : 0x4cc24a;
			else if (y == 51) c = 0x2e8a36;
			else {
				bool joint = (y - 52) % 7 == 6 || ((x + ((y - 52) / 7 % 2) * 6) % 12 == 11);

				c = joint ? 0x3b3f4a : ((x + y) % 9 == 0 ? 0x9aa0ad : 0x7d8391);
			}
			put(x, y, c);
		}
	/* Zyper on it, a bone floating past the edge */
	zyper(16, 32);
	for (int y = 0; y < 6; y++)
		for (int x = 0; x < 12; x++) {
			bool knob = (x < 3 || x > 8) && (y < 2 || y > 3), bar = x >= 2 && x <= 9 && y >= 2 && y <= 3;

			if (knob || bar) put(48 + x, 24 + y, (y == 0 || y == 5 || (bar && y == 3)) ? 0xd9d2c0 : 0xfffbea);
		}
	/* A green slope from the ledge's foot up to the right, outlined */
	for (int x = 64; x < SW; x++) {
		int top = 74 - (x - 64) / 2;

		if (top < 40) top = 40;
		for (int y = top; y < SH; y++) put(x, y, y == top ? 0x174a1a : (y - top < 3 ? 0x3fbf4a : 0x2f8f3a));
	}
	/* The ground under it all */
	for (int y = 74; y < SH; y++)
		for (int x = 0; x < 64; x++) put(x, y, ((x / 8 + y / 8) & 1) ? 0x7a3a18 : 0x8c4620);
}

/* A Game Boy Color's 160x144: the same things on the white most of its
 * games stood on, in a handheld's light palette, so the close-up has white,
 * light colours and dark ones side by side. ZyperOS's own drawing. */
#define HW 160
#define HH 144

static void draw_handheld(void)
{
	g_sw = HW;
	g_sh = HH;
	for (int y = 0; y < HH; y++)
		for (int x = 0; x < HW; x++) put(x, y, 0xffffff);
	/* A pale cloud past the score */
	for (int y = 0; y < 12; y++)
		for (int x = 0; x < 30; x++) {
			int dx = x - 15, dy = y - 7;

			if (dx * dx / 4 + dy * dy * 2 < 60)
				put(44 + x, 6 + y, y > 8 ? 0xb8d8f0 : 0xdcecfc);
		}
	/* Far hills, light green, under the ledge's level */
	for (int x = 0; x < HW; x++) {
		int top = 34 + (int)lroundf(3.0f * sinf((float)x * 0.11f));

		for (int y = top; y < HH; y++) put(x, y, y == top ? 0x88c070 : 0xb8e0a0);
	}
	text(3, 3, "SCORE", 0x203028, 0xc8d0c8);
	text(26, 3, "4200", 0x203028, 0xc8d0c8);
	/* A ledge: a grass edge, then bricks with dark joints */
	for (int y = 30; y < HH; y++)
		for (int x = 0; x < 44; x++) {
			unsigned c;

			if (y < 32) c = (y == 30 && x % 5 == 2) ? 0xc8f080 : 0x58b048;
			else if (y == 32) c = 0x285828;
			else {
				bool joint = (y - 33) % 6 == 5 || ((x + ((y - 33) / 6 % 2) * 5) % 10 == 9);

				c = joint ? 0x402818 : 0xc07840;
			}
			put(x, y, c);
		}
	zyper(10, 14);
	for (int y = 0; y < 6; y++)
		for (int x = 0; x < 12; x++) {
			bool knob = (x < 3 || x > 8) && (y < 2 || y > 3), bar = x >= 2 && x <= 9 && y >= 2 && y <= 3;

			if (knob || bar) put(32 + x, 18 + y, (y == 0 || y == 5 || (bar && y == 3)) ? 0x908870 : 0xfffbea);
		}
}

/* ---- GLSL in C ---------------------------------------------------------------- */

typedef struct { float x, y; } v2;
typedef struct { float r, g, b; } v3;

static float stepf(float edge, float x) { return x < edge ? 0.0f : 1.0f; }
static float mixf(float a, float b, float t) { return a * (1.0f - t) + b * t; }
static float fractf(float x) { return x - floorf(x); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

/* texture(): LINEAR, clamped to the edge, at uv in texels / size */
static v3 texture(float u, float v)
{
	float x = u * (float)g_sw - 0.5f, y = v * (float)g_sh - 0.5f;
	int x0 = (int)floorf(x), y0 = (int)floorf(y);
	float fx = x - (float)x0, fy = y - (float)y0;
	v3 c = { 0, 0, 0 };

	for (int j = 0; j < 2; j++)
		for (int i = 0; i < 2; i++) {
			int xi = x0 + i < 0 ? 0 : x0 + i >= g_sw ? g_sw - 1 : x0 + i;
			int yi = y0 + j < 0 ? 0 : y0 + j >= g_sh ? g_sh - 1 : y0 + j;
			float w = (i ? fx : 1.0f - fx) * (j ? fy : 1.0f - fy);

			c.r += w * scene[yi][xi][0] / 255.0f;
			c.g += w * scene[yi][xi][1] / 255.0f;
			c.b += w * scene[yi][xi][2] / 255.0f;
		}
	return c;
}

typedef enum { F_NEAREST, F_SHIMMERLESS, F_CRT, F_CRT_CURVED, F_SCANLINES, F_LCD, F_LCD_UNLIT, F_COUNT } filt;

/* CRT Curved's curve, the game's at 1 and 0 (its corner at quad.y): larger
 * only for the Shader list's picture of it (curved_small) */
static float g_warp = 1.0f, g_corner = 0.0f;
static const char *NAME[F_COUNT] = { "nearest", "shimmerless", "crt", "crt-curved", "scanlines", "lcd",
                                     "lcd-unlit" };
/* LCD No Backlight's backing, the colour white becomes, and its shadow
 * (UNLIT_BACKING) */
static const v3 BACKING = { 0.78f, 0.80f, 0.71f };
static const float SHADOW = 0.4f, SHADE = 0.35f;

/* One destination pixel (dx, dy) of the g_sw x g_sh picture drawn scale times */
static v3 shade(filt f, int dx, int dy, v2 scale, float strength)
{
	const v2 inv = { 1.0f / scale.x, 1.0f / scale.y };
	const v2 px = { (float)dx + 0.5f, (float)dy + 0.5f };

	if (f == F_NEAREST) {
		int x = (int)floorf(px.x * inv.x), y = (int)floorf(px.y * inv.y);

		return (v3){ scene[y][x][0] / 255.0f, scene[y][x][1] / 255.0f, scene[y][x][2] / 255.0f };
	}
	if (f == F_SHIMMERLESS) {
		float t[2], p[2] = { px.x, px.y }, s[2] = { scale.x, scale.y }, iv[2] = { inv.x, inv.y };

		for (int k = 0; k < 2; k++) {
			float tl = floorf(p[k]), br = ceilf(p[k]);
			float t_tl = floorf(iv[k] * tl), t_br = floorf(iv[k] * br);

			t[k] = t_br + 0.5f - (1.0f - stepf(t_br, t_tl)) * (s[k] * t_br - tl);
		}
		return texture(t[0] / (float)g_sw, t[1] / (float)g_sh);
	}
	if (f == F_SCANLINES || f == F_LCD || f == F_LCD_UNLIT) {
		const bool grid = f != F_SCANLINES;
		const float ratio[2] = { grid ? 0.3f : 0.0f, 0.3f }, opacity[2] = { grid ? 0.3f : 0.0f, 0.3f };
		float t[2], fv[2], p[2] = { px.x, px.y }, s[2] = { scale.x, scale.y }, iv[2] = { inv.x, inv.y };
		v3 c;

		for (int k = 0; k < 2; k++) {
			const float RATIO = 1.0f - ratio[k], ALPHA = 1.0f - opacity[k] * strength;
			float tl = iv[k] * floorf(p[k]), br = iv[k] * ceilf(p[k]);
			float t_tl = floorf(tl), t_br = floorf(br), ftl = fractf(tl), fbr = fractf(br);
			float a_tl = mixf(RATIO - ftl + ALPHA * (1.0f - RATIO), ALPHA * (1.0f - RATIO), stepf(RATIO, ftl));
			float a_br = mixf(fbr, RATIO + ALPHA * (fbr - RATIO), stepf(RATIO, fbr));
			float w = mixf(a_br / (a_tl + a_br), 1.0f, stepf(t_br, t_tl));
			float ff = (fbr + clampf(RATIO - ftl, 0.0f, 1.0f)) * s[k];

			ff = mixf(ff, RATIO * s[k], stepf(RATIO, fbr));
			ff = mixf(ff, clampf((RATIO - ftl) * s[k], 0.0f, 1.0f), stepf(t_br, t_tl));
			fv[k] = ALPHA + (1.0f - ALPHA) * ff;
			t[k] = t_br - 0.5f + w;
		}
		c = texture(t[0] / (float)g_sw, t[1] / (float)g_sh);
		if (f == F_LCD_UNLIT) {
			/* UNLIT_LIGHT: toward the backing by the luma squared, the
			 * backing in the shadow of the texels SHADOW up and left. v_src
			 * - u_origin is px * inv here, the quad's own texels. */
			const float l = c.r * 0.299f + c.g * 0.587f + c.b * 0.114f, k = strength * l * l;
			float q[2] = { px.x * inv.x - SHADOW - 0.5f, px.y * inv.y - SHADOW - 0.5f };

			for (int j = 0; j < 2; j++) {
				const float qp = floorf(q[j]);

				q[j] = qp + 0.5f + clampf((q[j] - qp - 0.5f) * 4.0f + 0.5f, 0.0f, 1.0f);
			}
			const v3 sh = texture(q[0] / (float)g_sw, q[1] / (float)g_sh);
			const float d = 1.0f - (sh.r * 0.299f + sh.g * 0.587f + sh.b * 0.114f);
			const float b = 1.0f - strength * SHADE * d;

			c = (v3){ mixf(c.r, BACKING.r * b, k), mixf(c.g, BACKING.g * b, k), mixf(c.b, BACKING.b * b, k) };
		}
		return (v3){ fv[0] * fv[1] * c.r, fv[0] * fv[1] * c.g, fv[0] * fv[1] * c.b };
	}
	{
		/* The CRT, and the CRT curved (WARP) */
		const float THIN = 0.75f, DARK = 0.5f, TX = 0.419207f, TY = 0.580793f;
		const v2 quad = { (float)g_sw, (float)g_sh };
		v2 pos = { px.x * inv.x, px.y * inv.y };
		float vin = 1.0f;

		if (f == F_CRT_CURVED) {
			v2 q = { px.x / (quad.x * scale.x) * 2.0f - 1.0f, px.y / (quad.y * scale.y) * 2.0f - 1.0f };
			v2 m = { 1.0f + q.y * q.y * 0.02f * g_warp, 1.0f + q.x * q.x * 0.015f * g_warp };

			q.x *= m.x;
			q.y *= m.y;
			vin = (1.0f - (1.0f - clampf(q.x * q.x, 0, 1)) * (1.0f - clampf(q.y * q.y, 0, 1))) * 1.001f;
			const float corner = g_corner > 0.0f ? g_corner : quad.y;

			vin = clampf(corner - vin * corner, 0.0f, 1.0f);
			pos.x = (q.x + 1.0f) * 0.5f * quad.x;
			pos.y = (q.y + 1.0f) * 0.5f * quad.y;
		}
		float y0 = floorf(pos.y - 0.5f) + 0.5f;
		float x = pos.x + 0.5f, xi = floorf(x), xf = x - xi;

		xf = xf * xf * xf * (xf * (xf * 6.0f - 15.0f) + 10.0f);
		v2 p = { xi + xf - 0.5f, y0 };
		v3 a, b, c;
		for (int k = 0; k < 2; k++) {
			float u = clampf(p.x, 0.5f, quad.x - 0.5f), v = clampf(p.y + (float)k, 0.5f, quad.y - 0.5f);
			v3 t = texture(u / (float)g_sw, v / (float)g_sh);

			t.r *= t.r; t.g *= t.g; t.b *= t.b;
			if (k) b = t; else a = t;
		}
		float off = pos.y - y0;
		float sa = cosf(fminf(0.5f, off * THIN) * 6.2831853f) * 0.5f + 0.5f;
		float sb = cosf(fminf(0.5f, (1.0f - off) * THIN) * 6.2831853f) * 0.5f + 0.5f;

		c.r = (a.r * sa + b.r * sb) * vin;
		c.g = (a.g * sa + b.g * sb) * vin;
		c.b = (a.b * sa + b.b * sb) * vin;
		float mm = fractf(px.x * (1.0f / 3.0f));
		if (mm < 1.0f / 3.0f) c.r *= DARK; else if (mm < 2.0f / 3.0f) c.g *= DARK; else c.b *= DARK;
		float peak = fmaxf(1.0f / (256.0f * 65536.0f), fmaxf(c.r, fmaxf(c.g, c.b)));
		float k = 1.0f / peak * (peak / (peak * TX + TY));

		c.r *= k; c.g *= k; c.b *= k;
		if (strength < 1.0f) {
			float qy = off * off * off * (off * (off * 6.0f - 15.0f) + 10.0f);

			c.r = mixf(mixf(a.r, b.r, qy) * vin, c.r, strength);
			c.g = mixf(mixf(a.g, b.g, qy) * vin, c.g, strength);
			c.b = mixf(mixf(a.b, b.b, qy) * vin, c.b, strength);
		}
		return (v3){ sqrtf(fmaxf(c.r, 0)), sqrtf(fmaxf(c.g, 0)), sqrtf(fmaxf(c.b, 0)) };
	}
}

/* The Brick's Sharp-Shimmerless, its CPU path (diatom/port/brick.c, its
 * column and row maps and BLIT_ROW_BLEND): on each axis a source pixel and
 * a weight in 256ths, mixed across, then down, in whole numbers */
typedef struct { int idx, w; } tap;

static void cpu_map(tap *m, int dst, int src)
{
	const double scale = (double)dst / (double)src;
	int i;

	for (i = 0; i < dst; i++) {
		int l = (int)floor((double)i / scale), r = (int)floor((double)(i + 1) / scale), p = r > l ? r - 1 : l;
		double fr = r > l ? 1.0 - (scale * (double)r - (double)i) : 0.0;

		if (fr < 0.0) fr = 0.0;
		if (fr > 1.0) fr = 1.0;
		if (p >= src - 1) { p = src - 1; fr = 0.0; }
		if (p < 0) p = 0;
		m[i].idx = p;
		m[i].w = (int)(fr * 256.0 + 0.5);
	}
	/* A map whose every weight is 0 or 256 is the plain copy */
	for (i = 0; i < dst; i++)
		if (m[i].w != 0 && m[i].w != 256) return;
	for (i = 0; i < dst; i++)
		if (m[i].w == 256) { m[i].idx++; m[i].w = 0; }
}

static int cpu_mix(int a, int b, int w)
{
	return a + (((b - a) * w) >> 8);
}

static v3 shimmerless_cpu(const tap *cx, const tap *cy, int dx, int dy)
{
	const tap tx = cx[dx], ty = cy[dy];
	int out[3];

	for (int k = 0; k < 3; k++) {
		int a = scene[ty.idx][tx.idx][k], b;

		if (tx.w) a = cpu_mix(a, scene[ty.idx][tx.idx + 1][k], tx.w);
		if (ty.w) {
			b = scene[ty.idx + 1][tx.idx][k];
			if (tx.w) b = cpu_mix(b, scene[ty.idx + 1][tx.idx + 1][k], tx.w);
			a = cpu_mix(a, b, ty.w);
		}
		out[k] = a;
	}
	return (v3){ out[0] / 255.0f, out[1] / 255.0f, out[2] / 255.0f };
}

static tap g_cx[2048], g_cy[2048];
static bool g_cpu;   /* the device draws Sharp-Shimmerless on its CPU (the Brick) */

/* The Shader list's picture of CRT Curved (1.0.6): its whole screen,
 * as the small screen's inside holds it, with the curve made larger so it
 * reads at that size. At the game's curve the bow is 2% of the width and the
 * round corner smaller still: at a third of the panel, two or three pixels,
 * under the small screen's own round corner. CURVE_WARP times the warp and
 * a corner of CURVE_CORNER rows make the barrel, the round corners and the
 * dark edge plain; the lines and the grille are the game's, faded by
 * Strength as the game fades them, and the curve stays at every step, as
 * the game's does. The game's shader is not changed by this.
 *
 * The whole panel through the filter, then made iw x ih (the small screen's
 * inside at the panel's pixels) by a tent filter one picture pixel wide each
 * way, in the filter's linear light (its gamma 2), so the lines average out
 * rather than beat into bands. *out is cw x ch, black past iw x ih. */
#define CURVE_WARP   5.0f
#define CURVE_CORNER 40.0f

static int curved_small(v3 *out, float strength, v2 scale, int cw, int ch, int iw, int ih)
{
	const int pw = (int)lroundf(scale.x * SW), ph = (int)lroundf(scale.y * SH);
	const float sx = (float)pw / (float)iw, sy = (float)ph / (float)ih;
	v3 *full = malloc(sizeof *full * (size_t)pw * (size_t)ph);
	v3 *across = malloc(sizeof *across * (size_t)iw * (size_t)ph);

	if (!full || !across) { free(full); free(across); return 1; }
	g_warp = CURVE_WARP;
	g_corner = CURVE_CORNER;
	for (int y = 0; y < ph; y++)
		for (int x = 0; x < pw; x++) {
			v3 c = shade(F_CRT_CURVED, x, y, scale, strength);

			full[(size_t)y * pw + x] = (v3){ c.r * c.r, c.g * c.g, c.b * c.b };
		}
	g_warp = 1.0f;
	g_corner = 0.0f;
	for (int y = 0; y < ph; y++)
		for (int x = 0; x < iw; x++) {
			const float cx = ((float)x + 0.5f) * sx;
			v3 a = { 0, 0, 0 };
			float wsum = 0;

			for (int i = (int)floorf(cx - sx); i <= (int)ceilf(cx + sx); i++) {
				float w = 1.0f - fabsf((float)i + 0.5f - cx) / sx;

				if (i < 0 || i >= pw || w <= 0) continue;
				a.r += w * full[(size_t)y * pw + i].r;
				a.g += w * full[(size_t)y * pw + i].g;
				a.b += w * full[(size_t)y * pw + i].b;
				wsum += w;
			}
			across[(size_t)y * iw + x] = (v3){ a.r / wsum, a.g / wsum, a.b / wsum };
		}
	for (int y = 0; y < ch; y++)
		for (int x = 0; x < cw; x++) {
			const float cy = ((float)y + 0.5f) * sy;
			v3 a = { 0, 0, 0 };
			float wsum = 0;

			if (x >= iw || y >= ih) { out[(size_t)y * cw + x] = a; continue; }
			for (int j = (int)floorf(cy - sy); j <= (int)ceilf(cy + sy); j++) {
				float w = 1.0f - fabsf((float)j + 0.5f - cy) / sy;

				if (j < 0 || j >= ph || w <= 0) continue;
				a.r += w * across[(size_t)j * iw + x].r;
				a.g += w * across[(size_t)j * iw + x].g;
				a.b += w * across[(size_t)j * iw + x].b;
				wsum += w;
			}
			out[(size_t)y * cw + x] = (v3){ sqrtf(a.r / wsum), sqrtf(a.g / wsum), sqrtf(a.b / wsum) };
		}
	free(full);
	free(across);
	return 0;
}

/* `inner`: the small screen's inside at the panel's pixels, which a CRT
 * Curved picture is made to (curved_small); 0 x 0 for the device set */
static int save(const char *dir, const char *dev, filt f, int strength, v2 scale, int cw, int ch,
                int iw, int ih)
{
	char path[512];
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, cw, ch, 24, SDL_PIXELFORMAT_RGB24);
	v3 *small = NULL;

	if (!s) return 1;
	if (f == F_CRT_CURVED && iw > 0) {
		small = malloc(sizeof *small * (size_t)cw * (size_t)ch);
		if (!small || curved_small(small, (float)strength / 100.0f, scale, cw, ch, iw, ih)) {
			free(small);
			SDL_FreeSurface(s);
			return 1;
		}
	}
	for (int y = 0; y < ch; y++) {
		unsigned char *row = (unsigned char *)s->pixels + (size_t)y * s->pitch;

		for (int x = 0; x < cw; x++) {
			v3 c = small ? small[(size_t)y * cw + x]
			     : f == F_SHIMMERLESS && g_cpu ? shimmerless_cpu(g_cx, g_cy, x, y)
			                                   : shade(f, x, y, scale, (float)strength / 100.0f);

			row[3 * x + 0] = (unsigned char)lroundf(clampf(c.r, 0, 1) * 255.0f);
			row[3 * x + 1] = (unsigned char)lroundf(clampf(c.g, 0, 1) * 255.0f);
			row[3 * x + 2] = (unsigned char)lroundf(clampf(c.b, 0, 1) * 255.0f);
		}
	}
	if (strength >= 100) snprintf(path, sizeof path, "%s/%s/%s.png", dir, dev, NAME[f]);
	else snprintf(path, sizeof path, "%s/%s/%s-%d.png", dir, dev, NAME[f], strength);
	int bad = IMG_SavePNG(s, path) != 0;
	SDL_FreeSurface(s);
	free(small);
	if (bad) fprintf(stderr, "shaderdemo: %s: %s\n", path, IMG_GetError());
	return bad;
}

/* --rgb565: the scene a core hands over (5-6-5 bits, each widened back to 8
 * as a GPU reads them), and what the Pixel 2's filters make of it, whole */
static int device_set(const char *dir)
{
	static uint16_t frame[SH * SW];
	const v2 scale = { 640.0f / SW, 480.0f / SH };
	char path[512];
	FILE *f;
	int bad = 0;

	draw_scene();
	for (int y = 0; y < SH; y++)
		for (int x = 0; x < SW; x++) {
			unsigned char *c = scene[y][x];
			const unsigned r = c[0] >> 3, g = c[1] >> 2, b = c[2] >> 3;

			frame[y * SW + x] = (uint16_t)(r << 11 | g << 5 | b);
			c[0] = (unsigned char)(r << 3 | r >> 2);
			c[1] = (unsigned char)(g << 2 | g >> 4);
			c[2] = (unsigned char)(b << 3 | b >> 2);
		}
	mkdir(dir, 0755);
	snprintf(path, sizeof path, "%s/scene.rgb565", dir);
	f = fopen(path, "wb");
	if (!f || fwrite(frame, sizeof frame, 1, f) != 1) bad = 1;
	if (f) fclose(f);
	g_cpu = false;
	for (int i = 0; i < F_COUNT; i++) {   /* save() writes DIR/DEV/NAME.png: DEV is "." */
		bad |= save(dir, ".", (filt)i, 100, scale, 640, 480, 0, 0);
		if (i >= F_CRT) bad |= save(dir, ".", (filt)i, 50, scale, 640, 480, 0, 0);
	}
	if (bad) fprintf(stderr, "shaderdemo: %s: could not write the device set\n", dir);
	return bad;
}

/* --image: a picture of the caller's through one filter (above) */
static int image_mode(char **argv)
{
	const char *in = argv[2], *name = argv[3], *out = argv[7];
	const int strength = atoi(argv[4]), dw = atoi(argv[5]), dh = atoi(argv[6]);
	char magic[3] = "";
	int w = 0, h = 0, max = 0, f;
	FILE *fp = fopen(in, "rb");
	bool ok;

	for (f = 0; f < F_COUNT && strcmp(NAME[f], name); f++) ;
	if (!fp || fscanf(fp, "%2s %d %d %d", magic, &w, &h, &max) != 4 || strcmp(magic, "P6") || max != 255 ||
	    w < 1 || h < 1 || w > SW || h > SH || fgetc(fp) == EOF || f == F_COUNT || dw < 1 || dh < 1 ||
	    strength < 10 || strength > 100) {
		fprintf(stderr, "shaderdemo: --image %s %s: not a picture and a filter it can draw\n", in, name);
		if (fp) fclose(fp);
		return 1;
	}
	g_sw = w;
	g_sh = h;
	for (int y = 0; y < h; y++)
		if (fread(scene[y], 3, (size_t)w, fp) != (size_t)w) {
			fclose(fp);
			return 1;
		}
	fclose(fp);
	fp = fopen(out, "wb");
	ok = fp && fprintf(fp, "P6\n%d %d\n255\n", dw, dh) > 0;
	for (int y = 0; ok && y < dh; y++)
		for (int x = 0; ok && x < dw; x++) {
			const v3 c = shade((filt)f, x, y, (v2){ (float)dw / w, (float)dh / h }, (float)strength / 100.0f);
			const unsigned char px[3] = {
				(unsigned char)lroundf(clampf(c.r, 0, 1) * 255.0f),
				(unsigned char)lroundf(clampf(c.g, 0, 1) * 255.0f),
				(unsigned char)lroundf(clampf(c.b, 0, 1) * 255.0f),
			};

			ok = fwrite(px, 3, 1, fp) == 1;
		}
	ok = fp && fclose(fp) == 0 && ok;
	if (!ok) fprintf(stderr, "shaderdemo: %s: not written\n", out);
	return !ok;
}

int main(int argc, char **argv)
{
	/* Each handheld: its panel, which the 4:3 picture fills (640x480 on
	 * the Pixel 2, 1024x768 on the Brick), the close-up its preview's screen
	 * holds at its own pixels (304 x 228 units), and the filters it offers
	 * (the old screens where the GPU draws them) */
	static const struct { const char *id; int pw, ph, cw, ch; bool gpu, cpu; } DEV[] = {
		{ "640x480",   640, 480, 190, 142, true, false },  /* the Pixel 2: every filter a GLSL pass */
		{ "1024x768", 1024, 768, 304, 228, true, true },   /* the Brick (Sharp-Shimmerless on its CPU),
		                                                    * and the host's shots (the old screens) */
	};
	int bad = 0;

	if (argc == 3 && !strcmp(argv[1], "--rgb565")) return device_set(argv[2]);
	if (argc == 8 && !strcmp(argv[1], "--image")) return image_mode(argv);
	if (argc != 2) {
		fprintf(stderr, "usage: shaderdemo OUT_DIR | --rgb565 OUT_DIR | --image SCENE.ppm FILTER STRENGTH W H OUT.ppm\n");
		return 2;
	}
	draw_scene();
	for (size_t d = 0; d < sizeof DEV / sizeof DEV[0]; d++) {
		char dir[512];
		const v2 scale = { (float)DEV[d].pw / SW, (float)DEV[d].ph / SH };

		g_cpu = DEV[d].cpu;
		cpu_map(g_cx, DEV[d].pw, SW);
		cpu_map(g_cy, DEV[d].ph, SH);

		snprintf(dir, sizeof dir, "%s/%s", argv[1], DEV[d].id);
		mkdir(argv[1], 0755);
		mkdir(dir, 0755);
		for (int f = 0; f < F_COUNT; f++) {
			if (f >= F_CRT && !DEV[d].gpu) continue;
			if (f == F_LCD_UNLIT) continue;
			/* The small screen's inside (src/ds/preview.c: the 304 x 228
			 * units of the screen less DS_FRAME, 3, each side), at the
			 * panel's pixels: what a CRT Curved picture is made to */
			const int iw = (int)lroundf(298.0f * DEV[d].ph / 768.0f);
			const int ih = (int)lroundf(222.0f * DEV[d].ph / 768.0f);

			bad |= save(argv[1], DEV[d].id, (filt)f, 100, scale, DEV[d].cw, DEV[d].ch, iw, ih);
			if (f >= F_CRT)
				for (int s = 10; s < 100; s += 10)
					bad |= save(argv[1], DEV[d].id, (filt)f, s, scale, DEV[d].cw, DEV[d].ch, iw, ih);
		}
		/* LCD No Backlight on the handheld's scene, its pixels square, as
		 * Original Shape draws a Game Boy Color on the panel */
		if (DEV[d].gpu) {
			const v2 hs = { (float)DEV[d].ph / HH, (float)DEV[d].ph / HH };

			draw_handheld();
			bad |= save(argv[1], DEV[d].id, F_LCD_UNLIT, 100, hs, DEV[d].cw, DEV[d].ch, 0, 0);
			for (int s = 10; s < 100; s += 10)
				bad |= save(argv[1], DEV[d].id, F_LCD_UNLIT, s, hs, DEV[d].cw, DEV[d].ch, 0, 0);
			draw_scene();
		}
	}
	return bad;
}
