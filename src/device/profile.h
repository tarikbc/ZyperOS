/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DEVICE_PROFILE_H
#define ZYPEROS_DEVICE_PROFILE_H

/* What a handheld is, stated once (docs/building.md,
 * Devices): its name and folders, its
 * screen as glass and pixels, its controls as they are printed, the chords it
 * needs because a button is missing or doubles as another, and what it has -
 * Bluetooth, a speaker or two, a GPU that draws the old screens. Facts, never
 * guesses: everything here was true of the device when it was written, and
 * nothing is worked out at run time.
 *
 * Live questions stay in the device files (src/device/<name>.c): whether a
 * Wi-Fi adapter is plugged in, whether the charger's limit can be written now,
 * whether MENU is being held. A screen asks the profile what the handheld has
 * and the platform what it is doing.
 *
 * One profile a device, in src/device/<id>_profile.c, plain data with no SDL
 * so a check links it as it is. The device build links its own; the host
 * build links them all and wears one (--device), so every handheld's screens
 * can be looked at on a computer. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../appneeds.h"
#include "../inbutton.h"
#include "devinput.h"   /* dev_input: the codes and sticks it reports */
#include "devgpio.h"    /* dev_gpio: the GPIO lines its device tree names */
#include "td_model.h"   /* td_model: a handheld's 3D drawing */
#include "handhelds.h"  /* ZY_HANDHELDS: every handheld in the tree (config/handhelds) */

/* How brightness is changed: keys of its own (the Brick's F1 and F2), or
 * MENU with a volume key, on a device that has none (the Pixel 2) */
typedef enum { DEV_BRIGHT_KEYS, DEV_BRIGHT_MENU_VOL } dev_bright;

/* What shutting the handheld does (`lid` below) */
typedef enum { DEV_LID_NONE, DEV_LID_WATCHED, DEV_LID_SLEEPS } dev_lid;

/* What a missing or doubled button makes the player press instead. */
typedef struct {
	dev_bright bright;
	/* MENU is FUNCTION, seen when it is let go (a chord's press may be next) */
	bool menu_on_release;
	/* L2 and R2 are taps, seen when let go without the other: together they
	 * are the battery's level on the lights */
	bool lr2_taps;
	/* MENU+START held a second goes Home from anything (tools/zyhome.c) */
	bool home_chord;
	/* ...and HOME, a key of its own, goes Home too, at its press (the Brick
	 * Pro's, IN_HOME in its input): the pages name it for Home */
	bool home_key;
	/* L2+R2 flashes the battery's level on lights of the device's own */
	bool battery_chord;
	/* The pages say beside the d-pad that the left stick moves as it does,
	 * by its click's name (L3): the R36S's. Its input's left stick is the
	 * d-pad's (dev_input), which tools/inmodel-check.c holds it to */
	bool stick_dpad;
} dev_chords;

/* A control's cap as the device has it, and the mark on it from the design
 * system's closed set (never a vendor's logo: a key that shows one is its
 * word, as the Brick's MENU). The glyph on screen is drawn from these in the
 * theme's colors; cap_rgb is for the 3D handheld alone. */
typedef enum { DEV_CAP_ROUND, DEV_CAP_PILL, DEV_CAP_ROCKER, DEV_CAP_DPAD,
               DEV_CAP_SHOULDER, DEV_CAP_STICK,
               DEV_CAP_CRESCENT /* flat on top, round below: the RGB20S's FN */ } dev_cap;
typedef enum { DEV_ICON_NONE, DEV_ICON_SQUARE, DEV_ICON_PLAY, DEV_ICON_DOTS,
               DEV_ICON_STICK } dev_icon;

typedef struct {
	in_button   id;
	const char *label;       /* as printed: "A", "MENU", "F1", "VOL+" */
	dev_cap     cap;
	dev_icon    icon;
	uint32_t    cap_rgb;     /* 0xRRGGBB, 0 for the body's own dark */
} dev_button;

/* A setting's default a device gives, a library key and its value: a core
 * option tuned on it ("coreopt.<tag>.<option>", src/coreopts.h) */
struct pwron_chip;   /* src/pwron.h */
typedef struct { const char *key, *value; } dev_default;

/* A zone of RGB lights a player turns on and off for their colour at rest
 * (MENU > LED Lights, DESIGN.md 11.27): its word, as the board's gauge file
 * names it (FRAME_ZONES), and its row's name, a string id */
typedef struct { const char *word; int name; } dev_light_zone;

