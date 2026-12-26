/* The log's line of memory after a game (src/memline.h): the numbers of a
 * kernel's own text, and no line when one of them is missing. */
#include <stdio.h>
#include <string.h>

#include "memline.h"

static int g_fail;
#define CK(c, what) do { if (!(c)) { printf("  FAIL %s (\"%s\")\n", what, out); g_fail++; } } while (0)

int main(void)
{
	static const char st[] = "Name:\tdiatom\nVmPeak:\t  900000 kB\nVmRSS:\t  159539 kB\n"
	                         "RssAnon:\t   69632 kB\nRssFile:\t   89907 kB\nVmSwap:\t    3072 kB\n";
	static const char mi[] = "MemTotal:        1011712 kB\nMemFree:          459776 kB\n"
	                         "MemAvailable:     670720 kB\nSwapTotal:        505852 kB\n";
	char out[160];

	CK(memline_say(st, mi, 5, out, sizeof out) &&
	   !strcmp(out, "own 71 MB, 3 MB of it in swap; 5 core(s) open; 655 of 988 MB available"), "the line");
	CK(memline_say("RssAnon: 0 kB\nVmSwap: 0 kB", "MemTotal: 0 kB\nMemAvailable: 0 kB", 0, out, sizeof out),
	   "a zero is a number");
	CK(!memline_say("VmSwap:\t0 kB\n", mi, 5, out, sizeof out) && !out[0], "a kernel with no RssAnon");
	CK(!memline_say(st, "MemTotal: 1 kB\n", 5, out, sizeof out) && !out[0], "a kernel with no MemAvailable");
	CK(!memline_say("", "", 5, out, sizeof out) && !out[0], "no /proc");
	CK(memline_kb("VmRssAnon: 7 kB\nRssAnon: 9 kB\n", "RssAnon:") == 9, "a name inside another");
	if (g_fail) return 1;
	puts("memline: the line, and none without its numbers");
	return 0;
}
