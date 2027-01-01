/* SPDX-License-Identifier: GPL-3.0-only */
/* A frame with a secret goes up only once the capture is hidden, and the
 * capture looks again only once the last one has left the panel
 * (src/private.c over src/capsay.c), against a capture of its own at the
 * other end of a socket pair: one that answers, one that is slow, one that
 * never answers, one that ends. The panel is a queue of flips, as SDL's
 * turned swap has it. */
#include "capsay.h"
#include "capshare.h"
#include "private.h"
#include "zycap/serve.h"

#define GATE_CHECK "private-gate"
#include "private-capture.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static void stop(void)
{
	private_end();
	pthread_join(g_th, NULL);       /* it reads the end of the connection */
	close(g_end);
}

/* The capture ends by itself, as with its last reader gone */
static void die(void)
{
	shutdown(g_end, SHUT_RDWR);
	pthread_join(g_th, NULL);
	close(g_end);
}

/* The game's own frame lands: what was here is gone, and the display is no
 * longer this program's, so what still waited never goes up */
static void game(void)
{
	g_glass = g_has_queued = g_has_ready = false;
}

/* The cadence of the page while a capture gives no answer at all. */
static void next_frame(void)
{
	nanosleep(&(struct timespec){ 0, 20 * 1000000L }, NULL);
}

/* The capture looks: nothing with a secret is on the panel or on its way */
static void seen(const char *when)
{
	settle();
	if (g_hidden) return;
	CHECK(!g_glass && !(g_has_queued && g_queued) && !(g_has_ready && g_ready),
	      "%s: the capture looks while a secret is still there", when);
}

/* A frame of a page that who watches may see and a recording must not have */
static bool live(const char *when)
{
	bool up;

	private_mark_live();
	up = private_may_show();
	CHECK(!up || g_hidden || g_live, "%s: the page goes up and a recording has it", when);
	swap(false);
	private_shown(landed);
	return up;
}

static void lives(void)
{
	int i;

	/* A share begins on it: it is seen after a few frames, and only live */
	CHECK(start(), "live: the capture did not take it");
	for (i = 0; i < 8 && !g_lives; i++) {
		CHECK(!i || private_wants_frame(), "live: a still page stops short of telling the capture");
		CHECK(live("live"), "live: held back while it is hidden already");
		settle();
	}
	CHECK(!g_hidden && g_live && !g_clears && i >= 2, "live: who watches does not see it (%d frames)", i);
	CHECK(!private_wants_frame(), "live: a still page is kept drawing");
	CHECK(!private_away(), "live: it may be on the panel and a recording is told to look");
	/* It leaves, and comes again: the word is there before the page */
	for (i = 0; i < 5; i++) frame(false, "live, left");
	settle();
	CHECK(!g_live && g_clears == 1, "live, left: a recording stays without a picture");
	CHECK(live("live, again") && g_live && !g_hidden, "live, again: not told, or held back");
	/* A secret in the same frame, whichever is drawn first */
	for (i = 0; i < 2; i++) {
		if (i) private_mark_live();
		private_mark();
		if (!i) private_mark_live();
		CHECK(private_may_show() && g_hidden, "live, with a secret (%d): who watches has it", i);
		swap(true);
		private_shown(landed);
		/* The secret leaves and the page stays */
		for (int k = 0; k < 8 && g_hidden; k++) { live("live, after a secret"); seen("live, after a secret"); }
		CHECK(!g_hidden && g_live, "live, after a secret (%d): hidden for good", i);
	}
	/* No answer: it does not go up, for its own word nor for a secret's */
	for (i = 0; i < 5; i++) frame(false, "live, plain");
	settle();
	g_answers = 0;
	CHECK(!live("live, no answer"), "live, no answer: it goes up");
	g_answers = 1;
	settle();
	CHECK(live("live, answered"), "live, answered: held back");
	for (i = 0; i < 5; i++) frame(false, "live, plain again");
	settle();
	g_answers = 0;
	CHECK(!frame(true, "live, owed"), "live, owed: the secret goes up");
	for (i = 0; i < 6; i++) CHECK(!live("live, owed"), "live, owed: the page goes up unanswered");
	g_answers = 1;
	settle();
	CHECK(live("live, paid"), "live, paid: held back");
	stop();
}

