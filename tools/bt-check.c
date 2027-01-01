/* Bluetooth: the parts that take input from the air.
 *
 * A device name is arbitrary bytes chosen by whoever owns the headset, it
 * arrives over the radio, and this process is root. Nothing here ever hands a
 * name to a command - but an ADDRESS is handed to bluetoothctl, so the
 * validator that decides what counts as one is the boundary, and it is checked
 * rather than trusted.
 *
 * The PCM naming is checked because it has a SECOND implementation, in
 * launch.sh, which runs at boot before this binary exists. The two must agree
 * exactly or a headset gets a PCM under one name and is looked for under
 * another.
 *
 * And that nothing of it waits on the launcher's loop: the jobs (btjob.h) and
 * the looks (btlook.h), with a stand-in for the work that is slow, fails or
 * dies. A slow one is held by a file the check makes, not by a time, so a
 * call that waited for it would never come back and the alarm ends the check.
 * This same program is started for each job, as the launcher is.
 *
 * Links src/bt.c and NOT SDL.
 */
#include "../src/bt.h"
#include "../src/btcontrol.h"
#include "../src/bt_menu.h"
#include "../src/btjob.h"
#include "../src/btlook.h"
#include "../src/spawnread.h"
#include "legend.h"   /* legend_form: DESIGN.md 11.4's one form */
#include "../src/private.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <signal.h>
#include <limits.h>
#include <time.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails;
static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static void addresses(void)
{
	printf("what counts as an address:\n");
	ck(bt_mac_valid("AA:BB:CC:DD:EE:FF"), "upper case");
	ck(bt_mac_valid("a0:b1:c2:d3:e4:f5"), "lower case");
	ck(bt_mac_valid("00:00:00:00:00:00"), "all zeroes");

	ck(!bt_mac_valid(NULL), "nothing");
	ck(!bt_mac_valid(""), "empty");
	ck(!bt_mac_valid("AA:BB:CC:DD:EE"), "too short");
	ck(!bt_mac_valid("AA:BB:CC:DD:EE:FF:"), "too long");
	ck(!bt_mac_valid("AA:BB:CC:DD:EE:GG"), "not hex");
	ck(!bt_mac_valid("AA-BB-CC-DD-EE-FF"), "wrong separator");
	ck(!bt_mac_valid("AABBCCDDEEFF"), "no separators");

	/* The reason this function exists. An address is the one value that goes
	 * back out as an argument, and execv means these could never have been a
	 * shell injection - but a value that is not an address has no business
	 * reaching bluetoothctl at all, whatever the transport. */
	ck(!bt_mac_valid("AA:BB:CC:DD:EE:FF; rm -rf /"), "a command after one");
	ck(!bt_mac_valid("$(reboot)"), "a substitution");
	ck(!bt_mac_valid("../../etc/passwd"), "a path");
}

static void device_lines(void)
{
	bt_device d[8];
	int n;

	printf("reading what bluetoothctl prints:\n");
	n = bt_parse_devices(
		"Device AA:BB:CC:DD:EE:FF Shokz OpenRun Pro\n"
		"Device 11:22:33:44:55:66 JBL Go\n", d, 8);
	ck(n == 2, "two devices");
	ck(!strcmp(d[0].mac, "AA:BB:CC:DD:EE:FF"), "the first address");
	ck(!strcmp(d[0].name, "Shokz OpenRun Pro"), "a name with spaces survives whole");
	ck(!strcmp(d[1].name, "JBL Go"), "and the second");

	printf("and what it does not:\n");
	n = bt_parse_devices("", d, 8);
	ck(n == 0, "nothing at all");
	n = bt_parse_devices("Agent registered\n[bluetooth]# \n", d, 8);
	ck(n == 0, "chatter that is not a device line");
	n = bt_parse_devices("Device NOTAMAC Something\n", d, 8);
	ck(n == 0, "a line whose address is not one");
	/* A scan in an ordinary room finds a dozen BLE beacons and somebody's
	 * phone, and BlueZ prints an address for everything it cannot name. Those
	 * filled the list with rows nobody could identify, so they are skipped -
	 * a bonded one is added back by bt_merge whatever it is called. */
	n = bt_parse_devices("Device AA:BB:CC:DD:EE:FF\n", d, 8);
	ck(n == 0, "a device with no name at all is skipped");
	n = bt_parse_devices("Device AA:BB:CC:DD:EE:FF AA-BB-CC-DD-EE-FF\n", d, 8);
	ck(n == 0, "and so is one BlueZ named after its own address");
	n = bt_parse_devices("Device aa:bb:cc:dd:ee:ff AA-BB-CC-DD-EE-FF\n", d, 8);
	ck(n == 0, "whatever the case");
	n = bt_parse_devices("Device AA:BB:CC:DD:EE:FF AA-BB-CC-DD-EE-FF Speaker\n", d, 8);
	ck(n == 1, "but an address FOLLOWED by a name is a name");

	/* A name is never handed to a command, so the only requirement is that a
	 * hostile one is carried as data and does not break the parse. */
	n = bt_parse_devices("Device AA:BB:CC:DD:EE:FF ; rm -rf / #\n", d, 8);
	ck(n == 1 && !strcmp(d[0].name, "; rm -rf / #"),
	   "a name that looks like a command is just a name");

	printf("the bound is respected:\n");
	n = bt_parse_devices(
		"Device 00:00:00:00:00:01 a\nDevice 00:00:00:00:00:02 b\n"
		"Device 00:00:00:00:00:03 c\n", d, 2);
	ck(n == 2, "it stops at max rather than writing past it");
}

