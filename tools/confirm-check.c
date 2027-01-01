/* SPDX-License-Identifier: GPL-3.0-only */
/* check-confirm, without a screen (src/confirmq.h): every question with two
 * answers, in every language, and the four of one answer.
 *
 *   - Every question of src/confirmq.h's table, each named once: the ones
 *     of the confirm panels lab's inventory (2026-11-22) and every one
 *     added since.
 *   - The answer that loses something marked on exactly the questions the
 *     list LOSES names, and on no other.
 *   - B: the safe answer (the left) everywhere but on the questions the list
 *     B_NONE names, where it leaves with nothing done: the two whose answers
 *     both go on, the USB offer (whose Keep Asking is kept for good) and
 *     PICO-8's new buttons (whose Later closes the menu). B never gives the
 *     right answer.
 *   - The two lists themselves: each name a question's, and there once.
 *
 * NO NUMBER OF QUESTIONS IS WRITTEN HERE. This held "60 questions" and "43
 * lose something" as numbers to be raised by hand. Two changes that each
 * added a question each raised them by one, from the same number: joined,
 * the two said the same number, with no conflict, and it was one short. Each
 * change was green alone, and the join failed. What the numbers guarded is
 * held by name now: every question against the lists (the loop in main), and
 * every name in the lists against the questions (names_stand), which is
 * where a name of a question renamed or taken out, or a name there twice,
 * shows. tools/confirm-lists-check.py plants each fault and sees it fail.
 *   - A second card not seen yet (2026-12-10), whose question alone starts
 *     on its right answer (CQ_START_RIGHT: Add Its Games, which loses
 *     nothing) and whose heading names the slot (CQ_HEAD_SLOT2, "TF2").
 *   - Why a port closed (2026-12-25, src/portclosed.h), a question a cause:
 *     its heading the port's name alone, one sentence that asks nothing;
 *     Close alone on the four no report can change, Close and Report a Bug
 *     on the seven one can lead to a repair of; the library named in it.
 *   - The keys: the cursor on the left answer at the start; Left and Right
 *     move and go round on a press, stop at the end held (and say the edge);
 *     Up and Down only say the edge; A takes the answer under the cursor and
 *     presses it; B presses the left answer or none; MENU and POWER leave.
 *   - The words, in each language: a heading (the action) that is no
 *     question, every answer and the question's words there; the question
 *     formatted whole with its words in it; Reset Hotkeys' yes the reset
 *     word Reset Buttons' is (not the game's restart); Storage's question
 *     for a system's video snaps naming the system; Install App's and
 *     Update App's word for the answer that reads on (Next), neither
 *     answer's own. */
#include "../src/confirmq.h"
#include "../src/i18n.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void check(int ok, const char *what, const char *more)
{
	if (!ok) {
		fails++;
		printf("FAIL %s%s%s\n", what, more ? ": " : "", more ? more : "");
	}
}

