/* SPDX-License-Identifier: GPL-3.0-only */
/* portkeys's overlay on the A133's display engine (tools/pklayer.h): the
 * Brick, the Brick Pro and the Smart Pro, whose backend points pkdev_layer
 * here (tools/pkdev_brick.c). Built for every handheld, as tools/pkfb.c is;
 * nothing else points at it.
 *
 * THE LAYER is src/sunxi_layer.h's: channel 2, layer 0, zorder 8, above
 * fb0's, where TrimUI's own system shows its notices. It is on only while
 * something shows, and only as big as the picture: one DISP_LAYER_SET_CONFIG2
 * with the window and the buffer shows a frame, one with the layer off takes
 * it down. Nothing here opens, maps or pans fb0: the program's frames, its
 * pages and its flips are as they would be with no overlay.
 *
 * THE PANEL is the engine's screen (DISP_GET_SCN_WIDTH, _HEIGHT): 1024 x 768
 * on the Brick and the Brick Pro, 720 x 1280 on the Smart Pro, whose kernel
 * turns fb0's 1280 x 720 onto it with the G2D (fb_g2d_rot.c, the device
 * tree's degree0 = 3). The overlay is no page of fb0, so the G2D does not
 * turn it: it is drawn turned the way fb0's picture is turned, which fb0's
 * var.rotate names (/sys/class/graphics/fb0/rotate). There fb_g2d_rot_create
 * writes G2D_ROT_270 for degree0 3, and Allwinner's own software turn for the
 * same degree0 3 (de/disp_rotation_sw.h's rot_270_u32) puts a landscape
 * (x, y) at the panel's (y, W - 1 - x): the landscape top along the panel's
 * left edge, which is pkover_render's turn, the Pixel 2's. TrimUI's
 * trimui_osdd turns its own notice with the same G2D_ROT_270, and its
 * software turn beside it (rotate_90_to_mem) is that same (y, W - 1 - x). Any
 * other turn, or a panel whose shape does not match it, is no turn this
 * knows: no overlay, said once, rather than a picture on its side.
 *
 * THE BUFFERS are a dma-buf each of ION's CMA heap, uncached, the heap the
 * display driver takes fb0 itself from (dev_disp.c's
 * __disp_ion_alloc_coherent, ION_HEAP_TYPE_DMA): made at the first frame, as
 * big as the largest window (the panel's width padded to 16 pixels, by its
 * height), kept until portkeys ends. The CMA heap alone, never the system
 * heap the driver falls back on for fb0: the engine takes a buffer only in
 * one piece (disp_dma_map_core refuses a map of more than one segment), the
 * system heap's pages map to several through the engine's IOMMU (the display
 * device sets no dma_parms, so 64 KiB is its longest segment), and
 * disp_mgr_set_layer_config2 copies a refused map's item before it looks at
 * it, a NULL pointer in the kernel. With no room on the CMA heap there is
 * no overlay, said once. The driver keeps its maps of the last few frames'
 * buffers until later commits let them go, so their memory goes back only
 * with the next portkeys's frames.
 *
 * THREE OF THEM, AND NO WAIT FOR THE BLANK. A frame is written into a buffer
 * neither on the panel nor the one before it, then one ioctl switches the
 * layer to it, which the engine takes at the next vertical blank. The
 * driver's FBIO_WAITFORVSYNC returns at once (dev_fb.c), its vsync events are
 * a uevent a frame (DISP_VSYNC_EVENT_EN), and a pan of fb0 is the program's:
 * so nothing here says when a switch was taken. Frames come 16 ms apart at
 * the most while the bar moves (portkeys's bar_tick); the panels refresh
 * every 16.6 ms (the Brick, 60.2 Hz) and 16.8 ms (the Smart Pro, 59.4 Hz). With
 * two buffers, the one written would be the one switched away from a frame
 * before, which the engine can still be showing for the last fraction of a
 * refresh. With three, it was switched away from two frames before, 32 ms:
 * a refresh and more. */
#include "pklayer.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "sunxi_layer.h"

#ifdef __linux__
#include <linux/ioctl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#else
#include <sys/ioctl.h>
#include <sys/mman.h>
#endif

/* ION as the 4.9 kernel has it (drivers/staging/android/uapi/ion.h): a
 * handle for an allocation, a dma-buf fd shared from it, the handle let go
 * of (the dma-buf keeps the memory). The heap is the device tree's heap_cma,
 * id 4 (ION_HEAP_TYPE_DMA). */
