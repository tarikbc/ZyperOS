/* Diatom internals.
 *
 * One module organized by file, not by layer. An earlier proposal split "core
 * host" (ABI conformance) from "session" (lifecycle, policy) as separate
 * layers; that seam had one implementation and almost nothing a core asks via
 * RETRO_ENVIRONMENT_* can be answered from ABI knowledge alone.
 *
 * The boundary that does matter here is temporal, not architectural:
 * per-game versus per-frame. Everything policy-ish resolves once at load into
 * diatom_policy, which the frame loop reads as plain fields. Cores are
 * permitted to call GET_VARIABLE every frame; a naive implementation would do
 * string comparisons at 60Hz.
 */
#ifndef DIATOM_H
#define DIATOM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "diatom_port.h"
#include "libretro.h"
#include "corefail.h"
#include "diatom_vk.h"

/* How many cores one Diatom process keeps open (the resident registry in
 * core.c, whose comment says why 64), and so how many need a table of their
 * own wherever Diatom keeps something per core (options.c). One number, here,
 * because two once drifted apart: the registry went from 8 to 32 and the
 * option tables stayed at 8, so from the ninth core a run opened, a core got
 * no options at all - pcsx_rearmed then has no memory card. */
#define DIATOM_MAX_RESIDENT 64

/* ---- resolved once at game load; the frame loop only reads ---------------- */
typedef struct {
	const char   *system_dir;
	const char   *save_dir;
	unsigned      controller_type;   /* retro_set_controller_port_device */
	unsigned      language;         /* RETRO_LANGUAGE_*: GET_LANGUAGE / intl options */
	diatom_pixfmt pixfmt;
	bool          pixfmt_set;
	bool          supports_no_game; /* core declared SET_SUPPORT_NO_GAME */
} diatom_policy;

/* ---- a loaded core ------------------------------------------------------- */
typedef struct {
	void       *handle;          /* dlopen'd RTLD_NOW|RTLD_LOCAL */
	const char *path;
	bool        initialized;     /* retro_init has run */
	bool        game_loaded;
	/* What THIS core declared for its frames, kept because it will not say
	 * again. See diatom_env_pixfmt_settle. */
	diatom_pixfmt pixfmt;
	bool          pixfmt_known;
	/* The core's disc tray, for a game on more than one disc. Kept per core
	 * for the pixel format's reason: pcsx_rearmed hands it over once, from
	 * retro_init, and a resident core never runs retro_init again - so a
	 * single global would belong to whichever core initialized last, and the
	 * second PlayStation game after a NES game would have no tray at all.
	 *
	 * Always the EXT layout. A core that hands over the older interface fills
	 * its first seven members, which are the same functions in the same
	 * order, and leaves the last three NULL. */
	struct retro_disk_control_ext_callback disc;
	bool          disc_set;
	bool          disc_named;   /* told a first disc other than the first (lastdisc.h) */
	/* How many controller ports it said it has (SET_CONTROLLER_INFO), 0
	 * while it has not said: kept per core for the disc tray's reason */
	int           ports;
	/* Where this core's game was staged out of its zip, for a core that
	 * wants a file (need_fullpath), so the game's stop can remove it; empty
	 * when there is none. See unstage in core.c. */
	char          staged[600];
	/* Whether this core's file is one ZyperOS shipped, or one somebody added
	 * or put another build in the place of (core.c, core_is_shipped). Said
	 * once, when the core is opened. A core that is not shipped is closed
	 * after each game. */
	bool          shipped;
#define CORE_SUM 65
	char          sum[CORE_SUM];   /* its sha256 as the card's index has it, "" for none */
	/* It has asked for the save folder since it was opened. What it was told
	 * it may keep for as long as it is open: Beetle NeoPop, Snes9x and
	 * Gearcoleco ask in retro_init alone (run_session, for a clip) */
	bool          save_heard;
	/* Whether this core was handed cheat codes it still holds (cheats.c),
	 * so the next game on it is reset first */
	bool          cheats_held;

	void   (*set_environment)(retro_environment_t);
	void   (*set_video_refresh)(retro_video_refresh_t);
	void   (*set_audio_sample)(retro_audio_sample_t);
	void   (*set_audio_sample_batch)(retro_audio_sample_batch_t);
	void   (*set_input_poll)(retro_input_poll_t);
	void   (*set_input_state)(retro_input_state_t);
	void   (*set_controller_port_device)(unsigned, unsigned);
	void   (*init)(void);
	void   (*deinit)(void);
	void   (*get_system_info)(struct retro_system_info *);
	void   (*get_system_av_info)(struct retro_system_av_info *);
	bool   (*load_game)(const struct retro_game_info *);
	void   (*unload_game)(void);
	void   (*run)(void);
	void   (*reset)(void);
	size_t (*serialize_size)(void);
	bool   (*serialize)(void *, size_t);
	bool   (*unserialize)(const void *, size_t);
	void  *(*get_memory_data)(unsigned);
	size_t (*get_memory_size)(unsigned);
	/* Optional, unlike the rest: a core without them has no cheats, and
	 * still runs (cheats.c) */
	void   (*cheat_reset)(void);
	void   (*cheat_set)(unsigned, bool, const char *);
	/* Gambatte's own for the Link Cable (mk/patches/gambatte-link.patch):
	 * this game paused (true) or going on (false), said to the other
	 * handheld's core; and the connection with that one's game, or -1 for
	 * none, which the core takes before its next frame and closes. NULL for
	 * every other core. */
	void   (*link_pause)(bool);
	void   (*link_use)(int fd);
	/* Ordinary mGBA and DSperate only. Read on the retro_run thread. */
	bool (*multiplayer_started)(void);
	/* The linked mGBA core emulates both consoles on this device.
	 * Port 1 has its own video and stereo output. */
	const void *(*zn_screen)(unsigned, unsigned *, unsigned *, size_t *);
	void (*zn_audio)(void (*)(const int16_t *, size_t));
	/* The two DS consoles exchange radio packets. Each core advances
	 * independently. Only the DS adapter can take the broker socket. */
	bool (*zn_radio)(int, unsigned);
	bool (*zn_radio_alive)(void);
	/* How long the DS stands still for the other one already, and a sleep
	 * between two frames that ends, true, once the other one does for it */
	uint64_t (*zn_radio_held)(void);
	bool (*zn_radio_rest)(unsigned us);
	bool radio_failed;
	/* ParallelN64's own (mk/patches/parallel-n64-same-memory.patch): two
	 * consoles play one game, each drawn by its own GPU, and no pixel of it
	 * goes into the console's memory. Before the game is loaded. */
	void (*zn_same_memory)(bool on);
	/* The last start was refused because the game's zip is damaged, for the
	 * launcher's ERROR line (main.c) */
	bool     zip_damaged;
	/* FreeJ2ME-Plus's own (mk/patches/freej2me-plus-states.patch), whose game
	 * is another process: it lets go of what a saved process cannot hold,
	 * goes on, and is given a loaded one (procstate.h). NULL for every other
	 * core. */
	bool   (*proc_let_go)(int timeout_ms, int *pid, char *records, size_t n);
	void   (*proc_go_on)(void);
	void   (*proc_take_up)(int pid, int to_app, int from_app);
} diatom_core;

/* zip.c - launcher libraries arrive zipped, one ROM per archive */
bool diatom_zip_is(const char *path);
/* How far the next diatom_zip_load has got, 0 to 1, said to `fn` as it reads
 * and inflates (a game's loading picture fills its bar by it, loading.h):
 * the bytes read are its first half and those inflated its second. NULL for
 * none. */
void diatom_zip_on_progress(void (*fn)(double frac));
bool diatom_zip_load(const char *path, void **out, size_t *out_len,
                     char *name, size_t name_n);
/* After a diatom_zip_load that refused its file: whether the file is damaged,
 * cut short or changed since it was made (its CRC-32), rather than one of a
 * method this cannot read, or gone */
bool diatom_zip_damaged(void);
/* A Beehive pack (.hive) its core refused: whether the file is damaged, cut
 * short or with lost blocks in its directory. False for any other file. */
bool diatom_pack_damaged(const char *path);

/* core.c */
bool diatom_core_open(diatom_core *c, const char *path);
bool diatom_core_start(diatom_core *c, const char *rom_path);
bool diatom_core_start_radio(diatom_core *c, const char *rom_path, const char *socket_path, unsigned seat);
bool diatom_core_start_verified(diatom_core *c, const struct retro_game_info *game);
/* The kinds of file the game's shelf lists ("sms,zip"; RUN kinds=, --kinds),
 * for the next diatom_core_start, NULL or "" for none said: what a zip's
 * entry is when its own name does not say (core.c, kind_by_shelf) */
