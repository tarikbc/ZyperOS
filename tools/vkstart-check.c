/* A game whose Vulkan start crashed draws with OpenGL ES from then on, on this
 * handheld and until the next ZyperOS version (src/vkstart.h). The settings
 * store is a stand-in with one row; no SDL, no database. */
#include <stdio.h>
#include <string.h>

#include "../src/db.h"
#include "../src/vkstart.h"

static char g_key[600], g_val[64];
static int g_fails;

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
	if (strcmp(k, g_key)) return false;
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
	return g_fails ? 1 : 0;
}