/* What goes silent on the handheld while a TV plays its sound alone */
typedef enum {
	SPEAKER_QUIET_NOT_PROVEN,   /* not heard on one yet: no Sound row, the sound on both */
	SPEAKER_QUIET_SPEAKER,      /* the speaker; headphones in the jack go on, the jack being read */
	SPEAKER_QUIET_ALL,          /* headphones in the jack too: it cannot tell them from the speaker */
} speaker_quiet_kind;

typedef enum { DEV_WIFI_NONE, DEV_WIFI_ADAPTER, DEV_WIFI_BUILTIN } dev_wifi;

/* A video the board's CPU decodes for an app (sdk/include/zyper/video.h):
 * the codec by the facts' word ("h264", "hevc"), the size, the pictures a
 * second, and whether that is with ZY_VIDEO_LOW_DELAY, a picture out as soon
 * as its unit is in. Measured on the handheld by tools/zyvideo-bench.c with
 * a game's bitrate, never guessed: a line stands where 95 units in 100 are
 * decoded, copied to a texture and drawn in three quarters of a picture's
 * time, so the app has the rest. */
typedef struct { const char *codec; int w, h, fps; bool low_delay; } dev_video;

/* The RK3326's slow-down trip (a profile's throttle): px30.dtsi's
 * trip-point-1 and gpu-target, 85 C, the second of each zone's three trips
 * and the one its cooling map names. Every RK3326 handheld's tree includes
 * px30.dtsi and none sets its own thermal zones. `def`: the degrees Slow Down
 * At has until the player picks. */
#define DEV_THROTTLE_PX30(def) { .trip = 1, .tree_c = 85, .def_c = (def) }

/* The TrimUI A133P's slow-down trip (Brick, Brick Pro, Smart Pro): trip 1 of
 * cpu_thermal_zone, the one its cooling map names, `tree` C in the device
 * tree as in TrimUI's own (63 on the Brick and the Brick Pro, 80 on the
 * Smart Pro); its gpu_thermal_zone has no trips, so `zones` names the CPU's
 * alone. Slow Down At's `n` choices are 5 C apart up to it, never over it
 * (step_c THROTTLE_DOWN_C, -5), and it has the tree's own until the player
 * picks; "Getting hot" stays at 85 C whatever it is (warn_c). */
#define DEV_THROTTLE_A133P(tree, zones_, n) \
	{ .trip = 1, .tree_c = (tree), .def_c = (tree), .step_c = -5, .choices = (n), .warn_c = 85, .zones = (zones_) }

