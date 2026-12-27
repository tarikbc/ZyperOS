/* SPDX-License-Identifier: GPL-3.0-only
 * The logo at rest in the kernel's own frame buffer, with the player's colors
 * and light: with the kernel's calls alone and no library. The kernel scans
 * that buffer out already and wakes the panel by itself, so what lies there
 * when the panel is awake is its first frame. */
#ifndef ZYSTART_PICTURE_H
#define ZYSTART_PICTURE_H
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <linux/fb.h>

static int dio(int fd, unsigned long q, void *a)
{
	int r;

	do r = ioctl(fd, q, a);
	while (r < 0 && (errno == EINTR || errno == EAGAIN));
	return r;
}

/* The logo's file (scripts/start-logo.py): "ZYPIC4", its width, its height
 * and its words, then the pixels as runs: a word n with the top bit set and
 * one pixel for n of them, or n and the n pixels */
struct pic { char magic[8]; uint32_t w, h, words, spare; uint32_t d[]; };

static uint32_t *pic_read(const char *from, int *w, int *h)
{
	struct stat st;
	const struct pic *p;
	uint32_t *o;
	size_t n, k = 0, at = 0;
	int fd = open(from, O_RDONLY | O_CLOEXEC);

	if (fd < 0) return NULL;
	if (fstat(fd, &st) || st.st_size < (off_t)sizeof *p || !(p = malloc((size_t)st.st_size)) ||
	    read(fd, (void *)p, (size_t)st.st_size) != st.st_size) {
		close(fd);
		return NULL;
	}
	close(fd);
	if (memcmp(p->magic, "ZYPIC4\0", 8) || !p->w || !p->h || p->w > 2000 || p->h > 2000 ||
	    p->words > ((size_t)st.st_size - sizeof *p) / 4) return NULL;
	n = (size_t)p->w * p->h;
	o = mmap(NULL, n * 4, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
	if (o == MAP_FAILED) return NULL;
	while (at < p->words && k < n) {
		uint32_t c = p->d[at++], m = c & 0x7fffffff;

		if (!m || m > n - k || at >= p->words) return NULL;
		if (c >> 31) {
			for (c = p->d[at++]; m; m--) o[k++] = c;
		} else {
			if (m > p->words - at) return NULL;
			memcpy(o + k, p->d + at, (size_t)m * 4);
			k += m;
			at += m;
		}
	}
	*w = (int)p->w;
	*h = (int)p->h;
	return k == n ? o : NULL;
}

static void light_at(const char *v)
{
	int fd = -1;

	for (int i = 0; i < 100 && fd < 0; i++)
		if ((fd = open("/sys/class/backlight/backlight/brightness", O_WRONLY | O_CLOEXEC)) < 0) usleep(1000);
	if (fd < 0 || write(fd, v, strlen(v)) < 0) say("the light was not set");
	if (fd >= 0) close(fd);
}

/* The player's light (zybright on the kernel's line), which the splash sets
 * in a plain start */
static void light(void)
{
	const char *v = getenv("zybright");

	light_at(v && *v >= '0' && *v <= '9' ? v : FIRST_LIGHT);
}

/* The player's colors on the display before it lights: Screen Colors,
 * Saturation and Night Mode, as the launcher keeps them finished in the room
 * (src/device/pixel2.c, screen_first_keep, whose form this is). On a thread
 * beside the logo's reading; the light waits for it, half a second at most. */
static int color_done;

static int night_now(const struct room_colors *c)
{
	int64_t t = time(NULL);

	if (!c->warm || t < 1600000000) return 0;
	if (c->always) return 1;
	for (int i = 0; i < c->nights && i < 3; i++)
		if (t >= c->from[i] && t < c->until[i]) return 1;
	/* Off for longer than the nights it has: the same hours of today */
	return c->nights > 0 && c->nights <= 3 && t >= c->until[c->nights - 1] &&
	       (t - c->from[0]) % 86400 < c->until[0] - c->from[0];
}

static int color_read(struct room_colors *c)
{
	static uint8_t b[4096] __attribute__((aligned(4096)));
	int fd = open(root_dev, O_RDONLY | O_CLOEXEC | O_DIRECT), n;

	n = fd >= 0 && pread(fd, b, sizeof b, ROOM_AT(ROOM_COLORS)) == (ssize_t)sizeof b;
	if (fd >= 0) close(fd);
	if (!n) return 0;
	memcpy(c, b, sizeof *c);
	return c->magic == COLORS_MAGIC && c->sum == sum_of(b + 8, sizeof *c - 8);
}

/* The display's device, once the kernel has it; *crtc: its first one */
static int color_card(uint32_t *crtc)
{
	for (int n = 0; n < 200; n++) {
		for (int i = 0; i < 2; i++) {
			struct drm_mode_card_res r;
			uint32_t crtcs[8] = { 0 };
			char p[40];
			int fd;

			snprintf(p, sizeof p, "/dev/dri/card%d", i);
			if ((fd = open(p, O_RDWR | O_CLOEXEC)) < 0) continue;
			memset(&r, 0, sizeof r);
			r.crtc_id_ptr = (uintptr_t)crtcs;
			r.count_crtcs = 8;
			if (!dio(fd, DRM_IOCTL_MODE_GETRESOURCES, &r) && r.count_crtcs) {
				*crtc = crtcs[0];
				return fd;
			}
			close(fd);
		}
		usleep(1000);
	}
	return -1;
}

static void color_set(const struct room_colors *c)
{
	struct drm_color_lut lut[256];
	struct drm_mode_obj_get_properties o;
	struct drm_mode_create_blob cb;
	struct drm_mode_obj_set_property sp;
	uint32_t ids[64], crtc, prop = 0;
	uint64_t vals[64], size = 0;
	const int night = night_now(c);
	int fd = open(SATURATION, O_WRONLY | O_CLOEXEC);

	if (fd >= 0) {
		char v[16];
		int n = snprintf(v, sizeof v, "%d\n", c->saturation);

		if (write(fd, v, (size_t)n) < 0) say("the saturation was not set");
		close(fd);
	}
	for (int i = 0; i < 256; i++) {
		lut[i].red = c->lut[night][0][i] * 257;
		lut[i].green = c->lut[night][1][i] * 257;
		lut[i].blue = c->lut[night][2][i] * 257;
		lut[i].reserved = 0;
	}
	if ((fd = color_card(&crtc)) < 0) {
		say("colors: no display");
		return;
	}
	memset(&o, 0, sizeof o);
	o.obj_id = crtc;
	o.obj_type = DRM_MODE_OBJECT_CRTC;
	o.props_ptr = (uintptr_t)ids;
	o.prop_values_ptr = (uintptr_t)vals;
	o.count_props = 64;
	if (!dio(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &o))
		for (uint32_t i = 0; i < o.count_props && i < 64; i++) {
			struct drm_mode_get_property g;

			memset(&g, 0, sizeof g);
			g.prop_id = ids[i];
			if (dio(fd, DRM_IOCTL_MODE_GETPROPERTY, &g)) continue;
			if (!strcmp(g.name, "GAMMA_LUT")) prop = ids[i];
			else if (!strcmp(g.name, "GAMMA_LUT_SIZE")) size = vals[i];
		}
	memset(&cb, 0, sizeof cb);
	cb.data = (uintptr_t)lut;
	cb.length = sizeof lut;
	if (!prop || size != 256 || dio(fd, DRM_IOCTL_MODE_CREATEPROPBLOB, &cb)) {
		say("colors: no table of 256 here (%d)", (int)size);
	} else {
		memset(&sp, 0, sizeof sp);
		sp.value = cb.blob_id;
		sp.prop_id = prop;
		sp.obj_id = crtc;
		sp.obj_type = DRM_MODE_OBJECT_CRTC;
		say("colors: %s, night %d, saturation %d",
		    dio(fd, DRM_IOCTL_MODE_OBJ_SETPROPERTY, &sp) ? strerror(errno) : "on the display", night, c->saturation);
	}
	/* The file stays open, its hold of the display given back: closing the
	 * last one makes the kernel set the display again */
	dio(fd, DRM_IOCTL_DROP_MASTER, NULL);
}

static void *color_run(void *u)
{
	static struct room_colors c;

	(void)u;
	if (color_read(&c)) color_set(&c);
	else say("no colors kept");
	__atomic_store_n(&color_done, 1, __ATOMIC_RELEASE);
	return NULL;
}

/* 0 when the logo is in the frame buffer; the panel lights when its own
 * power-on is over. Nothing here may wait for that: a call that asks the
 * display (FBIO_WAITFORVSYNC, FBIOPAN_DISPLAY, FBIOBLANK, FBIOPUT_*) holds the
 * frame buffer's own lock while it waits, and /dev/fb0's open needs that lock,
 * so the launcher stood at its door until the panel was on. The FBIOGET_* ones
 * only copy what the kernel has (check-zystart holds this). /dev/early.pic
 * tells it that its first home goes there too: the rows' bytes, the width and
 * the height */
static int pic_show(const uint32_t *pic, int w, int h)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo x;
	uint8_t *px;
	FILE *o;
	int fd = -1;

	for (int n = 0; n < 200 && (fd = open("/dev/fb0", O_RDWR | O_CLOEXEC)) < 0; n++) usleep(1000);
	if (fd < 0) return -1;
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &x) || v.bits_per_pixel != 32 ||
	    (int)v.xres != w || (int)v.yres != h ||
	    (px = mmap(NULL, (size_t)x.line_length * (size_t)h, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)) == MAP_FAILED) {
		close(fd);
		return -1;
	}
	for (int y = 0; y < h; y++) memcpy(px + (size_t)y * x.line_length, pic + (size_t)y * (size_t)w, (size_t)w * 4);
	/* The kernel sets the colors only once the panel's own power-on is over,
	 * and the panel shows the picture from then on: dark until both are there,
	 * or the first frames would be in the panel's colors, not the player's */
	light_at("0");
	if ((o = fopen("/dev/early.pic.new", "w"))) {
		fprintf(o, "%u %d %d\n", x.line_length, w, h);
		if (!fclose(o)) rename("/dev/early.pic.new", "/dev/early.pic");
	}
	say("the logo is in the frame buffer, %dx%d", w, h);
	for (int n = 0; n < 1000 && !__atomic_load_n(&color_done, __ATOMIC_ACQUIRE); n++) usleep(500);
	light();
	close(fd);
	return 0;
}
#endif