/* ---- the capture's own door ------------------------------------------------ */

static int knock(const char *door)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	const int fd = socket(AF_UNIX, CAP_SOCK_KIND, 0);

	snprintf(a.sun_path, sizeof a.sun_path, "%s", door);
	if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { close(fd); return -1; }
	return fd;
}

/* portkeys said that the port may be seen. The menu over it comes and goes
 * while the capture is busy: at its next turn it hides, before a picture */
static void door(void)
{
	static serve s;
	const cap_say clear = { CAP_CLEAR };
	const cap_hello h = { .magic = CAP_MAGIC, .version = CAP_VERSION, .role = CAP_SCREEN, .name = "a port" };
	char at[64];
	int port, i;

	snprintf(at, sizeof at, "/tmp/zyperos-gate-%d.sock", (int)getpid());
	CHECK(serve_open(&s, at), "door: none");
	port = knock(at);
	CHECK(send(port, &h, sizeof h, 0) == (ssize_t)sizeof h && send(port, &clear, sizeof clear, 0) == (ssize_t)sizeof clear,
	      "door: the port says nothing");
	CHECK(serve_hidden(&s) && serve_nobody(&s), "door: nobody is there, and it is not said");
	for (i = 0; i < 4 && serve_hidden(&s); i++) serve_turn(&s, 10);
	CHECK(!serve_nobody(&s), "door: nobody, and the port is there");
	CHECK(!serve_hidden(&s), "door: a port that may be seen is hidden");
	/* It waits for a welcome that does not come, in its own time */
	CHECK(private_begin_on(knock(at), "a menu"), "door: the menu is not joined");
	CHECK(!frame(true, "door"), "door: a secret goes up before the welcome");
	serve_turn(&s, 10);
	CHECK(serve_hidden(&s), "door: the menu is there, and a picture may be taken");
	serve_answer(&s, 0, CAP_WHOLE);
	g_hidden = 1;
	CHECK(frame(true, "door, met"), "door: held back once it is hidden");
	private_end();
	serve_turn(&s, 10);
	send(port, &clear, sizeof clear, 0);
	serve_turn(&s, 10);
	CHECK(!serve_hidden(&s), "door: hidden for good after the menu");
	/* The same, gone before that turn */
	private_begin_on(knock(at), "a menu");
	frame(true, "door, gone");
	private_end();
	serve_turn(&s, 10);
	CHECK(serve_hidden(&s), "door: a menu came and went, and a picture may be taken");
	CHECK(!serve_nobody(&s), "door: hidden for what the menu drew, and it says for nobody");
	send(port, &clear, sizeof clear, 0);
	serve_turn(&s, 10);
	/* One that was seen, let go of while the capture hangs with its last
	 * word unread: it wakes up, and hides before a picture */
	private_begin_on(knock(at), "a page");
	serve_turn(&s, 10);
	serve_answer(&s, 0, CAP_WHOLE);
	for (i = 0; i < 5; i++) frame(false, "door, a page");
	serve_turn(&s, 10);
	serve_answer(&s, 0, CAP_WHOLE);
	CHECK(!serve_hidden(&s), "door: plain frames and it is hidden");
	CHECK(!frame(true, "door, a page"), "door: a secret goes up unanswered");
	private_end();
	serve_turn(&s, 10);
	CHECK(serve_hidden(&s), "door: it wakes up and a picture may be taken");
	send(port, &clear, sizeof clear, 0);
	serve_turn(&s, 10);
	CHECK(!serve_hidden(&s), "door: hidden for good after the page");
	/* All of it in one turn: its last word counts, not one before that. As
	 * one it knows already, and as one that has only just come */
	for (i = 0; i < 2; i++) {
		const cap_say hide = { CAP_HIDE };
		const int page = knock(at);

		send(page, &h, sizeof h, 0);
		if (!i) serve_turn(&s, 10);
		send(page, &clear, sizeof clear, 0);
		send(page, &hide, sizeof hide, 0);
		close(page);
		serve_turn(&s, 10);
		CHECK(serve_hidden(&s), "door: clear, hide and gone in one turn (%d), and a picture may be taken", i);
		send(port, &clear, sizeof clear, 0);
		serve_turn(&s, 10);
		CHECK(!serve_hidden(&s), "door: hidden for good after that turn (%d)", i);
	}
	/* Another's word in the turn that one went: the menu closed on a page,
	 * and the port has its picture back */
	{
		const int page = knock(at);

		send(page, &h, sizeof h, 0);
		serve_turn(&s, 10);
		close(page);
		send(port, &clear, sizeof clear, 0);
		serve_turn(&s, 10);
		CHECK(!serve_hidden(&s), "door: a port is hidden after the menu, though it said that it may be seen");
	}
	/* It hangs, and two come to the door meanwhile: a share's reader, and
	 * behind it a menu with a page, which gave up waiting and goes up. In
	 * the one turn that a picture has (src/zycap/zycap.c) both are heard;
	 * the menu there still, and gone already */
	for (i = 0; i < 2; i++) {
		const cap_hello r = { .magic = CAP_MAGIC, .version = CAP_VERSION, .role = CAP_READER, .fps = 30, .share = 1, .name = "a share" };
		const cap_say hide = { CAP_HIDE };
		const int reader = knock(at), menu = knock(at);

		send(reader, &r, sizeof r, 0);
		send(menu, &h, sizeof h, 0);
		send(menu, &hide, sizeof hide, 0);
		if (i) close(menu);
		CHECK(!serve_hidden(&s), "door: hidden before the turn (%d)", i);
		serve_turn(&s, 0);
		CHECK(serve_readers(&s) == 1 && serve_shared(&s), "door: the reader is not in (%d)", i);
		CHECK(serve_hidden(&s), "door: a reader before the menu (%d), and the page may be taken", i);
		if (!i) close(menu);
		close(reader);
		serve_turn(&s, 10);
		send(port, &clear, sizeof clear, 0);
		serve_turn(&s, 10);
		CHECK(!serve_hidden(&s) && !serve_readers(&s), "door: hidden for good after those two (%d)", i);
	}
	close(port);
	serve_close(&s);
}

