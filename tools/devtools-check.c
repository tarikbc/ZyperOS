/* SPDX-License-Identifier: GPL-3.0-only */
/* Developer Tools' rules (src/devtools.h), on a clock the check moves by
 * hand.
 *
 *     make check-devtools
 *
 * The button test: every key each handheld sends is taken, its downs, ups
 * and repeats with their times, and none of them ends the test but B held
 * for five seconds; a short B is tested as any key; nothing pressed or
 * pushed for ten seconds ends it, and B held is not nothing. The engine
 * under the test, every handheld's: MENU's chords and the battery's fire
 * nothing. The groups and their pages: every page in one group, a group with
 * no page no tab. What A does on each page: a write always asks first, and
 * no page in the table writes without its question.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/design.h"
#include "../src/devtools.h"
#include "../src/inengine.h"
#include "../src/inmodel.h"

static int failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

/* ---- the button test -------------------------------------------------------- */

/* A press of `code` (button `b`) at *t, held `ms`, through the test */
static void tap(dt_capture *c, int code, in_button b, unsigned *t, unsigned ms)
{
	devtools_cap_key(c, code, b, 1, *t);
	CHECK(devtools_cap_step(c, *t) == DT_CAP_ON, "a press of 0x%x ended the test", code);
	*t += ms;
	devtools_cap_key(c, code, b, 0, *t);
	CHECK(devtools_cap_step(c, *t) == DT_CAP_ON, "a let-go of 0x%x ended the test", code);
	*t += 50;
}

static void check_every_key(const device_profile *p)
{
	dt_capture c;
	unsigned t = 5000;
	int i, events;

	memset(&c, 0, sizeof c);
	devtools_cap_start(&c, t);
	for (i = 0; i < p->input.n_keys; i++) {
		const dev_code *k = &p->input.keys[i];

		tap(&c, k->code, k->b, &t, 120);
		CHECK(c.log[0].code == k->code && c.log[0].kind == DT_EV_UP && c.log[0].ms == 120,
		      "%s: %s's let-go is logged with how long it was held", p->id, in_info_of(k->b)->name);
		CHECK(c.log[1].code == k->code && c.log[1].kind == DT_EV_DOWN,
		      "%s: %s's press is logged", p->id, in_info_of(k->b)->name);
		CHECK(c.on, "%s: %s ended the test", p->id, in_info_of(k->b)->name);
	}
	events = c.events;
	CHECK(events == 2 * p->input.n_keys, "%s: %d events for %d keys", p->id, events, p->input.n_keys);
	/* Hotkey chords: MENU held under another key, both taken as keys */
	{
		int menu = dev_code_of(&p->input, IN_MENU), x = dev_code_of(&p->input, IN_X);

		devtools_cap_key(&c, menu, IN_MENU, 1, t);
		devtools_cap_key(&c, x, IN_X, 1, t + 40);
		devtools_cap_key(&c, x, IN_X, 0, t + 200);
		devtools_cap_key(&c, menu, IN_MENU, 0, t + 260);
		CHECK(devtools_cap_step(&c, t + 300) == DT_CAP_ON && c.events == events + 4,
		      "%s: MENU and X together are four events and no end", p->id);
		CHECK(c.log[0].code == menu && c.log[0].ms == 260, "%s: MENU's hold through a chord", p->id);
		t += 300;
	}
	/* A repeat: its gap since the last */
	{
		int up = dev_code_of(&p->input, IN_UP);

		devtools_cap_key(&c, up, IN_UP, 1, t);
		devtools_cap_key(&c, up, IN_UP, 2, t + 300);
		devtools_cap_key(&c, up, IN_UP, 2, t + 333);
		CHECK(c.log[0].kind == DT_EV_REPEAT && c.log[0].ms == 33 && c.log[1].ms == 300,
		      "%s: a repeat says the time since the last", p->id);
		devtools_cap_key(&c, up, IN_UP, 0, t + 400);
		CHECK(c.log[0].kind == DT_EV_UP && c.log[0].ms == 400, "%s: held 400 ms in all", p->id);
	}
	CHECK(c.nlog <= DT_LOG, "the log keeps at most DT_LOG");
}

