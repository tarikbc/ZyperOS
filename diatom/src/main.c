/* Diatom - a minimal libretro frontend.
 *
 * Standalone is the primary mode:  diatom --core X.so --rom game.nes
 * A host application driving a resident Diatom over a socket is an additional
 * mode, not the fundamental one. Designing for a program that stands alone is
 * a stricter test than designing for one embedder.
 *
 * The frame is copied inside the core's video callback and presented AFTER
 * retro_run returns. Cores emit video and audio from inside retro_run in an
 * order that varies, so presenting from the callback means committing to a
 * frame before knowing how much audio it produced.
 */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <zlib.h>

#include "pixrow.h"
#include "clipfile.h"
#include "clipfoot.h"
#include "rewsave.h"
#include "rewind.h"
#include "textadd.h"
#include "picname.h"
#include "picpng.h"
#include "tapelook.h"
#include "tapewords.h"
#include "autorate.h"
#include "framerate.h"
#include "cheats.h"
#include "cheevos.h"
#include "chord.h"
#include "crashline.h"
#include "diatom.h"
#include "emumeter.h"
#include "lastdisc.h"
#include "levels.h"
#include "now.h"
#include "pace.h"
#include "flipwatch.h"
#include "guest.h"
#include "rec.h"
#include "screens.h"
#include "sgb.h"
#include "border.h"
#include "loading.h"
#include "memline.h"
#include "mic.h"
#include "heap.h"
#include "warmup.h"
#include "netplay.h"
#include "../../src/zypernet/n64.h"
#include "homehold.h"
#include "thname.h"
#include "../port/recpill.h"     /* RECPILL_TV */
#define SHARESIGN_TV_HERE sharesign_tv_beside()
#ifdef DIATOM_SHARE_STATE_ENV
/* Another file in the desktop build only, so a test's share and another
 * program's never meet; a device build has the one that zystream writes */
static const char *share_state(void)
{
	const char *p = getenv("DIATOM_SHARE_STATE");

	return p && *p ? p : "/tmp/zyperos-share.state";
}
#define SHARESIGN_STREAM share_state()
#endif
#include "../port/sharesign.h"
#include "../../src/crashcode.h"   /* the code of a crash, kept for the launcher */

/* --- the frame the core last handed us ----------------------------------- */
static void       *g_frame_buf;
static size_t      g_frame_cap;
static int         g_frame_w, g_frame_h;
static size_t      g_frame_pitch;
static bool        g_frame_fresh;
static bool        g_frame_gpu;     /* the last frame handed over was the GPU's (hw.c) */
/* The frame's pixels once the port took them (diatom_port_present_swap):
 * read there, never written, until the next present of any pixels. NULL while
 * they are in g_frame_buf. Otherwise g_frame_buf is a spare that holds an old
 * frame: so whatever wants the picture asks frame_px, and whatever writes into
 * it, or keeps it over a stop of the presents or over other pixels put on the
 * panel (present_copy), calls frame_own first. */
static const void *g_frame_lent;
/* This core frame will not be put on the panel (frameskip): its pixels are
 * left where they are (diatom_on_video) */
static bool        g_frame_unseen;
/* A core that hands over no pixels (NULL, the last frame again) on the frame
 * after an unseen one meant the unseen one's: such a core's are copied from
 * then on, for the rest of the game */
static bool        g_unseen_skipped, g_unseen_copy;
/* For the summary: core frames whose pixels were not copied, being unseen,
 * and pictures the port took without a copy */
static long        g_unseen_frames, g_swapped_frames;

static const void *frame_px(void) { return g_frame_lent ? g_frame_lent : g_frame_buf; }

/* The frame's pixels in g_frame_buf, ours to write. Without the memory for them
 * there is no frame: false, and no size either, which every reader checks. */
static bool frame_own(void)
{
	size_t need = g_frame_pitch * (size_t)(g_frame_h > 0 ? g_frame_h : 0);

	if (!g_frame_lent) return g_frame_buf != NULL;
	if (need > g_frame_cap) {
		void *p = realloc(g_frame_buf, need);

		if (!p) {
			g_frame_lent = NULL;
			g_frame_w = g_frame_h = 0;
			return false;
		}
		g_frame_buf = p;
		g_frame_cap = need;
	}
	memcpy(g_frame_buf, g_frame_lent, need);
	g_frame_lent = NULL;
	return true;
}

/* The presents stopped, the frame ours again first: the port lets go of its
 * buffers there, and a loading picture may take one while the display is the
 * launcher's */
static void present_stop(diatom_park park)
{
	frame_own();
	diatom_port_present_stop(park);
}

/* The state plane, defined below but reachable from the menu loop that comes
 * first. */
/* The session, up here because menu_pause reads its persistence paths. The
 * lifecycle comment lives with run_session_inner below, which is what actually
 * runs one. */
typedef struct diatom_session {
	const char   *core, *rom, *shot, *state_load, *state_exit;
	const char   *preview;    /* BMP of the frame, written on pause and exit */
	const char   *card;       /* picture for the game's card: one frame, a minute
	                           * into play, if there is none there yet */
	const char   *firmware;   /* what the launcher says this content needs */
	const char   *cheevos;    /* an achievement set to watch */
	const char   *cheats;     /* the cheat codes that are on (cheats.h) */
	int           console;    /* which console's address space it is written against */
	long          limit;
	int           mode;
	diatom_filter filter;
	int           strength;   /* the old screens', percent (diatom_port_strength) */
	bool          list_only;
	/* 2: the frame is two screens, top over bottom (RUN screens=2, a DS
	 * game). Layouts and the stylus apply only then; see screens.h. */
	int           screens;
	/* RUN frameskip=late: at 1x too, a frame that starts late is run with
	 * its drawing left out, when the core can do that. See the frame loop. */
	bool          late_skip;
	/* RUN frameskip=steady: as late, but while frames run late exactly
	 * every second one is drawn (no launcher sends it now; see diatom.h) */
	bool          late_steady;
	int           framerate;  /* RUN framerate=: 30, or up to 60 (autorate.h) */
	bool          stylus;     /* --stylus: start with stylus mode on (tests) */
	/* RUN power=: the clock ceiling the system keeps its speed under, a
	 * DIATOM_POWER_ level. See diatom_port_power and power_trouble. */
	int           power;
	/* RUN controller=: the libretro controller type for port 0, 0 for the
	 * plain joypad. See set_controller_port_device below. */
	unsigned      controller;
	/* RUN stick=dpad: the d-pad is the left analog stick (stick.h) */
	bool          dpad_stick;
	/* RUN stick=toggle (1) or toggle-stick (2): R2 turns the d-pad into the
	 * left stick and back, from the d-pad (1) or the stick (2). 0: no R2 */
	int           stick_toggle;
	/* RUN stick=plain: the d-pad is the left stick always, and the joypad's
	 * d-pad too. No SELECT rule (SELECT is the system's own) and no R2 turn */
	bool          stick_plain;
	/* RUN stick=dpad-pad or plain-pad: dpad or plain, starting on the
	 * d-pad's side, for a button the map gives the stick to turn */
	bool          stick_pad;
	/* RUN lstick=dpad: the left stick is the d-pad too (stick.h) */
	bool          lstick_dpad;
	/* RUN usbpad=2: a pad plugged in is player 2 (diatom_input_set_usb2) */
	bool          usb2;
	/* RUN pace=smooth: the display's rate where it is close to the core's
	 * (src/pace.h, DISPLAY LOCK), the launcher's Timing: Smooth. Without
	 * it, the core's own rate (Exact) */
	bool          pace_smooth;
	/* RUN hotkeys=: SELECT's keys (chord.h), "" for the shoulders' four */
	const char   *hotkeys;
	/* RUN ffspeed=: the speed Fast Forward turns on, "" for 2x */
	const char   *ffspeed;
	/* RUN rewind=: seconds kept to rewind into, 0 for none */
	int           rewind;
	/* RUN slow=, vhs=, alone=: slow motion's speed, 0 for none; the look
	 * and the sound of a video tape; L2 and R2 without SELECT */
	double        slow;
	bool          vhs;
	bool          rewsave;       /* RUN rewsave=, lasttime= (diatom.h) */
	int           lasttime;
	uint32_t      alone;
	bool          ffmute;
	/* RUN shots=: a screenshot's folder and name, "" for none */
	const char   *shots;
	/* RUN rec=, recgpu=: a screen recording's encoder, "off", or "" for no
	 * hold of the screenshot's chord; and whether a GPU core's is made */
	const char   *rec;
	const char   *tapewords;
	/* RUN clipof=; and clip=, clipenc=, clipfoot=, clipnav=, a clip to show (diatom.h);
	 * clipfoot= with a game too, for its rewind */
	const char   *clipof, *clip, *clipenc, *clipfoot;
	int           clipnav, clipvhs;
	bool          rec_gpu;
	/* RUN recwhole=: the launcher records the whole screen, and does (2) */
	int           rec_whole;
	/* ...recms=, how long it has run */
	unsigned      rec_whole_ms;
	/* RUN menukeys=: MENU's chords (chord.h, mchord), "" for none */
	const char   *menukeys;
	/* RUN menuquick=: SELECT under MENU is one too */
	bool          menu_quick;
	/* RUN menumark=: MENU's key on the settings pill over SELECT's hold */
	const char   *menumark;
	/* RUN menu=: the player's MENU Button where it is not the handheld's
	 * own key: "r3", "l3", "select"; "" for the key's own */
	const char   *menu;
	/* RUN saves=: the folder of this game's battery save where it is not
	 * --save's (the launcher's Sync keeps a system's saves in a folder of
	 * their own); NULL for --save's */
	const char   *saves;
	/* RUN paused=1: the game starts paused on its first frame (start_paused) */
	bool          paused;
	bool          temporary;
	const char   *battery;    /* RUN battery=: the player's own save in a temporary game */
	const char   *radio;      /* local DS radio broker */
	const char   *match;      /* a match's broker (netplay.h), and its system */
	const char   *system;
	unsigned      seat;
	bool          no_vulkan;    /* RUN novulkan=1, --no-vulkan: OpenGL ES (diatom_vk_allow) */
	bool          first_disc;   /* RUN firstdisc=1: started over by the player (lastdisc.h) */
	/* RUN path= and rect=: applied after the ROM loads so diatom_sgb_active reflects this game */
	const char   *border_path;
	const char   *border_rect;
} diatom_session;

static bool game_msg(const diatom_msg *m);
static bool clip_msg(const diatom_msg *m);
static void hotkeys_set(const char *spec, bool say);
static void menu_button_live(const char *word, const char *mark);
static void bg_report(bool wait, bool apply);
static void levels_forget(void);
static void apply_display(int mode, diatom_filter filter);
static void load_refused(void);

/* g_pair: another handheld plays this game too, by radio or in a match
 * (netplay.h). Nothing one alone does may change the game then. */
static bool g_temporary, g_radio, g_match, g_pair, g_link_lost;
/* Set for an ordinary resident game until its first local multiplayer
 * request. A reset, state load or rewind never re-arms the notice. */
static bool (*g_multiplayer_event)(void);

/* mGBA consumes a pulse on read. DSperate can hold its indication
 * across a reset. Sample a new baseline on load, reset and rewind. */
static void multiplayer_poll(bool live)
{
	static bool was_active;

	if (!g_multiplayer_event) return;
	bool active = g_multiplayer_event();
	if (live && active && !was_active) {
		g_multiplayer_event = NULL;
		diatom_proto_send("MULTIPLAYER");
	}
	was_active = active;
}

static diatom_core     *g_core;   /* resident, never unloaded */
static bool             g_paused; /* the in-game menu is open (menu_pause) */
/* RUNNING was said, and not yet SHOWN: the display is this program's, and
 * what the launcher showed last may still be on it */
static bool             g_shown_owed;
static diatom_policy    g_policy;

/* An overlay image, from the launcher, to be composited over the game.
 *
 * Diatom has no font and is not getting one: drawing text means a face, a
 * layout, and opinions about wording, all of which belong to whoever is
 * saying something. So the launcher renders the line and this carries the
 * pixels. The port composites (diatom_port.h), for the reason the level bar
 * is drawn there too - the OSD is screen space, after scaling.
 *
 * The file is eight bytes of header and then BGRA rows:
 *
 *     "DTOV"  uint16 width LE  uint16 height LE  w*h*4 bytes
 *
 * Deliberately not BMP, which is the obvious choice and the wrong one here:
 * getting an alpha channel through BMP means BI_BITFIELDS, SDL will not write
 * it, and a notice with no alpha is a hard rectangle stamped over the game.
 * This is a private channel between two programs in one repository pair,
 * written and read within milliseconds, so it is worth being exactly what is
 * needed and saying so.
 *
 * The buffer is held HERE because the port borrows rather than copies - one
 * buffer instead of one per port. */
#define OVERLAY_MAX_W 1024
#define OVERLAY_MAX_H 256

static uint8_t *g_overlay;

/* Its pixels, malloc'd, or NULL for a file that is none */
static uint8_t *overlay_read(const char *path, int *pw, int *ph)
{
	unsigned char hdr[8];
	uint8_t *px;
	FILE *f;
	size_t need;
	int w, h;

	f = fopen(path, "rb");
	if (!f) return NULL;
	if (fread(hdr, 1, sizeof hdr, f) != sizeof hdr || memcmp(hdr, "DTOV", 4) != 0) {
		fclose(f);
		return NULL;
	}
	w = hdr[4] | (hdr[5] << 8);
	h = hdr[6] | (hdr[7] << 8);
	if (w <= 0 || h <= 0 || w > OVERLAY_MAX_W || h > OVERLAY_MAX_H) {
		fclose(f);
		return NULL;
	}
	need = (size_t)w * (size_t)h * 4;
	px = malloc(need);
	if (px && fread(px, 1, need, f) != need) {
		free(px);
		px = NULL;
	}
	fclose(f);
	*pw = w;
	*ph = h;
	return px;
}

static bool show_overlay(const char *path, unsigned ms)
{
	uint8_t *px;
	int w, h;

	if (!path || !*path || ms == 0) {
		diatom_port_overlay(NULL, 0, 0, 0);
		clipfoot_covered(0);
		return true;
	}
	if (!(px = overlay_read(path, &w, &h))) return false;
	/* Replacing frees the previous one, so at most one is ever held. The port
	 * is cleared first: it is holding the pointer about to be freed. */
	diatom_port_overlay(NULL, 0, 0, 0);
	free(g_overlay);
	g_overlay = px;
	diatom_port_overlay(g_overlay, w, h, ms);
	clipfoot_covered(diatom_port_now_us() / 1000 + ms);
	return true;
}

/* The preview is the CORE'S frame, not the screen. Three reasons, none of
 * them taste: it is 8-30x smaller (a 256x224 frame against a 1024x768 panel),
 * it never contains the OSD bar or a menu, and it needs nothing from the port
 * - the host already holds the last frame for dupe handling. minarch's
 * previews are small for the same reason a launcher cares: it decodes one per
 * visible card, on a shelf of dozens. BMP because that is what ZyperOS already
 * reads, top-down rows because that is what BMP wants for a positive height...
 * negative height, rather - top-down needs biHeight < 0, and getting that
 * wrong renders every card upside down. */
static uint8_t *bmp_encode(const void *pixels, int w, int h, size_t pitch, size_t *len)
{
	uint8_t *out, *o;
	int y;
	size_t row = (size_t)w * 3, pad = (4 - (row & 3)) & 3;
	unsigned int size = 54 + (unsigned int)((row + pad) * (size_t)h);

	*len = 0;
	if (!pixels || w <= 0 || h <= 0 || !(out = calloc(1, size))) return NULL;

	out[0] = 'B'; out[1] = 'M';
	out[2]  = (unsigned char)size;       out[3]  = (unsigned char)(size >> 8);
	out[4]  = (unsigned char)(size >> 16); out[5] = (unsigned char)(size >> 24);
	out[10] = 54;
	out[14] = 40;
	out[18] = (unsigned char)w; out[19] = (unsigned char)(w >> 8);
	out[22] = (unsigned char)h; out[23] = (unsigned char)(h >> 8);
	out[26] = 1;                          /* planes */
	out[28] = 24;                         /* bpp */
	o = out + 54;

	/* Bottom-up, as positive-height BMP requires. The pad bytes are the
	 * calloc's zeros. */
	for (y = h - 1; y >= 0; y--) {
		const unsigned char *src = (const unsigned char *)pixels
		                         + (size_t)y * pitch;

		if (g_policy.pixfmt == DIATOM_PIX_RGB565) pixrow_bgr_565(o, (const uint16_t *)src, w);
		else                                      pixrow_bgr_8888(o, (const uint32_t *)src, w);
		o += row + pad;
	}
	*len = size;
	return out;
}

/* Two screens laid out (screens.h): defined below, with the display mode. */
static bool         g_dual;
/* An unplugged radio should end a match even when the game is paused.
 * An active game checks the adapter once per frame. A paused one checks
 * at the same interval as the launcher's game loop. */
#define PAIR_LOOK_MS 100
static bool pair_lost(void)
{
	if (g_link_lost) return true;
	if (g_radio) g_link_lost = !g_core->zn_radio_alive();
	if (g_match) g_link_lost = !diatom_match_alive();
	return g_link_lost;
}

/* A match: whether its frames go to the player already, so that a pause is
 * one to say to the other handheld, and whether the pause now is that one's,
 * a linked game's (link_waits) too: the launcher shows why, and this game goes
 * on as that one does. */
static bool g_match_on, g_match_held;

/* The Link Cable's wait: this game's transfer is out and the other one has
 * not answered it (DIATOM_ENV_LINK_WAIT), as one whose player is at the title
 * does not. The frame ended there with no picture, and the turns go on with
 * their keys and the launcher's lines and no frame until the link's socket has
 * something: never a wait inside retro_run. The socket, or -1 once the core is
 * to look again; since when no frame has come, 0 for one that came; and how
 * long before the launcher says why, which is its own time for a picture of a
 * game that takes a moment (RUN's loadhold=; 0 for never). */
static int      g_link_wait_fd = -1;
static uint64_t g_link_wait_us, g_link_wait_page_us;

static bool link_waits(int ms)
{
	struct pollfd p = { g_link_wait_fd, POLLIN, 0 };
	int n;

	if (g_link_wait_fd < 0) return false;
	n = poll(&p, 1, ms);
	if (n == 0 || (n < 0 && errno == EINTR)) return true;
	g_link_wait_fd = -1;
	return false;
}

/* The game is at another place, or its link another one: the core looks */
static void link_look(void) { g_link_wait_fd = -1; }

/* After each call of the core: whole frames again, or one that ended there */
static void link_wait_note(void)
{
	if (g_link_wait_fd < 0) g_link_wait_us = 0;
	else if (!g_link_wait_us) g_link_wait_us = diatom_port_now_us();
}

static bool link_wait_long(void)
{
	return g_link_wait_page_us && g_link_wait_us && diatom_proto_active() &&
	       diatom_port_now_us() - g_link_wait_us >= g_link_wait_page_us;
}

/* Whether the other one is paused. A match is told. A DS's radio stands still
 * for that one's frames, and a second of it is longer than any answer of a
 * game that can be played: paused, or its network is gone. */
#define RADIO_AWAY_US 1000000
/* A turn with no frame in it lasts a picture's time at most, as a match's */
#define LINK_LOOK_MS 16
static bool other_away(void)
{
	if (g_link_wait_fd >= 0) return link_waits(0);
	return g_radio ? g_core->zn_radio_held() >= RADIO_AWAY_US : diatom_match_away();
}

/* The pause preview's path while a game with two screens is paused, so a
 * layout changed from the launcher's menu can be shown there at once: the
 * preview of a layout is that layout's picture (write_preview), and the
 * menu draws it as its backdrop. NULL while running, when nothing is drawn
 * from it until the next pause writes it anyway. */
static const char  *g_paused_preview;
static diatom_plane g_planes[DIATOM_PLANES_MAX];
static int          g_nplanes;

/* What is on the panel, at the game's own scale. For a DS layout that is not
 * the frame: a single screen is half of it, and focus puts the second screen
 * beside the first at a quarter of the size. The launcher draws the paused
 * frame into DISPLAY's rect, which for a layout is the planes' bounds, so the
 * preview is that rect's picture, composed (scr_compose) - the in-game menu
 * then sits over what the player was looking at, not over a tall strip
 * squeezed into the wrong box. Once per pause and once at exit. */
/* A GPU frame (hw.c) is no pixels until asked: read back into g_frame_buf as
 * XRGB8888, top row first, for a preview. Once per pause and once at exit,
 * like the preview itself, so the cost of the read never reaches a frame. */
static bool gpu_snapshot(void)
{
	size_t need = (size_t)g_frame_w * (size_t)g_frame_h * 4;
	int w = 0, h = 0;

	if (need == 0) return false;
	g_frame_lent = NULL;
	if (need > g_frame_cap) {
		void *p = realloc(g_frame_buf, need);
		if (!p) return false;
		g_frame_buf = p;
		g_frame_cap = need;
	}
	if (!diatom_port_gpu_read(g_frame_buf, &w, &h, g_frame_cap)) return false;
	g_frame_w = w;
	g_frame_h = h;
	g_frame_pitch = (size_t)w * 4;
	g_policy.pixfmt = DIATOM_PIX_XRGB8888;
	return true;
}

/* The frame as a preview's BMP, in memory: what write_preview writes, and a
 * quick save's picture whose name is a .bmp. malloc'd, or NULL when there is
 * no picture. */
static uint8_t *preview_encode(size_t *len)
{
	*len = 0;
	/* No picture rather than the last game's pixels, which g_frame_buf still
	 * holds while a GPU game draws none of its own */
	if (diatom_hw_active() && !gpu_snapshot()) return NULL;
	if (g_dual && g_nplanes > 0 && frame_px()) {
		int bpp = g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4, w = 0, h = 0;
		void *pic = scr_compose(frame_px(), g_frame_pitch, bpp, g_planes, g_nplanes, &w, &h);
		uint8_t *b = pic ? bmp_encode(pic, w, h, (size_t)w * (size_t)bpp, len) : NULL;

		free(pic);
		if (b) return b;
	}
	return bmp_encode(frame_px(), g_frame_w, g_frame_h, g_frame_pitch, len);
}

/* The same picture's pixels, copied between frames for a thread that makes a
 * PNG of them: packing them is the slow half, and never the frame loop's.
 * False when there is no picture; `p->px` is the caller's to free. */
static bool frame_copy(diatom_pic *p)
{
	const void *src;
	void *pic = NULL;
	size_t pitch, row;
	int y;

	memset(p, 0, sizeof *p);
	if (diatom_hw_active() && !gpu_snapshot()) return false;
	src = frame_px();
	pitch = g_frame_pitch;
	p->w = g_frame_w;
	p->h = g_frame_h;
	p->bpp = g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4;
	if (!src || p->w <= 0 || p->h <= 0) return false;
	/* Two screens laid out: the picture the player sees */
	if (g_dual && g_nplanes > 0 &&
	    (pic = scr_compose(src, g_frame_pitch, p->bpp, g_planes, g_nplanes, &p->w, &p->h))) {
		src = pic;
		pitch = (size_t)p->w * (size_t)p->bpp;
	}
	row = (size_t)p->w * (size_t)p->bpp;
	if ((p->px = malloc(row * (size_t)p->h)))
		for (y = 0; y < p->h; y++) memcpy(p->px + (size_t)y * row, (const uint8_t *)src + (size_t)y * pitch, row);
	free(pic);
	return p->px != NULL;
}

static bool is_png(const char *path)
{
	const size_t n = strlen(path);

	return n > 4 && !strcmp(path + n - 4, ".png");
}

/* The frame for a picture at `path`, made there by diatom_pic_write: a PNG's
 * pixels, or a .bmp already encoded, which costs no more than the copy */
static bool pic_take(const char *path, diatom_pic *p)
{
	if (is_png(path)) return frame_copy(p);
	memset(p, 0, sizeof *p);
	return (p->px = preview_encode(&p->n)) != NULL;
}

/* ---- the card's frame ----
 *
 * The launcher's card for a game with no box art shows a frame of its play
 * once there is one (src/cardart.h there). The frame at quit (the preview)
 * changes every session and is often a death or a black fade; this one is
 * taken once, CARD_FRAME_US of unpaused play into the game (the in-game
 * menu stops that clock), when the game is well under way, and is never
 * written again: the card keeps its look. Copied here, between frames, as a
 * quick save's picture is; packed and written on a thread of its own, so the
 * frame loop never waits on either. A GPU core's frame is on the GPU, and reading it
 * back mid-game would cost a frame, so a GPU game's is taken at the next
 * pause or at the quit instead, where its frame is read back anyway. */
#define CARD_FRAME_US (60ull * 1000000ull)

/* DIATOM_CARD_FRAME_MS: a check's shorter minute (test/cardframe.py) */
static uint64_t card_frame_after(void)
{
	const char *e = getenv("DIATOM_CARD_FRAME_MS");

	return e && *e ? (uint64_t)strtoull(e, NULL, 10) * 1000ull : CARD_FRAME_US;
}

typedef struct { char path[1024]; diatom_pic pic; } card_job;

static void *card_write(void *arg)
{
	card_job *j = arg;
	const size_t n = diatom_pic_write(j->path, &j->pic);

	if (n) printf("diatom: card frame %s (%zu bytes)\n", j->path, n);
	free(j);
	return NULL;
}

/* `now`: on this thread (at the quit: a Diatom started for one game exits
 * right after, and a thread of its own would go with it) */
static void card_frame(const char *path, bool now)
{
	card_job *j;
	pthread_t th;

	if (!path || access(path, F_OK) == 0) return;   /* never over one already there */
	if (!(j = calloc(1, sizeof *j))) return;
	snprintf(j->path, sizeof j->path, "%s", path);
	if (!pic_take(path, &j->pic)) { free(j); return; }
	if (now || pthread_create(&th, NULL, card_write, j) != 0) {
		/* no thread: on this one, once */
		card_write(j);
		return;
	}
	pthread_detach(th);
}

static bool write_preview(const char *path)
{
	size_t   n;
	uint8_t *b = preview_encode(&n);
	FILE    *f;
	bool     ok;

	if (!b) return false;
	f = fopen(path, "wb");
	ok = f && fwrite(b, 1, n, f) == n;
	if (f) fclose(f);
	free(b);
	return ok;
}

/* ---- the screenshot (CHORD_SHOT, DESIGN.md 11.61) ----
 *
 * The game's own frame, as a save's picture is, at its own size: the
 * frame Diatom already keeps (a GPU core's read back once, gpu_snapshot),
 * copied here between frames and written as a PNG on a thread of its own,
 * so the frame loop never waits on the card or on the encoding. Where it
 * goes is the launcher's (RUN shots=): the time and ".png" are added. As
 * it is taken, a short buzz and HOTKEY key=shot, the launcher's shutter
 * (DESIGN.md 9); SHOT path= once the file is there, said by the loop, which
 * looks once a turn; one at a time, a press while one is being written is
 * said and dropped, unfelt and unheard. */
static char g_shots[1024];

typedef struct {
	char     path[1100];
	uint8_t *px;            /* w x h, `bpp` bytes a pixel, top row first */
	int      w, h, bpp;     /* 2: RGB565, 4: XRGB8888 */
} shot_job;

/* 0 idle, 1 being written, 2 written, 3 failed: the thread's answer, read
 * by the loop (shot_poll) */
static volatile int g_shot_state;
static bool         g_clip_game;    /* this game is a clip's: nothing of it is kept */
static bool         g_clip_video;   /* a clip is made a video of: the sound is the recorder's alone */
static char         g_shot_done[1100];

/* Every folder of `path` but its last part, made as needed */
static void make_dirs(const char *path)
{
	char d[1100];
	size_t i;

	snprintf(d, sizeof d, "%s", path);
	for (i = 1; d[i]; i++) {
		if (d[i] != '/') continue;
		d[i] = '\0';
		mkdir(d, 0755);
		d[i] = '/';
	}
}

static void *shot_write(void *arg)
{
	shot_job *j = arg;
	size_t n = 0;
	uint8_t *png = pic_png(j->px, j->w, j->h, (size_t)j->w * (size_t)j->bpp, j->bpp, &n);
	bool ok;

	make_dirs(j->path);
	ok = png && diatom_write_atomic(j->path, png, n);
	free(png);
	snprintf(g_shot_done, sizeof g_shot_done, "%s", j->path);
	__sync_synchronize();
	g_shot_state = ok ? 2 : 3;
	free(j->px);
	free(j);
	return NULL;
}

/* The game's name and folder, the time and `ends` */
static void shot_name(char *path, size_t n, const char *ends)
{
	char when[32];
	time_t t = time(NULL);
	struct tm tm;

	localtime_r(&t, &tm);
	strftime(when, sizeof when, "%Y-%m-%d %H.%M.%S", &tm);
	snprintf(path, n, "%s %s%s", g_shots, when, ends);
}

/* The picture at `src`, copied into `j`; two screens laid out as the player
 * sees them, as the preview is */
static bool shot_pixels(shot_job *j, const void *src, int w, int h, size_t pitch, int bpp)
{
	void *pic = NULL;
	int y;

	if (g_dual && g_nplanes > 0 && (pic = scr_compose(src, pitch, bpp, g_planes, g_nplanes, &w, &h))) {
		src = pic;
		pitch = (size_t)w * (size_t)bpp;
	}
	if (!(j->px = malloc((size_t)w * (size_t)h * (size_t)bpp))) {
		free(pic);
		return false;
	}
	for (y = 0; y < h; y++)
		memcpy(j->px + (size_t)y * (size_t)w * (size_t)bpp, (const uint8_t *)src + (size_t)y * pitch,
		       (size_t)w * (size_t)bpp);
	free(pic);
	j->w = w;
	j->h = h;
	j->bpp = bpp;
	return true;
}

/* This frame, copied, for shot_give; NULL with one still being written, with
 * nowhere to put it or with no frame */
static shot_job *shot_copy(void)
{
	shot_job *j;
	diatom_pic p;

	if (!g_shots[0] || g_shot_state == 1) {
		printf("diatom: screenshot: %s\n", g_shots[0] ? "one is being written" : "no folder (RUN shots=)");
		fflush(stdout);
		return NULL;
	}
	/* A GPU game's frame is on the GPU: read back once, here, between
	 * frames, as a pause's preview is */
	if (!frame_copy(&p)) return NULL;
	if (!(j = calloc(1, sizeof *j))) {
		free(p.px);
		return NULL;
	}
	j->px = p.px;
	j->w = p.w;
	j->h = p.h;
	j->bpp = p.bpp;
	shot_name(j->path, sizeof j->path, ".png");
	return j;
}

/* A copy to the card. Another written meanwhile (SELECT's screenshot under a
 * press of MENU's not let go yet), and this one is dropped, as a press is. */
static void shot_give(shot_job *j)
{
	pthread_t th;

	if (!j) return;
	if (g_shot_state == 1) {
		free(j->px);
		free(j);
		return;
	}
	g_shot_state = 1;
	/* Felt and heard as it is taken, never after the file (DESIGN.md
	 * 11.61): the buzz here, at the game's rumble level, and the shutter
	 * the launcher's, told now and played on the mix beside the game's
	 * sound. Neither touches the frame copied above, nor the game's sound. */
	diatom_levels_buzz();
	if (diatom_proto_connected()) diatom_proto_send("HOTKEY\tkey=shot");
	if (pthread_create(&th, NULL, shot_write, j) != 0) {
		shot_write(j);
		return;
	}
	pthread_detach(th);
}

/* SELECT and the screenshot's button: this frame, to the card */
static void shot_take(void)
{
	shot_give(shot_copy());
}

/* MENU's chord where a hold of it is a recording (chord.h, mchord_hold): the
 * frame of the press, kept until it is known what the press was */
static shot_job *g_shot_kept;

static void shot_keep(void)
{
	if (g_shot_kept) return;
	g_shot_kept = shot_copy();
}

/* What was kept: to the card, or dropped */
static void shot_kept(bool take)
{
	shot_job *j = g_shot_kept;

	g_shot_kept = NULL;
	if (take) {
		shot_give(j);
	} else if (j) {
		free(j->px);
		free(j);
	}
}

/* Once a turn: a screenshot written is said, SHOT path=, for the
 * launcher's pop-up with the picture in it */
static void shot_poll(void)
{
	int st = g_shot_state;

	if (st < 2) return;
	__sync_synchronize();
	printf("diatom: screenshot %s %s\n", st == 2 ? "written" : "failed", g_shot_done);
	fflush(stdout);
	if (diatom_proto_connected()) {
		if (st == 2) diatom_proto_send("SHOT\tpath=%s", g_shot_done);
		else diatom_proto_send("ERROR\tcode=shot_failed\tmsg=%s", g_shot_done);
	}
	g_shot_state = 0;
}

static diatom_port_caps g_caps;


static diatom_rect      g_dst;   /* locked at load */

/* Set from a signal handler and read by the frame loop. The handler does NO
 * file I/O: it flips this, the loop notices after retro_run returns and does
 * the flush itself. Measured on the Brick, SIGTERM arrives about 810 ms before
 * the process dies on power-off, and one frame of retro_run is ~10 ms of that
 * budget - a 1% price for not calling malloc or open from a handler. */
static volatile sig_atomic_t g_terminate;
static bool g_quit_requested;   /* launcher said QUIT */

/* The Border around the game (src/border.h): a picture the launcher made,
 * handed to the port once, or the game's own picture blurred, made again
 * every BORDER_BLUR_EVERY frames presented (border_tick). Dropped at each
 * RUN: a game the launcher says nothing for is black around, as before. */
static bool     g_border_blur;
static unsigned g_border_frames;
/* The blurs made this game, and what each cost on the frame loop's thread
 * (the blur and the port's taking it), for the summary at its end: a log
 * says whether a game ran with the Blur, and what it cost a frame */
static long     g_border_made;
static uint64_t g_border_us;
/* A picture that says where the game goes (SETBORDER rect=, a handheld's
 * frame, whose window is the game at one LCD dot a game pixel): the game's
 * rect while it is on, whatever the display mode says (apply_display) */
static diatom_rect g_border_rect;
static bool        g_border_rect_on;

static void border_off(void)
{
	g_border_blur = false;
	g_border_rect_on = false;
	diatom_port_border(NULL, 0, 0);
}

/* The game's picture, blurred, from the frame kept for previews: nothing for
 * a frame the GPU drew (no pixels here without a read back, which a border
 * is not worth) */
static void border_make_blur(void)
{
	static uint8_t px[BORDER_BLUR_W * BORDER_BLUR_H * 4];
	uint64_t t0;

	if (!frame_px() || g_frame_w <= 0 || diatom_hw_active()) return;
	t0 = diatom_port_now_us();
	if (border_blur(frame_px(), g_frame_w, g_frame_h, g_frame_pitch, g_policy.pixfmt == DIATOM_PIX_RGB565,
	                g_caps.surface_w, g_caps.surface_h, px)) {
		diatom_port_border(px, BORDER_BLUR_W, BORDER_BLUR_H);
		g_border_made++;
		g_border_us += diatom_port_now_us() - t0;
	}
}

static bool border_set(const diatom_msg *m)
{
	/* A Super Game Boy game draws its own border in its picture: none
	 * around it (DESIGN.md 11.59), whatever was asked, and the answer ok */
	if (diatom_sgb_active()) {
		border_off();
		return true;
	}
	if (m->path[0]) {
		int w = 0, h = 0, rw = 0, rh = 0, rx = 0, ry = 0;
		bool rect = m->brect[0] != '\0';
		uint8_t *px;

		/* The window must be on the surface and the size of something */
		if (rect && (sscanf(m->brect, "%dx%d+%d+%d", &rw, &rh, &rx, &ry) != 4 || rw <= 0 || rh <= 0 ||
		             rx < 0 || ry < 0 || rx + rw > g_caps.surface_w || ry + rh > g_caps.surface_h))
			return false;
		px = border_read(m->path, &w, &h);
		if (!px) return false;
		g_border_blur = false;
		diatom_port_border(px, w, h);   /* copied: see diatom_port.h */
		free(px);
		g_border_rect_on = rect;
		if (rect) g_border_rect = (diatom_rect){ rx, ry, rw, rh };
		return true;
	}
	if (!strcmp(m->blur, "1")) {
		g_border_blur = true;
		g_border_frames = 0;
		border_make_blur();
		return true;
	}
	border_off();
	return true;
}


/* Whether the game's picture leaves any of the surface uncovered */
static bool border_room_now(void)
{
	return g_dst.x > 0 || g_dst.y > 0 || g_dst.x + g_dst.w < g_caps.surface_w ||
	       g_dst.y + g_dst.h < g_caps.surface_h;
}

/* After each frame presented: the blur made again, a few times a second,
 * and not at all while the picture covers the whole surface */
static void border_tick(void)
{
	if (g_border_blur && ++g_border_frames % BORDER_BLUR_EVERY == 0 && border_room_now())
		border_make_blur();
}

/* The pipe that lets a blocked poll notice the flag above. See
 * diatom_proto_wake_fd - the flag alone is not enough, because the signal may
 * be delivered to any of SDL's threads while the main one sits in poll(-1). */
static int g_wake_pipe[2] = { -1, -1 };

static void on_terminate(int sig)
{
	(void)sig;
	g_terminate = 1;
	/* write() is on the async-signal-safe list; one byte down a non-blocking
	 * pipe, and a full pipe means a wake is already pending, so the failure
	 * case is the case that needed nothing. The result is read to keep the
	 * compiler quiet about a return value there is genuinely nothing to do
	 * about. */
	if (g_wake_pipe[1] >= 0) {
		ssize_t rc = write(g_wake_pipe[1], "", 1);
		(void)rc;
	}
}

/* Called once, before anything can be signaled: before the port's init,
 * whose SDL_Init would otherwise install SDL's handler first (main).
 *
 * The per-session sigaction further down is about saving a game's state on
 * power-off. This is about the process being able to exit at all, which an
 * idle one could not: that sigaction is the ONLY install there was, and it
 * runs as part of starting a game, so a Diatom that had not run one had no
 * handler of its own at all.
 *
 * Measured on the device 2026-08-30, on a Diatom sitting at the shelf:
 * SigCgt had SIGTERM but not SIGHUP, and this function installs all three -
 * so what was catching SIGTERM was SDL's own handler, which sets an SDL quit
 * flag that the idle loop below never looks at. SIGTERM was delivered,
 * caught, and swallowed; the main thread stayed in poll_schedule_timeout
 * through six seconds of waiting and every attempt after that. The pre-fix
 * binary reproduces it on a desktop, which is where the two halves of this -
 * an install that happens early enough, and a poll that can be woken - were
 * checked against each other. */
static void terminate_init(void)
{
	struct sigaction sa;

	if (pipe(g_wake_pipe) == 0) {
		fcntl(g_wake_pipe[0], F_SETFL, O_NONBLOCK);
		fcntl(g_wake_pipe[1], F_SETFL, O_NONBLOCK);
		fcntl(g_wake_pipe[0], F_SETFD, FD_CLOEXEC);
		fcntl(g_wake_pipe[1], F_SETFD, FD_CLOEXEC);
		diatom_proto_wake_fd(g_wake_pipe[0]);
	}

	memset(&sa, 0, sizeof sa);
	sa.sa_handler = on_terminate;
	/* No SA_RESTART, deliberately: a poll that resumes where it left off is
	 * a poll that never returns to the loop that would read the flag. */
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT,  &sa, NULL);
	sigaction(SIGHUP,  &sa, NULL);
}

/* --- crash reporting - `EXIT reason=crash` -------------------------------- */

/* A core is dlopen'd into this address space, so a core that dies kills
 * Diatom. That rules out the trick on_terminate uses: there is no "after
 * retro_run returns" to defer the work to, because the process is going away
 * inside the handler.
 *
 * Which side of RUNNING the crash lands on decides the message, and that comes
 * straight from proto.c's rule rather than from taste. A core that dies while
 * loading means the game never started, so the launcher is still drawing and
 * must be told ERROR. A core that dies mid-game means it ran and stopped, so
 * the launcher is NOT drawing and must be told EXIT to take the display back.
 * Sending the wrong one leaves a handheld showing a dead frame.
 *
 * What this deliberately does not do is try to survive. Continuing after a
 * fault in a dlopen'd core - longjmp back to the protocol loop, accept the next
 * RUN - is tempting precisely because residency makes the process valuable, and
 * it is wrong: the address space is already suspect, the core's own state is
 * arbitrary, and the next game would inherit both. */
enum { PHASE_IDLE, PHASE_LOADING, PHASE_RUNNING };
static volatile sig_atomic_t g_phase;

/* Where it died, for whoever reads the log: the faulting address, the
 * instruction, and the executable mappings to place it in a library. All of
 * it with write(), open() and read(), which are async-signal-safe; formatting
 * is by hand for the same reason. A crash that came with nothing but its
 * signal's name (flycast2021 leaving a game, SIGBUS, 2026-11-04) is what this
 * is for. */
static void crash_hex(const char *label, uintptr_t v)
{
	char buf[64];
	size_t n = 0, i;
	int shift;

	for (i = 0; label[i] && n < 40; i++) buf[n++] = label[i];
	buf[n++] = '0';
	buf[n++] = 'x';
	for (shift = (int)sizeof v * 8 - 4; shift >= 0; shift -= 4)
		buf[n++] = "0123456789abcdef"[(v >> shift) & 15];
	buf[n++] = '\n';
	if (write(2, buf, n) < 0) { /* nothing to do about it here */ }
}

/* Where the code it stopped in is kept, for the launcher to hold beside the
 * card's (../../src/crashcode.h) */
static char g_crash_code[256] = CRASHCODE_DIATOM;

static void crash_where(siginfo_t *si, void *uc)
{
	char chunk[4096], line[512];
	size_t len = 0;
	ssize_t got;
	int fd, i;

	crash_hex("diatom: crash at ", (uintptr_t)si->si_addr);
	/* glibc's signal.h gives ucontext_t, and its aarch64 registers; Darwin's
	 * are elsewhere, behind a pointer, and the desktop port builds there */
#if defined(__linux__) && defined(__aarch64__)
	crash_hex("diatom: pc ", (uintptr_t)((ucontext_t *)uc)->uc_mcontext.pc);
	crash_hex("diatom: lr ", (uintptr_t)((ucontext_t *)uc)->uc_mcontext.regs[30]);
#elif defined(__linux__) && defined(__x86_64__)
	/* The desktop port, where the checks run: 16 is REG_RIP, a name glibc
	 * keeps for _GNU_SOURCE */
	crash_hex("diatom: pc ", (uintptr_t)((ucontext_t *)uc)->uc_mcontext.gregs[16]);
#else
	(void)uc;
#endif
	if ((fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC)) < 0) return;
	while ((got = read(fd, chunk, sizeof chunk)) > 0)
		for (i = 0; i < got; i++) {
			if (len < sizeof line - 1) line[len++] = chunk[i];
			else line[sizeof line - 2] = '\n';   /* cut short, still a line */
			if (chunk[i] != '\n') continue;
			/* the executable ones only: "r-xp" at the permissions */
			if (len > 30 && memchr(line, 'x', len < 40 ? len : 40))
				if (write(2, line, len) < 0) { /* as above */ }
			len = 0;
		}
	close(fd);
}

/* Deliberately no diatom_port_present_stop() below. It waits on a condition
 * variable, which is not async-signal-safe, and a crashed game that tears on
 * its way out is a far better outcome than one that deadlocks in a signal
 * handler with the display held. The tear is milliseconds; the deadlock would
 * be a power cycle. */
static void on_crash(int sig, siginfo_t *si, void *uc)
{
	/* PHASE_IDLE says no game was in flight, so there is nothing to report
	 * about one. Diatom dying between sessions reaches the launcher as the
	 * socket closing, which the protocol already relies on for liveness. */
	if (g_phase != PHASE_IDLE)
		diatom_proto_emit_fatal(crash_line(sig, g_phase == PHASE_RUNNING, diatom_vk_unproven()));

	/* The guests' file goes with the game, so ZyperNet is not left serving a
	 * picture that will never move again (guest.h) */
	guest_abandon();

	/* Then where, for the log: after the launcher has heard, since a stalled
	 * stderr would block these writes. The code goes to /run before them:
	 * stderr is the log on the card, which may be gone. */
	crashcode_take(g_crash_code, uc);
	crash_where(si, uc);

	/* Then die of the original signal with its original disposition. Anything
	 * else lies about how the process ended: the wait status is how a
	 * supervisor tells a crash from a clean stop, and the core dump is how
	 * anyone finds out why. Returning instead would re-run the faulting
	 * instruction and loop here forever.
	 *
	 * signal() and raise() are both on the async-signal-safe list; sigaction()
	 * with a memset struct is not, which is why the older-looking call is the
	 * correct one here. */
	signal(sig, SIG_DFL);
	raise(sig);
}

/* A core that calls exit() on a fatal error - some do - raises no signal, so
 * the handler above never runs and the launcher would wait forever on a
 * process that has already gone. Not signal context, so the ordinary send is
 * fine here.
 *
 * Fires on every exit including the clean ones, which is what PHASE_IDLE is
 * for: after a normal EXIT there is nothing left to say. */
static void on_exit_hook(void)
{
	/* A core's exit() ends the guests' game too. Not guest_set: a core's thread
	 * may still be drawing into the share, and the process unmaps it anyway. */
	guest_abandon();
	if (g_phase == PHASE_IDLE) return;
	if (g_phase == PHASE_RUNNING)
		diatom_proto_send("EXIT\treason=crash\tmsg=core called exit%s", CRASH_DRAW(diatom_vk_unproven()));
	else
		diatom_proto_send("ERROR\tcode=crash\tmsg=core called exit%s", CRASH_DRAW(diatom_vk_unproven()));
}

/* 64 KB, a fixed size rather than SIGSTKSZ: since glibc 2.34 that expands to a
 * sysconf() call, which cannot size an array at file scope, and the Brick
 * builds against a newer glibc than the desktop does. */
static char g_crash_stack[65536];

static void install_crash_handlers(void)
{
	static const int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };   /* crashline.h's */
	static stack_t ss;
	struct sigaction sa;
	const char *code = getenv(CRASHCODE_ENV);
	size_t i;

	if (code) snprintf(g_crash_code, sizeof g_crash_code, "%s", code);

	/* A private stack, because the failure most likely to arrive here is a
	 * core recursing without bound, and a SIGSEGV raised by an exhausted stack
	 * cannot run a handler on that same stack.
	 *
	 * MEASURED on the Brick, 2026-08-25, A/B on one binary an hour apart -
	 * stubcore recursing until the 8 MB stack is gone:
	 *
	 *   SA_ONSTACK      EXIT reason=crash signal=SIGSEGV
	 *   without it      nothing; the launcher saw only the socket close
	 *
	 * So this is load-bearing rather than defensive. Both runs still died on
	 * signal 11 - what the flag buys is the report, not the death.
	 *
	 * Per-thread, so this covers the main thread only. The port's flip thread
	 * does not recurse; a fault there still reports, just not the overflow. */
	ss.ss_sp    = g_crash_stack;
	ss.ss_size  = sizeof g_crash_stack;
	ss.ss_flags = 0;
	sigaltstack(&ss, NULL);

	memset(&sa, 0, sizeof sa);
	sa.sa_sigaction = on_crash;
	sa.sa_flags     = SA_ONSTACK | SA_SIGINFO;
	/* Block everything for the duration: a second fault inside the handler
	 * then cannot re-enter it, and the kernel kills us outright instead. That
	 * is the right outcome - it is already the second failure. */
	sigfillset(&sa.sa_mask);
	for (i = 0; i < sizeof sigs / sizeof sigs[0]; i++)
		sigaction(sigs[i], &sa, NULL);

	atexit(on_exit_hook);
}

/* How long a rect has to survive before it counts as the real mode. Herzog
 * Zwei, the slowest observed, corrects at frame 29; three seconds is two orders
 * of margin over that and still far short of anything a person would reach by
 * opening a menu. */
#define SETTLE_FRAMES 180

/* Display mode state. The BASE geometry is kept because that, not the current
 * geometry, is what a rect is ever computed from: the locked rect's invariant
 * is "never recompute from a mid-run SET_GEOMETRY", which a deliberate
 * user-driven mode change does not violate as long as it recomputes from the
 * base. */
static int           g_base_w, g_base_h;
static double        g_base_aspect;
static int           g_mode;
static diatom_filter g_filter;

/* The command line's --border (a DTOV file, or "blur"), for a run with no
 * launcher: set as the session starts, after RUN's black */
static const char *g_border_arg, *g_border_rect_arg;

static void border_from_arg(void)
{
	diatom_msg m;

	if (!g_border_arg || !*g_border_arg) return;
	memset(&m, 0, sizeof m);
	if (!strcmp(g_border_arg, "blur"))
		snprintf(m.blur, sizeof m.blur, "1");
	else
		snprintf(m.path, sizeof m.path, "%s", g_border_arg);
	if (g_border_rect_arg) snprintf(m.brect, sizeof m.brect, "%s", g_border_rect_arg);
	if (!border_set(&m)) fprintf(stderr, "diatom: --border %s: not a picture\n", g_border_arg);
	else if (g_border_rect_on) apply_display(g_mode, g_filter);
}

/* Applied once the core has loaded the ROM so diatom_sgb_active knows about this game */
static void border_from_run(const diatom_session *sn)
{
	diatom_msg m;

	if (!sn->border_path || !sn->border_path[0]) return;
	memset(&m, 0, sizeof m);
	snprintf(m.path, sizeof m.path, "%s", sn->border_path);
	if (sn->border_rect && sn->border_rect[0])
		snprintf(m.brect, sizeof m.brect, "%s", sn->border_rect);
	if (!border_set(&m))
		printf("diatom: RUN's border is left out, %s\n", m.path);
}
/* How strongly an old screen's filter is drawn, percent: 100 is the filter as
 * it is (diatom_port_strength). Held across games as the filter is, and set
 * back to the command line's at every RUN, the launcher's SETDISPLAY after it
 * saying the game's. */
static int           g_strength = 100;

/* The DS layout, and whether the bottom screen goes first. Held across games,
 * as the display mode is, and set by the launcher after each RUN
 * (SETSCREENS); L2 swaps in a game. Applies only while g_dual. The top screen
 * alone until told otherwise (screens.h). */
static scr_layout    g_layout = SCR_SINGLE;
static bool          g_swap;

/* What presenting cost this session, for the summary at exit. */
static long     g_present_frames;
static uint64_t g_present_us;

/* What the overlay's Speed and FPS and the now file's counter are made of
 * (emumeter.h): the sound frames the core made, on any thread since a game
 * began (the core's thread adds to it, hence atomic; a relaxed add is one
 * instruction), and the new pictures it handed over, on the host's. A frame
 * pays one add each. */
static uint64_t g_sound_made;
static uint64_t g_pictures;
static bool     g_frame_pic;     /* this core frame handed over a picture (not NULL) */

/* The frame turned by the game's rotation (SET_ROTATION, see env.c), written
 * packed into g_frame_buf. Libretro's quarter turns are counter-clockwise: a
 * source pixel (x, y) in a w x h frame lands at
 *
 *   1  (y, w-1-x)        in an h x w frame
 *   2  (w-1-x, h-1-y)    in a w x h frame
 *   3  (h-1-y, x)        in an h x w frame
 *
 * Walked in DESTINATION order, so the writes are sequential and only the
 * reads stride; on the A35 the read side is the one the cache forgives. A
 * vertical CPS frame is 384x224, 86,016 pixels, about the cost of the memcpy
 * it replaces times a small factor - nothing beside the core's own frame. */
#define ROTATE_LOOP(T)                                                      \
	do {                                                                    \
		const unsigned char *s = data;                                      \
		T *d = g_frame_buf;                                                     \
		unsigned dx, dy;                                                    \
		for (dy = 0; dy < dh; dy++)                                         \
			for (dx = 0; dx < dw; dx++) {                                   \
				unsigned sx, sy;                                            \
				if (rot == 1)      { sx = w - 1 - dy; sy = dx; }            \
				else if (rot == 2) { sx = w - 1 - dx; sy = h - 1 - dy; }    \
				else               { sx = dy;         sy = h - 1 - dx; }    \
				*d++ = ((const T *)(s + (size_t)sy * pitch))[sx];           \
			}                                                               \
	} while (0)

static void store_rotated(const void *data, unsigned w, unsigned h,
                          size_t pitch, unsigned rot)
{
	unsigned dw = (rot & 1) ? h : w, dh = (rot & 1) ? w : h;

	if (g_policy.pixfmt == DIATOM_PIX_RGB565) {
		ROTATE_LOOP(uint16_t);
		g_frame_pitch = (size_t)dw * 2;
	} else {
		ROTATE_LOOP(uint32_t);
		g_frame_pitch = (size_t)dw * 4;
	}
	g_frame_w = (int)dw;
	g_frame_h = (int)dh;
}

/* Called from inside retro_run. Copy and return; do not present here. */
void diatom_on_video(const void *data, unsigned w, unsigned h, size_t pitch)
{
	unsigned rot = diatom_env_rotation();
	size_t need;

	if (!data) {                /* dupe: keep the previous frame */
		if (g_unseen_skipped && !g_frame_unseen) g_unseen_copy = true;
		return;
	}
	/* Counted in the frame loop, as the panel gets it (g_pictures) */
	g_frame_pic = true;
	/* Drawn by the GPU into the port's framebuffer (hw.c): no pixels to copy,
	 * only the size. Not turned: no GPU core here asks for a rotation. */
	if (data == RETRO_HW_FRAME_BUFFER_VALID) {
		g_frame_w = (int)w;
		g_frame_h = (int)h;
		g_frame_fresh = true;
		g_frame_gpu = true;
		return;
	}
	g_frame_gpu = false;
	/* Not for the panel: the picture there stays the frame, for a preview or
	 * a screenshot too, and these pixels are not copied. A core that draws
	 * one frame later than it is asked (DSperate) hands the same picture
	 * over again with the next frame. */
	if (g_frame_unseen && !g_unseen_copy) {
		g_unseen_skipped = true;
		g_unseen_frames++;
		return;
	}
	g_unseen_skipped = false;
	g_frame_lent = NULL;
	/* A turned frame is stored packed, which is never more than pitch * h,
	 * so one size covers both and the buffer still only grows - the frame
	 * loop allocates nothing once it has seen its largest frame. */
	need = pitch * h;
	if (need > g_frame_cap) {
		void *p = realloc(g_frame_buf, need);
		if (!p) return;
		g_frame_buf = p;
		g_frame_cap = need;
	}
	if (rot) {
		store_rotated(data, w, h, pitch, rot);
	} else {
		size_t row = (size_t)w * (g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4);

		/* The picture's rows, not the core's whole pitch, where a core hands
		 * a buffer wider than its picture (one sized for its widest mode):
		 * the padding was copied here, copied again by the port's present
		 * and skipped only at the upload. Packed, both copies move w x bpp a
		 * row. On the Pixel 2 the two copies of a 320x240 RGB565 frame with
		 * a 2048-byte pitch took 1,354 us, as rows 341; 256x224 with 1024,
		 * 237 us and 80 (2026-11-06). Not for a little padding: 240x160 with
		 * 512 was 36 us whole and 39 as rows, the calls costing more than
		 * the bytes they skip. */
		if (pitch > row && pitch - row >= row / 4) {
			const unsigned char *s = data;
			unsigned char *d = g_frame_buf;
			unsigned y;

			for (y = 0; y < h; y++)
				memcpy(d + (size_t)y * row, s + (size_t)y * pitch, row);
			g_frame_pitch = row;
		} else {
			memcpy(g_frame_buf, data, need);
			g_frame_pitch = pitch;
		}
		g_frame_w = (int)w;
		g_frame_h = (int)h;
	}
	g_frame_fresh = true;
}

/* Raised for the warmup frames only. Their audio is pre-roll for a game that
 * has not started, produced by three unpaced calls to retro_run, and queueing
 * it is what filled the buffer before the paced loop ever ran:
 *
 *   prime to half   2048
 *   warmup frame 1  3008
 *   warmup frame 2  3968
 *   warmup frame 3  4096, and 831 of 960 frames refused
 *
 * Measured on the Brick 2026-08-25 - 4120 frames dropped at every launch,
 * identical at 300, 600, 1200 and 2400 frames of run, because it is entirely a
 * startup transient. Dropping this audio deliberately is more honest than
 * queueing it and then having the port refuse it. */
static bool g_audio_warmup;
static bool g_ff_mute;    /* separate from the launcher's game quiet */

/* A core that makes its sound on a thread of its own pushes it from there:
 * flycast2021's threaded rendering does, from its emulation thread. audio.c
 * takes a lock for it.
 *
 * And it is that thread's pace. Nothing else holds it back - RetroArch's
 * sound write blocks, which is what holds it there - and unheld it ran
 * Crazy Taxi 2 31% fast, its sound dropped by the second and frames it had
 * no time to hand over thrown away (2026-11-04). So it waits while the
 * device's queue is over three quarters full, which holds the game to the
 * speaker's rate: the queue drains on its own, whatever the frame loop is
 * doing. (Held to sound the frame loop moved, it waited on a frame that was
 * waiting on it: 72% of real time.) Never past a bound, so a stopped device
 * only loses that thread some sound. Not in fast forward, which is meant to
 * outrun the speaker. The host converts a complete fast turn at once. */
#define FOREIGN_WAIT_US 100000
#define FOREIGN_POLL_US 2000
static pthread_t g_host_thread;
static size_t    g_foreign_high;       /* three quarters of the device's queue; 0 none */
/* Sound frames the core handed over on the host's thread since the frame
 * loop last took them: what a turn of a core paced by its sound lasts (see
 * paced_by_sound). Read and cleared by the loop, on the same thread. */
static uint64_t  g_turn_sound;
static volatile bool g_foreign_held = true;   /* false while the core ends its threads */
/* DIATOM_AUDIO_DEBUG, read on the host's thread as a session configures its
 * sound: getenv on the core's thread could race a setenv here (AUDIODEV, on
 * SETAUDIO). */
static bool      g_foreign_debug;

/* The core's clear-waits callback (env.c): false lets go of a thread held for
 * the speaker, while the core winds its threads down at unload. */
void diatom_audio_hold_waits(bool hold)
{
	g_foreign_held = hold;
}

static void foreign_pace(void)
{
	unsigned waited = 0;

	if (!g_foreign_high) return;
	/* In slow motion the tape is what the speaker plays: two frames of it
	 * ahead is enough */
	while (g_foreign_held && !diatom_audio_fast() &&
	       (diatom_audio_tape_plays() ? diatom_audio_tape_behind() > 3
	                                  : diatom_port_audio_queued() > g_foreign_high) &&
	       waited < FOREIGN_WAIT_US) {
		usleep(FOREIGN_POLL_US);
		waited += FOREIGN_POLL_US;
	}
}

void diatom_on_audio_batch_store(const int16_t *data, size_t frames)
{
	__atomic_fetch_add(&g_sound_made, (uint64_t)frames, __ATOMIC_RELAXED);
	if (pthread_equal(pthread_self(), g_host_thread))
		g_turn_sound += frames;
	else {
		foreign_pace();
		if (g_foreign_debug) {
			static uint64_t since, got;
			uint64_t now = diatom_port_now_us();

			got += frames;
			if (!since) since = now;
			if (now - since >= 2000000) {
				printf("diatom: %.0f sound frames a second from the core's thread, queue %zu\n",
				       got * 1e6 / (double)(now - since), diatom_port_audio_queued());
				got = 0;
				since = now;
			}
		}
	}
	bool warmup = __atomic_load_n(&g_audio_warmup, __ATOMIC_ACQUIRE);
	if (g_clip_video) {
		rec_sound(data, frames);
	} else if (!warmup && !diatom_audio_fast() && !diatom_audio_tape_plays()) {
		/* Recording and a guest take the core's original, normal-speed samples. */
		rec_sound(data, frames);
		if (!g_core || !g_core->zn_audio) guest_sound(data, frames);
	}
	diatom_audio_ingest(data, frames, warmup);
}

/* ZyperOS's language codes (src/i18n.h) → libretro's RETRO_LANGUAGE_*, so a
 * core's SET_CORE_OPTIONS_V2_INTL local set matches the UI. Unknown → English. */
static unsigned language_from_code(const char *code)
{
	if (!code || !code[0]) return RETRO_LANGUAGE_ENGLISH;
	if (!strcmp(code, "fr")) return RETRO_LANGUAGE_FRENCH;
	if (!strcmp(code, "es")) return RETRO_LANGUAGE_SPANISH;
	if (!strcmp(code, "de")) return RETRO_LANGUAGE_GERMAN;
	if (!strcmp(code, "it")) return RETRO_LANGUAGE_ITALIAN;
	if (!strcmp(code, "ja")) return RETRO_LANGUAGE_JAPANESE;
	if (!strcmp(code, "vi")) return RETRO_LANGUAGE_VIETNAMESE;
	if (!strcmp(code, "ko")) return RETRO_LANGUAGE_KOREAN;
	if (!strcmp(code, "ru")) return RETRO_LANGUAGE_RUSSIAN;
	if (!strcmp(code, "pt-BR") || !strcmp(code, "pt-br") || !strcmp(code, "pt"))
		return RETRO_LANGUAGE_PORTUGUESE_BRAZIL;
	if (!strcmp(code, "zh-Hans") || !strcmp(code, "zh-hans") ||
	    !strcmp(code, "zh-CN") || !strcmp(code, "zh") || !strcmp(code, "zh-cn"))
		return RETRO_LANGUAGE_CHINESE_SIMPLIFIED;
	return RETRO_LANGUAGE_ENGLISH;
}

static void usage(void)
{
	int i;
	fprintf(stderr,
		"usage: diatom --core <core.so> --rom <file> [--system <dir>] [--save <dir>]\n"
		"              [--saves <dir>]     the game's battery save there, not in --save (RUN saves=)\n"
		"              [--kinds <a,b>]     the kinds of file its shelf lists (RUN kinds=)\n"
		"              [--display <mode>] [--filter nearest|sharp|shimmerless]\n"
		"              [--strength 0-100]  an old screen's filter, percent (crt, scanlines, lcd)\n"
		"              [--channels stereo|mono|left|right]\n"
		"              [--language <code>]  UI language (en, fr, de, …); core option labels\n"
		"              [--load-state <file>] [--state-on-exit <file>]\n"
		"              [--firmware <name>]  required in --system, checked first\n"
		"              [--frames <n>] [--shot <file.bmp>] [--preview-on-exit <file.bmp>]\n"
		"              [--border <file.dtov>|blur] [--border-rect WxH+X+Y]\n"
		"              [--card-frame <file.png>]\n"
		"              [--socket <path>]   launcher protocol\n"
		"              [--cores <dir>]     where the cores PREMAP names are\n"
		"              [--core-option key=value] ...   repeatable\n"
		"              [--list-options]    what this core offers, then exit\n"
		"              [--screens 2]       the frame is two screens, top over bottom (DS)\n"
		"              [--layout stacked|focus|single] [--swap] [--stylus]\n"
		"              [--frameskip late|steady]  leave a late frame undrawn, at 1x too;\n"
		"                                  steady: every second one while late\n"
		"              [--framerate 30]    a PSP game on Frame Rate's Auto starts at 30\n"
		"              [--power light|medium]  run under that clock ceiling\n"
		"              [--pace smooth]     the display's rate where close, one frame a refresh\n"
		"              [--controller <n>]  libretro controller type for port 0\n"
		"              [--stick dpad]      the d-pad as the left analog stick (N64)\n"
		"              [--stick toggle]    the d-pad, which a Stick On/Off button (r2:stick in the map) turns into the left stick and back (PSP)\n"
		"              [--stick toggle-stick]  the same, starting as the stick\n"
		"              [--stick plain]     the d-pad is the left stick and the d-pad; no SELECT rule (PlayStation)\n"
		"              [--stick dpad-pad|plain-pad]  dpad or plain, starting as the d-pad until a stick button turns it\n"
		"              [--lstick dpad]     the left stick is the d-pad too (a system with no stick: NES, Game Boy, PICO-8)\n"
		"\n--firmware names a file the content needs, e.g. syscard3.pce for a PC\n"
		"Engine CD. Diatom does not know which content needs what and will not\n"
		"learn - it has no core list - so whoever launches it says.\n"
		"\nSRAM is automatic: read at load, written when it changes, flushed on\n"
		"exit and on SIGTERM. Save states take paths, never slot numbers - slots\n"
		"belong to the launcher.\n\n"
		"diatom --vk-check: the Vulkan chain a Vulkan core would use (src/vkhw.c),\n"
		"tried as before such a game; 0 when it works, and the log says why not.\n\n");
	for (i = 0; i < diatom_mode_count; i++)
		fprintf(stderr, "  %-10s %s\n",
		        diatom_modes[i].name, diatom_modes[i].note);
	fprintf(stderr, "\n");
	for (i = 0; i < DIATOM_FILTER_COUNT; i++)
		fprintf(stderr, "  %-11s %s\n",
		        diatom_filters[i].name, diatom_filters[i].note);
}

static const char *filter_name(diatom_filter f)
{
	return diatom_filters[f >= 0 && f < DIATOM_FILTER_COUNT ? f : 0].name;
}

/* The old screens' strength, 0 to 100, to the port; DISPLAY says it */
static void set_strength(int percent)
{
	g_strength = percent < 0 ? 0 : percent > 100 ? 100 : percent;
	diatom_port_strength(g_strength);
}

static void apply_display(int mode, diatom_filter filter)
{
	diatom_rect shown;
	int i;

	g_mode   = mode;
	g_filter = filter;
	g_dst = diatom_scale_rect(diatom_modes[mode].mode, g_base_w, g_base_h,
	                          g_base_aspect, g_caps.surface_w, g_caps.surface_h);
	/* A handheld's frame puts the game in its window (border_set) */
	if (g_border_rect_on && !g_dual) g_dst = g_border_rect;
	shown = g_dst;
	/* Two screens: each half where the layout puts it, and what the launcher
	 * hears as the rect is where they are together. The stylus puts the
	 * bottom screen first in focus and single, so the screen it touches is
	 * the large one, or the one shown. */
	g_nplanes = 0;
	if (g_dual)
		g_nplanes = scr_planes(g_layout,
		                       g_layout == SCR_STACKED ? g_swap : (g_swap || sty_on()),
		                       diatom_modes[mode].mode, g_base_w, g_base_h,
		                       g_caps.surface_w, g_caps.surface_h, g_planes);
	if (g_nplanes) shown = scr_bounds(g_planes, g_nplanes);
	diatom_port_planes(g_planes, g_nplanes);
	printf("diatom: display %-10s %-7s %4dx%-4d at %4d,%-4d  %s\n",
	       diatom_modes[mode].name, filter_name(filter),
	       shown.w, shown.h, shown.x, shown.y, diatom_modes[mode].note);
	for (i = 0; i < g_nplanes; i++)
		printf("diatom: screens %-7s %s screen %3dx%-3d -> %4dx%-4d at %4d,%-4d\n",
		       scr_layout_names[g_layout], g_planes[i].src.y ? "bottom" : "top",
		       g_planes[i].src.w, g_planes[i].src.h,
		       g_planes[i].dst.w, g_planes[i].dst.h, g_planes[i].dst.x, g_planes[i].dst.y);
	fflush(stdout);

	/* Reported from the ONE place the mode ever changes, so a launcher hears
	 * about it whether it asked or the rect settled underneath it. `rect=` is
	 * free here and is what a launcher would otherwise have to recompute from
	 * geometry it does not have.
	 *
	 * `surface=` says what the rect is measured in. A launcher that draws at
	 * another size scales the rect to its own: on the GKD Pixel 2 the surface
	 * is 640x480 under ZyperOS's 1024x768, and the in-game menu drew the paused
	 * frame in the top-left 640x480 of the screen until it was said.
	 *
	 * `source=` and `aspect=` are the picture the core makes and the shape it
	 * asks for (0 for square pixels), so a launcher can show what each mode
	 * would do with it before one is chosen (ZyperOS's Display list). */
	if (diatom_proto_connected())
		diatom_proto_send("DISPLAY\tmode=%s\tfilter=%s\trect=%dx%d+%d+%d\tsurface=%dx%d"
		                  "\tsource=%dx%d\taspect=%.5f\tstrength=%d",
		                  diatom_modes[mode].name, filter_name(filter),
		                  shown.w, shown.h, shown.x, shown.y,
		                  g_caps.surface_w, g_caps.surface_h,
		                  g_base_w, g_base_h, g_base_aspect > 0 ? g_base_aspect : 0.0, g_strength);
}

/* The in-game menu handover.
 *
 * MENU pauses the game and gives the display to the launcher, which draws its
 * own menu and answers. Diatom draws nothing: it has no UI, and the display
 * handoff spike of 2026-08-24 (src/proto.c says where it is) proved an fbdev
 * presenter and an EGL launcher can alternate safely so long as only one
 * presents at a time.
 *
 * Blocks until the launcher answers, because a paused game is paused - running
 * the core would advance a world the player cannot see.
 *
 * Returns false if the session should end. */
/* The launcher asking for the menu. Exists for one case that has no other
 * answer: coming back after a shutdown, where the game has to be loaded and
 * the menu has to be up, and nobody pressed anything. Edge-consumed, so a
 * launcher that sends it twice gets one menu. */
static bool g_pause_requested;

/* Idleness, for the launcher's auto-off.
 *
 * Reported rather than acted on: Diatom does not decide that a device should
 * turn itself off, and does not know whether it is on a charger or what the
 * player set. It knows one thing the launcher cannot see - whether anybody is
 * pressing anything - because it owns the pad while a game runs and the
 * launcher is blocked on a socket. The launcher drives.
 *
 * A held button counts. Reading a map with a direction pressed is somebody
 * being there. So does a stick off its dead middle (the launcher's own,
 * diatom_port_input_sticks_pushed), whatever the core does with it: a game
 * of two analog sticks is played with no button down at all, and the d-pad
 * only sees the left one where it is the d-pad.
 *
 * IDLE at the end of it, and before that, where SETIDLE has a `warn`, ALONE
 * with the time left: a cutscene has no press in it for minutes, and somebody
 * is watching (zyperos.com/board/341). The launcher puts a line over the game, and any
 * press answers it (ALONE ms=0). That press is the line's and never the
 * game's, which hears nothing from ALONE until every button is let go
 * (diatom_env_deaf): it would be a jump or a skipped scene otherwise. */
static unsigned g_idle_after_ms;      /* 0: not asked for */
static unsigned g_idle_warn_ms;       /* ALONE this long before, 0 for never */
static uint64_t g_idle_since_us;
static bool     g_idle_said;
static bool     g_idle_line;          /* ALONE said and nobody back yet */
static bool     g_idle_deaf;          /* the line's, until its press is let go */

/* Somebody is there again, or the count is another: the line goes */
static void idle_line_down(void)
{
	if (!g_idle_line) return;
	g_idle_line = false;
	diatom_proto_send("ALONE\tms=0");
}

/* Start the count again from now.
 *
 * For the stretches when this loop is not running and somebody is plainly
 * there anyway - the in-game menu, where the player is operating the
 * LAUNCHER's pad and nothing here polls it. The clock is a timestamp, so it
 * goes on advancing through a pause it is not being read across, and the
 * first read after the menu closes would see the whole menu as idle time and
 * power the device off in the frame after RESUME.
 *
 * Safe when nobody asked for idle reporting: idle_note_input returns before
 * it looks at any of this. */
static void idle_restart(void)
{
	g_idle_since_us = diatom_port_now_us();
	g_idle_said = false;
	idle_line_down();
	g_idle_deaf = false;
	diatom_env_deaf(false);
}

/* A turn's: `any` somebody there, `down` a button still held. True while the
 * buttons are the line's and no business of the game or of Diatom's keys. */
static bool idle_note_input(bool any, bool down)
{
	const uint64_t now = diatom_port_now_us();
	uint64_t alone_ms;

	if (any) {
		g_idle_since_us = now;
		g_idle_said = false;
		idle_line_down();
	}
	alone_ms = g_idle_since_us ? (now - g_idle_since_us) / 1000 : 0;
	if (g_idle_after_ms && !g_idle_line && !g_idle_said && g_idle_warn_ms &&
	    g_idle_warn_ms < g_idle_after_ms && alone_ms >= g_idle_after_ms - g_idle_warn_ms) {
		g_idle_line = g_idle_deaf = true;
		diatom_proto_send("ALONE\tms=%u", g_idle_warn_ms);
	}
	if (g_idle_after_ms && !g_idle_said && g_idle_since_us && now - g_idle_since_us > (uint64_t)g_idle_after_ms * 1000ull) {
		g_idle_said = true;
		diatom_proto_send("IDLE");
	}
	if (g_idle_deaf && !g_idle_line && !any && !down) g_idle_deaf = false;
	diatom_env_deaf(g_idle_deaf);
	return g_idle_deaf;
}

/* The speed. The step the player chose with SELECT+R2 (faster) and SELECT+L2
 * (slower), or with the Fast Forward hotkey, reset at every RUN and kept
 * across the menu. A state on the state plane that only Diatom writes:
 * `SPEED x=1.5`, as the reply to `SPEED` and unsolicited on every step, so the
 * launcher can say so on screen - at the ends too, where the step does not
 * move, so a press is always answered.
 *
 * The steps are in halves of the normal speed, and a half is what a fast turn
 * runs: a fast turn stands for two refreshes (below), so it runs one core
 * frame for each half - 3 at 1.5x, 6 at 3x. 1x, 1.5x, 2x and 3x: 4x reached
 * about 2.5x on a heavy SNES or GBA game, as 3x did, so it was a step that
 * said more than it did. Nothing under 1x: slow motion would stretch the
 * sound or drop it.
 * MENU+R1 stepped 2x, 3x, 4x and off until 2026-11-07.
 *
 * And Max, past 3x (2026-11-23, asked for on the Discord: a Game Boy Pokemon
 * game went faster under RetroArch on an RK3326): no step to hold to, a turn
 * runs frames until the next would not fit its two refreshes, as a turn short
 * of its step always has, and the loop never sleeps, so the game runs as fast
 * as the handheld can run it and draw it 30 times a second. SPEED_MAX_HALVES
 * is only a turn's ceiling, 32x, for a core that costs next to nothing (the
 * stub, a desktop): no handheld game comes near it. */
#define SPEED_MAX_HALVES DIATOM_FAST_MAX_FRAMES
static const int SPEED_HALVES[] = { 2, 3, 4, 6, SPEED_MAX_HALVES };
#define SPEED_STEPS ((int)(sizeof SPEED_HALVES / sizeof SPEED_HALVES[0]))
#define SPEED_MAX_IX (SPEED_STEPS - 1)
/* Fast Forward's speed from 1x (RUN ffspeed=, SETHOTKEYS ffspeed=): 2x until
 * the launcher says another */
#define SPEED_FF_DEFAULT_IX 2
/* frameskip=steady: how many frames after the last that started late it
 * keeps drawing every second one, half a second, so a game that is slow by
 * moments does not change between 60 and 30 at every frame */
#define STEADY_HOLD 30
/* What a fast turn leaves spare, for the save tick, the socket and the pad. */
#define FAST_MARGIN_US 1500.0
/* Presenting's cost before the first present of a game has measured it: the
 * exit summary's figure for stretch, 6.6 to 7.0 ms, rounded up. */
#define FAST_PRESENT_GUESS_US 7000.0
static int  g_speed_ix;     /* into SPEED_HALVES; 0 is 1x */
static int  g_ff_ix = SPEED_FF_DEFAULT_IX;  /* where Fast Forward goes from 1x */
/* SETFFWD's, for the game's next turn: 1 Fast Forward's speed, 0 back to
 * 1x, -1 nothing asked (the launcher's FN switch, ZyperOS's src/fnswitch.h) */
static int  g_ffwd_set = -1;

/* "1.5", "2", "3" or "max": Fast Forward's speed; anything else is 2x */
static void ffspeed_set(const char *v)
{
	g_ff_ix = SPEED_FF_DEFAULT_IX;
	if (!v) return;
	if (!strcmp(v, "1.5"))      g_ff_ix = 1;
	else if (!strcmp(v, "3"))   g_ff_ix = 3;
	else if (!strcmp(v, "max")) g_ff_ix = SPEED_MAX_IX;
}

/* The speed in halves: 2 is 1x */
static int speed_half(void)
{
	return SPEED_HALVES[g_speed_ix];
}

/* For a core that asks (GET_FASTFORWARDING, env.c) */
bool diatom_fast_forwarding(void)
{
	return g_speed_ix > 0;
}

/* A Super Game Boy's clock is the SNES's, 2.4% faster than a Game Boy's, and
 * mGBA, running an SGB-flagged game as one (in the GBC folder, where the model
 * is left to autodetect), announces the SGB's frame rate and the plain Game
 * Boy's sound rate, and sends sound at the SGB's: 2.4% more than it says,
 * which rate control's 0.5% cannot cover. On the Brick, 2026-10-27, 85995
 * frames dropped in 89 s, heard as crackle. Both rates are the
 * clock over a fixed count, 70224 cycles a frame and 32 a sample, so the rate
 * it really sends is known: the SGB's clock over 32. It applies only while
 * mGBA announces the Game Boy's rate, so a later mGBA that announces the right
 * one is left alone.
 *
 * Measured over whole games in Donkey Kong it came out 0.02-0.11% higher, from
 * frames a game makes longer or shorter by turning its screen off and on, well
 * inside rate control's reach.
 *
 * An earlier version measured every core's rate half a second into the game
 * instead, and a fresh start of Metroid Zero Mission, whose 23rd frame carries
 * 600 sound frames where the rest carry 1097, read 1.5% slow and dropped sound
 * for ten seconds until the next check. A known constant for the one core
 * and mode that needs it, and nothing measured for the rest. */
#define GB_CLOCK  4194304.0   /* cycles a second */
#define SGB_CLOCK 4295454.0

/* PPSSPP's libretro core, paced by the sound it makes rather than by its fps.
 *
 * Its retro_run runs the PSP until the game shows a new picture, and a game
 * that draws at 30 fps shows one every second vblank: that frame is two of
 * the PSP's 59.94 Hz periods, with two periods of sound. The core has no
 * clock of its own to hold that to real time. RetroArch holds it with audio
 * sync, its sound write blocking while the buffer is full; Diatom paces every
 * frame by one period of the announced fps, so on the Pixel 2 LittleBigPlanet
 * ran 1.3 to 2 times too fast, and the sound that did not fit the queue was
 * dropped, 26 to 50% of it: the PSP's crackle (2026-11-13).
 *
 * So the turn waits for as long as its sound lasts: a frame with one period
 * of sound waits one, as before, a 30 fps frame waits two, and the game runs
 * at 1x with each picture on the panel for two refreshes, the sound queue
 * where rate control holds it. A frame that brought no sound (the core
 * starting, or its emulation thread paused) waits a period, and a burst after
 * a stall at most four, the schedule's own debt rule. Not in fast forward,
 * which has its own rule.
 *
 * By the core, as sound_rate below knows mGBA's: it is what the core does,
 * whichever shelf runs it. */
static bool paced_by_sound(const struct retro_system_info *si)
{
	return si->library_name && !strcmp(si->library_name, "PPSSPP");
}

static double sound_rate(const struct retro_system_info *si,
                         const struct retro_system_av_info *av)
{
	if (si->library_name && !strcmp(si->library_name, "mGBA") &&
	    av->timing.sample_rate == GB_CLOCK / 32.0 &&
	    fabs(av->timing.fps - SGB_CLOCK / 70224.0) < 0.001)
		return SGB_CLOCK / 32.0;
	return av->timing.sample_rate;
}

/* One step's measurement: frames run against the wall clock's time in the
 * step's turns, as the game's time, so a step the core could not reach says
 * how far short it fell. Wall time includes the menu; the speed does not.
 * Until 2026-11-16 it was against the turns' periods, two a fast turn, which
 * said 1.0x for a core that ran flat out in shorter turns.
 *
 * And against the clock: the frames a second the game really ran, over the
 * time the step was held less the menu's, as a share of its own rate. The
 * turns alone said 1.00x for Super Mario 64 at 1x while the game ran at 56%
 * of its speed (2026-11-08): a turn that runs late still counts one period.
 *
 * And how long the loop slept in the step, and how much of that after a
 * fast turn short of the step's frames (one that stopped because the next
 * frame would not fit its two refreshes): such a turn is behind, and the
 * next should start at once, so its sleep is the pacing's fault, whatever
 * the machine (until 2026-11-16 a slow core slept there a fifth of the
 * time). The turns short of the step say whether the machine could keep the
 * step at all. test/fastforward.py judges by these on any machine.
 *
 * And the time the schedule gave up: a fast turn that ends more than one turn
 * behind the schedule (a sleep that woke late, a stall in the last frame, the
 * CPU taken between two turns) is repaid up to one turn, and the rest is
 * dropped, so a core is never held to a step it missed. That is the one place
 * a machine loses time without a turn short of the step: GitHub's macOS
 * runner read 1.5x at 2.0x with none short, and the same figure from the
 * turns and from the clock (2026-11-19). What the clock says is the step
 * less what was lost: reached = step x (held - lost - at most one turn) /
 * held. test/hudspeed.py and test/fastforward.py judge a step only where
 * little was lost.
 *
 * `made_us` and `pictures`, of a core paced by its sound: the game's time by
 * the sound it made, and the turns whose picture the panel got. PPSSPP's frames
 * above are calls, and one call can be one, two or four refreshes of the game,
 * so "reached" does not say how fast the game ran. `way`: its speed in the last
 * try of each way to call it, all drawn and one left out (pace.h). */
struct step_sleep { double us, short_us, lost_us, made_us, way[2]; long turns, short_turns, pictures; };

static void step_report(int half, long frames, double turns_us, uint64_t held_us,
                        uint64_t paused, double frame_us, uint64_t dropped,
                        const struct step_sleep *sl)
{
	double ran_us = held_us > paused ? (double)(held_us - paused) : 0.0;
	char step[16];

	/* "1.5x", or "max", whose every turn is short of its ceiling */
	if (half >= SPEED_MAX_HALVES) snprintf(step, sizeof step, "max");
	else snprintf(step, sizeof step, "%.1fx", half / 2.0);
	printf("diatom: speed %s held %.1fs, reached %.2fx (%.2fx of the clock), "
	       "%llu audio frame(s) dropped, slept %.2fs (%.2fs after %ld of %ld turns short "
	       "of the step), lost %.2fs\n",
	       step, held_us / 1000000.0,
	       turns_us > 0.0 ? (double)frames * frame_us / turns_us : 0.0,
	       ran_us > 0.0 ? (double)frames * frame_us / ran_us : 0.0,
	       (unsigned long long)dropped, sl->us / 1000000.0, sl->short_us / 1000000.0,
	       sl->short_turns, sl->turns, sl->lost_us / 1000000.0);
	if (sl->made_us > 0.0 && ran_us > 0.0)
		printf("diatom: speed %s: the game ran at %.2fx by its sound, %.1f pictures a second\n",
		       step, sl->made_us / ran_us, sl->pictures * 1000000.0 / ran_us);
	if (sl->way[0] > 0.0 && sl->way[1] > 0.0)
		printf("diatom: speed %s: %.2fx with every picture drawn, %.2fx with one left out in a call\n",
		       step, sl->way[0], sl->way[1]);
	fflush(stdout);
}

/* Slow motion (RUN slow=): the game's speed with it on, 0 for none, and
 * whether it is. The game and its sound wind down to it as a tape does, and up
 * again: g_wound is where they are. Never on with a step past 1x. */
static double g_slow, g_wound = 1.0;
static bool   g_slow_on;
/* Whether the picture carries the words of the speed, and a tape's look over
 * it (live_look): the launcher then has none to say */
static bool   g_vhs;
static bool   g_rewsave;
static bool   speed_drawn(void);
static bool   live_look(tape_look *l);
static void   plain_look(tape_look *l);
static void   pop_up(const char *top, const char *under, const char *foot, unsigned longer);
static void   tape_cut(rw_what what);
static void   tape_saved(const char *path);
static void   rewsave_take(const char *path);
static void   rewsave_give(const char *path, bool ok, bool at_once);
static void   speeds_set(int rewind, double slow, bool vhs, uint32_t alone);

/* "1", "1.5", "2", "3", "max": the step as SPEED says it */
static void speed_said(int half, char *out, size_t n)
{
	if (half >= SPEED_MAX_HALVES) snprintf(out, n, "max");
	else if (half % 2) snprintf(out, n, "%d.5", half / 2);
	else          snprintf(out, n, "%d", half / 2);
}

static void speed_emit(void)
{
	char x[8];

	if (g_slow_on) snprintf(x, sizeof x, "%g", g_slow);
	else speed_said(speed_half(), x, sizeof x);
	if (diatom_proto_connected()) diatom_proto_send("SPEED\tx=%s%s", x, speed_drawn() ? "\tdrawn=1" : "");
}

/* What a pause a hotkey asks for is for, "reset" or "quit"; "" for MENU's;
 * "link" and "linklost" for the Link Cable's holds (link_hold) */
static char g_pause_for[16];
/* And when the MENU that asked for it came up, by the kernel's clock
 * (diatom_env_menu_up), 0 for any other pause and where nobody says: PAUSED's
 * up=, from which the launcher's menu has the pad */
static uint64_t g_pause_up;

/* The Link Cable's hold (link_hold): the session it holds a frame of, how
 * long it held this turn's frame (0 none), and whether the launcher ended
 * the game meanwhile. The frame loop takes a hold as a menu's pause. */
/* ---- a screen recording (src/rec.h, DESIGN.md 11.61) ----
 *
 * MENU's screenshot chord held for hold-record starts one, and pressed while
 * one runs ends it. What is here is when: the frames and the sound go to rec.c from
 * the frame loop and the core's sound callback, and the pill is the port's. */
static char   g_rec_bin[1024];   /* RUN rec=, "" for none or off */
static bool   g_rec_gpu;
static int    g_rec_whole;         /* RUN and SETREC recwhole= */
static uint64_t g_rec_whole_t0;    /* ...since when, where it is 2 */
static bool   g_rec_beside;        /* the pill that is up is that one's */
static double g_rec_rate, g_rec_fps;
static int    g_rec_max_w, g_rec_max_h;
static bool   g_rec_pill;
static bool   g_rec_fast;          /* fast forward was on while it recorded */
static bool   g_rec_owed;          /* SETREC begin=1: with the next frame */
static uint8_t *g_rec_words;

static void rec_pill_off(void)
{
	if (!g_rec_pill) return;
	diatom_port_rec(false, NULL, 0, 0);
	g_rec_pill = g_rec_beside = false;
	free(g_rec_words);
	g_rec_words = NULL;
}

/* The pill of a screen that is shared, while somebody watches it and nothing is
 * recorded (port/sharesign.h): there is one pill, and a recording's comes first */
static int  g_rec_share;
static sharesign g_game_sign;
static bool g_rec_share_moved;     /* rec_moves has not shown it yet */

static void rec_share_set(int share, int motion)
{
	static int last;
	if (share == g_rec_share && last == motion) return;
	last = motion;
	g_rec_share = share;
	g_rec_share_moved = true;
	diatom_port_rec_share(share, motion);
}

static void rec_share_pill(void)
{
	sharesign s = g_game_sign;
	bool tv;
	const int64_t now = (int64_t)(diatom_port_now_us() / 1000);
	const int n = sharesign_look(&s, now, &tv);
	const int motion = g_rec_pill ? 0 : sharesign_motion(&s, now, DS_MS_TURN);

	g_game_sign = s;
	rec_share_set(g_rec_pill ? 0 : n ? n : tv ? RECPILL_TV : motion < 0 ? RECPILL_EXIT : 0, motion);
}

/* The display takes no pill of a share's: nothing on the handheld says that the
 * screen is shared, so the share ends (port/sharesign.h). The launcher sees the
 * sender go and tells the player, as of any share that ended. */
static void rec_share_refused(void)
{
	static sharesign_no no;

	if (!sharesign_refused(&no, recpill_live(g_rec_share) && diatom_port_rec_refused(), (int64_t)(diatom_port_now_us() / 1000))) return;
	sharesign_stop();
	printf("diatom: the display takes no sign that the screen is shared: the share ends\n");
	fflush(stdout);
}

/* How the launcher's own recording stands: RUN's word, and SETREC's */
static void rec_whole_set(int whole, unsigned ms)
{
	g_rec_whole = whole;
	g_rec_whole_t0 = diatom_port_now_us() - (uint64_t)ms * 1000;
	if (g_rec_beside && whole == 2) diatom_port_rec_beside(ms);
}

/* Its pill, up for as long as it runs: again after the game's menu too */
static void rec_whole_pill(void)
{
	if (g_rec_whole == 2 && !g_rec_pill && !rec_on()) {
		diatom_port_rec_beside((uint32_t)((diatom_port_now_us() - g_rec_whole_t0) / 1000));
		g_rec_pill = g_rec_beside = true;
	} else if (g_rec_whole != 2 && g_rec_beside) {
		rec_pill_off();
	}
}

/* The words came, for the pill that is up */
static void rec_words(const char *path, bool again)
{
	uint8_t *px;
	int w, h;

	if (!g_rec_pill || !(px = overlay_read(path, &w, &h))) return;
	diatom_port_rec(true, px, w, h);
	if (again) diatom_port_rec_again();
	free(g_rec_words);           /* after the port has let go of it */
	g_rec_words = px;
}

/* The frame as rec_turn takes it; NULL when there is none to be had */
static const void *rec_picture(void)
{
	if (g_frame_gpu && !(diatom_hw_active() && gpu_snapshot())) return NULL;
	return frame_px();
}

/* `held`: by the hold of the chord, whose motor's tap says it is done */
static bool rec_begin(bool held)
{
	rec_spec s = { .bin = g_rec_bin, .base = g_shots, .rate = g_rec_rate, .fps = g_rec_fps,
	               .max_w = g_rec_max_w, .max_h = g_rec_max_h };
	const void *px;

	if (!g_rec_bin[0] || (diatom_hw_active() && !g_rec_gpu) || !(px = rec_picture())) return false;
	/* Keep the whole frame, at the shape apply_display gave it after rotation
	 * and before the port clips it. A DS recording keeps the core's stacked
	 * pair, independent of where the layout puts each screen. */
	s.aspect = !g_dual && g_dst.w > 0 && g_dst.h > 0 ? (double)g_dst.w / g_dst.h : g_base_aspect;
	s.w = g_frame_w;
	s.h = g_frame_h;
	s.fmt = g_policy.pixfmt;
	if (!rec_start(&s)) return false;
	g_rec_fast = false;
	/* What is on the screen now is its first picture: a game that stands
	 * still draws no other */
	rec_turn(px, g_frame_w, g_frame_h, g_frame_pitch, g_policy.pixfmt, 0);
	printf("diatom: recording: %dx%d, %.4f fps, %.1f Hz\n", s.w, s.h, s.fps, s.rate);
	fflush(stdout);
	diatom_port_rec(true, NULL, 0, 0);
	g_rec_pill = true;
	/* The hold is done: the motor's tap, as every hold's (osdbar_hold_tap) */
	if (held) diatom_levels_buzz();
	if (diatom_proto_connected()) diatom_proto_send("HOTKEY\tkey=rec");
	return true;
}

/* The screenshot's button, SELECT's or MENU's, while a recording runs: it ends
 * at the press, and there is no screenshot. Nor is there one while its file is
 * still being closed. False with no recording, for the screenshot. */
static bool rec_pressed(void)
{
	if (rec_on()) {
		rec_stop(REC_BY_HAND);
		diatom_levels_buzz();
		return true;
	}
	if (rec_closing()) return true;
	if (g_rec_whole != 2 || !diatom_proto_connected()) return false;
	/* The whole screen's, the launcher's to end; it says when it is over
	 * (SETREC recwhole=1), and until then a press asks for the same again */
	diatom_levels_buzz();
	diatom_proto_send("HOTKEY\tkey=recstop");
	return true;
}

/* No recording of this game is made here, whatever else goes wrong */
static bool rec_not_ours(void) { return !g_rec_bin[0] || (diatom_hw_active() && !g_rec_gpu); }

/* One asked for, by the hold or by the launcher: begun, or said to the
 * launcher whose it is. False where none can be made. */
static bool rec_new(bool held)
{
	const bool not_ours = rec_not_ours();
	static int64_t said;

	if (diatom_proto_connected() && (g_rec_whole == 2 || (g_rec_whole && not_ours))) {
		/* The whole screen's, the launcher's to begin */
		if (held) diatom_levels_buzz();
		diatom_proto_send("HOTKEY\tkey=recwhole");
		return true;
	}
	if (!not_ours && diatom_proto_connected() && sharesign_first(&said, (int64_t)(diatom_port_now_us() / 1000))) {
		/* One at a time: the launcher says that the screen is shared */
		diatom_proto_send("HOTKEY\tkey=recshared");
		return true;
	}
	return rec_begin(held);
}

/* The chord held as long as a hold is, with no recording at its press */
static void rec_held(void)
{
	if (rec_new(true)) {
		shot_kept(false);
	} else {
		/* Not this system's: the screenshot, and the launcher says why */
		if (rec_not_ours() && g_shot_kept && diatom_proto_connected()) diatom_proto_send("HOTKEY\tkey=norec");
		shot_kept(true);
	}
}

/* One line says all that a handheld is judged by (DESIGN.md 11.61, "Where it
 * is on"): a log somebody sends is a measurement */
static void rec_said(const rec_result *r, bool last)
{
	static const char *const END[] = { "the chord", "its file at 4 GB", "the card nearly full", "an error",
	                                   "the game's end" };

	if (r->saved)
		printf("diatom: recording saved %s: %dx%d, %.1f s, %ld frame(s), %ld dropped, %ld piece(s) of sound dropped, "
		       "the game at %.1f%% of its speed%s, %.1f MB, the encoder %.1f s of CPU; ended by %s\n", r->path, r->w, r->h,
		       (double)r->ms / 1000, r->frames, r->dropped, r->sound_dropped, r->speed,
		       g_rec_fast ? " (and fast forward)" : "", (double)r->bytes / 1e6, (double)r->cpu_ms / 1000, END[r->end]);
	else
		printf("diatom: recording failed %s: %s\n", r->path, r->why);
	fflush(stdout);
	if (!diatom_proto_connected()) return;
	if (r->saved) diatom_proto_send("REC\t%spath=%s", r->full ? "end=room\t" : r->big ? "end=size\t" : last ? "end=game\t" : "", r->path);
	else diatom_proto_send("ERROR\tcode=rec_failed%s%s\tmsg=%s", r->full ? "\troom=0" : "", last ? "\tend=game" : "", r->path);
}

/* SETREC begin=1, kept until a frame of the game has run: from its menu the
 * first after RESUME, which is then its first picture, and nothing of the
 * pause is in it. Nothing where one runs, this one or the whole screen's. */
static void rec_begin_owed(void)
{
	if (!g_rec_owed) return;
	g_rec_owed = false;
	if (rec_on() || g_rec_whole == 2 || rec_new(false)) return;
	diatom_port_log(DIATOM_LOG_WARN, "no recording of this game can be made");
	if (diatom_proto_connected()) diatom_proto_send("ERROR\tcode=rec_failed\tmsg=");
}

/* Once a turn: one that ended by itself, one that is closed, and one owed */
static void rec_tick(void)
{
	rec_result r;

	if (rec_poll(&r)) rec_said(&r, false);
	rec_begin_owed();
	if (!rec_on() && !g_rec_beside) rec_pill_off();
	rec_whole_pill();
	rec_share_pill();
	rec_share_refused();
}

/* The game stops here, for its menu or for good. A recording rests with it,
 * its file open: a pause in it would be a picture that stands still with no
 * sound. A press not judged yet is a press. */
static void rec_pause(void)
{
	rec_rest(true);
	rec_pill_off();
	shot_kept(true);
}

/* ...and goes on as the game does, its pill with the time it has */
static void rec_goes_on(void)
{
	if (!rec_on()) return;
	rec_rest(false);
	diatom_port_rec(true, NULL, 0, 0);
	diatom_port_rec_at(rec_ms());
	g_rec_pill = true;
}

/* SETREC end=1: the launcher ends it. From its menu over the game it waits for
 * the answer, REC or ERROR once the file is whole; in the game rec_tick says it. */
static void rec_ended_by_launcher(void)
{
	rec_result r;

	g_rec_owed = false;
	rec_stop(REC_BY_HAND);
	if (!g_paused) return;
	if (!rec_finish(&r)) {
		diatom_proto_send("REC\tend=none");
		return;
	}
	rec_said(&r, false);
	if (!r.saved) diatom_proto_send("REC\tend=none");
}

static bool g_link_on;   /* linked() */
static const diatom_session *g_hold_sn;
static uint64_t g_link_held_us;
static bool     g_link_hold_stop;

static bool take_pause_request(void)
{
	bool v = g_pause_requested;
	g_pause_requested = false;
	return v;
}

/* The sleep to the next turn, at `until`, while MENU is down: it ends as MENU
 * is let go, and true then. The core's own poll said it before, after the
 * rest of the sleep and one whole frame more of the game: 16 ms and more
 * between the finger and the menu, in a heavy game two frames' time. Asked
 * once too in a turn with no time left to sleep. */
static bool menu_sleep(double until)
{
	for (;;) {
		const double left = until - (double)diatom_port_now_us();

		if (!diatom_port_input_wait(left > 0 ? left : 0)) return false;
		if (diatom_env_menu_let_go()) return true;
		if (left <= 0) return false;
	}
}

/* `in_frame` for the Link Cable's holds (link_hold): the game is held
 * inside its frame, not between frames; with a `link_fd` (>= 0) until that
 * socket has something to read, said to the launcher as LINKBACK, which
 * hands the display back as from its menu (RESUME). False and -1 for the
 * menu. */
static bool menu_pause_inner(const diatom_session *sn, bool in_frame, int link_fd)
{
	bool link_back = false, menu = false;

	rec_pause();
	diatom_save_pause();
	/* The pause preview goes out BEFORE PAUSED, so by the time the launcher
	 * hears it owns the display, the frame it will dim and draw its menu over
	 * is already on disk. The order is the contract. */
	if (sn->preview && write_preview(sn->preview))
		diatom_proto_send("PREVIEW\tpath=%s", sn->preview);

	/* The same handover as EXIT, and the same requirement: nothing in flight
	 * before the launcher starts drawing. This was a 20ms sleep, which is a
	 * guess at how long a pan takes rather than a wait for one - right often
	 * enough to look correct and wrong whenever the panel or the load
	 * disagreed.
	 *
	 * KEEP, because the launcher is about to draw its menu over the frame the
	 * player stopped on. Parking the same picture that is already showing is
	 * invisible, which is why this handover never flashed. */
	present_stop(DIATOM_PARK_KEEP);
	/* A share's pill stays with its frame until the display is let go of */
	g_game_sign = (sharesign){ 0 };
	rec_share_set(0, 0);
	g_paused_preview = sn->preview;
	/* A rumble the game had going would run under the launcher's menu for as
	 * long as the menu is up: the core is not running to stop it. */
	diatom_rumble_hold(true);
	/* Whoever paused it is there: Auto Off's line goes */
	idle_line_down();

	/* Symmetrical with RUNNING: the launcher may draw from here. A pause a
	 * hotkey asked for says what for (Reset Game asks first, Quit stops):
	 * the launcher shows that, not its menu. And whether the core asked for
	 * the motor, for the in-game menu's Rumble row (an old launcher reads
	 * the verb alone). */
	{
		char rec[32] = "", up[32] = "";

		/* And how long the recording that rests with it has run */
		if (rec_on()) snprintf(rec, sizeof rec, "\trecms=%lu", (unsigned long)rec_ms());
		if (g_pause_up) snprintf(up, sizeof up, "\tup=%llu", (unsigned long long)g_pause_up);
		diatom_proto_send("PAUSED%s%s%s%s%s", g_pause_for[0] ? "\tfor=" : "", g_pause_for,
		                  diatom_rumble_asked() ? "\trumble=1" : "", rec, up);
	}
	g_pause_for[0] = '\0';
	g_pause_up = 0;
	if (link_fd >= 0) diatom_proto_watch_fd(link_fd);

	/* NOT for(;;). A paused Diatom blocks here on a socket with no timeout,
	 * and this loop used to ignore g_terminate entirely - so SIGTERM set the
	 * flag and nothing read it, and the process could not be signaled out of
	 * an open menu at all. Seen on the device 2026-08-29: the launcher was
	 * asked to quit, left its menu loop without sending RESUME, and went back
	 * to waiting on a game that would never report anything, while this sat
	 * waiting for a message that would never come. Each on the other.
	 *
	 * Ending the pause is enough. The caller stops the game, which is what a
	 * termination means anyway. */
	while (!g_terminate) {
		diatom_msg m;
		diatom_msg_kind k;

		/* Which of the two it waits for, each time that changes: the other
		 * player's menu, or a link that is broken */
		if (g_match && g_match_held && !link_back && other_away() && menu != diatom_match_menu()) {
			menu = !menu;
			diatom_proto_send("LINKMENU\ton=%d", menu);
		}

		/* Anything of the other one's ends this wait, and pair_lost takes
		 * it: watched afresh each time, as it is only ever noted once */
		if (g_match) diatom_proto_watch_fd(diatom_match_fd());
		else if (g_match_held && !link_back) diatom_proto_watch_fd(g_link_wait_fd);
		k = diatom_proto_poll(&m, g_pair ? PAIR_LOOK_MS : -1, false);
		if (k != DIATOM_MSG_STOP && k != DIATOM_MSG_QUIT && pair_lost()) return false;
		if (g_match_held && !link_back && !other_away()) {
			link_back = true;
			diatom_proto_send("LINKBACK");
		}

		/* The other game goes on (its GO is there), or the link ended (its
		 * socket cut, closed): once, and the launcher's RESUME follows */
		if (link_fd >= 0 && !link_back && diatom_proto_watch_ready()) {
			link_back = true;
			diatom_proto_send("LINKBACK");
		}
		/* A state saved or loaded, or a reset, is never done inside a
		 * frame; the launcher's panel over the hold offers none */
		if (in_frame && (k == DIATOM_MSG_SAVE || k == DIATOM_MSG_LOAD || k == DIATOM_MSG_RESET)) {
			diatom_port_log(DIATOM_LOG_WARN, "the link holds the game: no state or reset now");
			if (k != DIATOM_MSG_RESET)
				diatom_proto_send(k == DIATOM_MSG_SAVE ? "ERROR\tcode=save_failed\tmsg=%s"
				                                       : "ERROR\tcode=state_rejected\tmsg=%s", m.path);
			continue;
		}

		switch (k) {
		case DIATOM_MSG_RESUMING:
			/* The launcher has let the display go, its last frame the paused
			 * one: what comes before RESUME (a state loaded, a reset) is
			 * this resume's load, and gets its picture if it is still going
			 * at the hold */
			diatom_loading_begin(m.loading, m.load_hold > 0 ? (unsigned)m.load_hold : 0,
			                     m.load_in > 0 ? (unsigned)m.load_in : 0,
			                     g_caps.surface_w, g_caps.surface_h, LOADPIC_RESUME);
			break;
		case DIATOM_MSG_RESUME:
			/* Its loading picture stops before the game's next frame */
			diatom_loading_end();
			/* The launcher had the display and therefore owned the levels;
			 * it may have moved either while its menu was up. Re-read rather
			 * than step from a cached value nobody is at. */
			diatom_levels_invalidate();
			levels_forget();
			/* The clocks too: the caller says the game's level next, and it
			 * is written, whatever the launcher left the ceilings at */
			diatom_port_power_invalidate();
			/* And whatever was pressed in it is the launcher's, already
			 * acted on: dropped here, not read back on the next poll. */
			diatom_port_input_reset();
			/* The menu was time somebody spent pressing buttons, on a pad
			 * this loop could not see. Counting it as idle is the opposite of
			 * what happened. */
			idle_restart();
			diatom_rumble_hold(false);
			rec_goes_on();
			diatom_proto_send("RUNNING");
			g_shown_owed = true;
			return true;
		case DIATOM_MSG_STOP:
			load_refused();
			return false;
		case DIATOM_MSG_QUIT:
			load_refused();
			g_quit_requested = true;
			return false;
		/* The lid's sleep can come with the menu open: write the battery save
		 * now and answer only when it is on the card, as the running loop
		 * does. */
		case DIATOM_MSG_FLUSH:
			diatom_proto_send(diatom_save_flush_force() ? "FLUSHED" : "ERROR\tcode=flush_failed");
			break;
		case DIATOM_MSG_HANGUP:
			diatom_loading_end();
			if (g_pair) return false;
			/* The launcher died while holding the menu open. Resuming is the
			 * kinder failure: the alternative strands the player in a paused
			 * game with nothing left to talk to. */
			diatom_port_log(DIATOM_LOG_WARN,
			                "launcher vanished during menu; resuming the game");
			rec_goes_on();
			return true;
		/* MENU over the other one's pause in a match: this one is paused by
		 * its own player from here, and says so, until RESUME. */
		case DIATOM_MSG_PAUSE:
			if (!g_match_held) break;
			g_match_held = false;
			diatom_proto_watch_fd(-1);
			if (g_match_on) diatom_match_pause(true);
			if (g_core->link_pause) g_core->link_pause(true);
			break;
		/* The game's verbs and the whole state plane, by falling through
		 * rather than by a list. This enumerated five of the seven, so
		 * DISPLAY and SETDISPLAY sent from an open menu parsed correctly,
		 * reached here, and were dropped with no reply and no log line -
		 * silence indistinguishable from the launcher never having sent them.
		 * Display mode was then the one state-plane setting unreachable at
		 * the one moment a launcher has a menu open to reach it from, which
		 * the state plane's design says it must not be.
		 *
		 * The running loop always dispatched this way and so could not go
		 * stale; a hand-kept list here would go stale again the next time
		 * something joins the plane. game_msg returns false for anything it
		 * does not own, so this discards exactly what the old default
		 * discarded. */
		default:
			game_msg(&m);
			break;
		}
	}

	/* Terminated while paused. False means "do not resume", and the caller's
	 * loop then ends the session the same way STOP does - which is the right
	 * reading of a termination arriving with the menu open. */
	load_refused();
	return false;
}

/* The menu, with the states as the menu's (g_paused), and a quick save still
 * on its thread finished and said first: SAVED before PAUSED, so the launcher
 * hears it while it is still listening to the game. */
static bool menu_pause(const diatom_session *sn)
{
	bool resumed;

	bg_report(true, true);
	g_paused = true;
	/* A menu on one linked handheld pauses both games (DESIGN.md 11.72):
	 * Gambatte tells the other one's core, which holds its game (link_hold
	 * there) until this one goes on. Not where this one waits for the other
	 * one's game to be on the link: that one has to run for it */
	if (g_core->link_pause && !g_match_held) g_core->link_pause(true);
	/* The two games of a match need each other's pads, so a menu on one
	 * holds the other; it is told, to say why (match_turn there) */
	if (g_match_on && !g_match_held) diatom_match_pause(true);
	resumed = menu_pause_inner(sn, false, -1);
	if (resumed && g_core->link_pause) g_core->link_pause(false);
	diatom_proto_watch_fd(-1);
	link_look();
	if (resumed && g_match_on && !g_match_held) diatom_match_pause(false);
	g_match_held = false;
	g_paused = false;
	return resumed;
}

/* The Link Cable's hold: the other handheld's game paused (its menu, its
 * lock) while this one's waits on the link, and its Gambatte said so
 * (HOLD, mk/patches/gambatte-link.patch). The core asks for this from
 * inside its frame (DIATOM_ENV_LINK_HOLD), the frame half run: the game is
 * paused as for the menu, PAUSED for=link, the launcher saying why over
 * it, until the link's socket `fd` has something to read (the other one's
 * GO, or the link's end: a lost link is cut, src/zypernet/launcher/session.c)
 * and the launcher hands the display back. 1 then; 0 when the launcher ended the game
 * meanwhile (Quit, POWER); -1 with no launcher, or a menu already open
 * (the core waits in its read). The frame loop counts the time as a
 * pause's (g_link_held_us).
 *
 * `lost` (DIATOM_ENV_LINK_LOST, no socket): the other one's game went (the
 * cable out, its game ended, the link lost), and the core holds this one
 * rather than give it 0xFF, inside its frame or before it. PAUSED
 * for=linklost: the launcher asks the player what next, says SETLINK for the
 * answer (Link Again's new connection, or none for Keep Playing) and hands the
 * display back, or ends the game (Quit). 1, 0 and -1 as above (the game goes
 * on alone on -1).
 *
 * And a transfer with no answer yet (DIATOM_ENV_LINK_WAIT) is no hold: noted,
 * and the frame loop has it (link_waits). */
static int link_hold(int fd, diatom_link_why why)
{
	const uint64_t t0 = diatom_port_now_us();
	const bool lost = why == DIATOM_LINK_GONE;
	bool resumed;

	if (why == DIATOM_LINK_WAITS) {
		g_link_wait_fd = fd;
		return fd < 0 ? -1 : 1;
	}
	if (!g_hold_sn || g_paused || (!lost && fd < 0) || !diatom_proto_connected()) return -1;
	printf("diatom: %s: holding this one\n", lost ? "the other game went" : "the other game paused");
	diatom_port_fast_clock(false, false);
	diatom_port_power(DIATOM_POWER_FULL);
	bg_report(true, true);
	g_paused = true;
	snprintf(g_pause_for, sizeof g_pause_for, "%s", lost ? "linklost" : "link");
	resumed = menu_pause_inner(g_hold_sn, true, lost ? -1 : fd);
	diatom_proto_watch_fd(-1);
	g_paused = false;
	g_link_held_us += diatom_port_now_us() - t0;
	if (!resumed) g_link_hold_stop = true;
	printf("diatom: the link hold ends after %.1f s (%s)\n",
	       (double)(diatom_port_now_us() - t0) / 1e6, resumed ? "the game goes on" : "the game ends");
	return resumed ? 1 : 0;
}

/* One game, start to finish. Extracted so the protocol loop can run it
 * repeatedly in a process that never exits - which is what makes a warm
 * launch ~35 ms instead of ~700 ms, measured. Standalone mode calls it once.
 *
 * Returns 0 on a clean run, or a non-zero code that main turns into an exit
 * status or an ERROR message depending on how Diatom was started. */

/* ---- the state plane -------------------------------------------------- */

static const char *const level_kind_name[DIATOM_LEVEL_COUNT] = {
	"volume", "brightness"
};
static int g_last_index[DIATOM_LEVEL_COUNT];
static int g_last_count[DIATOM_LEVEL_COUNT];
static int g_last_boost[DIATOM_LEVEL_COUNT];

static void levels_forget(void)
{
	int k;
	for (k = 0; k < DIATOM_LEVEL_COUNT; k++)
		g_last_index[k] = g_last_count[k] = g_last_boost[k] = -1;
}

/* With the boost's cells past the top (levels.h), boost=0 when it is closed:
 * a field more on the line, which a launcher from before it skips */
static void level_emit(int k, int idx, int cnt)
{
	const int boost = diatom_levels_boost((diatom_level_kind)k);

	g_last_index[k] = idx;
	g_last_count[k] = cnt;
	g_last_boost[k] = boost;
	diatom_proto_send("LEVEL\tkind=%s\tindex=%d\tcount=%d\tboost=%d",
	                  level_kind_name[k], idx, cnt, boost);
}

/* Polled with the input bitfield and emitted on change. The port cannot send
 * anything itself - it must not know the protocol exists - so this is the
 * whole path by which a volume press during a game reaches a launcher that is
 * not drawing and cannot see it. */
static void levels_tick(void)
{
	int k, idx, cnt;

	if (!diatom_proto_connected()) return;
	for (k = 0; k < DIATOM_LEVEL_COUNT; k++) {
		if (!diatom_levels_get((diatom_level_kind)k, &idx, &cnt)) continue;
		if (idx == g_last_index[k] && cnt == g_last_count[k] &&
		    diatom_levels_boost((diatom_level_kind)k) == g_last_boost[k]) continue;
		level_emit(k, idx, cnt);
	}
}

/* Did any level change since the last call? Separate from levels_tick, which
 * runs only with a launcher connected: the MENU chord it serves matters
 * standalone too, where MENU's release ends the session. A level key acted on
 * at all counts: with the boost past the top a press there moves no level -
 * it charges the boost, or fills a cell - and was the chord all the same. */
static bool levels_moved(void)
{
	static int seen[DIATOM_LEVEL_COUNT] = { -1, -1 };
	static unsigned presses;
	bool moved = diatom_levels_presses() != presses;
	int k, idx, cnt;

	presses = diatom_levels_presses();
	for (k = 0; k < DIATOM_LEVEL_COUNT; k++) {
		if (!diatom_levels_get((diatom_level_kind)k, &idx, &cnt)) continue;
		if (seen[k] >= 0 && idx != seen[k]) moved = true;
		seen[k] = idx;
	}
	return moved;
}

static void levels_emit_all(void)
{
	int k, idx, cnt, n = 0;

	for (k = 0; k < DIATOM_LEVEL_COUNT; k++)
		if (diatom_levels_get((diatom_level_kind)k, &idx, &cnt)) n++;

	/* count=0 is the answer on a port with no level control of its own, and
	 * says "expect no events" instead of leaving it to be inferred. */
	diatom_proto_send("LEVELS\tcount=%d", n);
	for (k = 0; k < DIATOM_LEVEL_COUNT; k++)
		if (diatom_levels_get((diatom_level_kind)k, &idx, &cnt))
			level_emit(k, idx, cnt);
}

/* ---- audio output ------------------------------------------------------- */

/* What was last reported, so a change can be told from a restatement. Empty is
 * a real value here - the default device - so `said` carries "reported at all"
 * rather than overloading the empty string with it. */
static char g_audio_said[128];
static bool g_audio_ever;

/* Restated on the next tick rather than assumed to be still known. Called at
 * game start beside levels_forget, for the same reason: a launcher that has
 * just connected, or just launched, should be told where sound is going
 * without having to ask. Unlike the levels there is no invalidate to pair with
 * it - the port's sink can only be moved through SETAUDIO, which Diatom
 * handles itself, so it cannot change behind this process's back. */
static void audio_forget(void)
{
	g_audio_ever = false;
	g_audio_said[0] = '\0';
}

static void audio_emit(void)
{
	char dev[128];

	diatom_port_audio_get(dev, sizeof dev);
	snprintf(g_audio_said, sizeof g_audio_said, "%s", dev);
	g_audio_ever = true;
	diatom_proto_send("AUDIO\tdevice=%s", dev);
}

/* Polled beside the levels, and for the identical reason: the port cannot send
 * anything itself, so this is the whole path by which a sink that died under
 * it - a headset switched off mid-game - reaches a launcher that is not
 * drawing and cannot see it. */
static void audio_tick(void)
{
	char dev[128];

	if (!diatom_proto_connected()) return;
	diatom_port_audio_get(dev, sizeof dev);
	if (g_audio_ever && !strcmp(dev, g_audio_said)) return;
	audio_emit();
}

/* No ERROR branch, deliberately. A device that will not open is not a refusal:
 * the port falls back, keeps the game running, and AUDIO then says where the
 * sound actually ended up. Answering with an error as well would describe the
 * same event twice and invite a launcher to treat it as fatal, which is the
 * behavior the fallback exists to remove. */
static void audio_set(const diatom_msg *m)
{
	char actual[128];

	diatom_port_audio_set(m->device, actual, sizeof actual);
	audio_emit();
}

/* ---- mute ----------------------------------------------------------------
 *
 * The one state on the plane this host does not own. The launcher reads a
 * hardware switch; all this side does is hold the output off and, crucially,
 * stop putting it back. See include/diatom_port.h. */
static void mute_emit(void)
{
	diatom_proto_send("MUTE\ton=%d", diatom_port_mute_get() ? 1 : 0);
}

static void mute_set(const diatom_msg *m)
{
	diatom_port_mute_set(m->on != 0);
	mute_emit();
}

/* ---- the speaker, while a TV plays the sound ------------------------------
 *
 * The launcher's word, as the mute; the port cuts the speaker by it, and
 * lets it play again by itself when the TV is gone (port/speakerquiet.h). */
static void speaker_quiet_emit(void)
{
	diatom_proto_send("SPEAKERQUIET\ton=%d", diatom_port_speaker_quiet_get() ? 1 : 0);
}

static void speaker_quiet_set(const diatom_msg *m)
{
	diatom_port_speaker_quiet_set(m->on != 0);
	speaker_quiet_emit();
}

/* ---- quiet ---------------------------------------------------------------
 *
 * The launcher decides - it knows what else is playing - and this host does
 * it, in its own stream (audio.c). Never emitted unsolicited: nothing on this
 * side ever changes it. */
static void quiet_emit(void)
{
	diatom_proto_send("QUIET\ton=%d", diatom_audio_quiet_get() ? 1 : 0);
}

static void quiet_set(const diatom_msg *m)
{
	diatom_audio_quiet(m->on != 0);
	quiet_emit();
}

/* ---- low battery ----------------------------------------------------------
 *
 * The launcher decides what counts as low and says so; the port draws the
 * disc over the game. Held across sessions like quiet, and never emitted
 * unsolicited: nothing on this side ever changes it. */
static bool g_low_battery, g_low_battery_blink;

static void low_battery_emit(void)
{
	diatom_proto_send("LOWBATTERY\ton=%d\tblink=%d", g_low_battery ? 1 : 0,
	                  g_low_battery_blink ? 1 : 0);
}

static void low_battery_set(const diatom_msg *m)
{
	g_low_battery = m->on != 0;
	g_low_battery_blink = g_low_battery && m->blink != 0;
	diatom_port_low_battery(g_low_battery, g_low_battery_blink);
	low_battery_emit();
}

/* ---- discs ---------------------------------------------------------------
 *
 * Which disc of a multi-disc game is in the tray, and changing it. The game
 * says when - "insert disc 2" on its own screen - and the player answers from
 * the launcher's menu, so the launcher asks DISC to know whether to offer the
 * row at all and sends SETDISC when it is chosen.
 *
 * The tray is the core's (env.c takes it from SET_DISK_CONTROL_*), and only a
 * game that is loaded has discs: idle, or a core with no tray, answers
 * `count=0`, which a launcher reads as "no disc row", the same as a game on
 * one disc answering `count=1`. */
static bool disc_ready(void)
{
	return g_core && g_core->game_loaded && g_core->disc_set &&
	       g_core->disc.get_num_images && g_core->disc.get_image_index;
}

static void disc_emit(void)
{
	const struct retro_disk_control_ext_callback *d;
	unsigned idx, n;
	char label[128] = "";
	bool ejected;
	size_t i;

	if (!disc_ready()) {
		diatom_proto_send("DISC	count=0");
		return;
	}
	d = &g_core->disc;
	n = d->get_num_images();
	idx = d->get_image_index();
	ejected = d->get_eject_state && d->get_eject_state();
	/* The core's own name for the disc: the file's stem for an .m3u entry,
	 * "Metal Gear Solid (USA) (Disc 1)" style, or what a PBP calls its
	 * discs. Only the EXT interface has labels; without one the launcher
	 * counts them itself. Tabs and newlines would break the line protocol. */
	if (d->get_image_label && idx < n &&
	    d->get_image_label(idx, label, sizeof label)) {
		for (i = 0; label[i]; i++)
			if (label[i] == '\t' || label[i] == '\n' || label[i] == '\r')
				label[i] = ' ';
	} else {
		label[0] = '\0';
	}
	diatom_proto_send("DISC\tindex=%u\tcount=%u\tejected=%d%s%s", idx, n,
	                  ejected ? 1 : 0, label[0] ? "\tlabel=" : "", label);
}

/* The whole swap in one message: open the tray, change the disc, close it.
 * The three steps are libretro's, and a launcher sending them one by one
 * would leave the tray open for as long as its menu took - with
 * pcsx_rearmed the game sees the lid open and then, two seconds after the
 * close, a new disc, which is what a PlayStation's own lid looked like.
 *
 * Answered with DISC either way, as SETMAP is, so the launcher always knows
 * which disc is in. A refused index changes nothing. */
static void disc_set(const diatom_msg *m)
{
	const struct retro_disk_control_ext_callback *d;
	unsigned n;
	bool ok = false;

	if (disc_ready() && g_core->disc.set_image_index) {
		d = &g_core->disc;
		n = d->get_num_images();
		if (m->index >= 0 && (unsigned)m->index < n) {
			if (d->set_eject_state) d->set_eject_state(true);
			ok = d->set_image_index((unsigned)m->index);
			/* Closed again even when the change failed, so a refusal
			 * leaves the game with a disc in rather than an open lid. */
			if (d->set_eject_state) d->set_eject_state(false);
		}
	}
	if (!ok)
		diatom_proto_send("ERROR\tcode=bad_disc\tmsg=%d", m->index);
	else {
		char msg[64];
		snprintf(msg, sizeof msg, "disc: changed to %d", m->index);
		diatom_port_log(DIATOM_LOG_INFO, msg);
		diatom_lastdisc_seen(g_core);
	}
	disc_emit();
}

/* ---- channels ------------------------------------------------------------
 *
 * Which ears hear what, for a player who hears with one. The launcher decides
 * per output and this host mixes, in its own stream (audio.c), like quiet. */
static void channels_emit(void)
{
	diatom_proto_send("CHANNELS\tmode=%s",
	                  diatom_channels_names[diatom_audio_channels_get()]);
}

static void channels_set(const diatom_msg *m)
{
	int c;

	for (c = 0; c < DIATOM_CHANNELS_COUNT; c++)
		if (!strcmp(diatom_channels_names[c], m->dmode)) break;
	/* A name it does not know changes nothing, and says so: guessing stereo
	 * for it would undo a mix the player depends on. Answered either way,
	 * as SETMAP is, so the launcher always knows what is in force. */
	if (c == DIATOM_CHANNELS_COUNT)
		diatom_proto_send("ERROR\tcode=bad_channels\tmsg=%s", m->dmode);
	else
		diatom_audio_channels((diatom_channels)c);
	channels_emit();
}

static void level_set(const diatom_msg *m)
{
	int k, idx, cnt;

	for (k = 0; k < DIATOM_LEVEL_COUNT; k++)
		if (!strcmp(level_kind_name[k], m->lkind)) break;

	if (k == DIATOM_LEVEL_COUNT || m->count <= 0 ||
	    !diatom_levels_set((diatom_level_kind)k, m->index, m->count, m->boost)) {
		diatom_proto_send("ERROR\tcode=bad_level\tmsg=%s", m->lkind);
		return;
	}
	/* Answer in OUR positions rather than echoing theirs. The launcher sent a
	 * fraction of its own ladder and needs to know which rung it landed on. */
	if (diatom_levels_get((diatom_level_kind)k, &idx, &cnt))
		level_emit(k, idx, cnt);
}

/* On-Screen Stats (ZyperOS's src/hud.h): on while the launcher's in-game
 * menu says so (SETHUD on=1), for every game until it says otherwise, as it
 * keeps the setting per player. The meter measures (emumeter.h), hud_turn
 * hands its numbers over and the port draws. */
static bool g_hud_on;

static void hud_set(const diatom_msg *m)
{
	g_hud_on = m->on != 0;
	diatom_port_hud_style(&m->hud);
}

/* mode=, filter= and strength=, SETDISPLAY's and RUN's: each into its place,
 * one left out as it was there. NULL, or the word that is none of ours, and
 * then nothing is changed: every field is validated before any is applied,
 * for the same reason SETMAP is all-or-nothing: a half-applied setting is one
 * nobody asked for and neither side believes in. */
static const char *display_read(const diatom_msg *m, int *mode, diatom_filter *filter, int *strength)
{
	int i = -1, k = -1;
	long v = -1;

	if (m->dmode[0]) {
		for (i = 0; i < diatom_mode_count; i++)
			if (!strcmp(diatom_modes[i].name, m->dmode)) break;
		if (i == diatom_mode_count) return m->dmode;
	}
	if (m->dfilter[0] && (k = diatom_filter_index(m->dfilter)) < 0) return m->dfilter;
	/* A whole number of percent, 0 to 100, and nothing after it */
	if (m->dstrength[0]) {
		char *end;

		v = strtol(m->dstrength, &end, 10);
		if (*end || end == m->dstrength || v < 0 || v > 100) return m->dstrength;
	}
	if (i >= 0) *mode = i;
	if (k >= 0) *filter = diatom_filters[k].filter;
	if (v >= 0) *strength = (int)v;
	return NULL;
}

static void display_set(const diatom_msg *m)
{
	int mode = g_mode, strength = g_strength;
	diatom_filter filter = g_filter;
	const char *bad = display_read(m, &mode, &filter, &strength);

	if (bad) {
		diatom_proto_send("ERROR\tcode=bad_display\tmsg=%s", bad);
		return;
	}
	set_strength(strength);
	apply_display(mode, filter);
}

/* Once a window (emumeter.h: half a second of the game's time, the menu's
 * left out): the pictures the core made a second, and the frames it emulated
 * against the game's own rate, from the same counters px2-perf reads in the
 * now file (now.h), so the two say the same; to the port twice a second.
 * Speed is the emulation's, so a game that draws 30 pictures a second at
 * full speed reads 30 fps and 1.00x. Off, one test. A new game hides the
 * last game's numbers until it has a window of its own. */
static bool g_hud_shown;

static void hud_hide(void)
{
	if (g_hud_shown) diatom_port_hud(false, 0, -1);
	g_hud_shown = false;
}

static void hud_turn(const emumeter *m, bool closed)
{
	if (!g_hud_on) {
		hud_hide();
		return;
	}
	/* The window just closed; or, with the overlay just turned on, the last */
	if (!closed && (g_hud_shown || !m->have)) return;
	diatom_port_hud(true, m->pic_fps, m->speed);
	g_hud_shown = true;
}

/* ---- two screens ---------------------------------------------------------
 *
 * The layout is the launcher's to choose and Diatom's to apply, as the display
 * mode is: SETSCREENS writes it, SCREENS reads it, and both answer with the
 * whole state, `dual=` saying whether this game is one it applies to. The
 * stylus is the player's, toggled in the game with R2, so STYLUS is also sent
 * unsolicited on every change; the launcher's menu reads it to say On or Off. */
/* Paused, the launcher's menu is drawn over the preview in DISPLAY's rect:
 * a new layout is a new picture there as well as a new rect, so it is written
 * again and said, between the DISPLAY that apply_display sent and the
 * SCREENS or STYLUS that closes the answer. */
static void repreview(void)
{
	if (g_paused_preview && write_preview(g_paused_preview))
		diatom_proto_send("PREVIEW\tpath=%s", g_paused_preview);
}

static void screens_emit(void)
{
	diatom_proto_send("SCREENS\tlayout=%s\tswap=%d\tdual=%d",
	                  scr_layout_names[g_layout], g_swap ? 1 : 0, g_dual ? 1 : 0);
}

static void screens_set(const diatom_msg *m)
{
	int l = g_layout;

	if (m->layout[0] && (l = scr_layout_index(m->layout)) < 0) {
		diatom_proto_send("ERROR\tcode=bad_screens\tmsg=%s", m->layout);
		return;
	}
	if (m->swap[0] && strcmp(m->swap, "0") && strcmp(m->swap, "1")) {
		diatom_proto_send("ERROR\tcode=bad_screens\tmsg=swap=%s", m->swap);
		return;
	}
	/* Both checked before either applies, as SETDISPLAY does. */
	g_layout = (scr_layout)l;
	if (m->swap[0]) g_swap = m->swap[0] == '1';
	if (g_dual) {
		apply_display(g_mode, g_filter);
		repreview();
	}
	screens_emit();
}

/* A button the map gives Stick On/Off (`r2:stick`, the PSP's R2 by
 * default) turned the d-pad into the left stick or back. "STICK\ton=1"
 * while it is the stick, sent at every turn, so the launcher says it over
 * the game and keeps it for the game. Additive: an old launcher ignores the
 * line, and an old Diatom refuses a map with `stick` in it and leaves the
 * d-pad the d-pad. */
static void stick_emit(bool on)
{
	printf("diatom: the d-pad is the %s\n", on ? "left stick" : "d-pad");
	fflush(stdout);
	if (diatom_proto_connected())
		diatom_proto_send("STICK\ton=%d", on ? 1 : 0);
}

/* Sets how the d-pad is the stick, from a RUN's stick= or a SETSTICK's mode=
 * (plain, dpad, toggle, toggle-stick, dpad-pad, plain-pad, off). False, and
 * nothing touched, for a name it does not know. `say` sends STICK on=1 when
 * the d-pad is now the stick and on=0 when it is the d-pad (the SELECT
 * rule's dpad counts as the stick, as it is until SELECT says otherwise).
 * Toggle has no SELECT rule; plain is the toggle's stick side, and the d-pad
 * stays the joypad's d-pad as well, so a PlayStation game whose DualShock
 * stays digital still moves. What turns the side is a button the map gives
 * the stick (stick_keys), in every mode; dpad-pad and plain-pad are dpad
 * and plain starting on the d-pad's side, for a game whose D-pad as Stick
 * is off and whose map gives a button the stick. */
static bool stick_set(const char *mode, bool say)
{
	bool on;

	if (!strcmp(mode, "dpad"))              { diatom_input_set_stick(true); on = true; }
	else if (!strcmp(mode, "plain"))        { diatom_input_set_stick_plain(); on = true; }
	else if (!strcmp(mode, "toggle"))       { diatom_input_set_stick_toggle(false); on = false; }
	else if (!strcmp(mode, "toggle-stick")) { diatom_input_set_stick_toggle(true); on = true; }
	else if (!strcmp(mode, "dpad-pad"))     { diatom_input_set_stick(true); diatom_input_stick_side(true); on = false; }
	else if (!strcmp(mode, "plain-pad"))    { diatom_input_set_stick_plain(); diatom_input_stick_side(true); on = false; }
	else if (!strcmp(mode, "off"))          { diatom_input_set_stick(false); on = false; }
	else return false;
	if (say && diatom_proto_connected())
		diatom_proto_send("STICK\ton=%d", on ? 1 : 0);
	return true;
}

static void stylus_emit(void)
{
	if (diatom_proto_connected())
		diatom_proto_send("STYLUS\ton=%d", sty_on() ? 1 : 0);
}

/* On only for a game with two screens: anywhere else there is no bottom
 * screen to touch, and the answer says so - on=0 - rather than agreeing to a
 * stylus nothing will draw. Focus and single put the touched screen first,
 * so they are laid out again. */
static void stylus_set(bool on)
{
	if (!g_dual) on = false;
	if (on != sty_on()) {
		sty_set(on);
		printf("diatom: stylus %s\n", on ? "on" : "off");
		fflush(stdout);
		if (g_dual && g_layout != SCR_STACKED) {
			apply_display(g_mode, g_filter);
			repreview();
		}
	}
	stylus_emit();
}

/* L2 in a DS game: the other screen in front (scr_switch says which, and
 * whether the stylus goes off with it). Said as the menu's rows would be:
 * SCREENS, and STYLUS when that changed too. */
static void screens_switch(void)
{
	bool was = sty_on(), sw = g_swap, on = was;

	if (!g_dual) return;
	scr_switch(g_layout, &sw, &on);
	g_swap = sw;
	if (on != was) {
		sty_set(on);
		printf("diatom: stylus %s\n", on ? "on" : "off");
	}
	apply_display(g_mode, g_filter);
	screens_emit();
	if (on != was) stylus_emit();
}

/* Guest players (guest.h), which the launcher turns on from the in-game
 * menu with its session's ID and the system's buttons and players. On only
 * while a game is loaded: the share is that game's frames, so between games
 * the answer is on=0 rather than a file nothing will draw into. Every game
 * starts with it off and ends with it off (run_session and the frame loop's
 * end). While on, the answer says what it gives, so the launcher hears what
 * Diatom made of what it sent. `id` is the session asked about: an answer is
 * its, and one that the launcher reads late is never taken for the next
 * session's. */
static void guest_emit(const char *id)
{
	if (guest_on() && !strcmp(id, guest_id()))
		diatom_proto_send("GUEST\tid=%s\ton=1\tbuttons=0x%04X\tplayers=%u",
		                  id, (unsigned)guest_buttons(), guest_players());
	else
		diatom_proto_send("GUEST\tid=%s\ton=0", id);
}

/* The device each of ports 1 to 3 has been given this game, 0 for none yet
 * (guest_ports, same_port), and port 0's, which the load gave it */
static unsigned g_port_dev[ZN_SHARE_GUESTS];
static unsigned g_port0_dev;

/* Port `port` given `device`, unless it has it already this game or the core
 * says it has no such port: true when it has it now */
static bool port_give(unsigned port, unsigned device)
{
	if (g_core->ports > 0 && (int)port >= g_core->ports) return false;
	if (g_port_dev[port - 1] == device) return true;
	g_core->set_controller_port_device(port, device);
	g_port_dev[port - 1] = device;
	return true;
}

/* Every guest's port a joypad, once a game, as RetroArch gives every port
 * one: Diatom sets port 0 alone as it loads the game, and a core may want
 * its port 1 set before it reads it. Not on a port the core says it has
 * not got. */
static void guest_ports(void)
{
	for (unsigned port = 1; port < guest_players() && port <= ZN_SHARE_GUESTS; port++) {
		if (g_port_dev[port - 1] == RETRO_DEVICE_JOYPAD) continue;
		if (port_give(port, RETRO_DEVICE_JOYPAD))
			printf("diatom: guest: port %u is a joypad\n", port);
	}
}

static void usb2_emit(void);

/* The linked core's primary audio always stays on the handheld. For the
 * second board, average each pair of stereo frames from the 65536 Hz
 * stream. Keep one unmatched frame between callbacks. */
static bool second_odd;
static int16_t second_last[2];
static void second_audio(const int16_t *p, size_t n)
{
	int16_t out[512 * 2];
	size_t used = 0;
	if (!guest_on() || diatom_audio_fast() || __atomic_load_n(&g_audio_warmup, __ATOMIC_ACQUIRE)) return;
	for (; n; n--, p += 2) {
		if (!second_odd) {
			second_last[0] = p[0];
			second_last[1] = p[1];
		} else {
			for (int j = 0; j < 2; j++)
				out[2 * used + j] = (int16_t)(((int)p[j] + second_last[j]) / 2);
			if (++used == 512) { guest_sound(out, used); used = 0; }
		}
		second_odd = !second_odd;
	}
	if (used) guest_sound(out, used);
}

/* One linked game, two live displays. Browser mode publishes board 1
 * only. A USB player has no other screen, so both go to the panel. */
static void linked_picture(void)
{
	unsigned w, h, w0, h0;
	size_t pitch, pitch0;
	if (!guest_on() && !diatom_input_usb2()) return;
	const uint8_t *right = g_core->zn_screen(1, &w, &h, &pitch);
	if (!right || !w || !h || w > 240 || h > 160 || pitch < w * 2) return;
	if (guest_on()) {
		guest_frame(right, w, h, pitch, RETRO_PIXEL_FORMAT_RGB565);
		return;
	}
	const uint8_t *left = g_core->zn_screen(0, &w0, &h0, &pitch0);
	if (!left || w != w0 || h != h0 || pitch0 < w * 2) return;
	/* A 4:3 picture with the native pixels centered in each half.
	 * No interpolation and no scaling until the port's normal present. */
	unsigned height = w * 3 / 2;
	if (height < h) return;
	static uint16_t pair[480 * 360];
	unsigned top = (height - h) / 2;
	for (unsigned y = 0; y < h; y++) {
		uint16_t *row = pair + (top + y) * 2 * w;
		memcpy(row, left + y * pitch0, w * 2);
		memcpy(row + w, right + y * pitch, w * 2);
	}
	memset(pair, 0, top * w * 4);
	memset(pair + (top + h) * 2 * w, 0, (height - top - h) * w * 4);
	diatom_on_video(pair, w * 2, height, w * 4);
}

/* An off is the named session's alone: a late one leaves the next session's
 * guest where it is */
static void guest_turn(bool on, const char *id, uint32_t buttons, long players)
{
	const bool its = guest_on() && !strcmp(id, guest_id());

	if (g_phase != PHASE_RUNNING) on = false;
	if (on && !guest_on()) guest_hardware(diatom_hw_active());
	if ((on ? !its : its) && guest_set(on, id, buttons, players)) {
		if (g_core && g_core->zn_audio) {
			second_odd = false;
			g_core->zn_audio(on ? second_audio : NULL);
			if (on) linked_picture(); /* share the paused frame too */
		}
		if (on) {
			printf("diatom: guests on, buttons 0x%04X, %u players\n",
			       (unsigned)guest_buttons(), guest_players());
			/* The guest has port 1 now: Same Buttons goes, so it does
			 * not come back by itself when the guests stop.
			 * Said by nothing: the launcher turned it off first (its
			 * SETSAME on=0, answered), so this is only one owner kept */
			if (diatom_input_usb2()) {
				diatom_input_set_usb2(false);
				printf("diatom: a USB pad is player 1: a guest has port 1\n");
				usb2_emit();
			}
			if (diatom_input_same()) {
				diatom_input_set_same(false);
				printf("diatom: same buttons off: a guest has port 1\n");
			}
			guest_ports();
		} else {
			printf("diatom: guests off\n");
		}
		fflush(stdout);
	}
	guest_emit(id);
}

/* Same Buttons (diatom.h's diatom_input_set_same), which the launcher's
 * in-game Multiplayer row turns on and off over the paused game, for this play
 * of the game only */
static void usb2_emit(void)
{
	diatom_proto_send("USB2\ton=%d", diatom_input_usb2() ? 1 : 0);
}

/* A USB pad as player 2, by the rules of Same Buttons below */
static void usb2_set(bool on)
{
	if (g_phase != PHASE_RUNNING || guest_on()) on = false;
	if (on && !diatom_input_usb2() && !port_give(1, g_port0_dev)) {
		printf("diatom: a USB pad as player 2 refused: the core has no port 1\n");
		on = false;
	}
	if (on) diatom_input_set_same(false);
	if (on != diatom_input_usb2()) {
		diatom_input_set_usb2(on);
		printf("diatom: a USB pad is player %d\n", on ? 2 : 1);
	}
	usb2_emit();
}

static void same_emit(void)
{
	diatom_proto_send("SAME\ton=%d", diatom_input_same() ? 1 : 0);
}

/* On only while a game runs, and never while a guest has port
 * 1: refused then, as SETGUEST's on=1 is between games. Port 1 is given port
 * 0's device first, as the load gave port 0, so the core reads the same
 * controller there (the PlayStation's DualShock, not only a pad); a core
 * that says it has no port 1 cannot have it. */
static void same_set(bool on)
{
	if (g_phase != PHASE_RUNNING || guest_on() || (g_core && g_core->zn_screen)) on = false;
	if (on && !diatom_input_same() && !port_give(1, g_port0_dev)) {
		printf("diatom: same buttons refused: the core has no port 1\n");
		on = false;
	}
	/* The last asked for has port 1 */
	if (on) diatom_input_set_usb2(false);
	if (on != diatom_input_same()) {
		diatom_input_set_same(on);
		printf("diatom: same buttons %s\n", on ? "on, port 1 is port 0" : "off");
		fflush(stdout);
	}
	same_emit();
}

/* Socket mode's premap, on its own thread. A signal may land on this thread
 * too, which the wake pipe above already allows for.
 *
 * It waits for the launcher's PREMAP, which says it has drawn its first
 * frame. Mapped the moment Diatom listened, the cores were read from the card
 * at the same moment as the launcher's GPU libraries and firmware, and the
 * launcher's video setup took 510-630 ms instead of 260: its first frame came
 * about 0.4 s later on most boots of the TrimUI Brick (measured 2026-10-18,
 * six cold boots, and three with the mapping moved after the first frame: all
 * fast). A RUN meanwhile maps its own core, as a RUN always could.
 *
 * PREMAP names the cores (cores=, the systems on the launcher's home: core.c's
 * diatom_core_premap says why), and the launcher says it again when its home
 * gains a system, after a rescan or Home Systems, and to a Diatom that is new
 * since it last said it. So the thread waits for each, maps what it names
 * that is not open yet, and waits again; a list that comes while it maps
 * takes the place of the one it was mapping, from its next core on. Nothing
 * is mapped without a PREMAP: until 2026-12-03 the folder's every core was,
 * five seconds into a launcher that never said, and a launcher that does not
 * say has named nothing. A condition, not naps: it waits on no clock at all,
 * so the wall clock's jumps (a Brick boots into 2076 and NTP puts it back
 * fifty years) cannot reach it. */
static const char     *g_cores_dir;
static pthread_mutex_t g_premap_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_premap_cv = PTHREAD_COND_INITIALIZER;
static char            g_premap_want[sizeof ((diatom_msg *)0)->cores];
static unsigned        g_premap_ver;      /* each PREMAP's, from 1 */
static bool            g_premap_thread;   /* else PREMAP maps in line */

static bool premap_superseded(void *seen)
{
	bool newer;

	pthread_mutex_lock(&g_premap_mx);
	newer = g_premap_ver != *(unsigned *)seen;
	pthread_mutex_unlock(&g_premap_mx);
	return newer;
}

/* One list mapped, and said in the log; `seen` the list's version on the
 * thread (a newer one stops it), NULL in line */
static void premap_run(const char *list, unsigned *seen)
{
	int had, absent, n, named = 0;
	const char *p;

	for (p = list; *p; ) {
		size_t len = strcspn(p, ",");

		named += len > 0;
		p += len;
		if (*p) p++;
	}
	n = diatom_core_premap(g_cores_dir, list, &had, &absent, seen ? premap_superseded : NULL, seen);
	fprintf(stderr, "diatom: premapped %d of %d core(s) named from %s (%d open already, %d not there)%s\n",
	        n, named, g_cores_dir, had, absent, seen && premap_superseded(seen) ? ", a newer list came" : "");
}

static void *premap_cores(void *unused)
{
	unsigned seen = 0;

	(void)unused;
	for (;;) {
		char list[sizeof g_premap_want];

		pthread_mutex_lock(&g_premap_mx);
		while (g_premap_ver == seen)
			pthread_cond_wait(&g_premap_cv, &g_premap_mx);
		seen = g_premap_ver;
		memcpy(list, g_premap_want, sizeof list);
		pthread_mutex_unlock(&g_premap_mx);
		premap_run(list, &seen);
	}
	return NULL;
}

/* The launcher's list, for the thread; with no thread, mapped here */
static void premap_ask(const char *list)
{
	if (!g_cores_dir) return;
	if (!g_premap_thread) {
		premap_run(list, NULL);
		return;
	}
	pthread_mutex_lock(&g_premap_mx);
	snprintf(g_premap_want, sizeof g_premap_want, "%s", list);
	g_premap_ver++;
	pthread_cond_signal(&g_premap_cv);
	pthread_mutex_unlock(&g_premap_mx);
}

/* Shared by all three message loops. A launcher may read or write any of this
 * whenever it likes: the two moments it is drawing - menu and idle - are
 * exactly the moments Diatom is not, and it is no less valid mid-game. */
static bool state_plane_msg(const diatom_msg *m)
{
	switch (m->kind) {
	case DIATOM_MSG_INPUTS: diatom_input_emit_labels(); return true;
	case DIATOM_MSG_MAP:    diatom_input_emit_map();    return true;
	case DIATOM_MSG_SETMAP:
		if (!diatom_input_set_map(m->map))
			diatom_proto_send("ERROR\tcode=bad_map\tmsg=%s", m->map);
		/* Answered either way, so a refusal cannot leave the launcher
		 * believing a map it does not have. */
		diatom_input_emit_map();
		return true;
	case DIATOM_MSG_LEVELS:   levels_emit_all(); return true;
	case DIATOM_MSG_SETLEVEL: level_set(m);      return true;
	case DIATOM_MSG_AUDIO:    audio_emit();      return true;
	case DIATOM_MSG_SETAUDIO: audio_set(m);      return true;
	case DIATOM_MSG_MUTE:     mute_emit();       return true;
	case DIATOM_MSG_SETMUTE:  mute_set(m);       return true;
	case DIATOM_MSG_SPEAKERQUIET:    speaker_quiet_emit(); return true;
	case DIATOM_MSG_SETSPEAKERQUIET: speaker_quiet_set(m); return true;
	case DIATOM_MSG_QUIET:    quiet_emit();      return true;
	case DIATOM_MSG_SETQUIET: quiet_set(m);      return true;
	case DIATOM_MSG_LOWBATTERY:    low_battery_emit(); return true;
	case DIATOM_MSG_SETLOWBATTERY: low_battery_set(m); return true;
	case DIATOM_MSG_SETPOWERHOLD:
		diatom_port_power_hold(m->on != 0, m->count > 0 ? (unsigned)m->count : 0,
		                       m->index > 0 ? (unsigned)m->index : 0, m->done != 0);
		return true;
	case DIATOM_MSG_CHANNELS:    channels_emit();  return true;
	case DIATOM_MSG_SETCHANNELS: channels_set(m);  return true;
	case DIATOM_MSG_DISC:    disc_emit();  return true;
	case DIATOM_MSG_SETDISC: disc_set(m);  return true;
	case DIATOM_MSG_SETCLIP:    return clip_msg(m);
	case DIATOM_MSG_SCREENS:    screens_emit();      return true;
	case DIATOM_MSG_SETSCREENS: screens_set(m);      return true;
	case DIATOM_MSG_STYLUS:     stylus_emit();       return true;
	case DIATOM_MSG_SETSTYLUS:  stylus_set(m->on);   return true;
	case DIATOM_MSG_SETSTICK:
		if (!stick_set(m->dmode, true))
			diatom_proto_send("ERROR\tcode=bad_stick\tmsg=%s", m->dmode);
		return true;
	case DIATOM_MSG_SETLSTICK:  diatom_input_set_lstick(!strcmp(m->lstick, "dpad")); return true;
	case DIATOM_MSG_SETMENU:    menu_button_live(m->menu, m->menumark); return true;
	case DIATOM_MSG_SETHOTKEYS:
		ffspeed_set(m->ffspeed);
		g_ff_mute = m->ffmute;
		speeds_set(m->rewind, m->slow, m->vhs, m->alone);
		g_rewsave = m->rewsave;
		hotkeys_set(m->hotkeys, true);
		return true;
	case DIATOM_MSG_SETFFWD:    g_ffwd_set = !g_temporary && m->on != 0; return true;
	case DIATOM_MSG_SETSCREEN:  diatom_port_screen_again(); return true;
	case DIATOM_MSG_GUEST:    guest_emit(guest_id()); return true;
	case DIATOM_MSG_SETGUEST: guest_turn(m->on, m->id, m->buttons, m->players); return true;
	case DIATOM_MSG_SAME:       same_emit();         return true;
	case DIATOM_MSG_SETSAME:    same_set(m->on != 0); return true;
	case DIATOM_MSG_USB2:       usb2_emit();         return true;
	case DIATOM_MSG_SETUSB2:    usb2_set(m->on != 0); return true;
	case DIATOM_MSG_PREMAP:
		/* The launcher has drawn: the cores it names and the sound device,
		 * which both waited so as not to compete with its start. Said again
		 * when its home gains a system: the audio start is a no-op then. */
		premap_ask(m->cores);
		diatom_port_audio_start();
		return true;
	case DIATOM_MSG_SPEED:    speed_emit();      return true;
	case DIATOM_MSG_DISPLAY:
		/* apply_display is what emits, so ask it to restate the current one
		 * rather than growing a second path that could disagree with it. */
		apply_display(g_mode, g_filter);
		return true;
	case DIATOM_MSG_SETDISPLAY: display_set(m); return true;
	case DIATOM_MSG_SETHUD:     hud_set(m); return true;
	case DIATOM_MSG_SETRUMBLE:  diatom_env_rumble_level(m->rumble); return true;
	case DIATOM_MSG_SETEQ:
		if (!diatom_audio_eq(m->bands))
			diatom_proto_send("ERROR\tcode=bad_eq\tmsg=%s", m->bands);
		return true;
	case DIATOM_MSG_SETPOP:
		if (!diatom_audio_pop_file(m->path))
			diatom_proto_send("ERROR\tcode=bad_pop\tmsg=%s", m->path);
		return true;
	case DIATOM_MSG_SETREC:
		if (m->recend) rec_ended_by_launcher();
		if (m->recbegin) g_rec_owed = true;
		if (m->recwhole >= 0) {
			rec_whole_set(m->recwhole, m->recms);
			rec_whole_pill();
		}
		if (m->path[0]) rec_words(m->path, m->recagain);
		return true;
	case DIATOM_MSG_OVERLAY:
		/* Not on the state plane's query/write shape, because there is no
		 * state to query: it is a thing that happens and then stops. The
		 * launcher is told whether the image was usable, and nothing else. */
		diatom_proto_send(show_overlay(m->path, (unsigned)m->count)
		                  ? "OVERLAID" : "ERROR\tcode=bad_overlay\tmsg=%s",
		                  m->path);
		return true;
	case DIATOM_MSG_SETBORDER: {
		bool had = g_border_rect_on, ok;
		diatom_rect was = g_border_rect;

		ok = border_set(m);
		diatom_proto_send(ok ? "BORDER\tok=1" : "ERROR\tcode=bad_border\tmsg=%s", m->path);
		/* A window came, went or moved: the game's rect again, said */
		if (had != g_border_rect_on || (had && memcmp(&was, &g_border_rect, sizeof was) != 0))
			apply_display(g_mode, g_filter);
		return true;
	}
	case DIATOM_MSG_CHEEVOS: diatom_cheevos_emit(); return true;
	case DIATOM_MSG_SETCHEATS:
		/* A switch in the in-game menu: the codes on from now. A file
		 * that will not read changes nothing, and says so. */
		if (diatom_cheats_read(m->path) < 0) {
			diatom_proto_send("ERROR\tcode=bad_cheats\tmsg=%s", m->path);
			return true;
		}
		diatom_cheats_apply(g_core);
		diatom_proto_send("CHEATS\tcount=%d", diatom_cheats_count());
		return true;
	case DIATOM_MSG_SETCHEEVOS:
		/* A set that arrives late is another game's here: a clip, and the
		 * game played on from one, earn nothing */
		if (g_clip_game) {
			printf("diatom: clip: no achievements are watched in one\n");
			diatom_cheevos_emit();
			return true;
		}
		if (m->console) diatom_cheevos_set_console((unsigned)m->console);
		diatom_cheevos_load(m->path);
		diatom_cheevos_emit();
		return true;
	default: return false;
	}
}

/* What a launcher may send while a game is loaded, paused in the menu or
 * running, besides what each of those two loops handles itself: the verbs that
 * act on the game, then the whole state plane. One place, so the menu and the
 * frame loop answer them with the same lines. The idle loop has no game for
 * the first five and does not come here: it answers OPTIONS and SETOPT itself
 * and the state plane through state_plane_msg. False for anything neither
 * owns. */
/* ---- states while the game runs ------------------------------------------
 *
 * With the menu open, SAVE and LOAD are the menu's: written and read at once,
 * as they always were, while nothing is drawn. Outside it they are the quick
 * slot's - SELECT+R1 and SELECT+L1 ask the launcher, which knows the slot,
 * and it sends them while the game runs - and the card's half goes to a
 * thread (diatom_state_save_bg) so the game keeps its frames. Either way the
 * answer is SAVED or LOADED, or the ERROR the menu's would get. g_paused is
 * the menu's being open (menu_pause). */

/* A game's own save the card did not take (diatom_save_failed), said to the
 * launcher, which tells the player: over the game, or on the shelf when the
 * game has `ended`. A code of its own: save_failed is a state's, answered to
 * the SAVE that asked for it. */
static void save_report(bool ended)
{
	const char *path = diatom_save_failed();

	if (path) diatom_proto_send("ERROR\tcode=srm_failed\tended=%d\tmsg=%s", ended ? 1 : 0, path);
}

/* Undo Load's state, asked for just before a load, was not written. A game
 * whose records go back with its state (procstate.h) then keeps what it has:
 * the load would put older records over the only copy of the newer ones. */
static bool g_undo_lost;

static void say_saved(const char *path, bool ok)
{
	static const char undo[] = ".undo.state";
	size_t n = strlen(path), k = sizeof undo - 1;

	if (n > k && !strcmp(path + n - k, undo)) g_undo_lost = !ok;
	rewsave_give(path, ok, false);
	diatom_proto_send(ok ? "SAVED\tpath=%s" : "ERROR\tcode=save_failed\tmsg=%s", path);
}

/* A job that ended, said: `wait` for one in flight, and `apply` a load to the
 * game - not to one that is ending, which takes no state. */
static void bg_report(bool wait, bool apply)
{
	char path[1024];
	bool ok;

	switch (diatom_state_bg_poll(g_core, wait, apply, path, sizeof path, &ok)) {
	case DIATOM_BG_SAVE:
		say_saved(path, ok);
		break;
	case DIATOM_BG_LOAD:
		if (apply && ok) diatom_rumble_forget();
		if (apply && ok) autorate_moved();
		if (apply && ok) tape_cut(RW_LOAD);
		/* A state may carry the core's codes away: handed again */
		if (apply && ok) diatom_cheats_apply(g_core);
		if (apply)
			diatom_proto_send(ok ? "LOADED\tpath=%s" : "ERROR\tcode=state_rejected\tmsg=%s",
			                  path);
		break;
	default:
		break;
	}
}

/* SETLINK: the connection with the other handheld's game, for the core, or
 * none. Without a game, or on a core without a cable of its own, there is none
 * and it is closed here. */
static void link_turn(bool on)
{
	const int fd = diatom_proto_take_fd();
	const bool can = on && fd >= 0 && g_hold_sn && g_core && g_core->link_use;

	rw_cut();
	link_look();
	g_link_wait_us = 0;
	if (can) g_core->link_use(fd);
	else {
		if (fd >= 0) close(fd);
		if (g_link_on) g_core->link_use(-1);
	}
	g_link_on = can;
	printf("diatom: the Link Cable is %s\n", can ? "in" : "out");
	diatom_proto_send("LINK\ton=%d", can);
}

static bool game_msg(const diatom_msg *m)
{
	if (g_pair && (m->kind == DIATOM_MSG_RESET || m->kind == DIATOM_MSG_SETGUEST ||
	    m->kind == DIATOM_MSG_SETUSB2 || m->kind == DIATOM_MSG_SETSAME)) {
		diatom_proto_send("ERROR\tcode=%s", g_radio ? "radio" : "match");
		return true;
	}
	if (g_temporary && (m->kind == DIATOM_MSG_SAVE || m->kind == DIATOM_MSG_LOAD ||
	    m->kind == DIATOM_MSG_SETCHEATS || m->kind == DIATOM_MSG_SETCHEEVOS ||
	    m->kind == DIATOM_MSG_SETOPT || m->kind == DIATOM_MSG_SETHOTKEYS ||
	    m->kind == DIATOM_MSG_SETREC)) {
		diatom_proto_send("ERROR\tcode=temporary");
		return true;
	}
	switch (m->kind) {
	/* Also honored while running, not only from the menu. Slot CHOICE belongs
	 * in the launcher's menu, but nothing about that requires the game to be
	 * paused to write a state. `preview=` writes the frame beside it, which
	 * the menu does itself from the pause's picture. */
	case DIATOM_MSG_SAVE:
		if (g_clip_game) {
			printf("diatom: clip: no state is written from one\n");
			say_saved(m->path, false);
			return true;
		}
		bg_report(true, true);
		tape_saved(m->path);
		rewsave_take(m->path);
		if (!g_paused) {
			diatom_pic pic = { 0 };

			if (m->preview[0]) pic_take(m->preview, &pic);
			if (!diatom_state_save_bg(g_core, m->path, m->preview, &pic))
				say_saved(m->path, false);
			return true;
		}
		if (diatom_state_save(g_core, m->path)) {
			diatom_pic pic;

			if (m->preview[0] && pic_take(m->preview, &pic)) diatom_pic_write(m->preview, &pic);
			say_saved(m->path, true);
		} else {
			say_saved(m->path, false);
		}
		return true;
	case DIATOM_MSG_LOAD:
		bg_report(true, true);
		if (g_undo_lost && diatom_state_has_records(g_core)) {
			g_undo_lost = false;
			fprintf(stderr, "diatom: state: no load of %s, Undo Load's state was not written\n", m->path);
			diatom_proto_send("ERROR\tcode=state_rejected\tmsg=%s", m->path);
			return true;
		}
		g_undo_lost = false;
		if (!g_paused) {
			if (!diatom_state_load_bg(g_core, m->path))
				diatom_proto_send("ERROR\tcode=state_rejected\tmsg=%s", m->path);
			return true;
		}
		if (diatom_state_load(g_core, m->path)) {
			diatom_rumble_forget();
			autorate_moved();
			tape_cut(RW_LOAD);
			diatom_cheats_apply(g_core);
			diatom_lastdisc_seen(g_core);    /* the state's own disc */
			diatom_proto_send("LOADED\tpath=%s", m->path);
		} else {
			diatom_proto_send("ERROR\tcode=state_rejected\tmsg=%s", m->path);
		}
		return true;
	case DIATOM_MSG_RESET:
		/* The menu's Reset row, or a launcher's reset while the game runs.
		 * From the menu the game stays paused - the launcher still owns the
		 * display and sends RESUME when it is done. */
		g_core->reset();
		tape_cut(RW_RESET);
		/* Same reason as a state load, one step further: the game is back at
		 * the title screen and nothing in progress survived. */
		diatom_cheevos_runtime_reset();
		diatom_rumble_forget();
		autorate_moved();
		/* A core may clear its codes with the reset: handed again */
		diatom_cheats_apply(g_core);
		diatom_proto_send("RESETDONE");
		return true;
	case DIATOM_MSG_OPTIONS:
		diatom_options_ask_display();
		diatom_options_emit();
		return true;
	/* Auto Off's count (idle_note_input), here and not in the frame loop
	 * alone: a game that starts paused (start_paused) gets the launcher's
	 * SETIDLE while it is, and the menu's pause dropped one. The count
	 * starts again as the pause ends (idle_restart). */
	case DIATOM_MSG_SETIDLE:
		g_idle_after_ms = (unsigned)(m->count > 0 ? m->count : 0);
		g_idle_warn_ms = (unsigned)(m->index > 0 ? m->index : 0);
		g_idle_since_us = diatom_port_now_us();
		g_idle_said = false;
		idle_line_down();
		return true;
	case DIATOM_MSG_SETOPT:
		rw_cut();
		diatom_proto_send(diatom_options_set(m->key, m->value)
		                  ? "OPTSET\tkey=%s" : "ERROR\tcode=bad_option\tmsg=%s",
		                  m->key);
		return true;
	case DIATOM_MSG_SETLINK:
		link_turn(m->on);
		return true;
	default:
		return state_plane_msg(m);
	}
}

/* Poll once for a launcher message: 0 for empty or disconnect, -1 when stop or
 * pause stops draining further messages this turn, 1 otherwise. An OVERLAY is
 * kept in `notice`, when there is one, and not put up. */
static int step_proto_msg(bool *stop, diatom_msg *notice)
{
	diatom_msg m;

	if (!diatom_proto_active()) return 0;
	switch (diatom_proto_poll(&m, 0, true)) {
	case DIATOM_MSG_NONE:
		return 0;
	/* Only a game with another handheld ends when the launcher's pipe
	 * closes: its broker is the launcher's. Ordinary games still outlive
	 * the launcher. */
	case DIATOM_MSG_HANGUP:
		if (g_pair) *stop = true;
		return 0;
	case DIATOM_MSG_STOP:
		*stop = true;
		return -1;
	case DIATOM_MSG_QUIT:
		*stop = true;
		g_quit_requested = true;
		return -1;
	/* Consumed at the top of the next frame beside the MENU press it stands in
	 * for, not mid-frame after a frame was already presented. */
	case DIATOM_MSG_PAUSE:
		g_pause_requested = true;
		return -1;
	/* The lid's sleep: battery save flushed first so the launcher can sleep. */
	case DIATOM_MSG_FLUSH:
		diatom_proto_send(diatom_save_flush_force() ? "FLUSHED" : "ERROR\tcode=flush_failed");
		return 1;
	case DIATOM_MSG_OVERLAY:
		if (notice) {
			*notice = m;
			return 1;
		}
		/* fall through */
	default:
		game_msg(&m);
		return 1;
	}
}

/* The launcher's lines that wait already, before the first warmup frame and
 * not one a frame behind it: the button map, the levels, the mute, the border,
 * a DS game's layout. Never a wait for one: the display's mode, which the
 * first frame must have, is RUN's own, and a line that comes later is the
 * frame loop's. An OVERLAY ("2 cheats on") is kept in `notice` for the frame
 * loop's start: its time runs from when it is put up, and a Vulkan core's
 * boot is longer than that. The cheats and the second player are not for
 * here: RUN's cheats go in after this, and SETGUEST is refused before
 * RUNNING; the launcher sends both from the menu over a game. */
static void take_waiting_lines(bool *stop, diatom_msg *notice)
{
	int n;

	for (n = 0; n < 64; n++)
		if (step_proto_msg(stop, notice) <= 0) break;
}

/* A recording's pill moves over a picture that does not: whether the same
 * frame goes out again for its time and its dot, four times a second */
static bool rec_moves(bool fresh)
{
	static uint64_t shown;
	uint64_t now;
	const bool moved = g_rec_share_moved;

	/* A share's comes, goes and counts, and is still in between */
	g_rec_share_moved = false;
	/* One the display refused is put up again, over a picture that stands still too */
	if (!g_rec_pill && !moved && !(recpill_live(g_rec_share) && diatom_port_rec_refused())) return false;
	now = diatom_port_now_us();
	if (!fresh && !moved && now - shown < 250000) return false;
	shown = now;
	return true;
}

/* Other pixels than the frame's to the panel (a speed's words drawn over it,
 * the tape), the frame ours again first: the port writes one of its buffers
 * for them, and the next time that may be the one that holds the frame, moved
 * if it has to grow. A game whose picture stands still hands over no new frame
 * to take its place. */
static void present_copy(const void *px, int w, int h, size_t pitch, diatom_pixfmt fmt)
{
	frame_own();
	diatom_port_present(px, w, h, pitch, fmt, g_dst, g_filter);
}

/* One present, with the stylus cursor in it while it is on. Stamped into the
 * kept frame and taken out again straight after, because every port copies
 * the frame inside present (diatom_port.h): the cursor reaches the panel and
 * the frame kept for dupes and previews never holds it. With the cursor up the
 * frame goes out even when the core sent none new, so a cursor moved over a
 * still picture moves on the panel too. */
static void present_frame(bool fresh)
{
	static bool was_look;
	tape_look l;
	int  bpp = g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4;
	bool cur = g_dual && sty_on() && frame_px() && g_frame_w > 0;
	bool again;

	if (diatom_hw_active()) {
		if (fresh) diatom_port_present_gpu(g_frame_w, g_frame_h, g_dst, g_filter);
		return;
	}
	again = rec_moves(fresh);
	/* Fast and slow, the speed's words and the tape's look, moving over a
	 * picture that stands still too; and the picture once without them after */
	const bool looks = !cur && live_look(&l) && frame_px() && g_frame_w > 0;

	if (!looks) diatom_port_say(NULL);
	else if (!g_vhs) plain_look(&l);
	if (looks && (g_vhs || l.plain)) {
		int w, h;
		const uint32_t *px = tape_draw(frame_px(), g_frame_w, g_frame_h, g_frame_pitch, bpp, &l,
		                               diatom_port_now_us() / 1000, &w, &h);

		if (px) {
			present_copy(px, w, h, (size_t)w * 4, DIATOM_PIX_XRGB8888);
			was_look = true;
			if (fresh) border_tick();
			return;
		}
	}
	if (was_look) {
		was_look = false;
		if (!cur && !fresh && frame_own()) {
			present_copy(g_frame_buf, g_frame_w, g_frame_h, g_frame_pitch, g_policy.pixfmt);
			return;
		}
	}
	if (cur || !fresh || !g_frame_buf) {
		/* The cursor is drawn into the frame and taken out again, so the
		 * port gets a copy with it in; and a copy of a picture that stands
		 * still, for a recording's pill to move over */
		const bool pill = !cur && again && frame_own();

		if (cur && !frame_own()) return;
		if (cur) sty_stamp(g_frame_buf, g_frame_pitch, bpp, g_frame_w, g_frame_h);
		diatom_port_present((cur || pill) ? g_frame_buf : NULL,
		                    g_frame_w, g_frame_h, g_frame_pitch,
		                    g_policy.pixfmt, g_dst, g_filter);
		if (cur) sty_unstamp(g_frame_buf, g_frame_pitch, bpp);
	} else if (frame_own()) {
		g_frame_lent = diatom_port_present_swap(&g_frame_buf, &g_frame_cap,
		                                        g_frame_w, g_frame_h, g_frame_pitch,
		                                        g_policy.pixfmt, g_dst, g_filter);
		if (g_frame_lent) g_swapped_frames++;
	}
	if (fresh) border_tick();
}

/* The clock ceiling a game runs under: the system's (RUN power=), stepped
 * toward full for the rest of the game at the first sign it is short of
 * clock - a frame that starts a whole period late, a stall, sound dropped -
 * since the ceiling is there to save battery, never frames. Not again before
 * g_power_calm_us: a clock change holds the memory up for a moment, and the
 * first seconds of a game (its warmup, a state loaded) run late anyway. */
static int      g_power_level;
static uint64_t g_power_calm_us;

/* SELECT's chords (chord.h), judged at every poll the core makes
 * (diatom_env_poll_hook), so no press reaches the game before the rule has
 * seen it: what the polls of a turn asked for (acts) and the shoulders they
 * took gather here for the frame loop to act on once a turn. g_sel_live is
 * which shoulders are hotkeys in this game. The rule reads the pad as
 * chord_view gives it, a hotkey tapped between two polls under a held SELECT
 * in it: g_sel_was is the last view, g_sel_pad the last pad as it was. */
static chord    g_sel;
static uint32_t g_sel_was, g_sel_pad, g_sel_live, g_sel_took;
static unsigned g_sel_acts;
/* MENU's chords (chord.h, mchord), judged at the same polls: the acts they
 * made for the frame loop, and their keys as the launcher said them */
static mchord   g_mc;
static unsigned g_mc_acts;
/* RUN menu=select, the MENU Button's SELECT held (chord.h): how long, 0 for
 * none; a chord taken under the hold's MENU, so the menu stays shut as it
 * is let go; and whether the hold was MENU at the last poll */
static unsigned g_sel_menu_ms;
static bool     g_sel_mc, g_sel_held_was;
/* The level keys' presses as the hold became MENU: one under it (MENU+VOL,
 * the backlight) made it a chord too */
static unsigned g_sel_presses;
/* Whether the core had a microphone open at the last poll (src/mic.h): the
 * Microphone's key is a hotkey only while it does */
static bool     g_sel_mic;

static void sel_live_update(void);

/* The hold on the settings pill (diatom_port_menu_hold), as the launcher
 * shows it on its screens: up from SELECT's press while it waits alone,
 * filling over g_sel_menu_ms, and full while the hold is MENU with no chord
 * under it, its check coming and the motor's tap (diatom_levels_buzz, the
 * arm-tap's 40 ms) as it is; down at once when SELECT is let go, a button
 * makes it a chord, a chord takes the hold's MENU, or the menu opens.
 * g_menu_mark is MENU's key as the launcher writes it (RUN menumark=). */
static bool     g_sel_pill;
static char     g_menu_mark[8];

/* Every hold pill taps the motor as it is full (osdbar.h's osdbar_hold_tap,
 * the launcher's and portkeys' one rule), asked here as each hold this side
 * judges is shown, `held` ms of `total`: SELECT's as MENU (sel_pill) and
 * MENU+START's (home_pill); the port draws the check or the solid house on
 * its own clock. POWER's hold over a game is the launcher's: it judges it
 * and taps as it is full, before it stops the game, so Diatom draws that
 * one and taps none, and the tap is felt once and whole. */
static int      g_hold_tapped;

static void hold_tap(int kind, uint64_t held, unsigned total)
{
	const int lit = osdbar_hold_lit(held > UINT32_MAX ? UINT32_MAX : (uint32_t)held, total);

	if (osdbar_hold_tap(kind, lit, OSDBAR_HOLD_STEPS, &g_hold_tapped)) diatom_levels_buzz();
}

static void sel_pill(const chord_out *o)
{
	const bool chorded = g_sel_mc || diatom_levels_presses() != g_sel_presses;
	const bool show = o->menu_wait || (o->menu_held && !chorded);
	const uint64_t now = diatom_port_now_us() / 1000;

	/* The hold done, SELECT now MENU: the motor's tap, once (hold_tap) */
	if (show) hold_tap(OSDBAR_MENU, o->menu_held ? g_sel_menu_ms : now - g_sel.down_ms, g_sel_menu_ms);

	if (show && !g_sel_pill) {
		const unsigned at = o->menu_held ? g_sel_menu_ms : (unsigned)(now - g_sel.down_ms);

		diatom_port_menu_hold(true, g_sel_menu_ms, at, g_menu_mark);
	} else if (!show && g_sel_pill) {
		diatom_port_menu_hold(false, 0, 0, NULL);
	}
	g_sel_pill = show;
}

/* MENU and START held together, the way Home (ZyperOS's tools/zyhome.c,
 * which ends the game and draws nothing): the settings pill's Home kind
 * (diatom_port_home_hold), as the launcher shows it on its screens, judged
 * at the same polls as SELECT's, on this clock, over HOME_HOLD_MS
 * (homehold.h, zyhome's), MENU the MENU Button as this game has it (its own
 * key, a stick's press, SELECT past its hold); full, the motor's tap
 * (hold_tap) as the house goes solid; down at once when one is
 * let go. Both held end MENU's hold as a chord of its does: MENU opens
 * nothing as it is let go (g_sel_mc, and the frame loop's menu_chorded) */
static bool     g_home;
static uint64_t g_home_at;

static void home_pill(bool home)
{
	const uint64_t now = diatom_port_now_us() / 1000;

	if (home && !g_home) {
		g_home_at = now;
		diatom_port_home_hold(true, HOME_HOLD_MS, 0);
	} else if (!home && g_home) {
		diatom_port_home_hold(false, 0, 0);
	}
	if (home) hold_tap(OSDBAR_HOME, now - g_home_at, HOME_HOLD_MS);
	g_home = home;
}

/* L2 and R2 without SELECT (RUN alone=): rewind and fast forward for as long
 * as they are held, each where the launcher gives it to them: it knows the
 * system's games, the player's choice and the map, and says it again with
 * every map it sends. A press under
 * SELECT or MENU is theirs, and so is one SELECT comes to right after: that is
 * the chord's from then (chord.h, CHORD_LEAD_MS). */
static uint32_t g_alone, g_bare, g_bare_went;

static uint32_t bare_poll(uint32_t pad, uint32_t was, uint32_t hid, uint32_t took)
{
	const uint32_t down = pad & ~was & g_alone & ~hid;

	g_bare &= pad & ~took;
	if (down && !g_dual && !(pad & (DIATOM_BIT(DIATOM_BTN_SELECT) | DIATOM_BIT(DIATOM_BTN_MENU)))) {
		uint32_t b = 0;

		if ((down & DIATOM_BIT(DIATOM_BTN_L2)) && !diatom_input_stick_key(DIATOM_BTN_L2)) b |= DIATOM_BIT(DIATOM_BTN_L2);
		if ((down & DIATOM_BIT(DIATOM_BTN_R2)) && !diatom_input_stick_key(DIATOM_BTN_R2)) b |= DIATOM_BIT(DIATOM_BTN_R2);
		g_bare |= b;
		g_bare_went |= b;
	}
	return g_bare;
}

static uint32_t sel_poll(uint32_t pad, uint32_t pressed, uint32_t *give)
{
	uint32_t view;
	chord_out o;
	unsigned mc_before;
	const uint64_t now_ms = diatom_port_now_us() / 1000;

	/* dsperate-lr opens it inside a retro_run, after that frame's polls,
	 * the first time the game reads the DS's microphone: the key is the
	 * Microphone's from the next poll on */
	if (diatom_mic_listening() != g_sel_mic) {
		g_sel_mic = !g_sel_mic;
		sel_live_update();
	}
	view = chord_view(&g_sel, pad, g_sel_pad, pressed, g_sel_live);
	o = chord_turn(&g_sel, view, g_sel_was, now_ms, g_sel_live);
	mc_before = g_mc_acts;
	/* Held from its chord until its key is let go: the microphone hears a
	 * blow for that long, and the core reads it later in this frame */
	diatom_mic_hold(chord_holding(&g_sel, CHORD_MIC));
	/* The hold is MENU: its chords see the key as where the handheld has
	 * one, and so does the port's brightness (MENU+VOL) */
	const uint32_t menu_pad = pad | (o.menu_held ? DIATOM_BIT(DIATOM_BTN_MENU) : 0);
	const uint32_t mine = mchord_poll(&g_mc, menu_pad, pressed, now_ms, &g_mc_acts);

	const uint32_t bare = bare_poll(pad, g_sel_pad, o.hide | mine, o.took);

	g_sel_was = view;
	g_sel_pad = pad;
	g_sel_acts |= o.acts;
	g_sel_took |= o.took;
	if (o.menu_held && !g_sel_held_was) {
		g_sel_mc = false;
		g_sel_presses = diatom_levels_presses();
	}
	if (o.menu_held && g_mc_acts != mc_before) g_sel_mc = true;
	if (o.menu && diatom_levels_presses() != g_sel_presses) g_sel_mc = true;
	/* MENU+START: Home's, and the hold's MENU no more */
	const bool home = (menu_pad & DIATOM_BIT(DIATOM_BTN_MENU)) && (pad & DIATOM_BIT(DIATOM_BTN_START));

	if (home && o.menu_held) g_sel_mc = true;
	if (o.menu_held != g_sel_held_was) diatom_port_input_menu(diatom_env_menu_as(), o.menu_held);
	sel_pill(&o);
	home_pill(home);
	/* Let go inside the hold: the menu opens unless a chord under it took
	 * it, read at the next turn's MENU check as a pause the game did not
	 * ask for (a brightness step under it took it too). Standalone
	 * has no menu, and a hold there stays nothing. */
	if (o.menu && !g_sel_mc && diatom_proto_active()) g_pause_requested = true;
	g_sel_held_was = o.menu_held;
	*give = o.give & ~mine;
	return o.hide | mine | bare;
}

/* SELECT's keys for each hotkey (chord.h): the shoulders' four and the
 * Microphone's Y unless the launcher said others (RUN hotkeys=,
 * SETHOTKEYS), kept through every sel_reset; and whether this game's core
 * keeps states, without which save and load are no hotkeys and their keys
 * the game's under SELECT. The Microphone's key is one only while the core
 * has a microphone open (src/mic.h): a game that never listens, every
 * system but the DS's among them, keeps it under SELECT as before. */
static int  g_hk_key[CHORD_ACTS];
static bool g_hk_keyed, g_sel_states = true;

static void sel_live_update(void)
{
	g_sel_live = chord_keys(&g_sel);
	if (g_temporary) {
		/* A DS microphone, screen toggle and local quit are safe. Never
		 * rewind, reset, change speed or touch states during a link. */
		g_sel_live = g_pair ? chord_key_of(&g_sel, CHORD_MIC) | chord_key_of(&g_sel, CHORD_DISPLAY) |
		                       chord_key_of(&g_sel, CHORD_SHADER) | chord_key_of(&g_sel, CHORD_QUIT) : 0;
	}
	if (!g_sel_states)
		g_sel_live &= ~(chord_key_of(&g_sel, CHORD_SAVE) | chord_key_of(&g_sel, CHORD_LOAD));
	g_sel_mic = diatom_mic_listening();
	if (!g_sel_mic) g_sel_live &= ~chord_key_of(&g_sel, CHORD_MIC);
	if (!rw_on() && g_slow <= 0) g_sel_live &= ~chord_key_of(&g_sel, CHORD_REWIND);
}

/* A fresh start for SELECT: at a game's start and as the menu resumes it,
 * from the pad as it is, so a button already held is no press */
static void sel_reset(uint32_t pad)
{
	chord_reset(&g_sel);
	if (g_hk_keyed) chord_set_keys(&g_sel, g_hk_key);
	chord_menu_hold(&g_sel, g_sel_menu_ms);
	if (g_sel_held_was) diatom_port_input_menu(diatom_env_menu_as(), false);
	if (g_sel_pill) diatom_port_menu_hold(false, 0, 0, NULL);
	if (g_home) diatom_port_home_hold(false, 0, 0);
	g_sel_mc = g_sel_held_was = g_sel_pill = false;
	g_home = false;
	g_hold_tapped = 0;
	sel_live_update();
	g_sel_was = g_sel_pad = pad;
	g_sel_acts = 0;
	g_sel_took = 0;
	g_bare = g_bare_went = 0;
	diatom_mic_hold(false);
	mchord_restart(&g_mc, pad);
	g_mc_acts = 0;
	diatom_env_poll_hook(sel_poll);
}

/* The player's MENU Button (RUN menu=): R3's or L3's press is MENU in the
 * pad, SELECT held a second is MENU by chord.h's rule; none, the handheld's
 * own MENU alone. Said at a game's start, before its first sel_reset */
static void menu_button_set(const char *word, const char *mark)
{
	const bool r3 = word && !strcmp(word, "r3"), l3 = word && !strcmp(word, "l3");

	diatom_input_set_menu_as(r3 ? DIATOM_BIT(DIATOM_BTN_R3) : l3 ? DIATOM_BIT(DIATOM_BTN_L3) : 0);
	g_sel_menu_ms = word && !strcmp(word, "select") ? DIATOM_MENU_HOLD_MS : 0;
	chord_menu_hold(&g_sel, g_sel_menu_ms);
	snprintf(g_menu_mark, sizeof g_menu_mark, "%s", mark ? mark : "");
	if (word && word[0]) {
		printf("diatom: MENU is %s too\n", word);
		fflush(stdout);
	}
}

/* SETMENU, the game running: SELECT begins again from the pad as it is, so
 * the SELECT and START still held from asking for it are not the new MENU's
 * hold, nor MENU+START's way Home */
static void menu_button_live(const char *word, const char *mark)
{
	menu_button_set(word, mark);
	sel_reset(g_sel_pad);
}

/* The launcher's MENU chords (RUN menukeys=): "" none, MENU's buttons the
 * game's as ever */
static void menukeys_set(const char *spec)
{
	int key[MCHORD_ACTS];

	mchord_reset(&g_mc, g_sel_pad);
	if (spec && spec[0]) {
		if (mchord_keys_parse(spec, key)) {
			mchord_set_keys(&g_mc, key);
			printf("diatom: menu keys %s\n", spec);
			fflush(stdout);
		} else {
			diatom_port_log(DIATOM_LOG_WARN, "menukeys: refused, none");
		}
	}
}

/* The launcher's keys: "" the shoulders' four. `say` answers HOTKEYS ok= */
static void hotkeys_set(const char *spec, bool say)
{
	int key[CHORD_ACTS];
	bool ok;

	if (!spec || !spec[0]) {
		chord_default_keys(key);
		ok = true;
	} else {
		ok = chord_keys_parse(spec, key);
	}
	if (ok) {
		memcpy(g_hk_key, key, sizeof key);
		g_hk_keyed = true;
		chord_set_keys(&g_sel, g_hk_key);
		sel_live_update();
		printf("diatom: hotkeys %s\n", spec && spec[0] ? spec : "save:r1,load:l1,faster:r2,slower:l2,mic:y");
		fflush(stdout);
	} else {
		diatom_port_log(DIATOM_LOG_WARN, "hotkeys: refused, kept as they were");
	}
	if (say && diatom_proto_connected()) diatom_proto_send("HOTKEYS\tok=%d", ok ? 1 : 0);
}

/* SELECT+R1 or SELECT+L1. The quick slot is the launcher's - it keeps one a
 * system and knows the game's paths - so the hotkey is said, and the launcher
 * sends SAVE or LOAD back (game_msg). With no launcher there is no slot. */
static void quick_ask(const char *key)
{
	if (diatom_proto_connected()) {
		diatom_proto_send("HOTKEY\tkey=%s", key);
		return;
	}
	printf("diatom: quick %s needs a launcher, which keeps the slot\n", key);
	fflush(stdout);
}

/* ---- fast and slow ----
 *
 * Fast Forward's key and Rewind's each do two things: held, they last as long
 * as they are held; tapped, fast forward stays on, and slow motion comes on or
 * the game goes back to normal speed. Which of the two a press is, is known as
 * it ends, and nothing waits for that: it begins as the key goes down. */
#define TAP_MS 250

/* The words and the look of a speed that stays on go after 3 s, as nobody
 * plays under them; the game's name after 2 */
#define LOOK_MS 3000
#define LOOK_NAME_MS 2000
#define LOOK_FADE_MS 400

/* Held, Fast Forward goes up a step each time this has passed, to the top */
#define CLIMB_MS 1200
static struct { bool on, bare, was_slow; uint64_t at, up; } g_ff_held, g_slow_held;
static uint64_t g_look_at;      /* when this speed came on, ms */
static char     g_look_name[64];
static const char *g_look_rom;

static uint64_t now_ms(void) { return diatom_port_now_us() / 1000; }

/* Only a picture the host has can carry them, and one screen's */
static bool speed_drawn(void) { return g_slow > 0 && !diatom_hw_active() && !g_dual; }

/* How far a thing that lasts `ms` has faded, 0 to 1 */
static double faded(uint64_t ms, uint64_t lasts, uint64_t fade)
{
	return ms <= lasts ? 0.0 : fmin(1.0, (double)(ms - lasts) / (double)fade);
}

/* A Link Cable is in this game, from the launcher's SETLINK on to its off or
 * the game's end: one whose other end went is in until the player has said
 * what next. The other game does not go back or slow down with this one, and
 * a trade or a battle breaks. */
static bool linked(void) { return g_link_on; }

static const char *slow_word(void) { return g_slow > .7 ? "3/4X" : g_slow > .4 ? "1/2X" : "1/4X"; }

/* Words that come up for a moment, over a game that plays or a tape held */
#define POP_MS 1600
static struct { char top[16], under[16], foot[32]; uint64_t at; bool up, clip; } g_pop;   /* `clip`: clip_says */

static void pop_up(const char *top, const char *under, const char *foot, unsigned longer)
{
	snprintf(g_pop.top, sizeof g_pop.top, "%s", top);
	snprintf(g_pop.under, sizeof g_pop.under, "%s", under);
	snprintf(g_pop.foot, sizeof g_pop.foot, "%s", foot);
	g_pop.at = now_ms() + longer;
	g_pop.up = true;
	g_pop.clip = false;
}

/* What a press of X came to, in a rewind: the key at its foot waits for it
 * (rewind_held), as the two are one thing said twice */
static void clip_says(const char *top, const char *under)
{
	pop_up(top, under, "", 0);
	g_pop.clip = true;
}

/* With VHS Effect off: the same words as plain ones on ZyperOS's own small
 * line (diatom_port_say), and nothing on the picture */
static void say_plain(const tape_look *l)
{
	static const struct { const char *tape, *plain; } SAID[] = {
		{ "REW <<", "Rewind" }, { "FF >>", "Fast Forward" }, { "SLOW >", "Slow Motion" },
		{ "<<", "" }, { ">>", "" }
	};
	const char *part[3] = { l->gone < .5 ? l->top : NULL, l->gone < .5 ? l->under : NULL, l->foot_gone < .5 ? l->foot : NULL };
	char out[96] = "";
	size_t n = 0, i, k;

	for (i = 0; i < 3; i++) {
		const char *t = part[i];
		bool known = false;

		if (!t || !*t) continue;
		for (k = 0; k < sizeof SAID / sizeof SAID[0]; k++)
			if (!strcmp(t, SAID[k].tape)) { t = SAID[k].plain; known = true; break; }
		if (!*t) continue;
		if (n && !text_addf(out, sizeof out, &n, "%s", i == 2 ? " \xc2\xb7 " : " ")) break;
		for (k = 0; t[k] && n + 1 < sizeof out; k++, n++)
			out[n] = known || (k == 0 && (n == 0 || i == 2)) ? t[k] : (char)tolower((unsigned char)t[k]);
		out[n] = 0;
	}
	if (n > 2 && !strcmp(out + n - 2, " >")) out[n - 2] = 0;
	diatom_port_say(n ? out : NULL);
}

/* The same with words of the player's language, which that line has no letters
 * for: drawn on the picture instead, and nothing else is */
static void plain_look(tape_look *l)
{
	if (tapewords_on()) {
		*l = (tape_look){ .forward = true, .plain = true, .recap = l->recap, .top = l->top, .under = l->under, .foot = l->foot,
		                  .gone = l->gone, .foot_gone = l->foot_gone };
		return;
	}
	say_plain(l);
	*l = (tape_look){ .forward = true };
}

/* They are the look's words while they last */
static bool pop_look(tape_look *l)
{
	const uint64_t now = now_ms();
	const double gone = !g_pop.up ? 1.0 : now < g_pop.at ? 0.0 : faded(now - g_pop.at, POP_MS, LOOK_FADE_MS);

	if (gone >= 1.0) return g_pop.up = false;
	l->top = g_pop.top;
	l->under = g_pop.under;
	l->foot = g_pop.foot;
	l->gone = l->foot_gone = gone;
	return true;
}

/* The words and the look over a game that plays fast or slow; false for none */
static bool live_look(tape_look *l)
{
	static char x[8];
	const bool fast = g_speed_ix > 0, held = fast ? g_ff_held.on : g_slow_held.on;
	const uint64_t ms = now_ms() - g_look_at;
	const double gone = held ? 0.0 : faded(ms, LOOK_MS, LOOK_FADE_MS);
	int i;

	if (speed_drawn() && (gone >= 1.0 || (!fast && !g_slow_on))) {
		*l = (tape_look){ .forward = true };
		return pop_look(l);
	}
	if (!speed_drawn() || (!fast && !g_slow_on)) return false;
	speed_said(speed_half(), x, sizeof x);
	for (i = 0; x[i]; i++) x[i] = (char)toupper((unsigned char)x[i]);
	if (fast && g_speed_ix != SPEED_MAX_IX) strcat(x, "X");
	*l = (tape_look){ .k = !g_vhs ? 0.0 : fast ? .56 * (1.0 - gone) : 1.0, .forward = true,
	                  .top = fast ? "FF >>" : "SLOW >", .under = fast ? x : slow_word(),
	                  .slow = !fast, .slow_ms = ms, .gone = gone };
	if (fast && g_look_rom && g_vhs) {
		const int most = (g_frame_w * (g_frame_h >= 200 ? 1 : (200 + g_frame_h - 1) / g_frame_h) - 28) / 12;

		tape_name(g_look_rom, g_look_name, sizeof g_look_name, most < 24 ? most : 24);
		l->foot = g_look_name;
		l->foot_gone = fmax(gone, faded(ms, LOOK_NAME_MS, LOOK_FADE_MS));
	}
	(void)pop_look(l);
	return true;
}

/* What a worn tape adds to the sound now, as much as the look: all the way
 * for a speed's first 3 s, better tracked as it settles */
static void live_worn(void)
{
	const bool fast = g_speed_ix > 0;
	const double t = (double)(now_ms() - g_look_at);
	const double much = !g_vhs || g_ff_mute || g_slow <= 0 || (!fast && !g_slow_on) ? 0.0 : fmax(0.0, fmin(1.0, 1.0 - (t - LOOK_MS) / 800.0));

	diatom_audio_tape_worn(much, much * (fast ? fmax(.2, .75 - t / 2200.0) : fmax(.25, .8 - t / 2600.0)),
	                       !fast, false, tape_slips());
}

static void slow_set(bool on)
{
	if (on == g_slow_on || (on && (g_slow <= 0 || linked()))) return;
	g_slow_on = on;
	if (on) g_look_at = now_ms();
	printf("diatom: slow motion %s", on ? "" : "off\n");
	if (on) printf("%gx\n", g_slow);
	fflush(stdout);
}

/* RUN's and SETHOTKEYS' rewind=, slow=, vhs= and alone=. The tape follows at
 * the game's next turn (rewind_open): none while a Link Cable is in, so no
 * moment of a link is ever gone back to, now or from a saved tape. */
static int g_rw_want, g_rw_has;

static int rw_wanted(void) { return linked() ? 0 : g_rw_want; }

static bool g_vhs_game;
static bool clip_shown(void);

static void speeds_set(int rewind, double slow, bool vhs, uint32_t alone)
{
	g_rw_want = rewind;
	if (slow <= 0) slow_set(false);
	else if (g_slow_on && slow != g_slow) g_look_at = now_ms();
	g_slow = slow;
	/* A clip's own is on while one is shown */
	g_vhs_game = vhs;
	if (!clip_shown()) g_vhs = vhs;
	g_alone = alone;
}

/* The sound's speed on its way to `to`, as a motor's: 110 ms to most of it */
static double wind(double at, double to, double us) { return at + (to - at) * (1.0 - exp(-us / 110000.0)); }

/* Before a slow turn's frame, so its sound goes on the tape alone */
static bool g_slow_new;

static void slow_begin(void)
{
	if (diatom_audio_tape_plays()) return;
	diatom_audio_tape_cue(0, g_ff_mute);
	g_slow_new = true;
}

/* Slow motion's part of a turn, its frame run and shown: the refreshes the
 * game stands still for, with the look moving over it, and the tape's sound
 * through all of them. `turn` is how many refreshes the frame lasts at 1x;
 * `next_us` ends after the last of them. Back at 1x once it is wound up. */
static void slow_turn(double turn, double frame_us, double *next_us)
{
	static double owed, lead;

	if (g_slow_new) owed = lead = 0;
	g_slow_new = false;
	/* The tape is read as fast as the game writes it, and a frame behind, for
	 * a core that hands two frames' sound over at once. Judged once a turn,
	 * smoothed, so the pitch does not waver with the frames. */
	lead += (fmax(-1.0, fmin(1.0, diatom_audio_tape_behind() - turn - 1.0)) * .05 - lead) * .1;
	for (;;) {
		g_wound = wind(g_wound, g_slow_on ? g_slow : 1.0, frame_us);
		diatom_audio_tape_play(g_wound * (1.0 + lead), (turn > 0 ? turn : 1.0) * frame_us);
		live_worn();
		if (turn > 0) owed += turn / g_wound - turn;
		turn = 0;
		if (owed < 1.0 - 1e-6) break;
		owed -= 1.0;
		if (*next_us > (double)diatom_port_now_us()) diatom_port_sleep_us(*next_us - (double)diatom_port_now_us());
		present_frame(false);
		*next_us += frame_us;
	}
	if (!g_slow_on && g_wound > .98) {
		g_wound = 1.0;
		diatom_audio_tape_stop();
	}
}

/* ---- rewind (rewind.h, tapelook.h) ----
 *
 * The game's last seconds are kept as it runs. While Rewind's key is held the
 * game stands still and the tape runs back under it, faster the longer it is
 * held; R2 runs it forward again, Y goes to where the rewind began; let go,
 * and the game plays on from the picture that is up. */

/* The most the tape takes of the memory. The smallest handheld has 1 GB. */
#define REWIND_ROOM (48u << 20)

/* What is kept of the core: its state, then the achievements' progress, as a
 * state's file has both (save.c, state_build), after their two lengths */
#define RW_HEAD 16

/* The tries at a practice mark, the first one 1 */
static int g_tries;

/* The machine is not known to be the player's: a rewind or a replay did not
 * land, and what it began from was refused as well. The position on the card
 * stays as it is at the game's end, and the end says so. */
static bool g_exit_kept;

/* A state was loaded or the game reset: a place on the tape, which goes on
 * through it, so a rewind undoes it. The screen says so. */
static void tape_cut(rw_what what)
{
	static const char *const key[] = { [DIATOM_BTN_A] = "A", [DIATOM_BTN_B] = "B", [DIATOM_BTN_X] = "X",
	                                   [DIATOM_BTN_Y] = "Y", [DIATOM_BTN_L1] = "L1", [DIATOM_BTN_R1] = "R1",
	                                   [DIATOM_BTN_L2] = "L2", [DIATOM_BTN_R2] = "R2", [DIATOM_BTN_START] = "START" };
	const uint32_t with = chord_key_of(&g_sel, CHORD_REWIND);
	char foot[32] = "";
	size_t i;

	multiplayer_poll(false);
	link_look();
	g_exit_kept = false;             /* the player's own place again */
	if (!rw_cut_for(what)) return;
	diatom_audio_tape_frame();
	for (i = 0; i < sizeof key / sizeof *key; i++)
		if (key[i] && with == DIATOM_BIT(i)) snprintf(foot, sizeof foot, "SELECT+%s TO GO BACK", key[i]);
	if (g_alone & DIATOM_BIT(DIATOM_BTN_L2)) snprintf(foot, sizeof foot, "HOLD L2 TO GO BACK");
	pop_up(what == RW_LOAD ? "LOADED" : "RESET", "", foot, foot[0] ? 2600 : 0);
}

/* A state saved is a place on it too: the player's, not the one that Undo
 * Load keeps by itself */
static void tape_saved(const char *path)
{
	const size_t n = strlen(path), k = strlen(".undo.state");

	if (n < k || strcmp(path + n - k, ".undo.state")) rw_index(rw_last(), RW_SAVE);
}

/* Rewind Saves (rewsave.h): the tape's last seconds, taken as the state is,
 * and on the card once the state is */
#define REWSAVE_SECONDS 10.0

static struct { char path[1024]; uint8_t *p; size_t n; } g_rs;

static void rewsave_take(const char *path)
{
	const size_t n = strlen(path), k = strlen(".undo.state");

	free(g_rs.p);
	g_rs.p = NULL;
	if (!g_rewsave || (n >= k && !strcmp(path + n - k, ".undo.state"))) return;
	g_rs.p = rw_pack(REWSAVE_SECONDS, &g_rs.n);
	snprintf(g_rs.path, sizeof g_rs.path, "%s", path);
}

static void rewsave_give(const char *path, bool ok, bool at_once)
{
	if (!g_rs.p) {
		if (ok) rs_drop(path);
		return;
	}
	if (strcmp(path, g_rs.path)) return;
	if (ok) rs_write(path, g_rs.p, g_rs.n, at_once);
	else free(g_rs.p);
	g_rs.p = NULL;
}

static const char *place_name(rw_what w)
{
	return w == RW_LOAD ? "BEFORE THE LOAD" : w == RW_RESET ? "BEFORE THE RESET" : w == RW_SAVE ? "YOUR SAVE"
	     : w == RW_MARK ? "YOUR MARK" : NULL;
}

static size_t rw_core_size(void *ctx)
{
	diatom_core *c = ctx;
	const size_t n = c->serialize_size();

	return n ? RW_HEAD + n + diatom_cheevos_progress_size() : 0;
}

static bool rw_core_take(void *ctx, void *to, size_t n)
{
	diatom_core *c = ctx;
	uint8_t *p = to;
	const uint32_t prog = diatom_cheevos_progress_size(), core = (uint32_t)(n - RW_HEAD - prog);

	memset(p, 0, RW_HEAD);
	memcpy(p, &core, 4);
	memcpy(p + 4, &prog, 4);
	if (!c->serialize(p + RW_HEAD, core)) return false;
	return !prog || diatom_cheevos_progress_save(p + RW_HEAD + core, prog);
}

static bool rw_core_put(void *ctx, const void *from, size_t n)
{
	diatom_core *c = ctx;
	const uint8_t *p = from;
	uint32_t core, prog;

	memcpy(&core, p, 4);
	memcpy(&prog, p + 4, 4);
	if ((size_t)RW_HEAD + core + prog != n || !c->unserialize(p + RW_HEAD, core)) return false;
	diatom_cheevos_progress_restore(p + RW_HEAD + core, prog);
	return true;
}

/* A game's start: its tape, if the launcher asked for one and the core can.
 * A GPU core's pictures are on the GPU, so there are none to show going back. */
static void rewind_open(double fps)
{
	const rw_core c = { rw_core_size, rw_core_take, rw_core_put, g_core, diatom_port_now_us };

	rw_stop();
	/* Its sound too, or a moment of it for slow motion */
	diatom_audio_tape_close();
	g_rw_has = rw_wanted();
	g_tries = 0;
	g_pop.up = false;
	if (g_rw_has > 0 || g_slow > 0) diatom_audio_tape_open(g_rw_has > 0 ? g_rw_has : 1.0, fps);
	if (g_rw_has > 0) {
		const char *no = diatom_hw_active() ? "its core draws with the GPU"
		               : !diatom_state_has(g_core) || diatom_state_has_records(g_core) ? "its core keeps no state in memory"
		               : !rw_start(&c, g_rw_has, fps, REWIND_ROOM) ? "no memory for the tape" : NULL;

		if (no) printf("diatom: no rewind: %s\n", no);
		else printf("diatom: rewind keeps %d seconds\n", g_rw_has);
	}
	sel_live_update();
}

static void rewind_close(void)
{
	rw_stats s;

	if (rw_on()) {
		rw_figures(&s);
		printf("diatom: rewind: %.1f MB for %ld frames, a state of %zu KB taken in %.1f ms (%.1f at most) "
		       "and packed in %.1f, %ld of %ld waited, %ld pictures (%ld left out)\n",
		       (double)s.bytes / 1048576.0, s.moments, s.state / 1024, s.take_ms, s.take_max_ms, s.pack_ms,
		       s.states_late, s.states, s.pics, s.pics_left);
	}
	rw_stop();
	diatom_audio_tape_close();
	tape_free();
}

/* The frames between a state and the moment wanted, run again: unseen and
 * unheard but for the last one's picture */
static void rewind_rerun(int behind, bool counts)
{
	int i;

	__atomic_store_n(&g_audio_warmup, true, __ATOMIC_RELEASE);
	for (i = 0; i < behind; i++) {
		const bool last = i + 1 == behind;

		rw_replay(i);
		diatom_env_frame_shown(last);
		diatom_env_frame_begin();
		g_frame_pic = false;
		g_frame_unseen = !last;
		g_core->run();
		g_frame_unseen = false;
		if (counts) diatom_cheevos_frame();
	}
	rw_replay_end();
	multiplayer_poll(false);
	diatom_env_frame_shown(true);
	__atomic_store_n(&g_audio_warmup, false, __ATOMIC_RELEASE);
}

/* The core at the moment `at` of the tape, with its picture in the frame's
 * place */
static bool rewind_land(long at)
{
	int behind;

	if (!rw_land(at, &behind)) return false;
	rewind_rerun(behind, true);
	return true;
}

/* Nothing the game could go on from went in, and a core that refused a state
 * can have half of it: the game begins anew with its battery save as it was,
 * and the position on the card stays. */
static void begin_anew(void)
{
	g_core->reset();
	multiplayer_poll(false);
	diatom_save_put_back();
	diatom_cheevos_runtime_reset();
	g_exit_kept = true;
}

/* The replay's machine did not go in at its end. The state on the card is
 * that same moment, and goes in as it did at the start. Refused now, that
 * state, with no tape beside it, is what the next start goes on from. */
static void replay_lost(const char *state)
{
	diatom_save_put_back();
	if (diatom_state_load(g_core, state)) {
		printf("diatom: last time on: its end did not go in, the state from %s did\n", state);
		return;
	}
	printf("diatom: last time on: neither its end nor %s went in; the game begins anew, and the state stays\n", state);
	begin_anew();
	rs_drop(state);
}

/* The practice mark is for a game whose own save Diatom can see: B asks whether
 * it saved since. Where the core keeps the save to itself (core.c), or where
 * nobody here has read the core and it shows none, a return could put an older
 * save on the card with nothing to say so. */
static bool marks_here(void)
{
	if (!diatom_core_hides_save(g_core) && (g_core->shipped || diatom_save_seen())) return true;
	printf("diatom: rewind: no mark, this game's own save is not to be seen\n");
	pop_up("NO MARK", "IN THIS GAME", "", 0);
	return false;
}

/* B: whether the game may go back to its mark. Not where it saved since: its
 * battery save would be the older one again, on the card as well. And as
 * before each load, the game as it is goes on the card for Undo Load first
 * (src/main.c, on_quick), beside the state its end is written to. */
static bool mark_ready(const char *exit_state)
{
	static const char AUTO[] = ".auto.state";
	const size_t n = exit_state ? strlen(exit_state) : 0, k = sizeof AUTO - 1;
	char path[1024];
	int behind;
	long at;

	if (!marks_here()) return false;
	if (!rw_marked(&at)) {
		pop_up("NO MARK", "ON THE TAPE", "", 0);
		return false;
	}
	diatom_save_put_back();
	if (!rw_peek(at, &behind)) {
		pop_up("RETRY", "FAILED", "", 0);
		return false;
	}
	rewind_rerun(behind, false);
	if (!diatom_save_same()) {
		printf("diatom: rewind: the game saved since the mark, and stays\n");
		pop_up("SAVED SINCE", "THE MARK", "", 0);
		return false;
	}
	if (n <= k || strcmp(exit_state + n - k, AUTO) ||
	    snprintf(path, sizeof path, "%.*s.undo.state", (int)(n - k), exit_state) >= (int)sizeof path)
		return true;
	bg_report(true, true);
	diatom_save_put_back();
	if (rw_began() && diatom_state_save_bg(g_core, path, "", NULL)) bg_report(true, true);
	else say_saved(path, false);
	if (!g_undo_lost) return true;
	/* The card has not taken it: the game stays, and so does the file */
	g_undo_lost = false;
	printf("diatom: rewind: Undo Load's state was not written, and the game stays\n");
	pop_up("RETRY", "FAILED", "", 0);
	return false;
}

/* One picture at a time: whether the frame's place has the very picture of
 * `at`. The tape keeps every second one, and the others are run for. */
static bool rewind_still(long at)
{
	int behind;

	if (!rw_peek(at, &behind) || !behind) return false;
	rewind_rerun(behind, false);
	return g_frame_pic && frame_px();
}

/* ---- a clip (clipfile.h) ----
 *
 * X in a rewind: the tape's last seconds, up to where the game stands, in one
 * file that Album shows. Wherever the tape is wound to, as it is the play just
 * now that is worth keeping. Its states are thinned to one a second and packed
 * on a thread of its own; the tape itself, and the game, stay as they are. */
#define CLIP_SECONDS 30.0
#define CLIP_EVERY   1.0         /* a state this often: any place in it is under that far to run */

typedef struct {
	shot_job pic;
	uint8_t *raw;
	size_t   n;
	char     meta[CLIP_META_MOST];
} clip_job;

static volatile int g_clip_state;    /* as g_shot_state */
static char         g_clip_done[1100];
static pthread_t    g_clip_th;
static bool         g_clip_busy;     /* there to be joined */

static void *clip_write(void *arg)
{
	clip_job *j = arg;
	size_t thin_n = 0, packed_n = 0, n = 0;
	uint8_t *thin = rw_thin(j->raw, j->n, CLIP_EVERY, &thin_n), *packed = NULL, *png = NULL;
	bool ok = false;

	free(j->raw);
	if (thin) packed = clip_packed(thin, thin_n, &packed_n);
	free(thin);
	if (packed) {
		const png_more more[2] = {
			{ "zyMt", (const uint8_t *)j->meta, (uint32_t)strlen(j->meta), 1 },
			{ "zyRw", packed, (uint32_t)packed_n, 0 }
		};

		png = pic_png_more(j->pic.px, j->pic.w, j->pic.h, (size_t)j->pic.w * (size_t)j->pic.bpp, j->pic.bpp, more, 2, &n);
	}
	free(packed);
	make_dirs(j->pic.path);
	ok = png && diatom_write_atomic(j->pic.path, png, n);
	free(png);
	printf("diatom: clip %s %s, %zu KB\n", ok ? "written" : "failed", j->pic.path, n / 1024);
	fflush(stdout);
	snprintf(g_clip_done, sizeof g_clip_done, "%s", j->pic.path);
	free(j->pic.px);
	free(j);
	__sync_synchronize();
	g_clip_state = ok ? 2 : 3;
	return NULL;
}

/* `raw` (freed here) with the picture `p`, on its way to the card */
static bool clip_give(uint8_t *raw, size_t n, const rw_pic *p, const char *meta)
{
	clip_job *j = raw ? calloc(1, sizeof *j) : NULL;

	if (!j || !shot_pixels(&j->pic, p->px, p->w, p->h, (size_t)p->w * (size_t)p->bpp, p->bpp)) {
		free(j);
		free(raw);
		return false;
	}
	j->raw = raw;
	j->n = n;
	snprintf(j->meta, sizeof j->meta, "%s", meta);
	shot_name(j->pic.path, sizeof j->pic.path, ".clip");
	g_clip_state = 1;
	if (pthread_create(&g_clip_th, NULL, clip_write, j)) clip_write(j);
	else g_clip_busy = true;
	return true;
}

/* How long, on a clip's own lines and on the screen */
static void clip_length(char *meta, size_t cap, long frames, double fps)
{
	char v[32];

	snprintf(v, sizeof v, "%ld", frames);
	(void)clip_say(meta, cap, "frames", v);
	snprintf(v, sizeof v, "%d", (int)((double)frames * 1000.0 / fps + .5));
	(void)clip_say(meta, cap, "ms", v);
}

/* Why X saves no clip of this game now: its two lines, and the log's; NULL
 * where it saves one. The key at a rewind's foot asks this too, so it is there
 * where a press does what it says. */
typedef struct { const char *top, *under, *log; } clip_no;
static const clip_no *clip_refused(const char *of)
{
	static const clip_no HERE = { "NO CLIP", "HERE", NULL }, BUSY = { "ONE AT", "A TIME", NULL },
	                     CHEATS = { "NO CLIP", "WITH CHEATS", NULL },
	                     CORE = { "NO CLIP", "IN THIS GAME", "this core was not measured to play one as it was played" };

	if (!g_shots[0] || !of || !*of) return &HERE;
	if (g_clip_state) return &BUSY;
	/* What a cheat writes is in no state and no answer: it would not play */
	if (diatom_cheats_count() > 0) return &CHEATS;
	return diatom_core_replays(g_core) ? NULL : &CORE;
}

/* `core`: the file the game runs in, whose name the launcher finds it by */
static void clip_take(const char *of, const char *core, double fps)
{
	struct retro_system_info si;
	char meta[CLIP_META_MOST] = "", said[16], v[64];
	uint8_t *raw;
	size_t n = 0;
	rw_pic p;
	long frames;
	const clip_no *no = clip_refused(of);

	if (no) {
		if (no->log) printf("diatom: no clip: %s\n", no->log);
		clip_says(no->top, no->under);
		return;
	}
	raw = rw_pack_clip(CLIP_SECONDS, &n);
	frames = raw ? rw_piece(raw, n) : 0;
	/* What it begins with is its picture in Album */
	if (!frames || !rw_show(rw_last() - frames + 1, &p)) {
		free(raw);
		clip_says("CLIP", "FAILED");
		return;
	}
	memset(&si, 0, sizeof si);
	g_core->get_system_info(&si);
	(void)clip_say(meta, sizeof meta, "v", "1");
	(void)clip_say(meta, sizeof meta, "rom", of);
	{
		const char *base = strrchr(core, '/');
		const char *end;

		base = base ? base + 1 : core;
		end = strstr(base, "_libretro");
		snprintf(v, sizeof v, "%.*s", (int)(end ? end - base : (long)strlen(base)), base);
		(void)clip_say(meta, sizeof meta, "file", v);
	}
	(void)clip_say(meta, sizeof meta, "core", si.library_name ? si.library_name : "?");
	(void)clip_say(meta, sizeof meta, "version", si.library_version ? si.library_version : "?");
	(void)clip_say(meta, sizeof meta, "shelf", diatom_core_kind_from_shelf() ? "1" : "0");
	snprintf(v, sizeof v, "%.6f", fps);
	(void)clip_say(meta, sizeof meta, "fps", v);
	clip_length(meta, sizeof meta, frames, fps);
	if (!clip_give(raw, n, &p, meta)) { clip_says("CLIP", "FAILED"); return; }
	{
		const int i = (int)((double)frames / fps + .5);

		snprintf(said, sizeof said, "%d:%02d", i / 60, i % 60);
	}
	clip_says("SAVING", said);
	if (!g_ff_mute) diatom_audio_tape_clunk();
}

/* Once a turn, in the game and in a rewind; `wait` at the game's end, whose
 * clip is on the card before EXIT, as POWER may be what ended it */
static void clip_poll(bool wait)
{
	int st;

	if (g_clip_busy && (wait || g_clip_state >= 2)) {
		pthread_join(g_clip_th, NULL);
		g_clip_busy = false;
	}
	if ((st = g_clip_state) < 2) return;
	clip_says("CLIP", st == 2 ? "SAVED" : "FAILED");
	if (st == 2) diatom_proto_send("CLIP\tpath=%s", g_clip_done);
	else diatom_proto_send("ERROR\tcode=clip_failed\tmsg=%s", g_clip_done);
	g_clip_state = 0;
}

/* A tape's remote control, while the game stands still */
#define CATCH_MS  1100           /* it stops this long before a load or a reset */
#define SEEK_BY   30             /* frames a turn, to a place with a name */
#define STEP_FIRST_MS 350        /* left or right held: the next picture after this, */
#define STEP_NEXT_MS  70         /* and then after this */
#define STILL_MS  1000           /* a still picture's noise and words */
#define SEEN_FAR  30             /* frames: a picture further from the tape's place is not its own */

/* Last Time On...: the saved tape played through at 2x, the machine run
 * again with the answers it had, before the game goes on from its end. Any
 * button goes there at once. The pictures and the sound go on the tape, so
 * the game has them to rewind. Nobody there is counted for Auto Off as in the
 * game, and a while after its end the game waits in its menu, as nobody plays
 * it. False for a game to be left. */
#define LAST_SPEED    2
#define LAST_BLACK_MS 700
#define LAST_WAIT_MS  30000

/* A message that is of the game itself, which a tape cannot be in the middle of */
static bool tape_ends(const diatom_msg *m)
{
	return m->kind == DIATOM_MSG_SAVE || m->kind == DIATOM_MSG_LOAD || m->kind == DIATOM_MSG_RESET ||
	       m->kind == DIATOM_MSG_SETOPT || (m->kind == DIATOM_MSG_SETLINK && m->on);
}

static bool last_time(const diatom_session *sn, double fps)
{
	const double frame_us = 1000000.0 / fps;
	uint32_t *dark = g_frame_w > 0 && g_frame_h > 0 ? calloc((size_t)g_frame_w * (size_t)g_frame_h, 4) : NULL;
	const uint64_t t0 = diatom_port_now_us();
	uint32_t was;
	double next = (double)t0, lead = 0;
	char name[64] = "";
	long at, end;
	int i = 0, left = 0, cw, ch;
	bool any = false, stop = false, owed = false;
	unsigned levels_was = diatom_levels_presses();
	uint64_t alone = 0;              /* played through, and since when with nobody there */
	diatom_msg m;

	if (!diatom_save_away() || !rw_hold()) {
		diatom_save_home();
		free(dark);
		return true;
	}
	/* A still held from the shelf is no press */
	diatom_env_input_poll();
	was = diatom_env_input_state();
	diatom_rumble_hold(true);
	diatom_audio_tape_cue(0, g_ff_mute);
	tape_begin();
	at = rw_first();
	end = rw_last();
	tape_name(sn->rom ? sn->rom : "", name, sizeof name, 24);
	printf("diatom: last time on: %.1f s\n", (double)(end - at) / fps);
	fflush(stdout);
	while (!diatom_port_should_quit() && !g_terminate && !stop && !owed) {
		const uint64_t ms = (diatom_port_now_us() - t0) / 1000;
		const bool black = ms < LAST_BLACK_MS;
		const unsigned levels = diatom_levels_presses();
		bool there;
		uint32_t pad;
		int k, ran = 0;

		diatom_env_input_poll();
		pad = diatom_env_input_state();
		there = (pad | diatom_env_guest_pad() | diatom_env_pressed()) || levels != levels_was || diatom_env_sticks_pushed();
		levels_was = levels;
		/* A press that answers Auto Off's line skips nothing */
		if (!idle_note_input(there, pad != 0) && (pad & ~was)) any = true;
		was = pad;
		/* The game's from when all are let go of */
		if (any && !pad) break;
		if (at < end || there) alone = ms;
		else if (ms - alone >= LAST_WAIT_MS) {
			printf("diatom: last time on: nobody there for %d s\n", LAST_WAIT_MS / 1000);
			g_pause_requested = diatom_proto_active();
			break;
		}
		if (diatom_proto_active()) {
			switch (diatom_proto_poll(&m, 0, true)) {
			case DIATOM_MSG_NONE: break;
			case DIATOM_MSG_QUIT: g_quit_requested = true; stop = true; break;
			case DIATOM_MSG_STOP: stop = true; break;
			case DIATOM_MSG_PAUSE: g_pause_requested = true; m.kind = DIATOM_MSG_NONE; owed = true; break;
			case DIATOM_MSG_FLUSH:
				diatom_proto_send(diatom_save_flush_force() ? "FLUSHED" : "ERROR\tcode=flush_failed");
				break;
			default:
				/* A setting is one at once, and the tape plays on: the
				 * launcher sends the map, the levels and the rest with
				 * every game. What is of the game waits for it. */
				if (tape_ends(&m)) owed = true;
				else game_msg(&m);
				break;
			}
		}
		for (k = 0; k < LAST_SPEED && !black && !any && at < end; k++) {
			if (i >= left) {
				/* The next kept state, and the frames after it */
				if (!rw_cell(at, &left)) { at = end; break; }
				i = 0;
			}
			rw_replay(i++);
			diatom_env_frame_shown(true);
			diatom_env_frame_begin();
			g_frame_pic = false;
			g_core->run();
			diatom_audio_tape_frame();
			rw_replay_end();
			at++;
			ran++;
			if (at % 2 == 0) rw_picture(at, g_frame_pic ? frame_px() : NULL, g_frame_w, g_frame_h, g_frame_pitch,
			                            g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4);
		}
		if (ran) lead += (fmax(-1.0, fmin(1.0, diatom_audio_tape_behind() - LAST_SPEED - 1.0)) * .05 - lead) * .1;
		diatom_audio_tape_worn(!g_vhs || g_ff_mute || !ran ? 0.0 : 1.0, .1, false, false, tape_slips());
		diatom_audio_tape_play(ran ? LAST_SPEED * (1.0 + lead) : 0.0, frame_us);
		if (black) {
			if (dark && frame_px())
				present_copy(dark, g_frame_w, g_frame_h, (size_t)g_frame_w * 4, DIATOM_PIX_XRGB8888);
		} else if (frame_px()) {
			const bool over = at >= end;
			tape_look l = { .k = g_vhs ? .7 : 0.0, .forward = true, .recap = true, .top = over ? "PRESS ANY" : "LAST TIME",
			                .under = over ? "BUTTON >" : "ON...", .foot = over ? name : "ANY BUTTON SKIPS" };
			const uint32_t *px;

			if (!g_vhs) {
				plain_look(&l);
			}
			px = tape_draw(frame_px(), g_frame_w, g_frame_h, g_frame_pitch,
			               g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4, &l, ms, &cw, &ch);
			if (px) present_copy(px, cw, ch, (size_t)cw * 4, DIATOM_PIX_XRGB8888);
		}
		diatom_levels_frame();
		levels_tick();
		audio_tick();
		next += frame_us;
		if (next > (double)diatom_port_now_us()) diatom_port_sleep_us(next - (double)diatom_port_now_us());
		else next = (double)diatom_port_now_us();
	}
	free(dark);
	printf("diatom: last time on: %s\n", at >= end ? "played" : "skipped");
	diatom_port_say(NULL);
	/* The very machine the game was left with; the sound not played is
	 * silence on the tape, which stays in step */
	for (; at < end; at++) diatom_audio_tape_frame();
	diatom_save_put_back();
	if (!rewind_land(end)) replay_lost(sn->state_load);
	diatom_save_home();
	rw_forget_undo();
	diatom_audio_tape_cue(0, g_ff_mute);
	diatom_audio_tape_stop();
	diatom_audio_tape_worn(0, 0, false, false, tape_slips());
	diatom_rumble_forget();
	diatom_rumble_hold(false);
	autorate_moved();
	diatom_cheats_apply(g_core);
	idle_restart();
	if (owed && m.kind != DIATOM_MSG_NONE) game_msg(&m);
	return !stop;
}

/* The game goes on from a state: what is beside it goes on its tape */
static bool rewsave_begin(const diatom_session *sn, double fps, bool resumed)
{
	size_t n = 0;
	long age = 0;
	uint8_t *p;
	bool on = true;

	/* Only for a game that did go on from it: the tape's end is that machine */
	if (!g_rewsave || !rw_on() || !resumed || !(p = rs_read(sn->state_load, &n, &age))) return true;
	if (rw_unpack(p, n)) {
		printf("diatom: %.1f s to rewind from the state\n", (double)(rw_last() - rw_first()) / fps);
		fflush(stdout);
		if (!sn->paused && (sn->lasttime == 2 || (sn->lasttime == 1 && age >= 24 * 3600))) on = last_time(sn, fps);
	}
	free(p);
	return on;
}

/* False when the launcher ended the game meanwhile. `bare`: L2 alone, whose
 * short press is a short rewind; `*tap` says the chord was one, and nothing
 * was rewound; `*clean` that the game goes on from a mark, at normal speed */
static bool rewind_held(const diatom_session *sn, double fps, bool bare, bool *tap, bool *clean)
{
	const uint32_t key = bare ? DIATOM_BIT(DIATOM_BTN_L2) : chord_key_of(&g_sel, CHORD_REWIND);
	const uint32_t fwd = (DIATOM_BIT(DIATOM_BTN_R2) | chord_key_of(&g_sel, CHORD_FFWD)) & ~key;
	const uint32_t back = DIATOM_BIT(DIATOM_BTN_Y) & ~(key | fwd), mark = DIATOM_BIT(DIATOM_BTN_A) & ~(key | fwd);
	const uint32_t again = DIATOM_BIT(DIATOM_BTN_B) & ~(key | fwd), keep = DIATOM_BIT(DIATOM_BTN_X) & ~(key | fwd);
	const uint32_t left = DIATOM_BIT(DIATOM_BTN_LEFT), right = DIATOM_BIT(DIATOM_BTN_RIGHT);
	const uint32_t up = DIATOM_BIT(DIATOM_BTN_UP), dn = DIATOM_BIT(DIATOM_BTN_DOWN);
	const double frame_us = 1000000.0 / fps;
	uint64_t t0, began, seen, still_ms = 0, step_ms = 0, catch_ms = 0;
	double next, pos, at, k = 0.0, worn = 0.0, heard = .35, still_y = .5, hint = 0.0;
	uint32_t was = diatom_env_input_state();
	char name[64], ago[16];
	bool stop = false, undo = false, owed = false, forward = false, used = false, ended = false, foot = false, ok;
	/* Standing still at `pos`; and the moment whose picture the frame's place has */
	bool still = false, marked = false, to_mark = false, jog = false;   /* `jog`: a picture at a time */
	long run_for = -1, seek = -1;
	diatom_msg m;
	rw_pic pic;
	int cw = 0, ch = 0;

	*clean = false;
	bg_report(true, true);           /* a state on its way is the game's first */
	if (!diatom_save_away() || !rw_hold()) {
		diatom_save_home();
		return true;
	}
	rec_pause();
	diatom_rumble_hold(true);
	/* An undo goes back to where the first of the rewinds it undoes began */
	if (!rw_can_undo()) diatom_audio_tape_moved(DIATOM_TAPE_KEEP, 0);
	diatom_audio_tape_cue(0, g_ff_mute);
	tape_begin();
	g_pop.up = false;
	began = seen = t0 = diatom_port_now_us();
	next = (double)t0;
	pos = at = (double)rw_last();
	while (!diatom_port_should_quit() && !g_terminate && !stop && !owed) {
		const uint64_t now = diatom_port_now_us(), ms = now / 1000;
		uint32_t pad, down;
		double speed = 0.0;
		bool start, stands, have, exact = false;
		int step = 0;

		diatom_env_input_poll();
		pad = diatom_env_input_state();
		down = pad & ~was;
		was = pad;
		if (!(pad & key)) break;
		seen = now;
		if (down & back) { undo = used = true; break; }
		if (down & again) {
			used = true;
			if (mark_ready(sn->state_exit)) { to_mark = true; break; }
			run_for = -1;            /* the frame's place has the mark's picture */
		}
		if (down & keep) {
			used = true;
			clip_take(sn->clipof, sn->core, fps);
		}
		clip_poll(false);
		/* SELECT a moment after L2 is their chord (chord.h) */
		if (bare && (down & DIATOM_BIT(DIATOM_BTN_SELECT)) && now - began <= CHORD_LEAD_MS * 1000) bare = false;
		if (down & DIATOM_BIT(DIATOM_BTN_MENU)) { g_pause_requested = diatom_proto_active(); break; }

		/* Left or right: the picture before or after, and the tape stands */
		if (down & (left | right)) {
			step = down & left ? -1 : 1;
			step_ms = ms + STEP_FIRST_MS;
		} else if (still && (pad & (left | right)) && ms >= step_ms) {
			step = pad & left ? -1 : 1;
			step_ms = ms + STEP_NEXT_MS;
		}
		if (down & mark) {
			const long here = lround(still ? pos : at);

			used = true;
			if (marks_here() && rw_mark(here)) {
				pos = (double)here;
				marked = true;
				g_tries = 1;
				pop_up("MARK", "SET", "", 0);
				if (!g_ff_mute) diatom_audio_tape_clunk();
				if (!still) still_ms = ms, jog = false;
				still = true;
			}
		}
		if (step) {
			pos = fmax((double)rw_first(), fmin((double)rw_last(), round(still ? pos : at) + step));
			if (!still || (down & (left | right))) still_y = .2 + (double)(ms % 100) / 200.0;
			still = used = jog = true;
			still_ms = ms;
		}
		if (step || (down & mark)) {
			seek = -1;
			catch_ms = 0;
			forward = ended = false;
		}
		/* Up or down: the last place with a name, or the next */
		if (down & (up | dn)) {
			long to = rw_index_from(lround(pos), down & up ? -1 : 1);

			used = true;
			if (to < rw_first() && (down & dn) && lround(pos) < rw_last()) to = rw_last();
			if (to < rw_first()) pop_up("NO MORE", "MARKS", "", 0);
			else {
				seek = to;
				still = forward = ended = false;
				catch_ms = 0;
				if (!g_ff_mute) diatom_audio_tape_clunk();
			}
		}

		/* Forward again while R2 is held; then back from the slow start, or
		 * standing still where it did */
		if (forward && !(pad & fwd)) {
			t0 = now;
			forward = false;
			heard = .35;
			if (still) {
				pos = round(pos);
				still_ms = ms;
			}
			diatom_audio_tape_cue((double)rw_last() - pos, g_ff_mute);
		} else if (down & fwd) {
			forward = used = true;
			heard = .35;
			seek = -1;
			catch_ms = 0;
			diatom_audio_tape_cue((double)rw_last() - pos, g_ff_mute);
		}
		stands = still && !forward;
		if (seek >= 0) {
			pos = pos > (double)seek ? fmax((double)seek, pos - SEEK_BY) : fmin((double)seek, pos + SEEK_BY);
			if (pos == (double)seek) {
				seek = -1;
				jog = false;
				still = stands = true;
				still_ms = ms;
			}
		} else if (ms < catch_ms) {
			t0 = now;
		} else if (!stands) {
			const long from = lround(pos);
			long cut;

			if (catch_ms) {
				catch_ms = 0;
				diatom_audio_tape_cue((double)rw_last() - pos, g_ff_mute);
			}
			speed = forward ? TAPE_FORWARD : tape_speed((now - t0) / 1000);
			pos += forward ? speed : -speed;
			/* A load or a reset on the way: where one wants to be is just
			 * before it, so it waits there a moment */
			if (!forward && (cut = rw_cut_between(from, lround(pos))) >= rw_first()) {
				pos = (double)cut;
				catch_ms = ms + CATCH_MS;
				speed = 0.0;
				if (!g_ff_mute) diatom_audio_tape_clunk();
			}
		}
		if (pos < (double)rw_first()) pos = (double)rw_first();
		if (pos > (double)rw_last()) pos = (double)rw_last();
		start = !forward && !stands && seek < 0 && pos <= (double)rw_first();
		/* Heard at four times its speed at most: past it only a hiss is left
		 * of a game's sound */
		if (start && !ended && !g_ff_mute) diatom_audio_tape_clunk();
		ended = start;
		heard = wind(heard, fmin(4.0, speed), frame_us);
		diatom_audio_tape_worn(!g_vhs || g_ff_mute || start || speed <= 0.0 ? 0.0 : 1.0,
		                       forward ? .1 : .15 + .85 * worn, false, !forward, tape_slips());
		diatom_audio_tape_play(start || speed <= 0.0 ? 0.0 : forward ? heard : -heard, frame_us);

		/* A saved tape has no pictures: one is made where it stands */
		{
			const long bare = rw_bare(lround(pos));

			if (bare >= 0) {
				const bool made = rewind_still(bare);

				rw_paste(bare, made ? frame_px() : NULL, g_frame_w, g_frame_h, g_frame_pitch,
				         g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4);
				run_for = -1;
			}
		}
		have = rw_show(lround(pos), &pic);
		/* The game goes on from the moment that is seen. A picture from long
		 * before is still seen where the core had no newer one (a screen that
		 * stood still, fast forward's frames): there the tape's place counts,
		 * and the machine is not walked back to that picture in one go. So it
		 * does with none on the tape at all. */
		at = have && fabs((double)pic.at - pos) <= SEEN_FAR ? (double)pic.at : pos;
		if (stands) {
			at = pos;
			/* The very picture: not while the button runs on, as it is run for */
			if (have && pic.at != lround(pos) && run_for != lround(pos) && !(step && !(down & (left | right)))) {
				run_for = rewind_still(lround(pos)) ? lround(pos) : -1;
				next = (double)diatom_port_now_us();
			}
			exact = run_for == lround(pos) && pic.at != run_for;
		}
		if (have) {
			const uint32_t *px;
			const int w = exact ? g_frame_w : pic.w, h = exact ? g_frame_h : pic.h;
			const int most = (w * (h >= 200 ? 1 : (200 + h - 1) / h) - 28) / 12;
			const double secs = ((double)rw_last() - pos) / fps;
			const rw_what here = stands ? rw_index_at(lround(pos)) : RW_NONE, after = rw_cut_after(lround(pos));
			/* X and what it does, at the foot: where it saves a clip, once the
			 * key is held and not tapped, and not while it is answered */
			const bool saves = keep && !clip_refused(sn->clipof);
			const bool hints = saves && !(g_pop.up && g_pop.clip) && now - began >= TAP_MS * 1000;
			tape_look l;

			hint = deck_ctl(hint, hints, frame_us / 1000.0);
			k += ((start ? .35 : 1.0) - k) * fmin(1.0, frame_us / 60000.0);
			worn += ((forward || start || stands || ms < catch_ms ? 0.0 : seek >= 0 ? 1.0 : tape_worn(speed)) - worn) *
			        fmin(1.0, frame_us / 60000.0);
			if (g_vhs) tape_name(sn->rom ? sn->rom : "", name, sizeof name, most < 24 ? most : 24);
			else name[0] = 0;
			snprintf(ago, sizeof ago, "-%d:%02d", (int)(secs + .5) / 60, (int)(secs + .5) % 60);
			l = (tape_look){ .k = g_vhs ? k * .7 : 0.0, .worn = worn < .004 ? 0.0 : worn, .forward = forward,
			                 .top = start ? "START" : forward ? "FF >>" : "REW <<", .under = ago,
			                 .foot = here ? place_name(here) : after ? place_name(after) : name };
			if (stands) {
				l.top = here ? "INDEX" : jog ? "JOG" : "STILL";
				l.slow = true;
				l.slow_ms = ms - still_ms;
				l.still = STILL_MS;
				l.still_y = still_y;
				l.k = g_vhs ? 1.0 : 0.0;
				l.gone = l.foot_gone = faded(ms - still_ms, STILL_MS, LOOK_FADE_MS);
			} else if (seek >= 0) {
				l.top = "INDEX";
				l.under = (double)seek < pos ? "<<" : ">>";
				l.forward = (double)seek > pos;
				l.foot = NULL;
			} else if (ms < catch_ms) {
				l.top = "LET GO";
				l.under = "TO UNDO";
			}
			(void)pop_look(&l);
			if (!g_vhs) {
				plain_look(&l);
				if (hints && !foot) {
					foot = true;
					if (!clipfoot_open(sn->clipfoot, g_caps.surface_w, g_caps.surface_h) && sn->clipfoot && *sn->clipfoot)
						printf("diatom: rewind: %s has no key for it\n", sn->clipfoot);
				}
				if (foot) clipfoot_show(&(clipfoot_look){ .keys = FOOT_KEEP, .ctl = hint }, ms);
			} else if (saves || (keep && g_clip_state)) {
				l.key = "X SAVE A CLIP";   /* its row is its own all the while: no line moves as it comes and goes */
				l.key_gone = 1.0 - hint;
			}
			if (exact) px = tape_draw(frame_px(), w, h, g_frame_pitch, g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4, &l, ms, &cw, &ch);
			else px = tape_draw(pic.px, w, h, (size_t)w * (size_t)pic.bpp, pic.bpp, &l, ms, &cw, &ch);
			if (px) present_copy(px, cw, ch, (size_t)cw * 4, DIATOM_PIX_XRGB8888);
		}

		if (diatom_proto_active()) {
			switch (diatom_proto_poll(&m, 0, true)) {
			case DIATOM_MSG_NONE: break;
			case DIATOM_MSG_QUIT: g_quit_requested = true; stop = true; break;
			case DIATOM_MSG_STOP: stop = true; break;
			case DIATOM_MSG_PAUSE: g_pause_requested = true; owed = true; m.kind = DIATOM_MSG_NONE; break;
			case DIATOM_MSG_FLUSH:
				diatom_proto_send(diatom_save_flush_force() ? "FLUSHED" : "ERROR\tcode=flush_failed");
				break;
			/* A state saved or loaded is of the moment the player sees: the
			 * rewind ends there first, and it is done after; so are the
			 * keys it is held by, and cheats. Any other setting is one at
			 * once, and it goes on. */
			default:
				if (tape_ends(&m) || m.kind == DIATOM_MSG_SETHOTKEYS || m.kind == DIATOM_MSG_SETCHEATS) owed = true;
				else game_msg(&m);
				break;
			}
		}
		diatom_levels_frame();
		levels_tick();
		audio_tick();
		rw_follow(lround(at));
		next += frame_us;
		if (next > (double)diatom_port_now_us()) diatom_port_sleep_us(next - (double)diatom_port_now_us());
		else next = (double)diatom_port_now_us();
	}

	{
		const uint64_t l0 = diatom_port_now_us();
		const char *how;

		/* A tap of the chord: the game goes on from where it was. As long as
		 * the key was seen held: one let go in a turn that took long (a walk
		 * back over many states) is noticed late, and no hold for it. */
		*tap = !bare && !used && !owed && !stop && g_slow > 0 && seen - began < TAP_MS * 1000;
		diatom_save_put_back();
		if (to_mark) {
			long mark_at = 0, took;
			int behind = 0;
			char last[32] = "", tries[16];

			(void)rw_marked(&mark_at);
			took = rw_last() - mark_at;
			diatom_audio_tape_moved(DIATOM_TAPE_KEEP, 0);
			diatom_audio_tape_moved(DIATOM_TAPE_LAND, took > 0 ? took : 0);
			if ((ok = rw_land_mark(&behind))) rewind_rerun(behind, true);
			if (took > 0) {
				const double s = (double)took / fps;

				snprintf(last, sizeof last, "LAST TRY %d:%04.1f", (int)(s / 60.0) % 100, fmod(s, 60.0));
			}
			snprintf(tries, sizeof tries, "TRY %d", ++g_tries);
			pop_up(tries, "", last, 1200);
			*clean = true;
			how = "back at the mark";
		} else if (undo && rw_can_undo()) {
			diatom_audio_tape_moved(DIATOM_TAPE_UNDO, 0);
			ok = rw_undo();
			pop_up("REWIND", "UNDONE", "", 0);
			how = "undone";
		} else {
			/* Off a tape that moves, the state it has there, so the game goes
			 * on at once; the very moment only where it was chosen */
			const long to = undo || *tap ? rw_last() : (still && !forward) || lround(at) >= rw_last() ? lround(at) : rw_kept(lround(at));
			const rw_what gone = to < rw_last() ? rw_cut_after(to) : RW_NONE;

			diatom_audio_tape_moved(DIATOM_TAPE_LAND, rw_last() - to);
			ok = rewind_land(to);
			if (gone) pop_up(gone == RW_LOAD ? "LOAD" : "RESET", "UNDONE", "", 0);
			else if (undo) pop_up("REWIND", "UNDONE", "", 0);
			how = *tap ? "a tap" : gone ? "landed before a cut" : "landed";
		}
		/* Not landed, it goes on from where the rewind began */
		if (!ok) {
			diatom_save_put_back();
			if (!rw_return()) {
				printf("diatom: rewind: where it began did not go in either; the game begins anew\n");
				begin_anew();
			}
		}
		diatom_save_home();
		/* A mark is a clean spot: nothing from before it is remembered */
		if (marked && ok) {
			rw_forget_undo();
			*clean = true;
		}
		printf("diatom: rewind held %.1fs, %s in %.0f ms: %ld frames kept\n", (double)(l0 - began) / 1e6,
		       !ok ? "FAILED" : how, (double)(diatom_port_now_us() - l0) / 1000.0, rw_last() - rw_first());
		fflush(stdout);
	}
	diatom_port_say(NULL);
	if (foot) clipfoot_close();
	/* Nothing of the tape is owed: the game's sound goes on from where it
	 * landed */
	diatom_audio_tape_cue(0, g_ff_mute);
	diatom_audio_tape_stop();
	diatom_audio_tape_worn(0, 0, false, false, tape_slips());
	/* A speed that was on goes on, and says so again */
	g_look_at = now_ms();
	g_wound = 1.0;
	diatom_rumble_forget();
	diatom_rumble_hold(false);
	autorate_moved();
	diatom_cheats_apply(g_core);
	idle_restart();
	rec_goes_on();
	if (owed && m.kind != DIATOM_MSG_NONE) game_msg(&m);
	return !stop;
}

/* ---- a clip shown (RUN clip=) ----
 *
 * Its tape goes on a tape of the game's own and is played as Last Time On...
 * is: the game runs again with the answers it had, so it looks and sounds as
 * it did, and any frame of it can be stood at. The game is not told of the
 * pad, and its save is a folder nobody keeps.
 *
 * A plays and stands still, L2 and R2 wind, Left and Right jump five seconds
 * (a picture, standing still; a second, while a part is set) and held run
 * through it all, Y is slow, L1 is its start, and in its first seconds the clip
 * before it, R1 the one after, X its menu, which is the launcher's (PAUSED
 * for=clip), and B is back. */
#define CLIP_JUMP      5.0       /* seconds */
#define CLIP_WIND      FOOT_WINDS /* L2 and R2 */
#define CLIP_THROUGH   2.0       /* seconds, from one end to the other */
#define CLIP_LEAST     1.0       /* the shortest part, seconds */
#define CLIP_START     3.0       /* L1 is the clip before for so long, seconds */
#define CLIP_SLOW      .5        /* Y */

typedef enum { CLIP_LOOP_OFF, CLIP_LOOP_ALL, CLIP_LOOP_PART } clip_loop;

static struct {
	bool      on;                    /* this session is a clip */
	bool      playing_on;            /* Play from Here: the game is the player's for a while */
	uint8_t  *raw;
	size_t    n;
	char      meta[CLIP_META_MOST], enc[1024];
	int       nav;
	long      at;                    /* where it stands, kept while it is played on from */
	bool      play;                  /* it runs, or will once the menu goes */
	clip_loop loop;
	double    speed;                 /* it plays at */
	bool      vhs;                   /* VHS Effect over it, which is not the game's */
	long      a, b;                  /* a part of it, for the loop */
	char      asked[12];             /* SETCLIP do=, done as the menu goes */
	/* What the frame loop is at */
	long      core;                  /* the moment the machine is at, -1 for elsewhere */
	long      snd_from, snd_to;      /* what the tape of the sound has */
	long      next;                  /* the kept state after the one it runs from */
} g_clip;

static bool clip_shown(void) { return g_clip.on && !g_clip.playing_on; }

static bool clip_msg(const diatom_msg *m)
{
	if (!g_clip.on || m->kind != DIATOM_MSG_SETCLIP) return false;
	if (!strcmp(m->clipdo, "loop")) {
		g_clip.loop = m->clipon == 1 ? CLIP_LOOP_ALL : CLIP_LOOP_OFF;
		if (m->clipon != 2) return true;
	}
	if (!strcmp(m->clipdo, "speed")) {
		g_clip.speed = fmax(.25, fmin(2.0, m->clipon / 100.0));
		printf("diatom: clip: at %gx\n", g_clip.speed);
		return true;
	}
	if (!strcmp(m->clipdo, "vhs")) {
		g_clip.vhs = g_vhs = m->clipon != 0;
		printf("diatom: clip: %s\n", g_vhs ? "on a tape" : "plain");
		return true;
	}
	/* The Sleep Timer: it stands where it is */
	if (!strcmp(m->clipdo, "stand")) {
		g_clip.play = false;
		return true;
	}
	snprintf(g_clip.asked, sizeof g_clip.asked, "%s", m->clipdo);
	return true;
}

/* Its tape in place of the one there is. False when it is no tape. */
static bool clip_load(double fps)
{
	rewind_open(fps);
	if (!rw_on() || !rw_unpack(g_clip.raw, g_clip.n)) return false;
	/* The machine it ends with, so that the tape's end is that one */
	if (!rw_began() || !rw_hold()) return false;
	g_clip.core = -1;
	g_clip.snd_from = g_clip.snd_to = -1;
	return true;
}

/* One frame of it run, from `i` frames into its cell */
static void clip_frame(int i, long at, bool keep)
{
	rw_replay(i);
	diatom_env_frame_shown(keep);
	diatom_env_frame_begin();
	g_frame_pic = false;
	g_frame_unseen = !keep;
	g_core->run();
	g_frame_unseen = false;
	rw_replay_end();
	diatom_env_frame_shown(true);
	if (keep) rw_picture(at + 1, g_frame_pic ? frame_px() : NULL, g_frame_w, g_frame_h, g_frame_pitch,
	                     g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4);
}

/* The machine at `at`, unheard. `pics`: with each picture on the way, for
 * steps back from there. */
static bool clip_go(long at, bool pics)
{
	int behind, i;

	if (g_clip.core == at) return true;
	g_clip.core = -1;
	if (at <= rw_first()) return rw_peek(at, &behind);
	if (!rw_peek_to(at, &behind)) return false;
	__atomic_store_n(&g_audio_warmup, true, __ATOMIC_RELEASE);
	for (i = 0; i < behind; i++) clip_frame(i, at - behind + i, pics || i + 1 == behind);
	__atomic_store_n(&g_audio_warmup, false, __ATOMIC_RELEASE);
	g_clip.core = at;
	return true;
}

/* The sound's tape goes on from `at`: what it had after is another's */
static void clip_sound_at(long at)
{
	if (at == g_clip.snd_to) return;
	if (g_clip.snd_from >= 0 && at > g_clip.snd_from && at < g_clip.snd_to) {
		diatom_audio_tape_moved(DIATOM_TAPE_LAND, g_clip.snd_to - at);
	} else {
		diatom_audio_tape_moved(DIATOM_TAPE_LAND, g_clip.snd_to - g_clip.snd_from);
		g_clip.snd_from = at;
	}
	g_clip.snd_to = at;
	if (diatom_audio_tape_plays()) diatom_audio_tape_cue(0, g_ff_mute);
}

/* The next frame from where it stands, heard. The kept state goes in where
 * there is one, so a core that would drift does not. */
static bool clip_run(bool seen)
{
	const long at = g_clip.at, kept = rw_kept(at);
	int left;

	if (at == kept ? !rw_cell(at, &left) : !clip_go(at, false)) return false;
	/* The next kept state is made ready in this frame, not in its own */
	if (at == kept) g_clip.next = at + left;
	else if (at == kept + 1 && g_clip.next > at) rw_follow(g_clip.next);
	clip_sound_at(at);
	clip_frame((int)(at - kept), at, seen);
	diatom_audio_tape_frame();
	g_clip.core = g_clip.snd_to = ++g_clip.at;
	return true;
}

/* The picture of where it stands in the frame's place, for the menu's own
 * picture of the game and for a recording */
static void clip_picture_here(void)
{
	const long at = g_clip.at > rw_first() ? g_clip.at : rw_first() + 1;

	g_clip.core = -1;
	(void)clip_go(at, false);
}

/* A part of it as a clip of its own */
static bool clip_trim(long a, long b, double fps)
{
	char meta[CLIP_META_MOST];
	uint8_t *raw;
	size_t n = 0;
	rw_pic p;
	bool ok;

	if (g_clip_state) return false;
	a = rw_kept(a);
	g_clip.core = -1;
	if (!clip_go(b, false) || !(raw = rw_cut_out(a, b, &n))) return false;
	g_clip.core = -1;
	if (!clip_go(a + 1, false) || !rw_show(a + 1, &p)) { free(raw); return false; }
	snprintf(meta, sizeof meta, "%s", g_clip.meta);
	clip_length(meta, sizeof meta, b - a, fps);
	(void)clip_say(meta, sizeof meta, "name", "");     /* the player's, for the whole one */
	ok = clip_give(raw, n, &p, meta);
	if (ok) printf("diatom: clip: trimmed to %.1f s\n", (double)(b - a) / fps);
	return ok;
}

/* One with the effect off: as it is, and what is said in Diatom's small line.
 * `bar`: how far a video of it has come, on a small bar at its foot, below 0
 * for none; its controls are the port's to lay over it (clipfoot.h). */
static void clip_plain(const rw_pic *p, double bar, uint64_t ms)
{
	tape_look l = { .forward = true, .gone = 1.0, .foot_gone = 1.0 };
	const uint32_t *px;
	int cw, ch;

	(void)pop_look(&l);
	plain_look(&l);
	l.bar = bar >= 0.0;
	l.at = bar;
	px = tape_draw(p->px, p->w, p->h, (size_t)p->w * (size_t)p->bpp, p->bpp, &l, ms, &cw, &ch);
	if (px) diatom_port_present(px, cw, ch, (size_t)cw * 4, DIATOM_PIX_XRGB8888, g_dst, g_filter);
}

/* A word of its keys, in the player's language; in English without the
 * launcher's file, as a check runs it */
static const char *clip_word(foot_word_id id)
{
	static const char *const EN[FOOT_WORDS] = {
		"Back", "Pause", "Play", "Slow", "Normal", "Details", "Seek", "Clip", "Rewind", "Set Start", "Set End", "SET START", "SET END", ""
	};
	const char *s = clipfoot_word(id);

	return s ? s : EN[id];
}

/* What is over a clip: the kind it is of, and how much of its controls is on */
typedef struct {
	deck_kind kind;
	double    ctl, at, len, rate, from, to;     /* in seconds; `to` 0 for no part */
} clip_over;

/* What the pictures with the effect on took, for the log: each from the kept
 * picture to the one for the port */
static struct { unsigned n; uint64_t us, most; } g_deck_took;

/* One picture of it with the effect on, its controls drawn by the code that
 * draws a film's (tapelook.h), on a page that is the whole panel. At most 30 a
 * second, as a film's. */
static void clip_deck(const rw_pic *p, const clip_over *o, uint64_t ms)
{
	const double kx = (double)DECK_W / g_caps.surface_w, ky = (double)DECK_H / g_caps.surface_h;
	static uint64_t last;
	const bool sets = o->kind >= DECK_SET_START;
	tape_look said = { 0 };
	char when[24];
	deck_view v = { .kind = o->kind, .ctl = o->ctl, .at = o->at, .len = o->len, .rate = o->rate, .from = o->from, .to = o->to, .time = when,
	                .title = clip_word(FOOT_W_TITLE), .en = clipfoot_english(), .word = clipfoot_drawn };
	const uint32_t *px;
	uint64_t t0;

	if (ms - last < 33 || !deck_page()) return;
	last = ms;
	t0 = diatom_port_now_us();
	clipfoot_time(o->at, when);
	if (!g_clip_video) {
		v.say[DECK_B] = clip_word(FOOT_W_BACK);
		v.say[DECK_A] = clip_word(o->kind == DECK_SET_START ? FOOT_W_START : sets ? FOOT_W_END : g_clip.play ? FOOT_W_PAUSE : FOOT_W_PLAY);
		v.say[DECK_SIDES] = clip_word(FOOT_W_SEEK);
		v.say[DECK_L2] = clip_word(FOOT_W_REWIND);
		if (!sets) {
			v.say[DECK_Y] = clip_word(o->rate < .99 ? FOOT_W_NORMAL : FOOT_W_SLOW);
			v.say[DECK_X] = clip_word(FOOT_W_DETAILS);
			v.say[DECK_L1] = clip_word(FOOT_W_CLIP);
		}
	}
	if (sets) v.top = clip_word(o->kind == DECK_SET_START ? FOOT_W_TAPE_START : FOOT_W_TAPE_END);
	/* What is said stands in place of the words there */
	if (pop_look(&said)) {
		v.top = said.top;
		v.under = said.under;
		v.foot = said.foot;
		v.top_gone = said.gone;
	}
	deck_put(p->px, p->w, p->h, p->bpp, g_dst.x * kx, g_dst.y * ky, g_dst.w * kx, g_dst.h * ky);
	px = deck_draw(&v, ms);
	t0 = diatom_port_now_us() - t0;
	g_deck_took.n++;
	g_deck_took.us += t0;
	if (t0 > g_deck_took.most) g_deck_took.most = t0;
	if (px)
		diatom_port_present(px, DECK_W, DECK_H, DECK_W * 4, DIATOM_PIX_XRGB8888,
		                    (diatom_rect){ 0, 0, g_caps.surface_w, g_caps.surface_h }, DIATOM_FILTER_SHARP);
}
/* A video of it, for somewhere that plays no clip: the clip run through once
 * more, unheard, as fast as the encoder takes it. B stops it, and there is
 * none. False when the clip is to be left. */
static bool clip_video(double fps)
{
	rec_spec s = { .bin = g_clip.enc, .base = g_shots, .rate = g_rec_rate, .fps = fps,
	               .max_w = g_rec_max_w, .max_h = g_rec_max_h };
	const long was = g_clip.at, end = rw_last();
	const double lasts = g_rec_rate / fps;
	uint64_t shown = 0;
	bool on = true, stopped = false;
	rec_result r;
	diatom_msg m;

	if (!g_clip.enc[0] || !g_shots[0]) { pop_up("NO VIDEO", "", "", 0); return true; }
	g_clip.at = rw_first() + 1;
	g_clip.core = -1;
	if (!clip_go(g_clip.at, false) || !frame_px()) goto failed;
	s.aspect = !g_dual && g_dst.w > 0 && g_dst.h > 0 ? (double)g_dst.w / g_dst.h : g_base_aspect;
	s.w = g_frame_w;
	s.h = g_frame_h;
	s.fmt = g_policy.pixfmt;
	if (!rec_start(&s)) goto failed;
	rec_turn(frame_px(), g_frame_w, g_frame_h, g_frame_pitch, g_policy.pixfmt, lasts);
	/* What the core makes is the recorder's, and nothing of it is heard */
	diatom_audio_tape_cue(0, true);
	g_clip_video = true;
	clipfoot_show(NULL, 0);
	while (g_clip.at < end && !stopped && on && !g_terminate && !diatom_port_should_quit()) {
		if (!clip_run(true)) break;
		rec_turn(g_frame_pic ? frame_px() : NULL, g_frame_w, g_frame_h, g_frame_pitch, g_policy.pixfmt, lasts);
		rec_keep_up();
		if (diatom_port_now_us() - shown < 33000) continue;
		shown = diatom_port_now_us();
		{
			const clip_over o = { .kind = DECK_PLAY, .ctl = 1, .rate = 1, .at = (double)(g_clip.at - rw_first()) / fps,
			                      .len = (double)(end - rw_first()) / fps };
			rw_pic p;

			pop_up("SAVING", "VIDEO", "B CANCELS", 0);
			if (!rw_show(g_clip.at, &p)) continue;
			if (g_vhs && !g_dual) clip_deck(&p, &o, shown / 1000);
			else clip_plain(&p, o.at / o.len, shown / 1000);
		}
		diatom_audio_tape_play(0.0, 33000.0);
		diatom_env_input_poll();
		stopped = (diatom_env_input_state() & DIATOM_BIT(DIATOM_BTN_B)) != 0;
		(void)idle_note_input(true, false);
		if (diatom_proto_active()) {
			switch (diatom_proto_poll(&m, 0, true)) {
			case DIATOM_MSG_NONE: break;
			case DIATOM_MSG_QUIT: g_quit_requested = true; on = false; break;
			case DIATOM_MSG_STOP: on = false; break;
			case DIATOM_MSG_FLUSH: diatom_proto_send("FLUSHED"); break;
			case DIATOM_MSG_PAUSE: g_pause_requested = true; break;
			default: if (!tape_ends(&m)) game_msg(&m); break;
			}
		}
		diatom_levels_frame();
		levels_tick();
	}
	g_clip_video = false;
	{
		const bool all = g_clip.at >= end;

		if (!rec_finish(&r)) goto failed;
		if (!all && r.saved && !unlink(r.path)) r.saved = false;
		if (r.saved) {
			printf("diatom: clip: a video of it, %s: %.1f s, %.1f MB\n", r.path, (double)r.ms / 1000, (double)r.bytes / 1e6);
			diatom_proto_send("CLIP\tpath=%s", r.path);
			pop_up("VIDEO", "SAVED", "", 0);
		} else if (!all) {
			pop_up("NO VIDEO", "", "", 0);
		} else {
			printf("diatom: clip: no video of it: %s\n", r.why);
			pop_up("VIDEO", "FAILED", "", 0);
		}
	}
	fflush(stdout);
	g_clip.at = was;
	return on;
failed:
	g_clip.at = was;
	pop_up("VIDEO", "FAILED", "", 0);
	return true;
}

static void power_trouble(const char *why, uint64_t now)
{
	if (g_power_level == DIATOM_POWER_FULL || now < g_power_calm_us) return;
	g_power_level--;
	diatom_port_power(g_power_level);
	g_power_calm_us = now + 1000000;
	printf("diatom: power up to %s after %s\n",
	       g_power_level == DIATOM_POWER_FULL ? "full" : "medium", why);
}

/* False when it is over: B, L1 and R1, or the launcher. True where the player
 * plays the game on from it. */
static bool clip_show(const diatom_session *sn, double fps, double frame_us, bool locked, int audio_cap)
{
	const double depth_us = audio_cap > 0 && g_caps.audio_rate > 0 ? pace_depth_frames(audio_cap) * 1e6 / g_caps.audio_rate : 0.0;
	const uint32_t A = DIATOM_BIT(DIATOM_BTN_A), B = DIATOM_BIT(DIATOM_BTN_B), X = DIATOM_BIT(DIATOM_BTN_X);
	const uint32_t Y = DIATOM_BIT(DIATOM_BTN_Y), L1 = DIATOM_BIT(DIATOM_BTN_L1), R1 = DIATOM_BIT(DIATOM_BTN_R1);
	const uint32_t L2 = DIATOM_BIT(DIATOM_BTN_L2), R2 = DIATOM_BIT(DIATOM_BTN_R2), MENU = DIATOM_BIT(DIATOM_BTN_MENU);
	const uint32_t left = DIATOM_BIT(DIATOM_BTN_LEFT), right = DIATOM_BIT(DIATOM_BTN_RIGHT);
	enum { WHOLE, SET_A, SET_B } part = WHOLE;      /* A sets a part's start, then its end */
	bool part_trims = false, going = false, on = true, menu = false;
	bool stepped = false;           /* a picture at a time: each one as the game drew it */
	double pos, owed = 0, lead = 0, heard = 0, wound = 1.0;
	uint64_t side_ms = 0, ctl_until, ctl_at, shown_at = 0;
	double ctl = 1;                 /* how much of its controls is on, as a film's */
	const uint64_t refused = diatom_audio_dropped();
	size_t q_min = SIZE_MAX, q_max = 0;
	unsigned resyncs = 0, turns = 0;
	uint64_t began, paused = 0;
	long part_a = 0, stood = -1;
	unsigned levels_was = diatom_levels_presses();
	uint32_t was;
	double next;
	diatom_msg m;

	g_clip.playing_on = false;
	if (!clip_load(fps)) {
		printf("diatom: clip: its tape did not go in\n");
		diatom_proto_send("ERROR\tcode=clip_refused\twhy=broken");
		return false;
	}
	{
		const long first = rw_first(), last = rw_last();

		if (g_clip.at < first || g_clip.at > last) g_clip.at = first;
		if (g_clip.b > last || g_clip.a >= g_clip.b) g_clip.a = g_clip.b = 0;
	}
	g_vhs = g_clip.vhs;
	diatom_rumble_hold(true);
	tape_begin();
	diatom_env_input_poll();
	was = diatom_env_input_state();
	pos = (double)g_clip.at;
	ctl_at = now_ms();
	ctl_until = ctl_at + DECK_STAYS_MS;
	deck_reset(false, ctl_at);
	memset(&g_deck_took, 0, sizeof g_deck_took);
	began = diatom_port_now_us();
	next = (double)began;
	printf("diatom: clip: shown from %.1f s\n", (pos - (double)rw_first()) / fps);
	fflush(stdout);
	while (on && !going && !diatom_port_should_quit() && !g_terminate) {
		const uint64_t now = diatom_port_now_us(), ms = now / 1000;
		const long first = rw_first(), last = rw_last();
		const unsigned levels = diatom_levels_presses();
		const double speed = g_clip.speed;
		uint32_t pad, down, up;
		bool wind_back, wind_on, through = false, ran = false, deaf;
		double late;
		rw_pic pic;

		diatom_env_input_poll();
		pad = diatom_env_input_state();
		deaf = idle_note_input((pad | diatom_env_pressed()) || levels != levels_was || diatom_env_sticks_pushed(), pad != 0);
		levels_was = levels;
		if (deaf) pad = 0;
		down = pad & ~was;
		up = was & ~pad;
		was = pad;
		if (pad) ctl_until = ms + DECK_STAYS_MS;

		/* MENU's chords: the picture, or the lock over it */
		if (g_mc_acts) {
			if (g_mc_acts & (1u << MCHORD_SHOT)) snprintf(g_clip.asked, sizeof g_clip.asked, "frame");
			if (g_mc_acts & (1u << MCHORD_LOCK)) {
				snprintf(g_pause_for, sizeof g_pause_for, "lock");
				g_pause_requested = diatom_proto_active();
			}
			g_mc_acts = 0;
			menu = false;
		}
		if (down & MENU) menu = true;

		if (part != WHOLE) {
			if (down & B) {
				part = WHOLE;
			} else if (down & A) {
				if (part == SET_A) {
					part_a = lround(pos);
					part = SET_B;
					printf("diatom: clip: and its end\n");
					fflush(stdout);
				} else if (pos - (double)part_a < CLIP_LEAST * fps) {
					pop_up("TOO SHORT", "", "", 0);
				} else {
					part = WHOLE;
					if (!part_trims) {
						g_clip.loop = CLIP_LOOP_PART;
						g_clip.a = part_a;
						g_clip.b = lround(pos);
						g_clip.at = part_a;
						pos = (double)part_a;
						g_clip.play = true;
					} else {
						const long end = lround(pos);

						pop_up(clip_trim(part_a, end, fps) ? "SAVING" : "CLIP", g_clip_state ? "" : "FAILED", "", 0);
						next = (double)diatom_port_now_us();
					}
				}
			}
		} else {
			if (down & B) {
				diatom_proto_send("CLIP\tgo=back");
				on = false;
				break;
			}
			/* Some seconds in, L1 is its own start, as a film's is */
			if ((down & L1) && (!(g_clip.nav & 1) || pos - (double)first > CLIP_START * fps)) {
				pos = (double)first;
				stepped = false;
			} else if (down & (L1 | R1)) {
				if (g_clip.nav & (down & L1 ? 1 : 2)) {
					diatom_proto_send("CLIP\tgo=%s", down & L1 ? "prev" : "next");
					on = false;
					break;
				}
				pop_up("NO MORE", "CLIPS", "", 0);
			}
			if (down & A) {
				g_clip.play = !g_clip.play;
				if (g_clip.play && pos >= (double)last) pos = (double)(g_clip.loop == CLIP_LOOP_PART ? g_clip.a : first);
				stepped = false;
			}
			if (down & Y) {
				wound = speed;
				g_clip.speed = speed < .99 ? 1.0 : CLIP_SLOW;
			}
		}
		if ((down & X) || (menu && (up & MENU))) {
			menu = false;
			/* What its menu says of the loop, before the pause */
			diatom_proto_send("CLIP\tloop=%d\tspeed=%d\tvhs=%d", (int)g_clip.loop, (int)lround(g_clip.speed * 100), g_clip.vhs);
			snprintf(g_pause_for, sizeof g_pause_for, "clip");
			g_pause_requested = diatom_proto_active();
		}

		/* Left and right: a jump or a picture as they are let go, and held,
		 * through the clip from one end to the other */
		if (down & (left | right)) side_ms = ms;
		if ((pad & (left | right)) && side_ms && ms - side_ms >= STEP_FIRST_MS) {
			const double by = (double)(last - first) / (CLIP_THROUGH * fps);

			pos += pad & left ? -by : by;
			through = true;
		} else if ((up & (left | right)) && side_ms && ms - side_ms < STEP_FIRST_MS) {
			pos = round(pos) + (up & left ? -1.0 : 1.0) * (part != WHOLE ? fps : g_clip.play ? CLIP_JUMP * fps : 1.0);
			stepped = !g_clip.play && part == WHOLE;
		}
		if (!(pad & (left | right))) side_ms = 0;
		wind_back = (pad & L2) && !through;
		wind_on = (pad & R2) && !wind_back && !through;
		pos = fmax((double)first, fmin((double)last, pos));

		if (wind_back) {
			/* Its sound back too, as far as the tape of it goes */
			const bool has = g_clip.snd_from >= 0 && pos > (double)g_clip.snd_from && pos <= (double)g_clip.snd_to;

			if (down & L2) {
				heard = .35;
				diatom_audio_tape_cue(has ? (double)g_clip.snd_to - pos : 0, g_ff_mute);
			}
			heard = wind(heard, CLIP_WIND, frame_us);
			pos = fmax((double)first, pos - heard);
			diatom_audio_tape_worn(g_vhs && !g_ff_mute && has ? 1.0 : 0.0, .4, false, true, tape_slips());
			diatom_audio_tape_play(has && pos > (double)first ? -heard : 0.0, frame_us);
		} else if (!through && (wind_on || g_clip.play) && pos < (double)last) {
			const double want = wind_on ? CLIP_WIND : g_clip.speed;
			const bool plain = want == 1.0 && wound > .98 && wound < 1.02;
			int k = 0, n;

			wound = wind(wound, want, frame_us);
			if (lround(pos) != g_clip.at || pos != (double)g_clip.at) g_clip.at = lround(pos);
			if (plain) {
				/* What the tape has after here, wound back over, is not heard */
				if (diatom_audio_tape_plays()) {
					clip_sound_at(g_clip.at);
					diatom_audio_tape_stop();
				}
				owed = 1.0;
			} else {
				if (!diatom_audio_tape_plays()) { diatom_audio_tape_cue(0, g_ff_mute); lead = 0; }
				owed += wound;
			}
			/* A core that is too slow for all of them runs those it can */
			for (n = (int)owed; k < n && g_clip.at < last; k++) {
				if (k && (double)(diatom_port_now_us() - now) > frame_us * .8) break;
				if (!clip_run(k + 1 == n || g_clip.at + 1 == last || (g_clip.at & 1))) {
					printf("diatom: clip: a state of it was refused\n");
					diatom_proto_send("ERROR\tcode=clip_refused\twhy=broken");
					on = false;
					break;
				}
				if (!wind_on && g_clip.loop == CLIP_LOOP_PART && g_clip.at == g_clip.b) { k++; break; }
			}
			owed = plain ? 0.0 : fmin(owed - k, 1.0);
			pos = (double)g_clip.at;
			ran = true;
			if (!plain) {
				lead += (fmax(-1.0, fmin(1.0, diatom_audio_tape_behind() - fmax(1.0, wound) - 1.0)) * .05 - lead) * .1;
				diatom_audio_tape_worn(g_vhs && !g_ff_mute ? 1.0 : 0.0, .2, want < 1.0, false, tape_slips());
				diatom_audio_tape_play((k || wound < 1.0 ? (wound < 1.0 ? wound : (double)k) : 0.0) * (1.0 + lead), frame_us);
			} else {
				diatom_audio_tape_worn(0, 0, false, false, tape_slips());
			}
			/* Its end, or the part's */
			if (!wind_on && g_clip.play) {
				if (g_clip.loop == CLIP_LOOP_PART && pos >= (double)g_clip.b && g_clip.at == g_clip.b) pos = (double)g_clip.a;
				else if (pos >= (double)last && g_clip.loop != CLIP_LOOP_OFF)
					pos = (double)(g_clip.loop == CLIP_LOOP_PART ? g_clip.a : first);
				else if (pos >= (double)last) {
					g_clip.play = false;
				}
			}
		} else {
			if (!diatom_audio_tape_plays()) diatom_audio_tape_cue(0, g_ff_mute);
			diatom_audio_tape_worn(0, 0, false, false, tape_slips());
			diatom_audio_tape_play(0.0, frame_us);
			wound = 1.0;
		}

		/* The picture: run for where there is none. Winding and running
		 * through take one a second of what was not played yet; standing
		 * still it is the very one. */
		if (!ran) {
			const long at = lround(pos);
			const long bare = rw_bare(at);
			const bool moves = wind_back || through;

			if (moves ? bare >= 0 : stood != at && (!rw_show(at, &pic) || pic.at != at)) {
				const long to = moves ? bare : at > first ? at : first + 1;

				if (!clip_go(to, !moves)) {
					diatom_proto_send("ERROR\tcode=clip_refused\twhy=broken");
					on = false;
					break;
				}
				/* A frame the core drew nothing in is asked for once */
				if (moves) rw_paste(to, g_frame_pic ? frame_px() : NULL, g_frame_w, g_frame_h, g_frame_pitch,
				                    g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4);
				next = fmax(next, (double)diatom_port_now_us() - frame_us);
			}
			if (!moves) stood = at;
			g_clip.at = at;
		} else {
			stood = -1;
		}
		ctl = deck_ctl(ctl, !g_clip.play || ms < ctl_until, (double)(ms - ctl_at));
		ctl_at = ms;
		{
			const bool deck = g_vhs && !g_dual, slow = g_clip.speed < .99;
			clip_over o = { .ctl = ctl, .at = (pos - (double)first) / fps, .len = (double)(last - first) / fps, .rate = g_clip.speed };
			const clipfoot_look foot = {
				.keys = part == SET_A ? FOOT_SET_START : part == SET_B ? FOOT_SET_END
				      : g_clip.play ? slow ? FOOT_PLAYS_SLOW : FOOT_PLAYS : slow ? FOOT_STANDS_SLOW : FOOT_STANDS,
				.plays = g_clip.play, .disc = !g_clip.play && !wind_back && !wind_on && part == WHOLE && !stepped,
				.winds = wind_back ? -1 : wind_on, .at = o.at, .len = o.len, .rate = o.rate, .ctl = ctl };

			o.kind = wind_back ? DECK_REW : wind_on ? DECK_FF : part == SET_A ? DECK_SET_START : part == SET_B ? DECK_SET_END
			       : !g_clip.play ? stepped ? DECK_JOG : DECK_STILL : slow ? DECK_SLOW : DECK_PLAY;
			if (part == SET_B) {
				o.from = ((double)part_a - (double)first) / fps;
				o.to = fmax(o.at, o.from + .01);
			} else if (part == WHOLE && g_clip.loop == CLIP_LOOP_PART) {
				o.from = (double)(g_clip.a - first) / fps;
				o.to = (double)(g_clip.b - first) / fps;
			}
			/* Nothing of its own on it: the core's picture, as in the game */
			if (ran && g_frame_pic && !g_pop.up && (!deck || (o.kind == DECK_PLAY && ctl <= 0 && deck_shown() <= 0)))
				diatom_port_present(frame_px(), g_frame_w, g_frame_h, g_frame_pitch, g_policy.pixfmt, g_dst, g_filter);
			else if (rw_show(g_clip.at, &pic)) {
				if (deck) clip_deck(&pic, &o, ms);
				else clip_plain(&pic, -1, ms);
			}
			clipfoot_show(deck ? NULL : &foot, ms);
			shown_at = diatom_port_now_us();
		}

		if (diatom_proto_active()) {
			switch (diatom_proto_poll(&m, 0, true)) {
			case DIATOM_MSG_NONE: break;
			case DIATOM_MSG_QUIT: g_quit_requested = true; on = false; break;
			case DIATOM_MSG_STOP: on = false; break;
			case DIATOM_MSG_PAUSE: g_pause_requested = true; break;
			/* Nothing of a clip is to be kept */
			case DIATOM_MSG_FLUSH: diatom_proto_send("FLUSHED"); break;
			default: if (!tape_ends(&m)) game_msg(&m); break;
			}
		}
		if (on && take_pause_request()) {
			const uint64_t from = diatom_port_now_us();

			clip_picture_here();
			diatom_port_say(NULL);
			clipfoot_show(NULL, 0);
			on = menu_pause(sn);
			g_paused_preview = NULL;
			diatom_rumble_hold(true);
			diatom_audio_prime();
			diatom_env_input_poll();
			was = diatom_env_input_state();
			(void)diatom_env_pressed();
			g_mc_acts = 0;
			stood = -1;
			ctl = 1;
			ctl_at = now_ms();
			ctl_until = ctl_at + DECK_STAYS_MS;
			next = (double)diatom_port_now_us();
			paused += (uint64_t)next - from;
		}
		if (on && g_clip.asked[0]) {
			char what[sizeof g_clip.asked];

			memcpy(what, g_clip.asked, sizeof what);
			g_clip.asked[0] = '\0';
			if (!strcmp(what, "here")) {
				going = true;
			} else if (!strcmp(what, "lock")) {
				snprintf(g_pause_for, sizeof g_pause_for, "lock");
				g_pause_requested = diatom_proto_active();
			} else if (!strcmp(what, "frame")) {
				shot_job *j = calloc(1, sizeof *j);

				clip_picture_here();
				if (j && g_shots[0] && frame_px() && rw_show(g_clip.at, &pic) &&
				    shot_pixels(j, pic.px, pic.w, pic.h, (size_t)pic.w * (size_t)pic.bpp, pic.bpp)) {
					shot_name(j->path, sizeof j->path, ".png");
					shot_give(j);
				} else {
					free(j);
				}
			} else if (!strcmp(what, "trim") || !strcmp(what, "loop")) {
				part = SET_A;
				part_trims = what[0] == 't';
				g_clip.play = false;
				printf("diatom: clip: a part's start is asked for\n");
				fflush(stdout);
			} else if (!strcmp(what, "video")) {
				on = clip_video(fps);
				pos = (double)g_clip.at;
				was = diatom_env_input_state() | B;
				stood = -1;
				next = (double)diatom_port_now_us();
			}
		}
		clip_poll(false);
		shot_poll();
		diatom_levels_frame();
		levels_tick();
		audio_tick();
		/* As a game is paced at 1x (the frame loop): its sound's rate held
		 * to what the device plays, the display's lock, the debt of a late
		 * frame no deeper than the sound queue, and more power for one */
		if (ran && !diatom_audio_tape_plays()) {
			const size_t q = diatom_port_audio_queued();

			if (q < q_min) q_min = q;
			if (q > q_max) q_max = q;
			diatom_audio_sync();
		}
		turns++;
		next += frame_us;
		if (locked && ran && (double)diatom_port_now_us() < next) {
			uint64_t vb;
			double per;

			if (diatom_port_vblank(&vb, &per)) {
				frame_us = per;
				next += pace_phase_step((double)shown_at, (double)vb, per, per / 2, PACE_PHASE_GAIN, per * PACE_PHASE_MAX_FRAC);
			}
		}
		late = (double)diatom_port_now_us() - next;
		if (late < 0) {
			diatom_port_sleep_us(-late);
		} else {
			double keep;
			const pace_late how = pace_when_late(late, frame_us, depth_us, &keep);

			if (ran && late > frame_us) power_trouble("a late frame", (uint64_t)(next + late));
			next += late - keep;
			/* A jump, or its first moment: the device ran dry meanwhile */
			if (how == PACE_RESYNC) {
				resyncs++;
				if (!diatom_audio_tape_plays()) diatom_audio_prime();
			}
		}
	}
	g_vhs = g_vhs_game;
	diatom_port_say(NULL);
	if (q_max)
		printf("diatom: clip: its sound queued %zu to %zu, %llu frame(s) of it refused, %u resync(s)\n", q_min, q_max,
		       (unsigned long long)(diatom_audio_dropped() - refused), resyncs);
	{
		const double secs = (double)(diatom_port_now_us() - began - paused) / 1e6;

		printf("diatom: clip: %u turns in %.2fs = %.2f a second (%.2f wanted), %.2fs in its menu\n", turns, secs, secs > 0 ? turns / secs : 0,
		       1e6 / frame_us, (double)paused / 1e6);
	}
	if (g_deck_took.n)
		printf("diatom: clip: on a tape %u picture(s), %.2f ms each, %.2f ms at most\n", g_deck_took.n,
		       (double)g_deck_took.us / 1000 / g_deck_took.n, (double)g_deck_took.most / 1000);
	diatom_audio_tape_worn(0, 0, false, false, tape_slips());
	if (going) {
		/* The game from here, the player's until MENU: the tape goes with it,
		 * so it can be rewound, and the clip is there again as it was */
		going = rewind_land(g_clip.at);
		rw_forget_undo();
		diatom_audio_tape_close();
		diatom_audio_tape_open(g_rw_has > 0 ? g_rw_has : 1.0, fps);
		g_clip.playing_on = going;
		g_clip.play = false;
		if (!going) diatom_proto_send("ERROR\tcode=clip_refused\twhy=broken");
		else pop_up("PRACTICE", "", "MENU GOES BACK", 1200);
		printf("diatom: clip: played on from %.1f s\n", (double)(g_clip.at) / fps);
		fflush(stdout);
	} else if (diatom_audio_tape_plays()) {
		diatom_audio_tape_stop();
	}
	diatom_rumble_forget();
	diatom_rumble_hold(false);
	autorate_moved();
	diatom_cheats_apply(g_core);
	idle_restart();
	return going;
}

/* RUN clip=, once its game is up: false, and said why, for one that is not to
 * be shown here */
static bool clip_open(const diatom_session *sn)
{
	char core[128], ver[128], shelf[8];

	free(g_clip.raw);
	memset(&g_clip, 0, sizeof g_clip);
	g_vhs = g_vhs_game;
	clipfoot_close();
	if (!sn->clip) return true;
	g_clip.on = true;
	g_clip.nav = sn->clipnav;
	g_clip.play = true;
	g_clip.speed = 1.0;
	g_clip.vhs = sn->clipvhs != 0;
	snprintf(g_clip.enc, sizeof g_clip.enc, "%s", sn->clipenc ? sn->clipenc : "");
	if (!clipfoot_open(sn->clipfoot, g_caps.surface_w, g_caps.surface_h) && sn->clipfoot && *sn->clipfoot)
		printf("diatom: clip: %s has no controls for it\n", sn->clipfoot);
	if (!(g_clip.raw = clip_tape(sn->clip, g_clip.meta, sizeof g_clip.meta, &g_clip.n))) {
		printf("diatom: clip: %s is not whole\n", sn->clip);
		diatom_proto_send("ERROR\tcode=clip_refused\twhy=broken");
		return false;
	}
	(void)clip_said(g_clip.meta, "core", core, sizeof core);
	(void)clip_said(g_clip.meta, "version", ver, sizeof ver);
	(void)clip_said(g_clip.meta, "shelf", shelf, sizeof shelf);
	if (!diatom_state_fits(g_core, core, ver, shelf[0] == '1')) {
		printf("diatom: clip: %s was made by %s %s\n", sn->clip, core, ver);
		diatom_proto_send("ERROR\tcode=clip_refused\twhy=version");
		return false;
	}
	printf("diatom: clip: %s\n", sn->clip);
	fflush(stdout);
	return true;
}

/* The player's zone, which a cartridge's clock reads through localtime. This
 * process is started by launch.sh, which has no zone to give it, so the
 * launcher sends it with every game: a Diatom that has restarted since the
 * last one has forgotten. Said in the log when it changes. */
static void apply_zone(const char *tz)
{
	static char current[64];
	char offset[48] = "";
	struct tm tm;
	time_t now;

	if (!tz[0] || !strcmp(tz, current)) return;
	snprintf(current, sizeof current, "%s", tz);
	setenv("TZ", tz, 1);
	tzset();
	now = time(NULL);
	if (localtime_r(&now, &tm)) strftime(offset, sizeof offset, "%z %Z", &tm);
	fprintf(stderr, "diatom: time zone %s, %s\n", tz, offset);
}

/* A start refused before RUNNING: the loading picture, if it came, stops, and
 * the display it took goes back before ERROR says the launcher may draw. The
 * picture stays on the panel until the launcher's next frame. */
static void load_refused(void)
{
	if (diatom_loading_end()) present_stop(DIATOM_PARK_KEEP);
}

/* `path` names a file right in the folder `dir`: where a temporary game's
 * pause preview has to be, as it writes nothing anywhere else */
static bool file_in(const char *dir, const char *path)
{
	const size_t n = strlen(dir);

	return !strncmp(path, dir, n) && path[n] == '/' && path[n + 1] && path[n + 1] != '.' && !strchr(path + n + 1, '/');
}

/* RUN paused=1 (diatom.h): the start of a game the launcher has paused at
 * once, its start straight back into a game with its menu up, and its Link
 * Cable page after a start again on Gambatte. The launcher sent PAUSE after
 * the game's other lines, and the frame loop reads one line a turn, so the
 * game ran about ten frames before the PAUSE was read, the warmup's three
 * seen and the rest seen and heard: it came back for a moment, then paused
 * (9 frames and 6 writes of its sound on the desktop port, test/startpaused.py).
 *
 * The warmup has run, unseen and unheard (run_session_inner). A GPU core's
 * state went in after it, so one more frame, unheard, draws it. Then the
 * launcher's lines, each as the frame loop takes it, up to its PAUSE: the
 * display's mode, the border, the levels, the map, Auto Off. The PAUSE is
 * the launcher's own end of them, so nothing here waits on a time. Then one
 * frame on the panel, the one the game is paused at, already in the mode and
 * the border the lines set, and the menu's pause, PREVIEW and PAUSED as for
 * MENU. False when the game is not to go on: STOP or QUIT meanwhile, or a
 * termination. The launcher gone (HANGUP) goes on with the game, as its menu
 * does (menu_pause_inner). */
static bool start_paused(const diatom_session *sn)
{
	if (diatom_hw_active()) {
		g_frame_fresh = false;
		__atomic_store_n(&g_audio_warmup, true, __ATOMIC_RELEASE);
		diatom_env_frame_begin();
		g_core->run();
		__atomic_store_n(&g_audio_warmup, false, __ATOMIC_RELEASE);
	}
	g_turn_sound = 0;
	printf("diatom: the game starts paused; the launcher's lines first\n");
	for (;;) {
		diatom_msg m;
		diatom_msg_kind k;

		if (g_terminate) return false;
		k = diatom_proto_poll(&m, g_pair ? PAIR_LOOK_MS : -1, true);
		if (k != DIATOM_MSG_STOP && k != DIATOM_MSG_QUIT && pair_lost()) return false;
		if (k == DIATOM_MSG_PAUSE) break;
		if (k == DIATOM_MSG_STOP) return false;
		if (k == DIATOM_MSG_QUIT) {
			g_quit_requested = true;
			return false;
		}
		if (k == DIATOM_MSG_HANGUP) return !g_pair;
		game_msg(&m);
	}
	/* A software core's frame is the warmup's last, kept in g_frame_buf; a GPU
	 * core's the one drawn above */
	present_frame(diatom_hw_active() ? g_frame_fresh : true);
	/* The menu is the launcher's, at the governor's clock and under no
	 * ceiling, as from the frame loop */
	diatom_port_fast_clock(false, false);
	diatom_port_power(DIATOM_POWER_FULL);
	return menu_pause(sn);
}

/* The state the game was to go on from, refused by the core: the game
 * starts as it would with none, and the launcher hears which (REFUSED), so
 * the auto state this game writes as it ends does not go over the one
 * refused, and where it was left with it */
static void state_refused(const char *path)
{
	printf("diatom: no usable state at %s; starting the game normally\n", path);
	diatom_proto_send("REFUSED\tpath=%s", path);
}

/* ---- a match with another handheld (netplay.h) ------------------------- */

static bool match_leave(void) { return g_terminate || diatom_proto_stop_waiting(); }

/* No game came of it, and the launcher still has the display */
static int match_refused(void)
{
	static const char *const word[] = {
		[MATCH_NONE] = "match", [MATCH_LOST] = "linklost", [MATCH_DIFFERS] = "differs",
		[MATCH_REFUSED] = "match", [MATCH_LEFT] = "left",
	};

	load_refused();
	if (g_core->game_loaded) diatom_core_stop(g_core);
	diatom_proto_send("ERROR\tcode=%s", word[diatom_match_over()]);
	return 4;
}

/* One turn of it: this handheld's pad for the next frame is on its way, once,
 * and the frame runs when the other one's is here. While it is not, the turn
 * is short and has no frame, and everything else a turn does goes on: the
 * keys, the levels, MENU, the launcher's lines. `waited` is whether the frame
 * was held up. */
static diatom_match_turn match_turn(bool *waited)
{
	diatom_match_turn t;

	if (!diatom_match_offered()) {
		diatom_env_frame_begin();
		diatom_match_offer();
	}
	t = diatom_match_look(false);
	*waited = t != MATCH_RUN;
	if (t == MATCH_WAIT) t = diatom_match_look(true);
	if (t != MATCH_RUN) diatom_env_keys_poll();
	return t;
}

static int run_session_inner(const diatom_session *sn)
{
	struct retro_system_av_info av;
	struct retro_system_info si;
	double   frame_us, next_us;
	uint64_t t_start, paused_us = 0;   /* menu time, excluded from the rate */
	uint32_t buttons = 0, prev_buttons = 0, held_at_entry = 0;
	unsigned levels_was = diatom_levels_presses();
	uint32_t sel_took = 0;      /* shoulders SELECT's chords took this turn */
	uint32_t stick_hold = 0;    /* Stick While Held buttons held as one (not a chord's) */
	uint32_t sty_wait = 0;      /* d-pad and A held as the stylus came on */
	bool     menu_armed = false, menu_chorded = false, menu_up = false;
	uint64_t menu_up_us = 0;    /* when the MENU that is armed came up */
	bool     state_late;        /* the state goes in after the warmup */
	bool     resumed = false;   /* and it went in */
	bool     saved = true;      /* the state on exit, when one was asked for */
	bool     state_lost = false;   /* the card did not take the state at the end */
	long     fast_frames = 0, fast_unshown = 0;
	double   fast_us = 0.0;        /* the wall clock's time in fast turns */
	/* frameskip=late: frames run late and left undrawn, and how many in a
	 * row the last of them was. */
	long     late_unshown = 0;
	/* frameskip=late for a core paced by its sound: how far its turns' work
	 * has fallen behind the sound they brought (the frame loop, below) */
	double   sound_debt_us = 0.0;
	int      late_row = 0;
	pace_leave leave = { 0 };          /* fast, a core paced by its sound: one picture left out in a call, or none */
	double   call_us[2] = { 0 }, call_made[2] = { 0 };   /* ... and what a call of each took and made */
	/* frameskip=steady: frames still to go at every second one drawn, from
	 * the last that started late */
	int      steady_left = 0;
	bool     last_shown = true;
	/* What retro_run cost in all, drawn and undrawn apart, for the summary:
	 * the paced rate says only that the loop kept up, this says by how much -
	 * the one number that compares a container with a device. */
	double   run_us_shown = 0.0, run_us_unshown = 0.0;
	long     run_n_shown = 0, run_n_unshown = 0;
	/* What a core frame costs, run to be shown and run to be skipped, kept
	 * apart because skipping the drawing is the point (see the batch below).
	 * For a core that doesn't skip they come out the same. */
	double   shown_us = 0.0, unshown_us = 0.0;
	/* The step in force, measured: what it reached, how long it was held, and
	 * any audio dropped while it was - logged when it changes and at exit. */
	long     step_frames = 0;
	double   step_us = 0.0;        /* the wall clock's time in this step's turns */
	struct step_sleep step_sleep = { 0 };   /* ... and how the loop slept in it */
	bool     turn_short = false;   /* the last fast turn ran short of the step's frames */
	uint64_t step_t0 = 0, step_drop0 = 0, step_pause0 = 0;
	/* Sound dropped at 1x so far, and whether the last turn ran fast, for
	 * the power ceiling (power_trouble) */
	uint64_t power_drops = 0;
	bool     power_fast = false;
	/* Refreshes missed with the frame ready (src/flipwatch.h): the watch,
	 * the clocks it holds at their tops for the rest of the game, and the
	 * port's count at the game's start, for the summary */
	flipwatch fw;
	bool     held = false;
	unsigned missed0 = 0;
	long     locked_at = 0;     /* frame the current rect was computed on */
	/* The sound rate the resampler uses: the announced one, or what the core
	 * really sends where that is known to differ (sound_rate). */
	double   audio_rate = 0.0;
	double   core_sound_rate = 0.0;   /* audio_rate before the display lock scales it */
	emumeter em;                      /* the overlay's numbers and the now file's counter */
	bool     sound_paced = false;   /* paced_by_sound: this core's turns last its sound */
	/* The display lock (src/pace.h): the panel's rate over the core's when
	 * this game runs at the panel's, one frame a refresh; 0 when it runs at
	 * its own. t_shown: when the last drawn frame was handed over, for the
	 * lock's phase. */
	double   lock = 0;
	uint64_t t_shown = 0;
	uint64_t rec_fast_t = 0;    /* previous fast turn on the recording clock */
	double   rec_lasts = 0;     /* this turn on a recording's clock (src/rec.h) */

	/* Every game starts from identity and from an unknown level, so a launcher
	 * that sends no map gets no map, and the first poll reports where the
	 * levels actually are without being asked. */
	diatom_input_reset_map();
	diatom_input_set_stick(sn->dpad_stick);
	if (sn->dpad_stick)
		printf("diatom: the d-pad is the %s; SELECT, then the d-pad, its D-pad\n",
		       sn->stick_pad ? "d-pad until a stick button turns it" : "left stick");
	if (!sn->dpad_stick && sn->stick_toggle) {
		diatom_input_set_stick_toggle(sn->stick_toggle == 2);
		printf("diatom: the d-pad is the %s; a Stick On/Off button turns it into the %s\n",
		       sn->stick_toggle == 2 ? "left stick" : "d-pad",
		       sn->stick_toggle == 2 ? "d-pad" : "left stick");
	} else if (!sn->dpad_stick && sn->stick_plain) {
		stick_set("plain", false);
		printf("diatom: the d-pad is the %s\n",
		       sn->stick_pad ? "d-pad until a stick button turns it" : "left stick and the d-pad");
	}
	if (sn->stick_pad && (sn->dpad_stick || sn->stick_plain)) diatom_input_stick_side(true);
	diatom_input_set_lstick(sn->lstick_dpad);
	if (sn->lstick_dpad) printf("diatom: the left stick is the d-pad too\n");
	levels_forget();
	audio_forget();
	diatom_levels_invalidate();
	long frames = 0, geom_changes = 0, resyncs = 0;
	long caught_up = 0;   /* debts cut to the sound queue's depth (pace.h) */
	int  audio_cap = 0;   /* the sound queue's capacity this session; 0 without a device */
	bool card_due = sn->card != NULL;   /* the card's frame, not taken yet */
	bool card_later = false;            /* a GPU game's, at the next pause or the quit */
	const uint64_t card_after = card_frame_after();
	size_t q_min = (size_t)-1, q_max = 0;
	bool stop = false;
	bool away = false;          /* a match: the other handheld is paused; a link: its game is not on it */
	bool rewinds = false;       /* Rewind's key went down: at this turn's end */
	bool rewinds_bare = false;  /* and it was L2 alone */
	bool tapped_back = false, tapped_slow = false;   /* Rewind's chord was tapped */
	bool left_in_boot = false;  /* ended before a Vulkan core drew its first frame */
	diatom_msg notice = { .kind = DIATOM_MSG_NONE };   /* take_waiting_lines' */

	/* Per-game state that must not carry over from the previous session. */
	g_speed_ix = 0;
	g_ffwd_set = -1;
	g_slow_on = false;
	g_wound = 1.0;
	memset(&g_ff_held, 0, sizeof g_ff_held);
	memset(&g_slow_held, 0, sizeof g_slow_held);
	g_look_rom = sn->rom;
	speeds_set(sn->rewind, sn->slow, sn->vhs, sn->alone);
	g_rewsave = sn->rewsave;
	g_exit_kept = false;
	g_sel_states = !g_temporary && !sn->clip; /* neither keeps states */
	hotkeys_set(sn->hotkeys, false);
	menukeys_set(sn->menukeys);
	/* The screenshot's chord has a hold where the launcher says this
	 * handheld records (RUN rec=) */
	mchord_hold(&g_mc, (sn->rec && sn->rec[0]) || sn->rec_whole ? DS_MS_HOLD_RECORD : 0);
	snprintf(g_rec_bin, sizeof g_rec_bin, "%s", sn->rec && strcmp(sn->rec, "off") ? sn->rec : "");
	if (!tapewords_load(sn->tapewords)) printf("diatom: no words in %s, so they are English\n", sn->tapewords);
	else if (tapewords_on()) printf("diatom: the words over a game are the player's language's\n");
	g_rec_gpu = sn->rec_gpu;
	rec_whole_set(sn->rec_whole, sn->rec_whole_ms);
	g_rec_owed = false;
	mchord_quick(&g_mc, sn->menu_quick);
	menu_button_set(sn->menu, sn->menumark);
	ffspeed_set(sn->ffspeed);
	snprintf(g_shots, sizeof g_shots, "%s", sn->shots ? sn->shots : "");
	diatom_env_core_quit_reset();
	g_ff_mute = sn->ffmute;
	g_present_frames = 0;
	g_present_us = 0;
	g_border_made = 0;
	g_border_us = 0;
	g_frame_w = g_frame_h = 0;
	g_frame_pitch = 0;
	g_frame_lent = NULL;
	g_unseen_skipped = g_unseen_copy = false;
	g_unseen_frames = g_swapped_frames = 0;
	g_frame_fresh = false;
	/* One screen until this game's geometry says it can be two. */
	g_dual = false;
	g_nplanes = 0;
	diatom_port_planes(NULL, 0);
	sty_reset(0, 0);
	diatom_env_pointer(false, 0, 0);

	g_core = diatom_core_resident(sn->core);
	if (!g_core) {
		corefail why;

		load_refused();
		/* Why, in words the launcher puts on the screen (corefail.h): the
		 * game went straight back to the shelf with nothing said. The log
		 * has dlerror's own text. */
		if (diatom_core_failure(sn->core, &why))
			diatom_proto_send("ERROR\tcode=core_load\tmsg=%s\twhy=%s\tname=%s\tversion=%s",
			                  sn->core, corefail_word(why.why), why.name, why.version);
		else
			diatom_proto_send("ERROR\tcode=core_missing\tmsg=%s", sn->core);
		return 3;
	}
	autorate_load(sn->framerate);
	diatom_env_bind(g_core, &g_policy, &g_caps);

	g_core->get_system_info(&si);
	/* Local phone and USB sessions keep hardware rendering. The desktop
	 * port has no GPU frames. The two-console match has its own fixed
	 * profiles, one for each of the two, in netplay.c. */
	if (g_temporary && !g_match && si.library_name && !strcmp(si.library_name, "ParaLLEl N64")) {
#define ZN_LOCAL_OPTION(key, value) if (!diatom_options_set(key, value)) { \
			load_refused(); \
			diatom_proto_send("ERROR\tcode=core_load\tmsg=unsupported N64 multiplayer options"); \
			return 4; \
		}
		if (g_caps.gpu) {
			ZN_N64_LOCAL_OPTIONS(ZN_LOCAL_OPTION)
		} else {
			ZN_N64_OPTIONS(ZN_LOCAL_OPTION)
		}
#undef ZN_LOCAL_OPTION
	}
	const bool ds_radio = si.library_name && !strcmp(si.library_name, "DSperate ZyperNet");
	if (g_radio || ds_radio || g_core->zn_radio) {
		const char *base = strrchr(sn->core, '/');
		const char *ext = sn->rom ? strrchr(sn->rom, '.') : NULL;
		if (!g_radio || !ds_radio || !g_core->zn_radio || !si.need_fullpath ||
		    strcmp(base ? base + 1 : sn->core, "dsperate_zypernet_libretro.so") ||
		    !ext || strcasecmp(ext, ".nds")) {
			load_refused();
			diatom_proto_send("ERROR\tcode=radio");
			return 4;
		}
	}
	if (si.library_name && !strcmp(si.library_name, "mGBA ZyperNet") &&
	    (!g_temporary || (!g_match && (!g_core->zn_screen || !g_core->zn_audio)))) {
		load_refused();
		diatom_proto_send("ERROR\tcode=core_load\tmsg=linked games require a temporary match and both screens");
		return 4;
	}
	printf("diatom: %s %s\n",
	       si.library_name ? si.library_name : "?",
	       si.library_version ? si.library_version : "?");

	/* Most cores declare their options during core open, but not all: some
	 * wait until content is loaded, because what they offer depends on the
	 * ROM. So list after loading when a ROM was given, and before when it was
	 * not - listing what a core offers should not *require* owning a game. */
	if (sn->list_only && !sn->rom) {
		diatom_options_list();
		return 0;
	}

	if (!sn->rom && !g_policy.supports_no_game) {
		fprintf(stderr, "diatom: this core needs content; pass --rom\n");
		load_refused();
		diatom_proto_send("ERROR\tcode=rom_unreadable\tmsg=core needs content");
		return 4;
	}
	/* Firmware, checked BEFORE the core is asked to load.
	 *
	 * Diatom does not know that a PC Engine CD needs `syscard3.pce`, and will
	 * not learn: it has no core list, and a firmware table is a core list by
	 * another name. The launcher already maps system to core, so it is the
	 * thing that knows, and it says so with `firmware=`.
	 *
	 * Checked here rather than after a failed load because the distinction
	 * the protocol draws is about the DISPLAY. A missing System Card means
	 * the game never started, so the launcher must keep drawing and hear
	 * ERROR. The core only ever tells us `retro_load_game` returned false,
	 * which is the same answer it gives for a corrupt ROM. */
	if (sn->firmware && *sn->firmware) {
		char path[1024];
		snprintf(path, sizeof path, "%s/%s", g_policy.system_dir, sn->firmware);
		if (access(path, R_OK) != 0) {
			fprintf(stderr, "diatom: missing firmware %s\n", path);
			load_refused();
			diatom_proto_send("ERROR\tcode=bios_missing\tmsg=%s", sn->firmware);
			return 4;
		}
	}

	/* Before the core starts, because the address space is resolved during
	 * the load and it cannot be laid out until someone says which console it
	 * belongs to. Diatom never guesses this. */
	diatom_cheevos_set_console((unsigned)sn->console);

	/* A temporary game has no battery file, unless it is the player's own */
	const char *saves = sn->battery ? sn->battery : sn->saves ? sn->saves : g_policy.save_dir;
	const char *battery = !g_temporary || sn->battery ? sn->rom : NULL;

	diatom_save_find(saves, battery);
	diatom_lastdisc_find(sn->saves ? sn->saves : g_policy.save_dir, g_temporary ? NULL : sn->rom, sn->first_disc);
	if (g_match) {
		/* The other handheld first, with the launcher's page still up: what
		 * the two do not agree on is known before anything is loaded */
		if (!diatom_match_open(sn->system, sn->seat, sn->match, sn->core, sn->rom, g_caps.gpu, match_leave) ||
		    !diatom_match_start(g_core)) return match_refused();
	} else if (!(g_radio ? diatom_core_start_radio(g_core, sn->rom, sn->radio, sn->seat) :
	               diatom_core_start(g_core, sn->rom))) {
		load_refused();
		if (g_radio && g_core->radio_failed) {
			diatom_proto_send("ERROR\tcode=radio");
			return 4;
		}
		/* A damaged zip or pack, in the word the launcher puts on the screen */
		if (g_core->zip_damaged)
			diatom_proto_send("ERROR\tcode=rom_unreadable\tmsg=the zip is damaged\twhy=damaged");
		else if (diatom_pack_damaged(sn->rom))
			diatom_proto_send("ERROR\tcode=rom_unreadable\tmsg=the pack is damaged\twhy=damaged");
		/* Say the firmware was found, so a launcher that reports this does not
		 * send someone hunting for a BIOS they already have. */
		else if (sn->firmware && *sn->firmware)
			diatom_proto_send("ERROR\tcode=rom_unreadable"
			                  "\tmsg=core refused the rom (%s was present)",
			                  sn->firmware);
		else
			diatom_proto_send("ERROR\tcode=rom_unreadable\tmsg=core refused the rom");
		return 4;
	}

	if (sn->list_only) {
		diatom_options_list();
		diatom_core_stop(g_core);
		return 0;
	}
	/* A core that writes the save itself and asked nobody where: it could
	 * be the game's own */
	if (sn->clip && diatom_core_hides_save(g_core) && !g_core->save_heard) {
		printf("diatom: clip: this core writes its save and did not ask for a folder\n");
		load_refused();
		diatom_core_stop(g_core);
		diatom_proto_send("ERROR\tcode=clip_refused\twhy=saves");
		return 5;
	}

	/* After the context is up, including a clean fallback. An in-game
	 * choice alone does not tell which backend produced a bad picture. */
	{
		const char *pick = diatom_options_get("ppsspp_backend");

		if (pick)
			printf("diatom: PSP backend %s, requested %s\n",
			       !diatom_hw_active() ? "none" : diatom_vk_interface() ? "vulkan" : "opengl", pick);
	}

	/* THE PLAIN JOYPAD, WHICH IS NOT THE THREE-BUTTON PAD. This comment used
	 * to say it was, and ZyperOS's backlog carried a whole item built on that
	 * reading: Genesis six-button games were supposed to be playing with three
	 * because of this line.
	 *
	 * They are not. Read out of genesis_plus_gx on 2026-09-17, after Eric
	 * pressed L1 in a fighter and it threw a punch: RETRO_DEVICE_JOYPAD is a
	 * case in its retro_set_controller_port_device, and it sets padtype to
	 * DEVICE_PAD2B | DEVICE_PAD6B | DEVICE_PAD3B - every pad at once, which is
	 * also what config_default() starts with. The core decides per game from
	 * there, and it puts Genesis X, Y and Z on L1, X and R1.
	 *
	 * So this is "give me the core's ordinary pad", not a choice between pad
	 * types, and it is the right call for nearly every core here. The one that
	 * wants another is pcsx_rearmed, whose rumble is the DualShock's: its
	 * plain pad has no motor, so a PlayStation game rumbles only on its
	 * DualShock, 517 (RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG, 1)), as
	 * ROGUE OS set it. Diatom has no core list, so the launcher says, as RUN
	 * controller=. Digital-only input removes axes, not device types: the
	 * DualShock's sticks read centered. */
	g_port0_dev = sn->controller ? sn->controller : RETRO_DEVICE_JOYPAD;
	if (!g_match) g_core->set_controller_port_device(0, g_port0_dev);
	/* The guests' ports are set when SETGUEST first turns on (guest_ports),
	 * port 1 for Same Buttons when it first turns on (same_set) */
	memset(g_port_dev, 0, sizeof g_port_dev);
	/* But for a USB pad that is player 2 from the start */
	if (sn->usb2 && port_give(1, g_port0_dev)) {
		diatom_input_set_usb2(true);
		printf("diatom: a USB pad is player 2\n");
	}

	/* SRAM first: it is the game's own data and is not optional. A state, if
	 * the launcher asked for one, is layered on top - and a state that fails
	 * to load is not an error, it just means the game starts normally. That
	 * fallback is what makes resume-by-default safe across a core update. */
	diatom_save_init(g_core, saves, battery);
	/* Not yet for a core that draws with the GPU: flycast2021 runs its
	 * machine on a thread that starts with the first frame, and refuses a
	 * state before then, so a game never resumed. Its state goes in after the
	 * warmup, below. Nor for one whose game is a process of its own
	 * (procstate.h): Java starts for up to 6 s on the Pixel 2, and answers
	 * nothing before its first frame. */
	state_late = diatom_hw_active() || diatom_state_has_records(g_core);
	if (sn->state_load && !state_late) diatom_loading_stage(LOADPIC_RESTORE);
	if (sn->state_load && !state_late && !(resumed = diatom_state_load(g_core, sn->state_load)))
		state_refused(sn->state_load);

	/* Standalone's install. Socket mode did this in terminate_init before it
	 * ever listened, and re-doing it here is idempotent; standalone has no
	 * such moment, because there is nothing before the game. */
	{
		struct sigaction sa;
		memset(&sa, 0, sizeof sa);
		sa.sa_handler = on_terminate;
		sigaction(SIGTERM, &sa, NULL);
		sigaction(SIGINT,  &sa, NULL);
		sigaction(SIGHUP,  &sa, NULL);
	}

	g_core->get_system_av_info(&av);
	printf("diatom: %ux%u (max %ux%u) aspect %.4f, %.4f fps, %.0f Hz -> %d Hz\n",
	       av.geometry.base_width, av.geometry.base_height,
	       av.geometry.max_width, av.geometry.max_height,
	       (double)av.geometry.aspect_ratio,
	       av.timing.fps, av.timing.sample_rate, g_caps.audio_rate);
	/* Both games stand at the same place before the warmup, whose frames no
	 * pad reaches, and before the launcher gives the display away */
	if (g_match && !diatom_match_ready(av.timing.fps)) return match_refused();

	/* The device opens here if the launcher has not had it opened yet: a
	 * game resumed at power-on comes before the launcher draws. Capacity 0
	 * when it will not open, which turns rate control off. */
	audio_rate = sound_rate(&si, &av);
	guest_sound_rate(g_core->zn_audio ? 65536 / 2 : (unsigned)(audio_rate + 0.5));
	if (audio_rate != av.timing.sample_rate)
		printf("diatom: Super Game Boy timing: resampling from %.0f Hz, "
		       "not the %.0f Hz announced\n", audio_rate, av.timing.sample_rate);
	/* Locked to the display: the core's frames come at the panel's rate,
	 * so its sound comes that much faster too, and is resampled as such -
	 * 0.59% for a GBA, past rate control's 0.5% */
	core_sound_rate = audio_rate;   /* as the core announces it, for the meter */
	g_rec_rate = core_sound_rate;
	g_rec_fps = av.timing.fps;
	g_rec_max_w = (int)av.geometry.max_width;
	g_rec_max_h = (int)av.geometry.max_height;
	sound_paced = paced_by_sound(&si) && audio_rate > 0.0;
	lock = sound_paced || !sn->pace_smooth ? 0 : pace_lock_ratio(g_caps.refresh_hz, av.timing.fps);
	if (lock > 0) {
		audio_rate *= lock;
		printf("diatom: locked to the display, %.3f Hz for the core's %.4f fps (%+.2f%%), "
		       "the sound resampled to match\n", g_caps.refresh_hz, av.timing.fps, (lock - 1) * 100);
	} else if (sn->pace_smooth && g_caps.refresh_hz > 0 && !sound_paced) {
		printf("diatom: at the core's own %.4f fps, not the display's %.3f Hz "
		       "(more than 1%% apart)\n", av.timing.fps, g_caps.refresh_hz);
	}
	{
		int cap = diatom_port_audio_start() ? g_caps.audio_buffer_frames : 0;

		audio_cap = cap;

		diatom_audio_configure(audio_rate, g_caps.audio_rate, cap);
		g_foreign_high = (size_t)cap * 3 / 4;
		g_foreign_held = true;
		g_foreign_debug = getenv("DIATOM_AUDIO_DEBUG") != NULL;
	}
	diatom_audio_prime();
	if (sound_paced)
		printf("diatom: each frame paced by the sound it made, not by %.4f fps\n",
		       av.timing.fps);

	/* The rect is computed from BASE geometry and does not move again unless
	 * the user asks.
	 *
	 * Cores announce hires by calling SET_GEOMETRY with a larger base_width
	 * mid-run (measured: 3 of 6 do this). Recomputing an integer factor from
	 * the new width collapses 3x to 1x and the picture shrinks to a fifth.
	 * Holding the rect fixed keeps the picture the same size AND is more
	 * faithful: SNES and PC Engine hires pixels are physically half-width, so
	 * 512 columns belong in the same screen width as 256.
	 *
	 * A mode change recomputes from these same base values, never from the
	 * current geometry, which is what keeps the invariant intact. */
	g_base_w      = (int)av.geometry.base_width;
	g_base_h      = (int)av.geometry.base_height;
	g_base_aspect = (double)av.geometry.aspect_ratio;
	/* A vertical arcade game: the rect is for the turned picture. */
	diatom_env_rotate_dims(&g_base_w, &g_base_h);
	if (diatom_env_rotation())
		printf("diatom: turned %u quarter(s) counter-clockwise to %dx%d\n",
		       diatom_env_rotation(), g_base_w, g_base_h);
	/* Two screens, if the launcher said so and the frame can be cut in two.
	 * A DS frame is 256x384 and stays that, so the base geometry is the
	 * frame's for the whole game. */
	if (sn->screens == 2 && g_base_h >= 2 && g_base_h % 2 == 0) {
		g_dual = true;
		sty_reset(g_base_w, g_base_h / 2);
		printf("diatom: two screens of %dx%d, layout %s%s\n", g_base_w, g_base_h / 2,
		       scr_layout_names[g_layout], g_swap ? ", bottom first" : "");
		if (sn->stylus) sty_set(true);
	} else if (sn->screens == 2) {
		printf("diatom: screens=2, but %dx%d does not cut in two; one picture\n",
		       g_base_w, g_base_h);
	}
	set_strength(sn->strength);
	border_from_run(sn);
	apply_display(sn->mode, sn->filter);
	border_from_arg();
	if (g_dual) { screens_emit(); stylus_emit(); }
	locked_at = 0;

	/* Pace against a monotonic clock at the core's own rate, on an ABSOLUTE
	 * schedule kept in floating point.
	 *
	 * Absolute matters: an incremental "sleep frame_us each time" accumulates
	 * every scheduler overshoot forever, while a running deadline absorbs them -
	 * a long sleep is followed by a correspondingly short one.
	 *
	 * Floating point matters too, if less: 1000000/59.7275 is 16742.63us, and
	 * truncating loses 38ms per hour.
	 *
	 * Audio drift is not this loop's problem. It is handled by rate control,
	 * because no panel and no core will ever agree on a rate. */
	frame_us = 1000000.0 / (lock > 0 ? g_caps.refresh_hz : av.timing.fps > 0 ? av.timing.fps : 60.0);

	/* Idle reporting belongs to this game, and this game has not asked yet.
	 * The launcher's SETIDLE comes behind SETLEVEL, SETMUTE and SETDISPLAY,
	 * and the loop reads one message a frame, so the first frames checked the
	 * LAST game's timeout against the last game's last press. Anyone who had
	 * sat on the shelf longer than Auto Off had the device switch off seven
	 * frames into the next game - measured on the device 2026-09-28, and seen
	 * by a reviewer before that. Off until SETIDLE turns it back on. */
	g_idle_after_ms = g_idle_warn_ms = 0;
	idle_restart();

	/* The display handover, and the reason the protocol separates ERROR from
	 * EXIT: from here the launcher must stop drawing. Announced before the
	 * warmup, because the warmup already puts frames on the panel. */
	/* The loading picture, if the load came to one, stops here: the warmup's
	 * frames are the game's */
	diatom_loading_end();
	if (diatom_proto_connected() && sn->rom && !g_temporary && !g_clip_game && !g_core->zn_screen && !g_core->zn_radio) {
		g_multiplayer_event = g_core->multiplayer_started;
		multiplayer_poll(false);  /* nothing left by an earlier game */
	}
	/* A set sent with RUN is watched from the first frame. A launcher that is
	 * still fetching one sends SETCHEEVOS when it arrives; both paths run the
	 * same loader. RUN's before the lines that wait: a set sent while the
	 * game loaded is the newer one, and stands. */
	if (sn->cheevos && !g_clip_game) diatom_cheevos_load(sn->cheevos);
	/* Not before the loading picture's end: its thread draws until then, and
	 * a border or a layout goes to the same display. A game that starts
	 * paused takes its lines up to its PAUSE (start_paused). */
	if (!sn->paused) take_waiting_lines(&stop, &notice);
	diatom_proto_send("RUNNING");
	g_shown_owed = true;
	g_phase = PHASE_RUNNING;   /* a crash from here on is EXIT, not ERROR */

	/* The cheats that are on, handed to the core now the game and its state
	 * are in (a GPU core's state comes after the warmup, and they are handed
	 * again then). A core that holds the last game's is reset, and while one
	 * is on the set above is not evaluated (cheats.h). */
	diatom_cheats_begin(g_core, sn->cheats);

	/* Warm up before starting the clock. The first frames create the texture,
	 * fault in code paths and prime the audio device; measured on a COLD
	 * process, they overrun the frame budget badly enough to trip a resync
	 * every single run. Timing them reports a rate the loop never actually
	 * sustains - and, worse, hides whether the steady-state loop is correct.
	 *
	 * Note for anyone tempted to skip this when resident: measured 2026-08-25
	 * across five launches in one process, the warmup costs 23-34 ms every
	 * time, flat. It is not cold-start overhead that residency has already
	 * paid; it is three real frames of emulation and blitting at ~8 ms each.
	 * Skipping it would save frames, not overhead. */
	/* Input already held when the game begins is not the game's. Pressing A on
	 * the shelf to launch otherwise fires a weapon in the game: the launcher's
	 * A is still down when the first frame runs, `prev_buttons` starts at 0 so
	 * it reads as a fresh edge, and `cb_input_state` returns the level.
	 *
	 * Same fault as the menu resume below, at the sibling entry point that fix
	 * did not cover, and its reasoning transfers word for word - including
	 * suppressing until genuine RELEASE rather than narrowing to what went down
	 * recently, since the player may well have released A on the shelf and
	 * pressed it again to launch.
	 *
	 * BEFORE the warmup rather than after it. The warmup calls `retro_run`
	 * three times and the core polls the pad from inside it, so a mask set
	 * after would leak on exactly the frames it exists to protect.
	 *
	 * This is also the only thing that clears a mask left over from the
	 * previous game. `g_suppress` is static and the resident process never
	 * resets it, so quitting with SELECT held used to carry that suppression
	 * into the next game's warmup frames. */
	diatom_env_input_poll();
	prev_buttons  = diatom_env_input_state();
	held_at_entry = prev_buttons;
	/* And a press the last game's polls gathered after its last turn is
	 * not this one's */
	diatom_env_pad_forget();
	/* Nor is a volume key pressed on the shelf, already acted on there */
	(void)diatom_port_level_keys();
	sty_wait = 0;
	diatom_env_suppress(held_at_entry | (g_dual ? scr_own_keys(sty_on()) : 0));
	sel_reset(prev_buttons);

	/* The system's clock ceiling, before the warmup, so its frames already
	 * run under it. Written even when it is the level the last game ended
	 * at: between games the ceilings were the launcher's, and ZyperOS on the
	 * Pixel 2 puts the DDR's down to 328 MHz on a shelf left still for 2 s.
	 * A press lifts it, but a game started with none (px2-open) found it
	 * there; remembered from Diatom's start, FULL wrote nothing here, and the
	 * game ran under that ceiling: Mario Kart DS at 20 to 28 fps instead of
	 * 59.8 (2026-11-16). */
	g_power_level = sn->power;
	diatom_port_power_invalidate();
	diatom_port_power(g_power_level);
	g_power_calm_us = diatom_port_now_us() + 2000000;
	if (g_power_level != DIATOM_POWER_FULL)
		printf("diatom: power %s\n", g_power_level == DIATOM_POWER_LIGHT ? "light" : "medium");

	/* From here the core's DEBUG/INFO goes nowhere. Load-time chatter was worth
	 * keeping - it is where a core states its version - but per-frame chatter is
	 * not, and under the launcher it is written to the SD card. The measurement
	 * is in env.c; the short version is that mGBA's per-DMA logging cost 16 fps
	 * and put a real hole in the audio. */
	diatom_env_core_log_quiet(true);

	{
		uint64_t w0 = diatom_port_now_us();
		int w;
		__atomic_store_n(&g_audio_warmup, true, __ATOMIC_RELEASE);
		/* Three, and a Vulkan core's boot whole (warmup.h) */
		for (w = 0; warmup_more(w, diatom_port_now_us() - w0, diatom_vk_booting()); w++) {
			if (w >= WARMUP_FRAMES) diatom_port_sleep_us(WARMUP_BOOT_POLL_US);
			diatom_env_frame_begin();
			g_core->run();
			if (pair_lost()) { stop = true; break; }
			if (diatom_env_core_quit() || g_terminate) break;
			/* Ended among the lines taken before the first frame: that
			 * STOP is off the socket, where the look below is for one */
			if (stop) break;
			/* A slow boot is left when the launcher asks, not at its end */
			if (diatom_vk_booting() && diatom_proto_stop_waiting()) break;
			/* None of them on the panel for a game that starts paused: its
			 * first frame there is the one it is paused at (start_paused).
			 * A GPU core's are its boot's, its state going in after them. */
			if (sn->paused) continue;
			/* Nor of a clip, whose first picture is its own */
			if (sn->clip) continue;
			/* Nor of a Java game about to be put where it was: its start
			 * would flash before that */
			if (sn->state_load && state_late && !diatom_hw_active()) continue;
			if (diatom_hw_active())
				present_frame(g_frame_fresh);
			else
				diatom_port_present(g_frame_buf, g_frame_w, g_frame_h, g_frame_pitch,
				                    g_policy.pixfmt, g_dst,
				                    g_filter);
		}
		__atomic_store_n(&g_audio_warmup, false, __ATOMIC_RELEASE);
		g_turn_sound = 0;      /* the warmup's sound was never played */
		printf("diatom: warmup %d frames in %.1f ms%s\n", w,
		       (diatom_port_now_us() - w0) / 1000.0,
		       diatom_vk_booting() ? "; the core has drawn none yet" : "");
	}
	/* The lines up to the STOP or the QUIT, as the frame loop takes them */
	while (diatom_vk_booting() && diatom_proto_stop_waiting()) {
		diatom_msg m;
		diatom_msg_kind k = diatom_proto_poll(&m, 0, true);

		stop = true;
		if (k == DIATOM_MSG_QUIT) g_quit_requested = true;
		if (k == DIATOM_MSG_QUIT || k == DIATOM_MSG_STOP) break;
		if (k != DIATOM_MSG_PAUSE) game_msg(&m);
	}
	/* Left before its boot was over, a GPU core has had no state put in, so
	 * its exit state would be written over the one the game resumes from */
	left_in_boot = diatom_hw_active() && (stop || (g_terminate && diatom_vk_booting()));
	if (left_in_boot)
		printf("diatom: left while the core booted; its state is not touched\n");
	else if (sn->state_load && state_late && (resumed = diatom_state_load(g_core, sn->state_load))) {
		multiplayer_poll(false);
		diatom_cheats_apply(g_core);
	} else if (sn->state_load && state_late)
		state_refused(sn->state_load);
	/* The disc it starts on: the one it was left on, the state's own, or the
	 * first where the list has another file there now */
	diatom_lastdisc_seen(g_core);
	/* A core that keeps no state (ScummVM, and FreeJ2ME-Plus on a kernel
	 * that cannot save its process, procstate.h) has no quick save
	 * or load, so under SELECT its R1 and L1 are its own. Asked after the
	 * warmup, when a core whose machine runs on a thread (flycast2021) has a
	 * state to size; once a game, since some cores size it by writing one. */
	if (!left_in_boot && !diatom_state_has(g_core)) {
		g_sel_states = false;
		sel_live_update();
		printf("diatom: this core keeps no state; SELECT+R1 and SELECT+L1 are the game's\n");
	}

	/* A game that starts paused (RUN paused=1): paused here, before the
	 * clock below starts, so nothing is owed for the menu's time. Coming
	 * back from it is coming back from the menu's: a key still held is not
	 * a press, and the sound the device played out meanwhile is filled
	 * again before the first frame (as the frame loop's resume, below).
	 * Its Link Cable goes in here too: a copy for one match stands at its
	 * first frame until it is connected (src/linked_screen.c). */
	g_hold_sn = sn;
	if (sn->paused && !stop && diatom_proto_active()) {
		if (!start_paused(sn)) {
			stop = true;
		} else {
			diatom_port_power(g_power_level);
			g_power_calm_us = diatom_port_now_us() + 1000000;
			g_paused_preview = NULL;
			diatom_audio_prime();
			diatom_env_input_poll();
			prev_buttons = diatom_env_input_state();
			diatom_env_pad_forget();
			held_at_entry = prev_buttons;
			sel_reset(prev_buttons);
			diatom_env_suppress(held_at_entry | (g_dual ? scr_own_keys(sty_on()) : 0));
		}
	}

	t_start = diatom_port_now_us();
	next_us = (double)t_start;
	step_t0 = t_start;
	missed0 = diatom_port_refreshes_missed();
	flipwatch_begin(&fw, missed0, t_start);
	step_drop0 = diatom_audio_dropped();
	/* What runs, for a tool on the device (now.h): from here until
	 * run_session's end, paused or not */
	diatom_now_begin(sn->core, sn->rom, av.timing.fps);
	emumeter_begin(&em, av.timing.fps, core_sound_rate, frames,
	               __atomic_load_n(&g_sound_made, __ATOMIC_RELAXED), g_pictures, 0);
	autorate_begin(av.timing.fps);
	hud_hide();

	rewind_open(av.timing.fps);
	if (sn->clip) {
		const uint64_t from = diatom_port_now_us();

		if (!stop && (!clip_open(sn) || !clip_show(sn, av.timing.fps, frame_us, lock > 0, audio_cap))) stop = true;
		/* Its own rate is said there. Here it is as a menu: no frame of it is
		 * counted below, so its time is not either */
		paused_us += diatom_port_now_us() - from;
		diatom_env_input_poll();
		prev_buttons = diatom_env_input_state();
		(void)diatom_env_pressed();
		held_at_entry = prev_buttons;
		sel_reset(prev_buttons);
		diatom_env_suppress(held_at_entry | (g_dual ? scr_own_keys(sty_on()) : 0));
		diatom_audio_prime();
	} else if (!stop && !rewsave_begin(sn, av.timing.fps, resumed)) stop = true;
	next_us = (double)diatom_port_now_us();
	g_link_held_us = 0;
	g_link_hold_stop = false;
	g_link_wait_fd = -1;
	g_link_wait_us = 0;
	diatom_env_link_hold(link_hold);
	if (notice.kind == DIATOM_MSG_OVERLAY && !stop) game_msg(&notice);
	g_match_on = g_match;
	while (!diatom_port_should_quit() && !g_terminate && !stop && !pair_lost() && !diatom_env_core_quit() &&
	       (sn->limit <= 0 || frames < sn->limit)) {
		uint64_t now;

		/* At 1x a turn of this loop is one core frame and one pacing period.
		 * Fast, a turn covers TWO periods and is drawn once: presenting costs
		 * ~7 ms on this thread, so drawing every refresh would leave the core
		 * too little of each. It runs core frames up to the step - two periods'
		 * worth - or until the next one would not fit in the two periods less
		 * what presenting costs, whichever comes first. The present cost is the
		 * running average, so a cheaper display mode buys speed by itself. */
		const int turn_half = speed_half();
		const bool fast = turn_half > 2;
		/* Slow, or winding up from it: a turn's frame lasts longer
		 * (slow_turn, at the turn's end) */
		const bool slow = !fast && (g_slow_on || diatom_audio_tape_plays());
		const int periods = fast ? 2 : 1;
		/* Fast, at the top clock; see diatom_port_fast_clock. Every ceiling
		 * lifted first, since a minimum held at the top cannot pass the
		 * maximum, and put back after, with time for the clocks to settle. */
		if (fast && !power_fast) diatom_port_power(DIATOM_POWER_FULL);
		/* A core that draws with the GPU is held at the top at 1x too, when
		 * nothing caps its clocks, and so is the CPU under a game that leaves
		 * its late frames undrawn (a DS game), and under a DS linked to
		 * another one, which draws them all: see diatom_port_fast_clock. */
		/* And held so, both, after a refresh missed at full power with the
		 * frame ready (src/flipwatch.h); a miss below full lifts the power
		 * level first, as a late frame does. Fast forward draws one frame in
		 * two periods and is not judged. */
		if (fast) {
			fw.seen = diatom_port_refreshes_missed();
		} else {
			uint64_t t = diatom_port_now_us();

			switch (flipwatch_turn(&fw, diatom_port_refreshes_missed(),
			                       g_power_level == DIATOM_POWER_FULL, t)) {
			case FLIPWATCH_LEVEL_UP:
				power_trouble("a refresh missed with the frame ready", t);
				break;
			case FLIPWATCH_HOLD:
				held = true;
				printf("diatom: the CPU and the GPU held at their tops after a refresh missed at full power\n");
				break;
			case FLIPWATCH_NONE:
				break;
			}
		}
		{
			const bool full = g_power_level == DIATOM_POWER_FULL;
			const bool gpu_top = fast || (diatom_hw_active() && full) || (held && full);

			diatom_port_fast_clock(gpu_top || ((sn->late_skip || g_radio) && full), gpu_top);
			if (diatom_hw_active()) diatom_port_gpu_fast(fast);
		}
		if (!fast && power_fast) {
			diatom_port_power(g_power_level);
			g_power_calm_us = diatom_port_now_us() + 1000000;
		}
		if (!fast && diatom_audio_dropped() != power_drops)
			power_trouble("dropped sound", diatom_port_now_us());
		power_fast = fast;
		power_drops = diatom_audio_dropped();
		const uint64_t batch_t0 = diatom_port_now_us();
		const uint64_t held0 = diatom_audio_held_pushes();
		const uint64_t held_us0 = diatom_audio_held_us();
		const double budget = periods * frame_us - FAST_MARGIN_US -
		                      (g_present_frames ? (double)g_present_us /
		                                          (double)g_present_frames
		                                        : FAST_PRESENT_GUESS_US);
		int ran = 0;
		double turn_busy = 0.0, turn_made = 0.0;   /* autorate_turn's */

		/* MENU let go as the last turn slept (menu_sleep): its menu is
		 * before the game's next frame, not after it */
		if (menu_up) {
			menu_up = false;
			goto keys;
		}
		if (rw_wanted() != g_rw_has) rewind_open(av.timing.fps);
		g_frame_fresh = false;
		if (g_radio && (away = other_away())) goto picture;
		if (g_match) {
			bool waited;
			const diatom_match_turn t = match_turn(&waited);

			away = t == MATCH_AWAY;
			if (t != MATCH_RUN) goto picture;
			/* The other handheld's time is not this one's to win back: the
			 * frames go on from when its pad came, so that the next ones
			 * are here before they are due. Sound that ran out meanwhile
			 * starts again at its depth, as after a menu. */
			if (waited) {
				const double at = (double)diatom_port_now_us();

				if (next_us < at) next_us = at;
				if (audio_cap > 0 && diatom_port_audio_queued() == 0) diatom_audio_prime();
			}
		}
		/* And a linked game that waits for the other one's answer, as a
		 * match for its pad */
		if (g_link_wait_fd >= 0) {
			if (link_waits(LINK_LOOK_MS)) {
				diatom_env_keys_poll();
				away = link_wait_long();
				goto picture;
			}
			next_us = fmax(next_us, (double)diatom_port_now_us());
			if (audio_cap > 0 && diatom_port_audio_queued() == 0) diatom_audio_prime();
		}
		if (fast && diatom_audio_tape_plays()) {
			g_wound = 1.0;
			diatom_audio_tape_stop();
		}
		/* At 1x too: a fast speed that ended while it was worn takes it
		 * back here (slow motion's is in its own turn) */
		if (!slow) live_worn();
		if (slow) slow_begin();
		diatom_audio_turn(fast, g_ff_mute, sound_paced && !fast);
		/* Only the last frame of a turn is drawn on the panel, so fast, a core
		 * with a frameskip runs the frames before it unshown and skips their
		 * drawing (env.c, diatom_env_frame_shown). A frame runs unshown while
		 * the turn has room after it for one more unshown and the shown one to
		 * end on; otherwise it is the shown one, and the turn ends with it. So
		 * the frame on the panel is always one the core drew, never a guess
		 * that was wrong.
		 *
		 * A core without a frameskip keeps the rule from before it: frames
		 * until the next would not fit, judged after each one. The first try
		 * gave both kinds of core the new rule, with each cost timed inside
		 * retro_run alone, and that left out the step's other work: it fitted
		 * one frame too many now and then, and the overrun turn took a third
		 * refresh. Sonic at 4x on the Pixel 2 reached 2.05x against 2.24x
		 * before, measured 2026-10-27. Each cost is now the whole step's, on
		 * the wall clock, as the old rule's always was. */
		const bool skips = fast && diatom_env_frame_skippable();
		for (;;) {
			bool     shown = true, left = false;
			const uint64_t sound0 = g_turn_sound;
			uint64_t s0 = diatom_port_now_us();
			double   cost;

			if (!fast && (double)s0 > next_us + frame_us)
				power_trouble("a late frame", s0);

			/* A core paced by its sound (PPSSPP) ends every call on a
			 * drawn picture. Its call can be the turn's two refreshes by
			 * itself, or more, so a turn is counted in the game's time, not
			 * in calls: a heavy game's turn is one call, and every picture
			 * it draws is shown. Two calls at least, as below, showed one
			 * in two of a game already held at 30. */
			if (skips && sound_paced) {
				const double made = (double)g_turn_sound * 1000000.0 / audio_rate;

				left = pace_leave_next(&leave, sound_debt_us > frame_us * 0.5, late_row);
				late_row = left ? late_row + 1 : 0;
				shown = ran + 1 >= speed_half() || (sn->limit > 0 && frames + 1 >= sn->limit) ||
				        made + 2.0 * call_made[left] > (speed_half() + 0.5) * frame_us ||
				        (double)(s0 - batch_t0) + 2.0 * call_us[left] > budget;
			}
			/* Never fewer frames than the turn's periods, whatever the
			 * budget says: below them a fast turn is slower than 1x. The
			 * budget only decides how far past 1x a turn goes. */
			else if (skips && ran + 1 < speed_half() &&
			    !(sn->limit > 0 && frames + 1 >= sn->limit))
				shown = ran + 1 >= periods &&
				        (double)(s0 - batch_t0) + unshown_us + shown_us > budget;
			/* frameskip=late, at 1x: a frame that starts more than half a
			 * period behind the schedule is run with its drawing left out,
			 * so the game keeps its speed and the panel its last picture.
			 * Two in a row at most, so at least every third frame is drawn
			 * however far behind the loop is - 20 pictures a second at the
			 * worst, with the game, its sound and its timing whole. A core
			 * that draws in its own time (a DS game's 3D on an A35) gets the
			 * time back from the frames it does not draw; the schedule's own
			 * debt rule below still drops a stall of four frames. The idea,
			 * at 1x and from libretro's audio buffer status callback, is
			 * nelynes's slotPlus, as plorpOS's Diatom has it too. */
			/* frameskip=steady (a RUN word no launcher sends now, see
			 * diatom.h): once a frame starts late, exactly every second
			 * frame is drawn, until frames have started on time for half a
			 * second (STEADY_HOLD). The panel then changes at an even 30 a
			 * second while the game is slow, where late draws whatever the
			 * schedule allows, 16.7 and 33.3 ms apart in turn: Mario Kart DS
			 * at a median 41 fps on the Pixel 2, uneven (2026-11-16). The
			 * game's speed is the same either way when, as a DS game's, a
			 * frame left undrawn costs the emulation thread as much as a
			 * drawn one; it can only fall below late's where one undrawn in
			 * two is not enough and late would leave out two. */
			/* A core paced by its sound (paced_by_sound: PPSSPP, a PSP game
			 * under frameskip|PSP|late) has a schedule made of the sound its
			 * turns brought, and a turn whose push waited for room in a full
			 * queue starts the next one past that schedule while the game is
			 * ahead, not behind: against the stub as PPSSPP, two periods a
			 * call at 2 ms, 46% of the frames looked late by the schedule.
			 * So for such a core a frame is late by its work instead: the
			 * time its turns took, less what their sound waited for room,
			 * against the time their sound lasts (sound_debt_us, kept below
			 * with the schedule), the game slower than its own sound. */
			else if (!fast && sn->late_skip && diatom_env_frame_skippable()) {
				const bool behind = sound_paced ? sound_debt_us > frame_us * 0.5
				                                : (double)s0 > next_us + frame_us * 0.5;

				if (sn->late_steady) {
					if (behind) steady_left = STEADY_HOLD;
					if (steady_left > 0) {
						steady_left--;
						shown = !last_shown;
					}
					if (!shown) late_unshown++;
				} else {
					shown = !(behind && late_row < 2);
					if (shown) late_row = 0;
					else { late_row++; late_unshown++; }
				}
			}
			diatom_env_frame_shown(skips && sound_paced ? !left : shown);
			last_shown = shown;

			/* What the turn has over by the last frames' cost, for a state
			 * of a rewind's to be taken in (rewind.h). Fast, there is no
			 * such time: one is taken when it is due. */
			rw_frame_begin(fast ? frame_us
			                    : frame_us - shown_us - ((double)s0 > next_us ? (double)s0 - next_us : 0.0) -
			                      (g_present_frames ? (double)g_present_us / (double)g_present_frames : 0.0));
			diatom_env_frame_begin();
			g_frame_pic = false;
			g_frame_unseen = !shown;
			if (g_match) diatom_match_run();
			else g_core->run();
			/* Wait for live play. A request during warmup stays latched
			 * until here, including for a game that starts paused. */
			multiplayer_poll(true);
			if (g_core->zn_screen) linked_picture();
			g_frame_unseen = false;
			rw_frame_end(g_frame_pic && shown ? frame_px() : NULL, g_frame_w, g_frame_h, g_frame_pitch,
			             g_policy.pixfmt == DIATOM_PIX_RGB565 ? 2 : 4);
			diatom_audio_tape_frame();
			/* The DS stands still for the other one in the middle of its
			 * frame, and a Game Boy at a transfer: the next turn's call
			 * goes on with it */
			link_wait_note();
			if (g_link_wait_fd >= 0 || (g_radio && !g_frame_pic)) break;
			frames++;
			ran++;
			/* A picture is one the panel gets: FPS is those (emumeter.h). A
			 * frame run undrawn under frameskip=late still hands over one, the
			 * last frame's pixels again (DSperate), and it is not presented
			 * (the present, below), so it is not counted: a DS game that left
			 * out two frames in three read 60 fps (1.1.0). At 1x a turn is
			 * one frame, so this is the present's own test; fast, each frame
			 * of the turn drawn is counted, as the step's FPS always was. */
			if (g_frame_pic && (shown || pace_present_undrawn(g_frame_gpu, fast, sn->late_skip)))
				g_pictures++;
			/* The game ended itself (env.c, RETRO_ENVIRONMENT_SHUTDOWN): no
			 * frame more, and the session ends as a quit does */
			if (diatom_env_core_quit()) break;
			/* The Link Cable held this frame (link_hold): the turn ends
			 * with it, and the pause below takes the hold as a menu's */
			if (g_link_held_us) break;

			/* Immediately after the frame the core produced, and before
			 * anything else can touch memory. This one line is why
			 * achievements belong to the frontend: conditions compare against
			 * the previous frame, so they have to be evaluated once per frame,
			 * here, and not over a socket at 10Hz. Every frame the game runs,
			 * fast or not. */
			diatom_cheevos_frame();

			/* A running average, an eighth new, of each kind. The first one
			 * measured seeds both, so the first fast turn has a figure. */
			cost = (double)(diatom_port_now_us() - s0);
			if (shown) { run_us_shown += cost; run_n_shown++; }
			else       { run_us_unshown += cost; run_n_unshown++; }
			if (shown) shown_us = shown_us > 0.0 ? shown_us + (cost - shown_us) / 8.0 : cost;
			else       unshown_us = unshown_us + (cost - unshown_us) / 8.0;
			if (unshown_us <= 0.0) unshown_us = shown_us;
			if (skips && sound_paced) {
				call_us[left] += (cost - call_us[left]) / (call_us[left] > 0.0 ? 8.0 : 1.0);
				call_made[left] = (double)(g_turn_sound - sound0) * 1000000.0 / audio_rate;
			}

			if (skips) {
				if (!shown) fast_unshown++;
				if (shown) break;
			} else {
				double spent;

				if (!fast || ran >= speed_half()) break;
				if (sn->limit > 0 && frames >= sn->limit) break;
				/* The turn's periods first, as above: a step the device
				 * cannot reach runs at 1x, never under it */
				if (ran < periods) continue;
				spent = (double)(diatom_port_now_us() - batch_t0);
				if (spent + spent / ran > budget) break;
			}
		}
		step_frames += ran;
		turn_short = fast && ran < speed_half();
		if (fast) step_sleep.turns++;
		if (turn_short) step_sleep.short_turns++;
		{
			const uint64_t t = diatom_port_now_us();
			const uint64_t run_us = t - t_start > paused_us ? t - t_start - paused_us : 0;
			const bool closed = emumeter_turn(&em, frames,
			                                  __atomic_load_n(&g_sound_made, __ATOMIC_RELAXED),
			                                  g_pictures, run_us);

			diatom_now_turn(t, emumeter_frames(&em, frames), run_us,
			                g_slow_on ? g_slow : g_speed_ix == SPEED_MAX_IX ? 0.0 : speed_half() / 2.0,
			                diatom_audio_dropped());
			if (card_due && t - t_start > paused_us && t - t_start - paused_us >= card_after) {
				card_due = false;
				if (diatom_hw_active()) card_later = true;
				else card_frame(sn->card, false);
			}
			hud_turn(&em, closed);
		}

		if (fast) {
			/* Record fast turns on the recording's wall clock (rec.h).
			 * Only live playback uses the speed-adjusted samples. */
			const uint64_t t = diatom_port_now_us();
			double us = rec_fast_t ? (double)(t - rec_fast_t) : periods * frame_us;
			size_t n;

			if (us > periods * frame_us * 2.0) us = periods * frame_us;
			n = (size_t)(us * audio_rate / 1000000.0);
			if (n > 4096) n = 4096;
			rec_fast_t = t;
			/* Max's ceiling is a safety bound, never a rate. */
			diatom_audio_fast_end(batch_t0, t, ran * frame_us,
			                      turn_half == SPEED_MAX_HALVES ? 0 : turn_half);
			rec_sound(NULL, n);
			g_rec_fast = true;
			rec_lasts = (double)n;
			fast_frames += ran;
		} else {
			rec_fast_t = 0;
			/* A core paced by its sound turns for as long as that lasts */
			rec_lasts = sound_paced ? (double)g_turn_sound : core_sound_rate / av.timing.fps;
			/* Slow, the picture lasts as it is seen to, and as in fast
			 * forward no sound is kept of it */
			if (slow) {
				rec_lasts /= g_wound;
				rec_sound(NULL, (size_t)rec_lasts);
				g_rec_fast = true;
			}
		}

		/* The rect was locked at load and never moved. That is right when the
		 * load-time geometry is the mode the game runs in and the change is an
		 * excursion - SNES and PC Engine hires - and wrong when the load-time
		 * value is a boot artifact.
		 *
		 * Measured 2026-08-26 with envlog, a probe, over 3600 frames:
		 *
		 *   genesis_plus_gx  Herzog Zwei       256x192 for 29 frames, then
		 *                                      320x224 for the other 3571
		 *                    Phantasy Star IV  256x192 for ONE frame
		 *   snes9x2010       four games        256x224 for all 3600
		 *   mednafen_pce_fast three games      256x243 for all 3600
		 *
		 * So the discriminator is not what changed, it is whether what we
		 * locked onto ever really held: relock only if the geometry we are
		 * displaying turned out to be transient. Genesis corrects itself
		 * within half a second, during the boot logo. A hires menu opened
		 * minutes in does not qualify and the rect stays put, which is the
		 * behavior locking the rect exists to protect. */
		if (diatom_env_geometry_changed()) {
			int nw, nh;
			double na;

			geom_changes++;
			if (frames - locked_at < SETTLE_FRAMES &&
			    diatom_env_new_geometry(&nw, &nh, &na) &&
			    (nw != g_base_w || nh != g_base_h)) {
				printf("diatom: geometry settled %dx%d -> %dx%d "
				       "at frame %ld\n",
				       g_base_w, g_base_h, nw, nh, frames);
				/* Reprinted in the SAME format as the load-time
				 * line so anything parsing that format sees the
				 * mode the game actually runs in by taking the
				 * last one. The core facts script took the first and
				 * recorded Genesis as 256x192 at 1.5238 - twenty-
				 * nine frames of boot - which a display
				 * table was then computed from. */
				printf("diatom: %dx%d (max %ux%u) aspect %.4f, "
				       "%.4f fps, %.0f Hz -> %d Hz\n",
				       nw, nh, av.geometry.max_width,
				       av.geometry.max_height, na,
				       av.timing.fps, av.timing.sample_rate,
				       g_caps.audio_rate);
				g_base_w      = nw;
				g_base_h      = nh;
				g_base_aspect = na;
				apply_display(g_mode, g_filter);
				locked_at = frames;
			}
		}

picture:
		/* Nothing over the launcher's screen once it ended the game in a
		 * hold (link_hold) */
		if (!g_link_hold_stop) {
			uint64_t p0 = diatom_port_now_us();
			const bool drawn = g_frame_fresh && (last_shown || pace_present_undrawn(g_frame_gpu, fast, sn->late_skip));

			/* A recording has what the panel gets, when it gets it */
			if (rec_on()) {
				const void *px = drawn ? rec_picture() : NULL;

				rec_turn(px, g_frame_w, g_frame_h, g_frame_pitch, g_policy.pixfmt, rec_lasts);
			}
			/* A frame run undrawn is not presented: its pixels are the last
			 * drawn frame's, already on the panel, and presenting them again
			 * would spend on the upload what skipping saved. Unless it is a
			 * GPU frame at 1x under frameskip=late, drawn ahead by a core on
			 * a thread of its own (pace.h, pace_present_undrawn). */
			present_frame(drawn);
			if (drawn) step_sleep.pictures++;
			t_shown = diatom_port_now_us();
			g_present_us += t_shown - p0;
			g_present_frames++;
		}
		/* The first frame since the launcher let the display go is on the
		 * panel: said once, as nothing of the launcher's is there now (its
		 * src/private.h) */
		if (g_shown_owed && diatom_port_on_glass()) {
			g_shown_owed = false;
			diatom_proto_send("SHOWN");
		}

		diatom_save_tick();
		save_report(false);
		/* A quick save's write or a quick load's read that finished on its
		 * thread: said, and a load handed to the core, between two frames */
		bg_report(false, true);

		step_proto_msg(&stop, NULL);

keys:
		/* The level keys, stepped here from what the port reports, before the
		 * tick that reports a move and the MENU chord check that reads one. */
		diatom_levels_frame();
		levels_tick();
		audio_tick();

		/* The pad, and Diatom's own keys pressed at any poll since the last
		 * turn: MENU, the stick's turn and the DS's screens act on a press
		 * edge read here once a turn, and a slow game's turn is long - a
		 * Saturn game at 10 fps lost an 80 ms MENU (2026-11-20), down and
		 * up again between two polls. Such a key is held for this turn and
		 * let go at the next, a press and a release a turn apart, as a short
		 * real one is; a key held is as it was. The core never sees these
		 * (MENU is never its button; the others are suppressed below), so
		 * the game's buttons are still as libretro polls them. Not Stick
		 * While Held's: a hold over in a moment holds nothing. */
		buttons = diatom_env_input_state();
		/* Player 2's presses keep the game awake too: in a game played in
		 * turns, player 1 touches nothing for all of player 2's */
		{
			const bool down = buttons != 0 || diatom_env_guest_pad() != 0;
			uint32_t own = DIATOM_BIT(DIATOM_BTN_MENU) | diatom_input_stick_keys(NULL);
			const uint32_t pressed = diatom_env_pressed();
			const unsigned levels = diatom_levels_presses();

			if (g_dual) own |= scr_own_keys(false);
			buttons |= pressed & own;
			/* A tap between two turns and a volume key are somebody too.
			 * What answers Auto Off's line is taken here whole: no key of
			 * Diatom's below sees it, nor as it is let go. */
			if (idle_note_input(down || pressed || levels != levels_was || diatom_env_sticks_pushed(), down)) {
				buttons = 0;
				sel_reset(diatom_env_input_state());
			}
			levels_was = levels;
		}

		/* Latched at whichever entry point began these frames - game start or
		 * menu resume - and narrowed here: a button the player has genuinely
		 * let go of becomes the game's again on its next real press. Tested
		 * against the raw pad state, so a button that is suppressed but still
		 * physically down stays latched. */
		held_at_entry &= buttons;

		/* SELECT's chords (chord.h): SELECT+R1 saves to the quick slot,
		 * SELECT+L1 loads from it, SELECT+R2 steps the speed up and
		 * SELECT+L2 down, and Fast Forward turns 1x into its speed and any
		 * fast step into 1x. Judged at the core's polls (sel_poll) and acted on
		 * here, once a turn, before the DS's L2 and R2 below, so a shoulder
		 * a chord took does not also switch a screen. */
		{
			unsigned acts = g_sel_acts;
			int step = ((acts >> CHORD_FASTER) & 1) - ((acts >> CHORD_SLOWER) & 1);
			bool normal = tapped_back, slow_again = false, slow_said = tapped_slow, climbs = false;
			const int ffwd_set = g_ffwd_set;

			tapped_back = tapped_slow = false;
			g_sel_acts = 0;
			sel_took = g_sel_took;
			g_sel_took = 0;
			shot_poll();
			clip_poll(false);
			rec_tick();
			if (acts & (1u << CHORD_SAVE)) quick_ask("save");
			if (acts & (1u << CHORD_LOAD)) quick_ask("load");
			/* The five a player gives keys (chord.h): the screenshot here;
			 * the next shader and display mode are the launcher's to
			 * step, keep and send back; Reset Game and Quit pause as MENU
			 * does, for the launcher to ask or to stop */
			if ((acts & (1u << CHORD_SHOT)) && !rec_pressed()) shot_take();
			if ((acts & (1u << CHORD_SHADER)) && diatom_proto_connected())
				diatom_proto_send("HOTKEY\tkey=shader");
			if ((acts & (1u << CHORD_DISPLAY)) && diatom_proto_connected())
				diatom_proto_send("HOTKEY\tkey=display");
			if ((acts & ((1u << CHORD_RESET) | (1u << CHORD_QUIT))) && diatom_proto_active()) {
				snprintf(g_pause_for, sizeof g_pause_for, "%s",
				         (acts & (1u << CHORD_QUIT)) ? "quit" : "reset");
				g_pause_requested = true;
			}
			g_ffwd_set = -1;
			{
				const unsigned went = g_bare_went;
				const bool rew = acts & (1u << CHORD_REWIND), brew = went & DIATOM_BIT(DIATOM_BTN_L2);

				g_bare_went = 0;
				if (linked()) {
					if (g_slow_on) {
						slow_set(false);
						g_slow_held.on = false;
						slow_said = false;
						normal = true;
					}
					if (rew || brew) {
						pop_up("NOT WITH A", "LINK CABLE", "", 0);
						printf("diatom: no rewind and no slow motion with a Link Cable in\n");
						fflush(stdout);
					}
				} else if (rw_on()) {
					rewinds = rew || brew;
					rewinds_bare = !rew;
				} else if (rew && g_slow_held.on) {
					g_slow_held.bare = false;          /* SELECT came a moment after */
				} else if ((rew || brew) && g_slow > 0) {
					/* No tape in this game: slow motion while it is held, or
					 * on and off by a tap; a speed that is on goes first */
					if (g_speed_ix > 0 || g_slow_on) normal = true;
					else {
						slow_set(true);
						slow_said = true;
						g_slow_held.on = true;
						g_slow_held.bare = !rew;
						g_slow_held.at = now_ms();
					}
				}
				if (g_slow_held.on && !(g_slow_held.bare ? (g_bare & DIATOM_BIT(DIATOM_BTN_L2)) != 0
				                                         : chord_holding(&g_sel, CHORD_REWIND))) {
					g_slow_held.on = false;
					if (g_slow_held.bare || now_ms() - g_slow_held.at >= TAP_MS) normal = true;
				}

				/* Fast Forward's press, by its chord or R2 alone */
				if ((acts & (1u << CHORD_FFWD)) && g_ff_held.on) {
					g_ff_held.bare = false;
					acts &= ~(1u << CHORD_FFWD);
				} else if ((acts & (1u << CHORD_FFWD)) || (went & DIATOM_BIT(DIATOM_BTN_R2))) {
					const bool bare = !(acts & (1u << CHORD_FFWD));

					if (bare || g_speed_ix == 0) {
						g_ff_held.on = true;
						g_ff_held.bare = bare;
						g_ff_held.was_slow = g_slow_on;
						g_ff_held.at = g_ff_held.up = now_ms();
						/* On already, R2 alone holds it on, and it is off after */
						if (g_speed_ix > 0) g_look_at = now_ms();
						else acts |= 1u << CHORD_FFWD;
					}
				}
				if (g_ff_held.on && !(g_ff_held.bare ? (g_bare & DIATOM_BIT(DIATOM_BTN_R2)) != 0
				                                     : chord_holding(&g_sel, CHORD_FFWD))) {
					const bool tapped = !g_ff_held.bare && now_ms() - g_ff_held.at < TAP_MS;

					g_ff_held.on = false;
					/* A tap leaves it on, or is normal speed again from slow
					 * motion; a hold gives back what was on before it */
					if (!tapped || g_ff_held.was_slow) normal = true;
					slow_again = !tapped && g_ff_held.was_slow;
				} else if (g_ff_held.on && g_speed_ix > 0 && g_speed_ix < SPEED_MAX_IX && now_ms() - g_ff_held.up >= CLIMB_MS) {
					g_ff_held.up += CLIMB_MS;
					climbs = true;
				}
			}
			if ((acts & ((1u << CHORD_FASTER) | (1u << CHORD_SLOWER) | (1u << CHORD_FFWD))) ||
			    ffwd_set >= 0 || normal || slow_said || climbs) {
				int to = g_speed_ix + step + climbs;

				/* A press is the next speed: from 1x the one it is given,
				 * then each step past it to Max, and 1x after that. Over
				 * a step in the same turn. */
				if (acts & (1u << CHORD_FFWD))
					to = g_speed_ix == 0 ? g_ff_ix : g_speed_ix < SPEED_MAX_IX ? g_speed_ix + 1 : 0;
				if (normal) to = 0;
				/* The launcher's FN switch, over both: Fast Forward's speed
				 * while it is on, 1x as it goes off (SETFFWD) */
				if (ffwd_set >= 0) {
					to = ffwd_set ? g_ff_ix : 0;
					g_ff_held.on = false;
				}
				/* Slow motion is no step of these: from it, Faster is 1x */
				if (g_slow_on && !slow_said && step > 0) to = 0;
				if (!slow_said && (normal || to > 0 || step > 0)) {
					slow_set(false);
					g_slow_held.on = false;
				}
				if (slow_again) slow_set(true);
				if (to != g_speed_ix) g_look_at = now_ms();
				if (to < 0) to = 0;
				if (to >= SPEED_STEPS) to = SPEED_STEPS - 1;
				if (to != g_speed_ix) {
					step_report(speed_half(), step_frames, step_us,
					            diatom_port_now_us() - step_t0,
					            paused_us - step_pause0, frame_us,
					            diatom_audio_dropped() - step_drop0, &step_sleep);
					g_speed_ix = to;
					{
						char x[8];

						speed_said(speed_half(), x, sizeof x);
						printf("diatom: speed %s%s\n", x, g_speed_ix == SPEED_MAX_IX ? "" : "x");
					}
					fflush(stdout);
					step_frames = 0;
					step_us = 0.0;
					memset(&step_sleep, 0, sizeof step_sleep);
					step_t0 = diatom_port_now_us();
					step_pause0 = paused_us;
					step_drop0 = diatom_audio_dropped();
				}
				/* At an end as well: the press is answered on screen */
				speed_emit();
			}
		}

		/* A game with two screens, a DS game: its buttons are screens.h's
		 * (THE BUTTONS). L1 and R1 are the DS's shoulders. L2 brings the
		 * other screen in front, R2 turns stylus mode on and off, and while
		 * it is on the d-pad moves the cursor and A is the stylus on the
		 * screen. L2 and R2 under MENU are left to MENU's chords, and under
		 * SELECT to its (sel_took). MENU+L1
		 * switched the screens too, from before L2 did; it went on
		 * 2026-11-06, L2 alone being the one way, and L1 under MENU
		 * was the DS's own L again until MENU's chords (mchord) took it
		 * for the screenshot, where the launcher gives them. The pointer
		 * goes to the core on its next frame. */
		{
			uint32_t sty_mask = 0;

			if (g_dual) {
				uint32_t down = buttons & ~prev_buttons & ~sel_took;
				uint32_t lent = scr_own_keys(true) & ~scr_own_keys(false);
				bool was = sty_on();

				bool menu = (buttons & DIATOM_BIT(DIATOM_BTN_MENU)) != 0;

				if ((down & DIATOM_BIT(DIATOM_BTN_L2)) && !menu)
					screens_switch();
				if ((down & DIATOM_BIT(DIATOM_BTN_R2)) && !menu)
					stylus_set(!sty_on());
				/* Lent and given back mid-press: a d-pad direction or A
				 * held as the stylus comes on moves and touches nothing
				 * until pressed again, and one held as it goes off reaches
				 * the game on its next press, as a button held into a
				 * resume does. */
				if (!was && sty_on()) sty_wait = buttons & lent;
				if (was && !sty_on()) held_at_entry |= buttons & lent;
				sty_wait &= buttons;
				sty_mask = scr_own_keys(sty_on());
				if (sty_on()) {
					uint32_t b = buttons & ~sty_wait;
					unsigned dirs =
					    (b & DIATOM_BIT(DIATOM_BTN_UP)    ? STY_UP    : 0) |
					    (b & DIATOM_BIT(DIATOM_BTN_DOWN)  ? STY_DOWN  : 0) |
					    (b & DIATOM_BIT(DIATOM_BTN_LEFT)  ? STY_LEFT  : 0) |
					    (b & DIATOM_BIT(DIATOM_BTN_RIGHT) ? STY_RIGHT : 0);

					sty_frame(dirs, (b & DIATOM_BIT(DIATOM_BTN_A)) != 0);
				}
				{
					int16_t px, py;
					bool pd = sty_pointer(&px, &py);

					diatom_env_pointer(pd, px, py);
				}
			}

			/* The buttons the map gives the stick (`r2:stick`, the PSP's
			 * R2 by default, which the PSP has no button for; `l2:stickhold`):
			 * a press of Stick On/Off turns the d-pad into the stick and
			 * back, and while Stick While Held is held it is on its other
			 * side; neither reaches the core. Under MENU a button is MENU's;
			 * under SELECT, a hotkey's (sel_took), and one a chord took
			 * starts no hold until it is let go. */
			{
				uint32_t hold, tog = diatom_input_stick_keys(&hold);

				if (tog | hold) {
					const bool menu = (buttons & DIATOM_BIT(DIATOM_BTN_MENU)) != 0;
					uint32_t down = buttons & ~prev_buttons & ~sel_took;

					if ((down & tog) && !menu)
						stick_emit(diatom_input_stick_flip());
					if ((down & hold) && !menu) stick_hold |= down & hold;
					stick_hold &= buttons;
					diatom_input_stick_hold(stick_hold != 0);
					sty_mask |= tog | hold;
				} else {
					stick_hold = 0;
				}
			}

			/* The single writer. Every reason to hide a button from the core
			 * is composed here, so no reason can clear another. */
			diatom_env_suppress(held_at_entry | sty_mask);
		}

		/* MENU is a modifier too, so it is armed by its press and acts on
		 * its RELEASE. MENU+R1 stepped the speed until 2026-11-07, when
		 * SELECT+R2 and SELECT+L2 took it (chord.h); R1 under MENU is the
		 * game's again, as L1 under it is since the DS's screens left it. */
		{
			uint32_t pressed = buttons & ~prev_buttons;

			const uint64_t up = diatom_env_menu_up();

			if (pressed & DIATOM_BIT(DIATOM_BTN_MENU)) {
				menu_armed = true;
				menu_chorded = false;
				menu_up_us = 0;
			}
			if (!menu_up_us) menu_up_us = up;
			/* A level that moves while MENU is held made MENU a modifier
			 * too: the Pixel 2's brightness is MENU plus the volume keys,
			 * and letting go of MENU afterwards must not open the menu.
			 * Read every frame so `levels_moved` stays current. */
			if (levels_moved() && (buttons & DIATOM_BIT(DIATOM_BTN_MENU)))
				menu_chorded = true;
			/* MENU+START held, the way Home (home_pill): Home's, and
			 * MENU opens nothing as it is let go */
			if (g_home && (buttons & DIATOM_BIT(DIATOM_BTN_MENU))) menu_chorded = true;
		}

		/* MENU's chords (chord.h, mchord), judged at the core's polls and
		 * acted on here, after MENU's own press, so one made in the turn
		 * MENU went down still leaves MENU opening nothing: the screenshot
		 * as SELECT's (shot_take: its notice, its shutter), and the lock,
		 * a pause as MENU's, for the launcher to lock the handheld over
		 * the game and resume it (PAUSED for=lock), and SELECT the same for
		 * its Quick Settings (PAUSED for=quick) */
		{
			unsigned mc = g_mc_acts;

			g_mc_acts = 0;
			if (mc) {
				menu_chorded = true;
				if ((mc & (1u << MCHORD_SHOT)) && rec_pressed()) {
					/* Kept down, it is no hold that starts another */
					mchord_done(&g_mc);
					mc &= ~((1u << MCHORD_SHOT) | MCHORD_LET | MCHORD_HELD);
				}
				if (mc & (1u << MCHORD_SHOT)) {
					/* A press or a hold, not known yet: its frame is
					 * this one either way */
					if (g_mc.hold_ms) shot_keep();
					else shot_take();
				}
				if (mc & MCHORD_LET) shot_kept(true);
				if (mc & MCHORD_HELD) rec_held();
				if ((mc & (MCHORD_QUICK | 1u << MCHORD_LOCK)) && diatom_proto_active()) {
					/* Both in one turn: the lock, which nothing is over */
					snprintf(g_pause_for, sizeof g_pause_for, "%s", mc & (1u << MCHORD_LOCK) ? "lock" : "quick");
					g_pause_requested = true;
				}
			}
		}

		/* MENU is Diatom's own key and the ports no longer act on it, because
		 * what it means is host policy: standalone it ends the session, under
		 * the launcher it opens the launcher's menu. On release, and only for a
		 * press this loop saw, unless that press became a chord: a MENU still
		 * held when a menu resumes the game was not pressed here. It came up
		 * where the kernel says so too, though it is down again already by
		 * the time a slow game's turn asks: that one is the menu's. */
		const bool let_go = menu_armed && !menu_chorded &&
		                    (((prev_buttons & ~buttons) & DIATOM_BIT(DIATOM_BTN_MENU)) || menu_up_us);

		const bool asked = rewinds || g_link_held_us || let_go || take_pause_request();

		if (asked || away) {
			/* A pause this player asked for is this player's, whatever the
			 * other one of a match does */
			g_match_held = away && !asked;
			if (g_match_held) snprintf(g_pause_for, sizeof g_pause_for, g_link_wait_fd >= 0 ? "linkwait" : "link");
			away = false;
			g_pause_up = let_go && !rewinds && !g_link_held_us ? menu_up_us : 0;
			menu_armed = false;
			if (!rewinds && !diatom_proto_active()) {
				stop = true;
			} else {
				uint64_t pause_t0 = diatom_port_now_us();
				bool resumed;

				/* The menu is the launcher's, at the governor's clock and
				 * under no ceiling; a fast game takes the top one back on
				 * its next turn, and a game at 1x its ceiling here. */
				if (rewinds) {
					/* The game stands still for it as for a menu */
					bool tap = false, clean = false;

					rewinds = false;
					resumed = rewind_held(sn, av.timing.fps, rewinds_bare, &tap, &clean);
					/* Slow motion, or normal speed again from a speed that
					 * was on: with the acts of the next turn */
					if ((tap || clean) && (g_speed_ix > 0 || g_slow_on)) tapped_back = true;
					else if (tap) {
						slow_set(true);
						tapped_slow = true;
					}
				} else if (g_link_held_us) {
					/* The Link Cable's hold was this pause, inside the
					 * frame (link_hold): its time and how it ended */
					pause_t0 -= g_link_held_us;
					resumed = !g_link_hold_stop;
					g_link_held_us = 0;
				} else {
					diatom_port_fast_clock(false, false);
					diatom_port_power(DIATOM_POWER_FULL);
					if (card_later) {
						card_later = false;
						card_frame(sn->card, false);
					}
					/* MENU in a clip played on from is a menu of its own:
					 * the launcher asks there for the clip again (SETCLIP
					 * do=back) */
					const bool played = g_clip.playing_on && !g_pause_for[0];

					if (played) {
						g_clip.asked[0] = '\0';
						snprintf(g_pause_for, sizeof g_pause_for, "played");
					}
					resumed = menu_pause(sn);
					if (resumed && played && !strcmp(g_clip.asked, "back")) {
						g_clip.asked[0] = '\0';
						resumed = clip_show(sn, av.timing.fps, frame_us, lock > 0, audio_cap);
					} else {
						/* Whatever was done in it, the game did not run there */
						rw_cut();
					}
				}
				diatom_port_power(power_fast ? DIATOM_POWER_FULL : g_power_level);
				g_power_calm_us = diatom_port_now_us() + 1000000;
				power_drops = diatom_audio_dropped();
				/* The menu's own frames are not the game's */
				fw.seen = diatom_port_refreshes_missed();
				g_paused_preview = NULL;

				/* The summary line divides frames by wall clock, and an open
				 * menu produces no frames, so without this a long menu reads
				 * as the core having run slow. Measured on device: "364
				 * frames in 25.20s = 14.44 fps" was six seconds of play and
				 * nineteen of menu. Pacing already rebases next_us below for
				 * the same reason; the summary was simply never told. */
				paused_us += diatom_port_now_us() - pause_t0;

				if (!resumed) {
					stop = true;
				} else {
					/* The clock ran on while the menu was open. Without this the
					 * loop believes it is thousands of frames late and spends the
					 * next second catching up. */
					next_us = (double)diatom_port_now_us();
					g_turn_sound = 0;
					sound_debt_us = 0.0;
					autorate_pause();
					{
						/* The window's clock restarts where the game's now is
						 * (the menu's time is in paused_us), and the sound a
						 * core's thread made meanwhile is not the game's */
						const uint64_t tn = (uint64_t)next_us;

						emumeter_rebase(&em, frames,
						                __atomic_load_n(&g_sound_made, __ATOMIC_RELAXED),
						                g_pictures,
						                tn - t_start > paused_us ? tn - t_start - paused_us : 0);
					}

					/* And the device played the sound buffer out meanwhile, so
					 * it is filled back to target before the first frame. */
					diatom_audio_prime();

					/* Re-read input and treat it as already-seen, so a key still
					 * held is not a fresh press.
					 *
					 * Clearing prev_buttons instead looks equivalent and is not:
					 * a finger can still be on a key when the launcher resumes,
					 * and the next frame reads that as a fresh press. Measured
					 * with a human 2026-08-25, when the menu opened on MENU's
					 * press - one press produced two menus. On release now, a
					 * MENU held across the resume would otherwise arm, and open
					 * the menu again when let go. */
					diatom_env_input_poll();
					prev_buttons = diatom_env_input_state();
					diatom_env_pad_forget();
					menu_armed = false;

					/* Resuming fast is the one moment the speed could surprise,
					 * so it is said again. At 1x there is nothing to say. */
					if ((g_speed_ix > 0 || g_slow_on) && !tapped_slow && !tapped_back) speed_emit();

					/* prev_buttons covers everything edge-triggered, which is
					 * every consumer except the one that matters: the core reads
					 * the LEVEL, in cb_input_state. So choosing Continue with A
					 * put an A into the game - a stray jump on every dismissal.
					 *
					 * menu_pause blocks in proto_poll and never polls the pad, so
					 * the whole menu session's events queue up and land in one
					 * drain here. Nothing in that batch was aimed at the game.
					 *
					 * Suppressed until RELEASE rather than until the next press,
					 * and deliberately not narrowed to buttons that went down
					 * while paused. That narrowing looks more precise and has a
					 * hole: release A during the menu, press it again to choose
					 * Continue, and it was held before the menu too, so it would
					 * not be caught. Holding a direction across a menu is the cost,
					 * and it self-corrects on the next press.
					 *
					 * Set here as well as at the top of the loop because `continue`
					 * goes straight to retro_run - recording the latch without
					 * applying it would leak the button on exactly the frame this
					 * exists to protect. */
					held_at_entry = prev_buttons;
					/* A SELECT the menu was opened over is no chord or tap
					 * of this game's: it is held_at_entry's until let go */
					sel_reset(prev_buttons);
					sel_took = 0;
					diatom_env_suppress(held_at_entry |
					                    (g_dual ? scr_own_keys(sty_on()) : 0));
					continue;
				}
			}
		}
		prev_buttons = buttons;
		/* A turn for MENU alone, with no frame in it, has no time to keep */
		if (ran == 0) continue;

		{
			size_t q = diatom_port_audio_queued();
			if (q < q_min) q_min = q;
			if (q > q_max) q_max = q;
		}
		if (!slow) diatom_audio_sync();

		const double sound_us = sound_paced ? (double)g_turn_sound * 1000000.0 / audio_rate : 0.0;

		if (sound_us > 0.0) {
			/* The work's lateness, for frameskip=late (above): what this turn
			 * took, less its sound's wait for room, past what its sound
			 * lasts, carried; never below nothing (time spare is not banked)
			 * and never more than four frames, the schedule's own stall rule.
			 * Fast too: the calls of a game with no speed to spare are told
			 * as at 1x (pace.h) */
			const double busy = (double)(diatom_port_now_us() - batch_t0) -
			                    (double)(diatom_audio_held_us() - held_us0);

			sound_debt_us += busy - sound_us;
			if (sound_debt_us < 0.0) sound_debt_us = 0.0;
			if (sound_debt_us > frame_us * 4.0) sound_debt_us = frame_us * 4.0;
			step_sleep.made_us += sound_us;
			if (fast) {
				pace_leave_turn(&leave, busy, sound_us, frame_us);
				memcpy(step_sleep.way, leave.speed, sizeof step_sleep.way);
			} else {
				turn_busy = busy;
				turn_made = sound_us;
			}
		}
		if (sound_us > 0.0 && !fast) {
			next_us += fmin(sound_us, frame_us * 4.0);
			/* A turn whose sound waited for room (audio.c, HOLD) left the
			 * queue full: the next one waits until it is back at its
			 * target, so the sound is no later than before the burst, where
			 * rate control alone would take seconds to bring it down */
			if (diatom_audio_held_pushes() != held0 && audio_cap > 0 && g_caps.audio_rate > 0) {
				const double q = (double)diatom_port_audio_queued(), target = audio_cap / 2.0;
				const double back = (double)diatom_port_now_us() +
				                    (q > target ? (q - target) * 1e6 / g_caps.audio_rate : 0);

				if (next_us < back) next_us = back;
			}
		} else if (fast) {
			/* The time the turn's frames stand for at the step, not the two
			 * refreshes the turn is drawn in: a core that ran the step's
			 * frames sleeps to the turn's end as before, and one that could
			 * not runs its next turn at once, flat out, where it slept
			 * before. Pokemon Black on the Pixel 2, at 11 to 12 ms a frame,
			 * fitted 2 frames in a turn and went 1.0x at every step past
			 * 1.5x, the emulation thread idle a fifth of the time
			 * (2026-11-16); flat out it is 1/12 ms, 1.39x. Never over the
			 * step for long: one turn of debt at most (below). A core
			 * paced by its sound makes one to four refreshes for a
			 * picture, twice that with one left out, and ten on a still
			 * screen, so its turn stands for its sound, ten a call at
			 * most. */
			next_us += (sound_us > 0.0 ? fmin(sound_us, frame_us * 10.0 * ran) : frame_us * ran) * 2.0 / turn_half;
			/* Max holds to no step: the next turn at once, no debt kept
			 * and none given up, since there is no schedule to be behind */
			if (turn_half == SPEED_MAX_HALVES) next_us = (double)diatom_port_now_us();
		} else {
			next_us += frame_us * periods;
			/* Locked (src/pace.h): the measured refresh as the period, and
			 * the next frame handed over half a refresh from the boundary,
			 * where a millisecond's noise cannot carry it across - only from
			 * a turn on time, whose start was the schedule's */
			if (lock > 0 && t_shown >= batch_t0 && (double)diatom_port_now_us() < next_us) {
				uint64_t vb;
				double per;

				if (diatom_port_vblank(&vb, &per)) {
					frame_us = per;
					next_us += pace_phase_step((double)t_shown, (double)vb, per, per / 2,
					                           PACE_PHASE_GAIN, per * PACE_PHASE_MAX_FRAC);
				}
			}
		}
		if (slow) {
			const double lasts = sound_paced && turn_made > 0 ? fmin(turn_made, frame_us * 4.0) : frame_us;

			slow_turn(lasts / frame_us, frame_us, &next_us);
			turn_made = 0;
			fw.seen = diatom_port_refreshes_missed();
		}
		g_turn_sound = 0;
		now = diatom_port_now_us();
		/* MENU held for its menu: let go, it is this turn's */
		const bool menu_down = menu_armed && !menu_chorded && (prev_buttons & DIATOM_BIT(DIATOM_BTN_MENU));

		if (next_us > (double)now) {
			double d = next_us - (double)now;

			/* A DS whose frame the other one stands still for is late, and
			 * its schedule goes on from here: else it rests for the time it
			 * made up and is as late the next time */
			if (menu_down) menu_up = menu_sleep(next_us);
			else if (!g_radio) diatom_port_sleep_us(d);
			else if (g_core->zn_radio_rest((unsigned)d)) next_us = (double)diatom_port_now_us();
			step_sleep.us += d;
			if (turn_short) step_sleep.short_us += d;
		} else if (fast) {
			/* Behind, fast. One turn of debt is kept, so a turn that ran
			 * over (a busy moment) is repaid by the next and a core that
			 * reaches the step holds it; no more, so a core short of the step
			 * runs flat out and never sprints past the step later to repay
			 * a slow stretch. */
			if ((double)now - next_us > frame_us * periods) {
					step_sleep.lost_us += (double)now - next_us - frame_us * periods;
					next_us = (double)now - frame_us * periods;
				}
		} else {
			/* Behind at 1x (pace.h). The debt is kept and the next turns
			 * repay it, unless it is more than four frames: something stalled
			 * - the scheduler, a page fault, a slow core - and trying to catch
			 * up would just run fast for a while, which looks worse than
			 * dropping the debt. And only as deep as the sound queue: the
			 * rest is time the device already played silence for, and
			 * repaying it overfilled the queue, the newest sound refused.
			 * Both counted, because a loop that resyncs often is a loop that
			 * is lying about its frame rate. */
			const double depth_us = audio_cap > 0 && g_caps.audio_rate > 0
			                      ? pace_depth_frames(audio_cap) * 1e6 / g_caps.audio_rate
			                      : 0.0;
			double keep_us;

			switch (pace_when_late((double)now - next_us, frame_us, depth_us, &keep_us)) {
			case PACE_RESYNC:
				/* A sleep or file stall is no picture's work (framerate.h).
				 * Discard its sound debt with its deadline. Otherwise even
				 * the first on-time pictures of a movie are skipped. Short
				 * runs of slow frames still pay down their own debt. */
				if (turn_busy > FR_STALL_US) sound_debt_us = 0.0;
				next_us = (double)now;
				resyncs++;
				if (g_speed_ix == 0) power_trouble("a stall", now);
				break;
			case PACE_CAUGHT_UP:
				next_us = (double)now - keep_us;
				caught_up++;
				break;
			case PACE_KEEP:
				break;
			}
		}
		if (next_us <= (double)now && menu_down) menu_up = menu_sleep(0);
		{
			const double turn_us = (double)(diatom_port_now_us() - batch_t0);

			step_us += turn_us;
			if (fast) fast_us += turn_us;
			if (turn_made > 0.0) autorate_turn(turn_us, turn_busy, turn_made, !last_shown);
			else autorate_pause();
		}
	}

	/* Read the clock before the capture: converting and writing a full-screen
	 * BMP costs hundreds of milliseconds, and it happens after the last frame.
	 * Measured on the Brick: leaving it inside the timed span understated a
	 * perfectly paced 59.73fps loop as 58.1 - a measurement bug wearing the
	 * costume of a pacing bug. */
	if (g_terminate)
		printf("diatom: terminated by signal; saving\n");
	if (diatom_env_core_quit())
		printf("diatom: the game ended itself (RETRO_ENVIRONMENT_SHUTDOWN); saving\n");
	/* The game is over, and a rumble it had going stops now rather than
	 * after the saves below, which can take a second: a power press ends a
	 * game this way and the device powers off after them (the core's stop
	 * resets the hold). */
	diatom_rumble_hold(true);
	diatom_audio_turn(false, false, false);
	diatom_port_audio_discard();
	autorate_end();
	diatom_port_fast_clock(false, false);
	diatom_port_power(DIATOM_POWER_FULL);
	/* And the guests' file goes now, before EXIT, so it is gone by the time
	 * the launcher hears the game end (guest.h) */
	guest_set(false, "", 0, 0);
	/* Same Buttons is this play's alone, and who a USB pad is */
	diatom_input_set_same(false);
	diatom_input_set_usb2(false);

	/* The game is over and what is left is the card's: the save, the state,
	 * the picture. Said, so the launcher, which ends a Diatom that does not
	 * answer its STOP, knows this one is at work: 18 MB take a slow card
	 * seconds (WRITING on=0 once it is done). */
	diatom_proto_send("WRITING\ton=1");
	/* A quick save still on its thread is finished and said before EXIT; a
	 * quick load is not handed to a game that is over. */
	bg_report(true, false);
	diatom_env_poll_hook(NULL);
	diatom_env_link_hold(NULL);
	g_link_on = false;
	g_hold_sn = NULL;
	g_link_hold_stop = false;

	/* Both paths, and in this order: the game's own save first, because losing
	 * it is a defect, then the state, which is a convenience. One the card
	 * did not take is said too: the next start goes on from the state before,
	 * or from none. */
	diatom_save_shutdown();
	save_report(true);
	diatom_lastdisc_seen(g_core);    /* one a quick load or a rewind brought */
	if (sn->state_exit && !left_in_boot && !g_exit_kept) {
		rewsave_take(sn->state_exit);
		saved = diatom_state_save(g_core, sn->state_exit);
		rewsave_give(sn->state_exit, saved, true);
	}
	rs_wait();
	if (!saved) state_lost = diatom_state_failed();
	if (sn->state_exit && g_exit_kept) state_lost = true;
	if (state_lost) diatom_proto_send("ERROR\tcode=state_failed\tmsg=%s", sn->state_exit);
	/* A recording's file is whole, and said, before EXIT: the launcher
	 * counts the card's pictures at that */
	shot_kept(false);
	clip_poll(true);
	rec_pill_off();
	{
		rec_result r;

		if (rec_finish(&r)) rec_said(&r, true);
	}
	if (card_later) card_frame(sn->card, true);

	/* The frame the player was looking at, for the launcher's card - written
	 * with the exit state so a card that shows a preview always has a state
	 * to resume, and announced before EXIT so it is on disk before the
	 * launcher redraws. A state the card did not take leaves the one before
	 * it, and that one's picture with it. A temporary game has no state and
	 * no card: its picture is for its pauses alone. */
	if (sn->preview && !sn->temporary && !left_in_boot && !state_lost && write_preview(sn->preview))
		diatom_proto_send("PREVIEW\tpath=%s", sn->preview);
	diatom_proto_send("WRITING\ton=0");

	if (fast_frames)
		step_report(speed_half(), step_frames, step_us,
		            diatom_port_now_us() - step_t0,
		            paused_us - step_pause0, frame_us,
		            diatom_audio_dropped() - step_drop0, &step_sleep);

	{
		uint64_t t_end = diatom_port_now_us();

		if (sn->shot)
			printf("diatom: capture %s: %s\n", sn->shot,
			       diatom_port_capture(sn->shot) ? "ok" : "FAILED");

		uint64_t span = t_end - t_start;
		double fast_secs = fast_us / 1000000.0;
		double secs = (span > paused_us ? span - paused_us : 0) / 1000000.0 - fast_secs;
		long   paced = frames - fast_frames;

		if (secs < 0) secs = 0;
		printf("diatom: %ld frames in %.2fs = %.2f fps (target %.4f)\n",
		       paced, secs, secs > 0 ? paced / secs : 0.0, lock > 0 ? 1e6 / frame_us : av.timing.fps);
		if (lock > 0)
			printf("diatom: locked to the display: its refresh measured at %.4f Hz, the core's own %.4f fps\n",
			       1e6 / frame_us, av.timing.fps);
		/* Fast forward is kept out of the rate, as the menu is, and said. */
		if (fast_frames)
			printf("diatom: %ld more frames fast over %.2fs = %.2fx, "
			       "excluded from the rate above\n",
			       fast_frames, fast_secs,
			       fast_secs > 0 ? fast_frames / fast_secs / av.timing.fps : 0.0);
		if (run_n_shown)
			printf("diatom: the core took %.2f ms a drawn frame on average "
			       "(%.0f fps if unpaced)\n",
			       run_us_shown / run_n_shown / 1000.0,
			       1000000.0 / (run_us_shown / run_n_shown));
		if (run_n_unshown)
			printf("diatom: and %.2f ms a frame run undrawn, over %ld\n",
			       run_us_unshown / run_n_unshown / 1000.0, run_n_unshown);
		if (late_unshown)
			printf("diatom: %ld frame(s) ran late at 1x and were left undrawn "
			       "(frameskip=%s), %.1f%% of them\n", late_unshown,
			       sn->late_steady ? "steady" : "late",
			       paced ? late_unshown * 100.0 / paced : 0.0);
		if (g_swapped_frames || g_unseen_frames)
			printf("diatom: %ld picture(s) taken by the port without a copy, %ld frame(s) not copied "
			       "as they were not shown%s\n", g_swapped_frames, g_unseen_frames,
			       g_unseen_copy ? ", until the core said one was the next's" : "");
		if (fast_unshown)
			printf("diatom: %ld of them run unshown, the core told to skip drawing them; "
			       "a frame %.1f ms shown, %.1f ms unshown\n",
			       fast_unshown, shown_us / 1000.0, unshown_us / 1000.0);
		/* Stated rather than silently subtracted, so the line cannot be read
		 * as wall clock by anyone who does not know it is not. */
		if (paused_us)
			printf("diatom: %.2fs paused, excluded from the rate above\n",
			       paused_us / 1000000.0);
		printf("diatom: %ld geometry change(s), last rect %dx%d at %d,%d\n",
		       geom_changes, g_dst.w, g_dst.h, g_dst.x, g_dst.y);
		printf("diatom: %ld resync(s)\n", resyncs);
		if (diatom_port_refreshes_missed() != missed0 || held)
			printf("diatom: %u refresh(es) missed with the frame ready%s\n",
			       diatom_port_refreshes_missed() - missed0,
			       held ? "; the CPU and the GPU held at their tops" : "");
		printf("diatom: %ld debt(s) cut to the sound queue's depth\n", caught_up);
		if (g_present_frames)
			printf("diatom: present avg %.2f ms over %ld frames\n",
			       (double)g_present_us / (double)g_present_frames / 1000.0,
			       g_present_frames);
		if (g_border_made)
			printf("diatom: border blur made %ld time(s), %.2f ms each on average\n",
			       g_border_made, (double)g_border_us / (double)g_border_made / 1000.0);
		if (fast_frames) diatom_audio_fast_report();
		printf("diatom: audio dropped %llu frame(s)\n",
		       (unsigned long long)diatom_audio_dropped());
		if (diatom_audio_held_pushes())
			printf("diatom: audio waited %.1f s for room, over %llu push(es)\n",
			       diatom_audio_held_us() / 1e6, (unsigned long long)diatom_audio_held_pushes());
		printf("diatom: audio IN  peak %d rms %.0f, %llu of %llu non-zero\n",
		       diatom_audio_in_peak(), diatom_audio_in_rms(),
		       (unsigned long long)diatom_audio_in_nonzero(),
		       (unsigned long long)diatom_audio_in_samples());
		printf("diatom: audio OUT peak %d rms %.0f (%.1f%% fs), "
		       "%llu of %llu samples non-zero\n",
		       diatom_audio_peak(), diatom_audio_rms(), diatom_audio_peak() * 100.0 / 32767.0,
		       (unsigned long long)diatom_audio_nonzero(),
		       (unsigned long long)diatom_audio_samples());
		printf("diatom: audio quiet for %llu frame(s), fades included\n",
		       (unsigned long long)diatom_audio_quiet_frames());
		printf("diatom: audio queued min %zu max %zu final %zu, target %d, capacity %d\n",
		       q_min == (size_t)-1 ? 0 : q_min, q_max,
		       diatom_port_audio_queued(),
		       g_caps.audio_buffer_frames / 2, g_caps.audio_buffer_frames);
		printf("diatom: rate control drift %+.3f%% (max %+.3f%%)\n",
		       diatom_audio_ratio_drift() * 100.0, 0.5);
		diatom_env_core_log_summary();
	}

	/* The play is over: what the core says as it closes is a few lines and
	 * goes to the log again (a linked DS says there how long it waited for the
	 * other one's answers; no log had that line before 2027-01-02) */
	diatom_env_core_log_quiet(false);
	diatom_core_stop(g_core);
	/* No dlclose here: only the core that runs one game per load is
	 * unloaded, by diatom_core_stop itself (core.c). */

	/* Stop presenting BEFORE saying so. The launcher begins drawing the moment
	 * it reads EXIT, and until this call returned the flip thread could still
	 * have a pan in flight - two processes driving one framebuffer, which
	 * measured from the launcher side as a boundary sweeping down the panel
	 * over several frames. Not a wedge, because the window is milliseconds,
	 * but the contract below is only true once this has returned.
	 *
	 * BLANK, and the asymmetry with the pause above is the whole point. This
	 * park replaces whatever is on glass, and at an exit that is often the
	 * launcher's own in-game menu - the player quit from it. Parking the last
	 * frame there showed a bare game frame, without the menu, for the few tens
	 * of milliseconds before the shelf faded up: a flash on quit and never on
	 * opening the menu, which is exactly the asymmetry that identified it. The
	 * launcher fades up from black, so black is the state it is about to
	 * assume anyway. */
	present_stop(DIATOM_PARK_BLANK);
	/* Up through the saves above, and gone with the display */
	g_game_sign = (sharesign){ 0 };
	rec_share_set(0, 0);
	/* The next game is one screen until it says otherwise; the planes go
	 * now, so nothing presented between games is cut in two. */
	g_dual = false;
	g_nplanes = 0;
	diatom_port_planes(NULL, 0);
	sty_reset(0, 0);
	diatom_env_pointer(false, 0, 0);

	/* The game ran and stopped, which is EXIT rather than ERROR whatever the
	 * reason. The launcher may take the display back now.
	 *
	 * A lost DS radio reports linklost, and so does a match whose other
	 * handheld went. One whose two games ran apart reports differs. STOP, QUIT, standalone MENU,
	 * closing the window and SIGTERM report user. The crash handler
	 * above owns reason=crash.
	 *
	 * state=none: the game ended itself and left nothing to save, as a Java
	 * game's Exit does, so what the state on exit's file has is from before
	 * the player left the game. */
	if (g_match && diatom_match_over() == MATCH_DIFFERS) diatom_proto_send("EXIT\treason=differs");
	else if (g_link_lost) diatom_proto_send("EXIT\treason=linklost");
	else diatom_proto_send("EXIT\treason=user%s", diatom_env_core_quit() && !saved && !state_lost ? "\tstate=none" : "");
	return 0;
}

/* The phase belongs out here, not inside, so that an early return added later
 * cannot forget to clear it and leave the crash handler reporting on a game
 * that is no longer in flight. There are six such returns already. */
static int run_session(const diatom_session *sn)
{
	const char *saves = g_policy.save_dir;
	int rc;

	/* Without one the game's own would be written over */
	if (sn->clip && !sn->saves) {
		diatom_loading_end();
		diatom_proto_send("ERROR\tcode=clip_refused\twhy=saves");
		return 5;
	}
	g_phase = PHASE_LOADING;
	/* A clip's game has a folder for its saves that is not the game's. A core
	 * that heard of the game's may write there still, so it is closed first,
	 * while the folder is the game's: what it has left to write is the
	 * game's. The clip has it opened anew */
	if (sn->clip) {
		diatom_core_close_heard(sn->core);
		g_policy.save_dir = sn->saves;
	}
	g_clip_game = sn->clip != NULL;
	diatom_vk_allow(!sn->no_vulkan);
	/* Off for every game until the launcher asks (guest.h) */
	guest_set(false, "", 0, 0);
	diatom_input_set_same(false);
	diatom_input_set_usb2(false);
	const char *old_system = g_policy.system_dir, *old_save = g_policy.save_dir;
	g_radio = sn->radio != NULL;
	g_match = sn->match != NULL;
	g_pair = g_radio || g_match;
	g_link_lost = g_match_on = g_match_held = false;
	g_temporary = sn->temporary;
	/* The two games of a match are the same from the first frame on, so the
	 * core starts as on a handheld that has played nothing; and what the
	 * match did to it is gone before the player's own game runs on it */
	if (g_match) diatom_core_close(sn->core);
	/* With the player's own save, the console is the one they play alone, so
	 * the core asks for the same folders as there */
	if (g_temporary && !sn->battery) g_policy.system_dir = g_policy.save_dir = sn->saves;
	diatom_env_save_dir_now();
	rc = run_session_inner(sn);
	g_multiplayer_event = NULL;
	if (g_match) {
		diatom_core_close(sn->core);
		if (g_core && !g_core->handle) g_core = NULL;
		diatom_match_close();
	}
	g_policy.system_dir = old_system;
	g_policy.save_dir = old_save;
	if (g_temporary) diatom_env_save_dir_now();
	g_temporary = g_radio = g_match = g_pair = g_link_lost = false;
	diatom_now_end();
	rewind_close();
	if (sn->clip) {
		/* And the other way round: closed while the folder is the clip's,
		 * which is nobody's */
		diatom_core_close_heard(sn->core);
		if (g_core && !g_core->handle) g_core = NULL;
		g_policy.save_dir = saves;
		diatom_env_save_dir_now();
		free(g_clip.raw);
		memset(&g_clip, 0, sizeof g_clip);
	}
	/* The game is unloaded and the launcher has its EXIT: what the game
	 * freed goes back to the system (heap.h) */
	diatom_heap_release();
	memline_log(diatom_cores_open());
	g_phase = PHASE_IDLE;
	return rc;
}

int main(int argc, char **argv)
{
	const char *core_path = NULL, *rom_path = NULL, *shot_path = NULL;

	g_host_thread = pthread_self();
	/* Before anything is allocated: large blocks as mappings (heap.h) */
	diatom_heap_policy();
	diatom_thname_keep();
	/* Stretch by default, judged on the panel. A handheld's screen
	 * is its whole interface, and full use of it beat both the letterbox and
	 * the crop. nearest because sharp earned nothing visible at these factors
	 * and is the only thing that has made this loop miss a frame. */
	const char *display = "stretch", *filter = "nearest";
	const char *state_load = NULL, *state_exit = NULL, *firmware = NULL, *tap = NULL;
	/* --saves: the game's battery save's folder, as RUN saves= gives it */
	const char *saves_dir = NULL;
	const char *preview_path = NULL, *cheevos_path = NULL, *card_path = NULL;
	const char *sock = getenv("DIATOM_SOCKET");
	const char *cores_dir = NULL;
	const char *channels = "stereo";
	bool list_options = false, stylus = false, vk_check = false;
	const char *frameskip = "";
	int framerate = 60;
	const char *power = "";
	const char *pace = "";
	unsigned controller = 0;
	bool dpad_stick = false;
	int  stick_toggle = 0;
	bool stick_plain = false;
	bool stick_pad = false;
	bool lstick_dpad = false;
	int screens = 1;
	diatom_filter start_filter;
	int  start_strength = 100;
	long limit = 0;
	int i, start_mode = -1, console = 0;
	bool no_vulkan = false;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--core") && i + 1 < argc) core_path = argv[++i];
		else if (!strcmp(argv[i], "--rom") && i + 1 < argc) rom_path = argv[++i];
		else if (!strcmp(argv[i], "--system") && i + 1 < argc) g_policy.system_dir = argv[++i];
		else if (!strcmp(argv[i], "--save") && i + 1 < argc) g_policy.save_dir = argv[++i];
		else if (!strcmp(argv[i], "--saves") && i + 1 < argc) saves_dir = argv[++i];
		else if (!strcmp(argv[i], "--no-vulkan")) no_vulkan = true;
		else if (!strcmp(argv[i], "--language") && i + 1 < argc)
			g_policy.language = language_from_code(argv[++i]);
		else if (!strcmp(argv[i], "--frames") && i + 1 < argc) limit = strtol(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot_path = argv[++i];
		else if (!strcmp(argv[i], "--border") && i + 1 < argc) g_border_arg = argv[++i];
		else if (!strcmp(argv[i], "--border-rect") && i + 1 < argc) g_border_rect_arg = argv[++i];
		else if (!strcmp(argv[i], "--display") && i + 1 < argc) display = argv[++i];
		else if (!strcmp(argv[i], "--filter") && i + 1 < argc) filter = argv[++i];
		else if (!strcmp(argv[i], "--strength") && i + 1 < argc) {
			char *end;
			long v = strtol(argv[++i], &end, 10);

			if (*end || v < 0 || v > 100) {
				fprintf(stderr, "diatom: --strength wants 0 to 100\n");
				usage();
				return 1;
			}
			start_strength = (int)v;
		}
		else if (!strcmp(argv[i], "--load-state") && i + 1 < argc) state_load = argv[++i];
		else if (!strcmp(argv[i], "--state-on-exit") && i + 1 < argc) state_exit = argv[++i];
		else if (!strcmp(argv[i], "--preview-on-exit") && i + 1 < argc) preview_path = argv[++i];
		else if (!strcmp(argv[i], "--card-frame") && i + 1 < argc) card_path = argv[++i];
		else if (!strcmp(argv[i], "--firmware") && i + 1 < argc) firmware = argv[++i];
		/* Present on the command line as well as the protocol so a set can be
		 * exercised on the desktop with no launcher at all, which is how
		 * anything here gets debugged. */
		else if (!strcmp(argv[i], "--cheevos") && i + 1 < argc) cheevos_path = argv[++i];
		else if (!strcmp(argv[i], "--console") && i + 1 < argc)
			console = (int)strtol(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--tap-audio") && i + 1 < argc) tap = argv[++i];
		/* The channels as SETCHANNELS sets them, for the launcher's standalone
		 * fallback: a player who hears with one ear should not lose half a
		 * game's sound because the resident one was not there. */
		else if (!strcmp(argv[i], "--channels") && i + 1 < argc) channels = argv[++i];
		else if (!strcmp(argv[i], "--socket") && i + 1 < argc) sock = argv[++i];
		else if (!strcmp(argv[i], "--cores") && i + 1 < argc) cores_dir = argv[++i];
		else if (!strcmp(argv[i], "--list-options")) list_options = true;
		else if (!strcmp(argv[i], "--vk-check")) vk_check = true;
		/* RUN's screens=, frameskip= and SETSCREENS, for a DS game run
		 * standalone: the desktop and the container tests have no launcher. */
		else if (!strcmp(argv[i], "--screens") && i + 1 < argc)
			screens = (int)strtol(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--frameskip") && i + 1 < argc) frameskip = argv[++i];
		else if (!strcmp(argv[i], "--framerate") && i + 1 < argc) framerate = (int)strtol(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--power") && i + 1 < argc) power = argv[++i];
		else if (!strcmp(argv[i], "--pace") && i + 1 < argc) pace = argv[++i];
		else if (!strcmp(argv[i], "--sgb") && i + 1 < argc) diatom_sgb_set(diatom_sgb_parse(argv[++i]));
		else if (!strcmp(argv[i], "--kinds") && i + 1 < argc) diatom_core_shelf_kinds(argv[++i]);
		else if (!strcmp(argv[i], "--controller") && i + 1 < argc)
			controller = (unsigned)strtoul(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--stick") && i + 1 < argc) {
			const char *v = argv[++i];

			dpad_stick = !strcmp(v, "dpad") || !strcmp(v, "dpad-pad");
			stick_plain = !strcmp(v, "plain") || !strcmp(v, "plain-pad");
			stick_pad = !strcmp(v, "dpad-pad") || !strcmp(v, "plain-pad");
			stick_toggle = !strcmp(v, "toggle") ? 1 : !strcmp(v, "toggle-stick") ? 2 : 0;
		}
		else if (!strcmp(argv[i], "--lstick") && i + 1 < argc)
			lstick_dpad = !strcmp(argv[++i], "dpad");
		else if (!strcmp(argv[i], "--layout") && i + 1 < argc) {
			int l = scr_layout_index(argv[++i]);
			if (l < 0) { usage(); return 1; }
			g_layout = (scr_layout)l;
		}
		else if (!strcmp(argv[i], "--swap")) g_swap = true;
		else if (!strcmp(argv[i], "--stylus")) stylus = true;
		else if (!strcmp(argv[i], "--core-option") && i + 1 < argc) {
			/* Recorded now, applied when the core declares its options - the
			 * command line is parsed long before retro_set_environment runs. */
			char *kv = argv[++i], *eq = strchr(kv, '=');
			if (!eq) { fprintf(stderr, "diatom: --core-option wants key=value\n"); return 1; }
			*eq = '\0';
			diatom_options_set(kv, eq + 1);
			*eq = '=';
		}
		else { usage(); return 1; }
	}
	/* A core is required standalone, but under the protocol it arrives with
	 * each RUN, so its absence is not an error at startup. */
	if (!core_path && !sock && !vk_check) { usage(); return 1; }

	for (i = 0; i < diatom_mode_count; i++)
		if (!strcmp(display, diatom_modes[i].name)) start_mode = i;
	if (start_mode < 0) {
		fprintf(stderr, "diatom: unknown display mode '%s'\n", display);
		usage();
		return 1;
	}
	if ((i = diatom_filter_index(filter)) >= 0) start_filter = diatom_filters[i].filter;
	else {
		fprintf(stderr, "diatom: unknown filter '%s'\n", filter);
		usage();
		return 1;
	}
	for (i = 0; i < DIATOM_CHANNELS_COUNT; i++)
		if (!strcmp(channels, diatom_channels_names[i])) break;
	if (i == DIATOM_CHANNELS_COUNT) {
		fprintf(stderr, "diatom: unknown channels '%s'\n", channels);
		usage();
		return 1;
	}
	diatom_audio_channels((diatom_channels)i);

	/* Reflect the process default in the live state, AFTER both are parsed.
	 *
	 * g_mode is a static and defaults to 0, which is diatom_modes[0] -
	 * `integer`. The real default is `stretch`, and it was only ever applied
	 * once a session started. Harmless while nothing could ask; the state
	 * plane lets a launcher query DISPLAY on an idle Diatom, and it answered
	 * `mode=integer` for a frontend that would have used `stretch`. Caught on
	 * hardware 2026-08-26 by asking with no game loaded. */
	g_mode   = start_mode;
	g_filter = start_filter;
	set_strength(start_strength);

	if (!g_policy.system_dir) g_policy.system_dir = ".";
	if (!g_policy.save_dir)   g_policy.save_dir   = ".";
	g_policy.pixfmt = DIATOM_PIX_RGB565;   /* libretro's default is 0RGB1555,
	                                          which Diatom refuses; every core
	                                          measured picked RGB565 anyway */

	/* Line-buffered, so a crash cannot swallow the log that explains it.
	 * Redirected to a file stdout is block-buffered, and the crash runs on
	 * 2026-08-25 lost everything since the last 4 KB boundary - including the
	 * warmup line, which made a session look like it had never got that far.
	 * Costs one write per line, and Diatom prints tens of lines per session,
	 * not per frame. */
	setvbuf(stdout, NULL, _IOLBF, 0);

	/* The resident's SIGTERM handler BEFORE the port's init, not after it.
	 * SDL_Init installs its own for SIGTERM and SIGINT, which only sets an
	 * SDL quit flag, and it does so only where the handler is still the
	 * default (SDL_quit.c). Installed after, there was a window from
	 * SDL_Init to the idle loop where SIGTERM was caught and swallowed: a
	 * Diatom stopped as it started (a restart soon after a start, a check
	 * that could not reach it yet) listened and sat idle for good, and
	 * whoever waited for it to go waited forever (check-diatom's
	 * gamezone-check, 2026-11-30). Installed first, SDL leaves it alone,
	 * and a SIGTERM that comes before the loop ends the loop at its first
	 * test. */
	if (sock) terminate_init();

	if (!diatom_port_init(&g_caps)) {
		fprintf(stderr, "diatom: port init failed\n");
		return 2;
	}
	/* The check alone, before the clocks or the power are touched: the
	 * port takes no display until a frame is shown, so it runs beside the
	 * resident Diatom and the launcher */
	if (vk_check) {
		bool ok = diatom_vk_ready(&g_caps);

		printf("diatom: the Vulkan check %s\n", ok ? "passed"
		       : g_caps.vulkan ? "failed (the log says at which step)" : "not run: no Vulkan cores here");
		diatom_port_shutdown();
		return ok ? 0 : 1;
	}
	diatom_port_fast_clock(false, false);
	diatom_port_power(DIATOM_POWER_FULL);

	/* Once for the life of the process, not per session: the first thing a
	 * session does is dlopen and start a core, and a core that dies there is
	 * exactly the case worth reporting. */
	install_crash_handlers();

	if (tap) {
		char a[512], b[512];
		snprintf(a, sizeof a, "%s.in.raw",  tap);
		snprintf(b, sizeof b, "%s.out.raw", tap);
		diatom_audio_tap(a, b);
	}

	/* Two modes, and standalone is the primary one - designing for a program
	 * that stands alone is a stricter test than designing for one embedder.
	 *
	 * The socket mode is what makes launches fast: the process outlives the
	 * game, so SDL init and every core dlopen are paid once at boot rather
	 * than per launch. Measured: ~35 ms warm against 625-750 ms cold. */
	if (sock) {
		/* The code of a crash before this one that nobody asked about: it is
		 * not the next one's */
		unlink(g_crash_code);
		if (!diatom_proto_listen(sock)) return 5;
		/* AFTER listening, not before. Mapping first delayed the socket by
		 * the best part of 400ms, and the launcher probes early: it found no
		 * socket, fell back to running the game standalone, and every launch
		 * paid a dlopen the premap existed to avoid.
		 *
		 * And on a thread, not in line. A connection arriving during the
		 * mapping waited in the backlog, which was thought to cost the
		 * launcher nothing - but its connect waits for READY, and READY only
		 * went out once every core was mapped. Measured on the GKD Pixel 2
		 * 2026-10-02: the launcher's first frame waited about 280 ms on it,
		 * hidden until then behind a 350 ms input grace of its own.
		 *
		 * And the thread waits for the launcher's PREMAP: see premap_cores.
		 * With no thread, each PREMAP maps its cores in line, as it comes. */
		g_cores_dir = cores_dir;
		if (cores_dir) {
			pthread_t premap;
			int err = pthread_create(&premap, NULL, premap_cores, NULL);

			if (err == 0) {
				pthread_detach(premap);
				g_premap_thread = true;
			} else {
				fprintf(stderr, "diatom: no premap thread (%s): PREMAP maps in line\n", strerror(err));
			}
		}

		while (!g_quit_requested && !g_terminate) {
			diatom_msg m;
			diatom_session sn;

			/* Idle: block. Nothing is on screen, so there is nothing to
			 * pace and no reason to spin. */
			switch (diatom_proto_poll(&m, -1, false)) {
			case DIATOM_MSG_RUN:     break;
			case DIATOM_MSG_OPTIONS: diatom_options_emit(); continue;
			case DIATOM_MSG_SETOPT:  diatom_options_set(m.key, m.value); continue;
			case DIATOM_MSG_SETLINK: link_turn(false); continue;
			/* QUIT was falling through to `continue` here, so an IDLE Diatom
			 * ignored it and only a running one could be shut down - the exact
			 * opposite of what a launcher needs, since between games is when it
			 * would ask. Found 2026-08-25 while testing the crash paths: every
			 * run ended on the watchdog's SIGKILL rather than on QUIT. */
			case DIATOM_MSG_QUIT:    g_quit_requested = true; continue;
			/* The lid's sleep between games: nothing to write, but the
			 * launcher waits for the answer before it suspends. */
			case DIATOM_MSG_FLUSH:
				diatom_proto_send(diatom_save_flush_force() ? "FLUSHED" : "ERROR\tcode=flush_failed");
				continue;
			default:                 state_plane_msg(&m); continue;
			}
			if (!m.core[0]) {
				diatom_proto_send("ERROR\tcode=core_missing\tmsg=no core given");
				continue;
			}
			/* The load starts with RUN read: its picture comes if it is
			 * still going loadhold= from now (loading.h) */
			diatom_loading_begin(m.loading, m.load_hold > 0 ? (unsigned)m.load_hold : 0,
			                     m.load_in > 0 ? (unsigned)m.load_in : 0,
			                     g_caps.surface_w, g_caps.surface_h, LOADPIC_LOAD);
			g_link_wait_page_us = m.load_hold > 0 ? (uint64_t)m.load_hold * 1000 : 0;

			apply_zone(m.tz);
			memset(&sn, 0, sizeof sn);
			sn.core     = m.core;
			sn.rom      = m.rom[0] ? m.rom : NULL;
			sn.firmware = m.firmware[0] ? m.firmware : NULL;
			/* The launcher owns where things persist and says so
			 * per game. resume is load-if-exists - a missing state is a
			 * fresh start, not an error, which is what makes it safe to
			 * pass unconditionally. */
			sn.state_load = m.resume[0]     ? m.resume     : NULL;
			sn.state_exit = m.exit_state[0] ? m.exit_state : NULL;
			sn.preview    = m.preview[0]    ? m.preview    : NULL;
			sn.card       = m.card[0]       ? m.card       : NULL;
			sn.saves      = m.saves[0]      ? m.saves      : NULL;
			sn.cheevos    = m.cheevos[0]    ? m.cheevos    : NULL;
			sn.cheats     = m.cheats[0]     ? m.cheats     : NULL;
			sn.console    = m.console;
			sn.screens    = m.screens;
			sn.late_skip  = !strcmp(m.frameskip, "late") || !strcmp(m.frameskip, "steady");
			sn.late_steady = !strcmp(m.frameskip, "steady");
			sn.framerate  = m.framerate;
			sn.power      = !strcmp(m.power, "light")  ? DIATOM_POWER_LIGHT
			              : !strcmp(m.power, "medium") ? DIATOM_POWER_MEDIUM
			              : DIATOM_POWER_FULL;
			sn.controller = m.controller;
			/* The player's Rumble level times the system's share of
			 * the core's rumble, this game on (0: Off) */
			diatom_env_rumble_scale(m.rumble);
			sn.dpad_stick = !strcmp(m.stick, "dpad") || !strcmp(m.stick, "dpad-pad");
			sn.stick_toggle = !strcmp(m.stick, "toggle") ? 1
			                : !strcmp(m.stick, "toggle-stick") ? 2 : 0;
			sn.stick_plain = !strcmp(m.stick, "plain") || !strcmp(m.stick, "plain-pad");
			sn.stick_pad = !strcmp(m.stick, "dpad-pad") || !strcmp(m.stick, "plain-pad");
			sn.lstick_dpad = !strcmp(m.lstick, "dpad");
			sn.usb2 = m.usbpad == 2;
			sn.pace_smooth = !strcmp(m.pace, "smooth");
			/* The Super Game Boy, if the game's header says it can be one */
			diatom_sgb_set(diatom_sgb_parse(m.sgb));
			/* The shelf's kinds of file, for a zip that does not say */
			diatom_core_shelf_kinds(m.kinds);
			/* Black around a new game until the launcher says otherwise */
			border_off();
			sn.hotkeys = m.hotkeys;
			sn.ffspeed = m.ffspeed;
			/* A clip is a tape whatever the player's Rewind is */
			sn.rewind = m.clip[0] && m.rewind < 60 ? 60 : m.rewind;
			sn.slow = m.slow;
			sn.vhs = m.vhs;
			sn.rewsave = m.rewsave;
			sn.lasttime = m.lasttime;
			sn.alone = m.alone;
			sn.ffmute = m.ffmute;
			sn.shots   = m.shots;
			sn.tapewords = m.tapewords;
			sn.clipof  = m.clipof;
			sn.clip    = m.clip[0] ? m.clip : NULL;
			sn.clipenc = m.clipenc;
			sn.clipfoot = m.clipfoot;
			sn.clipnav = m.clipnav;
			sn.clipvhs = m.clipvhs;
			sn.rec     = m.rec;
			sn.rec_gpu = m.recgpu != 0;
			sn.rec_whole = m.recwhole;
			sn.rec_whole_ms = m.recms;
			sn.menukeys = m.menukeys;
			sn.menu_quick = m.menuquick != 0;
			sn.menu = m.menu;
			sn.menumark = m.menumark;
			/* The panel's glass for the launcher's units over the game
			 * (the level bar, On-Screen Stats, the notices), with every
			 * game, so a Diatom that has restarted has it again */
			diatom_port_panel(m.panel_h_um);
			sn.paused = m.paused != 0;
			if (m.match[0]) {
				/* What the two must have alike is not this player's to
				 * choose (run_session_inner has the rest) */
				if (m.temporary != 1 || m.radio[0] || m.battery[0] || m.seat < 0 || !sn.rom || m.screens == 2 ||
				    sn.usb2 || !diatom_match_system(m.system)) {
					load_refused();
					diatom_proto_send("ERROR\tcode=match");
					diatom_options_clear_pending();
					continue;
				}
				sn.match = m.match;
				sn.system = m.system;
				sn.seat = (unsigned)m.seat;
				sn.controller = 0;
				sn.late_skip = sn.late_steady = sn.pace_smooth = false;
				sn.framerate = 60;
				diatom_sgb_set(diatom_sgb_parse(""));
			} else if (m.radio[0] || m.battery[0] || m.seat != -1) {
				if (m.temporary != 1 || !m.radio[0] || m.seat < 0 || m.screens != 2 || sn.usb2) {
					load_refused();
					diatom_proto_send("ERROR\tcode=radio");
					diatom_options_clear_pending();
					continue;
				}
				sn.radio = m.radio;
				sn.seat = (unsigned)m.seat;
				sn.battery = m.battery[0] ? m.battery : NULL;
			}
			if (m.temporary) {
				struct stat st;
				if (m.temporary < 0 || !sn.saves || sn.saves[0] != '/' || lstat(sn.saves, &st) ||
				    !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077) ||
				    (sn.preview && !file_in(sn.saves, sn.preview)) ||
				    sn.state_load || sn.state_exit || sn.card || sn.cheats || sn.cheevos || sn.clip) {
					load_refused();
					diatom_proto_send("ERROR\tcode=temporary");
					diatom_options_clear_pending();
					continue;
				}
				sn.temporary = true;
				sn.rewind = sn.rewsave = sn.lasttime = sn.alone = 0;
				sn.slow = 0;
				sn.shots = sn.rec = sn.clipof = "";
				sn.rec_whole = false;
				diatom_options_clear_pending();
			}
			sn.no_vulkan = m.novulkan != 0 || sn.match;
			sn.first_disc = m.firstdisc != 0;
			/* The display mode, the shader and its strength, with RUN so
			 * that the game's first frame has them however late the next
			 * line comes. A RUN without them, an older launcher's, starts
			 * as this Diatom does, and so does one with a word it does
			 * not know: the SETDISPLAY behind RUN has the ERROR. */
			sn.mode   = start_mode;
			sn.filter = start_filter;
			sn.strength = start_strength;
			{
				const char *bad = display_read(&m, &sn.mode, &sn.filter, &sn.strength);

				if (bad) printf("diatom: RUN's display is left out, no \"%s\" here\n", bad);
			}
			if (m.path[0]) {
				sn.border_path = m.path;
				if (m.brect[0]) sn.border_rect = m.brect;
			}
			run_session(&sn);   /* its own ERROR/EXIT is the report */
			load_refused();     /* a return this did not see: nothing, normally */

			/* The options the launcher sent were for THAT game. Cores are
			 * resident and several systems share one, so a value left
			 * standing reaches the next game through the same core. */
			diatom_options_clear_pending();
		}
		diatom_proto_close();
	} else {
		/* Named, not positional. A positional list mis-assigns silently the
		 * moment a field is added in the middle, and this one has grown
		 * three times. */
		diatom_session sn = {
			.core = core_path, .rom = rom_path, .shot = shot_path,
			.state_load = state_load, .state_exit = state_exit,
			.preview = preview_path, .card = card_path, .firmware = firmware,
			.cheevos = cheevos_path, .console = console,
			.limit = limit, .mode = start_mode, .filter = start_filter,
			.strength = start_strength,
			.list_only = list_options, .screens = screens,
			.late_skip = !strcmp(frameskip, "late") || !strcmp(frameskip, "steady"),
			.late_steady = !strcmp(frameskip, "steady"), .framerate = framerate, .stylus = stylus,
			.power = !strcmp(power, "light")  ? DIATOM_POWER_LIGHT
			       : !strcmp(power, "medium") ? DIATOM_POWER_MEDIUM
			       : DIATOM_POWER_FULL,
			.controller = controller,
			.dpad_stick = dpad_stick,
			.stick_toggle = stick_toggle,
			.stick_plain = stick_plain,
			.stick_pad = stick_pad,
			.lstick_dpad = lstick_dpad,
			.pace_smooth = !strcmp(pace, "smooth"),
			.saves = saves_dir, .no_vulkan = no_vulkan,
		};
		int rc = run_session(&sn);
		if (rc) return rc;
	}
	diatom_audio_tap_close();
	diatom_port_shutdown();
	free(g_frame_buf);
	return 0;
}
