/* SPDX-License-Identifier: GPL-3.0-only */
#include "portwhy.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* The longest line read: a loader's or a shell's, with two paths in it */
#define LINE 1024

static void found(portwhy *w, portwhy_cause c, const char *name, size_t n)
{
	if (w->cause != PORTWHY_NONE && w->cause != PORTWHY_CRASH) return;
	if (c == PORTWHY_CRASH && w->cause == c) return;
	if (!n && (c == PORTWHY_LIBRARY || c == PORTWHY_RUNTIME)) return;
	w->cause = c;
	snprintf(w->name, sizeof w->name, "%.*s", (int)n, name);
}

static bool starts(const char *s, const char *with)
{
	return !strncmp(s, with, strlen(with));
}

/* What the kernel says, past its time, "[  730.351583] ", as the log has it:
 * "<3>[" or "kernel: [" before it. NULL for a line that is not the kernel's */
static const char *kernel(const char *l)
{
	const char *p = l, *d;

	if (starts(p, "kernel: ")) p += 8;
	if (p[0] == '<' && isdigit((unsigned char)p[1]) && (d = strchr(p, '>')) && d - p < 5) p = d + 1;
	if (*p != '[') return NULL;
	for (p++; *p == ' '; p++) ;
	for (d = p; isdigit((unsigned char)*p); p++) ;
	if (p == d || *p != '.') return NULL;
	for (p++; isdigit((unsigned char)*p); p++) ;
	return p[0] == ']' && p[1] == ' ' ? p + 2 : NULL;
}

/* "Out of memory: Killed process 812 (dotnet) ..." ("Kill process" before
 * Linux 5.0). ZyperOS's own programs are not the port: the key reader the
 * kernel picked says nothing of why the port closed */
static bool out_of_memory(const char *k)
{
	static const char *const OURS[] = { "(zyperos.elf)", "(portkeys)", "(mp4d)", "(diatom)", "(launch.sh)" };
	size_t i;

	if (!starts(k, "Out of memory: Kill")) return false;
	for (i = 0; i < sizeof OURS / sizeof *OURS; i++)
		if (strstr(k, OURS[i])) return false;
	return true;
}

/* A read that failed: the card's (a sector, or its FAT or exFAT not whole),
 * or a runtime's squashfs, cut short or damaged. Not the notes the kernel
 * makes as it mounts a card, nor a name too long to look up */
static bool unreadable(const char *k)
{
	const char *p;

	if (starts(k, "SQUASHFS error: ")) return true;
	if ((p = strstr(k, "I/O error, dev mmcblk")))
		return !strstr(p, "(WRITE)") && !strstr(p, "(DISCARD)") && !strstr(p, "(FLUSH)");
	return (starts(k, "FAT-fs (") || starts(k, "exFAT-fs (")) && strstr(k, "): error, ");
}

/* What the shell says of a line of a script: "/…/Paprium.sh: line 59: " and
 * the words after it. NULL for another line */
static const char *shell(const char *l)
{
	const char *p = strstr(l, ": line ");

	if (!p) return NULL;
	p += 7;
	if (!isdigit((unsigned char)*p)) return NULL;
	while (isdigit((unsigned char)*p)) p++;
	return p[0] == ':' && p[1] == ' ' ? p + 2 : NULL;
}

/* The programs of PortMaster's runtimes, which a port's script calls by name
 * and version once the runtime is mounted: frt_3.5.2, solarus-1.6.5 */
static bool runtime_program(const char *s)
{
	static const char *const RUNTIMES[] = { "frt_", "godot_", "solarus-" };
	size_t i;

	for (i = 0; i < sizeof RUNTIMES / sizeof *RUNTIMES; i++)
		if (starts(s, RUNTIMES[i]) && isdigit((unsigned char)s[strlen(RUNTIMES[i])])) return true;
	return false;
}

/* "16310 Segmentation fault      ./game": the number, then the signal. The
 * port's keys (gptokeyb) are ended by its script, and are not the port */
static bool crashed(const char *s)
{
	static const char *const SIGNALS[] = {
		"Segmentation fault", "Bus error", "Illegal instruction", "Aborted",
		"Floating point exception",
	};
	size_t i;

	while (*s == ' ') s++;
	if (!isdigit((unsigned char)*s)) return false;
	while (isdigit((unsigned char)*s)) s++;
	while (*s == ' ') s++;
	for (i = 0; i < sizeof SIGNALS / sizeof *SIGNALS; i++)
		if (starts(s, SIGNALS[i])) return !strstr(s, "GPTOKEYB") && !strstr(s, "gptokeyb");
	return false;
}

