/* Why a port closed (src/portwhy.c), on lines of real runs: most of these are
 * from players' logs and from PortMaster ports on a Pixel 2, an R36S and a
 * Smart Pro. The ones marked "form" are as the program that writes them has
 * them in its source, with no run of it in a log yet.
 *
 *     make check-portwhy
 *
 * With file names it says what it reads in each, a run at a time:
 *
 *     build-native/portwhy-check LOG... */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/portclosed.h"
#include "../src/portwhy.h"
#include "../src/i18n.h"
#include "pkdrew.h"

static int fails, count;

static const char *const NAMES[] = {
	"no cause", "library", "a bad library", "the port's library too old", "the system's library too old", "runtime",
	"a bad runtime", "program",
	"RetroArch", "PortMaster", "memory", "files", "room", "crash", "error",
};

/* What is said of a port with this in its log that ran so long */
static void after(long seconds, const char *text, portwhy_cause cause, const char *name)
{
	portwhy w = { 0 };
	portwhy_cause got;

	count++;
	portwhy_text(&w, text);
	got = portwhy_say(&w, seconds);
	if (got == cause && (!cause || !strcmp(w.name, name))) return;
	printf("  FAIL %s \"%s\", not %s \"%s\": %.120s\n", NAMES[got], w.name, NAMES[cause], name, text);
	fails++;
}

/* and of one that closed at once */
static void is(const char *text, portwhy_cause cause, const char *name)
{
	after(3, text, cause, name);
}

#define P "/mnt/SDCARD/Roms/Ports/"
#define NOFILE "No such file or directory"
#define LOADING ": error while loading shared libraries: "
#define CANNOT ": cannot open shared object file: " NOFILE
#define LACKS "./nblood" LOADING "libFLAC.so.8" CANNOT "\n"

static char dir[] = "/tmp/portwhy-check.XXXXXX";

/* `text` as the scratch folder's file `name`; its path */
static const char *put(const char *name, const char *text)
{
	static char path[256];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(f = fopen(path, "w"))) { perror(path); exit(1); }
	fputs(text, f);
	fclose(f);
	return path;
}

/* The question after a run (src/portclosed.h): launch.sh's record `ran` and
 * the log `text`, read from their files */
static long long room = 1ll << 30;   /* the card's free bytes, for asks */

static void asks(const char *what, const char *ran, const char *text, cq_id q, const char *name)
{
	char log[256], got[64] = "";
	port_ran r;
	cq_id a = CQ_COUNT;

	count++;
	snprintf(log, sizeof log, "%s", put("zyperos.log", text));
	if (port_ran_read(put("ran", ran), &r)) a = port_closed_why(&r, log, dir, room, got, sizeof got);
	if (a == q && !strcmp(got, name)) return;
	printf("  FAIL %s: %s \"%s\", not %s \"%s\"\n", what, a < CQ_COUNT ? cq_of(a)->name : "nothing", got,
	       q < CQ_COUNT ? cq_of(q)->name : "nothing", name);
	fails++;
}

#ifdef __linux__
/* Exercise the kernel queue itself. No look between open and close, even
 * between the two runs when Vulkan gives way to OpenGL. */
static void touch_read(const char *path)
{
	FILE *f = fopen(path, "r");

	if (!f || fclose(f)) { perror(path); exit(1); }
}

static void watch_checks(void)
{
	char ran[300], dri[300], card[320], gpu[320], fb[300];
	pk_drew d;

	snprintf(ran, sizeof ran, "%s", put("ran", ""));
	snprintf(dri, sizeof dri, "%s/dri", dir);
	if (mkdir(dri, 0755)) { perror(dri); exit(1); }
	snprintf(card, sizeof card, "%s", put("dri/card0", ""));
	snprintf(gpu, sizeof gpu, "%s", put("dri/renderD128", ""));
	snprintf(fb, sizeof fb, "%s", put("fb0", ""));

#define WATCH() pk_drew_watch(&d, ran, dri, fb)
#define BEGIN() touch_read(ran)
#define END() put("ran", "0 1\n" P "X.sh\n")
#define CHECK_WATCH(what, want) do { \
	count++; \
	if (pk_drew_empty(&d) != (want)) { printf("  FAIL watch: %s\n", what); fails++; } \
} while (0)
	WATCH(); BEGIN(); END();
	CHECK_WATCH("no graphics", true);
	WATCH(); touch_read(card); BEGIN(); touch_read("/dev/null"); END();
	CHECK_WATCH("splash before the script and another file during it", true);
	WATCH(); BEGIN(); touch_read(card); END();
	CHECK_WATCH("brief DRM open", false);
	WATCH(); BEGIN(); touch_read(gpu); END();
	CHECK_WATCH("brief GPU open", false);
	WATCH(); BEGIN(); touch_read(fb); END();
	CHECK_WATCH("brief framebuffer open", false);
	WATCH(); BEGIN(); touch_read(card); END(); BEGIN(); END();
	CHECK_WATCH("Vulkan only opened the device", true);
	WATCH(); BEGIN(); END(); BEGIN(); touch_read(fb); END();
	CHECK_WATCH("OpenGL opened the device", false);
	WATCH(); END();
	CHECK_WATCH("missed the start", false);
	WATCH(); BEGIN();
	CHECK_WATCH("missed the end", false);
	WATCH(); BEGIN(); unlink(fb); END();
	CHECK_WATCH("lost a watch", false);
	WATCH(); BEGIN(); END();
	CHECK_WATCH("DRM only", true);
	unlink(card);
	unlink(gpu);
	rmdir(dri);
	WATCH(); BEGIN(); END();
	CHECK_WATCH("no display to watch", false);
	put("fb0", "");
	WATCH(); BEGIN(); END();
	CHECK_WATCH("framebuffer only", true);
	unlink(fb);
