/* SPDX-License-Identifier: GPL-3.0-only */
#include "about_thanks.h"

#include <stdlib.h>
#include <string.h>

#define ARRAY_N(x) ((int)(sizeof (x) / sizeof (x)[0]))

/* The README's Credits, one row each: who, and what of theirs ZyperOS runs
 * on, short enough that no row has to scroll. A name is the same in every
 * language and is written here; a word is an ID, its name NULL, read through
 * T() as About opens. */
typedef struct {
	const char *who;
	str_id      who_s;
	const char *what;
	str_id      what_s;
} about_credit;
static const about_credit CREDITS[] = {
	{ "Eric Reinsmidt", 0, "TortOS, Diatom", 0 },
	{ "plastron", 0, NULL, S_ABOUT_THANKS_PLASTRON },
	{ NULL, 0, NULL, S_ABOUT_THANKS_KERNEL },   /* the handheld's (about_thanks_build) */
	{ "Buildroot", 0, NULL, S_ABOUT_THANKS_BUILDROOT },
	{ "libretro", 0, NULL, S_ABOUT_THANKS_LIBRETRO },
	{ "PortMaster", 0, NULL, S_ABOUT_THANKS_PORTMASTER },
	{ "plorpOS", 0, "DSperate, FAKE-08", 0 },
	{ "OpenBOR Team", 0, "OpenBOR", 0 },
	{ NULL, S_ABOUT_THANKS_MENU_MUSIC, "OpenGameArt", 0 },
	{ "Lexend", 0, NULL, S_ABOUT_THANKS_LEXEND },
	{ "SDL, Mesa", 0, NULL, S_ABOUT_THANKS_SDL },
	{ "FFmpeg, SQLite", 0, NULL, S_ABOUT_THANKS_FFMPEG },
	{ "minimp3, stb_vorbis", 0, NULL, S_ABOUT_THANKS_MINIMP3 },
	{ "Linux, U-Boot", 0, NULL, S_ABOUT_THANKS_LINUX },
	{ "Temurin, DejaVu", 0, NULL, S_ABOUT_THANKS_TEMURIN },
};

/* Who wrote code: a name and the part, in the order they came. A part that
 * has a name in ZyperOS is that name, read through T(); a handheld is written
 * as it is in every language. A person's next part is a row under the first
 * with "" for the name. */
const about_person ABOUT_CODE[] = {
	{ "Sylver", NULL, S_SYSMENU_CORE_SETTINGS },             /* #303 */
	{ "", "AC1200 Wi-Fi", 0 },                               /* #457 */
	{ "vibeveloper", "BatleXP G350", 0 },                    /* #695, #932, #1040 */
	{ "", "USB Bluetooth", 0 },                              /* #1459 */
	{ "Jason3x", "ZyperOS Installer, Android", 0 },          /* #771 */
	{ "MiSTer Fox", "Powkiddy RGB20S", 0 },                  /* #800 */
	{ "Krang", "Anbernic RG35XX SP", 0 },                    /* #603 */
	{ "SFrost007", NULL, S_SYSMENU_PROGRESS_POPUPS },        /* #923 */
	{ "cocaodev", "Anbernic RG35XX SP", 0 },                 /* #951 */
	{ "", NULL, S_SYSMENU_XFER_WIFI },                       /* #952 */
	{ "", NULL, S_CARD2_SECOND_CARD },                       /* #953 */
	{ "", "RG35XX SP ports and HDMI", 0 },                   /* #1592, #955, #1634 */
	{ "gustavost3", "R36H Pro Max", 0 },                     /* #1027 */
	{ "moroboshi69", NULL, S_GAMEMENU_RENAME },              /* #1433 */
	{ "", NULL, S_GAMEMENU_DELETE },                         /* #1433 */
	{ "", "Beehive", 0 },                                    /* #860 */
	{ NULL, NULL, 0 }
};

/* Who translated: a name and the language, in its own words as MENU >
 * Language has it */
const about_person ABOUT_TRANSLATIONS[] = {
	{ "JustPoweredOn", "한국어", 0 },                       /* #819 */
	{ "R-cYtek", "Русский", 0 },                             /* #1066, #1209 */
	{ NULL, NULL, 0 }
};

/* Who tested, a handheld at a time: its name and theirs, a comma and a space
 * between two. Someone who tests two handhelds is on both; an R36S clone's
 * tester is on the R36S's. */
