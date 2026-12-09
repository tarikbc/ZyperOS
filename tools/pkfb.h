/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PKFB_H
#define ZYPEROS_PKFB_H

/* The in-game menu over a port on a panel that is a Linux framebuffer (the
 * TrimUI Brick's fb0, tools/pkdev.h's pkdev_menu_fb): what portkeys keeps of
 * the panel there, where on a DRM display it borrows the port's master
 * (tools/portkeys.c, menu_show_fb and menu_show_as).
 *
 * No program is the display's master on the Brick. Each one that draws (a
 * port through SDL2's pvrfb or gl4es, PortMaster, the launcher) has a
 * PowerVR display context of its own: the kernel's display class makes one
 * per program and keeps a list of them, any number (the DDK 1.11's
 * services/server/common/dc_server.c, DCDisplayContextCreate), and fb0's
 * driver gives each context its own two buffers, fb0's first two pages,
 * which that context's flips pan to (services/3rdparty/dc_sunxi/dc_sunxi.c:
 * the buffer IDs are a context's own, DC_SUNXI_GetBufferID, and a buffer's
 * memory is its page, DC_SUNXI_BufferAcquire). So the launcher started for
 * the menu draws on the same pages as the stopped port, with nothing to let
 * go of first, and the port's frame is what it would lose: the menu draws
 * over both pages, and its context's last flip, as it closes, pans to page
 * 0 (DC_SUNXI_ContextConfigure with no pipes).
 *
 * Hence the frame on the panel kept before the menu starts (pkfb_keep: the
 * page the pan shows, as its bytes are), written as the menu's backdrop
 * (pkfb_still, src/portmenu.h's PORT_MENU_STILL), and put back after it on
 * every page, then panned to where it was (pkfb_put_back): whichever page the
 * last flip leaves on the panel, the menu's closing one or the port's next,
 * shows the port's frame until the port draws its next.
 *
 * Every page, and not only the two the contexts flip between: the number of
 * those is the closed userspace's and the DDK's build's to say
 * (NULLWS_BUFFERS_COUNT, NUM_PREFERRED_BUFFERS), and a page nobody flips to
 * is no worse for the frame. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
	int      fd;            /* the framebuffer, -1 for none (a check's) */
	uint8_t *map;           /* all of its pages */
	size_t   size;          /* line * h * pages */
	uint32_t w, h;          /* a page as the panel shows it, in pixels */
	uint32_t line;          /* a row, in bytes (the driver's line_length) */
	uint32_t pages;         /* yres_virtual / yres */
	uint32_t bpp;
	bool     xrgb;          /* 32-bit with red at 16, green at 8, blue at 0:
	                         * the still's own form (XRGB8888) */
	uint32_t yoffset;       /* where the pan was when the frame was kept */
	uint8_t *kept;          /* that page, line * h bytes; NULL before */
} pkfb;

/* The framebuffer `dev`, its geometry read and every page mapped. False,
 * with nothing open, when it cannot be read or mapped. */
bool pkfb_open(pkfb *f, const char *dev);

/* The page the panel shows now (the pan's offset) copied out. False when
 * the offset is no page's, or there is no memory for it. */
bool pkfb_keep(pkfb *f);

/* The kept page as src/portmenu.h's still at `path`: "ZPST", the width and
 * the height (16 bits each, little-endian), then its rows of 4 bytes a
 * pixel, as the launcher's plat_load_screen reads it. False when nothing is
 * kept, the pixels are not XRGB8888, or it could not be written; written
 * whole under a temporary name and renamed in, so a reader never sees half. */
bool pkfb_still(const pkfb *f, const char *path);

/* The kept page written into every page, then the panel panned back to the
 * offset it was at. False when nothing is kept or the pan was refused. */
bool pkfb_put_back(pkfb *f);

void pkfb_close(pkfb *f);

/* ---- the parts with no device in them, for tools/pkfb-check.c ---------- */

/* `yoffset` as a page: its number, or -1 when it is no page's start or past
 * the last (a pan nobody's flip makes) */
int pkfb_page_of(uint32_t yoffset, uint32_t h, uint32_t pages);

/* pkfb_keep and pkfb_put_back on a mapping already made (f->map, f->line,
 * f->h, f->pages): the page at `yoffset` copied out; the kept page into every
 * page. No ioctl. */
bool pkfb_keep_at(pkfb *f, uint32_t yoffset);
bool pkfb_fill_pages(pkfb *f);

/* The still's bytes into the file `fd`: its header, then each of the
 * page's `h` rows, `w` pixels of 4 bytes, out of rows `line` bytes apart */
bool pkfb_still_write(int fd, const uint8_t *page, uint32_t line, uint32_t w, uint32_t h);

#endif