/* Connection state is a property of the DEVICE, not of where the cursor is.
 * The version before this asked only about the selected row, so moving the
 * cursor up to the toggle made the headset go back to reading "paired". */
static void connections(void)
{
	bt_device d[3] = {
		{ "A8:F5:E1:4A:93:71", "Shokz", true, false },
		{ "11:22:33:44:55:66", "JBL",   true, false },
		{ "AA:BB:CC:DD:EE:FF", "Other", false, true },   /* stale, must clear */
	};
	const char *real =
		"Connections:\n"
		"\t> ACL A8:F5:E1:4A:93:71 handle 128 state 1 lm MASTER AUTH ENCRYPT \n";

	printf("who is connected, from one call for all of them:\n");
	ck(bt_mark_connected(real, d, 3) == 1, "one of three");
	ck(d[0].connected, "the one hcitool listed");
	ck(!d[1].connected, "not the one it did not");
	ck(!d[2].connected, "and a stale flag is cleared rather than left standing");

	ck(bt_mark_connected("Connections:\n", d, 3) == 0, "nothing connected");
	ck(!d[0].connected, "clears the previous answer too");

	/* Case differs between hcitool and the bond directory names. */
	ck(bt_mark_connected("\t> ACL a8:f5:e1:4a:93:71 handle 1 state 1\n", d, 3) == 1,
	   "lower case matches an upper case bond");

	/* A SCO link is the microphone channel and says nothing about audio out. */
	ck(bt_mark_connected("\t> SCO A8:F5:E1:4A:93:71 handle 5 state 1\n", d, 3) == 0,
	   "a SCO link is not an audio connection");

	/* A link being SET UP is listed too, and says state 5 with no AUTH or
	 * ENCRYPT. Anything that only looks for the address calls that connected;
	 * the device did exactly that while the headset was still held by a
	 * phone, and bluetoothctl said Connected: no at the same moment. */
	ck(bt_mark_connected(
	       "\t< ACL A8:F5:E1:4A:93:71 handle 0 state 5 lm MASTER \n", d, 3) == 0,
	   "a half-open link is not a connection");
	ck(bt_mark_connected(
	       "\t> ACL A8:F5:E1:4A:93:71 handle 128 state 1 lm MASTER AUTH ENCRYPT \n",
	       d, 3) == 1, "but an established one is");

	ck(bt_mark_connected("", d, 3) == 0, "empty output");
	ck(bt_mark_connected(NULL, d, 3) == 0, "no output at all");
}

static void labels(void)
{
	bt_device d = { "AA:BB:CC:DD:EE:FF", "Shokz", false, false };
	char v[32];

	printf("what the right-hand column says:\n");
	bt_label(&d, v, sizeof v);
	ck(!strcmp(v, "In range"), "seen but not paired");
	d.bonded = true;
	bt_label(&d, v, sizeof v);
	ck(!strcmp(v, "Paired"), "paired but not connected");

	/* Connected has to outrank paired. A successful connect that redraws the
	 * list saying what it already said gives no sign anything happened, which
	 * is a mistake wifi_label made and this one is not repeating. */
	d.connected = true;
	bt_label(&d, v, sizeof v);
	ck(!strcmp(v, "Connected"), "connected outranks paired");

	bt_label(NULL, v, sizeof v);
	ck(v[0] == '\0', "nothing at all says nothing");
}

/* The rows themselves. This is why bt_menu.c exists as its own SDL-free file:
 * the first version of this screen built its rows inside main.c, where nothing
 * could reach them. A build function has to be callable with no renderer and
 * no device. */
