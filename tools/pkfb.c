/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame on a framebuffer panel, kept under the in-game menu over a port
 * and put back after it: see pkfb.h. */
#include "pkfb.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "portmenu.h"   /* PORT_MENU_MAGIC */

#ifdef __linux__
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#endif

int pkfb_page_of(uint32_t yoffset, uint32_t h, uint32_t pages)
{
	if (!h || yoffset % h || yoffset / h >= pages) return -1;
	return (int)(yoffset / h);
}

bool pkfb_keep_at(pkfb *f, uint32_t yoffset)
{
	const size_t page = (size_t)f->line * f->h;
	int k = pkfb_page_of(yoffset, f->h, f->pages);

	if (k < 0 || !f->map) return false;
	if (!f->kept && !(f->kept = malloc(page))) return false;
	memcpy(f->kept, f->map + (size_t)k * page, page);
	f->yoffset = yoffset;
	return true;
}

bool pkfb_fill_pages(pkfb *f)
{
	const size_t page = (size_t)f->line * f->h;
	uint32_t k;

	if (!f->kept || !f->map) return false;
	for (k = 0; k < f->pages; k++) memcpy(f->map + (size_t)k * page, f->kept, page);
	return true;
}

static bool write_all(int fd, const void *buf, size_t n)
{
	const uint8_t *b = buf;

	while (n) {
		ssize_t w = write(fd, b, n);

		if (w < 0 && errno == EINTR) continue;
		if (w <= 0) return false;
		b += w;
		n -= (size_t)w;
	}
	return true;
}

bool pkfb_still_write(int fd, const uint8_t *page, uint32_t line, uint32_t w, uint32_t h)
{
	uint8_t hdr[8];
	uint32_t y;

	if (!w || !h || w > 0xffff || h > 0xffff || line < (size_t)w * 4) return false;
	memcpy(hdr, PORT_MENU_MAGIC, 4);
	hdr[4] = (uint8_t)w;  hdr[5] = (uint8_t)(w >> 8);
	hdr[6] = (uint8_t)h;  hdr[7] = (uint8_t)(h >> 8);
	if (!write_all(fd, hdr, sizeof hdr)) return false;
	for (y = 0; y < h; y++)
		if (!write_all(fd, page + (size_t)y * line, (size_t)w * 4)) return false;
	return true;
}

bool pkfb_still(const pkfb *f, const char *path)
{
	char tmp[256];
	bool ok;
	int fd;

	if (!f->kept || !f->xrgb) return false;
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600)) < 0) return false;
	ok = pkfb_still_write(fd, f->kept, f->line, f->w, f->h);
	if (close(fd)) ok = false;
	ok = ok && rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	return ok;
}

void pkfb_close(pkfb *f)
{
#ifdef __linux__
	if (f->map && f->fd >= 0) munmap(f->map, f->size);
#endif
	if (f->fd >= 0) close(f->fd);
	free(f->kept);
	memset(f, 0, sizeof *f);
	f->fd = -1;
}

#ifdef __linux__
bool pkfb_open(pkfb *f, const char *dev)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo x;
	void *m;

	memset(f, 0, sizeof *f);
	f->fd = -1;
	if (!dev || (f->fd = open(dev, O_RDWR | O_CLOEXEC)) < 0) return false;
	if (ioctl(f->fd, FBIOGET_VSCREENINFO, &v) < 0 || ioctl(f->fd, FBIOGET_FSCREENINFO, &x) < 0 ||
	    !v.xres || !v.yres || v.yres_virtual < v.yres || x.line_length < v.xres * (v.bits_per_pixel / 8)) {
		pkfb_close(f);
		return false;
	}
	f->w = v.xres;
	f->h = v.yres;
	f->line = x.line_length;
	f->bpp = v.bits_per_pixel;
	f->pages = v.yres_virtual / v.yres;
	/* Only the pages the memory holds whole */
	if ((size_t)f->line * f->h * f->pages > x.smem_len) f->pages = x.smem_len / ((size_t)f->line * f->h);
	f->xrgb = v.bits_per_pixel == 32 && v.red.offset == 16 && v.green.offset == 8 && v.blue.offset == 0 &&
	          v.red.length == 8 && v.green.length == 8 && v.blue.length == 8;
	f->size = (size_t)f->line * f->h * f->pages;
	if (!f->pages ||
	    (m = mmap(NULL, f->size, PROT_READ | PROT_WRITE, MAP_SHARED, f->fd, 0)) == MAP_FAILED) {
		pkfb_close(f);
		return false;
	}
	f->map = m;
	return true;
}

bool pkfb_keep(pkfb *f)
{
	struct fb_var_screeninfo v;

	if (f->fd < 0 || ioctl(f->fd, FBIOGET_VSCREENINFO, &v) < 0) return false;
	return pkfb_keep_at(f, v.yoffset);
}

bool pkfb_put_back(pkfb *f)
{
	struct fb_var_screeninfo v;

	if (f->fd < 0 || !pkfb_fill_pages(f) || ioctl(f->fd, FBIOGET_VSCREENINFO, &v) < 0) return false;
	v.xoffset = 0;
	v.yoffset = f->yoffset;
	return ioctl(f->fd, FBIOPAN_DISPLAY, &v) == 0;
}
#else
/* No framebuffer off Linux: the check drives the parts above instead */
bool pkfb_open(pkfb *f, const char *dev)
{
	(void)dev;
	memset(f, 0, sizeof *f);
	f->fd = -1;
	return false;
}
bool pkfb_keep(pkfb *f) { (void)f; return false; }
bool pkfb_put_back(pkfb *f) { (void)f; return false; }
#endif
