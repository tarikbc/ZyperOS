/* The line a crash leaves the launcher (main.c, on_crash).
 *
 * Complete lines, one per signal per phase, because a handler cannot build a
 * string: snprintf is not async-signal-safe. Repetitive on purpose - the
 * alternative is assembling the line in pieces, and a torn write would put a
 * malformed message on the socket at the worst possible moment.
 *
 * `signal=` and `draw=` are extra keys, which the protocol makes free: unknown
 * keys are ignored, so an older launcher sees a plain crash. The signal's name
 * is for the log. draw=vulkan says the core was starting on Vulkan and had not
 * drawn a frame yet: this process dies and remembers nothing, so the launcher
 * does, and the game's next start is on OpenGL ES (RUN novulkan=1). Without
 * it a driver or a core that crashes there crashed at every start. */
#ifndef DIATOM_CRASHLINE_H
#define DIATOM_CRASHLINE_H

#include <signal.h>
#include <stdbool.h>
#include <stddef.h>

#define CRASH_DRAW(vulkan) ((vulkan) ? "\tdraw=vulkan" : "")

static inline const char *crash_line(int sig, bool running, bool vulkan)
{
#define CRASH_LINES(S) \
	{ S, { { "ERROR\tcode=crash\tmsg=" #S "\n", "ERROR\tcode=crash\tmsg=" #S "\tdraw=vulkan\n" }, \
	       { "EXIT\treason=crash\tsignal=" #S "\n", "EXIT\treason=crash\tsignal=" #S "\tdraw=vulkan\n" } } }
	static const struct { int sig; const char *line[2][2]; } lines[] = {
		CRASH_LINES(SIGSEGV), CRASH_LINES(SIGBUS), CRASH_LINES(SIGILL),
		CRASH_LINES(SIGFPE), CRASH_LINES(SIGABRT),
	};
#undef CRASH_LINES
	size_t i;

	for (i = 0; i < sizeof lines / sizeof lines[0]; i++)
		if (lines[i].sig == sig) return lines[i].line[running][vulkan];
	return NULL;
}

#endif