typedef struct device_profile {
	/* Exact DT model property values for older boots without a handheld
	 * argument. Optional, terminated by NULL. Never match on panel size. */
	const char *const *board_models;
	const char *id;          /* "pixel2": --device, the build's DEVICE */
	const char *name;        /* "GKD Pixel 2", as people call it */
	/* "Pixel 2": the model alone, as one handheld names another (the Link
	 * Cable's "Pixel 2 7F2A") and as About's thanks say whose kernel it is
	 * ("The G350 kernel", where the full name did not fit in every
	 * language); src/link.h's LINK_MODEL_MAX bytes at most */
	const char *short_name;
	/* About's thanks for its kernel: who made it ("ROCKNIX"), beside "the
	 * %s kernel" of its short_name */
	const char *kernel;
	const char *userdata;    /* the card's .userdata/<this> folder */
	const char *boot_label;  /* the boot partition's FAT label */
	/* The glass and its pixels: physical facts only. The layout system
	 * works the canvas out from them, the platform the scale. */
	struct {
		int   panel_w, panel_h;          /* pixels, as the panel scans */
		int   turn;                      /* clockwise degrees to the picture */
		float active_w_mm, active_h_mm;  /* the lit area, landscape */
		int   inset_t, inset_r, inset_b, inset_l;   /* panel pixels */
		int   aspect_w, aspect_h;
		/* Scanout and rendering may register different DRM primary nodes. */
		bool  separate_kms;
		bool  still;                     /* a panel still can be saved */
	} screen;
	dev_chords        chords;
	/* What it reports, mapped onto the logical buttons: ONE table a device
	 * (src/device/<id>_input.h), which src/inengine.h reads and nothing
	 * else */
	dev_input         input;
	/* Its pad as SDL knows it, for your PICO-8's mapping line (src/p8pad.h,
	 * the same table's: src/device/<id>_input.h); { NULL } for none */
	dev_sdl_pad       sdl_pad;
	const dev_button *buttons;
	int               n_buttons;
	/* Its 3D drawing for the tutorial and the Controls tab (td_model.h),
	 * NULL where it has none yet: never another device's, but on the host */
	const td_model *model;
	/* `model` is another device's: the host's desktop borrows the Pixel 2's
	 * for the Controls tab while it teaches the Brick's F1 and F2, so the
	 * tutorial shows it only with the Pixel 2's chords (dev_tutorial_model) */
	bool model_borrowed;
	bool bluetooth;          /* onboard */
	bool usb_bluetooth;      /* an HCI controller may come and go on the host port */
	/* What A on a Quick Settings tile does (src/quick_radio.c): true, it
	 * switches the radio here; false, it opens the page, until the switch
	 * has been seen on this handheld */
	struct { bool wifi, bluetooth; } tile_switches;
	bool gpu_shaders;        /* Diatom's old screens are a GPU's pass here */
	/* Diatom gives a core that asks for one a GPU to draw its frames on
	 * (SET_HW_RENDER): the Dreamcast's, the N64's, the PSP's, Saturn's */
	bool gpu_frames;
	/* The FNA ports that start with Vulkan here, by their scripts' names, "|"
	 * between (src/portgfx.h), or NULL for none: each measured faster with it
	 * on this handheld, same scene and picture checked. The same GPU does not
	 * say it: Celeste's title screen is 38.7 fps with Vulkan and 28.2 with
	 * OpenGL ES on the Pixel 2, and 30.6 and 44.0 on the R36S (2026-12-28) */
	const char *vulkan_ports;
	bool speaker_mono;       /* one built-in speaker */
	/* What can be silent while a TV plays the handheld's sound
	 * (plat_speaker_quiet, src/speakerquiet.h). Set once it was heard on
	 * one: the silence, the TV's sound whole, and the sound back after each
	 * way a share ends (docs/porting.md, section 4). Not proven on all of
	 * them until then. */
	speaker_quiet_kind speaker_quiet;
	/* The volume boost's cells past the top (src/boost.h, DESIGN.md 11.6),
	 * each BOOST_DB_CELL dB; 0 for BOOST_VOL_CELLS, every handheld's six.
	 * Fewer where the top and the cells together would pass what its
	 * speaker was heard to take (the R36S's four, src/device/
	 * r36s_levels.h) */
	int boost_vol_cells;
	/* The FN switch: a switch with two positions the handheld's file reads
	 * (plat_fn_switch; the TrimUI Brick's and Brick Pro's side switch and
	 * the Smart Pro's on its bottom edge, PH19, gpio243), and the job MENU >
	 * System > FN Switch gives it (src/fnswitch.h). fn_switch_job is that
	 * job on a new card, an fns_job: Mute where the switch always muted (the
	 * Brick's, so a card from before keeps it), Nothing where it did nothing
	 * before (the Smart Pro's). With Mute held, the top bar's muted speaker
	 * and the volume bar's Muted follow it */
	bool fn_switch;
	int  fn_switch_job;
	/* A rumble motor the launcher and Diatom run (Diatom's caps.rumble):
	 * MENU > Sound > Rumble and the in-game Controls tab's row are here
	 * alone, and the step's buzz (plat_rumble_buzz) */
	bool rumble;
	/* What reads its sticks takes a gain for each direction, so the sticks
	 * can be calibrated (src/stickcal.h): the R36S's joypad driver, the
	 * Smart Pro's sppad. On a handheld its sticks file says it
	 * (plat_stick_gains, src/device/build.h's `sticks`); the host, with no
	 * reader, reads this, so its shots and desk mode show what the handheld
	 * does */
	bool stick_gains;
	bool player2;            /* NES Player 2 was built and tried on it */
	bool link_wifi;          /* the Link Cable over Wi-Fi, the same */
	/* ...and over one USB-C cable between two of it: a port that can be the
	 * host for the other (usbrole) and the gadget at its own address (link.h) */
	bool link_cable;
	bool usb_shared_port;    /* one port for the computer and accessories */
	/* Its card slots: 1, or 2 where a second card holds games beside the
	 * system card (the R36S's TF2, which plastron's cardslot mounts at
	 * /mnt/SDCARD2: src/card2.h). Every handheld states it; a second
	 * slot's rows, tabs and questions show only where it is 2 */
	int card_slots;
	/* The second slot's name as printed on the handheld ("TF2"), which a
	 * notice names where the person acts ("Put it back in TF2"); NULL
	 * with one slot. The image's cardslot says the same (its board's
	 * /etc/default/cardslot SLOT=; tools/cardslot-image-check.py) */
	const char *slot2_name;
	/* That port's policy where it is not a USB device first (src/usbport.h,
	 * usbport_of): a host until a screen holds it for a computer
	 * (host_default), its far end then the gadget controller's state alone
	 * (udc_peer: a PHY that cannot tell a computer), and a line on File
	 * Transfer's way in over the cable about which cable (cable_hint, a
	 * string id; 0 for none). Data, not code, so every program that links
	 * the profiles links no USB code with them. All false: a USB device
	 * first, whose PHY tells a computer by itself. And `pads`: the port
	 * powers a pad or a keyboard and the kernel reads it, so the launcher
	 * may offer one (plat_usb_pad); false on a port that is never a host.
	 * `no_charge`: a computer on it does not charge the battery, and no
	 * word says it does */
	struct {
		bool quick_usb;   /* one Quick Settings tile for accessories and file transfer */
		bool host_default;
		bool udc_peer;
		int  cable_hint;
		bool host_demand;
		bool pads;
		bool no_charge;
	} usb_port;
	/* Its battery charges through a charger the system cannot stop: the
	 * R36S's DC port feeds one of its own, beside the RK817's, which says
	 * CHRG_OFF with nothing on its input while the battery takes the charge
	 * (docs/devices/r36s.md, "Charging"). No Charge Limit row then
	 * (DESIGN.md 11.26), and no limit set. False, the default, offers it
	 * wherever the charger's driver has one (plat_charge_limit_supported) */
	bool no_charge_limit;
	/* The power chip that keeps how long POWER is held to turn the handheld
	 * on (src/pwron.h): MENU > Power Button > Turn On's times are the
	 * chip's. NULL where there is none to set. */
	const struct pwron_chip *pwron;
	/* A gamma table between the frame and the panel, per channel, that
	 * MENU > Display > Screen Colors sets (src/panelgamma.h): the Pixel 2's VOP */
	bool screen_colors;
	/* The parts of MENU > Side Lights the device's own lights can show, a bit
	 * each as src/sidelights.h numbers them (1u << LP_BAR ...), drawn by
	 * plastron's gauge; 0 where it has none, and no Side Lights row. The
	 * Pixel 2's four lights and the Brick's LEDs show every part; the R36S's
	 * one light, red or green and never dark, shows those a colour can say
	 * (docs/devices/r36s.md, "The light"). */
	unsigned side_lights;
	/* Those lights are RGB LEDs that plastron's gauge writes as one frame
	 * (the TrimUI Brick's, Brick Pro's and Smart Pro's 23, kernel patch
	 * 0046's /sys/class/led/frame), with three levels of brightness in its
	 * board file (FRAME_LEVELS): LED Lights' page has their Color, Effect
	 * and Brightness too (src/sidelights.h). And the zones a player turns on
	 * and off one by one where it is known which LEDs are where: the board
	 * file's FRAME_ZONES, the same words in the same order, NULL-ended;
	 * NULL where it is not known (the Brick's and the Brick Pro's, until a
	 * tester has seen them lit one by one). */
	bool rgb_lights;
	const dev_light_zone *light_zones;
	/* Or one light (plastron's gauge's ONE_LIGHT, lights_one): the R36S's
	 * red and green on gpio2 PB5, one colour while the line is high and
	 * the other while it is low, never dark. LED Lights' page has Color,
	 * the light at rest, by what the board's device tree says on the LED's
	 * node (src/sidelights.h, side_one_read): its colours, and Off on the
	 * boards of the family whose light can go dark. */
	bool one_light;
	dev_wifi wifi;
	/* What it plays for an app, ended by a codec of NULL; NULL until the
	 * handheld was measured, and zy_video_can then says no to everything */
	const dev_video *video;
	/* The memory it was measured with, where boards of this handheld differ
	 * in it: the kernel's devfreq folder of the memory's clock, and the rate
	 * the measured board's ran at, in Hz. A board with no such folder, or
	 * with a slower memory, plays no video for an app: nobody measured one
	 * (dev_plays_video). NULL and 0 where every board is as the measured
	 * one. */
	struct { const char *devfreq; long hz; } video_memory;
	/* The chip's thermal zones by their type, as its device tree names
	 * them, the hottest of them its temperature (src/thermal.h);
	 * NULL-ended, or NULL where none is read */
	const char *const *thermal_zones;
	/* Where its kernel starts to slow the chip down: the trip of each of
	 * thermal_zones that the tree's cooling maps hang on, by its number in
	 * the zones' trip_point_<n>_temp, and its degrees C in the tree. On
	 * every RK3326 handheld px30.dtsi's trip 1, 85 C (soc-thermal's on the
	 * CPU's cpufreq, gpu-thermal's on the GPU's devfreq; trip 0, 70 C, has
	 * no map). MENU > System > Slow Down At moves it 5 or 10 C up
	 * (src/throttle.h, plat_throttle_set); on the TrimUI handhelds 5 or
	 * 10 C down, never over the tree's own (step_c THROTTLE_DOWN_C).
	 * tree_c 0: no row, the tree's trips left as they are */
	struct {
		int trip;
		int tree_c;
		int def_c;   /* Slow Down At's until the player picks: one of its choices */
		int step_c;  /* 0: the choices go up from tree_c; THROTTLE_DOWN_C: down to it */
		int choices; /* how many (src/throttle.h, throttle_count): 0 for THROTTLE_CHOICES */
		/* The degrees "Getting hot" is said at (src/heat.h), where they
		 * do not follow the trip: 85 on the TrimUI handhelds, whose trips
		 * (63 C on the Brick) are crossed in normal play, where the
		 * notice would worry a player for nothing; 0 follows the trip
		 * Slow Down At gives, as on the RK3326 handhelds */
		int warn_c;
		/* The zones that have that trip, where not every one of
		 * thermal_zones does (the A133P's gpu_thermal_zone has no trips):
		 * NULL for thermal_zones (dev_throttle_zones) */
		const char *const *zones;
	} throttle;
	/* A clamshell's lid (src/lid.h): none; its switch read and logged and
	 * nothing done, until a unit has shown that its sleep works; or the
	 * sleep and all that goes with it */
	dev_lid lid;
	/* Asleep this many seconds with the lid shut, on the battery and with
	 * the game's save proven, it turns itself off (src/lid.h); 0 with no
	 * lid */
	int lid_off_s;
	/* The battery's voltage, in mV and under load, under which the launcher
	 * saves the game and powers off whatever the level says, a little over
	 * where the battery cuts out (src/battempty.h); 0 for none, the level's
	 * rule alone */
	int batt_empty_mv;
	/* A video format whose pictures this handheld was measured not to keep up
	 * with, and from how many pixels a second: "av1 124416000". What is said
	 * too big here before anything was played (src/vidwatch.h, vw_limit);
	 * NULL where none was measured. */
	const char *video_big;
	/* The core options measured on this handheld, its GPU or its motor,
	 * given at run time under the player's own (src/coreopts.h); ends in
	 * { NULL, NULL }, or NULL for none */
	const dev_default *coreopts;
	/* The systems whose games can be recorded on it (src/recsys.h), by
	 * their tags (config/systems.cfg), NULL-ended: those measured to run as
	 * well with a recording as without. NULL where none was: a handheld
	 * with no recording */
	const char *const *rec_systems;
	/* What was measured on it and found to lose nothing: REC_GAMES for the
	 * list above, REC_SCREEN for the whole screen's recording. A release
	 * offers that alone, a test version the rest too. src/recsys.h says
	 * what each of the two has to pass, the same on every handheld */
	unsigned rec_measured;
#define REC_GAMES  1u
#define REC_SCREEN 2u
	/* The PSP games that start at 30 pictures a second, by a part of their
	 * names, "|" between (src/gamerate.h), or NULL for none */
	const char *rate30;
	/* The GPIO lines its device tree names (src/device/devgpio.h, one table
	 * a device in src/device/<id>_gpio.h), for Developer Tools' GPIO page;
	 * NULL and 0 where none is stated (the host's desktop) */
	const dev_gpio    *gpio;
	int                n_gpio;
	/* The regulator that powers the USB port's 5 V out, by the name its
	 * tree gives it (the controller's vbus-supply): Developer Tools' Power
	 * and USB page reads whether it is on. NULL where none is known */
	const char        *usb_5v;
	/* The same handheld on a board with another panel: that board's
	 * profile, the same as this one but its screen's pixels and its GPIO
	 * lines, worn when the panel comes up at its mode (plat_profile_panel).
	 * The R46H's board HL-R46H-V22, 640x480, beside its V20's 1024x768:
	 * one case, one name, one aspect, so the canvas laid out before the
	 * panel is known stays the same. The R36S's clone board with a 720x720
	 * panel (the R36 Ultra's), beside its 640x480: another aspect, so the
	 * launcher makes its canvas again when it wears the twin
	 * (src/device/pixel2.c). A handheld with boards of three panels has the
	 * third as the twin's own twin (the R36S's: the R36 Ultra X's
	 * 1024x768). NULL for one panel, and for the last. */
	const struct device_profile *panel_twin;
} device_profile;

