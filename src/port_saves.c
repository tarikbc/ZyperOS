/* SPDX-License-Identifier: GPL-3.0-only */
#include "port_saves.h"

#include "app.h"
#include "game_menu.h"
#include "i18n.h"
#include "launch_screen.h"
#include "platform.h"
#include "pminstall.h"
#include "portmenu.h"
#include "procstates.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char g_stem[LIB_PATH * 2];
static bool g_here, g_took;
/* Undo Load's state, read once: the menu asks in every frame, and it changes
 * only with a save or a load of its own */
static const char *g_undo;
static bool g_undo_read;
static char g_taken[LIB_PATH * 2];   /* whose Auto state this start took */

/* ---- the hand-over ---- */

/* Where a port's states go, less the slot: beside every other game's, as
 * slot_state_path names them */
static void stem_of(const char *folder, const char *file, char *out, size_t n)
{
	const char *base = strrchr(file, '/');

	snprintf(out, n, "%s/.zyperos/%s/%s", P_SHARED, folder, base ? base + 1 : file);
}

bool port_saves_has(const system_cfg *s, const char *file)
{
	char list[LIB_PATH];

	/* The Ports shelf's alone: a store app runs as a port does, and its
	 * box lives in mounts a state cannot bring back. And not PortMaster */
	if (strcmp(s->core, PORT_CORE) || !strcmp(s->tag, "APPS") || !strcasecmp(file, PM_SCRIPT)) return false;
	snprintf(list, sizeof list, "%s/portstates.txt", P_ROOT);
	return !access(ps_helper(), X_OK) && procstates_here() && ps_listed(list, file);
}

bool port_saves_resume(const system_cfg *s, const char *folder, const char *file)
{
	char stem[LIB_PATH * 2];

	if (!port_saves_has(s, file)) return false;
	stem_of(folder, file, stem, sizeof stem);
	return keep_ready(stem);
}

bool port_saves_hand(const system_cfg *s, const char *folder, const char *file, bool fresh, bool back,
                     const char *record)
{
	char stem[LIB_PATH * 2], state[KEEP_PATH], dir[LIB_PATH * 2];
	bool ready, ok;
	FILE *f;

	g_taken[0] = '\0';
	unlink(plat_flag(PORT_STATES_FILE));
	unlink(plat_flag(PORT_STATES_GAME));
	unlink(plat_flag(PORT_BACK_FILE));
	if (strcmp(s->core, PORT_CORE)) return false;
	stem_of(folder, file, stem, sizeof stem);
	ready = keep_ready(stem);
	/* Taken by this start whether or not it is resumed, and whether or not
	 * this port still has states: what is played now is newer. With no
	 * mark on the card a later start could put old saves back, so the port
	 * then runs without states, as before them */
	if (port_saves_has(s, file)) {
		snprintf(dir, sizeof dir, "%s/.zyperos", P_SHARED);
		mkdir(dir, 0755);
		snprintf(dir, sizeof dir, "%s/.zyperos/%s", P_SHARED, folder);
		mkdir(dir, 0755);
		const int begun = keep_begin(stem, plat_flag(PORT_STATES_GAME));

		if ((ok = begun >= 0)) ready = begun;
	} else {
		ok = !ready || keep_take(stem);
		if (ok && ready) snprintf(g_taken, sizeof g_taken, "%s", stem);
		if (ok) return false;
	}
	if (!ok) {
		fprintf(stderr, "port states: %s.auto.state cannot be marked as used; no states this time\n", stem);
		return false;
	}
	if (ready) snprintf(g_taken, sizeof g_taken, "%s", stem);
	f = fopen(plat_flag(PORT_STATES_FILE ".tmp"), "w");
	back = back && ready && !fresh;
	ok = f && fprintf(f, "%s\n%s\n%s\n%s\n%s\n", stem, ready && !fresh ? keep_path(stem, "auto", state) : "",
	                  ready ? "taken" : "", back ? "back" : "", record) > 0;
	if (f && fclose(f) != 0) ok = false;
	if (!ok || rename(plat_flag(PORT_STATES_FILE ".tmp"), plat_flag(PORT_STATES_FILE)) != 0) {
		fprintf(stderr, "port states: couldn't write %s\n", PORT_STATES_FILE);
		unlink(plat_flag(PORT_STATES_FILE ".tmp"));
		return false;
	}
	fprintf(stderr, "port states: %s%s\n", stem, back ? ", back after the power-off" : ready && !fresh ? ", resumed" : "");
	return true;
}

bool port_saves_back(void) { return ps_back(plat_flag(PORT_STATES_FILE)); }