const about_person ABOUT_TESTING[] = {
	{ "GKD Pixel 2", "r00zxx, zazouboy, Rasha, metior, Wildkatz, DoctorIssa, roverfine", 0 },
	{ "TrimUI Brick",
	  "autobiogphnation, moroboshi69, fededonna, Joshua, joroboyo, BINGBING, doujor, raiod, "
	  "intønality, jmanuel, IceCube, dantist", 0 },
	{ "TrimUI Brick Pro", "fededonna", 0 },
	{ "TrimUI Smart Pro", "moroboshi69, Ben-Igel, fededonna, Camus", 0 },
	{ "TrimUI Smart Pro S", "fededonna, Tomplay2341, ALEX4ONE, TayTaay, suburbanidiot, nem0", 0 },
	{ "R36S",
	  "moroboshi69, Sylver, joerow, trevorcdzrpg, kaiobrenos, joroboyo, GoRk, Belwas, "
	  "Yeeno, HairlessMunkey, Camus, B.Z.B, Cryptic Soldier, Mimikre, Emawind, jesse, "
	  "MiSTer Fox, Warrior0fDoom, Nameless king, Xuân Dương, Beep, PaTo-Bun, T-1000SKYNET, "
	  "Ariel, been-a-son, Jacob Reynold, jardimdanificado, Carlos Leite, Aziz, 314, "
	  "HagenKemal, NOMAR_, geratentia, Matheus Souto, Marcelo, Francesco, cilantro, "
	  "kenforee, HarsH, Grão Vizir, Diego Favio, RafaWick", 0 },
	{ "R36S Plus", "moroboshi69, Last Night", 0 },
	{ "R36XX", "Backslash, Jason3x", 0 },
	{ "R36H", "moroboshi69, nicky, kaiobrenos, RaZa", 0 },
	{ "R46H", "Tuấn Anh, pretz", 0 },
	{ "R36 Ultra", "moroboshi69, RayMk", 0 },
	{ "R36 Ultra X", "OldDirtyBastard", 0 },
	{ "RX6H", "Kenedy Aguiar", 0 },
	{ "BatleXP G350", "vibeveloper, nbsimmons, fededonna, whaletrain, GuihCarvalho", 0 },
	{ "Powkiddy RGB20S", "MiSTer Fox", 0 },
	{ "Anbernic RG35XX SP", "megamind, thebrain2u, WhatPriceLJN, Maztec", 0 },
	{ NULL, NULL, 0 }
};

static const struct { str_id heading; const about_person *people; } GROUPS[] = {
	{ S_ABOUT_THANKS_CODE, ABOUT_CODE },
	{ S_ABOUT_THANKS_TRANSLATIONS, ABOUT_TRANSLATIONS },
	{ S_ABOUT_THANKS_TESTING, ABOUT_TESTING },
};

static const char *what_of(const about_person *p) { return p->what ? p->what : T(p->what_s); }

/* The end of `s`'s first line in `room`: the last break whose start fits, a
 * break the space after a comma, else any space, which `names` has none of: a
 * name is never in two lines. Where not even the first piece fits, that piece
 * is the line. NULL when `s` is one line whole. */
static char *line_end(char *s, int room, bool names, int (*width)(const char *))
{
	char *first = NULL;

	if (width(s) <= room) return NULL;
	for (int pass = 0; pass < (names ? 1 : 2); pass++) {
		char *best = NULL;

		for (char *c = strchr(s, ' '); c; c = strchr(c + 1, ' ')) {
			bool fits;

			if (c == s || (pass == 0 && c[-1] != ',')) continue;
			if (!first || pass == 1) first = !first || c < first ? c : first;
			*c = '\0';
			fits = width(s) <= room;
			*c = ' ';
			if (!fits) break;
			best = c;
		}
		if (best) return best;
	}
	return first;
}

/* A person's row, and under it the rest of its text when it does not fit
 * beside the name at the panel's widest: no text is cut, the layout changes
 * (DESIGN.md 12). As much as fits stays beside the name; the rest goes
 * right-aligned on a row with no name, as many rows as it takes. `text` is a
 * copy of the words, a break's space becoming the line's end. */
static int person_rows(menu_row *out, const char *who, char *text, int most, int air,
                       int (*width)(const char *))
{
	int n = 0;

	while (text) {
		char *end = line_end(text, most - air - (n ? 0 : width(who)), false, width);

		if (end) *end++ = '\0';
		out[n] = (menu_row){ n ? "" : who, text, false };
		n++;
		text = end;
	}
	return n;
}

