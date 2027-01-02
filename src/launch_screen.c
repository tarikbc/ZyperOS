/* SPDX-License-Identifier: GPL-3.0-only */
#include "startparent.h"
#include "usbport.h"
#include "multiplayer_screen.h"
#include "apps_screen.h"
#include "launch_screen.h"
#include "shelf_draw.h"
#include "meshd.h"
#include "share_screen.h"
#include "sync_screen.h"
#include "syncd.h"
#include "immichd.h"
#include "loadstate.h"
#include "clipcontrols.h"
#include "tapewords.h"
#include "gamerate.h"
#include "gridcovers.h"
#include "lstick.h"
#include "linked_screen.h"

#include "album_read.h"
#include "albummend.h"
#include "aout_route.h"
#include "app.h"
#include "card2_shelf.h"
#include "card2io.h"
#include "card2lib.h"
#include "bgm.h"
#include "biosfile.h"
#include "gamefile.h"
#include "gbabios.h"
#include "crashcode.h"
#include "ctl.h"
#include "hkstore.h"
#include "ctl_channel.h"
#include "device.h"
#include "dl_screen.h"
#include "dlq.h"
#include "hometoast.h"
#include "dscache.h"
#include "dsv.h"
#include "ingame_screen.h"
#include "menukeys_screen.h"
#include "quick.h"
#include "cheats_screen.h"
#include "hudmenu_screen.h"
#include "hotkeys_screen.h"
#include "i18n.h"
#include "mp4c.h"
#include "net.h"
#include "notice.h"
#include "ownfile.h"
#include "pacing.h"
#include "sgbmode.h"
#include "border_pic.h"
#include "panel.h"
#include "pico8.h"
#include "p8fx.h"
#include "p8pad.h"
#include "p8fx_send.h"
#include "place.h"
#include "pminstall.h"
#include "portclosed.h"
#include "report_screen.h"
#include "portdoc.h"
#include "portgfx.h"
#include "portvk.h"
#include "portload.h"
#include "portmenu.h"
#include "portown.h"
#include "portzip_run.h"
#include "port_saves.h"
#include "private.h"
#include "mp4hand.h"
#include "rabadge.h"
#include "rafetch.h"
#include "rahashjob.h"
#include "raplaying.h"
#include "raqueue.h"
#include "remap.h"
#include "rmtree.h"
#include "rumble.h"
#include "remapstore.h"
#include "resumesave.h"
#include "statetake.h"
#include "syncconfl.h"
#include "../diatom/include/diatom_save.h"
#include "shareview_screen.h"
#include "shelfbuild.h"
#include "shelf_draw.h"
#include "shots_screen.h"
#include "record.h"
#include "sheetdoor.h"
#include "shotname.h"
#include "startfail.h"
#include "coreopts_page.h"
#include "vkstart.h"
#include "stats.h"
#include "zypack.h"
#include "store_run.h"
#include "appenv.h"
#include "card2.h"
#include "look.h"
#include "strength.h"
#include "ui.h"
#include "uisound.h"
#include "update_screen.h"
#include "zypernet/launcher/browser.h"
#include "zyperdraw.h"
#include "levels.h"
#include "lidrun.h"
#include "wdog.h"
#include "vidtape.h"

#include <SDL.h>
#include <SDL_image.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

/* Bring the resident emulator back.
 *
 * With one process per game a core that segfaults takes down that game and
 * nothing else. With a resident emulator it takes down the emulator, and the
 * next game would wait for a new one to start. So the launcher starts one at
 * the shelf, as soon as the game that took it down is over. Never while a
 * game is running: two GL contexts and a launcher is one more than this
 * device should be asked for. */
static void respawn_resident(app *a)
{
	(void)a;
	/* Already up: leave it. Gone (a crash): the same start
	 * MENU > Language uses (plat_resident_restart), with --language. */
	if (plat_resident_ready()) return;
	plat_resident_restart();
}

/* The Ports shelf. A port is a Linux program with a script of its own - a
 * PortMaster port, OpenBOR, anything that is not a libretro core - and it
 * wants the display, the buttons and most of the memory, which this process
 * and the resident Diatom are holding. So it does not run under the launcher
 * at all: the launcher names the script in PORT_REQUEST and exits, and
 * launch.sh stops Diatom, runs the script, and starts both again
 * (sd/zyperos/launch.sh). Coming back costs a cold start, which a port's own
 * start dwarfs.
 *
 * A shelf whose core is "run:<script>" is the same handoff for a standalone
 * emulator: the script, under the card, is run with the game as its one
 * argument - OpenBOR, which has no libretro core, or the Dreamcast through
 * the standalone Flycast.
 *
 * The request is one line of four fields or more, a tab between each: the script,
 * the game it is given (none for a port, whose script is the game), the tag
 * of the system whose in-game menu goes over it (src/portmenu.h), none for a
 * program that has no menu, and the system's Display row (its display.<TAG>
 * name, "integer" for Sharp Pixels), which launch.sh hands a "run:" script as
 * ZYPEROS_DISPLAY: your PICO-8 draws Sharp Pixels at 3x and every other mode
 * at the panel's full height (my pick, 2026-11-19). Empty fields stay
 * fields: launch.sh splits the line by hand, not with read, which would run
 * two tabs together. A launch.sh from before 1.0.7 reads three fields and
 * gives the fourth to the tag, which no menu has: the old launch.sh is never
 * beside this launcher, which ships with it.
 *
 * An eighth, after PortMaster's second-card folder and the headset (below),
 * for a port that starts with
 * Vulkan (src/portgfx.h): an FNA game's own libFNA3D.so.0, which launch.sh
 * covers with ZyperOS's while the port runs, or "vulkan" for a port that is
 * given the system's second Mesa. None for every other port. */
#define PORT_REQUEST "/tmp/zyperos_port"

/* ...and what launch.sh is told for a start with Vulkan, into `lib` (NULL for
 * not asked): where the port's own FNA3D is, or PORTGFX_VULKAN */
static const char *port_graphics_lib(const system_cfg *s, const char *root, const char *folder,
                                     const char *file, char *lib, size_t n)
{
	char dir[LIB_PATH * 2], key[CFG_STR + LIB_PATH + 16], kept[16] = "", own[LIB_PATH * 4];

	/* The system's libraries first, a stat each: a handheld with none reads
	 * no port's folders for this */
	const bool fna = portgfx_system(), second = portvk_system(false), start = lib != NULL;
	const char *word;
	portvk_kind kind;

	if (strcmp(s->core, PORT_CORE) || (!fna && !second)) return "";
	portgfx_key(s->tag, file, key, sizeof key);
	db_get_str(db_dev(), key, kept, sizeof kept, "");
	word = portgfx_word(kept, plat_profile()->vulkan_ports, file, true);
	/* A start with OpenGL, which most are, reads nothing of the port */
	if (start && strcmp(word, PORTGFX_VULKAN)) return word;
	/* A port with save states starts the same way each time, with OpenGL,
	 * whatever was picked before it had them: no state of a port that
	 * draws with Vulkan was ever saved and loaded. Asked of the port and
	 * not of this start's hand-over, which can fail (port_saves_hand) */
	if (port_saves_has(s, file)) return "";
	snprintf(dir, sizeof dir, "%s/%s", root, folder);
	if (!lib) { lib = own; n = sizeof own; }
	/* An FNA game by its FNA3D, where ZyperOS's has every function of it
	 * (portgfx_fits); any other by its program (src/portvk.h) */
	if (portgfx_fna(dir, file, lib, n)) {
		if (!fna || !portgfx_fits(lib)) return "";
	} else {
		/* Of the name of a measured game and not that game */
		word = portgfx_word(kept, plat_profile()->vulkan_ports, file, false);
		if (start && strcmp(word, PORTGFX_VULKAN)) return word;
		if (!second || (kind = portvk_port(dir, file)) == PORTVK_NONE ||
		    (kind == PORTVK_GL && !portvk_system(true))) return "";
		snprintf(lib, n, "%s", PORTGFX_VULKAN);
	}
	return word;
}

const char *port_graphics(const system_cfg *s, const char *root, const char *folder, const char *file)
{
	return port_graphics_lib(s, root, folder, file, NULL, 0);
}

void port_graphics_step(const system_cfg *s, const char *root, const char *folder, const char *file)
{
	const char *now = port_graphics(s, root, folder, file), *to;
	char key[CFG_STR + LIB_PATH + 16], dir[LIB_PATH * 2];

	if (!now[0]) return;
	to = portgfx_other(now);
	snprintf(dir, sizeof dir, "%s/%s", root, folder);
	portgfx_key(s->tag, file, key, sizeof key);
	if (!strcmp(to, portgfx_word(NULL, plat_profile()->vulkan_ports, file, portgfx_fna(dir, file, NULL, 0))))
		db_del(db_dev(), key);
	else db_set_str(db_dev(), key, to);
	fprintf(stderr, "port: %s/%s draws with %s\n", s->folder, file, portgfx_name(to));
}

void port_graphics_said(app *a)
{
	char key[CFG_STR + LIB_PATH + 16], mine[CFG_STR + LIB_PATH + 16];
	const game_list *l = &a->view[a->sys_cursor].list;
	int at = a->view[a->sys_cursor].cursor;

	if (portgfx_failed_key(plat_flag(PORTGFX_SAID), key, sizeof key) && a->screen == SCREEN_GAMES && l->count > 0) {
		portgfx_key(a->sys.systems[shelf_owner(a, a->sys_cursor, at)].tag, l->items[at].file, mine, sizeof mine);
		if (!strcmp(key, mine))
			hometoast_about(TOASTART_CHIP, TOAST_WARNING, l->items[at].title, T(S_GAMEMENU_GRAPHICS_OPENGL_NOW), false);
	}
	unlink(plat_flag(PORTGFX_SAID));
}

bool is_port(const system_cfg *s)
{
	return !strcmp(s->core, PORT_CORE) ||
	       !strncmp(s->core, RUN_PREFIX, strlen(RUN_PREFIX));
}

static bool pm_locked(void);
/* PortMaster's config/ before it starts: a file of it cut off is removed,
 * for PortMaster to make again, and the settings with a cut-off source list
 * (src/pminstall.h, pm_json_whole). Its first and last bytes read of each,
 * the whole of the small ones: a few reads, where PortMaster's own start
 * takes seconds. */
static void pm_heal_config(const char *folder)
{
	static char buf[PM_JSON_SCAN];
	char dir[LIB_PATH], path[LIB_PATH * 2];
	bool reset = false;
	struct dirent *e;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/%s/%s/%s", P_ROMS, folder, PM_FOLDER, PM_CONFIG);
	if (!(d = opendir(dir))) return;
	while ((e = readdir(d))) {
		size_t len = strlen(e->d_name);
		char head[64], tail[64];
		size_t hn = 0, tn = 0;
		bool whole;
		long size;
		FILE *f;

		if (len < 6 || strcasecmp(e->d_name + len - 5, ".json") || e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		if (!(f = fopen(path, "rb"))) continue;
		if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0) { fclose(f); continue; }
		rewind(f);
		if (size <= (long)sizeof buf) {
			size_t got = fread(buf, 1, sizeof buf, f);
			whole = got == (size_t)size && pm_json_balanced(buf, got);
		} else {
			hn = fread(head, 1, sizeof head, f);
			if (fseek(f, -(long)sizeof tail, SEEK_END) == 0) tn = fread(tail, 1, sizeof tail, f);
			whole = pm_json_whole(head, hn, tail, tn);
		}
		fclose(f);
		if (whole) continue;
		fprintf(stderr, "portmaster: %s/%s was cut off (%ld bytes): removed, PortMaster makes it again\n",
		        PM_CONFIG, e->d_name, size);
		unlink(path);
		if (pm_json_resets_settings(e->d_name)) reset = true;
	}
	closedir(d);
	if (reset) {
		snprintf(path, sizeof path, "%s/%s", dir, PM_SETTINGS);
		if (!unlink(path))
			fprintf(stderr, "portmaster: its settings removed with it, for its first start's sources\n");
	}
}