static void check_b(void)
{
	dt_capture c;
	unsigned t = 1000;
	const int b = 0x131;

	printf("  the way out:\n");
	CHECK(DS_MS_HOLD_TEST_END == 5000 && DS_MS_HOLD_TEST_IDLE == 10000,
	      "B's hold is five seconds and the idle ten");
	memset(&c, 0, sizeof c);
	devtools_cap_start(&c, t);
	/* A short B: tested, logged, and the test goes on */
	tap(&c, b, IN_BACK, &t, 300);
	CHECK(c.on && c.log[0].code == b && c.log[1].code == b, "a short B is tested as any key");
	CHECK(devtools_cap_ring(&c, t) == 0.0f, "no ring with B up");
	/* B held 4.9 s: no end, the ring nearly full */
	devtools_cap_key(&c, b, IN_BACK, 1, t);
	CHECK(devtools_cap_step(&c, t + 4900) == DT_CAP_ON, "B held 4.9 s ended it");
	CHECK(devtools_cap_ring(&c, t + 2500) > 0.49f && devtools_cap_ring(&c, t + 2500) < 0.51f,
	      "the ring half full at 2.5 s");
	/* ...let go: no end, the ring gone */
	devtools_cap_key(&c, b, IN_BACK, 0, t + 4900);
	CHECK(devtools_cap_step(&c, t + 4950) == DT_CAP_ON && devtools_cap_ring(&c, t + 4950) == 0.0f,
	      "B let go at 4.9 s: no end, no ring");
	t += 5000;
	/* B held across the idle's ten seconds still ends at five, by B */
	devtools_cap_key(&c, b, IN_BACK, 1, t);
	CHECK(devtools_cap_step(&c, t + 4999) == DT_CAP_ON, "ended before five seconds");
	CHECK(devtools_cap_step(&c, t + 5000) == DT_CAP_END_HOLD && !c.on && c.ended == DT_CAP_END_HOLD,
	      "B held five seconds ends it");
	CHECK(devtools_cap_step(&c, t + 6000) == DT_CAP_ON, "an ended test ends once");
	/* Other keys under B do not stop its hold */
	t += 10000;
	devtools_cap_start(&c, t);
	devtools_cap_key(&c, b, IN_BACK, 1, t);
	devtools_cap_key(&c, 0x130, IN_ACCEPT, 1, t + 1000);
	devtools_cap_key(&c, 0x130, IN_ACCEPT, 0, t + 2000);
	CHECK(devtools_cap_step(&c, t + 5000) == DT_CAP_END_HOLD, "A pressed under B: B's hold still ends it");
}

static void check_idle(void)
{
	dt_capture c;
	unsigned t = 1000;

	printf("  the idle:\n");
	memset(&c, 0, sizeof c);
	devtools_cap_start(&c, t);
	CHECK(devtools_cap_step(&c, t + 9999) == DT_CAP_ON, "ended before ten seconds of nothing");
	CHECK(devtools_cap_step(&c, t + 10000) == DT_CAP_END_IDLE && c.ended == DT_CAP_END_IDLE,
	      "ten seconds of nothing ends it");
	/* A press starts the ten seconds again; a push of a stick too */
	devtools_cap_start(&c, t);
	devtools_cap_key(&c, 0x13a, IN_SELECT, 1, t + 8000);
	devtools_cap_key(&c, 0x13a, IN_SELECT, 0, t + 8100);
	CHECK(devtools_cap_step(&c, t + 17000) == DT_CAP_ON, "a press starts the idle's ten seconds again");
	devtools_cap_push(&c, t + 17000);
	CHECK(devtools_cap_step(&c, t + 26999) == DT_CAP_ON, "a stick's push starts them again");
	CHECK(devtools_cap_step(&c, t + 27000) == DT_CAP_END_IDLE, "ten seconds after the push it ends");
	/* B held is a hold under way, not nothing: B's five seconds end it */
	devtools_cap_start(&c, t);
	devtools_cap_key(&c, 0x131, IN_BACK, 1, t + 9000);
	CHECK(devtools_cap_step(&c, t + 13000) == DT_CAP_ON, "B held past the idle's ten seconds ended it as idle");
	CHECK(devtools_cap_step(&c, t + 14000) == DT_CAP_END_HOLD, "...and B's own five end it");
	/* What the last one was is kept for the next start's row */
	devtools_cap_start(&c, t + 20000);
	CHECK(c.ended == DT_CAP_END_HOLD && c.events == 0 && c.nlog == 0,
	      "a new test starts empty and keeps how the last ended");
}

/* ---- the engine under the test (ie_capture) ---------------------------------------- */

static struct { int presses, sets, battery; bool held[IN_COUNT]; } g_sink;

static void s_set(void *c, in_button b, bool down) { (void)c; (void)b; if (down) g_sink.sets++; }
static void s_hold(void *c, in_button b, bool down) { (void)c; (void)b; (void)down; }
static void s_press(void *c, in_button b) { (void)c; (void)b; g_sink.presses++; }
static void s_hand(void *c, in_button b, bool down) { (void)c; g_sink.held[b] = down; }
/* MENU's chords take every button, as the launcher's take X, Y, START... */
static bool take_all(in_button b) { (void)b; return true; }
static void battery(void) { g_sink.battery++; }

