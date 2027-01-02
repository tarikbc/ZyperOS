/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Help > Tests and Fixes. See boardtest_screen.h; what the helper says
 * and what is said to it is src/boardtest.c's. */
#include "boardtest_screen.h"

#include "albummend.h"
#include "aout_route.h"
#include "boardtest.h"
#include "boardtest_script.h"
#include "card2.h"
#include "clock.h"
#include "confirmq.h"
#include "ctl_channel.h"
#include "design.h"
#include "dlq.h"
#include "ds/mark.h"
#include "hometoast.h"
#include "i18n.h"
#include "immichd.h"
#include "keyhints.h"
#include "levels.h"
#include "linebreak.h"
#include "menu_runner.h"
#include "meshd.h"
#include "panel.h"
#include "platform.h"
#include "sidelights.h"
#include "spawn.h"
#include "sync_screen.h"
#include "syncd.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"   /* idle_due, battery_now */
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* As System Update's (src/xfer_screen.c): the public keys on the image */
#define KEYS_DIR    "/etc/zyperos/update-keys"
#define TESTS_MAX   32
#define LINES_MAX   6           /* a note's, a question's or a step's lines */

/* POWER waits for the test's end, and no longer than the helper's own bounds
 * allow with a moment over: a helper that cannot end must not keep the
 * handheld on, its battery at the end. A build of the walk's has it short. */
#ifndef OFF_WAIT_S
#define OFF_WAIT_S (BTEST_END_S + 2)
#endif

/* ---- this handheld and its card ------------------------------------------ */

static const char *keys_dir(void)
{
	const char *e = getenv("ZYPEROS_UPDATE_KEYS");

	return e && *e ? e : KEYS_DIR;
}

/* A test in the card's Tests folder, whether it fits here or not: its row says
 * why. Looked for again after a second, since MENU builds its rows often and a
 * computer can put one there while the launcher runs */
static bool test_on_card(void)
{
	static Uint32 at;
	static bool looked, has;
	Uint32 now = SDL_GetTicks();
	char dir[512];
	struct dirent *e;
	DIR *d;

	if (looked && now - at < 1000) return has;
	looked = true;
	at = now;
	has = false;
	snprintf(dir, sizeof dir, "%s/Tests", P_CARD);
	d = opendir(dir);
	while (d && !has && (e = readdir(d))) {
		size_t n = strlen(e->d_name);

		has = e->d_name[0] != '.' && n > 7 && !strcmp(e->d_name + n - 7, ".zytest");
	}
	if (d) closedir(d);
	return has;
}

bool boardtest_here(void)
{
	static int key = -1;           /* the image's do not change while it runs */
	struct dirent *e;
	DIR *d;

	if (shot_path) return true;
	if (key < 0) {
		key = 0;
		d = opendir(keys_dir());
		while (d && !key && (e = readdir(d))) {
			size_t n = strlen(e->d_name);

			key = n > 4 && !strcmp(e->d_name + n - 4, ".pem");
		}
		if (d) closedir(d);
	}
	return key && test_on_card();
}

/* A path in the run's folder */
static const char *in_run(const char *name, char out[PATH_MAX])
{
	snprintf(out, PATH_MAX, "%s/%s", btest_at.run, name);
	return out;
}

/* What the tests are checked against, and where their files go */
static void place(void)
{
	static char logs[PATH_MAX], model[128];
	FILE *f;

	snprintf(logs, sizeof logs, "%s/logs", P_USERDATA);
	model[0] = '\0';
	/* The board by its device tree's name, as a test's board line has it
	 * ("R36S clone: R36 Ultra"); none on a computer */
	if ((f = fopen(plat_flag("/proc/device-tree/model"), "r"))) {
		if (!fgets(model, sizeof model, f)) model[0] = '\0';
		fclose(f);
	}
	model[strcspn(model, "\n")] = '\0';
	/* A check's walk has a run folder of its own */
	if (getenv("ZYPEROS_TESTS_RUN")) btest_at.run = getenv("ZYPEROS_TESTS_RUN");
	btest_at.state = P_USERDATA;
	btest_at.logs = logs;
	btest_at.handheld = plat_profile()->id;
	btest_at.board = model;
	btest_at.version = ZYPEROS_VERSION;
}

/* The helper's --today: 20261222, or 0 while the clock was never set */
static const char *today(void)
{
	static char out[16];
	time_t now = time(NULL);
	struct tm tm;

	if (clock_is_set(now) && localtime_r(&now, &tm)) strftime(out, sizeof out, "%Y%m%d", &tm);
	else snprintf(out, sizeof out, "0");
	return out;
}

/* ---- the screens' state -------------------------------------------------- */

typedef enum { LIST_READING, LIST_READY, LIST_FAILED } list_state;

static struct {
	/* the card's tests */
	long         listing;              /* the helper that reads them, 0 none */
	bool         anew;                 /* it began before the list was asked for: again after it */
	list_state   list;
	btest_test   test[TESTS_MAX];
	int          ntest;
	/* the one whose page is open */
	btest_test   t;
	char         key[BTEST_KEYS_MAX][33];    /* its questions, as its script has them */
	int          nasked, nkey;         /* the script's, and with those a run answered besides */
	btest_answer got[BTEST_KEYS_MAX];
	int          ngot;
	bool         drawn, read;          /* its page was; its script was, for The Script and those questions */
	bool         script;               /* and is there: the file is still the one listed */
	bool         changed;              /* it is not: the page closes */
	/* the run */
	bool         on;
	long         pid;
	int          exit;                 /* the helper's end, as spawn_ended says it */
	btest_status st;
	int          sel;
	int          answered;             /* the question answered already, by its seq; -1 none */
	bool         stop, stop_said;      /* it is to stop; the helper heard so */
	bool         off;                  /* ...and then the handheld goes off, */
	unsigned     off_by;               /* at this time even if the test has not ended */
	const char  *how;                  /* how it ended, said over Your Answers; NULL as it should */
	bool         kept;
	/* rows' words */
	char         line[LINES_MAX][LB_LINE], says[LINES_MAX][LB_LINE], lead[LINES_MAX][LB_LINE], value[2][32], head[96];
} g_bt = { .answered = -1 };