/* A file of a few lines written whole: a temporary beside it, renamed in */
static bool write_whole(const char *path, const char *text)
{
	char tmp[LIB_PATH * 2];
	FILE *f;
	bool ok;

	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	f = fopen(tmp, "w");
	ok = f && fputs(text, f) >= 0;
	if (f && fclose(f) != 0) ok = false;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

void port_shots_save(const char *shots)
{
	char text[CFG_STR * 6];

	snprintf(text, sizeof text, "shots\t%s\n", shots ? shots : "");
	if (!write_whole(plat_flag(PORT_KEYS_FILE), text))
		fprintf(stderr, "port: couldn't write %s\n", PORT_KEYS_FILE);
}

void p8_keys_save(const system_cfg *s, const char *file, const char *shots)
{
	char text[CFG_STR * 6], run[200], line[CFG_STR * 4 + 16], kept[sizeof line] = "";
	hk_table hk;

	/* The folder the hand-over named, kept by the menu, which comes back to
	 * a card with no shelf of its own. Its line whole, to its end: one that
	 * did not fit `line` was cut by the read, and a path cut short is
	 * another folder, so none is kept from it */
	if (!shots) {
		FILE *f = fopen(plat_flag(PORT_KEYS_FILE), "r");

		while (f && fgets(line, sizeof line, f))
			if (!strncmp(line, "shots\t", 6)) {
				size_t n = strcspn(line, "\n");

				if (line[n] != '\n') {
					fprintf(stderr, "port: the screenshots' folder in %s is too long a line; none kept\n",
					        PORT_KEYS_FILE);
					kept[0] = '\0';
					continue;
				}
				line[n] = '\0';
				memcpy(kept, line + 6, n - 6 + 1);
			}
		if (f) fclose(f);
		shots = kept;
	}
	/* The table in force for the cart, as a Diatom game is sent it: This
	 * Game's, PICO-8's, Every Game's or ZyperOS's own */
	hks_get(HKS_GAME, s->tag, file, &hk);
	hk_run(&hk, run, sizeof run);
	snprintf(text, sizeof text, "hotkeys\t%s\nshots\t%s\n", run, shots);
	if (!write_whole(plat_flag(PORT_KEYS_FILE), text))
		fprintf(stderr, "port: couldn't write %s\n", PORT_KEYS_FILE);
	/* Next Shader's pop-ups, "Shader / CRT", where it has a key: each
	 * shader's in both themes, made as the hand-over is (`kept` NULL), and
	 * by the menu only where one is missing (a key given in it) */
	if (hk.key[HK_SHADER] != HK_NONE) {
		const char *names[16];
		int n = p8fx_shaders(names, 16), i, t;

		for (i = 0; i < n; i++)
			for (t = 0; t < DS_THEMES; t++) {
				char path[LIB_PATH];

				snprintf(path, sizeof path, PORT_SHADER_POPUP, names[i], t == DS_DARK ? "dark" : "light");
				if (shots == kept && access(plat_flag(path), F_OK) == 0) continue;
				notice_render(&(notice){ .head = T(S_HOTKEYS_POPUP_SHADER), .body = T(p8fx_shader_text(names[i])),
				                         .art = TOASTART_TV }, plat_flag(path), t);
			}
	}
}

bool p8_pad_text(const system_cfg *s, const char *file, char *text, size_t n)
{
	char line[600], vline[600];
	rm_table t;
	bool stick;

	if (n) text[0] = '\0';
	/* The table a Diatom game of the shelf would be sent (rms_sent); the
	 * PICO-8 has no stick. For the joypad, and for the pad portkeys gives
	 * PICO-8 while it holds the joypad for the hotkeys (tools/pkvpad.h) */
	rms_sent(s, file, false, &t);
	if (!p8_vpad_line(&t, plat_profile()->sdl_pad.a, vline, sizeof vline)) return false;
	/* The joypad's where the handheld's profile names its pad as SDL does;
	 * portkeys's pad's alone where it does not (PICO-8.sh then leaves the
	 * joypad to SDL's own mapping) */
	/* And Left Stick as D-pad, the cart's or its system's (src/lstick.h):
	 * the left stick as PICO-8's left stick, which it reads as its
	 * directions, on portkeys's pad and on the joypad where its stick is
	 * SDL's first two axes */
	stick = lstick_game(s, file, plat_profile());
	if (stick) p8_line_stick(vline, sizeof vline);
	if (p8_pad_line(&t, &plat_profile()->sdl_pad, line, sizeof line)) {
		if (stick && p8_pad_stick(&plat_profile()->input.stick[DEV_STICK_L]))
			p8_line_stick(line, sizeof line);
		snprintf(text, n, "%s\n%s\n", line, vline);
	} else
		snprintf(text, n, "%s\n", vline);
	return true;
}

void p8_pad_save(const system_cfg *s, const char *file)
{
	char text[P8_PAD_TEXT];

	if (!p8_pad_text(s, file, text, sizeof text)) return;
	if (!write_whole(plat_flag(P8_PAD_FILE), text))
		fprintf(stderr, "port: couldn't write %s\n", P8_PAD_FILE);
}

/* What portkeys shows over a program of its own, rendered as the launcher
 * hands over to it, a port or an app, this process not being there to
 * render then (src/portmenu.h) */
static void handover_notices(void)
{
	/* "Getting hot", in either theme, as Auto can turn it while the
	 * program runs */
	const notice hot = { .head = HEAT_HEAD, .body = HEAT_BODY, .art = TOASTART_HOT, .tone = TOAST_WARNING,
	                     .whole = true };
	/* And "Battery almost empty", for portkeys to show at the critical
	 * battery: a port is saved by the player, in it. One with save states
	 * too (src/portstates.h): whether it can be saved as it ends is known
	 * only then */
	const notice low = { .head = BATTSAVE_HEAD, .body = BATTSAVE_BODY, .art = TOASTART_BATTERY_LOW,
	                     .tone = TOAST_WARNING, .whole = true };
	/* And that a share stopped, for portkeys, which ends one after an hour
	 * with no button */
	const notice share = { .head = T(S_SCREENSHARE_ROW), .body = T(S_SCREENSHARE_NEWS_STOPPED), .art = TOASTART_TV,
	                       .whole = true };

	notice_render(&hot, PORT_HEAT_LIGHT, DS_LIGHT);
	notice_render(&hot, PORT_HEAT_DARK, DS_DARK);
	notice_render(&low, PORT_BATT_LIGHT, DS_LIGHT);
	notice_render(&low, PORT_BATT_DARK, DS_DARK);
	notice_render(&share, PORT_SHARE_LIGHT, DS_LIGHT);
	notice_render(&share, PORT_SHARE_DARK, DS_DARK);
}

/* A game, a port or an app that A did not start, by its name, and why: it
 * could not (TOAST_FAILED), or there is something to do first (TOAST_WARNING) */
static void unstarted(toast_tone tone, const char *name, const char *why)
{
	hometoast_about(TOASTART_CARD, tone, name, why, true);
}

/* A failed handover cancels the request and returns saves to their owner. */
static bool output_refused(app *a, const char *request, const char *name, bool listed)
{
	fprintf(stderr, "launch: audio handover failed; %s does not start\n", name);
	unlink(plat_flag(request));
	unlink(plat_flag(MP4HAND_PATH));
	if (!strcmp(request, PORT_REQUEST)) {
		port_saves_unhand();
		if (listed) playing_clear();
	}
	unlink(plat_flag(STATS_PORT_NOTE));
	unlink(plat_flag(PORT_RETURN));
	ctl_port_clear(ctl_dir());
	bgm_hold(BGM_HOLD_GAME, false);
	unstarted(TOAST_FAILED, name, T(S_LAUNCH_COULDNT_START));
	return false;
}

/* `core` in place of the shelf's own: Splore runs on your PICO-8 whichever
 * core the shelf plays its carts on */
static void launch_port_core(app *a, const system_cfg *s, const char *file, const char *core,
                             const char *roms, const char *folder);
/* The start goes back into this port by itself (launch, app.resume_menu) */
static bool g_port_back;

/* A port, or a game of a shelf run as one: in `roms`/`folder`, its own
 * card's (a second card's game of a system run as a program keeps its file
 * there); Ports and PortMaster are the system card's */
static void launch_port(app *a, const system_cfg *s, const char *file)
{
	launch_port_core(a, s, file, s->core, P_ROMS, s->folder);
}

static void launch_port_core(app *a, const system_cfg *s, const char *file, const char *core,
                             const char *roms, const char *folder)
{
	char path[LIB_PATH * 2], missing[CFG_STR], pm_ports[LIB_PATH] = "";
	const char *dmode = DMODES[0].name;
	FILE *f;
	bool ok, listed;

	/* A port's zip going in by itself: not PortMaster beside it, nor the
	 * port half there (src/portzip.h) */
	if (!strcmp(s->core, PORT_CORE) && portzip_refuses(file)) return;
	/* PortMaster's entry while PortMaster is not on the card, asked of the
	 * card now: its page, which installs it (src/pminstall.h). And while
	 * its installer runs, a reinstall left going on its page: its page
	 * again, not a PortMaster whose folder is about to be swapped */
	if (!strcmp(s->core, PORT_CORE) && !strcasecmp(file, PM_SCRIPT) &&
	    (pm_offer_refresh(a) || pm_locked())) {
		if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_ACCEPT);
		pm_install_screen(a, s, pm_on_card(s->folder), NULL, false);
		return;
	}

	/* A core whose files the player brings, chosen while they are not on the
	 * card (taken off since, by hand): said under the game, as a missing
	 * BIOS is, rather than a script that ends at once */
	if (!core_brought(s, core, missing, sizeof missing)) {
		char msg[CFG_STR + 64];
		const char *name = !strncmp(missing, "Bios/", 5) ? missing + 5 : missing;

		snprintf(msg, sizeof msg, T(S_LAUNCH_NEEDS_BIOS), (int)strlen(name), name);
		fprintf(stderr, "launch: %s refused: %s is not on the card\n", s->name, missing);
		if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
		hometoast_about(TOASTART_CHIP, TOAST_WARNING, s->name, msg, true);
		return;
	}
	{
		int sys = (int)(s - a->sys.systems);

		if (sys >= 0 && sys < a->sys.count) {
			int k = a->view[sys].dmode;

			dmode = DMODES[k >= 0 && k < DMODE_COUNT ? k : 0].name;
		}
	}
	snprintf(path, sizeof path, "%s/%s/%s", roms, folder, file);
	/* PortMaster itself: its cached lists and settings as it can start on */
	if (!strcmp(s->core, PORT_CORE) && !strcasecmp(file, PM_SCRIPT)) {
		card2_state c2;

		pm_heal_config(s->folder);
		/* ...and the second card's Ports folder where it keeps its ports
		 * there (card2_pm), of the card in the slot now */
		if (card2_offered() && card2_read(card2_state_path(), &c2))
			card2_pm_dir(db_dev(), &c2, card2_mount_path(), pm_ports, sizeof pm_ports);
	}
	/* Before the request: once that is there launch.sh starts the port, even
	 * after a crash here, and an Auto state not marked as used would then go
	 * back over what is played now, at the start after it */
	{
		/* A port with states is in the "playing" record, as a game is
		 * (src/place.c), and written anew before the port can start: what
		 * goes wrong in a start back into it leaves a record with no
		 * "off", and the start after it is the home. With no record on the
		 * card none may stay from before either */
		const bool back = g_port_back;

		/* Keep the decision that created the record. The card can change
		 * before a failed handover needs to undo it. */
		listed = port_saves_has(s, file);
		const bool rec = listed && playing_set(a);

		g_port_back = false;
		if (listed && !rec) playing_clear();
		if (listed && !port_saves_hand(s, folder, file, g_ctl_fresh, back, rec ? playing_record() : "")) playing_clear();
		else if (!listed) port_saves_hand(s, folder, file, g_ctl_fresh, false, "");
		/* Nobody pressed A for it: from its beginning it does not start */
		if (back && !port_saves_back()) {
			port_saves_unhand();
			playing_clear();
			hometoast_about(TOASTART_FLOPPY, TOAST_FAILED, s->name, port_saves_why(PS_failed, false), false);
			return;
		}
	}
	/* Written whole, then renamed into place: launch.sh reads it the moment
	 * this process is gone, and half a path would run nothing. (In
	 * ZYPEROS_FLAG_DIR on a computer, plat_flag, where a check reads it.) */
	f = fopen(plat_flag(PORT_REQUEST ".tmp"), "w");
	/* A program of its own has the in-game menu over it: the system's tag,
	 * the request's third field, says so to launch.sh, which gives it to
	 * portkeys with --menu (src/portmenu.h). A standalone emulator's script
	 * gets the game as its argument, the second field; a port's script is
	 * the game, and its second field is empty (port_menu_for). The fifth,
	 * "mp4", keeps the music playing (port_keeps_mp4). The sixth, PortMaster's
	 * alone, is the second card's folder it installs ports in. The seventh is
	 * the Bluetooth headset the sound goes to (aout_port_headset), which the
	 * system's default never is: launch.sh makes it the port's. The eighth,
	 * for a port that starts with Vulkan, is its own libFNA3D.so.0, which
	 * launch.sh covers with ZyperOS's, or "vulkan" (src/portgfx.h). The fields go
	 * as far as the last one that says something */
	{
		const aout_state ao = aout_now();
		const bool keep = port_keeps_mp4(core);
		const char *music = keep ? PORT_KEEPS_MP4 : "";
		const char *headset = aout_port_headset(&ao, keep);
		bool run = !strncmp(core, RUN_PREFIX, strlen(RUN_PREFIX));
		char lib[LIB_PATH * 4] = "", more[LIB_PATH * 5 + 160] = "";
		bool vulkan = !run && !strcmp(port_graphics_lib(s, roms, folder, file, lib, sizeof lib), PORTGFX_VULKAN);

		if (!vulkan) lib[0] = '\0';
		/* None left from another port's start: this one's is written
		 * below, once its loading page is up */
		unlink(plat_flag(PORTOWN_LIST));
		if (!run) {
			FILE *note;

			/* The port's key, for a Vulkan start that draws nothing
			 * (src/portgfx.h); none left from another port's start */
			unlink(plat_flag(PORTGFX_NOTE));
			if (vulkan && (note = fopen(plat_flag(PORTGFX_NOTE), "w"))) {
				char key[CFG_STR + LIB_PATH + 16];

				portgfx_key(s->tag, file, key, sizeof key);
				fprintf(note, "%s\n", key);
				fclose(note);
			}
		}
		/* The last populated field determines the length. MP4 and the
		 * second card can both be present in the same request. */
		if (lib[0])           snprintf(more, sizeof more, "\t%s\t%s\t%s\t%s", music, pm_ports, headset, lib);
		else if (headset[0])  snprintf(more, sizeof more, "\t%s\t%s\t%s", music, pm_ports, headset);
		else if (pm_ports[0]) snprintf(more, sizeof more, "\t%s\t%s", music, pm_ports);
		else if (keep)        snprintf(more, sizeof more, "\t%s", music);
		if (run)
			ok = f && fprintf(f, "%s/%s\t%s\t%s\t%s%s\n", P_CARD, core + strlen(RUN_PREFIX), path,
			                  port_menu_for(core) ? s->tag : "", dmode, more) > 0;
		else
			ok = f && fprintf(f, "%s\t\t%s\t%s%s\n", path, port_menu_for(core) ? s->tag : "", dmode, more) > 0;
	}
	if (f && fclose(f) != 0) ok = false;
	stq_stand_back();
	if (!ok || rename(plat_flag(PORT_REQUEST ".tmp"), plat_flag(PORT_REQUEST)) != 0) {
		fprintf(stderr, "port: couldn't write %s\n", PORT_REQUEST);
		unlink(plat_flag(PORT_REQUEST ".tmp"));
		port_saves_unhand();
		if (listed) playing_clear();
		if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
		unstarted(TOAST_FAILED, s->name, T(S_LAUNCH_COULDNT_START));
		return;
	}
	/* A's answer, now that the port will start, and before remember_place
	 * waits on the card. */
	if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_ACCEPT);
	albmend_stop();                           /* the card is the game's; the home goes on with it */
	album_count_stop();
	bgm_hold(BGM_HOLD_GAME, true);              /* faded under the loading screen */
	fprintf(stderr, "port: %s\n", path);
	/* Its play time, which launch.sh closes as it ends (stats.h, "a program
	 * of its own"): the game on Recents, its time on Played. Not PortMaster
	 * itself, which installs games and is none; Splore is where its carts
	 * are played, so it is */
	if (strcmp(s->core, PORT_CORE) || strcasecmp(file, PM_SCRIPT)) {
		if (!stats_hand_over(s->tag, file, plat_flag(STATS_PORT_NOTE), (long)time(NULL), stats_mono_ms()))
			fprintf(stderr, "port: couldn't write %s; this play is not timed\n", STATS_PORT_NOTE);
	}
	/* The shelf comes back on this game, and an audiobook keeps its place. */
	remember_place(a);
	{
		FILE *r = fopen(plat_flag(PORT_RETURN), "w");
		if (r) fclose(r);
	}
	book_keep(true);
	/* A shared port hands MP4 to its follower. Even an empty queue
	 * identifies a menu that can start music. Roll back on failure. */
	unlink(plat_flag(MP4HAND_PATH));
	if (port_keeps_mp4(core)) {
		if (!mp4_hand_save()) { output_refused(a, PORT_REQUEST, s->name, listed); return; }
	} else resume_clear();
	/* POWER follows whether MP4 plays, as does the older PICO-8 cut. */
	port_quiet_hand(port_keeps_mp4(core));
	port_back_screen(a, true);
	anim_launch(a);
	/* A share goes on into the port where portkeys is there to hold it and to
	 * show that the screen is shared; else the loading page says that it
	 * stopped */
	screenshare_leave(SCREENSHARE_WAY_PORT);
	port_loading_screen(a, s);
	/* The port's own libraries that cannot load here, for which launch.sh lets
	 * the system's stand in (src/portown.h). Looked for only now, after A's
	 * sound and with the loading page up: a port with hundreds of libraries on
	 * a slow card takes seconds. launch.sh reads the list once this process is
	 * gone; without one the port starts as it is. None for a port with save
	 * states: no state of one with a library covered was ever saved and
	 * loaded */
	if (!listed && strncmp(core, RUN_PREFIX, strlen(RUN_PREFIX))) {
		const long long from = stats_mono_ms();
		char dir[LIB_PATH * 2];
		int own;

		snprintf(dir, sizeof dir, "%s/%s", roms, folder);
		own = portown_write(plat_flag(PORTOWN_LIST), dir, file);
		if (own < 0) fprintf(stderr, "port: couldn't write %s\n", PORTOWN_LIST);
		else fprintf(stderr, "port: its own libraries read in %lld ms, %d cannot load here\n", stats_mono_ms() - from, own);
	}
	/* What px2-open's status says while no launcher runs to say it, with
	 * launch.sh's process for its quit (src/ctl.h) */
	start_parent_wait();
	usbport_keep_again();
	ctl_port_write(ctl_dir(), (int)start_parent(), (long)time(NULL), path);
	handover_notices();
	/* Your PICO-8's hotkeys and buttons (src/portmenu.h, src/p8pad.h): what
	 * portkeys and PICO-8.sh are handed, and "Screenshot saved" with room
	 * for the shot, in both themes, as Diatom's pop-up has it (on_hotkey) */
	unlink(plat_flag(PORT_KEYS_FILE));
	unlink(plat_flag(P8_PAD_FILE));
	/* ...and its in-game menu opening on Game, on Continue, at its first
	 * MENU, as a game's does after launch's gm_mem_reset */
	unlink(plat_flag(PORT_MENU_MEM));
	{
		char shots[CFG_STR * 4], name[LIB_NAME], folder[CFG_STR * 2];
		const sysview *v = &a->view[a->sys_cursor];
		const bool p8 = !strcmp(core, P8_CORE) && port_hotkeys(s->tag);
		const char *in = s->folder;
		size_t i;

		/* Where MENU's screenshot goes over any port (src/menukeys.h, the
		 * one Screenshot), the game by the name its shelf shows, as a
		 * Diatom game's shot is; Splore and PICO-8's own start are
		 * PICO-8's */
		snprintf(name, sizeof name, "%s", p8 ? "PICO-8" : s->folder);
		if (!splore_file(file) && v->list.count > 0 && !strcmp(sv_game(v, v->cursor)->file, file)) {
			snprintf(name, sizeof name, "%s", sv_game(v, v->cursor)->name);
			in = game_system_folder(s, sv_game(v, v->cursor));
		}
		for (i = 0; name[i]; i++)
			if (name[i] == '/' || name[i] == '\t' || name[i] == '\\') name[i] = '-';
		snprintf(folder, sizeof folder, "Screenshots/%s", in);
		snprintf(shots, sizeof shots, "%s/%s/%s", P_CARD, folder, name);
		if (p8) {
			p8_keys_save(s, file, shots);
			p8_pad_save(s, file);
		} else {
			port_shots_save(shots);
		}
		{
			const notice shot = { .head = T(S_HOTKEYS_SHOT_SAVED), .body = folder, .slot = true };

			notice_render(&shot, plat_flag(PORT_SHOT_LIGHT), DS_LIGHT);
			notice_render(&shot, plat_flag(PORT_SHOT_DARK), DS_DARK);
		}
		record_words_port(a->r);
		/* MENU's lock over it needs nothing rendered now: portkeys starts
		 * the launcher for it, and the lock is this one's (port_lock) */
	}
	/* Your PICO-8: the PICO-8 shelf's Shader, Strength and Border, for the
	 * library its script loads before SDL (src/p8fx.h), Off and no border
	 * written too, so what is drawn is never an earlier start's */
	if (!strcmp(core, P8_CORE)) p8fx_send(a, (int)(s - a->sys.systems));
	if (port_keeps_mp4(core) ? !aout_port_handoff() : !aout_port_release()) {
		output_refused(a, PORT_REQUEST, s->name, listed);
		return;
	}
	/* The share into portkeys's hands, or a sender that has not ended yet
	 * ended: none outlives the launcher with nobody to hold it */
	screenshare_leave_finish();
	a->running = false;
}

/* An app from the Apps shelf (docs/apps.md), handed to launch.sh as a port
 * is: the launcher names it in APP_REQUEST and exits, and launch.sh's
 * run_app starts it in its box (tools/zyapp.c, tools/zyrun.c) with portkeys
 * beside it, then starts the launcher again. The request is one line, a tab
 * between its two fields: the app's id, which is its folder under Apps, and
 * the Display word a port's request has fourth (NULL for the first mode's).
 * The id is held to its rule here (src/zypack.h), before it is written, and
 * again by launch.sh and by zyapp before either makes a path of it.
 *
 * What a port's hand-over leaves for portkeys, this one leaves too: its two
 * notices, where MENU's screenshot goes (Screenshots/Apps/<id>), and no
 * hotkeys, no pad and no menu place of a program before it. And its play
 * time, which launch.sh closes as it ends (src/stats.h, "a program of its
 * own"): the app on Recents, its time on Played, under the Apps shelf's tag
 * and its id.
 *
 * Started from a shelf with the cursor on it (A on the Apps shelf, or on
 * Recents), it has a port's loading screen (DESIGN.md 11.11), its icon
 * where a port has its cover, and the shelf comes back on it (PORT_RETURN).
 * Started any other way (the control channel, before any screen lists it)
 * it has no still, and none of an earlier program's either. False, said,
 * when nothing was handed over.
 *
 * And what the player set, for the app's own drawing (src/appenv.h): the
 * theme as it is now, the language, the clock's form, UI Sounds' voice, the
 * motor's level, the battery icon and the handheld's facts, in one small
 * file zyapp turns into the app's environment. The second card too, when
 * one is in and its games are used: only that card is ever put in an app's
 * box, and only for an app with the card permission (src/zyrun.h, "A card
 * in the box"). */
#define APP_REQUEST "/tmp/zyperos_app"

static bool app_env_there(const char *path)
{
	return access(path, R_OK) == 0;
}

/* The file written whole, before the request that names the app: no start
 * finds half of it, or an app before's. False, said, where it is not
 * written; the app then starts with the library's own defaults, and the
 * file of an app before is gone all the same. */