/* Each handheld's, device_profile_<id> in src/device/<id>_profile.c, for
 * every id in config/handhelds (src/device/handhelds.h), one another's image
 * carries among them, and the host's */
#define ZY_PROFILE_EXTERN(id) extern const device_profile device_profile_##id;
ZY_HANDHELDS(ZY_PROFILE_EXTERN)
#undef ZY_PROFILE_EXTERN
extern const device_profile device_profile_desktop;

/* The Pixel 2's core options (src/device/pixel2_coreopts.c), linked on every
 * device: they are what 1.0.5 seeded into every card's library, which the
 * one-time cleanup (coreopts_migrate) takes out wherever the card is now */
extern const dev_default dev_coreopts_pixel2[];

/* The profile in force, never NULL: the build's own, or the one the host
 * build was told to wear */
const device_profile *plat_profile(void);
/* Wear the linked profile named `id`; false, and nothing changed, when the
 * build has none by that name (a device build has its own and the ones its
 * image carries alone) */
bool plat_profile_select(const char *id);
/* Wear the profile the kernel's line names (zyperos.handheld=ID), so an
 * image that carries another handheld runs as that one: from `line`, or from
 * /proc/cmdline (ZYPEROS_CMDLINE_FILE in the checks). False, and the build's
 * own kept, with no such word or no linked profile by that id */