bool boardtest_on(void) { return g_bt.on; }

/* A sentence in as many lines as it needs, as notes after `n` rows */
static int say(app *a, menu_row *rows, int n, const char *text)
{
	int i, k = ui_balance_lines(ui_font(UI_F_MENU), text, menu_std_width(a), LINES_MAX, g_bt.line);

	if (k > 1) ui_fit_drawn(text);    /* drawn in lines, said whole to the host's check */
	for (i = 0; i < k; i++) rows[n++] = MENU_NOTE(g_bt.line[i]);
	return n;
}

/* A sentence over a page's rows, in its header: closer lines than notes
 * have, so the rows and the keys keep their room. The height it takes */
static int lead_set(app *a, ui_font_role role, const char *text, char lines[LINES_MAX][LB_LINE])
{
	int n;

	memset(lines, 0, sizeof *lines * LINES_MAX);
	n = ui_balance_lines(ui_font(role), text, menu_std_width(a), LINES_MAX, lines);
	if (n > 1) ui_fit_drawn(text);
	return n * ui_font_line(role) + menu_pad() / 2;
}

static void lead_draw(app *a, const SDL_Rect *r, ui_font_role role, char lines[LINES_MAX][LB_LINE], SDL_Color col)
{
	int i;

	for (i = 0; i < LINES_MAX && lines[i][0]; i++)
		ui_text(a->r, ui_font(role), lines[i], r->x + r->w / 2, ui_line_y(role, r->y + i * ui_font_line(role)), 0, col);
}

/* What a test does, over its page's rows; a step's words, or a question's
 * too long for a heading, over its answers; and the quiet size: the line over
 * What It Sends' and Your Answers' rows, and a question of many lines */
static void says_header(app *a, const SDL_Rect *r)  { lead_draw(a, r, UI_F_MENU, g_bt.says, UI_TEXT_SOFT); }
static void words_header(app *a, const SDL_Rect *r) { lead_draw(a, r, UI_F_MENU, g_bt.line, UI_TEXT); }
static void lead_header(app *a, const SDL_Rect *r)  { lead_draw(a, r, UI_F_META, g_bt.lead, UI_TEXT_SOFT); }

static int hints(menu_row *rows, int n, const key_hint *h, int nh)
{
	rows[n++] = MENU_NOTE(keyhints_legend(h, nh));
	return n;
}

static menu_style style(app *a)
{
	menu_style st;

	memset(&st, 0, sizeof st);
	st.fixed_w = menu_std_width(a);
	st.accent = MENU_ZYPEROS;
	st.close = true;               /* every row in sight, where they fit at all */
	st.pin_foot = true;            /* the keys stay under a list that scrolls */
	return st;
}

/* ---- the list ------------------------------------------------------------ */

/* The helper reads the card's tests: it checks each one's signature, seconds
 * of work for a card with many large files. One still at it from the last
 * time the page was open may have passed over what was copied since: it is
 * not this visit's, and another starts at its end (list_step). */
static void list_start(void)
{
	static char helper[PATH_MAX], dir[PATH_MAX], out[PATH_MAX];
	char *argv[] = { helper, "list", dir, "--out", out, "--keys", (char *)keys_dir(),
	                 "--handheld", (char *)btest_at.handheld, "--board", (char *)btest_at.board,
	                 "--version", (char *)btest_at.version, "--today", (char *)today(), NULL };

	g_bt.list = LIST_READING;
	g_bt.ntest = 0;
	g_bt.anew = g_bt.listing != 0;
	if (g_bt.anew) return;
	snprintf(helper, sizeof helper, "%s/zyperos-tests", P_ROOT);
	snprintf(dir, sizeof dir, "%s/Tests", P_CARD);
	in_run("list", out);
	if (btest_folder()) g_bt.listing = spawn_child(argv);
	if (g_bt.listing > 0) return;
	g_bt.listing = 0;
	g_bt.list = LIST_FAILED;
}

static void list_step(void)
{
	char out[PATH_MAX];
	int status;

	if (!g_bt.listing || !spawn_ended(g_bt.listing, &status)) return;
	g_bt.listing = 0;
	if (g_bt.anew) {
		list_start();
		redraw_now();
		return;
	}
	g_bt.list = status ? LIST_FAILED : LIST_READY;
	g_bt.ntest = status ? 0 : btest_list_read(in_run("list", out), g_bt.test, TESTS_MAX);
	fprintf(stderr, "board tests: %d on the card%s\n", g_bt.ntest, status ? ", the list not made" : "");
	redraw_now();
}

/* A test's value: its item's number, or why it does not run here */
static const char *fit_value(const btest_test *t, char *out, size_t n)
{
	if (!strcmp(t->fit, "other"))   return T(S_BOARDTEST_FIT_OTHER);
	/* a fix is for a ZyperOS that knows fixes */
	if (!strcmp(t->fit, "old") || !strcmp(t->fit, "fix")) return T(S_BOARDTEST_FIT_OLD);
	if (!strcmp(t->fit, "new"))     return T(S_BOARDTEST_FIT_NEW);
	if (!strcmp(t->fit, "ended"))   return T(S_BOARDTEST_FIT_ENDED);
	if (!strcmp(t->fit, "damaged")) return T(S_BOARDTEST_FIT_DAMAGED);
	snprintf(out, n, "#%d", t->item);
	return out;
}