void diatom_core_shelf_kinds(const char *kinds);
/* Whether the running game's kind came from its shelf that way */
bool diatom_core_kind_from_shelf(void);
void diatom_core_stop(diatom_core *c);
/* Whether its game's own save is one Diatom cannot see, written by the core
 * from what it holds (core.c) */
bool diatom_core_hides_save(const diatom_core *c);
/* Whether a clip of its game plays as it was played (clipcores.h) */
bool diatom_core_replays(const diatom_core *c);
/* The core of `path`, its game over, put down and closed if it has asked for
 * the save folder since it was opened: the next game opens it anew. Before the
 * folder changes, as it may write to the one it heard of until it is closed */
void diatom_core_close_heard(const char *path);
/* The same for a core that may have heard nothing: what it keeps from one
 * game to the next goes with its library */
void diatom_core_close(const char *path);
/* The save folder changed under a core that kept the pointer it was given (env.c) */
void diatom_env_save_dir_now(void);
/* How many cores the registry holds open now */
int diatom_cores_open(void);

/* Open once and keep. Returns the same core for the same path, so a repeat
 * launch skips dlopen and retro_init. Never unloaded. Locked, so the premap's
 * thread and a RUN can both call it. */
diatom_core *diatom_core_resident(const char *path);
/* Why the last core that would not open, `path`, would not (corefail.h):
 * false when it was another core that failed last, or none */
bool diatom_core_failure(const char *path, corefail *out);
/* Map the cores the launcher names (PREMAP cores=, "fceumm,mgba"), each
 * <dir>/<name>_libretro.so, in the order given, returning how many it opened.
 * *had gets how many were in the registry already (open, or closed after their
 * last game, which stay closed), *absent how many have no file there. Between
 * two cores it asks stop(ctx), and stops when a newer list has come. It costs
 * less than reading the cores to warm the cache did, and leaves the dynamic
 * linker's work done as well. */
int          diatom_core_premap(const char *dir, const char *names, int *had, int *absent,
                                bool (*stop)(void *ctx), void *ctx);

/* env.c */
void diatom_env_bind(diatom_core *c, diatom_policy *p, diatom_port_caps *caps);
/* What GET_GAME_INFO_EXT answers: a game Diatom unzipped for a core that takes
 * the bytes, set just before retro_load_game and NULL again just after. While
 * NULL the call is refused, as it always was for every other game. */
void diatom_env_set_game_info_ext(const struct retro_game_info_ext *ext);

/* Bracket a game load so a core that declares its pixel format once, at
 * retro_init, still gets its frames read correctly on every later load.
 * _begin forgets any declaration from the previous game; _settle either
 * records what this core just declared or puts back what it declared the first
 * time. */
void diatom_env_pixfmt_begin(void);
void diatom_env_pixfmt_settle(diatom_core *c);
/* The game's own rotation (SET_ROTATION), cleared before every load. See
 * env.c; main.c turns the frames and the geometry by it. */
void diatom_env_rotation_begin(void);
unsigned diatom_env_rotation(void);
void diatom_env_rotate_dims(int *w, int *h);
bool diatom_env_geometry_changed(void);
bool diatom_env_new_geometry(int *w, int *h, double *aspect);   /* consumes the flag */

/* Buttons the host is using for itself this frame and the core must not see.
 * Diatom owns MENU outright (it never appears in the retropad map); this is
 * for keys that are normally the core's but are currently part of a host
 * chord. */
/* The core asked to end its game (RETRO_ENVIRONMENT_SHUTDOWN) since the
 * last reset, which main.c makes at each start */
bool diatom_env_core_quit(void);
/* The motor at `pct` percent of every level the core asks for, from the next
 * one: the player's Rumble level times the system's share (the launcher's
 * product, RUN rumble=). 0 is Off, the motor never run; 100 (or anything
 * outside 0 to 99, absent included) is as asked. Per game: RUN sets it. */
void diatom_env_rumble_scale(int pct);
/* The same at once, from SETRUMBLE: the in-game menu's Rumble row */
void diatom_env_rumble_level(int pct);
/* Whether the core bound now asked for the motor and was given it: the
 * in-game menu's Rumble row is for its games alone (PAUSED rumble=1) */
bool diatom_rumble_asked(void);
void diatom_env_core_quit_reset(void);
void diatom_env_suppress(uint32_t mask);
/* The core reads every pad and stick as at rest: the press that answers Auto
 * Off's line (main.c's idle_note_input) */
void diatom_env_deaf(bool on);
/* Called at every poll the core makes, with the pad just read and what went
 * down in it (diatom_port_input_pressed: a tap let go again before the poll
 * too), before the core reads a button of it: returns what to hide from the
 * core, and sets what the core sees held although it is not (a SELECT given
 * back as it is let go). SELECT's chords (chord.h, main.c). NULL for none;
 * set per game. */
typedef uint32_t (*diatom_poll_hook)(uint32_t pad, uint32_t pressed, uint32_t *give);
void diatom_env_poll_hook(diatom_poll_hook fn);

/* The Link Cable's hold (mk/patches/gambatte-link.patch): the core asks for
 * it inside retro_run with the frontend's own environment call
 * DIATOM_ENV_LINK_HOLD, when the other handheld's game paused while this
 * one's waits on the link. `fn` holds the game until the link's socket `fd`
 * has something to read, then 1, or 0 when the game ends meanwhile, or -1
 * when it cannot hold one (the core then waits in its read). And with
 * DIATOM_ENV_LINK_LOST (`lost`, `fd` -1), when the other one's game went:
 * held until the launcher says what next (it sets the link's options for
 * Link Again or Keep Playing first), then 1, or 0 when the game ends, or -1
 * (the core then gives the game 0xFF, as before). And with
 * DIATOM_ENV_LINK_WAIT, when the other one's game has not answered this
 * one's transfer: nothing is held inside retro_run. 1 means the core may end
 * its frame there, with no picture, and the next retro_run goes on with it,
 * the answer there or not; -1 that it waits in its read. NULL for none. */
#define DIATOM_ENV_LINK_HOLD (RETRO_ENVIRONMENT_PRIVATE | 0x5A4C)
#define DIATOM_ENV_LINK_LOST (RETRO_ENVIRONMENT_PRIVATE | 0x5A4D)
#define DIATOM_ENV_LINK_WAIT (RETRO_ENVIRONMENT_PRIVATE | 0x5A4E)
/* A core that draws with Vulkan (src/vkhw.c; src/vkhw_none.c on a port
 * with none). offered: the port shows Vulkan cores. ready: this run's
 * check of the whole chain passed (run at the first ask, kept). The rest
 * are hw.c's and env.c's: the core's negotiation interface and its shared
 * images taken (any thread), the context made for a game (start), the
 * images it handed over taken at each frame (frame), its queue drained
 * (idle), everything let go (end), whether the core has yet to present its
 * first frame (booting: the warmup, warmup.h), and the interface
 * GET_HW_RENDER_INTERFACE answers with. */
bool diatom_vk_offered(const diatom_port_caps *caps);
bool diatom_vk_ready(const diatom_port_caps *caps);
bool diatom_vk_negotiation(const void *iface);
bool diatom_vk_images(const struct diatom_vk_images *in);
bool diatom_vk_start(const diatom_gpu_spec *spec);
void diatom_vk_frame(void);
void diatom_vk_idle(void);
void diatom_vk_end(void);
bool diatom_vk_booting(void);
/* Vulkan is being checked or started, or is up with no frame of the core's
 * yet: a crash now is a failed Vulkan start (crashline.h). Reads two words,
 * for the crash handler. */
bool diatom_vk_unproven(void);
/* Whether this game may draw with Vulkan (RUN novulkan=, --no-vulkan) */
void diatom_vk_allow(bool on);
/* The port shows the images the core draws into. False: they were refused,
 * or the core made none, and Vulkan is not tried again this run. */
bool diatom_vk_shown(void);
const void *diatom_vk_interface(void);
/* And the Vulkan core's three calls, after them (src/diatom_vk.h) */
_Static_assert(DIATOM_ENV_VK_OFFERED == (RETRO_ENVIRONMENT_PRIVATE | 0x5A56) &&
               DIATOM_ENV_VK_IMAGES == (RETRO_ENVIRONMENT_PRIVATE | 0x5A58),
               "the Vulkan calls are in libretro's private range");