bool plat_profile_from_cmdline(const char *line);
bool plat_profile_boot(void);
/* The panel came up at `w` x `h` (as it scans): where the profile in force
 * has a panel_twin (or that one has) with that mode and is not that mode itself, wear the
 * twin, so the screen's facts are the board's (its pixels in the log
 * pack's facts, the display's page, the shots' cells). True when it did.
 * The handheld is the one the boot named; its panel only picks which of
 * its boards' screens. */
bool plat_profile_panel(int w, int h);
/* The `i`th linked profile, from 0, or NULL past the last: every handheld on
 * the host, the device's own and the ones its image carries on a device */
const device_profile *plat_profile_at(int i);
/* Enough space for every profile and the host, including the terminator. */
#define ZY_PROFILE_WORD(id) #id ", "
enum { PLAT_PROFILE_IDS_CAP = sizeof(ZY_HANDHELDS(ZY_PROFILE_WORD) "desktop") };
#undef ZY_PROFILE_WORD

/* The linked profiles' ids, ", " between them, into `out` (for --device's
 * error: "pixel2, brick, r36s, desktop" on the host, the device's own on a device) */
void plat_profile_ids(char *out, size_t n);
/* `b` as `p` prints it, or NULL where `p` has no such control */
const dev_button *dev_button_of(const device_profile *p, in_button b);
/* The word printed on (or over) the key that is MENU, for the words that
 * name it ("Press %s for settings"): MENU on the Pixel 2 and the Brick, FN
 * on the R36S; MENU where `p` has none. Inline, as dev_role_keys, so the
 * tutorial's check needs no profile in force. */