static bool app_env_write(void)
{
	const look *l = look_now();
	const int th = theme_index() == DS_DARK ? DS_DARK : DS_LIGHT, voice = uisound_setting();
	char text[1024];
	card2_state c2;
	appenv e = {
		.device = plat_profile()->id,
		.no_video = !plat_plays_video(),
		.dark = th == DS_DARK,
		.tone = DS_TONE_ID[th][l->tone[th] >= 0 && l->tone[th] < DS_TONES ? l->tone[th] : 0],
		.accent = DS_ACCENT_ID[l->accent >= 0 && l->accent < DS_ACCENTS ? l->accent : 0],
		.lang = lang_code(i18n_lang()),
		.voice = voice >= 0 && voice < UIS_OFF ? uisound_setting_id(voice) : NULL,
		.sound_level = 100,
		.clock24 = g_clock24,
		.zone = getenv("TZ"),
		.rumble_pct = rumble_level_pct(rumble_menu()),
		.battery_icon = BATT_IDS[g_batt_mode >= 0 && g_batt_mode < BATT_MODES ? g_batt_mode : BATT_PCT],
		.there = app_env_there,
	};

	if (card2_read(card2_state_path(), &c2) && c2.state == CARD2_MOUNTED && c2.serial[0] &&
	    card2_use(db_dev(), c2.serial) == CARD2_USE_ON)
		e.card2 = c2.serial;
	if (appenv_text(&e, text, sizeof text) && write_whole(plat_flag(APPENV_FILE), text)) return true;
	unlink(plat_flag(APPENV_FILE));
	fprintf(stderr, "app: couldn't write %s; it starts with the library's own look\n", APPENV_FILE);
	return false;
}

bool launch_app(app *a, const char *id, const char *display)
{
	char path[LIB_PATH], shots[CFG_STR * 4];
	const char *d = display && *display ? display : DMODES[0].name;
	const sysview *v = a->sys.count > 0 ? &a->view[a->sys_cursor] : NULL;
	const system_cfg *shelf = NULL;
	const char *c;
	bool ok;
	FILE *f;
	const bool keep = app_keeps_mp4();

	/* The cursor is on this app, on a shelf */
	if (!apps_has()) return false;
	if (v && a->screen == SCREEN_GAMES && v->cursor >= 0 && v->cursor < v->list.count && id &&
	    !strcmp(sv_game(v, v->cursor)->file, id) &&
	    is_apps(&a->sys.systems[shelf_owner(a, a->sys_cursor, v->cursor)]))
		shelf = &a->sys.systems[shelf_owner(a, a->sys_cursor, v->cursor)];

	for (c = d; (*c >= 'a' && *c <= 'z') || *c == '-'; c++) ;
	if (!zypack_id_ok(id) || *c) {
		fprintf(stderr, "app: \"%s\" is no app's id, or \"%s\" no Display word; nothing started\n",
		        id ? id : "", d);
		return false;
	}
	app_env_write();
	/* Written whole, then renamed into place, as a port's request is */
	f = fopen(plat_flag(APP_REQUEST ".tmp"), "w");
	ok = f && fprintf(f, keep ? "%s\t%s\t" PORT_KEEPS_MP4 "\n" : "%s\t%s\n", id, d) > 0;
	if (f && fclose(f) != 0) ok = false;
	stq_stand_back();
	if (!ok || rename(plat_flag(APP_REQUEST ".tmp"), plat_flag(APP_REQUEST)) != 0) {
		fprintf(stderr, "app: couldn't write %s\n", APP_REQUEST);
		unlink(plat_flag(APP_REQUEST ".tmp"));
		if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
		unstarted(TOAST_FAILED, id, T(S_LAUNCH_COULDNT_START));
		return false;
	}
	if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_ACCEPT);
	albmend_stop();
	album_count_stop();
	bgm_hold(BGM_HOLD_GAME, true);
	snprintf(path, sizeof path, "%s/Apps/%s", P_CARD, id);
	fprintf(stderr, "app: %s\n", path);
	/* What px2-open's status says while no launcher runs to say it, with
	 * launch.sh's process for its quit (src/ctl.h) */
	start_parent_wait();
	usbport_keep_again();
	ctl_port_write(ctl_dir(), (int)start_parent(), (long)time(NULL), path);
	if (!stats_hand_over(APPS_TAG, id, plat_flag(STATS_PORT_NOTE), (long)time(NULL), stats_mono_ms()))
		fprintf(stderr, "app: couldn't write %s; this play is not timed\n", STATS_PORT_NOTE);
	remember_place(a);
	if (shelf) {
		FILE *r = fopen(plat_flag(PORT_RETURN), "w");

		if (r) fclose(r);
	}
	book_keep(true);
	/* MP4's queue to its follower, as for a port that keeps it; with the
	 * app alone on the sound card launch.sh stops MP4 */
	unlink(plat_flag(MP4HAND_PATH));
	if (keep) {
		if (!mp4_hand_save()) return output_refused(a, APP_REQUEST, id, false);
	} else resume_clear();
	port_quiet_hand(keep);
	/* A share goes on into the app, as into a port; portkeys hides the app
	 * from it (port_seen) */
	port_back_screen(a, shelf != NULL);
	if (shelf) anim_launch(a);
	screenshare_leave(SCREENSHARE_WAY_PORT);
	if (shelf) {
		port_loading_screen(a, shelf);
	} else {
		port_loading_none();
	}
	handover_notices();
	unlink(plat_flag(PORT_KEYS_FILE));
	unlink(plat_flag(P8_PAD_FILE));
	unlink(plat_flag(PORT_MENU_MEM));
	snprintf(shots, sizeof shots, "%s/Screenshots/Apps/%s", P_CARD, id);
	port_shots_save(shots);
	{
		const notice shot = { .head = T(S_HOTKEYS_SHOT_SAVED), .body = "Screenshots/Apps", .slot = true };

		notice_render(&shot, plat_flag(PORT_SHOT_LIGHT), DS_LIGHT);
		notice_render(&shot, plat_flag(PORT_SHOT_DARK), DS_DARK);
	}
	record_words_port(a->r);
	if (keep ? !aout_port_handoff() : !aout_port_release()) return output_refused(a, APP_REQUEST, id, false);
	screenshare_leave_finish();
	a->running = false;
	return true;
}

/* ---------- Your PICO-8 and Splore (src/pico8.h, DESIGN.md 11.55) -------- */

/* The page A opens on Splore while your PICO-8 is not on the card: what it
 * is, whose it is, how to add it. Back is its one key: nothing here can
 * bring PICO-8, which is Lexaloffle's to sell. */
static void p8_page_screen(app *a)
{
	char notes[P8_NOTES][P8_NOTE_LEN], path[LIB_PATH * 2];
	const char *np[P8_NOTES];
	SDL_Texture *icon;
	su_page p;
	int nnotes, i;

	snprintf(path, sizeof path, "%s/%s", P_ROOT, P8_ICON);
	icon = access(path, R_OK) == 0 ? IMG_LoadTexture(a->r, path) : NULL;
	p8_page_build(&p, notes, &nnotes);
	for (i = 0; i < P8_NOTES; i++) np[i] = notes[i];
	while (!want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		page_select(a, NULL);
		levels_keys(&a->in, BOOST_HIDE);
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (a->in.pressed[IN_ACCEPT] && update_page_key(&p, "A") == SUA_NONE)
			uisound_play(DS_SOUND_DENY);
		if (g_menu_closing) break;          /* the sheet wants the shelf (sheet_shelf) */
		tick_tint(a);
		tick_theme(a);
		update_page_draw(a, T(S_PICO8_PAGE_TITLE), &p, np, nnotes, icon);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	if (icon) SDL_DestroyTexture(icon);
}

bool g_p8_shot;

/* The page as a host shot draws it (src/shots.c) */
void p8_page_shot(app *a)
{
	char notes[P8_NOTES][P8_NOTE_LEN], path[LIB_PATH * 2];
	const char *np[P8_NOTES];
	SDL_Texture *icon;
	su_page p;
	int nnotes, i;

	snprintf(path, sizeof path, "%s/%s", P_ROOT, P8_ICON);
	icon = access(path, R_OK) == 0 ? IMG_LoadTexture(a->r, path) : NULL;
	p8_page_build(&p, notes, &nnotes);
	for (i = 0; i < P8_NOTES; i++) np[i] = notes[i];
	update_page_draw(a, T(S_PICO8_PAGE_TITLE), &p, np, nnotes, icon);
	if (icon) SDL_DestroyTexture(icon);
}

int g_p8_said_shot = -1;

/* What your PICO-8 says over the shelf, as a host shot draws it
 * (src/shots.c, --pico8-said K): 0 to 3 a zip copied by hand, taken (with
 * its version and without) or not (a zip of another PICO-8, one that could
 * not be taken), in p8_take_message's words under the heading main.c gives
 * them; 4 Splore with no network joined; 5 Delete Game on Splore; 6 the
 * question Splore asks with no network, as confirm_ask hands it to
 * confirm_rows_pick, Turn On Wi-Fi focused */
static void splore_no_network(void)
{
	hometoast_sentences(TOASTART_WIFI_0, TOAST_WARNING, T(S_PICO8_NO_NETWORK), true);
}

void p8_say(p8_take how, const char *said)
{
	hometoast_sentences(TOASTART_CARD, how == P8_TAKE_DONE ? TOAST_DONE : TOAST_FAILED, said, false);
}

void p8_said_shot(app *a, int k)
{
	static const p8_take TAKES[] = { P8_TAKE_DONE, P8_TAKE_DONE, P8_TAKE_NOT_RASPI, P8_TAKE_FAILED };
	static const char *const ZIPS[] = { NULL, NULL, "pico-8_0.2.7_windows.zip", "pico-8_0.2.7_raspi.zip" };
	char said[256];

	if (k >= 0 && k < 4) {
		p8_take_message(TAKES[k], k == 0 ? "0.2.7" : NULL, ZIPS[k], said, sizeof said);
		p8_say(TAKES[k], said);
	} else if (k == 4) {
		splore_no_network();
	} else if (k == 5) {
		hometoast_sentences(TOASTART_CARD, TOAST_PLAIN, T(S_PICO8_SPLORE_STAYS), true);
	} else if (k == 6) {
		draw_shelf(a);
		ui_scrim(a->r, 0);
		confirm_preview(a, CQ_SPLORE_WIFI, T(S_PICO8_WIFI_BODY));
	}
}

/* Wi-Fi on and its saved network joined, for Splore (menu_runner.c's
 * wifi_join_saved) */
static bool splore_join(app *a)
{
	return wifi_join_saved(a);
}

/* A on Splore's entry: the page while your PICO-8 is not on the card; with
 * no way out to the internet and a radio to turn on, the question first
 * (Turn On Wi-Fi, Open Offline: my pick); then Splore, on your PICO-8
 * (its script's -splore, for the entry's file) */
static void splore_open(app *a, const system_cfg *s, const char *file)
{
	if (!p8_on_card(s)) {
		if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_ACCEPT);
		fprintf(stderr, "splore: your PICO-8 is not on the card: its page\n");
		p8_page_screen(a);
		return;
	}
	if (!net_internet(NULL) && plat_has_wifi()) {
		int r = confirm_ask_ex(a, CQ_SPLORE_WIFI, T(S_PICO8_WIFI_BODY), NULL, NULL, NULL);

		if (r == 0) return;
		if (r == 1 && !splore_join(a)) {
			fprintf(stderr, "splore: no Wi-Fi network joined\n");
			splore_no_network();
			return;
		}
	}
	launch_port_core(a, s, file, P8_CORE, P_ROMS, s->folder);
}

/* ---------- Install PortMaster (src/pminstall.h, DESIGN.md 11.32) --------
 *
 * The Ports shelf's PortMaster while it is not on the card: System Update's
 * page with its own words. Install starts res/portmaster/pm-install.py on
 * its own (it outlives this screen: B leaves it working, as System Update's
 * download goes on), and the page draws the status file it writes. */

#define PM_PYTHON "/usr/bin/python3"

static void pm_status_path(char *out, size_t n)
{
	const char *e = getenv("ZYPEROS_PM_STATUS");   /* a host shot's status file */

	snprintf(out, n, "%s", e && *e ? e : PM_STATUS_DIR "/status");
}

/* The installer holds its lock, beside the status file, while it runs. The
 * one of a port's zip holds it too, and is not this page's to follow */
static bool pm_locked(void)
{
	char p[LIB_PATH], *slash;
	bool busy;
	int fd;

	pm_status_path(p, sizeof p);
	if (!(slash = strrchr(p, '/'))) return false;
	snprintf(slash + 1, sizeof p - (size_t)(slash + 1 - p), "lock");
	if ((fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) return false;
	busy = flock(fd, LOCK_SH | LOCK_NB) != 0;
	close(fd);
	return busy && !portzip_busy();
}

/* A way out to the internet: Wi-Fi, or a default route on another link
 * (a phone's tethering, QEMU's network, a wired adapter): net_internet. A
 * computer on the USB cable gives no route out, so File Transfer's link is
 * not one. */
static bool pm_network(void)
{
	return net_internet(NULL);
}

/* PortMaster's own release file in the Ports folder's PM_OFFLINE_DIR (ZyperOS
 * Installer's "PortMaster for use without Wi-Fi", or File Transfer): Install
 * takes it, with no network (pm-install.py looks for the same names) */
static bool pm_offline_file(const char *folder)
{
	static const char *const NAMES[] = { PM_OFFLINE_FILES };
	char p[LIB_PATH * 2];
	struct stat st;
	size_t i;

	for (i = 0; i < sizeof NAMES / sizeof *NAMES; i++) {
		snprintf(p, sizeof p, "%s/%s/%s/%s", P_ROMS, folder, PM_OFFLINE_DIR, NAMES[i]);
		if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) return true;
	}
	return false;
}

static pm_view g_pm;
static unsigned g_pm_read_at, g_pm_started;
/* The page's errand, kept beside the view it reads again: a reinstall
 * (pm_install_screen's `repair`), A pressed on it this visit, and the error
 * PortMaster closed with when that is why it opened */
static bool g_pm_repair, g_pm_asked, g_pm_crashed;
static char g_pm_failed[PM_WHY];
/* The port whose A opened the page (port_needs_pm), "" for none */
static char g_pm_needs[LIB_NAME];
/* --portmaster [running,nonet,nopython,installed]: a host shot's view, the
 * status from ZYPEROS_PM_STATUS; -1 none */
int g_pm_shot = -1;
/* The version of the PortMaster in a Ports folder, "" when it has none */
static void pm_have(const char *folder, char *out, size_t n)
{
	char p[LIB_PATH];

	snprintf(p, sizeof p, "%s/%s/%s/version", P_ROMS, folder, PM_FOLDER);
	up_first_line(p, out, n);
	if (strlen(out) > 31 || strchr(out, ' ')) out[0] = 0;
}

/* Everything the page shows, read again at most four times a second: the
 * page asks every frame */
/* The installer at work, for Auto Off (long_task_busy, from every screen and
 * from a game): its lock, looked at twice a second at most, since the
 * question comes with every frame of every loop and the lock is a file */
bool pm_installing(void)
{
	static unsigned at;
	static bool busy;
	unsigned t = plat_now_ms();

	if (!at || t - at >= 500) {
		at = t ? t : 1;
		/* Python takes a moment to start and take its lock: a run just
		 * begun counts, as the page counts it (pm_view_read) */
		busy = pm_locked() || portzip_busy() || (g_pm_started && t - g_pm_started < 5000);
	}
	return busy;
}

const pm_view *pm_view_read(const system_cfg *s, bool now)
{
	unsigned t = plat_now_ms();
	char p[LIB_PATH], text[512] = "";

	if (!now && g_pm_read_at && t - g_pm_read_at < 250) return &g_pm;
	g_pm_read_at = t ? t : 1;
	memset(&g_pm, 0, sizeof g_pm);
	pm_status_path(p, sizeof p);
	up_read(p, text, sizeof text);
	pm_status_parse(text, &g_pm.st);
	g_pm.repair = g_pm_repair;
	g_pm.asked = g_pm_asked;
	g_pm.crashed = g_pm_crashed;
	snprintf(g_pm.failed, sizeof g_pm.failed, "%s", g_pm_failed);
	g_pm.needs = g_pm_needs[0] ? g_pm_needs : NULL;
	if (g_pm_shot >= 0) {
		const char *why = getenv("ZYPEROS_PM_WHY");

		g_pm.running = g_pm_shot & PM_SHOT_RUNNING;
		g_pm.network = !(g_pm_shot & PM_SHOT_NONET);
		g_pm.python = !(g_pm_shot & PM_SHOT_NOPYTHON);
		g_pm.installed = g_pm_shot & PM_SHOT_INSTALLED;
		g_pm.offline = g_pm_shot & PM_SHOT_CARD;
		g_pm.repair = g_pm_shot & (PM_SHOT_REPAIR | PM_SHOT_FAILED);
		g_pm.asked = g_pm.repair && (g_pm.running || g_pm.st.reinstall);
		g_pm.crashed = g_pm_shot & PM_SHOT_FAILED;
		if (g_pm.crashed)
			snprintf(g_pm.failed, sizeof g_pm.failed, "%s",
			         why ? why : "ModuleNotFoundError: No module named 'sdl2'");
		snprintf(g_pm.have, sizeof g_pm.have, "%s", "2026.11.12-1059");
		if (g_pm_shot & PM_SHOT_NEEDS) {
			g_pm.needs = getenv("ZYPEROS_PM_NEEDS");
			if (!g_pm.needs) g_pm.needs = "Star Farm";
		}
		return &g_pm;
	}
	pm_have(s->folder, g_pm.have, sizeof g_pm.have);
	/* Python takes a moment to start and take its lock: a run just begun
	 * is running until it says it is done or failed */
	g_pm.running = pm_locked() ||
	               (g_pm_started && t - g_pm_started < 5000 &&
	                g_pm.st.state != PM_DONE && g_pm.st.state != PM_ERROR);
	g_pm.network = pm_network();
	g_pm.offline = pm_offline_file(s->folder);
	g_pm.python = access(PM_PYTHON, X_OK) == 0;
	g_pm.installed = pm_on_card(s->folder);
	return &g_pm;
}

static void pm_spawn(const system_cfg *s, bool reinstall)
{
	char script[LIB_PATH], ports[LIB_PATH], status[LIB_PATH];
	char *argv[] = { (char *)PM_PYTHON, (char *)"-I", script, (char *)"--ports", ports,
	                 (char *)"--status", status, reinstall ? (char *)"--reinstall" : NULL, NULL };
	FILE *f;

	snprintf(script, sizeof script, "%s/%s", P_ROOT, PM_INSTALLER);
	snprintf(ports, sizeof ports, "%s/%s", P_ROMS, s->folder);
	pm_status_path(status, sizeof status);
	/* The last run's word is not this one's: the page says it is looking
	 * from the press on, until the installer writes its own */
	mkdir(PM_STATUS_DIR, 0755);
	if ((f = fopen(status, "w"))) {
		fputs(reinstall ? "state checking\nkind reinstall\n" : "state checking\n", f);
		fclose(f);
	}
	fprintf(stderr, "portmaster: %s into %s\n", reinstall ? "reinstalling" : "installing", ports);
	plat_spawn_detached(argv, NULL, P_ROOT);
	g_pm_started = plat_now_ms();
	if (!g_pm_started) g_pm_started = 1;
	g_pm_read_at = 0;
}