static const char *const LOSES[] = {
	"share-show-all",
#ifdef CONFIRM_PLANT_LOSES
	CONFIRM_PLANT_LOSES,       /* tools/confirm-lists-check.py: a name put here to see this fail */
#endif
	"wifi-forget", "wifi-forget-joined", "pico8-restart-display", "pico8-restart-buttons",
	"pico8-reset", "game-reset", "hotkeys-reset-game", "hotkeys-reset-system", "hotkeys-reset-every",
	"storage-unused-art", "storage-old-states", "storage-system-snaps", "storage-media-folder",
	"storage-media-file", "storage-orphan-port", "game-delete", "port-delete", "port-delete-states", "collection-delete", "playlist-delete",
	"album-forever", "album-forever-stays", "album-full", "album-full-stays", "media-video-delete", "sgdb-unlink", "ss-unlink", "snaps-delete-all",
	"reset-buttons-game", "reset-buttons-all", "dl-sign-out", "dl-delete-videos", "dl-delete-cheats",
	"dl-delete-sets", "dl-sys-videos", "dl-sys-sets", "dl-sys-cheats", "bt-forget", "storage-ds-copies",
	"link-gambatte", "sticks-reset", "storage-both-cards", "storage-repair", "coreopts-reset",
	"coreopts-reset-shelf", "coreopts-start",
	/* Sync on, Delete Game still deletes the game (its saves stay) */
	"game-delete-sync",
	/* the sign-in is to do again */
	"immich-disconnect",
	/* Remove App: the app and its saves, with or without a card folder */
	"app-remove", "app-remove-folder",
	/* Stopped App with no safe version: its yes is Remove */
	"app-stopped-none",
	/* A port that cannot be saved now: what was played since its last save */
	"port-quit-unsaved", "port-off-unsaved",
	/* Storage's Free Games: the free games go, with their saves or (Sync on) without */
	"storage-free-games", "storage-free-games-sync",
};
static const char *const B_NONE[] = {
#ifdef CONFIRM_PLANT_B_NONE
	CONFIRM_PLANT_B_NONE,      /* as CONFIRM_PLANT_LOSES */
#endif
	"pico8-restart-buttons", "splore-wifi", "cheats-crash", "usb-offer",
};
#define COUNT_OF(list) (sizeof (list) / sizeof *(list))
/* Why a port closed: Close alone, and Close with Report a Bug */
static const char *const WHY_CLOSE[] = { "why-retroarch", "why-memory", "why-portmaster", "why-files",
                                         "why-room" };
static const char *const WHY_REPORT[] = { "why-library", "why-old-system", "why-old-port", "why-bad-library",
                                          "why-bad-runtime", "why-program", "why-crash", "why-error" };
static const char *const WHY_NAMES[] = { "why-library", "why-old-system", "why-bad-library" };

static bool listed(const char *const *list, size_t n, const char *name)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (!strcmp(list[i], name)) return true;
	return false;
}

/* Every name of `list` is a question's, and is in the list once. The loop in
 * main holds each question to the lists by its name, so a name here that no
 * question has (one renamed, or taken out) is held by nothing there, and a
 * name twice is one question: both show only here. */
static void names_stand(const char *const *list, size_t n, const char *which)
{
	char what[160];
	size_t i, k;

	for (i = 0; i < n; i++) {
		snprintf(what, sizeof what, "%s names a question that is in the table", which);
		check(cq_named(list[i]) != CQ_COUNT, what, list[i]);
		snprintf(what, sizeof what, "%s names a question once", which);
		for (k = 0; k < i; k++) check(strcmp(list[k], list[i]) != 0, what, list[i]);
	}
}

static bool ends_in_question(const char *s)
{
	size_t n = strlen(s);

	return (n >= 1 && s[n - 1] == '?') || (n >= 3 && !strcmp(s + n - 3, "\xef\xbc\x9f"));
}

/* The question's words with every conversion given a word of its own */
static void sample(cq_id q, char *out, size_t n)
{
	if (cq_of(q)->flags & CQ_COUNTED) cq_text(q, out, n, 14, "860 MB");
	else if (q == CQ_BT_EARLY) cq_text(q, out, n, 4);
	else cq_text(q, out, n, "PlayStation", "Tobu Tobu Girl", "Faster", "SELECT+L1");
}