static void rows_are_shaped_like_the_others(void)
{
	bt_ui u = { 0 };
	menu_row r[16];
	int n;

	printf("the row layout, which follows the Wi-Fi screen:\n");
	u.state = BT_READY;
	u.n = 2;
	snprintf(u.dev[0].name, BT_NAME_MAX, "Shokz");
	snprintf(u.dev[1].name, BT_NAME_MAX, "JBL");
	u.dev[0].bonded = true;
	u.cursor = 0;

	n = bt_menu_build(&u, r, 16, 7);
	ck(n == 5, "toggle, two devices, a rule and a note");
	ck(!strcmp(r[0].label, "Bluetooth") && !strcmp(r[0].value, "On"),
	   "the toggle leads, the way Wi-Fi's does");
	ck(!strcmp(private_plain(r[1].label), "Shokz") && r[1].label != private_plain(r[1].label), "then the devices");

	/* A footer says something about the list rather than offering anything,
	 * so it sits under a rule - the same reason the key legend does. */
	ck(r[n - 2].label == NULL && r[n - 2].value == NULL, "a rule before the footer");
	ck(ROW_IS_NOTE(r[n - 1]), "and the footer is a note, not a row");

	printf("every row that can be chosen is live:\n");
	/* `live` is selectable, not selected - passing the cursor here drew every
	 * other row quiet and highlighted none of them, on both new screens. */
	ck(r[1].live && r[2].live, "both devices, not just the one under the cursor");

	printf("the footer follows the cursor:\n");
	u.cursor = -1;
	/* "turn off", not "turn Bluetooth off" - the heading and the row it sits
	 * under both say Bluetooth, so the footer repeating it is noise. */
	ck(!strcmp(legend_text(bt_menu_footer(&u)), "A: Turn Off   Y: Search"),
	   "on the toggle it offers the toggle, without repeating the word");
	u.cursor = 0;
	ck(!strcmp(legend_text(bt_menu_footer(&u)), "A: Connect   Y: Search   X: Details"),
	   "on a bonded device, connect and forget");
	u.cursor = 1;
	ck(!strcmp(legend_text(bt_menu_footer(&u)), "A: Pair   Y: Search"),
	   "on one merely in range, pair and nothing to forget");
	u.dev[1].connected = true;
	ck(strstr(legend_text(bt_menu_footer(&u)), "A: Disconnect") != NULL,
	   "and connected offers disconnect");

	u.busy = "Connecting...";
	ck(!strcmp(legend_text(bt_menu_footer(&u)), "Connecting..."),
	   "a job at work says so, and offers no button");
	u.busy = NULL;
	snprintf(u.note, sizeof u.note, "Forgotten");
	ck(!strcmp(legend_text(bt_menu_footer(&u)), "Forgotten"),
	   "a message about what just happened takes the same slot");
	u.note[0] = '\0';

	printf("the list is bounded:\n");
	u.n = BT_MAX;
	n = bt_menu_build(&u, r, 16, 7);
	ck(n <= 16, "it never writes past the array it was given");
	ck(ROW_IS_NOTE(r[n - 1]), "and the footer still lands");

	u.state = BT_POWERED_OFF;
	u.n = 0;
	n = bt_menu_build(&u, r, 16, 7);
	ck(!strcmp(r[0].value, "Off"), "the toggle says Off");
	ck(!strcmp(legend_text(bt_menu_footer(&u)), "A: Turn On"),
	   "and the footer says how to fix it");
}

/* The list is read again every two seconds while a search adds to it, and it
 * can be longer than its window: the cursor stays on its device, and the row
 * marked is the device A and X act on */
static void the_cursor_stays_on_its_device(void)
{
	bt_ui u = { 0 };
	bt_device a[BT_MAX] = { 0 }, b[BT_MAX] = { 0 };
	menu_row r[16];
	bool same = true;
	int sel, at, i;

	printf("a list read again under the cursor:\n");
	for (i = 0; i < 12; i++) {
		snprintf(a[i].mac, BT_MAC_MAX, "02:00:00:00:00:%02X", i);
		snprintf(a[i].name, BT_NAME_MAX, "Pad %d", i);
	}
	u.state = BT_READY;
	ck(bt_menu_list(&u, a, 2, 0) == 0 && u.n == 2, "the toggle stays the toggle");
	b[0] = a[5];
	b[1] = a[0];
	b[2] = a[1];
	sel = bt_menu_list(&u, b, 3, 2);
	ck(sel == 3 && !strcmp(u.dev[sel - 1].name, "Pad 1"), "a device found above it: the cursor goes with its own");
	sel = bt_menu_list(&u, a, 2, sel);
	ck(sel == 2 && !strcmp(u.dev[sel - 1].name, "Pad 1"), "and back as that one goes");
	b[0] = a[0];
	b[1] = a[7];
	ck(bt_menu_list(&u, b, 2, 2) == 2, "its own gone: the cursor keeps its place");
	bt_menu_list(&u, a, 1, 2);
	ck(bt_menu_place(&u, 2, 7) == 1 && u.cursor == 0, "and the last one's where the list is shorter");

	bt_menu_list(&u, a, 12, 0);
	for (sel = 0; sel <= 12; sel++) {
		at = bt_menu_place(&u, sel, 7);
		bt_menu_build(&u, r, 16, 7);
		if (u.cursor != sel - 1 || at > 7 || strcmp(private_plain(r[at].label), sel ? a[sel - 1].name : "Bluetooth")) same = false;
	}
	for (sel = 12; sel >= 0; sel--) {
		at = bt_menu_place(&u, sel, 7);
		bt_menu_build(&u, r, 16, 7);
		if (u.cursor != sel - 1 || at > 7 || strcmp(private_plain(r[at].label), sel ? a[sel - 1].name : "Bluetooth")) same = false;
	}
	ck(same, "twelve devices, down and up: the row marked is the one acted on");
}

/* Every footer the screen can show that names a button is a key legend in
 * DESIGN.md 11.4's one form, as the Wi-Fi screen's and MENU > Controls' are:
 * three spaces between the pairs, a word with a capital first, and a button by the name
 * the Controls pages give it. "Searching..." names none and is progress, and
 * a note about what just happened is a message (main.c's "On" and "Off"
 * among them), so neither is held to it. */