static int list_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static char item[TESTS_MAX][16];
	app *a = ctx;
	int i, n = 0;

	list_step();
	*heading = T(S_BOARDTEST_ROW);
	for (i = 0; i < g_bt.ntest && n < max - 2 * LINES_MAX; i++)
		rows[n++] = (menu_row){ g_bt.test[i].name, fit_value(&g_bt.test[i], item[i], sizeof item[i]),
		                        !strcmp(g_bt.test[i].fit, "fits") };
	if (n) rows[n++] = MENU_RULE;
	n = say(a, rows, n, T(g_bt.list == LIST_READING ? S_BOARDTEST_READING :
	                      g_bt.list == LIST_FAILED ? S_BOARDTEST_UNREAD :
	                      g_bt.ntest ? S_BOARDTEST_NOTHING_RUNS : S_BOARDTEST_EMPTY));
	if (g_bt.ntest)
		return hints(rows, n, (key_hint[]){ { "A", T(S_GAMES_OPEN) }, { "B", T(S_REPORT_KEY_BACK) } }, 2);
	return hints(rows, n, (key_hint[]){ { "B", T(S_REPORT_KEY_BACK) } }, 1);
}

/* ---- a test's page ------------------------------------------------------- */

static menu_style page_style(app *a)
{
	menu_style st = style(a);

	st.header = says_header;
	st.header_h = lead_set(a, UI_F_MENU, g_bt.t.says, g_bt.says);
	return st;
}

/* The test's file, read for The Script and for the questions it names */
static void script_need(void)
{
	size_t len;
	char *raw;

	if (g_bt.read) return;
	g_bt.read = true;
	raw = btest_script_read(g_bt.t.path, g_bt.t.sum, &len);
	g_bt.script = raw != NULL;
	g_bt.nasked = raw ? btest_script_asks(raw, g_bt.key, BTEST_KEYS_MAX) : 0;
	boardtest_script_set(raw, raw ? len : 0);
	free(raw);
}

/* The file is not the one whose page this is: said, the page closes (page_key)
 * and the card's tests are read anew */
static void changed(app *a)
{
	fprintf(stderr, "board tests: %s is not the file that was listed\n", g_bt.t.id);
	hometoast_about(TOASTART_CHIP, TOAST_WARNING, g_bt.t.name, T(S_BOARDTEST_CHANGED), true);
	g_bt.changed = true;
	list_start();
}

static int page_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	int n = 0;

	(void)ctx;
	(void)max;
	/* The page is on screen first, and its file is read after: a card can
	 * be slow to give it */
	if (g_bt.drawn) script_need();
	else redraw_now();
	g_bt.drawn = true;
	*heading = g_bt.t.name;
	/* The longest it can take, so a part of a minute is a whole one */
	snprintf(g_bt.value[0], sizeof g_bt.value[0], T(S_BOARDTEST_MINUTES), (g_bt.t.limit + 59) / 60);
	snprintf(g_bt.value[1], sizeof g_bt.value[1], TN(S_BOARDTEST_LINES, g_bt.t.lines), g_bt.t.lines);
	rows[n++] = (menu_row){ T(S_BOARDTEST_START), g_bt.value[0], true };
	rows[n++] = (menu_row){ T(S_BOARDTEST_READ), g_bt.value[1], true };
	rows[n++] = (menu_row){ T(S_REPORT_WHAT), NULL, true };
	rows[n++] = MENU_RULE;
	return hints(rows, n, (key_hint[]){ { "A", T(S_KEYHINT_CHOOSE) }, { "B", T(S_REPORT_KEY_BACK) } }, 2);
}

static menu_style sends_style(app *a)
{
	menu_style st = style(a);

	st.header = lead_header;
	st.header_h = lead_set(a, UI_F_META, T(S_BOARDTEST_PRIVACY), g_bt.lead);
	return st;
}

/* Read-only, as Report a Bug's What It Sends (src/report_screen.c) */
static int sends_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	int n = 0;

	(void)ctx;
	(void)max;
	*heading = T(S_REPORT_WHAT);
	rows[n++] = (menu_row){ T(S_REPORT_HANDHELD), plat_profile()->name, false };
	rows[n++] = (menu_row){ T(S_ABOUT_VERSION), ZYPEROS_VERSION, false };
	rows[n++] = (menu_row){ T(S_BOARDTEST_YOUR_ANSWERS), NULL, false };
	rows[n++] = (menu_row){ T(S_BOARDTEST_LOG), NULL, false };
	rows[n++] = MENU_RULE;
	return hints(rows, n, (key_hint[]){ { "B", T(S_REPORT_KEY_BACK) } }, 1);
}

/* ---- a test that runs ---------------------------------------------------- */

/* The step's words over its bar, in the panel's header */
static void step_header(app *a, const SDL_Rect *r)
{
	const int lh = ui_font_line(UI_F_MENU);
	const btest_status *s = &g_bt.st;
	int n = 0;

	while (n < LINES_MAX && g_bt.line[n][0]) n++;
	words_header(a, r);
	ds_bar(a->r, r->x, r->y + n * lh + 2 * DS_GRID, r->w,
	       s->total > 0 && s->step > 0 ? r->w * (s->step < s->total ? s->step : s->total) / s->total : 0, 255);
}

/* "Step 3 of 5", or the test's name before its first */
static const char *run_heading(void)
{
	if (!g_bt.st.step) return g_bt.t.name;
	snprintf(g_bt.head, sizeof g_bt.head, T(S_BOARDTEST_STEP), g_bt.st.step, g_bt.st.total);
	return g_bt.head;
}

static bool putting_back(void) { return g_bt.stop || g_bt.st.state == BTEST_UNDO || g_bt.st.state >= BTEST_DONE; }

static bool asking(void)
{
	return g_bt.st.state == BTEST_ASK && g_bt.st.nanswers > 0 && !putting_back();
}