static void keys(void)
{
	const cq_def *yes = cq_of(CQ_GAME_DELETE), *none = cq_of(CQ_USB_OFFER);
	cq_state s = cq_start(yes, true), t = cq_start(yes, false);
	cq_step r;
	int k;

	check(s.sel == 0 && t.sel == 0, "the cursor starts on the left answer", NULL);
	for (int side = 0; side < 2; side++) {
		const cq_def *show = cq_of(CQ_SHARE_SHOW_ALL);
		cq_state choice = cq_start(show, side != 0);
		const cq_key next = side ? CQK_RIGHT : CQK_DOWN;

		check(choice.sel == 0 && cq_press(show, choice, CQK_A, true).answer == CQ_LEFT, "Cancel first", NULL);
		check(cq_press(show, choice, next, false).sel == 0, "a held direction cannot select Show All Screens", NULL);
		choice.sel = cq_press(show, choice, next, true).sel;
		check(choice.sel == 1 && cq_press(show, choice, CQK_B, true).answer == CQ_LEFT, "B still cancels", NULL);
		check(cq_press(show, choice, CQK_A, true).answer == CQ_RIGHT, "a fresh move and A confirm", NULL);
	}
	r = cq_press(yes, s, CQK_RIGHT, true);
	check(r.sel == 1 && r.moved && !r.done, "Right moves to the right answer", NULL);
	s.sel = 1;
	r = cq_press(yes, s, CQK_RIGHT, true);
	check(r.sel == 0 && r.moved, "a press of Right on the last goes round to the first", NULL);
	r = cq_press(yes, s, CQK_RIGHT, false);
	check(r.sel == 1 && !r.moved && r.edge, "a held Right stops at the end and says the edge", NULL);
	s.sel = 0;
	r = cq_press(yes, s, CQK_LEFT, true);
	check(r.sel == 1 && r.moved, "a press of Left on the first goes round to the last", NULL);
	r = cq_press(yes, s, CQK_LEFT, false);
	check(r.sel == 0 && r.edge, "a held Left stops at the start", NULL);
	r = cq_press(yes, s, CQK_UP, true);
	check(r.sel == 0 && !r.moved && r.edge && !r.done, "Up on the answers side by side: the edge, nothing else", NULL);
	r = cq_press(yes, s, CQK_DOWN, false);
	check(r.sel == 0 && !r.moved && !r.edge && !r.done, "a held Down there: nothing", NULL);
	r = cq_press(yes, t, CQK_DOWN, true);
	check(r.sel == 1 && r.moved, "stacked, Down moves", NULL);
	r = cq_press(yes, t, CQK_RIGHT, true);
	check(r.sel == 0 && !r.moved && r.edge, "stacked, Right only says the edge", NULL);
	s.sel = 1;
	r = cq_press(yes, s, CQK_A, true);
	check(r.done && r.answer == CQ_RIGHT && r.press == 1, "A takes the answer under the cursor and presses it", NULL);
	r = cq_press(yes, s, CQK_B, true);
	check(r.done && r.answer == CQ_LEFT && r.press == 0, "B gives Cancel, pressed, wherever the cursor is", NULL);
	r = cq_press(none, s, CQK_B, true);
	check(r.done && r.answer == CQ_NONE && r.press < 0, "B on the USB offer leaves with nothing kept", NULL);
	r = cq_press(yes, s, CQK_MENU, true);
	check(r.done && r.answer == CQ_NONE && r.press < 0, "MENU leaves with nothing done", NULL);
	r = cq_press(yes, s, CQK_POWER, true);
	check(r.done && r.answer == CQ_NONE, "POWER leaves with nothing done", NULL);
	/* One answer, stacked as the panel lays it: no direction moves, A and B
	 * both close it */
	yes = cq_of(CQ_WHY_MEMORY);
	s = cq_start(yes, false);
	for (k = CQK_LEFT; k <= CQK_DOWN; k++) {
		r = cq_press(yes, s, (cq_key)k, true);
		check(r.sel == 0 && !r.moved && r.edge && !r.done, "one answer: a direction only says the edge", NULL);
		r = cq_press(yes, s, (cq_key)k, false);
		check(r.sel == 0 && !r.moved && !r.edge && !r.done, "one answer: a held direction does nothing", NULL);
	}
	r = cq_press(yes, s, CQK_A, true);
	check(r.done && r.answer == CQ_LEFT && r.press == 0, "one answer: A gives it, pressed", NULL);
	r = cq_press(yes, s, CQK_B, true);
	check(r.done && r.answer == CQ_LEFT && r.press == 0, "one answer: B gives it, pressed", NULL);
}