static void shell_line(portwhy *w, const char *s)
{
	static const char NOT_FOUND[] = ": command not found", NO_FILE[] = ": No such file or directory";
	const char *e, *b;

	if (crashed(s)) {
		found(w, PORTWHY_CRASH, "", 0);
	} else if ((e = strstr(s, NOT_FOUND)) && !e[sizeof NOT_FOUND - 1]) {
		if ((size_t)(e - s) == 9 && starts(s, "retroarch")) found(w, PORTWHY_RETROARCH, "", 0);
		else if (runtime_program(s)) found(w, PORTWHY_RUNTIME, s, (size_t)(e - s));
	} else if ((e = strstr(s, NO_FILE)) && !e[sizeof NO_FILE - 1] && *s == '/') {
		for (b = e; b[-1] != '/'; b--) ;
		if (starts(b, "retroarch:")) found(w, PORTWHY_RETROARCH, "", 0);
		else if (starts(b, "westonwrap.sh:")) found(w, PORTWHY_RUNTIME, "weston", 6);
		else if (strstr(s, "/PortMaster/") && (starts(b, "control.txt:") || starts(b, "funcs.txt:")))
			found(w, PORTWHY_PORTMASTER, "", 0);
	}
}

/* "mount: mounting /…/PortMaster/libs/dotnet-8.0.12.squashfs on /… failed: No
 * such file or directory": the runtime is not on the card */
static void mount_line(portwhy *w, const char *l)
{
	const char *e = strstr(l, ".squashfs on "), *b;

	if (!e || !strstr(e, " failed: No such file or directory")) return;
	for (b = e; b > l && b[-1] != '/'; b--) ;
	if (b > l) found(w, PORTWHY_RUNTIME, b, (size_t)(e - b));
}

/* The loader's own two, which end the program before its first line:
 *   ./nblood: error while loading shared libraries: libFLAC.so.8: cannot open …
 *   ./game: /…/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by ./game)
 * The second with one name before the library's path and nothing after it:
 * Mesa says the same of a driver it passes over, and the port goes on */
static void loader_line(portwhy *w, const char *l)
{
	static const char LOADING[] = ": error while loading shared libraries: ";
	const char *p, *e, *b;

	if ((p = strstr(l, LOADING))) {
		p += sizeof LOADING - 1;
		e = strstr(p, ": cannot open shared object file: No such file or directory");
		if (e) {
			for (b = e; b > p && b[-1] != '/'; b--) ;
			found(w, PORTWHY_LIBRARY, b, (size_t)(e - b));
		}
		return;
	}
	if (!(e = strstr(l, ": version `")) || !(p = strstr(l, ": ")) || p[2] != '/') return;
	p += 2;
	if (p >= e || strstr(p, ": ") != e) return;
	if (!(b = strstr(e, "' not found (required by ")) || !(b = strchr(b, ')')) || b[1]) return;
	for (b = e; b[-1] != '/'; b--) ;
	found(w, starts(p, "/lib") || starts(p, "/usr/lib") ? PORTWHY_OLD_SYSTEM : PORTWHY_OLD_PORT,
	      b, (size_t)(e - b));
}

void portwhy_line(portwhy *w, const char *line, size_t n)
{
	char l[LINE];
	const char *p;

	while (n && isspace((unsigned char)line[n - 1])) n--;
	if (!n || n >= sizeof l) return;
	memcpy(l, line, n);
	l[n] = 0;
	if (strlen(l) != n) return;                    /* not text */
	if ((p = kernel(l))) {
		if (out_of_memory(p)) found(w, PORTWHY_MEMORY, "", 0);
		else if (unreadable(p)) found(w, PORTWHY_FILES, "", 0);
	} else if (starts(l, "mount: mounting /")) {
		mount_line(w, l);
	} else if ((p = shell(l))) {
		shell_line(w, p);
	} else if (!strcmp(l, "env: can't execute '/tmp/weston/westonwrap.sh': No such file or directory")) {
		found(w, PORTWHY_RUNTIME, "weston", 6);
	} else {
		loader_line(w, l);
	}
}

void portwhy_text(portwhy *w, const char *text)
{
	while (*text) {
		size_t n = strcspn(text, "\n");

		portwhy_line(w, text, n);
		text += n;
		if (*text) text++;
	}
}
