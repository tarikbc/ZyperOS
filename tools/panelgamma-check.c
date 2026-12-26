/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-panelgamma: src/panelgamma.c against a stand-in display, the
 * kernel's DRM ioctls answered here. The request numbers it answers are
 * Linux's own, written as the kernel's headers make them, so a number
 * panelgamma.c packs wrong is a refusal here as it would be on the Pixel 2.
 *
 * The cases: a table an older splash filled (emptied, on that CRTC alone,
 * GAMMA_LUT_SIZE beside it untouched); a table already empty (nothing done:
 * emptying makes the controller wait a refresh); a kernel with no GAMMA_LUT
 * (QEMU's display); no DRM master (the kernel refuses: -1); no display.
 * And the two steps under the backlight's floor (1.0.6): the table's
 * numbers; a dimming table loaded on the lit CRTC alone, as one blob the
 * kernel holds and this program lets go of; the same step again (nothing:
 * loading makes the controller show a frame with no table); the other step;
 * an older splash's table replaced; back at the floor, emptied; a table of
 * another size refused. */
#include "../src/panelgamma.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* include/uapi/drm/drm.h's numbers on Linux, as the kernel's headers give
 * them: DRM_IOWR(nr, struct ...) */
#define LINUX_GETRESOURCES 0xC04064A0ul
#define LINUX_GETPROPERTY  0xC04064AAul
#define LINUX_OBJ_GETPROPS 0xC02064B9ul
#define LINUX_OBJ_SETPROP  0xC01864BAul
#define LINUX_GETCRTC      0xC06864A1ul
#define LINUX_GETPROPBLOB  0xC01064ACul
#define LINUX_CREATEBLOB   0xC01064BDul
#define LINUX_DESTROYBLOB  0xC00464BEul
#define OBJECT_CRTC        0xccccccccu

struct card_res {
	uint64_t fb_id_ptr, crtc_id_ptr, connector_id_ptr, encoder_id_ptr;
	uint32_t count_fbs, count_crtcs, count_connectors, count_encoders;
	uint32_t min_width, max_width, min_height, max_height;
};
struct obj_props {
	uint64_t props_ptr, prop_values_ptr;
	uint32_t count_props, obj_id, obj_type;
};
struct prop {
	uint64_t values_ptr, enum_blob_ptr;
	uint32_t prop_id, flags;
	char     name[32];
	uint32_t count_values, count_enum_blobs;
};
struct set_prop {
	uint64_t value;
	uint32_t prop_id, obj_id, obj_type;
};

struct crtc_info {
	uint64_t set_connectors_ptr;
	uint32_t count_connectors, crtc_id, fb_id, x, y, gamma_size, mode_valid;
	uint8_t  mode[68];
};
struct get_blob { uint32_t blob_id, length; uint64_t data; };
struct create_blob { uint64_t data; uint32_t length, blob_id; };
struct color_lut { uint16_t red, green, blue, reserved; };

/* The kernel's blobs: 47 the older splash's table (red and green as in^1.5),
 * the rest made by panelgamma_apply; `held` while a program has it */
#define NBLOBS 16
static struct { uint32_t id, len; int live, held; struct color_lut lut[1024]; } blobs[NBLOBS];
static int nblobs, creates, destroys;
static uint32_t next_id;

static int blob_of(uint32_t id)
{
	for (int i = 0; i < nblobs; i++)
		if (blobs[i].id == id && blobs[i].live) return i;
	return -1;
}

/* The stand-in: CRTCs with their properties' values, and the property names */
struct fake_prop { uint32_t id; const char *name; };
struct fake_crtc { uint32_t id; int nprops; uint32_t props[8]; uint64_t values[8]; };

static struct fake_prop names[] = {
	{ 20, "ACTIVE" }, { 21, "MODE_ID" }, { 22, "OUT_FENCE_PTR" }, { 23, "VRR_ENABLED" },
	{ 24, "GAMMA_LUT_SIZE" }, { 25, "GAMMA_LUT" },
};
static struct fake_crtc crtcs[2];
static uint32_t lut_entries = 256;     /* GAMMA_LUT_SIZE: the Pixel 2's 256, the A523's 1024 */
static int ncrtcs, master, broken, unknown;
static int sets;
static struct set_prop last_set;

static const char *name_of(uint32_t id)
{
	for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
		if (names[i].id == id) return names[i].name;
	return NULL;
}

static struct fake_crtc *crtc_of(uint32_t id)
{
	for (int i = 0; i < ncrtcs; i++)
		if (crtcs[i].id == id) return &crtcs[i];
	return NULL;
}

static int fake_ioctl(int fd, unsigned long request, void *arg)
{
	(void)fd;
	if (broken) { errno = ENOTTY; return -1; }
	switch (request) {
	case LINUX_GETRESOURCES: {
		struct card_res *r = arg;
		uint32_t *ids = (uint32_t *)(uintptr_t)r->crtc_id_ptr;

		if (ids)
			for (int i = 0; i < ncrtcs && i < (int)r->count_crtcs; i++) ids[i] = crtcs[i].id;
		r->count_crtcs = (uint32_t)ncrtcs;
		return 0;
	}
	case LINUX_OBJ_GETPROPS: {
		struct obj_props *o = arg;
		struct fake_crtc *c = crtc_of(o->obj_id);
		uint32_t *ids = (uint32_t *)(uintptr_t)o->props_ptr;
		uint64_t *vals = (uint64_t *)(uintptr_t)o->prop_values_ptr;

		if (!c || o->obj_type != OBJECT_CRTC) { errno = ENOENT; return -1; }
		if (ids && vals)
			for (int i = 0; i < c->nprops && i < (int)o->count_props; i++) {
				ids[i] = c->props[i];
				vals[i] = c->values[i];
			}
		o->count_props = (uint32_t)c->nprops;
		return 0;
	}
	case LINUX_GETPROPERTY: {
		struct prop *p = arg;
		const char *n = name_of(p->prop_id);

		if (!n) { errno = ENOENT; return -1; }
		snprintf(p->name, sizeof p->name, "%s", n);
		return 0;
	}
	case LINUX_GETCRTC: {
		struct crtc_info *ci = arg;
		struct fake_crtc *c = crtc_of(ci->crtc_id);

		if (!c) { errno = ENOENT; return -1; }
		ci->mode_valid = c->values[0] != 0;   /* lit as ACTIVE says */
		ci->gamma_size = 256;
		return 0;
	}
	case LINUX_GETPROPBLOB: {
		struct get_blob *g = arg;
		int b = blob_of(g->blob_id);

		if (b < 0) { errno = ENOENT; return -1; }
		if (g->length >= blobs[b].len && g->data)
			memcpy((void *)(uintptr_t)g->data, blobs[b].lut, blobs[b].len);
		g->length = blobs[b].len;
		return 0;
	}
	case LINUX_CREATEBLOB: {
		struct create_blob *cb = arg;

		/* The size the CRTC's GAMMA_LUT_SIZE says, as the kernel takes it */
		if (cb->length != lut_entries * sizeof blobs[0].lut[0] || nblobs == NBLOBS) { errno = EINVAL; return -1; }
		blobs[nblobs].id = next_id++;
		blobs[nblobs].len = cb->length;
		blobs[nblobs].live = blobs[nblobs].held = 1;
		memcpy(blobs[nblobs].lut, (const void *)(uintptr_t)cb->data, cb->length);
		cb->blob_id = blobs[nblobs].id;
		nblobs++;
		creates++;
		return 0;
	}
	case LINUX_DESTROYBLOB: {
		uint32_t id = *(uint32_t *)arg;
		int b = blob_of(id);

		if (b < 0 || !blobs[b].held) { errno = EPERM; return -1; }
		blobs[b].held = 0;
		destroys++;
		return 0;
	}
	case LINUX_OBJ_SETPROP: {
		struct set_prop *s = arg;
		struct fake_crtc *c = crtc_of(s->obj_id);

		if (!master) { errno = EACCES; return -1; }
		if (!c || s->obj_type != OBJECT_CRTC) { errno = ENOENT; return -1; }
		for (int i = 0; i < c->nprops; i++)
			if (c->props[i] == s->prop_id) {
				c->values[i] = s->value;
				sets++;
				last_set = *s;
				return 0;
			}
		errno = EINVAL;
		return -1;
	}
	default:
		unknown++;
		errno = EINVAL;
		return -1;
	}
}

/* The Pixel 2's two VOPs as plastron's kernel has them: the big one lit with
 * the splash's table (blob 47) when `table`, the little one never lit; with
 * `has_lut` 0, a kernel with no GAMMA_LUT at all */
static void pixel2(int table, int has_lut)
{
	static const uint32_t with[] = { 20, 21, 22, 23, 24, 25 };
	static const uint32_t without[] = { 20, 21, 22, 23 };

	memset(crtcs, 0, sizeof crtcs);
	ncrtcs = 2;
	crtcs[0].id = 49;
	crtcs[1].id = 67;
	for (int c = 0; c < 2; c++) {
		const uint32_t *p = has_lut ? with : without;
		int n = has_lut ? 6 : 4;

		crtcs[c].nprops = n;
		for (int i = 0; i < n; i++) crtcs[c].props[i] = p[i];
		crtcs[c].values[0] = c == 0;                  /* ACTIVE */
		if (has_lut) crtcs[c].values[4] = 256;        /* GAMMA_LUT_SIZE */
	}
	lut_entries = 256;
	if (table && has_lut) crtcs[0].values[5] = 47;
	memset(blobs, 0, sizeof blobs);
	blobs[0].id = 47;
	blobs[0].len = 256 * sizeof blobs[0].lut[0];
	blobs[0].live = 1;
	for (int i = 0; i < 256; i++) {
		uint16_t rg = (uint16_t)(65535.0 * pow(i / 255.0, 1.5) + 0.5);

		blobs[0].lut[i] = (struct color_lut){ rg, rg, (uint16_t)(i * 257), 0 };
	}
	nblobs = 1;
	next_id = 100;
	creates = destroys = 0;
	master = 1;
	broken = 0;
	unknown = 0;
	sets = 0;
	memset(&last_set, 0, sizeof last_set);
}

/* The TrimUI Smart Pro S's display engine (the A523's sunxi-drm): one CRTC,
 * lit, its GAMMA_LUT 1024 entries long, no table on it */
static void a523(void)
{
	pixel2(0, 1);
	ncrtcs = 1;
	crtcs[0].values[4] = 1024;
	lut_entries = 1024;
}

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); fails++; } \
} while (0)

