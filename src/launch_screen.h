/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LAUNCH_SCREEN_H
#define ZYPEROS_LAUNCH_SCREEN_H

/* Launching: a game handed to Diatom, a port or a standalone program
 * handed to launch.sh, the resident emulator brought back, and Install
 * PortMaster's page (src/pminstall.h, DESIGN.md 11.32). The code is
 * src/launch_screen.c. */
#include "app.h"
#include "panel.h"
#include "pico8.h"
#include "pminstall.h"

/* Left by launch_port for the launcher launch.sh starts after the port, so it
 * opens on the game list the port was started from rather than on the systems
 * shelf - which is where a game in Diatom comes back to, since this process
 * never stops for one. Under /tmp, so a boot never sees one: a power-off in the
 * middle of a port starts on the shelf, as every boot does. (In
 * ZYPEROS_FLAG_DIR on a computer, plat_flag, so a check's port leaves the
 * computer's /tmp alone.) */
#define PORT_RETURN  "/tmp/zyperos_port_return"

enum { PM_SHOT_RUNNING = 1, PM_SHOT_NONET = 2, PM_SHOT_NOPYTHON = 4, PM_SHOT_INSTALLED = 8,
       PM_SHOT_REPAIR = 16, PM_SHOT_FAILED = 32, PM_SHOT_CARD = 64,
       PM_SHOT_NEEDS = 128 };

/* What main.c uses of it; each is described where it is defined */
extern int g_pm_shot;
/* --pico8-page: a host shot of the page A opens on Splore while your PICO-8
 * is not on the card */
extern bool g_p8_shot;
void p8_page_shot(app *a);
extern int g_p8_said_shot;
void p8_said_shot(app *a, int k);
/* What became of a PICO-8 zip copied by hand, in p8_take_message's words */
void p8_say(p8_take how, const char *said);
const pm_view *pm_view_read(const system_cfg *s, bool now);
SDL_Texture *pm_icon_tex(app *a);
void pm_install_screen(app *a, const system_cfg *s, bool repair, const char *failed,
                       bool crashed);
void pm_after_run(app *a);
void port_after_run(app *a);
void launch(app *a);
/* For a match (src/multiplayer_local.c), what a game to play has of the player's:
 * RUN's keys for the buttons, the motor and MENU, after the ones in `keys`, with
 * the button map beside them, `romfile` "" for the system's; and the look of the
 * system at `o`, once it runs. */
void game_match_keys(const system_cfg *s, const char *romfile, char *keys, size_t n, char *map, size_t mapn);
void game_look_send(app *a, int o);
/* The card did not take the save of the game that ended (srm_lost_take), said
 * on the shelf */
void srm_lost_say(void);
/* A clip of a rewind (diatom/src/clipfile.h), shown by Diatom in the game's
 * own core: `file` that core's name, `own` the game's shelf and entry, `nav` 1
 * for a clip before it, 2 for one after it. No play of the game: no time
 * played, no resume, no save, no achievement, and it is not the one a
 * power-off goes back into. `menu` is asked for its menu while it is paused.
 * CLIP_END_NOT with why in `msg`; CLIP_END_AWAY for a power-off, a TV or the
 * launcher's own end, which it has dealt with. */
typedef enum { CLIP_END_BACK, CLIP_END_PREV, CLIP_END_NEXT, CLIP_END_NOT, CLIP_END_AWAY } clip_end;
clip_end launch_clip(app *a, int own, const game_entry *g, const char *path, const char *name, const char *file, int nav,
                     void (*menu)(app *a, void *ctx), void *ctx, char *msg, size_t n);
/* A port's Graphics (src/portgfx.h): the word it starts with, "opengl" or
 * "vulkan", for the port `file` of the shelf `s` in `root`/`folder`; ""
 * for a port with no choice (one that src/portvk.h finds unable to, one with
 * save states, or a system with no Vulkan for ports), and for what is no port. port_graphics_step keeps the other one
 * for it (zyperos.db; nothing kept for the one it starts with unasked). */
const char *port_graphics(const system_cfg *s, const char *root, const char *folder, const char *file);
void port_graphics_step(const system_cfg *s, const char *root, const char *folder, const char *file);
/* A port put back to OpenGL after a start with Vulkan that drew nothing: said
 * on its shelf, where the player is back, in Zyper's slab, and only for the
 * game under the cursor, the one that was started. On any other start one look
 * for the note in the flags. */
void port_graphics_said(app *a);
/* A system on another of its cores for one launch, and back on its own after:
 * by its tag, as the play can put a shelf on the home or take one off it
 * (sys_at_tag), and only while it is still on the one it was lent. */
typedef struct {
	char tag[CFG_STR], was[CFG_STR], lent[CFG_STR];
} core_loan;
void core_lend(app *a, int sys, const char *core, core_loan *l);
void core_return(app *a, const core_loan *l);

/* An app from the Apps shelf, by its id, handed to launch.sh as a port is
 * (APP_REQUEST): true when it was, and the launcher is on its way out */
bool launch_app(app *a, const char *id, const char *display);
/* A resume that will not be gone on from, kept from the auto state the game
 * writes as it ends: one the start does not hand Diatom, or one its core
 * refused (Diatom's REFUSED, on_game_tick) */
void keep_refused_resume(const char *st);
/* The launch's core was named for it (px2-open's open, ctl_open_now): a
 * game's own core (core_game_get) does not stand in for it */
extern bool g_launch_core_named;

/* What your PICO-8's programs beside it are handed (src/portmenu.h,
 * src/p8pad.h), for the cart `file` of the PICO-8 shelf `s` (its file in the
 * shelf's folder, SPLORE_FILE for Splore): the hotkeys in force and where a
 * screenshot goes, to PORT_KEYS_FILE for portkeys, `shots` NULL keeping the
 * folder the file already says (the in-game menu, which has no shelf to
 * name the cart by); and the pad's mapping line from the buttons in force,
 * to P8_PAD_FILE for PICO-8.sh. Each written whole and renamed in. */
void p8_keys_save(const system_cfg *s, const char *file, const char *shots);
/* Where MENU's screenshot goes over a port that is not your PICO-8, to
 * PORT_KEYS_FILE for portkeys, its one line */
void port_shots_save(const char *shots);
void p8_pad_save(const system_cfg *s, const char *file);
/* What p8_pad_save writes, into `text` of `n` (P8_PAD_TEXT holds it): the
 * pad's lines with the buttons and Left Stick as D-pad in force. False,
 * `text` "", where there is no line to write. The in-game menu over the
 * cart compares it as it opens and ends (src/ingame_screen.c). */
#define P8_PAD_TEXT 1220
bool p8_pad_text(const system_cfg *s, const char *file, char *text, size_t n);

#endif
