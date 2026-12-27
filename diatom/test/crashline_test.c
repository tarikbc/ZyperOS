/* The line a crash leaves the launcher (src/crashline.h): ERROR while the game
 * loads, EXIT once it was said to run, and draw=vulkan where the Vulkan start
 * was not proven yet, so the launcher starts that game on OpenGL ES. */
#include <stdio.h>
#include <string.h>

#include "crashline.h"

static int g_fails;

static void line(int sig, bool running, bool vulkan, const char *want)
{
	const char *got = crash_line(sig, running, vulkan);
	const bool ok = want ? got && !strcmp(got, want) : !got;

	printf("  %s %s", ok ? "ok  " : "FAIL", got ? got : "none\n");
	if (!ok) g_fails++;
}

int main(void)
{
	line(SIGSEGV, false, false, "ERROR\tcode=crash\tmsg=SIGSEGV\n");
	line(SIGBUS, true, false, "EXIT\treason=crash\tsignal=SIGBUS\n");
	line(SIGABRT, false, true, "ERROR\tcode=crash\tmsg=SIGABRT\tdraw=vulkan\n");
	line(SIGILL, true, true, "EXIT\treason=crash\tsignal=SIGILL\tdraw=vulkan\n");
	line(SIGTERM, false, true, NULL);
	return g_fails ? 1 : 0;
}