struct pk_ion_alloc  { size_t len, align; unsigned int heap_id_mask, flags; int handle; };
struct pk_ion_fd     { int handle, fd; };
struct pk_ion_handle { int handle; };
#define PK_ION_IOC_ALLOC 0xc0204900u
#define PK_ION_IOC_FREE  0xc0044901u
#define PK_ION_IOC_SHARE 0xc0084904u
#define PK_ION_HEAP_CMA  (1u << 4)
_Static_assert(sizeof(struct pk_ion_alloc) == 32, "ion_allocation_data is 32 bytes on arm64");
#ifdef __linux__
_Static_assert(PK_ION_IOC_ALLOC == _IOWR('I', 0, struct pk_ion_alloc) &&
               PK_ION_IOC_FREE == _IOWR('I', 1, struct pk_ion_handle) &&
               PK_ION_IOC_SHARE == _IOWR('I', 4, struct pk_ion_fd), "ION's commands");
#endif

/* What fb_g2d_rot_create writes in fb0's var.rotate for degree0 3
 * (include/linux/g2d_driver.h's G2D_ROT_270) */
#define FB0_ROTATE_270 0x300
#define FB0_ROTATE     "/sys/class/graphics/fb0/rotate"

#define BUFS 3

static int sys_open(const char *path, int flags) { return open(path, flags); }
static int sys_close(int fd) { return close(fd); }
static int sys_ioctl(int fd, unsigned long request, void *arg) { return ioctl(fd, request, arg); }
static void *sys_map(int fd, size_t len)
{
	void *p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

	return p == MAP_FAILED ? NULL : p;
}
static void sys_unmap(void *p, size_t len) { munmap(p, len); }
static int sys_read_int(const char *path)
{
	char buf[16];
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t r;

	if (fd < 0) return -1;
	r = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (r <= 0) return -1;
	buf[r] = '\0';
	return atoi(buf);
}

static const pklayer_sys sys_real = { sys_open, sys_close, sys_ioctl, sys_map, sys_unmap, sys_read_int };
const pklayer_sys *pklayer_sunxi_sys = &sys_real;

static struct {
	int disp;                    /* /dev/disp, -1 before open */
	pklayer_panel p;
	int fd[BUFS];                /* each buffer's dma-buf */
	uint32_t *map[BUFS];
	size_t size;                 /* each buffer's bytes, 0 before the first frame */
	int cur, prev;               /* the buffer switched to last, the one before; -1 none */
	bool broke;                  /* no buffers to be had: said once, no frame after */
} L = { -1, { 0, 0, false }, { -1, -1, -1 }, { NULL, NULL, NULL }, 0, -1, -1, false };

static void sx_hide(void)
{
	if (L.disp >= 0 && sunxi_layer_clear(L.disp, pklayer_sunxi_sys->ioctl) < 0)
		fprintf(stderr, "portkeys: the overlay's layer cannot be turned off (%s)\n", strerror(errno));
}

static bool sx_open(pklayer_panel *p)
{
	const pklayer_sys *os = pklayer_sunxi_sys;
	unsigned long a[4] = { 0, 0, 0, 0 };
	int w, h, rot;
	bool turned;

	if (L.disp >= 0) {
		*p = L.p;
		return true;
	}
	if ((L.disp = os->open("/dev/disp", O_RDWR | O_CLOEXEC)) < 0) {
		fprintf(stderr, "portkeys: no /dev/disp (%s); no overlay\n", strerror(errno));
		return false;
	}
	w = os->ioctl(L.disp, SUNXI_DISP_GET_SCN_WIDTH, a);
	h = os->ioctl(L.disp, SUNXI_DISP_GET_SCN_HEIGHT, a);
	/* No file: no turn, as with a kernel that turns nothing */
	rot = os->read_int(FB0_ROTATE);
	if (rot < 0) rot = 0;
	turned = rot == FB0_ROTATE_270;
	if (w <= 0 || h <= 0 || (rot != 0 && !turned) || (turned ? h <= w : h > w)) {
		fprintf(stderr, "portkeys: the %dx%d panel with fb0 turned %#x is no shape the overlay knows; "
		        "no overlay\n", w, h, (unsigned)rot);
		os->close(L.disp);
		L.disp = -1;
		return false;
	}
	L.p = (pklayer_panel){ w, h, turned };
	*p = L.p;
	/* A frame a portkeys killed with the layer up left there */
	sx_hide();
	fprintf(stderr, "portkeys: the overlay on the display engine's layer %d.%d, the %dx%d panel%s\n",
	        SUNXI_OVERLAY_CHANNEL, SUNXI_OVERLAY_LAYER, w, h, turned ? ", turned" : "");
	return true;
}