int main(void)
{
	int n;

	printf("check-panelgamma:\n");
	panelgamma_ioctl = fake_ioctl;

	pixel2(1, 1);
	n = panelgamma_clear(3);
	CHECK(n == 1, "an older splash's table: emptied, and said so (1)");
	CHECK(sets == 1 && last_set.obj_id == 49 && last_set.obj_type == OBJECT_CRTC &&
	      last_set.prop_id == 25 && last_set.value == 0,
	      "  ...the lit CRTC's GAMMA_LUT set to no blob, nothing else set");
	CHECK(crtcs[0].values[4] == 256 && crtcs[1].values[5] == 0,
	      "  ...GAMMA_LUT_SIZE beside it and the other CRTC left as they were");
	CHECK(unknown == 0, "  ...every request a number Linux knows");
	n = panelgamma_clear(3);
	CHECK(n == 0 && sets == 1, "  ...and asked again, nothing more to do");

	pixel2(0, 1);
	n = panelgamma_clear(3);
	CHECK(n == 0 && sets == 0, "a table already empty (this splash): left alone, no refresh's wait");

	pixel2(1, 0);
	n = panelgamma_clear(3);
	CHECK(n == 0 && sets == 0, "a kernel with no GAMMA_LUT (QEMU's display): nothing to do");

	pixel2(1, 1);
	master = 0;
	n = panelgamma_clear(3);
	CHECK(n == -1 && crtcs[0].values[5] == 47, "without DRM master the kernel refuses: -1, the table as it was");

	pixel2(1, 1);
	broken = 1;
	CHECK(panelgamma_clear(3) == -1, "not a display (the ioctls refused): -1");
	broken = 0;
	CHECK(panelgamma_clear(-1) == -1 && sets == 0, "no display at all (fd -1): -1, nothing asked");

	/* Under the floor */
	CHECK(panelgamma_out(13, 255) == 226 && panelgamma_out(9, 255) == 191 &&
	      panelgamma_out(13, 128) == 113 && panelgamma_out(9, 0) == 0,
	      "the table under the floor: 255 -> 226 at 13 and 191 at 9 (light 76% and 53%), 0 stays 0");
	{
		int same = 1;

		for (int i = 0; i < 256; i++)
			same &= panelgamma_out(17, i) == i && panelgamma_out(255, i) == i &&
			        panelgamma_out(0, i) == i;
		CHECK(same, "  ...and from the floor up, and with the light off, each value itself");
	}

	pixel2(0, 1);
	n = panelgamma_apply(3, 13);
	CHECK(n == 1 && sets == 1 && last_set.obj_id == 49 && last_set.prop_id == 25 &&
	      last_set.value == 100 && crtcs[1].values[5] == 0,
	      "13: a dimming table on the lit CRTC alone, as one new blob");
	{
		int b = blob_of(100), ok = b >= 0;

		for (int i = 0; ok && i < 256; i++)
			ok = blobs[b].lut[i].red == (uint16_t)(panelgamma_out(13, i) * 257) &&
			     blobs[b].lut[i].green == blobs[b].lut[i].red &&
			     blobs[b].lut[i].blue == blobs[b].lut[i].red && !blobs[b].lut[i].reserved;
		CHECK(ok, "  ...its entries the table's values over the 16 bits (255 is 65535), all three channels alike");
		/* What each kernel's driver makes of an entry: the value itself */
		for (int i = 0; ok && i < 256; i++) {
			unsigned v = blobs[b].lut[i].red, want = (unsigned)panelgamma_out(13, i);

			ok = (v * 255 + 32767) / 65535 == want &&   /* drm_color_lut_extract(v, 8): the Pixel 2's */
			     v >> 8 == want;                        /* the top byte: the RG35XX SP's */
		}
		CHECK(ok, "  ...and each the table's value again as a kernel rounds it to 8 bits, or takes the top 8");
	}
	CHECK(destroys == 1 && !blobs[blob_of(100)].held, "  ...and this program's hold on the blob let go");
	CHECK(unknown == 0, "  ...every request a number Linux knows");
	n = panelgamma_apply(3, 13);
	CHECK(n == 0 && sets == 1 && creates == 1, "13 again: the table already there, nothing loaded");
	n = panelgamma_apply(3, 9);
	CHECK(n == 1 && sets == 2 && crtcs[0].values[5] == 101 &&
	      blobs[blob_of(101)].lut[255].red == 191 * 257, "9: the other step's table");
	n = panelgamma_apply(3, 17);
	CHECK(n == 1 && crtcs[0].values[5] == 0, "back at the floor: emptied");

	n = panelgamma_apply(3, 122);
	CHECK(n == 0 && sets == 3, "  ...and above it, nothing more");
	/* A 1024-entry table, the A523's display engine's */
	a523();
	n = panelgamma_apply(3, 13);
	{
		int b = blob_of(100), ok = n == 1 && b >= 0 && blobs[b].len == 1024 * sizeof blobs[b].lut[0];
		int k;

		/* Entries 0, 341, 682 and 1023 fall on the code values 0, 85, 170
		 * and 255 exactly; the rest climb between their neighbours */
		for (k = 0; ok && k < 4; k++)
			ok = blobs[b].lut[k * 341].red == (uint16_t)(panelgamma_out(13, k * 85) * 257) &&
			     blobs[b].lut[k * 341].blue == blobs[b].lut[k * 341].red;
		for (k = 1; ok && k < 1024; k++)
			ok = blobs[b].lut[k].red >= blobs[b].lut[k - 1].red;
		CHECK(ok, "the A523's 1024 entries: 13's table at its own size, the code values' table on the "
		          "entries that fall on one, a straight climb between");
	}
	CHECK(panelgamma_apply(3, 13) == 0 && creates == 1, "  ...asked again: the table already there, nothing loaded");
	CHECK(panelgamma_apply(3, 17) == 1 && crtcs[0].values[5] == 0, "  ...back at the floor: emptied");
	crtcs[0].values[4] = 4096;
	CHECK(panelgamma_apply(3, 13) == -1 && crtcs[0].values[5] == 0,
	      "a table longer than this file makes (4096): refused, -1, none loaded");

	pixel2(1, 1);
	n = panelgamma_apply(3, 9);
	CHECK(n == 1 && crtcs[0].values[5] == 100, "9 over an older splash's table: replaced");

	pixel2(0, 1);
	crtcs[0].values[4] = 1024;
	n = panelgamma_apply(3, 9);
	CHECK(n == -1 && sets == 0 && creates == 0, "a table of another size than the VOP's: refused, nothing set");

	pixel2(0, 1);
	master = 0;
	n = panelgamma_apply(3, 9);
	CHECK(n == -1 && crtcs[0].values[5] == 0 && destroys == creates,
	      "without DRM master: -1, no table, no blob kept");

	/* Screen Colors: { temp, tint, contrast, gamma, night, lift }, each -10..+10 */
	{
		const panelgamma_color std = { 0, 0, 0, 0, 0, 0 }, warm6 = { 6, 0, 0, 0, 0, 0 }, warm10 = { 10, 0, 0, 0, 0, 0 },
		                       cool10 = { -10, 0, 0, 0, 0, 0 }, mag10 = { 0, 10, 0, 0, 0, 0 }, green10 = { 0, -10, 0, 0, 0, 0 },
		                       con5 = { 0, 0, 5, 0, 0, 0 }, flat10 = { 0, 0, -10, 0, 0, 0 }, con3 = { 0, 0, 3, 0, 0, 0 },
		                       vivid = { 0, 0, 3, -2, 0, 0 }, light10 = { 0, 0, 0, 10, 0, 0 }, dark10 = { 0, 0, 0, -10, 0, 0 };
		int same = 1, mono = 1, ends = 1, warm = 1, cool = 1;

		for (int raw = 0; raw <= 255; raw++)
			for (int ch = 0; ch < 3; ch++)
				for (int i = 0; i < 256; i++)
					same &= panelgamma_color_out(raw, &std, ch, i) == panelgamma_out(raw, i) &&
					        panelgamma_color_out(raw, NULL, ch, i) == panelgamma_out(raw, i);
		CHECK(same && panelgamma_color_standard(&std) && panelgamma_color_standard(NULL),
		      "Standard (all 0, or none): the table exactly as without Screen Colors, every step");
		/* Every row at every value, alone and with the others at their ends */
		for (int row = 0; row < 4; row++)
			for (int v = -PANELGAMMA_RANGE; v <= PANELGAMMA_RANGE; v++)
				for (int others = -1; others <= 1; others++) {
					panelgamma_color c;
					int *f = &c.temp;

					c.temp = c.tint = c.contrast = c.gamma = others * PANELGAMMA_RANGE;
					f[row] = v;
					for (int ch = 0; ch < 3; ch++) {
						ends &= panelgamma_color_out(122, &c, ch, 0) == 0;
						for (int i = 1; i < 256; i++)
							mono &= panelgamma_color_out(122, &c, ch, i) >=
							        panelgamma_color_out(122, &c, ch, i - 1);
					}
				}
		CHECK(mono && ends, "every value of every row, alone and with the rest at either end: the table rises "
		      "with its input (no band turns over) and keeps black black");
		CHECK(panelgamma_color_out(122, &warm6, 0, 255) == 255 && panelgamma_color_out(122, &warm6, 1, 255) == 241 &&
		      panelgamma_color_out(122, &warm6, 2, 255) == 213,
		      "Temperature +6: white 255,241,213 (green's light 88%, blue's 67%)");
		CHECK(panelgamma_color_out(122, &warm10, 0, 255) == 255 && panelgamma_color_out(122, &warm10, 1, 255) == 230 &&
		      panelgamma_color_out(122, &warm10, 2, 255) == 177,
		      "Temperature +10: white 255,230,177 (green's light 80%, blue's 45%)");
		for (int i = 1; i < 256; i++) {
			warm &= panelgamma_color_out(122, &warm10, 0, i) >= panelgamma_color_out(122, &warm10, 1, i) &&
			        panelgamma_color_out(122, &warm10, 1, i) >= panelgamma_color_out(122, &warm10, 2, i);
			cool &= panelgamma_color_out(122, &cool10, 2, i) >= panelgamma_color_out(122, &cool10, 1, i) &&
			        panelgamma_color_out(122, &cool10, 1, i) >= panelgamma_color_out(122, &cool10, 0, i);
		}
		CHECK(warm && cool, "  ...every grey warmer at +10 (red >= green >= blue), cooler at -10 (blue >= green >= red)");
		CHECK(panelgamma_color_out(122, &cool10, 0, 255) == 230 && panelgamma_color_out(122, &cool10, 1, 255) == 241 &&
		      panelgamma_color_out(122, &cool10, 2, 255) == 255,
		      "Temperature -10: white 230,241,255 (red's light 80%, green's 88%)");
		CHECK(panelgamma_color_out(122, &mag10, 1, 255) == 230 && panelgamma_color_out(122, &mag10, 0, 255) == 255 &&
		      panelgamma_color_out(122, &green10, 0, 255) == 230 && panelgamma_color_out(122, &green10, 2, 255) == 230 &&
		      panelgamma_color_out(122, &green10, 1, 255) == 255,
		      "Tint +10: green's light 80% (magenta); -10: red's and blue's (green)");
		CHECK(panelgamma_color_out(122, &con5, 0, 255) == 255 && panelgamma_color_out(122, &con5, 0, 128) == 128 &&
		      panelgamma_color_out(122, &con5, 0, 64) < 64 && panelgamma_color_out(122, &con5, 0, 192) > 192 &&
		      panelgamma_color_out(122, &con5, 2, 64) == panelgamma_color_out(122, &con5, 0, 64),
		      "Contrast +5: white and the middle kept, shadows darker, highlights brighter, every channel alike");
		CHECK(panelgamma_color_out(122, &flat10, 0, 255) == 255 && panelgamma_color_out(122, &flat10, 0, 128) == 128 &&
		      panelgamma_color_out(122, &flat10, 0, 64) > 64 && panelgamma_color_out(122, &flat10, 0, 192) < 192 &&
		      panelgamma_color_out(122, &flat10, 0, 0) == 0,
		      "Contrast -10: flatter (shadows lighter, highlights darker), black, the middle and white kept");
		CHECK(panelgamma_color_out(122, &light10, 0, 128) == 169 && panelgamma_color_out(122, &dark10, 0, 128) == 97 &&
		      panelgamma_color_out(122, &light10, 0, 255) == 255 && panelgamma_color_out(122, &dark10, 0, 255) == 255,
		      "Gamma +10: mid grey 128 -> 169; -10: 97; white kept");
		{
			/* The brightness boost's lift past the top rung (src/boost.h):
			 * three of Gamma's steps a cell, after the player's own */
			panelgamma_color l1 = std, l2 = std, l3 = std, both = light10;

			l1.lift = 1;
			l2.lift = 2;
			l3.lift = 3;
			both.lift = 1;
			CHECK(!panelgamma_color_standard(&l1), "a lift is a table, not Standard");
			CHECK(panelgamma_color_out(255, &l1, 0, 128) == 139 && panelgamma_color_out(255, &l2, 0, 128) == 151 &&
			      panelgamma_color_out(255, &l3, 0, 128) == 164,
			      "the boost's lift: mid grey 128 -> 139, 151, 164 at the top rung");
			CHECK(panelgamma_color_out(255, &l3, 1, 0) == 0 && panelgamma_color_out(255, &l3, 2, 255) == 255,
			      "and black and white kept");
			CHECK(panelgamma_color_out(255, &both, 0, 128) > panelgamma_color_out(255, &light10, 0, 128),
			      "over the player's own Gamma, lighter still");
		}
		CHECK(panelgamma_color_out(122, &vivid, 0, 255) == 255 &&
		      panelgamma_color_out(122, &vivid, 0, 48) < panelgamma_color_out(122, &con3, 0, 48),
		      "Vivid (Contrast +3, Gamma -2): deeper shadows than its Contrast +3 alone, white kept");
		CHECK(panelgamma_color_out(13, &warm6, 0, 255) == 226 && panelgamma_color_out(9, &warm6, 0, 255) == 191 &&
		      panelgamma_color_out(13, &warm6, 2, 255) < panelgamma_color_out(122, &warm6, 2, 255),
		      "  ...and under the floor each on top of the dimming: red 255 -> 226 at 13 as before, blue lower still");

		pixel2(0, 1);
		n = panelgamma_apply_color(3, 122, &warm6);
		CHECK(n == 1 && crtcs[0].values[5] == 100 && crtcs[1].values[5] == 0,
		      "Temperature +6 above the floor: a table on the lit CRTC (the backlight alone made no table before)");
		{
			int b = blob_of(100);

			CHECK(b >= 0 && blobs[b].lut[255].red == 255 * 257 && blobs[b].lut[255].green == 241 * 257 &&
			      blobs[b].lut[255].blue == 213 * 257, "  ...its channels apart: red, green, blue each its own");
		}
		n = panelgamma_apply_color(3, 122, &warm6);
		CHECK(n == 0 && creates == 1, "  ...asked again: nothing loaded, no blink");
		n = panelgamma_apply_color(3, 13, &warm6);
		CHECK(n == 1 && blobs[blob_of(101)].lut[255].red == 226 * 257, "  ...a step under the floor: both in one table");
		n = panelgamma_apply_color(3, 122, &std);
		CHECK(n == 1 && crtcs[0].values[5] == 0, "back to Standard above the floor: no table, as before");
	}

	/* The file the launcher leaves for Diatom and portkeys */
	{
		char dir[] = "/tmp/zyperos-pg-XXXXXX", path[64];
		panelgamma_color c = { 9, 9, 9, 9, 0, 0 }, w = { 4, -3, 2, -1, 0, 0 };

		if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
		snprintf(path, sizeof path, "%s/screen", dir);
		CHECK(panelgamma_color_read(path, &c) == 0 && panelgamma_color_standard(&c),
		      "no file (a cold boot before the launcher): Standard");
		CHECK(panelgamma_color_write(path, &w) == 0 && panelgamma_color_read(path, &c) == 1 &&
		      c.temp == 4 && c.tint == -3 && c.contrast == 2 && c.gamma == -1, "written and read back, signs too");
		{
			FILE *f = fopen(path, "w");

			fputs("temp=99 tint=-40 bogus night=3 contrast=3 gamma=x\n", f);
			fclose(f);
		}
		CHECK(panelgamma_color_read(path, &c) == 1 && c.temp == PANELGAMMA_RANGE && c.tint == -PANELGAMMA_RANGE &&
		      c.contrast == 3 && c.gamma == 0,
		      "a line out of range: each value put in range, a word it does not know passed over");
		{
			FILE *f = fopen(path, "w");

			fclose(f);
		}
		CHECK(panelgamma_color_read(path, &c) == 1 && panelgamma_color_standard(&c), "an empty file: Standard");
		remove(path);
		CHECK(mkfifo(path, 0644) == 0 && panelgamma_color_read(path, &c) == 1 && panelgamma_color_standard(&c),
		      "a FIFO at the name: Standard at once, no wait for a writer");
		CHECK(panelgamma_color_write(path, &w) == 0 && panelgamma_color_read(path, &c) == 1 && c.temp == 4,
		      "  ...and a write puts a file in its place");
		{
			char tmp[80];

			snprintf(tmp, sizeof tmp, "%s.tmp", path);
			CHECK(symlink("/nonexistent-zyperos-pg-target", tmp) == 0 && panelgamma_color_write(path, &w) == 0 &&
			      access("/nonexistent-zyperos-pg-target", F_OK) != 0 && access(tmp, F_OK) != 0,
			      "a link left at the temporary's name: not followed, the write made all the same");
		}
		remove(path);
		rmdir(dir);
	}

	if (fails) {
		printf("check-panelgamma: %d failed\n", fails);
		return 1;
	}
	printf("check-panelgamma: all passed\n");
	return 0;
}
