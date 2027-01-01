/* SPDX-License-Identifier: GPL-3.0-only */
/* portkeys: the handheld's volume keys while a port runs, and the bar that
 * says what they did.
 *
 * ZyperOS and Diatom read the volume keys themselves, and launch.sh stops both
 * for a port (or a standalone emulator), so for as long as Stardew Valley or
 * OpenBOR ran, VOL+ and VOL- did nothing. launch.sh starts this beside the
 * port and stops it after.
 *
 *   VOL+ / VOL-          the volume, a position at a time
 *   MENU held + VOL      the backlight instead, a rung at a time
 *   MENU on its own      with --menu (OpenBOR, a port), the in-game menu (menu_show)
 *
 * Over an app from the Apps shelf too (--app, from launch.sh's run_app):
 * the same keys and the same menu, and the app is told of a pause before it
 * is stopped (app_pause). Auto Off counts over an app as over your PICO-8,
 * an app being told to leave and given its moment to save, unless the app
 * asks to be kept awake (awake_look). And the motor is run for an app that
 * has the rumble permission (--rumble PIPE after --app, rumble_tick): its
 * box gives it the pad to read and never to write, so it writes what it
 * wishes into a pipe and this process, outside the box, runs the motor, at
 * the player's level and by rules of its own (tools/pkrumble.h).
 *
 * And over any port, "Getting hot" when the chip passes the kernel's trip, as
 * over a game (heat_check), "Battery almost empty" before the battery runs
 * out, as a port keeps no save state (batt_save_note), and POWER and a
 * battery run flat (end_port); over your PICO-8 the low-battery disc and
 * On-Screen Stats too (over_tick), and while the screen is recorded its pill
 * (pill_alone), all of it in one frame on the cursor
 * window (scene_put), and the player's hotkeys, SELECT and a button
 * (hot_do), and Auto Off (idle_tick). And a share of the screen that nobody
 * touches for an hour ends (screenshare_alone_tick).
 *
 * WHAT A KEY MEANS is tools/pkkeys.c's, which tools/pkkeys-check.c holds:
 * the events of every device are handled in the order of their times, so
 * MENU on the joypad and VOL+ on gpio-keys a few microseconds after it are a
 * brightness step whichever device is read first; the kernel's autorepeat is
 * not a step, and a held key repeats on the launcher's clock instead (300 ms,
 * then every 90, src/keyrepeat.h), woken by poll's timeout; and every step is
 * a line on stderr, which launch.sh sends to the log:
 * "portkeys: volume 5 -> 6 (VOL+)", "portkeys: brightness 7 -> 6 (MENU+VOL-)".
 *
 * THE LAUNCHER'S LEVELS, NOT STEPS OF ITS OWN. The twenty-one volume positions
 * and twelve backlight rungs are src/device/pixel2_levels.h's, turned into
 * register values by the same arithmetic, read from the launcher's settings
 * database when this starts and written back on every step. So the bar shows
 * where you are on the scale the shelf shows, and the shelf comes back at the
 * level you left Stardew at, instead of putting its own back. The gain is
 * written on the RK817's "Master Playback Volume" in the window of the output
 * in use (the jack is watched, as the launcher does) and on "USB Playback
 * Volume" for a USB-C DAC, by ioctl: no alsa-lib, no amixer on the system.
 * (alsa-lib only plays a screenshot's shutter, on the mix beside the port:
 * tools/pkshutter.h.)
 *
 * AND THE BOOST PAST THE TOP, AS THE LAUNCHER'S (src/boost.h, DESIGN.md 11.6).
 * At the top, VOL+ held a second more or pressed three more times opens cells
 * past it: the volume's are software gain, which this writes to the file the
 * port's ALSA plugin reads every period (src/eqdsp.h's eq_share, the launcher
 * being gone), and the backlight's a lift of the mid-tones in the display's
 * gamma table, loaded on the display borrowed for the bar. The cells are
 * kept beside the levels in the same database, written as this starts, and
 * drawn in the bar every frame while they charge, open, fill or fold;
 * tools/pkkeys.c holds the rules, and a plug in or out closes the volume's.
 *
 * THE BAR, ON THE PANEL'S CURSOR LAYER. The port owns the display: it is the
 * DRM master, and setting any plane is a master's ioctl, so no other process
 * can show anything while it runs - there is no compositor to ask. What this
 * does is borrow the port's own file: pidfd_getfd copies the port's open
 * display node into this process (root may), and a copy of a master's file
 * IS master. With it the bar goes up on the VOP's cursor window, above the
 * game, with the legacy cursor ioctl - which the kernel applies as an
 * asynchronous update, outside the commits the port's page flips go through,
 * so the game is neither waited on nor made to wait. Turning the window on
 * as a show starts and off as it ends are ordinary commits, and a flip the
 * port makes in the same refresh as either can be refused, a single repeated
 * frame each. The window is otherwise idle during a port: plastron's SDL
 * hides its pointer when the picture is turned. The VOP cannot turn a plane,
 * so the bar is drawn turned, the way the launcher turns its own picture onto
 * the 480x640 panel. It is drawn in the theme the launcher would be in: the
 * Appearance setting in the launcher's database, with Auto resolved at every
 * press by the launcher's own rule (src/theme.c) in the handheld's zone, so
 * the bar turns at the Night Hours' edges over a port as the shelf would (pkset.c,
 * which tools/portkeys-check.c holds). Only when the database cannot be read
 * is it what the launcher left in /tmp/zyperos-theme (src/themefile.h), which
 * nothing writes again while the port runs; so a hand edit of that file
 * changes the bar over a port only then.
 *
 * A borrowed master is held only while the bar shows. The copy keeps the
 * port's file open, and the master with it, for as long as it is held: a
 * port that closed the display and opened it again, or a second program
 * started by the port's script, or the launcher back from the port, could
 * not become master and would draw nothing. So the copy is let go of after
 * the bar's last frame, and at once if the port's process ends (its pidfd is
 * polled with the keys), and before every frame it is checked to still be
 * the file the port has open (kcmp, which compares the two open files
 * themselves) and still the master, in case the port closed the display or
 * gave the master up while the bar was up. The next press borrows it again.
 * launch.sh waits for this process to end before it starts the launcher.
 *
 * And never a file the program has only just opened. SDL's KMSDRM opens the
 * display as a program starts, takes the master, checks it and closes it
 * again, twice, in a few milliseconds, before it opens the display it keeps;
 * a copy taken then keeps that file and its master after SDL closed it, and
 * SDL's next open is refused the master: "kmsdrm not available", and the
 * program ends (your PICO-8, one start in two on 1.1.0-rc.9, while this
 * looked for its display once a second for On-Screen Stats). So a display
 * file is copied only once settled (tools/pkkeys.h's pk_looks): open under
 * the same number at a look PK_SETTLE_MS before, or the file of a process
 * whose master was held before. A look reads /proc's links and copies
 * nothing. A press in the meantime shows its bar once the file has settled;
 * MENU and a screenshot wait for it, PK_SETTLE_MS at most.
 *
 * No exclusive grab: the port and gptokeyb still see every key.
 *
 * ON EACH HANDHELD. What a key is comes from the handheld's profile (its
 * table, src/device/<id>_input.h: MENU, the volume keys, the Brick's own
 * brightness keys F1 and F2), with its thermal zones and its battery's
 * empty voltage; how its codec, its backlight and its battery are driven is
 * tools/pkdev_<backend>.c's (tools/pkdev.h). The cursor window is the DRM
 * display's, the Pixel 2's (and QEMU's). The Brick's display (and the Brick
 * Pro's and the Smart Pro's) is a framebuffer, fb0, on a display engine with
 * no master to borrow; the bar, the notices, the disc and the line go there
 * on a layer of the engine's own above fb0's (pkdev_layer, tools/pklayer.h,
 * "the overlay on a layer of its own" below), the same pictures in one frame,
 * and the screenshot reads the page fb0's pan shows. The in-game menu is the
 * Brick's too: there every program that draws has a PowerVR display
 * context of its own on fb0's pages, the menu's launcher as well, so the menu
 * needs nothing let go of, only the port's frame kept and put back
 * (menu_show_fb, tools/pkfb.h). */
#include <dirent.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
/* The DMA buffer's sync, for a frame read off the DRM display (frame_open):
 * the kernel's own header from 4.11 on, written out for an older one (the
 * Brick's 4.9 has no DRM display to read, and builds this all the same) */
#if __has_include(<linux/dma-buf.h>)
#include <linux/dma-buf.h>
#else
#include <linux/types.h>
struct dma_buf_sync { __u64 flags; };
#define DMA_BUF_SYNC_READ      (1 << 0)
#define DMA_BUF_SYNC_RW        (3 << 0)
#define DMA_BUF_SYNC_START     (0 << 2)
#define DMA_BUF_SYNC_END       (1 << 2)
#define DMA_BUF_IOCTL_SYNC     _IOW('b', 0, struct dma_buf_sync)
#endif
#include <linux/input.h>
#include <linux/kcmp.h>
#include <math.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <sqlite3.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "battempty.h"
#include "btvol.h"
#include "eq.h"
#include "heat.h"
#include "throttle.h"
#include "hud.h"
#include "hudmenu.h"
#include "idle.h"
#include "zyrun.h"
#include "look.h"
#include "theme.h"
#include "osdbar.h"
#include "toastplace.h"
#include "panelgamma.h"
#include "p8draw.h"
#include "p8fx.h"
#include "hotkeys.h"
#include "menukeys.h"
#include "canvasfit.h"
#include "device/profile.h"
#include "device/evown.h"
#include "pkdev.h"
#include "pkdrew.h"
#include "speakerhold.h"
#include "pkdrm.h"
#include "pkfb.h"
#include "pklayer.h"
#include "thermal.h"
#include "pkhot.h"
#include "pkkbd.h"
#include "pkkeys.h"
#include "pkover.h"
#include "pkrumble.h"
#include "pksend.h"
#include "pkline.h"
#include "pkset.h"
#include "pkfeel.h"
#include "fileio.h"
#include "speakerquiet.h"   /* the speaker silent while a TV plays */
#include "shareidle.h"      /* a share that nobody touches ends */
#include "uisound.h"   /* the volume's pop: UI Sounds' move (level_pop) */
#include "pkshot.h"
#include "pkshutter.h"
#include "pkssh.h"
#include "pkvpad.h"
#include "pkcopy.h"
#include "pkusb.h"
#include "device/outread.c"   /* the pads and keyboards plugged in */
#include "powerhold.h"
#include "fnswitch.h"   /* the FN switch's job: Mute cuts a port's sound */
#include "portmenu.h"
#include "portpad.h"
#include "capsay.h"
#include "portstates.h"
#include "portclosed.h"
#include "portwhy.h"
#include "ctl.h"
#include "recpill.h"
#include "recproto.h"
#include "recplane.h"
#define SHARESIGN_TV_HERE sharesign_tv_beside()
#include "sharesign.h"
#include "shareevents.h"
#include "sharetie.h"
#include "sysrec.h"
#include "zychord.h"
#include "sidelights.h"
#include "status.h"
#include "themefile.h"

/* TERM, from launch.sh as the port ends: Developer SSH is stopped first
 * (pkssh_stop), its sessions with it, then this ends, as it ended on TERM
 * before. A flag, which the main loop looks at; an in-game menu that is up
 * is waited for to its end first (menu_waiting, menu_show_fb, menu_show_as). */
static volatile sig_atomic_t g_term;
static void on_term(int sig) { (void)sig; g_term = 1; }

#ifndef SYS_pidfd_open
#define SYS_pidfd_open 434
#endif
#ifndef SYS_pidfd_getfd
#define SYS_pidfd_getfd 438
#endif
#ifndef SYS_kcmp
#define SYS_kcmp 272                 /* asm-generic's, which is aarch64's */
#endif
#ifndef DRM_IOCTL_MODE_GETFB2        /* Linux 5.7 */
#define DRM_IOCTL_MODE_GETFB2 DRM_IOWR(0xCE, struct drm_mode_fb_cmd2)
#endif

/* tools/pkkeys.h writes the kernel's numbers out, to build on the host */
_Static_assert(PK_KEY_VOLUMEUP == KEY_VOLUMEUP && PK_KEY_VOLUMEDOWN == KEY_VOLUMEDOWN &&
               PK_BTN_MENU == BTN_TRIGGER_HAPPY1, "pkkeys.h's key codes are <linux/input.h>'s");

/* An event's time, by the names the kernel's headers have used since 4.16 */
#ifndef input_event_sec
#define input_event_sec  time.tv_sec
#define input_event_usec time.tv_usec
#endif

#define BITS_PER_LONG   (sizeof(long) * 8)
#define NLONGS(n)       (((n) + BITS_PER_LONG - 1) / BITS_PER_LONG)
#define HAS(bits, b)    ((bits[(b) / BITS_PER_LONG] >> ((b) % BITS_PER_LONG)) & 1)

/* The handheld this is built for (src/device/<id>_profile.c, mk/cross.mk's
 * ZYPEROS_PROFILE): its table of codes, its thermal zones, its battery's
 * empty voltage. How its hardware is driven is tools/pkdev_<backend>.c's. */
extern const device_profile ZYPEROS_PROFILE;
#define DEV ZYPEROS_PROFILE

/* tools/pkdev.h's: the FN switch cuts the sound (its job Mute), read from
 * the database as the port starts */
bool pkdev_switch_mutes;
/* Its MENU, by its table (main): BTN_TRIGGER_HAPPY1 on the Pixel 2,
 * BTN_MODE on the Brick; and its battery's empty voltage, in mV (its
 * profile's batt_empty_mv). tools/portkeys-flow-check.c has its own. */
static int menu_code = PK_BTN_MENU, batt_empty_mv;

#define CARD       "/dev/dri/card0"   /* legacy handhelds' primary */

static bool separate_kms(void)
{
	return plat_profile()->screen.separate_kms;
}

/* The launcher's units on the panel (src/canvasfit.h): the canvas the
 * panel's shape and its lit height make, as the launcher has it there, and
 * the panel's pixels to a unit of it - 0.625 on the 640x480 panels, 0.682
 * on the R36S Plus's 720x720 - from the mode the port's display is in
 * (find_crtc, panel_fit), the panel as it is seen, landscape. All 0 until a
 * display has been found: the bar's size, the notices' pixels and the
 * line's are made at the scale then. */
static float          pk_s;
static canvasfit_size pk_canvas;
static int            pk_lw, pk_lh;
/* The panel's lit height in mm, from the profile of the handheld the boot
 * names (src/profile.c's plat_profile_boot, as the launcher wears it: the
 * R36S's image on an R36S Plus, the Brick's on a Brick Pro), or this
 * image's own; read once, in main */
static float          pk_lit_h_mm;

static int mixer = -1, jack = -1;
static pk_levels L = { -1, -1 };     /* positions; -1 not known yet */
/* The boost past the top of each (pkkeys.h): its cells, kept beside the
 * levels, the volume's as the gain in the file the port's plugin reads, the
 * backlight's as the lift in the display's table (port_gamma) */
static pk_boost BO;
static sqlite3 *db;
/* MENU > Appearance as the launcher saved it, "" for never; read once, since
 * nothing can change it while a port runs. appearance_read is whether the
 * database answered at all: if not, the bar goes by THEME_FILE. */
static char appearance_word[16];
static bool appearance_read;

/* The look and Auto's hours from the device's database, as the launcher reads
 * them (src/sysmenu_screen.c, look_load): look.* words and the Night Hours' minutes. The bar's colors
 * for both themes are then the look's (osdbar_colors), or the tokens' for the
 * look as it ships. */
static void look_load_db(sqlite3 *d)
{
	char ac[16] = "", li[16] = "", dk[16] = "", co[16] = "", zy[8] = "", m[16];
	int lm = THEME_NIGHT_UNTIL, dm = THEME_NIGHT_FROM, t;
	look l;

	pkset_text(d, "look.accent", ac, sizeof ac);
	pkset_text(d, "look.light", li, sizeof li);
	pkset_text(d, "look.dark", dk, sizeof dk);
	pkset_text(d, "look.corners", co, sizeof co);
	pkset_text(d, "look.zyper", zy, sizeof zy);
	l = look_parse(ac, li, dk, co, zy);
	look_set(&l);
	for (t = 0; t < DS_THEMES; t++)
		osdbar_colors(t, look_is_default(&l) ? NULL : theme_at(t));
	osdbar_square(look_square());
	/* Auto's hours are the Night Hours (src/theme.h): light from
	 * night.until, dark from night.from, as the launcher's night_theme_hours
	 * hands them in. The launcher migrated 1.0.5's auto.light and auto.dark
	 * into them before any port could run. */
	if (pkset_text(d, "night.until", m, sizeof m)) lm = atoi(m);
	if (pkset_text(d, "night.from", m, sizeof m)) dm = atoi(m);
	theme_set_hours(lm, dm);
}

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

/* ---- the levels ------------------------------------------------------------ */

/* 1 a plug in, 0 none, -1 not known: no node with the switch, one that went
 * away (drop_device), or a read that failed */
static int jack_state(void)
{
	unsigned long sw[NLONGS(SW_MAX + 1)] = { 0 };

	if (jack < 0 || ioctl(jack, EVIOCGSW(sizeof sw), sw) < 0) return -1;
	return HAS(sw, SW_HEADPHONE_INSERT) ? 1 : 0;
}

/* Only a confirmed plug counts for the jack indicator. */
static int jack_in(void) { return jack_state() == 1; }

static bool tv_quiet_look(void);
static void tune_jack(void);

/* The Bluetooth headset the port plays on, by its PCM's name (launch.sh's
 * ZYPEROS_PORT_HEADSET), NULL for the codec. Its volume is its own, over
 * AVRCP, as the launcher keeps it (src/aout_route.c's bt_volume_follow): the
 * codec's controls are not in its way, so the level and the mute go to both. */
static bool shared_pcm;
static const char *headset;

static void headset_volume(void)
{
	if (!headset) return;
	int level = L.vol < 0 ? PK_VOL_MAX / 2 : L.vol;
	if (!BO.software && bt_display(BO.control.value, PK_VOL_MAX) != level + pk_boost_cells(&BO, PK_VOLUME))
		bt_report(&BO.control, headset, "/tmp/zyperos_btvol", now_ms(), true);
	pk_bt_adjust(db, &L, &BO, -1);
	if (!btvol_set(headset, BO.control.value, pkdev_muted()))
		fprintf(stderr, "portkeys: cannot set headset volume and mute\n");
}

static void apply_volume_for(int state)
{
	tune_jack();
	if (shared_pcm) eq_port_put(BO.share, L.vol, pkdev_muted(), state == 1);
	if (L.vol < 0) return;
	pkdev_volume(mixer, L.vol, state != 0, tv_quiet_look());
	headset_volume();
}

/* Keep the unknown state separate on a device with a fallback gain.
 * Other ports keep their two-state policy for both volume and boost. */
static int jack_route(void)
{
	int state = jack_state();
	return pkdev_unknown_headphone_gain ? state : state == 1;
}

static void apply_volume(void) { apply_volume_for(jack_route()); }

/* A plug in or out, or a resync that read the jack's switch again: the other
 * output's window, as the launcher does (plat_audio_jack_poll), and an output
 * that did change closes the volume boost, so the new one starts at the top
 * without it (src/levels.c's levels_output_changed). The first reading is
 * main's, as the port starts; a resync that finds the plug as it was is no
 * change. */
static int jack_was = -1;

static void plug_changed(void)
{
	int in = jack_route();

	if (in != jack_was && pk_boost_output_changed(db, &BO))
		fprintf(stderr, "portkeys: the output changed, so the volume boost is closed\n");
	jack_was = in;
	apply_volume_for(in);
}

/* The speaker's tuning held off while the jack has no answer (src/speakerhold.h),
 * unless it never has one on this handheld */
static void tune_jack(void)
{
	static int hold = -1;

	speakerhold_while(&hold, shared_pcm && ZYPEROS_PROFILE.speaker_quiet != SPEAKER_QUIET_ALL && jack_state() < 0);
}

/* The speaker silent while a TV plays the sound (src/speakerquiet.h). The
 * launcher is gone while a port runs, so its word is a file, read again at
 * every write of the level, and it says whether headphones go silent too (a
 * jack this handheld cannot read, whose line jack_in may find high); and whether the TV still watches is looked at
 * once a second, for the speaker to play again when it does not. The launcher
 * ends a share before a port, and its word with it, so none is asked for
 * here; this is what gives the speaker back if a share is found all the same. */
static spkquiet tv_quiet;
static bool tv_quiet_was;

static bool tv_quiet_now(void)
{
	return spkquiet_holds(&tv_quiet, (unsigned)now_ms()) &&
	       spkquiet_cuts(true, tv_quiet.all, jack_state(), access("/proc/asound/card1/usbid", F_OK) == 0, headset != NULL);
}

/* For a write of the level: what it is to be, and what it then was */
static bool tv_quiet_look(void)
{
	bool all = false, on = sharesign_tv_beside() && spkquiet_kept(&all);

	spkquiet_ask(&tv_quiet, on, all);
	return tv_quiet_was = tv_quiet_now();
}

/* The loop's next look at the TV, -1 for none, and the look itself */
/* portkeys' last act: the level without the quiet. While a port plays only
 * this program gives a quiet speaker back, so it does not leave one cut
 * behind when it ends in a way it knows of. (One it does not know of, a kill
 * it cannot catch, leaves the speaker as it was until the port ends and the
 * launcher writes the level: src/speakerquiet.h.) */
static void level_back(void)
{
	if (L.vol < 0 || !tv_quiet_was) return;
	pkdev_volume(mixer, L.vol, jack_route() != 0, false);
	tv_quiet_was = false;
}

static int tv_quiet_wait(void)
{
	/* As in a resident game, sample a physical FN switch at 10 Hz. */
	if (shared_pcm && ZYPEROS_PROFILE.fn_switch && pkdev_switch_mutes) return 100;
	return tv_quiet.asked ? (int)SPKQUIET_LOOK_MS : -1;
}

static void tv_quiet_tick(void)
{
	if (shared_pcm && BO.share && ZYPEROS_PROFILE.fn_switch && pkdev_switch_mutes &&
	    !!(eq_port_get(BO.share) & EQ_PORT_MUTE) != pkdev_muted()) apply_volume();
	if (tv_quiet.asked && tv_quiet_now() != tv_quiet_was) apply_volume();
}

static void apply_brightness(void)
{
	pkdev_brightness(L.bright);
}

/* ---- the bar ----------------------------------------------------------------
 *
 * Borrowed for one show: the port's DRM file, its pid and pidfd, the number
 * the port has the file open under (what kcmp compares ours with), and two
 * dumb buffers on it, the bar drawn turned into whichever is not on screen. */

static struct {
	int fd, pidfd, pid, their_fd;
	char card[64];               /* the borrowed file's own node */
	uint32_t crtc, connector;
	int crtc_index;              /* its place in the card's list, as possible_crtcs counts */
	int pw, ph;                  /* the panel's mode: 480 x 640 */
	int cw;                      /* a buffer's width: bh, padded to 16 pixels */
	uint32_t handle[2], pitch, size;
	uint32_t *map[2];
	uint32_t fb[2];              /* overlay fallback only */
	uint32_t plane;              /* the same */
	int cur;
	bool cursor;                 /* the cursor window took it */
} G = { .fd = -1, .pidfd = -1 };

static struct {
	int kind, level, max;
	long shown, changed;
	bool live;
	int theme;                   /* DS_LIGHT or DS_DARK, as bar_show resolved it at the last press */
	float drawn_a, drawn_rise;   /* what is on the panel, to skip repeats */
	osdbar_look drawn;           /* the same */
	int drawn_theme;
} B;

static int bw, bh;               /* the bar as the player sees it: 373 x 58 on 640x480 (panel_fit) */

/* The low-battery disc and On-Screen Stats' line over your PICO-8, and what
 * is on the window: see "the disc and the stats line", below */
#define PK_HUD_KEY "hud"       /* src/game_menu.h's HUD_KEY, the switch */
#define PK_CPUFREQ "/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"

static struct {
	bool allowed;                /* the --menu tag's program (port_menu_overlays) */
	int lowbat;                  /* status_batt_level's: 0, 1 low, 2 critical */
	bool hud_on, clock24;        /* On-Screen Stats, the player's, and MENU > Clock */
	hud_style st;
	char text[192];              /* the line now, "" for none */
	int theme;                   /* the theme it was drawn in */
	int hw, hh, hx, hy;          /* its pixels' size and place, landscape */
	unsigned gen;                /* a new one at each new drawing of it */
	long hud_next;               /* its next half second */
	long retry;                  /* the next borrow while wanted and not held */
	char card[64];               /* same node as the borrowed frame */
	uint32_t crtc;               /* the panel's CRTC, its place in the list */
	int crtc_index;
	int vfd;                     /* a display file of this process's own, or -1 */
	bool vbl_pending;            /* a blank's event asked for on it */
	pk_fps fps;
	unsigned long long cpu_busy, cpu_all;
} O = { .vfd = -1 };
static uint32_t hud_px[1024 * 160];

/* The cursor window refused a frame of everything (scene_put): the bar alone
 * on an overlay plane from then on, and no notice, disc or line */
static bool cursor_refused;

/* What is on the window, to draw again only for a change. `on`: a frame of
 * this process's is up on the window now. */
static struct {
	bool on;
	bool bar;
	float a, rise;
	osdbar_look look;
	int theme;
	const uint32_t *note;
	bool disc;
	unsigned hud;                /* O.gen drawn, 0 for none */
	unsigned rec;                /* P.gen, the recording's pill, the same */
	bool own;                    /* the pill alone, in its own buffer (pill_up) */
} S;

/* The overlay on a layer of its own, where the display has one (pkdev_layer,
 * tools/pklayer.h): its panel, and whether it opened as portkeys started
 * (layer_start). Shown and taken down by the same frames as the cursor
 * window (scene_put, release), closed as portkeys ends (overlay_end). */
static pklayer_panel LP;
static bool lay_ok;


/* The very ioctl the fallback needs, asked to set plane 0, which there is
 * none of: the master is refused for that (ENOENT), anyone else for not
 * being master (EACCES), before the plane is even looked for. */
static bool is_master(int fd)
{
	struct drm_mode_set_plane p;

	memset(&p, 0, sizeof p);
	if (ioctl(fd, DRM_IOCTL_MODE_SETPLANE, &p) == 0) return true;
	return separate_kms() ? errno == ENOENT : errno != EACCES;
}

/* The buffers' memory given back, the port still running */
static void buffers_gone(void)
{
	for (int i = 0; i < 2; i++) {
		if (G.map[i]) munmap(G.map[i], G.size);
		G.map[i] = NULL;
		if (G.fb[i]) ioctl(G.fd, DRM_IOCTL_MODE_RMFB, &G.fb[i]);
		if (G.handle[i]) {
			struct drm_mode_destroy_dumb d = { .handle = G.handle[i] };

			ioctl(G.fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
		}
		G.fb[i] = G.handle[i] = 0;
	}
}

static void release(bool port_gone)
{
	int i;

	/* On a layer of its own (pkdev_layer): the layer off, its buffers kept
	 * for the next show, and nothing let go of, as nothing was borrowed.
	 * A bar cut short goes away as below. */
	if (pkdev_layer) {
		if (S.on) pkdev_layer->hide();
		memset(&S, 0, sizeof S);
		if (B.live) pk_boost_gone(db, &BO);
		B.live = false;
	}
	if (G.fd < 0) return;
	for (i = 0; i < 2; i++) {
		if (G.map[i]) munmap(G.map[i], G.size);
		G.map[i] = NULL;
	}
	/* The cursor window off, whether the port is still running or not, and
	 * before the file is closed: it is a master's ioctl, so it is done only
	 * while this copy still is the master. Its frame is made inside the kernel
	 * and is no file's, so nothing takes it down with the file, and one left on
	 * the window stays until a master changes it. A port that ends while the
	 * bar is up, still the master, has the window turned off here. One that
	 * gives the master up while the bar shows (SDL's KMSDRM does when its last
	 * window goes, and keeps the file) leaves a frame: held() lets the copy go
	 * and this ioctl is refused. The launcher clears such a frame as it starts,
	 * hiding SDL's pointer (SDL_ShowCursor(SDL_DISABLE), src/device/pixel2.c).
	 * And a copy taken for something else while a recording's pill is on the
	 * window (pill_let_go) has it off too. */
	if (G.cursor || S.on) {
		struct drm_mode_cursor c = { .flags = DRM_MODE_CURSOR_BO, .crtc_id = G.crtc };
		ioctl(G.fd, DRM_IOCTL_MODE_CURSOR, &c);
	}
	/* With the port still running, take the rest of ours down and give the
	 * memory back. With it gone, its file goes with this last copy, and the
	 * kernel frees the buffers and removes the framebuffers ADDFB made, the
	 * overlay's, from their plane. */
	if (!port_gone) {
		if (G.plane && !G.cursor) {
			struct drm_mode_set_plane p = { .plane_id = G.plane, .crtc_id = G.crtc };
			ioctl(G.fd, DRM_IOCTL_MODE_SETPLANE, &p);
		}
		buffers_gone();
	}
	close(G.fd);
	if (G.pidfd >= 0) close(G.pidfd);
	memset(&G, 0, sizeof G);
	G.fd = G.pidfd = -1;
	memset(&S, 0, sizeof S);         /* nothing of ours on the window */
	/* A bar cut short goes away as one that ran its time does: an empty
	 * boost closes (bar_tick). It had no gain and no lift, so nothing is
	 * loaded again for it. */
	if (B.live) pk_boost_gone(db, &BO);
	B.live = false;
	fprintf(stderr, "portkeys: display let go%s\n", port_gone ? " (port ended)" : "");
}

/* Still the file the port has open, and still the master? Else the copy goes.
 *
 * kcmp compares two open files themselves, the same struct file or not, so a
 * port that closed the display, or opened something else under the same
 * number, says no. (Not /proc's fdinfo: the drm-client-id line is printed by
 * a driver's show_fdinfo, and rockchip's file operations, DEFINE_DRM_GEM_FOPS,
 * have none.) And a port can keep the file and give the master up: SDL drops
 * it when its last window goes, and keeps the file. */
static bool held(void)
{
	if (G.fd < 0) return false;
	if (syscall(SYS_kcmp, (pid_t)getpid(), (pid_t)G.pid, KCMP_FILE,
	            (unsigned long)G.fd, (unsigned long)G.their_fd) != 0 || !is_master(G.fd)) {
		release(false);
		return false;
	}
	return true;
}

/* The launcher's units on the panel, seen landscape lw x lh (pk_s), and
 * everything made at them, made again when the panel is not the one they
 * were made for */
static void vbl_close(void);

static void panel_fit(int lw, int lh)
{
	if (lw == pk_lw && lh == pk_lh) return;
	pk_lw = lw;
	pk_lh = lh;
	pk_canvas = canvasfit_for(lw, lh, pk_lit_h_mm);
	pk_s = canvasfit_scale(pk_canvas, lw, lh);
	osdbar_size(pk_s, &bw, &bh);
	O.hw = O.hh = 0;             /* the line painted again at it (hud_update) */
	fprintf(stderr, "portkeys: the %dx%d panel, %.1f mm high, the launcher's %dx%d units at %.4f\n", lw, lh,
	        pk_lit_h_mm, pk_canvas.w, pk_canvas.h, pk_s);
}

static int drm_call(int fd, unsigned long request, void *arg)
{
	return ioctl(fd, request, arg);
}

/* The loading splash has a mode but need not own the DRM master. Never
 * keep a master while checking whether a node is actually the display. */
static int open_unmastered(const char *path)
{
	int fd = open(path, O_RDWR | O_CLOEXEC);

	if (fd >= 0) ioctl(fd, DRM_IOCTL_DROP_MASTER, 0);
	return fd;
}

static int waiting_display_node(void)
{
	glob_t cards = { 0 };
	int fd = -1;

	if (glob("/dev/dri/card[0-9]*", 0, NULL, &cards) == 0)
		fd = pkdrm_pick(cards.gl_pathv, cards.gl_pathc, open_unmastered, drm_call, close);
	globfree(&cards);
	return fd;
}

/* The CRTC lighting the panel, its place in the card's list and its mode. */
static bool find_crtc(int fd)
{
	struct drm_mode_card_res res;
	uint32_t ids[8];
	unsigned i;

	G.connector = 0;
	if (separate_kms()) {
		pkdrm_route route;

		if (!pkdrm_active(fd, drm_call, &route)) return false;
		G.connector = route.connector;
		G.crtc = route.crtc;
		G.crtc_index = route.index;
		G.pw = route.width;
		G.ph = route.height;
		panel_fit(G.ph > G.pw ? G.ph : G.pw, G.ph > G.pw ? G.pw : G.ph);
		return true;
	}
	memset(&res, 0, sizeof res);
	if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0) return false;
	if (res.count_crtcs > 8) res.count_crtcs = 8;
	memset(&res, 0, sizeof res);
	res.count_crtcs = 8;
	res.crtc_id_ptr = (uintptr_t)ids;
	if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0) return false;
	for (i = 0; i < res.count_crtcs && i < 8; i++) {
		struct drm_mode_crtc c = { .crtc_id = ids[i] };
		if (ioctl(fd, DRM_IOCTL_MODE_GETCRTC, &c) == 0 && c.mode_valid) {
			G.crtc = ids[i];
			G.crtc_index = (int)i;
			G.pw = c.mode.hdisplay;
			G.ph = c.mode.vdisplay;
			/* The board's screen this panel is, as the launcher wears it
			 * (its profile's panel_twin: an R36 Ultra's 720x720 on the
			 * R36S's card), for its glass */
			if (plat_profile_panel(G.pw, G.ph)) pk_lit_h_mm = plat_profile()->screen.active_h_mm;
			/* Turned where it is portrait, as the bar always was */
			panel_fit(G.ph > G.pw ? G.ph : G.pw, G.ph > G.pw ? G.pw : G.ph);
			return true;
		}
	}
	return false;
}

/* Two ARGB buffers the bar's size, turned: bh wide, bw tall - but the width
 * padded to a multiple of 16 pixels, 64 for the bar's 58.
 *
 * The cursor ioctl takes a width and a height and no pitch: the kernel wraps
 * the buffer as rows of exactly width * 4 bytes (drm_mode_cursor_universal),
 * where rockchip makes a dumb buffer's rows a multiple of 64 bytes, for the
 * Mali. At 58 pixels a row would be 232 bytes to the window and 256 in the
 * buffer, and the bar would lean 24 bytes more on every row. 16 pixels are
 * 64 bytes, so a row of 64 is one the driver has no cause to pad. The six
 * columns past the bar stay clear: they fall on the far side of it from the
 * panel's edge, below it as the player sees it, so it is where it was. */
static size_t notice_bytes(void);

static bool buffers_make(size_t size, int n);
static bool pill_wanted(void);

static bool buffers(void)
{
	const size_t bar = (size_t)((bh + 15) / 16 * 16) * 4 * (size_t)bw;
	size_t most;

	/* Rows enough for the heat notice as well, which goes up on the same
	 * buffers in rows of its own width (scene_put), and over your PICO-8, or
	 * with a recording's pill up, for the whole panel's picture, the disc and the line far apart with the
	 * bar (and its slide) between: the cursor window reads its rows as the
	 * frame's width says, whatever the buffer was made as */
	most = notice_bytes();
	if (O.allowed || pill_wanted()) {
		const bool turned = G.ph > G.pw;
		const int lw = turned ? G.ph : G.pw, lh = turned ? G.pw : G.ph;
		size_t all = turned ? (size_t)((lh + 16 + 15) / 16 * 16) * 4 * lw
		                    : (size_t)((lw + 15) / 16 * 16) * 4 * (lh + 16);

		if (all > most) most = all;
	}
	return buffers_make((most > bar ? most : bar) + sizeof(recplane_mark), 2);
}

/* The first `n` of G's two, `size` bytes each, clear */
static bool buffers_make(size_t size, int n)
{
	int i, rows;

	G.cw = (bh + 15) / 16 * 16;
	rows = (int)((size + (size_t)G.cw * 4 - 1) / ((size_t)G.cw * 4));
	for (i = 0; i < n; i++) {
		struct drm_mode_create_dumb c = { .width = (uint32_t)G.cw, .height = (uint32_t)rows, .bpp = 32 };
		struct drm_mode_map_dumb m;
		void *p;

		if (ioctl(G.fd, DRM_IOCTL_MODE_CREATE_DUMB, &c) < 0) return false;
		G.handle[i] = c.handle;
		G.pitch = c.pitch;
		G.size = (uint32_t)c.size;
		memset(&m, 0, sizeof m);
		m.handle = c.handle;
		if (ioctl(G.fd, DRM_IOCTL_MODE_MAP_DUMB, &m) < 0) return false;
		p = mmap(NULL, G.size, PROT_READ | PROT_WRITE, MAP_SHARED, G.fd, (off_t)m.offset);
		if (p == MAP_FAILED) return false;
		G.map[i] = p;
		memset(p, 0, G.size);
	}
	return true;
}

static bool overlay_setup(void);

/* A program the in-game menu is starting again (PORT_MENU_RESTART), on its
 * way out: never borrowed from, so no copy of this process's keeps its
 * display, and the master with it, from the loading screen and the program
 * that start next. 0 for none. */
static pid_t gone_pid;

/* What the last look for the port's display found (master_find): 1 a
 * master's copy, 0 no program with the display, -1 a display file not
 * settled yet (tools/pkkeys.h's pk_looks: a program starting, SDL looking at
 * the display, which a copy would take from it) */
static pk_looks LOOKS;
static int last_find;
static pid_t port_group(void);
static int pgrp_of(int pid);

static bool drm_same_node(int fd, const char *path)
{
	struct stat actual, node;

	return fstat(fd, &actual) == 0 && S_ISCHR(actual.st_mode) &&
	       stat(path, &node) == 0 && S_ISCHR(node.st_mode) && actual.st_rdev == node.st_rdev;
}

/* Every process but this one with the display open, until one of the copies
 * is the master's: that copy, in G with the pid, its pidfd, the number the
 * port has it under and the CRTC lighting the panel. Nothing made on it yet.
 * Only a settled display file is copied (pk_looks_seen): one the process has
 * had open since a look PK_SETTLE_MS before, or one of a process whose master
 * was held before. Returns 1, 0, or -1 as last_find says. */
static int master_find(void)
{
	const bool split = separate_kms();
	const pid_t pg = split ? port_group() : 0;
	DIR *proc = !split || (pg > 1 && pg != getpgrp()) ? opendir("/proc") : NULL;
	struct dirent *pe;
	int self = getpid();
	long now = now_ms();

	pk_looks_begin(&LOOKS, now);

	while (proc && (pe = readdir(proc))) {
		int pid = atoi(pe->d_name), pidfd;
		char dir[64];
		DIR *fds;
		struct dirent *fe;

		if (pid <= 1 || pid == self || pid == gone_pid ||
		    (split && pgrp_of(pid) != pg)) continue;
		snprintf(dir, sizeof dir, "/proc/%d/fd", pid);
		if (!(fds = opendir(dir))) continue;
		pidfd = -1;
		while ((fe = readdir(fds))) {
			char link[352], target[64];
			ssize_t n;
			int theirs = atoi(fe->d_name), fd;

			if (fe->d_name[0] == '.') continue;
			snprintf(link, sizeof link, "%s/%s", dir, fe->d_name);
			if ((n = readlink(link, target, sizeof target - 1)) <= 0) continue;
			target[n] = '\0';
			if (split ? !pkdrm_primary(target) : strcmp(target, CARD) != 0) continue;
			/* Looked at, not copied, until it has settled */
			if (!pk_looks_seen(&LOOKS, pid, theirs, now)) continue;
			if (pidfd < 0 && (pidfd = (int)syscall(SYS_pidfd_open, pid, 0)) < 0) break;
			fd = (int)syscall(SYS_pidfd_getfd, pidfd, theirs, 0);
			if (fd < 0) continue;
			if ((split && (!drm_same_node(fd, target) || pgrp_of(pid) != pg)) ||
			    !is_master(fd) || !find_crtc(fd)) {
				close(fd);
				continue;
			}
			G.fd = fd;
			snprintf(G.card, sizeof G.card, "%s", target);
			G.pidfd = pidfd;
			G.pid = pid;
			G.their_fd = theirs;
			closedir(fds);
			closedir(proc);
			pk_looks_end(&LOOKS, false);
			pk_looks_trust(&LOOKS, pid);
			return last_find = 1;
		}
		closedir(fds);
		if (pidfd >= 0) close(pidfd);
	}
	if (proc) closedir(proc);
	pk_looks_end(&LOOKS, true);
	return last_find = LOOKS.waiting ? -1 : 0;
}

static bool master_copy(void)
{
	return master_find() == 1;
}

/* The same for what the player asked for at once (MENU, a screenshot): a
 * display file not settled yet is waited for, looking again until it is,
 * PK_SETTLE_MS and a little at most, rather than taken for none - which for
 * MENU would be the menu over a loading screen the port has already left */
static bool master_copy_settled(void)
{
	long t0 = now_ms();
	int r;

	while ((r = master_find()) < 0 && now_ms() - t0 < PK_SETTLE_MS + 200) {
		long w = pk_looks_wait(&LOOKS, now_ms());
		struct timespec nap = { 0, (w < 5 ? 5 : w > 50 ? 50 : w) * 1000000L };

		nanosleep(&nap, NULL);
	}
	return r == 1;
}

/* The port's display, for the bar: its master copy and two buffers on it */
static bool borrow(void)
{
	if (!master_copy()) return false;
	/* The same node and CRTC for blanks, kept past the copy (vbl_arm).
	 * Reopen when a TV or panel moved the active pipe. */
	if (O.vfd >= 0 && (strcmp(O.card, G.card) || O.crtc != G.crtc ||
	                   O.crtc_index != G.crtc_index)) vbl_close();
	snprintf(O.card, sizeof O.card, "%s", G.card);
	O.crtc = G.crtc;
	O.crtc_index = G.crtc_index;
	if (!buffers()) {
		fprintf(stderr, "portkeys: no buffers for the bar\n");
		release(false);
		return false;
	}
	/* The cursor window, until it says otherwise (cursor_refused). A frame
	 * on it (scene_put) is written in rows of its own width and the window
	 * told that width, whatever rows the driver made the buffer with; only
	 * the bar alone on an overlay plane goes by the buffer's (ADDFB2 takes
	 * the pitch) */
	G.cursor = !cursor_refused;
	if (!G.cursor) {
		fprintf(stderr, "portkeys: no cursor window; the bar on an overlay plane\n");
		if (!overlay_setup()) {
			fprintf(stderr, "portkeys: no overlay plane either; no bar\n");
			release(false);
			return false;
		}
	}
	B.drawn_a = -1;     /* nothing of ours on these buffers yet */
	fprintf(stderr, "portkeys: showing the bar over pid %d (%dx%d)\n", G.pid, G.pw, G.ph);
	return true;
}

/* The fallback when the CRTC has no cursor window, or one that will not take
 * the buffer: the first free overlay plane that can be on the panel's CRTC
 * and takes ARGB, with framebuffers of our own. Each update is then an
 * ordinary commit, and can cost the port a frame. */
static bool overlay_setup(void)
{
	struct drm_mode_get_plane_res res = { 0 };
	uint32_t ids[16] = { 0 };
	unsigned i;
	int k;

	res.count_planes = 16;
	res.plane_id_ptr = (uintptr_t)ids;
	if (ioctl(G.fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &res) < 0) return false;
	for (i = 0; i < res.count_planes && i < 16 && !G.plane; i++) {
		uint32_t fmts[32] = { 0 };
		struct drm_mode_get_plane p = { .plane_id = ids[i], .count_format_types = 32,
		                                .format_type_ptr = (uintptr_t)fmts };
		unsigned f;

		/* possible_crtcs counts CRTCs by their place in the card's list */
		if (ioctl(G.fd, DRM_IOCTL_MODE_GETPLANE, &p) < 0 || p.fb_id ||
		    !((p.possible_crtcs >> G.crtc_index) & 1)) continue;
		for (f = 0; f < p.count_format_types && f < 32; f++)
			if (fmts[f] == 0x34325241) G.plane = ids[i];   /* DRM_FORMAT_ARGB8888 */
	}
	if (!G.plane) return false;
	for (k = 0; k < 2; k++) {
		struct drm_mode_fb_cmd2 fb = { .width = (uint32_t)bh, .height = (uint32_t)bw,
		                               .pixel_format = 0x34325241 };
		fb.handles[0] = G.handle[k];
		fb.pitches[0] = G.pitch;
		if (ioctl(G.fd, DRM_IOCTL_MODE_ADDFB2, &fb) < 0) return false;
		G.fb[k] = fb.fb_id;
	}
	return true;
}

/* The bar in its landscape place (x, y), turned onto the portrait panel the
 * way the launcher turns its picture (plat_save_screen: -90 degrees, the
 * landscape top along the panel's left edge): a landscape pixel (x, y) is the
 * panel's (y, W - 1 - x), W the landscape width, the panel's height. False
 * when the frame did not go up, and then the copy may have been let go of. */
static bool put(const osdbar_look *look, float alpha, float rise)
{
	static uint32_t flat[OSDBAR_W * OSDBAR_H];
	int next = G.cur ^ 1, x, y, lx, ly, px, py;
	uint32_t *dst = G.map[next];

	/* In the theme bar_show resolved at the last press, the one the shelf
	 * would be in at that minute, so over a port the bar is the shelf's.
	 * The buffers are osdbar_size's, the boost's room included (buffers). */
	osdbar_render_look(flat, bw, bh, bw, pk_s, B.theme, look, alpha, true);
	for (y = 0; y < bh; y++)
		for (x = 0; x < bw; x++)
			dst[(size_t)(bw - 1 - x) * (G.pitch / 4) + y] = flat[(size_t)y * bw + x];

	lx = (int)(OSDBAR_X_ON(pk_canvas.w) * pk_s + 0.5f);
	ly = (int)((OSDBAR_Y - rise) * pk_s + 0.5f);
	px = ly;
	py = G.ph - lx - bw;
	if (G.cursor) {
		/* The whole padded width: the window reads rows of width * 4 */
		struct drm_mode_cursor c = {
			.flags = DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE, .crtc_id = G.crtc,
			.x = px, .y = py, .width = (uint32_t)G.cw, .height = (uint32_t)bw,
			.handle = G.handle[next] };
		if (ioctl(G.fd, DRM_IOCTL_MODE_CURSOR, &c) < 0) {
			/* Not master now (EACCES): no plane of any kind would take
			 * it, so the copy goes. No cursor window (ENXIO), or one that
			 * will not take this buffer (EINVAL): an overlay plane, for
			 * the rest of this show. Anything else is this frame's, and
			 * the next one tries the window again. */
			if (errno == EACCES) {
				release(false);
				return false;
			}
			if (errno != ENXIO && errno != EINVAL) return false;
			fprintf(stderr, "portkeys: no cursor window (%s), using an overlay plane\n",
			        strerror(errno));
			G.cursor = false;
			if (!overlay_setup()) {
				fprintf(stderr, "portkeys: no overlay plane either; no bar\n");
				release(false);
				return false;
			}
		}
	}
	if (!G.cursor) {
		struct drm_mode_set_plane p = {
			.plane_id = G.plane, .crtc_id = G.crtc, .fb_id = G.fb[next],
			.crtc_x = px, .crtc_y = py, .crtc_w = (uint32_t)bh, .crtc_h = (uint32_t)bw,
			.src_w = (uint32_t)bh << 16, .src_h = (uint32_t)bw << 16 };
		if (ioctl(G.fd, DRM_IOCTL_MODE_SETPLANE, &p) < 0) {
			if (errno == EACCES) release(false);
			return false;
		}
	}
	G.cur = next;
	return true;
}

/* A press that found the port's display not settled yet (master_find's
 * -1): its bar, shown once it has (bar_tick), PK_SETTLE_MS later at most,
 * and given up a second after the press. Never a copy in the meantime. */
static struct {
	bool on;
	int  kind, level, max;
	long at, until;
} PEND;

/* When the hold the bar shows was done (bar_hold_done), 0 for not yet:
 * MENU's check and Home's solid house come in from then; and the hold kind
 * that tapped (osdbar_hold_tap) */
static long bar_done_at;
static int bar_tapped;

static void bar_hold_done(int kind);   /* with the motor, below */

static void bar_show(int kind, int level, int max)
{
	long now = now_ms();
	float a, rise;

	/* Another bar, or a hold under way: not done */
	if (kind != B.kind || level < max) bar_done_at = 0;
	/* Every hold pill is done, with the motor's tap, the moment it is shown
	 * full: here, the one place each hold's bar comes through, drawn now or
	 * once the display is had, so no hold misses it. POWER's is full here
	 * before the port is ended (power_due), so the tap is felt whole while
	 * the port and then portkeys are ended */
	if (osdbar_hold_tap(kind, level, max, &bar_tapped)) bar_hold_done(kind);

	/* On a layer of its own, the one opened as portkeys started; else the
	 * port's display, borrowed now if it is not yet */
	if (pkdev_layer ? !lay_ok : (!held() && !borrow())) {
		if (last_find < 0) {
			const long w = pk_looks_wait(&LOOKS, now);

			if (!PEND.on) PEND.until = now + 1000;
			PEND.on = true;
			PEND.kind = kind;
			PEND.level = level;
			PEND.max = max;
			PEND.at = now + (w < 1 ? 1 : w);
		}
		return;
	}
	PEND.on = false;
	/* The theme is worked out here, on every press, and not once at start:
	 * a port can run for hours, and Auto turns at the Night Hours whether the
	 * launcher is there to say so or not. The setting, read at start, and
	 * the clock, by the launcher's rule (pkset_bar_theme, theme_saved_at); a
	 * word in capitals or none at all reads as the launcher reads it. With no
	 * database to go by, the file the launcher left, read again on every
	 * press: it can be missing on a cold boot straight into a port, and is
	 * then Light, the default, and not an error. With the database, the file
	 * is not read, so a hand edit of /tmp/zyperos-theme no longer changes the
	 * bar over a port. A change redraws a bar still on the panel too
	 * (bar_tick compares the theme with what it drew), and the next one comes
	 * up in the new theme either way. */
	B.theme = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL),
	                          THEME_FILE);
	/* With no database, the look's colors are the file's too, as the
	 * launcher last wrote them (themefile_read_look); with one, they were
	 * set at start (look_load_db) */
	if (!appearance_read) {
		ds_theme c;
		bool square;

		if (themefile_read_look(THEME_FILE, &c, &square) == B.theme) osdbar_colors(B.theme, &c);
		osdbar_square(square);
	}
	if (!B.live || !osdbar_envelope((uint32_t)(now - B.shown), (uint32_t)(now - B.changed), &a, &rise))
		B.shown = now;
	B.kind = kind;
	B.level = level;
	B.max = max;
	B.changed = now;
	B.live = true;
}

/* Out at once rather than after its hold: POWER let go before its hold was
 * done (pw_bar) */
static void bar_fade(void)
{
	long now = now_ms();

	if (B.live && now - B.changed < OSDBAR_HOLD_MS) B.changed = now - OSDBAR_HOLD_MS;
}

/* The same, only while the bar is `kind`'s: not a level's bar that came
 * over SELECT's hold meanwhile (sel_bar) */
static void bar_fade_kind(int kind)
{
	if (B.kind == kind) bar_fade();
}

/* ---- "Getting hot" over a port ----------------------------------------------
 *
 * DESIGN.md 11.23's notice with the thermometer, which Diatom shows over a
 * game when the chip passes the kernel's second trip. The launcher renders it
 * as it hands over to the port (src/portmenu.h), in both themes, in its
 * units, and here it is read once at the start and kept, and scaled to the
 * panel as Diatom scales it (src/canvasfit.h: 0.625 on 640x480) once the
 * panel is known (panel_fit). When src/heat.h's rules say so -
 * two readings at 85 C or more, 5 s apart, then quiet until the chip has
 * cooled under 80 C and five minutes have passed - it goes up for
 * DS_MS_HOLD_HEAT where Diatom puts it (src/toastplace.h), on the
 * cursor window the bar uses, in the same frame as the bar when a volume key
 * is pressed under it (scene_put). The chip is read with the battery, every
 * 5 s, so it costs the port nothing it was not already paying. */

static int read_level(const char *path);   /* with the battery, below */
static bool batt_level(int *pct, bool *charging);   /* the same */

static heat_state H;
static struct {
	uint32_t *px[DS_THEMES];     /* premultiplied ARGB, landscape, the panel's pixels */
	int w[DS_THEMES], h[DS_THEMES];
	bool live;                   /* up */
	long until;
	int theme;                   /* the theme it went up in */
	/* Another notice's pixels in its place (notice_show), NULL for the heat
	 * notice's */
	const uint32_t *own;
	int own_w, own_h;
} N;

/* ---- "Battery almost empty" over a port -----------------------------------
 *
 * DESIGN.md 11.78. A port keeps no save state: what the player has not saved
 * in the game itself is lost when the battery runs out and the port ends
 * (end_port, below). So at the first battery reading at the critical level,
 * status.h's STATUS_BATT_CRITICAL off the charger (batt_save_note, with the
 * empty battery's reading), the notice the launcher rendered as it handed
 * over (src/portmenu.h's PORT_BATT_LIGHT and PORT_BATT_DARK): the battery
 * mark and "Save your game now.", where the heat notice goes, held
 * DS_MS_HOLD_SAVE_NOW, over any port and your PICO-8. Once until the charger
 * has been in. Due until it is up: a program still starting has no display
 * to show it on, so it goes up once the display has settled, where a heat
 * notice with nowhere to go is let go (bar_tick_now). It takes no key: a
 * press in play would take it down before it was read. */
static struct {
	uint32_t *px[DS_THEMES];     /* premultiplied ARGB, landscape, the panel's pixels */
	int w[DS_THEMES], h[DS_THEMES];
	bool due;                    /* said by a reading, not up yet */
} BN;

/* ---- "Sharing stopped." over a port ----------------------------------------
 *
 * Before a share that nobody touched for an hour ends (screenshare_alone_tick), in
 * the launcher's words and its picture (src/portmenu.h's PORT_SHARE_LIGHT and
 * PORT_SHARE_DARK), and due until it is up, both as the battery's */
static struct {
	uint32_t *px[DS_THEMES];     /* as BN's */
	int w[DS_THEMES], h[DS_THEMES];
	bool due;
} EN;

/* A share that this program holds (screenshare_hold_tick) */
static struct {
	int  fd;                     /* its end of the pipe, -1 for none */
	bool blind, watched;         /* what the sender was told; somebody watches */
	long began, bare;            /* since when it is looked for, and is without its sign */
} SH = { .fd = -1 };
static void screenshare_sees(void);

/* A notice that waits for the program's display */
static bool notice_due(void) { return BN.due || EN.due; }

/* The keys' judge, defined with the devices below */
static pkkeys K;

/* The chip's temperature in mC, as the launcher reads it (plat_chip_temp):
 * /tmp/zyperos_fake_temp (C or mC) standing in, else the hottest of the
 * zones the handheld's profile names (src/thermal.h), in whole degrees */
static bool chip_temp(int *mc)
{
	int v = read_level("/tmp/zyperos_fake_temp");

	if (v >= 0) {
		*mc = v < 1000 ? v * 1000 : v;
		return true;
	}
	if ((v = thermal_max_c(DEV.thermal_zones, NULL)) < 0) return false;
	*mc = v * 1000;
	return true;
}

/* The degrees "Getting hot" is said at: the profile's own where they do not
 * follow the trip (warn_c, the TrimUI handhelds' 85 C), as the launcher's
 * throttle_apply; else the trip the kernel has now, which the
 * launcher gave it at its start (MENU > System > Slow Down At). Not worked out
 * again here: the default is the panel_twin's own on an R36 Ultra, and its
 * panel is not known yet as portkeys starts (find_crtc). Where no trip can be
 * read, or it is none of the row's choices, the `saved` degrees or the
 * profile's default; 0 on a handheld without the row. `sysroot` as
 * thermal_max_c's (src/thermal.h) */
static int heat_trip_c(int saved, const char *sysroot)
{
	const device_profile *p = plat_profile();
	int c;

	if (p->throttle.tree_c <= 0) return 0;
	if (p->throttle.warn_c > 0) return p->throttle.warn_c;
	c = thermal_trip_c(dev_throttle_zones(p), p->throttle.trip, sysroot);
	if (throttle_index(p->throttle.tree_c, p->throttle.step_c, p->throttle.choices, c) >= 0) return c;
	return throttle_valid(p->throttle.tree_c, p->throttle.step_c, p->throttle.choices, p->throttle.def_c, saved);
}

/* 0xAARRGGBB with straight alpha, multiplied by it: what a layer is */
static void premultiply(uint32_t *px, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		uint32_t c = px[i], a = c >> 24;

		px[i] = a << 24 | (((c >> 16) & 255) * a / 255) << 16 | (((c >> 8) & 255) * a / 255) << 8 |
		        ((c & 255) * a / 255);
	}
}

/* A picture from the launcher's file, its alpha straight; malloc'd, NULL when
 * there is none. With `slot`, the empty square a "SLOT" trailer names (x, y,
 * side, 0), or all 0 for none. */
static uint32_t *dtov_raw(const char *path, int *pw, int *ph, int slot[4])
{
	FILE *f = fopen(path, "rb");
	uint8_t hdr[8], tr[12];
	uint32_t *src = NULL;
	int sw, sh, x;

	if (slot) memset(slot, 0, 4 * sizeof *slot);
	if (!f) return NULL;
	if (fread(hdr, 1, 8, f) != 8 || memcmp(hdr, "DTOV", 4)) goto done;
	sw = hdr[4] | hdr[5] << 8;
	sh = hdr[6] | hdr[7] << 8;
	if (sw <= 0 || sh <= 0 || sw > CANVAS_W_MAX || sh > CANVAS_H_MAX) goto done;
	if (!(src = malloc((size_t)sw * sh * 4)) || fread(src, 4, (size_t)sw * sh, f) != (size_t)sw * sh) {
		free(src);
		src = NULL;
		goto done;
	}
	if (slot && fread(tr, 1, sizeof tr, f) == sizeof tr && !memcmp(tr, "SLOT", 4))
		for (x = 0; x < 4; x++) slot[x] = tr[4 + x * 2] | tr[5 + x * 2] << 8;
	*pw = sw;
	*ph = sh;
done:
	fclose(f);
	return src;
}

/* A notice from it, in the panel's pixels (src/notice.h), premultiplied (BGRA
 * bytes are ARGB words) */
static uint32_t *dtov_read(const char *path, int *pw, int *ph, int slot[4])
{
	uint32_t *src = dtov_raw(path, pw, ph, slot);

	if (src) premultiply(src, (size_t)*pw * (size_t)*ph);
	return src;
}

/* One theme's heat notice */
static void notice_load(int theme, const char *path)
{
	N.px[theme] = dtov_read(path, &N.w[theme], &N.h[theme], NULL);
}

/* The most either theme's notice needs of a buffer, turned, in rows of its own
 * width padded to 16 pixels, as the bar's are (buffers): the heat notice's,
 * the battery's, the share's, and the screenshot's pop-up, which go up in its place
 * (batt_save_up, shot_popup) */
static void shot_notice_size(int theme, int *w, int *h);

static size_t notice_bytes(void)
{
	size_t most = 0;
	int t, w, h;

	for (t = 0; t < DS_THEMES; t++) {
		size_t n = (size_t)((N.h[t] + 15) / 16 * 16) * 4 * (size_t)N.w[t];

		if (N.px[t] && n > most) most = n;
		n = (size_t)((BN.h[t] + 15) / 16 * 16) * 4 * (size_t)BN.w[t];
		if (BN.px[t] && n > most) most = n;
		n = (size_t)((EN.h[t] + 15) / 16 * 16) * 4 * (size_t)EN.w[t];
		if (EN.px[t] && n > most) most = n;
		shot_notice_size(t, &w, &h);
		n = (size_t)((h + 15) / 16 * 16) * 4 * (size_t)w;
		if (n > most) most = n;
	}
	return most;
}

/* The chip read, with the battery's cadence (heat_poll keeps HEAT_POLL_MS),
 * and the notice up when it is due */
static void heat_check(long now)
{
	heat_poll(&H, (unsigned)now, chip_temp);
	if (!heat_take(&H, (unsigned)now)) return;
	N.theme = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);
	if (!N.px[N.theme]) {
		fprintf(stderr, "portkeys: getting hot (%d mC), but no notice to show\n", H.mc);
		return;
	}
	fprintf(stderr, "portkeys: getting hot (%d mC); the notice over the port\n", H.mc);
	N.live = true;
	N.own = NULL;
	N.until = now + DS_MS_HOLD_HEAT;
}

/* Another notice at the heat notice's place for `ms`, the next one taking
 * its place: premultiplied ARGB, landscape, in the panel's pixels, which the
 * caller keeps for that long (the frame copies nothing). NULL takes it down.
 * For the program's own pop-ups over it (a screenshot's). */
static void notice_show(const uint32_t *px, int w, int h, long ms)
{
	N.own = px;
	N.own_w = w;
	N.own_h = h;
	N.live = px && w > 0 && h > 0;
	N.until = now_ms() + ms;
}

/* The battery reading that said it (batt_save_note): up at the next frame
 * that has the program's display, whenever that is */
static void batt_save_show(int pct)
{
	fprintf(stderr, "portkeys: battery %d%%, almost empty; the save-now notice over the port\n", pct);
	BN.due = true;
}

/* The charger in: one not up yet is not wanted now */
static void batt_save_drop(void)
{
	if (BN.due) fprintf(stderr, "portkeys: on the charger; the save-now notice not wanted now\n");
	BN.due = false;
}

/* With the program's display borrowed, or on a layer of its own
 * (pkdev_layer): the one due up now, in the theme the bar would be in at
 * this minute. The overlay plane's fallback has no room for a notice
 * (bar_tick_now), and a launcher that left no file none to show; either is
 * said, and it is let go. */
static void batt_save_up(void)
{
	const int t = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);

	BN.due = false;
	if (!pkdev_layer && !G.cursor) {
		fprintf(stderr, "portkeys: no cursor window; no save-now notice\n");
		return;
	}
	if (!BN.px[t]) {
		fprintf(stderr, "portkeys: battery almost empty, but no notice to show\n");
		return;
	}
	notice_show(BN.px[t], BN.w[t], BN.h[t], DS_MS_HOLD_SAVE_NOW);
}

/* The share's, the same way. The battery's goes before it: a game to save is
 * more to know. */
static void screenshare_stopped_up(void)
{
	const int t = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);

	EN.due = false;
	if ((pkdev_layer || G.cursor) && EN.px[t]) notice_show(EN.px[t], EN.w[t], EN.h[t], SCREENSHARE_ALONE_SAY_MS);
	else fprintf(stderr, "portkeys: the share stops, but no notice to show\n");
}

/* What the bar shows now: the level's as its boost has it (pkkeys.h), which
 * moves while it charges, opens, fills or folds, POWER's hold as it was,
 * SELECT's as MENU with MENU's three lines, and MENU+START's with its house */
static void bar_look(osdbar_look *l, long now)
{
	if (B.kind == OSDBAR_VOLUME || B.kind == OSDBAR_BRIGHT)
		pk_boost_look(&BO, B.kind == OSDBAR_BRIGHT ? PK_BRIGHT : PK_VOLUME, (uint32_t)now, l);
	else if (B.kind == OSDBAR_MENU || B.kind == OSDBAR_HOME) {
		if (B.kind == OSDBAR_MENU) osdbar_look_menu(l, B.level, B.max);
		else osdbar_look_plain(l, B.kind, B.level, B.max);
		/* Done: its check in, or its house solid, in quick */
		if (bar_done_at)
			l->done = now - bar_done_at >= DS_MS_QUICK ? 1.0f
			        : ds_out((float)(now - bar_done_at) / DS_MS_QUICK);
	}
	else
		osdbar_look_plain(l, B.kind, B.level, B.max);
}

static void port_gamma(void);        /* with the keys, below */

/* The bar gone, its time run: an empty boost closes with it and a filled one
 * stays, as in the launcher (levels_bar_gone). Closing an empty one changes
 * neither the gain nor the lift, but the table is asked for all the same, on
 * the display still borrowed; it is left alone when it holds what is wanted. */
static void bar_gone(void)
{
	if (pk_boost_gone(db, &BO) & (1 << PK_BRIGHT)) port_gamma();
}

/* ---- the disc and the stats line over your PICO-8 ---------------------------
 *
 * Diatom draws two things over a game that no port had: the low-battery
 * disc (red, top right, blinking when critical) and On-Screen Stats' line
 * (src/hud.h), the player's items in the player's corner and style, while
 * the in-game menu's On-Screen Stats is on. Over your PICO-8 (the --menu tag,
 * src/portmenu.h's port_menu_overlays) this draws both on the cursor window
 * the bar uses, the bar and the notice in the same frame (scene_put,
 * tools/pkover.h), for as long as they are wanted:
 *
 *   the disc, by the battery's level at each reading (every 5 s, with the
 *   empty one): status.h's rule, the launcher's and Diatom's;
 *   the line, every half second as Diatom makes it: the frames a second
 *   counted here, Speed left out (PICO-8 says nothing of it), the chip's
 *   temperature, the CPU's load and clock, the battery and the time, in the
 *   look's colors of the theme the shelf would be in.
 *
 * The frames a second, as px2-shot --fps counts them: at every vertical
 * blank, whether the panel shows a new framebuffer. The blank is an event on
 * a display file of this process's own (O.vfd), never on the copy of the
 * program's, whose page flips' events the program reads itself; asked for
 * one blank at a time, and only while the line shows FPS.
 *
 * WHY ONLY YOUR PICO-8. Both stay up, so the copy of the program's display is
 * held for as long as they show, and with it its master (the top of this
 * file). A port's script can start one program after another, each wanting
 * the master; PICO-8.sh execs pico8_64, which opens its display once and
 * keeps it. The copy is let go of all the same when the program ends (its
 * pidfd), gives the master up, or the in-game menu opens, and borrowed
 * again a second later at the most. */

/* On-Screen Stats as the in-game menu keeps it (src/hudmenu.h), and the
 * clock's 12 or 24 hours: read at the start and after every menu */
static void over_load(void)
{
	char v[64];
	int k;

	O.hud_on = pkset_text(db, PK_HUD_KEY, v, sizeof v) && !strcmp(v, "1");
	O.st = hud_default;
	if (pkset_text(db, HM_KEY_ITEMS, v, sizeof v)) O.st.items = hud_items_parse(v);
	if (pkset_text(db, HM_KEY_CORNER, v, sizeof v) && (k = hm_parse(HM_CORNER, v)) >= 0) O.st.corner = (uint8_t)k;
	if (pkset_text(db, HM_KEY_EDGE, v, sizeof v) && (k = hm_parse(HM_EDGE, v)) >= 0) O.st.edge = (uint8_t)k;
	if (pkset_text(db, HM_KEY_BACKGROUND, v, sizeof v) && (k = hm_parse(HM_BACKGROUND, v)) >= 0)
		O.st.background = (uint8_t)k;
	if (pkset_text(db, HM_KEY_OPACITY, v, sizeof v) && (k = hm_parse(HM_OPACITY, v)) >= 0) O.st.opacity = (uint8_t)k;
	if (pkset_text(db, HM_KEY_COLOR, v, sizeof v) && (k = hm_parse(HM_COLOR, v)) >= 0) O.st.color = (uint8_t)k;
	if (pkset_text(db, HM_KEY_SIZE, v, sizeof v) && (k = hm_parse(HM_SIZE, v)) >= 0) O.st.size = (uint8_t)k;
	hud_clamp(&O.st);
	O.clock24 = pkset_text(db, "clock", v, sizeof v) && !strcmp(v, "24h");
	O.hud_next = 0;
	O.text[0] = '\0';
	O.gen++;
	if (O.allowed)
		fprintf(stderr, "portkeys: On-Screen Stats %s over the program\n", O.hud_on ? "on" : "off");
}

/* A battery reading, every BATT_EVERY_MS: the disc's level */
static void lowbat_reading(int pct, bool charging)
{
	int level = status_batt_level(pct, charging);

	if (O.allowed && level != O.lowbat)
		fprintf(stderr, "portkeys: battery %d%%%s, %s\n", pct, charging ? ", charging" : "",
		        level == 2 ? "the low-battery disc over the program, blinking"
		        : level ? "the low-battery disc over the program" : "no low-battery disc");
	O.lowbat = level;
}

static bool over_wanted(void)
{
	return O.allowed && !cursor_refused && (O.lowbat > 0 || O.hud_on);
}

static bool hud_fps(void)
{
	return O.allowed && O.hud_on && (O.st.items & (1u << HUD_FPS));
}

/* Busy against idle since the last look, from /proc/stat's first line, as
 * Diatom's line counts it; -1 the first time */
static int cpu_pct(void)
{
	unsigned long long v[10] = { 0 }, all = 0, idle, busy;
	char line[256] = "";
	FILE *f = fopen("/proc/stat", "re");
	int i, pct = -1;

	if (!f) return -1;
	if (!fgets(line, sizeof line, f)) line[0] = '\0';
	fclose(f);
	if (sscanf(line, "cpu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu", &v[0], &v[1], &v[2],
	           &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]) < 4)
		return -1;
	for (i = 0; i < 8; i++) all += v[i];      /* guest time is in user's already */
	idle = v[3] + v[4];
	busy = all - idle;
	if (O.cpu_all && all > O.cpu_all) pct = (int)((busy - O.cpu_busy) * 100 / (all - O.cpu_all));
	O.cpu_busy = busy;
	O.cpu_all = all;
	return pct;
}

/* The line's numbers now, and its pixels when it says something new or the
 * theme turned: the items asked for and only those */
static void hud_update(int lw, int lh)
{
	hud_values v = { O.fps.fps, -1.0, -1, -1, -1, -1, -1, -1, O.clock24 };
	const uint8_t items = O.st.items;
	char text[sizeof O.text];
	int theme, mc, khz, w, h;

	if (items & (1u << HUD_TEMP) && chip_temp(&mc)) v.temp_c = (mc + 500) / 1000;
	if (items & (1u << HUD_CPU)) v.cpu_pct = cpu_pct();
	if (items & (1u << HUD_CLOCK) && (khz = read_level(PK_CPUFREQ)) > 0) v.cpu_mhz = (khz + 500) / 1000;
	if (items & (1u << HUD_BATTERY)) {
		bool charging;

		if (!batt_level(&v.battery_pct, &charging)) v.battery_pct = -1;
	}
	if (items & (1u << HUD_TIME)) {
		time_t t = time(NULL);
		struct tm tm;

		if (localtime_r(&t, &tm)) {
			v.hour = tm.tm_hour;
			v.min = tm.tm_min;
		}
	}
	hud_text(text, sizeof text, &v, items);
	theme = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);
	if (!strcmp(text, O.text) && theme == O.theme && O.hw) return;
	snprintf(O.text, sizeof O.text, "%s", text);
	O.theme = theme;
	O.hw = O.hh = 0;
	O.gen++;
	if (!text[0]) return;
	if (pk_s <= 0) return;   /* no display found yet to size it for (panel_fit) */
	hud_size(text, pk_s, &O.st, &w, &h);
	if (w <= 0 || h <= 0 || (size_t)w * h > sizeof hud_px / sizeof hud_px[0]) return;
	{
		ds_theme c;
		const ds_theme *colors = theme_at(theme);

		/* With no database, the colors the launcher left, as Diatom
		 * reads them (themefile_read_bar) */
		if (!appearance_read && themefile_read_bar(THEME_FILE, &c) == theme) colors = &c;
		hud_render(hud_px, w, h, w, pk_s, text, &O.st, colors, true);
	}
	hud_place(&O.st, pk_s, w, h, lw, lh, &O.hx, &O.hy);
	O.hw = w;
	O.hh = h;
}

/* The blanks' file: this process's own, never the master (let go of at
 * once, as menu_waiting's: opened while nobody is master, a file becomes it) */
static void vbl_close(void)
{
	if (O.vfd >= 0) close(O.vfd);
	O.vfd = -1;
	O.vbl_pending = false;
	pkover_fps_lost(&O.fps);
}

static void vbl_arm(void)
{
	union drm_wait_vblank w;

	if (O.vfd < 0) {
		if (!O.crtc || !O.card[0] ||
		    (O.vfd = open(O.card, O_RDWR | O_CLOEXEC | O_NONBLOCK)) < 0) return;
		ioctl(O.vfd, DRM_IOCTL_DROP_MASTER, 0);
		pkover_fps_init(&O.fps);
	}
	if (O.vbl_pending) return;
	memset(&w, 0, sizeof w);
	w.request.type = _DRM_VBLANK_RELATIVE | _DRM_VBLANK_EVENT;
	if (O.crtc_index == 1) w.request.type |= _DRM_VBLANK_SECONDARY;
	else if (O.crtc_index > 1)
		w.request.type |= ((unsigned)O.crtc_index << _DRM_VBLANK_HIGH_CRTC_SHIFT) & _DRM_VBLANK_HIGH_CRTC_MASK;
	w.request.sequence = 1;
	if (ioctl(O.vfd, DRM_IOCTL_WAIT_VBLANK, &w) == 0) {
		O.vbl_pending = true;
	} else {
		fprintf(stderr, "portkeys: no vertical blanks to count (%s); no FPS\n", strerror(errno));
		vbl_close();
		O.crtc = 0;                  /* found again at the next borrow */
	}
}

/* The file the main loop polls for the blanks, -1 for none */
static int over_poll_fd(void)
{
	return O.vbl_pending ? O.vfd : -1;
}

/* A blank came: the framebuffer the panel shows now, counted, and the next
 * blank asked for */
static void over_vblank(void)
{
	char buf[256];
	ssize_t r;
	bool blank = false;

	while ((r = read(O.vfd, buf, sizeof buf)) > 0) {
		ssize_t i = 0;

		while (i + (ssize_t)sizeof(struct drm_event) <= r) {
			const struct drm_event *e = (const void *)(buf + i);

			if (e->length < sizeof *e) break;
			if (e->type == DRM_EVENT_VBLANK) blank = true;
			i += e->length;
		}
	}
	if (!blank) return;
	O.vbl_pending = false;
	{
		struct drm_mode_crtc c = { .crtc_id = O.crtc };

		if (ioctl(O.vfd, DRM_IOCTL_MODE_GETCRTC, &c) == 0)
			pkover_fps_blank(&O.fps, c.fb_id, (uint64_t)now_ms());
	}
	if (hud_fps()) vbl_arm();
}

/* The disc's and the line's state at `now`, and how long until either
 * changes by itself: the next half second, the next blink */
static int over_tick(long now, int lw, int lh)
{
	int wait = -1;

	if (!O.allowed) return -1;
	if (O.hud_on && now >= O.hud_next) {
		O.hud_next = now + HUD_EVERY_MS;
		hud_update(lw, lh);
	}
	if (O.hud_on) wait = (int)(O.hud_next - now);
	if (O.lowbat == 2) {
		int b = (int)(1000 - now % 1000);

		if (wait < 0 || b < wait) wait = b;
	}
	if (hud_fps() && O.crtc) vbl_arm();
	else if (O.vfd >= 0) vbl_close();
	return wait;
}

/* ---- the pill of a recording of the screen (src/recpill.h) ------------------
 *
 * While the screen is recorded, how long it has been, at the top right as over
 * a Diatom game, with how to stop it for its first moments. On the window it
 * is not in the video: the capture reads what the planes under it show.
 *
 * A recording can be hours long, and the program's display is not held for
 * hours: one that closes it, or whose script starts another, needs the master
 * (the top of this file). So with nothing else up it is borrowed to put the
 * pill on the window and let go of at once, the window left on: its frame is
 * the kernel's own and stays without the file (release). Every change after
 * that is painted into the buffer that shows, through a dma-buf of it, which
 * is no file of the display's and holds no master: nothing of the program's is
 * touched again until the pill goes, or something else came up and went.
 *
 * The window is as wide as the pill gets, clear where that is not, and its
 * right edge stays. A program that starts takes the window's frame off (SDL
 * hides its pointer): the plane is looked at with each change, on a file of
 * this process's own, and the pill put up again, later each time. */
static struct {
	bool on;                     /* one runs (rec_tick) */
	bool hidden;                 /* and its pictures are the card */
	int16_t motion;
	uint8_t share;               /* none runs, and this many watch the screen live */
	long began, ms;              /* since when, and the length that was taken from */
	recpill_look look;
	ds_theme colors;
	int under;                   /* the stats line's bottom, where they share the corner */
	bool disc;
	/* How to stop it, that it is made smaller, and that an app is not in it:
	 * BGRA, straight alpha, units */
	struct { uint32_t *px; int w, h; } words[3];
	uint32_t again;              /* when the later ones began, ms into it, 0 for not */
	int which;                   /* ...and which those are: 1 smaller, 2 not in it */
	bool told;                   /* 2 was said, once */
	bool asked;
	uint32_t *px;                /* premultiplied */
	size_t room;
	int x, y, w, h;
	unsigned gen;                /* a new one at each new drawing of it */
	/* Its buffer on the window: a dma-buf, mapped; what is in it; where */
	int buf;
	uint32_t *map, *in, *next;
	size_t size;
	pk_rect win;
	pk_window at;
	bool turned;
	/* That it is still there: a display file of our own, the window's plane
	 * and the frame it had */
	int fd;
	uint32_t plane, fb;
	int lost;                    /* how often it was not */
	long retry;
} P = { .buf = -1, .fd = -1 };
#define PILL_LOST_MOST 8         /* a program with a pointer of its own: the window is its */

static bool pill_wanted(void) { return P.on && !cursor_refused && P.lost < PILL_LOST_MOST; }

static void pill_words_gone(void)
{
	for (int i = 0; i < 3; i++) {
		free(P.words[i].px);
		P.words[i].px = NULL;
		P.words[i].w = 0;
	}
}

/* Its later words, from now on */
static void pill_again(long now, int which)
{
	P.which = which;
	P.again = now > P.began ? (uint32_t)(now - P.began) : 1;
}

/* As the recording stands: rec_tick's, at each look */
static void pill_set(bool on, bool hidden, long ms, long now)
{
	if (!on) {
		P.on = P.asked = P.told = false;
		P.share = 0;
		P.lost = 0;
		P.again = 0;
		pill_words_gone();
		return;
	}
	if (!P.on || P.share || ms != P.ms) {
		P.ms = ms;
		P.began = now - ms;
	}
	P.on = true;
	P.share = 0;
	P.hidden = hidden;
	if (hidden && !P.told) {
		P.told = true;
		pill_again(now, 2);
	}
}

/* With no recording: the pill of a screen that is shared, while somebody
 * watches it (src/sharesign.h) */
static void viewer_sound(bool join);

static sharesign port_sign;
static share_events port_events;

/* The launcher polled the sender while we waited. Adopt its current count
 * on the next frame, without another sound or a stale border highlight. */
static void pill_adopt(void)
{
	port_sign = (sharesign){ 0 };
	port_events.n = 0;
	P.motion = 0;
}

static void pill_share(long now)
{
	const sharesign prior = port_sign;
	bool tv;
	const int n = sharesign_look(&port_sign, now, &tv);
	const int motion = sharesign_motion(&port_sign, now, DS_MS_TURN);
	const int share = n ? n : tv ? RECPILL_TV : motion < 0 ? RECPILL_EXIT : 0;

	if (!prior.looked || prior.pid != port_sign.pid || !port_sign.pid || now < prior.at) {
		port_events.n = 0;
	} else if (prior.at != port_sign.at) {
		share_events_add(&port_events, prior.n, n, prior.change, port_sign.change, port_sign.events);
		const int cue = share_events_take(&port_events);

		if (cue) viewer_sound(cue > 0);
	}
	P.motion = (int16_t)motion;
	if (share == P.share) return;
	pill_set(share != 0, false, 0, now);
	P.share = (uint8_t)share;
}

/* How it looks at `now`, painted again where that is another; how long until
 * it changes. On a surface `lw` wide, whose units are pk_s. */
static int pill_paint(long now, int lw)
{
	const uint32_t ms = now > P.began ? (uint32_t)(now - P.began) : 0;
	const int theme = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);
	const bool line = O.allowed && O.hud_on && O.hw && O.st.corner == HUD_TOP_RIGHT;
	const int under = line ? O.hy + O.hh : 0;
	const bool disc = O.allowed && O.lowbat > 0;
	int wait = DS_MS_REC_BLINK / 2 - (int)(ms % (DS_MS_REC_BLINK / 2)), w, h, i;
	const int words = recpill_words_wait(ms, P.again);
	recpill_look l;
	ds_theme c;
	size_t n;

	memset(&l, 0, sizeof l);
	if (P.share) {
		l.share = P.share;
		l.motion = P.motion;
	} else {
		recpill_at(ms, &l);
		recpill_again(ms, P.again, &l);
		l.hidden = P.hidden;
	}
	if (P.share) wait = P.motion ? 16 : SHARESIGN_LOOK_MS;
	else if (!words) wait = 16;
	else if (words > 0 && words < wait) wait = words;
	if (l.open > 0 && !P.asked) {
		P.asked = true;
		for (i = 0; i < 3; i++) P.words[i].px = dtov_raw(i == 2 ? PORT_REC_HIDDEN : i ? PORT_REC_HALF : PORT_REC_WORDS, &P.words[i].w, &P.words[i].h, NULL);
	}
	i = P.again && ms >= P.again ? P.which : 0;
	if (appearance_read || themefile_read_bar(THEME_FILE, &c) != theme) c = *theme_at(theme);
	if (P.w && P.under == under && P.disc == disc && !memcmp(&l, &P.look, sizeof l) && !memcmp(&c, &P.colors, sizeof c))
		return wait;
	recpill_size(pk_s, &l, P.words[i].px ? P.words[i].w : 0, &w, &h);
	n = (size_t)w * (size_t)h;
	if (n > P.room) {
		uint32_t *more = realloc(P.px, n * sizeof *more);

		if (!more) return wait;
		P.px = more;
		P.room = n;
	}
	recpill_render(P.px, w, h, w, pk_s, &l, (const uint8_t *)P.words[i].px, P.words[i].px ? P.words[i].w : 0,
	               P.words[i].px ? P.words[i].h : 0, &c);
	premultiply(P.px, n);
	recpill_place(pk_s, w, lw, under, disc, &P.x, &P.y);
	P.w = w;
	P.h = h;
	P.look = l;
	P.colors = c;
	P.under = under;
	P.disc = disc;
	P.gen++;
	return wait;
}

/* G's buffer `handle` on the cursor window as `w` has it: below zero, and
 * errno, for refused */
static int cursor_put(const pk_window *w, uint32_t handle)
{
	struct drm_mode_cursor c = { .flags = DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE, .crtc_id = G.crtc,
	                             .x = w->x, .y = w->y, .width = (uint32_t)w->bw, .height = (uint32_t)w->bh,
	                             .handle = handle };

	return ioctl(G.fd, DRM_IOCTL_MODE_CURSOR, &c);
}

/* The buffer on the window let go of here; the window keeps it while it shows */
static void pill_unmap(void)
{
	if (P.map) munmap(P.map, P.size);
	if (P.buf >= 0) close(P.buf);
	free(P.in);
	free(P.next);
	P.map = P.in = P.next = NULL;
	P.buf = -1;
}

/* The pill as it is now into the buffer that shows: only what is another in
 * it, a digit or the dot. False for one that has no room there. */
static bool pill_touch(void)
{
	static uint32_t scratch[(DS_REC_WORDS + 256) * 2 * DS_REC_PILL * 2];
	struct dma_buf_sync sy = { DMA_BUF_SYNC_START | DMA_BUF_SYNC_RW };
	pk_scene sc;
	size_t n, i;

	if (!P.map || P.x < P.win.x || P.x + P.w != P.win.x + P.win.w || P.y != P.win.y || P.h != P.win.h) return false;
	memset(&sc, 0, sizeof sc);
	sc.layer[PK_LAYER_REC] = (pk_layer){ P.px, P.x, P.y, P.w, P.h };
	if ((size_t)P.win.w * (size_t)P.win.h > sizeof scratch / sizeof scratch[0]) return false;
	pkover_render(&sc, P.win, P.at, P.turned, P.next, scratch);
	n = (size_t)P.at.bw * (size_t)P.at.bh;
	ioctl(P.buf, DMA_BUF_IOCTL_SYNC, &sy);
	for (i = 0; i < n; i++)
		if (P.next[i] != P.in[i]) P.map[i] = P.in[i] = P.next[i];
	/* The capture gives a share no picture without it (src/recplane.h) */
	recplane_mark_put(P.map, P.size, n * 4, recpill_live(P.share), P.at.bw, P.at.bh);
	sy.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_RW;
	ioctl(P.buf, DMA_BUF_IOCTL_SYNC, &sy);
	return true;
}

/* The window's plane on the CRTC, as the kernel names it: the one whose type
 * is a cursor's. 0 for not found. */
static uint32_t pill_plane(uint32_t crtc_bit)
{
	struct drm_mode_get_plane_res res = { 0 };
	uint32_t ids[32];

	res.plane_id_ptr = (uintptr_t)ids;
	res.count_planes = 32;
	if (ioctl(P.fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &res) < 0) return 0;
	for (uint32_t i = 0; i < res.count_planes && i < 32; i++) {
		uint32_t prop[32];
		uint64_t val[32];
		struct drm_mode_get_plane p = { .plane_id = ids[i] };
		struct drm_mode_obj_get_properties o = { .props_ptr = (uintptr_t)prop, .prop_values_ptr = (uintptr_t)val,
		                                         .count_props = 32, .obj_id = ids[i], .obj_type = DRM_MODE_OBJECT_PLANE };

		if (ioctl(P.fd, DRM_IOCTL_MODE_GETPLANE, &p) < 0 || !(p.possible_crtcs & crtc_bit) ||
		    ioctl(P.fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &o) < 0)
			continue;
		for (uint32_t k = 0; k < o.count_props && k < 32; k++) {
			struct drm_mode_get_property q = { .prop_id = prop[k] };

			/* DRM_PLANE_TYPE_CURSOR */
			if (val[k] == 2 && ioctl(P.fd, DRM_IOCTL_MODE_GETPROPERTY, &q) == 0 && !strcmp(q.name, "type"))
				return ids[i];
		}
	}
	return 0;
}

static uint32_t pill_frame(void)
{
	struct drm_mode_get_plane p = { .plane_id = P.plane };

	return P.plane && ioctl(P.fd, DRM_IOCTL_MODE_GETPLANE, &p) == 0 ? p.fb_id : 0;
}

/* Which frame it is on the window's plane, just put up. The program is the
 * master now, so this file is not and never keeps it from being. */
static void pill_remember(uint32_t crtc_bit)
{
	if (P.fd < 0 && (P.fd = open(G.card[0] ? G.card : CARD, O_RDWR | O_CLOEXEC)) >= 0) {
		struct drm_set_client_cap all = { DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1 };

		ioctl(P.fd, DRM_IOCTL_DROP_MASTER, 0);
		ioctl(P.fd, DRM_IOCTL_SET_CLIENT_CAP, &all);
	}
	if (P.fd >= 0 && !P.plane) P.plane = pill_plane(crtc_bit);
	P.fb = pill_frame();
}

/* Let go of the program's display, whatever is on the window left there */
static void pill_let_go(void)
{
	buffers_gone();
	close(G.fd);
	if (G.pidfd >= 0) close(G.pidfd);
	memset(&G, 0, sizeof G);
	G.fd = G.pidfd = -1;
}

/* Onto the window, in a buffer of its own: the program's display borrowed for
 * that and let go of. False for not now. */
static bool pill_up(long now)
{
	struct drm_prime_handle ph = { .flags = DRM_CLOEXEC | DRM_RDWR };
	recpill_look longest = { .secs = 9 * 3600 + 59 * 60 + 59 };
	int w, h;
	size_t n;

	pill_unmap();
	if (G.fd >= 0 ? !held() : !master_copy()) return false;
	buffers_gone();
	pill_paint(now, pk_lw);
	recpill_size(pk_s, &longest, 0, &w, &h);
	if (w < P.w) w = P.w;
	/* Room for the second words while they can still come, so that they need
	 * no other window */
	if (P.look.open > 0 && P.words[1].px) {
		recpill_look second = P.look;
		int w2;

		second.open = 1;
		recpill_size(pk_s, &second, P.words[1].w, &w2, &h);
		if (w < w2) w = w2;
	}
	P.win = (pk_rect){ P.x + P.w - w, P.y, w, P.h };
	P.turned = G.ph > G.pw;
	P.at = pkover_window(P.win, P.turned, G.ph);
	n = (size_t)P.at.bw * (size_t)P.at.bh;
	if (!buffers_make(n * 4 + sizeof(recplane_mark), 1)) goto no;
	P.size = G.size;
	ph.handle = G.handle[0];
	if (ioctl(G.fd, DRM_IOCTL_PRIME_HANDLE_TO_FD, &ph) < 0) goto no;
	P.buf = ph.fd;
	P.map = mmap(NULL, P.size, PROT_READ | PROT_WRITE, MAP_SHARED, P.buf, 0);
	if (P.map == MAP_FAILED) P.map = NULL;
	P.in = calloc(n, 4);
	P.next = calloc(n, 4);
	if (!P.map || !P.in || !P.next || !pill_touch()) goto no;
	if (cursor_put(&P.at, G.handle[0]) < 0) goto no;
	memset(&S, 0, sizeof S);
	S.on = S.own = true;
	S.rec = P.gen;
	pill_remember(1u << G.crtc_index);
	fprintf(stderr, "portkeys: the recording's pill over pid %d\n", G.pid);
	pill_let_go();
	return true;
no:
	fprintf(stderr, "portkeys: the recording's pill did not go up (%s)\n", strerror(errno));
	/* No cursor window, or a buffer it cannot take or share: not asked again
	 * for this recording. Any other time is tried again */
	if (errno == ENXIO || errno == EINVAL || errno == ENOSYS) P.lost = PILL_LOST_MOST;
	pill_unmap();
	release(false);
	return false;
}

/* A copy taken for one thing alone (a frame read, the gamma table) let go of,
 * and what is on the window left where it is */
static void let_go_after(void)
{
	if (!pkdev_layer && S.on && pill_wanted()) pill_let_go();
	else release(false);
}

static bool layer_put(const osdbar_look *look, float a, float rise, bool disc);

/* The pill with nothing else up, or its window taken down as the recording
 * has ended: how long until there is more to do, -1 for nothing */
static int pill_alone(long now)
{
	int wait = -1;

	if (S.own && P.plane && pill_frame() != P.fb) {
		/* Not there any more: a program that started, or one's pointer */
		memset(&S, 0, sizeof S);
		P.retry = now + (P.lost < 5 ? 1000L << P.lost : 30000);
		if (++P.lost == PILL_LOST_MOST)
			fprintf(stderr, "portkeys: the program shows a pointer of its own; no pill over it\n");
	}
	if (!pill_wanted()) {
		/* What is left of it: on the window until a master takes it down,
		 * and asked again until there is one to do it with */
		if (S.on && !pkdev_layer && G.fd < 0) {
			if (now < P.retry) return (int)(P.retry - now);
			if (!master_copy()) {
				P.retry = now + 1000;
				return 1000;
			}
		}
		if (S.on || G.fd >= 0) release(false);
		pill_unmap();
		if (P.fd >= 0) close(P.fd);
		P.fd = -1;
		P.plane = 0;
		return -1;
	}
	if (pk_s > 0) wait = pill_paint(now, pk_lw);
	if (pkdev_layer) {
		if (!lay_ok) return -1;
		if (S.on && S.rec == P.gen && !S.bar && !S.note && !S.disc && !S.hud) return wait;
		if (!layer_put(NULL, 0, 0, false)) return 1000;
		memset(&S, 0, sizeof S);
		S.on = true;
		S.rec = P.gen;
		return wait;
	}
	if (S.own && (S.rec == P.gen || pill_touch())) {
		S.rec = P.gen;
		if (G.fd >= 0) pill_let_go();
		return wait;
	}
	if (G.fd < 0 && now < P.retry) return (int)(P.retry - now);
	if (!pill_up(now)) {
		const long w = last_find < 0 ? pk_looks_wait(&LOOKS, now) : -1;

		P.retry = now + (w >= 0 ? (w < 10 ? 10 : w) : 1000);
		return (int)(P.retry - now);
	}
	return pill_paint(now, pk_lw);
}

/* Everything up, as one scene on the landscape surface lw x lh
 * (tools/pkover.h): the line, a recording's pill, the notice, the bar at `a` and `rise` when
 * `look` is given, the disc. The same scene for the cursor window and for a
 * layer of its own. */
static void scene_fill(pk_scene *sc, int lw, int lh, const osdbar_look *look, float a, float rise,
                       bool disc)
{
	static uint32_t flat[OSDBAR_W * OSDBAR_H];

	memset(sc, 0, sizeof *sc);
	sc->lw = lw;
	sc->lh = lh;
	if (O.allowed && O.hud_on && O.hw) {
		const int floor_y = recpill_floor(pk_s);
		const bool below = O.st.corner == HUD_TOP_RIGHT && pill_wanted() && P.w;

		sc->layer[PK_LAYER_HUD] = (pk_layer){ hud_px, O.hx, below && O.hy < floor_y ? floor_y : O.hy, O.hw, O.hh };
	}
	if (pill_wanted() && P.w) sc->layer[PK_LAYER_REC] = (pk_layer){ P.px, P.x, P.y, P.w, P.h };
	if (N.live) {
		const uint32_t *px = N.own ? N.own : N.px[N.theme];
		int nw = N.own ? N.own_w : N.w[N.theme], nh = N.own ? N.own_h : N.h[N.theme];

		if (px) sc->layer[PK_LAYER_NOTICE] = (pk_layer){ px, toast_place_x(lw, nw),
		                                                 toast_place_y(pk_s, look && a > 0), nw, nh };
	}
	if (look && a > 0) {
		/* In the theme bar_show resolved at the last press, the one the
		 * shelf would be in at that minute, so over a port the bar is the
		 * shelf's */
		osdbar_render_look(flat, bw, bh, bw, pk_s, B.theme, look, a, true);
		sc->layer[PK_LAYER_BAR] = (pk_layer){ flat, (int)(OSDBAR_X_ON(pk_canvas.w) * pk_s + 0.5f),
		                                      (int)((OSDBAR_Y - rise) * pk_s + 0.5f), bw, bh };
	}
	sc->disc = disc;
}

/* The scene as one frame on a layer of its own (pkdev_layer): made in this
 * process's memory as for the cursor window, then into a buffer of the
 * layer's not on the panel and switched to (tools/pklayer.h). False when it
 * did not go up. */
static bool layer_put(const osdbar_look *look, float a, float rise, bool disc)
{
	static uint32_t *out, *scratch;
	static size_t room;
	int lw, lh;
	pk_scene sc;
	pk_window w;

	pklayer_landscape(&LP, &lw, &lh);
	if (!out) {
		/* The largest window, the surface's and a margin, padded to 16 */
		room = (size_t)(lw + 80) * (size_t)(lh + 80);
		out = malloc(room * 4);
		scratch = malloc(room * 4);
		if (!out || !scratch) {
			free(out);
			free(scratch);
			out = scratch = NULL;
			return false;
		}
	}
	scene_fill(&sc, lw, lh, look, a, rise, disc);
	/* The capture gives a share no picture without it (src/sunxi_layer.h) */
	return pklayer_put(pkdev_layer, &LP, &sc, out, room, scratch, room, &w, sc.layer[PK_LAYER_REC].px && recpill_live(P.share));
}

/* Everything up into one frame on the cursor window (tools/pkover.h), or on
 * a layer of its own: scene_fill's. False when it did not go up (and then the
 * copy may have been let go of). */
static bool scene_put(const osdbar_look *look, float a, float rise, bool disc)
{
	static uint32_t *scratch;
	const bool turned = G.ph > G.pw;
	const int lw = turned ? G.ph : G.pw, lh = turned ? G.pw : G.ph;
	int next = G.cur ^ 1;
	pk_scene sc;
	pk_rect u;
	pk_window w;

	if (pkdev_layer) return layer_put(look, a, rise, disc);
	if (!scratch && !(scratch = malloc((size_t)(lw + 64) * (lh + 64) * 4))) return false;
	scene_fill(&sc, lw, lh, look, a, rise, disc);
	u = pkover_union(&sc);
	if (!u.w) return false;
	if (u.w > lw + 64 || u.h > lh + 64) return false;
	w = pkover_window(u, turned, G.ph);
	if ((size_t)w.bw * 4 * w.bh > G.size && sc.layer[PK_LAYER_REC].px) {
		/* A recording begun with the bar up, whose buffers were made
		 * without its pill: that waits for the bar to go */
		sc.layer[PK_LAYER_REC].px = NULL;
		u = pkover_union(&sc);
		if (!u.w) return false;
		w = pkover_window(u, turned, G.ph);
	}
	if ((size_t)w.bw * 4 * w.bh > G.size) {
		fprintf(stderr, "portkeys: a frame of %dx%d is more than the buffers hold\n", w.bw, w.bh);
		return false;
	}
	pkover_render(&sc, u, w, turned, G.map[next], scratch);
	recplane_mark_put(G.map[next], G.size, (size_t)w.bw * 4 * w.bh, sc.layer[PK_LAYER_REC].px && recpill_live(P.share), w.bw, w.bh);
	if (cursor_put(&w, G.handle[next]) < 0) {
		/* Not master now (EACCES): the copy goes. No cursor window
		 * (ENXIO), or one that will not take this buffer (EINVAL): the
		 * bar alone on an overlay plane for the rest of this show (put).
		 * Anything else is this frame's, tried again at the next. */
		if (errno == EACCES) {
			release(false);
			return false;
		}
		if (errno != ENXIO && errno != EINVAL) return false;
		fprintf(stderr, "portkeys: no cursor window (%s), the bar alone on an overlay plane\n",
		        strerror(errno));
		G.cursor = false;
		cursor_refused = true;
		if (!overlay_setup()) {
			fprintf(stderr, "portkeys: no overlay plane either; no bar\n");
			release(false);
		}
		return false;
	}
	G.cur = next;
	return true;
}

/* One frame of everything's life, if it changed; how long until the next.
 * While the bar slides or fades that is a refresh, 16 ms, and a frame the
 * window did not take is tried again at the next. Every frame first asks
 * whether the copy is still the port's file and still the master. When the
 * last thing up has gone, the window off and the copy let go of: the next
 * press borrows it again, and the disc or the line a second later at most.
 * Turning the window off and on again is an ordinary commit at each end of a
 * show, where a window kept on with nothing in it would have cost none after
 * the first; but a copy kept between shows keeps the port's master with it
 * (see the top of this file), which only the disc and the line over your
 * PICO-8 do (a recording's pill borrows it to go up and lets go of it: pill_up). On a layer of its own (pkdev_layer) the same frames go on the
 * layer, which is turned off as the last thing up goes, and nothing is
 * borrowed or let go of. */
static int bar_tick_now(void);

/* The window empty, or the layer off: the frame of ours on the panel gone */
static void window_off(void)
{
	struct drm_mode_cursor c = { .flags = DRM_MODE_CURSOR_BO, .crtc_id = G.crtc };

	if (pkdev_layer) pkdev_layer->hide();
	else ioctl(G.fd, DRM_IOCTL_MODE_CURSOR, &c);
}

/* bar_tick_now, and a press's bar waiting for the port's display (PEND) */
static int bar_tick(void)
{
	long now = now_ms();
	int w;

	if (PEND.on && now >= PEND.at) {
		if (now >= PEND.until) {
			PEND.on = false;
		} else {
			const int kind = PEND.kind;

			bar_show(kind, PEND.level, PEND.max);
			if (kind == OSDBAR_BRIGHT && held()) port_gamma();
		}
	}
	w = bar_tick_now();
	if (PEND.on) {
		const long pw = PEND.at > now_ms() ? PEND.at - now_ms() : 1;

		if (w < 0 || pw < w) w = (int)pw;
	}
	return w;
}

static int bar_tick_now(void)
{
	long now = now_ms();
	float a = 0, rise = 0;
	bool alive = false, disc, changed;
	osdbar_look look;
	int wait = -1, ow, pill = -1, lw = pk_lw, lh = pk_lh;

	memset(&look, 0, sizeof look);
	heat_check(now);
	if (N.live && now >= N.until) N.live = false;
	if (G.fd >= 0) {
		lw = G.ph > G.pw ? G.ph : G.pw;
		lh = G.ph > G.pw ? G.pw : G.ph;
	}
	ow = over_tick(now, lw, lh);
	disc = O.allowed && pkover_disc_on(O.lowbat, (uint64_t)now);
	if (!B.live && !N.live && !notice_due() && !over_wanted()) return pill_alone(now);
	if (pkdev_layer) {
		/* A layer of its own, opened as portkeys started (layer_start):
		 * nothing to borrow, and nothing to show on without it */
		if (!lay_ok) {
			/* Notices with no display to go on, ever: let go */
			N.live = false;
			BN.due = EN.due = false;
			return -1;
		}
	} else if (G.fd < 0) {
		/* The bar borrows at its press (bar_show); the notice, the disc
		 * and the line here */
		if (!N.live && now < O.retry) return (int)(O.retry - now);
		if (!borrow()) {
			/* A display file not settled yet: looked at again as it
			 * settles, PK_SETTLE_MS on, and copied only then. The
			 * battery's notice waits for it (BN); a heat notice
			 * with no display to go on is let go. */
			const long w = last_find < 0 ? pk_looks_wait(&LOOKS, now) : -1;

			N.live = false;
			O.retry = now + (w >= 0 ? (w < 10 ? 10 : w) : 1000);
			return over_wanted() || notice_due() ? (int)(O.retry - now) : -1;
		}
	} else if (!held()) {
		O.retry = now + 1000;
		return over_wanted() || N.live || notice_due() ? 200 : -1;
	}
	/* The display is the program's and ours: the battery's notice up */
	if (BN.due) batt_save_up();
	else if (EN.due) screenshare_stopped_up();
	if (pill_wanted()) pill = pill_paint(now, pk_lw);
	if (B.live) {
		alive = osdbar_envelope((uint32_t)(now - B.shown), (uint32_t)(now - B.changed), &a, &rise);
		if (!alive) a = 0, rise = 0;
		bar_look(&look, now);
	}
	if (!pkdev_layer && !G.cursor) {
		/* The overlay plane's fallback: the bar alone, as before the
		 * window held more; a notice has nowhere to go */
		N.live = false;
		if (B.live && (a != B.drawn_a || rise != B.drawn_rise || memcmp(&look, &B.drawn, sizeof look) ||
		               B.theme != B.drawn_theme)) {
			if (!put(&look, a, rise) && alive) return G.fd < 0 ? -1 : 16;
			B.drawn_a = a;
			B.drawn_rise = rise;
			B.drawn = look;
			B.drawn_theme = B.theme;
		}
	} else {
		const uint32_t *note = N.live ? (N.own ? N.own : N.px[N.theme]) : NULL;
		bool bar = B.live && a > 0;

		changed = !S.on || bar != S.bar || note != S.note || disc != S.disc ||
		          (O.hud_on && O.hw ? O.gen : 0) != S.hud || (pill_wanted() ? P.gen : 0) != S.rec;
		if (bar && !changed)
			changed = a != S.a || rise != S.rise || memcmp(&look, &S.look, sizeof look) || B.theme != S.theme;
		if (changed) {
			if (!bar && !note && !disc && !(O.hud_on && O.hw) && !pill_wanted()) {
				/* Nothing to show this frame (the line has nothing to
				 * say yet, the disc blinks off): the window empty */
				if (S.on) window_off();
				S.on = false;
			} else if (scene_put(B.live ? &look : NULL, a, rise, disc)) {
				S.on = true;
				S.own = false;
			} else if (!pkdev_layer && G.fd < 0) {
				return -1;
			} else if (alive) {
				return 16;
			}
			S.bar = bar;
			S.a = a;
			S.rise = rise;
			S.look = look;
			S.theme = B.theme;
			S.note = note;
			S.disc = disc;
			S.hud = O.hud_on && O.hw ? O.gen : 0;
			S.rec = pill_wanted() ? P.gen : 0;
		}
	}
	if (B.live && !alive) {
		bar_gone();
		B.live = false;
		/* The others go on; nothing else up, and the window goes off now */
		if (!N.live && !over_wanted() && !pill_wanted()) {
			release(false);
			return -1;
		}
		return 0;
	}
	if (B.live) {
		/* The boost charging, opening, filling or folding, or VOL+ held on
		 * the top while its hold charges: every frame until it stops, as
		 * the launcher draws it (plat_osd_until) */
		if (B.kind != OSDBAR_POWER && pk_boost_moving(&BO, (uint32_t)now)) return 16;
		/* MENU's check coming in, Home's house going solid: every frame of it */
		if ((B.kind == OSDBAR_MENU || B.kind == OSDBAR_HOME) && bar_done_at && now - bar_done_at < DS_MS_QUICK)
			return 16;
		{
			uint32_t bw_ = osdbar_next_change((uint32_t)(now - B.shown), (uint32_t)(now - B.changed));

			wait = bw_ ? (int)bw_ : 16;
		}
	}
	if (N.live && (wait < 0 || N.until - now < wait)) wait = (int)(N.until - now);
	if (ow >= 0 && (wait < 0 || ow < wait)) wait = ow;
	if (pill >= 0 && (wait < 0 || pill < wait)) wait = pill;
	return wait;
}

/* ---- the overlay on a layer of its own -----------------------------------------
 *
 * Where the display has a layer of its own for the overlay (pkdev_layer,
 * tools/pklayer.h: the A133's display engine on the Brick, the Brick Pro and
 * the Smart Pro), there is no master to borrow: the engine's layer above
 * fb0's is nobody's, so the bar, the notices, the disc and the line go on
 * it without waiting for the port's display to settle and without a copy of
 * anything of the port's. The same frames as on the cursor window
 * (scene_fill), at the launcher's units on the engine's panel (panel_fit),
 * turned where fb0 is turned. Opened as portkeys starts, which also turns
 * off a frame a portkeys killed with the layer up left there; the layer off
 * when the last thing up goes (release); closed as portkeys ends. */
static void layer_start(void)
{
	int lw, lh;

	if (!pkdev_layer || !(lay_ok = pkdev_layer->open(&LP))) return;
	pklayer_landscape(&LP, &lw, &lh);
	panel_fit(lw, lh);
}

/* As portkeys ends (TERM from launch.sh as the port ends, no keys left):
 * the layer off and given back, so no frame of ours stays on the panel after
 * this process. One killed with the layer up leaves it to the next portkeys
 * and to the launcher, each of which turns it off as it starts
 * (src/device/brick.c). */
static void overlay_end(void)
{
	if (lay_ok) pkdev_layer->close();
	lay_ok = false;
}

/* ---- the keys ---------------------------------------------------------------- */

/* The display's gamma table for the rung and the Screen Colors
 * (src/panelgamma.h): the two under the backlight's floor are the table's,
 * 9/17 and 13/17 of the floor's light.
 * Set on the port's display, borrowed for the bar just shown - a master's
 * ioctl, as the bar's are. The launcher set it before the port started and
 * sets it again when it comes back; this is for the steps in between. */
/* Night Mode as the launcher left it (src/nightmode.h): its warmth and
 * nights, read at the start and at each step, and the warmth the table has
 * (night_on): the clock is looked at once a second (night_tick) */
static panelgamma_night night;
static int night_on;
static time_t night_looked;

/* As the launcher left it, its table on the panel: before the port, and after
 * the menu over it, whose Quick Settings turns it on and off */
static void night_again(void)
{
	panelgamma_color c;

	panelgamma_screen_read(PANELGAMMA_COLOR_FILE, &c, &night);
	night_looked = time(NULL);
	night_on = panelgamma_night_at(&night, (long long)night_looked);
}

static void port_gamma(void)
{
	int raw = pkdev_brightness_raw(L.bright), n;
	panelgamma_color c;

	if (!held()) {
		fprintf(stderr, "portkeys: no display borrowed; the gamma table for brightness %d "
		        "waits for the launcher\n", raw);
		return;
	}
	/* With the player's Screen Colors and Night Mode, as the launcher left
	 * them, and the brightness boost's lift, which is this one's (pkkeys.h) */
	panelgamma_screen_read(PANELGAMMA_COLOR_FILE, &c, &night);
	c.night = night_on = panelgamma_night_at(&night, (long long)time(NULL));
	c.lift = pk_boost_lift(&BO);
	n = panelgamma_apply_color(G.fd, raw, &c);
	if (n > 0)
		fprintf(stderr, "portkeys: the display's gamma table set for brightness %d, lift %d\n", raw,
		        c.lift);
	else if (n < 0)
		fprintf(stderr, "portkeys: could not set the display's gamma table for brightness %d\n",
		        raw);
}

/* Night Mode's hour over the port, once a second: the table for the rung,
 * the Screen Colors and the warmth due now, at once when that warmth is not
 * the one on (one blink, no fade). On the port's display, borrowed for the
 * bar if it is up, else a master's copy taken for the load and let go. */
static void night_tick(void)
{
	time_t now = time(NULL);
	panelgamma_color c;
	bool borrowed;
	int w, n;

	if (now == night_looked) return;
	night_looked = now;
	w = panelgamma_night_at(&night, (long long)now);
	if (w == night_on) return;
	night_on = w;
	borrowed = held();
	if (!borrowed && !master_copy()) {
		fprintf(stderr, "portkeys: Night Mode %s, but no display to load the table on\n",
		        w ? "on" : "off");
		return;
	}
	panelgamma_color_read(PANELGAMMA_COLOR_FILE, &c);
	c.night = w;
	c.lift = pk_boost_lift(&BO);
	n = panelgamma_apply_color(G.fd, pkdev_brightness_raw(L.bright), &c);
	fprintf(stderr, "portkeys: Night Mode %s%s\n", w ? "on" : "off",
	        n < 0 ? ": could not set the display's gamma table" : "");
	if (!borrowed) let_go_after();
}

/* Milliseconds to Night Mode's next change, or -1 when none is due */
static int night_wait(void)
{
	long long now = (long long)time(NULL), next = panelgamma_night_next(&night, now);

	if (!next) return -1;
	return next - now > 3600 ? 3600 * 1000 : (int)(next - now) * 1000 + 50;
}

/* The brightness boost kept from before, on the display as portkeys starts.
 * The launcher left its table with the lift as it handed over, so this is for
 * a display that lost it meanwhile; it is left alone when it holds what is
 * wanted. On a master's copy taken for the load and let go, as night_tick's;
 * with no program on the display yet, the next step loads it. */
static void lift_start(void)
{
	panelgamma_color c;
	int n;

	if (!pk_boost_lift(&BO)) return;
	if (!master_copy()) {
		fprintf(stderr, "portkeys: no display yet for the brightness boost's lift %d; the next step "
		        "loads it\n", pk_boost_lift(&BO));
		return;
	}
	panelgamma_color_read(PANELGAMMA_COLOR_FILE, &c);
	c.night = night_on;
	c.lift = pk_boost_lift(&BO);
	n = panelgamma_apply_color(G.fd, pkdev_brightness_raw(L.bright), &c);
	fprintf(stderr, "portkeys: the brightness boost's lift %d%s\n", c.lift,
	        n < 0 ? ": could not set the display's gamma table" : n ? ", loaded" : ", already on");
	release(false);
}

/* The boost's buzz as it opens (tools/pkkeys.h's pk_buzz_pct), on the
 * joypad's motor, as the launcher gives it (plat_rumble_buzz,
 * src/device/pixel2.c): the motor is the joypad's force feedback (PWM0, the
 * joypad driver's), so the joypad's node, found by its FF_RUMBLE as portkeys
 * starts (buzz_node), is opened again to write at the first buzz and kept.
 * The effect is this file's alone: a port's own rumble (SDL's, on its own
 * file) plays beside it. The joypad held over your PICO-8 (EVIOCGRAB) still
 * takes it: a grab keeps the joypad's events from other readers, not writes
 * to it, as px2-input's injected presses show. ff-memless ends it after
 * PK_BUZZ_MS and tells the driver 0, whatever portkeys does next. Before
 * this, a boost opened over a port gave no buzz at all. A screenshot over
 * your PICO-8 buzzes the same way (shot_feel). */
static char buzz_node[300];   /* as the scan's path */
static int buzz_fd = -1, buzz_id = -1;
static bool buzz_failed;

/* The effect given to the kernel and played: `ms` at `pct` of full
 * strength. NULL, or why not. */
static const char *ff_run(int pct, int ms)
{
	struct ff_effect e;
	struct input_event ev;

	if (buzz_fd < 0 && buzz_node[0]) buzz_fd = open(buzz_node, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (buzz_fd < 0) return buzz_node[0] ? strerror(errno) : "no joypad with a motor was found";
	memset(&e, 0, sizeof e);
	e.type = FF_RUMBLE;
	e.id = (int16_t)buzz_id;
	/* The driver runs the motor from the strong one; both, as SDL sends */
	e.u.rumble.strong_magnitude = pk_buzz_strength(pct);
	e.u.rumble.weak_magnitude = pk_buzz_strength(pct);
	e.replay.length = (uint16_t)ms;
	if (ioctl(buzz_fd, EVIOCSFF, &e) < 0) {
		buzz_id = -1;
		return strerror(errno);
	}
	buzz_id = e.id;
	/* Played after every upload: an upload over a playing effect takes it
	 * off the kernel's playing list until its timer plays it again, and a
	 * stop in that gap never reaches the driver (diatom/port/rumble_evdev.c
	 * has the whole of it) */
	memset(&ev, 0, sizeof ev);
	ev.type = EV_FF;
	ev.code = (uint16_t)buzz_id;
	ev.value = 1;
	return write(buzz_fd, &ev, sizeof ev) == (ssize_t)sizeof ev ? NULL : strerror(errno);
}

/* The effect stopped, before its length is over */
static void ff_stop(void)
{
	struct input_event ev;

	if (buzz_fd < 0 || buzz_id < 0) return;
	memset(&ev, 0, sizeof ev);
	ev.type = EV_FF;
	ev.code = (uint16_t)buzz_id;
	if (write(buzz_fd, &ev, sizeof ev) != (ssize_t)sizeof ev) {}
}

/* One buzz, PK_BUZZ_MS at `pct` of full strength; `what` for the log */
static void buzz(int pct, const char *what)
{
	const char *why;

	if (pct <= 0) return;      /* Rumble Off: nothing to feel */
	why = ff_run(pct, PK_BUZZ_MS);
	if (!why)
		fprintf(stderr, "portkeys: the %s's buzz, %d ms at %d%%\n", what, PK_BUZZ_MS, pct);
	else if (!buzz_failed)
		fprintf(stderr, "portkeys: no buzz for the %s (%s): %s\n", what, buzz_node[0] ? buzz_node : "-", why);
	buzz_failed = buzz_failed || why;
}

/* The motor for an app (rumble_tick, below; tools/pkrumble.h): `ms` at
 * `pct` of its full strength, and off. The same motor the buzz above runs,
 * the same way: the input device that says it rumbles, the joypad or a
 * vibrator of its own, with the kernel ending the effect at its length
 * whatever becomes of this process. Where the handheld's motor is no input
 * device, its device file's own way to run it (tools/pkdev.h's
 * pkdev_app_motor). False, said once, where there is none or it refused. */
static bool motor_said;

static bool motor_run(int pct, int ms)
{
	const char *why;

	if (buzz_node[0]) why = ff_run(pct, ms);
	else if (pkdev_app_motor) why = pkdev_app_motor->run(pct, ms) ? NULL : "the handheld's own motor could not be run";
	else why = "no motor was found";
	if (why && !motor_said) fprintf(stderr, "portkeys: no motor for the app (%s): %s\n", buzz_node[0] ? buzz_node : "-", why);
	motor_said = motor_said || why;
	return !why;
}

static void motor_stop(void)
{
	if (buzz_node[0]) ff_stop();
	else if (pkdev_app_motor) pkdev_app_motor->stop();
}

/* The pipe an app writes its wishes for the motor into (--rumble, from
 * launch.sh's run_app, which made it for this run; src/zyrun.h, "The
 * motor"), opened to read and without waiting for a writer: the app comes
 * later, or never, if it was not allowed the motor. -1, said, where it is
 * not there or is no pipe. */
static const char *rumble_path;

static int rumble_open(void)
{
	struct stat st;
	int fd;

	if (!rumble_path) return -1;
	if ((fd = open(rumble_path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) {
		fprintf(stderr, "portkeys: the app's motor: %s: %s\n", rumble_path, strerror(errno));
		return -1;
	}
	if (fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) {
		fprintf(stderr, "portkeys: the app's motor: %s is no pipe\n", rumble_path);
		close(fd);
		return -1;
	}
	return fd;
}

/* The pipe opened anew after its writer closed it, `was` let go of: a pipe
 * whose last writer left says so at every look until it is opened again.
 * The new one first, so no moment has the pipe without a reader. */
static int rumble_again(int was)
{
	int fd = rumble_open();

	if (was >= 0) close(was);
	return fd;
}

/* zyapp's word on the motor for the app that has the pipe: a file beside the
 * pipe (src/zyrun.h, ZYRUN_MOTOR_FILE) that holds the one word. No file, a
 * file that cannot be read, a link, or anything in it but that word: no. */
static bool rumble_motor_word(void)
{
	char path[512], word[16];
	const char *slash;
	ssize_t n;
	int fd;

	if (!rumble_path || !(slash = strrchr(rumble_path, '/')) ||
	    snprintf(path, sizeof path, "%.*s/" ZYRUN_MOTOR_FILE, (int)(slash - rumble_path), rumble_path) >= (int)sizeof path)
		return false;
	if ((fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)) < 0) return false;
	n = read(fd, word, sizeof word - 1);
	close(fd);
	if (n <= 0) return false;
	word[n] = '\0';
	if (word[n - 1] == '\n') word[n - 1] = '\0';
	return pk_line_motor_word(word);
}

/* The pipe an app writes its signs for the LEDs into (--lights, from
 * launch.sh's run_app; src/zyrun.h, "The LEDs"), opened as the motor's is */
static const char *lights_path;

static int lights_open(void)
{
	struct stat st;
	int fd;

	if (!lights_path) return -1;
	if ((fd = open(lights_path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) {
		fprintf(stderr, "portkeys: the app's LEDs: %s: %s\n", lights_path, strerror(errno));
		return -1;
	}
	if (fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) {
		fprintf(stderr, "portkeys: the app's LEDs: %s is no pipe\n", lights_path);
		close(fd);
		return -1;
	}
	return fd;
}

/* Opened anew after its writer closed it, the new one first */
static int lights_again(int was)
{
	int fd = lights_open();

	if (was >= 0) close(was);
	return fd;
}

/* A sign of the app's handed to the system's LED program, as the
 * launcher's own are (src/sidelights.h) */
static void lights_say(const char *line)
{
	side_lights_say_to(SIDE_LIGHTS_FIFO, line);
}

/* MENU > Sound > Rumble's share, as the launcher's own buzz goes by it */
static int rumble_level(void)
{
	return pk_rumble_pct(db);
}

/* The motor's tap at a level's top and as a boost opens (src/boost.h's
 * boost_tap, pkkeys.h's pk_buzz_pct) */
static void boost_buzz(int did)
{
	buzz(pk_buzz_pct(db, did), (did & BOOST_OPENED) ? "boost" : "top");
}

/* The volume's pop, UI Sounds' move of every voice, read as portkeys starts
 * (pops_load) so a step reads no card; and each step's, in the port's own
 * sound (pkkeys.h's pk_pop): the voice read at the step, as the in-game menu
 * can change it, at the level it reached with the boost's gain */
static int16_t *viewer_pcm[DS_VOICES][2];
static int viewer_frames[DS_VOICES][2];
static int16_t *pop_pcm[DS_VOICES];
static int pop_frames[DS_VOICES], pop_peak[DS_VOICES];

static void pops_load(void)
{
	char dir[600], path[700];
	ssize_t len = readlink("/proc/self/exe", dir, sizeof dir - 16);
	char *slash = len > 0 ? (dir[len] = '\0', strrchr(dir, '/')) : NULL;
	int v, i, n = 0;

	if (!slash) return;
	*slash = '\0';
	for (v = 0; v < DS_VOICES; v++) {
		size_t sz;
		char *buf;

		for (int j = 0; j < 2; j++) {
			const ds_sound cue = j ? DS_SOUND_SHARE_JOIN : DS_SOUND_SHARE_LEAVE;

			snprintf(path, sizeof path, "%s/res/sounds/%s/%s.wav", dir, DS_VOICE_ID[v], DS_SOUND_ID[cue]);
			if (!(buf = file_read(path, 1L << 20, &sz))) continue;
			viewer_pcm[v][j] = uisound_wav((const uint8_t *)buf, sz, &viewer_frames[v][j]);
			free(buf);
		}
		snprintf(path, sizeof path, "%s/res/sounds/%s/%s.wav", dir, DS_VOICE_ID[v], DS_SOUND_ID[DS_SOUND_MOVE]);
		if (!(buf = file_read(path, 1L << 20, &sz))) continue;
		pop_pcm[v] = uisound_wav((const uint8_t *)buf, sz, &pop_frames[v]);
		free(buf);
		for (i = 0; pop_pcm[v] && i < pop_frames[v]; i++)
			if (abs(pop_pcm[v][i]) > pop_peak[v]) pop_peak[v] = abs(pop_pcm[v][i]);
		n += pop_pcm[v] != NULL;
	}
	if (n < DS_VOICES) fprintf(stderr, "portkeys: %d of %d volume pops read from %s/res/sounds\n", n, DS_VOICES, dir);
}

static void level_pop(int did)
{
	const boost_bar *bar = &BO.bar[PK_VOLUME];
	int v;

	if (!boost_pops(OSDBAR_VOLUME, bar, did) || (v = pk_pop_voice(db)) < 0 || !pop_pcm[v]) return;
	const float scale = boost_pop_scale(pk_boost_gain(&BO), pop_peak[v]);
	if (shared_pcm) {
		if (!pkshutter_pop(pop_pcm[v], pop_frames[v], scale)) fprintf(stderr, "portkeys: volume pop dropped\n");
	} else pk_pop(&BO, pop_pcm[v], pop_frames[v], scale);
}

/* The hold the bar shows is done (bar_show, as `kind` is shown full:
 * POWER's, SELECT's as MENU, MENU+START's): its check or its solid house
 * from now, and the motor's tap (the arm-tap, PK_BUZZ_MS) at MENU > Sound >
 * Rumble's share, none with Rumble off; once until another bar or a hold
 * under way */
static void bar_hold_done(int kind)
{
	const long now = now_ms();

	if (bar_done_at) return;
	bar_done_at = now ? now : 1;
	buzz(pk_rumble_pct(db), kind == OSDBAR_HOME ? "Home hold" : kind == OSDBAR_POWER ? "POWER hold" : "MENU hold");
}

/* One step from tools/pkkeys.c, through the boost past the top (pk_press):
 * the level, saved when it moved, its line in the log, the hardware and the
 * bar. A press writes the hardware even at an end of the scale, as it always
 * has, which puts the level back if the port moved the mixer itself; a repeat
 * that moved nothing writes nothing, and keeps the bar up. The boost's cells
 * moving are kept, and the volume's gain written, by pk_press; their lift is
 * loaded here, on the display the bar has just borrowed; a press that lands
 * on the top or opens it taps the motor (boost_buzz); and a volume step pops,
 * after the hardware has its new level (level_pop). */
static void press(const pk_step *s)
{
	char line[96];
	pk_boost_route(db, &L, &BO);
	int did = pk_press(db, &L, &BO, s, (uint32_t)now_ms(), line, sizeof line);
	bool moved = did & BOOST_LEVEL, vol = s->kind != PK_BRIGHT;

	if (line[0]) fputs(line, stderr);
	if (!vol) {
		if (moved || !s->held) apply_brightness();
		bar_show(OSDBAR_BRIGHT, L.bright, PK_BRIGHT_MAX);
		if (moved || !s->held || (did & BOOST_GAIN)) port_gamma();
	} else {
		if (moved || !s->held || (did & BOOST_GAIN)) apply_volume();
		bar_show(OSDBAR_VOLUME, L.vol, PK_VOL_MAX);
	}
	/* And on the side lights, as the launcher does (src/sidelights.h) */
	if ((vol ? L.vol : L.bright) >= 0) {
		side_lights_level_line(line, sizeof line, vol, vol ? L.vol : L.bright,
		                       vol ? PK_VOL_MAX : PK_BRIGHT_MAX);
		side_lights_say_to(SIDE_LIGHTS_FIFO, line);
	}
	boost_buzz(did);
	if (vol) level_pop(did);
}

/* The boost's clock, on every pass of the loop after its steps
 * (pk_boost_tick): VOL+ let go, a hold on the top charging and, held
 * BOOST_HOLD_MS, opening; presses that stopped draining. A hold that opens it
 * is shown and loaded as a press that does: the bar, and for the backlight
 * the lift; the gain is in the file already. And the tap, as the
 * launcher's as it opens (boost_buzz), and the volume's first cell's pop. */
static void boost_clock(const pkkeys *k)
{
	const uint32_t now = (uint32_t)now_ms();
	int i;

	if (pk_boost_route(db, &L, &BO)) apply_volume();
	if (headset && !BO.software) {
		int report = bt_report(&BO.control, headset, "/tmp/zyperos_btvol", now, false);
		if (report >= 0 && pk_bt_adjust(db, &L, &BO, report)) headset_volume();
	}
	for (i = 0; i < 2; i++) {
		const pk_kind kind = i ? PK_BRIGHT : PK_VOLUME;
		const int did = pk_boost_tick(db, &BO, k, kind, now);

		if (!(did & BOOST_GAIN)) continue;
		if (kind == PK_BRIGHT) {
			fprintf(stderr, "portkeys: brightness boost 0 -> %d (MENU+VOL+ held)\n", pk_boost_lift(&BO));
			bar_show(OSDBAR_BRIGHT, L.bright, PK_BRIGHT_MAX);
			port_gamma();
		} else {
			if (BO.headset) headset_volume();
			else fprintf(stderr, "portkeys: volume boost +0 -> +%d dB (VOL+ held)\n", pk_boost_gain(&BO));
			bar_show(OSDBAR_VOLUME, L.vol, PK_VOL_MAX);
			level_pop(did);
		}
		boost_buzz(did);
	}
}

/* The battery as the launcher reads it (plat_battery, src/device/pixel2.c):
 * the level from the fuel gauge, and for the charger the cable, not the
 * battery's status, which says Discharging on the cable too; the status only
 * when the charger has no online file. /tmp/zyperos_fake_batt, a level, stands
 * in for both, as it does for the launcher. False with no level to read. And
 * off the charger its voltage, voltage_avg in mV (plat_charge_read's), 0 for
 * none: read with the fake level too, which says nothing of a voltage. */
static int read_level(const char *path)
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

static bool batt_level(int *pct, bool *charging)
{
	return pkdev_battery(pct, charging);
}

static bool batt_now(int *pct, bool *charging, int *mv)
{
	bool ok = batt_level(pct, charging);

	*mv = ok && !*charging ? pkdev_battery_mv() : 0;
	return ok;
}

/* ---- the in-game menu, over a port that has one -----------------------------
 *
 * OpenBOR has no libretro core, so it runs as a program of its own, as the
 * standalone Flycast does when a card adds it, and as every port and
 * PortMaster itself do, and the launcher, which draws the in-game menu over a
 * game Diatom runs, has exited for it. With --menu (launch.sh gives it for
 * any "run:" program and any port, src/portmenu.h), MENU on its own
 * (pkkeys_menu_tapped: pressed and let go with no brightness step under it,
 * as Diatom reads it) brings the launcher back for its menu, src/portmenu.h:
 *
 *   1. The port stops where it is, its whole process group (SIGSTOP): the
 *      game is paused, its sound with it, and its last frame stays lit, since
 *      nothing flips it; a helper its script started (gptokeyb) stops with
 *      it. OpenBOR takes a second's gap as one tick of game time
 *      (getinterval), so nothing in the game moved meanwhile.
 *   2. That frame is saved, as the panel shows it, for the menu's backdrop
 *      (still_save), and the port's display is let go of: DROP_MASTER on the
 *      borrowed copy of its file, which root may do for a file it did not
 *      open, as the bar's borrow is (see the top of this file).
 *   3. The launcher starts with --port-menu, takes the display as it takes it
 *      from the boot splash, shows the in-game menu over the saved frame and
 *      exits with what was chosen. It reads the keys itself meanwhile, the
 *      volume ones too, and saves the levels in the same database; this
 *      process waits for it and reads nothing. Over a program MP4 plays on
 *      over (your PICO-8), MP4's follower is stopped meanwhile (--follow,
 *      follow_hold), as SELECT there opens MP4 in the menu.
 *   4. The display goes back to the port (SET_MASTER on the same copy), its
 *      frame is put back on the panel if the launcher left another, what was
 *      pressed for the menu is emptied out of the input queues of every
 *      process in the group (port_input_flush), and it goes on (SIGCONT).
 *      The levels are
 *      read again, and the keys here resynced (in the loop).
 *   5. Quit: launch.sh ends the port, as it ends one for POWER but without
 *      powering off (SIGUSR2), and the shelf comes back. POWER in the menu,
 *      or the battery run flat there: SIGUSR1, as POWER over the port.
 *
 * MENU's lock chord goes the same way (lock_show, below): the frame is saved
 * as for the menu, and the launcher started with PORT_MENU_LOCK_ARG locks
 * over it instead of showing the menu, and says Continue once it is opened,
 * POWER for Auto Off.
 *
 * While the port plays none of this costs it anything: a MENU tap is a key
 * read here like any other, and the port's frames are its own. */

static const char *menu_elf, *menu_tag, *menu_game;   /* --menu ELF TAG GAME */
/* A second word after menu_spawn's own, NULL for none: the file of an
 * app's send (PORT_MENU_SEND_ARG) */
static const char *menu_arg2;

/* ---- an app's send to another handheld -------------------------------------
 *
 * An app asks its keeper, the keeper judges the list and asks here by one
 * line on a pipe (src/sendlink.h, --send DIR from launch.sh's run_app),
 * as this is the one place that stops an app and hands the display over.
 * The line names the keeper's file of real paths in DIR. "taken" goes back
 * before the app is stopped; then the app is paused and stopped as for the
 * menu and the launcher shows the system's pages over its frame
 * (PORT_MENU_SEND_ARG and the file); and once the app runs again the end
 * goes back: sent, part, none, refused. An end is said for every request
 * that was taken, whatever the launcher did and however the player left
 * the pages, so no app waits for an answer that never comes.
 *
 * The rules that need no pipe and no display are tools/pksend.h's. */
static const char *send_dir;       /* --send DIR; NULL: this handheld sends nothing for an app */
static int send_fd = -1;           /* the keeper's lines, read here */
static int send_said_fd = -1;      /* this side's lines to the keeper; opened at the first one */
static struct pk_send SEND;
static unsigned send_n;            /* the request whose pages are up; 0 for none */

/* The keeper's pipe, opened to read AND to write: a pipe with no writer
 * says so at every look, and the keeper is one only while it writes a
 * line. Its own writer here is never written through. */
static int send_open(void)
{
	char path[160];
	struct stat st;
	int fd;

	if (!send_dir || snprintf(path, sizeof path, "%s/" SENDLINK_ASK_PIPE, send_dir) >= (int)sizeof path) return -1;
	if ((fd = open(path, O_RDWR | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC)) < 0) {
		fprintf(stderr, "portkeys: an app's send: %s: %s; the app's sends are refused\n", path, strerror(errno));
		return -1;
	}
	if (fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) {
		fprintf(stderr, "portkeys: an app's send: %s is no pipe; the app's sends are refused\n", path);
		close(fd);
		return -1;
	}
	return fd;
}

/* A line to the keeper, whole or not at all (it is far under PIPE_BUF).
 * The pipe is opened at the first line and kept: the keeper reads it
 * from before it asks, and a writer that leaves is what tells it that
 * portkeys went away. */
static bool send_say(const char *line, size_t len)
{
	char path[160];

	if (!len) return false;
	if (send_said_fd < 0 && snprintf(path, sizeof path, "%s/" SENDLINK_SAID_PIPE, send_dir) < (int)sizeof path)
		send_said_fd = open(path, O_WRONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
	if (send_said_fd < 0) return false;
	if (write(send_said_fd, line, len) == (ssize_t)len) return true;
	/* Its reader left: asked anew the next time */
	close(send_said_fd);
	send_said_fd = -1;
	return false;
}

/* The pages are over and the app runs again, or no page was started: the
 * end to the keeper, once for a request. `shown` and `status` as
 * pk_send_end takes them, the status waitpid's. */
static void send_ended(bool shown, int status)
{
	static const char *const WORD[] = {
		[SENDLINK_SENT] = "all sent", [SENDLINK_PART] = "some sent", [SENDLINK_NONE] = "none sent", [SENDLINK_REFUSED] = "refused",
	};
	const enum sendlink_end end = pk_send_end(shown, shown && WIFEXITED(status) ? WEXITSTATUS(status) : -1);
	char line[64];

	if (!send_n) return;
	if (!send_say(line, sendlink_ended(line, sizeof line, send_n, end)))
		fprintf(stderr, "portkeys: an app's send %u: its end could not be said to the keeper\n", send_n);
	fprintf(stderr, "portkeys: an app's send %u: %s\n", send_n, WORD[end]);
	send_n = 0;
}
/* --follow PID: MP4's follower beside a program that keeps MP4 playing
 * (your PICO-8; zyperos.elf --mp4-follow, src/mp4hand.h), which stands while
 * the menu is up, the menu's MP4 being the one that talks to MP4's daemon then
 * (SELECT there), and goes on after it, when it takes the queue the menu
 * left. 0 for every other program.
 *
 * Asked (SIGTSTP), and waited for until it stands: it lets the signal through
 * only between two of its rounds (follow_nap in src/main.c), at once in its
 * nap, or as soon as what it is writing is written. Stopped wherever it was,
 * it could stand with the settings locked, and the menu kept nothing. One
 * that cannot be asked is not in a group of its own: stopped as it is, before
 * it has opened anything. Not standing yet after FOLLOW_STANDS_MS (it reads a
 * large library, or the card is slow), it still does as soon as it can, and
 * the menu does not wait for it: never is it stopped in a write. */
#define FOLLOW_STANDS_MS 1000
static pid_t follow_pid;
static char proc_state(int pid);

static void follow_hold(bool hold)
{
	const long t0 = now_ms();
	char s;

	if (follow_pid <= 0) return;
	if (!hold) {
		kill(follow_pid, SIGCONT);
		return;
	}
	kill(follow_pid, getpgid(follow_pid) == follow_pid ? SIGTSTP : SIGSTOP);
	/* None, or a zombie: it has ended */
	while ((s = proc_state(follow_pid)) && s != 'T' && s != 'Z') {
		if (now_ms() - t0 >= FOLLOW_STANDS_MS) {
			fprintf(stderr, "portkeys: MP4's follower does not stand yet; the menu all the same\n");
			return;
		}
		usleep(1000);
	}
}

/* Over your PICO-8 (port_hotkeys): the keyboard for CTRL-R (pkkbd.h), made
 * as this starts; and what the launcher handed over, read again after each
 * menu (keys_load, with the hotkeys below) */
static int kbd = -1;
static void keys_load(void);
/* The joypad no longer forwarded, and the pads PICO-8 (tools/pkvpad.h) and the
 * port read all up, before the launcher's menu reads it: these two leave the
 * joypad held, which pads_free ends. vpad_let_go does both */
static void vpad_let_go(void);
static void vpad_rest(void);
static void pc_rest(void);
static void usb_let_go(void);
/* The buttons' files, the menu's too for as long as it is up (with the keys,
 * below) */
static bool pads_name(char *v, size_t len);
static void pads_give(void);
static void pads_free(void);

static void nap_ms(int ms)
{
	struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };

	nanosleep(&t, NULL);
}

static void end_port(void);          /* with the power key, below */
static void wait_released(int ms);   /* with the keys, below */
static void rumble_app_stopped(void);   /* with an app's motor, below */

/* The process stopped, as /proc says: state T. The name in its stat line can
 * hold spaces and parentheses, so the state is read after the last ')'. */
static bool stopped(int pid)
{
	char path[64], buf[512], *p;
	ssize_t r;
	int fd;

	snprintf(path, sizeof path, "/proc/%d/stat", pid);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return false;
	r = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (r <= 0) return false;
	buf[r] = '\0';
	p = strrchr(buf, ')');
	return p && p[1] == ' ' && (p[2] == 'T' || p[2] == 't');
}

/* A port told to stop, waited for until it has: 50 naps of 2 ms at the most,
 * false where they ran out */
static bool stop_waited(int pid)
{
	for (int i = 0; i < 50; i++) {
		if (stopped(pid)) return true;
		usleep(2000);
	}
	return stopped(pid);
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

/* The frame on the panel, framebuffer `fb_id`, as the panel shows it. Its
 * buffer is mapped as the card's own dumb buffer, which Mesa makes a scanout
 * buffer as on this panel, or else as the dma-buf it is; a frame in any other
 * form than plain 32-bit rows is not read, and the menu then sits on the
 * theme's ground instead. Write-combined memory on the Pixel 2: still_save
 * copies its 1.2 MB once, a screenshot reads 128 x 128 of its pixels and no
 * more (shot_take). */
typedef struct {
	const uint8_t *px;           /* the first row */
	uint8_t       *map;
	size_t         size;
	uint32_t       w, h, pitch, handle;
	int            dmabuf;
} frame_map;

static void frame_close(frame_map *m)
{
	if (m->dmabuf >= 0) {
		struct dma_buf_sync sy = { DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ };

		ioctl(m->dmabuf, DMA_BUF_IOCTL_SYNC, &sy);
		close(m->dmabuf);
	}
	if (m->map && m->map != MAP_FAILED) munmap(m->map, m->size);
	/* The handle GETFB2 made, in the port's file: a new one of its own, so
	 * closing it leaves the port's handles to the same buffer as they were */
	if (m->handle) {
		struct drm_gem_close gc = { .handle = m->handle };

		ioctl(G.fd, DRM_IOCTL_GEM_CLOSE, &gc);
	}
	memset(m, 0, sizeof *m);
	m->dmabuf = -1;
}

static bool frame_open(uint32_t fb_id, frame_map *m)
{
	struct drm_mode_fb_cmd2 f;
	struct drm_mode_map_dumb md;
	size_t row;

	memset(m, 0, sizeof *m);
	m->dmabuf = -1;
	memset(&f, 0, sizeof f);
	f.fb_id = fb_id;
	if (ioctl(G.fd, DRM_IOCTL_MODE_GETFB2, &f) < 0 || !f.handles[0]) {
		fprintf(stderr, "portkeys: the port's frame cannot be read (%s)\n", strerror(errno));
		return false;
	}
	m->handle = f.handles[0];
	row = (size_t)f.width * 4;
	if ((f.pixel_format != 0x34325258 && f.pixel_format != 0x34325241) ||   /* XRGB8888, ARGB8888 */
	    ((f.flags & DRM_MODE_FB_MODIFIERS) && f.modifier[0] != 0) ||          /* not linear */
	    !f.width || !f.height || f.width > 4096 || f.height > 4096 || f.pitches[0] < row) {
		fprintf(stderr, "portkeys: the port's frame is format %08x, modifier %llx; not read\n",
		        f.pixel_format, (unsigned long long)f.modifier[0]);
		frame_close(m);
		return false;
	}
	m->size = (size_t)f.offsets[0] + (size_t)f.pitches[0] * f.height;
	m->map = MAP_FAILED;
	memset(&md, 0, sizeof md);
	md.handle = f.handles[0];
	if (ioctl(G.fd, DRM_IOCTL_MODE_MAP_DUMB, &md) == 0)
		m->map = mmap(NULL, m->size, PROT_READ, MAP_SHARED, G.fd, (off_t)md.offset);
	if (m->map == MAP_FAILED) {
		struct drm_prime_handle ph = { .handle = f.handles[0], .flags = DRM_CLOEXEC };

		if (ioctl(G.fd, DRM_IOCTL_PRIME_HANDLE_TO_FD, &ph) == 0) {
			m->dmabuf = ph.fd;
			m->map = mmap(NULL, m->size, PROT_READ, MAP_SHARED, m->dmabuf, 0);
		}
	}
	if (m->map == MAP_FAILED) {
		fprintf(stderr, "portkeys: the port's frame cannot be mapped (%s); not read\n", strerror(errno));
		frame_close(m);
		return false;
	}
	if (m->dmabuf >= 0) {
		struct dma_buf_sync sy = { DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ };

		ioctl(m->dmabuf, DMA_BUF_IOCTL_SYNC, &sy);
	}
	m->px = m->map + f.offsets[0];
	m->w = f.width;
	m->h = f.height;
	m->pitch = f.pitches[0];
	return true;
}

/* Saved to PORT_MENU_STILL, for the menu's backdrop and the lock's */
static bool still_save(uint32_t fb_id)
{
	frame_map m;
	uint8_t *out, hdr[8];
	size_t row;
	uint32_t y;
	int fd;
	bool ok;

	if (!frame_open(fb_id, &m)) return false;
	row = (size_t)m.w * 4;
	if (!(out = malloc(row * m.h))) {
		frame_close(&m);
		return false;
	}
	for (y = 0; y < m.h; y++) memcpy(out + y * row, m.px + (size_t)y * m.pitch, row);
	memcpy(hdr, PORT_MENU_MAGIC, 4);
	hdr[4] = (uint8_t)m.w;  hdr[5] = (uint8_t)(m.w >> 8);
	hdr[6] = (uint8_t)m.h;  hdr[7] = (uint8_t)(m.h >> 8);
	frame_close(&m);
	fd = open(PORT_MENU_STILL ".tmp", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	ok = fd >= 0 && write_all(fd, hdr, sizeof hdr) && write_all(fd, out, row * (size_t)(hdr[6] | hdr[7] << 8));
	if (fd >= 0 && close(fd)) ok = false;
	ok = ok && rename(PORT_MENU_STILL ".tmp", PORT_MENU_STILL) == 0;
	if (!ok) unlink(PORT_MENU_STILL ".tmp");
	free(out);
	return ok;
}

/* The connector the panel's CRTC lights, for putting the port's frame back */
static uint32_t crtc_connector(void)
{
	struct drm_mode_card_res res;
	uint32_t ids[8];
	unsigned i;

	memset(&res, 0, sizeof res);
	if (G.connector) return G.connector;   /* the route already read from this primary */
	res.count_connectors = 8;
	res.connector_id_ptr = (uintptr_t)ids;
	if (ioctl(G.fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0) return 0;
	for (i = 0; i < res.count_connectors && i < 8; i++) {
		struct drm_mode_get_connector c = { .connector_id = ids[i] };
		struct drm_mode_get_encoder e;

		if (ioctl(G.fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) < 0 || !c.encoder_id) continue;
		memset(&e, 0, sizeof e);
		e.encoder_id = c.encoder_id;
		if (ioctl(G.fd, DRM_IOCTL_MODE_GETENCODER, &e) == 0 && e.crtc_id == G.crtc) return ids[i];
	}
	return 0;
}

/* What was pressed while the menu was up was the launcher's, and the port has
 * it all queued for the moment it goes on: the A that chose Continue would be
 * an attack. So would a helper the port's script started beside it, which
 * reads the pad too, gptokeyb turning it into keys -
 * and would type it all into the game. Each event device any process of the
 * port's group has open has the clock it is read on changed and changed
 * back, which empties that queue and leaves the kernel's SYN_DROPPED in it
 * (evdev_set_clk_type). SDL reads that as events lost and asks the device
 * what is down now, so the port sees the buttons as they are and nothing
 * pressed for the menu; a helper that does not read SYN_DROPPED so (gptokeyb)
 * loses only a release that came while the menu was up. Each is left on the
 * wall clock, the kernel's own default, which SDL does not change. */
static int input_flush_pid(int pid)
{
	char dir[64];
	DIR *fds;
	struct dirent *fe;
	int flushed = 0, pidfd;

	snprintf(dir, sizeof dir, "/proc/%d/fd", pid);
	if (!(fds = opendir(dir))) return 0;
	if ((pidfd = (int)syscall(SYS_pidfd_open, pid, 0)) < 0) {
		closedir(fds);
		return 0;
	}
	while ((fe = readdir(fds))) {
		char link[352], target[64];
		ssize_t r;
		int fd, mono = CLOCK_MONOTONIC, wall = CLOCK_REALTIME;

		if (fe->d_name[0] == '.') continue;
		snprintf(link, sizeof link, "%s/%s", dir, fe->d_name);
		if ((r = readlink(link, target, sizeof target - 1)) <= 0) continue;
		target[r] = '\0';
		if (strncmp(target, "/dev/input/event", 16)) continue;
		if ((fd = (int)syscall(SYS_pidfd_getfd, pidfd, atoi(fe->d_name), 0)) < 0) continue;
		ioctl(fd, EVIOCSCLOCKID, &mono);
		ioctl(fd, EVIOCSCLOCKID, &wall);
		close(fd);
		flushed++;
	}
	close(pidfd);
	closedir(fds);
	return flushed;
}

/* The process group of a process, from its stat line (after the name) */
static int pgrp_of(int pid)
{
	char path[64], buf[512], *p, state;
	int ppid = 0, pg = -1;
	ssize_t r;
	int fd;

	snprintf(path, sizeof path, "/proc/%d/stat", pid);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return -1;
	r = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (r <= 0) return -1;
	buf[r] = '\0';
	if (!(p = strrchr(buf, ')')) || sscanf(p + 1, " %c %d %d", &state, &ppid, &pg) != 3) return -1;
	return pg;
}

/* A kernel before 5.3 (the Brick's 4.9) has no pidfds, so no queue of the
 * port's can be reached: the menu's launcher holds the keys alone there
 * instead, for as long as it is up (plat_input_alone) */
static bool has_pidfds(void)
{
	const int self = (int)syscall(SYS_pidfd_open, getpid(), 0);

	if (self < 0) return errno != ENOSYS;
	close(self);
	return true;
}

static void port_input_flush(int pg)
{
	DIR *proc = opendir("/proc");
	struct dirent *pe;
	int queues = 0, procs = 0;

	if (!has_pidfds()) {
		if (proc) closedir(proc);
		fprintf(stderr, "portkeys: no pidfds in this kernel: the port's input queues are left as "
		        "they are (the menu held the keys alone)\n");
		return;
	}
	while (proc && (pe = readdir(proc))) {
		int pid = atoi(pe->d_name), n;

		if (pid <= 1 || pgrp_of(pid) != pg) continue;
		if ((n = input_flush_pid(pid)) > 0) procs++;
		queues += n;
	}
	if (proc) closedir(proc);
	fprintf(stderr, "portkeys: %d input queue(s) of %d process(es) emptied of the menu's presses\n",
	        queues, procs);
}

/* MemAvailable, in MB, -1 when /proc does not say */
static long mem_available_mb(void)
{
	char buf[2048], *p;
	int fd = open("/proc/meminfo", O_RDONLY | O_CLOEXEC);
	ssize_t r;

	if (fd < 0) return -1;
	r = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (r <= 0) return -1;
	buf[r] = '\0';
	if (!(p = strstr(buf, "MemAvailable:"))) return -1;
	return atol(p + 13) / 1024;
}

/* MENU tapped: the in-game menu, as at the top of this section. 0 when there
 * was none (no --menu, or no port holding the display); 1 when it was up, and
 * this process's keys and levels are then to be read again. */
/* The port's group while nothing holds the display yet: the child of
 * launch.sh (this process's parent) that leads a group of its own, as the
 * port's script does under setsid. 0 for none. Splash and this process are
 * launch.sh's children too, in its group; so is MP4's follower, which leads
 * one as the port does (follow_hold), and is passed over by its number. */
static pid_t port_group(void)
{
	/* A port with states runs under the helper, which is launch.sh's child
	 * and must never be stopped: it says which group plays. None while a
	 * state is being resumed */
	if (access(PORT_STATES_FILE, F_OK) == 0) {
		char path[200], num[16] = "";
		FILE *f;
		pid_t p;

		snprintf(path, sizeof path, "%s.pid", ps_sock());
		if (!(f = fopen(path, "r"))) return 0;
		p = fgets(num, sizeof num, f) ? (pid_t)atoi(num) : 0;
		fclose(f);
		return p > 1 && getpgid(p) == p ? p : 0;
	}

	DIR *proc = opendir("/proc");
	struct dirent *pe;
	pid_t self = getpid(), parent = getppid(), found = 0;

	while (proc && (pe = readdir(proc))) {
		char path[64], line[512], *close_paren;
		int pid = atoi(pe->d_name), ppid = 0, pgrp = 0, fd;
		ssize_t n;

		if (pid <= 1 || pid == self || pid == follow_pid) continue;
		snprintf(path, sizeof path, "/proc/%d/stat", pid);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		n = read(fd, line, sizeof line - 1);
		close(fd);
		if (n <= 0) continue;
		line[n] = '\0';
		/* After the name, which may hold spaces and parentheses */
		if (!(close_paren = strrchr(line, ')')) ||
		    sscanf(close_paren + 1, " %*c %d %d", &ppid, &pgrp) != 2)
			continue;
		if (ppid == parent && pgrp == pid) {
			found = pid;
			break;
		}
	}
	if (proc) closedir(proc);
	return found;
}

/* Whether process `pid` has a handler for signal `sig`: its bit in SigCgt,
 * the signals it catches, as /proc/PID/status says them */
static bool proc_catches(int pid, int sig)
{
	char path[64], buf[4096], *p;
	ssize_t r;
	int fd;

	snprintf(path, sizeof path, "/proc/%d/status", pid);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return false;
	r = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (r <= 0) return false;
	buf[r] = '\0';
	if (!(p = strstr(buf, "\nSigCgt:"))) return false;
	return (strtoull(p + 8, NULL, 16) >> (sig - 1)) & 1;
}

/* --app, from launch.sh's run_app: the program is an app in its box
 * (tools/zyrun.c), and an app hears a pause (docs/apps.md, "What an app can
 * use", Life). Before its group is stopped for the in-game menu or MENU's
 * lock, its process gets SIGUSR1 and APP_PAUSE_MS (tools/pkline.h's
 * PK_PAUSE_MS, the one number for it) to act on it: to save,
 * to stop its sound. Then the group is stopped as a port's is, and SIGCONT
 * is the resume, as ever. The wait ends sooner only for a process that is
 * stopped already. An app cannot say it is done by stopping itself: its
 * box lets it send no signal that stops or continues (src/zyrun.h,
 * "Stopped is stopped"), which is what keeps it stopped under the menu.
 *
 * Only to a process that catches SIGUSR1: at its default the signal ends a
 * process, and an app that never asked to hear a pause, or one still
 * starting (zyapp and zyrun catch nothing), is stopped at once, as a port
 * is. To the app's own process alone, the group's leader, never the group:
 * a child it started may not catch it. A port is never sent it. */
#define APP_PAUSE_MS PK_PAUSE_MS
static bool app_mode;
static int rumble_fd;   /* the app's pipe to portkeys, with its reader below (rumble_tick) */

static void app_pause(pid_t pg)
{
	unsigned char buf[PK_LINE_READ];
	pk_pause wait;
	ssize_t r;
	int reads = 0;
	long t0;

	/* First of all, and whether the app hears the pause or not: a stopped
	 * app's motor is off */
	if (app_mode) rumble_app_stopped();
	if (!app_mode || pg <= 1 || !proc_catches((int)pg, SIGUSR1)) return;
	/* The app's pipe emptied before it is told, so that a word it wrote
	 * earlier is not taken for this pause's; in a bounded number of reads,
	 * however fast it writes (tools/pkline.h) */
	while (rumble_fd >= 0) {
		r = read(rumble_fd, buf, sizeof buf);
		if (!pk_line_drain_more(++reads, (long)r)) break;
	}
	kill(pg, SIGUSR1);
	t0 = now_ms();
	pk_pause_begin(&wait, t0);
	/* Until the app says that the pause is taken, is stopped already, or
	 * its time is over: an app that says nothing has that time, as before */
	while (!stopped((int)pg) && pk_pause_left(&wait, now_ms()) > 0) {
		if (rumble_fd >= 0 && (r = read(rumble_fd, buf, sizeof buf)) > 0 && pk_pause_read(&wait, buf, (size_t)r)) break;
		usleep(2000);
	}
	fprintf(stderr, "portkeys: the app %s, %ld ms\n", wait.done ? "said that the pause is taken" : "heard the pause",
	        now_ms() - t0);
}

/* MENU over an app, and the launcher for the menu could not be started:
 * no process is left to start it in, or no memory, which over an app is
 * the app's doing (one that makes processes without end; nothing the
 * handhelds' kernels have holds user 0 to a number of them). MENU is the
 * player's way out of an app, so it stays one: the app is ended, its whole
 * group killed, which takes no new process, and launch.sh brings the shelf
 * back as after any app that ended. A port is the player's own program and
 * goes on, as it did. */
static void app_no_menu(pid_t pg, pid_t child)
{
	if (child >= 0 || !app_mode || pg <= 1) return;
	fprintf(stderr, "portkeys: no menu could be started over the app; the app is ended (group %d killed)\n", (int)pg);
	kill(-pg, SIGKILL);
}

/* Whether the app in the group `pg` says it wants the network (the SDK's
 * zy_net_wanted): its file in the box's own /tmp, asked through the app's
 * root in /proc as awake_look asks its own. Its name alone, never what a
 * link of that name leads to. It says no more than that a row may be shown:
 * whether the app may have the internet is the launcher's to read */
static bool net_wanted(pid_t pg)
{
	char path[64];
	struct stat st;

	if (!app_mode || pg <= 1) return false;
	snprintf(path, sizeof path, "/proc/%d/root" ZYRUN_NET_WANTED, (int)pg);
	return lstat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* The launcher started for the menu, `arg` after the tag and the game
 * (NULL for none: the menu, with PORT_MENU_NET_ARG over an app in the group
 * `pg` that wants the network), as the first thing the kernel would kill if
 * memory runs out (PORT_MENU_OOM): its pid, or -1.
 *
 * It ends with this process. Each caller waits for it to its end, TERM or
 * not, so launch.sh, which waits for portkeys, finds no menu left up; a
 * portkeys that went first (killed) would leave it holding the display the
 * launcher takes next, so the kernel TERMs it then, as the launcher's own
 * children are (src/spawn.c). launch.sh ended it by the name zyperos.elf
 * before, which the kernel's follower has too.
 *
 * It goes on reading the buttons where this program stopped, with the same
 * files (src/portpad.h, PORTPAD_GIFT), so what is pressed on its way is its
 * own. The grab of the joypad ends beside its start and not before it: that
 * waits out an RCU grace period, 43 ms on an R36S. Where the kernel has no
 * pidfds it stays until the menu has ended, as the launcher holds the other
 * buttons alone there (plat_input_alone): but not from a menu with none of
 * the files, which opens its own and would find it held */
static pid_t menu_spawn(pid_t pg, const char *arg)
{
	pid_t parent = getpid(), child;
	char pads[256];
	const bool give = pads_name(pads, sizeof pads);

	if (!arg && net_wanted(pg)) arg = PORT_MENU_NET_ARG;
	if (give) setenv(PORTPAD_GIFT, pads, 1);
	child = fork();

	if (child == 0) {
		int o;

		prctl(PR_SET_PDEATHSIG, SIGTERM);
		/* Gone already, between the fork and that: no TERM will come */
		if (getppid() != parent) _exit(127);
		o = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
		if (o >= 0) {
			if (write(o, PORT_MENU_OOM, strlen(PORT_MENU_OOM)) < 0) {}
			close(o);
		}
		if (give) pads_give();
		execl(menu_elf, menu_elf, PORT_MENU_ARG, menu_tag, menu_game, arg, arg ? menu_arg2 : NULL, (char *)NULL);
		_exit(127);
	}
	if (child < 0) fprintf(stderr, "portkeys: cannot start the menu (%s)\n", strerror(errno));
	unsetenv(PORTPAD_GIFT);
	if (!give || has_pidfds()) pads_free();
	return child;
}

/* MENU while a port is still starting: no program holds the display yet,
 * and the loading screen splash holds is on the panel. The same in-game menu
 * over that screen, Continue named Keep Waiting (PORT_MENU_WAITING), so a
 * port that hangs as it starts is MENU and Quit away from the shelf, and one
 * that is only slow goes on (1.0.6; before, MENU did nothing until the port
 * drew, and POWER or MENU+START held were the only ways out). The port's
 * group is stopped while the menu is up, as over a running port: one that
 * reached its display meanwhile would find the menu's master in its way.
 * MENU's lock the same way (`lock`, PORT_MENU_LOCK_ARG), over the loading
 * screen. 1 when the menu was up. */
/* For rec_tick: a menu was up since it looked last, where one can have begun by
 * the hold; and its Quick Settings asked for one */
static bool menu_was, menu_rec;

/* How the menu ended, less what it asked of a recording (PORT_MENU_RECORD) */
static int menu_ended(int how)
{
	pads_free();
	pill_adopt();
	menu_was = true;
	if (how != PORT_MENU_RECORD) return how;
	menu_rec = true;
	return PORT_MENU_CONTINUE;
}

static int menu_waiting(bool lock)
{
	struct drm_mode_crtc c;
	uint32_t conn;
	pid_t pg = port_group(), child;
	int fd, status = 0, how = PORT_MENU_CONTINUE, i;
	long t0 = now_ms();

	/* A state being resumed: the port takes the display when it is there,
	 * and a menu up then would be in its way. POWER still ends it */
	if (pg <= 1 && access(PORT_STATES_FILE, F_OK) == 0) return 0;
	fd = separate_kms() ? waiting_display_node() : open(CARD, O_RDWR | O_CLOEXEC);
	if (fd < 0) return 0;
	/* Opened while nobody is master (splash let go of it), this file has
	 * become master, and the menu could never take the display: let go.
	 * Nothing below needs it until the menu has ended. */
	ioctl(fd, DRM_IOCTL_DROP_MASTER, 0);
	G.fd = fd;
	if (!find_crtc(fd)) {
		G.fd = -1;
		close(fd);
		return 0;
	}
	/* For splash: what the log gets from here on is the menu's, not the
	 * port's (PORT_MENU_UP), until the loading screen is back */
	if ((i = open(PORT_MENU_UP, O_WRONLY | O_CREAT | O_CLOEXEC, 0644)) >= 0) close(i);
	fprintf(stderr, "portkeys: %s while the port starts (group %d); %s over its loading screen\n",
	        lock ? "MENU's lock" : "MENU", (int)pg, lock ? "the lock" : "the menu");
	app_pause(pg);
	if (pg > 1) kill(-pg, SIGSTOP);
	memset(&c, 0, sizeof c);
	c.crtc_id = G.crtc;
	if (ioctl(fd, DRM_IOCTL_MODE_GETCRTC, &c) < 0) c.fb_id = 0;
	unlink(PORT_MENU_STILL);
	if (c.fb_id) still_save(c.fb_id);
	conn = crtc_connector();

	follow_hold(true);
	child = menu_spawn(pg, lock ? PORT_MENU_LOCK_ARG : PORT_MENU_WAITING);
	app_no_menu(pg, child);
	/* Waited for to its end, TERM or not, as over a port that draws
	 * (menu_show_fb, menu_show_as). launch.sh waits for this process and then
	 * runs --port-played, which opens the card's library and does not wait
	 * for a lock, and the menu's launcher closes that library as it ends.
	 * Gone first on a TERM, this left the menu to launch.sh's killall, which
	 * waits for nothing, and --port-played could meet the library still
	 * locked by the menu: "port: no library database; its play time is not
	 * kept". */
	while (child > 0 && waitpid(child, &status, 0) < 0 && errno == EINTR) {}
	follow_hold(false);
	if (child > 0 && WIFEXITED(status) &&
	    (WEXITSTATUS(status) == PORT_MENU_QUIT || WEXITSTATUS(status) == PORT_MENU_POWER ||
	     WEXITSTATUS(status) == PORT_MENU_RESTART || WEXITSTATUS(status) == PORT_MENU_RECORD))
		how = WEXITSTATUS(status);
	how = menu_ended(how);

	/* The loading screen back on the panel: the launcher's picture went
	 * with it. Set even when the panel still shows the splash's buffer (the
	 * menu could not draw): a display that keeps its own copy of it (QEMU's)
	 * shows what splash wrote meanwhile, its after-a-minute line, only once
	 * set. Nobody holds the master now, so this file can */
	for (i = 0; i < 150 && ioctl(fd, DRM_IOCTL_SET_MASTER, 0) < 0; i++) usleep(2000);
	if (i < 150) {
		if (c.fb_id && c.mode_valid && conn) {
			c.set_connectors_ptr = (uintptr_t)&conn;
			c.count_connectors = 1;
			if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &c) < 0)
				fprintf(stderr, "portkeys: cannot put the loading screen back (%s)\n", strerror(errno));
		}
		ioctl(fd, DRM_IOCTL_DROP_MASTER, 0);
	}
	G.fd = -1;
	close(fd);
	wait_released(1500);
	/* The menu has ended: the port's lines again, from when it goes on */
	unlink(PORT_MENU_UP);
	if (pg > 1) {
		port_input_flush(pg);
		kill(-pg, SIGCONT);
	}
	pk_levels_load(db, pkdev_backlight_file, pkdev_brightness_raw, &L);
	if (!pk_boost_load(db, &L, &BO)) fprintf(stderr, "portkeys: cannot restore the volume boost\n");
	apply_volume();   /* use the new bar, never the override from before the menu */
	night_again();
	fprintf(stderr, "portkeys: %s %ld ms while the port started: %s\n",
	        lock ? "locked" : "the menu was up", now_ms() - t0,
	        how == PORT_MENU_QUIT ? "Quit" : how == PORT_MENU_POWER ? "POWER" :
	        how == PORT_MENU_RESTART ? "start again" : lock ? "open again" : "Keep Waiting");
	/* Quit, or a start again (a Display mode over your PICO-8): launch.sh
	 * tells the two apart by the restart file the menu wrote (port_quit) */
	if (how == PORT_MENU_QUIT || how == PORT_MENU_RESTART) {
		pid_t parent = getppid();

		if (parent > 1) kill(parent, SIGUSR2);
	} else if (how == PORT_MENU_POWER) {
		end_port();
	}
	return 1;
}

/* A process's state letter, as /proc says it (after the last ')', the name
 * being free to hold one); '\0' for none */
static char proc_state(int pid)
{
	char path[64], buf[512], *p;
	ssize_t r;
	int fd;

	snprintf(path, sizeof path, "/proc/%d/stat", pid);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return '\0';
	r = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (r <= 0) return '\0';
	buf[r] = '\0';
	p = strrchr(buf, ')');
	return p && p[1] == ' ' ? p[2] : '\0';
}

/* Whether process `pid` has the GPU open: a file under /dev/dri/, the
 * PowerVR's on the Brick, as each program that draws has for its display
 * context of its own (pkfb.h) */
static bool uses_gpu(int pid)
{
	char dir[64];
	DIR *fds;
	struct dirent *fe;
	bool gpu = false;

	snprintf(dir, sizeof dir, "/proc/%d/fd", pid);
	if (!(fds = opendir(dir))) return false;
	while (!gpu && (fe = readdir(fds))) {
		char link[352], target[64];
		ssize_t n;

		if (fe->d_name[0] == '.') continue;
		snprintf(link, sizeof link, "%s/%s", dir, fe->d_name);
		if ((n = readlink(link, target, sizeof target - 1)) <= 0) continue;
		target[n] = '\0';
		gpu = !strncmp(target, "/dev/dri/", 9);
	}
	closedir(fds);
	return gpu;
}

/* The program on a framebuffer panel: a process with the GPU open, outside
 * this process's group (launch.sh's) and MP4's follower's, which go on beside
 * the port, as the master's process is on a DRM display. 0 for none: the port
 * is still starting, under the panel the launcher left. */
static pid_t gpu_holder(void)
{
	DIR *proc = opendir("/proc");
	struct dirent *pe;
	pid_t found = 0, self = getpid(), ours = getpgrp();

	while (proc && !found && (pe = readdir(proc))) {
		int pid = atoi(pe->d_name), pg;

		if (pid <= 1 || pid == self || (pg = pgrp_of(pid)) == ours || (follow_pid > 0 && pg == follow_pid)) continue;
		if (uses_gpu(pid)) found = pid;
	}
	if (proc) closedir(proc);
	return found;
}

/* Every process of group `pg` stopped, or a zombie, which runs no more, as
 * /proc says; false for a group with none */
static bool group_stopped(int pg)
{
	DIR *proc = opendir("/proc");
	struct dirent *pe;
	int seen = 0;
	bool all = true;

	while (all && proc && (pe = readdir(proc))) {
		int pid = atoi(pe->d_name);
		char st;

		if (pid <= 1 || pgrp_of(pid) != pg) continue;
		seen++;
		st = proc_state(pid);
		all = st == 'T' || st == 't' || st == 'Z' || st == 'X';
	}
	if (proc) closedir(proc);
	return seen && all;
}

/* The port still has the display file this copy is of. Not when it let go of
 * it (a save, a load), nor when a load put another in its place */
static bool their_card(void)
{
	char link[64], target[64];
	ssize_t n;

	snprintf(link, sizeof link, "/proc/%d/fd/%d", G.pid, G.their_fd);
	n = readlink(link, target, sizeof target - 1);
	if (n <= 0) return false;
	target[n] = '\0';
	return !strcmp(target, G.card);
}

/* What there is to say of a port's states once in a start: that its first
 * frame came, which is when what it was resumed from has done its work
 * (src/portkeep.h), and why a resume did not load. The port may end by itself
 * at any time, and one that played is not one that never did: `seen` */
/* `back`: this start went back into it by itself after a power-off, and it
 * is there: its menu comes up over that frame, as it does over a game */
static struct { ps_call call; int step; long next, till; bool seen, back; } FS = { .call = { .fd = -1 } };
enum { FS_CAN, FS_WHY, FS_DONE };

static bool states_tried(void)
{
	char line[1200];
	FILE *f = fopen(PORT_STATES_FILE, "r");
	const bool tried = f && fgets(line, sizeof line, f) && fgets(line, sizeof line, f) && line[0] == '/';

	if (f) fclose(f);
	return tried;
}

/* `why`'s answer; the code to say, "" for none */
static void states_first(const char *ans, char *code, size_t n)
{
	char stem[1100];
	const bool tried = states_tried();

	FS.step = FS_DONE;
	code[0] = '\0';
	if (!ps_handed(PORT_STATES_FILE, stem, sizeof stem, NULL)) return;
	keep_drawn(stem, PORT_STATES_GAME, tried && !strcmp(ans, "none"));
	fprintf(stderr, PORTWHY_FRAME "%s%s\n", tried ? ", its resume: " : "", tried ? ans : "");
	if (tried && !strncmp(ans, "started ", 8)) snprintf(code, n, "%.*s", (int)strcspn(ans + 8, " "), ans + 8);
	FS.back = tried && !strcmp(ans, "none") && ps_back(PORT_STATES_FILE);
}

/* `can`'s answer comes from the port as it shows a frame, yes or no: but for
 * these, which are the helper's own, for one that has not */
static bool states_frame(const char *ans)
{
	const ps_code c = ps_code_of(ans);

	return !strcmp(ans, "yes") || (!strncmp(ans, "no ", 3) && c != PS_starting && c != PS_noanswer && c != PS_hung);
}

/* The same, waited for, as the port ends */
static void states_now(void)
{
	char ans[256], code[32];

	if (FS.step == FS_DONE) return;
	ps_end(&FS.call);
	if (port_group() <= 0) return;
	FS.seen = true;
	if (FS.step == FS_CAN) {
		ps_ask_wait("can", ans, sizeof ans, PS_CAN_MS);
		if (!states_frame(ans)) return;
	}
	ps_ask_wait("why", ans, sizeof ans, PS_CAN_MS);
	states_first(ans, code, sizeof code);
}

static void menu_why(const char *code);
static int menu_show_as(const char *extra);
/* A menu was up that no key opened: this side's keys start again (main loop) */
static bool keys_again;

/* Every pass until then: how long the next one can wait, -1 for ever. Asked
 * without waiting, so the volume keys go on */
#define FS_EVERY_MS 500
/* A port the start goes back into plays on until its menu is up */
#define FS_BACK_MS 50
static int states_tick(void)
{
	char ans[256], code[32];
	long now = now_ms(), every = FS_EVERY_MS;
	int  got;

	if (FS.step == FS_DONE) return -1;
	if (access(PORT_STATES_FILE, F_OK) != 0) {
		FS.step = FS_DONE;
		return -1;
	}
	if (FS.call.fd < 0) {
		if (FS.next - now > 0) return (int)(FS.next - now);
		if (ps_back(PORT_STATES_FILE)) every = FS_BACK_MS;
		FS.next = now + every;
		if (port_group() <= 0) return (int)every;
		FS.seen = true;
		if (!ps_ask(&FS.call, FS.step == FS_CAN ? "can" : "why")) return (int)every;
		FS.till = now + PS_CAN_MS;
	}
	got = ps_answer(&FS.call, ans, sizeof ans, 0);
	if (!got && FS.till - now > 0) return 50;
	ps_end(&FS.call);
	if (ps_back(PORT_STATES_FILE)) every = FS_BACK_MS;
	FS.next = now + every;
	if (got != 1) return (int)every;
	if (FS.step == FS_CAN) {
		if (!states_frame(ans)) return (int)every;
		FS.step = FS_WHY;
		FS.next = now;
		return 0;
	}
	states_first(ans, code, sizeof code);
	if (code[0]) {
		menu_why(code);
		keys_again = true;
		return 0;
	}
	if (FS.back) {
		fprintf(stderr, "portkeys: back after the power-off, its menu first\n");
		menu_show_as(NULL);
		keys_again = true;
		return 0;
	}
	return -1;
}

/* After the menu, the display free again: a port that was saved or loaded
 * waits for this word (src/portstates.h), and to one that was not it is
 * nothing. What was saved for a load gets its place here, once it is known
 * which game goes on. `lost` gets the code when a loaded state could not go
 * on and the game before it does; "" for all else. */
static void port_goes_on(char *lost, size_t n)
{
	char said[256], stem[1100];
	long t0 = now_ms();

	lost[0] = '\0';
	if (!ps_handed(PORT_STATES_FILE, stem, sizeof stem, NULL)) return;
	ps_go_on(said, sizeof said, lost, n);
	if (keep_waits(PORT_STATES_GAME))
		keep_went(stem, PORT_STATES_GAME, !strcmp(said, "back") ? 1 : lost[0] ? 0 : -1);
	fprintf(stderr, "portkeys: the port goes on: %s, %ld ms\n", said, now_ms() - t0);
}

static bool port_autosave(char *why, size_t n);
static bool auto_saved;     /* port_autosave wrote its state, with its name */

/* The handheld turns off with that state on the card: the next start goes
 * back into the port. Not for Quit, nor for a port with nothing saved */
static void off_mark(void)
{
	if (auto_saved && ps_off(PORT_STATES_FILE))
		fprintf(stderr, "portkeys: the next start goes back into the port\n");
	auto_saved = false;
}

/* The menu has ended, and the display is free: the port goes on. One that
 * ends does not, but for a load that waits for that word: then it goes on
 * first, so what was loaded, and what it was loaded over, are both in their
 * places, and is saved as with no menu up. */
static void menu_went(int how, char *lost, size_t n)
{
	const bool ends = how == PORT_MENU_QUIT || how == PORT_MENU_POWER;
	char why[32];

	lost[0] = '\0';
	if (ends && !(access(PORT_STATES_FILE, F_OK) == 0 && keep_waits(PORT_STATES_GAME))) return;
	port_goes_on(lost, n);
	if (!ends) return;
	lost[0] = '\0';
	port_autosave(why, sizeof why);
	if (how == PORT_MENU_POWER) off_mark();
}

/* A load the port could not go on from, said over the game that plays on */
static void menu_why(const char *code)
{
	char arg[64];

	snprintf(arg, sizeof arg, "%s%s", PORT_MENU_WHY_ARG, code);
	menu_show_as(arg);
}

/* The port ends with no menu up (POWER, the battery run flat): its Auto
 * state first, for the next start to go on from, with its frame as the
 * picture. False: it could not be saved, and `why` is the code. True too for
 * a port that has no states, or has nothing played to lose. From the menu,
 * the menu has done it (port_end_save). Not for MENU+START, the way out of a
 * program that hangs. */
static bool port_autosave(char *why, size_t n)
{
	char stem[1100], now[KEEP_PATH], pic[1200], line[KEEP_PATH + 64], ans[256];
	bool took, starting;

	why[0] = '\0';
	auto_saved = false;
	if (!ps_handed(PORT_STATES_FILE, stem, sizeof stem, &took)) return true;
	if (port_group() <= 0) {
		/* Still starting, or gone by itself, from its own menu. What it
		 * wrote then is newer than the state this start took */
		fprintf(stderr, "portkeys: %s\n", FS.seen ? "the port has ended by itself; nothing to save"
		                                          : "nothing plays yet; what it was to go on from stays");
		if (took && !FS.seen) keep_give(stem);
		return true;
	}
	states_now();
	unlink(PORT_MENU_STILL);
	release(false);
	if (pkdev_menu_fb) {
		pkfb fb;

		if (pkfb_open(&fb, pkdev_menu_fb)) {
			if (pkfb_keep(&fb)) pkfb_still(&fb, PORT_MENU_STILL);
			pkfb_close(&fb);
		}
	} else if (master_copy()) {
		struct drm_mode_crtc c;

		memset(&c, 0, sizeof c);
		c.crtc_id = G.crtc;
		if (ioctl(G.fd, DRM_IOCTL_MODE_GETCRTC, &c) == 0 && c.fb_id) still_save(c.fb_id);
	}
	/* The port cannot let go of a display this copy holds open */
	release(false);
	vbl_close();
	vpad_let_go();
	fprintf(stderr, "portkeys: saving the port as it ends\n");
	while (!keep_now(stem, PORT_STATES_GAME, now)) {
		if (keep_clean(stem, PORT_STATES_GAME, NULL)) continue;
		snprintf(why, n, keep_there(now) ? "failed" : "full");
		return false;
	}
	keep_ask(stem, now, line);
	do {
		ps_ask_wait(line, ans, sizeof ans, PS_SAVE_MS);
		fprintf(stderr, "portkeys: %s: %s\n", stem, ans);
	} while (ps_code_of(ans) == PS_full && keep_clean(stem, PORT_STATES_GAME, NULL));
	if (!strncmp(ans, "saved", 5)) {
		keep_saved(stem);
		/* Without its place it waits for the next start */
		if (!keep_ended(stem, PORT_STATES_GAME)) {
			snprintf(why, n, "failed");
			return false;
		}
		snprintf(pic, sizeof pic, "%s.auto.png", stem);
		keep_drop_picture(pic);
		ps_picture(PORT_MENU_STILL, pic);
		auto_saved = true;
		return true;
	}
	starting = ps_code_of(ans) == PS_starting;
	if (starting && took) keep_give(stem);
	if (!starting) snprintf(why, n, "%.*s", (int)strcspn(ans + 3, " "), ans + 3);
	return starting;
}

/* The in-game menu on a framebuffer panel (pkdev_menu_fb; tools/pkfb.h says
 * why it needs no display let go of): the port's group stopped, the frame
 * on the panel kept and written as the menu's backdrop, the launcher started
 * for the menu, which makes a display context of its own, then the frame put
 * back on every page and the pan where it was, and the group let go on. Over
 * a port with nothing of its group on the GPU yet (still starting), the menu
 * over what the panel shows, Continue named Keep Waiting, as menu_waiting
 * does on a DRM display. `extra` as menu_show_as's. 1 when the menu was up.
 *
 * No wait for a flip the port asked for before it stopped: one the GPU
 * finishes after the frame was kept only makes the backdrop the frame
 * before it, and the frame put back is then that one until the port draws
 * its next. */
static int menu_show_fb(const char *extra)
{
	char lost[32];
	pid_t holder = gpu_holder(), pg = holder > 0 ? getpgid(holder) : port_group(), child;
	const char *arg = extra;
	const bool lock = extra && !strcmp(extra, PORT_MENU_LOCK_ARG);
	bool all_stopped = false, draws = holder > 0;
	int status = 0, how = PORT_MENU_CONTINUE, i;
	long t0 = now_ms();
	pkfb fb;

	if (pg <= 1 || pg == getpgrp()) {
		fprintf(stderr, "portkeys: MENU, but no port's group to stop; no menu\n");
		return 0;
	}
	if (!draws) {
		/* A hotkey's question has no cart to be about yet; the lock
		 * needs none */
		if (extra && !lock) {
			fprintf(stderr, "portkeys: a hotkey's question, but nothing on the display yet\n");
			return 0;
		}
		if (!lock) arg = PORT_MENU_WAITING;
	}
	ps_end(&FS.call);        /* the helper is the menu's to ask */
	if (!pkfb_open(&fb, pkdev_menu_fb)) {
		fprintf(stderr, "portkeys: MENU, but %s cannot be read (%s); no menu\n", pkdev_menu_fb,
		        strerror(errno));
		return 0;
	}
	if (draws)
		fprintf(stderr, "portkeys: %s over pid %d, group %d (%ux%u, %u pages)\n",
		        lock ? "MENU's lock" : "MENU, the in-game menu", (int)holder, (int)pg, fb.w, fb.h, fb.pages);
	else
		fprintf(stderr, "portkeys: %s while the port starts (group %d); %s over the panel as it is\n",
		        lock ? "MENU's lock" : "MENU", (int)pg, lock ? "the lock" : "the menu");
	app_pause(pg);
	kill(-pg, SIGSTOP);
	for (i = 0; i < 50 && !(all_stopped = group_stopped(pg)); i++) usleep(2000);
	if (!all_stopped) fprintf(stderr, "portkeys: group %d not all stopped yet; the menu all the same\n", (int)pg);
	unlink(PORT_MENU_STILL);
	if (!pkfb_keep(&fb))
		fprintf(stderr, "portkeys: the frame on the panel cannot be kept; the menu over the theme's ground\n");
	else if (!pkfb_still(&fb, PORT_MENU_STILL))
		fprintf(stderr, "portkeys: the frame kept (%u bits a pixel) is no XRGB8888 still; "
		        "the menu over the theme's ground\n", fb.bpp);

	/* The memory the menu starts into, as on a DRM display (menu_show_as) */
	fprintf(stderr, "portkeys: %ld MB free for the menu\n", mem_available_mb());
	follow_hold(true);
	child = menu_spawn(pg, arg);
	app_no_menu(pg, child);
	while (child > 0 && waitpid(child, &status, 0) < 0 && errno == EINTR) {}
	follow_hold(false);
	if (child > 0 && WIFEXITED(status) &&
	    (WEXITSTATUS(status) == PORT_MENU_QUIT || WEXITSTATUS(status) == PORT_MENU_POWER ||
	     WEXITSTATUS(status) == PORT_MENU_RESTART || WEXITSTATUS(status) == PORT_MENU_RECORD ||
	     (draws && WEXITSTATUS(status) == PORT_MENU_RESET)))
		how = WEXITSTATUS(status);
	else if (child > 0 && !send_n && !(WIFEXITED(status) && WEXITSTATUS(status) == PORT_MENU_CONTINUE))
		fprintf(stderr, "portkeys: the menu ended with status %d; the game goes on\n", status);
	how = menu_ended(how);

	/* The port's frame back on every page and the pan where it was: the
	 * menu drew over the pages its display context shares with the port's */
	if (fb.kept && !pkfb_put_back(&fb))
		fprintf(stderr, "portkeys: cannot put the port's frame back (%s)\n", strerror(errno));
	pkfb_close(&fb);
	/* Nothing held as the game goes on: the A that chose Continue, the B or
	 * MENU that closed the menu (menu_show_as says why) */
	wait_released(1500);
	port_input_flush(pg);
	kill(-pg, SIGCONT);
	/* An app's send: its end, now that the app runs again */
	send_ended(child > 0, status);
	menu_went(how, lost, sizeof lost);
	pk_levels_load(db, pkdev_backlight_file, pkdev_brightness_raw, &L);
	if (!pk_boost_load(db, &L, &BO)) fprintf(stderr, "portkeys: cannot restore the volume boost\n");
	apply_volume();   /* use the new bar, never the override from before the menu */
	night_again();
	over_load();
	keys_load();
	fprintf(stderr, "portkeys: %s %ld ms: %s\n", lock ? "locked" : "the menu was up", now_ms() - t0,
	        how == PORT_MENU_QUIT ? "Quit" : how == PORT_MENU_POWER ? "POWER" :
	        how == PORT_MENU_RESET ? "Reset" : how == PORT_MENU_RESTART ? "start again" :
	        lock ? "open again" : draws ? "Continue" : "Keep Waiting");
	if (how == PORT_MENU_QUIT || how == PORT_MENU_RESTART) {
		pid_t parent = getppid();

		if (parent > 1) kill(parent, SIGUSR2);
	} else if (how == PORT_MENU_POWER) {
		end_port();
	} else if (how == PORT_MENU_RESET) {
		if (pkkbd_ctrl_r(kbd, nap_ms)) fprintf(stderr, "portkeys: CTRL-R, the cart starts again\n");
		else fprintf(stderr, "portkeys: Reset, but no keyboard to send CTRL-R on\n");
	}
	if (lost[0]) menu_why(lost);
	return 1;
}

static int menu_over(const char *extra)
{
	screenshare_sees();
	struct drm_mode_crtc c;
	uint32_t conn;
	pid_t pg, child;
	long t0 = now_ms();
	int pid, status = 0, how = PORT_MENU_CONTINUE, i;
	/* MENU's lock (lock_show): the launcher's lock over the program, no
	 * menu; over one still starting too, as it needs no cart */
	const bool lock = extra && !strcmp(extra, PORT_MENU_LOCK_ARG);
	char lost[32] = "";

	/* The bar down and let go of, and the display found afresh; the blanks
	 * are the menu's while it is up, not the program's; and the joypad the
	 * launcher's again, nothing held on PICO-8's pad (vpad_let_go) */
	release(false);
	vbl_close();
	usb_let_go();
	vpad_rest();
	pc_rest();
	/* A framebuffer panel: no master to borrow (pkfb.h) */
	if (pkdev_menu_fb) return menu_show_fb(extra);
	if (!master_copy_settled()) {
		/* Still starting, under its loading screen: the menu over that;
		 * a hotkey's question (`extra`) has no cart to be about yet */
		if (extra && !lock) {
			fprintf(stderr, "portkeys: a hotkey's question, but nothing on the display yet\n");
			return 0;
		}
		if (menu_waiting(lock)) return 1;
		fprintf(stderr, "portkeys: %s, but no program holds the display; no %s\n",
		        lock ? "MENU's lock" : "MENU", lock ? "lock" : "menu");
		return 0;
	}
	ps_end(&FS.call);        /* the helper is the menu's to ask */
	pid = G.pid;
	pg = getpgid(pid);
	if (pg <= 1 || pg == getpgrp() || (separate_kms() && pg != port_group())) {
		fprintf(stderr, "portkeys: MENU, but pid %d is not a port's; no menu\n", pid);
		release(false);
		return 0;
	}
	fprintf(stderr, "portkeys: %s over pid %d\n", lock ? "MENU's lock" : "MENU, the in-game menu", pid);
	app_pause(pg);
	kill(-pg, SIGSTOP);
	if (!stop_waited(pid)) fprintf(stderr, "portkeys: pid %d has not stopped in time; its frame as it is\n", pid);
	/* A refresh more, for a flip it had asked for to land: then the frame on
	 * the panel is the one it stopped on */
	usleep(20000);
	memset(&c, 0, sizeof c);
	c.crtc_id = G.crtc;
	if (ioctl(G.fd, DRM_IOCTL_MODE_GETCRTC, &c) < 0) c.fb_id = 0;
	unlink(PORT_MENU_STILL);
	if (c.fb_id) still_save(c.fb_id);
	conn = crtc_connector();
	if (ioctl(G.fd, DRM_IOCTL_DROP_MASTER, 0) < 0) {
		fprintf(stderr, "portkeys: cannot let go of the port's display (%s); no menu\n", strerror(errno));
		kill(-pg, SIGCONT);
		release(false);
		return 0;
	}

	/* The memory the menu starts into: a port such as Stardew Valley leaves
	 * little, and the menu, not the stopped game, is what the kernel takes
	 * if it runs out (the child's oom_score_adj, src/portmenu.h) */
	fprintf(stderr, "portkeys: %ld MB free for the menu\n", mem_available_mb());
	follow_hold(true);
	child = menu_spawn(pg, extra);
	app_no_menu(pg, child);
	while (child > 0 && waitpid(child, &status, 0) < 0 && errno == EINTR) {}
	follow_hold(false);
	if (child > 0 && WIFEXITED(status) &&
	    (WEXITSTATUS(status) == PORT_MENU_QUIT || WEXITSTATUS(status) == PORT_MENU_POWER ||
	     WEXITSTATUS(status) == PORT_MENU_RESET || WEXITSTATUS(status) == PORT_MENU_RESTART ||
	     WEXITSTATUS(status) == PORT_MENU_RECORD))
		how = WEXITSTATUS(status);
	else if (child > 0 && !send_n && !(WIFEXITED(status) && WEXITSTATUS(status) == PORT_MENU_CONTINUE))
		fprintf(stderr, "portkeys: the menu ended with status %d; the game goes on\n", status);
	how = menu_ended(how);

	/* The display back to the port, and its frame on the panel. The
	 * launcher's SDL puts back the frame it found as it closes its window;
	 * one that did not (a crash) left the panel dark or on its own picture.
	 *
	 * A port that let go of it to be saved or loaded opens it anew as it goes
	 * on: this copy is the last of the file it closed, and kept, or made
	 * the master again, it would be in its way */
	if (!their_card()) release(true);
	for (i = 0; G.fd >= 0 && i < 150 && ioctl(G.fd, DRM_IOCTL_SET_MASTER, 0) < 0; i++) usleep(2000);
	if (G.fd < 0) {
		fprintf(stderr, "portkeys: the port let go of the display; it takes it back itself\n");
	} else if (i == 150) {
		fprintf(stderr, "portkeys: cannot give the display back to the port (%s)\n", strerror(errno));
	} else if (c.fb_id && c.mode_valid && conn) {
		struct drm_mode_crtc now = { .crtc_id = G.crtc };

		if (ioctl(G.fd, DRM_IOCTL_MODE_GETCRTC, &now) < 0 || now.fb_id != c.fb_id || !now.mode_valid) {
			c.set_connectors_ptr = (uintptr_t)&conn;
			c.count_connectors = 1;
			if (ioctl(G.fd, DRM_IOCTL_MODE_SETCRTC, &c) < 0)
				fprintf(stderr, "portkeys: cannot put the port's frame back (%s)\n", strerror(errno));
		}
	}
	/* The menu's last picture is off the panel */
	if (i < 150) capsay_again();
	/* Nothing held as the game goes on: the A that chose Continue, the B or
	 * MENU that closed the menu. SDL asks the pad what is down once its
	 * queue is emptied, so a button still held would reach the game as a
	 * press, and gptokeyb would type its key */
	wait_released(1500);
	port_input_flush(pg);
	release(false);
	kill(-pg, SIGCONT);
	/* An app's send: its end, now that the app runs again */
	send_ended(child > 0, status);
	menu_went(how, lost, sizeof lost);
	/* The launcher's volume and brightness keys, saved where these are, the
	 * level written again by this side's own look at the TV and the jack,
	 * and the boosts it kept beside them, its gain written again (pkkeys.h);
	 * and On-Screen Stats, as the menu left it */
	pk_levels_load(db, pkdev_backlight_file, pkdev_brightness_raw, &L);
	if (!pk_boost_load(db, &L, &BO)) fprintf(stderr, "portkeys: cannot restore the volume boost\n");
	apply_volume();   /* use the new bar, never the override from before the menu */
	night_again();
	over_load();
	/* And the hotkeys, which the menu's Controls may have changed, with
	 * Auto Off's time (keys_load) */
	keys_load();
	fprintf(stderr, "portkeys: %s %ld ms: %s\n", lock ? "locked" : "the menu was up", now_ms() - t0,
	        how == PORT_MENU_QUIT ? "Quit" : how == PORT_MENU_POWER ? "POWER" :
	        how == PORT_MENU_RESET ? "Reset" : how == PORT_MENU_RESTART ? "start again" :
	        lock ? "open again" : "Continue");
	/* Quit, or a start again (a Display mode over your PICO-8): launch.sh
	 * tells the two apart by the restart file the menu wrote (port_quit).
	 * The program going away is not borrowed from again (gone_pid) */
	if (how == PORT_MENU_RESTART) gone_pid = pid;
	if (how == PORT_MENU_QUIT || how == PORT_MENU_RESTART) {
		pid_t parent = getppid();

		if (parent > 1) kill(parent, SIGUSR2);
	} else if (how == PORT_MENU_POWER) {
		end_port();
	} else if (how == PORT_MENU_RESET) {
		/* PICO-8 going on, its queues emptied of the menu's presses: its
		 * own key for a restart of the cart (pkkbd.h) */
		if (pkkbd_ctrl_r(kbd, nap_ms)) fprintf(stderr, "portkeys: CTRL-R, the cart starts again\n");
		else fprintf(stderr, "portkeys: Reset, but no keyboard to send CTRL-R on\n");
	}
	if (lost[0]) menu_why(lost);
	return 1;
}

/* `extra` after the tag and the game, NULL for none: PORT_MENU_RESET_ARG for
 * Reset Game's hotkey, which asks its question alone (hot_do). No device is
 * held as it returns, a menu or none: a joypad held with nobody forwarding it
 * is a port with no buttons. vpad_poll and pc_poll take it again */
static int menu_show_as(const char *extra)
{
	int r;

	if (!menu_elf) return 0;
	r = menu_over(extra);
	pads_free();
	return r;
}

/* When the MENU this pass read was let go, on the devices' clock; 0 for none
 * (read_device). And what the menu that is starting is told: that, or 0 where
 * no MENU opened it */
static int64_t menu_up_us, menu_since;

static int menu_show(void)
{
	int r;

	menu_since = menu_up_us;
	r = menu_show_as(NULL);
	menu_since = 0;
	return r;
}

/* A request of the keeper's, read whole: its pages, if its file is there.
 * A line whose file is gone is an old one (the keeper removes the file at
 * every end, and gives a request up after SENDLINK_TAKE_MS): no page, and
 * nothing said. */
static void send_show(unsigned n, const char *name, const char *file)
{
	struct stat st;
	char line[64];

	if (lstat(file, &st) != 0 || !S_ISREG(st.st_mode)) {
		fprintf(stderr, "portkeys: an app's send %u (%s): its list is gone; an old request, no page\n", n, name);
		return;
	}
	/* Taken, said before the app is stopped. Where the keeper cannot be
	 * told, it gives the request up, and the app is not stopped for it */
	if (!send_say(line, sendlink_taken(line, sizeof line, n))) {
		fprintf(stderr, "portkeys: an app's send %u (%s): the keeper does not listen; no page\n", n, name);
		return;
	}
	fprintf(stderr, "portkeys: an app's send %u, from %s\n", n, name);
	send_n = n;
	menu_arg2 = file;
	menu_show_as(PORT_MENU_SEND_ARG);
	menu_arg2 = NULL;
	/* No page was started (nothing holds the display, no launcher to
	 * show one): refused, and the app was at most paused and went on */
	send_ended(false, 0);
}

/* Once a pass: `revents` is poll's word on the keeper's pipe, -1 where it
 * was not asked. What one read gives, a request at a time: the bytes left
 * in the pipe are the next pass's. */
static void send_tick(int revents)
{
	char buf[SENDLINK_LINE], name[64], file[160];
	size_t at = 0;
	unsigned n = 0;
	ssize_t r;
	bool got;

	if (send_fd < 0 || revents <= 0) return;
	if ((r = read(send_fd, buf, sizeof buf)) <= 0) return;
	while (at < (size_t)r) {
		at += pk_send_feed(&SEND, send_dir, buf + at, (size_t)r - at, &got, &n, name, sizeof name, file, sizeof file);
		if (got) send_show(n, name, file);
	}
}

/* ---- your PICO-8's hotkeys -------------------------------------------------
 *
 * SELECT held and one more button, the player's own (src/hotkeys.h,
 * DESIGN.md 11.61), over your PICO-8 as over a Diatom game: the launcher
 * hands over the table in force for the cart (src/portmenu.h's
 * PORT_KEYS_FILE), the joypad's events go through Diatom's chord rule as
 * they are read (key_seen, tools/pkhot.c), and what they ask for is done
 * here after the pass (hot_do). PICO-8 sees neither SELECT nor the button
 * of a chord: it reads the pad portkeys gives it (below, vpad_*).
 *
 *   Screenshot     PICO-8's own 128 x 128 picture, as Diatom writes fake08's,
 *                  to Screenshots/PICO-8/<the cart> <time>.png, and the
 *                  pop-up with the shot in it (shot_take); a buzz and the
 *                  shutter as the frame is taken (shot_feel)
 *   Reset Game     asked first, as over a game: PICO-8 stopped and the
 *                  launcher's question over its frame (menu_show_as with
 *                  PORT_MENU_RESET_ARG); Reset is CTRL-R (pkkbd.h)
 *   Quit           as the menu's Quit: USR2 to launch.sh
 *   Next Shader,   the system's rows stepped (shader_next, display_next)
 *   Next Display
 *
 * Quick Save, Quick Load, Faster and Slower are no acts here (PKHOT_LIVE). */
static pkhot HOT;
static unsigned hot_pending;     /* the acts this pass's events made */
static char shots[1024];         /* PORT_KEYS_FILE's shots: the folder and the cart's name */

/* Auto Off over your PICO-8 (src/idle.h, the launcher's own clock): MENU >
 * Auto Off's time with no key pressed on any device, the charger and a
 * recording of the screen (P.on) holding it,
 * and the program ends and the handheld powers off as for POWER (end_port).
 * A game resumes where it was after Diatom's Auto Off; PICO-8 has no state
 * to come back to, so play since the cart's last save is lost, as with
 * POWER. idle_c.seconds is 0 over every other program (keys_load). */
static idle_clock idle_c;
static bool idle_input, idle_charging, idle_fired;
static void vpad_update(void);

/* A share that nobody touches, over any port (src/shareidle.h). A share to a
 * TV does not go into a port; the quiet speaker above (tv_quiet) is what holds
 * if one is found all the same: the speaker is still given back. The launcher
 * is gone, and only this program sees the keys. The same clock says since
 * when none came, over every port though Auto Off runs over your PICO-8
 * alone; MP4 playing behind the port is use, as in the launcher. The hour,
 * then the pop-up, then the share's programs are told to end; the launcher
 * that comes back takes away what they leave.
 *
 * Whether one runs is looked at every SCREENSHARE_LOOK_MS, and only while one does is the loop woken inside the
 * clock's gap. The buttons of the handheld's own joypad count, and not its
 * sticks, which this program reads for PICO-8 alone. */
#define SCREENSHARE_LOOK_MS 5000
static screenshare_alone screenshare_left;
static bool screenshare_runs;
static long screenshare_look_at;

static int screenshare_alone_wait(void) { return screenshare_runs ? (int)IDLE_GAP_MS - 100 : -1; }

/* Once a pass, after idle_tick read the clock */
static void screenshare_alone_tick(long now)
{
	bool plays;

	if (now - screenshare_look_at >= 0) {
		screenshare_runs = screenshare_runs_now(sharesign_tv_beside());
		screenshare_look_at = now + SCREENSHARE_LOOK_MS;
	}
	plays = screenshare_runs && pk_mp4_heard(&BO);
	if (plays) idle_use(&idle_c, (unsigned)now);
	switch (screenshare_alone_step(&screenshare_left, screenshare_runs, plays, idle_unused_ms(&idle_c, (unsigned)now), (unsigned)now)) {
	case SCREENSHARE_ALONE_SAY:
		fprintf(stderr, "portkeys: no key for an hour, the share ends\n");
		EN.due = true;
		break;
	case SCREENSHARE_ALONE_END:
		screenshare_programs_end(sharesign_tv_beside());
		break;
	case SCREENSHARE_ALONE_NOTHING:
		break;
	}
}

/* ---- a share that goes on over the port (src/sharetie.h) ---------------------
 *
 * The launcher handed it over as it left, and this program holds it for as long
 * as the port is there: its sign is the pill above, the capture is started here
 * for who comes to watch, and as this program ends the launcher that starts
 * takes the share back. The hold is asked for through the first seconds: the
 * sender makes the pipe as the launcher lets go.
 *
 * Where the sign is not on the panel nobody is shown the port. A port with a
 * pointer of its own, and one whose display takes no window, never have it: the
 * sender is told, and has a page that says so. So is one whose sign is not up
 * for a time that no program needs to open its display. */
#define SHARE_HOLD_MS   10000       /* that the pipe is looked for */
#define SHARE_BARE_MS   15000       /* with no sign up, wanted */
#define SHARE_TICK_MS   100

/* True where it was said, or need not be */
static void screenshare_told(bool blind)
{
	if (SH.fd < 0 || SH.blind == blind) return;
	if (!sharetie_say(SH.fd, blind ? TIE_BLIND : TIE_SEES)) return;
	fprintf(stderr, "portkeys: the share %s\n", blind ? "cannot show this port: a page says so" : "shows the port");
	SH.blind = blind;
}

/* The launcher's menu goes up, with a display and a sign of its own */
static void screenshare_sees(void)
{
	screenshare_told(false);
	SH.bare = 0;
}

/* The capture for who comes to watch: it is in this program's own folder */
static void capture_beside(void)
{
	char at[600];
	const ssize_t n = readlink("/proc/self/exe", at, sizeof at - 1);
	char *slash;

	at[n > 0 ? n : 0] = '\0';
	if (!(slash = strrchr(at, '/'))) return;
	*slash = '\0';
	if (!sysrec_capture(at)) fprintf(stderr, "portkeys: the capture did not start: %s\n", strerror(errno));
}

/* Each pass; how long until the next is due, -1 for no share */
static int screenshare_hold_tick(long now)
{
	const bool wanted = P.on && recpill_live(P.share), up = wanted && pill_wanted() && S.on && S.rec;

	if (!SH.began) SH.began = now ? now : 1;
	if (SH.fd >= 0 && !sharetie_held(SH.fd)) {
		/* It ended; or the pipe was opened as the sender made the next */
		close(SH.fd);
		SH.fd = -1;
		SH.blind = false;
		SH.began = now;
	}
	if (SH.fd < 0) {
		if (now - SH.began >= SHARE_HOLD_MS) return -1;
		SH.fd = sharetie_hold(SHARETIE_PATH, TIE_PORT);
		if (SH.fd < 0) return SH.fd = -1, SHARE_TICK_MS;
		fprintf(stderr, "portkeys: holds the share\n");
		SH.watched = false;
	}
	/* With nobody to read it the capture has ended (src/sysrec.h) */
	if (wanted && !SH.watched) capture_beside();
	SH.watched = wanted;
	if (!wanted || up) SH.bare = 0;
	else if (!SH.bare) SH.bare = now ? now : 1;
	screenshare_told(wanted && !up && (!pill_wanted() || now - SH.bare >= SHARE_BARE_MS));
	return SHARESIGN_SOON_MS;
}

/* The shutter of every voice, read now so a shot reads no card
 * (shot_feel): res/sounds beside this program, as the launcher's; once */
static void shutter_load(void)
{
	static bool loaded;
	char dir[600];
	ssize_t len;
	char *slash;

	if (loaded) return;
	loaded = true;
	len = readlink("/proc/self/exe", dir, sizeof dir - 16);
	slash = len > 0 ? (dir[len] = '\0', strrchr(dir, '/')) : NULL;
	if (slash) snprintf(slash, sizeof dir - (size_t)(slash - dir), "/res/sounds");
	if (!slash || !pkshutter_load(dir))
		fprintf(stderr, "portkeys: no shutter for a screenshot (%s)\n", slash ? dir : "no path");
}

static void mk_keys_load(void);

static void keys_load(void)
{
	char line[1100], run[256] = "";
	FILE *f;

	pkhot_set(&HOT, NULL);
	idle_c.seconds = 0;
	shots[0] = '\0';
	/* MENU's chords over every port, and where their screenshot goes */
	mk_keys_load();
	if ((f = fopen(PORT_KEYS_FILE, "r"))) {
		while (fgets(line, sizeof line, f)) {
			line[strcspn(line, "\n")] = '\0';
			if (!strncmp(line, "hotkeys\t", 8)) snprintf(run, sizeof run, "%.255s", line + 8);
			else if (!strncmp(line, "shots\t", 6)) snprintf(shots, sizeof shots, "%.1023s", line + 6);
		}
		fclose(f);
	}
	if (!menu_tag || !port_hotkeys(menu_tag)) {
		run[0] = '\0';
		/* No shutter is read for an app: none is played over one (shot_feel) */
		if (shots[0] && !app_mode) shutter_load();
		/* Over an app, the launcher's MENU > Auto Off (idle_tick): an app
		 * is told to leave and has its moment to save, where a port has
		 * none; one that the player only watches holds it (awake_look) */
		if (app_mode) {
			idle_c.seconds = pk_db_get(db, "autooff", 120);
			fprintf(stderr, "portkeys: over an app, Auto Off %d s\n", idle_c.seconds);
		}
		return;
	}
	if (run[0] && !pkhot_set(&HOT, run))
		fprintf(stderr, "portkeys: hotkeys \"%s\" not read; none\n", run);
	if (shots[0]) shutter_load();
	/* The launcher's MENU > Auto Off: two minutes until the player sets it
	 * (src/main.c's auto_off_load) */
	idle_c.seconds = pk_db_get(db, "autooff", 120);
	fprintf(stderr, "portkeys: hotkeys %s, Auto Off %d s\n", HOT.on ? run : "none", idle_c.seconds);
	/* The pad PICO-8 reads, for as long as a hotkey has a key (vpad_update) */
	vpad_update();
}

/* ---- the screenshot (tools/pkshot.h) ---- */

/* Every folder of `path` but its last part, made as needed */
static void make_dirs(const char *path)
{
	char d[1300];
	size_t i;

	snprintf(d, sizeof d, "%s", path);
	for (i = 1; d[i]; i++) {
		if (d[i] != '/') continue;
		d[i] = '\0';
		mkdir(d, 0755);
		d[i] = '/';
	}
}

/* PICO-8's 128 x 128 out of the frame on the panel (pkshot_pick), in the
 * rect the Display mode in force draws it in (src/p8draw.h, display.PICO8
 * read now: a start again can have changed it) */
static uint8_t g_shot[PKSHOT_BYTES];

static void shot_pick(const frame_map *m)
{
	char key[64], mode[32];
	const bool turned = m->h > m->w;
	dmode_rect r;

	snprintf(key, sizeof key, "display.%s", menu_tag);
	pkset_text(db, key, mode, sizeof mode);
	p8_draw_rect(mode[0] ? mode : NULL, (int)(turned ? m->h : m->w), (int)(turned ? m->w : m->h), P8_NEG_OK, &r);
	pkshot_pick(m->px, (int)m->w, (int)m->h, m->pitch, &r, g_shot);
}

/* The pop-up, "Screenshot saved" and the folder, with the shot laid in the
 * square the launcher left for it (PORT_SHOT_LIGHT, src/notice.h's `slot`):
 * nearest pixels, at the theme the bar would be in now */
static struct {
	uint32_t *px[DS_THEMES], *show;   /* as the launcher left it, and with the shot */
	int w[DS_THEMES], h[DS_THEMES], slot[DS_THEMES][4];
} SN;

static void shot_notice_load(void)
{
	SN.px[DS_LIGHT] = dtov_read(PORT_SHOT_LIGHT, &SN.w[DS_LIGHT], &SN.h[DS_LIGHT], SN.slot[DS_LIGHT]);
	SN.px[DS_DARK] = dtov_read(PORT_SHOT_DARK, &SN.w[DS_DARK], &SN.h[DS_DARK], SN.slot[DS_DARK]);
}

/* Its size in a theme, 0 x 0 for none, for the buffers (notice_bytes) */
static void shot_notice_size(int theme, int *w, int *h)
{
	*w = SN.px[theme] ? SN.w[theme] : 0;
	*h = SN.px[theme] ? SN.h[theme] : 0;
}

static void shot_popup(void)
{
	const int t = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);
	const int *sl = SN.slot[t], side = sl[2];
	const int w = SN.w[t], h = SN.h[t];

	if (!SN.px[t] || side <= 0 || sl[0] + side > w || sl[1] + side > h) {
		fprintf(stderr, "portkeys: no pop-up for the screenshot\n");
		return;
	}
	free(SN.show);
	if (!(SN.show = malloc((size_t)w * h * 4))) return;
	memcpy(SN.show, SN.px[t], (size_t)w * h * 4);
	pkshot_lay(SN.show, w, h, sl, g_shot);
	notice_show(SN.show, w, h, 1500);
}

/* Both notes go through the slice player. A volume pop holds only
 * 100 ms, and on a shared output the ring can be smaller still. */
static void viewer_sound(bool join)
{
	pk_feel f;

	if (app_mode) return;
	pk_shot_feel(db, access("/proc/asound/card1/usbid", F_OK) == 0, jack_in() == 1, app_mode, &f);
	if (f.voice < 0 || f.voice >= DS_VOICES) return;
	if (!pkshutter_cue(viewer_pcm[f.voice][join], viewer_frames[f.voice][join], f.device, f.left, f.right))
		fprintf(stderr, "portkeys: viewer sound dropped\n");
}

/* Felt and heard as the frame is taken, never after the file (tools/pkfeel.h,
 * DESIGN.md 11.61), as a shot in a Diatom game is: the buzz (buzz) at MENU >
 * Sound > Rumble's share, and the shutter (tools/pkshutter.h) while MENU >
 * UI Sounds is a voice, on its own thread into the mix PICO-8 plays into,
 * beside it. Neither stops PICO-8 nor touches its sound, nor the frame
 * picked. The settings are read now: the in-game menu can change them.
 *
 * Over an app the shutter is silent, and the pop-up with the shot in it
 * says alone that the picture was taken (shot_take). The mix is shared
 * memory that every program playing into it writes (alsa-lib's dmix), an
 * app in its box too, and a program that joins the mix takes the sound's
 * format and its channels from that memory as it finds them. So this
 * process, which has every right, never opens the sound's device while an
 * app runs: pk_shot_feel gives no voice there. */
static void shot_feel(void)
{
	pk_feel f;

	pk_shot_feel(db, access("/proc/asound/card1/usbid", F_OK) == 0, jack_in() == 1, app_mode, &f);
	buzz(f.buzz_pct, "screenshot");
	if (app_mode)
		fprintf(stderr, "portkeys: no shutter over an app\n");
	else if (f.voice < 0)
		fprintf(stderr, "portkeys: no shutter (UI Sounds Off)\n");
	else if (!pkshutter_play(f.voice, f.device, f.left, f.right))
		fprintf(stderr, "portkeys: no shutter: %s\n", pkshutter_busy() ? "the last one still sounds" : "none was read");
}

/* The shot out of the frame `m`: your PICO-8's own 128 x 128 picture
 * (shot_pick), or the whole frame turned back to landscape into `*whole`,
 * its size in *w and *h, with the pop-up's thumbnail; false on no memory */
static bool shot_read(const frame_map *m, bool p8, uint8_t **whole, int *w, int *h)
{
	if (p8) {
		shot_pick(m);
		return true;
	}
	if (!(*whole = pkshot_frame(m->px, (int)m->w, (int)m->h, m->pitch, w, h))) return false;
	pkshot_thumb(*whole, *w, *h, g_shot);
	return true;
}

/* The shot on a framebuffer panel (pkdev_menu_fb): the page fb0's pan
 * shows, as the in-game menu keeps it (tools/pkfb.h), read and nothing
 * written. Landscape on every such panel: the Smart Pro's kernel turns the
 * page onto its panel after (its G2D), so the page is the program's frame. */
static bool shot_fb(bool p8, uint8_t **whole, int *w, int *h)
{
	frame_map m;
	pkfb fb;
	bool ok;

	if (!pkfb_open(&fb, pkdev_menu_fb)) {
		fprintf(stderr, "portkeys: screenshot: %s cannot be read (%s)\n", pkdev_menu_fb, strerror(errno));
		return false;
	}
	ok = pkfb_keep(&fb) && fb.xrgb;
	if (ok) {
		memset(&m, 0, sizeof m);
		m.dmabuf = -1;
		m.px = fb.kept;
		m.w = fb.w;
		m.h = fb.h;
		m.pitch = fb.line;
		ok = shot_read(&m, p8, whole, w, h);
	} else {
		fprintf(stderr, "portkeys: screenshot: the frame on the panel cannot be read (%u bits a pixel)\n",
		        fb.bpp);
	}
	pkfb_close(&fb);
	return ok;
}

/* A shot read and not written yet: the whole frame in RGB, or NULL for your
 * PICO-8's own picture, which is in g_shot as every shot's small one is */
typedef struct {
	bool     p8;
	uint8_t *whole;
	int      w, h;
} shot;

/* The frame on the panel, into `s`; false when it could not be read */
static bool shot_frame(shot *s)
{
	struct drm_mode_crtc c;
	frame_map m;
	bool mine, ok;

	memset(s, 0, sizeof *s);
	/* Your PICO-8's own 128 x 128 picture, as Diatom writes fake08's; over
	 * any other port the whole frame, turned back to landscape, as a game's
	 * shot is the game's own frame */
	s->p8 = menu_tag && port_hotkeys(menu_tag);
	/* A framebuffer panel: no master to borrow (pkfb.h) */
	if (pkdev_menu_fb) return shot_fb(s->p8, &s->whole, &s->w, &s->h);
	/* The display borrowed for the bar, or a master's copy for the read */
	mine = !held();
	if (mine && !master_copy_settled()) {
		fprintf(stderr, "portkeys: screenshot: no program holds the display\n");
		return false;
	}
	memset(&c, 0, sizeof c);
	c.crtc_id = G.crtc;
	ok = ioctl(G.fd, DRM_IOCTL_MODE_GETCRTC, &c) == 0 && c.fb_id && frame_open(c.fb_id, &m);
	if (ok) {
		ok = shot_read(&m, s->p8, &s->whole, &s->w, &s->h);
		frame_close(&m);
	}
	if (mine) let_go_after();
	return ok;
}

/* The file a shot or a recording of now goes in, its folder made */
static void shot_name(char *path, size_t n, const char *end)
{
	time_t t = time(NULL);
	char when[32];
	struct tm tm;

	/* A recording's is the first second from now that no other has */
	do {
		localtime_r(&t, &tm);
		strftime(when, sizeof when, "%Y-%m-%d %H.%M.%S", &tm);
		snprintf(path, n, "%s %s.%s", shots, when, end);
		t++;
	} while (!strcmp(end, "mp4") && recp_taken(path));
	make_dirs(path);
}

/* Felt, heard, written and said */
static void shot_put(shot *s)
{
	char path[1200], tmp[1210];
	uint8_t *png;
	size_t len = 0;
	bool ok;
	int fd;

	shot_feel();
	shot_name(path, sizeof path, "png");
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	png = s->p8 ? pkshot_png(g_shot, P8_SCREEN, P8_SCREEN, &len) : pkshot_png(s->whole, s->w, s->h, &len);
	free(s->whole);
	s->whole = NULL;
	fd = png ? open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644) : -1;
	ok = fd >= 0 && write_all(fd, png, len);
	if (fd >= 0 && close(fd)) ok = false;
	ok = ok && rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	free(png);
	fprintf(stderr, "portkeys: screenshot %s %s\n", ok ? "written" : "failed", path);
	if (ok) shot_popup();
}

static int rec_wait = -1;       /* rec_tick's last answer, for the loop's poll */

static bool shot_folder(void)
{
	if (!shots[0]) fprintf(stderr, "portkeys: screenshot: no folder handed over\n");
	return shots[0] != '\0';
}

static void shot_take(void)
{
	shot s;

	if (shot_folder() && shot_frame(&s)) shot_put(&s);
}

/* ---- the screen recorded (src/sysrec.h, DESIGN.md 11.61) --------------------
 *
 * MENU's screenshot held DS_MS_HOLD_RECORD, as on every screen: the screen is
 * recorded, and pressed again the recording ends. The press's frame waits for
 * what the press was, and is the screenshot as it is let go. The two programs
 * that record are nobody's children, so one begun on the home goes on here
 * and one begun here goes on after: this side asks after it four times a
 * second while there is one, and says how it ended. */
#define REC_LOOK_MS 250
#define REC_LATE_MS 4000

static struct {
	char programs[600];          /* the launcher's folder, "" where nothing records */
	bool runs;
	bool known;                  /* rec_tick has looked: `runs` is so, and no guess */
	bool ending;                 /* asked to end, and not over yet */
	long due;
	bool waits, read;            /* the chord is down, and its frame was read */
	shot s;
	uint8_t small[PKSHOT_BYTES]; /* a frame of the recording, for its pop-up */
	bool has_small;
	uint32_t *show;
	const char *late;            /* a pop-up whose picture is still being made */
	long late_till;
	int64_t said;                /* sharesign_first's */
} RC;

/* Its pop-ups made now, beside the program (src/portmenu.h's PORT_REC_ARG),
 * for whenever it ends */
static void rec_popups_make(void)
{
	static bool made;
	char folder[1024], *cut, *head;
	pid_t p;

	if (made || !menu_elf || !shots[0]) return;
	made = true;
	/* "Screenshots/Ports" of the folder and the game's name */
	snprintf(folder, sizeof folder, "%s", shots);
	if ((cut = strrchr(folder, '/'))) *cut = '\0';
	head = strstr(folder, "/Screenshots/");
	if ((p = fork()) == 0) {
		/* Twice, so init has it and nobody waits for it */
		if (fork() == 0) {
			(void)!nice(10);
			execl(menu_elf, menu_elf, PORT_REC_ARG, head ? head + 1 : folder, (char *)NULL);
		}
		_exit(0);
	}
	while (p > 0 && waitpid(p, NULL, 0) < 0 && errno == EINTR) {}
}

static void rec_start_look(void)
{
	char *slash;
	char p[620];

	if (!menu_elf) return;
	snprintf(RC.programs, sizeof RC.programs, "%.599s", menu_elf);
	if ((slash = strrchr(RC.programs, '/'))) *slash = '\0';
	snprintf(p, sizeof p, "%s/zycap", RC.programs);
	/* The pill's words are there where the launcher offers a recording
	 * (src/record.c, record_words_port) */
	if (!slash || access(p, X_OK) || access(PORT_REC_WORDS, F_OK)) {
		RC.programs[0] = '\0';
		return;
	}
	/* One older than this port */
	RC.runs = true;
}

static bool rec_popup_show(const char *what)
{
	const int t = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);
	int w = 0, h = 0, slot[4];
	char path[128];

	snprintf(path, sizeof path, PORT_REC_POPUP, what, t == DS_LIGHT ? "light" : "dark");
	if (N.own && N.own == RC.show) notice_show(NULL, 0, 0, 0);
	free(RC.show);
	RC.show = dtov_read(path, &w, &h, slot);
	if (!RC.show) return false;
	if (slot[2] > 0 && slot[0] + slot[2] <= w && slot[1] + slot[2] <= h && RC.has_small)
		pkshot_lay(RC.show, w, h, slot, RC.small);
	/* Buffers made for smaller ones are made again */
	if (!pkdev_layer && G.fd >= 0 && (size_t)((h + 15) / 16 * 16) * 4 * (size_t)w > G.size) release(false);
	notice_show(RC.show, w, h, 1500);
	return true;
}

/* The first one of a port may be asked for as the pictures are being made
 * (rec_popups_make): it is shown once it is there (rec_tick) */
static void rec_popup(const char *what)
{
	RC.late = rec_popup_show(what) ? NULL : what;
	RC.late_till = now_ms() + REC_LATE_MS;
}

/* The press's frame, small, for the recording's pop-up */
static void rec_small(void)
{
	memcpy(RC.small, g_shot, sizeof RC.small);
	RC.has_small = true;
}

static int rec_tick(long now, int64_t keys_ms);

/* The screenshot's button, MENU's or your PICO-8's, while a recording runs: it
 * ends at the press, and there is no screenshot, nor one while it is saved.
 * False with none, for the screenshot. */
static bool rec_pressed(void)
{
	shot s;

	if (!RC.programs[0]) return false;
	if (!RC.known) (void)rec_tick(now_ms(), 0);
	if (!RC.runs) return false;
	if (RC.ending) return true;
	RC.ending = true;
	fprintf(stderr, "portkeys: the recording: the screenshot's button, it ends\n");
	sysrec_stop();
	if (shot_frame(&s)) {
		rec_small();
		free(s.whole);
	}
	return true;
}

/* The hold: one begins */
static void rec_held(void)
{
	char path[1200];

	if (RC.runs) return;                 /* begun elsewhere under the hold */
	if (RC.read) rec_small();
	if (!shot_folder()) return;
	rec_popups_make();
	if (sharesign_first(&RC.said, now_ms())) {
		rec_popup("shared");
		return;
	}
	shot_name(path, sizeof path, "mp4");
	if (!sysrec_start(RC.programs, path, 30)) {
		rec_popup("failed");
		return;
	}
	fprintf(stderr, "portkeys: recording %s\n", path);
	RC.runs = true;
	RC.ending = false;
	RC.due = 0;
}

/* What the capture may see here (src/capshare.h): the launcher is gone, and
 * with no program saying the screen may be seen it is hidden. This one is
 * there as long as the port is, and draws no secret of its own. Over a program
 * that is not to be seen it is there and never says so, which hides whatever
 * another says: the menu and the lock over it are the launcher's, which joins
 * by itself, and have the program's picture behind them. */
#define CAP_ASK_MS 2000             /* one begun from a phone; one from here is known (RC.runs) */

static int cap_tick(long now)
{
	static long due;
	const int every = RC.runs || SH.fd >= 0 ? REC_LOOK_MS : CAP_ASK_MS;

	if (capsay_on()) capsay_look();
	if (!capsay_on() && (now - due >= 0 || due - now > every)) {
		due = now + every;
		if (capsay_open("portkeys") && port_seen(menu_tag) && !capsay_clear()) capsay_close();
	}
	return capsay_on() ? -1 : due > now ? (int)(due - now) : 0;
}

/* The chord pressed */
static void shot_pressed(void)
{
	if (rec_pressed()) return;
	if (!RC.programs[0]) {
		shot_take();
		return;
	}
	if (RC.waits || !shot_folder()) return;
	RC.waits = true;
	RC.read = shot_frame(&RC.s);
}

/* The handheld turns off, or runs flat: it ends now, to be on the card before
 * the card goes, as from the launcher (sysrec_off) */
static void rec_off(void)
{
	if (RC.runs) sysrec_stop();
}

/* Each pass: what the chord came to (`keys_ms` on the buttons' clock), and the
 * recording there is. How long until there is more to do, -1 for nothing */
static int rec_tick(long now, int64_t keys_ms)
{
	int wait = -1;

	/* The menu that was up can have begun one, or ended this one */
	if (menu_was && RC.programs[0]) {
		RC.runs = true;
		RC.due = now;
	}
	menu_was = false;
	if (RC.waits) {
		const int held = pkkeys_shot_hold(&K, keys_ms);

		if (held < 0) {
			RC.waits = false;
			if (RC.read) shot_put(&RC.s);
		} else if (held >= DS_MS_HOLD_RECORD) {
			RC.waits = false;
			free(RC.s.whole);
			RC.s.whole = NULL;
			rec_held();
		} else {
			wait = DS_MS_HOLD_RECORD - held;
		}
	}
	if (RC.runs) {
		if (now - RC.due >= 0) {
			sysrec r;

			RC.due = now + REC_LOOK_MS;
			RC.known = true;
			sysrec_look(&r);
			if (r.state == SYSREC_ON) rec_popups_make();
			else RC.runs = RC.ending = false;
			pill_set(RC.runs, r.hidden, r.ms, now);
			if (sysrec_fewer(&r, r.ms)) pill_again(now, 1);
			if (r.state == SYSREC_ENDED) {
				fprintf(stderr, "portkeys: the recording: %s, %ld ms%s%s%s\n",
				        r.saved ? "saved" : r.cut ? "cut short" : "not saved", r.ms,
				        r.big ? ", its file at 4 GB" : r.full ? ", the card is full" : "", r.why[0] ? ": " : "", r.why);
				/* One cut short is made whole by the launcher, which says how it went */
				rec_popup(r.cut ? "cut" : r.saved ? r.big ? "big" : r.full ? "full" : "saved" : r.full ? "none" : "failed");
				RC.has_small = false;
			}
		}
		if (RC.runs && (wait < 0 || wait > RC.due - now)) wait = RC.due > now ? (int)(RC.due - now) : 0;
	}
	/* Asked for in the menu, which has gone; the program is on the panel */
	if (menu_rec) {
		menu_rec = false;
		if (RC.programs[0] && !RC.runs) {
			RC.read = false;
			rec_held();
			wait = 0;
		}
	}
	if (RC.late) {
		if (rec_popup_show(RC.late)) {
			RC.late = NULL;
		} else if (now >= RC.late_till) {
			fprintf(stderr, "portkeys: no pop-up for the recording (%s)\n", RC.late);
			RC.late = NULL;
		} else if (wait < 0 || wait > REC_LOOK_MS) {
			wait = REC_LOOK_MS;
		}
	}
	if (!RC.runs) {
		pill_share(now);
		if (wait < 0 || wait > SHARESIGN_LOOK_MS) wait = SHARESIGN_LOOK_MS;
	}
	{
		const int cap = cap_tick(now);

		if (cap >= 0 && (wait < 0 || cap < wait)) wait = cap;
	}
	return wait;
}

/* ---- MENU's chords over a port (src/menukeys.h, DESIGN.md 11.61) ----------
 *
 * MENU held and one more button, as on every screen and in a game: MENU+L1
 * the screenshot (shot_take), MENU+L2 the lock, until the player gives them
 * others (MENU > System > Hotkeys, the launcher's database). pkkeys judges
 * them by the handheld's own table (its profile's, src/device/<id>_input.h), so MENU
 * then opens nothing as it is let go, and MENU alone still opens the menu.
 *
 * The lock is the launcher's own, as on every screen and over a Diatom game
 * (on my R36S, 2026-12-03: it behaves like the other locks, the screen dark
 * and the pop-up for holding START+SELECT). The program stops where it is and
 * the launcher starts for the lock alone, as for the in-game menu
 * (menu_show_as with PORT_MENU_LOCK_ARG, src/portmenu.h): its panel and how to
 * open it as it locks and at each press, the screen dark between, the volume
 * keys through, SELECT and START held for Hold to Unlock
 * (src/menukeys_screen.c's lock_run, src/mp4lock.h's rules). Opened, the
 * program goes on where it was, with nothing pressed for the lock in its
 * queues; Auto Off or the battery run flat while it is locked end it and turn
 * the handheld off as POWER over its menu does. The backlight is the
 * launcher's, on each handheld its own (plat_backlight). */

/* The chords' keys, and Hold to Unlock for the log, as the launcher keeps
 * them */
static void mk_keys_load(void)
{
	mk_table t;

	pk_menu_keys_load(db, &t);
	pkkeys_use(&K, &DEV.input);
	pkkeys_menu_keys(&K, hk_button(t.key[MK_SHOT]), hk_button(t.key[MK_LOCK]));
	fprintf(stderr, "portkeys: MENU's chords: +%s the screenshot, +%s the lock, %u ms to unlock\n",
	        hk_key_name(t.key[MK_SHOT]), hk_key_name(t.key[MK_LOCK]), t.hold_ms);
	/* The MENU Button: R3, L3 or SELECT held is MENU here too. As the
	 * launcher left it beside its socket (src/ctl.h's CTL_MENU_NAME): its
	 * choice for the handheld the boot named, which on an image that
	 * carries more than one (the R36H on the R36S's) is not this build's
	 * own profile. With no word left, the database's for this build's */
	{
		char w[16];
		mb_choice c;
		const bool left = ctl_menu_read(ctl_dir(), w, sizeof w) && mb_of_word(w, &c);

		if (!left) c = pk_menu_button_load(db, &DEV);
		pkkeys_menu_as(&K, mb_stand_in(c));
		fprintf(stderr, "portkeys: MENU Button %s (%s)\n", mb_word(c), left ? "the launcher's" : "the database's");
	}
}

/* MENU's lock over the program: 1 when the launcher locked over it, and the
 * keys here start again from what is down (the loop) */
static int lock_show(void)
{
	return menu_show_as(PORT_MENU_LOCK_ARG);
}

/* Next Shader over your PICO-8: the shader its library draws (src/p8fx.h)
 * stepped on round the ones PICO-8 is offered, kept as the shelf's Shader
 * row keeps it (shader.PICO8) and in the file the library reads, so it
 * shows at once; and named over the game as Diatom's is ("Shader / CRT"),
 * the pop-up the launcher rendered for each as it handed over
 * (PORT_SHADER_POPUP), at the theme the bar would be in now */
static uint32_t *shader_px;

static void shader_next(void)
{
	char name[32], path[128];
	int t, w = 0, h = 0;

	if (!p8fx_next_shader(db, name, sizeof name)) {
		fprintf(stderr, "portkeys: Next Shader, but the settings cannot be written\n");
		return;
	}
	fprintf(stderr, "portkeys: hotkey, Next Shader: %s\n", name);
	t = pkset_bar_theme(appearance_read ? appearance_word : NULL, time(NULL), THEME_FILE);
	snprintf(path, sizeof path, PORT_SHADER_POPUP, name, t == DS_DARK ? "dark" : "light");
	free(shader_px);
	if ((shader_px = dtov_read(path, &w, &h, NULL))) notice_show(shader_px, w, h, 1500);
	else fprintf(stderr, "portkeys: no pop-up for %s\n", name);
}

/* Next Display over your PICO-8: a new mode means PICO-8 starts again, so
 * PICO-8 is stopped as for the menu and the launcher steps the Display row
 * and asks first, as the menu's Display row does (PORT_MENU_DISPLAY_ARG):
 * Start Again is PORT_MENU_RESTART, the program started again in the new
 * mode (launch.sh), Cancel the game on where it was. 1 when it was up. */
static int display_next(void)
{
	fprintf(stderr, "portkeys: hotkey, Next Display: asked first\n");
	return menu_show_as(PORT_MENU_DISPLAY_ARG);
}

/* What this pass's hotkeys asked for, in Diatom's order (diatom/src/main.c):
 * the screenshot, the next shader and display, then Reset Game and Quit. 1
 * when a menu was up, and the keys here are then to be read again. */
static int hot_do(unsigned acts)
{
	int menu = 0;

	if (acts & (1u << CHORD_SHOT)) {
		fprintf(stderr, "portkeys: hotkey, Screenshot\n");
		if (!rec_pressed()) shot_take();
	}
	if (acts & (1u << CHORD_SHADER)) shader_next();
	if (acts & (1u << CHORD_DISPLAY)) menu |= display_next();
	if (acts & (1u << CHORD_QUIT)) {
		pid_t parent = getppid();

		fprintf(stderr, "portkeys: hotkey, Quit\n");
		if (parent > 1) kill(parent, SIGUSR2);
	} else if (acts & (1u << CHORD_RESET)) {
		fprintf(stderr, "portkeys: hotkey, Reset Game: asked first\n");
		menu |= menu_show_as(PORT_MENU_RESET_ARG);
	}
	return menu;
}

/* ---- the pad PICO-8 reads, while it has hotkeys (tools/pkvpad.h) ----------
 *
 * portkeys grabbed no pad: SELECT and a chord's button reached the cart as
 * they reached portkeys, so SELECT+A for a screenshot was A, New Game, too
 * (device test, rc.5). So while a hotkey has a key over your PICO-8,
 * portkeys holds the joypad (EVIOCGRAB: its events come here alone) and
 * gives PICO-8 a pad of its own, fed the joypad's buttons as Diatom's core
 * is fed them under chord.h's rule (pkhot_out), each as it is read: a chord
 * never reaches the cart, every other press does, in its order.
 *
 * Never a dead pad. The joypad is held only once PICO-8 has this pad open
 * (looked for among the files of the program's group) and nothing is down on
 * it, so no press is half PICO-8's; and let go of at once when PICO-8 closes
 * the pad, before the in-game menu (whose launcher reads the joypad), when
 * the hotkeys go, and as this ends. The kernel lets go of a grab and takes a
 * uinput pad away with the process, so a crash leaves PICO-8 the joypad as
 * before (it has it open all along, merged with this one into its player 1:
 * merge_joysticks 2, sd/zyperos/PICO-8.sh). While it holds the joypad,
 * zyhome, which reads it, hears nothing, so MENU+START held is this
 * process's then: zyhome's way out for a port (CTL_HOME_FLAG, USR2), and so
 * is START+SELECT held (pad_rescue). An
 * injected press (px2-input) still comes here: a write to the joypad's node
 * reaches the one holding it.
 *
 * The left stick too, where the handheld has one (DEV's: the R36S's, the
 * Smart Pro's), for the cart's Left Stick as D-pad (src/lstick.h): the pad has
 * its two axes (tools/pkvpad.h), and each move of the joypad's is passed on
 * while the joypad is held (vpad_axis), in the pad's range. The joypad is
 * taken only with the stick at rest too (vpad_stick_rest), since PICO-8
 * keeps the last place the joypad said, and the pad's stick goes back to
 * the middle as the joypad is let go of. The mapping line names the axes
 * only while the setting is on (src/p8pad.h), so they are passed on either
 * way. */
static int vpad_fd = -1, vpad_pad = -1;   /* the pad PICO-8 reads; the joypad, held */
static char vpad_node[64];
static bool vpad_held, vpad_home;
static uint32_t vpad_sent;                /* what the pad PICO-8 reads shows */
static long vpad_looked, vpad_since;      /* PICO-8's files last looked at; the pad made */
static int64_t vpad_grab_ms;              /* when the joypad was taken, on the devices' clock */
static pid_t vpad_reader;                 /* the process of PICO-8's that has it open */
static zychord ZC;                        /* MENU+START, and START+SELECT: judged here while the joypad is held */
static zyrescue RESCUE;
static int vpad_wait = -1;                /* vpad_poll's last answer, for the loop's poll */
static bool vpad_stick;                   /* the pad has the left stick's axes */
static struct input_absinfo vpad_abs[2];  /* the joypad's left stick, x and y, as it was taken */

/* The joypad's left stick's axis `k`, 0 its x and 1 its y, as DEV names it */
static int stick_code(int k)
{
	return k ? DEV.input.stick[DEV_STICK_L].axis_y : DEV.input.stick[DEV_STICK_L].axis_x;
}

/* The pad's stick back in the middle */
static void vpad_stick_centre(void)
{
	if (!vpad_stick) return;
	pkvpad_axis(vpad_fd, 0, 0);
	pkvpad_axis(vpad_fd, 1, 0);
}

/* The joypad's left stick inside its dead middle, the larger of the
 * kernel's flat and the launcher's own (DEV's), its two axes' ranges kept
 * for vpad_axis; true where there is none. An axis the kernel does not
 * answer for is not passed on. */
static bool vpad_stick_rest(int pad)
{
	int k;

	if (!vpad_stick) return true;
	for (k = 0; k < 2; k++) {
		struct input_absinfo *a = &vpad_abs[k];
		long mid, off;
		int dead;

		if (ioctl(pad, EVIOCGABS(stick_code(k)), a) < 0 || a->maximum <= a->minimum) {
			memset(a, 0, sizeof *a);
			continue;
		}
		mid = ((long)a->minimum + a->maximum) / 2;
		off = (long)a->value - mid;
		dead = a->flat > DEV.input.stick[DEV_STICK_L].dead ? a->flat : DEV.input.stick[DEV_STICK_L].dead;
		if (off > dead || off < -dead) return false;
	}
	return true;
}

/* A move of the joypad's left stick, on to the pad PICO-8 reads while the
 * joypad is held */
static void vpad_axis(uint16_t code, int32_t value)
{
	const int k = code == stick_code(0) ? 0 : code == stick_code(1) ? 1 : -1;

	if (!vpad_held || !vpad_stick || k < 0 || vpad_abs[k].maximum <= vpad_abs[k].minimum) return;
	pkvpad_axis(vpad_fd, k, pkvpad_scale(value, vpad_abs[k].minimum, vpad_abs[k].maximum));
}

static void vpad_forward(void)
{
	const uint32_t out = pkhot_out(&HOT);

	if (!vpad_held || out == vpad_sent) return;
	if (pkvpad_put(vpad_fd, vpad_sent, out)) vpad_sent = out;
}

/* The joypad `fd` held by this program's file of it. That file may hold it
 * already: the in-game menu had the same one (pads_give), and the kernel
 * refuses a file its own second grab as it refuses another's. Let go of and
 * taken again then; another's stays another's, and is refused */
static bool pad_take(int fd)
{
	if (ioctl(fd, EVIOCGRAB, 1) == 0) return true;
	return errno == EBUSY && ioctl(fd, EVIOCGRAB, 0) == 0 && ioctl(fd, EVIOCGRAB, 1) == 0;
}

static void vpad_let_go(void)
{
	const int pad = vpad_pad;

	if (!vpad_held) return;
	vpad_rest();
	if (pad >= 0) ioctl(pad, EVIOCGRAB, 0);
}

static void vpad_rest(void)
{
	if (!vpad_held) return;
	pkvpad_put(vpad_fd, vpad_sent, 0);
	vpad_stick_centre();
	vpad_sent = 0;
	vpad_held = false;
	vpad_pad = -1;
	vpad_looked = 0;             /* looked at again at the next pass */
	fprintf(stderr, "portkeys: the joypad let go of, PICO-8 reads it again\n");
}

static void vpad_update(void)
{
	const bool want = menu_tag && port_hotkeys(menu_tag) && HOT.on && HOT.live;

	if (want && vpad_fd < 0) {
		vpad_stick = DEV.input.stick[DEV_STICK_L].present;
		vpad_fd = pkvpad_open("/dev/uinput", vpad_node, sizeof vpad_node, vpad_stick);
		vpad_since = now_ms();
		vpad_reader = 0;
	} else if (!want && vpad_fd >= 0) {
		vpad_let_go();
		pkvpad_close(vpad_fd);
		vpad_fd = -1;
		vpad_node[0] = '\0';
	}
}

/* Whether process `pid` has `node` open */
static bool pid_has_open(pid_t pid, const char *node)
{
	char dir[64];
	DIR *fds;
	struct dirent *fe;
	bool found = false;

	snprintf(dir, sizeof dir, "/proc/%d/fd", (int)pid);
	if (!(fds = opendir(dir))) return false;
	while (!found && (fe = readdir(fds))) {
		char link[352], target[64];
		ssize_t r;

		if (fe->d_name[0] == '.') continue;
		snprintf(link, sizeof link, "%s/%s", dir, fe->d_name);
		if ((r = readlink(link, target, sizeof target - 1)) <= 0) continue;
		target[r] = '\0';
		found = !strcmp(target, node);
	}
	closedir(fds);
	return found;
}

/* Whether PICO-8 reads the pad: the process of the program's group found
 * with it open before, while it still has it, else a look through the group */
static bool vpad_read(void)
{
	pid_t pg;
	DIR *proc;
	struct dirent *pe;

	if (!vpad_node[0]) return false;
	if (vpad_reader > 0 && pid_has_open(vpad_reader, vpad_node)) return true;
	vpad_reader = 0;
	if ((pg = port_group()) <= 1 || !(proc = opendir("/proc"))) return false;
	while (!vpad_reader && (pe = readdir(proc))) {
		const int pid = atoi(pe->d_name);

		if (pid > 1 && pgrp_of(pid) == pg && pid_has_open(pid, vpad_node)) vpad_reader = pid;
	}
	closedir(proc);
	return vpad_reader > 0;
}

/* Nothing of PICO-8's pad down on the joypad (MENU is none of it), as the
 * events read say: no EVIOCGKEY, which would take this process's queued
 * events of the joypad away with its answer */
static bool pad_all_up(void)
{
	return !(HOT.held & ~DIATOM_BIT(DIATOM_BTN_MENU));
}

/* MENU+START held while the joypad is held: zyhome's way out for a port */
static void pad_home(void)
{
	FILE *f = fopen(CTL_HOME_FLAG, "w");
	pid_t parent = getppid();

	if (f) fclose(f);
	fprintf(stderr, "portkeys: MENU+START held, back to the home\n");
	vpad_home = true;
	if (parent > 1) kill(parent, SIGUSR2);
}

/* START+SELECT held ten seconds while the joypad is held: SELECT held is the
 * MENU Button (zyperos.com/board/298), here at once, so it opens this
 * program's menu, and for the launcher that starts next. The program has both
 * buttons all along, as it does where zyhome judges the hold. */
static void pad_rescue(void)
{
	/* Written already, but not known here: zyhome judged a hold before the
	 * joypad was held */
	if (!ctl_menu_select(ctl_dir(), CTL_MENU_FLAG) && K.menu_as == IN_SELECT) return;
	fprintf(stderr, "portkeys: START+SELECT held: SELECT held is MENU, for the next launcher\n");
	mk_keys_load();
	/* The two still down are no MENU+START: it begins at the next press */
	zychord_init(&ZC);
}

/* The two holds zyhome cannot hear while the joypad is held: from nothing
 * held (a zychord never set is due); a button that went down or up; and once
 * a pass, how long until one can be due, -1 for no limit */
static void pad_holds_init(void)
{
	zychord_init(&ZC);
	zyrescue_init(&RESCUE);
}

static void pad_holds_key(uint16_t code, bool down)
{
	/* As zyhome's own: the MENU Button too, and HOME where there is one */
	switch (zychord_btn_of_as(&DEV.input, code, K.menu_as)) {
	case ZC_MENU:   zychord_key(&ZC, true, down, now_ms()); break;
	case ZC_START:  zychord_key(&ZC, false, down, now_ms()); break;
	case ZC_SELECT: zychord_select(&ZC, down, now_ms()); break;
	case ZC_OTHER:  if (down) zychord_other(&ZC); break;
	case ZC_HOME:   zychord_home(&ZC, down); break;
	case ZC_NONE:   break;
	}
	zyrescue_key(&RESCUE, dev_button_of_code(&DEV.input, code), down, now_ms());
}

static int pad_holds_poll(long now)
{
	int w, r;

	if (zychord_due(&ZC, now)) pad_home();
	if (zyrescue_due(&RESCUE, now)) pad_rescue();
	w = zychord_wait(&ZC, now);
	r = zyrescue_wait(&RESCUE, now);
	return w < 0 || (r >= 0 && r < w) ? r : w;
}

/* A joypad event, after pkhot_key took it (key_seen), `ms` its time on the
 * devices' clock: forwarded, and to the holds judged here, while the
 * joypad is held. A press stamped before the joypad was taken may have
 * reached PICO-8 through it too, its let-go not: the joypad is let go of
 * again, PICO-8 has it whole, and it is taken at a later look. */
static void vpad_event(uint16_t code, int32_t value, int64_t ms)
{
	if (!vpad_held || value == 2) return;
	if (value == 1 && ms <= vpad_grab_ms && code != menu_code && pkhot_bit(code)) {
		fprintf(stderr, "portkeys: a press as the joypad was taken; let go of it again\n");
		vpad_let_go();
		return;
	}
	vpad_forward();
	pad_holds_key(code, value != 0);
}

/* After a resync of the joypad (resync_devices): the pad PICO-8 reads as
 * chord.h has the joypad now */
static void vpad_resync(void)
{
	vpad_forward();
	pad_holds_init();   /* a let-go may be among the events lost */
}

/* The joypad gone (drop_device): its grab went with its file */
static void vpad_pad_gone(void)
{
	if (vpad_held) {
		pkvpad_put(vpad_fd, vpad_sent, 0);
		vpad_stick_centre();
	}
	vpad_sent = 0;
	vpad_held = false;
	vpad_pad = -1;
}

/* Once a pass: chord.h's turn between events (`chord_ms` on the devices'
 * clock), the holds judged here, and the joypad held or let go of as PICO-8
 * reads the pad or not. `pad` is the joypad's file, -1 for none; `clk` the
 * devices' clock. How long until it has more to do, -1 for nothing. */
static int vpad_poll(long now, int64_t chord_ms, int pad, clockid_t clk)
{
	int wait = -1, w, every;

	if (vpad_fd < 0) return -1;
	if (vpad_held) {
		pkhot_tick(&HOT, (uint64_t)chord_ms);
		vpad_forward();
		if ((w = pkhot_wait(&HOT, (uint64_t)chord_ms)) >= 0) wait = w;
		if ((w = pad_holds_poll(now)) >= 0 && (wait < 0 || w < wait)) wait = w;
	}
	/* Held: PICO-8 still reads the pad, every 2 s. Not yet: five looks a
	 * second for its first 10 s, as PICO-8 starts, then every 2 s */
	every = vpad_held || now - vpad_since > 10000 ? 2000 : 200;
	if (now - vpad_looked >= every) {
		const bool reads = vpad_read();

		vpad_looked = now;
		if (!vpad_held && reads && pad >= 0 && pad_all_up() && vpad_stick_rest(pad) && pad_take(pad)) {
			struct timespec t;

			clock_gettime(clk, &t);
			vpad_grab_ms = (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
			vpad_held = true;
			vpad_pad = pad;
			vpad_sent = 0;
			pkhot_resync(&HOT, 0);
			pad_holds_init();
			fprintf(stderr, "portkeys: the joypad held; PICO-8 (pid %d) reads its pad through portkeys\n",
			        (int)vpad_reader);
		} else if (vpad_held && !reads) {
			fprintf(stderr, "portkeys: PICO-8 closed its pad\n");
			vpad_let_go();
		}
	}
	w = (int)(vpad_looked + every - now);
	if (w < 0) w = 0;
	if (wait < 0 || w < wait) wait = w;
	return wait;
}

/* ---- the port's pad, a copy of the joypad (tools/pkcopy.h) ----------------
 *
 * A port may take the joypad for itself (EVIOCGRAB: GTA San Andreas's gtasa
 * does), and then the joypad's events are the port's alone: MENU, on the
 * R36S's joypad as FN, opened nothing, and MENU+START did not end it. So
 * before the port starts (launch.sh's --pad), portkeys makes a copy of the
 * joypad, holds the joypad itself, and writes every event of the joypad to
 * the copy as it reads it; the port, in its own mount namespace, finds the
 * copy at the joypad's node (tools/portroot.c). The joypad's own readers
 * that are not the port get it back while the launcher is up over the port
 * (its in-game menu, MENU's lock: pc_rest, pads_free), and it is held again after.
 * While it is held, zyhome, which reads the joypad, cannot: MENU+START and
 * START+SELECT held are done here (pad_home, pad_rescue), as over your
 * PICO-8's pad. Your PICO-8 has that pad
 * of its own and no copy. The copy goes when portkeys ends, after the port. */
static pkcopy PC = { .fd = -1, .ff = -1 };
static bool pc_held;
static int pc_pad = -1, pc_wait = -1;
/* For a USB pad there before the port (usb_start): the copy has sticks the
 * joypad has not, and the pad's own nodes, each " -NODE", which the port is
 * not to find (src/portroot.h) */
static bool pc_sticks;
static char pc_hide[640];
/* The keys the copy shows down: let go of when the joypad is let go of or
 * resynced, so the port is never left with a key held */
static unsigned long pc_down[NLONGS(KEY_MAX + 1)];

static void pc_key_note(uint16_t code, int32_t value)
{
	const size_t w = code / (8 * sizeof(long)), b = code % (8 * sizeof(long));

	if (code > KEY_MAX) return;
	if (value) pc_down[w] |= 1UL << b;
	else pc_down[w] &= ~(1UL << b);
}

/* Every key the copy shows down let go of, and a report */
static void pc_release(void)
{
	bool any = false;

	for (int k = 0; k <= KEY_MAX; k++)
		if (HAS(pc_down, k)) {
			pkcopy_put(&PC, EV_KEY, (uint16_t)k, 0);
			any = true;
		}
	memset(pc_down, 0, sizeof pc_down);
	if (any) pkcopy_put(&PC, EV_SYN, SYN_REPORT, 0);
}

/* No copy after all: the joypad let go of, for the port to read */
static void pc_drop(int pad)
{
	ioctl(pad, EVIOCGRAB, 0);
	pc_held = false;
	pc_pad = -1;
	pkcopy_close(&PC);
}

/* Made, the joypad held and the line for launch.sh, before the port starts:
 * `pad` the joypad's file and `path` its node, `out` launch.sh's FIFO */
static void pc_start(const char *out, int pad, const char *path)
{
	char line[256 + sizeof pc_hide] = "", js[64], *nl;
	int fd;

	if (!out) return;
	if (pad < 0) {
		fprintf(stderr, "portkeys: no joypad, so no copy of it for the port\n");
	} else if (menu_tag && port_hotkeys(menu_tag)) {
		/* Your PICO-8: its own pad while it has hotkeys (vpad_*) */
	} else if (pkcopy_open(&PC, pad, path, "/dev/uinput", buzz_node, pkdev_motor, pk_rumble_pct(db),
	                       pc_sticks)) {
		if (ioctl(pad, EVIOCGRAB, 1) != 0) {
			fprintf(stderr, "portkeys: the joypad cannot be held (%s); the port reads it, no copy\n",
			        strerror(errno));
			pkcopy_close(&PC);
		} else {
			pc_held = true;
			pc_pad = pad;
			pad_holds_init();
			pkcopy_js_of(path, js, sizeof js);
			if (!pkcopy_line(line, 255, path, PC.node, js, PC.js) || !line[0]) {
				fprintf(stderr, "portkeys: the copy's node not found; the port reads the joypad\n");
				pc_drop(pad);
				line[0] = '\0';
			} else {
				strcat(line, pc_hide);
			}
		}
	}
	/* One line, empty for none: launch.sh waits for it before the port */
	nl = line + strlen(line);
	nl[0] = '\n';
	nl[1] = '\0';
	if ((fd = open(out, O_WRONLY | O_NONBLOCK | O_CLOEXEC)) < 0 || write(fd, line, strlen(line)) < 0) {
		fprintf(stderr, "portkeys: launch.sh not told of the port's pad (%s: %s)\n", out, strerror(errno));
		/* It waited its 3 s and started the port on the joypad itself: held
		 * here, the port would have no buttons */
		if (pc_held) pc_drop(pad);
	}
	if (fd >= 0) close(fd);
}

/* An event of the joypad, read: on to the copy while the joypad is held,
 * and to the holds judged here, which zyhome cannot see then */
static void pc_event(uint16_t type, uint16_t code, int32_t value)
{
	if (!pc_held || !pkcopy_passes(type, code)) return;
	if (type == EV_KEY) {
		if (value == 2 && !HAS(pc_down, code)) return;
		pc_key_note(code, value);
		if (value != 2) pad_holds_key(code, value != 0);
	}
	pkcopy_put(&PC, type, code, value);
}

/* After a resync of the joypad (resync_devices): what the copy shows down
 * and the joypad no longer has let go of; nothing pressed for the port that
 * it did not see pressed. And the axes as they are */
static void pc_resync(int pad, const unsigned long *down)
{
	bool any = false;

	if (!pc_held) return;
	for (int k = 0; k <= KEY_MAX; k++)
		if (HAS(pc_down, k) && !HAS(down, k)) {
			pkcopy_put(&PC, EV_KEY, (uint16_t)k, 0);
			pc_key_note((uint16_t)k, 0);
			any = true;
		}
	for (int k = 0; k <= ABS_MAX; k++) {
		struct input_absinfo ai;

		if (ioctl(pad, EVIOCGABS(k), &ai) == 0) {
			pkcopy_put(&PC, EV_ABS, (uint16_t)k, ai.value);
			any = true;
		}
	}
	if (any) pkcopy_put(&PC, EV_SYN, SYN_REPORT, 0);
	pad_holds_init();
}

/* The joypad the launcher's while it is up over the port (menu_show_as):
 * the copy's keys let go of, so the port holds none when it goes on */
static void pc_rest(void)
{
	/* Nor its motor on: the port is stopped under the launcher, and cannot
	 * stop it itself */
	if (PC.fd >= 0) pkcopy_hush(&PC);
	if (!pc_held) return;
	pc_release();
	pc_held = false;
	fprintf(stderr, "portkeys: the joypad let go of for the launcher\n");
}

/* The joypad gone (drop_device): its grab went with its file */
static void pc_pad_gone(void)
{
	if (PC.fd < 0) return;
	pc_release();
	pc_held = false;
	pc_pad = -1;
}

/* Once a pass: the joypad held again after the launcher was up, and MENU+
 * START's hold while it is held. `pad` the joypad's file, -1 for none. How
 * long until it has more to do, -1 for nothing */
static int pc_poll(long now, int pad)
{
	if (PC.fd < 0) return -1;
	if (!pc_held && pad >= 0 && pad == pc_pad) {
		if (pad_take(pad)) {
			pc_held = true;
			pad_holds_init();
			/* The launcher was up over the port: MENU > Sound > Rumble
			 * may have changed */
			pkcopy_rumble(&PC, pk_rumble_pct(db));
			fprintf(stderr, "portkeys: the joypad held again; the port reads its copy\n");
		}
	}
	if (!pc_held) return -1;
	return pad_holds_poll(now);
}

/* The copy's file, for the port's rumble (pkcopy_ff), -1 for none */
static int pc_poll_fd(void)
{
	return PC.fd;
}

static void pc_ff(void)
{
	pkcopy_ff(&PC);
}

/* ---- a USB pad over the port ----------------------------------------------
 *
 * What is plugged into the handheld, before the port starts or while it runs
 * (src/device/outread.c). A pad plays as player 1 beside the handheld's own
 * buttons (src/outpad.h's OUTPAD_PLAYER): each button of it is the joypad's
 * own code for that button (tools/pkusb.h), taken from there on as the
 * joypad's own press is, so the port, MENU, its chords and PICO-8's hotkeys
 * hear one pad. That needs the joypad held and a copy of it for the port to
 * read (pc_*, vpad_*), and the USB pad is held then too, or the port would
 * read it twice. With no copy the pad is the port's to find by itself, and
 * so it is with OUTPAD_PLAYER 2, its MENU button still MENU.
 *
 * On a handheld with no sticks (the Pixel 2, the Brick, the RG35XX SP) the
 * copy has two where a USB pad with sticks is there as the port starts, and
 * that pad's are they. SDL maps such a copy by its codes, as it does the
 * joypad. One plugged in later finds a pad with no sticks, which cannot get
 * them while the port has it open: its left stick is the d-pad until the
 * port's next start. With no USB pad the copy is the joypad's to the bit.
 *
 * A keyboard is the port's own to read, always: a port may want its letters.
 * Its volume keys are the volume, and a key of either is somebody there
 * (Auto Off). */
static pkusb USB;
static struct input_absinfo usb_abs[2][2];
static int16_t usb_axes[4];
static bool usb_joined;             /* usb_joins, as usb_hold last found it */

static bool usb_joins(void)
{
	return OUTPAD_PLAYER == 1 && (pc_held || vpad_held);
}

/* The joypad's axis of stick `k`, `y` or x, or the copy's own (pc_sticks); -1
 * where there is no such stick */
static int usb_axis_code(int k, int y)
{
	const dev_stick *s = &DEV.input.stick[k ? DEV_STICK_R : DEV_STICK_L];

	if (!s->present) return !pc_sticks ? -1 : k ? (y ? ABS_RY : ABS_RX) : y ? ABS_Y : ABS_X;
	return y ? s->axis_y : s->axis_x;
}

/* A USB pad's node, for the port not to find */
static void usb_hide(const char *node)
{
	const size_t at = strlen(pc_hide);

	if (node[0] && at + strlen(node) + 3 <= sizeof pc_hide) snprintf(pc_hide + at, sizeof pc_hide - at, " -%s", node);
}

/* Before the joypad's copy is made (pc_start), which goes by what is plugged
 * in; `pad` is the joypad, for its sticks' ranges. usb_go is after it. */
static void usb_start(int pad)
{
	int i, k, y;

	outdev.level_keys = true;
	for (k = 0; k < 2; k++)
		for (y = 0; y < 2; y++)
			if (usb_axis_code(k, y) >= 0 && pad >= 0) ioctl(pad, EVIOCGABS(usb_axis_code(k, y)), &usb_abs[k][y]);
	outdev_start();
	pc_hide[0] = '\0';
	for (i = 0; OUTPAD_PLAYER == 1 && i < OUTPAD_MAX; i++) {
		char node[32], js[64];

		if (outdev.p[i].kind != OUTPAD_PAD) continue;
		if (outdev.p[i].axis[OA_X].known && outdev.p[i].axis[OA_Y].known)
			pc_sticks = !DEV.input.stick[DEV_STICK_L].present;
		snprintf(node, sizeof node, OUTDEV_DIR "/event%d", outdev_node[i]);
		usb_hide(node);
		pkcopy_js_of(node, js, sizeof js);
		usb_hide(js);
	}
	/* The copy's, over a joypad with none */
	for (k = 0; k < 2; k++)
		for (y = 0; y < 2; y++)
			if (!DEV.input.stick[k ? DEV_STICK_R : DEV_STICK_L].present)
				usb_abs[k][y] = (struct input_absinfo){ .minimum = -PKCOPY_STICK, .maximum = PKCOPY_STICK };
}

/* The USB pads' sticks at `axes`, as the joypad's: whether one was told */
static bool usb_sticks(const int16_t axes[4])
{
	bool fed = false;
	int k, y;

	for (k = 0; k < 2; k++) {
		const bool pushed = axes[k * 2] || axes[k * 2 + 1];

		if (!usb_joins() || (!pushed && !USB.pushed[k])) continue;
		for (y = 0; y < 2; y++) {
			const int code = usb_axis_code(k, y);
			const int at = pkusb_axis(axes[k * 2 + y], usb_abs[k][y].minimum, usb_abs[k][y].maximum);

			if (code < 0 || (pushed == USB.pushed[k] && axes[k * 2 + y] == usb_axes[k * 2 + y])) continue;
			pc_event(EV_ABS, (uint16_t)code, at);
			vpad_axis(code, at);
			fed = true;
		}
		USB.pushed[k] = pushed;
	}
	memcpy(usb_axes, axes, sizeof usb_axes);
	return fed;
}

/* The joypad's axes were just told as they are (pc_resync): a USB pad's stick
 * held still sends nothing by itself, so it is told again */
static void usb_resync(void)
{
	int16_t axes[4];

	memset(USB.pushed, 0, sizeof USB.pushed);
	outpad_sticks(&outdev, axes);
	if (usb_sticks(axes)) pc_event(EV_SYN, SYN_REPORT, 0);
}

/* The pads held for the port as the joypad is, at once and not at their first
 * press, which would reach the port twice; and let go of with it. Once a
 * pass, after the joypad's turn (vpad_poll, pc_poll). */
static void usb_hold(void)
{
	const bool was = usb_joined;

	usb_joined = usb_joins();
	outdev_alone(usb_joined ? 1u << OUTPAD_PAD : 0, true);
	if (usb_joined && !was) usb_resync();
}

/* The copy made, or not (pc_start) */
static void usb_go(void)
{
	if (!pc_held) pc_sticks = false;
	/* Leave new virtual pads to the port. gptokeyb's Xbox pad mirrors
	 * the copy: joining that echo would keep a button down until the
	 * copy sees its release, which usb_own would then withhold. */
	outdev_port_copy = pc_held;
	outdev.sticks = pc_sticks || DEV.input.stick[DEV_STICK_L].present;
	usb_hold();
}

/* What the pads and keyboards queued thrown away, and nothing of theirs held.
 * As the launcher comes up over the port (usb_let_go), and again when it has
 * ended: what was pressed in it was the launcher's, though it was queued here
 * too, and one held yet is up for the port until it is pressed again. */
static void usb_drain(void)
{
	outdev_flush();
	memset(USB.usb, 0, sizeof USB.usb);
}

/* The launcher is up over the port and reads the pads itself. Before the
 * joypad is let go of: the port's sticks to their middle first */
static void usb_let_go(void)
{
	static const int16_t middle[4];

	if (usb_sticks(middle)) pc_event(EV_SYN, SYN_REPORT, 0);
	outdev_alone(0, false);
	usb_drain();
	usb_joined = false;
}

/* Whether an event of the joypad goes on: not a button a USB pad holds
 * already or still, nor a stick at rest while a USB pad's is pushed */
static bool usb_own(const struct input_event *e)
{
	int k;

	if (e->type == EV_KEY && e->value != 2) return pkusb_own(&USB, e->code, e->value != 0);
	for (k = 0; e->type == EV_ABS && k < 2; k++)
		if (USB.pushed[k] && (e->code == usb_axis_code(k, 0) || e->code == usb_axis_code(k, 1))) return false;
	return true;
}

static void pad_key(const struct input_event *e);

/* A USB pad's button, as the joypad's press of it (usb_read's `ctx`) */
typedef struct {
	pk_key  *keys;
	int     *nk;
	bool    *unreliable, fed;
	int64_t  us;
} usb_pass;

static void usb_say(void *ctx, in_button b, bool down)
{
	usb_pass *p = ctx;
	const bool level = b == IN_VOLUP || b == IN_VOLDN;
	int code = b == IN_VOLUP ? KEY_VOLUMEUP : b == IN_VOLDN ? KEY_VOLUMEDOWN : dev_code_of(&DEV.input, b);
	struct input_event e;

	/* Somebody there, whatever it was: a hat and a trigger are no keys */
	idle_input = true;
	/* The copy's sticks' clicks, the port's alone: on the Brick the code is
	 * its brightness key's */
	if (code < 0 && pc_sticks && (b == IN_L3 || b == IN_R3)) {
		code = b == IN_L3 ? BTN_THUMBL : BTN_THUMBR;
		if (!pkusb_out(&USB, code, down) || !usb_joins()) return;
		pc_event(EV_KEY, (uint16_t)code, down);
		p->fed = true;
		return;
	}
	if (code < 0) return;
	if (!level) {
		const bool ours = usb_joins() || b == IN_MENU;

		/* A let-go is noted whoever has the pad now, or a button held as
		 * the copy went would be down for good */
		if ((!ours && down) || !pkusb_out(&USB, code, down) || !ours) return;
	}
	memset(&e, 0, sizeof e);
	e.input_event_sec = p->us / 1000000;
	e.input_event_usec = p->us % 1000000;
	e.type = EV_KEY;
	e.code = (uint16_t)code;
	e.value = down;
	if (!level && usb_joins()) {
		pc_event(EV_KEY, e.code, e.value);
		pad_key(&e);
		p->fed = true;
	}
	if (!pkkeys_relevant(&K, code, down)) return;
	if (*p->nk == PK_PASS_MAX) *p->unreliable = true;
	else p->keys[(*p->nk)++] = (pk_key){ p->us, e.code, e.value };
}

/* The USB pads read, after the handheld's own keys: a plug, an unplug (which
 * lets go of all it held), their buttons at `us`, this pass's time, and
 * their sticks as the joypad's */
static void usb_read(pk_key *keys, int *nk, bool *unreliable, int64_t us)
{
	usb_pass p = { keys, nk, unreliable, false, us };
	int16_t axes[4];

	outdev_plugs();
	outdev_busy = false;
	outdev_read(usb_say, &p);
	idle_input |= outdev_busy;
	outpad_sticks(&outdev, axes);
	idle_input |= axes[0] || axes[1] || axes[2] || axes[3];
	p.fed |= usb_sticks(axes);
	if (p.fed) pc_event(EV_SYN, SYN_REPORT, 0);
}

/* Beside an app this process is the player's way out of it: MENU, POWER,
 * the volume. An app is a stranger's program, and nothing holds it to a
 * share of the processor: user 0 has no limit on its processes
 * (kernel/fork.c leaves the first user out of RLIMIT_NPROC) and the
 * handhelds' kernels have no control groups. So this process takes a place
 * no app can take the processor from: the first real-time class at its
 * lowest priority, which runs before every ordinary process whenever it
 * has something to do. An app cannot follow it there: it has no capability
 * (a real-time class and a priority above its own both need one), and its
 * filter lets it set no other process's place.
 *
 * What makes that safe is that this process only ever works for a moment:
 * every turn of its loop ends in poll with the time of its next timer, and
 * its other waits are sleeps and a wait for the menu's end. And the kernel
 * keeps a share of each second for ordinary processes whatever a real-time
 * one does. Not handed on: the menu's launcher, the shutter's thread and
 * Developer SSH start as ordinary processes (SCHED_RESET_ON_FORK). Over a
 * port nothing changes: a port is the player's own program. */
#ifndef SCHED_RESET_ON_FORK
#define SCHED_RESET_ON_FORK 0x40000000  /* linux/sched.h, Linux 2.6.32 */
#endif
static void above_the_app(void)
{
	struct sched_param first = { .sched_priority = 1 };

	if (sched_setscheduler(0, SCHED_FIFO | SCHED_RESET_ON_FORK, &first) != 0)
		fprintf(stderr, "portkeys: no real-time place beside the app (%s); its keys wait as any process\n",
		        strerror(errno));
}

/* Devices: the poll set's first n entries, and for each whether it has MENU
 * or the volume keys, whether the kernel's queue for it overflowed
 * (SYN_DROPPED) and what it sent since is still to be skipped, and whether
 * what is down on it must be queried after discarding this pass. */
/* The set has the devices first, PK_DEVICES at the most, and after them a
 * place for each other thing the loop waits for. The places are COUNTED from
 * this list of names: a wait that is added to the loop gets its name here,
 * and so has its room. (Two changes that each add a wait meet on this one
 * line, which no merge joins by itself.) */
#define PK_DEVICES 7
enum { PK_WAIT_PORT, PK_WAIT_POWER, PK_WAIT_BLANK, PK_WAIT_PAD, PK_WAIT_MOTOR, PK_WAIT_SEND, PK_WAIT_LIGHTS, PK_WAITS };
static struct pollfd fds[PK_DEVICES + PK_WAITS + OUTDEV_FDS];
static bool has_menu[8], has_vol[8], dropped[8], resync[8];
static int n;
static pkkeys K;
/* A removed input invalidates the batch and its held state. */
static bool lost_menu, lost_vol;

/* Until no key is down on the joypad, the volume keys' device or a plugged-in
 * one, as the kernel says (EVIOCGKEY), `ms` at most. Marked unused for
 * tools/portkeys-flow-check.py, which builds these devices' code with a
 * menu_show of its own that never calls it. */
__attribute__((unused)) static void wait_released(int ms)
{
	long t0 = now_ms();

	for (;;) {
		bool held = false;
		int i;

		for (i = 0; i < n && !held; i++) {
			unsigned long down[NLONGS(KEY_MAX + 1)] = { 0 };
			size_t k;

			if (!(has_menu[i] || has_vol[i]) ||
			    ioctl(fds[i].fd, EVIOCGKEY(sizeof down), down) < 0)
				continue;
			for (k = 0; k < NLONGS(KEY_MAX + 1); k++)
				if (down[k]) held = true;
		}
		held |= outdev_down();
		if (!held || now_ms() - t0 >= ms) {
			if (now_ms() - t0 > 20)
				fprintf(stderr, "portkeys: %s the buttons to be let go, %ld ms\n",
				        held ? "gave up waiting for" : "waited for", now_ms() - t0);
			return;
		}
		{
			struct timespec nap = { 0, 10 * 1000000L };

			nanosleep(&nap, NULL);
		}
	}
}

/* POWER over a port. ZyperOS reads the power key itself, and launch.sh stops
 * it for a port, so a press during Stardew Valley or OpenBOR did nothing. Its
 * device (the RK817's "rk805 pwrkey" on the Pixel 2) is read here on a file
 * of its own, apart from the keys above and their ordering: a press is the
 * power button's, whatever else is held, as it is in the launcher. The press
 * goes to launch.sh, which started this and is its parent, as SIGUSR1; it
 * ends the port, TERM and then KILL, and powers off as the launcher does
 * after its own power press. Never to init: a parent gone leaves this a child
 * of PID 1, where USR1 halts BusyBox's init. */
static int powfd = -1;

/* An app's motor (tools/pkrumble.h has the rules, and why an app does not
 * run it itself). The pipe is read where the loop finds it readable, and
 * only when the rules say it is due a read; what was read is one wish at
 * the most, which becomes a run or a stop here, at MENU > Sound > Rumble's
 * level as the settings have it: read at the first wish, and again after
 * every stop of the app, the in-game menu being the one place it changes.
 * The motor is off the moment the app is stopped for the menu or the lock
 * (app_pause), the moment its end of the pipe closes, which is the app's
 * end however it ended (the pipe is then opened anew, rumble_again), and
 * as this process ends. What an app wished before it was stopped and this
 * process had not read yet is old by the time the app goes on, a menu
 * later: the first read after a stop is thrown away, so no motor starts
 * for a wish from before the menu. The log has the first run and, at the
 * end, how many wishes were taken and dropped: never a line a wish. */
static int rumble_fd = -1;
static pk_rumble RUM;
static int rumble_pct = -1;   /* the level, -1 not read since the last stop */
static bool rumble_said;
static bool rumble_old;       /* what is in the pipe is from before a stop */

static void rumble_halt(const char *why)
{
	rumble_pct = -1;
	if (rumble_fd < 0) return;
	if (pk_rumble_halt(&RUM, now_ms())) {
		motor_stop();
		fprintf(stderr, "portkeys: the app's motor stopped: %s\n", why);
	}
}

/* The app is being stopped, for the in-game menu or the lock (app_pause) */
static void rumble_app_stopped(void)
{
	rumble_halt("the app is stopped");
	rumble_old = rumble_fd >= 0;
}

/* Whether the app that writes the pipe was allowed the motor: zyapp's word
 * (rumble_motor_word), asked when the first bytes come, as zyapp writes it
 * after this process started, and kept until the app closes its end */
static bool motor_known, motor_ok, motor_said;

static bool motor_allowed(void)
{
	if (!motor_known) {
		motor_known = true;
		motor_ok = rumble_motor_word();
		/* Said once a run, however often the app closes its end */
		if (motor_ok && !motor_said) {
			motor_said = true;
			fprintf(stderr, "portkeys: the app was allowed the motor\n");
		}
	}
	return motor_ok;
}

/* Whether the loop is to ask the pipe, and how long it may sleep for the
 * motor's sake (-1: as long as it likes) */
static bool rumble_asks(void)
{
	return rumble_fd >= 0 && pk_rumble_reads(&RUM, now_ms());
}

static int rumble_wait(void)
{
	return rumble_fd >= 0 ? pk_rumble_wait(&RUM, now_ms()) : -1;
}

/* Once a pass: `revents` is poll's word on the pipe, -1 where it was not
 * asked */
static void rumble_tick(int revents)
{
	static unsigned char buf[4096];
	pk_rumble_act act;
	const long now = now_ms();
	const bool asked = revents >= 0;
	int level = 0, i;

	if (rumble_fd < 0) return;
	if (!asked) revents = 0;
	/* What waits there, to its end: a pipe holds 64 KB */
	for (i = 0; (revents & POLLIN) && i < 16; i++) {
		ssize_t r = read(rumble_fd, buf, sizeof buf);

		if (r <= 0) break;
		/* A wish for the motor is taken only from an app that was allowed
		 * the motor (tools/pkline.h): every app has the pipe */
		if (!rumble_old) pk_line_motor(&RUM, motor_allowed(), buf, (size_t)r, now);
	}
	if (asked) rumble_old = false;
	if (revents & (POLLHUP | POLLERR | POLLNVAL)) {
		/* The app's last wish goes with it, and so does what was known
		 * of it: the next one to open the pipe is asked about anew */
		rumble_halt("the app closed its end of the pipe");
		motor_known = false;
		rumble_fd = rumble_again(rumble_fd);
		/* And not asked again at once: an app that opens and closes it
		 * without end costs one reopening a second, not one a pass */
		pk_line_closed(&RUM, now);
		return;
	}
	if (pk_rumble_wishes(&RUM)) {
		if (rumble_pct < 0) rumble_pct = rumble_level();
		level = rumble_pct;
	}
	act = pk_rumble_step(&RUM, now, level);
	if (act.what == PK_RUMBLE_STOP) {
		motor_stop();
	} else if (act.what == PK_RUMBLE_RUN) {
		if (!motor_run(act.pct, act.ms)) {
			pk_rumble_halt(&RUM, now);
		} else if (!rumble_said) {
			rumble_said = true;
			fprintf(stderr, "portkeys: the app's motor, its first run: %d ms at %d%% (Rumble at %d%%)\n",
			        act.ms, act.pct, level);
		}
	}
}

/* An app's LEDs (tools/pkrumble.h, "An app's LEDs"): its signs are read
 * from its pipe and one in a second at the most is handed to the system's
 * LED program, as the launcher's own "done" and "cheer" are. That program
 * goes by the player's LED settings and puts a battery warning first; this
 * one only passes the word on. The pipe is looked at LIGHTS_READ_MS apart,
 * so an app that writes without end costs a read a look and no more. */
#define LIGHTS_READ_MS 100
static int lights_fd = -1;
static pk_lights LED;
static long lights_next;
static bool lights_said;

static bool lights_asks(void)
{
	return lights_fd >= 0 && now_ms() >= lights_next;
}

static int lights_wait(void)
{
	const long now = now_ms();

	return lights_fd >= 0 && now < lights_next ? (int)(lights_next - now) : -1;
}

/* Once a pass: `revents` is poll's word on the pipe, -1 where it was not
 * asked */
static void lights_tick(int revents)
{
	static unsigned char buf[4096];
	const long now = now_ms();
	const char *line = NULL, *one;
	int i;

	if (lights_fd < 0 || revents < 0) return;
	for (i = 0; (revents & POLLIN) && i < 16; i++) {
		ssize_t r = read(lights_fd, buf, sizeof buf);

		if (r <= 0) break;
		if ((one = pk_lights_read(&LED, buf, (size_t)r, now))) line = one;
		lights_next = now + LIGHTS_READ_MS;
	}
	if (line) {
		lights_say(line);
		if (!lights_said) {
			lights_said = true;
			fprintf(stderr, "portkeys: the app's LEDs, its first sign: %s\n", line);
		}
	}
	if (revents & (POLLHUP | POLLERR | POLLNVAL)) {
		/* Its writer closed it: opened anew */
		lights_fd = lights_again(lights_fd);
		lights_next = now + LIGHTS_READ_MS;
	}
}

static void lights_end(void)
{
	if (LED.took || LED.dropped)
		fprintf(stderr, "portkeys: the app's LEDs: %lu signs passed on, %lu dropped\n", LED.took, LED.dropped);
}

/* As this process ends */
static void rumble_end(void)
{
	rumble_halt("portkeys ends");
	if (RUM.took || RUM.dropped)
		fprintf(stderr, "portkeys: the app's motor: %lu wishes taken, %lu dropped, %lu runs\n", RUM.took,
		        RUM.dropped, RUM.runs);
}

/* The port ends, and the handheld powers off: SIGUSR1 to launch.sh */
static void end_port(void)
{
	pid_t parent = getppid();

	rec_off();
	sharesign_stop();
	if (parent > 1) kill(parent, SIGUSR1);
}

/* The same with no menu up, which would have saved the port. `ask`: when it
 * cannot be saved the player is told why, and may go back to it. Not with an
 * empty battery, nor for POWER again soon after: that ends it, whatever
 * happened to the question */
#define UNSAVED_AGAIN_MS 10000
static bool end_saved;     /* once: the presses made while it was saved are read after it */
static long end_asked;
static void power_drain(void);
static void save_and_end_port(bool ask)
{
	char why[32], arg[64], lost[32];

	if (!end_saved) {
		end_saved = port_autosave(why, sizeof why);
		if (!end_saved && ask && menu_elf && (!end_asked || now_ms() - end_asked > UNSAVED_AGAIN_MS)) {
			fprintf(stderr, "portkeys: not saved (%s); the player is asked\n", why);
			/* A save that was refused may have let go of the port */
			port_goes_on(lost, sizeof lost);
			snprintf(arg, sizeof arg, "%s%s", PORT_MENU_ENDS_ARG, why);
			/* It ends the port when that is the answer */
			if (menu_show_as(arg)) {
				end_asked = now_ms();
				/* What POWER did meanwhile was the launcher's */
				power_drain();
				keys_again = true;
				return;
			}
		}
	}
	end_saved = true;
	off_mark();
	end_port();
}

/* The battery run flat over a port, by the launcher's rule (battery_empty,
 * src/zyperdraw.c, and src/battempty.h): off the charger, BATT_EMPTY_PCT or
 * under on two readings in a row 5 s apart, or the voltage under the Pixel
 * 2's empty voltage (its profile's batt_empty_mv, batt_empty_mv here) on three
 * whatever the level says, so one stray reading never powers off. It ends
 * the port and powers off as POWER does, while the card can still be let go
 * of, where the PMIC's own cut would leave it mounted. Auto Off runs over
 * your PICO-8 alone (idle_tick): the launcher takes it over a game because
 * the game resumes where it was after the power-off (AUTO_OFF, src/main.c),
 * and a port has no resume, nor an install or a cutscene a player gone. */
#define BATT_EVERY_MS 5000
static long batt_next;
static batt_empty batt_run;
static batt_verdict batt_said;

/* One reading: the verdict on the reading that makes the battery empty, and
 * only then; BATT_FINE on every other */
static batt_verdict batt_flat(bool ok, int pct, bool charging, int mv)
{
	batt_verdict was = batt_said;

	batt_said = batt_empty_note(&batt_run, ok, pct, charging, mv, batt_empty_mv);
	return was == BATT_FINE ? batt_said : BATT_FINE;
}

/* Before that, "Battery almost empty" (DESIGN.md 11.78, BN above), over any
 * port and your PICO-8 alike: at the first reading at the critical level
 * off the charger, status_batt_level's 2, the one that blinks the corner's
 * battery and your PICO-8's disc (batt_save_show); once a crossing, so
 * again only after a reading on the charger, which also lets go of one not
 * up yet (batt_save_drop). A reading that failed changes nothing. True when
 * this reading said it: the next pass puts it up (bar_tick), at once. */
static bool batt_save_said;

static bool batt_save_note(bool ok, int pct, bool charging)
{
	if (!ok) return false;
	if (charging) {
		if (batt_save_said) batt_save_drop();
		batt_save_said = false;
		return false;
	}
	if (batt_save_said || status_batt_level(pct, charging) < 2) return false;
	batt_save_said = true;
	batt_save_show(pct);
	return true;
}

/* Auto Off's look, once a pass of the loop (idle_c, over your PICO-8):
 * whether a key came since the last (key_seen), the charger as the battery
 * was last read. The clock starts again after a gap of more than
 * IDLE_GAP_MS between two looks, as the launcher's does after a time nobody
 * read the pad: the loop wakes at least that often while it counts, so a
 * gap is the in-game menu, whose launcher has the keys meanwhile. Once,
 * then launch.sh ends this process. */
static void idle_tick(long now)
{
	if (idle_check(&idle_c, (unsigned)now, idle_input, idle_charging || P.on) && !idle_fired) {
		idle_fired = true;
		fprintf(stderr, "portkeys: no key for %d s (Auto Off); the %s ends\n", idle_c.seconds,
		        app_mode ? "app" : "port");
		end_port();
	}
	idle_input = false;
}

/* An app that asks to be kept awake (the SDK's zy_keep_awake): a timer, a
 * slide show, a long copy, which the player watches and presses nothing
 * for. The app's library moves the time of one file while the wish is on
 * and the app shows frames: ZYRUN_AWAKE, in the box's own /tmp, read here
 * through the app's root in /proc. A time that moved since the last look
 * is somebody there, as a key is, so Auto Off's time starts whole again
 * from the app's last word; an app that stops saying it, stops showing
 * frames, or is stopped under the in-game menu holds nothing. Looked at
 * twice a second, and only while Auto Off counts. The file's name itself
 * is asked, never what a link of that name leads to. The app's process is
 * found once (port_group reads all of /proc), and again only when that
 * process is gone. */
#define AWAKE_EVERY_MS 500
static long awake_next;
static pid_t awake_pg;
static time_t awake_seen;

static void awake_look(long now)
{
	char path[64];
	struct stat st;

	if (!app_mode || idle_c.seconds <= 0 || now - awake_next < 0) return;
	awake_next = now + AWAKE_EVERY_MS;
	snprintf(path, sizeof path, "/proc/%d", (int)awake_pg);
	if ((awake_pg <= 1 || access(path, F_OK) != 0) && (awake_pg = port_group()) <= 1) return;
	snprintf(path, sizeof path, "/proc/%d/root" ZYRUN_AWAKE, (int)awake_pg);
	if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) return;
	/* By its second: the library says it every 10 s */
	if (st.st_mtime == awake_seen) return;
	awake_seen = st.st_mtime;
	idle_input = true;
}

/* One queue across all attempts, read only after launch.sh ends the port. */
static pk_drew graphics = { .fd = -1 };

/* A press, or with MENU > Power Button on Hold a hold of POWERHOLD_MS, as
 * the launcher reads it (src/powerhold.h): PW is the key's state, and the
 * bar shows the hold's power kind for as long as it is under way, full when
 * it is done, gone at once when it is let go early (pw_bar). While MP4 plays
 * behind the port (your PICO-8's, pk_mp4_heard) a press is a hold whatever
 * the row says, and a click of it is the launcher's lock, as MENU's lock
 * chord (pw_lock, the loop's lock_show). */
static powerhold PW;
static bool pw_shown, pw_lock;

static void pw_bar(long now)
{
	int pm = powerhold_permille(&PW, (unsigned)now);

	if (pm >= 0) {
		bar_show(OSDBAR_POWER, pm * OSDBAR_POWER_STEPS / 1000, OSDBAR_POWER_STEPS);
		pw_shown = true;
	} else if (pw_shown) {
		pw_shown = false;
		if (PW.fired) bar_show(OSDBAR_POWER, OSDBAR_POWER_STEPS, OSDBAR_POWER_STEPS);
		else bar_fade();
	}
}

static void power_read(void)
{
	struct input_event ev[16];
	ssize_t r;

	while ((r = read(powfd, ev, sizeof ev)) > 0) {
		size_t k;

		for (k = 0; k < (size_t)r / sizeof *ev; k++) {
			/* A repeat is neither a press nor a let-go */
			if (ev[k].type != EV_KEY || ev[k].code != KEY_POWER || ev[k].value == 2)
				continue;
			if (!powerhold_key_music(&PW, ev[k].value == 1, (unsigned)now_ms(),
			                         ev[k].value == 1 && !PW.down && pk_mp4_heard(&BO))) {
				if (powerhold_clicked(&PW)) {
					fprintf(stderr, "portkeys: POWER clicked with MP4 playing, the lock\n");
					pw_lock = true;
				}
				continue;
			}
			fprintf(stderr, "portkeys: POWER, the port ends\n");
			save_and_end_port(true);
			if (keys_again) break;
		}
	}
	if (r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR)) {
		close(powfd);
		powfd = -1;
		PW = (powerhold){ 0 };
	}
	pw_bar(now_ms());
}

/* SELECT held as the MENU Button (src/menubutton.h), on the bar as the
 * launcher's screens and Diatom show it (src/platform.c's menu_pill): the
 * MENU kind filling over MB_HOLD_MS while SELECT waits alone, full while it
 * is MENU with nothing made under it, its check and the motor's tap as it
 * is (bar_show), MENU's three lines on its left;
 * gone at once when let go early, made a chord, taken by MENU's chord or a
 * step, or let go as MENU (the in-game menu, menu_show). The port still sees
 * SELECT: portkeys holds no pad. */
static bool sel_shown;

static void sel_bar(long now)
{
	const int held = pkkeys_select_hold(&K, now);

	if (held >= 0) {
		if (!sel_shown) fprintf(stderr, "portkeys: SELECT held as MENU, its pill up\n");
		/* Full: MENU, the check and the tap (bar_show) */
		bar_show(OSDBAR_MENU, osdbar_hold_lit((uint32_t)held, MB_HOLD_MS), OSDBAR_HOLD_STEPS);
		sel_shown = true;
	} else if (sel_shown) {
		sel_shown = false;
		fprintf(stderr, "portkeys: SELECT's pill down\n");
		bar_fade_kind(OSDBAR_MENU);
	}
}

/* The ms to SELECT's pill's next segment, -1 for none */
static int sel_bar_next(long now)
{
	const int held = pkkeys_select_hold(&K, now);

	return held < 0 ? -1 : osdbar_hold_next_ms((uint32_t)held, MB_HOLD_MS);
}

/* MENU+START, the way Home (tools/zyhome.c, which ends the port and draws
 * nothing), on the bar as the launcher's screens and Diatom show it
 * (src/platform.c's home_pill): the Home kind filling over HOME_HOLD_MS
 * from the moment both are held, the house's outline on its left; full,
 * the house solid and the motor's tap (bar_show) as zyhome ends the
 * port; let go early, gone at once. MENU's own pill gives way to it
 * (pkkeys_home_hold: MENU's hold ends there). */
static bool home_shown;

static void home_bar(long now)
{
	const int held = pkkeys_home_hold(&K, now);

	if (held >= 0) {
		if (!home_shown) fprintf(stderr, "portkeys: MENU+START held, its pill up\n");
		/* Full: Home, the solid house and the tap (bar_show) */
		bar_show(OSDBAR_HOME, osdbar_hold_lit((uint32_t)held, HOME_HOLD_MS), OSDBAR_HOLD_STEPS);
		home_shown = true;
	} else if (home_shown) {
		home_shown = false;
		fprintf(stderr, "portkeys: MENU+START's pill down\n");
		bar_fade_kind(OSDBAR_HOME);
	}
}

/* The ms to Home's pill's next segment, -1 for none */
static int home_bar_next(long now)
{
	const int held = pkkeys_home_hold(&K, now);

	return held < 0 ? -1 : osdbar_hold_next_ms((uint32_t)held, HOME_HOLD_MS);
}

/* Every pass: a hold of POWER done ends the port as a press does */
static void power_due(void)
{
	long now = now_ms();
	const bool due = powerhold_due(&PW, (unsigned)now);

	/* The bar full first, with the motor's tap (bar_show), then the end:
	 * the tap goes out before launch.sh is asked to end the port, and
	 * launch.sh ends portkeys, whose file holds the pulse, only once the
	 * port has ended, which takes far longer than the tap */
	pw_bar(now);
	if (due) {
		fprintf(stderr, "portkeys: POWER held, the port ends\n");
		save_and_end_port(true);
	}
}

/* After the in-game menu (menu_show), which read POWER itself: what the power
 * key's file queued meanwhile was the launcher's, and is let go of unread */
static void power_drain(void)
{
	struct input_event ev[16];
	ssize_t r = 1;

	while (powfd >= 0 && (r = read(powfd, ev, sizeof ev)) > 0) {}
	if (powfd >= 0 && (r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR))) {
		close(powfd);
		powfd = -1;
	}
	/* And a hold under way when the menu came up was the launcher's too */
	PW = (powerhold){ 0 };
	pw_bar(now_ms());
}

/* The clock the devices stamp their events with: CLOCK_MONOTONIC, set on
 * each at open (EVIOCSCLOCKID), so a change of the wall clock - the RTC read
 * late, a time set over SSH - cannot reorder two events of one pass. If a
 * device will not take it, all of them go by the wall clock, where the
 * kernel starts them: the same clock for every device, which is what the
 * order needs, and pending events mature on the next pass unless an earlier new
 * event defers their suffix. Queue overflow discards that entire batch. */
static clockid_t ev_clock = CLOCK_MONOTONIC;

static bool ev_clock_us(int64_t *us)
{
	struct timespec t;

	if (clock_gettime(ev_clock, &t) < 0) {
		fprintf(stderr, "portkeys: cannot read the event clock: %s\n", strerror(errno));
		return false;
	}
	*us = (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
	return true;
}

/* Fail closed if even one reset fails: that fd might still use monotonic
 * timestamps while another uses realtime. No pass may mix those clocks. */
static bool event_clock_fallback(int clk_err)
{
	int clk = CLOCK_REALTIME;

	if (!clk_err) return true;
	fprintf(stderr, "portkeys: a device has no monotonic clock (%s); trying the wall clock\n",
	        strerror(clk_err));
	for (int i = 0; i < n; i++) {
		if (ioctl(fds[i].fd, EVIOCSCLOCKID, &clk) < 0) {
			fprintf(stderr, "portkeys: cannot set a shared event clock: %s\n", strerror(errno));
			return false;
		}
	}
	ev_clock = CLOCK_REALTIME;
	return true;
}

static int node_of(const char *path)
{
	int node;

	return sscanf(path, "/dev/input/event%d", &node) == 1 ? node : -1;
}

/* The buttons' files as the menu is told of them (src/portpad.h): the
 * joypad's, the volume keys', the jack's, POWER's. Not where the devices went
 * back to the wall clock: the launcher sets each one's to the other, for this
 * program's file too, and the kernel empties the queue of a clock that changes */
static bool pads_name(char *v, size_t len)
{
	size_t at = (size_t)snprintf(v, len, "up=%lld motor=%d", (long long)menu_since, node_of(buzz_node));
	int seen[PK_DEVICES + 1], ns = 0;

	if (ev_clock != CLOCK_MONOTONIC) return false;
	for (int i = 0; i <= n && ns < PORTPAD_GIFT_MAX; i++) {
		const int fd = i < n ? fds[i].fd : powfd;
		char link[48], path[64];
		ssize_t r;
		int node, k;

		if (fd < 0) continue;
		snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
		if ((r = readlink(link, path, sizeof path - 1)) <= 0) continue;
		path[r] = '\0';
		if ((node = node_of(path)) < 0) continue;
		for (k = 0; k < ns && seen[k] != node; k++) {}
		if (k < ns) continue;
		seen[ns++] = node;
		at += (size_t)snprintf(v + at, at < len ? len - at : 0, " %d:%d", node, fd);
	}
	return ns > 0 && at < len;
}

/* In the menu's process, before it is the launcher */
static void pads_give(void)
{
	for (int i = 0; i < n; i++) fcntl(fds[i].fd, F_SETFD, 0);
	if (powfd >= 0) fcntl(powfd, F_SETFD, 0);
}

/* No device held by any of these files, whoever took it, this program or the
 * menu: at once for one that is not, some 40 ms in the kernel for one that is */
static void pads_free(void)
{
	for (int i = 0; i < n; i++) ioctl(fds[i].fd, EVIOCGRAB, 0);
	if (powfd >= 0) ioctl(powfd, EVIOCGRAB, 0);
}

/* A device that is gone - unplugged, or its driver unbound - reports
 * POLLHUP and POLLERR for ever and a read of it fails: polled on, it would
 * spin a core. Its place goes to the last one. */
static void drop_device(int i)
{
	fprintf(stderr, "portkeys: an input device went away\n");
	if (fds[i].fd == jack) {
		jack = -1;
		if (pkdev_unknown_headphone_gain) plug_changed();
		else tune_jack();
	}
	/* Discard its pending events with this pass; it cannot release its keys. */
	lost_menu |= has_menu[i];
	lost_vol |= has_vol[i];
	if (has_menu[i]) {
		memset(USB.own, 0, sizeof USB.own);
		pkhot_resync(&HOT, 0);
		vpad_pad_gone();
		pc_pad_gone();
	}
	close(fds[i].fd);
	n--;
	fds[i] = fds[n];
	has_menu[i] = has_menu[n];
	has_vol[i] = has_vol[n];
	dropped[i] = dropped[n];
	resync[i] = resync[n];
}

/* Hands what was read to pkkeys, and does the steps it gives */
static bool keys_pass(const pk_key *keys, int nk, int64_t cutoff)
{
	pk_step s[PK_WAITING + PK_PASS_MAX];
	int i, m = pkkeys_pass(&K, keys, nk, cutoff, now_ms(), s, (int)(sizeof s / sizeof s[0]));

	if (m < 0) return false;
	for (i = 0; i < m; i++) press(&s[i]);
	return true;
}

/* Every key event of every device, before pkkeys picks its own: somebody is
 * there (Auto Off's clock, idle_tick), and on the joypad, SELECT's hotkeys
 * over your PICO-8, judged in the order the kernel queued them (pkhot.h) and
 * done after the pass (hot_do). The joypad's state is followed with no
 * hotkeys too, so a table given after a menu starts from the pad as it is. */
static void pad_key(const struct input_event *e)
{
	/* MENU by pkhot's own code for it, whatever the handheld's is */
	hot_pending |= pkhot_key(&HOT, e->code == menu_code ? PK_BTN_MENU : e->code, e->value,
	                         (uint64_t)((int64_t)e->input_event_sec * 1000 + e->input_event_usec / 1000));
	/* ...and, while portkeys holds the joypad, to the pad PICO-8 reads at
	 * once (vpad_event); START under MENU there is MENU+START's, so MENU let
	 * go after it opens no menu */
	vpad_event(e->code, e->value, (int64_t)e->input_event_sec * 1000 + e->input_event_usec / 1000);
	if (vpad_held && e->code == PKHOT_BTN_START && e->value == 1 && K.menu_held) pkkeys_menu_state(&K, true);
}

static void key_seen(int i, const struct input_event *e)
{
	idle_input = true;
	if (has_menu[i]) pad_key(e);
}

/* The joypad's file (the device with MENU), -1 when it is gone */
static int joypad_fd(void)
{
	for (int i = 0; i < n; i++)
		if (has_menu[i]) return fds[i].fd;
	return -1;
}

/* The joypad's buttons down, as pkhot counts them, from EVIOCGKEY's bits */
static uint32_t pad_held(const unsigned long *down)
{
	static const uint16_t codes[] = {
		PKHOT_BTN_SOUTH, PKHOT_BTN_EAST, PKHOT_BTN_NORTH, PKHOT_BTN_WEST, PKHOT_BTN_TL, PKHOT_BTN_TR,
		PKHOT_BTN_TL2, PKHOT_BTN_TR2, PKHOT_BTN_SELECT, PKHOT_BTN_START, PKHOT_BTN_UP,
		PKHOT_BTN_UP + 1, PKHOT_BTN_UP + 2, PKHOT_BTN_UP + 3,
	};
	uint32_t held = 0;
	size_t k;

	for (k = 0; k < sizeof codes / sizeof codes[0]; k++)
		if (HAS(down, codes[k])) held |= pkhot_bit(codes[k]);
	/* MENU as pkhot counts it, whatever its code is here */
	if (menu_code >= 0 && HAS(down, menu_code)) held |= pkhot_bit(PK_BTN_MENU);
	return held;
}

/* Bound raw reads too: irrelevant events and EINTR must not keep this loop
 * inside one noisy device forever. Reaching the budget discards the batch,
 * even if that last read happened to empty the queue. */
#define PK_READ_CALLS 16

/* Read until EAGAIN, within the budget. Never apply steps here: all devices
 * must contribute before any step. False means EOF, malformed data or a
 * device error. `unreliable` requires discarding/resyncing the whole pass.
 *
 * The joypad an event at a time, and no further than MENU let go: that may
 * open the menu, which reads on in this very file (pads_give), so what
 * follows stays there, a second MENU among it. `cutoff` is that let-go's time
 * then, and this pass ends with it. If it opened nothing, the next pass comes
 * at once, as poll finds the rest. */
static bool read_device(int i, pk_key *keys, int *nk, bool *unreliable, bool *plugged, int64_t *cutoff)
{
	struct input_event ev[64];
	const size_t len = has_menu[i] ? sizeof ev[0] : sizeof ev;
	const int calls = has_menu[i] ? PK_READ_CALLS * 64 : PK_READ_CALLS;
	bool up = false;
	ssize_t r;
	size_t k;

	for (int attempt = 0; attempt < calls; attempt++) {
		if ((r = read(fds[i].fd, ev, len)) < 0) {
			if (errno == EINTR) continue;
			/* EAGAIN: all of it read. Anything else is a device gone, with
			 * events still queued perhaps (evdev_read says ENODEV) */
			return errno == EAGAIN;
		}
		if (!r || (size_t)r % sizeof ev[0]) return false;
		for (k = 0; k < (size_t)r / sizeof ev[0]; k++) {
			/* Lost events invalidate the whole pass. Skip the fragment
			 * through SYN_REPORT, then query state in resync_devices. */
			if (ev[k].type == EV_SYN && ev[k].code == SYN_DROPPED) {
				*unreliable = true;
				dropped[i] = true;
				continue;
			}
			if (dropped[i]) {
				if (ev[k].type == EV_SYN && ev[k].code == SYN_REPORT) {
					dropped[i] = false;
					resync[i] = true;
				}
				continue;
			}
			/* The joypad's, that a USB pad's own state does not cover */
			if (has_menu[i] && !usb_own(&ev[k])) {
				idle_input |= ev[k].type == EV_KEY;
				continue;
			}
			/* The joypad's every event on to the port's pad, as it came */
			if (has_menu[i]) pc_event(ev[k].type, ev[k].code, ev[k].value);
			/* A plug in or out: the other output's window, as the
			 * launcher does (plat_audio_jack_poll) */
			if (ev[k].type == EV_SW && ev[k].code == SW_HEADPHONE_INSERT) {
				*plugged = true;
				continue;
			}
			if (ev[k].type == EV_KEY) key_seen(i, &ev[k]);
			if (ev[k].type == EV_KEY && !ev[k].value && has_menu[i] && pkkeys_menu(&K, ev[k].code)) {
				up = true;
				menu_up_us = *cutoff = (int64_t)ev[k].input_event_sec * 1000000 + ev[k].input_event_usec;
			}
			/* Its report whole, so the port's pad says the let-go too */
			if (up && ev[k].type == EV_SYN && ev[k].code == SYN_REPORT) return true;
			/* The joypad's left stick, on to PICO-8's pad while it is held */
			if (ev[k].type == EV_ABS && has_menu[i]) vpad_axis(ev[k].code, ev[k].value);
			if (ev[k].type != EV_KEY || !pkkeys_relevant(&K, ev[k].code, ev[k].value)) continue;
			if (*nk == PK_PASS_MAX) {
				*unreliable = true;
				continue;
			}
			keys[(*nk)++] = (pk_key){ (int64_t)ev[k].input_event_sec * 1000000 + ev[k].input_event_usec,
			                          ev[k].code, ev[k].value };
		}
	}
	*unreliable = true;
	return true;
}

/* Lost ordering cancels every hold and pending event. Query every input,
 * since EVIOCGKEY also removes its queued key events. Recovered MENU may
 * select brightness for a later fresh press; a recovered volume hold never
 * synthesizes a press or repeat. A failed query removes that input. */
static void resync_devices(bool *plugged)
{
	pkkeys_reset(&K);
	for (int i = 0; i < n; i++) {
		unsigned long down[NLONGS(KEY_MAX + 1)] = { 0 };

		if (dropped[i]) continue;  /* wait for SYN_REPORT before querying */
		resync[i] = false;
		if (has_menu[i] || has_vol[i]) {
			if (ioctl(fds[i].fd, EVIOCGKEY(sizeof down), down) < 0) {
				drop_device(i--);
				continue;
			}
			if (has_menu[i]) {
				pkusb_resync(&USB, down, (int)(sizeof down / sizeof down[0]));
				pkkeys_menu_state(&K, K.menu_held || (menu_code >= 0 && HAS(down, menu_code)));
				/* and SELECT's rule from what is down now (pkhot_resync) */
				pkhot_resync(&HOT, pad_held(down));
				vpad_resync();
				pc_resync(fds[i].fd, down);
				usb_resync();
			}
		}
		if (fds[i].fd == jack) *plugged = true;
	}
	lost_menu = lost_vol = false;
}

int main(int argc, char **argv)
{
	int i, clk_err = 0;
	const char *pad_out = NULL;
	char pad_path[300] = "";
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	/* The handheld's MENU and brightness key, by its table, and its
	 * battery's empty voltage, by its profile */
	const int bright_code = dev_code_of(&DEV.input, IN_BRIGHTUP);

	menu_code = dev_code_of(&DEV.input, IN_MENU);
	batt_empty_mv = DEV.batt_empty_mv;
	/* The handheld the boot names, for its glass: the launcher's canvas on
	 * it (panel_fit) */
	plat_profile_boot();
	pk_lit_h_mm = plat_profile()->screen.active_h_mm;

	/* --pad FIFO first, from launch.sh for a port it starts in a namespace
	 * of its own (tools/portroot.c): a copy of the joypad for the port, and
	 * its nodes written to the FIFO (pc_start) */
	if (argc > 2 && !strcmp(argv[1], "--pad")) {
		pad_out = argv[2];
		argv += 2;
		argc -= 2;
	}
	/* Or --app, from launch.sh for an app, which hears a pause before it is
	 * stopped (app_pause) */
	if (argc > 1 && !strcmp(argv[1], "--app")) {
		app_mode = true;
		argv++;
		argc--;
		above_the_app();
	}
	/* --rumble PIPE next, for an app alone: where it writes its wishes for
	 * the motor (rumble_tick). Opened now, before anything that takes
	 * time, so the pipe has its reader when the app first asks */
	if (app_mode && argc > 2 && !strcmp(argv[1], "--rumble")) {
		rumble_path = argv[2];
		argv += 2;
		argc -= 2;
		rumble_fd = rumble_open();
	}
	/* --send DIR next, for an app alone: the folder with the two pipes
	 * between this and the app's keeper for a send to another handheld
	 * (send_tick). Opened now, so the keeper's first line has its reader */
	pk_send_init(&SEND);
	if (app_mode && argc > 2 && !strcmp(argv[1], "--send")) {
		send_dir = argv[2];
		argv += 2;
		argc -= 2;
		send_fd = send_open();
	}
	pk_rumble_init(&RUM, now_ms());
	/* --lights PIPE next, for an app alone: where it writes its signs for
	 * the LEDs (lights_tick) */
	pk_lights_init(&LED);
	if (app_mode && argc > 2 && !strcmp(argv[1], "--lights")) {
		lights_path = argv[2];
		argv += 2;
		argc -= 2;
		lights_fd = lights_open();
	}
	/* --follow PID next, from launch.sh for a program MP4 plays on over
	 * (follow_hold) */
	if (argc > 2 && !strcmp(argv[1], "--follow")) {
		follow_pid = (pid_t)atoi(argv[2]);
		argv += 2;
		argc -= 2;
	}
	/* --menu ELF TAG GAME next, from launch.sh for a port with the in-game
	 * menu (OpenBOR, a port, PortMaster): the launcher to show it, the system's tag and the
	 * game, for menu_show */
	if (argc > 4 && !strcmp(argv[1], "--menu")) {
		menu_elf = argv[2];
		menu_tag = argv[3];
		menu_game = argv[4];
		argv += 4;
		argc -= 4;
	}
	/* Over your PICO-8, its keyboard for CTRL-R first of all, so PICO-8's
	 * SDL finds it as it starts (SDL watches for one made later too) */
	if (menu_tag && port_resets(menu_tag)) kbd = pkkbd_open("/dev/uinput");
	pkkeys_init(&K);
	pkhot_init(&HOT);
	mixer = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC);
	/* The launcher's device database, from launch.sh: $USERDATA_PATH/zyperos.db */
	if (argc > 1 && sqlite3_open_v2(argv[1], &db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) {
		fprintf(stderr, "portkeys: no settings at %s\n", argv[1]);
		sqlite3_close(db);
		db = NULL;
	}
	if (db) {
		sqlite3_busy_timeout(db, 200);
		/* As the launcher has it (src/db.c), for the same reason: a write
		 * on every step, a held key's repeats too, on the key path, and
		 * FULL costs 5x per write to keep the last nudge through a power
		 * cut. The journal mode is the file's and is WAL already; this one
		 * is the connection's, so it is said here too. */
		sqlite3_exec(db, "PRAGMA synchronous=NORMAL;", NULL, NULL, NULL);
	}
	/* As the launcher starts: the saved levels, or for the backlight the
	 * rung nearest what the panel is at. A volume never saved stays
	 * untouched until the first press, which starts from the middle. */
	pk_levels_load(db, pkdev_backlight_file, pkdev_brightness_raw, &L);
	/* And the boosts past the top kept beside them (pkkeys.h): the volume's
	 * gain written to the file the port's plugin reads, so the port starts
	 * with it; the backlight's lift below, with Night Mode's warmth */
	pk_boost_init(&BO, NULL);
	headset = getenv("ZYPEROS_PORT_HEADSET");
	if (headset && !headset[0]) headset = NULL;
	shared_pcm = !app_mode && follow_pid > 0 && getenv("ZYPEROS_MIX_PCM");
	BO.headset = headset != NULL;
	BO.sink = headset;
	BO.shared_pcm = shared_pcm;
	if (headset && getenv("ZYPEROS_USB_BT")) {
		FILE *f = fopen("/tmp/zyperos_btsink", "r");
		char name[32], seq[64], mode[16];
		BO.software = true;
		if (f) {
			if (fgets(name, sizeof name, f) && fgets(seq, sizeof seq, f) && fgets(mode, sizeof mode, f)) {
				name[strcspn(name, "\r\n")] = 0;
				BO.software = strcmp(name, headset) || btvol_route(true, mode) == BTV_SOFTWARE;
			}
			fclose(f);
		}
	}
	pk_looks_init(&LOOKS);
	if (!pk_boost_load(db, &L, &BO))
		fprintf(stderr, "portkeys: no file at %s for the volume boost's gain\n", BO.share_path);
	if (pk_boost_cells(&BO, PK_VOLUME) || pk_boost_cells(&BO, PK_BRIGHT))
		fprintf(stderr, "portkeys: kept from before, volume boost +%d dB, brightness boost %d\n",
		        pk_boost_gain(&BO), pk_boost_lift(&BO));
	pops_load();
	/* Developer SSH for the port's length (pkssh.h), and TERM to end it */
	pkssh_init(db, argc > 1 ? argv[1] : NULL);
	{
		struct sigaction sa;

		memset(&sa, 0, sizeof sa);
		sa.sa_handler = on_term;
		sigaction(SIGTERM, &sa, NULL);
	}
	/* The bar's theme (bar_show): MENU > Appearance, from the same device
	 * database the launcher reads it from, and the zone from the card's
	 * library, from launch.sh: $SHARED_USERDATA_PATH/.zyperos/library.db */
	appearance_read = pkset_text(db, "appearance", appearance_word, sizeof appearance_word);
	/* And the player's look and Auto's hours, which nothing changes while a
	 * port runs either: the bar's colors in both themes, and the hours the
	 * clock turns it at (src/look.h, src/theme.h) */
	if (appearance_read) look_load_db(db);
	/* MENU > Power Button, a press or a hold, as the launcher saved it
	 * (src/powerhold.h); nothing changes it while a port runs */
	{
		char pb[8];

		if (pkset_text(db, POWERHOLD_KEY, pb, sizeof pb)) powerhold_set_mode(!strcmp(pb, "hold"));
	}
	/* MENU > System > FN Switch, the same way: Mute, or the profile's job
	 * where the card chose none (src/fnswitch.h). Its other jobs keep what
	 * the launcher left as the port started */
	{
		char job[16] = "";

		pkset_text(db, FNS_KEY, job, sizeof job);
		pkdev_switch_mutes = fns_job_parse(job, (fns_job)ZYPEROS_PROFILE.fn_switch_job) == FNS_MUTE;
	}
	/* And the headset at the level saved, or silent under the switch, before
	 * the port's first sound */
	pk_boost_route(db, &L, &BO);
	headset_volume();
	pkset_zone_load(argc > 2 ? argv[2] : NULL);
	/* Night Mode: the launcher left the table right as the port started */
	night_again();
	lift_start();
	/* The heat notice the launcher left, in both themes (heat_check), said at
	 * the degrees MENU > System > Slow Down At gave the kernel, as the
	 * launcher says it (heat_trip_c) */
	heat_init(&H);
	{
		char tc[8] = "";
		int c;

		pkset_text(db, THROTTLE_KEY, tc, sizeof tc);
		if ((c = heat_trip_c(atoi(tc), NULL)) > 0) heat_set_trip(&H, (unsigned)c * 1000u);
	}
	notice_load(DS_LIGHT, PORT_HEAT_LIGHT);
	notice_load(DS_DARK, PORT_HEAT_DARK);
	/* ...and the battery's, the same way (batt_save_up) */
	BN.px[DS_LIGHT] = dtov_read(PORT_BATT_LIGHT, &BN.w[DS_LIGHT], &BN.h[DS_LIGHT], NULL);
	BN.px[DS_DARK] = dtov_read(PORT_BATT_DARK, &BN.w[DS_DARK], &BN.h[DS_DARK], NULL);
	/* ...and that a share stopped (screenshare_stopped_up) */
	EN.px[DS_LIGHT] = dtov_read(PORT_SHARE_LIGHT, &EN.w[DS_LIGHT], &EN.h[DS_LIGHT], NULL);
	EN.px[DS_DARK] = dtov_read(PORT_SHARE_DARK, &EN.w[DS_DARK], &EN.h[DS_DARK], NULL);
	/* The low-battery disc and On-Screen Stats over your PICO-8 (over_tick) */
	O.allowed = menu_tag && port_menu_overlays(menu_tag);
	pkover_fps_init(&O.fps);
	over_load();
	/* Over your PICO-8: the hotkeys and Auto Off's time, and the
	 * screenshot's pop-up the launcher left (keys_load, shot_take) */
	keys_load();
	shot_notice_load();
	rec_start_look();
	/* The overlay's layer, where the display has one of its own: its panel
	 * and the launcher's units on it, the notices at them (layer_start) */
	layer_start();

	/* Every event device with a volume key, MENU or a brightness key (by
	 * the handheld's table: MENU is BTN_TRIGGER_HAPPY1 on the Pixel 2's
	 * joypad, BTN_MODE on the Brick's pad, which has its F1 and F2 too), and
	 * the headphone switch: found by what they report rather than by number,
	 * which follows probe order. The order found in no longer matters: the
	 * events are handled in the order of their times. The handheld's own
	 * alone: a keyboard plugged in has a POWER and volume keys of its own,
	 * and what is plugged in is usb_read's. */
	while (d && (e = readdir(d)) && n < PK_DEVICES) {
		char path[300];
		unsigned long keys[NLONGS(KEY_MAX)] = { 0 }, sw[NLONGS(SW_MAX + 1)] = { 0 };
		int fd, clk = CLOCK_MONOTONIC;

		if (strncmp(e->d_name, "event", 5)) continue;
		snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
		/* Not blocking, so a pass reads each device to the end of its queue */
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		if (!evown_fd(fd)) {
			close(fd);
			continue;
		}
		/* First, while nothing is queued yet: a change of clock empties a
		 * queue that has anything in it and says SYN_DROPPED, which is
		 * resynced like any other */
		if (ioctl(fd, EVIOCSCLOCKID, &clk) < 0 && !clk_err) clk_err = errno ? errno : EINVAL;
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
		ioctl(fd, EVIOCGBIT(EV_SW, sizeof sw), sw);
		/* The motor for the boost's buzz (boost_buzz): the first device
		 * with force feedback that rumbles, the joypad */
		if (!buzz_node[0]) {
			unsigned long ff[NLONGS(FF_MAX + 1)] = { 0 };

			if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof ff), ff) >= 0 && HAS(ff, FF_RUMBLE))
				snprintf(buzz_node, sizeof buzz_node, "%s", path);
		}
		/* The power key, on a file of its own (power_read) */
		if (powfd < 0 && HAS(keys, KEY_POWER))
			powfd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (HAS(keys, KEY_VOLUMEUP) || (menu_code >= 0 && HAS(keys, menu_code)) ||
		    (bright_code >= 0 && HAS(keys, bright_code)) ||
		    (jack < 0 && HAS(sw, SW_HEADPHONE_INSERT))) {
			if (jack < 0 && HAS(sw, SW_HEADPHONE_INSERT)) jack = fd;
			has_menu[n] = menu_code >= 0 && HAS(keys, menu_code);
			if (has_menu[n] && !pad_path[0]) snprintf(pad_path, sizeof pad_path, "%s", path);
			has_vol[n] = HAS(keys, KEY_VOLUMEUP) || HAS(keys, KEY_VOLUMEDOWN);
			fds[n].fd = fd;
			fds[n++].events = POLLIN;
		} else {
			close(fd);
		}
	}
	if (d) closedir(d);
	/* Arm before pc_start tells launch.sh that the port can start. A
	 * failed watch or an early return never certifies an empty run. */
	if (!app_mode && access(PORT_RAN, F_OK) == 0 &&
	    !pk_drew_watch(&graphics, PORT_RAN, "/dev/dri", "/dev/fb0"))
		perror("portkeys: cannot watch graphics");
	/* The port's pad, before anything else can read the joypad's first
	 * presses: launch.sh starts the port once it has the line */
	usb_start(joypad_fd());
	pc_start(pad_out, joypad_fd(), pad_path);
	usb_go();
	if (!n) return 1;
	if (!event_clock_fallback(clk_err)) return 1;
	/* The plug as the port starts: a plug in or out from here on is a
	 * change of output (plug_changed) */
	jack_was = jack_route();
	/* And the level written once, whatever the codec was left at: the word
	 * on the quiet speaker may have changed as the launcher left, and
	 * Diatom writes the Brick's speaker by its own last word as it ends.
	 * Both have ended by now. With no quiet asked for, nothing here would
	 * look at the speaker again, and one left cut stayed so to the port's end */
	apply_volume_for(jack_was);

	for (;;) {
		static pk_key keys[PK_PASS_MAX];
		pk_step s[2];
		int wait = bar_tick(), rep = pkkeys_wait(&K, now_ms()), m, nk = 0;
		int pi = -1, pw = -1, vi = -1, ci = -1, ri = -1, si = -1, li = -1;
		bool plugged = false, unreliable = false;
		int64_t cutoff;

		if (g_term) {
			if (pk_drew_empty(&graphics)) fprintf(stderr, PORTWHY_EMPTY "\n");
			level_back();
			rumble_end();
			lights_end();
			overlay_end();
			pkssh_stop();
			return 0;
		}
		if (!n && G.fd < 0) {
			fprintf(stderr, "portkeys: no keys left to read\n");
			level_back();
			rumble_end();
			lights_end();
			overlay_end();
			pkssh_stop();
			return 0;
		}
		/* Developer SSH's next look (pkssh.h) */
		{
			int sw = pkssh_tick(now_ms());

			if (sw >= 0 && (wait < 0 || sw < wait)) wait = sw;
		}
		/* A held key's next repeat, or at once when events wait for this
		 * pass (pkkeys_wait) */
		if (rep >= 0 && (wait < 0 || rep < wait)) wait = rep;
		/* POWER held in Hold mode: the bar's next segment, or the hold's
		 * end, which no event marks */
		{
			int hw = powerhold_next_ms(&PW, (unsigned)now_ms(), OSDBAR_POWER_STEPS);

			if (hw >= 0 && (wait < 0 || hw < wait)) wait = hw;
		}
		/* SELECT held as MENU, and MENU+START: their pills' next segment,
		 * which no event marks */
		{
			int sw = sel_bar_next(now_ms()), hw = home_bar_next(now_ms());

			if (sw >= 0 && (wait < 0 || sw < wait)) wait = sw;
			if (hw >= 0 && (wait < 0 || hw < wait)) wait = hw;
		}
		/* While the port's file is borrowed, look at it at least five times a
		 * second. held() (kcmp, and whether this is still the master) is asked
		 * in bar_tick, which runs when this returns, and the wait above is up
		 * to the end of the 1.5 s the bar shows when nothing is pressed: a port
		 * that gave the master up or closed the display meanwhile would be
		 * found at the end of it and not before, all that time with its file
		 * and its master kept alive by this copy (see the top of this file). */
		if (G.fd >= 0 && (wait < 0 || wait > 200)) wait = 200;
		/* A port's first frame, and what its resume came to */
		{
			int sw = states_tick();

			if (sw >= 0 && (wait < 0 || sw < wait)) wait = sw;
		}
		/* Night Mode's next start or end */
		{
			int nw = night_wait();

			if (nw >= 0 && (wait < 0 || nw < wait)) wait = nw;
		}
		/* Whether the TV that plays the sound still does */
		{
			int qw = tv_quiet_wait();

			if (qw >= 0 && (wait < 0 || qw < wait)) wait = qw;
		}
		/* A share's hour counting: a look well inside the clock's gap */
		{
			int aw = screenshare_alone_wait();

			if (aw >= 0 && (wait < 0 || aw < wait)) wait = aw;
		}
		/* The battery, every BATT_EVERY_MS (batt_flat) */
		{
			long now = now_ms();
			int pct = -1, mv = 0;
			bool charging = false, ok;
			batt_verdict v;

			if (now - batt_next >= 0) {
				ok = batt_now(&pct, &charging, &mv);
				/* Auto Off's clock held on the charger (idle_tick) */
				if (ok) idle_charging = charging;
				/* The low-battery disc's level (lowbat_reading) */
				if (ok) lowbat_reading(pct, charging);
				/* "Battery almost empty" before the end (batt_save_note):
				 * up at the next pass, which comes at once */
				if (batt_save_note(ok, pct, charging)) wait = 0;
				v = batt_flat(ok, pct, charging, mv);
				if (v == BATT_EMPTY_VOLTAGE)
					fprintf(stderr, "portkeys: battery %d mV, under %d mV on %d readings in a row, at %d%%; empty, the port ends\n",
					        mv, batt_empty_mv, BATT_EMPTY_MV_READINGS, pct);
				else if (v == BATT_EMPTY_LEVEL)
					fprintf(stderr, "portkeys: battery %d%%, empty; the port ends\n", pct);
				if (v != BATT_FINE) save_and_end_port(false);
				batt_next = now + BATT_EVERY_MS;
			}
			if (wait < 0 || wait > batt_next - now) wait = (int)(batt_next - now);
		}
		/* Auto Off counting: a look well inside its gap (idle_tick) */
		if (idle_c.seconds > 0 && (wait < 0 || wait > (int)IDLE_GAP_MS - 100)) wait = (int)IDLE_GAP_MS - 100;
		/* The pad PICO-8 reads: chord.h's next turn, or the next look at it */
		if (vpad_wait >= 0 && (wait < 0 || vpad_wait < wait)) wait = vpad_wait;
		/* The port's pad: MENU+START's hold while the joypad is held */
		if (pc_wait >= 0 && (wait < 0 || pc_wait < wait)) wait = pc_wait;
		/* The screenshot's hold, a recording's end (rec_tick) */
		if (rec_wait >= 0 && (wait < 0 || rec_wait < wait)) wait = rec_wait;
		/* An app's motor: the end of its run, or the pipe's next read */
		{
			int rw = rumble_wait();

			if (rw >= 0 && (wait < 0 || rw < wait)) wait = rw;
			rw = lights_wait();
			if (rw >= 0 && (wait < 0 || rw < wait)) wait = rw;
		}
		m = n;
		/* The port's end, while its display is borrowed */
		if (G.pidfd >= 0) {
			pi = m;
			fds[m].fd = G.pidfd;
			fds[m++].events = POLLIN;
		}
		/* And the power key */
		if (powfd >= 0) {
			pw = m;
			fds[m].fd = powfd;
			fds[m++].events = POLLIN;
		}
		/* And the next vertical blank, while On-Screen Stats counts the
		 * frames (over_vblank) */
		if (over_poll_fd() >= 0) {
			vi = m;
			fds[m].fd = over_poll_fd();
			fds[m++].events = POLLIN;
		}
		/* And the port's rumble on its pad (pc_ff) */
		if (pc_poll_fd() >= 0) {
			ci = m;
			fds[m].fd = pc_poll_fd();
			fds[m++].events = POLLIN;
		}
		/* And an app's wishes for the motor, where the pipe is due a read */
		if (rumble_asks()) {
			ri = m;
			fds[m].fd = rumble_fd;
			fds[m++].events = POLLIN;
		}
		/* And the keeper's line for an app's send to another handheld */
		if (send_fd >= 0) {
			si = m;
			fds[m].fd = send_fd;
			fds[m++].events = POLLIN;
		}
		/* And its signs for the LEDs */
		if (lights_asks()) {
			li = m;
			fds[m].fd = lights_fd;
			fds[m++].events = POLLIN;
		}
		/* And what is plugged in, and a plug (usb_read) */
		m += (int)outdev_fds(fds + m);
		if (poll(fds, (nfds_t)m, wait) < 0) continue;
		if (pi >= 0 && (fds[pi].revents & (POLLIN | POLLHUP | POLLERR))) release(true);
		rumble_tick(ri >= 0 ? fds[ri].revents : -1);
		send_tick(si >= 0 ? (fds[si].revents & POLLIN) : -1);
		lights_tick(li >= 0 ? fds[li].revents : -1);
		if (pw >= 0 && fds[pw].revents) power_read();
		if (vi >= 0 && fds[vi].revents) over_vblank();
		if (ci >= 0 && fds[ci].revents) pc_ff();
		power_due();
		night_tick();

		/* poll is only a wakeup hint. A key may arrive on an fd after poll
		 * checked it but before another fd woke us. Read ALL open inputs,
		 * then handle a single ordered batch, within the stated bounds. */
		if (!ev_clock_us(&cutoff)) {
			overlay_end();
			return 1;
		}
		/* The joypad first: MENU let go in it is where this pass ends */
		menu_up_us = 0;
		for (int pad = 1; pad >= 0; pad--)
			for (i = 0; i < n; i++) {
				if (has_menu[i] != (pad == 1)) continue;
				if ((fds[i].revents & POLLNVAL) ||
				    !read_device(i, keys, &nk, &unreliable, &plugged, &cutoff) ||
				    (fds[i].revents & (POLLHUP | POLLERR))) {
					unreliable = true;
					drop_device(i--);
				}
			}
		usb_read(keys, &nk, &unreliable, cutoff);
		for (i = 0; i < n; i++) unreliable |= dropped[i] || resync[i];
		unreliable |= lost_menu || lost_vol;
		if (unreliable || !keys_pass(keys, nk, cutoff)) resync_devices(&plugged);

		/* MENU on its own: the in-game menu, over a port that has one
		 * (menu_show). What was pressed while it was up was the launcher's,
		 * POWER and the volume keys too, so this side's keys start again
		 * from what is down now. */
		if (pkkeys_menu_tapped(&K) && !vpad_home && menu_show()) {
			power_drain();
			usb_drain();
			resync_devices(&plugged);
		}
		/* MENU's chords (src/menukeys.h): the screenshot, the lock */
		{
			const unsigned mk = pkkeys_menu_acts(&K);

			if (mk & (1u << MK_SHOT)) {
				fprintf(stderr, "portkeys: MENU's chord, Screenshot\n");
				shot_pressed();
			}
			/* The lock: the launcher's, over the program stopped; what
			 * was pressed while it was locked was the launcher's, as
			 * after the menu */
			if ((mk & (1u << MK_LOCK)) && lock_show()) {
				power_drain();
				usb_drain();
				resync_devices(&plugged);
			}
		}
		/* POWER clicked while MP4 plays behind the port (power_read): the
		 * same lock */
		if (pw_lock) {
			pw_lock = false;
			if (lock_show()) {
				power_drain();
				usb_drain();
				resync_devices(&plugged);
			}
		}
		/* And after what a resume or POWER had to say (states_tick,
		 * save_and_end_port) */
		if (keys_again) {
			keys_again = false;
			power_drain();
			resync_devices(&plugged);
		}
		/* SELECT's hotkeys over your PICO-8 (hot_do): Reset Game's question
		 * is a menu too, after which the keys start again in the same way */
		if (hot_pending) {
			const unsigned acts = hot_pending;

			hot_pending = 0;
			if (hot_do(acts)) {
				power_drain();
				usb_drain();
				resync_devices(&plugged);
			}
		}
		/* The screenshot's hold, and a recording that runs */
		rec_wait = rec_tick(now_ms(), cutoff / 1000);
		awake_look(now_ms());
		idle_tick(now_ms());
		screenshare_alone_tick(now_ms());
		{
			const int hold = screenshare_hold_tick(now_ms());

			if (hold >= 0 && (rec_wait < 0 || hold < rec_wait)) rec_wait = hold;
		}
		/* The pad PICO-8 reads: chord.h between events, MENU+START's hold,
		 * the joypad held or let go of (vpad_poll); its next look bounds
		 * the next poll's wait */
		vpad_wait = vpad_poll(now_ms(), cutoff / 1000, joypad_fd(), ev_clock);
		/* The port's pad: the joypad held again after the launcher was up
		 * over the port, and MENU+START's hold while it is (pc_poll) */
		pc_wait = pc_poll(now_ms(), joypad_fd());
		usb_hold();

		if (plugged) plug_changed();
		tv_quiet_tick();

		/* A held key's repeats, on the launcher's clock */
		m = pkkeys_tick(&K, now_ms(), s, 2);
		for (i = 0; i < m; i++) press(&s[i]);
		/* SELECT's hold as MENU, and then MENU+START's, on the bar, as
		 * this pass left them */
		sel_bar(now_ms());
		home_bar(now_ms());
		/* And the boost's, after this pass's steps (boost_clock) */
		boost_clock(&K);
	}
}