/* A choice belongs to one sender. A second reader cannot inherit it.
 * The screen can still require total silence (a handover, no program). */
static void door_sensitive(void)
{
	static serve s;
	char at[80];
	const cap_hello h = { .magic = CAP_MAGIC, .version = CAP_VERSION, .role = CAP_SCREEN, .name = "a page" };
	cap_hello r = { .magic = CAP_MAGIC, .version = CAP_VERSION, .role = CAP_READER, .fps = 30, .share = CAP_SHARE_ALL };
	const cap_say page = { CAP_SENSITIVE }, hide = { CAP_HIDE };
	int display, sender;

	snprintf(at, sizeof at, "/tmp/zyperos-gate-choice-%d.sock", (int)getpid());
	CHECK(serve_open(&s, at), "choice: no door");
	display = knock(at);
	send(display, &h, sizeof h, 0);
	send(display, &page, sizeof page, 0);
	serve_turn(&s, 10);
	CHECK(serve_hidden(&s), "choice: nobody agreed");
	sender = knock(at);
	send(sender, &r, sizeof r, 0);
	serve_turn(&s, 10);
	CHECK(!serve_hidden(&s) && serve_live(&s), "choice: one confirmed reader");
	for (unsigned mode = 0; mode < CAP_SHARE_ALL; mode++) {
		int extra = knock(at);
		r.share = mode;
		send(extra, &r, sizeof r, 0);
		serve_turn(&s, 10);
		CHECK(serve_hidden(&s), "choice: another reader, mode %u", mode);
		close(extra);
		serve_turn(&s, 10);
		CHECK(!serve_hidden(&s), "choice: only the confirmed reader remains");
	}
	send(display, &hide, sizeof hide, 0);
	serve_turn(&s, 10);
	CHECK(serve_hidden(&s), "choice: a hard block still applies");
	{
		const cap_say clear = { CAP_CLEAR };
		const uint64_t before = s.readers_epoch;
		const int next = knock(at);

		close(display);
		serve_turn(&s, 10);
		send(next, &h, sizeof h, 0);
		send(next, &page, sizeof page, 0);
		serve_turn(&s, 10);
		CHECK(serve_hidden(&s), "choice: a private menu does not lift the previous application's block");
		send(next, &clear, sizeof clear, 0);
		serve_turn(&s, 10);
		CHECK(!serve_hidden(&s), "choice: a clear picture releases the block");
		close(next);
		close(sender);
		serve_turn(&s, 10);
		CHECK(s.readers_epoch != before, "choice: a reader departure invalidates outstanding frames");
	}
	/* Both socket pairs have closed. */
	serve_close(&s);
}