/* The panel of the run's moment: putting it back, a question or a step */
static void run_draw(app *a)
{
	menu_style st = style(a);
	menu_row rows[LINES_MAX + 4];
	const char *heading;
	int i, n = 0, sel = -1;

	if (putting_back()) {
		heading = T(S_BOARDTEST_UNDO);
		n = say(a, rows, 0, T(S_BOARDTEST_UNDO_NOTE));
	} else if (asking()) {
		menu_row q[sizeof g_bt.st.answer / sizeof *g_bt.st.answer + 2];

		heading = g_bt.st.words;
		if (ui_text_width(ui_font(UI_F_LABEL), heading) > st.fixed_w) {
			heading = run_heading();
			st.header = words_header;
			st.header_h = lead_set(a, UI_F_MENU, g_bt.st.words, g_bt.line);
			/* The quiet size where the menu's is too tall for the answers
			 * to be in sight with it, or over two lines */
			if (g_bt.line[2][0] || g_bt.st.nanswers > menu_close_fit(st.header_h)) {
				st.header = lead_header;
				st.header_h = lead_set(a, UI_F_META, g_bt.st.words, g_bt.lead);
			}
		}
		for (i = 0; i < g_bt.st.nanswers; i++)
			/* The helper's own last answer, in the player's words */
			q[n++] = (menu_row){ i == g_bt.st.nanswers - 1 ? T(S_BOARDTEST_NOT_SURE) : g_bt.st.answer[i], NULL, true };
		sel = g_bt.sel;
		q[n++] = MENU_RULE;
		n = hints(q, n, (key_hint[]){ { "A", T(S_KEYHINT_CHOOSE) }, { "Y", T(S_BOARDTEST_AGAIN) },
		                              { "B", T(S_KEYHINT_STOP) } }, 3);
		menu_draw_styled(a, &st, heading, q, n, sel);
#ifdef ZYPEROS_DESK
		desk_note_focus(g_bt.st.words, sel, q[sel].label);
#endif
		return;
	} else {
		heading = run_heading();
		st.header = step_header;
		st.header_h = lead_set(a, UI_F_MENU, g_bt.st.words[0] ? g_bt.st.words : T(S_BOARDTEST_STARTING), g_bt.line) +
		              2 * DS_GRID + DS_BAR;
		n = hints(rows, 0, (key_hint[]){ { "B", T(S_KEYHINT_STOP) } }, 1);
	}
	menu_draw_styled(a, &st, heading, rows, n, sel);
#ifdef ZYPEROS_DESK
	desk_note_focus(heading, 0, g_bt.st.words);
#endif
}

/* Everything of the launcher's that would start or show by itself, held while
 * the test runs, and let go after it. Auto Off and System Update's look ask
 * boardtest_on */
static void hold(app *a, bool on)
{
	g_bt.on = on;
	side_lights_hold(on);
	dlq_game(on);
	if (on) {
		albmend_stop();             /* the shelf goes on with it */
		sync_game_begin(a);         /* over a second of it, the loading picture says so */
		immichd_game_begin();
		meshd_game_begin();
	} else {
		syncd_game_end(NULL);
		immichd_game_end();
		meshd_game_end();
	}
}

/* POWER, or the battery empty: the test stops, and the handheld goes off once
 * it is back as it was */
static menu_result run_power(app *a, void *ctx)
{
	(void)a;
	(void)ctx;
	if (!g_bt.off) {
		fprintf(stderr, "board tests: the handheld is to go off: the test stops first\n");
		g_bt.off_by = plat_now_ms() + OFF_WAIT_S * 1000u;
	}
	g_bt.stop = g_bt.off = true;
	return MENU_DONE;
}

/* B or MENU: asked first, the test going on under the question */
static void run_stop(app *a)
{
	const menu_style over = { .on_power = run_power };
	char text[256];
	int r;

	uisound_play(DS_SOUND_BACK);
	cq_text(CQ_BT_STOP, text, sizeof text);
	r = confirm_ask_ex(a, CQ_BT_STOP, text, &over, NULL, NULL);
	/* MENU closed the question, and only it: the test's screen stays */
	if (menu_closing()) {
		g_menu_closing = false;
		panel_return();
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	if (r == CQ_RIGHT) g_bt.stop = true;
}

static void run_status(void)
{
	char file[PATH_MAX];
	btest_status s;

	if (!btest_status_read(in_run("status", file), &s) || s.seq == g_bt.st.seq) return;
	/* A question's cursor starts on its first answer, the same one asked
	 * again too */
	if (s.state == BTEST_ASK) g_bt.sel = 0;
	g_bt.st = s;
	redraw_now();
}

static void run_keys(app *a)
{
	const bool open = asking() && g_bt.st.seq != g_bt.answered;
	bool said;
	int b;

	if (asking()) {
		if (in_repeat(&a->in, IN_UP)) g_bt.sel = list_step_heard(a, IN_UP, g_bt.st.nanswers, g_bt.sel);
		if (in_repeat(&a->in, IN_DOWN)) g_bt.sel = list_step_heard(a, IN_DOWN, g_bt.st.nanswers, g_bt.sel);
	}
	for (b = 0; b < IN_COUNT; b++) {
		if (!a->in.pressed[b] || (b != IN_ACCEPT && b != IN_Y)) continue;
		said = open && (b == IN_Y ? btest_say_again(g_bt.st.seq) : btest_say_answer(g_bt.st.seq, g_bt.sel));
		if (said) g_bt.answered = g_bt.st.seq;
		uisound_play(said ? DS_SOUND_ACCEPT : DS_SOUND_DENY);
		return;
	}
}

/* The run's screen, up to the helper's end, or to the last moment POWER waits
 * for it. False when the launcher ends */
static bool run_screen(app *a)
{
	bool ended = false;
	int lv = panel_open();
	float k;

	while (!ended && !want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		/* Its last status is written before it ends, so read after */
		ended = spawn_ended(g_bt.pid, &g_bt.exit);
		run_status();
		if (ended) {
			fprintf(stderr, "board tests: the helper ended with %d\n", g_bt.exit);
			break;
		}
		if (g_bt.off && (int)(plat_now_ms() - g_bt.off_by) >= 0) {
			fprintf(stderr, "board tests: the test has not ended after %d s: the handheld goes off without it\n",
			        OFF_WAIT_S);
			ended = true;
			break;
		}
		if (a->in.pressed[IN_POWER] || idle_due(a)) run_power(a, NULL);
		if (!putting_back()) {
			if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU]) {
				run_stop(a);
				continue;
			}
			run_keys(a);
		}
		/* The helper hears a line only once it has made its FIFO, moments
		 * after it starts: said until it is heard */
		if (g_bt.stop && !g_bt.stop_said) g_bt.stop_said = btest_say_stop();
		levels_keys(&a->in, BOOST_HIDE);
		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		run_draw(a);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	/* What comes next opens in its place */
	panel_close(a, lv, true);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return ended;
}