static void footers_are_legends(void)
{
	bt_ui u = { 0 };
	const char *f[12];
	char msg[160];
	int n = 0, i, legends = 0;

	printf("every footer that names a button is a key legend:\n");
	u.state = BT_NO_ADAPTER;
	f[n++] = bt_menu_footer(&u);
	u.state = BT_POWERED_OFF;
	f[n++] = bt_menu_footer(&u);
	u.state = BT_READY;
	u.scanning = true;
	f[n++] = bt_menu_footer(&u);
	u.scanning = false;
	f[n++] = bt_menu_footer(&u);                 /* nothing in range */
	u.n = 2;
	snprintf(u.dev[0].name, BT_NAME_MAX, "Shokz");
	snprintf(u.dev[1].name, BT_NAME_MAX, "JBL");
	u.cursor = -1;
	f[n++] = bt_menu_footer(&u);                 /* on the toggle */
	u.cursor = 2;
	f[n++] = bt_menu_footer(&u);                 /* past the list */
	u.cursor = 0;
	f[n++] = bt_menu_footer(&u);                 /* merely in range */
	u.dev[0].bonded = true;
	f[n++] = bt_menu_footer(&u);
	u.dev[0].connected = true;
	f[n++] = bt_menu_footer(&u);
	for (i = 0; i < n; i++) {
		if (!strstr(legend_text(f[i]), ": ")) continue;
		legends++;
		snprintf(msg, sizeof msg, "\"%s\" is not a legend", legend_text(f[i]));
		ck(legend_form(f[i]), msg);
	}
	ck(legends == n - 1, "every footer but the one that says it is searching names a button");
}

/* The sweep DELETES FILES, so it is checked against a tree built here rather
 * than trusted against the real one. That is why bt_sweep_cache takes a root
 * at all. The tree is this run's own (mkdtemp), so two runs at once never
 * sweep each other's. */
#define ADAPTER "/22:22:4A:65:48:D7"

static char sweeproot[64];

/* sweeproot + rel, in one of two buffers: enough for any one call here */
static const char *at(const char *rel)
{
	static char buf[2][256];
	static int k;

	k ^= 1;
	snprintf(buf[k], sizeof buf[k], "%s%s", sweeproot, rel);
	return buf[k];
}

static void mk(const char *path) { mkdir(path, 0755); }
static void touch(const char *path)
{
	FILE *f = fopen(path, "w");
	if (f) { fputs("[General]\nName=x\n", f); fclose(f); }
}
static bool there(const char *path) { return access(path, F_OK) == 0; }

static void sweep(void)
{
	char cmd[96];

	printf("scanning leaves a cache entry for everything in range:\n");

	snprintf(sweeproot, sizeof sweeproot, "/tmp/zyperos-bt-sweep-XXXXXX");
	if (!mkdtemp(sweeproot)) { ck(false, "a scratch tree for the sweep"); return; }
	mk(at(ADAPTER)); mk(at(ADAPTER "/cache"));
	/* One bonded device, two that a scan merely saw. */
	mk(at(ADAPTER "/A8:F5:E1:4A:93:71"));
	touch(at(ADAPTER "/A8:F5:E1:4A:93:71/info"));
	touch(at(ADAPTER "/cache/A8:F5:E1:4A:93:71"));
	touch(at(ADAPTER "/cache/78:E3:6D:82:98:02"));
	touch(at(ADAPTER "/cache/11:22:33:44:55:66"));
	touch(at(ADAPTER "/settings"));             /* not an address; leave alone */

	ck(bt_sweep_cache(sweeproot) == 2, "the two nobody paired with go");
	ck(there(at(ADAPTER "/cache/A8:F5:E1:4A:93:71")),
	   "the bonded one keeps its cache - that is the cache doing its job");
	ck(!there(at(ADAPTER "/cache/78:E3:6D:82:98:02")), "the first scan leftover is gone");
	ck(!there(at(ADAPTER "/cache/11:22:33:44:55:66")), "and the second");
	ck(there(at(ADAPTER "/A8:F5:E1:4A:93:71/info")), "the bond itself is untouched");
	ck(there(at(ADAPTER "/settings")), "and a file that is not an address is left alone");

	ck(bt_sweep_cache(sweeproot) == 0, "running it again removes nothing");
	ck(bt_sweep_cache(at("/nosuchdir")) == 0, "no bonds root is not a crash");

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", sweeproot);
	system(cmd);
}

/* The headsets the player let go (bt_hold_edit, bt_held): a scratch file,
 * never /tmp/zyperos_bthold itself. In any case, kept once, the others
 * kept as they were, the file gone when empty, and no line that is not an
 * address ever written or taken. */
static void hold(void)
{
	char path[64];
	FILE *f;
	int fd;

	printf("headsets let go:\n");
	snprintf(path, sizeof path, "/tmp/zyperos-bt-hold-XXXXXX");
	if ((fd = mkstemp(path)) < 0) { ck(false, "a scratch file for the hold"); return; }
	close(fd);
	unlink(path);
	ck(!bt_held(path, "AA:BB:CC:DD:EE:FF"), "nothing held with no file");
	ck(bt_hold_edit(path, "AA:BB:CC:DD:EE:FF", true), "one let go");
	ck(bt_held(path, "aa:bb:cc:dd:ee:ff"), "held, in any case");
	ck(bt_hold_edit(path, "aa:bb:cc:dd:ee:ff", true), "the same again");
	ck(bt_hold_edit(path, "11:22:33:44:55:66", true), "a second let go");
	{
		char line[64];
		int lines = 0;

		if ((f = fopen(path, "r"))) {
			while (fgets(line, sizeof line, f)) lines++;
			fclose(f);
		}
		ck(lines == 2, "each held once");
	}
	ck(!bt_hold_edit(path, "AA:BB:CC:DD:EE:FF; reboot", true), "not an address, refused");
	ck(!bt_held(path, "AA:BB:CC:DD:EE:FF; reboot"), "not an address, never held");
	ck(bt_hold_edit(path, "AA:BB:CC:DD:EE:FF", false), "connected again");
	ck(!bt_held(path, "AA:BB:CC:DD:EE:FF"), "no longer held");
	ck(bt_held(path, "11:22:33:44:55:66"), "the other still held");
	ck(bt_hold_edit(path, "11:22:33:44:55:66", false), "the other forgotten");
	ck(access(path, F_OK) != 0, "the file gone when nothing is held");
	ck(bt_hold_edit(path, "11:22:33:44:55:66", false), "taking out of no file is fine");
}