int main(void)
{
	int q, l, loses = 0, bnone = 0;
	char text[2048], what[256];

	names_stand(LOSES, COUNT_OF(LOSES), "LOSES");
	names_stand(B_NONE, COUNT_OF(B_NONE), "B_NONE");
	/* A second card not seen yet: its cursor on Add Its Games; B is Not Now;
	 * its heading names the slot as the handheld prints it */
	check(cq_start(cq_of(CQ_CARD2_ASK), true).sel == 1, "the second card's question starts on Add Its Games", NULL);
	check(cq_of(CQ_CARD2_ASK)->right == S_CARD2_ADD && cq_of(CQ_CARD2_ASK)->left == S_CARD2_NOT_NOW &&
	      !(cq_of(CQ_CARD2_ASK)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "the second card's question: Not Now, Add Its Games, nothing lost, B Not Now", NULL);
	/* The phone's tethering on a port that is a host by default: its yes
	 * goes online through it, nothing is lost, and B is Cancel */
	check(cq_of(CQ_PHONE_NET)->right == S_XFER_PHONE_NET_YES &&
	      !(cq_of(CQ_PHONE_NET)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "the phone's internet: Go Online, nothing lost, B Cancel", NULL);
	/* Share Games' pick mode left with games picked: B keeps them; they are
	 * still on the shelf, so nothing no press brings back is lost. One pick
	 * and many have words of their own */
	{
		char one[256], many[256];

		/* One sentence for one pick and for many: it counts nothing */
		cq_text(CQ_SHARE_LEAVE, one, sizeof one);
		snprintf(many, sizeof many, "%s", T(S_SHARE_PICK_STOP_ASK));
		check(cq_of(CQ_SHARE_LEAVE)->left == S_SHARE_PICK_KEEP && cq_of(CQ_SHARE_LEAVE)->right == S_SHARE_PICK_LEAVE &&
		      !(cq_of(CQ_SHARE_LEAVE)->flags & (CQ_LOSES | CQ_B_NONE | CQ_COUNTED)) && !strcmp(one, many) && !strchr(one, '%'),
		      "leaving the picks: Keep Picking, Stop, B Keep Picking, one sentence whatever the count", NULL);
	}
	check(cq_of(CQ_IPHONE_NET)->right == S_XFER_PHONE_NET_YES &&
	      !(cq_of(CQ_IPHONE_NET)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "an iPhone's internet: Go Online, nothing lost, B Cancel", NULL);
	/* Report a Bug over a phone's tethering: A sends (the cursor on Send
	 * Logs), B is Not Now, nothing lost either way */
	check(cq_of(CQ_REPORT_METERED)->right == S_REPORT_SEND && cq_of(CQ_REPORT_METERED)->left == S_REPORT_NOT_NOW &&
	      (cq_of(CQ_REPORT_METERED)->flags & CQ_START_RIGHT) &&
	      !(cq_of(CQ_REPORT_METERED)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "Report a Bug's logs over a phone: A Send Logs, B Not Now, nothing lost", NULL);
	/* Downloads and Get What's Missing over a phone's tethering, the same */
	check(cq_of(CQ_DL_METERED)->right == S_RADL_KEY_DOWNLOAD && cq_of(CQ_DL_METERED)->left == S_REPORT_NOT_NOW &&
	      (cq_of(CQ_DL_METERED)->flags & CQ_START_RIGHT) &&
	      !(cq_of(CQ_DL_METERED)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "a download over a phone: A Download, B Not Now, nothing lost", NULL);
	/* ...and with Wi-Fi off: A turns it on (the cursor on Turn On Wi-Fi), B
	 * is Not Now and saves them on the card, nothing lost either way */
	check(cq_of(CQ_REPORT_WIFI)->right == S_REPORT_WIFI_ON && cq_of(CQ_REPORT_WIFI)->left == S_REPORT_NOT_NOW &&
	      (cq_of(CQ_REPORT_WIFI)->flags & CQ_START_RIGHT) && !(cq_of(CQ_REPORT_WIFI)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "Report a Bug with Wi-Fi off: A Turn On Wi-Fi, B Not Now, nothing lost", NULL);
	/* Test This Build's three: its first start's Start Testing, I'm Done's
	 * Send Logs, and with no internet Send Without, each where the cursor
	 * starts; B Later or Not Yet; nothing lost */
	check(cq_of(CQ_TEST_START)->right == S_REPORT_TEST_START && cq_of(CQ_TEST_START)->left == S_REPORT_TEST_LATER &&
	      cq_of(CQ_TEST_DONE)->right == S_REPORT_SEND && cq_of(CQ_TEST_DONE)->left == S_REPORT_TEST_NOT_YET &&
	      cq_of(CQ_TEST_DONE_OFF)->right == S_REPORT_TEST_SEND_WITHOUT &&
	      cq_of(CQ_TEST_DONE_OFF)->left == S_REPORT_TEST_NOT_YET,
	      "Test This Build's questions: Later or Start Testing, Not Yet or Send Logs or Send Without", NULL);
	/* Turning the handheld off: a game is saved on the way, nothing lost */
	check(cq_of(CQ_POWER_OFF)->left == S_PANEL_CANCEL && cq_of(CQ_POWER_OFF)->right == S_POWER_OFF &&
	      !cq_of(CQ_POWER_OFF)->flags, "Power Off: Cancel under the cursor and B's, nothing lost", NULL);
	check(cq_of(CQ_USB_OFF)->left == S_PANEL_CANCEL && cq_of(CQ_USB_OFF)->right == S_KEYHINT_TURN_OFF &&
	      !cq_of(CQ_USB_OFF)->flags && cq_of(CQ_USB_OFF)->text2 == S_QUICKRADIO_USB_OFF_DEVICES,
	      "USB Accessories: warn of disconnection, Cancel under the cursor and B's, or Turn Off", NULL);
	/* A Board Test's three: Stop the Test, the cursor on Go On, so A pressed
	 * by habit stops nothing; and the two about answers not decided about,
	 * of a test that ended early and of one that was done, as Your Answers
	 * asks: B Don't Keep, and the cursor on Keep */
	check(cq_of(CQ_BT_STOP)->left == S_BOARDTEST_GO_ON && cq_of(CQ_BT_STOP)->right == S_KEYHINT_STOP &&
	      !cq_start(cq_of(CQ_BT_STOP), true).sel && !(cq_of(CQ_BT_STOP)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "Stop the Test: Go On, where the cursor starts and B's, or Stop", NULL);
	for (q = CQ_BT_EARLY; q <= CQ_BT_DONE; q++)
		check(cq_of((cq_id)q)->left == S_BOARDTEST_DONT_KEEP && cq_of((cq_id)q)->right == S_BOARDTEST_KEEP &&
		      cq_start(cq_of((cq_id)q), true).sel && !(cq_of((cq_id)q)->flags & (CQ_LOSES | CQ_B_NONE)),
		      "a test's answers: Don't Keep, B's, or Keep, where the cursor starts", cq_of((cq_id)q)->name);
	check(cq_of(CQ_BT_EARLY)->heading == S_BOARDTEST_EARLY_HEADING && cq_of(CQ_BT_DONE)->heading == S_BOARDTEST_ANSWERS,
	      "The Test Stopped Early, or Your Answers", NULL);
	for (q = 0; q < CQ_COUNT; q++) {
		const cq_def *d = cq_of((cq_id)q);

		check(d->name && cq_named(d->name) == (cq_id)q, "each question named once", d->name);
		snprintf(what, sizeof what, "%s marked as losing something", d->name);
		check(!(d->flags & CQ_LOSES) == !listed(LOSES, COUNT_OF(LOSES), d->name), what,
		      d->flags & CQ_LOSES ? "it is marked, and the inventory says it loses nothing"
		                         : "it is not marked, and the inventory says it loses something");
		snprintf(what, sizeof what, "%s: B", d->name);
		check(!(d->flags & CQ_B_NONE) == !listed(B_NONE, COUNT_OF(B_NONE), d->name), what,
		      "gives the left answer on every question but those of B_NONE, which leave with nothing");
		check(d->right != d->left, "two answers, not one twice", d->name);
		{
			bool one = listed(WHY_CLOSE, sizeof WHY_CLOSE / sizeof *WHY_CLOSE, d->name);
			bool two = listed(WHY_REPORT, sizeof WHY_REPORT / sizeof *WHY_REPORT, d->name);

			check(!(d->flags & CQ_ONE) == !one && (d->right == S_COUNT) == one,
			      "one answer on the four no report can change, and on no other", d->name);
			check(!(d->flags & CQ_HEAD_NAME) == !(one || two), "a name for a heading: why a port closed", d->name);
			if (one || two)
				check(d->left == S_KEYHINT_CLOSE && (one || d->right == S_REPORT_WHY_ROW) &&
				      !(d->flags & (CQ_LOSES | CQ_B_NONE | CQ_START_RIGHT)),
				      "why a port closed: Close, and Report a Bug where one helps", d->name);
		}
		check(!(d->flags & CQ_START_RIGHT) == (q != CQ_CARD2_ASK && q != CQ_REPORT_METERED && q != CQ_REPORT_WIFI &&
		                                       q != CQ_DL_METERED &&
		                                       q != CQ_TEST_START && q != CQ_TEST_DONE && q != CQ_TEST_DONE_OFF &&
		                                       q != CQ_BT_EARLY && q != CQ_BT_DONE),
		      "the cursor on the left answer but on the second card's question, Report a Bug's two, a "
		      "download's over a phone, Test This Build's three and a test's answers", d->name);
		check(cq_start(d, true).sel == !!(d->flags & CQ_START_RIGHT) &&
		      cq_start(d, false).sel == !!(d->flags & CQ_START_RIGHT), "where the cursor starts", d->name);
		loses += !!(d->flags & CQ_LOSES);
		bnone += !!(d->flags & CQ_B_NONE);
	}
	/* As many marked as each list names: with every question held to the
	 * lists above, a difference is a name in a list that marks no question */
	snprintf(what, sizeof what, "%d questions marked, %d names", loses, (int)COUNT_OF(LOSES));
	check(loses == (int)COUNT_OF(LOSES), "as many questions lose something as LOSES names", what);
	snprintf(what, sizeof what, "%d questions marked, %d names", bnone, (int)COUNT_OF(B_NONE));
	check(bnone == (int)COUNT_OF(B_NONE), "as many questions where B gives no answer as B_NONE names", what);
	keys();

	for (l = 0; l < LANG_COUNT; l++) {
		i18n_set((lang)l);
		for (q = 0; q < CQ_COUNT; q++) {
			const cq_def *d = cq_of((cq_id)q);

			snprintf(what, sizeof what, "%s %s", lang_code((lang)l), d->name);
			{
				char head[256];
				const char *h = cq_heading((cq_id)q, "TF2", head, sizeof head);
				bool name = d->flags & CQ_HEAD_NAME;

				check(*h && !ends_in_question(h) && !strchr(h, '%'), "a heading, the action, no question", what);
				if (name) check(!strcmp(h, "TF2"), "a heading that is a name, whole and alone", what);
				else check(!(d->flags & CQ_HEAD_SLOT2) == !strstr(h, "TF2"),
				      "a heading names the slot only where it says so", what);
			}
			check(*T(d->left) && (d->flags & CQ_ONE || *T(d->right)), "every answer's words", what);
			sample((cq_id)q, text, sizeof text);
			if (d->flags & CQ_HEAD_NAME) {
				check(!ends_in_question(text), "why a port closed asks nothing", what);
				/* the first of sample's words stands for the library */
				check(!listed(WHY_NAMES, sizeof WHY_NAMES / sizeof *WHY_NAMES, d->name) ==
				      !strstr(text, "PlayStation"), "the library named, on the three that have one", what);
			}
			check(*text && !strstr(text, "%s") && !strstr(text, "%d") && !strstr(text, "$s"),
			      "the question whole, its words in it", what);
			if (q == CQ_STORE_SYS_SNAPS)
				check(strstr(text, "PlayStation") != NULL, "Storage's question names the system whose snaps go", what);
			/* Reset Core Settings: for the system, and a Reset for the
			 * options a core reads only as the game starts */
			if (q == CQ_COREOPTS_RESET) {
				check(strstr(text, "PlayStation") != NULL, "Reset Core Settings names the system", what);
				check(d->right != S_GAMEMENU_RESET, "Reset Core Settings' yes is not the game's restart", what);
				check(strstr(text, T(S_GAMEMENU_RESET)) != NULL,
				      "Reset Core Settings says Reset in the in-game menu's own word", what);
			}
			/* Install App and Update App: the word their right answer
			 * reads while rows are hidden under the rows' window
			 * (DESIGN.md 11.105) is there, and is neither answer's */
			if (q == CQ_APP_INSTALL || q == CQ_APP_UPDATE)
				check(*T(S_STORE_ASK_NEXT) && strcmp(T(S_STORE_ASK_NEXT), T(d->left)) &&
				      strcmp(T(S_STORE_ASK_NEXT), T(d->right)),
				      "the answer that reads on has a word of its own", what);
			/* The same with no game running, from a system's menu: nothing
			 * waits for a Reset there, so the question alone */
			if (q == CQ_COREOPTS_RESET_SHELF) {
				check(strstr(text, "PlayStation") != NULL, "Reset Core Settings from a menu names the system", what);
				check(strstr(text, T(S_SYSMENU_CORE_SETTINGS_RESET_AFTER)) == NULL,
				      "Reset Core Settings from a menu says no Reset of a game it has not got", what);
				check(d->right == cq_of(CQ_COREOPTS_RESET)->right && d->heading == cq_of(CQ_COREOPTS_RESET)->heading,
				      "Reset Core Settings from a menu is the in-game row's question", what);
			}
			/* After a start that ended before its first frame: what happened,
			 * then the same question; never the cause */
			if (q == CQ_COREOPTS_START) {
				const char *one, *two;

				check(strstr(text, "PlayStation") != NULL && strstr(text, T(S_SYSMENU_CORE_SETTINGS_START)) != NULL,
				      "a failed start's question says what happened and names the system", what);
				check(cq_parts(text, &one, &two) && !ends_in_question(one) && ends_in_question(two),
				      "a fact first, then the question", what);
				check(d->right == cq_of(CQ_COREOPTS_RESET)->right, "its yes is Reset Core Settings' own", what);
			}
			if (q == CQ_HOTKEYS_RESET_GAME || q == CQ_HOTKEYS_RESET_SYSTEM || q == CQ_HOTKEYS_RESET_EVERY) {
				check(!strcmp(T(d->right), T(S_GAMEMENU_RESET_BUTTONS_YES)),
				      "Reset Hotkeys' yes is Reset Buttons' reset word", what);
				check(d->right != S_GAMEMENU_RESET, "Reset Hotkeys' yes is not the game's restart", what);
			}
		}
	}
	if (!fails)
		printf("check-confirm: %d questions, %d marked as losing something, B the safe answer or "
		       "none (%d), the second card's, Report a Bug's, Test This Build's, an early-ended test's and "
		       "a done test's starting on their right answer, the keys, "
		       "and the words in %d "
		       "languages\n", (int)CQ_COUNT, loses, bnone, LANG_COUNT);
	return fails ? 1 : 0;
}