/* ---- the answers --------------------------------------------------------- */

/* The answer to `key`, in the player's words, or "Not run" */
static const char *answer_of(const char *key, bool *run)
{
	int i;

	for (i = 0; i < g_bt.ngot; i++)
		if (!strcmp(g_bt.got[i].key, key)) {
			*run = true;
			return strcmp(g_bt.got[i].answer, "Not Sure") ? g_bt.got[i].answer : T(S_BOARDTEST_NOT_SURE);
		}
	*run = false;
	return T(S_BOARDTEST_NOT_RUN);
}

/* The questions the script names, in its order, then any answered that it
 * does not (a key its shell made) */
static void keys_join(void)
{
	int i, k;

	/* Not a key of the run before */
	g_bt.nkey = g_bt.nasked;
	for (i = 0; i < g_bt.ngot && g_bt.nkey < BTEST_KEYS_MAX; i++) {
		for (k = 0; k < g_bt.nkey && strcmp(g_bt.key[k], g_bt.got[i].key); k++)
			;
		if (k == g_bt.nkey) snprintf(g_bt.key[g_bt.nkey++], sizeof g_bt.key[0], "%s", g_bt.got[i].key);
	}
}

static int answers_build(app *a, menu_row *rows, const char **heading)
{
	int i, n = 0;
	bool run;

	*heading = T(S_BOARDTEST_ANSWERS);
	for (i = 0; i < g_bt.nkey; i++) {
		const char *v = answer_of(g_bt.key[i], &run);

		rows[n++] = (menu_row){ g_bt.key[i], v, run };
	}
	if (!n) n = say(a, rows, n, T(S_BOARDTEST_NO_ANSWERS));
	rows[n++] = MENU_RULE;
	return hints(rows, n, (key_hint[]){ { "A", T(S_BOARDTEST_KEEP) }, { "B", T(S_BOARDTEST_DONT_KEEP) } }, 2);
}

static int kept_build(app *a, menu_row *rows, const char **heading)
{
	int n;

	*heading = T(S_BOARDTEST_ANSWERS);
	n = say(a, rows, 0, T(g_bt.kept ? S_BOARDTEST_KEPT : S_BOARDTEST_NOT_KEPT));
	if (g_bt.kept) return hints(rows, n, (key_hint[]){ { "A", T(S_STICKS_KEY_DONE) } }, 1);
	return hints(rows, n, (key_hint[]){ { "A", T(S_UPDATE_TRY_AGAIN) }, { "B", T(S_BOARDTEST_DONT_KEEP) } }, 2);
}

typedef int (*read_build)(app *a, menu_row *rows, const char **heading);
#define READ_ROWS (BTEST_KEYS_MAX + 2 * LINES_MAX + 2)

/* The line over the answers, and the height it takes */
static int answers_lead(app *a)
{
	return lead_set(a, UI_F_META, g_bt.how ? g_bt.how : T(S_BOARDTEST_REPORT), g_bt.lead);
}

/* More answers than the panel has room for have a cursor, which takes the
 * list with it; fewer are read as they stand */
static bool read_long(app *a) { return g_bt.nkey > menu_close_fit(answers_lead(a)); }

static void read_draw(app *a, read_build build, int sel)
{
	menu_style st = style(a);
	menu_row rows[READ_ROWS];
	const char *heading;
	int n = build(a, rows, &heading);

	st.visits_all = build == answers_build && read_long(a);
	if (build == answers_build && (g_bt.how || g_bt.nkey)) {
		st.header = lead_header;
		st.header_h = answers_lead(a);
	}
	menu_draw_styled(a, &st, heading, rows, n, st.visits_all ? sel : -1);
#ifdef ZYPEROS_DESK
	desk_note_focus(heading, sel, rows[0].label);
#endif
}

/* A page with something to decide, or to read: A or B, whichever was pressed;
 * IN_COUNT when the handheld goes off, the launcher ends or Quick Settings
 * wants the shelf, which decide nothing. B is a key of it
 * unless `one`, and MENU leaves nothing undecided: it is B on a page with one
 * key, and denied on one with two */
static in_button read_page(app *a, read_build build, bool one)
{
	in_button got = IN_COUNT;
	int lv = panel_open(), sel = 0, b;
	float k;

	while (got == IN_COUNT && !want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); return IN_COUNT; }
		if (a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			got = IN_ACCEPT;
		} else if (a->in.pressed[IN_BACK] || (one && a->in.pressed[IN_MENU])) {
			menu_leaving(a);
			got = IN_BACK;
		} else if (a->in.pressed[IN_MENU] || a->in.pressed[IN_X] || a->in.pressed[IN_Y]) {
			uisound_play(DS_SOUND_DENY);
		}
		/* The shelf is wanted (sheet_shelf): nothing decided, as on POWER */
		if (page_select(a, NULL) == SELECT_RESUME) break;
		if (build == answers_build && read_long(a))
			for (b = IN_UP; b <= IN_DOWN; b += IN_DOWN - IN_UP)
				if (in_repeat(&a->in, (in_button)b)) sel = list_step_heard(a, (in_button)b, g_bt.nkey, sel);
		levels_keys(&a->in, BOOST_HIDE);
		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		read_draw(a, build, sel);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, !a->running || got == IN_ACCEPT);
	return got;
}

/* The answers of `j` onto the card, or given up (`keep` false), and the
 * journal gone with that. A toast says so first: both are flushed to the
 * card, which takes the time it takes. False, and the journal stays, when the
 * card did not take them */