/* PortMaster's icon for its page, or NULL (Zyper, then) */
SDL_Texture *pm_icon_tex(app *a)
{
	char path[LIB_PATH * 2];

	return pm_icon_path(path, sizeof path) ? IMG_LoadTexture(a->r, path) : NULL;
}

static void pm_install_loop(app *a, const system_cfg *s, SDL_Texture *icon)
{
	char notes[PM_NOTES][120];
	bool had = pm_view_read(s, true)->installed;

	while (!want_quit && a->running) {
		const pm_view *v = pm_view_read(s, false);
		su_action act = SUA_NONE;
		su_page p;
		int nnotes;

		/* A reinstall seen at work is this page's to follow to its end,
		 * started here or before the page opened */
		if (g_pm_repair && v->running) g_pm_asked = true;
		pm_page_build(v, &p, notes, &nnotes);
		/* Installed while the page is up: the shelf's A says Play now */
		if (v->installed && !had) {
			had = true;
			pm_offer_refresh(a);
		}
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; return; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); return; }
		page_select(a, NULL);
		levels_keys(&a->in, BOOST_HIDE);
		if (a->in.pressed[IN_ACCEPT]) act = update_page_key(&p, "A");
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (a->in.pressed[IN_ACCEPT] && act == SUA_NONE) uisound_play(DS_SOUND_DENY);
		switch (act) {
		case SUA_DOWNLOAD:
			if (portzip_refuses(NULL)) break;
			uisound_play(DS_SOUND_ACCEPT);
			pm_spawn(s, g_pm_repair);
			g_pm_asked = true;
			break;
		case SUA_OPEN:
			/* PortMaster, run as any port is: the launcher exits for it */
			pm_offer_refresh(a);
			launch_port(a, s, PM_SCRIPT);
			return;
		case SUA_BACK:
			uisound_play(DS_SOUND_BACK);
			pm_offer_refresh(a);
			return;
		default:
			break;
		}

		if (g_menu_closing) break;          /* the sheet wants the shelf (sheet_shelf) */
		tick_tint(a);
		tick_theme(a);
		{
			const char *np[PM_NOTES];
			int i;

			for (i = 0; i < PM_NOTES; i++) np[i] = notes[i];
			update_page_draw(a, T(g_pm_repair ? S_PORTMASTER_REINSTALL_TITLE : S_PORTMASTER_TITLE),
			                 &p, np, nnotes, icon);
		}
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	pm_offer_refresh(a);
}

/* The page: Install PortMaster, or with `repair` Reinstall PortMaster, the
 * error it closed with in `failed` when `crashed` (pm_after_run) */
void pm_install_screen(app *a, const system_cfg *s, bool repair, const char *failed,
                       bool crashed)
{
	SDL_Texture *icon = pm_icon_tex(a);

	g_pm_repair = repair;
	g_pm_asked = false;
	g_pm_crashed = repair && crashed;
	snprintf(g_pm_failed, sizeof g_pm_failed, "%s", failed ? failed : "");
	g_pm_read_at = 0;
	pm_install_loop(a, s, icon);
	g_pm_repair = g_pm_asked = g_pm_crashed = false;
	g_pm_failed[0] = 0;
	g_pm_read_at = 0;
	if (icon) SDL_DestroyTexture(icon);
}

/* The start of a port's script, enough of it for what it sources */
#define PORT_SCRIPT_READ (64 * 1024)

/* A on a port that runs on PortMaster while PortMaster is not on the card:
 * its script would end at its first line, control.txt, with nothing said
 * (Board #241). PortMaster's page opens instead and says which port needs
 * it. PortMaster is the system card's, whichever card the port is on: a
 * folder of it another system left on the second card is not looked at. The
 * script is in `dir`. False when it can start: PortMaster is there, or the
 * script never asks for it. */
static bool port_needs_pm(app *a, const system_cfg *s, const char *dir, const game_entry *g)
{
	char path[LIB_PATH * 2], *text;
	bool needs;
	size_t n;
	FILE *f;

	if (strcmp(s->core, PORT_CORE) || !strcasecmp(g->file, PM_SCRIPT) ||
	    !pm_can_install() || pm_runs_ports(s->folder))
		return false;
	snprintf(path, sizeof path, "%s/%s", dir, g->file);
	if (!(f = card2io_fopen(path, "rb"))) return false;
	if (!(text = malloc(PORT_SCRIPT_READ + 1))) {
		fclose(f);
		return false;
	}
	n = fread(text, 1, PORT_SCRIPT_READ, f);
	fclose(f);
	text[n] = 0;
	needs = pd_on_portmaster(text);
	free(text);
	if (!needs) return false;
	fprintf(stderr, "launch: %s refused: %s needs PortMaster, which is not on the card\n", s->name, g->file);
	if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
	snprintf(g_pm_needs, sizeof g_pm_needs, "%s", g->title);
	pm_install_screen(a, s, false, NULL, false);
	g_pm_needs[0] = 0;
	return true;
}

/* The last `n` bytes of a file at most, from a line's start, into a buffer
 * of n + 1; false when it cannot be read */
static bool pm_read_tail(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "r");
	long size;
	size_t got;
	char *nl;

	buf[0] = 0;
	if (!f) return false;
	if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > (long)n)
		fseek(f, size - (long)n, SEEK_SET);
	else
		fseek(f, 0, SEEK_SET);
	got = fread(buf, 1, n, f);
	fclose(f);
	buf[got] = 0;
	/* Cut into the middle of a line: from the next one */
	if (got == n && (nl = strchr(buf, '\n'))) memmove(buf, nl + 1, strlen(nl + 1) + 1);
	return true;
}

/* How long a PortMaster that left no word in its log may have run for it
 * still to be one that never started: its launcher script truncates the log
 * as one of its first steps */
#define PM_QUIET_START_S 20

/* Back from PortMaster (launch.sh's PM_RAN): when it closed with an error,
 * its page says so, with the line of its log that says how, and offers
 * Reinstall PortMaster, before the shelf (DESIGN.md 11.33). Before this a
 * PortMaster that could not start fell back to the shelf with nothing said,
 * every time it was opened. */
void pm_after_run(app *a)
{
	static char tail[32 * 1024 + 1];
	char ran[96], log[LIB_PATH * 2], why[PM_WHY] = "";
	long long start = 0, end = 0;
	const system_cfg *s = NULL;
	struct stat st;
	bool crashed;
	int rc = 0, i;

	if (!up_read(PM_RAN, ran, sizeof ran)) return;
	unlink(PM_RAN);
	if (sscanf(ran, "%lld %lld %d", &start, &end, &rc) < 2) return;
	for (i = 0; i < sys_kept(a) && !s; i++)        /* Ports off the home too */
		if (!strcmp(a->sys.systems[i].core, PORT_CORE) && pm_on_card(a->sys.systems[i].folder))
			s = &a->sys.systems[i];
	if (!s) return;
	snprintf(log, sizeof log, "%s/%s/%s/%s", P_ROMS, s->folder, PM_FOLDER, PM_LOG);
	if (stat(log, &st) != 0 || (long long)st.st_mtime + 2 < start)
		/* Its log not written this run: the script stopped before it */
		crashed = end - start < PM_QUIET_START_S;
	else
		crashed = pm_read_tail(log, tail, sizeof tail - 1) && pm_failure(tail, why, sizeof why);
	if (!crashed) return;
	fprintf(stderr, "portmaster: closed with an error after %llds (status %d): %s\n",
	        end - start, rc, why[0] ? why : "nothing in its log");
	pm_install_screen(a, s, true, why, true);
}

/* Back from a port (launch.sh's PORT_RAN): one that closed as it started,
 * for a cause its run left in the log, says so over the shelf it came back
 * to, the port's name on the panel (DESIGN.md 11.33). Close, or Report a Bug
 * where a report can lead to a repair. Before this the shelf came back with
 * nothing said. */
void port_after_run(app *a)
{
	sysview *v = &a->view[a->sys_cursor];
	char log[600], libs[LIB_PATH * 2], name[64], title[LIB_NAME], text[512], *dot;
	const char *file;
	usbpower_guard guard;
	port_ran ran;
	struct statvfs card;
	long long room = -1;
	cq_id q;
	int r, i;

	{
		/* The start that went back into a port by itself after a power-off,
		 * and could not load its state: nothing ran, and A tries it again */
		ps_code code;

		if (port_saves_back_failed(&code)) {
			unlink(plat_flag(PORT_RAN));
			if (a->screen != SCREEN_GAMES || v->cursor < 0 || v->cursor >= v->list.count) return;
			hometoast_about(TOASTART_FLOPPY, TOAST_FAILED, sv_game(v, v->cursor)->title, port_saves_why(code, false), false);
			return;
		}
	}
	if (!port_ran_read(plat_flag(PORT_RAN), &ran)) return;
	unlink(plat_flag(PORT_RAN));
	/* MENU+START went to the home: he left it, whatever it said */
	if (a->screen != SCREEN_GAMES) return;
	file = strrchr(ran.path, '/') + 1;
	if (!strcasecmp(file, PM_SCRIPT)) return;
	snprintf(log, sizeof log, "%s/logs/zyperos.log", P_USERDATA);
	libs[0] = 0;
	for (i = 0; i < sys_kept(a) && !libs[0]; i++)
		if (!strcmp(a->sys.systems[i].core, PORT_CORE) && pm_on_card(a->sys.systems[i].folder))
			snprintf(libs, sizeof libs, "%s/%s/%s/libs", P_ROMS, a->sys.systems[i].folder, PM_FOLDER);
	if (statvfs(P_CARD, &card) == 0) room = (long long)card.f_bavail * (long long)card.f_frsize;
	q = port_closed_why(&ran, log, libs, room, name, sizeof name);
	if (q == CQ_COUNT) {
		if (name[0]) fprintf(stderr, "launch: %s closed after %ld s: no runtime %s\n", file, ran.seconds, name);
		return;
	}
	fprintf(stderr, "launch: %s closed after %ld s (status %d): %s %s\n",
	        file, ran.seconds, ran.status, cq_of(q)->name, name);
	/* Its name as the shelf it is on has it, else its script's */
	snprintf(title, sizeof title, "%s", file);
	if ((dot = strrchr(title, '.')) && !strcasecmp(dot, ".sh")) *dot = 0;
	if (v->cursor >= 0 && v->cursor < v->list.count) {
		const game_entry *g = sv_game(v, v->cursor);
		const char *base = strrchr(g->file, '/');

		if (!strcmp(base ? base + 1 : g->file, file) && g->title[0]) snprintf(title, sizeof title, "%s", g->title);
	}
	confirm_name(a, title);
	cq_text(q, text, sizeof text, name);
	/* It comes by itself: a button still held from the port answers nothing */
	ask_guard_start(a, &guard);
	r = confirm_ask_ex(a, q, text, NULL, NULL, &guard);
	g_tiles_hints = true;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	if (a->running && r == CQ_RIGHT && !(cq_of(q)->flags & CQ_ONE)) report_screen(a);
}

static bool launch_on(app *a);

/* A game of its own core (core_game_get) starts on it: the shelf's core
 * stands aside for the launch, as px2-open's core= does (ctl_open_now), and
 * is back after. Not over a core px2-open named (g_launch_core_named). */
bool g_launch_core_named;

void core_lend(app *a, int sys, const char *core, core_loan *l)
{
	system_cfg *s = &a->sys.systems[sys];

	snprintf(l->tag, sizeof l->tag, "%s", s->tag);
	snprintf(l->was, sizeof l->was, "%s", s->core);
	snprintf(l->lent, sizeof l->lent, "%s", core);
	snprintf(s->core, sizeof s->core, "%s", core);
}

void core_return(app *a, const core_loan *l)
{
	int i = sys_at_tag(a, l->tag);

	if (i >= 0 && !strcmp(a->sys.systems[i].core, l->lent))
		snprintf(a->sys.systems[i].core, sizeof a->sys.systems[i].core, "%s", l->was);
}

/* The game made safe as the lid shuts over it (lid_on_save), paused: its save
 * on the card, and its state where its end would write it, with the Auto
 * card's picture beside it as its end has it. A sleep that never wakes, the
 * battery run flat in a bag, then starts again from here. */
typedef struct {
	const char       *state;
	app              *a;
	int               sys;
	const game_entry *g;
	const char       *lang;     /* a DS game's language; "" for none */
} lid_game;

#define LID_FLUSH_MS 3000u
#define LID_STATE_MS 20000u   /* a large state on a slow card; the watchdog's dark time is 60 s */

/* Whether both are on the card. A core that keeps no state answers false: the
 * lid must not turn the handheld off over a game that would start afresh. */
static bool lid_save(void *ctx)
{
	const lid_game *lg = ctx;
	unsigned t0 = plat_now_ms(), flushed;
	bool save, state;
	char card[LIB_PATH * 2];

	/* Still loading, or over: nothing of it to keep yet */
	if (!plat_resident_started()) return true;
	save = plat_resident_flush(LID_FLUSH_MS);
	flushed = plat_now_ms() - t0;
	state = plat_resident_save(lg->state, LID_STATE_MS);
	if (state) {
		preview_path(lg->a, lg->sys, lg->g, card, sizeof card);
		pause_picture_keep(card);
		/* As the game's end does: a state with no language beside it is
		 * judged by an older one's */
		ds_resume_record(lg->state, lg->lang, NULL, false);
	}
	fprintf(stderr, "lid: the game's save %s in %u ms, its state %s in %u ms\n",
	        save ? "on the card" : "NOT on the card", flushed,
	        state ? "written" : "NOT written", plat_now_ms() - t0 - flushed);
	return save && state;
}

void launch(app *a)
{
	sysview *v = &a->view[a->sys_cursor];
	const system_cfg *s;
	char own[CFG_STR], tag[sizeof s->tag], file[LIB_PATH];
	core_loan loan;
	long before = 0, after = 0, last;
	bool swap, starter;
	int o;

	if (v->list.count <= 0 || v->cursor < 0 || v->cursor >= v->list.count) {
		launch_on(a);
		return;
	}
	/* A second card's game while its card is out: nothing starts, and the
	 * pop-up says where the card goes (DESIGN.md "A second card") */
	if (card2_shelf_deny(sv_game(v, v->cursor))) return;
	o = shelf_owner(a, a->sys_cursor, v->cursor);
	s = &a->sys.systems[o];
	/* An app, from wherever the launcher starts the entry under the cursor
	 * (Recents, Random Game, the control channel): started as A on the Apps
	 * shelf starts it, or said why not (src/apps_screen.h) */
	if (is_apps(s)) {
		apps_open(a, o, sv_game(v, v->cursor));
		return;
	}
	starter = shelf_starter(a, o, sv_game(v, v->cursor)) != NULL;
	snprintf(tag, sizeof tag, "%s", s->tag);
	snprintf(file, sizeof file, "%s", sv_game(v, v->cursor)->file);
	stats_lookup(tag, file, &before, &last);
	swap = !g_launch_core_named && core_game_get(s, sv_game(v, v->cursor)->file, own, sizeof own) &&
	       strcmp(own, s->core);
	if (swap) {
		core_lend(a, o, own, &loan);
		fprintf(stderr, "core: %s starts on its own %s (the shelf's %s)\n",
		        sv_game(v, v->cursor)->file, own, loan.was);
	}
	bool clean_stop = launch_on(a);
	if (swap) core_return(a, &loan);
	multiplayer_after_game(a, clean_stop);
	/* Back from the first free game a new card came with, once: how to add
	 * the player's own (src/starter.h). Only where it was played, and never
	 * where there are games of theirs already, or a second card may still
	 * bring them: then the next return asks again. */
	if (starter && a->running && !want_quit && !own_games(a) && card2_shelf_coming() == CARD2_COMING_NONE &&
	    !db_get_int(db_dev(), "starter.after", 0) &&
	    stats_lookup(tag, file, &after, &last) && after > before) {
		db_set_int(db_dev(), "starter.after", 1);
		add_page(a, true);
	}
}
/* A resume the start does not hand Diatom (another language, another
 * core, another BIOS, another battery save) is kept, its picture with it:
 * the state Diatom writes as this game ends would go over it, and with it
 * where it was left (2026-12-17: a Mario Kart DS race on an R36S, refused
 * for a save Sync had just brought, went under the title screen's state).
 * Into the older copies of the states' folder, where Two Saves keeps the
 * one not picked (src/syncconfl.h): its root .stversions, which Syncthing
 * does not sync and keeps 30 days. A copy, so the watchdog is told: behind a
 * running game this thread is away from its loop until it is written. */
void keep_refused_resume(const char *st)
{
	static const char *const WITH[] = { "png", "bmp", "rew" };   /* its picture, and its saved rewind */
	char dir[1024], vdir[1200], with[600];
	const char *slash = strrchr(st, '/'), *z = strstr(st, "/.zyperos/");
	size_t sl;

	if (!slash) return;
	snprintf(dir, sizeof dir, "%.*s", (int)(slash - st), st);
	if (z && z < slash)
		snprintf(vdir, sizeof vdir, "%.*s/.stversions%.*s", (int)(z - st + 9), st, (int)(slash - (z + 9)), z + 9);
	else
		snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	wdog_hold("Sync");
	if (!syncconfl_set_aside(dir, vdir, slash + 1)) {
		wdog_release();
		return;
	}
	fprintf(stderr, "resume: %s kept in %s, not written over\n", slash + 1, vdir);
	sl = strlen(slash + 1);
	if (sl > 6 && !strcmp(slash + 1 + sl - 6, ".state")) {
		for (size_t i = 0; i < sizeof WITH / sizeof *WITH; i++) {
			snprintf(with, sizeof with, "%.*s.%s", (int)(sl - 6), slash + 1, WITH[i]);
			syncconfl_set_aside(dir, vdir, with);
		}
	}
	wdog_release();
}


/* The game `file` of the system `tag` again, after a wait or a question that
 * may have moved the shelves (a file that arrived, Recents coming with
 * another handheld's plays): its view, its system's place and the system.
 * False when it isn't the one under the cursor anymore. */