/* ---- the jobs and the looks ---- */

static char jobroot[64], self[PATH_MAX];

static const char *in_job(const char *rel)
{
	static char buf[4][256];
	static int k;

	k = (k + 1) % 4;
	snprintf(buf[k], sizeof buf[k], "%s/%s", jobroot, rel);
	return buf[k];
}

static void nap(void)
{
	struct timespec t = { 0, 2000000 };

	nanosleep(&t, NULL);
}

/* The work's stand-in, in the job's own process: `root` is the check's
 * folder, `userdata` how it goes */
static bt_err fake_work(btjob_kind kind, const char *mac, const char *root, const char *how,
                        void (*connecting)(void), int *count)
{
	char gate[256];

	(void)mac;
	if (kind == BTJOB_PAIR) connecting();
	if (!strcmp(how, "slow")) {
		snprintf(gate, sizeof gate, "%s/gate", root);
		while (access(gate, F_OK) != 0) nap();
	}
	if (!strcmp(how, "die")) raise(SIGKILL);
	if (!strcmp(how, "gone")) { kill(getppid(), SIGKILL); raise(SIGKILL); }
	if (!strcmp(how, "hang")) {
		/* A step that never ends, with a program it started beside it, whose
		 * number it leaves */
		pid_t beside = fork();
		FILE *f;

		if (beside == 0) for (;;) pause();
		snprintf(gate, sizeof gate, "%s/beside", root);
		if ((f = fopen(gate, "w"))) { fprintf(f, "%ld\n", (long)beside); fclose(f); }
		for (;;) pause();
	}
	if (!strcmp(how, "fail")) return kind == BTJOB_ON ? BT_NOT_UP : BT_NO_CONNECT;
	if (kind == BTJOB_ON) {
		snprintf(gate, sizeof gate, "%s/hci0", root);
		mkdir(gate, 0755);
	}
	if (kind == BTJOB_OTHERS) *count = 2;
	return BT_OK;
}

/* A kind's longest: a second for the one that hangs here */
static int fake_limit(btjob_kind kind) { return kind == BTJOB_FORGET ? 1 : 100; }

/* Looked at until it ends, as frames do; the alarm bounds it */
static btjob job_end(void)
{
	btjob j;

	while ((j = btjob_look()).running) nap();
	return j;
}

/* A process that is gone, or only not reaped yet */
static bool ended(long pid)
{
	char cmd[64];

	if (kill((pid_t)pid, 0) != 0) return true;
	snprintf(cmd, sizeof cmd, "ps -o stat= -p %ld | grep -q Z", pid);
	return system(cmd) == 0;
}

