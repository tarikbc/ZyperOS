/* SPDX-License-Identifier: GPL-3.0-only */
#include "portwhy.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The longest line read: a loader's or a shell's, with two paths in it */
#define LINE 1024

/* The name goes to the screen, and the log is a port's text: only what a
 * library's or a runtime's name is made of, whole */
static bool name_ok(const char *name, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (!isalnum((unsigned char)name[i]) && !strchr("._+-", name[i])) return false;
	return n > 0 && n < sizeof ((portwhy *)0)->name;
}

static bool named(portwhy_cause c)
{
	return c == PORTWHY_LIBRARY || c == PORTWHY_BAD_LIBRARY || c == PORTWHY_OLD_PORT ||
	       c == PORTWHY_OLD_SYSTEM || c == PORTWHY_RUNTIME;
}

static void found(portwhy *w, portwhy_cause c, const char *name, size_t n)
{
	/* Memory is proven by two lines of one process: it takes any other's
	 * place. A helper that lacked a library may be an hour older */
	if (c != PORTWHY_MEMORY && w->cause != PORTWHY_NONE &&
	    (w->cause != PORTWHY_CRASH || c == PORTWHY_CRASH)) return;
	if (named(c) && !name_ok(name, n)) return;
	w->cause = c;
	w->name[0] = 0;
	if (name_ok(name, n)) snprintf(w->name, sizeof w->name, "%.*s", (int)n, name);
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

/* The process the kernel ended for want of memory: "Out of memory: Killed
 * process 812 (dotnet) total-vm:…". 4.9 names the parent there ("Out of
 * memory: Kill process …") and the one that died in the next line, "Killed
 * process 812 (dotnet) total-vm:…". 0 for another line */
static long out_of_memory(const char *k)
{
	static const char KILLED[] = "Killed process ";

	if (starts(k, "Out of memory: ")) k += 15;
	if (!starts(k, KILLED) || !strstr(k, " total-vm:") || strstr(k, " (syncthing) ")) return 0;
	return strtol(k + sizeof KILLED - 1, NULL, 10);
}

/* It is the port's only when the shell that waited for it says so too
 * ("line 134:  4120 Killed"): the kernel's first choice is Syncthing, which
 * is stopped while a port runs (src/syncd.h), and then the port goes on. The
 * two lines come in either order, as the kernel's have their own way into
 * the log. A script that became its game (exec) has no such shell: launch.sh
 * waited for it, and says "port: ended, 137" */
static void memory(portwhy *w, long kernels, long shells)
{
	size_t i, j;

	if (kernels > 0) w->oom[w->noom++ % PORTWHY_KILLED] = kernels;
	if (shells > 0) w->killed[w->nkilled++ % PORTWHY_KILLED] = shells;
	if (w->noom && w->ended_137) found(w, PORTWHY_MEMORY, "", 0);
	for (i = 0; i < PORTWHY_KILLED; i++)
		for (j = 0; w->oom[i] && j < PORTWHY_KILLED; j++)
			if (w->killed[j] == w->oom[i]) found(w, PORTWHY_MEMORY, "", 0);
}

/* A read that failed: the card's (a sector, or its FAT or exFAT not whole),
 * or a runtime's squashfs, cut short or damaged. Not the notes the kernel
 * makes as it mounts one ("Xattrs in filesystem, these will be ignored"),
 * nor a name too long to look up, nor a write. 4.9 does not say whether a
 * sector was read or written, so there it is no cause */
static bool unreadable(const char *k)
{
	static const char *const READING[] = { "nable to read", "ailed to read block", "decompression" };
	const char *p;
	size_t i;

	if (starts(k, "SQUASHFS error: ")) {
		for (i = 0; i < sizeof READING / sizeof *READING; i++)
			if (strstr(k, READING[i])) return true;
		return false;
	}
	if ((p = strstr(k, "I/O error, dev ")))
		return (starts(p + 15, "mmcblk") || starts(p + 15, "loop")) && strstr(p, ":(READ)");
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
 * and version once the runtime is mounted: frt_3.5.2, solarus-1.6.5. Not
 * found, the runtime is not mounted, and mount's own line, before it, may say
 * why */
static bool runtime_program(const char *s)
{
	static const char *const RUNTIMES[] = { "frt_", "godot_", "solarus-" };
	size_t i;

	for (i = 0; i < sizeof RUNTIMES / sizeof *RUNTIMES; i++)
		if (starts(s, RUNTIMES[i]) && isdigit((unsigned char)s[strlen(RUNTIMES[i])])) return true;
	return false;
}

/* "16310 Segmentation fault      ./game": the number of the process, and the
 * words after it. 0 for another line, and for the port's keys (gptokeyb),
 * which its script ends itself */
static long process(const char *s, const char **words)
{
	char *e;
	long pid;

	while (*s == ' ') s++;
	if (!isdigit((unsigned char)*s)) return 0;
	pid = strtol(s, &e, 10);
	if (*e != ' ' || strstr(e, "GPTOKEYB") || strstr(e, "gptokeyb")) return 0;
	while (*e == ' ') e++;
	*words = e;
	return pid;
}

static bool crashed(const char *words)
{
	static const char *const SIGNALS[] = {
		"Segmentation fault", "Bus error", "Illegal instruction", "Aborted",
		"Floating point exception", "Trace/breakpoint trap",
	};
	size_t i;

	for (i = 0; i < sizeof SIGNALS / sizeof *SIGNALS; i++)
		if (starts(words, SIGNALS[i])) return true;
	return false;
}

static bool ends(const char *s, const char *with)
{
	size_t n = strlen(s), k = strlen(with);

	return n >= k && !strcmp(s + n - k, with);
}

static void shell_line(portwhy *w, const char *s)
{
	static const char NOT_FOUND[] = ": command not found", NO_FILE[] = ": No such file or directory";
	const char *e, *b;
	long pid = process(s, &e);

	if (pid) {
		if (starts(e, "Killed")) memory(w, 0, pid);
		else if (crashed(e)) found(w, PORTWHY_CRASH, "", 0);
	} else if (ends(s, ": cannot execute binary file: Exec format error") ||
	           ends(s, ": cannot execute: required file not found")) {
		found(w, PORTWHY_PROGRAM, "", 0);
	} else if ((e = strstr(s, NOT_FOUND)) && !e[sizeof NOT_FOUND - 1]) {
		if ((size_t)(e - s) == 9 && starts(s, "retroarch")) found(w, PORTWHY_RETROARCH, "", 0);
		else if (runtime_program(s)) found(w, PORTWHY_RUNTIME, s, (size_t)(e - s));
	} else if ((e = strstr(s, NO_FILE)) && !e[sizeof NO_FILE - 1] && *s == '/') {
		for (b = e; b[-1] != '/'; b--) ;
		if (starts(b, "retroarch:")) found(w, PORTWHY_RETROARCH, "", 0);
		else if (starts(b, "westonwrap.sh:")) found(w, PORTWHY_RUNTIME, "weston", 6);
		/* Not funcs.txt, which control.txt goes on without */
		else if (b - s >= 12 && starts(b - 12, "/PortMaster/control.txt:"))
			found(w, PORTWHY_PORTMASTER, "", 0);
	}
}

/* "mount: mounting /…/PortMaster/libs/dotnet-8.0.12.squashfs on /… failed: No
 * such file or directory": the runtime is not on the card, or the folder it
 * goes on is not there (portwhy.h). "Invalid argument": it is, and the system
 * cannot open it: damaged, or packed in a way this kernel does not read. The
 * other line names no file, a kernel with no loop device to open one with:
 * "mount: can't setup loop device: No such device or address" (every runtime
 * on 1.1.1-rc.11's Smart Pro) */
static void mount_line(portwhy *w, const char *l)
{
	const char *e = strstr(l, ".squashfs on "), *b;
	bool gone;

	if (starts(l, "mount: can't setup loop device: ")) found(w, PORTWHY_BAD_RUNTIME, "", 0);
	if (!e || !starts(l, "mount: mounting /")) return;
	gone = ends(e, " failed: No such file or directory");
	if (!gone && !ends(e, " failed: Invalid argument")) return;
	for (b = e; b > l && b[-1] != '/'; b--) ;
	if (b > l) found(w, gone ? PORTWHY_RUNTIME : PORTWHY_BAD_RUNTIME, b, (size_t)(e - b));
}

/* The name at the end of the path that ends at `e`, from `p` on */
static const char *base(const char *p, const char *e)
{
	while (e > p && e[-1] != '/') e--;
	return e;
}

/* What the loader says as it ends a program, most of it before its first
 * line:
 *   ./nblood: error while loading shared libraries: libFLAC.so.8: cannot open …
 *   ./game: error while loading shared libraries: ./libs/libx.so.1: file too short
 *   ./game: symbol lookup error: ./libs/libx.so.1: undefined symbol: y
 *   ./game: /…/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by ./game)
 * The last with the program's path first, one library's after it and nothing
 * at the end: Mesa and a program that opens libraries itself say the same of
 * one they pass over, after a word of their own, and go on */
static void loader_line(portwhy *w, const char *l)
{
	static const char LOADING[] = ": error while loading shared libraries: ";
	static const char SYMBOL[] = ": symbol lookup error: ";
	const char *p, *e, *b;

	if ((p = strstr(l, LOADING))) {
		p += sizeof LOADING - 1;
		if (!(e = strstr(p, ": "))) return;
		b = base(p, e);
		if (!strcmp(e, ": cannot open shared object file: No such file or directory"))
			found(w, PORTWHY_LIBRARY, b, (size_t)(e - b));
		else if (starts(e, ": file too short") || starts(e, ": invalid ELF header") ||
		         starts(e, ": wrong ELF class"))
			found(w, PORTWHY_BAD_LIBRARY, b, (size_t)(e - b));
		return;
	}
	if ((p = strstr(l, SYMBOL)) && memchr(l, '/', (size_t)(p - l))) {
		p += sizeof SYMBOL - 1;
		if (!(e = strstr(p, ": undefined symbol: "))) return;
		b = base(p, e);
		found(w, PORTWHY_BAD_LIBRARY, b, (size_t)(e - b));
		return;
	}
	if (!(e = strstr(l, ": version `")) || !(p = strstr(l, ": ")) || p >= e) return;
	if (!memchr(l, '/', (size_t)(p - l))) return;
	p += 2;
	if (p >= e || strstr(p, ": ") != e || !memchr(p, '/', (size_t)(e - p))) return;
	if (!(b = strstr(e, "' not found (required by ")) || !(b = strchr(b, ')')) || b[1]) return;
	b = base(p, e);
	found(w, starts(p, "/lib/") || starts(p, "/lib32/") || starts(p, "/usr/lib") ? PORTWHY_OLD_SYSTEM : PORTWHY_OLD_PORT,
	      b, (size_t)(e - b));
}

/* portkeys sees a program with the display, so the game runs: what was said
 * before did not stop it */
static void portkeys_line(portwhy *w, const char *l)
{
	if (starts(l, "portkeys: showing the bar over pid ") ||
	    starts(l, "portkeys: MENU, the in-game menu over pid ")) memset(w, 0, sizeof *w);
}

/* launch.sh's own: the run starts ("port: /…/X.sh", again after a new
 * Display), and it ends the port itself; or a script of ours beside the port
 * told the player why, on a box of its own, as it ended it ("port: said
 * why"). What comes after that is of the ending, and the kernel's last lines
 * it adds may be older than the run.
 * After "port: ended, N" only a late word of the kernel's about memory is
 * still the port's */
static void launch_line(portwhy *w, const char *l)
{
	if (starts(l, "port: /")) {
		memset(w, 0, sizeof *w);
	} else if (starts(l, "port: ended, ")) {
		w->over = true;
		w->ended_137 = !strcmp(l, "port: ended, 137");
		if (!w->ended) memory(w, 0, 0);
	} else if (starts(l, "port: Quit in the in-game menu") || starts(l, "port: powering off") ||
	         starts(l, "port: Display ") || starts(l, "port: still there 4 s after TERM") ||
	         !strcmp(l, "port: said why")) {
		w->ended = true;
	}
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
	if (starts(l, "port: ")) {
		launch_line(w, l);
	} else if (w->ended) {
		return;
	} else if (starts(l, "portkeys: ")) {
		portkeys_line(w, l);
	} else if ((p = kernel(l))) {
		memory(w, out_of_memory(p), 0);
		if (!w->over && unreadable(p)) found(w, PORTWHY_FILES, "", 0);
	} else if (w->over) {
		return;
	} else if (starts(l, "mount: ")) {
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

portwhy_cause portwhy_say(const portwhy *w, long seconds)
{
	if (w->ended) return PORTWHY_NONE;
	if (w->cause == PORTWHY_MEMORY) return w->cause;
	return seconds >= 0 && seconds <= PORTWHY_EARLY_S ? w->cause : PORTWHY_NONE;
}