static bool launch_again(app *a, const char *tag, const char *file, sysview **v, int *o, const system_cfg **s)
{
	*v = &a->view[a->sys_cursor];
	*o = sys_at_tag(a, tag);
	if (*o < 0 || (*v)->cursor < 0 || (*v)->cursor >= (*v)->list.count ||
	    shelf_owner(a, a->sys_cursor, (*v)->cursor) != *o || strcmp(sv_game(*v, (*v)->cursor)->file, file)) {
		fprintf(stderr, "launch: %s left its shelf as Sync read it again\n", file);
		return false;
	}
	*s = &a->sys.systems[*o];
	return true;
}

/* After the core refused `file`, a Beehive pack: the firmware that may be why,
 * in the words the shelf says a missing or wrong BIOS in, and to the log;
 * false when none is missing, and for any other game (bios_check_refused) */
static bool refused_bios(const system_cfg *s, const char *file, const char *bios, char *out, size_t n)
{
	bios_result br;

	if (bios_check_refused(s, file, bios, &br) == BIOS_OK) return false;
	bios_message(&br, out, n);
	fprintf(stderr, "launch: %s refused by its core; Bios/%s %s\n", s->name, br.name,
	        br.state == BIOS_MISSING ? "is not there" : "is the wrong size");
	return true;
}

/* The program that runs the games and the game's core, against the system's
 * own copies of them (src/ownfile.h): asked once for a start, when no Diatom
 * stays up or it died as it loaded the game, and never for one that goes
 * well. A new Diatom puts everything right but this: a file the card lost
 * dies the same way each time, and no game would start again on that card
 * (the Board's 377).
 *
 * A damaged one is written again from the system's copy, once, and only then
 * is the game worth starting again (FILES_REPAIRED). One the card will not
 * keep or not give is FILES_DAMAGED, and the shelf says so. */
typedef enum { FILES_FINE, FILES_REPAIRED, FILES_DAMAGED } files_state;

static files_state own_files(const system_cfg *s)
{
	/* One repair that did not work is the answer until the next start */
	static bool refused;
	char core[CFG_STR + 32], said[256];
	const char *of[2] = { "diatom", core };
	files_state r = FILES_FINE;

	snprintf(core, sizeof core, "cores/%s_libretro.so", s->core);
	for (int i = 0; i < 2; i++) {
		own_file f = ownfile_check(P_ROOT, ownfile_system(), of[i]);

		ownfile_say(&f, of[i], said, sizeof said);
		if (said[0]) fprintf(stderr, "launch: %s\n", said);
		/* Not there at all is no damage: somebody took it away */
		if (f.state == OWN_UNREADABLE && f.err != ENOENT) r = FILES_DAMAGED;
		if (f.state != OWN_DIFFERS) continue;
		if (!refused && ownfile_repair(P_ROOT, ownfile_system(), of[i], said, sizeof said)) {
			fprintf(stderr, "launch: ZyperOS/%s written again from the system's copy, "
			                "the damaged one kept as %s.damaged\n", of[i], of[i]);
			if (r == FILES_FINE) r = FILES_REPAIRED;
			continue;
		}
		fprintf(stderr, "launch: ZyperOS/%s left as it is: %s\n", of[i],
		        refused ? "one was refused before" : said);
		refused = true;
		r = FILES_DAMAGED;
	}
	return r;
}

/* System `o`'s display mode, its shader and the shader's strength, as Diatom
 * takes them: on RUN and on the SETDISPLAY behind it, in the same words. */
static void display_keys(const app *a, int o, char *out, size_t n)
{
	snprintf(out, n, "mode=%s\tfilter=%s\tstrength=%d", DMODES[a->view[o].dmode].name,
	         SHADERS[a->view[o].shader].name, strength_clamp(a->view[o].strength));
}

/* System `o`'s look, for a game on the panel: a solo game's, a clip's and a
 * match's (src/multiplayer_local.c). Straight after RUN and the levels: the
 * mode and the shader again, for a Diatom from before RUN's were read
 * (game_hand_over). It starts each game in its own default, and reads this
 * line some frames into the game. */
void game_look_send(app *a, int o)
{
	char look[80];
	hm_state hs;

	display_keys(a, o, look, sizeof look);
	plat_resident_line("SETDISPLAY\t%s", look);
	/* Its Border (src/border.h), the system's, after the mode it
	 * fills around: Diatom drops it at each RUN, so a system with
	 * none is black around as before. Off sends nothing more. */
	if (border_load(a, o) != BORDER_OFF) border_send(a, o);
	/* On-Screen Stats, the player's, the same way: Diatom keeps
	 * it from game to game, and a new launcher's is the one kept */
	hm_load(&hs);
	hm_send(&hs);
	/* The DS layout, for the same reason and in the same place: the
	 * layout is Diatom's own global too. */
	if (g_game_dual) {
		int lay;
		bool sw;

		screens_get(a->sys.systems[o].tag, &lay, &sw);
		plat_resident_line("SETSCREENS\tlayout=%s\tswap=%d", gm_layout_names[lay], sw ? 1 : 0);
	}
}

/* RUN's keys, after the ones in `keys`, for the player's buttons in a game of
 * `s`, and the map that goes beside them, "" for none: a solo game's, a clip's
 * and a match's. `romfile`: the game, "" for its system's buttons. */
static void buttons_keys(const system_cfg *s, const char *romfile, char *keys, size_t n, char *map, size_t mapn)
{
	const bool stick_on = rms_stick_get(s, romfile);
	char stick[24];
	const char *ls;
	rm_table sent;

	/* The whole table, whatever the card holds for the game or its
	 * system (rms_sent): Diatom is sent no turbo of its own */
	rms_sent(s, romfile, stick_on, &sent);
	/* The d-pad as the stick, a game's own (rms_stick_get): the PSP's
	 * stick=toggle-stick when it was left on the stick, and a stick
	 * that is off on the d-pad's side when a button turns it */
	rms_run_stick(s, stick_on, rm_has_stick(&sent), stick, sizeof stick);
	if (stick[0] && strlen(keys) + strlen(stick) + 2 <= n)
		snprintf(keys + strlen(keys), n - strlen(keys), "%s%s", keys[0] ? "\t" : "", stick);
	/* The left stick as the d-pad too, for a system with no stick of
	 * its own, while Left Stick as D-pad is on for the game: its own,
	 * its system's, or the old MENU row's (src/lstick.h) */
	ls = lstick_run_key(s, lstick_scope(s->tag, romfile));
	if (ls[0] && strlen(keys) + strlen(ls) + 2 <= n)
		snprintf(keys + strlen(keys), n - strlen(keys), "%s%s", keys[0] ? "\t" : "", ls);
	rm_format(&sent, map, mapn);
	if (!strcmp(map, "identity")) map[0] = '\0';
}

/* The MENU Button where it is not the handheld's own key (src/menubutton.h):
 * R3, L3 or SELECT held is MENU in the game too, and the game never sees it.
 * None where it is the key's own, as before it */
static void menu_button_key(char *keys, size_t n)
{
	if (mb_stand_in(mk_menu_button()) != IN_NONE && strlen(keys) + 16 <= n)
		snprintf(keys + strlen(keys), n - strlen(keys), "%smenu=%s", keys[0] ? "\t" : "",
		         mb_word(mk_menu_button()));
}

/* MENU+SELECT pauses for Quick Settings (PAUSED for=quick, game_sheet),
 * where it opens over a game */
static void menu_quick_key(char *keys, size_t n)
{
	if (sheet_opens(SHEET_GAME) && strlen(keys) + 13 <= n)
		snprintf(keys + strlen(keys), n - strlen(keys), "%smenuquick=1", keys[0] ? "\t" : "");
}

void game_match_keys(const system_cfg *s, const char *romfile, char *keys, size_t n, char *map, size_t mapn)
{
	const int motor = rumble_run_pct(s->rumble, rumble_scope(s->tag, romfile));

	/* As cfg_run_keys_at: all of it says nothing */
	if (motor < 100 && strlen(keys) + 12 <= n)
		snprintf(keys + strlen(keys), n - strlen(keys), "%srumble=%d", keys[0] ? "\t" : "", motor);
	buttons_keys(s, romfile, keys, n, map, mapn);
	menu_quick_key(keys, n);
	menu_button_key(keys, n);
}

/* What a game's start hands Diatom of the player's, for the RUN that follows:
 * RUN's keys beyond the usual, the button map and the one option of the
 * game's own. The only place that says so: each start calls it, a second one
 * after an emulator that died too, since plat_resident_send uses them up.
 * `g`: the game as its shelf has it, `romfile` its file; `paused`: held at its first frame;
 * `gba_use`: the BIOS a Game Boy Advance resume needs, "" for the player's;
 * `first_disc`: on the first of its discs, not on the one it was left on;
 * `clip`: a clip's own keys (launch_clip), NULL for a game to play, which has
 * its cheats, its recordings and the clips made of it. `o`: the system's place
 * on the shelf, as a clip's `s` is a copy with the core it was made with. */
static void game_hand_over(app *a, int o, const system_cfg *s, const char *romfile, const game_entry *g,
                           const char *save, const char *saves_dir, const char *gba_use,
                           bool paused, bool cheats_without, bool first_disc, const char *clip)
{
	/* The RUN keys this game needs beyond the usual: a DS game's two
	 * screens, the system's clock ceiling, controller type and d-pad
	 * stick, and its button map (config.h: power, controller, stick,
	 * map) */
	char keys[1600] = "", shots[CFG_STR * 4];
	char map[320];

	/* Its display mode and shader, so that its first frame has them however
	 * late the lines behind RUN are read. An older Diatom ignores them here
	 * and has them from the SETDISPLAY behind it. They, its battery save's
	 * folder (saves=, where it is not Saves/ itself) and a clip's own are the
	 * first keys, as a line that is full leaves out what comes last */
	display_keys(a, o, keys, sizeof keys);
	snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "\t");
	if (strcmp(saves_dir, save))
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "saves=%s\t", saves_dir);
	if (clip) snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%s\t", clip);
	/* The motor at the player's Rumble level (the game's own, its
	 * system's or MENU's) times the system's share (src/rumble.h) */
	cfg_run_keys_at(s, g_game_dual, pacing_id(pacing_load(s)),
	                rumble_run_pct(s->rumble, rumble_scope(s->tag, romfile)),
	                keys + strlen(keys), (int)(sizeof keys - strlen(keys)));
	if (keys[0] && keys[strlen(keys) - 1] == '\t') keys[strlen(keys) - 1] = '\0';
	buttons_keys(s, romfile, keys, sizeof keys, map, sizeof map);
	/* Where Frame Rate's Auto starts a PSP game (src/gamerate.h):
	 * nothing for up to 60, Diatom's own */
	if (s->late_skip && gamerate_start(s->tag, romfile, plat_profile()->rate30) == 30 &&
	    strlen(keys) + 14 <= sizeof keys)
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%sframerate=30",
		         keys[0] ? "\t" : "");
	/* Who a pad on the USB port plays as from the start (src/outpad.h's
	 * OUTPAD_PLAYER, src/zypernet/launcher/seats.h's zn_usb_run_key) */
	{
		const char *up = zn_usb_run_key(s->tag);

		if (up[0] && strlen(keys) + strlen(up) + 2 <= sizeof keys)
			snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%s%s",
			         keys[0] ? "\t" : "", up);
	}
	/* Super Game Boy, the shelf's (src/sgbmode.h): Diatom reads the
	 * game's header for it. Off sends nothing, as before. */
	if (sgbm_shelf(s->tag, s->core) && sgbm_load(s) != SGBM_OFF &&
	    strlen(keys) + 12 <= sizeof keys)
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%ssgb=%s",
		         keys[0] ? "\t" : "", sgbm_id(sgbm_load(s)));
	/* The kinds of file the shelf lists: what a zip's .bin is, which
	 * the core alone takes for a Mega Drive game (Diatom's core.c) */
	if (s->exts[0] && strlen(keys) + strlen(s->exts) + 8 <= sizeof keys)
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%skinds=%s",
		         keys[0] ? "\t" : "", s->exts);
	/* The player's hotkeys for this game (src/hkstore.h), and Rewind
	 * and Speed's half of the same table; and where a screenshot goes,
	 * Screenshots/<System>/<Game>, Diatom adding the time, with every
	 * game, so a key given in its Controls tab works at once */
	{
		char run[200], speed[160], name[LIB_NAME];

		hotkeys_run(s, romfile, run, sizeof run, speed, sizeof speed);
		if (strlen(keys) + strlen(run) + strlen(speed) + 12 <= sizeof keys)
			snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%shotkeys=%s\t%s",
			         keys[0] ? "\t" : "", run, speed);
		{
			/* The game's part of the name as src/shotname.h has it,
			 * which Album reads back */
			shot_game_part(g->name, name, sizeof name);
			snprintf(shots, sizeof shots, "%s/%s/%s/%s", P_CARD, SHOT_DIR,
			         game_system_folder(s, g), name);
			if (strlen(keys) + strlen(shots) + 8 <= sizeof keys)
				snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%sshots=%s",
				         keys[0] ? "\t" : "", shots);
		}
	}
	/* MENU's chords (src/menukeys.h), which work in a game too: Diatom
	 * takes the screenshot's button under MENU as SELECT's hotkey does,
	 * and pauses for the lock (PAUSED for=lock, game_lock). With every
	 * game, so a key changed in MENU > System > Hotkeys holds at once */
	{
		char mk[48];

		mk_run(mk_now(), mk, sizeof mk);
		if (strlen(keys) + strlen(mk) + 12 <= sizeof keys)
			snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%smenukeys=%s",
			         keys[0] ? "\t" : "", mk);
	}
	if (!clip) menu_quick_key(keys, sizeof keys);
	/* A hold of the screenshot's chord is a recording, on a handheld
	 * that makes them (src/record.h) */
	if (!clip) record_run_keys(s, shots, keys, sizeof keys);
	menu_button_key(keys, sizeof keys);
	/* The cheats that are on for this game, handed over as it loads
	 * (src/cheats_screen.h): cheats= on RUN, none for most games */
	if (!clip) cheats_game_begin(s, game_system_folder(s, g), romfile, cheats_without, keys, sizeof keys);
	/* What a clip saved from its rewind says it is of */
	if (!clip && strlen(keys) + strlen(game_folder(s, g)) + strlen(romfile) + 10 <= sizeof keys)
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%sclipof=%s/%s",
		         keys[0] ? "\t" : "", game_folder(s, g), romfile);
	/* Its loading picture's file and times (src/loadstate.h): drawn
	 * only if Diatom is still loading after hold-load and asks */
	loadstate_start(a, keys, sizeof keys);
	/* The words over a rewind in the player's language (src/tapewords.h) */
	tapewords_run_keys(keys, sizeof keys);
	/* Paused at once (above): nothing of the game seen or heard before
	 * the frame it is paused at, the first on the panel; the PAUSE
	 * after the game's other lines, below, ends them (Diatom's
	 * start_paused). An older Diatom ignores the key and reads the
	 * PAUSE as before. */
	if (paused && strlen(keys) + 10 <= sizeof keys)
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%spaused=1",
		         keys[0] ? "\t" : "");
	/* Its Vulkan start crashed on this version: OpenGL ES (vkstart.h) */
	if (vkstart_failed(s->tag, romfile, ZYPEROS_VERSION) && strlen(keys) + 12 <= sizeof keys)
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%snovulkan=1",
		         keys[0] ? "\t" : "");
	/* A game on several discs starts on its first one (diatom/src/lastdisc.h) */
	if (first_disc && strlen(keys) + 13 <= sizeof keys)
		snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%sfirstdisc=1",
		         keys[0] ? "\t" : "");
	/* The key at a rewind's foot that saves a clip (src/clipcontrols.h): the
	 * last, as a line with no room for it is a game's all the same */
	if (!clip) clipcontrols_rewind_key(a->r, keys, sizeof keys);
	if (keys[0]) plat_resident_run_keys(keys);
	plat_resident_map(map);
	/* And one option of this game's own, over its system's: an N64 game's
	 * Pak, or mGBA's Use BIOS on every start on it - the one its resume was
	 * made with where it is not the player's, the player's own otherwise.
	 * Diatom keeps an option from one game to the next, so a resume's would
	 * stay on for the next start from the beginning. */
	if (pak_system(s))
		plat_resident_opt(gm_pak_option(s->core), pak_get(s, romfile));
	else if (!strcmp(s->core, "mgba"))
		plat_resident_opt(GBB_USE_BIOS_KEY, gba_use[0] ? gba_use : gba_use_bios(s));
	else
		plat_resident_opt(NULL, NULL);
}

/* What a game's end has to say, over the shelf and in the log */
static void game_said(const char *title, const char *text)
{
	fprintf(stderr, "launch: said of %s: %s\n", title, text);
	hometoast_about(TOASTART_CARD, TOAST_FAILED, title, text, false);
}

/* A Diatom to hand the game to: the one that is up, or a new one */
static bool game_resident(void)
{
	unsigned waited;

	/* A game resumed at boot waited 71 and 47 ms for the resident on the
	 * Pixel 2 (2026-10-05, a DAC plugged in). A second is ten times that,
	 * and only ever spent on a Diatom that is running but stuck; one still
	 * starting has the time its start may take (d_starting), and with none
	 * running a new one is started at once. */
	if (plat_resident_await(1000, &waited)) {
		if (waited)
			fprintf(stderr, "resident emulator answered after %u ms\n", waited);
		return true;
	}
	fprintf(stderr, "no resident emulator to connect to (waited %u ms): starting one\n", waited);
	return plat_resident_start();
}

static void launch_on_run(app *a, bool *clean_stop);
/* Work that can wait stands back for the whole game, both ways into Diatom,
 * its loading and the in-game menu too (src/latework.h) */
static bool launch_on(app *a)
{
	stq_stand_back();
	late_work_game_open();
	bool clean_stop = false;
	launch_on_run(a, &clean_stop);
	late_work_game_close();
	return clean_stop;
}

void srm_lost_say(void)
{
	hometoast_show(&(notice){ .head = T(S_POPUP_SRM_FAILED_HEAD), .body = T(S_POPUP_SRM_FAILED_BODY),
	                          .art = TOASTART_CARD, .tone = TOAST_FAILED, .whole = true }, NULL, NULL, 0);
}

/* The covers of a shelf's Grid ahead of its rows in sight let go: the game
 * gets their memory (DESIGN.md 11.47) */
static void shelf_rest(app *a, sysview *v)
{
	if (v->grid && v->gm.set) evict_grid(v, gg_cols(&v->gm), true);
	gridcovers_rest(a, v);
}