/* The door's side: live for a share alone */
static void door_live(void)
{
	static serve s;
	const cap_say say = { CAP_LIVE }, clear = { CAP_CLEAR };
	const cap_hello h = { .magic = CAP_MAGIC, .version = CAP_VERSION, .role = CAP_SCREEN, .name = "a page" };
	cap_hello r = { .magic = CAP_MAGIC, .version = CAP_VERSION, .role = CAP_READER, .fps = 30, .share = 1, .name = "a share" };
	char at[64];
	int page, share, rec, other;

	snprintf(at, sizeof at, "/tmp/zyperos-gate-live-%d.sock", (int)getpid());
	CHECK(serve_open(&s, at), "door, live: none");
	page = knock(at);
	share = knock(at);
	send(share, &r, sizeof r, 0);
	send(page, &h, sizeof h, 0);
	send(page, &say, sizeof say, 0);
	for (int i = 0; i < 6; i++) serve_turn(&s, 10);
	CHECK(serve_shared(&s) && !serve_kept(&s) && !serve_hidden(&s), "door, live: hidden from a share");
	rec = knock(at);
	r.share = 0;
	send(rec, &r, sizeof r, 0);
	serve_turn(&s, 10);
	CHECK(serve_kept(&s) && serve_hidden(&s), "door, live: a recording has it");
	close(rec);
	serve_turn(&s, 10);
	CHECK(!serve_hidden(&s), "door, live: hidden for good after the recording");
	send(page, &clear, sizeof clear, 0);
	send(page, &say, sizeof say, 0);
	close(page);
	serve_turn(&s, 10);
	CHECK(serve_hidden(&s), "door, live: it went, may still be up, and is given");
	/* The same with another screen there that may be seen, both words and the end in one turn */
	other = knock(at);
	page = knock(at);
	send(other, &h, sizeof h, 0);
	send(page, &h, sizeof h, 0);
	serve_turn(&s, 10);
	send(other, &clear, sizeof clear, 0);
	serve_turn(&s, 10);
	send(page, &say, sizeof say, 0);
	close(page);
	serve_turn(&s, 10);
	CHECK(serve_hidden(&s), "door, live: it went behind another that may be seen, and is given");
	send(other, &clear, sizeof clear, 0);
	serve_turn(&s, 10);
	CHECK(!serve_hidden(&s), "door, live: hidden for good behind another");
	close(other);
	close(share);
	serve_close(&s);
}