bool port_saves_back_failed(ps_code *code)
{
	char word[32], line[64], stem[LIB_PATH * 2];

	if (!ps_back_failed(plat_flag(PORT_BACK_FILE), word, sizeof word, stem, sizeof stem)) return false;
	snprintf(line, sizeof line, "no %s", word);
	*code = ps_code_of(line);
	/* Nothing ran: what this start took is there for the next A */
	if (stem[0]) keep_give(stem);
	return true;
}

void port_saves_off(void)
{
	if (g_here && ps_off(plat_flag(PORT_STATES_FILE))) fprintf(stderr, "port states: the next start goes back into it\n");
}

void port_saves_unhand(void)
{
	unlink(plat_flag(PORT_STATES_FILE));
	unlink(plat_flag(PORT_STATES_GAME));
	if (g_taken[0]) keep_give(g_taken);
	g_taken[0] = '\0';
}

/* ---- in the menu ---- */

void port_saves_open(void)
{
	g_here = ps_handed(plat_flag(PORT_STATES_FILE), g_stem, sizeof g_stem, &g_took);
	g_undo_read = false;
}

bool port_saves_here(void) { return g_here; }

/* Undo Load's state; NULL for none */
static const char *undo_name(void)
{
	if (!g_undo_read) {
		g_undo = keep_undo(g_stem, plat_flag(PORT_STATES_GAME));
		g_undo_read = true;
	}
	return g_undo;
}

/* A slot's state, less the ending: Undo Load's is the one there is to undo */
static const char *slot_name(int slot, char num[8])
{
	const char *undo;

	if (slot == SLOT_AUTO) return "auto";
	if (slot == SLOT_UNDO) {
		undo = undo_name();
		return undo ? undo : "undo";
	}
	snprintf(num, 8, "%d", slot);
	return num;
}

static void slot_path(int slot, const char *end, char *out, size_t n)
{
	char num[8];

	snprintf(out, n, "%s.%s.%s", g_stem, slot_name(slot, num), end);
}

void port_saves_slot(int slot, char *state, size_t n, char *pic, size_t pn)
{
	if (state) slot_path(slot, "state", state, n);
	if (pic) slot_path(slot, "png", pic, pn);
}

bool port_saves_has_undo(void)
{
	return g_here && undo_name() != NULL;
}

const char *port_saves_why(ps_code code, bool saving)
{
	switch (code) {
	case PS_starting: return T(S_PORTSAVE_STARTING);
	case PS_noanswer: return T(S_PORTSAVE_LOADING);
	case PS_full:     return T(S_PORTSAVE_FULL);
	case PS_system:   return T(S_PORTSAVE_SYSTEM);
	case PS_foreign:  return T(S_PORTSAVE_FOREIGN);
	case PS_damaged:  return T(S_PORTSAVE_DAMAGED);
	case PS_newer:    return T(S_POPUP_SAVECHANGED_BODY);
	case PS_video:    if (saving) return T(S_PORTSAVE_VIDEO); break;
	case PS_memory:   return saving ? T(S_PORTSAVE_MEMORY) : T(S_PORTSAVE_MEMORY_LOAD);
	default: break;
	}
	return saving ? T(S_PORTSAVE_FAILED) : T(S_PORTSAVE_FAILED_LOAD);
}

const char *port_saves_why_ends(ps_code code, char *out, size_t n)
{
	return i18n_sentence(port_saves_why(code, true), out, n);
}

const char *port_saves_then(ps_code code, bool saving)
{
	const str_id plain = saving ? S_PORTSAVE_FAILED : S_PORTSAVE_FAILED_LOAD;
	const char *why = port_saves_why(code, saving);

	/* No reason but that it did not: what to do */
	if (!strcmp(why, T(plain))) return saving ? T(S_PORTSAVE_FAILED_DO) : T(S_PORTSAVE_FAILED_LOAD_DO);
	return why;
}

/* One ask, drawn through. True when the answer starts with `good` */
static bool ask(const char *line, const char *good, int ms, port_saves_draw draw, void *ctx, ps_code *code)
{
	const unsigned t0 = plat_now_ms();
	char ans[256] = "";
	ps_call c;
	int r;

	if (!ps_ask(&c, line)) {
		fprintf(stderr, "port states: no helper at %s\n", ps_sock());
		*code = PS_failed;
		return false;
	}
	while ((r = ps_answer(&c, ans, sizeof ans, draw ? 0 : ms)) == 0 && draw && plat_now_ms() - t0 < (unsigned)ms)
		draw(ctx);
	ps_end(&c);
	fprintf(stderr, "port states: %.40s: %s, %u ms\n", line, r == 1 ? ans : r ? "the helper is gone" : "no answer",
	        plat_now_ms() - t0);
	if (r == 1 && !strncmp(ans, good, strlen(good))) return true;
	/* Gone in the middle is no "no": what it did until then is not known */
	*code = r == 1 ? ps_code_of(ans) : PS_hung;
	return false;
}