static void jobs(void)
{
	const char *mac = "AA:BB:CC:DD:EE:FF", *why;
	btjob j;
	long id;

	printf("Bluetooth's work, off the loop:\n");
	btjob_paths(in_job("job"), self, in_job("hci0"), in_job("lock"));
	ck(bt_turn_now(&why) == BT_TURN_OFF && !why, "no adapter and no job is off");

	ck(btjob_start(BTJOB_ON, NULL, jobroot, "slow"), "a slow start is begun");
	ck(btjob_look().running, "and still runs when the start has returned");
	ck(bt_turn_now(NULL) == BT_TURN_UP, "its state is turning on");
	ck(!btjob_start(BTJOB_OFF, NULL, jobroot, ""), "a second job is refused meanwhile");
	id = btjob_look().id;
	/* A launcher started again in the middle knows nothing but the file,
	 * which the job writes first of all */
	while (access(in_job("job"), F_OK) != 0) nap();
	btjob_paths(NULL, NULL, NULL, NULL);
	ck(btjob_look().running && btjob_look().id == id, "a new launcher finds the job at work");
	ck(bt_turn_now(NULL) == BT_TURN_UP, "with the same state");
	touch(in_job("gate"));
	j = job_end();
	ck(j.err == BT_OK && j.id == id, "it ends well");
	ck(bt_turn_now(NULL) == BT_TURN_ON, "and the state is on, by the adapter");
	unlink(in_job("gate"));

	ck(btjob_start(BTJOB_OFF, NULL, jobroot, "slow"), "a slow stop");
	ck(bt_turn_now(NULL) == BT_TURN_DOWN, "is turning off, with the adapter still there");
	touch(in_job("gate"));
	job_end();
	rmdir(in_job("hci0"));
	ck(bt_turn_now(NULL) == BT_TURN_OFF, "then off");

	printf("a start that fails, and one that dies:\n");
	ck(btjob_start(BTJOB_ON, NULL, jobroot, "fail"), "a start that fails is begun");
	j = job_end();
	ck(j.err == BT_NOT_UP, "it says why");
	ck(bt_turn_now(&why) == BT_TURN_FAILED && why && !strcmp(why, "Bluetooth did not come up"),
	   "the state is failed, with its line");
	ck(btjob_start(BTJOB_ON, NULL, jobroot, "die"), "one that dies can follow it at once");
	j = job_end();
	ck(j.err == BT_DIED, "work that dies with nothing said is seen");
	ck(bt_turn_now(&why) == BT_TURN_FAILED && why && !strcmp(why, "Bluetooth did not come up"),
	   "and is a start that failed, with the same line");
	ck(btjob_start(BTJOB_ON, NULL, jobroot, "gone"), "and a job that is killed whole");
	j = job_end();
	ck(j.err == BT_DIED, "is seen by its process being gone");
	btjob_paths(NULL, NULL, NULL, NULL);
	ck(!btjob_look().running && btjob_look().err == BT_DIED,
	   "and a new launcher does not find it running");

	printf("a failure is told once, wherever the player was:\n");
	ck(bt_turn_now(&why) == BT_TURN_FAILED && why, "a new launcher still has it to tell");
	btjob_told();
	ck(bt_turn_now(&why) == BT_TURN_OFF && !why, "shown, it is off");
	btjob_paths(NULL, NULL, NULL, NULL);
	ck(bt_turn_now(NULL) == BT_TURN_OFF, "and a new launcher does not tell it again");
	mkdir(in_job("hci0"), 0755);
	ck(btjob_start(BTJOB_OFF, NULL, jobroot, "die"), "an Off that fails");
	job_end();
	ck(bt_turn_now(&why) == BT_TURN_FAILED && why && !strcmp(why, "Bluetooth did not turn off"),
	   "has a line too, with the adapter still there");
	btjob_told();
	ck(bt_turn_now(NULL) == BT_TURN_ON, "and shown, it is what the adapter says");
	rmdir(in_job("hci0"));

	printf("a job always ends:\n");
	ck(btjob_start(BTJOB_FORGET, mac, jobroot, "hang"), "a step that never ends");
	j = job_end();
	ck(j.err == BT_DIED && !strcmp(btjob_why(&j), "It would not unpair"),
	   "is ended by the job itself, as a failure with its line");
	{
		FILE *f = fopen(in_job("beside"), "r");
		long pid = 0;

		if (f) { if (fscanf(f, "%ld", &pid) != 1) pid = 0; fclose(f); }
		ck(pid > 0, "it had started a program");
		/* Reaped by init, or a zombie where nothing reaps: gone either way */
		while (pid > 0 && !ended(pid)) nap();
	}
	btjob_paths(NULL, "/nosuchprogram", NULL, NULL);
	ck(!btjob_start(BTJOB_ON, NULL, jobroot, ""), "a program that is not there is said");
	ck(!btjob_look().running, "and nothing runs");
	btjob_paths(NULL, self, NULL, NULL);

	printf("a headset's jobs:\n");
	ck(!btjob_start(BTJOB_PAIR, "AA:BB; reboot", jobroot, ""), "not an address, refused");
	ck(!btjob_start(BTJOB_CONNECT, NULL, jobroot, ""), "no address, refused");
	unlink(in_job("gate"));
	ck(btjob_start(BTJOB_PAIR, mac, jobroot, "slow"), "a pair");
	while (!btjob_look().connecting) nap();
	ck(btjob_look().running, "says when it has come to its connect");
	touch(in_job("gate"));
	j = job_end();
	ck(j.err == BT_OK && !strcmp(j.mac, mac), "and ends with its headset's address");
	ck(btjob_start(BTJOB_CONNECT, mac, jobroot, "fail"), "a connect that fails");
	j = job_end();
	ck(!strcmp(btjob_why(&j), "it did not connect"), "has its own line");
	ck(btjob_start(BTJOB_CONNECT, mac, jobroot, "die"), "and one that dies");
	j = job_end();
	ck(!strcmp(btjob_why(&j), "it did not connect"), "the same");
	ck(btjob_start(BTJOB_OTHERS, mac, jobroot, ""), "the others let go");
	ck(job_end().count == 2, "are counted");
}

/* The system's script at work with nobody of ours having asked: launch.sh's
 * start at boot. A child that holds the lock as the script does, begun `ago`
 * seconds ago, until it is killed. */
static pid_t script_runs(const char *what, long ago)
{
	char word[32];
	struct timespec t;
	int up[2];
	char c;
	pid_t pid;

#ifdef __linux__
	clock_gettime(CLOCK_BOOTTIME, &t);
#else
	clock_gettime(CLOCK_MONOTONIC, &t);
#endif
	snprintf(word, sizeof word, "%s %ld\n", what, (long)t.tv_sec - ago);
	if (pipe(up) < 0) return -1;
	pid = fork();
	if (pid == 0) {
		int fd = open(in_job("lock"), O_WRONLY | O_CREAT | O_TRUNC, 0644);

		alarm(120);
		if (fd < 0 || flock(fd, LOCK_EX) != 0 || write(fd, word, strlen(word)) < 0 ||
		    write(up[1], "x", 1) != 1) _exit(1);
		for (;;) pause();
	}
	close(up[1]);
	if (read(up[0], &c, 1) != 1) ck(false, "a stand-in that holds the lock");
	close(up[0]);
	return pid;
}

