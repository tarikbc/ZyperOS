/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's half of usbrole (src/usbpower.h): usbrole's state lines as
 * it writes them, a request as usbrole reads it, and the question asked once
 * per plug, after the plug has waited USBPOWER_ASK_MS, never for a computer's
 * plug that usbrole says may not be asked about; and Automatic offered once,
 * at the second USB Accessory answer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/usbpower.h"
#include "../plastron/buildroot/package/usbrole/src/rule.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* The plug asked about, or 0 (USBPOWER_ASK only) */
static unsigned follow(usbpower_follow_state *f, const usb_power *p, unsigned now)
{
	unsigned plug;

	return usbpower_follow(f, p, now, &plug) == USBPOWER_ASK ? plug : 0;
}

/* A match on the port's Wi-Fi adapter whose plug loses contact, against usbrole's
 * own rule (rule.c), 50 ms a pass: a Pixel 2's pin, or a port on demand. What is
 * in the port goes at 10 s and is in again `out` ms later, or `instead` is: an
 * adapter, a computer that waits for power and shows itself 1.9 s after it gets
 * some, a charger, or nothing. The match waits from 0.3 s after the adapter's
 * power went until it has had it for 1 s again, or until it is over at 130 s. */
enum { IN_ADAPTER, IN_COMPUTER, IN_CHARGER, IN_NOTHING };
typedef struct {
	int on, off;          /* what the match told usbrole */
	unsigned back;        /* when the adapter's match was on again, 0 never */
	unsigned fed_ms;      /* how long a computer had power */
	bool host_at_end;     /* the port after the match, 10 s on */
	bool automatic;
} match_port;

static match_port match_on_port(bool demand, bool usbrole_told, unsigned out, unsigned again_out, int instead)
{
	ur_state u = { 0 };
	ur_demand d = { 0 };
	usbpower_match m = { 0 };
	match_port r = { 0 };
	bool waits = false, was_up = false, host = false, computer = false;
	unsigned powered = 0, fed = 0, again;
	char role[8] = "none";

	for (unsigned t = 50; t < 140000; t += 50) {
		const bool gone = (t >= 10000 && t < 10000 + out) || (again_out && t >= 11000 + out && t < 11000 + out + again_out);
		const int in = gone ? IN_NOTHING : t < 10000 ? IN_ADAPTER : instead;
		const bool sink = in == IN_ADAPTER || in == IN_COMPUTER;
		bool on_bus;
		usb_power p = { .known = true };

		fed = host && in == IN_COMPUTER ? fed + 50 : 0;
		if (fed) r.fed_ms += 50;
		computer = fed >= 1900;
		on_bus = host && (in == IN_ADAPTER || computer);
		if (demand) {
			const char *want;
			ur_demand_in now = { .vbus = in == IN_CHARGER, .accessory = host && in == IN_ADAPTER,
			                     .bus_any = on_bus, .computer = computer, .role_now = role, .udc_state = "" };

			if (t == 4000) ur_demand_set(&d, 1, 0, 0);    /* the player's own On */
			want = ur_demand_want(&d, &now, NULL);
			snprintf(role, sizeof role, "%s", want);
			host = !strcmp(want, "host");
			p.computer = d.computer;
		} else {
			/* A computer's port drops for half a second when its power went */
			const ur_sense s = { .pin = sink, .vbus = in == IN_CHARGER, .computer = computer };

			if (t == 4000) ur_grant(&u, u.plug);          /* USB Accessory */
			host = ur_decide(&u, &s, t, &again) == UR_HOST;
			p.plug = u.plug;
			p.ask = u.can_ask;
			p.pin = sink;
			p.computer = u.computer;
			p.automatic = u.auto_mode;
			p.paused = u.paused;
		}
		p.vbus = in == IN_CHARGER;
		p.host = host;
		powered = host && in == IN_ADAPTER ? powered + 50 : 0;
		if (!was_up && !waits && powered >= 1000) {
			was_up = true;
			CHECK(usbpower_match_step(&m, &p, false, demand, on_bus) == USBPOWER_MATCH_NOTHING, "as the network came up");
			continue;
		}
		if (!was_up && !waits) continue;
		if (was_up && !powered && (t < 130000)) {
			waits = true;
			was_up = false;
			continue;
		}
		if (!waits || t % 200) continue;
		if (powered >= 1000 || t >= 130000) {
			waits = false;
			was_up = powered >= 1000;
			r.back = was_up ? t : 0;
		}
		switch (usbpower_match_step(&m, &p, waits, demand, on_bus)) {
		case USBPOWER_MATCH_ON:
			r.on++;
			if (!usbrole_told) break;
			if (demand) ur_demand_set(&d, 1, p.vbus, 0);
			else u.auto_mode = 1;
			break;
		case USBPOWER_MATCH_OFF:
			r.off++;
			if (demand) ur_demand_set(&d, 0, p.vbus, 0);
			else u.auto_mode = 0;
			break;
		default: break;
		}
	}
	r.host_at_end = host;
	r.automatic = u.auto_mode;
	return r;
}