struct diatom_link_hold {
	int fd;       /* in */
	int result;   /* out */
};
typedef enum { DIATOM_LINK_HELD, DIATOM_LINK_GONE, DIATOM_LINK_WAITS } diatom_link_why;
typedef int (*diatom_link_hold_fn)(int fd, diatom_link_why why);
void diatom_env_link_hold(diatom_link_hold_fn fn);
/* What went down at the core's polls since the last call, a tap let go
 * again too, gathered over all of a turn's frames (a fast turn runs several):
 * the frame loop's own keys, read once a turn. Each call starts it again. */
uint32_t diatom_env_pressed(void);
/* What the pad did until now is nobody's: at a game's start, and as a pause
 * ends */
void     diatom_env_pad_forget(void);

/* The libretro pointer the core reads this frame: the stylus's, from
 * screens.h, in the whole frame's -0x7fff..0x7fff. See env.c. */
void diatom_env_pointer(bool down, int16_t x, int16_t y);

/* Every guest's pad as ports 1 to 3 answered it this frame (guest.h),
 * ORed: the system's bits, 0 while no guest is on or ZyperNet's beat has
 * stopped. For the idle timer, since a guest pressing is somebody being
 * there too. */
uint32_t diatom_env_guest_pad(void);

/* Silence a core's DEBUG/INFO chatter once a game is running, and log each of
 * its warnings only the first time. See core_log in env.c for the measurements
 * that made this necessary. */
void diatom_env_core_log_quiet(bool quiet);
/* At a game's exit: how many times each warning repeated without being logged. */
void diatom_env_core_log_summary(void);

/* Before each retro_run: whether the frame about to run will be shown, so a
 * core's frameskip can skip drawing one that won't. Whether the running core
 * listens at all is diatom_env_frame_skippable. See env.c. */
void diatom_env_frame_shown(bool shown);
bool diatom_env_frame_skippable(void);

/* hw.c - a core that draws with the GPU (libretro's hardware rendering).
 * _request answers SET_HW_RENDER; _load_begin forgets the last game's ask;
 * _start brings the context up after a successful load and tells the core;
 * _unload, after retro_unload_game, tells the core the context is going; _end,
 * after retro_deinit, takes it down. While _active, the core's frames are the
 * port's GPU frames, not pixels. _resize: the core's largest frame is another
 * from now on (SET_SYSTEM_AV_INFO); false when the port cannot make it. */
bool diatom_hw_request(struct retro_hw_render_callback *cb, const diatom_port_caps *caps);
void diatom_hw_load_begin(void);

bool diatom_hw_start(diatom_core *c);
/* The last start failed on Vulkan. The core is told no the next time it asks,
 * so the same game loads again on OpenGL ES (core.c). */
bool diatom_hw_vulkan_failed(void);
bool diatom_hw_resize(const struct retro_game_geometry *g);
void diatom_hw_unload(void);
void diatom_hw_end(void);
bool diatom_hw_active(void);
/* main.c, for env.c: whether frames are being run faster than they are
 * shown; and whether a core's own sound thread may be held for the speaker
 * (false while the core ends its threads, RetroArch's clear-waits). */
bool diatom_fast_forwarding(void);
void diatom_audio_hold_waits(bool hold);

/* options.c - what a core can be configured with, and what it currently is.
 *
 * Diatom holds the definitions and the values; the LAUNCHER decides what the
 * values should be. Diatom has no opinion about whether a Genesis should be PAL
 * and no way to ask, having no UI. */
void        diatom_options_bind(const void *owner);
void        diatom_options_forget(const void *owner);
void        diatom_options_define_v2(const struct retro_core_options_v2 *v2);
/* us for keys/defaults/values; local's non-NULL desc (and only that) overlays,
 * so Core Settings can show the UI language when the core shipped it. */
void        diatom_options_define_v2_intl(const struct retro_core_options_v2 *us,
                                          const struct retro_core_options_v2 *local);
/* Core options API v1 (SET_CORE_OPTIONS / _INTL): same fields as v2 minus
 * categories. fake08 and other cores that only check version >= 1 still use
 * this even when GET_CORE_OPTIONS_VERSION returns 2. */
void        diatom_options_define(const struct retro_core_option_definition *defs);
void        diatom_options_define_intl(const struct retro_core_options_intl *in);
void        diatom_options_define_vars(const struct retro_variable *vars);
const char *diatom_options_get(const char *key);
bool        diatom_options_set(const char *key, const char *value);
bool        diatom_options_take_update(void);   /* consumes the flag */
void        diatom_options_list(void);
void        diatom_options_emit(void);   /* over the protocol, for a menu */
/* What the core shows and hides (SET_CORE_OPTIONS_DISPLAY), its callback that
 * brings that up to date (..._UPDATE_DISPLAY_CALLBACK), and calling it: with
 * a game loaded and between its frames only - see options.c. */
void        diatom_options_display(const struct retro_core_option_display *d);
void        diatom_options_on_display(retro_core_options_update_display_callback_t fn);
void        diatom_options_ask_display(void);
/* Drop values the launcher set for a game that is now over - see options.c. */
void        diatom_options_clear_pending(void);

/* proto.c - the launcher protocol. One Unix socket, line-based, tab-separated
 * key=value. Diatom is a component the launcher drives; this is the only place
 * it talks back.
 *
 * The governing rule is about the DISPLAY: ERROR means the game never started,
 * EXIT means it ran and stopped. A launcher that hears RUNNING stops drawing,
 * and SHOWN, once after each RUNNING, says that a frame of the game's has
 * reached the panel, so what the launcher drew last has left it. */
