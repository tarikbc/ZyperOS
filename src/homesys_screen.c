/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Display > Home Systems (src/homesys.h, DESIGN.md 11.48): a switch
 * for Favorites, Recents, Collections and Album (each once the card
 * has one) and every system the card has games for, Left,
 * Right or A turning one over, as Side Lights' are. The home is built again
 * once, as the page closes on a change, from the saved library
 * (shelves_reload): a system turned on comes back without a read of the
 * card, and the player is where they were, or on the home when the shelf
 * they stood on went. */
#include "homesys_screen.h"

#include "collect.h"
#include "collect_screen.h"
#include "db.h"
#include "homesys.h"
#include "uisound.h"
#include "menu_panel.h"
#include "panel.h"
#include "shelfbuild.h"
#include "sys_menu.h"
#include "ui.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	app *a;
	const char *names[CFG_MAX_SYSTEMS], *tags[CFG_MAX_SYSTEMS];
	int n;
	char pin[COLL_MAX][CFG_STR], pin_tag[COLL_MAX][8];
	const char *pins[COLL_MAX], *pin_tags[COLL_MAX];
	int pin_coll[COLL_MAX];
	bool pin_on[COLL_MAX];
	int n_pins;
	bool changed;
	char made[8];                              /* New Smart Collection's tag */
	unsigned char sound[HS_ROWS];
} homesys_page;

/* The systems and the smart collections, as they are now. One with a filter
 * and no place on the home is there too, Off. */
static void hs_read(homesys_page *pg)
{
	const shelf_have *have;

	pg->n = shelf_have_list(&have);
	for (int i = 0; i < pg->n; i++) {
		pg->names[i] = have[i].name;
		pg->tags[i] = have[i].tag;
	}
	pg->n_pins = 0;
	for (int c = 0; c < coll_count() && pg->n_pins < COLL_MAX; c++) {
		int p = pg->n_pins;

		bool home = coll_home(c, pg->pin[p], sizeof pg->pin[p]);

		if (!home && !coll_filter(c)[0]) continue;
		if (!home) snprintf(pg->pin[p], sizeof pg->pin[p], "%s", coll_name(c));
		coll_home_tag(c, pg->pin_tag[p], sizeof pg->pin_tag[p]);
		pg->pins[p] = pg->pin[p];
		pg->pin_tags[p] = pg->pin_tag[p];
		pg->pin_coll[p] = c;
		pg->pin_on[p] = home;
		pg->n_pins++;
	}
}

static homesys_ui hs_ui(const homesys_page *pg)
{
	return (homesys_ui){ pg->names, pg->tags, pg->n, coll_count() > 0, shelf_shots_have(),
	                     pg->pins, pg->pin_tags, pg->pin_on, pg->n_pins };
}

static int hs_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	homesys_page *pg = ctx;
	homesys_ui u = hs_ui(pg);
	const char *ids[HS_ROWS];
	int n, i;

	(void)max;
	*heading = T(S_SYSMENU_HOME_SYSTEMS);
	n = sys_menu_homesys_rows(&u, rows, ids);
	for (i = 0; i < n; i++)
		pg->sound[i] = ids[i] && rows[i].live && strcmp(ids[i], HS_NEW) ? MENU_SND_RING : 0;
	return n;
}

static void hs_turn(homesys_page *pg, const char *id)
{
	char word[HOMESYS_WORD];

	homesys_set(id, !homesys_shown(id));
	homesys_word(word, sizeof word);
	db_set_str(db_dev(), HOMESYS_KEY, word);
	db_set_str(db_dev(), HOMESYS_ALL_KEY, homesys_all_word());
	fprintf(stderr, "home: %s %s (off: %s)\n", id, homesys_shown(id) ? "on" : "off", word[0] ? word : "none");
	pg->changed = true;
}

/* Smart collection `p` on the home or off it, as its own menu's Show on Home
 * turns it (collect_home_turn): off, it gives its place back and is a folder
 * on Collections. What to say when it stayed as it was, or S_COUNT: the home
 * has COLL_PINS there already, or the card did not take it. */