/* MENU and X together, then L2 and R2 together, on `p`'s keys: what fired */
static void chords(const device_profile *p, bool capture, in_button *due)
{
	const ie_sink s = { NULL, s_set, s_hold, s_press, s_hand };
	const int menu = dev_code_of(&p->input, IN_MENU), x = dev_code_of(&p->input, IN_X);
	const int l2 = dev_code_of(&p->input, IN_L2), r2 = dev_code_of(&p->input, IN_R2);
	inengine e;

	memset(&e, 0, sizeof e);
	memset(&g_sink, 0, sizeof g_sink);
	e.take = take_all;
	e.battery = battery;
	ie_init(&e, p);
	ie_capture(&e, capture);
	ie_key(&e, &s, menu, 1);
	ie_key(&e, &s, x, 1);
	CHECK(g_sink.held[IN_MENU] && g_sink.held[IN_X], "%s: MENU and X held are both lit", p->id);
	ie_key(&e, &s, x, 0);
	ie_key(&e, &s, menu, 0);
	*due = ie_due(&e);
	ie_key(&e, &s, l2, 1);
	ie_key(&e, &s, r2, 1);
	CHECK(g_sink.held[IN_L2] && g_sink.held[IN_R2], "%s: L2 and R2 held are both lit", p->id);
	ie_key(&e, &s, l2, 0);
	ie_key(&e, &s, r2, 0);
}

static void check_engine(void)
{
	int i;

	printf("  under the test, no chord fires (ie_capture):\n");
	for (i = 0; plat_profile_at(i); i++) {
		const device_profile *p = plat_profile_at(i);
		in_button due;

		if (!strcmp(p->id, "desktop")) continue;
		chords(p, false, &due);
		CHECK(due == IN_X, "%s: without the test MENU+X is MENU's chord (the check's own premise)", p->id);
		CHECK(g_sink.battery == (p->chords.battery_chord ? 1 : 0), "%s: without the test L2+R2 is the battery's",
		      p->id);
		chords(p, true, &due);
		CHECK(due == IN_NONE, "%s: under the test MENU+X fired a chord", p->id);
		CHECK(g_sink.battery == 0, "%s: under the test L2+R2 showed the battery", p->id);
	}
}

/* ---- the groups, the pages, and what A does ---------------------------------------- */

static void check_pages(void)
{
	dt_group groups[DT_GROUPS];
	dt_page pages[DT_PAGES];
	int seen[DT_PAGES] = { 0 }, n, g, i, k, nacts;
	const dt_act *acts = devtools_acts(&nacts);

	printf("  the groups and their pages:\n");
	n = devtools_groups(groups);
	CHECK(n >= 1, "no group has a page");
	for (g = 0; g < n; g++) {
		k = devtools_group_pages(groups[g], pages);
		CHECK(k > 0, "%s is a tab with no page", devtools_group_name(groups[g]));
		for (i = 0; i < k; i++) {
			seen[pages[i]]++;
			CHECK(devtools_page_group(pages[i]) == groups[g], "%s in the wrong group",
			      devtools_page_name(pages[i]));
		}
	}
	for (i = 0; i < DT_PAGES; i++) {
		int a, as = 0;

		CHECK(seen[i] == 1, "%s is in %d groups", devtools_page_name((dt_page)i), seen[i]);
		CHECK(devtools_page_name((dt_page)i)[0] && devtools_page_id((dt_page)i)[0], "page %d has no name", i);
		for (a = 0; a < nacts; a++)
			if (acts[a].page == (dt_page)i) as++;
		CHECK(as == 1, "%s's A is stated %d times", devtools_page_name((dt_page)i), as);
	}
	printf("  nothing changes without A asking first:\n");
	for (i = 0; i < nacts; i++) {
		CHECK(acts[i].what && acts[i].what[0], "an A with no words");
		if (acts[i].kind == DT_ACT_WRITE)
			CHECK(acts[i].ask && acts[i].ask[0], "%s's %s writes without asking",
			      devtools_page_name(acts[i].page), acts[i].what);
		else
			CHECK(!acts[i].ask, "%s's %s asks, and changes nothing", devtools_page_name(acts[i].page),
			      acts[i].what);
	}
}

int main(void)
{
	int i;

	printf("Developer Tools (src/devtools.h):\n");
	printf("  the button test, every key of every handheld:\n");
	for (i = 0; plat_profile_at(i); i++) {
		const device_profile *p = plat_profile_at(i);

		if (!strcmp(p->id, "desktop")) continue;
		check_every_key(p);
	}
	check_b();
	check_idle();
	check_engine();
	check_pages();
	{
		char s[48];
		dt_event e = { 0x131, IN_BACK, DT_EV_UP, 0, 212 };

		devtools_code_text(0x130, s, sizeof s);
		CHECK(!strcmp(s, "BTN_SOUTH 0x130"), "a code's name: %s", s);
		devtools_code_text(0x2ff, s, sizeof s);
		CHECK(!strcmp(s, "0x2ff"), "an unknown code alone: %s", s);
		devtools_event_text(&e, s, sizeof s);
		CHECK(!strcmp(s, "Up \xc2\xb7 212 ms"), "a let-go's value: %s", s);
	}
	if (failures) {
		printf("check-devtools: %d failure%s\n", failures, failures == 1 ? "" : "s");
		return 1;
	}
	printf("check-devtools: ok\n");
	return 0;
}