typedef enum {
	DIATOM_MSG_NONE = 0,
	DIATOM_MSG_RUN,
	DIATOM_MSG_STOP,
	DIATOM_MSG_QUIT,
	/* Open the menu, as a MENU press would. After RUN paused=1 it is the
	 * end of what the launcher sends with the game, and the game pauses on
	 * its first frame then (main.c, start_paused) */
	DIATOM_MSG_PAUSE,
	DIATOM_MSG_SETIDLE,    /* report idleness after `ms` without input; 0 off.
	                        * `warn`: ALONE ms= so long before, and ALONE ms=0
	                        * as somebody is back */
	DIATOM_MSG_RESUME,     /* leave the menu, Diatom takes the display back */
	/* The menu is closing toward RESUME: the display is Diatom's from here,
	 * and what comes before RESUME (a LOAD, a RESET) is part of the resume's
	 * load, which shows its loading picture after loadhold= (loading.h) */
	DIATOM_MSG_RESUMING,
	DIATOM_MSG_RESET,      /* retro_reset: the menu's Reset row, and nothing else */
	DIATOM_MSG_SAVE,       /* write a state to `path` */
	DIATOM_MSG_LOAD,       /* read a state from `path` */
	DIATOM_MSG_OPTIONS,    /* enumerate this core's options */
	DIATOM_MSG_SETOPT,     /* set `key` to `value` */
	/* The state plane. Each is query / write, and the query verb doubles as
	 * the unsolicited change event so a launcher parses one shape per state
	 * rather than two. */
	DIATOM_MSG_INPUTS,     /* enumerate this game's button labels */
	DIATOM_MSG_MAP,        /* report the active remap table */
	DIATOM_MSG_SETMAP,     /* replace it whole: `map` = "a:b,x:none" */
	DIATOM_MSG_LEVELS,     /* report volume and brightness */
	DIATOM_MSG_SETLEVEL,   /* set `lkind` to `index` of `count` positions */
	DIATOM_MSG_DISPLAY,    /* report the display mode and filter */
	DIATOM_MSG_SETDISPLAY, /* set them: `dmode`, `dfilter`, `dstrength` */
	DIATOM_MSG_OVERLAY,    /* composite `path` over the game for `count` ms */
	DIATOM_MSG_SETBORDER,  /* the picture around the game: `path`, `blur`, or black (src/border.h) */
	DIATOM_MSG_CHEEVOS,    /* report the achievement set and what has fired */
	DIATOM_MSG_SETCHEEVOS, /* load a set from `path`; empty unloads */
	DIATOM_MSG_AUDIO,      /* report where sound is going */
	DIATOM_MSG_SETAUDIO,   /* send it to `device`; empty means the default */
	DIATOM_MSG_MUTE,       /* report whether the output is being held off */
	DIATOM_MSG_SETMUTE,    /* hold it off, or release it: `on` = 1 | 0 */
	DIATOM_MSG_SPEAKERQUIET,    /* report whether the speaker is to be silent for a TV */
	DIATOM_MSG_SETSPEAKERQUIET, /* silent while a TV plays the sound, or not: `on` = 1 | 0 */
	DIATOM_MSG_QUIET,      /* report whether the game's own sound is held silent */
	DIATOM_MSG_SETQUIET,   /* hold it silent, or let it play: `on` = 1 | 0 */
	DIATOM_MSG_SPEED,      /* report the speed step: 1, 1.5, 2, 3 or max */
	DIATOM_MSG_CHANNELS,   /* report which ears hear what */
	DIATOM_MSG_SETCHANNELS,/* set it: `dmode` = stereo | mono | left | right */
	DIATOM_MSG_PREMAP,     /* the launcher has drawn: map `cores` now */
	DIATOM_MSG_LOWBATTERY,   /* report whether the low-battery disc is shown */
	DIATOM_MSG_SETLOWBATTERY,/* show it over the game, or not: `on`, `blink` */
	DIATOM_MSG_DISC,       /* report the disc in the tray, and how many */
	DIATOM_MSG_SETDISC,    /* change to disc `index`, counted from 0 */
	/* Two screens in one frame (a DS game, RUN screens=2): where each goes,
	 * and the stylus that touches the bottom one. See screens.h. */
	DIATOM_MSG_SCREENS,    /* report the layout and whether it applies */
	DIATOM_MSG_SETSCREENS, /* set it: `layout`, `swap` = 1 | 0 */
	DIATOM_MSG_STYLUS,     /* report whether stylus mode is on */
	DIATOM_MSG_SETSTYLUS,  /* turn it on or off: `on` = 1 | 0 */
	DIATOM_MSG_SETMENU,    /* RUN's menu= for the game running: `menu`, with
	                        * no answer */
	DIATOM_MSG_SETHOTKEYS, /* SELECT's hotkeys: `hotkeys` (sent as `keys=`),
	 * chord.h's chord_keys_parse form, and `ffspeed`; answered HOTKEYS ok=1|0 */
	DIATOM_MSG_SETSTICK,   /* the d-pad as the stick: `dmode` (sent as `mode=`)
	 * = dpad | plain | toggle | toggle-stick | off; answered STICK on=1|0 */
	DIATOM_MSG_SETLSTICK,  /* the left stick as the d-pad too, from now:
	 * `lstick` = dpad, or anything else for off (RUN's key); no answer */
	/* Guest players (guest.h): the frames out and
	 * the guests' buttons in, through a file ZyperNet maps too. Only while a
	 * game is loaded. */
	DIATOM_MSG_GUEST,    /* report whether it is on, and what it gives */
	DIATOM_MSG_SETGUEST, /* turn it on or off: `on` = 1 | 0 for the
	                        * session `id`; for an on, `buttons` and `players` */
	/* The Link Cable: `on` = 1 with the connection to the other handheld's
	 * game on the line (diatom_proto_take_fd), 0 for none. Only while a game
	 * is loaded. */
	DIATOM_MSG_SETLINK,
	/* Same Buttons (ZyperOS's in-game Multiplayer row): the handheld's own
	 * buttons are player 2's too, port 1 answering as port 0, for a game
	 * played in turns on one handheld. Only while a game is loaded, and
	 * never while a guest has port 1 (env.c's diatom_input_set_same). */
	DIATOM_MSG_SAME,       /* report whether it is on */
	DIATOM_MSG_SETSAME,    /* turn it on or off: `on` = 1 | 0 */
	/* A USB pad as player 2 (env.c's diatom_input_set_usb2), answered USB2
	 * on=1|0, as SAME is; the last said of the two has port 1 */
	DIATOM_MSG_USB2,
	DIATOM_MSG_SETUSB2,
	/* POWER held, with the launcher's Power Button on Hold: the settings
	 * pill fills over the game while it is. `on` = 1 with `ms` (the hold's
	 * length, in `count`) and `at` (how far it has got, in `index`); `on` =
	 * 0 when it ends, `done` = 1 when it ended done. No answer. */
	DIATOM_MSG_SETPOWERHOLD,
	/* On-Screen Stats (ZyperOS's src/hud.h): the line over the game, `on`
	 * and its style's words in `hud`, for every game until said again. No
	 * answer. */
	DIATOM_MSG_SETHUD,
	/* Rumble (env.c): the motor at `rumble` percent of what the core asks,
	 * 0 Off, from now. No answer. */
	DIATOM_MSG_SETRUMBLE,
	/* The equalizer (eqdsp.h): `bands`, five whole dB from -6 to +6, "5,2,
	 * 0,0,1", all 0 flat; the gains move to them over 20 ms. No answer. */
	DIATOM_MSG_SETEQ,
	/* The cheat codes that are on, from now: `path`, a file of one a line
	 * (cheats.h), empty for none. Answered CHEATS count=N, or ERROR
	 * code=bad_cheats with the codes as they were. */
	DIATOM_MSG_SETCHEATS,
	/* Fast Forward held by the launcher (ZyperOS's FN switch on Fast
	 * Forward, src/fnswitch.h): `on` = 1 to Fast Forward's speed, 0 back
	 * to 1x, at the game's next turn; the hotkeys still step it between.
	 * Answered SPEED, as a step is. */
	DIATOM_MSG_SETFFWD,
	/* The screen's colors file (PANELGAMMA_COLOR_FILE) changed: the port
	 * reads it again at the next frame, as it does when it takes the
	 * display (diatom_port_screen_again). No answer. */
	DIATOM_MSG_SETSCREEN,
	/* The volume's pop (diatom_audio_pop_file): `path`, the WAV each volume
	 * step pops with, the launcher's UI Sounds' move; empty for none (UI
	 * Sounds Off). No answer; ERROR code=bad_pop for a file it cannot read,
	 * and then none. */
	DIATOM_MSG_SETPOP,
	/* The recording pill's words (diatom_port_rec): `path`, a picture as
	 * OVERLAY's is, sent as HOTKEY key=rec is heard. No answer; one that
	 * cannot be read leaves the pill its dot and its time. Or `recwhole`,
	 * how the launcher's own recording stands now. Or `end`: the game's own
	 * ends, answered REC with its path; in a pause at once, REC end=none
	 * where there is none (after an ERROR where it failed). */
	DIATOM_MSG_SETREC,
	DIATOM_MSG_SETCLIP,
	/* The launcher wants the battery save on the card now (the lid's sleep,
	 * which is about to freeze this process), and Diatom answers FLUSHED
	 * once it is there, a write still in the writer's hands with it; a save
	 * with nothing new is left as it is. ERROR code=flush_failed when the
	 * card did not take it. */
	DIATOM_MSG_FLUSH,
	/* The launcher went away - or was displaced by a newer one, which means
	 * the same thing. The game keeps running. */
	DIATOM_MSG_HANGUP
} diatom_msg_kind;

