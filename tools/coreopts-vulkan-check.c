/* SPDX-License-Identifier: GPL-3.0-only */
/* Core Settings over a PSP game whose Vulkan start crashed (src/vkstart.h):
 * the page itself (src/coreopts_page.c), its keys and its Reset, with a real
 * settings store and a stand-in for the emulator that runs the game. No
 * window: nothing is drawn. */
#include <sqlite3.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/coreopts_page.c"
#include "../src/vkstart.h"

#define GAME "Tekken 6 (USA).iso"
#define OTHER "LocoRoco (USA).iso"
#define KEY "ppsspp_backend"

static int g_fails;
static char g_sent[256];   /* the last SETOPT */

/* What the page asks of the launcher */
const char *P_ROOT = "/nonexistent", *P_USERDATA = "/nonexistent";
const char *i18n_blob = "";
static const uint32_t g_words[S_COUNT];
const uint32_t *i18n_off = g_words;
bool plat_resident_ready(void) { return true; }
bool plat_resident_options(void (*fn)(const char *line, void *ctx), void *ctx, int ms)
{
	(void)ms;
	fn("OPTION\tkey=" KEY "\tvalue=vulkan\tdefault=auto\tvalues=auto|opengl|vulkan|none\tdesc=Backend", ctx);
	fn("OPTION\tkey=ppsspp_fast_memory\tvalue=enabled\tdefault=enabled\tvalues=enabled|disabled\tdesc=Fast Memory", ctx);
	return true;
}
bool plat_resident_line(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(g_sent, sizeof g_sent, fmt, ap);
	va_end(ap);
	return true;
}
/* The RK3326 handhelds' default, under the player's row */
const char *plat_coreopt_default(const char *tag, const char *opt)
{
	return !strcmp(tag, "PSP") && !strcmp(opt, KEY) ? "vulkan" : NULL;
}
int plat_coreopt_count(const char *tag) { return !strcmp(tag, "PSP") ? 1 : 0; }
const char *plat_coreopt(const char *tag, int i)
{
	static char kv[160];
	char v[128];

	(void)tag; (void)i;
	db_get_str(db_lib(), "coreopt.PSP." KEY, v, sizeof v, "vulkan");
	snprintf(kv, sizeof kv, KEY "=%s", v);
	return kv;
}
void plat_coreopts_invalidate(void) {}

/* And the rest of the page, which this check never comes to */
void plat_note_power_pressed(void) {}
int  core_offered_count(const system_cfg *s) { (void)s; return 0; }
bool core_offered_at(const system_cfg *s, int i, char *out, int cap)
{
	(void)s; (void)i; (void)out; (void)cap;
	return false;
}
void cq_text(cq_id q, char *out, size_t n, ...) { (void)q; if (n) out[0] = '\0'; }
bool confirm_ask(app *a, cq_id q, const char *text) { (void)a; (void)q; (void)text; return false; }
bool confirm_ask_over(app *a, cq_id q, const char *text, const menu_style *over, void *ctx)
{
	(void)a; (void)q; (void)text; (void)over; (void)ctx;
	return false;
}
menu_exit menu_run(app *a, const menu_style *st, menu_build_fn build, menu_key_fn on_key, void *ctx)
{
	(void)a; (void)st; (void)build; (void)on_key; (void)ctx;
	return (menu_exit){ 0 };
}
void menu_draw(app *a, const char *heading, const menu_row *rows, int n, int sel, int fixed_w, unsigned accent)
{
	(void)a; (void)heading; (void)rows; (void)n; (void)sel; (void)fixed_w; (void)accent;
}
void uisound_play(ds_sound s) { (void)s; }
void ui_scrim(SDL_Renderer *r, int game) { (void)r; (void)game; }
void paused_backdrop(app *a, SDL_Texture *bg, float k) { (void)a; (void)bg; (void)k; }
int  gm_width(app *a) { (void)a; return 0; }

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) g_fails++;
}

static coreopts_ui g_ui;

/* The handheld's own database stops taking writes, and takes them again: a
 * trigger, as db.h gives no way to its handle */
static void stuck(bool on)
{
	sqlite3 *h = *(sqlite3 **)db_dev();   /* struct db's one member (src/db.c) */

	sqlite3_exec(h, on ? "CREATE TRIGGER stuck BEFORE DELETE ON settings BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
	                   : "DROP TRIGGER stuck;", NULL, NULL, NULL);
}

/* The page opened over `file`, and what its first row says */
static const char *row(const char *file)
{
	menu_row rows[CODEFS_MAX + 4];

	coreopts_ui_finish(&g_ui);
	coreopts_ui_init(&g_ui, "PSP", "ppsspp", file);
	coreopts_ui_rows(&g_ui, rows, CODEFS_MAX + 4);
	return g_ui.cur[0];
}
static bool noted(const char *file) { return vkstart_failed("PSP", file, ZYPEROS_VERSION); }
static bool own_row(void) { return db_has(db_lib(), "coreopt.PSP." KEY); }

int main(void)
{
	if (!db_init(":memory:", ":memory:", NULL)) { printf("no store\n"); return 1; }

	ck(!strcmp(row(GAME), "vulkan") && !g_ui.own, "a game that never crashed: Vulkan, nothing to reset");
	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	vkstart_note("PSP", OTHER, ZYPEROS_VERSION);
	ck(!strcmp(row(GAME), "opengl"), "its Vulkan start crashed: the row says OpenGL");
	ck(g_ui.own, "and Reset Core Settings is live");
	ck(!strcmp(row("Third.iso"), "vulkan") && !g_ui.own, "a game with no note: Vulkan, nothing to reset");

	row(GAME);
	coreopts_ui_key(&g_ui, IN_RIGHT, 1);
	ck(noted(GAME), "another option changed: the note stays");
	coreopts_ui_key(&g_ui, IN_LEFT, 1);

	row(GAME);
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(!strcmp(g_ui.cur[0], "vulkan") && !noted(GAME), "one press to Vulkan: the note is gone");
	ck(noted(OTHER), "another game's stays");
	ck(!own_row(), "and no choice is kept for every PSP game, as Vulkan is the default");
	ck(!strcmp(row(GAME), "vulkan"), "the page opened again says Vulkan");

	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	ck(!strcmp(row(GAME), "opengl") && noted(GAME), "it crashes again: OpenGL again");
	coreopts_ui_reset(&g_ui);
	ck(!noted(GAME) && noted(OTHER) && !strcmp(g_ui.cur[0], "vulkan") && !g_ui.own,
	   "Reset Core Settings: this game's note is gone, another's stays, the row says Vulkan");

	/* A store that takes no write */
	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	row(GAME);
	stuck(true);
	g_sent[0] = '\0';
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(!strcmp(g_ui.cur[0], "opengl") && noted(GAME) && !g_sent[0],
	   "a write that fails: the note stays, the row still says OpenGL, nothing is sent");
	coreopts_ui_reset(&g_ui);
	ck(!strcmp(g_ui.cur[0], "opengl") && noted(GAME) && g_ui.own, "the same for Reset");
	stuck(false);

	/* OpenGL chosen by hand is every PSP game's, as before */
	vkstart_picked("PSP", GAME, KEY, "vulkan");
	row(GAME);
	coreopts_ui_key(&g_ui, IN_LEFT, 0);
	ck(own_row() && !strcmp(row("Third.iso"), "opengl"), "OpenGL chosen by hand: for every PSP game");
	coreopts_ui_finish(&g_ui);
	return g_fails ? 1 : 0;
}