static void buffers_free(void)
{
	int k;

	for (k = 0; k < BUFS; k++) {
		if (L.map[k]) pklayer_sunxi_sys->unmap(L.map[k], L.size);
		if (L.fd[k] >= 0) pklayer_sunxi_sys->close(L.fd[k]);
		L.map[k] = NULL;
		L.fd[k] = -1;
	}
	L.size = 0;
	L.cur = L.prev = -1;
}

/* One allocation on `ion`, on the CMA heap: its dma-buf, -1 for none. The
 * handle is let go of at once, the dma-buf keeping the memory; one the
 * kernel would not let go of goes with the client, /dev/ion's file, which
 * buffers() closes right after. */
static int ion_buffer(int ion, size_t len)
{
	const pklayer_sys *os = pklayer_sunxi_sys;
	struct pk_ion_alloc al = { len, 0, PK_ION_HEAP_CMA, 0, 0 };
	struct pk_ion_fd sh;
	struct pk_ion_handle fr;
	int ok;

	if (os->ioctl(ion, PK_ION_IOC_ALLOC, &al) < 0) return -1;
	sh.handle = al.handle;
	sh.fd = -1;
	ok = os->ioctl(ion, PK_ION_IOC_SHARE, &sh) >= 0 && sh.fd >= 0;
	fr.handle = al.handle;
	os->ioctl(ion, PK_ION_IOC_FREE, &fr);
	return ok ? sh.fd : -1;
}

/* The three buffers, at the first frame */
static bool buffers(void)
{
	const pklayer_sys *os = pklayer_sunxi_sys;
	size_t len;
	int ion, k;

	if (L.size) return true;
	if (L.broke) return false;
	len = ((size_t)(L.p.pw + 15) / 16 * 16 * (size_t)L.p.ph * 4 + 4095) & ~(size_t)4095;
	if ((ion = os->open("/dev/ion", O_RDWR | O_CLOEXEC)) < 0) {
		fprintf(stderr, "portkeys: no /dev/ion (%s); no overlay\n", strerror(errno));
		L.broke = true;
		return false;
	}
	L.size = len;
	for (k = 0; k < BUFS; k++)
		if ((L.fd[k] = ion_buffer(ion, len)) < 0 || !(L.map[k] = os->map(L.fd[k], len))) break;
	os->close(ion);
	if (k < BUFS) {
		fprintf(stderr, "portkeys: no memory for the overlay's buffers (%s); no overlay\n", strerror(errno));
		buffers_free();
		L.broke = true;
		return false;
	}
	return true;
}

static bool sx_show(const uint32_t *px, int bw, int bh, int x, int y, int w, int h)
{
	sunxi_layer_config2 c;
	int k;

	if (L.disp < 0 || !buffers()) return false;
	if (bw <= 0 || bh <= 0 || (size_t)bw * (size_t)bh * 4 > L.size) {
		fprintf(stderr, "portkeys: a frame of %dx%d is more than the overlay's buffers hold\n", bw, bh);
		return false;
	}
	/* Neither the buffer on the panel nor the one before it */
	for (k = 0; k == L.cur || k == L.prev; k++) {}
	if (!sunxi_layer_show(&c, L.fd[k], bw, bh, x, y, w, h, L.p.pw, L.p.ph)) {
		/* None of it on the panel: nothing to show is the layer off */
		sx_hide();
		return true;
	}
	memcpy(L.map[k], px, (size_t)bw * (size_t)bh * 4);
	if (sunxi_layer_set(L.disp, pklayer_sunxi_sys->ioctl, &c) < 0) {
		fprintf(stderr, "portkeys: the overlay's layer refused a frame (%s)\n", strerror(errno));
		return false;
	}
	L.prev = L.cur;
	L.cur = k;
	return true;
}

static void sx_close(void)
{
	if (L.disp < 0) return;
	sx_hide();
	buffers_free();
	pklayer_sunxi_sys->close(L.disp);
	L.disp = -1;
	L.broke = false;
}

const pklayer_ops pklayer_sunxi = { sx_open, sx_show, sx_hide, sx_close };