static bool settle(app *a, const btest_journal *j, bool keep)
{
	wait_toast(a, TOASTART_CHIP, T(keep ? S_BOARDTEST_KEEPING : S_BOARDTEST_CLEARING));
	if (keep && !btest_save(&j->t, &j->end, j->a, j->n, !j->ended)) return false;
	btest_journal_drop();
	return true;
}

/* Kept, or tried again until the card takes them or they are given up */
static void keep(app *a, const btest_journal *j)
{
	in_button b;

	do {
		g_bt.kept = settle(a, j, true);
		uisound_play(g_bt.kept ? DS_SOUND_REWARD : DS_SOUND_DENY);
		b = read_page(a, kept_build, g_bt.kept);
	} while (!g_bt.kept && b == IN_ACCEPT);
	if (!g_bt.kept && b == IN_BACK) settle(a, j, false);
}

/* ---- answers nobody has decided about ------------------------------------ */

/* The words about a test that was cut short at `step`: all is back as it was,
 * or a restart makes it so */
static void early_text(int step, bool restart, char *out, size_t n)
{
	if (step > 0 && restart) snprintf(out, n, T(S_BOARDTEST_EARLY_ASK_RESTART), step);
	else if (step > 0) cq_text(CQ_BT_EARLY, out, n, step);
	else snprintf(out, n, "%s", T(restart ? S_BOARDTEST_EARLY_FIRST_RESTART : S_BOARDTEST_EARLY_FIRST));
}

/* The words about answers of a test that was done: the question's own, or
 * where a restart is still needed, saying so */
static void done_text(bool restart, char *out, size_t n)
{
	if (restart) snprintf(out, n, "%s", T(S_BOARDTEST_DONE_ASK_RESTART));
	else cq_text(CQ_BT_DONE, out, n);
}

/* The journal's question, once: kept or given up, the journal goes. MENU and
 * POWER decide nothing, so the next start asks again. `itself`: it comes with
 * nobody asking, so it takes no key that is on its way down already. False
 * when there is no journal */
static bool journal_ask(app *a, bool itself)
{
	/* Its own: the page behind may show another test */
	static btest_journal j;
	usbpower_guard guard;
	char text[512];
	cq_id q;
	int r;

	if (!btest_journal_read(&j)) return false;
	q = j.ended && j.end.state == BTEST_DONE ? CQ_BT_DONE : CQ_BT_EARLY;
	if (q == CQ_BT_DONE) done_text(!btest_put_back(), text, sizeof text);
	else early_text(j.end.step, !btest_put_back(), text, sizeof text);
	if (itself) ask_guard_start(a, &guard);
	r = confirm_ask_ex(a, q, text, NULL, NULL, itself ? &guard : NULL);
	fprintf(stderr, "board tests: the answers of %s, %s at step %d: %s\n", j.t.id,
	        q == CQ_BT_DONE ? "done" : "stopped", j.end.step,
	        r == CQ_RIGHT ? "kept" : r == CQ_LEFT ? "not kept" : "not decided");
	if (r == CQ_RIGHT) keep(a, &j);
	else if (r == CQ_LEFT) settle(a, &j, false);
	return true;
}

bool boardtest_early_due(void)
{
	btest_journal j;

	place();
	return btest_journal_read(&j);
}

void boardtest_early(app *a)
{
	place();
	journal_ask(a, true);
}

/* ---- Start Test ---------------------------------------------------------- */

static long run_start(void)
{
	static char helper[PATH_MAX], card2[sizeof ((card2_state *)0)->mount];
	char *argv[] = { helper, "run", g_bt.t.path, "--sum", g_bt.t.sum, "--keys", (char *)keys_dir(),
	                 "--run", (char *)btest_at.run,
	                 "--handheld", (char *)btest_at.handheld, "--board", (char *)btest_at.board,
	                 "--version", (char *)btest_at.version, "--today", (char *)today(),
	                 "--state", (char *)btest_at.state, "--card", (char *)P_CARD, NULL, NULL, NULL };
	card2_state c;

	snprintf(helper, sizeof helper, "%s/zyperos-tests", P_ROOT);
	/* The second card is read-only for the test too */
	if (card2_read(card2_state_path(), &c) && c.state == CARD2_MOUNTED && c.mount[0]) {
		snprintf(card2, sizeof card2, "%s", c.mount);
		argv[sizeof argv / sizeof *argv - 3] = "--card";
		argv[sizeof argv / sizeof *argv - 2] = card2;
	}
	return spawn_child(argv);
}

static str_id why_not(void)
{
	bool charging = false;
	int pct = -1;
	str_id why;

	if (!battery_now(&pct, &charging)) pct = -1;
	why = btest_blocked(pct, charging, g_ctl_game.on, up_running());
	/* The one a launcher that crashed left behind is still undoing itself */
	return why == S_COUNT && btest_running() ? S_BOARDTEST_BUSY : why;
}

/* Why the test on the page does not run: it failed to, or waits for the
 * player or for something else to end */
static void not_started(str_id why)
{
	hometoast_about(TOASTART_CHIP, why == S_BOARDTEST_NO_START ? TOAST_FAILED : TOAST_WARNING, g_bt.t.name, T(why), true);
}