static void match_waits(void)
{
	static const unsigned out[] = { 50, 400, 10000, 100000 };

	for (int demand = 0; demand < 2; demand++) {
		const char *port = demand ? "on demand" : "its pin";
		match_port r;

		for (unsigned i = 0; i < sizeof out / sizeof out[0]; i++) {
			r = match_on_port(demand, true, out[i], 0, IN_ADAPTER);
			CHECK(r.back >= 10000 + out[i] && r.back <= 10000 + out[i] + 4000 && r.host_at_end && !r.automatic,
			      "%s, out for %u ms: the adapter's power back at %u, a host at the end %d, still automatic %d",
			      port, out[i], r.back, r.host_at_end, r.automatic);
			r = match_on_port(demand, false, out[i], 0, IN_ADAPTER);
			CHECK(!r.back && r.on, "%s, out for %u ms and usbrole told nothing: power by itself", port, out[i]);
		}
		r = match_on_port(demand, true, 400, 3000, IN_ADAPTER);
		CHECK(r.back > 14400 && r.back < 19000 && r.host_at_end, "%s, out twice: back at %u", port, r.back);
		/* Another thing in its place has what Automatic gives it */
		r = match_on_port(demand, true, 400, 0, IN_COMPUTER);
		CHECK(!r.back && r.fed_ms <= 2000 && !r.host_at_end && !r.automatic, "%s, a computer in its place: power for %u ms, at the end %d",
		      port, r.fed_ms, r.host_at_end);
		r = match_on_port(demand, true, 400, 0, IN_CHARGER);
		CHECK(!r.back && !r.host_at_end && !r.automatic, "%s, a charger in its place: a host", port);
		r = match_on_port(demand, true, 400, 0, IN_NOTHING);
		CHECK(!r.back && !r.host_at_end && !r.automatic && r.off == 1, "%s, never back: a host at the end %d, taken back %d times",
		      port, r.host_at_end, r.off);
	}
	/* No accessory had the port's power, so a wait is not for one: a built-in
	 * radio's, or a port that is a host for good */
	{
		usbpower_match m = { 0 };
		usb_power none = { .known = true }, always = { .known = true, .host = true };

		usbpower_match_step(&m, &none, false, false, false);
		CHECK(usbpower_match_step(&m, &none, true, false, false) == USBPOWER_MATCH_NOTHING, "nothing powered before: told");
		usbpower_match_step(&m, &always, false, false, true);
		CHECK(usbpower_match_step(&m, &always, true, false, false) == USBPOWER_MATCH_NOTHING, "a host for good: told");
	}
}