typedef struct {
	diatom_msg_kind kind;
	char core[1024];
	/* PREMAP: the cores to map ahead, by name, with commas ("fceumm,mgba");
	 * the launcher keeps its list to this (ZyperOS's src/premap.h) */
	char cores[1024];
	char rom[1024];
	char firmware[128];    /* RUN: what this content needs in the system dir */
	char tz[64];           /* RUN: the zone a game's clock reads, "" to leave it */
	char tag[64];
	char slot[64];
	/* Session persistence: the launcher passes explicit paths, and these
	 * are how they arrive. All optional. */
	char resume[1024];     /* RUN: state to load at start, if it exists */
	char exit_state[1024]; /* RUN: state written on every way out */
	char preview[1024];    /* RUN: BMP of the frame, on pause and on exit */
	char card[1024];       /* RUN: picture of a frame for the game's card, once */
	/* RUN: the folder this game's battery save (.srm, .rtc) is in, where it
	 * is not the --save folder: its system's, Sync's (ZyperOS's
	 * src/syncd.h). The core's own save folder stays --save's. */
	char saves[1024];
	/* Achievements. `console` is a RetroAchievements console id and is not
	 * optional for them: an RA address is an offset into a per-console space,
	 * so 0x06f3 means nothing until the launcher says which console. */
	char cheevos[1024];    /* RUN: a set to watch from the first frame */
	/* RUN: the cheat codes that are on, a file of one a line (cheats.h);
	 * SETCHEATS takes its file as path= */
	char cheats[1024];
	/* RUN and RESUMING: the loading picture's file (loading.h), which the
	 * launcher writes when LOADING asks; empty, none. loadhold= is how long
	 * the load may take before it is asked for and loadin= how long it
	 * takes to come in, both in ms. */
	char loading[1024];
	int  load_hold, load_in;
	/* RUN: 2 when the frame holds two screens, top over bottom - a DS game.
	 * The launcher's to say, since it knows which shelf a game is on and
	 * Diatom has no core list. Anything else is one screen. */
	int  screens;
	/* RUN: "late" lets a core with a frameskip leave out the drawing of a
	 * frame that is running late, at 1x as well as fast; "steady" does the
	 * same with exactly every second frame drawn while frames run late (the
	 * DS shelf's When Slow sent it in a 1.0.6 test build; the launcher sends
	 * late alone now, and steady stays a RUN word). Empty: only fast forward
	 * skips, as before. The launcher sends late for a DS game (two screens)
	 * and for a system with a frameskip|tag|late line (the PSP's). A core
	 * paced by its sound (PPSSPP) is late by its turns' work against the
	 * sound they brought, not by the schedule (main.c, sound_debt_us). */
	char frameskip[16];
	/* RUN: 30 for a PSP game Frame Rate's Auto starts at an even 30, as it
	 * was the last time; anything else is up to 60 (autorate.h) */
	int  framerate;
	/* RUN: "medium" or "light" caps the clocks for a system that keeps its
	 * speed under them; empty or anything else is full. See diatom_port_power. */
	char power[16];
	/* RUN: "smooth" locks a game to the display's rate where the two are
	 * close (src/pace.h, DISPLAY LOCK); empty or anything else ("exact"),
	 * the core's own rate, as before */
	char pace[8];
	/* RUN: "games", the Super Game Boy for this game when its header says
	 * it is made for one (src/sgb.h); empty or anything else, none */
	char sgb[8];
	/* RUN: the kinds of file the game's shelf lists, with commas ("sms,zip"),
	 * for a zip whose entry's name does not say what it is (core.c) */
	char kinds[256];
	/* SETBORDER: "1", the game's own picture blurred around it (src/border.h) */
	char blur[4];
	/* SETBORDER: "WxH+X+Y", where the game goes in the picture's frame,
	 * in the surface's pixels (a handheld's window, src/border.h) */
	char brect[32];
	/* RUN and SETRUMBLE: how hard the motor runs, in percent of what the
	 * core asks: the player's Rumble level times the system's share (a
	 * system whose core shakes harder than the handheld wants: PrBoom's
	 * every shot). 0 is Off; 100 or absent (-1) is as asked. See
	 * diatom_env_rumble_scale. */
	int  rumble;
	/* RUN: the libretro controller type for port 0 (pcsx_rearmed's DualShock
	 * is 517); 0 or absent is the plain joypad. */
	unsigned controller;
	/* RUN: "dpad" makes the d-pad the left analog stick (stick.h), for a
	 * system its games play with a stick; "toggle" and "toggle-stick" let
	 * R2 turn the d-pad into the stick and back, starting as the d-pad or
	 * as the stick (the PSP's, whose games play with one or the other);
	 * empty or anything else, the joypad's d-pad as ever. */
	char stick[16];
	/* RUN and SETLSTICK: "dpad" makes the handheld's left stick the d-pad
	 * too (stick.h's stick_dpad_of), for a system whose controllers had no
	 * stick (config/systems.cfg's lstick| lines) while the player's Left
	 * Stick as D-pad is on; empty or anything else, the stick as ever. */
	char lstick[8];
	/* RUN usbpad=2: a pad plugged in is player 2 from the start, as
	 * SETUSB2 on=1 has it; absent or 1, player 1 beside the handheld */
	int usbpad;
	/* RUN hotkeys= and SETHOTKEYS keys=: which button SELECT is held with for
	 * each hotkey, "save:r1,load:l1,shot:y" or "none" (chord.h); absent on
	 * RUN, the shoulders' four as ever */
	char hotkeys[160];
	/* RUN menukeys=: which button MENU is held with for a screenshot and
	 * the lock, "shot:l1,lock:l2" (chord.h, mchord); absent, none, as
	 * ever: MENU's buttons the game's */
	char menukeys[48];
	/* RUN menuquick=1: SELECT under MENU is a chord too, for the launcher's
	 * Quick Settings over the paused game (chord.h, MCHORD_QUICK); absent, 0,
	 * that SELECT is the game's, as ever */
	int  menuquick;
	/* RUN menu=: the player's MENU Button where it is not the handheld's own
	 * key (ZyperOS's src/menubutton.h): "r3" or "l3", that stick's press is
	 * MENU; "select", SELECT alone held a second is MENU (chord.h's
	 * chord_menu_hold). Absent, the handheld's own MENU, as ever */
	char menu[8];
	/* RUN menumark=, beside menu=select: MENU's key as the launcher writes
	 * it, for the settings pill over SELECT's hold (diatom_port_menu_hold):
	 * "" its three dots, else its word (MENU, FN). Absent, the dots */
	char menumark[8];
	/* RUN panel_h_um=: the panel's lit height in micrometres, the
	 * launcher's profile's (diatom_port_panel); absent, 0, the surface's
	 * shape alone */
	int  panel_h_um;
	/* RUN paused=1: the game starts paused, as the launcher's start straight
	 * back into a game and a game that another handheld waits for want
	 * it: nothing of it seen or heard before the launcher's
	 * PAUSE, which comes after the lines it sends with the game, then the
	 * frame it is paused at and PAUSED. Absent or anything but "1", it runs
	 * at once, as ever */
	int  paused;
	int  temporary; /* RUN temporary=1: no save, state, achievement or cheat I/O */
	/* RUN battery=, with radio=: the folder of the player's own battery save.
	 * Each DS of a radio match is a whole console, so this one may play from
	 * its player's save, which is read and written there as in any game. All
	 * else of a temporary game stays temporary. READY has battery=1 */
	char battery[1024];
	char radio[108]; /* absolute path to the launcher's private SOCK_SEQPACKET */
	/* A match with another handheld (netplay.h): the launcher's private
	 * SOCK_STREAM, and the game's system ("nes", "n64"). temporary=1 and
	 * seat= too, and no radio */
	char match[108];
	char system[8];
	int seat;        /* 0 host, 1 guest, -1 absent, -2 malformed */
	/* RUN novulkan=1: this game's Vulkan start crashed Diatom before
	 * (crashline.h, draw=vulkan), so it draws with OpenGL ES */
	int  novulkan;
	/* RUN firstdisc=1: the player starts the game over, or the Diatom before
	 * this one died as it loaded it. A game on several discs starts on its
	 * first one and not on the one it was left on (lastdisc.h) */
	int  firstdisc;
	/* RUN ffspeed= and SETHOTKEYS ffspeed=: the speed the Fast Forward
	 * hotkey (ffwd) turns on from 1x, "1.5", "2", "3" or "max"; absent or
	 * anything else, 2x */
	char ffspeed[8];
	bool ffmute;     /* RUN and SETHOTKEYS, only while the game is fast */
	/* RUN rewind=: how many seconds of the game are kept to rewind into
	 * (src/rewind.h); absent or 0, none, and rewind is no hotkey */
	int  rewind;
	/* RUN and SETHOTKEYS slow=: slow motion's speed, 0.75, 0.5 or 0.25;
	 * absent or 0, none. The rewind hotkey tapped turns it on and off, and
	 * held in a game that cannot be rewound it is on for as long */
	double slow;
	/* RUN and SETHOTKEYS vhs=1: the look and the sound of a video tape, in a
	 * rewind, slow motion and fast forward (src/tapelook.h, tapesound.h) */
	bool vhs;
	/* RUN and SETHOTKEYS alone=: the ones of L2 and R2 this system's games
	 * have no use for ("l2", "r2", "l2r2"), which rewind and fast forward
	 * without SELECT, for as long as they are held; absent, neither */
	uint32_t alone;
	/* RUN and SETHOTKEYS rewsave=1: Rewind Saves, the tape's last seconds
	 * beside each state (src/rewsave.h). lasttime=always, or =day where the
	 * state is a day old or more: Last Time On..., those seconds played as
	 * the game goes on from it; absent, never. */
	bool rewsave;
	int  lasttime;             /* 0 never, 1 after a day, 2 always */
	/* RUN shots=: where a screenshot goes, a path and the start of a file's
	 * name ("/mnt/SDCARD/Screenshots/NES/Zelda"), the time and ".png" added;
	 * absent, no screenshot */
	char shots[1024];
	/* RUN clipof=: what a clip of this game says it is of (clipfile.h), the
	 * game's path under the card's folder of games; absent, X in a rewind
	 * saves none */
	char clipof[1024];
	/* RUN clip=PATH: this is no game to play but a clip of one to show, for as
	 * long as the player looks at it; clipnav=1: there is one before it,
	 * =2: one after it, =3: both; clipenc=: what makes a video of it;
	 * clipfoot=: the launcher's parts of its controls (clipfoot.h); with a
	 * game, those of the key at its rewind's foot.
	 * It ends with CLIP go=back, prev or next. */
	char clip[1024], clipenc[1024], clipfoot[128];
	int  clipnav;
	int  clipvhs;     /* VHS Effect is on over it */
	/* SETCLIP do=, for the clip that is paused for its menu (PAUSED
	 * for=clip), done as it goes on: "here" plays the game from there,
	 * "frame" saves the picture, "trim", "video", "loop" with loop=0 off, 1
	 * all of it and 2 a part */
	char clipdo[12];
	int  clipon;
	/* RUN rec=: what makes a screen recording's video of the game (ZyperOS's
	 * zyrec, src/rec.h), a program's path: MENU's screenshot chord held
	 * starts one and ends it. "off": this handheld records, and not this
	 * system's games: the hold takes the screenshot and says so. Absent, no
	 * hold at all: the chord is its press, as ever */
	char rec[1024];
	/* RUN tapewords=PATH: the words over a rewind and fast forward in the
	 * player's language (tapewords.h); absent, English */
	char tapewords[128];
	/* RUN recgpu=1: a core that draws with the GPU is recorded too, each
	 * frame read back. Absent, its hold is as rec=off's */
	int  recgpu;
	/* RUN and SETREC recwhole=: the launcher records the whole screen
	 * (src/sysrec.h there). 1: a hold for a game that rec= does not make is
	 * HOTKEY key=recwhole, and the launcher begins one. 2: one runs, and
	 * every hold is that, to end it. 0, absent in RUN: it does not. -1, a
	 * SETREC without it */
	int  recwhole;
	/* ...and recms=, how long the one that runs has, for its pill */
	unsigned recms;
	/* SETREC recagain=1: `path` is the pill's second words, and it opens
	 * again with them */
	int  recagain;
	/* SETREC end=1: the recording of the game ends now */
	int  recend;
	/* SETREC begin=1: one begins with the game's next frame, from a pause the
	 * first after RESUME */
	int  recbegin;
	char layout[16];       /* SETSCREENS: a name from scr_layout_names */
	char swap[4];          /* SETSCREENS: "1" | "0"; empty leaves it */
	int  console;          /* RUN / SETCHEEVOS */
	char path[1024];       /* SAVE / LOAD / SETCHEEVOS */
	char key[80];          /* SETOPT */
	char bands[24];        /* SETEQ */
	char value[128];       /* SETOPT */
	char map[512];         /* SETMAP */
	char lkind[32];        /* SETLEVEL: volume | brightness */
	/* SETMUTE, SETSPEAKERQUIET and SETQUIET. All booleans. The first two are
	 * a cut measured inaudible at both ends, so nothing ramps them; quiet is a step in the samples, so
	 * audio.c fades it. */
	int  on;
	int  blink;            /* SETLOWBATTERY: the disc blinks */
	int  done;             /* SETPOWERHOLD on=0: the hold was done */
	/* SETHUD: what On-Screen Stats shows and how, as the launcher keeps
	 * the words (diatom_port_hud_style reads them), and its clock */
	diatom_hud_words hud;
	/* SETGUEST: the launcher's session (ZN_SHARE_ID characters in
	 * src/zypernet/gameshare.h), and for an on what the system gives a guest, from the launcher's
	 * system table: its RetroPad bits (`buttons=`, hex 0x... or decimal) and
	 * how many play at once (`players=`). 0 when not said, which guest.h
	 * reads as the NES's. */
	char     id[20];
	uint32_t buttons;
	long     players;
	/* SETAUDIO. An output device named the way the PORT names one, passed
	 * straight through: the host's business is which, the port's is how,
	 * and nothing in between reads it. Empty means the default. */
	char device[128];
	char dmode[32];        /* SETDISPLAY and RUN: a name from diatom_modes[].
	                        * SETCHANNELS: one from diatom_channels_names[].
	                        * Both arrive as `mode=`, so one slot. */
	char dfilter[16];      /* SETDISPLAY and RUN: a name from diatom_filters[] */
	char dstrength[8];     /* SETDISPLAY and RUN: an old screen's strength, 0 to 100
	                        * percent (diatom_port_strength); empty leaves it */
	int  index, count;     /* SETLEVEL: `count` is POSITIONS, not a max index.
	                        * OVERLAY: `count` is the duration in ms, sent as
	                        * `ms=`. One slot, two verbs, no second name.
	                        * SETDISC: `index` is the disc, from 0. */
	int  boost;            /* SETLEVEL: the boost's cells filled past the top
	                        * (levels.h), 0 none, as a launcher from before
	                        * the boost says by not sending it */
} diatom_msg;

