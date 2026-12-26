/* A game whose Vulkan start crashed draws with OpenGL ES from then on, on this
 * handheld and until the next ZyperOS version (src/vkstart.h). The settings
 * store is a stand-in with one row; no SDL, no database. */
#include <stdio.h>
#include <string.h>

#include "../src/db.h"
#include "../src/vkstart.h"

static char g_key[600], g_val[64];
static int g_fails;
static bool g_stuck;   /* the store takes no write */

db *db_dev(void) { return NULL; }
bool db_set_str(db *d, const char *k, const char *v)
{
	(void)d;
	snprintf(g_key, sizeof g_key, "%s", k);
	snprintf(g_val, sizeof g_val, "%s", v);
	return true;
}
bool db_get_str(db *d, const char *k, char *out, size_t n, const char *def)
{
	const bool has = g_key[0] && !strcmp(k, g_key);

	(void)d;
	snprintf(out, n, "%s", has ? g_val : def);
	return has;
}
bool db_del(db *d, const char *k)
{
	(void)d;
	if (g_stuck) return false;
	if (strcmp(k, g_key)) return true;   /* no such row: done, as SQLite says */
	g_key[0] = '\0';
	return true;
}

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) g_fails++;
}

int main(void)
{
	ck(!vkstart_failed("PSP", "Game.cso", "1.1.3"), "a game that never crashed is tried on Vulkan");
	vkstart_note("PSP", "Game.cso", "1.1.3");
	ck(vkstart_failed("PSP", "Game.cso", "1.1.3"), "its Vulkan start crashed: OpenGL ES from then on");
	ck(!vkstart_failed("PSP", "Other.cso", "1.1.3"), "another game is not touched");
	ck(!vkstart_failed("PSP", "Game.cso", "1.1.4") && !g_key[0], "a new version tries again, and the row goes");
	vkstart_note("PSP", "Game.cso", "1.1.4");
	vkstart_forget("PSP", "Other.cso");
	ck(vkstart_failed("PSP", "Game.cso", "1.1.4"), "another game's row let go: this one stays");
	vkstart_forget("PSP", "Game.cso");
	ck(!vkstart_failed("PSP", "Game.cso", "1.1.4") && !g_key[0],
	   "let go, as its crash was a damaged file's: Vulkan again on the same version");

	/* Core Settings (src/coreopts_page.c): the row says what runs, and the
	 * player's own choice of Vulkan is the way back */
#define B "ppsspp_backend"
#define SHOWN(file, opt, value) vkstart_shown("PSP", file, "1.1.3", opt, value)
	ck(!strcmp(SHOWN("Game.cso", B, "vulkan"), "vulkan"), "a game with no note: the row says Vulkan");
	vkstart_note("PSP", "Game.cso", "1.1.3");
	ck(!strcmp(SHOWN("Game.cso", B, "vulkan"), "opengl"), "with one it says OpenGL, which runs");
	ck(!strcmp(SHOWN("Other.cso", B, "vulkan"), "vulkan"), "another game's row still says Vulkan");
	ck(!strcmp(SHOWN("Game.cso", B, "none"), "none") && !strcmp(SHOWN("Game.cso", "ppsspp_x", "vulkan"), "vulkan"),
	   "another choice, and another option, are shown as they are");
	ck(vkstart_picked("PSP", "Game.cso", B, "opengl") && vkstart_failed("PSP", "Game.cso", "1.1.3"),
	   "OpenGL chosen by hand leaves the note");
	ck(vkstart_picked("PSP", "Game.cso", "ppsspp_x", "vulkan") && vkstart_failed("PSP", "Game.cso", "1.1.3"),
	   "so does another option");
	ck(vkstart_picked("PSP", "Other.cso", B, "vulkan") && vkstart_failed("PSP", "Game.cso", "1.1.3"),
	   "so does Vulkan chosen in another game");
	g_stuck = true;
	ck(!vkstart_picked("PSP", "Game.cso", B, "vulkan") && vkstart_failed("PSP", "Game.cso", "1.1.3"),
	   "a write that fails is said, and the note stays");
	g_stuck = false;
	ck(vkstart_picked("PSP", "Game.cso", B, "vulkan") && !vkstart_failed("PSP", "Game.cso", "1.1.3"),
	   "Vulkan chosen in the game: offered Vulkan again");
	vkstart_note("PSP", "Game.cso", "1.1.3");
	ck(vkstart_failed("PSP", "Game.cso", "1.1.3"), "it crashes again: the note is back");
	return g_fails ? 1 : 0;
}