int main(void)
{
	usb_power p;
	usbpower_follow_state f = { 0 };
	unsigned plug;
	char dir[] = "/tmp/usbpower-check-XXXXXX", path[256], text[32] = "";
	FILE *fp;
	unsigned t;

	/* usbrole's own line (plastron's usbrole.c write_state) */
	CHECK(usbpower_parse("plug=7 ask=1 pin=1 vbus=0 computer=0 role=device auto=0\n", &p) &&
	      p.plug == 7 && p.ask && p.pin == 1 && p.vbus == 0 && !p.computer && !p.host,
	      "a plug that may be asked about");
	CHECK(usbpower_waits(&p), "a plug that waits for power is not waiting");
	CHECK(usbpower_parse("plug=3 ask=0 pin=1 vbus=0 computer=0 role=device auto=0\n", &p) && !p.ask &&
	      usbpower_waits(&p), "a computer's plug that waits");
	CHECK(usbpower_parse("plug=3 ask=0 pin=1 vbus=1 computer=0 role=host auto=0\n", &p) && p.host &&
	      !usbpower_waits(&p), "a host port waits");
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0\n", &p) &&
	      !usbpower_waits(&p), "a computer giving power waits");
	CHECK(!usbpower_parse("plug=1 ask=1 pin=1\n", &p) && !p.known, "half a line read");
	CHECK(!usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=otg auto=0\n", &p), "a role of no kind read");
	CHECK(!usbpower_parse("", &p) && !usbpower_parse(NULL, &p), "nothing read");

	/* fed= (usbrole's ur_fed_word): which host configured the gadget, for
	 * Computer Connected (usblink.c); lines without it, and words this
	 * launcher does not know, untold, so the question is asked as ever */
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=handheld\n", &p) &&
	      p.known && p.vbus == 1 && !p.paused && p.fed == USBPOWER_FED_HANDHELD,
	      "a gadget configured by a ZyperOS handheld that feeds this one not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=computer\n", &p) &&
	      p.fed == USBPOWER_FED_COMPUTER, "a computer's configuration not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=wait\n", &p) &&
	      p.fed == USBPOWER_FED_WAIT, "a data port's power, not configured yet, not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=0 computer=0 role=device auto=0 paused=0 fed=no\n", &p) &&
	      p.fed == USBPOWER_FED_NO, "no data port's power not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=2 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=1 fed=-\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD && p.ask && p.automatic && p.paused,
	      "a board without the gadget (the R36S) read as told, or the rest of its line lost");
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a usbrole from before fed= read as told (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a usbrole from before paused= read as told (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=tablet\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a word this launcher does not know read as told (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=handhelds\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a longer word read as handheld (fed %d)", p.fed);

	/* there= (usbrole's uc_word): what the lines of a host port say */
	{
		static const struct { const char *word; int there; } W[] = {
			{ " there=-", USBPOWER_THERE_UNTOLD }, { " there=nothing", USBPOWER_THERE_NOTHING },
			{ " there=computer", USBPOWER_THERE_COMPUTER }, { " there=charger", USBPOWER_THERE_CHARGER },
			{ " there=computers", USBPOWER_THERE_UNTOLD }, { "", USBPOWER_THERE_UNTOLD },
		};
		char line[160];

		for (int i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
			snprintf(line, sizeof line, "plug=0 ask=0 pin=0 vbus=0 computer=0 role=host auto=0 paused=0 fed=-%s\n",
			         W[i].word);
			CHECK(usbpower_parse(line, &p) && p.host && p.there == W[i].there, "'%s' read as %d", W[i].word, p.there);
			CHECK(p.contact == -1, "a usbrole from before contact= gives number %d", p.contact);
		}
		CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=0 computer=0 role=host auto=0 paused=0 fed=- there=computer contact=7\n", &p) &&
		      p.there == USBPOWER_THERE_COMPUTER && p.contact == 7, "contact=7 read as %d", p.contact);
	}

	/* Once per plug, after 2 s of being askable; a plug that stops being
	 * askable starts again; a new plug is asked about again */
	usbpower_parse("plug=4 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	for (t = 1000; t < 1000 + USBPOWER_ASK_MS; t += 100)
		CHECK(!follow(&f, &p, t), "asked at %u, before 2 s", t);
	CHECK(follow(&f, &p, 1000 + USBPOWER_ASK_MS) == 4, "not asked after 2 s");
	CHECK(!follow(&f, &p, 9000), "asked twice for one plug");
	usbpower_parse("plug=5 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 10000), "a new plug asked at once");
	usbpower_parse("plug=5 ask=0 pin=1 vbus=1 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 11000), "asked while power comes in");
	usbpower_parse("plug=5 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 11500), "the wait did not start again");
	CHECK(follow(&f, &p, 11500 + USBPOWER_ASK_MS) == 5, "plug 5 never asked about");
	usbpower_parse("plug=6 ask=0 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 30000) && !follow(&f, &p, 60000),
	      "a computer's plug was asked about");

	/* The quick swap of 2026-11-10: a plug right after a computer's is
	 * asked about like any other, never told to replug; told to replug only
	 * when a computer showed up on the bus during the plug, once */
	{
		usbpower_follow_state g = { 0 };

		usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
		CHECK(usbpower_follow(&g, &p, 1000, &plug) == USBPOWER_NOTHING, "asked at once");
		CHECK(usbpower_follow(&g, &p, 1000 + USBPOWER_ASK_MS, &plug) == USBPOWER_ASK && plug == 1,
		      "a plug right after a computer's not asked about");
		usbpower_parse("plug=1 ask=0 pin=1 vbus=0 computer=1 role=device auto=0", &p);
		CHECK(usbpower_follow(&g, &p, 9000, &plug) == USBPOWER_REPLUG && plug == 1,
		      "a computer on the bus, waiting: not told to replug");
		CHECK(usbpower_follow(&g, &p, 9500, &plug) == USBPOWER_NOTHING, "told twice for one plug");
		/* Waiting with no computer seen and not askable (the boot grace):
		 * neither asked nor told */
		usbpower_parse("plug=2 ask=0 pin=1 vbus=0 computer=0 role=device auto=0", &p);
		CHECK(usbpower_follow(&g, &p, 10000, &plug) == USBPOWER_NOTHING &&
		      usbpower_follow(&g, &p, 20000, &plug) == USBPOWER_NOTHING, "told or asked in the grace");
		/* Power Automatically: never asked, usbrole powers it */
		usbpower_parse("plug=3 ask=1 pin=1 vbus=0 computer=0 role=device auto=1", &p);
		CHECK(usbpower_follow(&g, &p, 30000, &plug) == USBPOWER_NOTHING &&
		      usbpower_follow(&g, &p, 40000, &plug) == USBPOWER_NOTHING, "asked in automatic");
		CHECK(p.automatic, "auto=1 not read");
		CHECK(!p.paused, "a line without paused= read as paused");
		/* Automatic paused by a computer (the Mac's dropping port,
		 * 2026-11-10): its next plug gets the replug message at once,
		 * and the question after 2 s, once each */
		CHECK(usbpower_parse("plug=7 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=1", &p) &&
		      p.paused && p.automatic, "paused=1 not read");
		CHECK(usbpower_follow(&g, &p, 50000, &plug) == USBPOWER_REPLUG && plug == 7,
		      "paused: the plug after the computer not told to replug");
		CHECK(usbpower_follow(&g, &p, 50200, &plug) == USBPOWER_NOTHING, "paused: asked at once");
		CHECK(usbpower_follow(&g, &p, 50200 + USBPOWER_ASK_MS, &plug) == USBPOWER_ASK && plug == 7,
		      "paused: not asked about after 2 s");
		CHECK(usbpower_follow(&g, &p, 60000, &plug) == USBPOWER_NOTHING, "paused: asked or told twice");
		CHECK(!usbpower_parse("plug=7 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=", &p) ||
		      !p.paused, "an empty paused= read as paused");
	}

	/* The message an answer leaves up, until its plug ends. Computer's:
	 * the cable out, another plug, power in (the computer connected), or
	 * the port a host (USB Accessory after all) */
	usbpower_parse("plug=4 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message gone while the plug waits");
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 3, &p), "Computer's message kept for another plug");
	usbpower_parse("plug=4 ask=0 pin=0 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message kept, the cable out");
	usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=device auto=0 paused=0", &p);
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message kept, power in");
	usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=host auto=0 paused=0", &p);
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message kept, the port a host");
	CHECK(usbpower_said_ends(USBPOWER_SAY_NONE, 4, &p), "no message is up, yet it goes on");
	/* Phone's and the iPhone's: Phone powers the phone (2026-11-13: on a
	 * USB-C to USB-C cable a phone is always the side that waits, and once
	 * powered it is on the handheld's bus as a device), so the port a host is
	 * their point and keeps them, its power reading then the port's own. They
	 * end with the cable out, another plug, usbrole unread, or power in while
	 * the port is no host (the phone on an adapter, a new plug anyway). */
	for (int say = USBPOWER_SAY_PHONE; say <= USBPOWER_SAY_IPHONE_NET; say++) {
		usbpower_parse("plug=4 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
		CHECK(!usbpower_said_ends(say, 4, &p), "Phone's message gone while the phone waits for power");
		CHECK(usbpower_said_ends(say, 5, &p), "Phone's message kept for another plug");
		usbpower_parse("plug=4 ask=0 pin=1 vbus=0 computer=0 role=host auto=0 paused=0", &p);
		CHECK(!usbpower_said_ends(say, 4, &p), "Phone's message gone, the port powering the phone");
		usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=host auto=0 paused=0", &p);
		CHECK(!usbpower_said_ends(say, 4, &p), "Phone's message gone, the port's own power read as power in");
		usbpower_parse("plug=4 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0", &p);
		CHECK(usbpower_said_ends(say, 4, &p), "Phone's message kept, the phone giving power");
		usbpower_parse("plug=4 ask=0 pin=0 vbus=0 computer=0 role=host auto=0 paused=0", &p);
		CHECK(usbpower_said_ends(say, 4, &p), "Phone's message kept, the cable out while powered");
		usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=device auto=0 paused=0", &p);
		CHECK(usbpower_said_ends(say, 4, &p), "Phone's message kept, power in");
		CHECK(usbpower_said_ends(say, 4, &(usb_power){ 0 }), "Phone's message kept, usbrole unread");
	}

	/* Back on with the accessory that was powered at the power-off: powered
	 * again unasked, only the first plug, there from the start */
	usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(usbpower_resume(&p, true, 4000), "the kept accessory at the start: not powered again");
	CHECK(!usbpower_resume(&p, false, 4000), "nothing kept: powered unasked");
	CHECK(!usbpower_resume(&p, true, USBPOWER_RESUME_MS), "a plug made after the start: powered unasked");
	usbpower_parse("plug=2 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "a second plug: powered unasked");
	usbpower_parse("plug=1 ask=0 pin=1 vbus=1 computer=0 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "power coming in: powered");
	usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "on Automatic: granted besides usbrole's own");
	usbpower_parse("plug=1 ask=0 pin=1 vbus=0 computer=1 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "a computer seen: powered again");

	/* The same on a port that is a host when asked (the G350's) */
	{
		usb_power rest, host, fed, mac;
		usbpower_kept k = { .kept = true };

		usbpower_parse("plug=0 ask=0 pin=0 vbus=0 computer=0 role=device auto=0 paused=0", &rest);
		usbpower_parse("plug=0 ask=0 pin=0 vbus=0 computer=0 role=host auto=0 paused=0", &host);
		usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0", &fed);
		usbpower_parse("plug=0 ask=0 pin=0 vbus=0 computer=1 role=device auto=0 paused=0", &mac);
		CHECK(usbpower_kept_step(&k, &(usb_power){ 0 }, false, 1000) == USBPOWER_KEPT_NOTHING && k.kept,
		      "on demand, usbrole unread yet: asked, or given up");
		CHECK(usbpower_kept_step(&k, &rest, false, 1200) == USBPOWER_KEPT_ON, "on demand, kept: not powered again");
		CHECK(usbpower_kept_step(&k, &rest, false, 1400) == USBPOWER_KEPT_NOTHING && k.kept, "asked for twice");
		CHECK(usbpower_kept_step(&k, &host, true, 2000) == USBPOWER_KEPT_NOTHING && !k.kept, "the adapter there: not over");
		CHECK(usbpower_kept_step(&k, &host, false, 60000) == USBPOWER_KEPT_NOTHING, "turned off after it was there");

		k = (usbpower_kept){ .kept = true };
		usbpower_kept_step(&k, &rest, false, 1200);
		CHECK(usbpower_kept_step(&k, &host, false, 1200 + USBPOWER_KEPT_LOOK_MS - 1) == USBPOWER_KEPT_NOTHING,
		      "nothing on the port: off before its time");
		CHECK(usbpower_kept_step(&k, &host, false, 1200 + USBPOWER_KEPT_LOOK_MS) == USBPOWER_KEPT_OFF && !k.kept,
		      "nothing on the port for its time: left powered");

		k = (usbpower_kept){ .kept = true };
		CHECK(usbpower_kept_step(&k, &fed, false, 1200) == USBPOWER_KEPT_NOTHING && k.kept, "a charger in: the port asked for");
		CHECK(usbpower_kept_step(&k, &rest, false, USBPOWER_RESUME_MS) == USBPOWER_KEPT_NOTHING && !k.kept,
		      "long after the start: powered unasked");

		k = (usbpower_kept){ .kept = true };
		CHECK(usbpower_kept_step(&k, &host, false, 1200) == USBPOWER_KEPT_NOTHING && !k.kept,
		      "the player's own On: asked for again, or turned off later");
		k = (usbpower_kept){ .kept = true };
		CHECK(usbpower_kept_step(&k, &mac, false, 1200) == USBPOWER_KEPT_NOTHING && !k.kept, "a computer seen: powered");
		k = (usbpower_kept){ 0 };
		CHECK(usbpower_kept_step(&k, &rest, false, 1200) == USBPOWER_KEPT_NOTHING, "nothing kept: powered unasked");
	}

	match_waits();

	/* Zyper's offer of Automatic: at the second USB Accessory answer, on
	 * Ask, while it was never answered; once answered, never again; an
	 * offer with no answer comes back at the next USB Accessory */
	{
		unsigned n = 99, i;

		CHECK(!usbpower_offer_after(0, false, false, &n) && n == 1, "the first answer: offered, or %u kept", n);
		CHECK(usbpower_offer_after(n, false, false, &n) && n == USBPOWER_OFFER_AT,
		      "the second answer: not offered (%u kept)", n);
		/* No answer to it (POWER): offered again, the count no higher */
		CHECK(usbpower_offer_after(n, false, false, &n) && n == USBPOWER_OFFER_AT,
		      "an offer with no answer not offered again (%u kept)", n);
		/* Answered: never again, whatever the count; the count left as it is */
		for (i = 0; i < 2 * USBPOWER_OFFER_AT; i++)
			CHECK(!usbpower_offer_after(n, false, true, &n) && n == USBPOWER_OFFER_AT,
			      "an answered offer offered again (%u kept)", n);
		CHECK(!usbpower_offer_after(0, false, true, &n) && n == 0, "answered: counted on");
		/* On Automatic (a paused Automatic asks): not counted, not offered */
		CHECK(!usbpower_offer_after(1, true, false, &n) && n == 1, "on Automatic: offered or counted");
		CHECK(!usbpower_offer_after(USBPOWER_OFFER_AT, true, false, &n), "on Automatic: offered");
		/* A count from before past the offer's: due, and kept as it was */
		CHECK(usbpower_offer_after(7, false, false, &n) && n == 7, "a higher count: not offered");
	}

	/* A question that came by itself: a button held through its start, or
	 * pressed in its first half second, counts only after a release */
	{
		usbpower_guard g;
		const unsigned A = 1u << 1, B = 1u << 2, L = 1u << 3;

		/* B held as it appeared (the menus' back), still down: nothing */
		usbpower_guard_start(&g, 10000, B);
		CHECK(usbpower_guard_pass(&g, 10100, B, 0) == 0, "held through: counted");
		CHECK(usbpower_guard_pass(&g, 11000, B, B) == 0, "held through, past the half second: counted");
		/* Let go, then pressed again: answers at once */
		CHECK(usbpower_guard_pass(&g, 11100, 0, 0) == 0, "a release counted as a press");
		CHECK(usbpower_guard_pass(&g, 11200, B, B) == B, "released then pressed: not counted");
		/* A pressed at 0.4 s: not counted, and not after either while it is down */
		usbpower_guard_start(&g, 20000, 0);
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS - 1, A, A) == 0, "a press at 0.499 s counted");
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS + 50, A, A) == 0, "the early press, still down, counted");
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS + 100, 0, 0) == 0, "its release counted");
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS + 150, A, A) == A, "pressed again: not counted");
		/* At 0.5 s exactly: counts */
		usbpower_guard_start(&g, 30000, 0);
		CHECK(usbpower_guard_pass(&g, 30000 + USBPOWER_TAKES_MS, L, L) == L, "a press at 0.5 s not counted");
		/* One held, another pressed after the half second: that one counts */
		usbpower_guard_start(&g, 40000, B);
		CHECK(usbpower_guard_pass(&g, 40000 + USBPOWER_TAKES_MS + 10, B | A, A) == A, "a fresh press beside a held one");
		/* The hints from the half second */
		CHECK(!usbpower_guard_hints(&g, 40000 + USBPOWER_TAKES_MS - 1) && usbpower_guard_hints(&g, 40000 + USBPOWER_TAKES_MS),
		      "the hints before the half second, or not after");
		/* The clock's wrap */
		usbpower_guard_start(&g, 0xfffffe00u, 0);
		CHECK(usbpower_guard_pass(&g, 0xfffffe00u + 100, A, A) == 0, "early across the wrap counted");
		CHECK(usbpower_guard_pass(&g, 0xfffffe00u + USBPOWER_TAKES_MS + 200, 0, 0) == 0 &&
		      usbpower_guard_pass(&g, 0xfffffe00u + USBPOWER_TAKES_MS + 300, A, A) == A,
		      "after the wrap, a fresh press not counted");
	}

	/* The files, in a scratch folder */
	CHECK(mkdtemp(dir) != NULL, "no scratch folder");
	{
		bool last = false;
		usb_power port = { .known = true };
		snprintf(path, sizeof path, "%s/usb-kept", dir);
		CHECK(usbpower_store(path, &port, &last) && access(path, F_OK) != 0, "off at startup");
		port.host = true;
		CHECK(usbpower_store(path, &port, &last) && access(path, F_OK) == 0, "host not kept before reboot");
		CHECK(usbpower_store(path, &(usb_power){ 0 }, &last) && access(path, F_OK) == 0, "lost on unknown role");
		CHECK(unlink(path) == 0 && usbpower_store(path, &port, &last) && access(path, F_OK) != 0,
		      "unchanged host wrote again");
		CHECK(usbpower_store(path, &port, NULL) && access(path, F_OK) == 0, "power-off snapshot absent");
		port.computer = true;
		CHECK(usbpower_store(path, &port, &last) && access(path, F_OK) != 0, "computer kept");
		port.computer = false;
		CHECK(usbpower_store(path, &port, &last) && access(path, F_OK) == 0, "second host not kept");
		port.host = false;
		CHECK(usbpower_store(path, &port, &last) && access(path, F_OK) != 0, "off still kept");
	}
	snprintf(path, sizeof path, "%s/state", dir);
	CHECK(!usbpower_read(dir, &p), "a missing state read");
	if ((fp = fopen(path, "w"))) {
		fputs("plug=9 ask=1 pin=1 vbus=0 computer=0 role=device auto=0\n", fp);
		fclose(fp);
	}
	CHECK(usbpower_read(dir, &p) && p.plug == 9 && p.ask, "the state file not read");
	CHECK(usbpower_request(dir, 9), "the request not written");
	snprintf(path, sizeof path, "%s/host", dir);
	if ((fp = fopen(path, "r"))) {
		if (!fgets(text, sizeof text, fp)) text[0] = '\0';
		fclose(fp);
	}
	CHECK(!strcmp(text, "9\n"), "the request reads \"%s\"", text);
	snprintf(path, sizeof path, "%s/host.new", dir);
	CHECK(access(path, F_OK) != 0, "the request's temporary file left behind");
	/* A link where the state goes is not followed */
	snprintf(path, sizeof path, "%s/state", dir);
	unlink(path);
	CHECK(symlink("/etc/hosts", path) == 0, "no link made");
	CHECK(!usbpower_read(dir, &p), "a link read as the state");
	/* The setting, written whole */
	CHECK(usbpower_mode(dir, true), "the mode not written");
	{
		char mp[256], mt[16] = "";
		FILE *mf;

		snprintf(mp, sizeof mp, "%s/mode", dir);
		if ((mf = fopen(mp, "r"))) { if (!fgets(mt, sizeof mt, mf)) mt[0] = 0; fclose(mf); }
		CHECK(!strcmp(mt, "auto\n"), "the mode reads \"%s\"", mt);
		CHECK(usbpower_mode(dir, false), "the mode not written back");
		if ((mf = fopen(mp, "r"))) { if (!fgets(mt, sizeof mt, mf)) mt[0] = 0; fclose(mf); }
		CHECK(!strcmp(mt, "ask\n"), "the mode reads \"%s\"", mt);
		unlink(mp);
	}
	/* Demand-driven host mode toggle, written whole */
	CHECK(usbpower_demand(dir, true), "host demand on not written");
	snprintf(path, sizeof path, "%s/host", dir);
	if ((fp = fopen(path, "r"))) {
		if (!fgets(text, sizeof text, fp)) text[0] = '\0';
		fclose(fp);
	}
	CHECK(!strcmp(text, "on\n"), "host demand on reads \"%s\"", text);
	CHECK(usbpower_demand(dir, false), "host demand off not written");
	if ((fp = fopen(path, "r"))) {
		if (!fgets(text, sizeof text, fp)) text[0] = '\0';
		fclose(fp);
	}
	CHECK(!strcmp(text, "off\n"), "host demand off reads \"%s\"", text);
	unlink(path);
	snprintf(path, sizeof path, "%s/state", dir);
	unlink(path);
	rmdir(dir);

	if (fails) {
		fprintf(stderr, "usbpower-check: %d failed\n", fails);
		return 1;
	}
	printf("usbpower-check: usbrole's lines read, a request written whole, asked once per plug after 2 s, "
	       "Automatic offered once at the second USB Accessory\n");
	return 0;
}