/* Input mapping and labels live in env.c, the one layer a remap touches. */
void diatom_input_reset_map(void);
bool diatom_input_set_map(const char *spec);
/* RUN stick=dpad: the d-pad as the left analog stick (stick.h); off at every
 * RUN that does not say so */
void diatom_input_set_stick(bool dpad);
/* RUN stick=toggle: the d-pad is the d-pad, or the stick when `as_stick`,
 * until diatom_input_stick_flip turns it; SELECT's rule is not used */
void diatom_input_set_stick_toggle(bool as_stick);
/* RUN stick=plain: the d-pad is the left stick and the joypad's d-pad both,
 * always: no SELECT rule, and nothing turns it (main.c gives R2 no turn) */
void diatom_input_set_stick_plain(void);
/* The side the d-pad starts on: the d-pad (`pad`) or the stick. RUN's -pad
 * modes (stick=dpad-pad, plain-pad) start on the d-pad, for a game whose
 * D-pad as Stick is off and whose map gives a button the stick. */
void diatom_input_stick_side(bool pad);
/* A press of a button the map gives Stick On/Off (`r2:stick`, the PSP's R2):
 * the d-pad goes to the other side. True when it is the stick now. Nothing
 * turns while the stick is off. */
bool diatom_input_stick_flip(void);
/* A button the map gives Stick While Held (`l2:stickhold`) is held: the
 * d-pad is on its other side until it is let go */
void diatom_input_stick_hold(bool held);
/* The buttons the map gives Stick On/Off, and in *hold those it gives Stick
 * While Held (DIATOM_BIT); none while the stick is off */
uint32_t diatom_input_stick_keys(uint32_t *hold);
/* Whether button `b` is one of those */
bool diatom_input_stick_key(int b);
/* RUN lstick=dpad: the handheld's left stick is the d-pad too (stick.h's
 * stick_dpad_of), for a system whose controllers had no stick; off at every
 * RUN that does not say so. SETLSTICK says it again over a game that runs
 * or is paused: the in-game menu's Controls tab's row. */
void diatom_input_set_lstick(bool on);
/* RUN menu=r3 or menu=l3, the player's MENU Button (ZyperOS's
 * src/menubutton.h): that stick's press (DIATOM_BIT) is MENU, in the pad
 * Diatom and the core read, so the core never sees it; 0, the handheld's own
 * MENU alone, at every RUN that does not say so */
void diatom_input_set_menu_as(uint32_t bit);
uint32_t diatom_env_menu_as(void);
/* Same Buttons: port 1 answers as port 0, its joypad and its sticks, read
 * through the same map, turbo and SELECT chords, so a game played in turns
 * hears the same pad as player 2 (my pick in the Take Turns lab, 2026-12-10:
 * both controllers at once). Port 1 is a guest's while SETGUEST is on
 * (guest.h): a guest wins over this, whatever it says. Off at every RUN
 * and every end of a game (main.c), and until said. */
void diatom_input_set_same(bool on);
bool diatom_input_same(void);
/* A pad plugged into the handheld (diatom_port_usb) is player 2: port 1
 * answers its buttons and sticks, no map, turbo or chord on them, and player
 * 1 is the handheld's own alone; its MENU stays Diatom's. Off, the pad plays
 * as player 1 beside the handheld's buttons. Off at every RUN that does not
 * say usbpad=2 and at every end of a game (main.c); never with Same Buttons
 * or a guest, who have port 1 then. */