static void test_run(app *a)
{
	static btest_journal j;
	str_id why = why_not();
	char file[PATH_MAX];
	bool ended;

	/* Answers nobody has decided about come first: a run writes its own
	 * journal in their place. And before btest_ready, which takes away the
	 * status that says whether all is back */
	if (why == S_COUNT && journal_ask(a, false)) return;
	if (why == S_COUNT && !btest_ready()) why = S_BOARDTEST_NO_START;
	if (why != S_COUNT) {
		not_started(why);
		return;
	}
	memset(&g_bt.st, 0, sizeof g_bt.st);
	g_bt.st.state = BTEST_STARTING;
	g_bt.answered = -1;
	g_bt.stop = g_bt.stop_said = g_bt.off = false;
	g_bt.how = NULL;
	g_bt.sel = g_bt.ngot = g_bt.exit = 0;
	script_need();
	hold(a, true);
	g_bt.pid = run_start();
	ended = g_bt.pid <= 0 || run_screen(a);
	hold(a, false);
	if (!ended) return;
	if (g_bt.off) {
		power_off(a);
		return;
	}
	/* Another file is at the path now, signed or not: not what was read */
	if (g_bt.pid > 0 && g_bt.exit == BTEST_CHANGED) {
		changed(a);
		return;
	}
	/* It refused the test, or it never ran: no start, or an end of its own
	 * (127, a run still there) with nothing said. A journal is not this
	 * run's then */
	if (g_bt.pid <= 0 || g_bt.st.state == BTEST_REFUSED || (!g_bt.st.seq && g_bt.exit > 0)) {
		fprintf(stderr, "board tests: %s did not run: %s\n", g_bt.t.id, g_bt.st.error);
		not_started(S_BOARDTEST_NO_START);
		return;
	}
	/* Gone with no end said: it was killed */
	if (g_bt.st.state < BTEST_DONE) {
		if (!journal_ask(a, true)) not_started(S_BOARDTEST_NO_START);
		return;
	}
	if (!btest_put_back()) g_bt.how = T(S_BOARDTEST_RESTART);
	else if (g_bt.st.state == BTEST_TIMEOUT) g_bt.how = T(S_BOARDTEST_TIMEOUT);
	else if (g_bt.st.state == BTEST_FAILED) g_bt.how = T(S_BOARDTEST_FAILED);
	if (g_bt.st.error[0]) fprintf(stderr, "board tests: %s: %s\n", g_bt.t.id, g_bt.st.error);
	g_bt.ngot = btest_answers_read(in_run("answers", file), g_bt.got, BTEST_KEYS_MAX);
	keys_join();
	j = (btest_journal){ .t = g_bt.t, .end = g_bt.st, .ended = true, .n = g_bt.ngot };
	memcpy(j.a, g_bt.got, sizeof j.a);
	switch (read_page(a, answers_build, false)) {
	case IN_ACCEPT: keep(a, &j); break;
	case IN_BACK:   settle(a, &j, false); break;
	default:        break;             /* not decided: the next start asks */
	}
}

/* ---- the screens' keys --------------------------------------------------- */

static menu_result page_key(app *a, void *ctx, in_button key, int sel)
{
	menu_row rows[8];
	const char *heading;
	menu_style st;
	int n;

	if (key != IN_ACCEPT) return MENU_STAY;
	n = page_build(ctx, rows, 8, &heading);
	if (sel < 0 || sel >= n || !rows[sel].live) return MENU_STAY;
	if (rows[sel].label == T(S_BOARDTEST_START)) test_run(a);
	else if (rows[sel].label == T(S_BOARDTEST_READ)) {
		script_need();
		if (g_bt.script) boardtest_script_screen(a);
		else changed(a);
	} else {
		st = sends_style(a);
		menu_run(a, &st, sends_build, NULL, a);
	}
	return g_bt.changed ? MENU_DONE : MENU_STAY;
}

/* The page of g_bt.t */
static void page_open(app *a)
{
	menu_style st = page_style(a);

	g_bt.drawn = g_bt.read = g_bt.script = g_bt.changed = false;
	menu_run(a, &st, page_build, page_key, a);
	boardtest_script_set(NULL, 0);
}

static menu_result list_key(app *a, void *ctx, in_button key, int sel)
{
	(void)ctx;
	if (key != IN_ACCEPT) return MENU_STAY;
	if (sel < g_bt.ntest && !strcmp(g_bt.test[sel].fit, "fits")) {
		g_bt.t = g_bt.test[sel];
		page_open(a);
	}
	return MENU_STAY;
}

void boardtest_screen(app *a)
{
	menu_style st = style(a);

	place();
	list_start();
	menu_run(a, &st, list_build, list_key, a);
}

/* ---- the shots ----------------------------------------------------------- */

/* The words of the R36S family's light test, item 220 */
static void pose(void)
{
	static const char *const fit[] = { "fits", "other", "old", "new", "ended", "damaged" };
	static const char *const name[] = { "Which Light Is Which", "K36 Sticks", "Rumble Motor", "Panel Timing",
	                                    "Headphone Switch", "speaker.test" };
	static const int item[] = { 220, 231, 198, 142, 175, 0 };
	static const char *const key[] = { "light-1", "light-2", "light-3", "light-4", "light-5" };
	static const char script[] =
		"test() {\n"
		"\tfor n in 1 2 3 4 5; do\n"
		"\t\tstep $n 5 \"Look at the light under the screen.\"\n"
		"\t\tline_on LED$n || continue\n"
		"\t\tuntil ask light-$n \"Which color is lit?\" Red Blue Green \"Another Color\" Nothing; do\n"
		"\t\t\tline_off LED$n; sleep 1; line_on LED$n\n"
		"\t\tdone\n"
		"\t\tline_off LED$n\n"
		"\tdone\n"
		"}\n"
		"undo() { lines_release; }\n";
	static const char *const answer[] = { "Red", "Blue", "Green", "Another Color", "Nothing", "Not Sure" };
	size_t i;

	place();
	g_bt.list = LIST_READY;
	g_bt.ntest = (int)(sizeof fit / sizeof *fit);
	for (i = 0; i < sizeof fit / sizeof *fit; i++) {
		btest_test *t = &g_bt.test[i];

		memset(t, 0, sizeof *t);
		snprintf(t->fit, sizeof t->fit, "%s", fit[i]);
		snprintf(t->name, sizeof t->name, "%s", name[i]);
		t->item = item[i];
	}
	g_bt.t = g_bt.test[0];
	snprintf(g_bt.t.says, sizeof g_bt.t.says, "It turns 5 lights on, one at a time, and asks what you see.");
	g_bt.t.limit = 300;
	g_bt.t.lines = 11;
	boardtest_script_set(script, sizeof script - 1);
	g_bt.drawn = false;            /* and page_build reads none */
	g_bt.nkey = 5;
	for (i = 0; i < 5; i++) snprintf(g_bt.key[i], sizeof g_bt.key[i], "%s", key[i]);
	g_bt.ngot = 3;
	for (i = 0; i < 3; i++) {
		snprintf(g_bt.got[i].key, sizeof g_bt.got[i].key, "%s", key[i]);
		snprintf(g_bt.got[i].answer, sizeof g_bt.got[i].answer, "%s", i == 2 ? "Not Sure" : answer[i]);
	}
	memset(&g_bt.st, 0, sizeof g_bt.st);
	g_bt.st.state = BTEST_STEP;
	g_bt.st.step = 3;
	g_bt.st.total = 5;
	snprintf(g_bt.st.words, sizeof g_bt.st.words, "Look at the light under the screen.");
	g_bt.st.nanswers = 6;
	for (i = 0; i < 6; i++) snprintf(g_bt.st.answer[i], sizeof g_bt.st.answer[i], "%s", answer[i]);
	g_bt.stop = g_bt.kept = false;
	g_bt.how = NULL;
	g_bt.sel = 0;
}