#undef CHECK_WATCH
#undef END
#undef BEGIN
#undef WATCH
}
#endif

static void questions(void)
{
	static const char RAN[] = "3 0\n" P "X.sh\n", START[] = "port: " P "X.sh (the in-game menu, PRT)\n";
	static char big[3 * 4096];
	char text[4 * 4096];
	port_ran r;

	if (!mkdtemp(dir)) { perror(dir); exit(1); }
#define SAID(l) "port: " P "W.sh\n./w" LOADING "libw.so.1" CANNOT "\nport: ended, 0\nport: " P "X.sh\n" l "\nport: ended, 0\nthe launcher's own first line\n"
	asks("a library", RAN, SAID("./x" LOADING "libFLAC.so.8" CANNOT), CQ_WHY_LIBRARY, "libFLAC.so.8");
	asks("one that is not one", RAN, SAID("./x" LOADING "libx.so.1: file too short"), CQ_WHY_BAD_LIBRARY, "libx.so.1");
	asks("the system's too old", RAN, SAID("./x: /usr/lib/libstdc++.so.6: version `GLIBCXX_3.4.99' not found (required by ./x)"),
	     CQ_WHY_OLD_SYSTEM, "libstdc++.so.6");
	asks("the port's too old", RAN, SAID("./x: ./libs/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by ./x)"),
	     CQ_WHY_OLD_PORT, "libstdc++.so.6");
	asks("RetroArch", RAN, SAID(P "X.sh: line 9: retroarch: command not found"), CQ_WHY_RETROARCH, "");
	asks("PortMaster", RAN, SAID(P "X.sh: line 9: /roms/ports/PortMaster/control.txt: " NOFILE), CQ_WHY_PORTMASTER, "");
	asks("a crash", RAN, SAID(P "X.sh: line 9: 77 Segmentation fault      ./x"), CQ_WHY_CRASH, "");
	asks("a script that gave up with no word", "2 4\n" P "X.sh\n",
	     "port: " P "X.sh\nportkeys: MENU Button menu (the launcher's)\nDISPLAY_WIDTH=640\nANALOG_STICKS=2\n```\nport: ended, 4\nportkeys: no graphics opened during the run\nthe launcher's own first line\n", CQ_WHY_ERROR, "");
#ifdef __linux__
	watch_checks();
#else
	printf("  skipped: a port's graphics seen as they open, the kernel's queue of them is Linux's\n");
#endif
#define OLD_ERROR "port: " P "X.sh\nport: ended, 4\nportkeys: no graphics opened during the run\n"
#define ERROR_END "port: ended, 4\n" PORTWHY_EMPTY "\n"
#define RAN_X "2 4\n" P "X.sh\n"
	asks("another script, same status", "2 4\n" P "Y.sh\n", OLD_ERROR, CQ_COUNT, "");
	asks("end without start", RAN_X, ERROR_END, CQ_COUNT, "");
	asks("partial number", RAN_X, "port: " P "X.sh\nport: ended, 4garbage\n" PORTWHY_EMPTY "\n", CQ_COUNT, "");
	asks("signed status", RAN_X, "port: " P "X.sh\nport: ended, +4\n" PORTWHY_EMPTY "\n", CQ_COUNT, "");
	asks("overflow", RAN_X, "port: " P "X.sh\nport: ended, 4294967300\n" PORTWHY_EMPTY "\n", CQ_COUNT, "");
	asks("longer script", RAN_X, "port: " P "X.sh.old\n" ERROR_END, CQ_COUNT, "");
	asks("later script", RAN_X, OLD_ERROR "port: " P "Y.sh\n" ERROR_END, CQ_COUNT, "");
	asks("menu label", RAN_X, "port: " P "X.sh (the in-game menu, PRT)\n" ERROR_END, CQ_WHY_ERROR, "");
	asks("Display restart", RAN_X, "port: " P "X.sh again, Display pixel-perfect\n" ERROR_END, CQ_WHY_ERROR, "");
	asks("OpenGL restart", RAN_X, "port: " P "X.sh again, with OpenGL\n" ERROR_END, CQ_WHY_ERROR, "");
	asks("spaces in script", "2 4\n" P "My X.sh\n", "port: " P "My X.sh\n" ERROR_END, CQ_WHY_ERROR, "");
	asks("specific diagnosis", RAN_X, LACKS ERROR_END, CQ_WHY_LIBRARY, "libFLAC.so.8");
	asks("success with a stale log", RAN, OLD_ERROR, CQ_COUNT, "");
	asks("signal with a stale log", "3 143\n" P "X.sh\n", OLD_ERROR, CQ_COUNT, "");
	asks("different error in the record", "3 1\n" P "X.sh\n", OLD_ERROR, CQ_COUNT, "");
	asks("a failed monitor", "2 4\n" P "X.sh\n",
	     "port: " P "X.sh\nportkeys: MENU Button menu (the launcher's)\nport: ended, 4\n", CQ_COUNT, "");
	asks("nothing sure", RAN, SAID("./x: no such level"), CQ_COUNT, "");
	asks("the last port's cause is not this one's", RAN, SAID("hello"), CQ_COUNT, "");
	asks("one that was played", "21 0\n" P "X.sh\n", SAID(P "X.sh: line 9: 77 Segmentation fault      ./x"), CQ_COUNT, "");
	/* A runtime: not on the card, nothing said here; there, it cannot be opened */
#define MOUNT(rt, why) "mount: mounting " P "PortMaster/libs/" rt ".squashfs on /tmp/x failed: " why
	asks("a runtime not on the card", RAN, SAID(MOUNT("dotnet-8.0.12", NOFILE)), CQ_COUNT, "dotnet-8.0.12");
	put("dotnet-8.0.12.squashfs.part", "");
	put("dotnet-8.0.squashfs", "");
	asks("half a runtime and another one there", RAN, SAID(MOUNT("dotnet-8.0.12", NOFILE)), CQ_COUNT, "dotnet-8.0.12");
	put("dotnet-8.0.12.squashfs", "");
	asks("a runtime on the card", RAN, SAID(MOUNT("dotnet-8.0.12", NOFILE)), CQ_WHY_BAD_RUNTIME, "dotnet-8.0.12");
	asks("a runtime this kernel cannot read", RAN, SAID(MOUNT("godot_4.2", "Invalid argument")), CQ_WHY_BAD_RUNTIME, "godot_4.2");
#define WESTON "env: can't execute '/tmp/weston/westonwrap.sh': " NOFILE
	asks("no Weston", RAN, SAID(WESTON), CQ_COUNT, "weston");
	put("weston_pkg_0.2.squashfs", "");
	asks("Weston on the card", RAN, SAID(WESTON), CQ_WHY_BAD_RUNTIME, "weston");
	/* A line longer than any that says a cause, its end like one; and a log
	 * with no line end */
	memset(big, 'a', sizeof big - 1);
	snprintf(text, sizeof text, "%s%s" P "X.sh: line 9: 77 Segmentation fault      ./x\n", START, big);
	asks("a long line's end is no line", RAN, text, CQ_COUNT, "");
	snprintf(text, sizeof text, "%s%s\n" P "X.sh: line 9: 77 Segmentation fault      ./x", START, big);
	asks("a cause after a long line, and no line end", RAN, text, CQ_WHY_CRASH, "");
	/* No room: Minetest's own unpacking on a full card (an R36S), and the same
	 * words with room on the card, which are of another filesystem (/tmp) */
#define SEVENZIP "Characteristics = GNU LongName ASCII\n\n\nSystem ERROR:\nerrno=28 : No space left on device"
	asks("no room, on a card that has it", RAN, SAID(SEVENZIP), CQ_COUNT, "");
	room = 0;
	asks("no room", RAN, SAID(SEVENZIP), CQ_WHY_ROOM, "");
	asks("no room after minutes of unpacking", "400 1\n" P "X.sh\n", SAID(SEVENZIP), CQ_WHY_ROOM, "");
	asks("a full card, and a port that says nothing of it", RAN, SAID("hello"), CQ_COUNT, "");
	asks("a crash on a full card", RAN, SAID(P "X.sh: line 9: 77 Bus error      ./x"), CQ_WHY_ROOM, "");
	asks("a library on a full card", RAN, SAID("./x" LOADING "libFLAC.so.8" CANNOT), CQ_WHY_LIBRARY, "libFLAC.so.8");
	room = PORT_ROOM;
	asks("the last 64 MB", RAN, SAID(SEVENZIP), CQ_WHY_ROOM, "");
	asks("a crash with 64 MB free", RAN, SAID(P "X.sh: line 9: 77 Bus error      ./x"), CQ_WHY_CRASH, "");
	room = PORT_ROOM + 1;
	asks("more than that", RAN, SAID(SEVENZIP), CQ_COUNT, "");
	room = -1;
	asks("room not known", RAN, SAID(SEVENZIP), CQ_COUNT, "");
	asks("a crash, room not known", RAN, SAID(P "X.sh: line 9: 77 Bus error      ./x"), CQ_WHY_CRASH, "");
	room = 1ll << 30;
	/* The record not there, cut off, or none */
	asks("an empty record", "", SAID("./x" LOADING "libx.so.1" CANNOT), CQ_COUNT, "");
	asks("a record cut off", "3 0\n" P "X", SAID("./x" LOADING "libx.so.1" CANNOT), CQ_COUNT, "");
	asks("a record with no path", "3 0\n\n", SAID("./x" LOADING "libx.so.1" CANNOT), CQ_COUNT, "");
	asks("a record that is none", "x\n", SAID("./x" LOADING "libx.so.1" CANNOT), CQ_COUNT, "");
	count++;
	if (!port_ran_read(put("ran", "7 134\n" P "A Port (USA).sh\n"), &r) || r.seconds != 7 || r.status != 134 ||
	    strcmp(r.path, P "A Port (USA).sh")) {
		printf("  FAIL a record read: %ld %d %s\n", r.seconds, r.status, r.path);
		fails++;
	}
	{
		static const char *const FILES[] = { "zyperos.log", "ran", "dotnet-8.0.12.squashfs.part", "dotnet-8.0.squashfs",
		                                     "dotnet-8.0.12.squashfs", "weston_pkg_0.2.squashfs" };
		char path[256];
		size_t i;

		for (i = 0; i < sizeof FILES / sizeof *FILES; i++) {
			snprintf(path, sizeof path, "%s/%s", dir, FILES[i]);
			unlink(path);
		}
		rmdir(dir);
	}
}

