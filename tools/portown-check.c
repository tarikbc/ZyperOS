/* SPDX-License-Identifier: GPL-3.0-only */
/* A port's own libraries that cannot load here (src/portown.h), over made-up
 * ports and a made-up system in a folder of its own, their libraries small
 * ELF files made here. No SDL, no device.
 *
 *     make check-portown */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/portown.h"

static int fails;
static char root[512], ports[600];

static void check(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

static void folders(char *path)
{
	char *slash;

	for (slash = strchr(path + strlen(root) + 1, '/'); slash; slash = strchr(slash + 1, '/')) {
		*slash = '\0';
		mkdir(path, 0755);
		*slash = '/';
	}
}

static void put(const char *rel, const void *data, size_t n)
{
	char path[1400];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", root, rel);
	folders(path);
	if (!(f = fopen(path, "wb")) || fwrite(data, 1, n, f) != n) check(false, path);
	if (f) fclose(f);
}

static void text(const char *rel, const char *s)
{
	put(rel, s, strlen(s));
}

static void wr(unsigned char *p, unsigned long long v, int bytes)
{
	int i;

	for (i = 0; i < bytes; i++) p[i] = (unsigned char)(v >> (8 * i));
}

/* A library as the linker makes one, as far as the loader reads it: a header,
 * two segments (all of the file, loaded at 0x10000, and the dynamic table),
 * the names it asks for, one word each in `needs`, and the one it calls itself
 * (NULL: none). 64-bit, or 32 */
#define ARM64 183
#define ARMHF 40
#define X86_64 62
static void named(const char *rel, int machine, const char *soname, const char *needs)
{
	static unsigned char b[8192];
	const bool wide = machine != ARMHF;
	const int word = wide ? 8 : 4;
	const unsigned long long base = 0x10000, dyn = 0x200, str = 0x1000;
	unsigned long long at = 1, d = dyn, end;
	char list[2048], *one, *rest = NULL;
	unsigned char *ph = b + (wide ? 64 : 52);

	memset(b, 0, sizeof b);
	memcpy(b, "\177ELF", 4);
	b[4] = wide ? 2 : 1;
	b[5] = 1;
	wr(b + 16, 3, 2);
	wr(b + 18, (unsigned)machine, 2);
	snprintf(list, sizeof list, "%s", needs);
	for (one = strtok_r(list, " ", &rest); one; one = strtok_r(NULL, " ", &rest)) {
		memcpy(b + str + at, one, strlen(one));
		wr(b + d, 1, word);                       /* DT_NEEDED */
		wr(b + d + word, at, word);
		d += 2 * (unsigned)word;
		at += strlen(one) + 1;
	}
	if (soname) {
		memcpy(b + str + at, soname, strlen(soname));
		wr(b + d, 14, word);                      /* DT_SONAME */
		wr(b + d + word, at, word);
		d += 2 * (unsigned)word;
		at += strlen(soname) + 1;
	}
	wr(b + d, 5, word);                               /* DT_STRTAB */
	wr(b + d + word, base + str, word);
	d += 2 * (unsigned)word;
	wr(b + d, 10, word);                              /* DT_STRSZ */
	wr(b + d + word, at, word);
	d += 4 * (unsigned)word;                          /* and DT_NULL */
	end = str + at;
	if (wide) {
		wr(b + 32, 64, 8);
		wr(b + 54, 56, 2);
		wr(b + 56, 2, 2);
		wr(ph, 1, 4);
		wr(ph + 16, base, 8);
		wr(ph + 32, end, 8);
		wr(ph + 56, 2, 4);
		wr(ph + 56 + 8, dyn, 8);
		wr(ph + 56 + 16, base + dyn, 8);
		wr(ph + 56 + 32, d - dyn, 8);
	} else {
		wr(b + 28, 52, 4);
		wr(b + 42, 32, 2);
		wr(b + 44, 2, 2);
		wr(ph, 1, 4);
		wr(ph + 8, base, 4);
		wr(ph + 16, end, 4);
		wr(ph + 32, 2, 4);
		wr(ph + 32 + 4, dyn, 4);
		wr(ph + 32 + 8, base + dyn, 4);
		wr(ph + 32 + 16, d - dyn, 4);
	}
	put(rel, b, end);
}

static void lib(const char *rel, int machine, const char *needs)
{
	named(rel, machine, NULL, needs);
}

/* What gives way for `script`, as one text: "folder/libs/x.so.1 < /usr/lib/x.so.1
 * for y.so.2", each on a line, in the order of their names */
static int by_name(const void *a, const void *b)
{
	return strcmp(((const portown_lib *)a)->theirs, ((const portown_lib *)b)->theirs);
}

static const char *gives(const char *script)
{
	static portown_lib l[PORTOWN_MAX];
	static char out[8192];
	int n = portown_find(ports, script, l, PORTOWN_MAX), i;
	size_t at = 0;

	out[0] = '\0';
	if (n < 0) return "(less than none)";
	qsort(l, (size_t)n, sizeof *l, by_name);
	for (i = 0; i < n && at < sizeof out; i++) {
		const char *t = !strncmp(l[i].theirs, ports, strlen(ports)) ? l[i].theirs + strlen(ports) + 1 : l[i].theirs;
		const char *o = !strncmp(l[i].ours, root, strlen(root)) ? l[i].ours + strlen(root) : l[i].ours;

		at += (size_t)snprintf(out + at, sizeof out - at, "%s%s < %s for %s", i ? "\n" : "", t, o, l[i].asks);
	}
	return out;
}

static void is(const char *script, const char *want, const char *what)
{
	const char *got = gives(script);

	check(!strcmp(got, want), what);
	if (strcmp(got, want)) printf("       it gave way: \"%s\"\n       and not:     \"%s\"\n", got, want);
}

/* A port as one is that was made outside PortMaster: a script beside its
 * folder, no port.json */
static void script(const char *name, const char *folder, const char *more)
{
	char rel[600], s[1200];

	snprintf(rel, sizeof rel, "ports/%s", name);
	snprintf(s, sizeof s, "#!/bin/bash\nSCRIPT_DIR=\"$(cd \"$(dirname \"$0\")\" && pwd)\" || exit 1\n"
	         "GAMEDIR=\"$SCRIPT_DIR/%s\"\n%sexport LD_LIBRARY_PATH=\"$GAMEDIR/libs\"\n./game\n", folder, more);
	text(rel, s);
}

/* A port whose OpenAL asks for libsndio, which its libs folder lacks: it gives
 * way unless something else in the port says that it may load */
static const char *lacking(const char *folder)
{
	static char want[300];
	char rel[200], name[100];

	snprintf(name, sizeof name, "%s.sh", folder);
	script(name, folder, "");
	snprintf(rel, sizeof rel, "ports/%s/libs/libopenal.so.1", folder);
	lib(rel, ARM64, "libsndio.so.7 libc.so.6");
	snprintf(want, sizeof want, "%s/libs/libopenal.so.1 < /usr/lib/libopenal.so.1 for libsndio.so.7", folder);
	return want;
}

int main(void)
{
	const char *tmp = getenv("TMPDIR");
	char cmd[700], list[700], got[4096] = "", lines[4096];
	const char *want;
	size_t n, at;
	FILE *f;
	int i;

	setvbuf(stdout, NULL, _IOLBF, 0);        /* where it stands, for one that never ends */
	snprintf(root, sizeof root, "%s/portown.XXXXXX", tmp && *tmp ? tmp : "/tmp");
	if (!mkdtemp(root)) { perror(root); return 1; }
	snprintf(ports, sizeof ports, "%s/ports", root);
	setenv("ZYPEROS_LIBROOT", root, 1);

	/* The system: its C library in /lib, the rest in /usr/lib, a 32-bit set */
	lib("lib/libc.so.6", ARM64, "");
	lib("lib/libm.so.6", ARM64, "libc.so.6");
	lib("usr/lib/libopenal.so.1", ARM64, "libm.so.6 libc.so.6");
	lib("usr/lib/libopenal.so", ARM64, "libm.so.6 libc.so.6");
	lib("usr/lib/libSDL2-2.0.so.0", ARM64, "libc.so.6");
	lib("usr/lib/libSDL2_mixer-2.0.so.0", ARM64, "libSDL2-2.0.so.0 libc.so.6");
	lib("usr/lib/libcurl.so.4", ARM64, "libc.so.6");
	text("usr/lib/libempty.so.1", "");
	lib("usr/lib32/libc.so.6", ARMHF, "");
	lib("usr/lib32/libopenal.so.1", ARMHF, "libc.so.6");
	lib("usr/lib32/libthirtytwo.so.1", ARMHF, "libc.so.6");

	printf("a port's own library that cannot load:\n");
	script("Sand City.sh", "sandcity", "");
	lib("ports/sandcity/libs/libopenal.so.1", ARM64, "libsndio.so.7 libm.so.6 libc.so.6");
	lib("ports/sandcity/libs/libogg.so.0", ARM64, "libc.so.6");
	is("Sand City.sh", "sandcity/libs/libopenal.so.1 < /usr/lib/libopenal.so.1 for libsndio.so.7",
	   "its OpenAL asks for a library nobody has: the system's OpenAL instead, and its other library stays");

	script("Two Names.sh", "twonames", "");
	lib("ports/twonames/aarch64/libopenal.so.1", ARM64, "libsndio.so.7.0 libc.so.6");
	lib("ports/twonames/aarch64/libopenal.so", ARM64, "libsndio.so.7.0 libc.so.6");
	is("Two Names.sh", "twonames/aarch64/libopenal.so < /usr/lib/libopenal.so for libsndio.so.7.0\n"
	   "twonames/aarch64/libopenal.so.1 < /usr/lib/libopenal.so.1 for libsndio.so.7.0",
	   "both names it has the library under, whatever the folder is called");

	script("Chain.sh", "chain", "");
	lib("ports/chain/libs/libSDL2_mixer-2.0.so.0", ARM64, "libSDL2-2.0.so.0 libsynth.so.1 libc.so.6");
	lib("ports/chain/libs/libsynth.so.1", ARM64, "libreadline.so.8 libc.so.6");
	is("Chain.sh", "chain/libs/libSDL2_mixer-2.0.so.0 < /usr/lib/libSDL2_mixer-2.0.so.0 for libreadline.so.8",
	   "one that asks for a library of the port's which cannot load: the name that is missing is said");

	script("Early.sh", "early", "");
	lib("ports/early/libs/libopenal.so.1", ARM64, "libaaa.so.1 libc.so.6");
	lib("ports/early/libs/libaaa.so.1", ARM64, "libnobody.so.1 libc.so.6");
	is("Early.sh", "early/libs/libopenal.so.1 < /usr/lib/libopenal.so.1 for libnobody.so.1",
	   "...also where the port's comes before the one that asks for it");

	printf("a port's own library that stays:\n");
	script("Whole.sh", "whole", "");
	lib("ports/whole/libs/libopenal.so.1", ARM64, "libsndio.so.7 libc.so.6");
	lib("ports/whole/libs/libsndio.so.7", ARM64, "libbsd.so.0 libc.so.6");
	lib("ports/whole/lib/extra/libbsd.so.0", ARM64, "libc.so.6");
	is("Whole.sh", "", "the port brings all that it asks for, in whichever of its folders");
	script("Newer.sh", "newer", "");
	lib("ports/newer/libs/libSDL2-2.0.so.0", ARM64, "libm.so.6 libc.so.6");
	is("Newer.sh", "", "one that can load, though the system has it too: the port's choice");
	script("Alone.sh", "alone", "");
	lib("ports/alone/libs/libQt5Gui.so.5", ARM64, "libSM.so.6 libc.so.6");
	is("Alone.sh", "", "one that cannot load and that the system does not have");
	script("Round.sh", "round", "");
	lib("ports/round/libs/libcurl.so.4", ARM64, "libround.so.1 libc.so.6");
	lib("ports/round/libs/libround.so.1", ARM64, "libcurl.so.4 libc.so.6");
	is("Round.sh", "", "two that ask for each other");
	script("Hollow.sh", "hollow", "");
	lib("ports/hollow/libs/libempty.so.1", ARM64, "libsndio.so.7 libc.so.6");
	is("Hollow.sh", "", "one whose name in the system is an empty file");
	script("Greedy.sh", "greedy", "");
	at = (size_t)snprintf(got, sizeof got, "libc.so.6");
	for (i = 0; i < 96; i++) at += (size_t)snprintf(got + at, sizeof got - at, " libn%d.so", i);
	lib("ports/greedy/libs/libopenal.so.1", ARM64, got);
	is("Greedy.sh", "", "one that asks for more names than are read");
	script("Tab.sh", "tab", "");
	lib("ports/tab/li\tbs/libopenal.so.1", ARM64, "libsndio.so.7 libc.so.6");
	is("Tab.sh", "", "one in a folder whose name would break the list");

	printf("what it asks for is in the port after all, somewhere else:\n");
	lacking("soname");
	named("ports/soname/libs/libsndio-full.so", ARM64, "libsndio.so.7", "libc.so.6");
	is("soname.sh", "", "in a file of another name, which calls itself that");
	lacking("bare");
	named("ports/bare/libs/libsndio-full.so", ARM64, "libsndio.so.7", "");
	is("bare.sh", "", "...and which asks for no C library");
	want = lacking("othername");
	named("ports/othername/libs/libsndio-full.so", ARM64, "libsndio.so.6", "libc.so.6");
	is("othername.sh", want, "a file that calls itself something else is not it");
	want = lacking("width");
	named("ports/width/libs32/libsndio-full.so", ARMHF, "libsndio.so.7", "libc.so.6");
	is("width.sh", want, "nor is a 32-bit one for a 64-bit library");
	lacking("deep");
	lib("ports/deep/a/b/c/d/e/libsndio.so.7", ARM64, "libc.so.6");
	is("deep.sh", "", "in a folder far down");
	lacking("hidden");
	lib("ports/hidden/.deps/libsndio.so.7", ARM64, "libc.so.6");
	is("hidden.sh", "", "in a hidden folder");
	lacking("dotfile");
	named("ports/dotfile/libs/.libsndio.so", ARM64, "libsndio.so.7", "libc.so.6");
	is("dotfile.sh", "", "in a hidden file");
	lacking("capitals");
	lib("ports/capitals/libs/LibSndio.SO.7", ARM64, "libc.so.6");
	is("capitals.sh", "", "in other capitals, which exFAT takes for the same name");
	want = lacking("twodown");
	lib("ports/twodown/a/b/c/d/e/libcurl.so.4", ARM64, "libnobody.so.1 libc.so.6");
	is("twodown.sh", want, "only one that its script may put first gives way, none far down");

	printf("a port that cannot be read to its end keeps its own:\n");
	lacking("cut");
	text("ports/cut/plugins/libmore.so", "\177ELF\2\1 cut short");
	is("cut.sh", "", "a library cut short, whose name for itself is not known");
	want = lacking("words");
	text("ports/words/plugins/libmore.so", "/* GNU ld script */ INPUT(-lmore)");
	put("ports/words/plugins/._libmore.so", "\0\5\26\7", 4);
	is("words.sh", want, "a text with a library's name is no library");
	lacking("pipe");
	snprintf(cmd, sizeof cmd, "%s/pipe/libs/libmore.so", ports);
	check(mkfifo(cmd, 0644) == 0, "(a pipe with a library's name)");
	is("pipe.sh", "", "a pipe with a library's name, and nothing waits on it");
	lacking("linked");
	snprintf(cmd, sizeof cmd, "%s/linked/more", ports);
	check(symlink(root, cmd) == 0, "(a link to a folder)");
	is("linked.sh", "", "a link to a folder, which is not followed");
	lacking("bottomless");
	at = (size_t)snprintf(got, sizeof got, "ports/bottomless");
	for (i = 0; i < 40; i++) at += (size_t)snprintf(got + at, sizeof got - at, "/d%d", i);
	snprintf(got + at, sizeof got - at, "/readme");
	text(got, "deep");
	is("bottomless.sh", "", "folders deeper than are looked into");
	if (geteuid() != 0) {
		lacking("locked");
		text("ports/locked/private/readme", "closed");
		snprintf(cmd, sizeof cmd, "%s/locked/private", ports);
		chmod(cmd, 0);
		is("locked.sh", "", "a folder that cannot be opened");
		chmod(cmd, 0755);
		lacking("sealed");
		lib("ports/sealed/plugins/libmore.so", ARM64, "libc.so.6");
		snprintf(cmd, sizeof cmd, "%s/sealed/plugins/libmore.so", ports);
		chmod(cmd, 0);
		is("sealed.sh", "", "a library that cannot be opened");
	} else {
		printf("  skipped: a folder and a file that cannot be opened, for root opens both\n");
	}

	printf("a library that is not for this system's loader:\n");
	script("Droid.sh", "droid", "");
	lib("ports/droid/libs/libopenal.so", ARM64, "liblog.so libm.so libdl.so libc.so");
	is("Droid.sh", "", "Android's, which such a port loads itself");
	script("Pc.sh", "pc", "");
	lib("ports/pc/libs/libopenal.so.1", X86_64, "libsndio.so.7 libc.so.6");
	is("Pc.sh", "", "a computer's");
	script("Both.sh", "both", "");
	lib("ports/both/libs.aarch64/libopenal.so.1", ARM64, "libsndio.so.7 libc.so.6");
	lib("ports/both/libs.x86_64/libsndio.so.7", X86_64, "libc.so.6");
	is("Both.sh", "both/libs.aarch64/libopenal.so.1 < /usr/lib/libopenal.so.1 for libsndio.so.7",
	   "a computer's file of the name it asks for is none");
	script("Broken.sh", "broken", "");
	text("ports/broken/libs/libopenal.so.1", "\177ELF\2\1 cut short");
	text("ports/broken/libs/libcurl.so.4", "");
	is("Broken.sh", "", "a file that is no library");

	printf("32-bit:\n");
	script("Old.sh", "old", "");
	lib("ports/old/libs/libopenal.so.1", ARMHF, "libsndio.so.7 libc.so.6");
	lib("ports/old/libs/libsndio.so.7", ARM64, "libc.so.6");
	is("Old.sh", "old/libs/libopenal.so.1 < /usr/lib32/libopenal.so.1 for libsndio.so.7",
	   "a 32-bit port's: the system's 32-bit one, and a 64-bit file of the name it asks for is none");
	script("Mixed.sh", "mixed", "");
	lib("ports/mixed/libs/libcurl.so.4", ARM64, "libthirtytwo.so.1 libc.so.6");
	is("Mixed.sh", "mixed/libs/libcurl.so.4 < /usr/lib/libcurl.so.4 for libthirtytwo.so.1",
	   "a 64-bit port's that asks for one the system has in 32-bit alone");

	printf("a port under PortMaster's Weston, which brings X11 and OpenGL:\n");
	script("Window.sh", "window", "weston_runtime=\"weston_pkg_0.2\"\n");
	lib("ports/window/libs/libSDL2-2.0.so.0", ARM64, "libX11.so.6 libXext.so.6 libc.so.6");
	lib("ports/window/libs/libcurl.so.4", ARM64, "libX11.so.6 libnobody.so.1 libc.so.6");
	is("Window.sh", "window/libs/libcurl.so.4 < /usr/lib/libcurl.so.4 for libnobody.so.1",
	   "its SDL2 for X11 stays, a library that nobody brings still gives way");
	script("No Window.sh", "nowindow", "");
	lib("ports/nowindow/libs/libSDL2-2.0.so.0", ARM64, "libX11.so.6 libXext.so.6 libc.so.6");
	is("No Window.sh", "nowindow/libs/libSDL2-2.0.so.0 < /usr/lib/libSDL2-2.0.so.0 for libX11.so.6",
	   "the same SDL2 without Weston: the system's, which draws on the panel");

	printf("which folders are the port's:\n");
	text("ports/named/port.json", "{\"version\": 2, \"name\": \"named.zip\", \"items\": [\"Named.sh\", \"named/\", \"nameddata/\"], "
	     "\"attr\": {\"title\": \"Named\"}}");
	text("ports/Named.sh", "#!/bin/bash\n./named/game\n");
	lib("ports/nameddata/lib/aarch64/libopenal.so.1", ARM64, "libsndio.so.7 libc.so.6");
	is("Named.sh", "nameddata/lib/aarch64/libopenal.so.1 < /usr/lib/libopenal.so.1 for libsndio.so.7",
	   "every folder its port.json names");
	script("PortMaster.sh", "PortMaster", "");
	lib("ports/PortMaster/libs/libopenal.so.1", ARM64, "libsndio.so.7 libc.so.6");
	is("PortMaster.sh", "", "never PortMaster's own");
	text("ports/Loose.sh", "#!/bin/bash\nretroarch\n");
	is("Loose.sh", "", "a script with no folder");
	is("Gone.sh", "", "a script that is not there");
	script("Many.sh", "many", "");
	lib("ports/many/libs/libopenal.so.1", ARM64, "libsndio.so.7 libc.so.6");
	for (i = 0; i < 700; i++) {
		char rel[64];

		snprintf(rel, sizeof rel, "ports/many/plugins/lib%d.so", i);
		text(rel, "");
	}
	is("Many.sh", "", "more libraries than are read: not told, so nothing gives way");

	printf("the list for launch.sh:\n");
	snprintf(list, sizeof list, "%s/list", root);
	check(portown_write(list, ports, "Two Names.sh") == 2, "two libraries, two lines");
	snprintf(lines, sizeof lines, "%s/usr/lib/libopenal.so\t%s/twonames/aarch64/libopenal.so\tlibsndio.so.7.0\n"
	         "%s/usr/lib/libopenal.so.1\t%s/twonames/aarch64/libopenal.so.1\tlibsndio.so.7.0\n", root, ports, root, ports);
	if ((f = fopen(list, "r"))) {
		n = fread(got, 1, sizeof got - 1, f);
		got[n] = '\0';
		fclose(f);
	}
	check(!strcmp(got, lines), "each the system's file, the port's and the name, in one order each time");
	if (strcmp(got, lines)) printf("       it says: \"%s\"\n", got);
	check(portown_write(list, ports, "Newer.sh") == 0 && access(list, F_OK) != 0, "none: the last port's list is gone");
	snprintf(list, sizeof list, "%s/no/such/folder", root);
	check(portown_write(list, ports, "Two Names.sh") < 0, "a list that cannot be written is said");

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
	if (system(cmd) != 0) fails++;
	if (fails) printf("portown: %d wrong\n", fails);
	return fails != 0;
}