static void menu_shot(app *a, menu_build_fn build)
{
	menu_row rows[TESTS_MAX + 2 * LINES_MAX + 8];
	menu_style st = build == page_build ? page_style(a) : build == sends_build ? sends_style(a) : style(a);
	const char *heading;
	int n = build(a, rows, (int)(sizeof rows / sizeof *rows), &heading), sel;

	sel = menu_step_sel(rows, n, -1, 1);
	menu_draw_styled(a, &st, heading, rows, n, sel >= 0 && rows[sel].live ? sel : -1);
}

bool boardtest_shot(app *a, const char *state)
{
	static const struct { const char *name; str_id why; } no[] = {
		{ "battery", S_BOARDTEST_BATTERY }, { "game", S_BOARDTEST_GAME }, { "update", S_BOARDTEST_UPDATE },
		{ "busy", S_BOARDTEST_BUSY }, { "no-start", S_BOARDTEST_NO_START },
		{ "changed", S_BOARDTEST_CHANGED },
	};
	char text[512];
	size_t i;

	pose();
	for (i = 0; i < sizeof no / sizeof *no; i++)
		if (!strcmp(state, no[i].name)) {
			menu_shot(a, page_build);
			not_started(no[i].why);
			return true;
		}
	if (!strcmp(state, "list")) {
		menu_shot(a, list_build);
	} else if (!strcmp(state, "empty") || !strcmp(state, "reading") || !strcmp(state, "unread")) {
		g_bt.ntest = 0;
		g_bt.list = state[0] == 'e' ? LIST_READY : state[0] == 'r' ? LIST_READING : LIST_FAILED;
		menu_shot(a, list_build);
	} else if (!strcmp(state, "page")) {
		menu_shot(a, page_build);
	} else if (!strcmp(state, "sends")) {
		menu_shot(a, sends_build);
	} else if (!strcmp(state, "script")) {
		boardtest_script_draw(a);
	} else if (!strcmp(state, "starting")) {
		g_bt.st = (btest_status){ .state = BTEST_STARTING };
		run_draw(a);
	} else if (!strcmp(state, "step")) {
		run_draw(a);
	} else if (!strcmp(state, "ask") || !strcmp(state, "ask-long")) {
		g_bt.st.state = BTEST_ASK;
		snprintf(g_bt.st.words, sizeof g_bt.st.words, "%s", state[3]
		         ? "Look at the front of the handheld, under the screen and beside the buttons. Which color is lit now?"
		         : "Which color is lit?");
		run_draw(a);
	} else if (!strcmp(state, "ask-seven")) {
		/* As many as a question can have, and Not Sure the last */
		g_bt.st.state = BTEST_ASK;
		snprintf(g_bt.st.words, sizeof g_bt.st.words, "Which color is lit?");
		g_bt.st.nanswers = 7;
		snprintf(g_bt.st.answer[5], sizeof g_bt.st.answer[5], "Blinking");
		run_draw(a);
	} else if (!strcmp(state, "undo")) {
		g_bt.stop = true;
		run_draw(a);
	} else if (!strcmp(state, "answers") || !strcmp(state, "answers-timeout") || !strcmp(state, "answers-failed") ||
	           !strcmp(state, "answers-restart")) {
		if (state[7]) g_bt.how = T(state[8] == 't' ? S_BOARDTEST_TIMEOUT : state[8] == 'f' ? S_BOARDTEST_FAILED : S_BOARDTEST_RESTART);
		read_draw(a, answers_build, 0);
	} else if (!strcmp(state, "answers-none")) {
		g_bt.nkey = g_bt.ngot = 0;
		read_draw(a, answers_build, 0);
	} else if (!strcmp(state, "answers-many")) {
		for (i = 0; i < 14; i++) snprintf(g_bt.key[i], sizeof g_bt.key[i], "light-%d", (int)i + 1);
		g_bt.nkey = 14;
		read_draw(a, answers_build, 9);
	} else if (!strcmp(state, "keeping") || !strcmp(state, "clearing")) {
		hometoast_say(TOASTART_CHIP, TOAST_PLAIN, T(state[0] == 'k' ? S_BOARDTEST_KEEPING : S_BOARDTEST_CLEARING), true);
	} else if (!strcmp(state, "kept") || !strcmp(state, "not-kept")) {
		g_bt.kept = state[0] == 'k';
		read_draw(a, kept_build, 0);
	} else if (!strcmp(state, "early-first") || !strcmp(state, "early-restart") || !strcmp(state, "early-first-restart")) {
		early_text(state[6] == 'f' ? 0 : 4, strstr(state, "restart"), text, sizeof text);
		confirm_preview(a, CQ_BT_EARLY, text);
	} else if (!strcmp(state, "done-restart")) {
		done_text(true, text, sizeof text);
		confirm_preview(a, CQ_BT_DONE, text);
	} else {
		return false;
	}
	return true;
}
