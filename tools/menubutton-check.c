/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU Button (src/menubutton.h), on every profile and through the engine
 * every screen reads (src/inengine.h):
 *
 * - each handheld offers its own MENU key where it prints one, R3 and L3
 *   where it prints those sticks, SELECT held always; its first is its own
 *   key, else R3; a word it does not offer reads back as its first, and its
 *   first is kept as no word at all;
 * - a stick's press that is the MENU Button is MENU, held and pressed as it
 *   is let go, MENU's chords under it, and never itself; the handheld's own
 *   key is MENU still;
 * - SELECT held as the MENU Button: a short press is SELECT's, as it is let
 *   go; held MB_HOLD_MS alone it is MENU; a button under it first makes it
 *   SELECT's chord; a game button already held makes it a plain SELECT at
 *   once, the d-pad aside; let go past the hold with no tick between, MENU;
 *   and the wait to the hold;
 * - the hold on the settings pill (ie_select_hold): filling from SELECT's
 *   press while it waits alone, full once it is MENU, none the moment it is
 *   let go, a button makes it a chord or a chord of MENU's takes it, and
 *   never under another MENU Button; with MENU's key as running text writes
 *   it on the pill's left (mb_menu_mark), each handheld's as printed;
 * - MENU is drawn as the button that opens it (src/ds/button.h);
 * - one hold everywhere: the launcher's, Diatom's (RUN menu=select) and Home's
 *   (tools/zychord.h).
 *
 * A handheld with no MENU key (the R36H: the R36S with no key on FN's pin)
 * is made up here from the R36S's profile, so the rule holds before one is in
 * the tree. No SDL. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ds/button.h"
#include "../src/inengine.h"
#include "../src/inmodel.h"
#include "../src/menubutton.h"
#include "../tools/zychord.h"
#include "chord.h"   /* Diatom's: DIATOM_MENU_HOLD_MS */

static int fails, checks;

static void ck(bool ok, const char *fmt, ...)
{
	va_list ap;

	checks++;
	if (ok) return;
	fails++;
	printf("  FAIL ");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
}

/* ---- the engine's sink, as src/platform.c's ------------------------------- */

typedef struct {
	bool down[IN_COUNT], pressed[IN_COUNT], held[IN_COUNT];
} sim;

static void s_set(void *c, in_button b, bool d)
{
	sim *s = c;

	if (d && !s->down[b]) s->pressed[b] = true;
	s->down[b] = d;
}
static void s_hold(void *c, in_button b, bool d) { ((sim *)c)->down[b] = d; }
static void s_press(void *c, in_button b) { ((sim *)c)->pressed[b] = true; }
static void s_hand(void *c, in_button b, bool d) { ((sim *)c)->held[b] = d; }

/* MENU's chords: L1 the screenshot, as ZyperOS's own */
static int g_shots;
static bool take(in_button b) { return b == IN_L1; }

typedef struct {
	const device_profile *p;
	inengine e;
	sim      st;
	ie_sink  sk;
	uint32_t now;
	int      presses[IN_COUNT];
} rig;

static void rig_init(rig *r, const device_profile *p, in_button as)
{
	memset(r, 0, sizeof *r);
	r->p = p;
	r->e.take = take;
	ie_init(&r->e, p);
	r->sk = (ie_sink){ &r->st, s_set, s_hold, s_press, s_hand };
	r->now = 100000u;
	g_shots = 0;
	ie_menu_as(&r->e, &r->sk, as);
}

/* One poll, as plat_input_poll: a tap ends, the clock, the events, the chord */
static void poll(rig *r, const int *codes, const int *values, int n)
{
	int i;

	memset(r->st.pressed, 0, sizeof r->st.pressed);
	ie_poll_begin(&r->e, &r->sk);
	ie_tick(&r->e, &r->sk, r->now);
	for (i = 0; i < n; i++) ie_key(&r->e, &r->sk, codes[i], values[i]);
	if (ie_due(&r->e) == IN_L1) g_shots++;
	for (i = 0; i < IN_COUNT; i++)
		if (r->st.pressed[i]) r->presses[i]++;
	r->now += 40;
}

static void key(rig *r, int code, int value)
{
	poll(r, &code, &value, 1);
}

static void idle(rig *r, unsigned ms)
{
	const uint32_t until = r->now + ms;

	while (r->now < until) poll(r, NULL, NULL, 0);
}

/* The code `p` sends for `b`, -1 for none */
static int code_of(const device_profile *p, in_button b)
{
	int i;

	for (i = 0; i < p->input.n_keys; i++)
		if (p->input.keys[i].b == b) return p->input.keys[i].code;
	return -1;
}

/* ---- the choices on every profile ---------------------------------------- */

static int count_of(const device_profile *p, in_button b)
{
	int i, n = 0;

	for (i = 0; i < p->n_buttons; i++) n += p->buttons[i].id == b;
	return n;
}

static void choices(const device_profile *p)
{
	mb_choice o[MB_COUNT];
	const int n = mb_options(p, o);
	const bool own = count_of(p, IN_MENU) > 0, r3 = count_of(p, IN_R3) > 0, l3 = count_of(p, IN_L3) > 0;
	char s[16];
	int i, k;

	ck(n == own + r3 + l3 + 1, "%s: %d choices, its own key %d, R3 %d, L3 %d, SELECT held",
	   p->id, n, own, r3, l3);
	ck(o[n - 1] == MB_SELECT, "%s: SELECT held is always offered, last", p->id);
	ck(mb_default(p) == (own ? MB_OWN : r3 ? MB_R3 : l3 ? MB_L3 : MB_SELECT),
	   "%s: its first is its own key, else R3", p->id);
	for (i = 0; i < n; i++) {
		ck(mb_offered(p, o[i]), "%s: %s offered", p->id, mb_word(o[i]));
		ck(mb_parse(p, mb_word(o[i])) == o[i], "%s: %s reads back", p->id, mb_word(o[i]));
		mb_store(p, o[i], s, sizeof s);
		ck(o[i] == mb_default(p) ? !s[0] : !strcmp(s, mb_word(o[i])),
		   "%s: %s kept as '%s', its first as nothing", p->id, mb_word(o[i]), s);
		ck(mb_step(p, mb_step(p, o[i], 1), -1) == o[i], "%s: Right then Left comes back to %s", p->id,
		   mb_word(o[i]));
	}
	/* Round, through every one */
	{
		mb_choice c = mb_default(p);

		for (k = 0; k < n; k++) c = mb_step(p, c, 1);
		ck(c == mb_default(p), "%s: Right %d times comes round", p->id, n);
	}
	for (k = 0; k < MB_COUNT; k++)
		if (!mb_offered(p, (mb_choice)k))
			ck(mb_parse(p, mb_word((mb_choice)k)) == mb_default(p),
			   "%s: %s, not offered, reads back as its first", p->id, mb_word((mb_choice)k));
	/* A word whatever handheld (portkeys reads the launcher's, already the
	 * handheld's own choice): each choice's, and none for a bad one */
	for (k = 0; k < MB_COUNT; k++) {
		mb_choice got = MB_COUNT;

		ck(mb_of_word(mb_word((mb_choice)k), &got) && got == (mb_choice)k, "%s: '%s' names its choice", p->id,
		   mb_word((mb_choice)k));
	}
	{
		mb_choice got = MB_COUNT;

		ck(!mb_of_word("nonsense", &got) && !mb_of_word("", &got) && !mb_of_word(NULL, &got) && got == MB_COUNT,
		   "%s: no choice for a bad word", p->id);
	}
	ck(mb_parse(p, "") == mb_default(p) && mb_parse(p, "nonsense") == mb_default(p) &&
	   mb_parse(p, NULL) == mb_default(p), "%s: nothing kept or a bad word: its first", p->id);
	ck(!strcmp(mb_menu_word(p, MB_OWN), dev_menu_word(p)), "%s: its own key's word is as printed", p->id);
	ck(!strcmp(mb_menu_word(p, MB_SELECT), "SELECT") && !strcmp(mb_menu_word(p, MB_R3), "R3"),
	   "%s: SELECT's and R3's words", p->id);
	ck(mb_stand_in(MB_OWN) == IN_NONE && mb_stand_in(MB_R3) == IN_R3 && mb_stand_in(MB_SELECT) == IN_SELECT,
	   "%s: the stand-ins", p->id);
	/* Shown as its own key wherever it has one; else as the choice */
	for (i = 0; i < n; i++)
		ck(mb_shown(p, o[i]) == (own ? MB_OWN : o[i]), "%s: %s shown as %s", p->id, mb_word(o[i]),
		   own ? "its own key" : "itself");
}

/* ---- a stick's press as MENU ---------------------------------------------- */

static void stick_as_menu(const device_profile *p, in_button as)
{
	const in_button other = as == IN_R3 ? IN_L3 : IN_R3;
	const int code = code_of(p, as), menu = code_of(p, IN_MENU), l1 = code_of(p, IN_L1);
	const int ocode = code_of(p, other);
	const char *nm = in_info_of(as)->name;
	rig r;

	if (code < 0) return;
	rig_init(&r, p, as);
	key(&r, code, 1);
	ck(r.st.down[IN_MENU] && r.st.held[IN_MENU] && !r.presses[IN_MENU], "%s, %s as MENU: held is MENU held, no press yet",
	   p->id, nm);
	ck(!r.st.down[as] && !r.st.held[as], "%s, %s as MENU: never %s itself", p->id, nm, nm);
	key(&r, code, 0);
	ck(r.presses[IN_MENU] == 1 && !r.presses[as], "%s, %s as MENU: let go, MENU's press, no %s", p->id, nm, nm);
	ck(!r.st.down[IN_MENU], "%s, %s as MENU: and let go", p->id, nm);

	/* MENU's chord under it: the screenshot, and MENU opens nothing */
	key(&r, code, 1);
	key(&r, l1, 1);
	key(&r, l1, 0);
	key(&r, code, 0);
	ck(g_shots == 1 && r.presses[IN_MENU] == 1 && !r.presses[IN_L1], "%s, %s+L1: the screenshot, no MENU, no L1",
	   p->id, nm);

	/* The other stick's press is still itself */
	if (ocode >= 0) {
		key(&r, ocode, 1);
		key(&r, ocode, 0);
		ck(r.presses[other] == 1 && r.presses[IN_MENU] == 1, "%s, %s as MENU: %s is still %s", p->id, nm,
		   in_info_of(other)->name, in_info_of(other)->name);
	}
	/* The handheld's own key is MENU still */
	if (menu >= 0) {
		key(&r, menu, 1);
		key(&r, menu, 0);
		ck(r.presses[IN_MENU] == 2, "%s, %s as MENU: its own MENU key opens MENU too", p->id, nm);
	}
	/* Back to its own key alone: the stick is itself again */
	ie_menu_as(&r.e, &r.sk, IN_NONE);
	key(&r, code, 1);
	key(&r, code, 0);
	ck(r.presses[as] == 1, "%s, MENU Button back to its own key: %s is %s again", p->id, nm, nm);
}

/* ---- SELECT held as MENU --------------------------------------------------- */

static void select_as_menu(const device_profile *p)
{
	const int sel = code_of(p, IN_SELECT), start = code_of(p, IN_START), a = code_of(p, IN_ACCEPT);
	const int left = code_of(p, IN_LEFT), l1 = code_of(p, IN_L1);
	rig r;

	if (sel < 0 || start < 0 || a < 0 || left < 0 || l1 < 0) {
		ck(false, "%s: SELECT, START, A, LEFT and L1 to try SELECT's hold with", p->id);
		return;
	}
	/* A short press: SELECT's, as it is let go, never at once */
	rig_init(&r, p, IN_SELECT);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: SELECT up: no hold on the pill", p->id);
	key(&r, sel, 1);
	ck(!r.presses[IN_SELECT] && r.st.down[IN_SELECT] && r.st.held[IN_SELECT],
	   "%s, SELECT held as MENU: down is held, no press yet", p->id);
	ck(ie_wait(&r.e, r.now) > 0 && ie_wait(&r.e, r.now) <= MB_HOLD_MS, "%s: the poll is woken for the hold", p->id);
	ck(ie_select_hold(&r.e, r.now) == 40 && ie_select_hold(&r.e, r.now + 200) == 240,
	   "%s: the pill fills from SELECT's press (%d ms 40 after it)", p->id, ie_select_hold(&r.e, r.now));
	key(&r, sel, 0);
	ck(r.presses[IN_SELECT] == 1 && !r.presses[IN_MENU], "%s: a short SELECT is SELECT's press, as it is let go",
	   p->id);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: let go early: the pill's hold gone at once", p->id);

	/* Held alone: MENU, held, SELECT no more; let go, MENU's press */
	key(&r, sel, 1);
	idle(&r, MB_HOLD_MS - 80);
	ck(!r.st.down[IN_MENU], "%s: not MENU before the hold", p->id);
	ck(ie_select_hold(&r.e, r.now) == MB_HOLD_MS - 40, "%s: the pill %d ms in, 40 before the hold", p->id,
	   ie_select_hold(&r.e, r.now));
	idle(&r, 120);
	ck(r.st.down[IN_MENU] && !r.st.down[IN_SELECT] && !r.presses[IN_MENU],
	   "%s: SELECT held %d ms is MENU, held, not SELECT", p->id, MB_HOLD_MS);
	ck(ie_wait(&r.e, r.now) < 0, "%s: and no wait after", p->id);
	ck(ie_select_hold(&r.e, r.now) == MB_HOLD_MS && ie_select_hold(&r.e, r.now + 5000) == MB_HOLD_MS,
	   "%s: MENU, the pill full for as long as it is held", p->id);
	key(&r, l1, 1);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: L1 under it, MENU's chord: the pill gone at once", p->id);
	key(&r, l1, 0);
	key(&r, sel, 0);
	ck(g_shots == 1 && !r.presses[IN_MENU], "%s: SELECT held, then L1: the screenshot, MENU opens nothing", p->id);
	key(&r, sel, 1);
	idle(&r, MB_HOLD_MS + 40);
	ck(ie_select_hold(&r.e, r.now) == MB_HOLD_MS, "%s: held again, full again", p->id);
	key(&r, sel, 0);
	ck(r.presses[IN_MENU] == 1 && r.presses[IN_SELECT] == 1, "%s: SELECT held and let go: MENU's press, no SELECT",
	   p->id);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: let go as MENU: the pill's hold gone", p->id);

	/* START under it first: their chord (Hold to Unlock), no MENU, no press */
	key(&r, sel, 1);
	key(&r, start, 1);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: START under SELECT, their chord: no pill", p->id);
	idle(&r, MB_HOLD_MS * 2);
	ck(!r.st.down[IN_MENU] && r.st.down[IN_SELECT] && r.st.down[IN_START],
	   "%s: SELECT then START held: both down, no MENU", p->id);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: and none past the hold either", p->id);
	key(&r, start, 0);
	key(&r, sel, 0);
	ck(r.presses[IN_MENU] == 1 && r.presses[IN_SELECT] == 1, "%s: and no MENU, no SELECT as they are let go", p->id);

	/* A game button already held: SELECT plain, at once */
	key(&r, a, 1);
	key(&r, sel, 1);
	ck(r.presses[IN_SELECT] == 2, "%s: A held, then SELECT: SELECT's press at once", p->id);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: a game's SELECT: no pill", p->id);
	idle(&r, MB_HOLD_MS * 2);
	ck(!r.st.down[IN_MENU], "%s: and never MENU", p->id);
	key(&r, sel, 0);
	key(&r, a, 0);

	/* The d-pad held: SELECT still reaches the hold */
	key(&r, left, 1);
	key(&r, sel, 1);
	idle(&r, MB_HOLD_MS + 40);
	ck(r.st.down[IN_MENU], "%s: LEFT held, SELECT held: MENU", p->id);
	key(&r, sel, 0);
	key(&r, left, 0);
	ck(r.presses[IN_MENU] == 2, "%s: and MENU's press", p->id);

	/* A stall: the press and the let-go read past the hold with no poll's
	 * start between (the engine stamps each with the clock it was given) */
	ie_forget(&r.e);
	memset(r.st.pressed, 0, sizeof r.st.pressed);
	memset(r.st.down, 0, sizeof r.st.down);
	r.e.now = r.now;
	ie_key(&r.e, &r.sk, sel, 1);
	r.e.now = r.now + MB_HOLD_MS + 200;
	ie_key(&r.e, &r.sk, sel, 0);
	ck(r.st.pressed[IN_MENU] && !r.st.pressed[IN_SELECT],
	   "%s: SELECT down and up read late, past the hold: MENU's press", p->id);
	r.now += MB_HOLD_MS + 240;

	/* Back to its own key: SELECT plain again */
	ie_menu_as(&r.e, &r.sk, IN_NONE);
	memset(r.presses, 0, sizeof r.presses);
	key(&r, sel, 1);
	ck(r.presses[IN_SELECT] == 1, "%s: MENU Button back to its own key: SELECT's press at once again", p->id);
	idle(&r, MB_HOLD_MS * 2);
	ck(!r.st.down[IN_MENU], "%s: and SELECT held is never MENU", p->id);
	ck(ie_select_hold(&r.e, r.now) < 0, "%s: nor on the pill", p->id);
	key(&r, sel, 0);
}

/* ---- the glyph ------------------------------------------------------------- */

static void glyph(const device_profile *p)
{
	ds_key k;

	ds_keys_set(p->buttons, p->n_buttons);
	ds_keys_menu_as(IN_NONE);
	k = ds_key_of("MENU");
	ck(!strcmp(k.text, dev_menu_word(p)), "%s: MENU drawn as its own key, '%s'", p->id, k.text);
	ds_keys_menu_as(IN_SELECT);
	k = ds_key_of("MENU");
	ck(k.shape == ds_key_of("SELECT").shape && !strcmp(k.text, ds_key_of("SELECT").text),
	   "%s: MENU Button SELECT held: MENU drawn as SELECT", p->id);
	if (count_of(p, IN_R3)) {
		ds_keys_menu_as(IN_R3);
		k = ds_key_of("MENU");
		ck(k.shape == DS_KEY_STICK && !strcmp(k.text, "R3"), "%s: MENU Button R3: MENU drawn as R3's stick", p->id);
	}
	ds_keys_menu_as(IN_NONE);
	ds_keys_set(NULL, 0);
}

/* A handheld with no MENU key: `base`'s, its MENU taken out of what it prints
 * and sends (the R36H against the R36S), and one with no sticks either */
static dev_button g_btn[2][40];
static dev_code   g_code[2][40];
static device_profile g_made[2];

static const device_profile *without(int i, const device_profile *base, bool sticks)
{
	int k, n = 0, m = 0;

	g_made[i] = *base;
	for (k = 0; k < base->n_buttons && n < 40; k++) {
		const in_button b = base->buttons[k].id;

		if (b == IN_MENU || (!sticks && (b == IN_L3 || b == IN_R3))) continue;
		g_btn[i][n++] = base->buttons[k];
	}
	for (k = 0; k < base->input.n_keys && m < 40; k++) {
		const in_button b = base->input.keys[k].b;

		if (b == IN_MENU || (!sticks && (b == IN_L3 || b == IN_R3))) continue;
		g_code[i][m++] = base->input.keys[k];
	}
	g_made[i].id = sticks ? "nomenu" : "nomenu-nosticks";
	g_made[i].buttons = g_btn[i];
	g_made[i].n_buttons = n;
	g_made[i].input.keys = g_code[i];
	g_made[i].input.n_keys = m;
	return &g_made[i];
}

int main(void)
{
	const device_profile *p, *r36s = NULL;
	int i, n = 0;

	for (i = 0; (p = plat_profile_at(i)); i++) {
		if (!strcmp(p->id, "desktop")) continue;
		n++;
		choices(p);
		stick_as_menu(p, IN_R3);
		stick_as_menu(p, IN_L3);
		select_as_menu(p);
		glyph(p);
		if (!strcmp(p->id, "r36s")) r36s = p;
	}
	/* The handhelds as they are: each one's choices, as its buttons give
	 * them. A handheld listed with no row here fails: add its row */
	for (i = 0; (p = plat_profile_at(i)); i++) {
		static const struct { const char *id, *choices; } FACTS[] = {
			{ "pixel2", "menu select" }, { "brick", "menu select" }, { "smartpro", "menu select" },
			{ "r36s", "menu r3 l3 select" }, { "r36splus", "menu r3 l3 select" },
			/* The R36H: the R36S's board with no key on FN's pin */
			{ "r36h", "r3 l3 select" },
			{ "g350", "menu r3 l3 select" },
			/* The Brick Pro: the Brick's MENU, and its two sticks' presses */
			{ "brickpro", "menu r3 l3 select" },
			/* The Smart Pro S: its MENU, and its two sticks' presses */
			{ "smartpros", "menu r3 l3 select" },
		};
		mb_choice o[MB_COUNT];
		char got[48] = "";
		const char *want = NULL;
		int k, m;

		if (!strcmp(p->id, "desktop")) continue;
		for (k = 0; k < (int)(sizeof FACTS / sizeof FACTS[0]); k++)
			if (!strcmp(FACTS[k].id, p->id)) want = FACTS[k].choices;
		m = mb_options(p, o);
		for (k = 0; k < m; k++)
			snprintf(got + strlen(got), sizeof got - strlen(got), "%s%s", k ? " " : "", mb_word(o[k]));
		ck(want != NULL, "%s: no row of its choices in this check's FACTS: add one", p->id);
		ck(!want || !strcmp(got, want), "%s: MENU Button offers '%s' (its facts '%s')", p->id, got, want ? want : "?");
	}
	/* MENU's key on the pill over SELECT's hold, as running text writes MENU
	 * on each (DESIGN.md 11.9): the Pixel 2's three dots, "" here; else the
	 * word printed on its key; with no MENU key, the hold's own SELECT */
	for (i = 0; (p = plat_profile_at(i)); i++) {
		static const struct { const char *id, *mark; } MARKS[] = {
			{ "pixel2", "" }, { "brick", "MENU" }, { "smartpro", "MENU" }, { "brickpro", "MENU" },
			{ "smartpros", "MENU" },
			{ "r36s", "FN" }, { "r36splus", "FN" }, { "r36h", "SELECT" }, { "g350", "M" },
			{ "desktop", "" },
		};
		char got[16], own[16];
		const char *want = NULL;
		int k;

		for (k = 0; k < (int)(sizeof MARKS / sizeof MARKS[0]); k++)
			if (!strcmp(MARKS[k].id, p->id)) want = MARKS[k].mark;
		mb_menu_mark(p, MB_SELECT, got, sizeof got);
		ck(want != NULL, "%s: no row of its MENU mark in this check's MARKS: add one", p->id);
		ck(!want || !strcmp(got, want), "%s: SELECT's pill writes MENU as '%s' (its facts '%s')", p->id, got,
		   want ? want : "?");
		/* Whichever MENU Button: the key that opens MENU as it is shown */
		mb_menu_mark(p, mb_default(p), own, sizeof own);
		ck(!mb_offered(p, MB_OWN) || !strcmp(own, got), "%s: its own key's mark whatever the choice", p->id);
	}
	ck(r36s != NULL, "the R36S's profile is linked");
	if (r36s) {
		const device_profile *h = without(0, r36s, true), *bare = without(1, r36s, false);
		mb_choice o[MB_COUNT];

		ck(mb_default(h) == MB_R3 && mb_options(h, o) == 3, "no MENU key: R3 first, R3 L3 SELECT held");
		ck(mb_default(bare) == MB_SELECT && mb_options(bare, o) == 1, "no MENU key, no sticks: SELECT held alone");
		choices(h);
		choices(bare);
		stick_as_menu(h, IN_R3);
		stick_as_menu(h, IN_L3);
		select_as_menu(h);
		select_as_menu(bare);
	}
	/* One hold: the launcher's, Diatom's and Home's */
	ck(MB_HOLD_MS == DIATOM_MENU_HOLD_MS && MB_HOLD_MS == ZYCHORD_HOLD_MS,
	   "one hold: launcher %d, Diatom %d, Home %d ms", MB_HOLD_MS, DIATOM_MENU_HOLD_MS, ZYCHORD_HOLD_MS);

	if (fails) {
		printf("menubutton: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("ok: the MENU Button, %d checks on %d handhelds\n", checks, n);
	return 0;
}