static void at_boot(void)
{
	const char *why;
	pid_t pid;
	FILE *f;

	printf("the launcher comes up while launch.sh's start still runs:\n");
	btjob_paths(in_job("bootjob"), NULL, NULL, NULL);
	rmdir(in_job("hci0"));
	ck(bt_turn_now(NULL) == BT_TURN_OFF, "no lock yet and no adapter: off");
	pid = script_runs("start", 5);
	ck(bt_turn_now(NULL) == BT_TURN_UP, "the script's start is turning on, with no job of ours");
	mkdir(in_job("hci0"), 0755);
	ck(bt_turn_now(NULL) == BT_TURN_UP, "still, with the adapter there and the rest not");
	kill(pid, SIGKILL);
	waitpid(pid, NULL, 0);
	ck(bt_turn_now(NULL) == BT_TURN_ON, "a script that is gone holds nothing: on, by the adapter");
	pid = script_runs("stop", 5);
	ck(bt_turn_now(NULL) == BT_TURN_DOWN, "its stop is turning off");
	kill(pid, SIGKILL);
	waitpid(pid, NULL, 0);
	rmdir(in_job("hci0"));
	ck(bt_turn_now(NULL) == BT_TURN_OFF, "then off");

	pid = script_runs("start", BTJOB_SCRIPT_S + 5);
	ck(bt_turn_now(&why) == BT_TURN_FAILED && why && !strcmp(why, "Bluetooth did not come up"),
	   "a start past its longest is a failure, and not turning on for ever");
	btjob_told();
	ck(bt_turn_now(NULL) == BT_TURN_OFF, "told once, though it is still there");
	kill(pid, SIGKILL);
	waitpid(pid, NULL, 0);
	if ((f = fopen(in_job("lock"), "w"))) { fputs("failed\n", f); fclose(f); }
	btjob_paths(NULL, NULL, NULL, NULL);
	ck(bt_turn_now(&why) == BT_TURN_FAILED && why, "a start at boot that ended with no adapter is told");
	mkdir(in_job("hci0"), 0755);
	ck(bt_turn_now(&why) == BT_TURN_FAILED && why, "with the adapter there too");
	rmdir(in_job("hci0"));
	btjob_told();
	ck(bt_turn_now(NULL) == BT_TURN_OFF, "once");
	btjob_paths(NULL, NULL, NULL, NULL);
	ck(bt_turn_now(NULL) == BT_TURN_OFF, "and not by the next launcher");
}

/* A program of BlueZ's, as a script: `body` with the check's folder as $D */
static void script(const char *name, const char *body)
{
	FILE *f = fopen(in_job(name), "w");

	if (!f) { ck(false, "a script for the looks"); return; }
	fprintf(f, "#!/bin/sh\nD='%s'\n%s\n", jobroot, body);
	fclose(f);
	chmod(in_job(name), 0755);
}

/* Asked as frames do until an answer past `count`; every_ms 0 */
static const bt_look *look_past(unsigned count)
{
	const bt_look *l;

	while ((l = btlook_now(0, 0, true))->count == count) nap();
	return l;
}

/* A program that ended in time and is asked about after its deadline, as when
 * MENU closed in between: what it said, not a timeout. The deadline is passed
 * as it begins. */
static void asked_late(void)
{
	char *argv[] = { (char *)"/bin/sh", (char *)"-c", (char *)"echo said", NULL };
	spawn_read r = { 0 };
	siginfo_t info;
	int rc = -9;

	if (!spawn_read_begin(&r, argv, 0)) { ck(false, "a program to ask late"); return; }
	while (waitid(P_PID, (id_t)r.pid, &info, WEXITED | WNOWAIT) != 0) nap();
	ck(spawn_read_ended(&r, &rc) && rc == 0 && !strcmp(r.out, "said\n"),
	   "one that ended in time is heard, however late it is asked");
}

static void looks(void)
{
	static char ctl[256], hci[256], adapter[256];
	const bt_look *l;
	unsigned c;
	int i;

	printf("the page's looks, with nothing waited on:\n");
	asked_late();
	snprintf(ctl, sizeof ctl, "%s", in_job("bluetoothctl"));
	snprintf(hci, sizeof hci, "%s", in_job("hcitool"));
	snprintf(adapter, sizeof adapter, "%s", in_job("hci0"));
	btlook_paths(ctl, hci, adapter);
	unlink(in_job("gate"));
	script("bluetoothctl",
	       ": > $D/ran\n"
	       "while [ ! -e $D/gate ]; do sleep 0.01; done\n"
	       "case $3 in\nshow) echo 'Powered: yes' ;;\n"
	       "devices) echo 'Device AA:BB:CC:DD:EE:FF Shokz'; echo 'Device 11:22:33:44:55:66 JBL' ;;\nesac");
	script("hcitool", "echo '> ACL 11:22:33:44:55:66 handle 1 state 1 lm MASTER'");

	l = look_past(0);
	ck(l->state == BT_NO_ADAPTER && l->n == 0 && access(in_job("ran"), F_OK) != 0,
	   "no adapter: answered, and no program run");
	mkdir(adapter, 0755);
	c = l->count;
	for (i = 0; i < 20; i++) l = btlook_now(0, 0, true);
	ck(l->count == c, "a program that does not answer leaves the last answer");
	touch(in_job("gate"));
	/* Nobody on the page: tended all the same, and it starts nothing */
	for (i = 0; i < 20; i++) btlook_tend();
	l = look_past(c);
	ck(l->all && l->state == BT_READY && l->n == 2, "then both headsets");
	ck(l->n == 2 && !l->dev[0].connected && l->dev[1].connected, "and the one connected");

	c = l->count;
	unlink(in_job("gate"));
	btlook_now(0, 0, true);
	btlook_again(false);
	ck(btlook_now(0, 0, true)->n == 2, "given up, the last answer stays");
	btlook_again(true);
	ck(btlook_now(0, 0, true)->count == 0, "and with a turn there is none");
	touch(in_job("gate"));
	ck(look_past(0)->n == 2, "the next look answers");

	script("bluetoothctl", "exit 1");
	c = btlook_now(0, 0, true)->count;
	btlook_again(false);
	l = look_past(c);
	ck(l->state == BT_NO_ADAPTER && l->n == 0, "a BlueZ that fails is no adapter");
}