static inline const char *dev_menu_word(const device_profile *p)
{
	int i;

	for (i = 0; p && i < p->n_buttons; i++)
		if (p->buttons[i].id == IN_MENU && p->buttons[i].label && *p->buttons[i].label)
			return p->buttons[i].label;
	return "MENU";
}

/* The zones whose throttle.trip Slow Down At moves: its own list where not
 * every one of thermal_zones has that trip, else thermal_zones */
static inline const char *const *dev_throttle_zones(const device_profile *p)
{
	return p->throttle.zones ? p->throttle.zones : p->thermal_zones;
}

/* What a chord does, named rather than spelled: screens ask for the role and
 * get the buttons this handheld does it with */
typedef enum {
	DEV_ROLE_BRIGHTNESS,  /* MENU+VOL on the Pixel 2, F1/F2 where they are keys */
	DEV_ROLE_HOME,        /* HOME where it is a key, else MENU+START held, where zyhome runs */
	DEV_ROLE_BATTERY      /* L2+R2, the battery's level on lights of its own */
} dev_role;
/* The buttons `c` does `role` with, as ids' names with "+" for together and
 * "/" for either ("MENU+VOL", "F1/F2", src/ds/button.h); NULL where the
 * handheld has no such chord. Inline, so a check that links the Controls
 * pages needs no profile. */