bool port_saves_can(ps_code *code)
{
	return ask("can", "yes", PS_CAN_MS, NULL, NULL, code);
}

/* A save, and again for as long as the card is full and an older state that
 * nobody asked for can make room (src/portkeep.h) */
static bool ask_save(const char *line, const char *held, port_saves_draw draw, void *ctx, ps_code *code)
{
	bool ok;

	while (!(ok = ask(line, "saved", PS_SAVE_MS, draw, ctx, code)))
		if (*code != PS_full || !keep_clean(g_stem, plat_flag(PORT_STATES_GAME), held)) break;
	g_undo_read = false;
	return ok;
}

/* The picture after its state: a slot with a state is a slot to load, with an
 * old picture or none. The old one goes first, so it never stands for a
 * moment it does not show */
static void slot_picture(int slot)
{
	char pic[LIB_PATH * 2 + 32];

	slot_path(slot, "png", pic, sizeof pic);
	keep_drop_picture(pic);
	if (!ps_picture(plat_flag(PORT_MENU_STILL), pic)) fprintf(stderr, "port states: no picture at %s\n", pic);
}

bool port_saves_save(int slot, port_saves_draw draw, void *ctx, ps_code *code)
{
	char line[LIB_PATH * 2 + 64];

	snprintf(line, sizeof line, "save ");
	slot_path(slot, "state", line + 5, sizeof line - 5);
	if (!ask_save(line, NULL, draw, ctx, code)) return false;
	slot_picture(slot);
	return true;
}

/* The game as it is, whole on the card under a name of its own */
static bool save_now(const char *held, port_saves_draw draw, void *ctx, ps_code *code)
{
	char line[KEEP_PATH + 64], now[KEEP_PATH];

	*code = PS_full;
	while (!keep_now(g_stem, plat_flag(PORT_STATES_GAME), now))
		if (!keep_clean(g_stem, plat_flag(PORT_STATES_GAME), held)) {
			/* What is in its way may not go: no room on the card is
			 * not why */
			if (keep_there(now)) *code = PS_failed;
			g_undo_read = false;
			return false;
		}
	keep_ask(g_stem, now, line);
	if (!ask_save(line, held, draw, ctx, code)) return false;
	keep_saved(g_stem);
	return true;
}

bool port_saves_load(int slot, port_saves_draw draw, void *ctx, ps_code *code)
{
	const char *game;
	char line[LIB_PATH * 2 + 64], num[8], name[16];
	bool ok;

	snprintf(name, sizeof name, "%s", slot_name(slot, num));
	/* On the card before the load changes anything, a port's own save files
	 * too; without it there is no load */
	if (!save_now(name, draw, ctx, code)) return false;
	snprintf(line, sizeof line, "load %s.%s.state", g_stem, name);
	ok = ask(line, "loaded", PS_SAVE_MS, draw, ctx, code);
	/* Asked for after the wait, whose frames ask for names of their own: a
	 * check's (ZYPEROS_FLAG_DIR) is one of four that plat_flag uses in turn */
	game = plat_flag(PORT_STATES_GAME);
	/* Done, or nobody knows: it is settled when the port was told to go on
	 * (portkeys). A "no" is the game as it was */
	if (ok || *code == PS_hung) keep_loading(game, ok ? name : KEEP_WHAT);
	else {
		keep_went(g_stem, game, 0);
		/* Undo Load then offers the next one */
		if (*code == PS_damaged) keep_damaged(g_stem, game, name);
	}
	g_undo_read = false;
	return ok;
}

bool port_saves_waits(void)
{
	return g_here && keep_waits(plat_flag(PORT_STATES_GAME));
}

bool port_saves_auto(bool waiting, port_saves_draw draw, void *ctx, ps_code *code)
{
	bool saved = false;

	*code = PS_failed;
	/* Over one with nothing on the display (Keep Waiting) only asked: still
	 * starting, or between two pictures of its own, it cannot be saved */
	if (waiting) port_saves_can(code);
	else if ((saved = save_now(NULL, draw, ctx, code))) {
		/* It waits for the next start when it could not get its place */
		if ((saved = keep_ended(g_stem, plat_flag(PORT_STATES_GAME)))) slot_picture(SLOT_AUTO);
		else *code = PS_failed;
	}
	/* Never drew: what this start took is still the newest there is. The
	 * helper's word for it, not the display's: a port that was played and
	 * has let go of it for a moment must not go back to an older state */
	if (!saved && g_took && *code == PS_starting) keep_give(g_stem);
	return saved;
}