void diatom_input_set_usb2(bool on);
bool diatom_input_usb2(void);
/* A hand on a stick, the handheld's (diatom_port_input_sticks_pushed) or a
 * USB pad's: Auto Off's */
bool diatom_env_sticks_pushed(void);
/* The pad read now, and the pad as it is, with the left stick's d-pad in
 * both where RUN lstick=dpad says so: what Diatom reads the pad with, for
 * itself and for the core, in place of the port's own two */
void     diatom_env_input_poll(void);
uint32_t diatom_env_input_state(void);
/* The pad looked at between two frames for MENU alone: true once it is up,
 * with nothing else pressed since the core's last poll. What is pressed
 * otherwise is kept, and the core's next poll has it as if it had come then:
 * the game and the hotkeys see nothing of this look. */
bool     diatom_env_menu_let_go(void);
/* When MENU first came up since this was last asked, the port's word
 * (diatom_port_input_menu_up); 0 when it did not, or has no time */
uint64_t diatom_env_menu_up(void);
/* Before each retro_run: the pad is read once a frame, at the core's poll or
 * its first question, whichever comes first (env.c, cb_input_poll) */
void diatom_env_frame_begin(void);
void diatom_input_emit_map(void);
void diatom_input_emit_labels(void);

/* Rumble, env.c too: the core's motor state, which the port runs. Held while
 * the game is paused (the launcher's menu is no time to shake the device) and
 * given back as it was on resume, since a core says a strength when it
 * changes and not again; reset when the game stops, so nothing a game asked
 * for outlives it. Forgotten, the hold kept, when the game is reset or a
 * state is loaded into it. */
void diatom_rumble_hold(bool held);
void diatom_rumble_forget(void);
void diatom_rumble_reset(void);
/* The boost's buzz as it opens (levels.c): the motor full at the game's
 * rumble level while on, over whatever the core asked, back to the core's
 * when off. Nothing while the game is held or rumble is Off; a hold or a
 * reset ends it. */
void diatom_rumble_buzz(bool on);

bool diatom_proto_listen(const char *path);
void diatom_proto_close(void);
bool diatom_proto_active(void);
bool diatom_proto_connected(void);
void diatom_proto_send(const char *fmt, ...);

/* timeout_ms < 0 blocks. `running` is reported to a launcher that connects
 * mid-game, so a restarted launcher does not draw over live output. */
diatom_msg_kind diatom_proto_poll(diatom_msg *out, int timeout_ms, bool running);
/* STOP or QUIT is among the lines waiting; takes none of them, never blocks */
bool diatom_proto_stop_waiting(void);

/* An fd polled alongside the socket, purely so a blocking poll can be woken.
 * Anything readable on it makes the current poll return DIATOM_MSG_NONE, so
 * the caller's loop gets to re-read its own flags; the bytes are drained and
 * discarded, because the fd carries no meaning beyond "look again".
 *
 * A pipe rather than the bare flag, because a signal handler setting a
 * variable does not wake anybody: SIGTERM is process-directed and the kernel
 * may hand it to any thread not blocking it, and Diatom has four - three of
 * them SDL's. A flag set on an SDL thread is a flag nothing reads while the
 * main one sits in poll(-1). The write is what turns the flag into an event.
 *
 * -1 to unregister. */
void diatom_proto_wake_fd(int fd);

/* An fd polled alongside the socket for its owner, unlike the wake fd: once
 * it has something to read (or its end), the poll that sees it returns as
 * for the launcher's line or nothing, diatom_proto_watch_ready says true
 * from then on, the fd is no longer polled, and its bytes are left alone.
 * The Link Cable's hold (main.c, link_hold) waits on the game's link with
 * it. -1 to unregister; each call starts it again. */
void diatom_proto_watch_fd(int fd);
bool diatom_proto_watch_ready(void);

/* The descriptor that came with the launcher's last SETLINK line, the
 * caller's from here, or -1 */
int diatom_proto_take_fd(void);

/* Async-signal-safe, for the crash handler. `line` must be a complete constant
 * with its own newline: nothing that formats a string is callable from there. */
void diatom_proto_emit_fatal(const char *line);

/* save.c - persistence. Host-side entirely: the port deals in pixels, samples,
 * buttons and time, and a file is none of those.
 *
 * SRAM is automatic because it is the game's own data. Save states are opt-in
 * and take explicit PATHS, never slot numbers - Diatom has no concept of a
 * slot, a game or a system, and the launcher owns all three. */
bool diatom_save_init(diatom_core *c, const char *save_dir, const char *rom_path);
void diatom_save_tick(void);       /* once per frame; may schedule a write */
/* Before the core loads the game: a save that had not got its name gets it */
void diatom_save_find(const char *save_dir, const char *rom_path);
void diatom_save_pause(void);      /* the frames stop for a while: write now, on its thread */
void diatom_save_shutdown(void);   /* writes what is not written yet, and waits for it */
/* The path of a game's save the card did not take or give whole,
 * for the player to hear of: once, and again only after one it took; and
 * after diatom_save_shutdown, for one that was never written. NULL else. */
const char *diatom_save_failed(void);
/* Whether this core's game can be saved at all, now that it runs */
bool diatom_state_has(const diatom_core *c);
/* Whether its states hold the game's records too, so a load puts older ones
 * over the newer (procstate.h) */
bool diatom_state_has_records(const diatom_core *c);
/* The lid's `FLUSH`: what the game saved on the card now, the writer's queued
 * copy with it; nothing written when nothing is new. False when the card did
 * not take it. */
bool diatom_save_flush_force(void);
/* The core runs another moment for a while (a rewind's picture, a replay): the
 * game's own battery RAM and clock are kept as they are now, and the card is
 * given those until diatom_save_home. False without the memory, and the core
 * is not to be moved then. _put_back: into the core again, before the state
 * the game goes on from, for a core whose states leave them out. */
bool diatom_save_away(void);
void diatom_save_put_back(void);
/* The core's battery RAM now is the kept one: no save lies between the two */
bool diatom_save_same(void);
/* The core shows battery RAM for this game */
bool diatom_save_seen(void);
void diatom_save_home(void);
/* Whether a state core `name` `version` wrote is one for this core (save.c) */
bool diatom_state_fits(diatom_core *c, const char *name, const char *version, bool shelf);
bool diatom_state_save(diatom_core *c, const char *path);
/* Whether that one came to nothing for the card's sake, full or at fault: the
 * file from before is there as it was. False for a core that keeps no state. */
bool diatom_state_failed(void);
bool diatom_state_load(diatom_core *c, const char *path);

/* A state saved or loaded while the game runs (SAVE and LOAD outside the
 * menu: the hotkeys' quick slot): the core's half here, on the frame thread,
 * and the card's on a thread of its own, so the game does not stop for it.
 * One at a time. _save_bg takes `pic`, its pixels the job's from
 * then on, written to `pic_path` after the state (or NULL). _bg_poll, once a turn,
 * says a job is over: its kind, path and whether it worked, a load handed to
 * the core first when `apply`; with `wait` it waits for one in flight. The
 * two above wait for one too, so nothing reads a state half written. */
typedef enum { DIATOM_BG_NONE, DIATOM_BG_SAVE, DIATOM_BG_LOAD } diatom_bg_kind;
/* A file written whole or not at all: write, fsync, rename (save.c). From
 * any thread. */
bool diatom_write_atomic(const char *path, const void *data, size_t n);
/* A picture still to be written: `w` x `h` pixels of `bpp` bytes, rows
 * packed, to be made a PNG; or, with `n`, a whole file's bytes as they are */
typedef struct { uint8_t *px; int w, h, bpp; size_t n; } diatom_pic;
/* Written whole at `path`, and `pic->px` freed: its length, 0 when it was
 * not. A .png takes the place of a .bmp of its name (picname.h). Any thread. */
size_t diatom_pic_write(const char *path, diatom_pic *pic);
bool diatom_state_save_bg(diatom_core *c, const char *path, const char *pic_path, diatom_pic *pic);
bool diatom_state_load_bg(diatom_core *c, const char *path);
diatom_bg_kind diatom_state_bg_poll(diatom_core *c, bool wait, bool apply,
                                    char *path, size_t n, bool *ok);

/* scale.c - geometry is arithmetic and lives here, once, so every port agrees.
 * Performing the blit is hardware and belongs to the port.
 *
 * The default is stretch, chosen by looking at the panel (main.c says why), and
 * the launcher picks one per system with SETDISPLAY. The set exists so that
 * choice is made on a panel rather than by argument. */