static inline const char *dev_role_keys(const dev_chords *c, dev_role role)
{
	if (!c) return (const char *)0;
	switch (role) {
	/* The Pixel 2's by the names its glyphs carry, MENU and VOL, as the
	 * tutorial teaches it (DESIGN.md 12: chords with a plus) */
	case DEV_ROLE_BRIGHTNESS: return c->bright == DEV_BRIGHT_MENU_VOL ? "MENU+VOL" : "F1/F2";
	case DEV_ROLE_HOME:       return c->home_key ? "HOME" : c->home_chord ? "MENU+START" : (const char *)0;
	case DEV_ROLE_BATTERY:    return c->battery_chord ? "L2+R2" : (const char *)0;
	}
	return (const char *)0;
}
/* Where `b` is on `p`'s handheld, as its model has it (td_model.h: the face
 * in *face, (x, z) on it in *x and *z): the d-pad for its four directions,
 * F1 and F2 for brightness down and up. False, and nothing set, where `p`
 * has no model or its model has no such key. For the design system, which
 * points at a key where it is. */
bool dev_button_place(const device_profile *p, in_button b, td_face *face, float *x, float *z);
/* `base` with the Pixel 2's brightness chord, MENU on release and Home: the
 * shots' --fn-volume, which shows those screens on the host as the Pixel 2
 * has them until the shots wear --device pixel2 (step 5 of the device spec) */
dev_chords dev_chords_fn_volume(dev_chords base);
/* The handheld the tutorial draws beside its lessons for `p` with chords
 * `c`, NULL for none: `p`'s own model always; a borrowed one (model_borrowed,
 * the host's desktop's) only where brightness is MENU+VOL, the chords of the
 * device it is (--fn-volume), not beside the F1 and F2 it would not show. */
const td_model *dev_tutorial_model(const device_profile *p, const dev_chords *c);

/* The questions the launcher asks the platform whose answers are facts about
 * the handheld, from the profile in force (src/profile.c). Live questions
 * (plat_has_wifi: an adapter plugged in) stay in src/platform.h and the
 * device files; what the hand holds is in_state's `held` (src/inengine.h). */
/* Bluetooth at all, not whether it is on: a device without it hides
 * everything that needs it (src/sys_menu.h) */
bool plat_has_bluetooth(void);
/* A on its Quick Settings tile switches it (the profile's tile_switches) */
bool plat_tile_switches_bt(void);
bool plat_tile_switches_wifi(void);
/* Whether Diatom draws its old screens here, the shaders a GPU draws (the
 * CRT, scanlines, the LCD grid; src/app.h SHADERS' gpu): on the Pixel 2 and
 * the Brick, whose pass is a GPU's; not on a released Smart Pro, whose is
 * the CPU's */
bool plat_gpu_shaders(void);
/* Whether a game whose core draws with the GPU can run here (the profile's
 * gpu_frames): the systems that need it (config/systems.cfg's needs lines)
 * have no shelf where it cannot, and their games say why they do not start */
bool plat_gpu_frames(void);
/* Whether the built-in speaker is one speaker, as on the GKD Pixel 2, where
 * the Brick has two: Audio Channels' Auto is mono there and stereo on
 * everything else (src/audioout.h). */
bool plat_speaker_mono(void);
const char *plat_video_big(void);
/* Whether a board that wears `p` plays what its `video` says: there is
 * something, and the board's memory is as the measured one's. The clock is
 * read here and never set. `why` has the log's words where the memory is the
 * reason for a no, and "" for every other answer. */
bool dev_plays_video(const device_profile *p, char *why, size_t n);
/* The same of the profile this one wears, with a line in the log when the
 * reason is a new one. What an app is told of it (src/appenv.h) and what the
 * store offers it (plat_app_needs) are both this answer. On the launcher's
 * thread. */
bool plat_plays_video(void);
/* What an app may need and this handheld has (src/appneeds.h), by the
 * profile it wears */
appneeds plat_app_needs(void);
/* The profile's boost_vol_cells, 0 for every handheld's own */
int plat_boost_vol_cells(void);
/* Whether the handheld has an FN switch (the profile's fn_switch), and its
 * job on a new card (fn_switch_job, an fns_job). Where it has none the
 * switch is never read. */