static void off_the_loop(const char *argv0)
{
	char cmd[96];

	snprintf(jobroot, sizeof jobroot, "/tmp/zyperos-bt-job-XXXXXX");
	if (!realpath(argv0, self) || !mkdtemp(jobroot)) { ck(false, "a scratch folder for the jobs"); return; }
	jobs();
	at_boot();
	looks();
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", jobroot);
	system(cmd);
}

/* The switch's setting: built-in Bluetooth keeps it whatever the stack says,
 * so a start that failed is tried again at the next boot; a USB adapter's is
 * kept once it has switched. Saved once either way */
static void the_setting(void)
{
	printf("the switch's setting:\n");
	ck(bt_pref_now(false, false, false), "built in: saved before the stack starts");
	ck(!bt_pref_now(false, true, true) && !bt_pref_now(false, true, false), "built in: and not again");
	ck(!bt_pref_now(true, false, false), "USB: not before the adapter switched");
	ck(bt_pref_now(true, true, true) && !bt_pref_now(true, true, false), "USB: only when it did");
}

static void volume_range(void)
{
	const int steps = BOOST_BT_STEPS;
	ck(btvol_position(0, 20, 0, steps) == 0 && btvol_position(10, 20, 0, steps) == 32 &&
	   btvol_position(20, 20, 0, steps) == 63, "Bluetooth ordinary volume: off, midpoint and ceiling");
	int last = 0;
	bool rising = true, inverse = true, guarded = true, exact = true;
	for (int rung = 1; rung <= 40; rung++) {
		int level = rung < 20 ? rung : 20, red = rung - level;
		int value = btvol_position(level, 20, red, steps);
		rising &= (value - last == 3 || value - last == 4) && (red ? value > 63 : value <= 63);
		inverse &= bt_display(value, 20) == rung;
		last = value;
	}
	for (int red = 0; red <= steps; red++) {
		int limit = btvol_position(20, 20, red, steps);
		for (int hv = 0; hv <= 127; hv++) {
			bt_control c = { .value = limit, .rejected = -1 };
			bool correct = bt_adjust(&c, 20, 20, red, hv);
			guarded &= correct == (hv > limit) && c.value <= limit;
			if (!correct) {
				int rung = bt_display(c.value, 20);
				int lvl = rung > 20 ? 20 : rung;
				bt_adjust(&c, lvl, 20, rung - lvl, -1);
				exact &= c.value == hv && (lvl == 0) == (hv == 0);
			}
		}
	}
	ck(steps == 20 && rising && last == 127 && inverse, "40 steps round trip in increments of three or four");
	ck(guarded && btvol_position(19, 20, steps, steps) <= 63 &&
	   btvol_position(20, 20, steps + 1, steps) == 63,
	   "a remote press or stale count cannot unlock red steps");
	ck(exact, "every allowed headset value survives rounding the indicator and polling again");
	bt_control c;
	bt_control_key(&c, "bt_aa_01_02_03_04_ff", BTV_NATIVE);
	ck(!strcmp(c.key, "btvolume.AA01020304FF"), "headset keys use the normalized remote address");
	bt_control_key(&c, "bt_aa_01_02_03_04_zz", BTV_NATIVE);
	ck(!c.key[0] && bt_restore(&c, 127, 3, 20) == 3 && c.value == 9,
	   "malformed addresses and an out-of-range saved level cannot restore an override");
}

int main(int argc, char *argv[])
{
	if (argc > 1 && !strcmp(argv[1], BTJOB_ARG)) {
		alarm(120);
		return btjob_main(argc, argv, fake_work, fake_limit);
	}
	setvbuf(stdout, NULL, _IOLBF, 0);   /* the last line said, if the alarm ends it */
	alarm(120);
	the_setting();
	volume_range();
	ck(btvol_route(false, NULL) == BTV_KEEP, "UART keeps its existing volume control");
	ck(btvol_route(true, NULL) == BTV_SOFTWARE && btvol_route(true, "") == BTV_SOFTWARE,
	   "older USB sink records use BlueALSA software volume");
	ck(btvol_route(true, "native\n") == BTV_NATIVE && btvol_route(true, "software\n") == BTV_SOFTWARE &&
	   btvol_route(true, "native") == BTV_SOFTWARE && btvol_route(false, "native\n") == BTV_KEEP,
	   "only a complete native capability on USB selects pass-through");
	addresses();
	device_lines();
	connections();
	labels();
	rows_are_shaped_like_the_others();
	the_cursor_stays_on_its_device();
	footers_are_legends();
	sweep();
	hold();
	off_the_loop(argv[0]);
	if (fails) { printf("\n%d FAILED\n", fails); return 1; }
	printf("\nok: addresses are validated and names are only ever data\n");
	return 0;
}