/* A log, one run after the other as launch.sh writes them */
static int read_log(const char *path)
{
	static char l[8192];
	FILE *f = fopen(path, "r");
	portwhy w = { 0 };
	char port[256] = "(before a port)";
	int c, n = 0;

	if (!f) { perror(path); return 1; }
	for (;;) {
		c = fgetc(f);
		if (c != '\n' && c != EOF) {
			if (n < (int)sizeof l - 1) l[n++] = (char)c;
			continue;
		}
		l[n] = 0;
		if (!strncmp(l, "port: /", 7) || c == EOF) {
			portwhy_cause cause = portwhy_say(&w, 0);

			if (cause) printf("%s\t%s\t%s\t%s\n", path, port, NAMES[cause], w.name);
			snprintf(port, sizeof port, "%.*s", (int)sizeof port - 1, l);
		}
		portwhy_line(&w, l, (size_t)n);
		n = 0;
		if (c == EOF) break;
	}
	fclose(f);
	return 0;
}

int main(int argc, char **argv)
{
	int i, bad = 0;
	char big[3000];

	if (argc > 1) {
		for (i = 1; i < argc; i++) bad |= read_log(argv[i]);
		return bad;
	}
	printf("check-portwhy:\n");

	/* The loader: a library nobody has */
	is("./nblood" LOADING "libFLAC.so.8" CANNOT "\n", PORTWHY_LIBRARY, "libFLAC.so.8");
	is("bin/blupimania" LOADING "libwebpdemux.so.2" CANNOT, PORTWHY_LIBRARY, "libwebpdemux.so.2");
	is("/roms/ports/xmoto/xmoto" LOADING "libbz2.so.1.0" CANNOT "\r\n", PORTWHY_LIBRARY, "libbz2.so.1.0");
	is("./tecnoballz" LOADING "libpulse-simple.so.0" CANNOT "\n"
	   "/roms/ports/PortMaster/funcs.txt: line 140:  5307 Killed                  $GPTOKEYB \"tecnoballz\" -c \"./tecnoballz.gptk\"\n",
	   PORTWHY_LIBRARY, "libpulse-simple.so.0");
	/* and one too old: the port's (form), then the system's (form) */
	is("./game: /roms/ports/game/libs/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by ./game)",
	   PORTWHY_OLD_PORT, "libstdc++.so.6");
	is("./game: /lib/libc.so.6: version `GLIBC_2.99' not found (required by ./game)",
	   PORTWHY_OLD_SYSTEM, "libc.so.6");
	is("/roms/ports/a b/game: /usr/lib/libstdc++.so.6: version `GLIBCXX_3.4.99' not found (required by /roms/ports/a b/libs/libx.so.1)",
	   PORTWHY_OLD_SYSTEM, "libstdc++.so.6");

	/* A runtime the kernel had no loop device for, though its file was there:
	 * every one on a Smart Pro's 1.1.1-rc.11 */
	is("mount: can't setup loop device: No such device or address\n"
	   "umount: can't unmount /roms/ports/PortMaster/libs/solarus-1.6.5.squashfs: Invalid argument\n"
	   P "Ocean's Heart.sh: line 58: solarus-1.6.5: command not found\n", PORTWHY_BAD_RUNTIME, "");
	/* One that is not mounted, with no word of mount's (form) */
	is(P "Charge Kid.sh: line 62: frt_3.2.3: command not found\n"
	   "umount: can't unmount /mnt/SDCARD/.userdata/smartpro/godot: Invalid argument\n", PORTWHY_RUNTIME, "frt_3.2.3");
	is(P "Ocean's Heart.sh: line 58: solarus-1.6.5: command not found", PORTWHY_RUNTIME, "solarus-1.6.5");
	is(P "Cave Crawler 2.sh: line 80: /tmp/weston/westonwrap.sh: " NOFILE, PORTWHY_RUNTIME, "weston");
	is("env: can't execute '/tmp/weston/westonwrap.sh': " NOFILE, PORTWHY_RUNTIME, "weston");
	is("mount: mounting /roms/ports/PortMaster/libs/dotnet-8.0.12.squashfs on /mnt/SDCARD/.userdata/r36s/mono failed: " NOFILE "\n"
	   "/roms/ports/Stardew Valley.sh: line 134: 16310 Segmentation fault      \"$DOTNET_ROOT/dotnet\" \"$entry_assembly\"\n",
	   PORTWHY_RUNTIME, "dotnet-8.0.12");

	/* RetroArch, which ZyperOS does not have */
	is(P "2048.sh: line 56: /usr/bin/retroarch: " NOFILE, PORTWHY_RETROARCH, "");
	is(P "Paprium.sh: line 59: retroarch: command not found", PORTWHY_RETROARCH, "");

	/* PortMaster, not there at all (form). control.txt without its funcs.txt
	 * is no cause: Super Mario Galaxy and PortMaster itself both ran on after
	 * that line on a Smart Pro */
	is("port: " P "Super Mario Galaxy.sh (the in-game menu, PRT)\n"
	   "/roms/ports/PortMaster/control.txt: line 71: /roms/ports/PortMaster/funcs.txt: " NOFILE "\n", PORTWHY_NONE, "");
	is("port: " P "PortMaster.sh (the in-game menu, PRT)\n"
	   "/roms/ports/PortMaster/control.txt: line 71: /roms/ports/PortMaster/funcs.txt: " NOFILE "\n", PORTWHY_NONE, "");
	is(P "Sheepo.sh: line 15: /roms/ports/PortMaster/control.txt: " NOFILE, PORTWHY_PORTMASTER, "");

	/* A crash, by the shell's own word */
	is(P "LBreakoutHD.sh: line 43: 16035 Segmentation fault      ./lbreakouthd", PORTWHY_CRASH, "");
	is("/tmp/weston/westonwrap.sh: line 48:  6446 Aborted                 XDG_DATA_HOME=/roms/ports/x/conf/ /tmp/godot", PORTWHY_CRASH, "");
	is(P "X.sh: line 9: 77 Segmentation fault      ./x\n" P "X.sh: line 9: 78 Bus error      ./x\n", PORTWHY_CRASH, "");
	/* and it gives way to what is a cause, before it or after */
	is(P "X.sh: line 9: 77 Segmentation fault      ./x\n./y" LOADING "libz.so.9" CANNOT, PORTWHY_LIBRARY, "libz.so.9");

	/* The kernel's (form: mm/oom_kill.c, 6.x and 4.9; fs/squashfs; fs/fat;
	 * block/blk-core.c), with its time as the log has it */
	is("<3>[  812.114203] Out of memory: Killed process 4120 (dotnet) total-vm:2913044kB, anon-rss:611232kB, file-rss:0kB, shmem-rss:0kB, UID:0 pgtables:1500kB oom_score_adj:0\n"
	   P "Stardew Valley.sh: line 134:  4120 Killed                  dotnet\n", PORTWHY_MEMORY, "");
	/* the shell's line first, and 4.9's two; after an hour's play too */
	after(3600, P "Sheepo.sh: line 88:  4121 Killed                  ./gmloadernext\n"
	   "kernel: [  812.114203] Out of memory: Kill process 4100 (bash) score 701 or sacrifice child\n"
	   "kernel: [  812.114310] Killed process 4121 (gmloadernext) total-vm:913044kB, anon-rss:611232kB, file-rss:0kB, shmem-rss:0kB\n",
	   PORTWHY_MEMORY, "");
	/* Syncthing goes first, and the port goes on; the port's keys are ended
	 * by its script; and a kill nobody but the shell saw is the script's */
	is("<3>[  812.114203] Out of memory: Killed process 911 (syncthing) total-vm:100kB, anon-rss:1kB\n"
	   "/roms/ports/PortMaster/funcs.txt: line 140:  911 Killed                  $GPTOKEYB \"x\" -c \"x.gptk\"\n"
	   P "X.sh: line 9:  912 Killed                  ./helper\n", PORTWHY_NONE, "");
	/* It takes the place of what a helper lacked at the start; the game is
	 * not the last one the kernel ended; and a script that became its game */
#define OOM(pid, name) "<3>[  812.114203] Out of memory: Killed process " pid " (" name ") total-vm:2913044kB, anon-rss:611232kB\n"
	after(3600, "./helper" LOADING "libz.so.9" CANNOT "\n" OOM("4120", "game") OOM("4200", "gptokeyb")
	      P "X.sh: line 9:  4120 Killed                  ./game\n", PORTWHY_MEMORY, "");
	after(3600, OOM("4120", "game") "port: ended, 137\n", PORTWHY_MEMORY, "");
	after(3600, "port: ended, 137\n" OOM("4120", "game"), PORTWHY_MEMORY, "");
	is("port: ended, 137\n", PORTWHY_NONE, "");
	/* Its own exit code, all there is of a script that gave up: not 0, no
	 * signal (gptokeyb's quit is 143, a script's own tee 141), nor of one the
	 * player ended; however long it took. A line that says why goes before
	 * it, and the next port's start forgets it */
#define KEYS "port: " P "X.sh\nportkeys: MENU Button menu (the launcher's)\n"
#define EMPTY "portkeys: no graphics opened during the run\n"
#define FRAME "portkeys: the port's first frame"
	/* Only a completed watch can rule out even a short-lived game. */
	is(KEYS "port: ended, 1\n", PORTWHY_NONE, "");
	is(KEYS "portkeys: no keys left to read\nport: ended, 4\n", PORTWHY_NONE, "");
	is(EMPTY "port: ended, 4\n", PORTWHY_NONE, "");
	is("port: ended, 4\n" KEYS, PORTWHY_NONE, "");
	is("port: ended, 1\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: ended, 1\n" EMPTY, PORTWHY_ERROR, "");
	is(KEYS "port: ended, 4\n" EMPTY, PORTWHY_ERROR, "");
	is(KEYS "port: ended, 127\n" EMPTY, PORTWHY_ERROR, "");
	after(400, KEYS "port: ended, 1\n" EMPTY, PORTWHY_ERROR, "");
	is(KEYS "port: ended, 0\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: ended, 128\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: ended, 141\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: ended, 143\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: ended, \n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: Quit in the in-game menu, ending it\nport: ended, 4\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: powering off (POWER or the battery), ending it\nport: ended, 1\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS P "X.sh: line 9: 77 Segmentation fault      ./x\nport: ended, 4\n" EMPTY, PORTWHY_CRASH, "");
	is(KEYS "port: ended, 4\n" EMPTY "port: " P "Y.sh\n" KEYS "port: ended, 0\n", PORTWHY_NONE, "");
	is("port: ended, 4\n", PORTWHY_NONE, "");
	is(KEYS FRAME "\nport: ended, 1\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS FRAME ", its resume: none\nport: ended, 1\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "port: ended, 1\n" FRAME "\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "portkeys: the port draws, pid 1971\nport: ended, 1\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS "portkeys: showing the bar over pid 1971 (640x480)\nport: ended, 1\n" EMPTY, PORTWHY_NONE, "");
	is(KEYS FRAME "\n" P "X.sh: line 9: 77 Segmentation fault      ./x\nport: ended, 1\n" EMPTY, PORTWHY_CRASH, "");
	is(KEYS LACKS FRAME "\nport: ended, 1\n" EMPTY, PORTWHY_LIBRARY, "libFLAC.so.8");
	/* One portkeys through both attempts, a new run even with the same path. */
#define AGAIN "port: " P "X.sh again, with OpenGL\n"
	is(KEYS FRAME "\nport: ended, 139\n" AGAIN "port: ended, 4\n" EMPTY, PORTWHY_ERROR, "");
	is(KEYS LACKS "port: ended, 139\n" AGAIN "port: ended, 1\n" EMPTY, PORTWHY_ERROR, "");
	is(KEYS "port: ended, 139\n" AGAIN LACKS "port: ended, 1\n" EMPTY, PORTWHY_LIBRARY, "libFLAC.so.8");
	is(KEYS "port: ended, 139\n" AGAIN FRAME "\nport: ended, 1\n" EMPTY, PORTWHY_NONE, "");
	is(OOM("911", "syncthing") "port: ended, 137\n", PORTWHY_NONE, "");
	is(OOM("4120", "game") "port: ended, 0\n", PORTWHY_NONE, "");
	is("port: Quit in the in-game menu, ending it\n" OOM("4120", "game") "port: ended, 137\n", PORTWHY_NONE, "");
	/* No room for a write, by the shell, 7-Zip, Python and Rust; the game shown
	 * after it went on without */
	is(P "X.sh: line 9: echo: write error: No space left on device", PORTWHY_ROOM, "");
	is("errno=28 : No space left on device", PORTWHY_ROOM, "");
	is("OSError: [Errno 28] No space left on device: '/roms/ports/x/data'", PORTWHY_ROOM, "");
	is("Error: No space left on device (os error 28)", PORTWHY_ROOM, "");
	is("errno=28 : No space left on device\nportkeys: showing the bar over pid 77\n", PORTWHY_NONE, "");
	/* What comes after the port is not its own */
	is("port: ended, 0\n[   91.5] exFAT-fs (mmcblk0p5): error, invalid access to FAT\n" LACKS, PORTWHY_NONE, "");
	is(LACKS "port: ended, 0\n", PORTWHY_LIBRARY, "libFLAC.so.8");
	is("<3>[   91.5] SQUASHFS error: Xattrs in filesystem, these will be ignored\n"
	   "<3>[   91.5] SQUASHFS error: Filesystem uses \"zstd\" compression. This is not supported\n", PORTWHY_NONE, "");
	is("<3>[   91.5] SQUASHFS error: Unable to read data cache entry [1a2b3c]", PORTWHY_FILES, "");
	is("[   91.5] FAT-fs (mmcblk0p5): error, fat_get_cluster: invalid cluster chain (i_pos 0)", PORTWHY_FILES, "");
	is("kernel: [   91.5] blk_update_request: I/O error, dev mmcblk0, sector 812032 op 0x0:(READ) flags 0x80700 phys_seg 1 prio class 0", PORTWHY_FILES, "");

	is("[   91.5] I/O error, dev loop0, sector 2048 op 0x0:(READ) flags 0x80700 phys_seg 1 prio class 2", PORTWHY_FILES, "");
	/* no read: a trim; and 4.9, which does not say which it was */
	is("[   91.5] I/O error, dev mmcblk0, sector 0 op 0x9:(WRITE_ZEROES) flags 0x800 phys_seg 0 prio class 2\n"
	   "[   91.5] blk_update_request: I/O error, dev mmcblk0, sector 0\n", PORTWHY_NONE, "");
	/* The kernel's lines that say nothing of the port, all real */
	is("[    0.90] I/O error, dev mmcblk0, sector 0 op 0x1:(WRITE) flags 0x800 phys_seg 0 prio class 2\n"
	   "[    0.63] FAT-fs (mmcblk0p5): Volume was not properly unmounted. Some data may be corrupt. Please run fsck.\n"
	   "<4>[    2.114210] FAT-fs (mmcblk0p5): utf8 is not a recommended IO charset for FAT filesystems, filesystem will be case sensitive!\n"
	   "<3>[  730.351583] exFAT-fs (mmcblk0p5): failed to exfat_utf8_to_utf16 (estr:ENAMETOOLONG) nls len : 463, unilen : 257 > 255\n"
	   "<6>[    0.311201] squashfs: version 4.0 (2009/01/31) Phillip Lougher\n"
	   "kernel: [    7.098283] /roms/ports/PortMaster/libs/dotnet-8.0.12.squashfs: Can't lookup blockdev\n", PORTWHY_NONE, "");
	/* and the kernel's words in a program's own line are not the kernel's */
	is("Out of memory: Killed process 1 (x)\ngame: SQUASHFS error: no\n[12:01:09] SQUASHFS error: x\n", PORTWHY_NONE, "");

	/* What ports that ran well say too, all real */
	is("umount: can't unmount /roms/ports/PortMaster/libs/frt_3.5.2.squashfs: Invalid argument\n"
	   "/roms/ports/PortMaster/funcs.txt: line 140:  1253 Killed                  $GPTOKEYB \"retroarch\" -c \"x.gptk\"\n"
	   P "ClassiCube.sh: line 55: systemctl: command not found\n"
	   P "Daytona USA.sh: line 12: sudo: command not found\n"
	   P "Mini Doom II.sh: line 40: pm_plateform_helper: command not found\n"
	   "chmod: /dev/tty0: " NOFILE "\n"
	   "Failed to open PWM: " NOFILE "\n"
	   "ls: /dev/dri: " NOFILE "\n"
	   "Failed to create secure directory (/run/user/0//pulse): " NOFILE "\n"
	   "Sourcing PortMaster control.txt: /roms/ports/PortMaster/control.txt\n"
	   "vkprobe: vkprobe: no Vulkan loader: libvulkan.so.1" CANNOT "\n"
	   "Error: libGL.so.1" CANNOT "\n"
	   "mix: set up bt_XX_XX_XX_XX_XX_08 at 48000 Hz: Input/output error\n"
	   "Segmentation fault\n", PORTWHY_NONE, "");
	/* Mesa and a port's own list of what it tried: graphics, no cause */
	is("MESA-LOADER: failed to open dri: /roms/ports/deadspace/libs.armhf/libstdc++.so.6: version `GLIBCXX_3.4.29' not found "
	   "(required by /usr/lib32/libgallium-26.2.6.so) (search paths /usr/lib32/gbm, suffix _gbm)\n"
	   "GL:   deps: libgallium-26.2.6.so -> MISSING (/roms/ports/mc3/libs.armhf/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by /usr/lib32/libgallium-26.2.6.so))\n"
	   "GL: rejecting /usr/lib32/libEGL.so - /roms/ports/mc3/libs.armhf/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by /usr/lib32/libgallium-26.2.6.so)\n",
	   PORTWHY_NONE, "");
	is(P "X.sh: line 9: 77 Segmentation fault      $GPTOKEYB \"x\"\n", PORTWHY_NONE, "");

	/* A program that opens a library itself and goes on without it */
	is("ERROR: /roms/ports/x/libs/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by /usr/lib/libpulse.so.0)", PORTWHY_NONE, "");

	/* A library that is there and not one for it (form) */
	is("./game" LOADING "/roms/ports/x/libs/libz.so.1: file too short", PORTWHY_BAD_LIBRARY, "libz.so.1");
	is("./game" LOADING "./libs/libz.so.1: wrong ELF class: ELFCLASS32", PORTWHY_BAD_LIBRARY, "libz.so.1");
	is("./game: symbol lookup error: ./libs/libSDL2_mixer-2.0.so.0: undefined symbol: SDL_x", PORTWHY_BAD_LIBRARY, "libSDL2_mixer-2.0.so.0");
	is("./game: ./libs/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by ./game)", PORTWHY_OLD_PORT, "libstdc++.so.6");
	/* A program for another processor, and one whose loader is not here */
	is(P "X.sh: line 71: ./gmloader: cannot execute binary file: Exec format error", PORTWHY_PROGRAM, "");
	is(P "X.sh: line 71: ./gmloader: cannot execute: required file not found", PORTWHY_PROGRAM, "");
	is("mount: mounting /roms/ports/PortMaster/libs/dotnet-8.0.12.squashfs on /mnt/SDCARD/.userdata/r36s/mono failed: Invalid argument",
	   PORTWHY_BAD_RUNTIME, "dotnet-8.0.12");
	is(P "X.sh: line 9: 77 Trace/breakpoint trap      ./x", PORTWHY_CRASH, "");

	/* The game was played: longer than a start takes, or with a sign of it
	 * after the line. A line after the sign counts again */
	after(PORTWHY_EARLY_S, LACKS, PORTWHY_LIBRARY, "libFLAC.so.8");
	after(PORTWHY_EARLY_S + 1, LACKS, PORTWHY_NONE, "");
	after(-1, LACKS, PORTWHY_NONE, "");
	after(3600, P "X.sh: line 9: 77 Segmentation fault      ./x\n", PORTWHY_NONE, "");
	is(LACKS "portkeys: showing the bar over pid 1971 (640x480)\n", PORTWHY_NONE, "");
	is(LACKS "portkeys: MENU, the in-game menu over pid 1971, group 1929 (1280x720, 3 pages)\n", PORTWHY_NONE, "");
	is("portkeys: showing the bar over pid 1971 (640x480)\n" LACKS, PORTWHY_LIBRARY, "libFLAC.so.8");
	/* launch.sh ended it: the player's Quit, the power key, another Display,
	 * and the kernel's last lines after a port that would not go */
	is("port: Quit in the in-game menu, ending it\n" P "X.sh: line 9: 77 Segmentation fault      ./x\n", PORTWHY_NONE, "");
	is(LACKS "port: powering off (POWER or the battery), ending it\n", PORTWHY_NONE, "");
	is("port: still there 4 s after TERM, killing it; the kernel's last lines:\n"
	   "[    2.5] FAT-fs (mmcblk0p5): error, fat_get_cluster: invalid cluster chain (i_pos 0)\n", PORTWHY_NONE, "");
	is("port: Display pixel-perfect in the in-game menu, starting it again\n"
	   "port: " P "X.sh again, Display pixel-perfect\n" LACKS, PORTWHY_LIBRARY, "libFLAC.so.8");
	/* told on a box of its own as it ended: not a second time, whatever comes
	 * before the line or after it; that line alone, and of its run alone */
	is(LACKS "port: said why\n", PORTWHY_NONE, "");
	is("port: the patch script failed, its end code 1\nport: said why\n" LACKS "port: ended, 1\n", PORTWHY_NONE, "");
	is(LACKS "port: said why it is slow\necho port: said why\n", PORTWHY_LIBRARY, "libFLAC.so.8");
	is("port: said why\nport: ended, 1\nport: " P "Y.sh\n" LACKS, PORTWHY_LIBRARY, "libFLAC.so.8");
	/* and the next port starts with nothing of the last one's */
	is(LACKS "port: " P "Y.sh (the in-game menu, PRT)\n", PORTWHY_NONE, "");
	/* launch.sh's other lines are of the same run */
	is(LACKS "port: the equalizer over its sound (into mixed)\n", PORTWHY_LIBRARY, "libFLAC.so.8");

	/* The name goes to the screen: nothing but a name's own letters */
	is("./x" LOADING "lib\033[31m.so" CANNOT, PORTWHY_NONE, "");
	is("./x" LOADING "lib\303\244.so.1" CANNOT, PORTWHY_NONE, "");
	is("./x" LOADING "lib a.so.1" CANNOT, PORTWHY_NONE, "");
	/* Lines cut off anywhere, long ones, and none */
	is("", PORTWHY_NONE, "");
	is("\n\n: line \n: line 5\n: line 5:\n<3>\n<3>[\nkernel: \n[1.\nmount: mounting /\n: version `\n: : version `", PORTWHY_NONE, "");
	is("x" LOADING CANNOT, PORTWHY_NONE, "");
	memset(big, 'a', sizeof big - 1);
	big[sizeof big - 1] = 0;
	is(big, PORTWHY_NONE, "");
	/* a name too long for the place it goes to is none, whole or cut */
	snprintf(big, sizeof big, "./x" LOADING "lib%0200d.so" CANNOT, 1);
	is(big, PORTWHY_NONE, "");
	snprintf(big, sizeof big, "./x" LOADING "lib%057d.so" CANNOT, 1);
	is(big, PORTWHY_LIBRARY, "lib000000000000000000000000000000000000000000000000000000001.so");

	questions();

	if (fails) { printf("check-portwhy: %d of %d wrong\n", fails, count); return 1; }
	printf("check-portwhy: ok, %d\n", count);
	return 0;
}