int main(void)
{
	const char *name = "Home", *was;
	char line[64], one[16];
	long t;
	int i, late;

	setvbuf(stdout, NULL, _IOLBF, 0);
	/* The capture may still be answering as the launcher's end closes: its
	 * send fails and it leaves */
	signal(SIGPIPE, SIG_IGN);
	/* With no recording: all as it is, nothing asked of the display */
	for (i = 0; i < 1000; i++) CHECK(frame(i & 1, "no recording"), "no recording: a frame is held back");
	CHECK(g_landings == 0, "no recording: the display is asked %d times", g_landings);
	CHECK(!private_on(), "no recording: one is on");

	/* A name keeps its text, and marks the frame of whatever text it is in */
	was = private_name(name);
	snprintf(line, sizeof line, "Connected to %s.", was);
	CHECK(was != name && !strcmp(private_plain(was), name), "a name is not itself under its tag");
	CHECK(private_name(name) == was && private_name(was) == was, "a name is kept twice, or tagged twice");
	CHECK(!strcmp(private_plain(line), "Connected to Home."), "a tag stays in a text drawn");
	CHECK(private_plain(name) == name && private_drawn(name) == name, "a text with no tag is copied");
	CHECK(private_name("") && !private_name("")[0] && !private_name(NULL) && !private_plain(NULL),
	      "no name gets a tag");
	for (i = 0; i < 100; i++) {
		snprintf(one, sizeof one, "net%d", i);
		private_name(one);
	}
	CHECK(!strcmp(private_plain(was), name), "a hundred names later a kept one is another");

	/* Asked again and again with none there: at once, and nothing changes */
	t = ms_now();
	for (i = 0; i < 1000; i++) CHECK(!private_begin("check"), "no recording: joined one");
	private_end();
	CHECK(ms_now() - t < 200, "no recording: asking 1000 times takes %ld ms", ms_now() - t);
	CHECK(!private_wants_frame(), "no recording: a still screen is kept drawing");

	/* A recording begins on a screen with a secret: hidden, and it stays so */
	CHECK(start(), "the capture did not take it");
	for (i = 0; i < 5; i++) CHECK(frame(true, "first"), "first: a frame is held back while it is hidden already");
	seen("first");
	CHECK(g_hidden && !g_clears && g_hides == 1, "the first private frame must identify itself exactly once");

	CHECK(!private_wants_frame(), "first: a still secret keeps the screen drawing");

	/* The secret leaves: it looks again, after the last one is gone, and a
	 * still screen is asked for the frames that takes and no more */
	for (i = 0; i < 8 && !g_clears; i++) {
		CHECK(!i || private_wants_frame(), "leaves: a still screen stops short of telling the capture");
		frame(false, "leaves");
		seen("leaves");
	}
	CHECK(!private_wants_frame(), "leaves: a still screen is kept drawing");
	CHECK(!g_hidden && g_clears == 1, "a secret left and the capture stays hidden");
	CHECK(i >= 2, "the capture looks after %d frames", i);
	for (i = 0; i < 50; i++) frame(false, "plain");
	settle();
	CHECK(g_clears == 1 && g_hides == 1, "plain frames must not repeat the initial privacy message");

	/* In and out, a frame each: never seen */
	for (i = 0; i < 60; i++) { CHECK(frame(i % 7 < 2, "in and out"), "in and out: held back"); seen("in and out"); }
	for (i = 0; i < 5; i++) frame(false, "after");
	settle();
	CHECK(!g_hidden, "in and out: hidden at the end");

	/* A text made before, with a name in it, hides the frame it is drawn in */
	private_drawn(line);
	private_may_show();
	settle();
	CHECK(g_hidden, "a name is drawn and the capture looks");
	swap(true);
	private_shown(landed);
	for (i = 0; i < 5; i++) { private_plain(line); frame(false, "a name measured"); seen("a name measured"); }
	settle();
	CHECK(!g_hidden, "a name measured, not drawn: hidden for good");

	/* A display that says nothing: it stays hidden */
	frame(true, "no landing");
	g_lands = false;
	for (i = 0; i < 20; i++) frame(false, "no landing");
	settle();
	CHECK(!private_wants_frame(), "no landing: a display that says nothing keeps the screen drawing");
	CHECK(g_hidden, "no landing: the capture looks, and nobody knows what is on the panel");
	g_lands = true;
	for (i = 0; i < 5; i++) frame(false, "landing");
	settle();
	CHECK(!g_hidden, "landing: hidden for good");

	/* It does not answer: the secret does not go up, one short wait, and it
	 * goes up once the answer comes */
	g_answers = 0;
	t = ms_now();
	CHECK(!frame(true, "no answer"), "no answer: the secret goes up");
	t = ms_now() - t;
	CHECK(t >= CAPSAY_WAIT_MS - 10 && t < CAPSAY_WAIT_MS * 4, "no answer: waited %ld ms", t);
	CHECK(private_wants_frame(), "no answer: a still screen does not ask again");
	t = ms_now();
	for (i = 0; i < 20; i++) CHECK(!frame(true, "still none"), "still none: the secret goes up");
	CHECK(ms_now() - t < CAPSAY_WAIT_MS, "still none: every frame waits");
	g_answers = 1;
	settle();
	CHECK(frame(true, "at last"), "the answer came and the secret is held back");
	/* It leaves before the answer: the two words in their order */
	for (i = 0; i < 5; i++) frame(false, "between");
	settle();
	g_answers = 0;
	frame(true, "left early");
	for (i = 0; i < 5; i++) frame(false, "left early");
	g_answers = 1;
	settle();
	CHECK(!g_hidden, "left early: hidden for good");
	CHECK(frame(true, "again"), "again: held back");
	seen("again");
	stop();

	/* It ended: all as it is */
	CHECK(!private_on(), "ended: still on");
	CHECK(frame(true, "ended") && frame(false, "ended"), "ended: a frame is held back");

	/* It ends by itself on a plain screen: seen with no word said to it */
	CHECK(start(), "the second capture did not take it");
	for (i = 0; i < 5; i++) frame(false, "second");
	CHECK(private_on(), "second: not on");
	die();
	CHECK(!private_on(), "the capture ended and nobody noticed");
	private_end();

	/* It begins while a game has the panel: told with no frame from here */
	CHECK(private_away(), "no recording: away is not free to look");
	CHECK(start(), "a capture over a game did not take it");
	CHECK(private_away(), "over a game: the capture is not told to look");
	settle();
	CHECK(!g_hidden && g_clears == 1, "over a game: hidden");
	for (i = 0; i < 100; i++) private_away();
	settle();
	CHECK(g_clears == 1, "over a game: told again and again");
	/* A menu over it, closed on a private page: not before the page is gone */
	CHECK(frame(true, "menu over a game"), "menu over a game: held back");
	CHECK(!private_away(), "a secret is on the panel and the capture is told to look");
	frame(false, "menu closing");
	CHECK(!private_away(), "a secret may be on the panel and the capture is told to look");
	for (i = 0; i < 4 && private_wants_frame(); i++) frame(false, "menu closed");
	CHECK(private_away(), "the menu closed and the game stays hidden");
	seen("menu closed");
	CHECK(!g_hidden, "the menu closed and the capture stays hidden");
	/* The same with the menu's second frame, then its third, not seen to
	 * land: gm_resume's loop (src/ingame_screen.c) ends there, and no frame
	 * comes from here any more. Hidden while the page may be on the panel,
	 * and until the game's own frame is, which ends it. */
	for (late = 1; late <= 2; late++) {
		CHECK(frame(true, "late"), "late %d: held back", late);
		seen("late");
		for (i = 0; i < 2 || (i < 6 && private_wants_frame()); i++) {
			g_lands = i != late;
			frame(false, "late");
		}
		g_lands = true;
		CHECK(i == late + 1 || i == 2, "late %d: %d frames went up", late, i);
		CHECK(!private_away(), "late %d: told to look before the game has the panel", late);
		game();
		private_covered();
		CHECK(private_away(), "late %d: the rest of the game stays hidden", late);
		seen("late");
		CHECK(!g_hidden, "late %d: the capture stays hidden", late);
	}
	/* A game's first frame does not outlast the next page over it */
	CHECK(frame(true, "over it again"), "over it again: held back");
	CHECK(!private_away(), "a page over the game again and the capture is told to look");
	seen("over it again");
	/* A game begun from a private page, and the capture begins in it: that
	 * page is not on the panel */
	stop();
	frame(true, "from a page");
	game();
	private_covered();
	CHECK(start(), "a capture over a game from a page did not take it");
	CHECK(private_away(), "a game begun from a private page stays hidden");
	stop();
	/* A picture taken of a frame asks before the frame goes up */
	CHECK(!private_marked(), "a plain frame's picture is a secret");
	private_mark();
	CHECK(private_marked(), "a private frame's picture is none");
	private_may_show();
	CHECK(!private_marked(), "the mark outlasts its frame");

	CHECK(start(), "a capture after those did not take it");
	frame(true, "last before a capture");
	stop();
	CHECK(start(), "a capture over a secret did not take it");
	CHECK(!private_away(), "a secret from before the capture is on the panel and it is told to look");
	stop();

	/* The menu over a port, which joins a capture that portkeys said may
	 * look, and one too busy to take it in time: no secret goes up before
	 * the capture knows of the menu, and it is asked for only once */
	t = ms_now();
	start_as(true);
	CHECK(ms_now() - t < CAPSAY_WAIT_MS * 4, "busy: joining waited %ld ms", ms_now() - t);
	t = ms_now();
	for (i = 0; i < 20; i++) CHECK(!frame(true, "busy"), "busy: a secret goes up and the capture looks");
	CHECK(ms_now() - t < CAPSAY_WAIT_MS, "busy: every frame waits");
	CHECK(frame(false, "busy, plain"), "busy: a plain frame is held back");
	g_met = 1;
	settle();
	CHECK(private_on(), "busy: the menu is not known to it once it looked");
	CHECK(frame(true, "met"), "met: a secret is held back from a capture that hides");
	seen("met");
	for (i = 0; i < 5; i++) frame(false, "met, plain");
	settle();
	CHECK(!g_hidden, "met: hidden for good");
	stop();

	/* No opt-in can open a blocked app, even with a sensitive menu on top. */
	CHECK(start(), "blocked app: no capture");
	for (i = 0; i < 5; i++) frame(false, "before blocked app");
	private_block();
	private_mark();
	CHECK(private_may_show() && g_blocked, "app block must win over a later mark");
	swap(true);
	private_shown(landed);
	for (i = 0; i < 2; i++) {
		frame(true, "leaving blocked app");
		settle();
		CHECK(g_blocked, "blocked app still on the panel");
	}
	for (i = 0; i < 4; i++) frame(true, "sensitive menu");
	settle();
	CHECK(!g_blocked && g_hidden, "only a sensitive menu remains");
	stop();
	lives();
	door();
	door_sensitive();
	door_live();

	/* The socket of a capture that crashed is none: a page goes up at once */
	{
		struct sockaddr_un a = { .sun_family = AF_UNIX };
		static char at[64];
		const int left = socket(AF_UNIX, CAP_SOCK_KIND, 0);
		int p[2];

		snprintf(at, sizeof at, "/tmp/zyperos-gate-left-%d.sock", (int)getpid());
		snprintf(a.sun_path, sizeof a.sun_path, "%s", at);
		CHECK(bind(left, (struct sockaddr *)&a, sizeof a) == 0 && listen(left, 1) == 0, "left: no socket");
		close(left);
		capsay_at(at);
		t = ms_now();
		for (i = 0; i < 100; i++) CHECK(!private_begin("check") && frame(true, "left"), "left: a page waits for one that is gone");
		CHECK(ms_now() - t < 50 && !private_held(), "left: 100 frames took %ld ms", ms_now() - t);
		/* One that is there and hangs up (its table is full): the page
		 * waits, a plain frame does not, and it is asked for again */
		for (i = 0; i < 3; i++) {
			CHECK(socketpair(AF_UNIX, CAP_SOCK_KIND, 0, p) == 0, "full: no pair");
			close(p[1]);
			CHECK(!private_begin_on(p[0], "check"), "full: joined");
			CHECK(!frame(true, "full") && private_held() && private_wants_frame(), "full: a secret goes up");
		}
		CHECK(frame(false, "full") && !private_held(), "full: a plain frame is held back");
		/* Gone at the next asking: nothing waits */
		CHECK(!frame(true, "full"), "full: a secret goes up");
		private_begin("check");
		CHECK(frame(true, "full, gone") && !private_held(), "full: the page waits for one that is gone");
		/* It never takes anyone: PRIVATE_WAIT_MS in all, however often asked */
		t = ms_now();
		do {
			if (socketpair(AF_UNIX, CAP_SOCK_KIND, 0, p) == 0) {
				close(p[1]);
				private_begin_on(p[0], "check");
			}
			private_on();
			next_frame();
		} while (!frame(true, "full for good") && ms_now() - t < PRIVATE_WAIT_MS * 3);
		t = ms_now() - t;
		CHECK(t >= PRIVATE_WAIT_MS && t < PRIVATE_WAIT_MS + 400 && private_gave_up(), "full: the page stands after %ld ms", t);
		private_begin("check");
		CHECK(!private_gave_up(), "full: one that is gone stays given up");
		unlink(at);
	}

	/* One that hangs: the page waits for PRIVATE_WAIT_MS and no longer, it
	 * is not waited for again, and all is as before once it answers */
	CHECK(start(), "a capture that will hang did not take it");
	for (i = 0; i < 5; i++) frame(false, "hangs");
	settle();
	CHECK(!private_gave_up(), "hangs: given up while it answers");
	g_answers = 0;
	t = ms_now();
	while (ms_now() - t < PRIVATE_WAIT_MS * 3 && !frame(true, "hangs")) {
		private_on();
		next_frame();
	}
	t = ms_now() - t;
	CHECK(t >= PRIVATE_WAIT_MS && t < PRIVATE_WAIT_MS + 400, "hangs: the page stands after %ld ms", t);
	CHECK(private_gave_up() && !private_on(), "hangs: it is not given up");
	g_answers = 1;
	pthread_join(g_th, NULL);
	close(g_end);
	/* Asked again while it still hangs: not joined, and the page stands */
	CHECK(!start_as(true), "hangs still: joined");
	CHECK(frame(true, "hangs still") && private_gave_up(), "hangs still: the page is held back again");
	g_met = 1;
	pthread_join(g_th, NULL);
	close(g_end);
	CHECK(start(), "it answers again and is not joined");
	CHECK(!private_gave_up(), "it answers again and stays given up");
	stop();
	/* It answers a page that waits, and nobody looks for more than a
	 * second: the launcher works on something, or a game has the panel.
	 * It has answered, and is not given up */
	for (late = 0; late < 2; late++) {
		CHECK(start(), "a capture that answers late did not take it");
		for (i = 0; i < 5; i++) frame(false, "answers late");
		settle();
		private_on();
		g_answers = 0;
		CHECK(!frame(true, "answers late"), "answers late: a secret goes up");
		if (late) { game(); private_covered(); }
		CHECK(late ? !private_held() : private_held(), "answers late %d: the wait is not what it is", late);
		g_answers = 1;
		settle();
		nanosleep(&(struct timespec){ 1, 100 * 1000000L }, NULL);
		CHECK(private_on() && !private_gave_up(), "answers late %d: it answered and is given up", late);
		stop();
	}
	/* Leaving a page is no waiting: the clock begins at the next one */
	CHECK(start(), "a capture after the one that hung did not take it");
	for (i = 0; i < 5; i++) frame(false, "leaves");
	g_answers = 0;
	frame(true, "leaves");
	frame(false, "leaves");
	nanosleep(&(struct timespec){ 1, 100 * 1000000L }, NULL);
	CHECK(!frame(true, "the next page") && private_on(), "the next page is counted from the one before");
	g_answers = 1;
	stop();

	/* And with a secret on its way: nothing captures, and it goes up */
	CHECK(start(), "the third capture did not take it");
	for (i = 0; i < 5; i++) frame(false, "third");
	settle();
	die();
	private_mark();
	CHECK(private_may_show(), "the capture died and the secret is held back");
	CHECK(!private_on(), "the capture died and nobody noticed");

	if (bad) return 1;
	printf("  ok private-gate: no recording costs nothing; a name marks the text it is in; a secret goes up once the capture is hidden and is gone when it looks; "
	       "no answer and no welcome show no secret, and one that hangs holds a page for 1000 ms\n");
	return 0;
}