static void launch_on_run(app *a, bool *clean_stop)
{
	/* The game has the screen, and the CPU: no snap under it */
	snap_off();
	sysview *v = &a->view[a->sys_cursor];
	/* The game's system, not the shelf's. Launching a favorite off the
	 * Favorites shelf otherwise loads whatever core the shelf claims, which
	 * is none, and looks for the ROM under a folder that does not exist. */
	int o = shelf_owner(a, a->sys_cursor, v->cursor);
	const system_cfg *s = &a->sys.systems[o];
	char core[CFG_STR * 2], rom[LIB_PATH * 2];
	char st[LIB_PATH * 2], pv[LIB_PATH * 2], cf[LIB_PATH * 2];
	char save[CFG_STR * 2], bios[CFG_STR * 2];
	char active[LIB_PATH * 2] = "";
	char set[LIB_PATH * 2];
	int  console = 0;
	bool first_play = false;
	bool resident = false, want_menu, linked = false;
	/* The game ended before its first frame, not by the player's hand: Diatom
	 * refused it or died with it before RUNNING, and so did a new one. Then,
	 * with picks of the player's for its core, the shelf asks once whether to
	 * put them back (coreopts_start_failed, DESIGN.md 11.65) */
	bool start_failed = false;
	/* Diatom died with the game, however far it had come: a new one is
	 * started at the shelf */
	bool died = false, vk_died = false;    /* the last try's Diatom; on Vulkan */
	/* It died as it was played, with nobody asking it to stop; and there was
	 * no Diatom to give it to */
	bool by_itself = false, no_diatom = false;
	/* Diatom said its core would not load (src/startfail.h), or the card lost
	 * a file of ZyperOS's own (own_files): the shelf says so, and it is not
	 * tried again in a Diatom that would fail the same way */
	bool core_said = false;
	/* own_files was asked, and what it said */
	bool looked = false;
	files_state files = FILES_FINE;
	/* Its Vulkan start crashed with a damaged file, written again since */
	bool vk_by_file = false;
	/* The game ended itself and left no state */
	bool own_end = false, ended_at_once = false;
	unsigned run_at = 0;
	char core_msg[320] = "";
	/* The game and its system by name, for when the shelves have moved */
	char picked[LIB_PATH], tag[CFG_STR], title[LIB_NAME];
	/* A DS game's resume by its language (ds_resume_fresh): what it will
	 * run in, whether it starts fresh, and its auto state as it was */
	char ds_lang[16] = "";
	bool ds_fresh = false, ds_had = false;
	/* And by the core that left it (core_resume_fresh), and by the BIOS a DS
	 * state was made with (ds_bios_fresh), with the device that made it */
	bool core_fresh = false, bios_fresh = false;
	char bios_from[64] = "";
	/* A Game Boy Advance resume's Use BIOS (gba_bios_fresh): the BIOS mGBA
	 * runs for it when that is not the player's own ("" for none) */
	char gba_use[4] = "";
	/* And by its battery save (save_fresh, src/resumesave.h): the folder
	 * that save is in, as RUN's saves= names it */
	bool save_fresh = false;
	char saves_dir[CFG_STR * 2 + 256] = "";
	struct stat ds_before;
	int tries;

	if (v->list.count == 0) return;
	snprintf(picked, sizeof picked, "%s", sv_game(v, v->cursor)->file);
	snprintf(tag, sizeof tag, "%s", s->tag);
	snprintf(title, sizeof title, "%s", sv_game(v, v->cursor)->title);
	/* Not beside File Transfer: the game takes the loop that moves the files
	 * (2026-11-06). Closed for it, or the player says when. */
	if (!xs_before_game(a)) return;
	/* ...and while Share Games' games move (src/share_screen.h) */
	if (!share_before_game(a)) return;
	/* A DraStic save (ROGUE OS's) taken over the first time, before Sync's
	 * question: it is one of the game's saves then */
	snprintf(save, sizeof save, "%s/Saves", P_CARD);
	if (two_screens(s)) dsv_import(save, picked);
	/* Sync (src/sync_screen.h): a newer save of the game from another device
	 * first, while the loading picture says so, and two saves of it met
	 * asked about; B on that question leaves the game unstarted */
	if (!sync_before_game(a, a->sys_cursor, v->cursor)) return;
	/* Either may have moved the shelves */
	if (!launch_again(a, tag, picked, &v, &o, &s)) return;
	/* A port and Splore start from here on */
	shelf_rest(a, v);

	snprintf(core, sizeof core, "%s/cores/%s_libretro.so", P_ROOT, s->core);
	/* Captured once, beside the path it goes into: play time is keyed on the
	 * launch path the same way favorites are, and reading the cursor again
	 * further down would be reading it at a different moment. */
	const char *romfile = picked;   /* never the list's own: a rebuild frees it */
	fprintf(stderr, "launch: %s/%s on %s\n", game_system_folder(s, sv_game(v, v->cursor)), romfile,
	        s->core);

	/* A second card's game whose file, or a file its sheet names, is no
	 * plain file there reached with no link (src/card2lib.h), before any
	 * way it starts (Splore, a port's or a script's request, a core): what
	 * starts it would open what a link points at, or wait on a FIFO for
	 * ever */
	{
		char dir[sizeof rom];
		card2_game_check check;

		snprintf(dir, sizeof dir, "%s/%s", game_roms_root(s, sv_game(v, v->cursor)),
		         game_folder(s, sv_game(v, v->cursor)));
		if (card2io_rel(dir) && (check = card2_game_plain(dir, romfile)) != CARD2_GAME_PLAIN) {
			fprintf(stderr, "launch: %s refused: %s is no plain file on the second card\n",
			        s->name, romfile);
			if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
			unstarted(TOAST_FAILED, sv_game(v, v->cursor)->title, T(S_LAUNCH_COULDNT_START));
			/* a game gone from the card since it was listed (or kept, src/card2lib.h):
			 * the card read again, so its shelf says what is there */
			if (check == CARD2_GAME_GONE) card2_shelf_reread();
			return;
		}
	}

	/* Splore's entry on the PICO-8 shelf, whichever core plays its carts */
	if (!strcmp(s->tag, P8_TAG) && splore_file(romfile)) {
		splore_open(a, s, romfile);
		return;
	}
	if (is_port(s)) {
		char dir[sizeof rom];

		snprintf(dir, sizeof dir, "%s/%s", game_roms_root(s, sv_game(v, v->cursor)),
		         game_folder(s, sv_game(v, v->cursor)));
		/* Back into it after a power-off: read and cleared here, as a
		 * game's is below, whatever the start comes to */
		g_port_back = a->resume_menu;
		a->resume_menu = false;
		if (!port_needs_pm(a, s, dir, sv_game(v, v->cursor)))
			launch_port_core(a, s, romfile, s->core, game_roms_root(s, sv_game(v, v->cursor)),
			                 game_folder(s, sv_game(v, v->cursor)));
		g_port_back = false;
		return;
	}

	/* A new game: its in-game menu starts on the Game tab again */
	gm_mem_reset();
	/* The game on its own card (src/card2_shelf.h); its saves on the
	 * system card's, as every game's (DESIGN.md "A second card") */
	snprintf(rom, sizeof rom, "%s/%s/%s", game_roms_root(s, sv_game(v, v->cursor)),
	         game_folder(s, sv_game(v, v->cursor)), romfile);
	snprintf(bios, sizeof bios, "%s/Bios", P_CARD);

	/* The game's own file, before anything is sent or started for it: an
	 * empty one, or one too short to be its kind, is said here (gamefile.h).
	 * A 0-byte PSP .iso crashed Diatom inside PPSSPP and came back to the
	 * shelf with nothing said (2026-11-16). */
	{
		unsigned long long have;
		gamefile_state gs = gamefile_check(rom, &have);

		if (gs != GAMEFILE_OK) {
			char msg[160];

			gamefile_message(gs, have, msg, sizeof msg);
			fprintf(stderr, "launch: %s refused: %s is %llu bytes\n", s->name, romfile, have);
			if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
			unstarted(TOAST_FAILED, sv_game(v, v->cursor)->title, msg);
			return;
		}
	}
	/* A zip Diatom unpacks (a cartridge's: a shelf whose core takes no
	 * archive itself, the arcades' listing 7z and MAME's) whose game is
	 * compressed in a way it cannot read, bzip2 or Zstandard: said here,
	 * where a start would have come back with nothing said (1.0.7) */
	if (romfile && strlen(romfile) > 4 && !strcasecmp(romfile + strlen(romfile) - 4, ".zip") &&
	    !strstr(s->exts, "7z") && strcmp(s->core, "mame2003_plus")) {
		int m = gamefile_zip_method(rom);

		if (m >= 0 && !gamefile_zip_reads(m)) {
			fprintf(stderr, "launch: %s refused: %s is compressed by method %d\n", s->name, romfile, m);
			if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
			unstarted(TOAST_FAILED, sv_game(v, v->cursor)->title, T(S_LAUNCH_ZIP_METHOD));
			return;
		}
	}

	/* A DS game: two screens in one frame, and frames left undrawn when they
	 * run late - DSperate's 3D is the heaviest thing a Cortex-A35 is asked to
	 * draw, and a skipped drawing keeps the game at its speed where a late
	 * frame slows it. */
	g_game_dual = two_screens(s);
	/* The game stopped by itself last time while cheats were on: asked
	 * first, the cursor on Without Cheats, which starts it with none this
	 * time and keeps them set for later (DESIGN.md 11.66). B: not started. */
	bool cheats_without = false;
	if (cheats_crash_asks(s, romfile)) {
		char q[480];
		int r;

		cq_text(CQ_CHEATS_CRASH, q, sizeof q);
		r = confirm_ask_ex(a, CQ_CHEATS_CRASH, q, NULL, NULL, NULL);
		if (r == 0 || !a->running) return;
		cheats_without = r == 1;
		/* Sync goes on under the question */
		if (!launch_again(a, tag, picked, &v, &o, &s)) return;
	}
	/* Paused at once: a game the start goes straight back into, its menu
	 * up. Read and cleared together. Leaving it set would have the NEXT game
	 * launched in this session open with its menu up too, which is the sort
	 * of thing that looks like a haunting rather than a bug. Here, before the
	 * RUN keys: Diatom is told with the game (paused=1). */
	want_menu = a->resume_menu;
	a->resume_menu = false;
	/* ...and one that another handheld waits for, until the cable is in it */
	linked = linked_starts(rom);
	/* Its battery save's folder: its system's in Saves/ where it has one
	 * there or Sync syncs saves (src/syncd.h), else Saves/ as always, which
	 * an older Diatom keeps */
	sync_save_dir(a, a->sys_cursor, v->cursor, saves_dir, sizeof saves_dir);

	/* A disc that needs firmware, before anything tries to run it.
	 *
	 * Diatom checks this too and answers bios_missing, but that answer has
	 * never been reachable: it acts on a `firmware=` key the launcher has
	 * never sent. So the core was asked to load a CD with no System Card,
	 * refused it the way it refuses a corrupt ROM, and the shelf came back
	 * with nothing said - which is a long way from "needs Bios/syscard3.pce".
	 *
	 * Disc images only. A HuCard needs no System Card, and refusing every
	 * cartridge on the shelf because a CD would have needed one is a worse
	 * failure than the one being fixed. Every game where the shelf's whole
	 * library needs it (bios_every, a `bios|tag|names` line: the
	 * ColecoVision's). And a file of a type that needs firmware of its own
	 * (a `bios|tag|names|extensions` line): an .fds image on the NES shelf
	 * needs disksys.rom, which FCEUmm refuses the game without, while a
	 * cartridge beside it needs nothing.
	 *
	 * And a file of the wrong size as well as no file: the core would start
	 * a 0-byte saturn_bios.bin to a black screen with no sound. Looked at in
	 * the core's order, so a bad first name is said even beside a good later
	 * one the core never reaches (src/biosfile.h).
	 *
	 * And a file the core would start without, when it is no dump: DSperate
	 * refuses every DS game for a 0-byte firmware.bin. */
	{
		const char *gf = sv_game(v, v->cursor)->file;
		bios_result br;
		bios_fixed fx;

		/* An overdumped or headered copy of a dump it can prove (its MD5)
		 * is fixed here, the original kept, so the player never sees the
		 * wrong-size message for a file that can be put right
		 * (src/biosfile.h). Said once, as the game goes on. */
		if (bios_fix_file(s, gf, lib_is_disc(gf), bios, &fx) == BIOS_FIX_DONE) {
			char said[CFG_STR + 160];

			bios_fixed_message(&fx, said, sizeof said);
			hometoast_sentences(TOASTART_CHIP, TOAST_DONE, said, true);
		}
		if (bios_check_file(s, gf, lib_is_disc(gf), bios, &br) != BIOS_OK) {
			char msg[CFG_STR + 160];

			bios_message(&br, msg, sizeof msg);
			if (br.state == BIOS_WRONG_SIZE)
				fprintf(stderr, "launch: %s refused: Bios/%s is %llu bytes, not %u\n", s->name,
				        br.name, br.have, br.want);
			else
				fprintf(stderr, "launch: %s refused: Bios/%s is not on the card\n", s->name, br.name);
			if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
			hometoast_about(TOASTART_CHIP, TOAST_WARNING, sv_game(v, v->cursor)->title, msg, true);
			return;
		}
	}

	/* The save picked on Two Saves is the game's still (src/sync_screen.h) */
	if (!sync_starts(a, sv_game(v, v->cursor)->title)) return;
	/* Whatever was asked or said since stood over the shelf, which read its
	 * covers again behind it: nothing draws it from here to the game */
	shelf_rest(a, v);

	/* A's answer, once nothing is left that can refuse the launch: the
	 * work below reads files and is not to be waited for. Only for A: a game
	 * resumed at boot, or started by ZYPEROS_AUTOLAUNCH, had no press. */
	if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_ACCEPT);

	/* The autosave story, by path rather than by convention: the state and the
	 * preview live beside each other, the launch hands both over, and a game
	 * always comes up where it was left. */
	state_path(a, o, sv_game(v, v->cursor), st, sizeof st);
	/* One written whole as the power went, before it had its name
	 * (src/statetake.h): it is the game's state from here on */
	state_take(st);
	/* Not a resume a DS game would come back from in another language than
	 * the one Game Language says now (src/dsresume.h) */
	ds_fresh = ds_resume_fresh(s, romfile, st, ds_lang, sizeof ds_lang);
	/* Nor one the shelf's other core left (src/corestate.h) */
	core_fresh = !ds_fresh && core_resume_fresh(s, romfile, st);
	/* Nor one made with another BIOS than DSperate has here (src/dsbios.h):
	 * the game from its own save, and where the resume was made said */
	bios_fresh = !ds_fresh && !core_fresh && ds_bios_fresh(s, romfile, st);
	/* Nor, for a Game Boy Advance game on mGBA, one made with the official
	 * BIOS this card has not (src/gbabios.h); one made with another BIOS it
	 * has goes on with that one */
	if (!ds_fresh && !core_fresh && !bios_fresh)
		bios_fresh = gba_bios_fresh(s, romfile, st, gba_use, sizeof gba_use);
	if (bios_fresh) sync_state_from(a, a->sys_cursor, v->cursor, bios_from, sizeof bios_from);
	/* Nor one made with another battery save than the card has now
	 * (src/resumesave.h): one put in after it, the game from that save */
	if (!ds_fresh && !core_fresh && !bios_fresh) {
		char srm[sizeof saves_dir + 512];

		/* The file Diatom reads, named by Diatom's own function, in the
		 * folder it is handed both ways (RUN saves= and --saves) */
		save_fresh = (diatom_save_file(srm, sizeof srm, saves_dir[0] ? saves_dir : save, rom, ".srm") &&
		              rsv_save_changed(st, srm)) ||
		             /* A Java game's records are its battery save */
		             rsv_records_changed(st);
		if (save_fresh)
			fprintf(stderr, "resumesave: %s: its battery save is not the one its auto state "
			        "was made with: starting it from the save\n", romfile);
	}
	struct stat kept;
	if ((ds_fresh || core_fresh || bios_fresh || save_fresh) && !stat(st, &kept)) {
		/* POWER pressed meanwhile stays the start's to read, as before */
		sync_copy_sign(a, kept.st_size);
		keep_refused_resume(st);
		sync_copy_over();
	}
	/* Not for a start without the resume */
	if (save_fresh || g_ctl_fresh) gba_use[0] = '\0';
	ds_had = ds_lang[0] && stat(st, &ds_before) == 0;
	quick_bind(a, o, sv_game(v, v->cursor));
	/* The scratch, not the Auto card - see pause_preview_path. The card is
	 * written from this only when the game actually ends, below. */
	pause_preview_path(pv, sizeof pv);
	/* and the frame its card will show once played (src/cardart.h) */
	card_frame_path(a, o, sv_game(v, v->cursor), cf, sizeof cf);
	pic_there(cf, sizeof cf);   /* one of before is not written again */
	persist_dir_ensure(a, o, sv_game(v, v->cursor));

	/* Achievements, if this game has any. Most of a library does not, and that
	 * is not a failure: chv_load says so by returning false and everything
	 * below carries on with console 0 and no set, which is what Diatom reads
	 * as "this game has none". */
	{
		chv_path(game_roms_root(s, sv_game(v, v->cursor)), game_folder(s, sv_game(v, v->cursor)),
		         sv_game(v, v->cursor)->name,
		         set, sizeof set);
		/* Every launch, not just a first play: this is what a late fetch is
		 * checked against, and it has to name the game on screen now rather
		 * than the last one that went looking for a set. */
		snprintf(g_game_set, sizeof g_game_set, "%s", set);
		g_game_no_hash = ra_hash_support(s->tag, romfile, s->exts);

		/* The async slot, cleared of an account answer from the last game that
		 * never landed, before this launch asks anything of its own. And no
		 * watch list to trim until this game has handed one over. */
		sync_abandon();
		g_watch_ms = 0;

		/* Fetch it if this game has never been played here. Only then: a
		 * cached set costs nothing and this is the launch path, so the delay
		 * is paid once per game rather than every time. Failing is ordinary -
		 * offline, not signed in, or a game RetroAchievements has never seen -
		 * and the launch carries on without. */
		/* Never played here, so there is no set to hand over. The game starts
		 * anyway and the set is found behind it - see ra_fetch_begin. Nothing
		 * in front of the launch. */
		/* Not for a game the launcher has no hash for: nothing would be
		 * asked, and its rows already say so (ra_hash_support) */
		first_play = ra_signed_in() && card2io_access(set, R_OK) != 0 && net_online() &&
		             g_game_no_hash == RA_HASH_OK;

		/* What its achievements may say over it, its own before every
		 * game's, ahead of the first of them */
		chv_popups_game(s->tag, romfile);

		if (chv_load(set)) {
			/* Reconcile with the account BEFORE deciding what to watch.
			 * Without this the launcher filters against what this device
			 * happens to have seen, which is not the same question and does
			 * not look different: measured 2026-08-29 as 3 of 40 for Contra
			 * against the site's own 13. */
			/* The account's answer, without the launch waiting for it - read
			 * while the game runs, see sync_poll. On a first play there is
			 * nothing to ask about yet; that question is asked once the set
			 * arrives. */
			if (!first_play) sync_begin(chv_game(), set);

			/* No "startsession" request here: it drives the "currently
			 * playing" indicator on the website and nothing on the device, and
			 * it is another 320ms request. It goes out behind the game once
			 * that runs, on its own thread - see src/raplaying.h. */

			chv_active_path(active, sizeof active);
			if (chv_write_active(active)) {
				console = chv_console();
			} else {
				/* Everything in the set is already earned. Nothing to watch,
				 * and sending an empty file would have Diatom log a set with
				 * no achievements in it every launch. */
				active[0] = '\0';
			}
		}
	}

	/* The pop-ups start with this game; the first is what is earned so far,
	 * once the game is running (the tick shows it), when the set was here
	 * before the launch - a first play says it when the set arrives. None
	 * with Achievement Pop-ups Off, or this game's own */
	nq_clear(&g_nq);
	/* Said as the game starts, ahead of anything else: why it is not where
	 * it was left */
	if (ds_fresh || core_fresh || bios_fresh || save_fresh) {
		nq_item it;

		memset(&it, 0, sizeof it);
		it.kind = NQ_ALERT;
		it.ms = 4000;
		snprintf(it.head, sizeof it.head, "%s",
		         ds_fresh ? T(S_POPUP_DSLANG_HEAD) : core_fresh ? T(S_POPUP_CORESTATE_HEAD) :
		         bios_fresh ? T(S_POPUP_BIOS_HEAD) : T(S_POPUP_SAVECHANGED_HEAD));
		/* The computer it came from, but not in a recording: the pump
		 * says which of the two it is to be (notice_pump) */
		if (bios_fresh && bios_from[0]) {
			memcpy(it.bare, it.head, sizeof it.bare);
			snprintf(it.head, sizeof it.head, T(S_POPUP_BIOS_HEAD_FROM), bios_from);
		}
		snprintf(it.body, sizeof it.body, "%s",
		         ds_fresh ? T(S_POPUP_DSLANG_BODY) : core_fresh ? T(S_POPUP_CORESTATE_BODY) :
		         bios_fresh ? T(S_POPUP_BIOS_BODY) : T(S_POPUP_SAVECHANGED_BODY));
		it.art = ds_fresh || core_fresh || bios_fresh ? TOASTART_CASSETTE : TOASTART_FLOPPY;
		it.tone = ds_fresh || core_fresh || bios_fresh ? TOAST_PLAIN : TOAST_WARNING;
		nq_push(&g_nq, &it);
	}
	if (chv_unlock_said() && (active[0] || (chv_count() > 0 && !first_play))) {
		nq_item it;

		memset(&it, 0, sizeof it);
		it.kind = NQ_SET;
		it.art = TOASTART_TROPHY;
		it.ms = 3000;
		snprintf(it.head, sizeof it.head, T(S_CHEEVOLIST_UNLOCKED), chv_earned(), chv_count());
		snprintf(it.body, sizeof it.body, "%s", chv_game_title());
		nq_push(&g_nq, &it);
	}

	/* What this game writes, noted by Sync while the rest of the start goes
	 * on (src/synchold.h); syncd_game_begin waits for it. No way back to the
	 * shelf from here but through syncd_game_end, which shuts it. */
	sync_game_note(a, a->sys_cursor, v->cursor);
	remember_place(a);
	/* Before the launch, not after: a device that loses power during the load
	 * was still playing this game. */
	playing_set(a);

	/* The output is let go the moment A's accept ends, well before the game
	 * makes a sound of its own. */
	uisound_release();
	/* Menu music fades out under the launch; the shelf lets it go again */
	albmend_stop();                           /* the card is the game's; the home goes on with it */
	album_count_stop();
	bgm_hold(BGM_HOLD_GAME, true);

	/* Whether this game should be heard - quiet while MP4 plays, Diatom's
	 * QUIET. Stated before the RUN goes out, which sends it. */
	plat_resident_quiet(aout_game_quiet(mp4c_playing()));
	/* And whether the battery is low, so the disc is over its first frame. */
	plat_resident_low_battery(battery_level());

	/* Diatom up and the game sent to it; and once more, to a new Diatom, when
	 * that one refused it or died as it loaded it, since a core left in a
	 * bad state by the game before is gone with its process. One way in, the
	 * same lines each time (game_hand_over): until 1.1.3 the second try, and
	 * a start with no resident, ran a Diatom with a command line of its own,
	 * where the player's buttons, sticks, hotkeys, cheats and achievements
	 * were missing, and nothing read its answers (Super Mario 64 with the
	 * stick dead, 2026-12-23). */
	for (tries = 0; tries < 2 && !resident; tries++) {
		bool up = tries ? plat_resident_start() : game_resident();

		/* None that stays up: is the program itself still whole? */
		if (!up && !looked && !plat_run_power_pressed() && !plat_terminating()) {
			looked = true;
			files = own_files(s);
			up = files == FILES_REPAIRED && plat_resident_start();
		}
		if (!up) {
			fprintf(stderr, "launch: %s not started: no emulator to run it\n", s->name);
			no_diatom = files != FILES_DAMAGED;
			break;
		}
		/* The emulator is already up, holding its context and the home's
		 * cores (DESIGN.md 11.75), so this is ~200ms rather than ~1100. Nothing here is torn
		 * down -- this process keeps its own context through the whole game,
		 * which is why coming back is a frame rather than a second and a
		 * half. The two do overlap for the length of this animation, while
		 * the game loads behind it; after that only the emulator draws,
		 * because this process is blocked - except when the player opens
		 * the in-game menu, which is drawn HERE now, over the frame the
		 * emulator hands us on the way into its pause. */
		aout_before_launch();
		/* Sync's engine and Private Network's stopped for the game: no CPU at
		 * all while it runs */
		sync_game_begin(a);
		immichd_game_begin();
		meshd_game_begin();
		/* Nothing comes from another handheld any more: the save picked on
		 * Two Saves is the game's still, and its state where it is handed
		 * over. Not at a second try: Sync has been stopped since the first,
		 * and what is there is this game's own */
		if (!tries && !sync_stands(!(ds_fresh || core_fresh || bios_fresh || save_fresh || g_ctl_fresh))) {
			core_said = true;
			snprintf(core_msg, sizeof core_msg, "%s", T(S_LAUNCH_COULDNT_START));
			break;
		}
		/* Beside the RUN they go with, so what is on now is what is sent.
		 * On its first disc when the player starts it over, not when it only
		 * has no auto state to go on from; and at a second try after an
		 * emulator that died as it loaded, in case it was the disc the game
		 * was left on that did it. Not one that died on Vulkan, or with a
		 * file that has been written again since. */
		game_hand_over(a, o, s, romfile, sv_game(v, v->cursor), save, saves_dir, gba_use,
		               want_menu || linked, cheats_without,
		               g_ctl_fresh || (tries && died && !vk_died && files != FILES_REPAIRED), NULL);
		if (plat_resident_send(&(plat_game_run){
		        .tag = s->tag, .core = core, .rom = rom,
		        .option_key = N64_FRAMERATE,
		        .option_value = n64_framerate(db_lib(), s->tag, s->core, romfile),
		        .resume = ds_fresh || core_fresh || bios_fresh || save_fresh || g_ctl_fresh ? "" : st,
		        .exit_state = st, .preview = pv, .card = cf,
		        .console = console, .cheevos = active[0] ? active : NULL })) {
			int r;

			/* This try is on OpenGL ES, to be sure of it; the next start
			 * is on Vulkan again, as the file was at fault */
			if (vk_by_file) vkstart_forget(s->tag, romfile);
			vk_by_file = false;

			/* What px2-open's status says from here to the wait's end */
			memset(&g_ctl_game, 0, sizeof g_ctl_game);
			g_ctl_game.on = true;
			screen_shader_apply();   /* the screens' shader off over the game */
			snprintf(g_ctl_game.tag, sizeof g_ctl_game.tag, "%s", s->tag);
			snprintf(g_ctl_game.name, sizeof g_ctl_game.name, "%s", s->name);
			snprintf(g_ctl_game.core, sizeof g_ctl_game.core, "%s", s->core);
			snprintf(g_ctl_game.path, sizeof g_ctl_game.path, "%s", rom);
			g_ctl_game.since = (long)time(NULL);
			multiplayer_hint_begin(s, game_folder(s, sv_game(v, v->cursor)), romfile, rom);
			if (g_ctl_fresh) fprintf(stderr, "ctl: %s starts fresh, without its auto state\n", rom);

			/* The list Diatom was just handed, for an early answer to trim. */
			if (active[0]) {
				g_watch_ms = plat_now_ms();
				snprintf(g_watch_active, sizeof g_watch_active, "%s", active);
			}

			/* Play time starts here, and costs a clock read. Nothing is
			 * opened or written - the launch path does no I/O for this, on
			 * purpose, because a millisecond bought here is the first of
			 * several. See stats.h. */
			run_at = plat_now_ms();
			stats_begin(s->tag, romfile, run_at);

			/* The game, told to RetroAchievements once it says RUNNING, from
			 * a thread of its own (on_game_tick looks). A first play has no
			 * set yet: on_game_tick gives it when one lands. */
			if (!first_play && chv_count() > 0)
				ra_playing_game(chv_game(), chv_game_hash(), chv_game_title());

			game_look_send(a, o);

			/* Auto Off. Out here rather than inside the chv_load branch
			 * above, which is where the first version put it and is the same
			 * mistake the paragraph below describes: that branch is the one a
			 * game with no achievements never takes, so Auto Off only ever
			 * worked for games that happened to have a cached set. */
			game_idle_say(a);

			/* The first play of this game: nothing was cached, so there is a
			 * set to go and find. Out here and not inside the chv_load branch
			 * above, which is the mistake the first version made - that
			 * branch is precisely the one a first play does not take.
			 *
			 * Hashing is local work and happens after RUN, so it overlaps the
			 * game's own startup rather than delaying it - on a thread of its
			 * own since 1.0.5 (src/rahashjob.h), because a PSP disc's hash
			 * can take seconds and this loop is the power button's watchdog.
			 * The two requests then run behind the game and on_game_tick
			 * hands the set over when they land. A file the launcher cannot
			 * read gets the "none" marker there; a kind it has no hash for at
			 * all never gets here (first_play) and needs no marker: its rows
			 * say so by its name. */
			if (first_play) {
				chv_active_path(g_pending_active, sizeof g_pending_active);
				if (rhj_begin(rom, s->tag, set)) {
					snprintf(g_pending_set, sizeof g_pending_set, "%s", set);
					g_pending_hashing = true;
				}
			}
			/* Coming back from a shutdown: the game loads and the menu is
			 * already up, so nothing is handed control of a game the player
			 * may not have meant to resume; and a game that another handheld
			 * waits for, until the cable is in it. After every other line sent
			 * with the game: with RUN's paused=1 it is their end, and the
			 * game's first frame on the panel is the one it is paused at,
			 * in the display mode and the border sent above. */
			if (want_menu || linked) plat_resident_line("PAUSE");
			g_menu_unasked = want_menu;
			/* "2 cheats on" over the first frames, so none is forgotten */
			if (!want_menu) cheats_game_started();
			/* No launch animation, and it is a display-safety rule, not a
			 * taste call: Diatom presents through fbdev, this process
			 * through GL, and the handoff spike's one invariant is that
			 * they never present concurrently - a 190ms overlap that is
			 * harmless GL-on-GL is the exact case that wedges the display
			 * engine when one side is fbdev. A warm launch is 26 to 44 ms from
			 * RUN to RUNNING, so there is nothing to animate over anyway; the
			 * shelf simply holds until the game's first frame replaces it.
			 * A load still going after hold-load gets its loading picture
			 * from Diatom, which asks for it (LOADING) in the wait below:
			 * this process draws it off the panel and Diatom shows it
			 * (src/loadstate.h). */
			/* The downloads behind the screens wait while the game runs
			 * (src/dlq.h): no frame of it is spent on them */
			dlq_game(true);
			lid_on_save(lid_save, &(lid_game){ st, a, o, sv_game(v, v->cursor), ds_lang });
			for (;;) {
				r = plat_resident_wait();
				if (r == RES_PAUSED) {
					const char *why = plat_resident_paused_for();

					g_ctl_game.paused = true;
					/* The volume keys over it are the game's (src/levels.h):
					 * a press down empties a cell, as in the game */
					levels_game_paused(true);
					ra_playing_pause(true);
					/* A hotkey's pause (src/hotkeys.h): Quit stops the
					 * game as MENU then X does, Reset Game asks first;
					 * MENU's lock chord locks over it (src/menukeys.h);
					 * MENU's opens the menu */
					if (!strcmp(why, "quit")) gm_quit();
					else if (!strcmp(why, "reset")) game_reset_ask(a);
					else if (!strcmp(why, "lock")) game_lock(a);
					else if (!strcmp(why, "quick")) game_sheet(a);
					/* POWER clicked with music playing: the same lock */
					else if (!strcmp(why, "power")) { mk_lock_by_power(); game_lock(a); }
					/* The lid shut over it: held until it opens */
					else if (!strcmp(why, "lid")) game_lid(a);
					/* The other linked handheld's menu: this game is
					 * held until it goes on (DESIGN.md 11.72) */
					else if (linked_on() && !strcmp(why, "link")) linked_held(a);
					/* ...its game not on the link yet: this one waits there */
					else if (linked_on() && !strcmp(why, "linkwait")) linked_waits(a);
					/* ...and its game gone: held, and asked what next */
					else if (linked_on() && !strcmp(why, "linklost")) linked_lost(a);
					else if (linked_starts(rom)) linked_open(a);
					else game_menu(a);
					levels_game_paused(false);
					ra_playing_pause(false);
					g_ctl_game.paused = false;
					continue;
				}
				break;
			}
			lid_on_save(NULL, NULL);
			ra_playing_stop();
			dlq_game(false);
			record_game_over();
			g_ctl_game.on = false;
			multiplayer_hint_end();
			screen_shader_apply();
			resident = (r == RES_EXIT);
			died = plat_resident_crashed() || (r == RES_DEAD && (plat_resident_started() ||
			       !plat_resident_error()[0] || !strcmp(plat_resident_error(), "crash")));
			/* Before any way off, POWER's own or the system's: a game that
			 * stood still is not the next start's (src/place.c) */
			playing_ended(!died);
			/* Its core crashed as it started on Vulkan, which can be after
			 * RUNNING, in its first frame: no more a game played than one
			 * that never ran, so it is tried again, on OpenGL ES now */
			bool vk_crashed = plat_resident_vulkan_crashed();
			if (vk_crashed) {
				vkstart_note(s->tag, romfile, ZYPEROS_VERSION);
				fprintf(stderr, "launch: %s crashed as it started on Vulkan; OpenGL ES from now on\n",
				        romfile);
			}
			start_failed = (died || r == RES_DEAD) && (vk_crashed || !plat_resident_started()) &&
			               !plat_resident_stop_asked() && !plat_run_power_pressed() && !plat_terminating();
			by_itself = died && !start_failed && plat_resident_started() && !plat_resident_stop_asked();
			if (vk_crashed) resident = false;
			vk_died = vk_crashed;
			/* The game's own Exit (a Java game's): where it was left before is
			 * no place to go on from. One that ended as it began says so, as
			 * it can be an error that looks like an Exit */
			own_end = resident && plat_resident_left_none();
			if (own_end) keep_refused_resume(st);
			ended_at_once = own_end && plat_now_ms() - run_at < 20000;
			/* A game that stopped by itself with cheats on asks at its next
			 * start whether to start without them */
			cheats_game_end(died);
			/* The game is over, and however it ended it ended here: Quit,
			 * a crash (EXIT reason=crash) or Diatom gone (RES_DEAD), POWER,
			 * the battery, Auto Off, px2-open's next game, a TERM. A
			 * browser guest goes with it: ZyperNet, Diatom's share, and the hotspot,
			 * with the Wi-Fi the player had on its way back (hotend.h), or
			 * the cable's link as it was. */
			zn_game_over();          /* before the panel's tick: nothing more is said */
			zn_browser_stop();
			/* A linked game's: bye to the other handheld, and this one's
			 * Wi-Fi back as it was */
			linked_end(a);

			/* The Auto card's picture, written ONLY here - at the same moment
			 * Diatom wrote the state it belongs to, so the two cannot drift.
			 * Between exits the card keeps the previous session's frame, which
			 * is exactly what resuming would give you. */
			if (resident && !own_end) {
				char ap[LIB_PATH * 2];

				preview_path(a, o, sv_game(v, v->cursor),
				             ap, sizeof ap);
				pause_picture_keep(ap);
			}
			/* Its last reader; the memory is the shelf's again */
			unlink(pv);

			/* The game is over, so this is the one write that is synced -
			 * on the path where the player is waiting for the shelf rather
			 * than for a game to start. */
			stats_end(NULL, plat_now_ms());

			/* Whatever was earned is sent now, behind the shelf rather than in
			 * front of it - see ra_flush_start. It used to be sent right here,
			 * blocking, on the reasoning that the wait loop above is the power
			 * button's watchdog and so the first safe moment was after it. True
			 * of that loop, and not the only place the watchdog matters: this
			 * spot is between that loop and the shelf's, so the button was
			 * read by neither while it waited. Whatever will not send stays
			 * queued. */
			/* After the account's answer, so anything it already held is
			 * settled before deciding what is owed - otherwise the flush would
			 * cheerfully submit a dozen duplicates. The answer has usually been
			 * in since half a second into the game. If it is still on its way,
			 * the sending waits for it rather than the shelf - see sync_poll.
			 *
			 * The game is passed rather than read later: by the time a waiting
			 * send starts, the info screen may have loaded another set. */
			g_watch_ms = 0;
			sync_poll();
			if (g_sync_game) {
				g_sync_flush = true;
				snprintf(g_sync_rom, sizeof g_sync_rom, "%s", rom);
				snprintf(g_sync_tag, sizeof g_sync_tag, "%s", s->tag);
				g_sync_cur = chv_game();
				fprintf(stderr, "ra: the account's answer is still on its way; "
				                "sending waits for it\n");
			} else {
				ra_flush_start(rom, s->tag, chv_game());
			}
			/* The set's badges, behind the shelf, for the next time it is
			 * played or opened (src/rabadge.h) */
			rb_fetch_loaded();

			/* RES_DEAD means it stopped answering -- it died, or the game
			 * never started. One that never started is tried once more, above;
			 * one that died while it was played ends at the shelf, as one
			 * whose crash was said does, its last state to go on from. */
			if (!resident) {
				plat_start_error se;
				bool load_error = plat_resident_start_error(&se);
				bool core_load = load_error && !strcmp(se.code, "core_load");

				/* It died as it loaded the game, or its core would not
				 * load: with a file the card lost, a new Diatom does the
				 * same. One written again is worth one more try, whichever
				 * this was. A damaged zip is the game's own file, not these. */
				files = FILES_FINE;
				if (start_failed && (died || core_load) && !looked) {
					looked = true;
					files = own_files(s);
				}
				if (files == FILES_REPAIRED) {
					tries = 0;
					vk_by_file = vk_crashed;
				} else if (files == FILES_DAMAGED) {
					start_failed = false;
				} else if (load_error && startfail_message(&se, core_msg, sizeof core_msg)) {
					/* A core that would not load: a new Diatom is the same one
					 * with the same core, and the game would go straight back to
					 * the shelf with nothing said (Davistoa's bsnes and MAME,
					 * Discord, 2026-11-18). The reason is on the shelf instead.
					 * A damaged zip is the same. */
					if (core_load)
						fprintf(stderr, "launch: %s refused: its core would not load: %s (%s%s%s)\n",
						        s->name, se.core, se.why, se.name[0] ? " " : "", se.name);
					else
						fprintf(stderr, "launch: %s refused: %s is damaged\n", s->name, romfile);
					core_said = true;
					start_failed = false;
				} else if (load_error && !strcmp(se.code, "rom_unreadable") &&
				           refused_bios(s, romfile, bios, core_msg, sizeof core_msg)) {
					/* The core refused a pack, and its console's BIOS is
					 * missing: said now that it has failed, never before
					 * (bios_check_refused). A pack never has that BIOS in
					 * it, so a new Diatom would be refused the same way;
					 * a game that may is tried again, below. */
					core_said = true;
					start_failed = false;
				} else {
					fprintf(stderr, "resident emulator stopped answering (%s)\n",
					        plat_resident_error()[0] ? plat_resident_error()
					        : plat_resident_started() ? "while the game ran" : "as the game loaded");
				}
				if (!start_failed) break;
			}
		} else {
			fprintf(stderr, "resident emulator did not take the game\n");
			no_diatom = tries > 0;   /* nor the new one: said at the shelf */
		}
	}
	if (files == FILES_DAMAGED) {
		fprintf(stderr, "launch: %s not started: ZyperOS's files on the card are damaged\n", s->name);
		core_said = true;
		snprintf(core_msg, sizeof core_msg, "%s", T(S_LAUNCH_CARD_DAMAGED));
	}

	/* The core refused the game, in a new Diatom too, and the BIOS set it looks
	 * for in Bios/ is not there: the file is named (Board #323, an Atomiswave
	 * shelf with no awbios.zip, 2026-12-22), and nothing asked about its core's
	 * settings, as why is known. Only then: a game's own zip may have the set
	 * in it, and a core left in a bad state refuses that one once. */
	if (start_failed && !no_diatom && !strcmp(plat_resident_error(), "rom_unreadable")) {
		bios_result br;

		if (bios_set_missing(s, rom, bios, &br)) {
			bios_message(&br, core_msg, sizeof core_msg);
			fprintf(stderr, "launch: %s: %s refused the game, and there is no Bios/%s\n",
			        s->name, s->core, br.name);
			core_said = true;
			start_failed = false;
		}
	}

	/* The emulator died with the game or as it ended (EXIT reason=crash, a
	 * Saturn quit, whose core crashed in its unload, 2026-11-15). A new one
	 * is started here, at the shelf, so the next game finds it up, or waits
	 * for the rest of its start (plat_resident_await). Not on the way off. */
	if (died && !plat_run_power_pressed() && !plat_terminating()) {
		/* After the crashed one is gone: still on its way out, its socket
		 * would answer, and respawn_resident would start none */
		if (!plat_resident_wait_gone(2000))
			fprintf(stderr, "resident emulator crashed and is still running after 2 s\n");
		/* Whether its code was still the card's, in the log (crashcode.h) */
		else crashcode_start(CRASHCODE_DIATOM, NULL);
		respawn_resident(a);
	}

	t_back0 = plat_now_ms();
	/* The way to a match is no way back to the shelf: the page that said
	 * Starting stays, over this game's end, until the match's first frame */
	if (!multiplayer_next() || !resident || died) present_ground(a);
	/* The language its auto state was just written in, if it was: before
	 * Sync goes on, so the file is the game's whole as Syncthing sees it */
	ds_resume_record(st, ds_lang, &ds_before, ds_had);
	/* Sync's engine goes on, and the game's folders are scanned at once: its
	 * save leaves as it ends (src/syncd.h) */
	syncd_game_end(game_folder(s, sv_game(v, v->cursor)));
	/* ...and what it took goes to Immich */
	immichd_game_end();
	meshd_game_end();
	/* The zipped DS games DSperate unpacked beside this one, kept under its
	 * own frontend's cap, this game's copy kept (src/dscache.h) */
	if (!strcmp(s->tag, "NDS") && !strcmp(s->core, "dsperate")) {
		char romdir[CFG_STR * 2], dir[1024], keep[1200];
		int went = 0;
		unsigned long long freed;

		if (snprintf(romdir, sizeof romdir, "%s/%s", game_roms_root(s, sv_game(v, v->cursor)),
		             game_folder(s, sv_game(v, v->cursor))) < (int)sizeof romdir &&
		    dsc_dir(romdir, romfile, dir, sizeof dir) &&
		    dsc_image(romdir, romfile, keep, sizeof keep) &&
		    (freed = dsc_trim(dir, DSC_CAP, keep, &went)) > 0)
			fprintf(stderr, "dscache: %s: %d unpacked game%s removed, %llu MB given back\n",
			        dir, went, went == 1 ? "" : "s", freed >> 20);
	}

	/* The game has just written a fresh autosave preview. Throw the card's
	 * texture away so it picks that up - but only if the preview is what the
	 * card is drawn FROM.
	 *
	 * Box art comes first in the order a card finds its picture, so for a game
	 * that has it this used to rebuild the card from a file that had not
	 * changed, into a pixel-identical texture. That was always wasted work, and
	 * it was invisible while decoding blocked the frame: the card was back
	 * before anything drew. Since decoding moved to a worker, the card is
	 * genuinely absent for a few frames, and the one you just quit popped in
	 * while every card beside it was already there. The question was never
	 * "did the preview change", it is "is this card showing the preview". */
	{
		game_entry *g = sv_game(v, v->cursor);
		int o = shelf_owner(a, a->sys_cursor, v->cursor);

		if (!has_box_art(game_roms_root(&a->sys.systems[o], g), game_folder(&a->sys.systems[o], g), g->name)) {
			gridcovers_changed_one(a, a->sys_cursor, v->cursor);
			if (v->tex[v->cursor]) SDL_DestroyTexture(v->tex[v->cursor]);
			v->tex[v->cursor] = NULL;
		}
	}

	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	/* The idle clock is not restarted here, though it has been stopped for
	 * the whole session. idle_due notices the gap on its own, which is what
	 * stops this from being a list of places to remember. */

	/* A power-off from outside ends the game the same way: the system's
	 * shutdown TERMs this process and Diatom together (plastron's zyperos
	 * stop), and Diatom saves the game and its state on its way out - the
	 * kernel's at 115 C (an orderly power-off, src/heat.h), `poweroff` from
	 * a shell. That is a power-off mid-game,
	 * as POWER is, so the marker stays and the next start goes back into the
	 * game; it was cleared below as a return to the shelf. Marked as asked
	 * for (playing_mark_clean), as a crash or a power cut is not - except
	 * MENU+START's TERM (tools/zyhome.c), which is the way to the home. */
	if (access(plat_flag(ZYPEROS_POWEROFF_FLAG), F_OK) == 0 || want_quit) {
		if (access(plat_flag(CTL_HOME_FLAG), F_OK) != 0) playing_mark_clean();
		a->running = false;
		return;
	}
	/* Power was pressed during the game. The emulator no longer handles that
	 * key itself, so the press arrived here. */
	if (plat_run_power_pressed()) { power_off(a); return; }
	/* A TV came or went during it, which ended the game (diatom_wait): back
	 * into it on the display there is now, as after a power-off */
	if (plat_display_changed()) { display_handoff(a); return; }

	/* Past both power checks, so this is a real return to the shelf rather
	 * than a shutdown. Everything above leaves the marker standing, which is
	 * what makes the next boot able to tell them apart. */
	playing_clear();
	if (core_said) {
		/* It never ran: not first on Recents, and the reason on the screen */
		hometoast_about(TOASTART_CARD, TOAST_FAILED, title, core_msg, false);
	} else {
		/* The game just played first on Recents (src/homesys.h) */
		refresh_recents_shelf(a);
		const bool save_failed = srm_lost_take();
		*clean_stop = resident && plat_resident_started() && plat_resident_stop_asked() &&
		              !save_failed && !died && !start_failed && !own_end;
		if (save_failed) srm_lost_say();
	}
	if (ended_at_once)
		hometoast_about(TOASTART_CARD, TOAST_PLAIN, title, T(S_LAUNCH_ENDED), false);     /* by name: Recents may have moved the shelves */
	/* Its shots in Album's group on the home, the first one making it
	 * (DESIGN.md 11.68): added to its number, and no folder is read */
	shelf_album_pass(a);

	/* Its core's picks of the player's, asked about over the shelf once
	 * a start ended before its first frame (DESIGN.md 11.65): the question
	 * says what happened, never why */
	if (start_failed) {
		tick_theme(a);
		render(a);
		/* Its system where it is now: Recents or Screenshots may have come */
		o = sys_at_tag(a, tag);
		if (o < 0 || !coreopts_start_failed(a, &a->sys.systems[o], romfile))
			game_said(title, T(no_diatom ? S_LAUNCH_COULDNT_START : S_SYSMENU_CORE_SETTINGS_START));
	} else if (by_itself || no_diatom) {
		/* Back at the shelf with no press of the player's: said, so it does
		 * not look as if the game closed for no reason. Its auto state is
		 * untouched, and the next start goes on from it. */
		game_said(title, T(no_diatom ? S_LAUNCH_COULDNT_START : S_LAUNCH_STOPPED));
	}
	/* The shelf's first frame, not a screen over it: px2-open's commands
	 * wait for the shelf's own turn (ctl_shelf_turn) a moment later, as on
	 * every pass of the shelf's loop. Asked here as a screen's, they had
	 * "screen" for a status and busy for an open, for the 100 ms or so
	 * after every game's end */
	g_ctl_shelf_pass = true;
	tick_theme(a);
	g_ctl_shelf_pass = false;
	if (!*clean_stop || !multiplayer_next()) render(a);
	fprintf(stderr, "exit: back in %u ms\n", plat_now_ms() - t_back0);
}

