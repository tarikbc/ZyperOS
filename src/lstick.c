/* SPDX-License-Identifier: GPL-3.0-only */
/* Left Stick as D-pad: see lstick.h. */
#include "lstick.h"

#include <stdio.h>
#include <string.h>

#include "db.h"
#include "library.h"

/* As long as a game's whole key, so a long name is never cut: Rename and
 * Delete Game build the same key whole (src/gamern.c, src/gamedel.c) */
#define KEY_MAX (64 + LIB_PATH + 8)

bool lstick_here(const device_profile *p)
{
	return p && p->input.stick[DEV_STICK_L].present;
}

bool lstick_offered(const system_cfg *s, const device_profile *p)
{
	return s && s->lstick_dpad && lstick_here(p);
}

const char *lstick_run_key(const system_cfg *s, bool here, bool on)
{
	return s && s->lstick_dpad && here && on ? "lstick=dpad" : "";
}

bool lstick_base(void)
{
	char v[8];

	if (!db_dev() || !db_get_str(db_dev(), LSTICK_KEY, v, sizeof v, NULL)) return true;
	return strcmp(v, "off") != 0;
}

static void key_of(const char *tag, const char *file, char *out, size_t n)
{
	if (file && file[0]) snprintf(out, n, "lstick.%s.%s", tag, file);
	else                 snprintf(out, n, "lstick.%s", tag);
}

bool lstick_own(const char *tag, const char *file, bool *on)
{
	char key[KEY_MAX], v[8];

	if (!tag || !tag[0] || !db_lib()) return false;
	key_of(tag, file, key, sizeof key);
	if (!db_get_str(db_lib(), key, v, sizeof v, NULL)) return false;
	/* A word a newer release wrote is no value here: the fallback */
	if (!strcmp(v, "on"))  { *on = true;  return true; }
	if (!strcmp(v, "off")) { *on = false; return true; }
	return false;
}

bool lstick_fallback(const char *tag, const char *file)
{
	bool on;

	if (file && file[0] && lstick_own(tag, NULL, &on)) return on;
	return lstick_base();
}

bool lstick_scope(const char *tag, const char *file)
{
	bool on;

	return lstick_own(tag, file, &on) ? on : lstick_fallback(tag, file);
}

void lstick_put(const char *tag, const char *file, bool on)
{
	char key[KEY_MAX];

	if (!tag || !tag[0] || !db_lib()) return;
	key_of(tag, file, key, sizeof key);
	if (on == lstick_fallback(tag, file)) db_del(db_lib(), key);
	else                                 db_set_str(db_lib(), key, on ? "on" : "off");
}

bool lstick_game(const system_cfg *s, const char *file, const device_profile *p)
{
	return lstick_offered(s, p) && lstick_scope(s->tag, file);
}
