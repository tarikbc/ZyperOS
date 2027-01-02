/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_PROFILES_H
#define ZYPERNET_PROFILES_H

#include "zypernet.h"
#include <strings.h>

/* Wire IDs are stable. Radio profiles never enter the controller timeline.
 * A remote peer can select a known ID but cannot supply a path or plugin. */
enum { ZN_DS = 6 };
typedef enum { MP_SHARED, MP_LINKED, MP_RADIO } mp_transport;
typedef struct {
	const char *tag, *core, *system, *ext, *alias;
	mp_transport transport;
	/* Two handhelds link this system's own cable: each runs a game of its own
	 * here, with its own save, on this core. Everybody else who plays two has
	 * both consoles on one handheld, in `library`. NULL for a system without. */
	const char *cable;
	const char *library, *game;
} mp_profile;

#define ZN_ENTRY(tag, core, system, ext, alias, mode, cable) \
	{tag, core, system, ext, alias, mode, cable, core "_libretro.so", "game." ext}
static const mp_profile zn_profiles[] = {
	[ZN_NES]  = ZN_ENTRY("NES", "fceumm",           "nes",  "nes", NULL,   MP_SHARED, NULL),
	[ZN_SNES] = ZN_ENTRY("SFC", "snes9x2010",       "snes", "sfc", ".smc", MP_SHARED, NULL),
	[ZN_GBA]  = ZN_ENTRY("GBA", "mgba_zypernet",    "gba",  "gba", ".agb", MP_LINKED, NULL),
	[ZN_GB]   = ZN_ENTRY("GB",  "mgba_zypernet",    "gb",   "gb",  ".dmg", MP_LINKED, "gambatte"),
	[ZN_GBC]  = ZN_ENTRY("GBC", "mgba_zypernet",    "gbc",  "gbc", ".cgb", MP_LINKED, "gambatte"),
	[ZN_DS]   = ZN_ENTRY("NDS", "dsperate_zypernet","nds",  "nds", NULL,   MP_RADIO, NULL),
	[ZN_N64]  = ZN_ENTRY("N64", "parallel_n64",     "n64",  "z64", ".n64", MP_SHARED, NULL)
};
#undef ZN_ENTRY

/* The core of two handhelds' match, without its path and its _libretro.so */
static inline const char *zn_match_core(const mp_profile *p) { return p->cable ? p->cable : p->core; }

/* Two handhelds of this system each run a console of their own, so each player
 * has their own save in it. In every other match both consoles are one, and
 * start alike on both handhelds. */
static inline bool zn_own_saves(const mp_profile *p) { return p && (p->cable || p->transport == MP_RADIO); }

static inline bool zn_extension(const mp_profile *p, const char *ext)
{
	return p && ext && *ext == '.' && (!strcasecmp(ext + 1, p->ext) ||
	       (p->alias && !strcasecmp(ext, p->alias)) ||
	       (!strcasecmp(p->tag, "N64") && !strcasecmp(ext, ".v64")));
}
enum { ZN_PROFILE_COUNT = sizeof zn_profiles / sizeof *zn_profiles };

#endif