/* The folder a clip's core writes its save in, emptied for each: nobody's */
#define CLIP_SAVES "/tmp/zyperos-clip"

static clip_end launch_clip_run(app *a, int own, const game_entry *g, const char *path, const char *name, const char *file, int nav,
                                void (*menu)(app *a, void *ctx), void *ctx, char *msg, size_t n)
{
	/* In the core it was made with, which can be another than the one the
	 * game is played with now */
	system_cfg sys = a->sys.systems[own];
	const system_cfg *s = &sys;
	char core[CFG_STR * 2], rom[LIB_PATH * 2], pv[LIB_PATH * 2], save[CFG_STR * 2], bios[CFG_STR * 2], bin[CFG_STR * 2];
	char keys[1000];
	const char *tmp = plat_flag(CLIP_SAVES);
	clip_end end = CLIP_END_NOT;
	unsigned long long have;
	gamefile_state gs;
	bios_result br;
	bool died, sent = false;

	snprintf(msg, n, "%s", T(S_LAUNCH_COULDNT_START));
	snprintf(sys.core, sizeof sys.core, "%s", file);
	snprintf(core, sizeof core, "%s/cores/%s_libretro.so", P_ROOT, s->core);
	snprintf(rom, sizeof rom, "%s/%s/%s", game_roms_root(s, g), game_folder(s, g), g->file);
	snprintf(save, sizeof save, "%s/Saves", P_CARD);
	snprintf(bios, sizeof bios, "%s/Bios", P_CARD);
	snprintf(bin, sizeof bin, "%s/zyrec", P_ROOT);
	if ((gs = gamefile_check(rom, &have)) != GAMEFILE_OK) {
		gamefile_message(gs, have, msg, n);
		return end;
	}
	if (bios_check_file(s, g->file, lib_is_disc(g->file), bios, &br) != BIOS_OK) {
		bios_message(&br, msg, n);
		return end;
	}
	if (!rm_tree(tmp) || mkdir(tmp, 0700) != 0) {
		fprintf(stderr, "clip: no folder for its save: %s: %s\n", tmp, strerror(errno));
		return end;
	}
	if (snprintf(keys, sizeof keys, "clip=%s\tclipnav=%d\tclipvhs=%d%s%s", path, nav, vidtape_on(VT_OF_CLIP), access(bin, X_OK) == 0 ? "\tclipenc=" : "",
	             access(bin, X_OK) == 0 ? bin : "") >= (int)sizeof keys) {
		fprintf(stderr, "clip: %s is too long a path\n", path);
		return end;
	}
	clipcontrols_run_key(a->r, name, keys, sizeof keys);
	fprintf(stderr, "clip: %s, of %s/%s on %s\n", path, game_system_folder(s, g), g->file, s->core);
	/* Nothing is earned in one: a game's set that is still being fetched, and
	 * an account's answer, would be handed to it as they land (on_game_tick) */
	g_game_set[0] = '\0';
	sync_abandon();
	g_watch_ms = 0;
	g_game_dual = two_screens(s);
	quick_none();
	nq_clear(&g_nq);
	pause_preview_path(pv, sizeof pv);
	uisound_release();
	albmend_stop();
	album_count_stop();
	bgm_hold(BGM_HOLD_GAME, true);
	plat_resident_quiet(aout_game_quiet(mp4c_playing()));
	plat_resident_low_battery(battery_level());
	if (game_resident()) {
		aout_before_launch();
		sync_game_begin(a);
		immichd_game_begin();
		meshd_game_begin();
		game_hand_over(a, own, s, g->file, g, save, tmp, "", false, false, false, keys);
		sent = plat_resident_send(&(plat_game_run){
		        .tag = s->tag, .core = core, .rom = rom, .option_key = N64_FRAMERATE,
		        .option_value = n64_framerate(db_lib(), s->tag, s->core, g->file), .preview = pv });
	}
	if (sent) {
		screen_shader_apply();
		game_look_send(a, own);
		game_idle_say(a);
		dlq_game(true);
		while (plat_resident_wait() == RES_PAUSED) {
			const char *why = plat_resident_paused_for();

			levels_game_paused(true);
			if (!strcmp(why, "quit")) gm_quit();
			else if (!strcmp(why, "reset")) game_reset_ask(a);
			else if (!strcmp(why, "lock")) game_lock(a);
			else if (!strcmp(why, "power")) { mk_lock_by_power(); game_lock(a); }
			else if (!strcmp(why, "lid")) game_lid(a);
			else menu(a, ctx);
			levels_game_paused(false);
		}
		dlq_game(false);
		screen_shader_apply();
		zn_game_over();
		zn_browser_stop();
	}
	died = sent && (plat_resident_crashed() || !plat_resident_ready());
	if (died && !plat_run_power_pressed() && !plat_terminating()) {
		if (!plat_resident_wait_gone(2000))
			fprintf(stderr, "resident emulator crashed and is still running after 2 s\n");
		else crashcode_start(CRASHCODE_DIATOM, NULL);
		respawn_resident(a);
	}
	{
		const char *go = plat_resident_clip_go(), *why = plat_resident_clip_why();

		if (!strcmp(go, "prev")) end = CLIP_END_PREV;
		else if (!strcmp(go, "next")) end = CLIP_END_NEXT;
		else if (!strcmp(go, "back")) end = CLIP_END_BACK;
		else if (!strcmp(why, "version")) snprintf(msg, n, "%s", T(S_ALBUM_CLIP_VERSION));
		else if (!strcmp(why, "saves")) snprintf(msg, n, "%s", T(S_ALBUM_CLIP_SAVES));
		else if (!strcmp(why, "broken")) snprintf(msg, n, "%s", T(S_ALBUM_CLIP_BROKEN));
		/* Quit, or the end of a game played on from it */
		else if (sent && !died && plat_resident_started()) end = CLIP_END_BACK;
		if (end == CLIP_END_NOT) fprintf(stderr, "clip: not shown: %s\n", why[0] ? why : plat_resident_error());
	}
	/* Its save was nobody's: nothing to say of it on the shelf */
	(void)srm_lost_take();
	(void)rm_tree(tmp);
	/* Quiet still for the clip it goes on to */
	if (end != CLIP_END_PREV && end != CLIP_END_NEXT) bgm_hold(BGM_HOLD_GAME, false);
	syncd_game_end(NULL);
	immichd_game_end();
	meshd_game_end();
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	/* The ways off, as a game's (launch_on_run), but none comes back into it */
	if (access(plat_flag(ZYPEROS_POWEROFF_FLAG), F_OK) == 0 || want_quit) {
		a->running = false;
		return CLIP_END_AWAY;
	}
	if (plat_run_power_pressed()) { power_off(a); return CLIP_END_AWAY; }
	if (plat_display_changed()) { display_handoff(a); return CLIP_END_AWAY; }
	return end;
}

clip_end launch_clip(app *a, int own, const game_entry *g, const char *path, const char *name, const char *file, int nav,
                     void (*menu)(app *a, void *ctx), void *ctx, char *msg, size_t n)
{
	clip_end end;

	stq_stand_back();
	late_work_game_open();
	end = launch_clip_run(a, own, g, path, name, file, nav, menu, ctx, msg, n);
	late_work_game_close();
	return end;
}