typedef enum {
	DIATOM_SCALE_NATIVE,         /* 1x, centered                               */
	DIATOM_SCALE_INTEGER,        /* largest whole factor that fits, boxed     */
	DIATOM_SCALE_INTEGER_VERT,   /* whole factor down, shape-correct across   */
	DIATOM_SCALE_INTEGER_OVER,   /* smallest whole factor that covers, cropped*/
	DIATOM_SCALE_ASPECT_FIT,     /* fractional, shape kept, boxed             */
	DIATOM_SCALE_SQUARE,         /* fractional, square pixels, full height    */
	DIATOM_SCALE_ASPECT_FILL,    /* fractional, shape kept, cropped           */
	DIATOM_SCALE_STRETCH         /* fills both axes, shape ignored            */
} diatom_scale_mode;

diatom_rect diatom_scale_rect(diatom_scale_mode mode, int src_w, int src_h,
                              double aspect, int surf_w, int surf_h);

/* Mode and filter are independent axes, cycled independently on device. They
 * were briefly modeled as a flat list of (mode, filter) presets on the
 * assumption that most combinations collapse; measurement killed that. FCEUmm
 * reports an 8:7 pixel aspect, about 1.219, not 4:3, so on the Brick's 4:3
 * panel fit, fill and stretch are three different pictures. */
typedef struct {
	const char       *name;
	diatom_scale_mode mode;
	const char       *note;
} diatom_display_mode_info;

extern const diatom_display_mode_info diatom_modes[];
extern const int                      diatom_mode_count;

/* The filters by name, as SETDISPLAY's `filter=` and --filter take them and
 * DISPLAY reports them, in diatom_filter's order: diatom_filters[f] is f's.
 * A shader for the final scale is one more row here and one more program in
 * the ports that draw with one (port/pixel2.c), so an LCD grid or a CRT goes
 * in as a name, not as a second axis. */
typedef struct {
	const char   *name;
	diatom_filter filter;
	const char   *note;
} diatom_filter_info;

extern const diatom_filter_info diatom_filters[DIATOM_FILTER_COUNT];
/* The filter called `name`, or -1 */
int diatom_filter_index(const char *name);

/* audio.c - cores emit 32040..131072 Hz; the device runs at whatever it runs at.
 * A polyphase windowed sinc, with dynamic rate control holding the port's buffer
 * near half full, because a fixed ratio drifts until the buffer empties or
 * overflows. */
void   diatom_audio_configure(double src_rate, int dst_rate, int capacity_frames);
size_t diatom_audio_push(const int16_t *in, size_t frames);
void   diatom_audio_prime(void);           /* fill to target: frame one, menu */
void   diatom_audio_sync(void);            /* once per frame, after pushing */
double diatom_audio_ratio_drift(void);     /* current DRC correction, for reporting */
/* Frames the port refused, this session. Nonzero means rate control is not
 * keeping up - the buffer is hitting a wall rather than being steered. */
uint64_t diatom_audio_dropped(void);
/* A push that does not fit waits for room instead of being refused (audio.c,
 * HOLD), for a core paced by its sound; and how long it waited this session,
 * over how many pushes */
#define DIATOM_FAST_MAX_FRAMES 64
void     diatom_audio_turn(bool fast, bool mute, bool hold);
void     diatom_audio_ingest(const int16_t *f, size_t n, bool warmup);
void     diatom_audio_fast_end(uint64_t begin, uint64_t now, double nominal_us, int step);
void     diatom_audio_fast_report(void);
bool     diatom_audio_fast(void);
/* The tape's sound (audio.c): what a rewind and slow motion play. Its frames
 * are the core's, ended by _frame, in step with the pictures' (rewind.h). */
bool     diatom_audio_tape_open(double seconds, double fps);
void     diatom_audio_tape_close(void);
void     diatom_audio_tape_frame(void);
/* A rewind began; landed `back` frames before the newest; was undone */
typedef enum { DIATOM_TAPE_KEEP, DIATOM_TAPE_LAND, DIATOM_TAPE_UNDO } diatom_tape_move;
void     diatom_audio_tape_moved(diatom_tape_move how, long back);
/* It plays, in place of what the core makes, from `back` frames before the
 * newest; `us` of it at a speed, under 0 backwards, 0 silence; and normal
 * play again */
void     diatom_audio_tape_cue(double back, bool mute);
double   diatom_audio_tape_behind(void);
void     diatom_audio_tape_play(double speed, double us);
void     diatom_audio_tape_stop(void);
bool     diatom_audio_tape_plays(void);
/* The faults of a worn tape over whatever is heard (ts_worn); and its keys */
void     diatom_audio_tape_worn(double much, double worn, bool slow, bool back, unsigned slips);
void     diatom_audio_tape_clunk(void);
uint64_t diatom_audio_held_us(void);
uint64_t diatom_audio_held_pushes(void);

/* Peak absolute sample, and how many of the samples written were non-zero.
 * The first thing to check when nothing is audible. */
/* Raw S16 stereo taps either side of the resampler, for offline analysis. */
void     diatom_audio_tap(const char *in_path, const char *out_path);
void     diatom_audio_tap_close(void);
int      diatom_audio_in_peak(void);
uint64_t diatom_audio_in_nonzero(void);
uint64_t diatom_audio_in_samples(void);
int      diatom_audio_peak(void);
double   diatom_audio_rms(void);
double   diatom_audio_in_rms(void);
uint64_t diatom_audio_nonzero(void);
uint64_t diatom_audio_samples(void);

/* QUIET: the game's own sound replaced by silence, faded, after the
 * resampler - so the stream, its timing and the device carry on untouched and
 * the port never knows. Held across sessions, because it describes the
 * launcher's situation rather than the game: a session starts at whatever it
 * is set to, with no fade. */
void     diatom_audio_quiet(bool on);
bool     diatom_audio_quiet_get(void);
/* Output frames this session that went out quiet, fades included - so a silent
 * OUT line above can be told from a silent game. */
uint64_t diatom_audio_quiet_frames(void);

/* CHANNELS: which ears hear what, for a player who hears with one. Stereo as
 * the game made it; mono, the two channels as one, in both; left or right,
 * the two as one on that side and silence on the other. The launcher chooses
 * per output - it never asks a speaker for one side - and this does it after
 * the resampler, ramped the way quiet is, so a change never clicks. Held
 * across sessions like quiet: a session starts mixed as asked, with no ramp. */
typedef enum {
	DIATOM_CHANNELS_STEREO = 0,
	DIATOM_CHANNELS_MONO,
	DIATOM_CHANNELS_LEFT,
	DIATOM_CHANNELS_RIGHT,
	DIATOM_CHANNELS_COUNT
} diatom_channels;
extern const char *const diatom_channels_names[DIATOM_CHANNELS_COUNT];
void            diatom_audio_channels(diatom_channels c);
diatom_channels diatom_audio_channels_get(void);

/* The equalizer (eqdsp.h, ZyperOS's src/eqdsp.h): five bands, dB each, as
 * the launcher sends them for where Diatom plays (SETEQ), all 0 flat. Taken
 * by the sound's next push, after the resampler at the device's rate, the
 * gains moving over 20 ms, so a change never clicks; held across sessions,
 * a session starting at them with no move. Flat costs nothing. False, and
 * nothing changed, for anything but five whole numbers from -6 to 6. */
bool diatom_audio_eq(const char *bands);

/* The volume boost past the top (levels.h): `db` of gain, 0 to 12, with the
 * equalizer's limiter keeping every peak under full scale (eqdsp.h's
 * eq_gain). Taken by the sound's next push, on whatever thread pushes, and
 * moved to over 20 ms, so a step never clicks; held across sessions like the
 * bands, a session starting at it with no move. */
void diatom_audio_boost(int db);

/* The volume's pop (ZyperOS's DESIGN.md 11.6, levels.c): the WAV it is, as
 * the launcher's sounds are (mono, 16-bit, 48 kHz; at most eqdsp.h's
 * EQ_POP_MAX frames are kept), read now, or none for NULL or "". False when
 * a file was named and could not be read: no pop then. Held across sessions;
 * diatom_audio_pop_frames says how many frames it holds. */
bool diatom_audio_pop_file(const char *path);
int  diatom_audio_pop_frames(void);

/* One pop, with `db` of the boost's gain on its own level (boost.h's
 * boost_pop_scale), from the next push's first sample, mixed after the
 * equalizer, the channels and quiet, on the sides the channels give.
 * Asked without a lock, so a frame never waits on a core's push. */
void diatom_audio_pop(int db);

#endif /* DIATOM_H */