static str_id hs_smart_turn(homesys_page *pg, int p, bool on)
{
	int c = pg->pin_coll[p], pins = 0;
	char filter[COLL_FILTER];

	if (on == pg->pin_on[p]) return S_COUNT;
	for (int i = 0; i < coll_count(); i++) pins += coll_home(i, NULL, 0);
	if (on && pins >= COLL_PINS) return S_COLLECT_HOME_FULL;
	snprintf(filter, sizeof filter, "%s", coll_filter(c));
	if (!coll_set(c, filter, on)) {
		fprintf(stderr, "home: the card did not take %s's place\n", coll_name(c));
		return S_COLLECT_FAILED;
	}
	fprintf(stderr, "home: %s %s\n", coll_name(c), on ? "on" : "off");
	pg->pin_on[p] = on;
	pg->changed = true;
	return S_COUNT;
}

static void hs_smart_say(app *a, str_id why)
{
	if (why == S_COUNT) return;
	uisound_play(DS_SOUND_DENY);
	result_message(a, T(S_COLLECT_SMART), T(why));
}

static void hs_smart_one(app *a, homesys_page *pg, int p)
{
	hs_smart_say(a, hs_smart_turn(pg, p, !pg->pin_on[p]));
}

/* All of them off with any on, or on, as many as the home has places for.
 * One message for them all: the card that did not take one first */
static void hs_smart_all(app *a, homesys_page *pg)
{
	str_id why = S_COUNT;
	bool any = false;

	for (int p = 0; p < pg->n_pins; p++) any |= pg->pin_on[p];
	for (int p = 0; p < pg->n_pins; p++) {
		str_id w = hs_smart_turn(pg, p, !any);

		if (w != S_COUNT && why != S_COLLECT_FAILED) why = w;
	}
	hs_smart_say(a, why);
}

/* A smart collection's page, A on its row: on the home or not, and Delete, so
 * one that is off the home can still be deleted */
typedef struct {
	homesys_page *pg;
	int pin;
	bool gone;                                 /* deleted: the list is read again after the page */
	unsigned char sound[3];
} hs_coll;

static int hc_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	hs_coll *h = ctx;

	(void)max;
	*heading = h->pg->pin[h->pin];
	rows[0] = (menu_row){ T(S_COLLECT_HOME), T(h->pg->pin_on[h->pin] ? S_MENU_ON_TITLE : S_MENU_OFF_TITLE), true };
	h->sound[0] = MENU_SND_RING;
	rows[1] = MENU_RULE;
	rows[2] = (menu_row){ T(coll_filter(h->pg->pin_coll[h->pin])[0] ? S_COLLECT_DELETE_SMART : S_COLLECT_DELETE),
	                      NULL, true };
	return 3;
}

static menu_result hc_key(app *a, void *ctx, in_button key, int sel)
{
	hs_coll *h = ctx;

	if (sel == 0 && (key == IN_LEFT || key == IN_RIGHT || key == IN_ACCEPT)) hs_smart_one(a, h->pg, h->pin);
	if (sel != 2 || key != IN_ACCEPT || !collect_delete_ask(a, h->pg->pin_coll[h->pin])) return MENU_STAY;
	h->pg->changed = true;
	h->gone = true;
	return MENU_DONE;
}

static void hs_coll_page(app *a, homesys_page *pg, int p)
{
	hs_coll h = { .pg = pg, .pin = p };

	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = h.sound },
	         hc_build, hc_key, &h);
	if (h.gone) hs_read(pg);
}

static menu_result hs_key(app *a, void *ctx, in_button key, int sel)
{
	homesys_page *pg = ctx;
	homesys_ui u = hs_ui(pg);
	menu_row rows[HS_ROWS];
	const char *ids[HS_ROWS];
	int n = sys_menu_homesys_rows(&u, rows, ids);

	if (key != IN_LEFT && key != IN_RIGHT && key != IN_ACCEPT) return MENU_STAY;
	if (sel < 0 || sel >= n || !ids[sel] || !rows[sel].live) return MENU_STAY;
	if (!strcmp(ids[sel], HS_NEW)) {
		int c;

		if (key != IN_ACCEPT || (c = collect_new_screen(a)) < 0) return MENU_STAY;
		coll_home_tag(c, pg->made, sizeof pg->made);
		return MENU_DONE;
	}
	if (!strcmp(ids[sel], HS_SMART)) {
		hs_smart_all(a, pg);
		return MENU_STAY;
	}
	for (int p = 0; p < pg->n_pins; p++) {
		if (strcmp(ids[sel], pg->pin_tag[p])) continue;
		if (key == IN_ACCEPT) hs_coll_page(a, pg, p);
		else hs_smart_one(a, pg, p);
		return MENU_STAY;
	}
	hs_turn(pg, ids[sel]);
	return MENU_STAY;
}