/* A handheld's testers: its name on a row of its own, and theirs under it as
 * a paragraph from the same left edge, `room` wide */
static int tester_rows(menu_row *out, const char *who, char *text, int room, int (*width)(const char *))
{
	int n = 0;

	out[n++] = (menu_row){ who, NULL, false };
	while (text) {
		char *end = line_end(text, room, true, width);

		if (end) *end++ = '\0';
		out[n++] = MENU_BODY(text);
		text = end;
	}
	return n;
}

void about_thanks_build(about_thanks_page *p, const char *kernel_who, const char *kernel_what,
                        int std, int most, int air, int (*width)(const char *text))
{
	static menu_row foot[2];
	/* the credits, a rule and a heading a group, the tips' three, the foot */
	int rows = ARRAY_N(CREDITS) + 2 * ARRAY_N(GROUPS) + 3 + ARRAY_N(foot), i, n = 0;
	size_t bytes = 1;
	char *text;

	/* A line ends at a space or at the end, so a text has at most one line
	 * more than it has spaces, a handheld's with a gap and its name before
	 * them; its lines take its own length and a NUL */
	for (i = 0; i < ARRAY_N(GROUPS); i++)
		for (const about_person *q = GROUPS[i].people; q->who; q++) {
			const char *w = what_of(q);

			rows += 3;
			bytes += strlen(w) + 1;
			for (; *w; w++) rows += *w == ' ';
		}
	about_thanks_free(p);
	foot[0] = MENU_RULE;
	foot[1] = MENU_NOTE(T(S_ABOUT_LICENSES));
	p->rows = malloc((size_t)rows * sizeof *p->rows);
	p->text = text = malloc(bytes);
	if (!p->rows || !p->text) {
		free(p->rows);
		free(p->text);
		*p = (about_thanks_page){ foot, ARRAY_N(foot), NULL };
		return;
	}
	for (i = 0; i < ARRAY_N(CREDITS); i++) {
		const about_credit *t = &CREDITS[i];

		/* Its kernel is the handheld's: ROCKNIX's for the Pixel 2,
		 * Allwinner's for the Brick, named by its short name, which fits
		 * beside it in every language */
		if (t->what_s == S_ABOUT_THANKS_KERNEL)
			p->rows[n++] = (menu_row){ kernel_who, kernel_what, false };
		else
			p->rows[n++] = (menu_row){ t->who ? t->who : T(t->who_s),
			                           t->what ? t->what : T(t->what_s), false };
	}
	for (i = 0; i < ARRAY_N(GROUPS); i++) {
		const bool names = GROUPS[i].people == ABOUT_TESTING;

		/* The testers' lines go as far as the rows above them do, or the
		 * panel's own width: one line a handheld would widen it to the
		 * whole screen */
		if (names) {
			for (int k = 0; k < n; k++) {
				const menu_row *r = &p->rows[k];
				int w = r->label && !ROW_IS_NOTE(*r) ? width(r->label) + air + width(r->value) : 0;

				if (w > std) std = w;
			}
			if (std > most) std = most;
		}
		p->rows[n++] = MENU_HR;
		p->rows[n++] = MENU_NOTE(T(GROUPS[i].heading));
		for (const about_person *q = GROUPS[i].people; q->who; q++) {
			size_t len = strlen(what_of(q)) + 1;

			memcpy(text, what_of(q), len);
			if (names) {
				if (q != GROUPS[i].people) p->rows[n++] = MENU_GAP;
				n += tester_rows(&p->rows[n], q->who, text, std, width);
			} else {
				n += person_rows(&p->rows[n], q->who, text, most, air, width);
			}
			text += len;
		}
	}
	/* The people who left a tip, with no name here: the list is the page's
	 * whose address this is, and the last page has its code */
	p->rows[n++] = MENU_HR;
	p->rows[n++] = MENU_NOTE(T(S_ABOUT_THANKS_TIPS));
	p->rows[n++] = (menu_row){ T(S_ABOUT_THANKS_TIPS_LIST), ABOUT_TIP_ADDRESS, false };
	/* Under the rule, held at the foot while the rest is walked */
	memcpy(&p->rows[n], foot, sizeof foot);
	p->n = n + ARRAY_N(foot);
}

void about_thanks_free(about_thanks_page *p)
{
	if (p->text) free(p->rows);   /* no text: the foot alone, which is not ours */
	free(p->text);
	*p = (about_thanks_page){ 0 };
}
