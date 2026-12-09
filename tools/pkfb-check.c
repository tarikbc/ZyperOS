/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-pkfb
 *
 * The frame on a framebuffer panel under the in-game menu over a port
 * (tools/pkfb.h, the Brick's fb0): the page the pan shows is the one kept,
 * whatever padding the driver puts at each row's end; a pan that is no
 * page's start, or past the last page, keeps nothing; the still is the
 * launcher's form (src/portmenu.h: "ZPST", the width and height, the rows
 * packed, 4 bytes a pixel) whatever the rows' stride; and the frame put back
 * fills every page, so whichever page a flip shows last, the menu's
 * closing one (page 0) included, shows the port's frame. A buffer in memory
 * stands in for the framebuffer: no device, no ioctl. */
#include "pkfb.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "portmenu.h"

static int failures, checks;

#define CHECK(cond, what) do { \
	checks++; \
	if (!(cond)) { printf("  FAIL: %s (line %d)\n", what, __LINE__); failures++; } \
} while (0)

/* A page's pixel: its page, row and column in it, and padding bytes 0xEE */
static uint32_t px_of(uint32_t page, uint32_t y, uint32_t x)
{
	return 0xFF000000u | page << 20 | (y & 0x3ff) << 10 | (x & 0x3ff);
}

static void fill(pkfb *f)
{
	uint32_t k, y, x;

	memset(f->map, 0xEE, f->size);
	for (k = 0; k < f->pages; k++)
		for (y = 0; y < f->h; y++) {
			uint8_t *row = f->map + ((size_t)k * f->h + y) * f->line;

			for (x = 0; x < f->w; x++) {
				uint32_t v = px_of(k, y, x);

				memcpy(row + (size_t)x * 4, &v, 4);
			}
		}
}

/* Page `k` of the mapping holds page `want`'s pixels, padding left alone */
static bool page_is(const pkfb *f, uint32_t k, uint32_t want)
{
	uint32_t y, x;

	for (y = 0; y < f->h; y++) {
		const uint8_t *row = f->map + ((size_t)k * f->h + y) * f->line;

		for (x = 0; x < f->w; x++) {
			uint32_t v;

			memcpy(&v, row + (size_t)x * 4, 4);
			if (v != px_of(want, y, x)) return false;
		}
	}
	return true;
}

int main(void)
{
	/* The Brick's geometry in small: three pages, rows with padding */
	pkfb f = { .fd = -1, .w = 24, .h = 16, .line = 24 * 4 + 32, .pages = 3, .xrgb = true };
	char path[] = "/tmp/pkfb-check-XXXXXX";
	unsigned char hdr[8];
	uint32_t y;
	bool rows_ok = true;
	int fd;

	f.size = (size_t)f.line * f.h * f.pages;
	f.map = malloc(f.size);
	if (!f.map) return 1;

	/* Which page an offset is */
	CHECK(pkfb_page_of(0, 768, 3) == 0, "offset 0 is page 0");
	CHECK(pkfb_page_of(768, 768, 3) == 1, "offset 768 is page 1");
	CHECK(pkfb_page_of(1536, 768, 3) == 2, "offset 1536 is page 2");
	CHECK(pkfb_page_of(2304, 768, 3) == -1, "past the last page is none");
	CHECK(pkfb_page_of(100, 768, 3) == -1, "a pan mid-page is none");
	CHECK(pkfb_page_of(0, 0, 3) == -1, "no rows is none");

	/* Kept: the page the pan shows */
	fill(&f);
	CHECK(!pkfb_keep_at(&f, 5), "a pan mid-page keeps nothing");
	CHECK(!pkfb_keep_at(&f, f.h * 3), "a pan past the last page keeps nothing");
	CHECK(pkfb_keep_at(&f, f.h), "the pan on page 1 keeps it");
	CHECK(f.yoffset == f.h, "and remembers the pan");

	/* The still: the header and the rows packed, no padding */
	if ((fd = mkstemp(path)) < 0) return 1;
	CHECK(pkfb_still_write(fd, f.kept, f.line, f.w, f.h), "the still is written");
	close(fd);
	if ((fd = open(path, O_RDONLY)) >= 0) {
		uint32_t *row = malloc((size_t)f.w * 4);
		off_t end;

		CHECK(read(fd, hdr, sizeof hdr) == (ssize_t)sizeof hdr, "the still has a header");
		CHECK(!memcmp(hdr, PORT_MENU_MAGIC, 4), "its magic is the launcher's");
		CHECK((hdr[4] | hdr[5] << 8) == (int)f.w && (hdr[6] | hdr[7] << 8) == (int)f.h,
		      "its width and height are the page's");
		for (y = 0; y < f.h && row; y++) {
			uint32_t x;

			if (read(fd, row, (size_t)f.w * 4) != (ssize_t)(f.w * 4)) { rows_ok = false; break; }
			for (x = 0; x < f.w; x++)
				if (row[x] != px_of(1, y, x)) rows_ok = false;
		}
		CHECK(rows_ok, "its rows are page 1's, packed (the padding left out)");
		end = lseek(fd, 0, SEEK_END);
		CHECK(end == (off_t)(8 + (size_t)f.w * f.h * 4), "and nothing more");
		free(row);
		close(fd);
	}
	unlink(path);
	CHECK(!pkfb_still_write(-1, f.kept, f.w * 4 - 4, f.w, f.h), "rows narrower than the width are refused");

	/* Through pkfb_still, as portkeys writes it */
	strcpy(path, "/tmp/pkfb-check-XXXXXX");
	if ((fd = mkstemp(path)) >= 0) close(fd);
	CHECK(pkfb_still(&f, path), "pkfb_still writes the kept page");
	f.xrgb = false;
	unlink(path);
	CHECK(!pkfb_still(&f, path) && access(path, F_OK) != 0,
	      "pixels in another form are no still, and leave no file");
	f.xrgb = true;

	/* The menu draws over the pages; put back fills every one */
	memset(f.map, 0x11, f.size);
	CHECK(pkfb_fill_pages(&f), "the kept page goes back");
	CHECK(page_is(&f, 0, 1) && page_is(&f, 1, 1) && page_is(&f, 2, 1),
	      "on every page, page 0 (the menu's closing flip) included");

	/* Nothing kept: nothing put back */
	{
		pkfb g = { .fd = -1, .map = f.map, .w = f.w, .h = f.h, .line = f.line, .pages = f.pages };

		CHECK(!pkfb_fill_pages(&g), "nothing kept, nothing put back");
		CHECK(!pkfb_still(&g, path), "nothing kept, no still");
	}

	free(f.kept);
	free(f.map);
	printf("check-pkfb: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