bool plat_has_fn_switch(void);
int plat_fn_switch_job(void);
/* Whether the handheld has a rumble motor ZyperOS runs: the profile's
 * rumble (the Pixel 2's, on PWM0 through the joypad's force feedback, and
 * the Brick's and the Smart Pro's, GPIO 227 on the bldo3 rail run as a duty
 * cycle, diatom/port/brick_motor.h), or one its device layer found on the
 * built-in joypad (plat_motor_found): an R36S has none of its own, but one
 * whose owner added a motor on GPIO0_B7 has the joypad's force feedback once
 * the card's zy_board=motor overlay gives PWM0 that line
 * (plastron's board/r36s/overlays/board-motor.dts). */
bool plat_has_rumble(void);
/* What the device layer found at its input scan: whether the built-in
 * joypad itself can rumble (force feedback, FF_RUMBLE). Diatom finds the
 * same device the same way for a game (diatom/port/pixel2.c), so the
 * launcher's Rumble rows and a game's rumble go together. */
void plat_motor_found(bool on);
/* Whether brightness is FUNCTION with the volume keys, the device having no
 * brightness keys of its own. What MENU > Controls calls them (controls.h). */
bool plat_brightness_on_volume(void);
/* Whether the device shows the battery on lights of its own, L2 with R2
 * flashing the level there outside a game (the Pixel 2's four side lights,
 * and the TrimUI Brick's and Smart Pro's LEDs as four lights, which
 * plastron's gauge drives). What MENU > Controls says. */
bool plat_battery_lights(void);
/* The parts of MENU > Side Lights this device's lights show (the profile's
 * side_lights): its page's rows, and no row in MENU where it is 0. */
unsigned plat_side_light_parts(void);
/* Whether those lights are RGB, with a colour, an effect and a brightness
 * at rest (the profile's rgb_lights), and their zones (light_zones: NULL,
 * or NULL-ended) */
bool plat_rgb_lights(void);
const dev_light_zone *plat_light_zones(void);
/* Whether they are one LED of two colours (the profile's one_light) */
bool plat_one_light(void);
/* Whether NES Player 2 (src/p2.h) is offered here: a device whose own
 * hotspot (hostapd on a USB Wi-Fi adapter or the board's radio) and cable
 * link (the USB network gadget) it was built for, the Pixel 2, the Brick
 * and the Smart Pro. Nothing in a game's menu says it elsewhere. */
bool plat_player2(void);
/* Whether the Game Boy's Link Cable over Wi-Fi (src/link.h) is offered here
 * (the profile's link_wifi): its own fact, so Player 2 can come to a device
 * before the link does. The Pixel 2's, the Brick's and the Smart Pro's. */
bool plat_link_wifi(void);
/* Whether the Link Cable can also go over one USB-C cable between two of
 * these (the profile's link_cable): a port that can be the host for the
 * other one (the Pixel 2's, the R36S's, the Brick's and the Brick Pro's).
 * The G350's port is never read for one, nor the Smart Pro's, whose
 * Type-C logic is off. */
bool plat_link_cable(void);
/* The handheld's card slots (the profile's card_slots): 2 where a second
 * card holds games (src/card2.h), else 1 */
int plat_card_slots(void);
/* The second slot's printed name (the profile's slot2_name, "TF2"), or ""
 * with one slot */
const char *plat_slot2_name(void);
/* Whether MENU > Display offers Screen Colors (the profile's screen_colors):
 * Night Light, Contrast and the looks, made by the display's own gamma table */
bool plat_screen_colors_here(void);

/* What the system on this card has, a second fact beside the profile's: a
 * card can hold a newer ZyperOS folder on an older system (Flash Drive came
 * with 1.0.4's), so a feature shows when the handheld can do it AND the
 * system has its part. "usbdrive" (Flash Drive's program), "hostapd" (the
 * hotspot's); any other part false. Read from the image's "has" line in
 * /etc/zyperos/system, which plastron writes at the image's build; on an
 * image from before that line, from the program's own file. */
bool plat_system_has(const char *part);
/* The system's file is read once and its answer kept: it does not change
 * while a launcher runs. Whoever changes it under a running process (the
 * checks) says so here, and the next ask reads it again. */
void plat_system_forget(void);
/* How many times the system's file was opened, for the check that counts them */
unsigned plat_system_reads(void);

#endif