void homesys_screen(app *a)
{
	static homesys_page pg;

	memset(&pg, 0, sizeof pg);
	pg.a = a;
	hs_read(&pg);
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a),
	                           .sound = pg.sound },
	         hs_build, hs_key, &pg);
	if (pg.changed) {
		wait_panel(a, T(S_SYSMENU_HOME_SYSTEMS), T(S_LIBRARY_SCANNING));
		shelves_reload(a);
	}
	if (!pg.made[0]) return;
	/* A new collection's place is the one the home stands on after it */
	refresh_collections_shelf(a);
	shelf_pin_land(a, pg.made);
}

void homesys_setup(void)
{
	char path[512], text[HOMESYS_WORD + 512], word[HOMESYS_WORD], have[HOMESYS_WORD];
	FILE *f;
	size_t len;

	snprintf(path, sizeof path, "%s/%s", P_USERDATA, HOMESYS_SETUP_FILE);
	f = fopen(path, "r");
	if (!f) return;
	len = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[len] = '\0';
	db_get_str(db_dev(), HOMESYS_KEY, have, sizeof have, "");
	if (have[0])
		fprintf(stderr, "home: the installer's systems not used, the card has its own (off: %s)\n", have);
	else if (homesys_setup_word(text, word, sizeof word)) {
		db_set_str(db_dev(), HOMESYS_KEY, word);
		fprintf(stderr, "home: the installer's systems, off: %s\n", word);
	} else
		fprintf(stderr, "home: the installer's file names no system\n");
	if (remove(path) != 0) fprintf(stderr, "home: %s stays: %s\n", path, strerror(errno));
}

void homesys_load(void)
{
	char word[HOMESYS_WORD];

	db_get_str(db_dev(), HOMESYS_KEY, word, sizeof word, "");
	homesys_parse(word);
	db_get_str(db_dev(), HOMESYS_ALL_KEY, word, sizeof word, "");
	homesys_all_parse(word);
}

const char *homesys_value(char *out, size_t n)
{
	const shelf_have *have;
	/* Collections is one of them once the card has a collection, and
	 * Album once it has a picture */
	bool shots = shelf_shots_have();
	static homesys_page pg;
	int groups = HS_COUNTED - (coll_count() > 0 ? 0 : 1) - (shots ? 0 : 1);
	int total, on, i;

	hs_read(&pg);
	groups += pg.n_pins;
	total = shelf_have_list(&have) + groups;
	on = groups;
	for (i = 0; i < pg.n_pins; i++) on -= !pg.pin_on[i];
	on -= !homesys_shown(HOMESYS_FAV) + !homesys_shown(HOMESYS_RECENT) +
	      (coll_count() > 0 && !homesys_shown(HOMESYS_COLL)) + (shots && !homesys_shown(HOMESYS_SHOT));
	for (i = 0; i < total - groups; i++) on += homesys_shown(have[i].tag);
	if (on >= total) return T(S_SYSMENU_HOME_SYSTEMS_ALL);
	snprintf(out, n, T(S_SYSMENU_HOME_SYSTEMS_SOME), on, total);
	return out;
}

void homesys_shot_draw(app *a, int row)
{
	static homesys_page pg;
	menu_row rows[HS_ROWS];
	const char *heading;
	int n;

	memset(&pg, 0, sizeof pg);
	hs_read(&pg);
	n = hs_build(&pg, rows, HS_ROWS, &heading);
	ui_scrim(a->r, 0);
	menu_draw(a, heading, rows, n, row >= 0 && row < n ? row : 0, menu_std_width(a), MENU_ZYPEROS);
}

